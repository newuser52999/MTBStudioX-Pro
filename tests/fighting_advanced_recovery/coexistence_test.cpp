#include "fighting_move_execution.hpp"
#include "mtb_fighting_engine.hpp"
#include <memory>
int main(){
 mtb::fighting::Move existing{};
 mtb::fighting::InputBuffer history;
 auto recovered=std::make_unique<mtb::fighting::advanced::World>();
 mtb::fighting::advanced::Id id;
 return existing.id==0&&history.size()==0&&recovered->create(1,mtb::fighting::advanced::Mode::TwoD,id)==mtb::fighting::advanced::Result::Ok?0:1;
}
