#include "../Source/Core/platformer_abilities.hpp"
int main(){
 using namespace mtb::platformer;
 AbilitySystem abilities;AbilityState state;AbilityEvent event;
 state.health=50;state.max_mana=200;state.mana=200;
 if(!abilities.cast(state,AbilityKind::Heal,0,0,event)||state.health!=75||state.mana!=180)return 1;
 if(abilities.cast(state,AbilityKind::Heal,0,0,event))return 2;
 if(!abilities.advance(state,.25)||!abilities.cast(state,AbilityKind::Projectile,3,4,event)||event.x!=3||event.y!=4)return 3;
 if(!abilities.cast(state,AbilityKind::Shield,0,0,event)||state.shield_seconds!=3)return 4;
 if(!abilities.advance(state,.25)||state.shield_seconds!=2.75)return 5;
 if(!abilities.cast(state,AbilityKind::Blink,12,18,event)||state.x!=12||state.y!=18)return 6;
 if(!abilities.cast(state,AbilityKind::Transform,2,0,event)||state.form!=2||event.form!=2)return 7;
 if(!abilities.cast(state,AbilityKind::Summon,0,0,event)||state.summons!=1)return 8;
 if(abilities.configure(AbilityKind::Heal,{-1,1,0,1})||abilities.advance(state,-1))return 9;
 state.mana=0;if(abilities.cast(state,AbilityKind::Shield,0,0,event))return 10;
 return 0;
}
