#include "../Source/Core/media_timeline.hpp"
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Video","Media/scene.mp4","v",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Audio,"Music","Media/music.wav","a",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Video,1000,200,4000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Audio,6000,0,2000,{}},assets))return 2;
 if(!timeline.move(10,500,assets)||timeline.find(10)->start_ms!=500||timeline.clips()[0].id!=10)return 3;
 if(timeline.move(10,24ull*60ull*60ull*1000ull,assets)||timeline.find(10)->start_ms!=500)return 4;
 if(!timeline.trim(10,750,400,2500,assets))return 5;
 auto* clip=timeline.find(10);
 if(!clip||clip->start_ms!=750||clip->source_in_ms!=400||clip->duration_ms!=2500)return 6;
 if(timeline.trim(10,0,0,0,assets)||timeline.find(10)->duration_ms!=2500)return 7;
 if(!timeline.split(10,1750,12,assets)||timeline.size()!=3)return 8;
 const auto* left=timeline.find(10);const auto* right=timeline.find(12);
 if(!left||!right||left->duration_ms!=1000||left->end_ms()!=1750||
    right->start_ms!=1750||right->source_in_ms!=1400||right->duration_ms!=1500)return 9;
 if(timeline.split(10,1750,13,assets)||timeline.size()!=3)return 10;
 if(timeline.split(10,750,13,assets)||timeline.split(10,1750,10,assets))return 11;
 if(!timeline.remove(12)||timeline.find(12)||timeline.size()!=2)return 12;
 if(!timeline.move(11,100,assets)||timeline.clips()[0].id!=11)return 13;
 return 0;
}
