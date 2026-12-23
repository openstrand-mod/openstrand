// What other players build, at once (livebuild.h), without a game: the kinds, the rotation against the game's own
// decomposition, the server's answer, and the plan (nearest first, a few at a time, asked again only after a while,
// given up after three asks, removed ones taken down as Net copies only, a full read dropping what is gone).
#include "livebuild.h"
#include <cmath>
#include <cstdio>
#include <map>
#include "../common/test_support.h"
using namespace mod::livebuild;
static void kinds(){
    CHECK(netType('l',"")==26&&netType('c',"")==16&&netType('n',"")==19&&netType('p',"")==7&&netType('z',"")==23);
    CHECK(netType('b',"30")==32&&netType('b',"")==35&&netType('j',"")==45&&netType('g',"")==42);
    CHECK(netType('e',"")==0&&netType('t',"")==0&&netType('v',"")==0&&netType('h',"")==0&&netType('o',"")==0);
}
static void rotation(){
    // The game's decomposition (0x19c1270): rx, ry, rz back from the rows, for pitched and rolled structures too.
    const double k=180/3.14159265358979323846;
    for(auto a:std::vector<std::array<double,3>>{{0,0,90},{0,0,-135},{10,-20,30},{-45,5,170},{30,60,-80}}){
        auto m=rotationOf(a[0],a[1],a[2]);
        double ry=std::asin(std::fmax(-1.,std::fmin(1.,-double(m[2])))),rx=std::atan2(double(m[5]),double(m[8])),rz=std::atan2(double(m[1]),double(m[0]));
        CHECK(std::fabs(rx*k-a[0])<1e-3&&std::fabs(ry*k-a[1])<1e-3&&std::fabs(rz*k-a[2])<1e-3);
        // rows are unit length and at right angles
        for(int i=0;i<3;++i){double n=0;for(int j=0;j<3;++j)n+=double(m[i*3+j])*m[i*3+j];CHECK(std::fabs(n-1)<1e-5);}
        double dot=0;for(int j=0;j<3;++j)dot+=double(m[j])*m[3+j];CHECK(std::fabs(dot)<1e-5);}
    auto yaw=rotationOf(0,0,90);CHECK(std::fabs(yaw[0])<1e-6&&std::fabs(yaw[1]-1)<1e-6&&std::fabs(yaw[8]-1)<1e-6);
}
static const char* Body=R"({"format":1,"version":"ab-7","full":true,"wait_ms":3000,"more":false,"objects":[
 {"id":"lAAAAAAAAAAAA","c":"zygo_x","t":"l","l":[100000,-200000,30000],"r":[0,0,9000000],"exp":5,"q":226,"st":"","builder_name":"Builder","lp":17},
 {"id":"bBBBBBBBBBBBB","c":"zygo_x","t":"b","l":[103000,49000,15600],"exp":2,"q":226,"st":"30"},
 {"id":"tCCCCCCCCCCCC","c":"zygo_x","t":"t","l":[1,2,3],"exp":2,"q":226},
 {"id":"nDDDDDDDDDDDD","c":"zygo_x","t":"n","l":[1,2],"exp":2,"q":226}],"removed":["lZZZZZZZZZZZZ",7]})";
