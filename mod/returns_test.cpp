// When somebody has fallen (returns.h). The MUTANT_RETURNS_* build must fail.
#include "returns.h"
#include "../common/test_support.h"
using namespace mod::returns;
int main(){
    auto run=[](Falls& f,uint64_t& t,double from,double to,double speed,std::optional<double> ground,unsigned more){int n=0;double z=from;const double dir=to<from?-1:1;while(dir*(to-z)>1e-9){z+=dir*speed*.05;if(dir*(z-to)>0)z=to;t+=50;n+=f.step({t,z,ground&&z-*ground<.45?std::optional<double>(ground):ground,true},more);}return n;};
    auto stand=[](Falls& f,uint64_t& t,double z,int ms,unsigned more){int n=0;for(int i=0;i<ms;i+=50){t+=50;n+=f.step({t,z,z,true},more);}return n;};
    {Falls f;uint64_t t=1000;CHECK(stand(f,t,20,400,5)==0&&f.stands());CHECK(run(f,t,20,16,8,9.,5)==0);CHECK(run(f,t,16,13,9,9.,5)==1);CHECK(run(f,t,13,9.6,9,9.,5)==0);CHECK(stand(f,t,9,400,5)==0&&f.stands());}   // once, five metres down
    {Falls f;uint64_t t=1000;stand(f,t,20,400,5);CHECK(run(f,t,20,16.5,8,16.5,5)==0&&stand(f,t,16.5,400,5)==0);CHECK(run(f,t,16.5,12.5,8,12.5,5)==0);}                                                             // two small ones are none
    {Falls f;uint64_t t=1000;stand(f,t,20,400,5);int n=0;for(double z=20;z>2;z-=.1){t+=100;n+=f.step({t,z,z,true},5);}CHECK(n==0);}                                                                                  // walked down a hill
    {Falls f;uint64_t t=1000;stand(f,t,20,400,0);CHECK(run(f,t,20,2,15,1.,0)==0);Falls g;t=1000;CHECK(run(g,t,20,2,15,1.,5)==0);}                                                                                   // not asked for; never stood anywhere yet
    {Falls f;uint64_t t=1000;stand(f,t,20,400,5);t+=50;f.step({t,19,1.,false},5);CHECK(run(f,t,19,5,9,1.,5)==0);stand(f,t,5,400,5);t+=5000;CHECK(!f.step({t,-20,-30.,true},5));}                                       // held, or put somewhere
    {Falls f;uint64_t t=1000;stand(f,t,20,400,5);CHECK(run(f,t,20,26,6,20.,5)==0&&run(f,t,26,15.5,9,1.,5)==0&&run(f,t,15.5,14,9,1.,5)==1);}                                                                            // up first: the place he stood on counts
    if(failures)return 1;
    std::puts("PASS: who has fallen, and how far");return 0;}
