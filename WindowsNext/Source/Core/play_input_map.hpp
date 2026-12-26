#pragma once
// Keyboard and Xbox pad to game input for the two play windows (platformer
// StagePlay and Survival Horror). Kept free of <windows.h> so the mapping can be
// tested anywhere: the window passes a "is this virtual key down" callable and
// the pad state it read through XInput.
//
// Pad rules shared by both modes:
//  - A stick past the dead zone replaces the keyboard axis (Survival: one
//    round zone, see survival()); a d-pad press
//    replaces both (it is the most deliberate input).
//  - A stick reading that is not a finite number counts as centred, so the
//    keyboard keeps working and nothing NaN reaches the game.
//  - Stick values are clamped to [-1, 1].
#include "button_gestures.hpp"
#include "gamepad_mapping.hpp"
#include "stage_play.hpp"
#include "survival_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::play_input {

// Windows virtual-key codes used by the play windows (same values as winuser.h).
namespace vk {
inline constexpr int tab=0x09,escape=0x1B,shift=0x10,space=0x20,left=0x25,up=0x26,right=0x27,down=0x28;
}
// XINPUT_GAMEPAD_* button bits.
namespace pad_button {
inline constexpr std::uint32_t dpad_up=0x0001,dpad_down=0x0002,dpad_left=0x0004,dpad_right=0x0008,
    start=0x0010,back=0x0020,left_shoulder=0x0100,right_shoulder=0x0200,a=0x1000,b=0x2000,x=0x4000,y=0x8000;
}
inline constexpr double platformer_dead_zone=.25,survival_dead_zone=.2;

// A usable stick value, or 0 when the reading is inside the dead zone or bad.
inline double stick(double value,double dead_zone){
    if(!std::isfinite(value))return 0;
    const double v=std::clamp(value,-1.0,1.0);
    return std::abs(v)>dead_zone?v:0;
}
// -1, 0 or +1 from a pair of opposing d-pad bits; 0 when both or neither are held.
inline int dpad_axis(std::uint32_t buttons,std::uint32_t negative,std::uint32_t positive){
    const bool n=(buttons&negative)!=0,p=(buttons&positive)!=0;
    return n==p?0:(p?1:-1);
}
// Rising edge of a held button, for restart.
struct Edge {
    bool held=false;
    bool pressed(bool now){const bool rising=now&&!held;held=now;return rising;}
};

// Closing a play window without the mouse: a press of Esc, or holding the pad's
// Back (View) button for half a second. A quick tap of Back does nothing, so a
// player reaching for Start does not lose the level. Feed it every tick, with
// nothing held while the window is in the background.
class ExitGesture {
    mtb::input::ButtonGestures pad_;
    Edge escape_;
public:
    ExitGesture(){pad_.set_hold_threshold(500);}
    template<class KeyDown>
    bool update(KeyDown&& down,const mtb::input::GamepadState& pad,std::uint64_t now_ms){
        const bool esc=escape_.pressed(down(vk::escape));
        bool held=false;
        pad_.update(0,pad.connected?(pad.buttons&pad_button::back):0u,now_ms,
            [&](const mtb::input::ButtonEvent& e){
                if(e.gesture==mtb::input::ButtonGesture::LongHold&&e.button==pad_button::back)held=true;
            });
        return esc||held;
    }
    // A window opened again: an Esc still held from before must be let go and
    // pressed again before it closes anything.
    void reset(){pad_.reset(0);escape_=Edge{};escape_.held=true;}
};

struct PlatformerFrame { mtb::stage::PlayInput input; bool restart=false; };
template<class KeyDown>
PlatformerFrame platformer(KeyDown&& down,const mtb::input::GamepadState& pad){
    PlatformerFrame f;
    auto& in=f.input;
    in.move=(down('D')||down(vk::right)?1.0:0.0)-(down('A')||down(vk::left)?1.0:0.0);
    in.jump=down(vk::space)||down('W')||down(vk::up);
    in.attack=down('J');
    in.shield=down('K');
    in.heal=down('L');
    f.restart=down('R');
    if(pad.connected){
        if(const double s=stick(pad.lx,platformer_dead_zone);s!=0)in.move=s;
        if(const int d=dpad_axis(pad.buttons,pad_button::dpad_left,pad_button::dpad_right);d!=0)in.move=d;
        in.jump=in.jump||(pad.buttons&pad_button::a)!=0;
        in.attack=in.attack||(pad.buttons&pad_button::x)!=0;
        in.shield=in.shield||(pad.buttons&pad_button::left_shoulder)!=0;
        in.heal=in.heal||(pad.buttons&pad_button::right_shoulder)!=0;
        f.restart=f.restart||(pad.buttons&pad_button::start)!=0;
    }
    return f;
}

struct SurvivalFrame { mtb::survival::SurvivalInput input; bool restart=false; };
template<class KeyDown>
SurvivalFrame survival(KeyDown&& down,const mtb::input::GamepadState& pad){
    SurvivalFrame f;
    auto& in=f.input;
    in.move_y=(down('W')||down(vk::up)?1.0:0.0)-(down('S')||down(vk::down)?1.0:0.0);
    in.move_x=(down('D')||down(vk::right)?1.0:0.0)-(down('A')||down(vk::left)?1.0:0.0);
    in.walk=down(vk::shift);
    in.use=down('E');
    in.swap_controls=down(vk::tab);
    f.restart=down('R');
    if(pad.connected){
        // The stick is judged as one round dead zone, not one per axis: a
        // per-axis cut made a cross where pushing nearly straight up could
        // not lean left or right in modern controls, and a small diagonal
        // push did nothing. Once off centre, an axis whose key is up takes
        // the stick value as it is (ControlPolicy shapes it); a held key
        // gives way only to a clear push on its own axis.
        const double sx=stick(pad.lx,0),sy=stick(pad.ly,0);
        if(std::hypot(sx,sy)>survival_dead_zone){
            if(in.move_x==0||std::abs(sx)>survival_dead_zone)in.move_x=sx;
            if(in.move_y==0||std::abs(sy)>survival_dead_zone)in.move_y=sy;
        }
        // The d-pad moves too: up/down walk, left/right turn (tank) or strafe (modern).
        if(const int d=dpad_axis(pad.buttons,pad_button::dpad_left,pad_button::dpad_right);d!=0)in.move_x=d;
        if(const int d=dpad_axis(pad.buttons,pad_button::dpad_down,pad_button::dpad_up);d!=0)in.move_y=d;
        in.use=in.use||(pad.buttons&pad_button::a)!=0;
        in.walk=in.walk||(pad.buttons&pad_button::b)!=0;
        in.swap_controls=in.swap_controls||(pad.buttons&pad_button::y)!=0;
        f.restart=f.restart||(pad.buttons&pad_button::start)!=0;
    }
    return f;
}

}
