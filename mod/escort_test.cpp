// Something along a route that only goes on while somebody is with it (escort.h).
#include "escort.h"
#include "../common/test_support.h"
#include <cstdio>
#include <vector>
using namespace mod;using escort::Roll;using track::Vec3;
static std::shared_ptr<const track::Track> way(){return std::make_shared<const track::Track>(std::vector<Vec3>{{0,0,10},{100,0,10},{100,100,30}},track::Ends::Once);}
int main(){
    const auto t=way();const double all=t->length();
    // Nobody is with it: it stands. With one it goes at its pace, stops soon after they are gone, and is there in the end.
    {Roll r(t,4,12);for(int i=0;i<50;++i)r.step(.1,0,false);CHECK(r.on()&&r.metres()==0&&r.speed()==0&&r.with({5,5,12})&&!r.with({13,0,10})&&!r.with({0,0,30}));
     double most=0,last=0;for(int i=0;i<100;++i){r.step(.1,1,false);most=std::max(most,(r.metres()-last)/.1);last=r.metres();}CHECK(r.metres()>36&&r.metres()<39&&most<4.01&&r.with({38,5,10})&&!r.with({0,0,10}));
     for(int i=0;i<10;++i)r.step(.1,0,false);CHECK(r.speed()==0&&r.metres()<last+2);last=r.metres();for(int i=0;i<30;++i)r.step(.1,0,false);CHECK(r.metres()==last);
     for(int i=0;i<30;++i)r.step(.1,1,true);CHECK(r.metres()==last);                                                          // an enemy holds it up, whoever is with it
     for(int i=0;i<900&&!r.there();++i){r.step(.1,1,false);}CHECK(r.there()&&r.metres()==all&&r.left()==0&&r.part()==escort::Steps);r.step(.1,3,false);CHECK(r.metres()==all&&r.speed()==0);}
    // More of them are quicker, and never more than twice as quick.
    {double far[6]{};for(unsigned n=1;n<=5;++n){Roll r(t,4,12);for(int i=0;i<100;++i)r.step(.1,n,false);far[n]=r.metres();}CHECK(far[2]>far[1]*1.15&&far[3]>far[2]*1.1&&far[5]>far[4]*1.05&&far[5]<far[1]*2.05);Roll many(t,4,12);for(int i=0;i<100;++i)many.step(.1,40,false);CHECK(many.metres()==far[5]);}
    // Two games that see different things come to the same place by what the one says: bit by bit, or at once for whoever comes late.
    {Roll a(t,4,12),b(t,4,12);double most=0;for(int i=0;i<300;++i){a.step(.1,1,false);const double was=b.metres();b.step(.1,i<20?0:1,false);most=std::max(most,(b.metres()-was)/.1);if(i%15==0)b.heard(a.part());}CHECK(std::fabs(a.metres()-b.metres())<.6&&most<6.01);
     Roll late(t,4,12);late.heard(a.part());late.step(.1,0,false);CHECK(std::fabs(late.metres()-a.metres())<.1);
     Roll back(t,4,12);for(int i=0;i<100;++i)back.step(.1,1,false);back.heard(0);for(int i=0;i<10;++i)back.step(.1,0,false);CHECK(back.metres()<4);}
    for(unsigned r:{0u,7u,15u})for(unsigned p:{0u,1u,1024u,2047u})for(bool g:{false,true}){const uint16_t w=escort::word(r,g,p);CHECK(escort::routeOf(w)==r&&escort::partOf(w)==p&&escort::goesOf(w)==g);}
    {Roll none;none.step(1,1,false);none.heard(100);CHECK(!none.on()&&none.metres()==0&&!none.there()&&!none.with({0,0,0})&&none.part()==0);}
    if(!failures)std::puts("PASS: something that only goes on while somebody is with it");
    return failures?1:0;}
