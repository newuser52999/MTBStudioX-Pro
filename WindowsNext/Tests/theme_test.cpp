#include "../Source/AppShell/theme.hpp"
#include <cassert>
#include <algorithm>
#include <cmath>
namespace {
// How light a colour is, the way the eye sees it.
double brightness(const mtb::app::theme::Colour& c){
 return (0.2126*c.r+0.7152*c.g+0.0722*c.b)/255.0;
}
double contrast(const mtb::app::theme::Colour& a,const mtb::app::theme::Colour& b){
 const double x=brightness(a),y=brightness(b);
 return (std::max(x,y)+0.05)/(std::min(x,y)+0.05);
}
}
int main(){
 using namespace mtb::app::theme;
 // A dark window with light text that can be read on it.
 assert(brightness(window)<0.15&&brightness(panel)<0.2&&brightness(field)<0.15);
 assert(brightness(text)>0.8);
 assert(contrast(text,window)>7.0&&contrast(text,panel)>7.0&&contrast(text,field)>7.0);
 assert(contrast(muted,panel)>4.5);
 assert(contrast(accent,window)>4.5);

 // Every button state is readable, and each looks different from the rest.
 const ButtonColours states[]={button_colours(true,false,false,false),
                               button_colours(true,false,true,false),
                               button_colours(true,false,false,true),
                               button_colours(true,true,false,false),
                               button_colours(false,false,false,false)};
 for(const auto& state:states)assert(contrast(state.label,state.face)>4.0); // readable in every state
 for(unsigned i=0;i<5;++i)for(unsigned j=i+1;j<5;++j){
  const auto& a=states[i];const auto& b=states[j];
  const bool same=a.face.r==b.face.r&&a.face.g==b.face.g&&a.face.b==b.face.b&&
                  a.border.r==b.border.r&&a.border.g==b.border.g&&a.border.b==b.border.b&&
                  a.label.r==b.label.r&&a.label.g==b.label.g&&a.label.b==b.label.b;
  assert(!same);
 }
 // A button that cannot be pressed looks it, without becoming unreadable.
 const auto off=button_colours(false,false,false,false);
 assert(brightness(off.label)<brightness(text)&&contrast(off.label,off.face)>3.0);
 // Pressing is shown by the accent, not by the label going dark.
 const auto down=button_colours(true,true,false,false);
 assert(brightness(down.face)<brightness(button_colours(true,false,false,false).face));
}
