// The best run to run against (rival.h): his clock against the track's, where he is between two places, his time at each checkpoint, the
// difference at each of this player's own, and answers that say nothing.
#include "rival.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;
static jobs::Job course(){jobs::Job j;j.start.at={100,10,200};j.start.radius=5;for(int i=1;i<=3;++i){jobs::Checkpoint c;c.id="c"+std::to_string(i);c.at={100.+60*i,10,200};c.radius=5;j.checkpoints.push_back(c);}return j;}
static std::string answer(const jobs::Job& j,const jobs::Track& t,uint64_t ms,const char* name="Host Sam",const char* mine="false"){return "{\"id\":\"abc\",\"digest\":\"d\",\"mode\":\"race\",\"name\":\""+std::string(name)+"\",\"ms\":"+std::to_string(ms)+",\"mine\":"+mine+",\"track\":\""+jobs::encodeTrack(t,j.start.at)+"\"}";}
int main(){
    const auto j=course();
    // He waits 4 s in the start zone, then runs 6 m a second: a place every 2 s.
    jobs::Track t;for(int i=0;i<=17;++i){jobs::TrackPoint p;p.ms=uint64_t(2000*i);p.at={100.+std::max(0,2*i-4)*6.,10.+i,200};t.points.push_back(p);}
    const uint64_t ms=30000;std::string why;const auto b=rival::bestOf(answer(j,t,ms),j,&why);CHECK(b.has_value());if(!b)return 1;
    CHECK(b->lead==4000&&b->passes.size()==3&&b->name=="Host Sam"&&!b->mine);
    {const auto a=rival::spot(*b,0),c=rival::spot(*b,5000),d=rival::spot(*b,30000),over=rival::spot(*b,90000),before=rival::spot(*b,-9000);
     CHECK(a&&c&&d&&over&&before&&std::fabs((*a)[0]-100)<.6&&std::fabs((*c)[0]-130)<.6&&std::fabs((*c)[1]-200)<.01&&std::fabs((*c)[2]-14.5)<.6&&std::fabs((*d)[0]-280)<.6&&(*over)[0]==(*d)[0]&&std::fabs((*before)[0]-100)<.6);}
    // Within five and a bit metres of each checkpoint, 60 m apart: ten seconds.
    CHECK(std::llabs(b->passes[0]-9000)<=300&&std::llabs(b->passes[1]-19000)<=300&&std::llabs(b->passes[2]-29000)<=300);
    // Smooth: no step between two looks is longer than he runs.
    {auto last=rival::spot(*b,1000);for(int64_t c=1050;c<30000;c+=50){const auto now=rival::spot(*b,c);CHECK(now&&std::hypot((*now)[0]-(*last)[0],(*now)[1]-(*last)[1])<.6);last=now;}}
    {rival::Gap g;std::vector<bool> r(3,false);CHECK(!g.tick(&*b,r,1000));r[0]=true;const auto x=g.tick(&*b,r,uint64_t(b->passes[0]+1200));CHECK(x&&*x==1200&&g.done()==1&&!g.tick(&*b,r,20000));
     r[1]=true;const auto y=g.tick(&*b,r,uint64_t(b->passes[1]-300));CHECK(y&&*y==-300&&rival::said(*y,*b)=="0.3 s ahead of Host Sam"&&rival::said(*x,*b)=="1.2 s behind Host Sam"&&rival::said(20,*b)=="Level with Host Sam"&&rival::said(61500,*b)=="1:01.5 behind Host Sam");
     r[2]=true;CHECK(!g.tick(nullptr,r,30000)&&g.done()==3);
     rival::Gap late;CHECK(!late.tick(&*b,r,5000)&&late.done()==3);}                                                  // joined with some done already: nothing to say
    // Away in an arena he is not shown, and no jump is drawn; the checkpoint he never came near has no time.
    {auto u=t;u.points[6].suspended=u.points[7].suspended=true;const auto c=rival::bestOf(answer(j,u,ms),j);CHECK(c&&!rival::spot(*c,9000)&&rival::spot(*c,20000));
     auto w=t;for(size_t i=9;i<w.points.size();++i)w.points[i].at.z+=5000;const auto d=rival::bestOf(answer(j,w,ms),j);CHECK(d&&!rival::spot(*d,13000)&&d->passes[1]==-1&&d->passes[0]>0);
     rival::Gap g;std::vector<bool> r(3,false);g.tick(&*d,r,0);r[1]=true;CHECK(!g.tick(&*d,r,9000));}
    CHECK(rival::bestOf(answer(j,t,ms,"Ann","true"),j)->mine);
    for(auto bad:{std::string("{}"),std::string("nothing"),std::string("{\"ms\":5,\"track\":\"DJT1-0\"}"),answer(j,{},ms)})CHECK(!rival::bestOf(bad,j,&why)&&!why.empty());
    if(failures)return 1;
    std::puts("rival: his clock, his places, his time at each checkpoint, the difference, away, jumps and answers that say nothing");
}
