// Mp4AudioTiming reads where an MP4's first sound track starts (a leading
// empty edit) so an imported soundtrack keeps its place when Media Foundation
// rebases decoded audio to zero (windows_soundtrack.hpp). It parses
// untrusted files, and until now only the Windows-only asset pipeline test
// reached it. This test runs anywhere:
//  - the checked-in fixtures: timeline_delay.mp4 starts its sound 253 ms in,
//    with 31 AAC packets; timeline_sound.mp4 and timeline_colors.mp4 have no
//    leading empty edit (0);
//  - built files: version 0 and 1 of mvhd, elst and mdhd, track order,
//    64-bit and to-end box sizes, rounding to 100 ns, the one-day limit;
//  - every layout the reader leaves to the decoder (returns 0), and every
//    case where it gives the delay but no packet count;
//  - broken box sizes, missing/empty files, many tiny boxes before moov;
//  - 20,000 random mutations of valid files: never outside 0..1 day, the
//    same answer twice, and a packet count only with a delay.
#include "../Source/Core/mp4_audio_timing.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;
int failures=0,checks=0;
void check(bool ok,const char* what){
 ++checks;
 if(!ok){++failures;std::printf("check %d failed: %s\n",checks,what);}
}

std::string be(std::uint64_t v,unsigned n){
 std::string s(n,'\0');
 for(unsigned i=0;i<n;++i)s[n-1-i]=static_cast<char>((v>>(8*i))&255);
 return s;
}
std::string box(const char* type,const std::string& payload){
 return be(8+payload.size(),4)+std::string(type,4)+payload;
}
std::string large_box(const char* type,const std::string& payload){
 return be(1,4)+std::string(type,4)+be(16+payload.size(),8)+payload;
}
std::string to_end_box(const char* type,const std::string& payload){
 return be(0,4)+std::string(type,4)+payload;
}
std::string full(unsigned version){return be(version,1)+be(0,3);}

struct Spec {
 unsigned mvhd_version=0,elst_version=0,mdhd_version=0;
 std::uint32_t movie_scale=1000;
 std::uint64_t delay=253;            // in movie_scale
 std::int64_t empty_time=-1;
 std::uint32_t empty_rate=65536;
 std::uint64_t media_duration=640;
 std::int64_t media_time=0;
 std::uint32_t media_rate=65536;
 unsigned extra_entries=0;           // entry count = 2 + extra
 bool single_entry=false;            // entry count = 1 (just the media edit)
 std::uint32_t track_scale=48000;
 const char* codec="mp4a";
 std::vector<std::pair<std::uint32_t,std::uint32_t>> stts{{31,1024}};
 bool video_first=true;
 bool sound=true;
 bool edts=true;
 bool large_moov=false;
 bool moov_to_end=false;
 bool mdat_after=true;
};

