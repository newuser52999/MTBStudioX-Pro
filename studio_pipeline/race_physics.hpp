#pragma once
#include "scenarios.hpp"

namespace mtb::preview {

struct Vector2 {
    double x,y;
    Vector2 operator+(Vector2 b)const{return {x+b.x,y+b.y};}
    Vector2 operator-(Vector2 b)const{return {x-b.x,y-b.y};}
    Vector2 operator*(double s)const{return {x*s,y*s};}
    double dot(Vector2 b)const{return x*b.x+y*b.y;}
    double cross(Vector2 b)const{return x*b.y-y*b.x;}
    Vector2 perpendicular()const{return {-y,x};}
};

struct Car {
    // Metres, kilograms, radians and seconds. Inertia about the vertical axis.
    static constexpr double halfLength=1.85,halfWidth=.82,mass=1100;
    static constexpr double inertia=mass*(halfLength*halfLength+halfWidth*halfWidth)/3;
    lab::Circuit body;
    lab::Controls command{};
    int finish=0,penalties=0,contacts=0,passes=0,flash=0;
    double slip=0,yaw=0,line=0,finishTime=0;
    int passing=-1;
    bool braking=false,edge=false;
    int pinned=0;
    // Visual suspension is driven at the fixed physics rate. It never changes
    // the tyre contact positions, the collision hull or the trained observation.
    double spin=0,steer=0,pitch=0,roll=0,pitchRate=0,rollRate=0;
    bool brakeLights=false;
    void animate(double before,double heading,double steering){
        const double dt=lab::dt;
        spin=std::fmod(spin+body.speed*dt/.323,6.283185307179586);
        steer+=(std::clamp(steering,-1.,1.)*.35-steer)*(dt*18);
        const double lateral=body.speed*(body.heading-heading)/dt;
        const double accel=(body.speed-before)/dt;
        brakeLights=braking || accel<-1.;
        auto spring=[dt](double target,double& value,double& rate){
            rate+=dt*(196*(target-value)-22*rate);
            value+=dt*rate;
        };
        spring(std::clamp(accel*.0019,-.021,.014),pitch,pitchRate);
        spring(std::clamp(lateral*.003,-.046,.046),roll,rollRate);
    }
    explicit Car(const lab::Circuit& road):body(road){}
    Vector2 pos()const{return {body.x,body.y};}
    Vector2 forward()const{return {std::cos(body.heading),std::sin(body.heading)};}
    Vector2 velocity()const{
        const auto f=forward();
        return f*body.speed+f.perpendicular()*slip;
    }
    void set_velocity(Vector2 v){
        const auto f=forward();
        body.speed=std::clamp(v.dot(f),0.,22.);
        slip=std::clamp(f.cross(v),-12.,12.);
    }
    void shift(Vector2 v){body.x+=v.x;body.y+=v.y;}
    double offset()const{return body.y-body.center(body.x);}
    void integrate(const lab::Controls& drive){
        if(flash)--flash;
        // Retain the training bicycle model for drive forces. Contact adds transient
        // lateral motion and spin, damped by tyre grip on subsequent steps.
        const double before=body.speed,heading=body.heading;
        body.tick(drive);
        if(pinned>30){
            body.heading+=(body.tangent(body.x)-body.heading)*.06;
            yaw*=.8;
        }
        shift(forward().perpendicular()*(slip*lab::dt));
        body.heading=std::clamp(body.heading+yaw*lab::dt,-1.35,1.35);
        slip*=.94;
        yaw*=.95;
        if(body.speed>body.limit(body.x)+2.5)body.speed-=12*lab::dt;
        animate(before,heading,drive[0]);
    }
};

namespace contact {
constexpr double roadHalfWidth=4.7;
struct Box {
    Vector2 front,side;
    explicit Box(const Car& c):front(c.forward()),side(front.perpendicular()){}
    double extent(Vector2 axis)const{
        return Car::halfLength*std::abs(front.dot(axis))+Car::halfWidth*std::abs(side.dot(axis));
    }
};
struct Hit {
    Vector2 normal{},armA{},armB{};
    double depth=0;
    explicit operator bool()const{return depth>0;}
};

// All four separating axes of the oriented rectangles must overlap.
// Use the midpoint of the shared tangential interval for the impulse.
inline Hit overlap(const Car& a,const Car& b){
    const auto delta=b.pos()-a.pos();
    if(delta.dot(delta)>17)return {};
    const Box first(a),second(b);
    double depth=10;
    Vector2 normal{};
    for(const auto axis:{first.front,first.side,second.front,second.side}){
        const auto gap=delta.dot(axis);
        const double penetration=first.extent(axis)+second.extent(axis)-std::abs(gap);
        if(penetration<=0)return {};
        if(penetration<depth){
            depth=penetration;
            normal=gap<0?axis*(-1):axis;
        }
    }
    const auto tangent=normal.perpendicular();
    const double u=first.extent(tangent),v=second.extent(tangent),mid=delta.dot(tangent);
    const double along=(std::max(-u,mid-v)+std::min(u,mid+v))*.5;
    const auto arm=normal*(first.extent(normal)-depth*.5)+tangent*along;
    return {normal,arm,arm-delta,depth};
}

inline void resolve(Car& a,Car& b,const Hit& hit){
    if(!hit)return;
    const auto n=hit.normal;
    const auto correction=n*((hit.depth+.000001)*.5);
    a.shift(correction*(-1));
    b.shift(correction);
    const auto relative=[&](){
        return b.velocity()+hit.armB.perpendicular()*b.yaw-a.velocity()-hit.armA.perpendicular()*a.yaw;
    };
    const auto inverse_mass=[&](Vector2 axis){
        const double ca=hit.armA.cross(axis),cb=hit.armB.cross(axis);
        return 2/Car::mass+(ca*ca+cb*cb)/Car::inertia;
    };
    const auto apply=[&](Vector2 impulse){
        a.set_velocity(a.velocity()-impulse*(1/Car::mass));
        b.set_velocity(b.velocity()+impulse*(1/Car::mass));
        a.yaw-=hit.armA.cross(impulse)/Car::inertia;
        b.yaw+=hit.armB.cross(impulse)/Car::inertia;
    };
    const double closing=-relative().dot(n);
    if(closing<=0)return;
    const double impulse=1.12*closing/inverse_mass(n);
    apply(n*impulse);
    const auto tangent=n.perpendicular();
    const double friction=-relative().dot(tangent)/inverse_mass(tangent);
    apply(tangent*std::clamp(friction,-.32*impulse,.32*impulse));
}

// Project the corners against the curved road, never respawn at the centre.
inline bool rail(Car& car,bool first=true){
    auto& b=car.body;
    if(std::abs(car.offset())<roadHalfWidth-2.35)return false;
    const Box box(car);
    double depth=0,sign=0,station=0;
    for(double fore:{-Car::halfLength,Car::halfLength}){
        for(double side:{-Car::halfWidth,Car::halfWidth}){
            const auto p=car.pos()+box.front*fore+box.side*side;
            const double lateral=p.y-b.center(p.x);
            if(std::abs(lateral)-roadHalfWidth>depth){
                depth=std::abs(lateral)-roadHalfWidth;
                sign=lateral<0?-1.:1.;
                station=p.x;
            }
        }
    }
    if(!depth)return false;
    b.y-=sign*depth;
    const double angle=b.tangent(station);
    const Vector2 normal{-std::sin(angle)*sign,std::cos(angle)*sign};
    const auto v=car.velocity();
    const double outward=v.dot(normal);
    if(outward>0)car.set_velocity((v-normal*(1.08*outward))*(first?.99:1.));
    // The barrier guides the nose back along its tangent after an impact.
    if(first && (b.heading-angle)*sign>0)b.heading+=(angle-b.heading)*.18;
    if(!car.edge){++car.penalties;car.edge=true;}
    return true;
}
} // namespace contact
} // namespace mtb::preview
