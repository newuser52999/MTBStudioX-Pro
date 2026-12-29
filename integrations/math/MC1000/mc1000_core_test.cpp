#include "mc1000_core.hpp"
#include "hm_decimal.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>

using namespace mtb::math::mc1000;
static bool near(double a,double b,double tol=1e-12) {
    return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=tol*(1.0+(std::max)(std::abs(a),std::abs(b)));
}
static void check_exact_decimal() {
    using hm_aml::Decimal;
    const std::string zeros(100000, '0');
    const Decimal large("1" + zeros);
    const Decimal small("." + zeros + "1");
    assert((large - Decimal("1")).str() == std::string(zeros.size(), '9'));
    assert(((large + small) - large).str() == "0." + zeros + "1");
    assert((large * small).str() == "0.1");
    assert((Decimal("-.050") * Decimal("+000.20")).str() == "-0.01");
    assert((Decimal("0.1") + Decimal(".2")).str() == "0.3");
    assert((Decimal{} + Decimal("-.02")).str() == "-0.02");
    assert((Decimal("-.02") + Decimal{}).str() == "-0.02");
    assert((Decimal{} - Decimal(".0001")).str() == "-0.0001");
    assert((Decimal("-0") - Decimal("-.0")).str() == "0");
    assert((Decimal("-9.99") - Decimal(".01")).str() == "-10");
    assert((Decimal("999") * Decimal("999")).str() == "998001");
    for (auto bad : {"", "-", "+.", "NaN", "1e5", "0..0", "1 2", "--10"}) {
        try {
            (void)Decimal(bad);
            assert(false);
        } catch (const std::invalid_argument&) {}
    }
}

int main() {
    check_exact_decimal();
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

    const double high=std::numeric_limits<double>::max();
    const double low=std::numeric_limits<double>::denorm_min();
    // HM: opposing components must not erase a smaller projection, in any order.
    for (int e=54;e<=1023;++e) {
        const double large=std::ldexp(1.0,e);
        std::array<double,3> terms{{-large,1.0,large}};
        do {
            const auto q=dot({1,1,1},{terms[0],terms[1],terms[2]});
            assert(q.status==Status::Ok && q.value==1.0);
        } while (std::next_permutation(terms.begin(),terms.end()));
    }
    // Both products round to one. Their exact difference is -2^-54.
    const double delta=std::ldexp(1.0,-27);
    const auto residual=dot({-1,0,1+delta},{1,0,1-delta});
    assert(residual.status==Status::Ok && residual.value==-delta*delta);
    assert(dot({1,1,1},{-high,high,high}).value==high);
    assert(dot({1,1,1},{high,high,high}).status==Status::Overflow);
    assert(dot({high,0,0},{2,0,0}).status==Status::Overflow);
    assert(dot({1,1,1},{high,low,-high}).value==low);
    assert(dot({NAN,1,0},{1,1,0}).status==Status::InvalidInput);
    for (double scale : {low,high}) {
        const Vec3 diagonal{scale,-scale,0.0};
        const auto dir=normalize(diagonal,scale);
        assert(dir.status==Status::Ok && near(norm(dir.value).value,1.0));
        assert(near(dir.value.x,std::sqrt(0.5)) && dir.value.y==-dir.value.x);
        assert(normalize({scale,0.0,0.0},scale).status==Status::Degenerate);
    }
    assert(normalize({low,low,0.0},2.0*low).status==Status::Degenerate);
    assert(normalize({low,low,0.0},high).status==Status::Degenerate);
    assert(norm({high,high,0.0}).status==Status::Overflow);
    for (double end : {high,-high}) {
        const auto mid=lerp(-end,end,0.5);
        assert(mid.status==Status::Ok && mid.value==0.0);
        assert(lerp(-end,end,0.0).value==-end && lerp(-end,end,1.0).value==end);
        assert(near(lerp(-end,end,0.25).value,-end/2.0));
        assert(lerp(-end,end,2.0).status==Status::Overflow);
    }
    assert(lerp(high,1.0,1.0).value==1.0);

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

    // Seeded SPD matrices generated as L*L^T; recover known solutions.
    std::uint64_t state=0x4d434231303030ull;
    auto random_unit=[&]() {
        state^=state<<13; state^=state>>7; state^=state<<17;
        return static_cast<double>(state>>11)/9007199254740992.0;
    };
    for (int sample=0;sample<10000;++sample) {
        const double l00=0.5+random_unit()*3.0;
        const double l11=0.5+random_unit()*3.0;
        const double l22=0.5+random_unit()*3.0;
        const double l10=(random_unit()-0.5)*2.0;
        const double l20=(random_unit()-0.5)*2.0;
        const double l21=(random_unit()-0.5)*2.0;
        Mat3 matrix{{
            {l00*l00,l00*l10,l00*l20},
            {l00*l10,l10*l10+l11*l11,l10*l20+l11*l21},
            {l00*l20,l10*l20+l11*l21,l20*l20+l21*l21+l22*l22}
        }};
        const Vec3 expected{(random_unit()-0.5)*4.0,
                            (random_unit()-0.5)*4.0,
                            (random_unit()-0.5)*4.0};
        const Vec3 rhs{
            matrix.m[0][0]*expected.x+matrix.m[0][1]*expected.y+matrix.m[0][2]*expected.z,
            matrix.m[1][0]*expected.x+matrix.m[1][1]*expected.y+matrix.m[1][2]*expected.z,
            matrix.m[2][0]*expected.x+matrix.m[2][1]*expected.y+matrix.m[2][2]*expected.z
        };
        const auto solved=solve_spd3(matrix,rhs);
        assert(solved.status==Status::Ok);
        assert(near(solved.value.x,expected.x,2e-11));
        assert(near(solved.value.y,expected.y,2e-11));
        assert(near(solved.value.z,expected.z,2e-11));
    }
}