std::string time_and_scale(unsigned version,std::uint32_t scale){
 // version, flags, creation, modification, timescale, duration
 return full(version)+(version?be(0,8)+be(0,8):be(0,4)+be(0,4))+be(scale,4)+
        (version?be(1000,8):be(1000,4));
}
std::string mvhd(const Spec& s){
 return box("mvhd",time_and_scale(s.mvhd_version,s.movie_scale)+std::string(80,'\0'));
}
std::string hdlr(const char* kind){
 return box("hdlr",full(0)+be(0,4)+std::string(kind,4)+std::string(12,'\0')+std::string(1,'\0'));
}
std::string entry(unsigned version,std::uint64_t duration,std::int64_t time,std::uint32_t rate){
 const unsigned w=version?8:4;
 return be(duration,w)+be(static_cast<std::uint64_t>(time),w)+be(rate,4);
}
std::string elst(const Spec& s){
 std::string e;
 unsigned count=0;
 if(!s.single_entry){e+=entry(s.elst_version,s.delay,s.empty_time,s.empty_rate);++count;}
 e+=entry(s.elst_version,s.media_duration,s.media_time,s.media_rate);++count;
 for(unsigned i=0;i<s.extra_entries;++i){e+=entry(s.elst_version,10,0,65536);++count;}
 return box("elst",full(s.elst_version)+be(count,4)+e);
}
std::string sound_trak(const Spec& s){
 std::string stts=full(0)+be(s.stts.size(),4);
 for(auto [count,delta]:s.stts)stts+=be(count,4)+be(delta,4);
 const std::string sample_entry=be(36,4)+std::string(s.codec,4)+std::string(28,'\0');
 const std::string stbl=box("stbl",box("stsd",full(0)+be(1,4)+sample_entry)+box("stts",stts));
 const std::string mdia=box("mdia",box("mdhd",time_and_scale(s.mdhd_version,s.track_scale)+be(0,4))+
                         hdlr("soun")+box("minf",box("smhd",full(0)+be(0,4))+stbl));
 return box("trak",box("tkhd",full(0)+std::string(80,'\0'))+
                   (s.edts?box("edts",elst(s)):std::string())+mdia);
}
std::string video_trak(){
 const std::string edts=box("edts",box("elst",full(0)+be(1,4)+entry(0,1000,0,65536)));
 return box("trak",box("tkhd",full(0)+std::string(80,'\0'))+edts+
                   box("mdia",box("mdhd",time_and_scale(0,10240)+be(0,4))+hdlr("vide")));
}
std::string movie(const Spec& s){
 std::string tracks;
 if(s.video_first)tracks+=video_trak();
 if(s.sound)tracks+=sound_trak(s);
 if(!s.video_first)tracks+=video_trak();
 const std::string payload=mvhd(s)+tracks+box("udta",std::string(16,'\0'));
 const std::string ftyp=box("ftyp","isom"+be(512,4)+"isomiso2mp41");
 if(s.moov_to_end)return ftyp+box("mdat",std::string(64,'\x55'))+to_end_box("moov",payload);
 return ftyp+(s.large_moov?large_box("moov",payload):box("moov",payload))+
        (s.mdat_after?box("mdat",std::string(64,'\x55')):std::string());
}

