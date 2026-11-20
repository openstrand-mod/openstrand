// Lost cargo notices (lostcargo.h): the server's answer read strictly, one line per porter per answer, nothing that was
// there before the game ran, each delivery once, the reader on its own thread stopping when the token is refused.
#include "lostcargo.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
using namespace mod::lostcargo;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"lost cargo oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static std::string answer(const std::string& version,const std::string& delivered,bool full=false){
    return "{\"format\":1,\"on\":true,\"version\":\""+version+"\",\"full\":"+(full?"true":"false")+",\"delivered\":["+delivered+"]}";}
static std::string one(const std::string& id,const std::string& by,int cases=2,int likes=10){
    return "{\"id\":\""+id+"\",\"by\":\""+by+"\",\"cases\":"+std::to_string(cases)+",\"likes\":"+std::to_string(likes)+",\"at\":5}";}
static void parsing(){
    auto a=parse(answer("e-3",one("m1","Bob")));CHECK(a&&a->on&&a->version=="e-3"&&a->delivered.size()==1&&a->delivered[0].by=="Bob"&&a->delivered[0].cases==2&&a->delivered[0].likes==10);
    for(auto bad:{std::string("{}"),std::string("[]"),answer("e-3","{\"id\":\"m1\"}"),answer("e-3",one("","Bob")),answer("e-3",one("m1","Bob",-1)),answer("e-3",one("m1","Bob",1,-5)),
                  answer("e-3","{\"id\":\"m1\",\"by\":7,\"cases\":1,\"likes\":1}"),std::string("{\"format\":2,\"on\":true,\"version\":\"v\",\"full\":true,\"delivered\":[]}"),std::string("not json")})
        CHECK(!parse(bad));
}
static void telling(){
    CHECK(sentence("Bob",1,2,10)==u"Bob delivered your lost cargo: 2 cases, 10 likes.");
    CHECK(sentence("Bob",3,1,0)==u"Bob delivered 3 of your lost cargo: 1 case.");
    CHECK(sentence("",1,1,1)==u"A porter delivered your lost cargo: 1 case, 1 like.");
    CHECK(sentence("B\xc3\xa9o\x01",1,1,1)==u"Béo? delivered your lost cargo: 1 case, 1 like.");
    Tracker t;
    // The first answer is what was there before: nothing is told, but it is known.
    CHECK(t.take(*parse(answer("e-3",one("m1","Bob"),true))).empty()&&t.since()=="e-3");
    // New ones, one line per porter; what was told before is not told again.
    auto lines=t.take(*parse(answer("e-5",one("m1","Bob")+","+one("m2","Carl",1,10)+","+one("m3","Bob",3,10))));
    CHECK(lines.size()==2&&lines[0]==u"Carl delivered your lost cargo: 1 case, 10 likes."&&lines[1]==u"Bob delivered your lost cargo: 3 cases, 10 likes."&&t.since()=="e-5");
    CHECK(t.take(*parse(answer("e-6",one("m2","Carl")+","+one("m3","Bob")))).empty());
    unsigned f=0;CHECK(delayAfter(200,true,f)==PollMs&&f==0&&delayAfter(0,false,f)>PollMs&&f==1&&delayAfter(403,false,f)==0&&delayAfter(401,false,f)==0);
    for(int i=0;i<10;++i)CHECK(delayAfter(500,false,f)<=BackoffMs);
}
static void reading(){
    // The reader asks with the last version, tells the second answer's deliveries, and stops on a refused token.
    std::atomic<int> calls{0};std::vector<std::string> targets;std::mutex m;
    {
        Reader r("/P",[&](const std::string& target)->Fetched{
            {std::lock_guard<std::mutex> g(m);targets.push_back(target);}
            const int n=++calls;
            if(n==1)return {200,answer("e-1",one("m0","Ann"),true)};
            if(n==2)return {200,answer("e-2",one("m1","Bob"))};
            return {403,"{}"};},[](int status,bool good,unsigned& f){return delayAfter(status,good,f)?uint64_t(1):uint64_t(0);});
        std::vector<std::u16string> got;
        for(int i=0;i<200&&!r.counters().refused;++i)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        got=r.lines();auto k=r.counters();
        CHECK(k.refused&&k.answers==2&&k.told==1);
        CHECK(got.size()==1&&got[0]==u"Bob delivered your lost cargo: 2 cases, 10 likes.");
        auto logs=r.logs();CHECK(!logs.empty());
    }
    std::lock_guard<std::mutex> g(m);
    CHECK(targets.size()==3&&targets[0]=="/P/coop/lost"&&targets[1]=="/P/coop/lost?since=e-1"&&targets[2]=="/P/coop/lost?since=e-2");
}
int main(){
    parsing();telling();reading();
    if(failures){std::fprintf(stderr,"%u lost cargo checks failed\n",failures);return 1;}
    std::puts("lost cargo notices: ok");return 0;
}
