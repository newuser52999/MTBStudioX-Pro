#pragma once
#include "lab_replay.hpp"
#include "race_physics.hpp"

namespace mtb::preview {
struct Race {
    static constexpr int timeout=30*120;
    static constexpr double length=120,lane=2.65;
    std::array<Car,3> cars;
    bool assist=true;
    // Track contact episodes separately from the iterations of the impulse solver.
    std::array<std::array<int,3>,3> lastContact{};
    std::array<std::array<bool,3>,3> trailing{};
    explicit Race(const lab::Circuit& road):cars{Car(road),Car(road),Car(road)}{
        // Flying start. A slower pace car leads and the quicker rival starts behind.
        for(int i=0;i<3;++i){
            auto& b=cars[i].body;
            b.x=i==1?-9:i==2?7:0;
            b.y=b.center(b.x)+(i==1?.95:0.);
            b.heading=b.tangent(b.x);
        }
    }
    bool done()const{return cars[0].finish && cars[1].finish && cars[2].finish;}
    int place(int index)const{
        const auto& driver=cars[index];
        int result=1;
        for(const auto& other:cars){
            if(other.finish>0 && (driver.finish<=0 || other.finishTime<driver.finishTime))++result;
            else if(!other.finish && (driver.finish<0 || (!driver.finish && other.body.x>driver.body.x)))++result;
        }
        return result;
    }