fs::path scratch(){
 static const fs::path dir=[]{
  auto d=fs::temp_directory_path()/("mp4_audio_timing_test_"+std::to_string(
     std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(d);
  return d;
 }();
 return dir;
}
fs::path write(const std::string& bytes,const char* name="movie.mp4"){
 const auto path=scratch()/name;
 std::ofstream out(path,std::ios::binary|std::ios::trunc);
 out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
 return path;
}

struct Result {std::int64_t delay;std::uint64_t samples;};
Result run(const std::string& bytes,unsigned rate=48000){
 mtb::media::Mp4AudioTiming timing;
 const auto d=timing.leading_silence(write(bytes),rate);
 return {d,timing.samples()};
}
// What the reader should give, in 100 ns units, rounded to nearest.
std::int64_t hundred_ns(std::uint64_t delay,std::uint64_t scale){
 return static_cast<std::int64_t>((delay/scale)*10000000+((delay%scale)*10000000+scale/2)/scale);
}

void fixtures(){
 const auto dir=fs::path(__FILE__).parent_path()/"fixtures";
 mtb::media::Mp4AudioTiming timing;
 check(timing.leading_silence(dir/"timeline_delay.mp4",48000)==2530000,"fixture: delayed sound starts at 253 ms");
 check(timing.samples()==31*1024,"fixture: delayed sound has 31 AAC packets");
 check(timing.leading_silence(dir/"timeline_delay.mp4",44100)==2530000,"fixture: delay does not depend on the output rate");
 check(timing.samples()==0,"fixture: no packet count when the track rate is not the output rate");
 check(timing.leading_silence(dir/"timeline_sound.mp4",48000)==0,"fixture: sound from the start has no delay");
 check(timing.samples()==0,"fixture: and no packet count");
 check(timing.leading_silence(dir/"timeline_colors.mp4",48000)==0,"fixture: a movie without sound has no delay");
 check(timing.leading_silence(dir/"no such file.mp4",48000)==0,"fixture: a missing file has no delay");
}

void layouts(){
 Spec s;
 auto r=run(movie(s));
 check(r.delay==2530000&&r.samples==31*1024,"built: matches the fixture's layout");
 for(unsigned v=0;v<8;++v){
  Spec t;t.mvhd_version=v&1;t.elst_version=(v>>1)&1;t.mdhd_version=(v>>2)&1;
  r=run(movie(t));
  check(r.delay==2530000&&r.samples==31*1024,"built: every mix of version 0 and 1 boxes");
 }
 {Spec t;t.video_first=false;r=run(movie(t));
  check(r.delay==2530000&&r.samples==31*1024,"built: sound track before the video track");}
 {Spec t;t.large_moov=true;r=run(movie(t));
  check(r.delay==2530000,"built: 64-bit moov size");}
 {Spec t;t.moov_to_end=true;r=run(movie(t));
  check(r.delay==2530000,"built: moov last, sized to the end of the file");}
 {Spec t;t.mdat_after=false;r=run(movie(t));
  check(r.delay==2530000,"built: nothing after moov");}
 // Rounding to the nearest 100 ns.
 for(auto [delay,scale]:std::vector<std::pair<std::uint64_t,std::uint32_t>>{
      {1,3},{2,3},{1,90000},{1001,30000},{1,1},{7,0xffffffffu},{86400ull*1000,1000},
      {86400ull*0xffffffffull,0xffffffffu}}){
  Spec t;t.delay=delay;t.movie_scale=scale;t.elst_version=1;
  r=run(movie(t));
  check(r.delay==hundred_ns(delay,scale),"built: delay rounded to the nearest 100 ns");
 }
 check(hundred_ns(2,3)==6666667&&hundred_ns(1,3)==3333333,"built: rounding helper");
 {Spec t;t.delay=86400ull*1000;r=run(movie(t));
  check(r.delay==864000000000LL,"built: exactly one day is accepted");}
 {Spec t;t.stts={{1,1024}};r=run(movie(t));
  check(r.samples==1024,"built: one packet");}
 {Spec t;t.stts={{0xffffffffu,1024}};r=run(movie(t));
  check(r.samples==0xffffffffull*1024,"built: largest packet count does not wrap");}
}

void left_to_decoder(){
 // The reader returns 0 and no count: decoder timestamps are used as they are.
 struct Case {const char* what;void(*edit)(Spec&);};
 const Case cases[]={
  {"movie timescale 0",[](Spec& s){s.movie_scale=0;}},
  {"mvhd version 2",[](Spec& s){s.mvhd_version=2;}},
  {"elst version 2",[](Spec& s){s.elst_version=2;}},
  {"one edit only",[](Spec& s){s.single_entry=true;}},
  {"three edits",[](Spec& s){s.extra_entries=1;}},
  {"empty edit at half speed",[](Spec& s){s.empty_rate=32768;}},
  {"first edit is not empty",[](Spec& s){s.empty_time=0;}},
  {"first edit at media time -2",[](Spec& s){s.empty_time=-2;}},
  {"zero delay",[](Spec& s){s.delay=0;}},
  {"delay over one day",[](Spec& s){s.delay=86400ull*1000+1;}},
  {"media edit of zero length",[](Spec& s){s.media_duration=0;}},
  {"media edit with negative time",[](Spec& s){s.media_time=-1;}},
  {"media edit at double speed",[](Spec& s){s.media_rate=131072;}},
  {"sound track without edts",[](Spec& s){s.edts=false;}},
  {"no sound track",[](Spec& s){s.sound=false;}},
 };
 for(const auto& c:cases){
  Spec s;c.edit(s);
  const auto r=run(movie(s));
  if(r.delay!=0||r.samples!=0)std::printf("  case: %s gave %lld\n",c.what,static_cast<long long>(r.delay));
  check(r.delay==0&&r.samples==0,c.what);
 }
 // Only the first sound track counts: a second one with an edit is ignored.
 {
  Spec plain;plain.edts=false;
  Spec delayed;
  std::string tracks=video_trak()+sound_trak(plain)+sound_trak(delayed);
  const std::string file=box("ftyp","isom")+box("moov",mvhd(delayed)+tracks);
  const auto r=run(file);
  check(r.delay==0&&r.samples==0,"second sound track's edit is ignored");
 }
}

void delay_without_count(){
 struct Case {const char* what;void(*edit)(Spec&);unsigned rate;};
 const Case cases[]={
  {"trimmed media edit",[](Spec& s){s.media_time=1024;},48000},
  {"track timescale is not the rate",[](Spec& s){s.track_scale=44100;},48000},
  {"not AAC",[](Spec& s){s.codec="Opus";},48000},
  {"two stts runs",[](Spec& s){s.stts={{30,1024},{1,512}};},48000},
  {"960-sample packets",[](Spec& s){s.stts={{31,960}};},48000},
  {"no stts runs",[](Spec& s){s.stts={};},48000},
 };
 for(const auto& c:cases){
  Spec s;c.edit(s);
  const auto r=run(movie(s),c.rate);
  check(r.delay==2530000&&r.samples==0,c.what);
 }
}

void broken(){
 const std::string good=movie(Spec{});
 check(run(std::string()).delay==0,"empty file");
 check(run(std::string("\0\0\0\x08moo",7)).delay==0,"seven bytes");
 check(run(good.substr(0,good.size()/2)).delay==0,"cut in half");
 // A box claiming more than its parent, or less than its own header.
 for(std::uint64_t size:{0x7fffffffull,0xffffffffull,7ull,1ull}){
  std::string file=good;
  const auto at=file.find("moov")-4;
  file.replace(at,4,be(size,4));
  const auto r=run(file);
  check(r.delay==0&&r.samples==0,"moov with an impossible size");
 }
 {
  std::string file=good;
  const auto at=file.rfind("elst")-4; // the sound track's (video is first)
  file.replace(at,4,be(0xfffffff0u,4));
  check(run(file).delay==0,"elst larger than its parent");
 }
 {
  // 64-bit size past the end of the file.
  std::string file=box("ftyp","isom")+be(1,4)+"moov"+be(~0ull,8)+std::string(64,'\0');
  check(run(file).delay==0,"64-bit size past the end");
 }
 {
  // Many tiny boxes before moov: the reader stops counting and gives up
  // instead of walking without end.
  std::string file;
  for(int i=0;i<20000;++i)file+=box("free","");
  file+=good;
  const auto start=std::chrono::steady_clock::now();
  const auto r=run(file);
  const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
  check(r.delay==0,"20,000 boxes before moov are not walked");
  check(ms<2000,"and giving up is quick");
 }
 {
  // A directory is not a movie.
  mtb::media::Mp4AudioTiming timing;
  check(timing.leading_silence(scratch(),48000)==0,"a folder has no delay");
 }
 {
  // One object read twice: the second, broken file leaves no count behind.
  mtb::media::Mp4AudioTiming timing;
  check(timing.leading_silence(write(good,"a.mp4"),48000)==2530000&&timing.samples()==31*1024,"reuse: first file");
  check(timing.leading_silence(write("junkjunkjunk","b.mp4"),48000)==0&&timing.samples()==0,"reuse: second file clears the count");
  check(timing.leading_silence(write(good,"a.mp4"),48000)==2530000,"reuse: first file again");
 }
}

void cache_boundaries(){
 const std::string good=movie(Spec{});
 mtb::media::Mp4AudioTiming timing;
 const std::size_t sizes[]={1048575,1048576,1048577,2097152};
 for(const auto size:sizes){
  const auto file=good+box("free",std::string(size-good.size()-8,'\0'));
  const auto expected=timing.leading_silence_memory(file,48000);
  const auto count=timing.samples();
  check(expected==2530000&&count==31*1024,"cache: reference");
  check(timing.leading_silence(write(file),48000)==expected&&
        timing.samples()==count,"cache: file and memory agree");
 }
 check(timing.leading_silence_memory("",48000)==0&&
       timing.samples()==0,"cache: empty memory resets state");
 check(timing.leading_silence(write(good),48000)==2530000&&
       timing.samples()==31*1024,"cache: small file after large file");
}

void fuzz(bool full_file_replay){
 std::mt19937_64 rng(20261219);
 std::vector<std::string> seeds;
 for(unsigned v=0;v<8;++v){
  Spec s;s.mvhd_version=v&1;s.elst_version=(v>>1)&1;s.mdhd_version=(v>>2)&1;
  s.video_first=v%3!=0;s.large_moov=v==5;s.moov_to_end=v==6;
  seeds.push_back(movie(s));
 }
 int accepted=0,bad=0;
 for(int i=0;i<20000;++i){
  std::string file=seeds[rng()%seeds.size()];
  const int edits=1+static_cast<int>(rng()%4);
  for(int e=0;e<edits&&!file.empty();++e){
   const auto at=rng()%file.size();
   switch(rng()%5){
    case 0:file[at]=static_cast<char>(rng());break;
    case 1:file[at]=static_cast<char>(file[at]^(1<<(rng()%8)));break;
    case 2:file.resize(at);break;
    case 3:file.insert(at,std::string(1+rng()%8,static_cast<char>(rng())));break;
    default:{ // overwrite a 32-bit field with an extreme value
     const std::uint64_t extremes[]={0,1,7,8,0xffffffffu,0x80000000u,65536};
     if(at+4<=file.size())file.replace(at,4,be(extremes[rng()%7],4));
    }
   }
  }
  mtb::media::Mp4AudioTiming timing;
  const auto d1=timing.leading_silence_memory(file,48000);
  const auto s1=timing.samples();
  const auto d2=timing.leading_silence_memory(file,48000);
  const auto s2=timing.samples();
  // Sample disk parity in CTest. Retain exhaustive disk replay for local verification.
  if(full_file_replay||i%100==0){
   const auto path=write(file);
   const auto fd=timing.leading_silence(path,48000);
   const auto fsamples=timing.samples();
   if(fd!=d1||fsamples!=s1)++bad;
   if(full_file_replay&&(timing.leading_silence(path,48000)!=d2||timing.samples()!=s2))++bad;
  }
  const bool ok=d1>=0&&d1<=864000000000LL&&d1==d2&&s1==s2&&(!s1||d1>0)&&s1%1024==0;
  if(!ok&&++bad<=5)std::printf("  fuzz %d: delay %lld samples %llu\n",i,
     static_cast<long long>(d1),static_cast<unsigned long long>(s1));
  if(d1)++accepted;
 }
 std::printf("fuzz: %d of 20000 mutated files still gave a delay\n",accepted);
 check(bad==0,"fuzz: every answer in range, repeatable, count only with a delay");
 check(accepted>0,"fuzz: some mutations still parse (the run is not vacuous)");
}
} // namespace

int main(int argc,char** argv){
 const bool full_file_replay=argc==2&&std::string_view(argv[1])=="--full-file-replay";
 if(argc!=1&&!full_file_replay)return 2;
 fixtures();
 layouts();
 left_to_decoder();
 delay_without_count();
 broken();
 cache_boundaries();
 fuzz(full_file_replay);
 std::error_code ec;
 fs::remove_all(scratch(),ec);
 std::printf("%d checks, %d failures\n",checks,failures);
 return failures?1:0;
}
