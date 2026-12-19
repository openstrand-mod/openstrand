// Signs other players put up, at once (groupsigns.h), without a game: the server's answer (kind, comment, place as the
// game reads it), the plan (nearest first, a few at a time, never past the game's room for other players' signs, tried
// again only after a while, given up after three tries, taken down as Net signs only, likes shown again when they
// change, a full read dropping what is gone), and the reader of the game's sign list.
#include "groupsigns.h"
#include "discovery.h"
#include "image.h"
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::groupsigns;
static const char* Body=R"({"format":1,"version":"ab-7","full":true,"wait_ms":3000,"more":false,"signs":[
 {"id":"tAAAAAAAAAAAA","c":"zygo_ann","t":"t","m":[9,7,22123],"l":[100000,-200000,30000],"r":[0,0,9000000],"exp":5,"q":226,"st":"Type1001","lp":4,
  "cm":[{"p":[12,40,41],"r":"","pi":-1,"d":false,"wr":"","lp":4}]},
 {"id":"tBBBBBBBBBBBB","c":"zygo_ann","t":"t","l":[103000,49000,15600],"exp":0,"q":226,"st":"TypeCheckpointYellow","cm":[]},
 {"id":"tCCCCCCCCCCCC","c":"zygo_ann","t":"t","l":[1,2,3],"exp":2,"q":226,"st":"","cm":[]},
 {"id":"tDDDDDDDDDDDD","c":"zygo_ann","t":"t","l":[1,2,3],"exp":2,"q":226,"st":"Type1001","cm":[{"p":[],"r":""}]},
 {"id":"tEEEEEEEEEEEE","c":"zygo_ann","t":"t","l":[1,2,3],"exp":2,"q":226,"st":"Type1001","cm":[{"p":[70000]}]},
 {"id":"lFFFFFFFFFFFF","c":"zygo_ann","t":"l","l":[1,2,3],"exp":2,"q":226,"st":"Type1001","cm":[]},
 {"id":"tGGGGGGGGGGGG","c":"zygo_ann","t":"t","l":[1,2],"exp":2,"q":226,"st":"Type1001","cm":[]}],"removed":["tZZZZZZZZZZZZ",7]})";
static Sign at(const std::string& id,double x,double y,int32_t likes=0){
    Sign s;s.id=id;s.creator="zygo_ann";s.kind="Type1001";s.at.position={x,y,0};Comment c;c.phrases={12};c.likes=likes;s.comments.push_back(c);return s;}
