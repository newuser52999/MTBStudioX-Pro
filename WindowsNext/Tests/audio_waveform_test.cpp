#include "../Source/Core/audio_waveform.hpp"
#include <cmath>
#include <vector>
int main(){
 using namespace mtb::audio;
 const float samples[]={-1.0f,1.0f,-0.5f,0.5f,0.0f,0.0f,0.5f,-0.5f};
 AudioClipView clip{samples,4,48000,2};
 std::vector<WaveformPeak> peaks;
 if(!AudioWaveform::generate(clip,2,peaks)||peaks.size()!=2)return 1;
 if(peaks[0].minimum!=-1.0f||peaks[0].maximum!=1.0f)return 2;
 if(std::fabs(peaks[0].rms-std::sqrt(0.625f))>0.0001f)return 3;
 if(peaks[1].minimum!=-0.5f||peaks[1].maximum!=0.5f)return 4;
 if(std::fabs(peaks[1].rms-0.35355339f)>0.0001f)return 5;
 auto previous=peaks;
 if(AudioWaveform::generate(clip,0,peaks)||peaks.size()!=previous.size())return 6;
 const float invalid[]={0.0f,NAN};
 if(AudioWaveform::generate({invalid,1,48000,2},1,peaks)||peaks.size()!=previous.size())return 7;
 if(AudioWaveform::generate({nullptr,0,48000,2},1,peaks))return 8;
 if(AudioWaveform::generate(clip,5,peaks))return 9;
 const float hot[]={2.0f,3.0f,-3.0f,-2.0f};
 if(!AudioWaveform::generate({hot,4,48000,1},2,peaks))return 10;
 if(peaks[0].minimum!=2.0f||peaks[0].maximum!=3.0f)return 11;
 if(peaks[1].minimum!=-3.0f||peaks[1].maximum!=-2.0f)return 12;
 return 0;
}
