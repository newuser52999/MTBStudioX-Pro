#include "rrf.hpp"
#include "retrieval_scores.hpp"
#include <array>
#include <cmath>
#include <iostream>
int main() {
    using namespace mtb::knowledge;
    int failures=0;
    auto check=[&](bool ok){ if(!ok) ++failures; };
    const std::array<float,2> a{1,0}, b{0,1}, c{-1,0}, z{0,0};
    check(cosine(a,a)==1);
    check(cosine(a,b)==0);
    check(cosine(a,c)==-1);
    check(cosine(a,z)==0);
    check(bm25(100,10,0,20,20)==0);
    check(bm25(100,10,2,20,20)>bm25(100,10,1,20,20));
    check(bm25(100,10,1,20,20)>bm25(100,50,1,20,20));
    const std::array<std::vector<std::uint64_t>,2> lists{{{1,2,2},{2,1}}};
    const auto result=fuse(lists,2);
    check(result.size()==2 && result[0].id==1 && result[1].id==2);
    check(fuse(lists,0).empty());
    try { (void)bm25(1,2,1,1,1); ++failures; } catch(const std::invalid_argument&) {}
    try { (void)fuse(lists,2,0); ++failures; } catch(const std::invalid_argument&) {}
    std::cout << "failures: " << failures << '\n';
    return failures ? 1 : 0;
}