static Answer full(std::vector<Sign> signs){Answer a;a.read=true;a.full=true;a.version="v";a.signs=std::move(signs);return a;}
static Answer changes(std::vector<Sign> signs,std::vector<std::string> removed={}){Answer a;a.read=true;a.version="w";a.signs=std::move(signs);a.removed=std::move(removed);return a;}
static Held hold(const std::string& id,double x,double y,uint8_t owner=Net,uint32_t index=0){Held h;h.id=id;h.position={x,y,0};h.owner=owner;h.index=index;h.address=0x1000+index;return h;}
static void answers(){
    auto a=parse(Body);
    CHECK(a.read&&a.full&&!a.more&&a.version=="ab-7"&&a.waitMs==3000&&a.signs.size()==2&&a.skipped==5);
    CHECK(a.removed==std::vector<std::string>{"tZZZZZZZZZZZZ"});
    if(a.signs.size()==2){
        auto& s=a.signs[0];
        CHECK(s.id=="tAAAAAAAAAAAA"&&s.creator=="zygo_ann"&&s.kind=="Type1001"&&s.area==22123);
        CHECK(std::fabs(s.at.position[0]-1)<1e-9&&std::fabs(s.at.position[1]+2)<1e-9&&std::fabs(s.at.position[2]-0.3)<1e-9);
        CHECK(std::fabs(s.at.rotation[1]-1)<1e-5&&std::fabs(s.at.rotation[8]-1)<1e-5);   // rz 90 degrees
        CHECK(s.comments.size()==1&&s.comments[0].phrases==std::vector<uint16_t>({12,40,41})&&s.comments[0].parent==-1&&s.comments[0].likes==4&&!s.comments[0].deleted);
        // An exp of zero or less is 2, as the game reads it: centimetres.
        auto& b=a.signs[1];CHECK(b.kind=="TypeCheckpointYellow"&&std::fabs(b.at.position[0]-1030)<1e-9&&b.comments.empty()&&b.area==0);}
    CHECK(!parse("{").read&&!parse(R"({"format":2,"version":"x"})").read&&!parse(R"({"format":1})").read);
    auto slow=parse(R"({"format":1,"version":"x","wait_ms":999999,"signs":[],"removed":[]})");CHECK(slow.read&&slow.waitMs==WaitMaxMs);
    unsigned f=0;Answer bad;CHECK(delayAfter(bad,f)==FailWaitMs&&delayAfter(bad,f)==2*FailWaitMs);
    for(int i=0;i<10;++i){delayAfter(bad,f);}
    CHECK(delayAfter(bad,f)==WaitMaxMs&&delayAfter(slow,f)==WaitMaxMs&&f==0);
}
static void plans(){
    // Nearest first, a few at a time, only within reach of the porter.
    Plan p;std::vector<Sign> many;for(int i=0;i<6;++i)many.push_back(at("t"+std::to_string(i),100.0*(6-i),0));
    many.push_back(at("tfar",NearMetres+50,0));p.take(full(many));
    auto s=p.step({},{0,0,0},true,1000);
    CHECK(s.make.size()==PerStep&&s.make[0].id=="t5"&&s.make[3].id=="t2");
    // Put up a moment ago: not again at once; the next ones go.
    s=p.step({},{0,0,0},true,1500);CHECK(s.make.size()==2&&s.make[0].id=="t1"&&s.make[1].id=="t0");
    // Standing now: nothing to do; the far one waits until the porter walks there.
    std::vector<Held> held;for(int i=0;i<6;++i)held.push_back(hold("t"+std::to_string(i),100.0*(6-i),0,Net,uint32_t(i)));
    s=p.step(held,{0,0,0},true,2000);CHECK(s.make.empty()&&s.update.empty()&&s.remove.empty());
    s=p.step(held,{NearMetres,0,0},true,2100);CHECK(s.make.size()==1&&s.make[0].id=="tfar");
    // Not standing after three tries (the game kept it from standing): given up, said once.
    Plan q;q.take(full({at("tx",1,1)}));unsigned made=0;std::vector<std::string> given;
    for(uint64_t t=0;t<200000;t+=1000){auto k=q.step({},{0,0,0},true,t);made+=unsigned(k.make.size());given.insert(given.end(),k.givenUp.begin(),k.givenUp.end());}
    CHECK(made==TriesPerSign&&given==std::vector<std::string>{"tx"});
    // Refused by the game: never tried again, unless it is handed again changed.
    Plan r;r.take(full({at("ty",1,1)}));CHECK(r.step({},{0,0,0},true,0).make.size()==1);r.refused("ty");
    CHECK(r.step({},{0,0,0},true,RetryMs+1).make.empty());
    r.take(changes({at("ty",30,1)}));CHECK(r.step({},{0,0,0},true,RetryMs+2).make.size()==1);
}
static void removals(){
    // Removed on the server: the Net sign under that id is taken down; the player's own and the game's never.
    Plan p;p.take(full({at("ta",1,1),at("tb",2,2),at("tc",3,3)}));
    std::vector<Held> held={hold("ta",1,1,Net,0),hold("tb",2,2,Own,1),hold("tc",3,3,2,2)};
    p.step(held,{0,0,0},true,0);
    p.take(changes({},{"ta","tb","tc"}));
    auto s=p.step(held,{0,0,0},true,100);
    CHECK(s.remove.size()==1&&s.remove[0].id=="ta"&&s.remove[0].index==0);
    CHECK(p.step({},{0,0,0},true,200).remove.empty()&&p.idle());
    // A full read without a sign put up from an earlier read: taken down too.
    Plan q;q.take(full({at("td",1,1),at("te",2,2)}));q.step({},{0,0,0},true,0);
    q.take(full({at("te",2,2)}));
    auto k=q.step({hold("td",1,1,Net,0),hold("te",2,2,Net,1)},{0,0,0},true,RetryMs+1);
    CHECK(k.remove.size()==1&&k.remove[0].id=="td");
    // Removed while it is being put up: taken down once it appears.
    Plan w;w.take(full({at("tf",1,1)}));CHECK(w.step({},{0,0,0},true,0).make.size()==1);
    w.take(changes({},{"tf"}));CHECK(w.step({},{0,0,0},true,10).remove.empty());
    CHECK(w.step({hold("tf",1,1)},{0,0,0},true,20).remove.size()==1);
}
static void likes(){
    // A sign liked on the server is listed again: its likes are shown on the sign that stands, once.
    Plan p;p.take(full({at("ta",1,1,0)}));p.step({},{0,0,0},true,0);
    std::vector<Held> held={hold("ta",1,1)};
    CHECK(p.step(held,{0,0,0},true,100).update.empty());
    p.take(changes({at("ta",1,1,5)}));
    auto s=p.step(held,{0,0,0},true,200);
    CHECK(s.update.size()==1&&s.update[0].sign.comments[0].likes==5&&s.update[0].held.id=="ta"&&s.make.empty());
    CHECK(p.step(held,{0,0,0},true,300).update.empty());
    // A sign the game was handed itself (its own area load): the server's likes shown once too; the player's own never.
    Plan q;q.take(full({at("tb",1,1,2),at("tc",1,1,2)}));
    auto k=q.step({hold("tb",1,1,Net,0),hold("tc",1,1,Own,1)},{0,0,0},true,0);
    CHECK(k.update.size()==1&&k.update[0].held.id=="tb"&&k.make.empty());
}
static void room(){
    // Never past MaxNet other players' signs in the game, whoever put them up.
    Plan p;std::vector<Sign> many;for(int i=0;i<10;++i)many.push_back(at("n"+std::to_string(i),double(i),0));p.take(full(many));
    std::vector<Held> held;for(size_t i=0;i+2<MaxNet;++i)held.push_back(hold("g"+std::to_string(i),5000,5000,Net,uint32_t(i)));
    auto s=p.step(held,{0,0,0},true,0);CHECK(s.make.size()==2);
}
static void reader(){
    // The sign manager as the game lays it out: count +0x28, list +0x30; a sign: place +8, id +0x50, owner +0x74, kind +0x80.
    std::map<uint64_t,uint8_t> mem;
    auto put=[&](uint64_t a,const void* p,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=static_cast<const uint8_t*>(p)[i];};
    auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};auto d=[&](uint64_t a,uint32_t v){put(a,&v,4);};
    const uint64_t m=0x10000,list=0x20000;d(m+0x28,3);q(m+0x30,list);
    auto sign=[&](unsigned i,uint64_t at,const char* id,uint32_t owner,uint8_t kind,double x){
        q(list+8*i,at);for(unsigned k=0;k<0x88;++k)mem[at+k]=0;double pos[3]={x,2,3};put(at+8,pos,24);d(at+0x74,owner);mem[at+0x80]=kind;
        if(id){const uint64_t chars=at+0x200;q(at+0x50,chars);d(chars-8,uint32_t(std::strlen(id)));put(chars,id,std::strlen(id));}};
    sign(0,0x30000,"tAAAAAAAAAAAA",1,7,10);sign(1,0x31000,"tBBBBBBBBBBBB",0,9,20);sign(2,0x32000,nullptr,2,1,30);
    Read read=[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto f=mem.find(a+i);if(f==mem.end())return false;static_cast<uint8_t*>(p)[i]=f->second;}return true;};
    auto h=readHeld(read,m);
    CHECK(h.size()==3);
    if(h.size()==3){
        CHECK(h[0].id=="tAAAAAAAAAAAA"&&h[0].owner==Net&&h[0].kind==7&&h[0].position[0]==10&&h[0].address==0x30000&&h[0].index==0);
        CHECK(h[1].id=="tBBBBBBBBBBBB"&&h[1].owner==Own&&h[1].index==1&&h[2].id.empty()&&h[2].owner==2);}
    d(m+0x28,MaxHeld+1);CHECK(readHeld(read,m).empty());
    CHECK(readHeld(read,0).empty());
}
// The Xbox app's build: the routines' own first bytes where the map puts the pinned RVAs (the user release is the small
// wrapper 0x3aaf760, not the map's 0x3aadfa0, which takes the user in rdx); no "is it this player" function there.
static void xbox(){
    using namespace mod::groupsigns;
    constexpr uint64_t B=0x140000000;
    struct P{uint32_t pinned,build;};
    static const P places[]={{0x190aa00,0x1959c00},{0x190ad20,0x19319a0},{0x19f24b0,0x1a45090},{0x19f5e50,0x1a4cbf0},{0x3464da0,0x3a5dc50},
        {0x34650e0,0x3a5e210},{0x34651e0,0x3a5afe0},{0x3466590,0x3a5ad60},{0x3466790,0x3a5aea0},{0x34675b0,0x3a5d150},{0x3468c50,0x3a5fcd0},
        {0x34abff0,0x3aaf760},{0x34ac430,0x3aaf780},{0x34b0100,0x3aaaa40}};
    static std::vector<mod::image::Run> runs;for(auto& p:places)runs.push_back({p.pinned,p.build,0x20});
    static const mod::image::Map xmap{"xbox","00",runs.data(),runs.size()};
    const mod::image::Base xb(B,&xmap);
    std::map<uint64_t,uint8_t> mem;
    auto put=[&](const mod::codepins::Pin& p,bool own){
        const std::vector<int16_t>* bytes=&p.bytes;
        if(own)for(auto& b:p.builds)if(std::string(b.build)=="xbox")bytes=&b.bytes;
        for(size_t i=0;i<bytes->size();++i)mem[xb+p.rva+i]=uint8_t((*bytes)[i]<0?0x5a:(*bytes)[i]);};
    mod::discovery::Sampler s{[&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},xb};
    s.sections.push_back({B+0x1000,0x4000000,true});
    CHECK(xboxBuild(s));
    CHECK(routinePins().size()==14);
    for(auto& p:routinePins())put(p,true);
    CHECK(mod::codepins::check(s,routinePins()).empty());
    CHECK(!mod::codepins::check(s,selfPins()).empty());           // no such function there: not asked for on Xbox
    CHECK(xb+0x34abff0==B+0x3aaf760);
    {unsigned refused=0;for(auto& p:routinePins()){bool differs=false;
        for(auto& b:p.builds)if(std::string(b.build)=="xbox"){std::vector<int16_t> x=b.bytes;differs=x.size()>p.bytes.size()||!std::equal(x.begin(),x.end(),p.bytes.begin());}
        if(!differs)continue;
        mem.clear();put(p,false);refused+=!mod::codepins::check(s,{p}).empty();}
     CHECK(refused==8);}   // the pinned bytes refused where the code differs (RecordDone, UserFind, UserAssign, StringDone differ only in rip displacements)
    const uint8_t self[8]={1,0,0,0,7,0,0,0},other[8]={2,0,0,0,7,0,0,0},none[8]{};
    CHECK(userIsSelf(self)&&!userIsSelf(other)&&!userIsSelf(none));
    const mod::image::Base pb(B,nullptr);mod::discovery::Sampler ps{[](uint64_t,void*,size_t){return false;},pb};
    CHECK(!xboxBuild(ps));
}
int main(){
    xbox();
    answers();plans();removals();likes();room();reader();
    if(failures){std::fprintf(stderr,"%u groupsigns oracle failures\n",failures);return 1;}
    std::puts("groupsigns: answers, the plan, removals, likes, the game's room and the reader all as expected");
    return 0;
}
