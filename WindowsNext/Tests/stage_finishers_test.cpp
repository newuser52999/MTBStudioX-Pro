#include "../Source/Core/stage_finishers.hpp"
int main(){using namespace mtb::stage;StageFinishers finishers;StageEffects effects;if(!finishers.add(FinisherKind::Acid,10,20,1,.5)||!finishers.add(FinisherKind::Ice,0,0,2)||finishers.add(FinisherKind::Lava,0,0,-1))return 1;if(!finishers.activate(1,effects)||!finishers.active(1)||effects.size()!=16||finishers.activate(1,effects))return 2;
 for(int i=0;i<4;++i)if(!finishers.advance(.25))return 3;if(finishers.active(1)||finishers.activate(1,effects))return 4;
 for(int i=0;i<4;++i)if(!finishers.advance(.25))return 5;if(!finishers.activate(1,effects))return 6;
 if(!finishers.activate(2,effects)||!finishers.active(2)||finishers.remove(2))return 7;
 for(int i=0;i<8;++i)if(!finishers.advance(.25))return 8;if(finishers.active(2)||!finishers.remove(2)||finishers.remove(99)||finishers.advance(-1))return 9;return 0;}
