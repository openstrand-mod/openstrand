// Map markers shared (groupmarkers.h), without a game: which of the game's user markers are this player's pins and which
// map each has, when the set is said, what the others' answer becomes on the map (labels, ids, bounds), and the talk with
// the server on its own thread.
#include "groupmarkers.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <thread>
using namespace mod::groupmarkers;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"group markers oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
template<class F> bool soon(F f){for(int i=0;i<3000;++i){if(f())return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return f();}
static std::vector<mod::mapicons::Icon> onBoard(const mod::mapicons::Board& b){mod::mapicons::Board::Picture p;b.read(p);return std::vector<mod::mapicons::Icon>(p.icons.begin(),p.icons.begin()+p.count);}
static std::vector<mod::marker::Record> block(){std::vector<mod::marker::Record> v(mod::marker::Records);for(unsigned i=0;i<v.size();++i)v[i].index=i;return v;}
static void put(std::vector<mod::marker::Record>& v,unsigned i,float x,float y,float z,uint8_t group,uint8_t point){v[i].used=true;v[i].position={x,y,z};v[i].group=group;v[i].point=point;v[i].id=1000+i;}
static std::u16string text(const mod::mapicons::Icon& n){return std::u16string(n.name);}
int main(){
    {   // His pins: in use, not the mod's own, a real group and point, a finite place inside the world; in group and point order.
        auto v=block();put(v,0,10,20,3,2,0);put(v,1,-5,6,7,0,1);put(v,2,-4,6,7,0,0);
        auto s=mod::marker::stamp({50,60,70});put(v,3,s[0],s[1],s[2],4,0);          // the partner path's pin
        put(v,4,1,2,3,1,0);v[4].used=false;                                           // a record not in use
        put(v,5,NAN,2,3,3,0);put(v,6,2e5,2,3,3,1);put(v,7,1,2,3,7,0);                 // not a place; outside; no such group
        Own own;auto got=own.update(v,200);CHECK(got&&got->size()==3);
        if(got&&got->size()==3){auto& p=*got;CHECK(p[0].group==0&&p[0].point==0&&p[0].x==-4&&p[1].group==0&&p[1].point==1&&p[2].group==2&&p[2].x==10&&p[2].y==20&&p[2].z==3);
            for(auto& q:p)CHECK(q.area==200);}
        // A read that is not the whole block: nothing known (so nothing is said and the server keeps his set).
        auto part=v;part.resize(10);CHECK(!own.update(part,200));CHECK(!own.update({},200));
        // A pin kept keeps its map; one moved or new gets the map of now.
        v[0].position={11,20,3};put(v,8,7,7,7,3,0);
        got=own.update(v,100);CHECK(got&&got->size()==4);
        if(got&&got->size()==4){for(auto& q:*got){if(q.group==0)CHECK(q.area==200);if(q.group==2||q.group==3)CHECK(q.area==100);}}
        // Removed in the game: gone from the set.
        v[1].used=false;v[2].used=false;got=own.update(v,100);CHECK(got&&got->size()==2);}
    {   // The set is said at once, then a change at most every GapMs, the same set every RefreshMs.
        Outbox o;std::vector<Pin> a{{1,2,3,200,0,0}},b{{1,2,3,200,0,0},{4,5,6,200,1,0}};
        auto first=o.due(a,1000);CHECK(first&&first->find("\"pins\"")!=std::string::npos&&first->find("\"group\":0")!=std::string::npos&&first->find("\"area\":200")!=std::string::npos);
        CHECK(!o.due(a,1001)&&!o.due(a,1000+RefreshMs-1));
        CHECK(o.due(a,1000+RefreshMs));
        const uint64_t t=1000+RefreshMs;CHECK(!o.due(b,t+GapMs-1));CHECK(o.due(b,t+GapMs));
        CHECK(!o.due(b,t+GapMs+1));CHECK(o.due({},t+2*GapMs)==std::string("{\"pins\":[]}"));}
    {   // The others' answer: their pins on the map, under their names, stable ids of the mod's own tag.
        const char* doc=R"({"format":1,"on":true,"wait_ms":3000,"players":[{"id":"zygo_a","name":"Ann","pins":[{"x":1,"y":2,"z":3,"area":200,"group":0,"point":0},{"x":4,"y":5,"z":6,"group":0,"point":1},{"x":"bad","y":0,"z":0,"group":1,"point":0},{"x":1,"y":2,"z":3,"group":5,"point":0}]},{"id":"zygo_b","name":"","pins":[{"x":9,"y":9,"z":9,"area":100,"group":3,"point":0}]},{"name":"No id","pins":[{"x":1,"y":1,"z":1,"group":0,"point":0}]}]})";
        auto a=parse(doc);CHECK(a.read&&a.on&&a.waitMs==3000&&a.players.size()==2);
        auto v=icons(a);CHECK(v.size()==3);
        if(v.size()==3){CHECK(v[0].x==1&&v[0].y==2&&v[0].z==3&&v[0].area==200&&v[1].area==0&&v[2].area==100);
            CHECK(text(v[0])==u"Ann's marker"&&text(v[2])==u"A player's marker");
            std::set<uint64_t> ids;for(auto& n:v){CHECK((n.id>>48)==0x4d4d);ids.insert(n.id);}CHECK(ids.size()==3);
            CHECK(v[0].id==iconId("zygo_a",0,0)&&iconId("zygo_a",0,0)!=iconId("zygo_b",0,0)&&iconId("zygo_a",0,0)!=iconId("zygo_a",0,1)&&iconId("zygo_a",0,1)!=iconId("zygo_a",1,0));
            // Never one of the other players' map icons.
            mod::mapicons::Answer players;players.read=players.on=true;players.players.push_back({"zygo_a","Ann",1,2,3,200});
            for(auto& p:mod::mapicons::icons(players,""))CHECK(!ids.count(p.id));}
        CHECK(icons(parse(R"({"format":1,"on":false,"players":[{"id":"x","name":"A","pins":[{"x":1,"y":1,"z":1,"group":0,"point":0}]}]})")).empty());
        for(auto bad:{"","x","[1]","{\"format\":2}"})CHECK(!parse(bad).read&&icons(parse(bad)).empty());
        // A crowd: at most the map's bound.
        std::string many=R"({"format":1,"on":true,"players":[)";
        for(int i=0;i<4;++i){many+=std::string(i?",":"")+"{\"id\":\"p"+std::to_string(i)+"\",\"name\":\"P\",\"pins\":[";for(int k=0;k<50;++k)many+=std::string(k?",":"")+"{\"x\":"+std::to_string(k)+",\"y\":0,\"z\":0,\"group\":"+std::to_string(k/10)+",\"point\":"+std::to_string(k%10)+"}";many+="]}";}
        many+="]}";CHECK(parse(many).players.size()==4&&icons(parse(many)).size()==mod::mapicons::MaxIcons);}
    {   // Labels: the name cut, a surrogate pair whole, control characters dropped, spaces trimmed.
        CHECK(label("Bob")==u"Bob's marker"&&label("   ")==u"A player's marker"&&label("A\x01""b")==u"Ab's marker");
        auto l=label("ABCDEFGHIJKLMNOPQRSTUVWXYZ");CHECK(l==u"ABCDEFGHIJKLMNO's marker"&&l.size()<=mod::mapicons::NameChars);
        auto e=label("ABCDEFGHIJKLMN\xF0\x9F\x98\x80xyz");CHECK(e==u"ABCDEFGHIJKLMN's marker");
        auto f=label("ABCDEFGHIJKLM\xF0\x9F\x98\x80xyz");CHECK(f.size()==NameUnits+9&&f[13]==0xd83d&&f[14]==0xde00);}
    {   // The talk: the set offered is posted (the newest wins; a refused one is tried again), the others' pins published.
        std::mutex m;std::vector<std::string> posted;int refuse=1;unsigned gets=0;std::string answer=R"({"format":1,"on":true,"players":[{"id":"zygo_a","name":"Ann","pins":[{"x":1,"y":2,"z":3,"area":200,"group":0,"point":0}]}]})";int status=200;
        mod::mapicons::Board board;
        {Link link([&]{std::lock_guard<std::mutex> g(m);++gets;return Result{status,answer};},
                   [&](const std::string& b){std::lock_guard<std::mutex> g(m);posted.push_back(b);if(refuse>0){--refuse;return Result{503,""};}return Result{200,"{\"format\":1}"};},board,20,30);
         CHECK(soon([&]{return onBoard(board).size()==1;}));auto k=link.counters();CHECK(k.on&&k.shown==1&&k.players==1);
         link.offer("{\"pins\":[1]}");
         CHECK(soon([&]{std::lock_guard<std::mutex> g(m);return posted.size()==2;}));   // refused once, then posted again
         {std::lock_guard<std::mutex> g(m);CHECK(posted.size()==2&&posted[0]==posted[1]);}
         std::this_thread::sleep_for(std::chrono::milliseconds(100));{std::lock_guard<std::mutex> g(m);CHECK(posted.size()==2);}   // said: not again
         CHECK(link.counters().refused==1&&link.counters().posts==2);
         // The server says off: nothing shown.
         {std::lock_guard<std::mutex> g(m);answer=R"({"format":1,"on":false,"players":[]})";}
         CHECK(soon([&]{return onBoard(board).empty();}));CHECK(!link.counters().on);
         // The server gone: the last pins go after two failed reads.
         {std::lock_guard<std::mutex> g(m);answer=R"({"format":1,"on":true,"players":[{"id":"zygo_a","name":"Ann","pins":[{"x":1,"y":2,"z":3,"group":0,"point":0}]}]})";}
         CHECK(soon([&]{return onBoard(board).size()==1;}));
         {std::lock_guard<std::mutex> g(m);status=0;}
         CHECK(soon([&]{return onBoard(board).empty();}));}}
    if(!failures)std::puts("group markers checks passed");
    return failures?1:0;
}
