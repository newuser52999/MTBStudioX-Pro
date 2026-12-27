// Generate demonstrations by playing both controllers in MatchRuntime, then
// clone the defending player's decisions into a small deterministic CART model.
#include "defense.hpp"
#include <fstream>
#include <iostream>
#include <vector>
#include <string>

namespace {
using namespace mtb;
using namespace mtb::defense;
struct Sample {Observation x; Action y;};
using Samples=std::vector<Sample>;
using Counts=std::array<int,ActionCount>;
constexpr const char* actions[]={"Wait","Close","Guard","Cover","Jab","Uppercut","SideKick"};
constexpr const char* styles[]={"rush","stagger","advance","spacing","delay"};

// The demonstrator is never linked into the editor.
Action expert(const Observation& x){
    if(x[Contact]){
        if(x[Gap]>280)return Close;
        if(x[Gap]>224)return SideKick;
        if(x[Gap]<180&&x[Remaining]>=32)return Uppercut;
        return Jab;
    }
    if(x[Age]<3)return Wait;
    if(x[BeyondReach]>12)return Close;
    if(x[UntilHit]>6)return Wait;
    return x[BeyondReach]>=0||x[Gap]>280?Cover:Guard;
}
void require(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
Samples demonstrate(std::ostream* csv){
    Samples rows;
    if(csv)*csv<<"episode,style,move,variant,tick,p1_x,p2_x,p1_buttons,p2_buttons,p1_axis,p2_axis,"
        "blocked,gap_q4,beyond_reach_q4,until_hit,active_left,remaining,age,label,p1_hp_after,p2_hp_after\n";
    int episode=0;
    for(int style=0;style<5;++style)for(unsigned move=1;move<=5;++move)for(int v=0;v<4;++v){
        ++episode;
        const auto& technique=martial::moves[move];
        fighting::MatchRuntime match;
        require(match.reset(fighting::TeamSize::Solo),"reset");martial::install(match);
        // Balanced starts on both sides, with an approach, hesitation or retreat.
        const bool reversed=(v+style)%2!=0;
        const double base[]={14.,34.,48.,technique.reach+2.5};
        const int start=8+style*3+v;
        auto travel=[&](int t){
            switch(style){
                case 0:return 1.;
                case 1:return t%6<3?.75:0.;
                case 2:return .5;
                case 3:return t<start-4?-.25:.5;
                default:return t>=start-3?.75:0.;
            }
        };
        double gap=base[v]+(style-2)*.5;
        for(int t=0;t<start;++t)gap+=1.5*travel(t);
        martial::Bounds p{{{245,0,40,100},{285+gap,0,40,100}}};
        if(reversed)std::swap(p[0],p[1]);
        bool blocked=false,hit=false;
        int counters=0;
        for(int t=0;t<start+int(technique.duration)+50;++t){
            input::GamepadState attacker{};
            attacker.connected=true;
            if(t<start)attacker.lx=(reversed?-1.:1.)*travel(t);
            if(t==start)attacker.buttons=technique.button;
            if(style==2&&t>start&&t<start+4)attacker.lx=reversed?-.5:.5;
            const auto x=observe(match,p,blocked);
            const bool eligible=match.attacking(1)&&!match.attacking(2)&&
                (blocked||x[ActiveLeft]>0)&&!counters;
            const Action a=eligible?expert(x):Wait;
            if(eligible)rows.push_back({x,a});
            const auto defender=pad(a,p);
            const auto previous=p;
            if(counter(a))++counters;
            martial::step(match,p,t+1,{attacker,defender});
            const auto h1=match.roster().active_health(1),h2=match.roster().active_health(2);
            require(h1&&h2,"unexpected KO");
            if(h2->hp<1000&&!blocked){
                require(h2->blocking&&1000-h2->hp==technique.damage/4,"unguarded hit "+std::to_string(episode));
                blocked=true;
            }
            if(csv){
                *csv<<episode<<','<<styles[style]<<','<<move<<','<<v<<','<<t<<','<<previous[0].x<<','
                    <<previous[1].x<<','<<attacker.buttons<<','<<defender.buttons<<','<<attacker.lx<<','<<defender.lx;
                for(int value:x)*csv<<','<<value;
                *csv<<','<<(eligible?actions[a]:"-")<<','<<h1->hp<<','<<h2->hp<<'\n';
            }
            if(h1->hp<1000){hit=true;break;}
        }
        require(blocked&&counters==1&&hit,"missing block or counter in episode "+std::to_string(episode));
    }
    require(episode==100,"expected 100 demonstrations");
    return rows;
}

// Pick the largest reduction in weighted Gini impurity. Stable feature order
// and integer thresholds make the emitted inference tree portable.
double purity(const Counts& counts,int n){
    double sum=0;
    for(int k:counts)sum+=double(k)*k;
    return sum/n;
}
int fit(std::vector<Node>& tree,Samples data,int depth=0){
    Counts total{};
    for(const auto& row:data)++total[row.y];
    const int size=int(data.size()),index=int(tree.size());
    const auto majority=std::max_element(total.begin(),total.end());
    tree.push_back({-1,0,0,0,Action(majority-total.begin())});
    if(*majority==size||depth==10)return index;
    double best=purity(total,size);
    int feature=-1,threshold=0;
    for(int f=0;f<FeatureCount;++f){
        std::sort(data.begin(),data.end(),[f](const Sample& a,const Sample& b){return a.x[f]<b.x[f];});
        Counts left{},right=total;
        for(int j=1;j<size;++j){
            ++left[data[j-1].y];--right[data[j-1].y];
            const int lo=data[j-1].x[f],hi=data[j].x[f];
            if(lo==hi)continue;
            const double score=purity(left,j)+purity(right,size-j);
            if(score>best+1.e-9){feature=f;threshold=lo+(hi-lo)/2;best=score;}
        }
    }
    if(feature<0)return index;
    Samples left,right;
    for(const auto& row:data)(row.x[feature]<=threshold?left:right).push_back(row);
    const int l=fit(tree,std::move(left),depth+1),r=fit(tree,std::move(right),depth+1);
    tree[index]={feature,threshold,l,r,Wait};
    return index;
}
}
int main(int argc,char** argv){
    try{
        if(argc!=3){std::cerr<<"Usage: train_defense defense_tree.inc demonstrations.csv\n";return 2;}
        std::ofstream csv(argv[2]);csv.exceptions(std::ios::failbit|std::ios::badbit);
        const auto data=demonstrate(&csv);csv.close();
        std::vector<Node> tree;
        fit(tree,data);
        unsigned correct=0;
        for(const auto& row:data)correct+=predict(tree,row.x)==row.y;
        require(correct==data.size(),"incomplete fit");
        std::ofstream out(argv[1]);out.exceptions(std::ios::failbit|std::ios::badbit);
        out<<"// Generated by train_defense from 100 scripted MatchRuntime demonstrations.\n";
        for(const auto& n:tree)
            out<<"{"<<n.feature<<","<<n.threshold<<","<<n.left<<","<<n.right<<","<<actions[n.action]<<"},\n";
        out.close();
        std::cout<<"100 blocks followed by landed counters, "<<correct<<" labelled decisions, "<<tree.size()<<" nodes\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
