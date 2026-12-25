// Blueprint Studio node search (Source/Core/blueprint_node_search.hpp).
#include "../Source/Core/blueprint_node_search.hpp"
#include <cstdio>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace {
int failures=0;
void check(bool ok,const char* what)
{
    if(!ok){++failures;std::printf("FAILED: %s\n",what);}
}

using namespace mtb::blueprint;

std::vector<NodeId> ids(const std::vector<NodeSearchHit>& hits)
{
    std::vector<NodeId> out;
    for(const auto& h:hits)out.push_back(h.id);
    return out;
}

// Like the editor's palette names and categories.
std::vector<NodeSearchEntry> sample()
{
    return {
        {9,"Print","Output",std::nullopt},
        {2,"Integer","Values",std::int64_t{2}},
        {3,"Integer","Values",std::int64_t{12}},
        {4,"Add","Math",std::nullopt},
        {5,"Greater Than","Math",std::nullopt},
        {1,"On Start","Events",std::nullopt},
        {6,"On Tick","Events",std::nullopt},
        {7,"Counter","Values",std::nullopt},
        {8,"Integer","Values",std::int64_t{-3}},
    };
}
} // namespace

int main()
{
    const auto all=sample();

    // 1. Empty and space-only queries find nothing.
    check(search_nodes(all,"").empty(),"1 empty query");
    check(search_nodes(all," \t ").empty(),"1 spaces only");
    check(search_nodes({},"add").empty(),"1 no nodes");

    // 2. Case does not matter; ties go to the lower id, not graph order.
    check(ids(search_nodes(all,"INTEGER"))==std::vector<NodeId>{2,3,8},"2 case and id order");
    check(ids(search_nodes(all,"print"))==std::vector<NodeId>{9},"2 one hit");

    // 3. Ranking: whole name, name start, word start, inside, other.
    {
        const std::vector<NodeSearchEntry> e={
            {1,"Counter","Values",std::nullopt},     // "count" at start
            {2,"Count","Flow",std::nullopt},         // whole name
            {3,"Max Count","Math",std::nullopt},     // word start
            {4,"Recount","Math",std::nullopt},       // inside
            {5,"Print","Count stuff",std::nullopt},  // category only
        };
        const auto hits=search_nodes(e,"count");
        check(ids(hits)==std::vector<NodeId>{2,1,3,4,5},"3 rank order");
        check(hits.size()==5&&hits[0].kind==NodeMatchKind::WholeName&&hits[1].kind==NodeMatchKind::NameStart&&
              hits[2].kind==NodeMatchKind::WordStart&&hits[3].kind==NodeMatchKind::InName&&hits[4].kind==NodeMatchKind::Other,
              "3 rank kinds");
        // A later occurrence at a word start beats an earlier one inside a word.
        const auto word=search_nodes({{7,"Tickle Tick","Events",std::nullopt}},"tick");
        check(word.size()==1&&word[0].kind==NodeMatchKind::NameStart,"3 name start wins");
        const auto inner=search_nodes({{7,"Stick Tick","Events",std::nullopt}},"tick");
        check(inner.size()==1&&inner[0].kind==NodeMatchKind::WordStart,"3 word start beats inside");
    }

    // 4. Every word must match; any field counts for a word.
    check(ids(search_nodes(all,"on start"))==std::vector<NodeId>{1},"4 two words");
    check(ids(search_nodes(all,"  on   tick "))==std::vector<NodeId>{6},"4 extra spaces");
    check(ids(search_nodes(all,"events"))==std::vector<NodeId>{1,6},"4 category");
    check(ids(search_nodes(all,"math greater"))==std::vector<NodeId>{5},"4 category plus name");
    check(search_nodes(all,"on add").empty(),"4 a word that matches nothing drops the node");
    {
        const auto hits=search_nodes(all,"values integer");
        check(ids(hits)==std::vector<NodeId>{2,3,8}&&hits[0].kind==NodeMatchKind::WholeName,"4 rank by the name word");
    }

    // 5. Values match whole: "2" is the Integer 2, not 12.
    check(ids(search_nodes(all,"12"))==std::vector<NodeId>{3},"5 value 12");
    check(ids(search_nodes(all,"-3"))==std::vector<NodeId>{8},"5 negative value");
    check(ids(search_nodes(all,"3"))==std::vector<NodeId>{3},"5 '3' by id only");
    {
        // "2": the Integer with value 2 has id 2 as well; it is listed once.
        check(ids(search_nodes(all,"2"))==std::vector<NodeId>{2},"5 id and value on one node, once");
    }
    {
        const std::vector<NodeSearchEntry> e={
            {1,"Integer","Values",std::numeric_limits<std::int64_t>::min()},
            {2,"Integer","Values",std::numeric_limits<std::int64_t>::max()}};
        check(ids(search_nodes(e,"-9223372036854775808"))==std::vector<NodeId>{1},"5 int64 min");
        check(ids(search_nodes(e,"9223372036854775807"))==std::vector<NodeId>{2},"5 int64 max");
    }

    // 6. Ids: "7" and "#7"; a bare "#" or "#x" is not an id.
    check(ids(search_nodes(all,"#7"))==std::vector<NodeId>{7},"6 #id");
    check(ids(search_nodes(all,"7"))==std::vector<NodeId>{7},"6 bare id");
    check(search_nodes(all,"#").empty(),"6 bare #");
    check(search_nodes(all,"#x").empty(),"6 #x");
    check(search_nodes(all,"#07").empty(),"6 leading zero is not the id");
    check(ids(search_nodes(all,"#9 print"))==std::vector<NodeId>{9},"6 id with a name word");
    {
        const std::vector<NodeSearchEntry> e={{std::numeric_limits<NodeId>::max(),"Add","Math",std::nullopt}};
        check(search_nodes(e,"#18446744073709551615").size()==1,"6 largest id");
    }

    // 7. Entries with id 0 are never hits; a node listed twice comes once at its best rank.
    {
        const std::vector<NodeSearchEntry> e={
            {0,"Add","Math",std::nullopt},
            {4,"Adder","Math",std::nullopt},
            {4,"Add","Math",std::nullopt}};
        const auto hits=search_nodes(e,"add");
        check(hits.size()==1&&hits[0].id==4&&hits[0].kind==NodeMatchKind::WholeName,"7 zero skipped, duplicate once");
    }

    // 8. Non-ASCII text matches byte for byte; only A-Z fold.
    {
        const std::vector<NodeSearchEntry> e={
            {1,"Größe","Werte",std::nullopt},
            {2,"\xC3\x84nderung","Werte",std::nullopt}};  // "Änderung"
        check(ids(search_nodes(e,"GRÖSSE")).empty(),"8 no Unicode case folding");
        check(ids(search_nodes(e,"größe"))==std::vector<NodeId>{1},"8 UTF-8 exact");
        check(ids(search_nodes(e,"gr\xC3\xB6"))==std::vector<NodeId>{1},"8 UTF-8 prefix");
        check(ids(search_nodes(e,"NDERUNG"))==std::vector<NodeId>{2},"8 ASCII part folds");
    }

    // 9. next_match and match_position wrap at both ends.
    {
        const auto hits=search_nodes(all,"integer");  // 2, 3, 8
        check(next_match(hits,0)==2&&next_match(hits,0,false)==8,"9 not current: first / last");
        check(next_match(hits,99)==2,"9 unknown current gives first");
        check(next_match(hits,2)==3&&next_match(hits,3)==8&&next_match(hits,8)==2,"9 forward wraps");
        check(next_match(hits,2,false)==8&&next_match(hits,8,false)==3,"9 backward wraps");
        check(match_position(hits,3)==2&&match_position(hits,4)==0,"9 position");
        check(next_match({},5)==0&&match_position({},5)==0,"9 no hits");
        const auto one=search_nodes(all,"print");
        check(next_match(one,9)==9&&next_match(one,9,false)==9,"9 a single hit stays");
    }

    // 10. Random graphs: every hit matches every word, no hit twice, ranks
    // never go back up, and the search does not depend on entry order.
    {
        std::mt19937 rng(20261225U);
        const char* names[]={"On Start","On Tick","Print","Integer","Add","Multiply","Greater Than","Branch","Sequence","Counter"};
        const char* cats[]={"Events","Output","Values","Math","Flow"};
        const char* queries[]={"on","t","in","math","int","e","ad","#3","1","nt er","values int","x","2","-1"};
        bool ok=true;
        for(int round=0;round<300&&ok;++round){
            std::vector<NodeSearchEntry> e;
            const int n=int(rng()%40U);
            for(int i=0;i<n;++i){
                NodeSearchEntry x;x.id=1U+rng()%60U;x.name=names[rng()%10U];x.category=cats[rng()%5U];
                if(rng()%2U)x.value=std::int64_t(rng()%7U)-2;
                e.push_back(x);
            }
            for(const char* q:queries){
                const auto hits=search_nodes(e,q);
                std::set<NodeId> seen;
                for(std::size_t i=0;i<hits.size();++i){
                    ok=ok&&hits[i].id!=0U&&seen.insert(hits[i].id).second;
                    if(i>0)ok=ok&&(hits[i-1].kind<hits[i].kind||(hits[i-1].kind==hits[i].kind&&hits[i-1].id<hits[i].id));
                }
                auto shuffled=e;std::shuffle(shuffled.begin(),shuffled.end(),rng);
                const auto again=search_nodes(shuffled,q);
                // A node listed twice with different fields can rank either way,
                // so compare only graphs where each id appears once.
                std::set<NodeId> unique_ids;for(const auto& x:e)unique_ids.insert(x.id);
                if(unique_ids.size()==e.size()){
                    ok=ok&&ids(again)==ids(hits);
                }
                // Stepping through the hits visits each once and comes back.
                NodeId cur=next_match(hits,0);std::set<NodeId> visited;
                for(std::size_t i=0;i<hits.size();++i){visited.insert(cur);cur=next_match(hits,cur);}
                ok=ok&&visited.size()==hits.size()&&(hits.empty()?cur==0U:cur==hits.front().id);
            }
        }
        check(ok,"10 random graphs");
    }

    if(failures==0)std::printf("blueprint_node_search_test: all checks passed\n");
    return failures==0?0:1;
}
