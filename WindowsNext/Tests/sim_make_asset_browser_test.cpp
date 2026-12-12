#include "../Source/Core/sim_make_asset_browser.hpp"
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
 return 0;
}
