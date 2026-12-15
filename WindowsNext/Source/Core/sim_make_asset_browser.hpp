#pragma once
#include "sim_make_asset_catalog.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::sim_make {
enum class AssetSort : std::uint8_t { NameAscending, NameDescending, IdAscending, IdDescending };
struct AssetBrowserQuery {
 std::string text;
 bool filter_engine=false;
 EngineId engine=EngineId::Platformer;
 bool filter_kind=false;
 AssetKind kind=AssetKind::Character;
 bool filter_state=false;
 AssetState state=AssetState::Imported;
 AssetSort sort=AssetSort::NameAscending;
 std::size_t offset=0;
 std::size_t limit=100;
};
struct AssetBrowserPage {
 std::vector<const AssetRecord*> items;
 std::size_t total=0;
 std::size_t offset=0;
 std::size_t limit=0;
 bool has_more()const{return offset+items.size()<total;}
};
class AssetBrowser {
 static std::string lower(std::string value){
  std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
  return value;
 }
 // Compare the same case-folded bytes as lower(a)<lower(b), without
 // allocating and converting entire names for each comparison.
 static bool by_name(const AssetRecord* a,const AssetRecord* b){
  const auto& an=a->logical_name;
  const auto& bn=b->logical_name;
  const auto common=std::min(an.size(),bn.size());
  for(std::size_t i=0;i<common;++i){
   const auto ac=static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(an[i])));
   const auto bc=static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(bn[i])));
   if(ac!=bc)return ac<bc;
  }
  return an.size()!=bn.size()?an.size()<bn.size():a->id<b->id;
 }
 template<class Iterator,class Compare>
 static void sort_page(Iterator first,Iterator page_begin,Iterator page_end,Iterator last,Compare compare){
  // Partition away earlier and later records; sort only the requested page.
  if(page_begin!=first)std::nth_element(first,page_begin,last,compare);
  if(page_end!=last)std::nth_element(page_begin,page_end,last,compare);
  std::sort(page_begin,page_end,compare);
 }
 static bool contains(const AssetRecord& item,const std::string& needle){
  return needle.empty()||lower(item.logical_name).find(needle)!=std::string::npos||
         lower(item.relative_source).find(needle)!=std::string::npos||
         lower(item.content_hash).find(needle)!=std::string::npos;
 }
public:
 AssetBrowserPage search(const AssetCatalog& catalog,const AssetBrowserQuery& query)const{
  AssetBrowserPage page;page.offset=query.offset;page.limit=std::min<std::size_t>(query.limit,1000);
  if(!page.limit)return page;
  const auto needle=lower(query.text);
  std::vector<const AssetRecord*> matches;
  matches.reserve(catalog.records().size());
  for(const auto& item:catalog.records()){
   if(query.filter_engine&&item.engine!=query.engine)continue;
   if(query.filter_kind&&item.kind!=query.kind)continue;
   if(query.filter_state&&item.state!=query.state)continue;
   if(!contains(item,needle))continue;
   matches.push_back(&item);
  }
  page.total=matches.size();
  if(query.offset>=matches.size())return page;
  const auto count=std::min(matches.size()-query.offset,page.limit);
  const auto page_begin=matches.begin()+static_cast<std::ptrdiff_t>(query.offset);
  const auto page_end=page_begin+static_cast<std::ptrdiff_t>(count);
  switch(query.sort){
   case AssetSort::NameAscending:sort_page(matches.begin(),page_begin,page_end,matches.end(),by_name);break;
   case AssetSort::NameDescending:sort_page(matches.begin(),page_begin,page_end,matches.end(),[](auto a,auto b){return by_name(b,a);});break;
   case AssetSort::IdAscending:sort_page(matches.begin(),page_begin,page_end,matches.end(),[](auto a,auto b){return a->id<b->id;});break;
   case AssetSort::IdDescending:sort_page(matches.begin(),page_begin,page_end,matches.end(),[](auto a,auto b){return a->id>b->id;});break;
  }
  page.items.assign(page_begin,page_end);
  return page;
 }
};
} // namespace mtb::sim_make
