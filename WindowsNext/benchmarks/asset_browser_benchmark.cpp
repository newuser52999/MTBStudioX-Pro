// Exact prior header with browser types renamed; see performance note.
#include "sim_make_asset_browser_baseline.hpp"
#include "../Source/Core/sim_make_asset_browser.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <utility>
#include <vector>

using namespace mtb::sim_make;
using Clock=std::chrono::steady_clock;
using Times=std::vector<double>;
using Results=std::vector<std::uint64_t>;

template<class Browser,class Query>
static std::pair<double,Results> run(const AssetCatalog& catalog,Query query){
    Browser browser;
    Results ids;
    const auto start=Clock::now();
    for(unsigned repeat=0;repeat<5;++repeat){
        auto page=browser.search(catalog,query);
        ids.push_back(page.total);
        for(auto item:page.items)ids.push_back(item->id);
    }
    return {std::chrono::duration<double,std::milli>(Clock::now()-start).count(),std::move(ids)};
}
static bool compare(const char* label,const AssetCatalog& catalog,AssetBrowserQuery query){
    BaselineAssetBrowserQuery original;
    original.text=query.text;original.sort=static_cast<BaselineAssetSort>(query.sort);
    original.offset=query.offset;original.limit=query.limit;
    const auto old_warm=run<BaselineAssetBrowser>(catalog,original);
    const auto new_warm=run<AssetBrowser>(catalog,query);
    if(old_warm.second!=new_warm.second)return false;
    Times before,after;
    for(unsigned i=0;i<7;++i){
        std::pair<double,Results> a,b;
        if(i%2==0){
            a=run<BaselineAssetBrowser>(catalog,original);
            b=run<AssetBrowser>(catalog,query);
        }else{
            b=run<AssetBrowser>(catalog,query);
            a=run<BaselineAssetBrowser>(catalog,original);
        }
        if(a.second!=b.second)return false;
        before.push_back(a.first);after.push_back(b.first);
    }
    std::sort(before.begin(),before.end());std::sort(after.begin(),after.end());
    const double a=before[3],b=after[3];
    std::cout<<label<<": "<<a<<" -> "<<b<<" ms; "<<100*(a-b)/a
             <<"% less time; "<<a/b<<"x speedup (identical page IDs)\n";
    return true;
}
int main(){
    AssetCatalog catalog;
    constexpr std::uint64_t count=20000;
    for(std::uint64_t i=0;i<count;++i){
        const auto id=(i*7999)%count+1;
        const std::string name=(i%2==0?"Large Asset Shared Prefix ":"LARGE ASSET SHARED PREFIX ")+std::to_string(id%997);
        if(!catalog.add({id,EngineId::Fighting,AssetKind::Character,name,
                        "Assets/Asset"+std::to_string(id),"",AssetState::Imported}))return 1;
    }
    std::cout<<std::fixed<<std::setprecision(2);
    AssetBrowserQuery q;q.limit=100;
    if(!compare("Name ascending first page",catalog,q))return 2;
    q.offset=10000;
    if(!compare("Name ascending middle page",catalog,q))return 3;
    q.sort=AssetSort::IdDescending;q.offset=0;
    if(!compare("ID descending first page",catalog,q))return 4;
    q.sort=AssetSort::NameDescending;q.text="SHARED PREFIX 1";q.offset=40;
    if(!compare("Filtered name descending page",catalog,q))return 5;
    return 0;
}