static void answers(){
    auto a=parse(Body);
    CHECK(a.read&&a.full&&!a.more&&a.version=="ab-7"&&a.waitMs==3000&&a.pieces.size()==2&&a.skipped==2);
    if(a.pieces.size()==2){
        auto& l=a.pieces[0];CHECK(l.social.creator=="zygo_x"&&l.social.name=="Builder"&&l.social.likes==17);CHECK(l.id=="lAAAAAAAAAAAA"&&l.type==26&&std::fabs(l.at.position[0]-1)<1e-9&&std::fabs(l.at.position[1]+2)<1e-9&&std::fabs(l.at.position[2]-0.3)<1e-9);
        CHECK(std::fabs(l.at.rotation[1]-1)<1e-5);   // rz 90 degrees
        auto& b=a.pieces[1];CHECK(b.type==32&&std::fabs(b.at.position[0]-1030)<1e-9&&std::fabs(b.at.rotation[0]-1)<1e-6);}
    CHECK(a.removed==std::vector<std::string>{"lZZZZZZZZZZZZ"});
    {auto b=a;CHECK(!b.pieces[0].said&&onlySaid(b)==2&&b.pieces.empty()&&b.removed==a.removed);   // for a game on its own online service: only ids that service gave
     auto c=parse(R"({"format":1,"version":"x","objects":[{"id":"lAAAAAAAAAAAA","t":"l","l":[1,2,3],"exp":2,"said":1},{"id":"lBBBBBBBBBBBB","t":"l","l":[1,2,3],"exp":2}]})");CHECK(onlySaid(c)==1&&c.pieces.size()==1&&c.pieces[0].id=="lAAAAAAAAAAAA");}
    CHECK(!parse("{").read&&!parse(R"({"format":2,"version":"x"})").read&&!parse(R"({"format":1})").read);
    CHECK(parse(R"({"format":1,"version":"v","wait_ms":5})").waitMs==WaitMinMs&&parse(R"({"format":1,"version":"v","wait_ms":999999999})").waitMs==WaitMaxMs);
    unsigned f=0;CHECK(delayAfter(a,f)==3000&&f==0);
    Answer bad;CHECK(delayAfter(bad,f)==FailWaitMs&&delayAfter(bad,f)==2*FailWaitMs);
    for(int i=0;i<10;++i)delayAfter(bad,f);
    CHECK(delayAfter(bad,f)==WaitMaxMs);CHECK(delayAfter(a,f)==3000&&f==0);
}
// A climbing rope's line from the server's "ri" (the game's builder 0x2c5f880): a rope standing over a drop, heading
// 90 degrees and pitched 60 degrees down, 24.5 m; one without "ri" or with a zero length gets the game's 30 m along x.
static const char* RopeBody=R"({"format":1,"version":"r-1","full":true,"objects":[
 {"id":"rAAAAAAAAAAAA","t":"r","st":"0","l":[66613700,101710000,20184700],"r":[0,0,1200000],"exp":5,"ri":{"p":-6000000,"h":9000000,"l":2450000}},
 {"id":"rBBBBBBBBBBBB","t":"r","st":"0","l":[1,2,3],"exp":2},
 {"id":"rCCCCCCCCCCCC","t":"r","st":"0","l":[1,2,3],"exp":5,"ri":{"p":0,"h":0,"l":0}},
 {"id":"rDDDDDDDDDDDD","t":"r","st":"0","l":[1,2,3],"exp":2,"ri":{"p":0,"h":18000,"l":1200}},
 {"id":"lEEEEEEEEEEEE","t":"l","l":[1,2,3],"exp":2,"ri":{"p":0,"h":0,"l":500}}],"removed":[]})";
