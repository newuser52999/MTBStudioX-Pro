#include "../Source/Core/sim_make_asset_browser.hpp"
#include <limits>
#include <string>
#include <vector>

using namespace mtb::sim_make;

// Full-sort reference for the original search contract.
static std::string folded(std::string value){
 std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
 return value;
}
static AssetBrowserPage reference(const AssetCatalog& catalog,const AssetBrowserQuery& q){
 AssetBrowserPage page;page.offset=q.offset;page.limit=std::min<std::size_t>(q.limit,1000);
 if(!page.limit)return page;
 const auto needle=folded(q.text);
 std::vector<const AssetRecord*> matches;
 for(const auto& r:catalog.records()){
  if(q.filter_engine&&r.engine!=q.engine)continue;
  if(q.filter_kind&&r.kind!=q.kind)continue;
  if(q.filter_state&&r.state!=q.state)continue;
  if(!needle.empty()&&folded(r.logical_name).find(needle)==std::string::npos&&
     folded(r.relative_source).find(needle)==std::string::npos&&
     folded(r.content_hash).find(needle)==std::string::npos)continue;
  matches.push_back(&r);
 }
 const auto by_name=[](auto a,auto b){auto an=folded(a->logical_name),bn=folded(b->logical_name);return an==bn?a->id<b->id:an<bn;};
 switch(q.sort){
  case AssetSort::NameAscending:std::sort(matches.begin(),matches.end(),by_name);break;
  case AssetSort::NameDescending:std::sort(matches.begin(),matches.end(),[&](auto a,auto b){return by_name(b,a);});break;
  case AssetSort::IdAscending:std::sort(matches.begin(),matches.end(),[](auto a,auto b){return a->id<b->id;});break;
  case AssetSort::IdDescending:std::sort(matches.begin(),matches.end(),[](auto a,auto b){return a->id>b->id;});break;
 }
 page.total=matches.size();
 if(q.offset>=matches.size())return page;
 const auto count=std::min(matches.size()-q.offset,page.limit);
 auto first=matches.begin()+static_cast<std::ptrdiff_t>(q.offset);
 page.items.assign(first,first+static_cast<std::ptrdiff_t>(count));
 return page;
}
int main(){
 using namespace mtb::sim_make;
 AssetCatalog catalog;
 if(!catalog.add({1,EngineId::Fighting,AssetKind::Character,"Hero","Characters/hero.glb","abc",AssetState::Imported})||
    !catalog.add({2,EngineId::Fighting,AssetKind::Animation,"Hero Run","Animations/run.atlas","def",AssetState::Pending})||
    !catalog.add({3,EngineId::Platformer,AssetKind::Stage,"Forest","Stages/forest.stage","ghi",AssetState::Imported})||
    !catalog.add({4,EngineId::TransportTycoon,AssetKind::Vehicle,"Bus","Vehicles/bus.glb","jkl",AssetState::Failed}))return 1;
 AssetBrowser browser;AssetBrowserQuery q;
 auto all=browser.search(catalog,q);
 if(all.total!=4||all.items.size()!=4||all.items[0]->logical_name!="Bus")return 2;
 q.text="HERO";
 auto text=browser.search(catalog,q);
 if(text.total!=2||text.items[0]->id!=1||text.items[1]->id!=2)return 3;
 q.filter_engine=true;q.engine=EngineId::Fighting;q.filter_kind=true;q.kind=AssetKind::Character;
 auto filtered=browser.search(catalog,q);
 if(filtered.total!=1||filtered.items[0]->id!=1)return 4;
 q.text="";q.filter_kind=false;q.filter_state=true;q.state=AssetState::Pending;
 auto pending=browser.search(catalog,q);
 if(pending.total!=1||pending.items[0]->id!=2)return 5;
 q.filter_engine=false;q.filter_state=false;q.sort=AssetSort::IdDescending;q.limit=2;
 auto page1=browser.search(catalog,q);
 if(page1.total!=4||page1.items.size()!=2||page1.items[0]->id!=4||!page1.has_more())return 6;
 q.offset=2;auto page2=browser.search(catalog,q);
 if(page2.items.size()!=2||page2.items[0]->id!=2||page2.has_more())return 7;
 q.offset=99;auto empty=browser.search(catalog,q);
 if(empty.total!=4||!empty.items.empty())return 8;
 q.offset=0;q.limit=0;if(!browser.search(catalog,q).items.empty())return 9;
 q.limit=5000;auto capped=browser.search(catalog,q);
 if(capped.limit!=1000||capped.items.size()!=4)return 10;
 q.sort=static_cast<AssetSort>(255); // invalid enum must be handled safely
 auto invalid=browser.search(catalog,q);
 if(invalid.total!=4||invalid.items.size()!=4)return 11;
 // Larger fixture with case ties, shared prefixes, byte values above ASCII,
 // non-monotonic IDs, text in paths/hashes and all filter combinations.
 AssetCatalog large;
 for(std::uint64_t i=0;i<1500;++i){
  const auto id=(i*997)%1500+1;
  std::string name=(i%2==0?"Long Asset Shared Prefix ":"LONG ASSET SHARED PREFIX ")+std::to_string(i%37);
  if(i%11==0)name+="\xc3\xa9";
  if(!large.add({id,static_cast<EngineId>(i%4),static_cast<AssetKind>(i%12),name,
       "Assets/Path"+std::to_string(i%17)+"/asset"+std::to_string(id),i%3==0?"hashMATCH":"hash_other",
       static_cast<AssetState>(i%3)}))return 12;
 }
 for(auto sort:{AssetSort::NameAscending,AssetSort::NameDescending,AssetSort::IdAscending,
                AssetSort::IdDescending,static_cast<AssetSort>(255)}){
  for(const char* needle:{"","ASSET","path5","HASHmatch","not-present"}){
   for(unsigned filters=0;filters<8;++filters){
    for(std::size_t offset:{std::size_t(0),std::size_t(1),std::size_t(50),std::size_t(1499),std::numeric_limits<std::size_t>::max()}){
     for(std::size_t limit:{std::size_t(0),std::size_t(1),std::size_t(25),std::size_t(1000),std::size_t(5000)}){
      AssetBrowserQuery query;query.sort=sort;query.text=needle;query.offset=offset;query.limit=limit;
      query.filter_engine=(filters&1)!=0;query.engine=EngineId::Fighting;
      query.filter_kind=(filters&2)!=0;query.kind=AssetKind::Character;
      query.filter_state=(filters&4)!=0;query.state=AssetState::Imported;
      const auto actual=browser.search(large,query),expected=reference(large,query);
      if(actual.total!=expected.total||actual.offset!=expected.offset||
         actual.limit!=expected.limit||actual.items!=expected.items||
         actual.has_more()!=expected.has_more())return 13;
     }
    }
   }
  }
 }
 return 0;
}
