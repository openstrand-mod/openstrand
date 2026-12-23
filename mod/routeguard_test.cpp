// The route guard (routeguard.h): the ranges before the game numbers them again, and the game's own numbering run on them (its steps at 0x3409f20, written
// out) over and over. Each MUTANT_ROUTEGUARD_* build must fail.
#include "routeguard.h"
#include "../common/test_support.h"
using namespace mod::routeguard;
static Range r(uint64_t order,int32_t b,int32_t e,bool closed){Range x;x.order=order;x.begin=b;x.end=e;x.closed=closed;return x;}
// What the game does: mark the points in use, number them, move the ranges to the new numbers. False when it reads outside its list.
static bool numbers(std::vector<Range>& ranges,int32_t& points){
    std::vector<int32_t> mark(size_t(points),-1);
    for(auto& x:ranges)for(int32_t i=x.begin;i<x.end;++i){if(i<0||i>=points)return false;mark[size_t(i)]=i;}
    int32_t used=0;for(auto& m:mark)if(m>=0)m=used++;
    for(auto& x:ranges){const int32_t was=x.begin;int32_t to=used;if(was<points){if(was<0)return false;to=mark[size_t(was)];}x.begin=to;x.end=to+(x.end-was);}
    points=used;return true;
}
int main(){
    // The way it breaks without the guard: an empty closed range inside the list gets -1, and the next numbering reads in front of the list.
    {std::vector<Range> v{r(1,0,4,false),r(2,6,6,true)};int32_t points=8;CHECK(numbers(v,points)&&v[1].begin==-1&&!numbers(v,points));}
    // With it: the empty one is gone, the rest keeps its points and its order, and the game can number as often as it likes.
    {std::vector<Range> v{r(1,0,4,false),r(2,6,6,true),r(3,4,6,true),r(4,2,2,false)};int32_t points=8;
     auto m=mend(v.data(),int32_t(v.size()),points);v.resize(size_t(m.kept));
     CHECK(m.changed&&m.left==1&&m.cut==0&&v.size()==3&&v[0].order==1&&v[1].order==3&&v[2].order==4&&v[1].begin==4&&v[1].end==6);
     CHECK(v[2].begin==8&&v[2].end==8);   // open and empty: where the next point goes
     for(int i=0;i<4;++i){mend(v.data(),int32_t(v.size()),points);CHECK(numbers(v,points));}
     CHECK(points==6&&v[0].end-v[0].begin==4&&v[1].end-v[1].begin==2);}
    // A save that has it already: a stray number, a range half outside.
    {std::vector<Range> v{r(1,-2144104848,-2144104848,true),r(2,3,40,true),r(3,-5,2,false)};int32_t points=6;
     auto m=mend(v.data(),3,points);v.resize(size_t(m.kept));CHECK(m.cut==3&&m.left==1&&v.size()==2&&v[0].begin==3&&v[0].end==6&&v[1].begin==0&&v[1].end==2&&numbers(v,points));}
    // Nothing wrong: nothing written. Lists that are not as known: left to the game, and counted.
    {std::vector<Range> v{r(1,0,4,false),r(2,4,6,true)};Lists l;l.ranges=2;l.rangeRoom=4;l.range=v.data();l.points=6;CHECK(!mend(l)&&l.ranges==2&&counts().mends==0);
     v[1]=r(2,5,5,true);CHECK(mend(l)&&l.ranges==1&&counts().mends==1&&counts().left==1);
     for(auto odd:{Lists{-1,4,v.data(),6,6,nullptr},Lists{2,1,v.data(),6,6,nullptr},Lists{1,4,nullptr,6,6,nullptr},Lists{1,4,v.data(),-3,6,nullptr}}){Lists o=odd;CHECK(!mend(o)&&o.ranges==odd.ranges);}
     CHECK(counts().odd==4);Lists none;CHECK(!mend(none)&&counts().odd==4);}
    CHECK(Site.expect.size()>=14);
    if(failures)return 1;
    std::puts("PASS: order routes mended before the game numbers them again");return 0;
}
