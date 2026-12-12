#include "../Source/Core/button_gestures.hpp"
#include <vector>
using namespace mtb::input;
int main(){
 ButtonGestures detector;
 if(!detector.set_hold_threshold(200)||detector.set_hold_threshold(0)||detector.set_hold_threshold(60001))return 1;
 std::vector<ButtonEvent> events;
 auto collect=[&](ButtonEvent event){events.push_back(event);};
 if(!detector.update(0,4,100,collect)||events.size()!=1||events[0].gesture!=ButtonGesture::Pressed)return 2;
 detector.update(0,4,299,collect);
 if(events.size()!=1)return 3;
 detector.update(0,4,300,collect);
 detector.update(0,4,400,collect);
 if(events.size()!=2||events[1].gesture!=ButtonGesture::LongHold)return 4;
 detector.update(0,0,500,collect);
 if(events.size()!=3||events[2].gesture!=ButtonGesture::Released)return 5;
 detector.update(0,4,600,collect);
 if(events.size()!=4||events[3].gesture!=ButtonGesture::Pressed)return 6;
 detector.update(1,8,601,collect);
 if(events.size()!=5||events[4].player!=1)return 7;
 detector.reset(0);
 detector.update(0,0,700,collect);
 if(events.size()!=5)return 8;
 if(detector.update(4,1,800,collect))return 9;
 return 0;
}
