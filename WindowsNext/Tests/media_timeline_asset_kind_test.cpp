#include "../Source/Core/media_timeline.hpp"
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Platformer,AssetKind::Video,"Clip","Assets/Video/clip.mp4","hash",AssetState::Imported}))return 1;
 if(!assets.add({2,EngineId::Platformer,AssetKind::Image,"Still","Assets/Images/still.jpg","hash",AssetState::Imported}))return 2;
 if(!assets.add({3,EngineId::Platformer,AssetKind::FrameSequence,"Frames","WorkingData/Frames/seq","hash",AssetState::Imported}))return 3;
 if(!assets.add({4,EngineId::Platformer,AssetKind::Audio,"Sound","Assets/Audio/sound.wav","hash",AssetState::Imported}))return 4;
 MediaTimeline timeline;
 if(!timeline.add({1,1,1,MediaClipKind::Video,0,0,1000,{}},assets))return 5;
 if(!timeline.add({2,1,2,MediaClipKind::Image,1000,0,1000,{}},assets))return 6;
 if(!timeline.add({3,1,3,MediaClipKind::Image,2000,0,1000,{}},assets))return 7;
 if(!timeline.add({4,1,4,MediaClipKind::Audio,3000,0,1000,{}},assets))return 8;
 if(timeline.add({5,1,2,MediaClipKind::Video,4000,0,1000,{}},assets))return 9;
 if(timeline.add({6,1,1,MediaClipKind::Image,5000,0,1000,{}},assets))return 10;
 if(timeline.add({7,1,4,MediaClipKind::Image,6000,0,1000,{}},assets))return 11;
 if(timeline.size()!=4U)return 12;
 // What the app imported before Image and Video kinds existed still plays.
 if(!assets.add({5,EngineId::Platformer,AssetKind::Animation,"Old MP4","MTB-Video-5-1.mp4","hash",AssetState::Imported})||
    !assets.add({6,EngineId::Platformer,AssetKind::Background,"Old PNG","Assets/sky.png","hash",AssetState::Imported}))return 13;
 if(!timeline.add({8,1,5,MediaClipKind::Video,7000,0,1000,{}},assets)||
    !timeline.add({9,1,6,MediaClipKind::Image,8000,0,1000,{}},assets))return 14;
 if(timeline.add({10,1,5,MediaClipKind::Image,9000,0,1000,{}},assets)||
    timeline.add({11,1,6,MediaClipKind::Video,9000,0,1000,{}},assets))return 15;
 return 0;
}