static bool near(float a,double b){return std::fabs(double(a)-b)<1e-4;}
static void rope(){
    CHECK(isRope(27)&&isRope(28)&&isRope(29)&&!isRope(26)&&!isRope(30)&&netType('r',"0")==29);
    auto a=parse(RopeBody);CHECK(a.read&&a.pieces.size()==5&&a.skipped==0);
    if(a.pieces.size()!=5)return;
    auto& r=a.pieces[0].rope;   // heading 90, pitch -60: (-sin h cos p, cos h cos p, sin p) = (-0.5, 0, -0.866)
    CHECK(a.pieces[0].type==29&&near(r.length,24.5)&&near(r.direction[0],-0.5)&&near(r.direction[1],0)&&near(r.direction[2],-0.8660254));
    CHECK(near(a.pieces[1].rope.length,30)&&near(a.pieces[1].rope.direction[0],1)&&near(a.pieces[1].rope.direction[2],0));
    CHECK(near(a.pieces[2].rope.length,30)&&near(a.pieces[2].rope.direction[0],1));
    auto& d=a.pieces[3].rope;   // exp 2: heading 180 degrees, 12 m
    CHECK(near(d.length,12)&&near(d.direction[0],0)&&near(d.direction[1],-1)&&near(d.direction[2],0));
    CHECK(a.pieces[4].type==26&&near(a.pieces[4].rope.length,30));   // a ladder keeps the default (not sent)
    // exp 0 or below: the angles over 1, the length over 100 (the game's reading)
    auto z=ropeOf(0,90,700,0);CHECK(near(z.length,7)&&near(z.direction[0],-1)&&near(z.direction[1],0));
    auto n=ropeOf(0,0,-500,2);CHECK(near(n.length,30)&&near(n.direction[0],1));
}
static Piece piece(const std::string& id,double x){Piece p;p.id=id;p.type=26;p.at.position={x,0,0};return p;}
static Answer full(std::vector<Piece> ps,const std::string& v="e-1"){Answer a;a.read=true;a.full=true;a.version=v;a.pieces=std::move(ps);return a;}
static Seen seen(const std::string& online,uint8_t owner=2){Seen s;s.online=online;s.owner=owner;s.state=2;return s;}
// The builder and likes the server says now are what find() gives (a like re-lists the object in a changes read).
static void social(){
    Plan plan;auto p=piece("lA",1);p.social={"zygo_x","Ann",2};plan.take(full({p}));
    CHECK(plan.find("lA")&&plan.find("lA")->social.likes==2&&plan.find("lA")->social.name=="Ann"&&!plan.find("lB"));
    Answer changed;changed.read=true;changed.version="e-2";p.social.likes=5;changed.pieces={p};plan.take(changed);
    CHECK(plan.find("lA")&&plan.find("lA")->social.likes==5);
    Answer gone;gone.read=true;gone.version="e-3";gone.removed={"lA"};plan.take(gone);CHECK(!plan.find("lA"));
}
static std::vector<std::string> ids(const std::vector<Piece>& ps){std::vector<std::string> out;for(auto& p:ps)out.push_back(p.id);return out;}
static void plan(){
    const std::array<double,3> here{0,0,0};
    Plan p;p.take(full({piece("a",10),piece("b",5),piece("c",1500),piece("d",2500),piece("e",3),piece("f",4)}));
    CHECK(p.wanted()==6&&p.since()=="e-1");
    // Nearest first, four at a time, nothing out of reach.
    auto s=p.step({},here,true,1000);CHECK(ids(s.build)==std::vector<std::string>({"e","f","b","a"}));
    // Asked a moment ago: not asked again; the fifth waits its turn.
    s=p.step({},here,true,2000);CHECK(ids(s.build)==std::vector<std::string>{"c"});
    // They stand now (any owner): nothing to build. After the wait, one that never appeared is asked again.
    s=p.step({seen("a"),seen("b"),seen("c"),seen("e",1)},here,true,12000);CHECK(ids(s.build)==std::vector<std::string>{"f"});
    s=p.step({seen("a"),seen("b"),seen("c"),seen("e")},here,true,23000);CHECK(ids(s.build)==std::vector<std::string>{"f"});
    s=p.step({seen("a"),seen("b"),seen("c"),seen("e")},here,true,34000);CHECK(s.build.empty()&&s.givenUp==std::vector<std::string>{"f"});
    s=p.step({seen("a"),seen("b"),seen("c"),seen("e")},here,true,45000);CHECK(s.build.empty()&&s.givenUp.empty());
    // Without the porter's place every one is in reach.
    Plan far;far.take(full({piece("d",2500)}));CHECK(ids(far.step({},here,false,0).build)==std::vector<std::string>{"d"});
    // Removed: its Net copy taken down, never the player's own record with that id; then not built again.
    Answer gone;gone.read=true;gone.version="e-2";gone.removed={"a","e"};p.take(gone);
    s=p.step({seen("a"),seen("b"),seen("c"),seen("e",1)},here,true,50000);
    CHECK(s.remove.size()==1&&s.remove[0].online=="a"&&s.remove[0].owner==2&&s.build.empty());
    s=p.step({seen("b"),seen("c")},here,true,51000);CHECK(s.remove.empty()&&s.build.empty());
    // A changed one comes back to life, even given up before.
    Answer again;again.read=true;again.version="e-3";again.pieces={piece("f",4)};p.take(again);
    CHECK(ids(p.step({seen("b"),seen("c")},here,true,52000).build)==std::vector<std::string>{"f"});
    // A full read without one that was made: it is taken down.
    p.take(full({piece("b",5),piece("f",4)},"e-9"));
    s=p.step({seen("b"),seen("c"),seen("f")},here,true,70000);CHECK(s.remove.size()==1&&s.remove[0].online=="c");
    // Removed while still on its way: taken down when it appears, not forgotten.
    Plan q;q.take(full({piece("x",1)}));CHECK(ids(q.step({},here,true,0).build)==std::vector<std::string>{"x"});
    Answer rx;rx.read=true;rx.version="e-2";rx.removed={"x"};q.take(rx);
    CHECK(q.step({},here,true,1000).remove.empty());
    s=q.step({seen("x")},here,true,2000);CHECK(s.remove.size()==1&&s.build.empty());
    // Two records with one id are counted.
    CHECK(q.step({seen("y"),seen("y",1)},here,true,3000).twice==1);
    // An answer that was not read changes nothing.
    Answer none;q.take(none);CHECK(q.since()=="e-2");
    // Taken down by the game each time (state 3: an anchor with nothing under it here): asked again only after the
    // wait, given up after three asks, not built every step.
    Plan r;r.take(full({piece("r",1)}));
    auto removing=[](const std::string& id){Seen v=seen(id);v.state=Removing;return v;};
    CHECK(ids(r.step({},here,true,0).build)==std::vector<std::string>{"r"});
    unsigned built=1;
    for(uint64_t t=500;t<60000;t+=500){auto st=r.step({removing("r")},here,true,t);built+=unsigned(st.build.size());}
    CHECK(built==TriesPerPiece);
    // Standing a moment after each ask, then dropped by the game (a near-flat jump stand whose ground rays miss, live
    // 2026-12-07: built again at every retry): given up after three asks too.
    {   Plan j;j.take(full({piece("j",1)}));uint64_t last=0;unsigned made=0;
        for(uint64_t t=0;t<300000;t+=250){
            std::vector<Seen> records;if(made&&t<last+1500)records.push_back(seen("j"));
            auto st=j.step(records,here,true,t);if(!st.build.empty()){last=t;++made;}}
        CHECK(made==TriesPerPiece);}
    // One that stood a while (past KeptAfterWaits retry waits) was kept: taken down later, it is asked again at once.
    {   Plan k;k.take(full({piece("k",1)}));CHECK(ids(k.step({},here,true,0).build)==std::vector<std::string>{"k"});
        unsigned made=1;
        for(uint64_t t=250;t<40000;t+=250)made+=unsigned(k.step({seen("k")},here,true,t).build.size());
        made+=unsigned(k.step({},here,true,40000).build.size());CHECK(made==2);}
    // One copy standing beside one being taken down: it stands.
    Plan u;u.take(full({piece("u",1)}));u.step({},here,true,0);
    CHECK(u.step({removing("u"),seen("u")},here,true,20000).build.empty());
    // The game's own record being taken down (never asked by the plan): left to the game, not made over it.
    Plan g;g.take(full({piece("g",1)}));CHECK(g.step({removing("g")},here,true,0).build.empty());
}
// Bridges, chiral bridges and jump stands keep their angle (the game's own copy of a 45 m bridge with "bi" -10 degrees
// read -0.1745 rad, live 2026-12-07; the mod's read 0): "bi" a over 10^exp degrees, a bridge with exp below 1 in
// thousandths of a degree. Without "bi": 0. A rope's data is its line; a ladder has none.
static const char* AngleBody=R"({"format":1,"version":"a-1","full":true,"objects":[
 {"id":"bAAAAAAAAAAAA","t":"b","st":"","l":[1,2,3],"exp":5,"bi":{"a":-1000000}},
 {"id":"bBBBBBBBBBBBB","t":"b","st":"30","l":[1,2,3],"exp":0,"bi":{"a":15000}},
 {"id":"gCCCCCCCCCCCC","t":"g","l":[1,2,3],"exp":2,"bi":{"a":2000}},
 {"id":"jDDDDDDDDDDDD","t":"j","l":[1,2,3],"exp":-3,"bi":{"a":45}},
 {"id":"bEEEEEEEEEEEE","t":"b","st":"30","l":[1,2,3],"exp":2},
 {"id":"rFFFFFFFFFFFF","t":"r","st":"0","l":[1,2,3],"exp":2,"ri":{"p":0,"h":18000,"l":1200}},
 {"id":"lGGGGGGGGGGGG","t":"l","l":[1,2,3],"exp":2}],"removed":[]})";
