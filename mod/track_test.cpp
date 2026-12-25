// A route as something large goes along it (track.h).
#include "track.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace mod;using track::Ends;using track::Track;using track::Vec3;
static double apart(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
int main(){
    const std::vector<Vec3> square{{0,0,10},{100,0,10},{100,100,30},{0,100,10}};
    // It goes through every point, is round at the corners, never jumps and never jerks round.
    for(const Ends e:{Ends::Loop,Ends::Back,Ends::Once}){const Track t(square,e);CHECK(t.any()&&t.length()>(e==Ends::Loop?390:290)&&t.length()<(e==Ends::Loop?470:350));
        for(auto& p:square){double least=1e9;for(double m=0;m<=t.length();m+=.25)least=std::min(least,apart(t.at(m).at,p));CHECK(least<.6);}
        Vec3 last=t.at(0).at,way=t.at(0).ahead;for(double m=.25;m<t.length();m+=.25){const auto a=t.at(m);CHECK(apart(a.at,last)<.26&&std::fabs(std::hypot(a.ahead[0],a.ahead[1],a.ahead[2])-1)<1e-9&&apart(a.ahead,way)<.09);last=a.at;way=a.ahead;}}
    {const Track t(square,Ends::Loop);CHECK(apart(t.at(0).at,t.at(t.length()).at)<1e-6&&apart(t.at(-3).at,t.at(t.length()-3).at)<1e-6&&apart(t.at(0).ahead,t.at(t.length()).ahead)<1e-6);}
    // In time: an even pace, quicker and slower at its ends, a rest there, and back.
    {const Track t({{0,0,0},{100,0,0}},Ends::Back);CHECK(std::fabs(t.length()-100)<.01);double last=0,most=0;for(double s=0;s<80;s+=.05){const auto n=t.now(s,10,5);most=std::max(most,std::fabs(n.metres-last)/.05);last=n.metres;}CHECK(most<10.01&&most>9.9);
     CHECK(t.now(0,10,5).metres==0&&std::fabs(t.now(12,10,5).metres-100)<.01&&std::fabs(t.now(16.9,10,5).metres-100)<.01&&!t.now(16.9,10,5).back&&t.now(17.5,10,5).back&&t.now(23,10,5).metres<60&&std::fabs(t.now(29.5,10,5).metres)<.01&&!t.now(34.5,10,5).back);}
    {const Track t({{0,0,0},{100,0,0}},Ends::Once);CHECK(std::fabs(t.now(500,10,5).metres-100)<1e-9&&std::fabs(t.now(6,10,0).metres-50)<.01);const Track s({{0,0,0},{4,0,0}},Ends::Once);CHECK(std::fabs(s.now(60,30,0).metres-4)<1e-9&&s.now(.1,30,0).metres<.2);}   // a short one is over before it is quick
    {const Track t(square,Ends::Loop);CHECK(std::fabs(t.now(102,8,3).metres-(8+800))<1e-6);}
    // Two points make no round, one no way at all; the same point twice counts once.
    CHECK(Track({{0,0,0},{50,0,0}},Ends::Loop).ends()==Ends::Back&&!Track({{0,0,0}},Ends::Loop).any()&&!Track({{0,0,0},{.1,0,0}},Ends::Back).any()&&Track().length()==0&&Track({{0,0,0},{0,0,0},{50,0,0},{50,50,0},{0,0,0}},Ends::Loop).length()<190);
    if(!failures)std::puts("PASS: a route as something large goes along it");
    return failures?1:0;}
