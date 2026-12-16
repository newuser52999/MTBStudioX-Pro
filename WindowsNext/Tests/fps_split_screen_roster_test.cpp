#include "../Source/Core/fps_split_screen_roster.hpp"

#include <cstdlib>
#include <iostream>

using namespace mtb::fps;
static void require(bool ok,const char* message){
    if(!ok){std::cerr<<message<<'\n';std::exit(1);}
}
static bool overlap(const ViewportRect& a,const ViewportRect& b) {
    return a.x<b.x+b.width&&b.x<a.x+a.width&&
           a.y<b.y+b.height&&b.y<a.y+a.height;
}
static bool valid(const LocalViewportLayout& layout,std::uint32_t w,std::uint32_t h) {
    std::uint64_t area=0;
    for(std::size_t i=0;i<layout.count;++i){
        const auto& v=layout.viewports[i];
        if(v.player_id==0||v.width==0||v.height==0||v.x>w||v.y>h||
           v.width>w-v.x||v.height>h-v.y)return false;
        area+=static_cast<std::uint64_t>(v.width)*v.height;
        for(std::size_t j=0;j<i;++j)if(overlap(v,layout.viewports[j])||
            v.player_id==layout.viewports[j].player_id)return false;
    }
    return area==(layout.count?static_cast<std::uint64_t>(w)*h:0U);
}
int main(){
    SplitScreenRoster roster;
    LocalViewportLayout layout;
    require(!roster.join(1,10,0)&&!roster.local_viewports(1920,1080,TwoPlayerLayout::Stacked,layout),
            "unconfigured");
    require(roster.configure({10,2,4,true}),"configure two local and remote");
    require(roster.join(2,10,1)&&roster.join(1,10,0)&&roster.join(3,20,0)&&roster.join(4,20,1),
            "two local and two remote");
    require(roster.reserved_count()==4&&roster.local_reserved_count()==2,"counts");
    require(!roster.join(5,30,0)&&!roster.join(3,30,0),"capacity and duplicate");
    require(roster.local_viewports(1921,1081,TwoPlayerLayout::SideBySide,layout)&&
            layout.count==2&&layout.viewports[0].player_id==1&&layout.viewports[1].player_id==2&&
            layout.viewports[0].width==960&&layout.viewports[1].width==961&&
            valid(layout,1921,1081),"side-by-side exact local-only odd pixels");
    require(roster.local_viewports(1921,1081,TwoPlayerLayout::Stacked,layout)&&
            layout.viewports[0].height==540&&layout.viewports[1].height==541&&
            valid(layout,1921,1081),"stacked odd pixels");
    require(roster.disconnect(1)&&!roster.disconnect(1)&&roster.reserved_count()==4&&
            !roster.player(1)->connected,"stable disconnected reserve");
    require(roster.local_viewports(1920,1080,TwoPlayerLayout::Stacked,layout)&&
            layout.count==1&&layout.viewports[0].player_id==2&&valid(layout,1920,1080),
            "disconnect reflow");
    require(!roster.reconnect(1,20,0)&&!roster.reconnect(1,10,1)&&
            roster.reconnect(1,10,0)&&!roster.reconnect(1,10,0),"identity match");
    require(roster.leave(4)&&!roster.leave(4),"explicit release");
    require(!roster.join(5,10,2)&&!roster.join(5,20,0)&&!roster.join(5,30,4)&&
            roster.join(5,30,0),"local cap and seat uniqueness");
    require(!roster.configure({0,4,4,true})&&roster.reserved_count()==4,"config atomic");
    require(roster.configure({10,4,4,false})&&!roster.join(10,20,0),"offline remote rejected");
    require(roster.join(4,10,3)&&roster.join(2,10,1)&&roster.join(1,10,0),"three local");
    require(roster.local_viewports(11,9,TwoPlayerLayout::Stacked,layout)&&
            layout.count==3&&layout.viewports[2].width==11&&
            layout.viewports[2].player_id==4&&valid(layout,11,9),"three-player layout");
    require(roster.join(3,10,2),"fourth player");
    require(roster.local_viewports(11,9,TwoPlayerLayout::Stacked,layout)&&
            layout.count==4&&layout.viewports[2].player_id==3&&valid(layout,11,9),"four-player grid");
    require(!roster.local_viewports(1,9,TwoPlayerLayout::Stacked,layout)&&
            layout.count==4&&layout.viewports[2].player_id==3,"small surface atomic");
    require(!roster.local_viewports(11,9,static_cast<TwoPlayerLayout>(255),layout),"invalid enum");
    // Sweep small/odd sizes across one, two, three and four local players.
    for(std::size_t n=1;n<=4;++n){
        require(roster.configure({10,4,4,false}),"sweep session");
        for(std::size_t i=0;i<n;++i)require(roster.join(i+1,10,i),"sweep join");
        for(std::uint32_t w=2;w<=51;++w)for(std::uint32_t h=2;h<=51;++h)
            for(auto orientation:{TwoPlayerLayout::SideBySide,TwoPlayerLayout::Stacked}){
                require(roster.local_viewports(w,h,orientation,layout)&&
                        layout.count==n&&valid(layout,w,h),"exact sweep tiling");
            }
    }
    require(roster.configure({10,1,2,true})&&roster.join(11,20,0)&&
            roster.local_viewports(1,1,TwoPlayerLayout::Stacked,layout)&&layout.count==0,
            "remote-only has no local views");
    return 0;
}
