#include "../Source/Core/stage_effects.hpp"
#include <cstdio>
int main(){using namespace mtb::stage;auto fail=[](int n,size_t size){std::fprintf(stderr,"stage effects regression failed at check %d size=%zu\\n",n,size);return n;};StageEffects fx;
 if(!fx.spawn(EffectKind::Smoke,1,0,0,10,0,1)||!fx.advance(.1)||fx.size()!=1||fx.all()[0].x<.99||fx.all()[0].x>1.01)return fail(1,fx.size());
 if(!fx.burst(EffectKind::Sparks,2,0,0,8,100,1)||fx.size()!=9)return fail(2,fx.size());
 InteractiveObject object;object.visual.id=7;object.visual.bounds={0,0,10,10};if(!fx.emit_destruction(object,12)||fx.size()!=21)return fail(3,fx.size());
 InteractiveStage stage;InteractiveObject crate;crate.visual.id=77;crate.visual.bounds={0,0,10,10};crate.kind=ObjectKind::Destructible;crate.health=5;
 if(!stage.add(crate)||!fx.damage_and_emit(stage,77,5)||stage.find(77)->enabled||fx.size()!=33)return fail(4,fx.size());
 if(fx.set_capacity(10)||fx.advance(-1)||fx.spawn(EffectKind::Fire,0,0,0,0,0,-1))return fail(5,fx.size());
 for(int i=0;i<4;++i)if(!fx.advance(.25,0))return fail(6,fx.size());if(fx.size()!=24)return fail(7,fx.size());
 if(!fx.advance(.25,0)||fx.size()!=0)return fail(8,fx.size());
 StageEffects limited;if(!limited.set_capacity(8)||limited.burst(EffectKind::Debris,1,0,0,9,1,1)||limited.size()!=0)return fail(9,limited.size());return 0;}
