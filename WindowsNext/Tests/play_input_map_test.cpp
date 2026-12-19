// Keyboard and Xbox pad mapping for the platformer and Survival Horror play
// windows (play_input_map.hpp): dead zones, bad stick readings, the d-pad,
// a disconnected pad, restart on the rising edge only, and both games moving
// from mapped input.
#include "../Source/Core/play_input_map.hpp"
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <set>

namespace pi=mtb::play_input;
using mtb::input::GamepadState;
#define CHECK(n,cond) do{ if(!(cond)){std::printf("play input map check %d failed\n",n);return n;} }while(0)

struct Keys {
    std::set<int> down;
    Keys(std::initializer_list<int> held={}):down(held){}
    bool operator()(int code)const{return down.count(code)!=0;}
};
static GamepadState pad(double lx=0,double ly=0,std::uint32_t buttons=0){
    GamepadState s;s.lx=lx;s.ly=ly;s.buttons=buttons;s.connected=true;return s;
}

int main(){
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    const GamepadState none{};

    // Platformer keyboard.
    auto p=pi::platformer(Keys{'D'},none);
    CHECK(1,p.input.move==1&&!p.input.jump&&!p.restart);
    p=pi::platformer(Keys{'A','D'},none);
    CHECK(2,p.input.move==0);
    p=pi::platformer(Keys{pi::vk::space,'J','K','L','R'},none);
    CHECK(3,p.input.jump&&p.input.attack&&p.input.shield&&p.input.heal&&p.restart);
    p=pi::platformer(Keys{pi::vk::up},none);
    CHECK(4,p.input.jump);

    // A disconnected pad's buttons and stick are ignored.
    GamepadState ghost=pad(-1,0,pi::pad_button::a|pi::pad_button::start);ghost.connected=false;
    p=pi::platformer(Keys{'D'},ghost);
    CHECK(5,p.input.move==1&&!p.input.jump&&!p.restart);

    // Stick: dead zone keeps the keyboard, past it replaces it, clamped to 1.
    CHECK(6,pi::platformer(Keys{'D'},pad(.2)).input.move==1);
    CHECK(7,pi::platformer(Keys{'D'},pad(-.6)).input.move==-.6);
    CHECK(8,pi::platformer(Keys{},pad(3)).input.move==1);
    // A NaN or infinite stick counts as centred: keyboard still works, nothing non-finite out.
    CHECK(9,pi::platformer(Keys{'A'},pad(nan)).input.move==-1);
    CHECK(10,pi::platformer(Keys{},pad(nan)).input.move==0);
    CHECK(11,pi::platformer(Keys{},pad(-inf)).input.move==0);
    // D-pad beats the stick; both sides at once override the stick with neutral.
    CHECK(12,pi::platformer(Keys{},pad(-.9,0,pi::pad_button::dpad_right)).input.move==1);
    CHECK(13,pi::platformer(Keys{},pad(-.9,0,pi::pad_button::dpad_left|pi::pad_button::dpad_right)).input.move==0);
    p=pi::platformer(Keys{},pad(0,0,pi::pad_button::a|pi::pad_button::x|pi::pad_button::left_shoulder|pi::pad_button::right_shoulder|pi::pad_button::start));
    CHECK(14,p.input.jump&&p.input.attack&&p.input.shield&&p.input.heal&&p.restart);

    // Survival keyboard.
    auto s=pi::survival(Keys{'W','D',pi::vk::shift,'E',pi::vk::tab},none);
    CHECK(15,s.input.move_y==1&&s.input.move_x==1&&s.input.walk&&s.input.use&&s.input.swap_controls&&!s.restart);
    s=pi::survival(Keys{'S',pi::vk::left,'R'},none);
    CHECK(16,s.input.move_y==-1&&s.input.move_x==-1&&s.restart);
    s=pi::survival(Keys{'W','S'},none);
    CHECK(17,s.input.move_y==0);
    // Survival stick dead zone is 0.2 on each axis separately.
    s=pi::survival(Keys{'W'},pad(.5,.1));
    CHECK(18,s.input.move_x==.5&&s.input.move_y==1);
    s=pi::survival(Keys{'W'},pad(nan,inf));
    CHECK(19,s.input.move_x==0&&s.input.move_y==1);
    // The d-pad drives Survival too (it used to do nothing there).
    s=pi::survival(Keys{},pad(0,0,pi::pad_button::dpad_up));
    CHECK(20,s.input.move_y==1&&s.input.move_x==0);
    s=pi::survival(Keys{},pad(0,.8,pi::pad_button::dpad_down|pi::pad_button::dpad_left));
    CHECK(21,s.input.move_y==-1&&s.input.move_x==-1);
    s=pi::survival(Keys{},pad(0,0,pi::pad_button::a|pi::pad_button::b|pi::pad_button::y|pi::pad_button::start));
    CHECK(22,s.input.use&&s.input.walk&&s.input.swap_controls&&s.restart);

    // Restart fires once per press, again only after release.
    pi::Edge edge;
    CHECK(23,edge.pressed(true)&&!edge.pressed(true)&&!edge.pressed(true));
    CHECK(24,!edge.pressed(false)&&edge.pressed(true));

    // End to end: the Survival level accepts mapped input with a broken stick
    // and the player walks north from the d-pad.
    mtb::survival::SurvivalPlay survival;
    CHECK(25,survival.reset());
    const double y0=survival.player().y;
    for(int i=0;i<30;++i){
        const auto f=pi::survival(Keys{},pad(nan,nan,pi::pad_button::dpad_up));
        CHECK(26,survival.update(1.0/60,f.input));
    }
    CHECK(27,std::isfinite(survival.player().x)&&survival.player().y!=y0);

    // Platformer test level: d-pad right moves the player right on the ground.
    mtb::stage::StagePlay platformer;
    CHECK(28,platformer.reset());
    for(int i=0;i<60;++i)CHECK(29,platformer.update(1.0/60,{}));
    const double x0=platformer.player().x;
    for(int i=0;i<60;++i){
        const auto f=pi::platformer(Keys{},pad(nan,0,pi::pad_button::dpad_right));
        CHECK(30,platformer.update(1.0/60,f.input));
    }
    CHECK(31,platformer.player().x>x0+1);

    CHECK(32,pi::platformer(Keys{'D'},pad(0,0,pi::pad_button::dpad_left|pi::pad_button::dpad_right)).input.move==0);
    s=pi::survival(Keys{'W','D'},pad(.8,.8,pi::pad_button::dpad_left|pi::pad_button::dpad_right|pi::pad_button::dpad_up|pi::pad_button::dpad_down));
    CHECK(33,s.input.move_x==0&&s.input.move_y==0);
    s=pi::survival(Keys{},pad(.8,.8,pi::pad_button::dpad_left|pi::pad_button::dpad_right));
    CHECK(34,s.input.move_x==0&&s.input.move_y==.8);


    // FPS test level: keys, pad sticks and trigger, NaN sticks ignored.
    auto k=pi::fps(Keys{'W','A',pi::vk::shift,pi::vk::space,pi::vk::left_mouse,'R'},pad());
    CHECK(35,k.input.controller.move_forward==1&&k.input.controller.move_right==-1&&k.input.controller.sprint&&
             k.input.controller.jump&&k.input.fire&&k.input.reload&&!k.restart);
    CHECK(36,pi::fps(Keys{pi::vk::f5},pad()).restart&&pi::fps(Keys{pi::vk::control},pad()).input.fire);
    GamepadState look=pad(.1,.9,pi::pad_button::a|pi::pad_button::x);look.rx=-.7;look.ry=nan;look.rt=.6;
    k=pi::fps(Keys{'S'},look);
    CHECK(37,k.input.controller.move_right==0&&k.input.controller.move_forward==.9&&
             k.input.controller.stick_look_right==-.7&&k.input.controller.stick_look_up==0&&
             k.input.controller.jump&&k.input.fire&&k.input.reload);
    look.rt=nan;CHECK(38,!pi::fps(Keys{},look).input.fire);
    mtb::fps::FpsPlay fps_level;
    const double fz=fps_level.player().body.foot_position.z;
    for(int i=0;i<30;++i)CHECK(39,fps_level.update(1.0/60,pi::fps(Keys{},pad(nan,0,pi::pad_button::dpad_up)).input));
    CHECK(40,fps_level.player().body.foot_position.z>fz+0.5);

    std::printf("play input map test passed\n");
    return 0;
}
