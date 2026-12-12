#include "../Source/Core/fighting_roster_assets.hpp"
int main(){
 using namespace mtb;
 fighting::RosterAssets a;fighting::TeamElimination r;r.reset(fighting::TeamSize::Trio);
 sim_make::AssetCatalog catalog;
 if(!catalog.add({10,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,"Fighter A","Characters/a.glb","hash-a",sim_make::AssetState::Imported})||
    !catalog.add({11,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,"Fighter B","Characters/b.glb","hash-b",sim_make::AssetState::Pending})||
    !catalog.add({12,sim_make::EngineId::Platformer,sim_make::AssetKind::Character,"Wrong engine","Characters/c.glb","hash-c",sim_make::AssetState::Imported})||
    !catalog.add({13,sim_make::EngineId::Fighting,sim_make::AssetKind::Stage,"Wrong kind","Stages/a.glb","hash-d",sim_make::AssetState::Imported})||
    !catalog.add({14,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,"Fighter B","Characters/b.glb","hash-e",sim_make::AssetState::Imported}))return 1;
 if(!a.assign(1,0,10,catalog)||!a.assign(1,1,14,catalog)||a.assign(1,2,11,catalog)||
    a.assign(1,3,12,catalog)||a.assign(1,4,13,catalog)||a.assign(3,0,10,catalog)||
    a.active_asset(r,1)!=10)return 2;
 r.eliminate(1);
 if(a.active_asset(r,1)!=14)return 3;
 if(a.asset(1,0)!=10||a.asset(1,1)!=14)return 4;
 return 0;
}
