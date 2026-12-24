#include "mtbx_contact_projection.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
using namespace mtb::geometry::contact;
namespace {
unsigned checks=0, failures=0;
void check(bool pass,const char* label) {
    ++checks;
    if (!pass) { ++failures; std::cerr<<"FAIL "<<label<<'\n'; }
}
bool near(Vector a,Vector b) {
    for (std::size_t i=0;i<3;++i) if (std::abs(a[i]-b[i])>1e-7) return false;
    return true;
}
bool identical(const Result& a,const Result& b) {
    if (a.status!=b.status||a.active_count!=b.active_count||
        std::bit_cast<std::uint64_t>(a.maximum_violation)!=std::bit_cast<std::uint64_t>(b.maximum_violation)) return false;
    for (std::size_t i=0;i<3;++i) if (std::bit_cast<std::uint64_t>(a.displacement[i])!=std::bit_cast<std::uint64_t>(b.displacement[i])) return false;
    return true;
}
Constraint c(Vector n,Vector s,std::uint64_t id) {return {n,s,id};}
}
int main() {
    check(near(project({1,2,3},{}).displacement,{1,2,3}),"empty");
    const std::array wall{c({2,0,0},{},1)};
    auto r=project({-2,3,4},wall);
    check(r.usable()&&near(r.displacement,{0,3,4})&&r.active_count==1,"wall");
    check(near(project({2,3,4},wall).displacement,{2,3,4}),"separating wall");
    const std::array crease{wall[0],c({0,1,0},{},2)};
    r=project({-2,-3,4},crease);
    check(r.usable()&&near(r.displacement,{0,0,4})&&r.active_count==2,"crease");
    const std::array corner{crease[0],crease[1],c({0,0,1},{},3)};
    r=project({-2,-3,-4},corner);
    check(r.status==Status::Blocked&&near(r.displacement,{})&&r.active_count==3,"corner");
    const std::array moving{c({0,1,0},{3,2,5},1),c({1,0,0},{1,0,0},2)};
    r=project({},moving);
    check(r.usable()&&near(r.displacement,{1,2,0}),"moving surfaces");
    const std::array crush{c({1,0,0},{1,0,0},1),c({-1,0,0},{-1,0,0},2)};
    check(project({},crush).status==Status::Infeasible,"opposing crush");
    const std::array crush3{c({1,0,0},{1,0,0},1),c({0,1,0},{0,1,0},2),c({-1,-1,0},{},3)};
    check(project({},crush3).status==Status::Infeasible,"three-plane crush");
    const std::array crush4{crush3[0],crush3[1],c({0,0,1},{0,0,1},3),c({-1,-1,-1},{},4)};
    check(project({},crush4).status==Status::Infeasible,"four-plane crush");
    const std::array parallel{wall[0],c({1,0,0},{2,0,0},2)};
    check(near(project({},parallel).displacement,{2,0,0}),"stronger parallel constraint");
    const std::array squeeze{wall[0],c({-1,0,0},{},2)};
    check(near(project({3,4,5},squeeze).displacement,{0,4,5}),"opposite compatible");
    const std::array duplicate{wall[0],wall[0]};
    check(project({},duplicate).status==Status::InvalidInput,"duplicate id");
    const std::array bad{c({0,0,0},{},1)};
    check(project({},bad).status==Status::InvalidInput,"zero normal");
    check(project({std::numeric_limits<double>::quiet_NaN(),0,0},{}).status==Status::InvalidInput,"nan");
    check(project({std::numeric_limits<double>::infinity(),0,0},{}).status==Status::InvalidInput,"infinity");
    const std::array<Constraint,max_contacts+1> over{};
    check(project({},over).status==Status::CapacityExceeded,"capacity");
    const std::array uncertain{c({1,0,0},{1e-4,0,0},1),c({-1,1e-7,0},{-1e-4,0,0},2)};
    check(project({},uncertain).status==Status::NumericalUncertainty,"ill-conditioned not false crush");
    // Analytic box oracle; deterministic replay under permuted contacts.
    std::mt19937 rng(126);
    auto sample=[&](){return static_cast<double>(static_cast<int>(rng()%201)-100)/10;};
    for (int trial=0;trial<10000;++trial) {
        Vector low{},high{},desired{},expected{};
        std::array<Constraint,6> contacts{};
        for (std::size_t j=0;j<3;++j) {
            const double a=sample(),b=sample(); low[j]=std::min(a,b);high[j]=std::max(a,b);
            desired[j]=sample();expected[j]=std::clamp(desired[j],low[j],high[j]);
            Vector n{},s{};n[j]=1;s[j]=low[j];contacts[2*j]=c(n,s,2*j+1);
            n[j]=-1;s[j]=high[j];contacts[2*j+1]=c(n,s,2*j+2);
        }
        r=project(desired,contacts);
        check(r.usable()&&near(r.displacement,expected),"box oracle");
        std::shuffle(contacts.begin(),contacts.end(),rng);
        check(identical(r,project(desired,contacts)),"bitwise order parity");
    }
    // Known optimal KKT solution with non-axis-aligned independent normals.
    for (int trial=0;trial<2000;++trial) {
        Vector target{sample(),sample(),sample()}, desired=target;
        std::array<Constraint,3> contacts{c({1,0.2,0.1},target,4),c({0.1,1,0.2},target,2),c({0.2,0.1,1},target,7)};
        for (const auto& contact:contacts) {
            const double w=0.1+std::abs(sample());
            for(std::size_t j=0;j<3;++j) desired[j]-=w*contact.normal[j];
        }
        r=project(desired,contacts);
        check(r.usable()&&near(r.displacement,target),"oblique KKT oracle");
        std::shuffle(contacts.begin(),contacts.end(),rng);
        check(identical(r,project(desired,contacts)),"oblique replay");
    }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
