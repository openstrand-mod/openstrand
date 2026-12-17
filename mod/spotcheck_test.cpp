// spotcheck.h against a fake world: flat ground at z 100 (one-sided: hit only from above), boxes as rocks and walls
// (convex: no hit from a ray that starts inside one, as the physics query reports none from inside a shape).
#include "spotcheck.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::spotcheck;
using mod::groundz::Hit;
namespace {
struct Box {Vec3 lo,hi;};
struct World {
    double ground=100;std::vector<Box> boxes;size_t casts=0;bool fail=false;
    mod::groundz::RayCast cast(){
        return [this](const Vec3& f,const Vec3& t,uint32_t)->std::optional<std::vector<Hit>>{
            ++casts;if(fail)return std::nullopt;
            std::vector<Hit> out;const Vec3 d{t[0]-f[0],t[1]-f[1],t[2]-f[2]};
            if(f[2]>ground&&t[2]<=ground){const double k=(f[2]-ground)/(f[2]-t[2]);out.push_back({{f[0]+d[0]*k,f[1]+d[1]*k,ground},1,0});}
            for(const auto& b:boxes){
                bool inside=true;for(int i=0;i<3;++i)if(f[i]<=b.lo[i]||f[i]>=b.hi[i])inside=false;
                if(inside)continue;
                double t0=0,t1=1;bool miss=false;
                for(int i=0;i<3&&!miss;++i){
                    if(std::fabs(d[i])<1e-12){if(f[i]<b.lo[i]||f[i]>b.hi[i])miss=true;continue;}
                    double a=(b.lo[i]-f[i])/d[i],c=(b.hi[i]-f[i])/d[i];if(a>c)std::swap(a,c);
                    t0=std::max(t0,a);t1=std::min(t1,c);if(t0>t1)miss=true;}
                if(!miss)out.push_back({{f[0]+d[0]*t0,f[1]+d[1]*t0,f[2]+d[2]*t0},1,0});}
            return out;};}
};
Box rock(double x,double y,double half,double height,double base=100){return {{x-half,y-half,base-1},{x+half,y+half,base+height}};}
}
int main(){
    // Open ground: clear, no nudge.
    {World w;const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Clear&&s.support&&s.above<0.01);
     const auto n=nudge(w.cast(),{0,0,100},8);CHECK(!n.moved&&n.at[2]==100&&warning({0,0,100},n).empty());}
    // Under the ground by 0.5 m and by 5 m: underground (the ground over it, nothing at its height); nudged up its own column.
    {World w;for(double depth:{0.5,5.0}){
        const Vec3 p{0,0,100-depth};const auto s=classify(w.cast(),p,8);
        CHECK(s.verdict==Verdict::Underground&&!s.support&&std::fabs(s.above-depth)<0.01);
        const auto n=nudge(w.cast(),p,8);CHECK(n.moved&&n.metres<0.01&&std::fabs(n.at[2]-100)<0.01&&n.after.verdict==Verdict::Clear);
        CHECK(warning(p,n).find("underground")!=std::string::npos);}}
    // 0.2 m under: within UnderM, clear (the ground's own unevenness).
    {World w;CHECK(classify(w.cast(),{0,0,99.8},8).verdict==Verdict::Clear);}
    // Inside a 1.5 m rock standing on the ground: a surface over the point, on the ground: inside; nudged off it, near.
    {World w;w.boxes.push_back(rock(0,0,0.6,1.5));
     const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Inside&&s.support&&std::fabs(s.above-1.5)<0.01);
     const auto n=nudge(w.cast(),{0,0,100},8);CHECK(n.moved&&n.metres<=1.5+1e-9&&n.after.verdict==Verdict::Clear&&std::fabs(n.at[2]-100)<0.01);
     CHECK(n.at[0]*n.at[0]+n.at[1]*n.at[1]>0.6*0.6);}
    // Inside a 6 m pillar: its top is higher than a low roof, but nothing is seen going up from inside it.
    {World w;w.boxes.push_back(rock(0,0,1.0,6));
     const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Inside&&s.roof<0&&std::fabs(s.above-6)<0.01);
     const auto n=nudge(w.cast(),{0,0,100},8);CHECK(n.moved&&n.metres>1.0&&n.metres<=2.5+1e-9&&n.after.verdict==Verdict::Clear);}
    // Next to a wall (0.3 m away, one side): one or two closed directions, clear.
    {World w;w.boxes.push_back({{0.3,-20,99},{1.3,20,105}});
     const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Clear&&s.closed>=1);}
    // Under a thick low slab (its top 3.5 m up, its ceiling 1.8 m): the roof ray finds it.
    {World w;w.boxes.push_back({{-5,-5,101.8},{5,5,103.5}});
     const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Inside&&std::fabs(s.roof-1.8)<0.01);}
    // Under a bridge 8 m up: not judged by it (clear).
    {World w;w.boxes.push_back({{-5,-30,108},{5,30,109}});CHECK(classify(w.cast(),{0,0,100},8).verdict==Verdict::Clear);}
    // A gap 1.2 m wide between two rocks: the nudge skips the rock next door (each candidate is judged) and stays near.
    {World w;w.boxes.push_back(rock(0,0,0.6,1.5));w.boxes.push_back(rock(1.6,0,0.6,1.5));w.boxes.push_back(rock(-1.6,0,0.6,1.5));
     const auto n=nudge(w.cast(),{0,0,100},8);CHECK(n.moved&&n.after.verdict==Verdict::Clear);
     const double ax=std::fabs(n.at[0]),ay=std::fabs(n.at[1]);
     CHECK(ay>=0.6||(ax>0.6&&ax<1.0));   // not in any of the three rocks
     CHECK(n.after.closed==0);           // of the ring's clear points, the most open (not the crack between two rocks)
     CHECK(std::fabs(n.at[2]-100)<0.01);  // on the ground, not on a rock's top
     CHECK(n.metres<=1.5+1e-9);}
    // In a pit 0.6 m wide, solid rock 3 m tall all round within the radius: walled in, kept, with the warning saying so.
    {World w;for(const Box& b:{Box{{0.3,-7,99},{7,7,103}},Box{{-7,-7,99},{-0.3,7,103}},Box{{-0.3,0.3,99},{0.3,7,103}},Box{{-0.3,-7,99},{0.3,-0.3,103}}})w.boxes.push_back(b);
     const auto s=classify(w.cast(),{0,0,100},8);CHECK(s.verdict==Verdict::Inside&&s.closed>=ClosedOf);
     const auto n=nudge(w.cast(),{0,0,100},8);CHECK(!n.moved&&n.at[0]==0&&warning({0,0,100},n).find("no clear point")!=std::string::npos);}
    // Nothing under the point (a cliff, open water): noground.
    {World w;CHECK(classify(w.cast(),{0,0,110},8).verdict==Verdict::NoGround);}
    // No query, or a query that does not run: unknown, never moved.
    {World w;w.fail=true;CHECK(classify(w.cast(),{0,0,100},8).verdict==Verdict::Unknown);
     CHECK(!nudge(w.cast(),{0,0,100},8).moved&&classify(nullptr,{0,0,100},8).verdict==Verdict::Unknown);}
    // Candidates: nearest first, every ring.
    {const auto c=candidates({0,0,0});CHECK(c.size()==Rings.size()*NudgeDirs);
     for(size_t i=1;i<c.size();++i)CHECK(std::hypot(c[i][0],c[i][1])+1e-9>=std::hypot(c[i-1][0],c[i-1][1]));
     CHECK(std::fabs(std::hypot(c.back()[0],c.back()[1])-NudgeMaxM)<1e-9);}
    // The lab line.
    {auto p=parse("spotcheck 1 2 3; 4 5 6 run","run");CHECK(p&&p->size()==2&&(*p)[1][2]==6);
     CHECK(!parse("spotcheck 1 2 run","run")&&!parse("spotcheck 1 2 3","run")&&!parse("spotcheck x 2 3 run","run")&&!parse("ray 1 2 3 run","run"));
     World w;w.boxes.push_back(rock(0,0,0.6,1.5));const auto n=nudge(w.cast(),{0,0,100},8);
     const auto r=row({0,0,100},n);CHECK(r.find("SPOTCHECK 0.00 0.00 100.00 verdict inside above 1.50 support 1")==0&&r.find(" after clear ")!=std::string::npos);}
    if(failures)return 1;std::puts("spotcheck tests passed");return 0;
}
