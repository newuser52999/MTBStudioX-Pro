#include "../Source/Core/hybrid_input_router.hpp"
#include <array>
#include <cmath>
#include <limits>
int main(){
 using namespace mtb;
 hybrid::HybridInputRouter router;
 std::array<input::GamepadState,4> states{};
 std::array<hybrid::PlayerActions,4> actions{};
 states[0]={0.8,-0.7,0.3,-0.4,0,0,0x1000|0x4000,true};
 states[1].connected=true;states[1].lx=0.1;states[1].buttons=0x8000;
 states[2].connected=true;states[2].buttons=0x2000;
 states[3].connected=true;states[3].buttons=0x1000;
 if(!router.route(sim_make::EngineId::Fighting,4,states,actions))return 1;
 if(!actions[0].connected||actions[0].move_x<0.79||actions[0].move_y> -0.69||!actions[0].primary||!actions[0].jump||!actions[0].interact)return 2;
 if(actions[1].move_x!=0||!actions[1].menu)return 3;
 if(!actions[2].secondary||!actions[3].primary)return 4;
 if(router.route(sim_make::EngineId::Platformer,4,states,actions))return 5;
 if(!router.route(sim_make::EngineId::Platformer,1,states,actions))return 6;
 if(actions[1].connected||actions[2].connected||actions[3].connected)return 7;
 states[0].lx=std::numeric_limits<double>::quiet_NaN();
 if(router.route(sim_make::EngineId::SurvivalHorror,1,states,actions))return 8;
 hybrid::HybridInputMap bad;bad.deadzone=1;
 if(router.configure(bad))return 9;
 states[0].lx=0.8;
 if(!router.route(sim_make::EngineId::TransportTycoon,1,states,actions))return 10;
 if(router.route(static_cast<sim_make::EngineId>(99),1,states,actions))return 11;
 return 0;
}
