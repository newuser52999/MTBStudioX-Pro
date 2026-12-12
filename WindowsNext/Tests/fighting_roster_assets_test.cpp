#include "../Source/Core/fighting_roster_assets.hpp"
int main(){using namespace mtb::fighting;RosterAssets a;TeamElimination r;r.reset(TeamSize::Trio);if(!a.assign(1,0,10)||!a.assign(1,1,20)||a.assign(3,0,1)||a.active_asset(r,1)!=10)return 1;r.eliminate(1);if(a.active_asset(r,1)!=20)return 2;return 0;}