    // Test both the proposed lane and the path across it. Allow for a faster
    // vehicle approaching from behind during the next second.
    bool clear(int index,double line)const{
        const auto& self=cars[index];
        const double from=self.offset();
        for(int j=0;j<3;++j){
            const auto& other=cars[j];
            if(index==j || other.finish)continue;
            const double gap=other.body.x-self.body.x;
            const double projected=gap+other.velocity().x-self.velocity().x;
            if(std::max(gap,projected)<-5.5 || std::min(gap,projected)>13)continue;
            if(std::abs(other.offset()-line)<2.12 || std::abs(other.line-line)<2.12)return false;
            if(std::abs(gap)<5.3 && (other.offset()-from)*(other.offset()-line)<0)return false;
        }
        return true;
    }
    void plan(int index,const lab::Model& model){
        auto& self=cars[index];
        const auto& b=self.body;
        if(self.passing>=0){
            const auto& target=cars[self.passing];
            const bool cutOff=target.body.x>b.x && std::abs(target.offset()-self.line)<1.95;
            if(target.finish || target.body.x-b.x>22 || b.x-target.body.x>6 || cutOff)self.passing=-1;
        }
        if(self.passing<0){
            int lead=-1;
            double nearest=17;
            for(int j=0;j<3;++j){
                const auto& other=cars[j];
                const double gap=other.body.x-b.x;
                if(j==index || other.finish || gap<=0 || gap>=nearest)continue;
                if(std::abs(other.offset()-self.line)>2.1)continue;
                if(b.speed<other.body.speed+.15 && gap>9)continue;
                lead=j;nearest=gap;
            }
            if(lead>=0){
                const double first=index==1?lane:-lane;
                for(double candidate:{first,-first,0.}){
                    if(candidate==self.line || !clear(index,candidate))continue;
                    self.passing=lead;
                    self.line=candidate;
                    break;
                }
            }else if(self.line && clear(index,0))self.line=0;
        }
        // Keep the existing trained network in control of steering and throttle.
        // Translate its reference line and desired pace without changing weights.
        auto view=b;
        view.y-=self.line;
        if(index==2)view.speed+=2.1;
        if(index==1)view.speed=std::max(0.,view.speed-1.8);
        self.command=model.predict(view.observe());
    }
    bool must_brake(int index)const{
        const auto& self=cars[index];
        for(int j=0;j<3;++j){
            if(index==j||cars[j].finish)continue;
            const auto& other=cars[j];
            const double gap=other.body.x-self.body.x;
            if(gap<=0 || std::abs(other.offset()-self.offset())>2.12)continue;
            const double closing=self.velocity().x-other.velocity().x;
            if(closing<=.05)continue;
            // Leave room to turn while passing a stopped vehicle. Once
            // separated laterally, a full stop would also remove steering.
            if(self.passing==j && std::abs(self.line-other.offset())>2.2 &&
               ((std::abs(self.offset()-other.offset())>1.5 && closing<4) || self.body.speed<2.5))continue;
            if(gap<4.9+.22*closing+closing*closing/18)return true;
        }
        return false;
    }
    void solve(int tick){
        std::array<bool,3> rails{};
        for(int pass=0;pass<36;++pass){
            bool shifted=false;
            for(int i=0;i<3;++i){
                auto& a=cars[i];
                if(a.finish)continue;
                for(int j=i+1;j<3;++j){
                    auto& b=cars[j];
                    if(b.finish)continue;
                    const auto hit=contact::overlap(a,b);
                    if(!hit)continue;
                    shifted=true;
                    if(!lastContact[i][j] || tick-lastContact[i][j]>12){
                        ++a.contacts;++b.contacts;
                        a.flash=b.flash=24;
                    }
                    lastContact[i][j]=tick;
                    contact::resolve(a,b,hit);
                }
            }
            for(int i=0;i<3;++i){
                if(!cars[i].finish && contact::rail(cars[i],!rails[i]))rails[i]=shifted=true;
            }
            if(!shifted)break;
        }
        for(int i=0;i<3;++i){
            auto& car=cars[i];
            car.edge=rails[i];
            // At walking pace a sustained squeeze can lock the two chassis
            // across the road. Unwind the steering while the tyres regain grip.
            bool touching=false;
            for(int j=0;j<3;++j){
                const int last=lastContact[std::min(i,j)][std::max(i,j)];
                if(last && tick-last<6)touching=true;
            }
            car.pinned=touching && car.body.speed<2?car.pinned+1:0;
        }
    }
    void tick(int tick,const lab::Model& model,lab::Controls player){
        const bool guided=assist && !player[0];
        if(!guided){cars[0].line=cars[0].offset();cars[0].passing=-1;}
        if((tick-1)%lab::repeat==0){
            for(int i=0;i<3;++i)if(!cars[i].finish && (i||guided))plan(i,model);
        }
        // Sample every driver before moving any car.
        std::array<lab::Controls,3> actions{};
        std::array<double,3> previous{};
        for(int i=0;i<3;++i){
            auto& car=cars[i];
            if(car.finish)continue;
            previous[i]=car.body.x;
            auto drive=car.command;
            if(!i){
                drive[1]=player[1];
                if(!guided)drive[0]=player[0];
                if(assist && car.body.speed>car.body.limit(car.body.x))drive[1]=std::min(drive[1],-.55f);
            }
            car.braking=(i || guided) && must_brake(i);
            if(car.braking)drive[1]=-1;
            actions[i]=drive;
        }
        for(int i=0;i<3;++i)if(!cars[i].finish)cars[i].integrate(actions[i]);
        solve(tick);
        for(int i=0;i<3;++i){
            if(cars[i].finish)continue;
            for(int j=0;j<3;++j){
                if(j==i || cars[j].finish)continue;
                const double gap=cars[i].body.x-cars[j].body.x;
                if(gap<-4)trailing[i][j]=true;
                if(gap>4 && trailing[i][j]){
                    ++cars[i].passes;
                    trailing[i][j]=false;
                }
            }
        }
        for(int i=0;i<3;++i){
            auto& car=cars[i];
            if(car.finish)continue;
            if(car.body.x>=length){
                car.finish=tick;
                const double fraction=(length-previous[i])/(car.body.x-previous[i]);
                car.finishTime=(tick-1+fraction)*lab::dt;
            }
            else if(tick>=timeout)car.finish=-1;
        }
    }
};
} // namespace mtb::preview
