// Survival Horror stick: one round dead zone, not one per axis.
// play_input::survival used to zero each stick axis under 0.2 on its own
// before ControlPolicy, so in modern controls pushing nearly straight up
// could not lean left or right (a cross-shaped dead zone) and a small
// diagonal push did nothing at all. Fails on the old header (checks 1-4, 8).
#include "../Source/Core/play_input_map.hpp"
#include "../Source/Core/survival_controls.hpp"
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <set>

namespace pi=mtb::play_input;
using mtb::input::GamepadState;
using namespace mtb::survival;
#define CHECK(n,cond) do{ if(!(cond)){std::printf("survival stick radial check %d failed: %s\n",n,#cond);return n;} }while(0)

struct Keys {
    std::set<int> down;
    Keys(std::initializer_list<int> held={}):down(held){}
    bool operator()(int code)const{return down.count(code)!=0;}
};
static GamepadState pad(double lx,double ly,std::uint32_t buttons=0){
    GamepadState s;s.lx=lx;s.ly=ly;s.buttons=buttons;s.connected=true;return s;
}
static bool near(double a,double b,double eps=1e-9){return std::abs(a-b)<eps;}

int main(){
    const double nan=std::numeric_limits<double>::quiet_NaN();
    // Nearly straight up with a slight lean: both axes reach the game.
    auto s=pi::survival(Keys{},pad(.15,.95));
    CHECK(1,near(s.input.move_x,.15)&&near(s.input.move_y,.95));
    // In modern controls that is a walk slightly right of straight ahead.
    ControlPolicy modern;ControlOutput o;
    CHECK(2,modern.select(ControlStyle::Modern));
    ControlInput c;c.move_x=s.input.move_x;c.move_y=s.input.move_y;
    CHECK(3,modern.translate(c,0,0,o)&&o.move_x>0.1&&o.move_y>0.9&&o.speed>3);
    // A small diagonal push past the round zone moves; it used to be nothing.
    s=pi::survival(Keys{},pad(.17,-.17));
    CHECK(4,near(s.input.move_x,.17)&&near(s.input.move_y,-.17));
    // Drift inside the round zone is still centred and leaves the keys alone.
    s=pi::survival(Keys{'W'},pad(.18,.05));
    CHECK(5,s.input.move_x==0&&s.input.move_y==1);
    s=pi::survival(Keys{},pad(-.12,.12));
    CHECK(6,s.input.move_x==0&&s.input.move_y==0);
    // A held key gives way only to a clear push on its own axis.
    s=pi::survival(Keys{'W'},pad(.5,.1));
    CHECK(7,near(s.input.move_x,.5)&&s.input.move_y==1);
    s=pi::survival(Keys{'W'},pad(.1,-.6));
    CHECK(8,near(s.input.move_x,.1)&&near(s.input.move_y,-.6));
    // A bad axis is centred; the other still works. Over-range is clamped.
    s=pi::survival(Keys{},pad(nan,.9));
    CHECK(9,s.input.move_x==0&&near(s.input.move_y,.9));
    s=pi::survival(Keys{},pad(3,-0.0));
    CHECK(10,s.input.move_x==1&&s.input.move_y==0);
    // The d-pad still wins over the stick.
    s=pi::survival(Keys{},pad(.15,.95,pi::pad_button::dpad_down));
    CHECK(11,near(s.input.move_x,.15)&&s.input.move_y==-1);
    // Disconnected pad: keys only.
    GamepadState off=pad(.9,.9);off.connected=false;
    s=pi::survival(Keys{'D'},off);
    CHECK(12,s.input.move_x==1&&s.input.move_y==0);

    // End to end in the test level, modern controls: the lean moves the
    // player sideways as well as forward.
    SurvivalPlay play;
    CHECK(13,play.reset());
    SurvivalInput swap;swap.swap_controls=true;
    CHECK(14,play.update(1.0/60,swap)&&play.style()==ControlStyle::Modern);
    CHECK(15,play.update(1.0/60,SurvivalInput{}));
    const double x0=play.player().x,y0=play.player().y;
    for(int i=0;i<20;++i)CHECK(16,play.update(1.0/60,pi::survival(Keys{},pad(.15,.95)).input));
    const double dx=play.player().x-x0,dy=play.player().y-y0;
    CHECK(17,std::isfinite(dx)&&std::isfinite(dy)&&std::abs(dx)>0.01&&std::abs(dy)>0.1);
    std::puts("survival stick radial test passed");
    return 0;
}
