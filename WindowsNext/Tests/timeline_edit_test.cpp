#include "../Source/AppShell/timeline_edit.hpp"
#include <cassert>
// The project session's timeline calls, each a one-line forward to the same
// MediaTimeline the application uses, without the Windows parts of the session.
struct Session {
 mtb::sim_make::AssetCatalog assets;
 mtb::sim_make::MediaTimeline timeline;
 const mtb::sim_make::MediaTimeline& media_timeline()const{return timeline;}
 bool add_media_clip(const mtb::sim_make::MediaTimelineClip& c){return timeline.add(c,assets);}
 bool move_media_clip(std::uint64_t id,std::uint64_t start){return timeline.move(id,start,assets);}
 bool trim_media_clip(std::uint64_t id,std::uint64_t start,std::uint64_t in,std::uint64_t length){return timeline.trim(id,start,in,length,assets);}
 bool split_media_clip(std::uint64_t id,std::uint64_t at,std::uint64_t right){return timeline.split(id,at,right,assets);}
 bool remove_media_clip(std::uint64_t id){return timeline.remove(id);}
};
int main(){
 using namespace mtb::app::timeline_edit;
 using namespace mtb::sim_make;
 Session session;
 assert(session.assets.add({1,EngineId::Platformer,AssetKind::Audio,"Take","Assets/take.wav","",AssetState::Imported}));
 assert(session.assets.add({2,EngineId::Platformer,AssetKind::Audio,"Music","Assets/music.wav","",AssetState::Imported}));
 assert(session.add_media_clip({1,1,1,MediaClipKind::Audio,1000,0,10000,""}));
 assert(session.add_media_clip({2,1,2,MediaClipKind::Audio,20000,0,5000,""}));
 std::wstring why;

 // Times read the way an editor shows them.
 assert(time_text(0)==L"0:00.000"&&time_text(61250)==L"1:01.250"&&time_text(3723004)==L"1:02:03.004");
 assert(describe(*session.media_timeline().find(1)).find(L"Audio")!=std::wstring::npos);
 assert(next_clip_id(session.media_timeline())==3);

 // Splitting at the playhead leaves two clips that play the same sound.
 assert(!apply(session,Edit::Split,1,500,why)&&why.find(L"inside")!=std::wstring::npos);
 assert(!apply(session,Edit::Split,1,11000,why)); // the end is not inside
 assert(apply(session,Edit::Split,1,4000,why));
 const auto* left=session.media_timeline().find(1);
 const auto* right=session.media_timeline().find(3);
 assert(left&&right&&left->duration_ms==3000&&right->start_ms==4000&&right->source_in_ms==3000&&right->duration_ms==7000);

 // Trimming the start moves where the clip begins in its source too.
 assert(apply(session,Edit::TrimStart,3,6000,why));
 right=session.media_timeline().find(3);
 assert(right->start_ms==6000&&right->source_in_ms==5000&&right->duration_ms==5000&&right->end_ms()==11000);
 // Trimming the end keeps the start.
 assert(apply(session,Edit::TrimEnd,3,9000,why));
 right=session.media_timeline().find(3);
 assert(right->start_ms==6000&&right->duration_ms==3000&&right->source_in_ms==5000);
 assert(!apply(session,Edit::TrimEnd,3,9000,why)); // the end itself is no longer inside

 // Moving keeps the clip's length and its place in the source.
 assert(apply(session,Edit::MoveHere,3,30000,why));
 right=session.media_timeline().find(3);
 assert(right->start_ms==30000&&right->duration_ms==3000&&right->source_in_ms==5000);
 assert(!apply(session,Edit::MoveHere,3,30000,why)&&why.find(L"already")!=std::wstring::npos);
 assert(!apply(session,Edit::MoveHere,3,24ull*3600000,why)); // past the 24-hour limit
 assert(session.media_timeline().find(3)->start_ms==30000);

 // Removing, and edits on a clip that is not there.
 assert(apply(session,Edit::Remove,2,0,why)&&!session.media_timeline().find(2));
 assert(!apply(session,Edit::Remove,2,0,why)&&why.find(L"Choose a clip")==0);
 assert(!apply(session,Edit::Split,99,5000,why));
 for(auto edit:{Edit::Split,Edit::MoveHere,Edit::TrimStart,Edit::TrimEnd,Edit::Remove})
  assert(std::wstring(edit_name(edit)).size()>3);
 assert(session.media_timeline().size()==2);
}
