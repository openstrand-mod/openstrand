// Shared pain (pain.h): what is said, what it takes from the others, and that it does not go to and fro.
#include "pain.h"
#include <cstdio>
#include <vector>
#include "../common/test_support.h"
using namespace mod;
int main(){
    CHECK(pain::partOf(pain::word(.25))==.25&&pain::word(0)==1&&pain::word(3)==1000&&pain::partOf(65535)==1);
    CHECK(std::fabs(pain::left(.9,.2,100)-.7)<1e-9&&std::fabs(pain::left(.9,.2,50)-.8)<1e-9&&pain::left(.3,.9,100)==pain::Keeps&&pain::left(.05,.9,100)==.05);
    // One blow is said once; what heals is not said; a load in between is no loss.
    {pain::Pain p;uint64_t t=1000;CHECK(!p.step(t,1.));CHECK(p.step(t+=150,.8)==pain::word(.2)&&!p.step(t+=150,.8)&&!p.step(t+=150,.95)&&!p.step(t+=700,.95));CHECK(!p.step(t+=150,std::nullopt)&&!p.step(t+=150,.4)&&!p.step(t+=700,.4));
     // A little at a time adds up, and no more than one word in a while.
     double have=.9;unsigned words=0;double said=0;p.step(t+=150,have);for(int i=0;i<40;++i)if(const auto w=p.step(t+=150,have-=.004)){++words;said+=pain::partOf(*w);}CHECK(words>=6&&words<=12&&std::fabs(said-.16)<.02);}
    // Three of them: what one loses each of the others loses once, and nothing comes back; the one who is nearly gone lives.
    {std::vector<pain::Pain> p(3);std::vector<double> blood{1,1,.2};std::vector<double> shown=blood;std::vector<std::pair<int,uint16_t>> sent;unsigned words=0;
     for(uint64_t t=1000;t<20000;t+=100){if(t==3000)blood[0]-=.3;
         for(int i=0;i<3;++i)if(const auto w=p[size_t(i)].step(t,shown[size_t(i)])){sent.push_back({i,*w});++words;}
         shown=blood;                                      // (the game shows what was set a moment later)
         for(auto& [who,w]:sent)for(int i=0;i<3;++i)if(i!=who){auto& b=blood[size_t(i)];const double l=pain::left(b,pain::partOf(w),100);p[size_t(i)].took(b-l,t);b=l;}
         sent.clear();}
     CHECK(words==1&&std::fabs(blood[0]-.7)<1e-9&&std::fabs(blood[1]-.7)<1e-3&&std::fabs(blood[2]-pain::Keeps)<1e-9);}
    if(!failures)std::puts("pain tests passed");
    return failures?1:0;}