static void angles(){
    auto a=parse(AngleBody);CHECK(a.read&&a.pieces.size()==7);
    if(a.pieces.size()!=7)return;
    auto angle=[&](size_t i){return a.pieces[i].data?(*a.pieces[i].data)[1]:999.f;};
    CHECK(a.pieces[0].type==35&&near(angle(0),-0.1745329)&&near((*a.pieces[0].data)[0],0));
    CHECK(a.pieces[1].type==32&&near(angle(1),0.2617994));      // 15000 thousandths: 15 degrees
    CHECK(a.pieces[2].type==42&&near(angle(2),0.3490659));      // 2000 / 10^2: 20 degrees
    CHECK(a.pieces[3].type==45&&near(angle(3),0.7853982));      // exp below 0 counts as 0: 45 degrees
    CHECK(a.pieces[4].data&&near(angle(4),0));
    auto& r=a.pieces[5];CHECK(r.data&&near((*r.data)[0],12)&&near((*r.data)[2],-1));
    CHECK(!a.pieces[6].data);
}
// The game's find serving a structure the mod built (live 2026-12-07: a forced find made a second record for each
// served object, "twice: 2"): the mod's copy goes, the game's stays, each once; with only the mod's copies, one stays.
static void twice(){
    const std::array<double,3> here{0,0,0};
    auto rec=[](const std::string& online,uint32_t id,uint8_t owner=2){Seen v;v.online=online;v.owner=owner;v.state=2;v.id=id;v.object=0x1000ull*id;return v;};
    Plan p;p.take(full({piece("n",1),piece("b",2)}));auto s=p.step({},here,true,0);CHECK(s.build.size()==2);
    p.made("n",100401);p.made("b",100402);
    s=p.step({rec("n",100401),rec("b",100402)},here,true,1000);CHECK(s.extra.empty()&&s.twice==0);
    s=p.step({rec("n",100401),rec("b",100402),rec("n",100405),rec("b",100406)},here,true,2000);
    CHECK(s.twice==2&&s.extra.size()==2&&s.build.empty()&&s.remove.empty());
    if(s.extra.size()==2)CHECK(s.extra[0].id==100402&&s.extra[1].id==100401&&s.extra[0].object==0x1000ull*100402);
    // Taken down (its online id emptied, then state 3): not asked again, the game's copy is left alone.
    s=p.step({rec("n",100405),rec("b",100406)},here,true,3000);CHECK(s.extra.empty()&&s.build.empty());
    // Two copies of the mod's own (asked twice): one stays. Beside any other record of that id (here the player's own,
    // which is never taken) both go.
    Plan q;q.take(full({piece("x",1)}));q.step({},here,true,0);q.made("x",100500);q.made("x",100501);
    s=q.step({rec("x",100501),rec("x",100500)},here,true,1000);CHECK(s.extra.size()==1&&s.extra[0].id==100501);
    Plan w;w.take(full({piece("y",1)}));w.step({},here,true,0);w.made("y",100600);
    s=w.step({rec("y",100600),rec("y",10001,1)},here,true,1000);CHECK(s.extra.size()==1&&s.extra[0].id==100600);
    // takeDown: only that object while it is still the record (id, owner 2, not marked): its online id becomes the
    // static empty string, then the two removal bits.
    std::map<uint64_t,uint8_t> mem;auto put=[&](uint64_t a,const void* v,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=static_cast<const uint8_t*>(v)[i];};
    auto read=[&](uint64_t a,void* o,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;};
    std::vector<uint64_t> writes;auto write=[&](uint64_t a,const void* v,size_t n){writes.push_back(a);put(a,v,n);return true;};
    const uint64_t base=0x140000000,o=0x50000000;uint32_t id=100401;uint8_t owner=2,flags[2]={0x10,0x80};uint64_t online=0x60000010;
    put(o+0x30,&id,4);put(o+0xb2,&owner,1);put(o+0xaa,flags,2);put(o+0xb8,&online,8);
    Seen c=rec("n",100401);c.object=o;
    Seen other=c;other.id=100402;CHECK(!takeDown(read,write,base,other)&&writes.empty());
    CHECK(takeDown(read,write,base,c));
    uint64_t now=0;uint8_t f[2]={};read(o+0xb8,&now,8);read(o+0xaa,f,2);
    CHECK(now==base+EmptyString&&f[0]==0x50&&f[1]==0x81&&writes.size()==2&&writes[0]==o+0xb8);
    CHECK(!takeDown(read,write,base,c)&&writes.size()==2);      // marked already
}
int main(){
    kinds();rotation();answers();plan();social();rope();angles();twice();
    if(failures){std::fprintf(stderr,"%u livebuild oracle failures\n",failures);return 1;}
    std::puts("livebuild oracles passed");return 0;
}
