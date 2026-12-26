#include "mc1000_core.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>

using namespace mtb::math::mc1000;
static bool near(double a,double b,double tol=1e-12) {
    return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=tol*(1.0+(std::max)(std::abs(a),std::abs(b)));
}
int main() {
    static_assert(domains.size()==12,"MC1000 domain catalog must contain twelve domains");
    for (const auto& d:domains) assert(d.name && d.maturity==Maturity::Catalogued);

    auto d=divide(6.0,3.0); assert(d.status==Status::Ok&&d.value==2.0);
    assert(divide(1.0,0.0).status==Status::Degenerate);
    assert(divide(std::numeric_limits<double>::infinity(),1.0).status==Status::InvalidInput);

    auto n=norm({3.0,4.0,12.0}); assert(n.status==Status::Ok&&near(n.value,13.0));
    auto unit=normalize({3.0,4.0,0.0}); assert(unit.status==Status::Ok);
    assert(near(unit.value.x,.6)&&near(unit.value.y,.8));
    assert(normalize({0.0,0.0,0.0}).status==Status::Degenerate);
    assert(normalize({std::numeric_limits<double>::max(),0.0,0.0}).status==Status::Ok);

    auto dp=dot({1.0,2.0,3.0},{4.0,5.0,6.0});
    assert(dp.status==Status::Ok&&near(dp.value,32.0));

    const std::array<double,4> values{{1.0e16,1.0,-1.0e16,3.0}};
    auto sum=compensated_sum(values.begin(),values.end());
    assert(sum.status==Status::Ok&&near(sum.value,4.0));

    auto lv=lerp(2.0,6.0,.25); assert(lv.status==Status::Ok&&near(lv.value,3.0));
    assert(lerp(1.0,2.0,std::numeric_limits<double>::quiet_NaN()).status==Status::InvalidInput);

    Mat3 a{{{4.0,1.0,1.0},{1.0,3.0,0.0},{1.0,0.0,2.0}}};
    auto x=solve_spd3(a,{6.0,7.0,5.0});
    assert(x.status==Status::Ok);
    assert(near(4*x.value.x+x.value.y+x.value.z,6.0));
    assert(near(x.value.x+3*x.value.y,7.0));
    assert(near(x.value.x+2*x.value.z,5.0));

    Mat3 bad{{{1.0,2.0,0.0},{0.0,1.0,0.0},{0.0,0.0,1.0}}};
    assert(solve_spd3(bad,{1.0,1.0,1.0}).status==Status::InvalidInput);
    Mat3 indefinite{{{1.0,2.0,0.0},{2.0,1.0,0.0},{0.0,0.0,1.0}}};
    assert(solve_spd3(indefinite,{1.0,1.0,1.0}).status==Status::NotPositiveDefinite);
    assert(solve_spd3(a,{std::numeric_limits<double>::infinity(),0.0,0.0}).status==Status::InvalidInput);
}
