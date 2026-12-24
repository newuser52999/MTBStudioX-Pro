#include "../Source/Core/dialogue_track.hpp"
int main(){
 using namespace mtb::audio;
 DialogueTrack track;
 if(!track.add({2,2000,4000,"Second line","en-AU",22})||
    !track.add({1,0,2500,"First line","en-AU",21})||
    !track.add({3,5000,6000,"Narration without voice","en",0}))return 1;
 if(track.size()!=3||track.cues()[0].id!=1||track.cues()[1].id!=2)return 2;
 if(track.add({1,7000,8000,"Duplicate","en",0})||
    track.add({4,9,9,"Zero duration","en",0})||
    track.add({5,0,1,"","en",0})||
    track.add({6,0,1,"Missing locale","",0})||
    track.add({7,0,86400001,"Too long","en",0}))return 3;
 auto at_start=track.active_subtitles(0);
 if(at_start.size()!=1||at_start[0]->id!=1)return 4;
 auto overlap=track.active_subtitles(2250);
 if(overlap.size()!=2||overlap[0]->id!=1||overlap[1]->id!=2)return 5;
 auto boundary=track.active_subtitles(2500);
 if(boundary.size()!=1||boundary[0]->id!=2)return 6;
 if(track.active_subtitles(4000).size()!=0)return 7;
 if(!track.find(2)||!track.remove(2)||track.remove(2)||track.find(2)||track.size()!=2)return 8;
 if(track.update({1,8,8,"Invalid","en",0})||track.find(1)->text!="First line")return 10;
 if(track.update({99,0,100,"Unknown","en",0}))return 11;
 if(!track.update({1,7000,8000,"Edited","en-AU",42})||
    track.size()!=2||track.cues()[0].id!=3||track.cues()[1].id!=1||
    track.find(1)->voice_asset_id!=42||!track.active_subtitles(0).empty()||
    track.active_subtitles(7500).size()!=1)return 12;
 track.clear();if(track.size()!=0||!track.active_subtitles(0).empty())return 9;
 return 0;
}
