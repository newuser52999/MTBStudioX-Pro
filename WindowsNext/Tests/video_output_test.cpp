#include "../Source/Core/video_output.hpp"
#include <cassert>
#include <iostream>
using namespace mtb::video;
static std::wstring value(const Args& args,const std::wstring& key){
 auto i=std::find(args.begin(),args.end(),key);
 assert(i!=args.end()&&i+1!=args.end());
 return *(i+1);
}
int main(int argc,char** argv){
 Settings s;s.input=L"original.mp4";
 // Test driver for the FFmpeg round-trip check, using the actual application arguments.
 if(argc==3){
  std::string mode=argv[1];
  s.fps=std::stoul(argv[2]);
  s.width=64;s.height=64;
  if(mode=="live")s.source=Source::Preview;
  if(mode=="images"){sequence(s,L"shot0001.png");s.audio=L"silence.wav";}
  if(mode=="youtube")s.youtube=true;
  if(mode=="slow"){s.fps=60;s.slow=2;}
  if(mode=="hevc"||mode=="av1"){s.hdr=true;s.codec=mode=="hevc"?Codec::HEVC:Codec::AV1;}
  for(auto& part:mode=="mux"?mux(L"source.mp4",L"sound.pcm",L"result.mp4"):encode(s,L"result.mp4"))
   std::wcout<<part<<L'\n';
  return 0;
 }
 for(auto fps:{60u,120u,240u}){
  assert(frame_ns(3600ull*fps,fps)==3600000000000ull);
  s.fps=fps;
  auto args=encode(s,L"output.mp4");
  assert(value(args,L"-vf").find(L"fps="+std::to_wstring(fps)+L",")==0);
 }
 s.youtube=true;s.codec=Codec::AV1;
 auto yt=encode(s,L"output.mp4");
 assert(value(yt,L"-vf").find(L"fps=60,")==0&&value(yt,L"-c:v")==L"libx264");
 assert(value(yt,L"-c:a")==L"aac"&&value(yt,L"-movflags")==L"+faststart");
 assert(encoder_name(Codec::HEVC,Encoder::AMD)==L"hevc_amf");
 assert(encoder_name(Codec::AV1,Encoder::Intel)==L"av1_qsv");
 assert(encoder_name(Codec::H264,Encoder::Nvidia)==L"h264_nvenc");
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
