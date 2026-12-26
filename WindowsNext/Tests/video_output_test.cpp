#include "../Source/Core/video_output.hpp"
#include "../Source/Core/recording_audio.hpp"
#include <sstream>
#include <cassert>
#include <iostream>
using namespace mtb::video;
static std::wstring value(const Args& args,const std::wstring& key){
 auto i=std::find(args.begin(),args.end(),key);
 assert(i!=args.end()&&i+1!=args.end());
 return *(i+1);
}
static void recording_audio_test(){
 RecordingAudio track;
 std::ostringstream pcm;
 std::vector<float> input(4*480*2);
 for(size_t i=0;i<input.size();++i)input[i]=float(i)/input.size();
 for(int block=0;block<4;++block)
  assert(track.append(pcm,input.data()+block*960,480,48000,2,block*20,1));
 assert(track.frames()==1920);
 assert(pcm.str()==std::string(reinterpret_cast<const char*>(input.data()),input.size()*sizeof(float)));
 assert(track.append(pcm,input.data(),480,48000,2,41500,1));
 assert(track.frames()==2400);
 // A 44 ms delay followed by a burst must not shift the rest of the audio.
 for(int i=0;i<4;++i)
  assert(track.append(pcm,input.data()+i*960,480,48000,2,94000+i*20,1));
 assert(track.frames()==4320);
 assert(pcm.str().substr(4800*sizeof(float))==
        std::string(reinterpret_cast<const char*>(input.data()),input.size()*sizeof(float)));
 // A real pause advances the file position and retains the complete next block.
 std::string padded(6000*2*sizeof(float),char(0));
 std::ostringstream after_gap(padded);
 track.reset();
 assert(track.append(after_gap,input.data(),480,48000,2,0,1));
 assert(track.append(after_gap,input.data()+960,480,48000,2,100000,2));
 assert(track.frames()==5280);
 assert(after_gap.str().substr(960*sizeof(float),8640*sizeof(float))==std::string(8640*sizeof(float),char(0)));
 assert(after_gap.str().substr(9600*sizeof(float),960*sizeof(float))==
        std::string(reinterpret_cast<const char*>(input.data()+960),960*sizeof(float)));
 track.reset();
 std::ostringstream mono;
 for(int block=0;block<441;++block)
  assert(track.append(mono,input.data(),100,44100,1,block*1000000ull/441,1));
 assert(track.frames()==48000&&mono.str().size()==48000*2*sizeof(float));
 assert(!track.append(mono,nullptr,480,48000,2,0,1));
}
int main(int argc,char** argv){
 recording_audio_test();
 Settings s;s.input=L"original.mp4";
 // Test driver for the FFmpeg round-trip check, using the actual application arguments.
 if(argc==3||argc==4){
  std::string mode=argv[1];
  s.fps=std::stoul(argv[2]);
  s.width=64;s.height=64;
  if(mode=="live")s.source=Source::Preview;
  if(mode=="images"){sequence(s,L"shot0001.png");s.audio=L"silence.wav";}
  if(mode=="youtube")s.youtube=true;
  if(mode=="slow"){s.fps=60;s.slow=2;}
  if(mode=="hevc"||mode=="av1"){s.hdr=true;s.codec=mode=="hevc"?Codec::HEVC:Codec::AV1;}
  const auto frames=argc==4?std::stoull(argv[3]):s.fps;
  for(auto& part:mode=="mux"?mux(L"source.mp4",L"sound.pcm",L"result.mp4",frames,s.fps):encode(s,L"result.mp4"))
   std::wcout<<part<<L'\n';
  return 0;
 }
 for(auto fps:{60u,120u,240u}){
  assert(frame_ns(3600ull*fps,fps)==3600000000000ull);
  for(auto frame:{0ull,1ull,2ull,3599ull,86400ull*fps})
   assert(nearest_frame(frame_ns(frame,fps),fps)==frame);
  assert(nearest_frame(30000050000ull,fps)==30*fps);
  // Five renders at 10 ms take six slots at 120 FPS, three at 60.
  assert(nearest_frame(50000000,fps)==fps/20);
  const auto joined=mux(L"video.mp4",L"audio.pcm",L"out.mp4",fps*90,fps);
  assert(value(joined,L"-af")==L"apad=whole_len=4320000,atrim=end_sample=4320000");
  assert(value(joined,L"-movie_timescale")==L"48000"&&value(joined,L"-c:v")==L"copy");
  assert(std::find(joined.begin(),joined.end(),L"-shortest")==joined.end());
  s.fps=fps;
  auto args=encode(s,L"output.mp4");
  assert(value(args,L"-vf").find(L"fps="+std::to_wstring(fps)+L",")==0);
 }
 try{mux(L"v",L"a",L"o",1,0);return 3;}catch(const std::invalid_argument&){}
 try{mux(L"v",L"a",L"o",0,60);return 4;}catch(const std::invalid_argument&){}
 try{mux(L"v",L"a",L"o",UINT64_MAX,120);return 5;}catch(const std::invalid_argument&){}
 s.youtube=true;s.codec=Codec::AV1;
 auto yt=encode(s,L"output.mp4");
 assert(value(yt,L"-vf").find(L"fps=60,")==0&&value(yt,L"-c:v")==L"libx264");
 assert(value(yt,L"-c:a")==L"aac"&&value(yt,L"-movflags")==L"+faststart");
 assert(encoder_name(Codec::HEVC,Encoder::AMD)==L"hevc_amf");
 assert(encoder_name(Codec::AV1,Encoder::Intel)==L"av1_qsv");
 assert(encoder_name(Codec::H264,Encoder::Nvidia)==L"libx264");
 // Legacy persisted NVIDIA selection must transparently become CPU software.
 auto legacy_nvidia=s;legacy_nvidia.encoder=Encoder::Nvidia;legacy_nvidia.youtube=false;
 const auto legacy_args=encode(legacy_nvidia,L"legacy.mp4");
 assert(value(legacy_args,L"-c:v")==L"libx264");
 assert(value(legacy_args,L"-preset")==L"fast"&&value(legacy_args,L"-crf")==L"18");
 auto av1=s;av1.youtube=false;
 const auto av1_args=encode(av1,L"out.mp4");
 assert(value(av1_args,L"-c:v")==L"libaom-av1"&&value(av1_args,L"-cpu-used")==L"8");
 assert(std::find(av1_args.begin(),av1_args.end(),L"-preset")==av1_args.end());
 assert(!sequence(s,L"plain.png"));
 assert(sequence(s,L"100%/scene0012.png")&&s.first==12&&s.input==L"100%%/scene%04d.png");
 s.youtube=false;s.fps=0;
 try{encode(s,L"out");return 1;}catch(const std::invalid_argument&){}
 s.fps=60;s.source=Source::Preview;s.width=64;s.height=64;s.hdr=true;
 try{encode(s,L"out");return 2;}catch(const std::invalid_argument&){}
 return 0;
}
