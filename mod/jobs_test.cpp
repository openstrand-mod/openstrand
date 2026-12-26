// Jobs (jobs.h, jobaction.h; docs/reference/features/jobs.md): the document's parser fuzzed, its canonical form and rules digest,
// the paste string, a route challenge wrapped as a job, one runner through each objective, restriction and trigger
// shape, the arena's steps on made-up game flags, a convoy's merge in any order, and the server's replay of a track;
// then the action kinds to command lines and their gates; story jobs (the catalogue, a boss replay, a standard order) and
// the job board. Every protection has a mutant (Makefile JOBS_MUTANTS).
#include "jobs.h"
#include "commands.h"
#include "jobaction.h"
#include "jobrunner.h"
#include "jobclient.h"
#include "jobboard.h"
#include "hostile.h"
#include <cmath>
#include <cstring>
#include <map>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "../world/json.h"
#include <algorithm>
#include <cstdio>
#include <random>
#include "../common/test_support.h"
using namespace mod::jobs;

// A straight line east along x (presence axes: x, z on the ground, y up), 0 to 300 m.
static std::string line300(){mod::route::Route r;r.name="Line";r.points={{0,10,0},{100,10,0},{200,10,0},{300,10,0}};return mod::route::encode(r);}
static std::string example(){
    return std::string(R"({"format":1,"name":"Mountain express","text":"Two cases over the pass.","version":4,
      "author":{"key":"ed25519-abc","name":"Ann"},"modes":["coop","race"],"team":{"min":1,"max":8},
      "start":{"at":[0,10,0],"radius":10,"cases":0,"countdown":false},
      "route":{"points":")")+line300()+R"(","width":10,"must_follow":true,"grace":5},
      "checkpoints":[{"id":"c1","at":[100,10,0],"radius":8,"name":"Ridge"},{"id":"c2","at":[200,10,0],"radius":8,"name":"Pass"}],
      "areas":[{"id":"a1","circle":{"at":[150,10,0],"radius":20}},{"id":"a2","polygon":[[240,-10],[260,-10],[250,10]],"y":[0,50]}],
      "stages":[{"id":"s1","objectives":[{"reach":["c1","c2"],"order":true}]},{"id":"s2","objectives":[{"follow":true}]}],
      "finish":{"at":[300,10,0],"radius":10},
      "restrictions":[{"rule":"no_vehicles","on":"fail"},{"rule":"time_limit","seconds":1200,"on":"fail"}],
      "triggers":[{"id":"t1","when":{"enter":"a1"},"who":"first","once":true,"do":[{"message":"Something is coming."},{"rain":{"seconds":60},"where":"team"}]},
                  {"id":"t2","when":{"enter":"a2"},"do":[{"marker":{"at":[300,10,0],"seconds":30}}]}],
      "pvp":null})";
}
static Job must(const std::string& s){std::string why;auto j=parse(s,&why);if(!j){std::fprintf(stderr,"refused: %s\n",why.c_str());++failures;return Job{};}return *j;}
static std::string refusal(const std::string& s){std::string why;auto j=parse(s,&why);return j?std::string():why;}
// What this finished run would send to a server, read as a server reads it: its track played again, and no more points than its time gives. true: taken.
static bool taken(const Runner& r){
    std::string why;const Job& j=r.job();Track t;t.digest32=digest32(j);t.claimedMs=r.result();t.points=r.track();
    if(const auto back=mod::jobs::decodeTrack(mod::jobs::encodeTrack(t,j.start.at),j.start.at,&why))why=verify(j,*back,r.mode(),r.together());
    if(why.empty()&&pointsOf(j)&&racing(r.mode())&&r.points()>pointsMost(j,r.elapsed()))why="more points than the time allows";
    if(!why.empty())std::fprintf(stderr,"%s, played by %llu: %s\n",j.name.c_str(),static_cast<unsigned long long>(r.self()),why.c_str());return why.empty();}
static std::string replaceOnce(std::string s,const std::string& a,const std::string& b){auto i=s.find(a);if(i==std::string::npos){std::fprintf(stderr,"no %s\n",a.c_str());++failures;return s;}return s.replace(i,a.size(),b);}

// Forces, machines and powers (format 5): written shortest, read back the same, refused where they make no sense; without them a job keeps its format and its digest.
static void wildThings(){
    const std::string plain=R"({"format":4,"name":"W","start":{"at":[0,0,0]},"checkpoints":[{"id":"c1","at":[50,0,0]}],"objects":[OBJ],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]POW})";
    auto with=[&](const std::string& o,const std::string& p){return replaceOnce(replaceOnce(plain,"OBJ",o),"POW",p);};
    const Job none=must(with("",""));CHECK(!wild(none)&&kindsOf(none).empty()&&canonical(none).find("{\"format\":4,")==0&&canonical(none).find("powers")==std::string::npos);
    CHECK(canonical(must(replaceOnce(with("",""),"\"format\":4","\"format\":5")))==canonical(none));   // nothing wild in it: the same job, the same digest
    const Job j=must(with(R"({"id":"o1","asset":"launch_pad","at":[1,2,3],"yaw":90,"tilt":60,"strength":300},{"id":"o2","asset":"well","at":[9,0,9],"radius":50},{"id":"o3","asset":"truck","at":[5,0,5],"machine":{"jets":40,"wings":true,"wheels":35}},{"id":"o4","asset":"truck","at":[8,0,8],"machine":{}})",R"(,"powers":{"leap":120,"again":2,"glide":true})"));
    CHECK(wild(j)&&forcesOf(j)==2&&vehiclesOf(j)==2&&j.objects[0].force=="launch_pad"&&j.objects[0].tilt==60&&j.objects[0].yaw==90&&j.objects[0].spawn.spread==4&&j.objects[1].strength==14&&j.objects[1].spawn.spread==50&&j.objects[2].machine.jets==40&&j.objects[2].machine.wings&&!j.objects[2].machine.hover&&j.objects[2].machine.wheels==35&&j.objects[3].machine.plain());
    CHECK(j.powers.leap==120&&j.powers.again==2&&j.powers.glide&&tier(j)==Tier::Message);
    // Swift is less than wild: tar, a last one standing and small bodies make nobody quicker, so the clock and the track are judged as anywhere.
    CHECK(swift(j)&&!swift(none)&&swift(must(with("",R"(,"powers":{"giant":300})")))&&swift(must(with("",R"(,"powers":{"size":150})")))&&!swift(must(with("",R"(,"powers":{"size":50})")))&&swift(must(with(R"({"id":"o1","asset":"well","at":[1,2,3]})",""))));
    {const Job wheels=must(with(R"({"id":"o1","asset":"truck","at":[5,0,5],"machine":{"wheels":35}})","")),tarred=must(with("",R"(,"tar":{"ground":true})"));CHECK(swift(wheels)&&wild(tarred)&&!swift(tarred));}
    // Of another size: written only where somebody is, and wild by itself.
    {const Job big=must(with("",R"(,"powers":{"size":60,"giant":500})"));CHECK(wild(big)&&big.powers.sized()&&!big.powers.leaps()&&canonical(big).find(R"("powers":{"leap":0,"again":0,"glide":false,"size":60,"giant":500})")!=std::string::npos&&canonical(must(canonical(big)))==canonical(big));
     CHECK(!wild(must(with("",R"(,"powers":{"size":100,"giant":0})")))&&!refusal(with("",R"(,"powers":{"giant":149})")).empty()&&!refusal(with("",R"(,"powers":{"size":24})")).empty()&&!refusal(with("",R"(,"powers":{"giant":801})")).empty()&&canonical(j).find("size")==std::string::npos);}
    const std::string c=canonical(j);CHECK(canonical(must(c))==c&&c.find("{\"format\":5,")==0&&c.find(R"("asset":"launch_pad","at":[1,2,3],"radius":4,"strength":300,"yaw":90,"tilt":60})")!=std::string::npos&&c.find(R"("asset":"well","at":[9,0,9],"radius":50,"strength":14})")!=std::string::npos
        &&c.find(R"("machine":{"jets":40,"wings":true,"wheels":35})")!=std::string::npos&&c.find(R"("powers":{"leap":120,"again":2,"glide":true})")!=std::string::npos&&c.find("\"machine\":{}")==std::string::npos);
    CHECK(digestHex(j)!=digestHex(must(replaceOnce(c,"\"jets\":40","\"jets\":41"))));std::string why;CHECK(decodePaste(encodePaste(j),&why)&&canonical(*decodePaste(encodePaste(j)))==c);
    for(auto& bad:{std::make_pair(R"({"id":"o1","asset":"well","at":[0,0,0],"yaw":3})",""),std::make_pair(R"({"id":"o1","asset":"slipstream","at":[0,0,0],"tilt":3})",""),std::make_pair(R"({"id":"o1","asset":"launch_pad","at":[0,0,0],"tilt":90})",""),std::make_pair(R"({"id":"o1","asset":"well","at":[0,0,0],"strength":99})",""),
        std::make_pair(R"({"id":"o1","asset":"truck","at":[0,0,0],"machine":{"wheels":200}})",""),std::make_pair(R"({"id":"o1","asset":"truck","at":[0,0,0],"machine":{"rocket":1}})",""),std::make_pair("",R"(,"powers":{"leap":5})"),std::make_pair("",R"(,"powers":{"fly":true})")})CHECK(!refusal(with(bad.first,bad.second)).empty());
    CHECK(must(with("",R"(,"powers":{"leap":0,"again":3})")).powers.none());
}
// Portals, strands and shoving (format 7): read back the same, refused where they make no sense, and whoever goes through a portal was not teleported.
static void partyThings(){
    const std::string plain=R"({"format":4,"name":"P","start":{"at":[0,0,0],"countdown":false},"modes":["race","coop"],"checkpoints":[{"id":"c1","at":[900,0,0],"radius":10}],"objects":[OBJ],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]POW})";
    auto with=[&](const std::string& o,const std::string& p){return replaceOnce(replaceOnce(plain,"OBJ",o),"POW",p);};
    const std::string two=R"({"id":"d1","asset":"portal","at":[50,0,0],"yaw":270,"to":"d2"},{"id":"d2","asset":"portal","at":[800,20,0],"radius":5,"yaw":90,"tilt":-30,"lift":12,"strength":200,"to":"d1","name":"Up there"})";
    const Job j=must(with(two,""));const std::string c=canonical(j);
    CHECK(party(j)&&wild(j)&&swift(j)&&portalsOf(j)==2&&forcesOf(j)==2&&formatOf(j)==FormatParty&&c.find("{\"format\":7,")==0&&canonical(must(c))==c&&j.objects[0].leads=="d2"&&j.objects[0].strength==100&&j.objects[0].spawn.spread==3&&j.objects[1].tilt==-30&&j.objects[1].lift==12);
    CHECK(c.find(R"("asset":"portal","at":[50,0,0],"radius":3,"strength":100,"yaw":270,"to":"d2"})")!=std::string::npos&&c.find(R"("radius":5,"strength":200,"yaw":90,"tilt":-30,"lift":12,"to":"d1","name":"Up there"})")!=std::string::npos);
    CHECK(digestHex(j)!=digestHex(must(replaceOnce(with(two,""),R"("yaw":270,"to":"d2")",R"("yaw":270)"))));                                          // one way only is another job
    for(const char* bad:{R"("to":"d9")",R"("to":"d1")",R"("to":7)",R"("radius":21)",R"("tilt":91)",R"("lift":-1)",R"("lift":5001)",R"("strength":501)"}){const std::string s=with(std::string(R"({"id":"d1","asset":"portal","at":[50,0,0],)")+bad+R"(},{"id":"d2","asset":"portal","at":[80,0,0]})","");CHECK(!refusal(s).empty());}
    std::string why;CHECK(parse(with(R"({"id":"d1","asset":"portal","at":[50,0,0],"to":"d9"})",""),&why,true)&&!refusal(with(R"({"id":"o1","asset":"well","at":[0,0,0],"to":"o2"})","")).empty());   // while it is built it may lead to one that is gone
    {const Job p=must(with("",R"(,"powers":{"strand":120,"shove":12})"));const std::string t=canonical(p);CHECK(p.powers.strand==120&&p.powers.shove==12&&p.powers.leaps()&&party(p)&&swift(p)&&formatOf(p)==FormatParty&&t.find(R"("powers":{"leap":0,"again":0,"glide":false,"strand":120,"shove":12})")!=std::string::npos&&canonical(must(t))==t);
     const Job s=must(with("",R"(,"powers":{"shove":12})"));CHECK(!s.powers.leaps()&&!s.powers.none()&&formatOf(s)==FormatParty&&!party(must(with("",R"(,"powers":{"strand":0,"shove":0})"))));
     for(const char* bad:{R"({"strand":19})",R"({"strand":301})",R"({"shove":2})",R"({"shove":101})",R"({"tied":4})",R"({"tied":61})",R"({"pain":9})",R"({"pain":101})",R"({"strand":"far"})"})CHECK(!refusal(with("",std::string(",\"powers\":")+bad)).empty());}
    {const Job t=must(with("",R"(,"powers":{"tied":15})"));const std::string c=canonical(t);CHECK(t.powers.tied==15&&!t.powers.none()&&!t.powers.leaps()&&party(t)&&swift(t)&&formatOf(t)==Format&&c.find(R"("glide":false,"tied":15})")!=std::string::npos&&canonical(must(c))==c&&digestHex(t)!=digestHex(must(with("",R"(,"powers":{"tied":16})"))));}
    {const Job t=must(with("",R"(,"powers":{"pain":50})"));const std::string c=canonical(t);CHECK(t.powers.pain==50&&!t.powers.none()&&party(t)&&!swift(t)&&formatOf(t)==Format&&c.find(R"("glide":false,"pain":50})")!=std::string::npos&&canonical(must(c))==c);
     for(const Mode m:{Mode::Race,Mode::Coop}){Runner a(t,31,m),b(t,32,m);std::vector<Runner*> all{&a,&b};uint64_t ms=1000;for(auto* r:all)r->hold(500,77);std::vector<std::pair<uint64_t,uint16_t>> felt;
         const auto feed=[&]{ms+=100;for(auto* r:all){Sample s;s.ms=ms;s.at={0,0,0};s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;r->feed(s,o);for(auto& e:o.send)for(auto* x:all)if(x!=r){Out q;x->remote(e,q);}}};for(int i=0;i<15;++i)feed();
         Out o,q;a.pain(200,o);CHECK(o.send.size()==1&&o.send[0].kind==EventKind::Pain&&convoyOnly(EventKind::Pain));if(o.send.empty())continue;b.remote(o.send[0],q);CHECK(q.pains.size()==1&&q.pains[0]==std::make_pair(uint64_t(31),uint16_t(200)));Out again;b.remote(o.send[0],again);CHECK(again.pains.empty());}}
    // Whoever is shoved hears it, however they play, and nobody else; where a strand holds is for everybody, and neither is told to whoever joins later.
    for(const Mode m:{Mode::Race,Mode::Coop}){const Job k=must(with("",R"(,"powers":{"strand":120,"shove":12})"));Runner a(k,31,m),b(k,32,m),c(k,33,m);std::vector<Runner*> all{&a,&b,&c};uint64_t ms=1000;
        for(auto* r:all)r->hold(500,77);
        const auto feed=[&]{ms+=100;for(auto* r:all){Sample s;s.ms=ms;s.at={0,0,0};s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;r->feed(s,o);for(auto& e:o.send)for(auto* x:all)if(x!=r){Out q;x->remote(e,q);}}};for(int i=0;i<15;++i)feed();
        const auto tell=[&](Runner& from,Out& o){std::vector<Out> l(3);for(auto& e:o.send)for(size_t i=0;i<3;++i)if(all[i]!=&from)all[i]->remote(e,l[i]);return l;};
        CHECK(a.state()==State::Running&&b.state()==State::Running);Out o;a.shove(32,o);CHECK(o.send.size()==1&&o.send[0].kind==EventKind::Shove);auto l=tell(a,o);CHECK(l[1].shoves==std::vector<uint64_t>{31}&&l[2].shoves.empty()&&l[0].shoves.empty());
        Out w;c.strand(1234,w);l=tell(c,w);CHECK(l[0].strands.size()==1&&l[0].strands[0].first==33&&l[0].strands[0].second==1234&&l[1].strands.size()==1);Out self;a.shove(31,self);CHECK(self.send.empty());
        const Job calm=must(with("",R"(,"powers":{"strand":120})"));Runner d(calm,31,m);Out none;d.shove(32,none);CHECK(none.send.empty());}
    // A wagon that only goes on while somebody is with it: the same in both games, whoever is with it, and the job is done when it is there.
    {const std::string text=std::string(R"({"format":7,"name":"W","start":{"at":[-60,10,0],"countdown":false},"modes":["coop","race"],"paths":[{"id":"r0","points":")")+line300()+R"("},{"id":"r1","points":")"+line300()+R"(","mode":"pingpong"}],"objects":[{"id":"w1","asset":"scenery:assh_vhcl_p011","at":[0,10,0],"name":"The wagon","moves":{"as":"route","path":"r1","pace":50,"with":12}}],"stages":[{"id":"s1","objectives":[{"escort":"w1"}]}]})";
     const Job k=must(text);const std::string c=canonical(k);CHECK(canonical(must(c))==c&&c.find(R"("moves":{"as":"route","path":"r1","pace":50,"with":12})")!=std::string::npos&&c.find(R"({"escort":"w1"})")!=std::string::npos&&party(k)&&formatOf(k)==FormatParty&&endsUnseen(k)&&firstGoal(k));
     for(const char* bad:{R"("with":3)",R"("with":61)",R"("with":12,"wait":3)",R"("with":12,"after":3)",R"("with":true)"})CHECK(!refusal(replaceOnce(text,R"("with":12)",bad)).empty());
     CHECK(!refusal(replaceOnce(text,R"(,"with":12)","")).empty()&&!refusal(replaceOnce(text,R"({"escort":"w1"})",R"({"escort":"w2"})")).empty());               // by itself it is nothing to go along with
     for(const Mode m:{Mode::Coop,Mode::Race}){Runner a(k,31,m),b(k,32,m);std::vector<Runner*> all{&a,&b};std::map<uint64_t,Point> at{{31,{-60,10,0}},{32,{-60,10,3}}};uint64_t ms=1000;for(auto* r:all)r->hold(500,77);unsigned said=0;TeamEvent last;
         const auto feed=[&](int n,bool follows=false){for(int i=0;i<n;++i){ms+=100;if(follows)at[31]={a.rolled("r1",double(ms)),10,2};
             for(auto* r:all){for(auto* x:all)if(x!=r)r->sees(x->self(),at[x->self()]);Sample s;s.ms=ms;s.at=at[r->self()];s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;r->feed(s,o);for(auto& e:o.send){if(e.kind==EventKind::Rolls){++said;last=e;}for(auto* x:all)if(x!=r){Out q;x->remote(e,q);}}}}};
         feed(20);CHECK(a.state()==State::Running&&b.state()==State::Running&&a.rolled("r1",double(ms))==0&&a.escorts()&&a.objectiveLine(at[31]).find("Go to The wagon: ")==0&&!a.rolling("r0"));
         const auto go=[&](uint64_t who,double x,double z){auto& p=at[who];while(std::hypot(x-p.x,z-p.z)>2){const double n=std::hypot(x-p.x,z-p.z);p.x+=2*(x-p.x)/n;p.z+=2*(z-p.z)/n;feed(1);}p.x=x;p.z=z;};go(31,-14,2);said=0;at[31]={-12,10,2};feed(50,true);const double far=a.rolled("r1",double(ms));CHECK(far>18&&far<26&&std::fabs(b.rolled("r1",double(ms))-far)<1.5&&said>=3&&said<=6&&a.objectiveLine(at[31]).find("Stay with The wagon: ")==0&&b.objectiveLine(at[32]).find("Stay with The wagon: ")==0);
         {Runner late(k,33,m);late.hold(500,77);late.late(1500);Sample s;s.ms=ms;s.at={-60,10,0};s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;late.feed(s,o);Out q;late.remote(last,q);s.ms+=100;late.feed(s,o);CHECK(std::fabs(late.rolled("r1",double(s.ms))-a.rolled("r1",double(ms)))<8);}
         a.held("r1",true);feed(30);double stood=a.rolled("r1",double(ms));CHECK(std::fabs(stood-b.rolled("r1",double(ms)))<.3&&a.objectiveLine(at[31]).find("Enemies hold up The wagon: ")==0);feed(10);CHECK(a.rolled("r1",double(ms))==stood);a.held("r1",false);
         go(31,-60,0);feed(20);stood=a.rolled("r1",double(ms));feed(20);CHECK(a.rolled("r1",double(ms))==stood&&b.rolled("r1",double(ms))-stood<.3);                                                // nobody with it: it waits
         go(32,stood-16,-2);go(31,stood,2);feed(5);for(int i=0;i<500&&a.state()==State::Running;++i){at[32].x+=std::clamp(a.rolled("r1",double(ms))-at[32].x,-2.,2.);feed(1,true);}
         CHECK(a.state()==State::Finished);for(int i=0;i<30&&b.state()==State::Running;++i)feed(1);CHECK(b.state()==State::Finished&&std::fabs(b.rolled("r1",double(ms))-300)<1.5&&taken(a)&&taken(b));}}
    // Events that wait to go out: of where his strand holds only the last word is left, and who was caught goes before the rest.
    {namespace bc=ds::broadcast;using mod::jobrunner::Glue;mod::jobaction::Facts f;f.inWorld=true;f.limit=Tier::Boss;Glue g(1);std::string why;CHECK(g.load(replaceOnce(with("",R"(,"powers":{"strand":120})"),R"("modes":["race","coop"])",R"("modes":["race"])"),"race",f,&why));
     uint64_t ms=1000;const auto tick=[&]{ms+=100;Sample s;s.ms=ms;s.at={0,0,0};s.vitals=Vitals::Ok;s.flagsKnown=true;g.tick(s,f,ms);};for(int i=0;i<30;++i)tick();CHECK(g.go(ms,false).empty());for(int i=0;i<70;++i)tick();CHECK(g.runner()&&g.runner()->state()==State::Running);g.sent(g.signals().size());
     for(uint16_t w:{11,12,13}){g.strand(w);tick();}unsigned strands=0,arg=0;for(auto& x:g.signals())if(x.kind==bc::SignalKind::JobEvent&&bc::jobField(x.target)==uint32_t(EventKind::Strand)){++strands;arg=bc::jobArg(x.target);}CHECK(strands==1&&arg==13);
     // None of that is in the report of the run: the server would refuse all of it. Every kind has a name of its own.
     size_t told=0;for(auto& [e,at]:g.takeOwn()){++told;CHECK(e.kind!=EventKind::Strand&&!convoyOnly(e.kind));}CHECK(told>=1);
     std::set<std::string> names;for(unsigned i=1;i<=EventKindLast;++i)names.insert(eventName(EventKind(i)));CHECK(names.size()==EventKindLast&&!names.count("")&&!*eventName(EventKind(0))&&!*eventName(EventKind(EventKindLast+1)));
     for(auto k:{EventKind::Shove,EventKind::Strand,EventKind::Caught,EventKind::Rolls,EventKind::TrapLife})CHECK(convoyOnly(k));}
    // They catch each other: the one who began it catches first, once the others have had their start; a second in which one is free is a point.
    const std::string alone=replaceOnce(with("",""),R"("modes":["race","coop"])",R"("modes":["race"])");CHECK(!refusal(replaceOnce(with("",""),R"({"reach":["c1"]})",R"({"points":{"to":100,"seconds":60,"catch":"tag"}})")).empty());   // together nobody catches anybody
    for(const bool spread:{false,true}){const Job k=must(replaceOnce(alone,R"({"reach":["c1"]})",std::string(R"({"points":{"to":10000,"seconds":120,"catch":")")+(spread?"spread":"tag")+R"(","lead":5}})"));
        CHECK(party(k)&&formatOf(k)==FormatParty&&k.stages[0].objectives[0].lead==5&&canonical(must(canonical(k)))==canonical(k)&&canonical(k).find(std::string("\"catch\":\"")+(spread?"spread":"tag")+"\",\"lead\":5}")!=std::string::npos);
        const uint32_t team=Runner::teamId(32,digest32(k));Runner a(k,31,Mode::Race),b(k,32,Mode::Race),c(k,33,Mode::Race),late(k,34,Mode::Race);std::vector<Runner*> all{&a,&b,&c};std::map<uint64_t,Point> at{{31,{0,0,0}},{32,{6,0,0}},{33,{-6,0,0}},{34,{0,0,6}}};
        uint64_t ms=1000;for(auto* r:all)r->hold(500,team);
        std::vector<std::pair<uint64_t,uint64_t>> heard;const auto pass=[&](Runner* from,Out& o){for(auto& e:o.send)for(auto* x:all)if(x!=from){Out q;x->remote(e,q);if(x==&c)heard.insert(heard.end(),q.catches.begin(),q.catches.end());}};
        const auto feed=[&](int n){for(int i=0;i<n;++i){ms+=100;for(auto* r:all){for(auto* x:all)if(x!=r)r->sees(x->self(),at[x->self()]);Sample s;s.ms=ms;s.at=at[r->self()];s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;r->feed(s,o);pass(r,o);}}};
        feed(12);for(auto* r:all)CHECK(r->state()==State::Running&&r->chaseNow().on&&r->chaseNow().it==std::set<uint64_t>{32}&&r->chaseNow().lead>3000);CHECK(b.objectiveLine({}).find("They are running: ")==0&&a.objectiveLine({}).find("Run! They come in ")==0);
        at[33]={40,0,0};at[32]={1,0,0};feed(20);CHECK(a.chaseNow().it==std::set<uint64_t>{32}&&!a.pointsMine());                                 // not yet, however near he stands
        feed(40);for(auto* r:all)CHECK(r->chaseNow().it==(spread?std::set<uint64_t>{31,32}:std::set<uint64_t>{31}));CHECK(!heard.empty()&&heard.front()==std::make_pair(uint64_t(32),uint64_t(31))&&a.objectiveLine({}).find("Catch them: ")==0);
        const unsigned was=c.pointsMine();CHECK(was&&!a.pointsMine()&&(b.pointsMine()>0)==!spread);
        if(!spread){feed(25);CHECK(b.chaseNow().it==std::set<uint64_t>{31});at[31]={39,0,0};feed(5);CHECK(c.chaseNow().it==std::set<uint64_t>{33}&&a.chaseNow().free==2);   // not back at once to the one who had him
            Out w;c.welcome(w);CHECK(w.send.size()==1&&w.send[0].arg==playerTag(33));all.push_back(&late);late.hold(500,team);late.late(1500);Out q;for(auto* r:{&a,&b,&c}){Out n;TeamEvent e;e.player=r->self();e.seq=900;e.kind=EventKind::Started;late.remote(e,n);}late.remote(w.send[0],q);feed(3);CHECK(late.chaseNow().it==std::set<uint64_t>{33}&&late.chaseNow().free==3);}
        else{   // caught within a second of the last points he told of
            feed(30);const auto step=[&](unsigned by){ms=ms+by-100;feed(1);};for(const unsigned p=c.pointsMine();c.pointsMine()==p;)feed(1);step(960);step(100);step(940);at[31]={39,0,0};step(50);
            for(auto* r:all)CHECK(r->state()==State::Finished&&taken(*r));CHECK(c.pointsMine()>was&&c.pointsMine()>a.pointsMine());                                    // nobody is left: it is over, and who was free longest has won
            for(auto* r:all)for(auto& x:r->scores())CHECK(x.player!=33||x.points==c.pointsMine());CHECK(c.pointsMine()+10>pointsMost(k,ms-1000)-13&&c.pointsMine()<=pointsMost(k,ms-1000));}                                                        // by as much in every game
    }
    for(const char* bad:{R"("catch":"all","seconds":60)",R"("catch":"tag")",R"("catch":"tag","seconds":60,"teams":2)",R"("hide":true,"seconds":60)",R"("lead":5,"seconds":60)",R"("catch":"tag","seconds":60,"lead":121)",R"("catch":"tag","seconds":29)"})CHECK(!refusal(replaceOnce(alone,R"({"reach":["c1"]})",std::string(R"({"points":{"to":10000,)")+bad+"}}")).empty());
    CHECK(must(replaceOnce(alone,R"({"reach":["c1"]})",R"({"points":{"to":100,"seconds":60,"catch":"spread","hide":true}})")).stages[0].objectives[0].lead==mod::chase::HideDefault);
    // Whoever walks into the one and out of the other a tenth of a second later was not put there; whoever is elsewhere all at once was.
    CHECK(std::fabs(wayBetween(j,{49,0,0},{802,20,0})-3)<1e-9&&wayBetween(j,{0,0,0},{30,0,0})==30);
    {const Job chain=must(with(R"({"id":"d1","asset":"portal","at":[50,0,0],"to":"d2"},{"id":"d2","asset":"portal","at":[800,0,0]},{"id":"d3","asset":"portal","at":[805,0,0],"to":"d4"},{"id":"d4","asset":"portal","at":[2000,0,0],"to":"d1"})",""));CHECK(std::fabs(wayBetween(chain,{49,0,0},{2001,0,0})-7)<1e-9&&std::fabs(wayBetween(chain,{2001,0,0},{49,0,0})-2)<1e-9);}
    for(const bool door:{true,false}){const Job k=must(with(door?two:std::string(R"({"id":"o1","asset":"well","at":[-300,0,0]})"),""));Runner r(k,1,Mode::Race);r.hold(500,77);uint64_t ms=1000;
        const auto at=[&](double x,double y){Sample s;s.ms=ms+=100;s.at={x,y,0};s.vitals=Vitals::Ok;s.flagsKnown=true;Out o;r.feed(s,o);};for(int i=0;i<12;++i)at(0,0);for(double x=0;x<50;x+=.5)at(x,0);CHECK(r.state()==State::Running);at(802,20);at(803,20);CHECK((r.state()==State::Running)==door);}
}
// Gates (gate.h): checkpoints in the air, gone through at any speed; the server's replay sees the same from his track.
static void skyGates(){
    using mod::gate::Gate;using mod::gate::through;const Point at{100,10,0};const Gate east{true,90,0,40},flat{true,0,90,40};   // their middle 40 m over the ground, y 50
    CHECK(through(at,12,east,{90,49,0},{112,49,0},50)&&through(at,12,east,{112,49,0},{90,49,0},50));                              // either way
    CHECK(through(at,12,east,{0,49,3},{400,49,3},1000)&&through(at,12,east,{99,38,0},{101,38,0},50)&&!through(at,12,east,{99,36,0},{101,36,0},50));   // at 400 m/s; by its lower rim
    CHECK(!through(at,12,east,{90,49,13},{112,49,13},50)&&!through(at,12,east,{80,49,0},{98,49,0},50)&&!through(at,12,east,{90,10,0},{112,10,0},50));    // beside it, not yet there, under it
    CHECK(through(at,12,flat,{100,60,5},{103,40,5},300)&&!through(at,12,flat,{90,49,20},{112,49,20},300)&&!through(at,12,flat,{100,30,0},{100,45,0},300));   // one that lies flat is jumped through
    CHECK(!through(at,12,east,{-4000,49,0},{4000,49,0},50)&&!through(at,12,Gate{},{90,49,0},{112,49,0},50));                        // a teleport; no gate at all
    CHECK(!through(at,12,east,{80,49,0},{98.8,49,0},50)&&through(at,12,east,{80,49,0},{98.8,49,0},50,1.5));                          // the replay's rounded places
    {const auto q=mod::gate::ring(at,12,east);double low=1e9,high=-1e9;for(auto& p:q){CHECK(std::fabs(mod::gate::apart(p,{100,50,0})-12)<1e-6&&std::fabs(p.x-100)<1e-6);low=std::min(low,p.y);high=std::max(high,p.y);}CHECK(q.size()==48&&low<38.1&&high>61.9);
     for(auto& p:mod::gate::ring(at,12,flat))CHECK(std::fabs(p.y-50)<1e-6);}

    const std::string text=R"({"format":5,"name":"Up","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[300,10,0],"radius":12,"gate":{"yaw":90}},{"id":"c2","at":[900,10,0],"radius":12,"gate":{"yaw":90,"tilt":20,"up":120}},{"id":"c3","at":[1500,10,0],"radius":12,"name":"Down","gate":{"tilt":90,"up":60}}],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2","c3"]}]}],"finish":{"at":[1700,10,0],"radius":10},"restrictions":[{"rule":"no_fast_travel","on":"fail"}],"powers":{"leap":300}})";
    const Job j=must(text);const std::string c=canonical(j);CHECK(wild(j)&&c.find("{\"format\":5,")==0&&canonical(must(c))==c&&c.find(R"("gate":{"yaw":90,"tilt":0,"up":30}})")!=std::string::npos&&c.find(R"("name":"Down","gate":{"yaw":0,"tilt":90,"up":60}})")!=std::string::npos);
    CHECK(mod::gate::apart(middle(j.checkpoints[1]),{900,130,0})<1e-9&&checkpointAt(j,{900,130,0})==&j.checkpoints[1]&&!checkpointAt(j,{900,10,0}));
    for(auto b:{R"("gate":{"yaw":360})",R"("gate":{"tilt":91})",R"("gate":{"up":2001})",R"("gate":{"roll":1})",R"("gate":true)"})CHECK(!refusal(replaceOnce(text,R"("gate":{"yaw":90})",b)).empty());
    // Flown at 300 m/s with twenty looks a second: every gate counts, and so it does for the server.
    struct Leg { Point to;double speed; };
    auto run=[&](const std::vector<Leg>& legs,Runner& r){Out o;uint64_t ms=1000;Point p{0,10,0};auto feed=[&]{Sample s;s.ms=ms+=50;s.at=p;s.vehicle=true;s.vitals=Vitals::Ok;s.flagsKnown=true;r.feed(s,o);};
        for(int i=0;i<40;++i)feed();
        for(auto& l:legs){const Point from=p;const double far=mod::gate::apart(from,l.to);for(double m=0;m<far;){m=std::min(far,m+l.speed*.05);p={from.x+(l.to.x-from.x)*m/far,from.y+(l.to.y-from.y)*m/far,from.z+(l.to.z-from.z)*m/far};feed();}}
        for(int i=0;i<4;++i)feed();
        return ms;};
    const std::vector<Leg> way{{{120,38,0},60},{{310,40,2},300},{{890,125,0},300},{{950,140,0},300},{{1500,90,0},300},{{1501,40,0},80},{{1700,10,0},200}};
    {Runner r(j,1,Mode::Race);run(way,r);CHECK(r.state()==State::Finished&&taken(r)&&r.has(0)&&r.has(1)&&r.has(2));
     const Track t{digest32(j),r.result(),r.track()};const auto back=mod::jobs::decodeTrack(mod::jobs::encodeTrack(t,j.start.at),j.start.at,nullptr);
     CHECK(back&&verify(j,*back,Mode::Race).empty());
     // A track of hours: what lies on either side of a gate is never thinned out of it.
     auto longer=t;const auto last=longer.points.back();for(int i=1;i<4000;++i){auto p=last;p.kept=false;p.ms+=uint64_t(i)*2000;longer.points.push_back(p);}
     const auto thin=mod::jobs::decodeTrack(mod::jobs::encodeTrack(longer,j.start.at),j.start.at,nullptr);CHECK(thin&&thin->points.size()<=TrackPointsMax);
     if(thin){Runner q(j,0,Mode::Race);q.quiet(true);q.trustUnseen(true);Out o;for(auto& p:thin->points){Sample s;s.ms=1000+p.ms;s.at=p.at;s.vehicle=p.vehicle;q.feed(s,o);}CHECK(q.has(0)&&q.has(1)&&q.has(2));}}
    // Past the second one: it is still the next, and nobody finishes.
    {auto off=way;off[2].to.y=off[3].to.y=200;Runner r(j,1,Mode::Race);run(off,r);CHECK(r.state()==State::Running&&r.has(0)&&!r.has(1)&&!r.has(2)&&r.target()&&mod::gate::apart(r.target()->second,{900,130,0})<1e-9);
     const Track t{digest32(j),20000,r.track()};CHECK(verify(j,t,Mode::Race).find("does not finish")!=std::string::npos);}
    // Quick is not a teleport here; five kilometres in a moment still is.
    {Runner r(j,1,Mode::Race);run({{{120,38,0},60},{{6000,38,0},200000}},r);CHECK(r.state()==State::Failed&&r.reason()=="teleported");}
    // A trigger at a gate, and its points.
    {const Job k=must(R"({"format":5,"name":"Up","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[300,10,0],"radius":12,"gate":{"yaw":90}}],"stages":[{"id":"s1","objectives":[{"points":{"to":50}}]}],"triggers":[{"id":"t1","when":{"checkpoint":"c1"},"who":"each","do":[{"message":"Through"}]}]})");
     Runner r(k,1,Mode::Race);run({{{120,38,0},60},{{700,40,0},400}},r);CHECK(r.points()==PointsCheckpoint&&r.firedIds()==std::vector<std::string>{"t1"});}
}
// The floor is tar: a level that rises over the whole job; who has it over his head is out, the last one who is not has won.
static void floorIsTar(){
    const std::string text=R"({"format":5,"name":"Up","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"stages":[{"id":"s1","objectives":[{"outlast":true}]}],"tar":{"from":-2,"rise":60,"wait":10,"to":40}})";
    const Job j=must(text);const std::string c=canonical(j);CHECK(wild(j)&&outlastOf(j)&&c.find("{\"format\":5,")==0&&canonical(must(c))==c&&c.find(R"("tar":{"from":-2,"to":40,"rise":60,"wait":10})")!=std::string::npos&&c.find(R"({"outlast":true})")!=std::string::npos);
    CHECK(tarLevel(j,0)==8&&tarLevel(j,10000)==8&&std::fabs(tarLevel(j,20000)-18)<1e-9&&tarLevel(j,600000)==50&&must(replaceOnce(text,R"({"from":-2,"rise":60,"wait":10,"to":40})","{}")).tar.rise==Tar().rise);
    for(auto b:{R"({"from":5,"to":5})",R"({"rise":0})",R"({"from":-1001})",R"({"wait":3601})",R"({"depth":1})","true"})CHECK(!refusal(replaceOnce(text,R"({"from":-2,"rise":60,"wait":10,"to":40})",b)).empty());
    CHECK(!refusal(replaceOnce(text,R"("outlast":true)",R"("outlast":false)")).empty());
    // Arms and gear: each player's own, so they are no cargo to deliver; several at a place, and there again after a while.
    {const std::string t=replaceOnce(text,R"("tar":{"from":-2,"rise":60,"wait":10,"to":40})",R"("objects":[{"id":"o1","asset":"rifle","at":[3,10,4],"count":3,"back":30},{"id":"o2","asset":"blood_bag","at":[5,10,4]},{"id":"o3","asset":"resins","at":[6,10,4]}])");
     const Job k=must(t);const std::string w=canonical(k);CHECK(gearOf(k)==2&&ownCargo(k)==1&&k.objects[0].spawn.count==3&&k.objects[0].back==30&&k.format==5&&canonical(must(w))==w&&w.find(R"("count":3,"back":30)")!=std::string::npos&&w.find(R"("asset":"blood_bag","at":[5,10,4]})")!=std::string::npos);
     const std::string plain=replaceOnce(replaceOnce(t,R"("format":5)",R"("format":4)"),R"([{"outlast":true}])",R"([{"survive":{"seconds":20}}])");CHECK(must(plain).format==5);   // an older game is told that it is too old, not that the job is broken
     for(auto bad:{std::pair{R"("count":3)",R"("count":9)"},std::pair{R"("back":30)",R"("back":5)"},std::pair{R"("back":30)",R"("back":601)"},std::pair{R"("asset":"resins","at":[6,10,4])",R"("asset":"resins","at":[6,10,4],"count":2)"}})CHECK(!refusal(replaceOnce(t,bad.first,bad.second)).empty());
     std::string many;for(int i=0;i<61;++i)many+=(i?",":"")+std::string(R"({"id":"g)")+std::to_string(i)+R"(","asset":"grenades","at":[3,10,4]})";CHECK(refusal(replaceOnce(t,R"({"id":"o2","asset":"blood_bag","at":[5,10,4]})",many)).find("arms and gear")!=std::string::npos);}
    // The other ways: all bare ground, from when it comes, for who stands on it and not for who stands on a rock; and from the start over the land.
    {const std::string g=replaceOnce(text,R"({"from":-2,"rise":60,"wait":10,"to":40})",R"({"ground":true,"wait":5})"),w=replaceOnce(text,R"({"from":-2,"rise":60,"wait":10,"to":40})",R"({"spread":600,"wait":5})");
     const Job a=must(g),b=must(w);CHECK(a.tar.ground&&!a.tar.rise&&canonical(must(canonical(a)))==canonical(a)&&canonical(a).find(R"("rise":0,"wait":5,"ground":true})")!=std::string::npos&&b.tar.spread==600&&!b.tar.rise&&canonical(b).find(R"("rise":0,"wait":5,"spread":600})")!=std::string::npos&&tarSpread(b,5000)==0&&tarSpread(b,11000)==60);
     for(auto bad:{R"({"rise":0})",R"({"spread":5})",R"({"spread":600,"rise":3})",R"({"spread":600,"ground":true})",R"({"ground":1})"})CHECK(!refusal(replaceOnce(text,R"({"from":-2,"rise":60,"wait":10,"to":40})",bad)).empty());
     const auto run=[](const Job& j,Runner& r,double metresPerS,std::optional<bool> bare,int ticks){r.hold(500,77);uint64_t ms=1000;double x=0;std::string line;for(int i=0;i<ticks&&(r.state()==State::Held||r.state()==State::Running);++i){ms+=100;x+=metresPerS*.1;Sample s;s.ms=ms;s.at={x,10,0};s.vitals=Vitals::Ok;s.flagsKnown=true;s.bare=bare;Out o;r.feed(s,o);if(i==30)line=r.tarLine(s.at);}(void)j;return line;};
     {Runner r(a,1,Mode::Race);const auto l=run(a,r,0,true,200);CHECK(l=="the ground turns to tar in 2 s"&&r.state()==State::Failed&&r.reason()=="taken by the tar");}
     {Runner r(a,1,Mode::Race);run(a,r,0,false,200);CHECK(r.state()==State::Running&&r.tarLine({0,10,0})=="stay off the bare ground"&&r.tar().ground);}
     {Runner r(a,1,Mode::Race);run(a,r,0,std::nullopt,200);CHECK(r.state()==State::Running);}
     // Ten metres a second it comes: who walks is caught, who runs from it is not, and is told how near it is.
     {Runner r(b,1,Mode::Race);const auto l=run(b,r,1.5,false,300);CHECK(l.find("the tar comes in ")==0&&r.state()==State::Failed);}
     {Runner r(b,1,Mode::Race);run(b,r,12,true,300);CHECK(r.state()==State::Running&&r.tar().radius&&*r.tar().radius>200&&r.tarLine({360,10,0}).find(" behind you")!=std::string::npos&&!r.inTar());}
     // The replay looks for one who stayed far inside it.
     {Runner r(b,1,Mode::Race);run(b,r,12,true,300);Track t{digest32(b),r.result(),r.track()};auto low=t;for(auto& p:low.points)p.at.x=0;CHECK(verify(b,low,Mode::Race,true).find("taken by the tar")!=std::string::npos);}}
    // Three of them: one stays where he is, one climbs half way, one goes on up. Each is out when it is over his head, and not before; the last has won.
    std::vector<Runner> r;for(uint64_t id:{1,2,3})r.emplace_back(j,id,Mode::Race);for(auto& x:r)x.hold(500,77);
    double at[3]={10,10,10};const double most[3]={10,30,500};uint64_t ms=1000,over[3]={0,0,0};bool warned=false;
    for(int i=0;i<900;++i){ms+=100;std::vector<Out> o(3);for(size_t k=0;k<3;++k){at[k]=std::min(most[k],at[k]+.12);Sample s;s.ms=ms;s.at={5,at[k],0};s.vitals=Vitals::Ok;s.flagsKnown=true;r[k].feed(s,o[k]);if(!over[k]&&r[k].state()>State::Suspended)over[k]=ms;}
        for(auto& n:o[0].notes)warned|=n.text.find("The tar has you")==0;
        if(i==50)CHECK(r[2].standing()==3&&r[0].objectiveLine({5,10,0})=="Be the last one standing: 3 of 3 left"&&r[0].tarLine({5,10,0})=="the tar 2 m below you");
        for(size_t k=0;k<3;++k)for(auto& e:o[k].send)for(size_t m=0;m<3;++m)if(m!=k)r[m].remote(e,o[m]);}
    CHECK(warned&&r[0].state()==State::Failed&&r[0].reason()=="taken by the tar"&&r[1].state()==State::Failed&&r[2].state()==State::Finished&&taken(r[2])&&r[2].standing()==1);
    CHECK(over[0]>1000+13000&&over[0]<1000+16500&&over[1]>1000+33000&&over[1]<1000+37000&&over[2]>=over[1]&&over[2]<over[1]+500);
    {const Track t{digest32(j),r[2].result(),r[2].track()};CHECK(verify(j,t,Mode::Race,true).empty());auto low=t;for(auto& p:low.points)p.at.y=10;CHECK(verify(j,low,Mode::Race,true).find("taken by the tar")!=std::string::npos);}
    // Up to the neck and out again is not the end; a deep fall into it is, at once.
    {Runner q(j,1,Mode::Race);q.hold(500,9);Out o;uint64_t t=1000;auto feed=[&](double y,int n){for(int i=0;i<n;++i){Sample s;s.ms=t+=100;s.at={5,y,0};s.vitals=Vitals::Ok;s.flagsKnown=true;q.feed(s,o);}};
     feed(10,110);CHECK(!q.inTar()&&q.tar().level);feed(8,12);feed(30,5);feed(10.9,20);CHECK(q.state()==State::Running);feed(30,100);feed(12,12);CHECK(q.state()==State::Failed);}
    // With a time to stay alive for: whoever still stands when it is over has won with it, alone too.
    {const Job k=must(replaceOnce(text,R"({"outlast":true})",R"({"outlast":true},{"survive":{"seconds":20}})"));Runner q(k,1,Mode::Race);q.hold(500,9);Out o;uint64_t t=1000;for(int i=0;i<230;++i){Sample s;s.ms=t+=100;s.at={5,100,0};s.vitals=Vitals::Ok;s.flagsKnown=true;q.feed(s,o);}
     CHECK(q.state()==State::Finished);const Track u{digest32(k),q.result(),q.track()};CHECK(verify(k,u,Mode::Race,true).empty());}
}
static void format(){
    Job j=must(example());
    CHECK(j.name=="Mountain express"&&j.version==4&&j.checkpoints.size()==2&&j.areas.size()==2&&j.stages.size()==2&&j.triggers.size()==2&&j.line&&j.line->decoded.size()==4);
    CHECK(j.id.rfind("local-",0)==0&&j.id==localId(j));   // no id: the local one
    const std::string c=canonical(j);
    CHECK(canonical(must(c))==c);                          // idempotent, and parse gives it back
    CHECK(c.find(' ')==std::string::npos||c.find("\"Mountain express\"")!=std::string::npos);
    CHECK(c.find("\"at\":[150,10,0]")!=std::string::npos);
    // Positions to quarter metres, printed shortest.
    {Job k=must(replaceOnce(example(),"\"at\":[100,10,0]","\"at\":[100.13,-0.1,-880.25]"));auto t=canonical(k);CHECK(t.find("[100.25,0,-880.25]")!=std::string::npos);}
    // The digest: stable across key order, the name, the text, the author and the version; not across a moved checkpoint.
    const auto d=digestHex(j);CHECK(d.size()==32&&digest32(j)==digest32(d));
    {json::Value v=json::parse(example());json::Value w=json::Value::object();auto m=v.members();std::reverse(m.begin(),m.end());for(auto& x:m)w.set(x.first,x.second);
     CHECK(digestHex(must(w.dump()))==d);}
    {std::string s=replaceOnce(example(),"\"Mountain express\"","\"Hill run\"");s=replaceOnce(s,"\"version\":4","\"version\":9");s=replaceOnce(s,"\"name\":\"Ann\"","\"name\":\"Bob\"");
     s=replaceOnce(s,"Two cases over the pass.","Other words.");Job k=must(s);k.id=j.id;CHECK(digestHex(k)==d);}
    {Job k=must(replaceOnce(example(),"\"at\":[200,10,0]","\"at\":[201,10,0]"));k.id=j.id;CHECK(digestHex(k)!=d);}
    CHECK(tier(j)==Tier::Weather&&!writesSave(j)&&!usesFallback(j));
    // Refusals, each naming why.
    CHECK(refusal(replaceOnce(example(),"\"pvp\":null","\"pvp\":null,\"extra\":1")).find("unknown field \"extra\"")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"\"radius\":8,\"name\":\"Ridge\"","\"radius\":8,\"name\":\"Ridge\",\"x\":1")).find("unknown field")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"follow\":true}","{\"content\":\"x\"}")).find("not in format 1")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"follow\":true}","{\"jump\":true}")).find("unknown objective")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"cargo_damage\",\"on\":\"fail\"}")).find("not checkable in this build")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"fly\"}")).find("unknown rule")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"rain\":{\"seconds\":60},\"where\":\"team\"}","{\"spawn_mules\":{}}")).find("needs the open-world spawner")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"rain\":{\"seconds\":60},\"where\":\"team\"}","{\"loadsave\":\"1\"}")).find("unknown action")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"rain\":{\"seconds\":60},\"where\":\"team\"}","{\"rain\":{\"seconds\":5}}")).find("10 to 600")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"enter\":\"a1\"}","{\"enter\":\"a9\"}")).find("area a9 does not exist")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"[\"c1\",\"c2\"]","[\"c1\",\"c3\"]")).find("checkpoint c3 does not exist")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"\"id\":\"c2\"","\"id\":\"c1\"")).find("used twice")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"\"pvp\":null","\"pvp\":{}")).find("pvp.actions")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"[[240,-10],[260,-10],[250,10]]","[[240,-10],[260,-10]]")).find("3 to 32 corners")!=std::string::npos);
    CHECK(!refusal(replaceOnce(example(),"\"once\":true,\"do\":[{\"message\"","\"once\":false,\"do\":[{\"message\"")).empty());   // once false needs every
    CHECK(refusal(replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"boss_trap\":{\"boss\":\"titan\",\"at\":[150,10,0]}}")).empty());   // a boss trap is a format 1 kind
    {Job k=must(replaceOnce(replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"boss_trap\":{\"boss\":\"titan\",\"at\":[150,10,0]}}"),"{\"follow\":true}","{\"defeat\":\"t1\"}"));CHECK(tier(k)==Tier::Boss);}
    CHECK(!refusal(replaceOnce(example(),"{\"follow\":true}","{\"defeat\":\"t2\"}")).empty());   // t2 has no boss trap
    CHECK(!refusal(replaceOnce(example(),"\"format\":1","\"format\":9")).empty()&&!refusal(replaceOnce(example(),"\"format\":1","\"format\":0")).empty());
    for(const char* f:{"1","2","3","4"}){Job k=must(replaceOnce(example(),"\"format\":1",std::string("\"format\":")+f));CHECK(k.format==4&&canonical(k)==canonical(j)&&canonical(k).rfind("{\"format\":4,",0)==0);}   // read in any format, kept in one
    CHECK(!refusal("").empty()&&!refusal("[]").empty()&&!refusal("{\"format\":1}").empty());
    CHECK(!refusal(std::string(BytesMax+1,' ')).empty());
    // Every truncation of the canonical form is refused (and nothing crashes).
    unsigned taken=0;for(size_t n=0;n<c.size();++n)taken+=parse(c.substr(0,n)).has_value();CHECK(taken==0);
    // Random documents: every value of the example replaced by a wrong type or a random one, and random bytes changed;
    // nothing crashes and whatever is taken reads back as its canonical form.
    std::mt19937 rng(7);
    const json::Value base=json::parse(c);
    std::vector<json::Value> junk={json::Value(),json::Value(true),json::Value(int64_t(-5)),json::Value(1e9),json::Value("x"),json::Value::array(),json::Value::object(),json::Value(int64_t(100000))};
    std::function<void(json::Value&,unsigned)> mutate=[&](json::Value& v,unsigned depth){
        if(v.isObject()&&!v.members().empty()){auto m=v.members();auto& pick=m[rng()%m.size()];json::Value x=pick.second;
            if(depth<6&&rng()%2)mutate(x,depth+1);else x=junk[rng()%junk.size()];v.set(pick.first,x);}
        else if(v.isArray()&&!v.items().empty()){auto items=v.items();auto& pick=items[rng()%items.size()];if(depth<6&&rng()%2)mutate(pick,depth+1);else pick=junk[rng()%junk.size()];
            json::Value a=json::Value::array();for(auto& i:items)a.push(i);v=a;}
        else v=junk[rng()%junk.size()];};
    unsigned ok=0;
    for(int i=0;i<3000;++i){json::Value v=base;mutate(v,0);auto t=v.dump();auto k=parse(t);if(k){++ok;CHECK(canonical(must(canonical(*k)))==canonical(*k));}}
    for(int i=0;i<3000;++i){std::string t=c;for(int k=0;k<3;++k)t[rng()%t.size()]=char(rng()%96+32);auto k=parse(t);if(k)CHECK(canonical(must(canonical(*k)))==canonical(*k));}
    CHECK(ok>0&&ok<3000);
}
static void paste(){
    Job j=must(example());auto s=encodePaste(j);
    CHECK(s.rfind("DSJ1-",0)==0);auto k=decodePaste(s);CHECK(k&&canonical(*k)==canonical(j));
    CHECK(compress(canonical(j)).size()<canonical(j).size());
    std::string why;auto t=s;t[20]=t[20]=='0'?'1':'0';CHECK(!decodePaste(t,&why)&&why.find("incomplete")!=std::string::npos);
    CHECK(!decodePaste(s.substr(0,s.size()-7),&why));
    CHECK(!decodePaste("DSR1-AAAA",&why)&&why.find("DSJ1")!=std::string::npos);
    std::mt19937 rng(3);for(int i=0;i<300;++i){std::vector<uint8_t> b(rng()%64);for(auto& x:b)x=uint8_t(rng());decompress(b);}   // never crashes
    std::string rep(5000,'a');auto z=compress(rep);CHECK(z.size()<200&&decompress(z)==rep);
    CHECK(!decompress(z,4000).has_value());
}
static void imported(){
    mod::route::Route r;r.name="Ridge run";r.author="Ann";r.rules.width=12;r.rules.noVehicles=true;r.rules.timeLimit=600;r.rules.minCases=2;r.points={{0,10,0},{150,10,0},{300,10,0}};
    std::string why;auto j=importRoute(mod::route::encode(r),&why);
    CHECK(j&&j->name=="Ridge run"&&j->stages.size()==1&&j->stages[0].objectives[0].kind==ObjectiveKind::Follow&&j->line&&j->line->width==12);
    CHECK(j&&j->start.cases==2&&!j->start.countdown&&j->finish&&j->finish->at.x==300&&j->restrictions.size()==5&&j->id==localId(*j));
    CHECK(!importRoute("DSR1-ZZZZ",&why));
}

// ---- The runner -------------------------------------------------------------------------------------------------------
struct Walk {
    Runner r;Out out;uint64_t ms=1000;
    Walk(const Job& j,Mode m=Mode::Race,uint64_t self=1):r(j,self,m){}
    Out& at(double x,double z,double y=10,uint64_t step=100,bool vehicle=false){Sample s;s.ms=ms+=step;s.at={x,y,z};s.vehicle=vehicle;s.cases=3;s.vitals=Vitals::Ok;s.flagsKnown=true;r.feed(s,out);return out;}
    // Walks in a straight line to (x, z) at `speed` m/s, a sample every 100 ms.
    void to(double x,double z,double speed=6,double y=10){
        double d=std::hypot(x-px,z-pz);int n=std::max(1,int(d/(speed*0.1)));
        for(int i=1;i<=n;++i)at(px+(x-px)*i/n,pz+(z-pz)*i/n,y);
        px=x;pz=z;}
    double px=0,pz=0;
    bool said(const std::string& part) const {for(auto& n:out.notes)if(n.text.find(part)!=std::string::npos)return true;return false;}
    size_t posted(ActionKind k) const {size_t n=0;for(auto& a:out.actions)if(a.action.kind==k)++n;return n;}
};
// A job's own cargo: only its pieces count, carried or set down there, and the guide goes to them first.
void ownCargoRuns(){
    std::string why;const auto j=parse(R"({"format":4,"name":"Boxes","start":{"at":[0,10,0],"countdown":false},"objects":[{"id":"o1","asset":"resins","at":[20,10,0]},{"id":"o2","asset":"metals","at":[30,10,0]}],"finish":{"at":[100,10,0],"radius":10},"stages":[{"id":"s1","objectives":[{"deliver":{"cases":2,"to":"finish"}}]}]})",&why);
    CHECK(j&&ownCargo(*j)==2);if(!j){std::puts(why.c_str());return;}
    Job k=*j;Runner r(k,1,Mode::Coop);Out o;uint64_t ms=1000;using P=Sample::Piece;
    auto feed=[&](double x,std::vector<P> c){Sample s;s.ms=ms+=100;s.at={x,10,0};s.cases=9;s.vitals=Vitals::Ok;s.flagsKnown=true;s.cargo=c;r.feed(s,o);};
    const P a{{20,10,0},true,false},b{{30,10,0},false,false};
    for(int i=0;i<3;++i)feed(0,{a,b});for(int i=1;i<=15;++i)feed(i,{a,b});CHECK(r.state()==State::Running);
    CHECK(r.target()&&r.target()->first=="Cargo"&&r.target()->second.x==20);
    feed(20,{{{20,10,0},true,true},b});CHECK(r.target()&&r.target()->second.x==30);
    for(double x=20;x<=100;x+=0.6)feed(x,{{{x,10,0},true,true},b});CHECK(r.state()==State::Running);   // nine of his own do not count
    feed(100,{{{97,10,0},true,false},{{100,10,0},true,true}});feed(100,{{{97,10,0},true,false},{{100,10,0},true,true}});CHECK(r.state()==State::Finished&&taken(r));
}
// Everybody begins with crates of their own and brings them there: in a race whoever has first, in a convoy once all have.
void givenRuns(){
    const std::string base=R"({"format":8,"name":"Load up","modes":["coop","race"],"start":{"at":[0,10,0],"countdown":false,"give":[{"item":"resins_small","count":2}]},"objects":[],"finish":{"at":[100,10,0],"radius":10},"stages":[{"id":"s1","objectives":[{"deliver":{"cases":2,"to":"finish","each":true}}]}]})";
    const auto j=must(base);CHECK(givenOf(j)==2&&!ownCargo(j)&&eachBrings(j)&&formatOf(j)==Format&&canonical(must(canonical(j)))==canonical(j));
    CHECK(canonical(j).find("\"give\":[{\"item\":\"resins_small\",\"count\":2}]")!=std::string::npos&&canonical(j).find("{\"deliver\":{\"cases\":2,\"to\":\"finish\",\"each\":true}}")!=std::string::npos);
    // The crates there always were, brought by whomever: still written as before.
    CHECK(formatOf(must(replaceOnce(replaceOnce(base,"resins_small","resins"),",\"each\":true","")))==FormatPlain&&formatOf(must(replaceOnce(base,",\"each\":true","")))==Format&&formatOf(must(replaceOnce(base,"resins_small","resins")))==Format);
    CHECK(refusal(replaceOnce(base,"resins_small","rifle")).find("a kind of crate")!=std::string::npos&&refusal(replaceOnce(base,"resins_small","gold")).find("a kind of crate")!=std::string::npos&&!refusal(replaceOnce(base,"\"count\":2}]","\"count\":21}]")).empty());
    CHECK(refusal(replaceOnce(base,"\"count\":2}]","\"count\":20},{\"item\":\"metals\",\"count\":20},{\"item\":\"ceramics\"}]")).find("at most 40")!=std::string::npos&&refusal(replaceOnce(base,"\"format\":8","\"format\":9")).find("newer OpenStrand")!=std::string::npos);
    using P=Sample::Piece;const auto crate=[](double x,bool carried,bool mine=true){P p;p.at={x,10,0};p.there=true;p.carried=carried;p.mine=mine;return p;};
    struct Two {Runner a,b;Out oa,ob;uint64_t ms=1000;
        Two(const Job& j,Mode m):a(j,1,m),b(j,2,m){}
        void feed(double x,std::vector<P> ca,double y,std::vector<P> cb){oa=Out();ob=Out();ms+=100;Sample s;s.ms=ms;s.cases=9;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,0};s.cargo=ca;a.feed(s,oa);s.at={y,10,0};s.cargo=cb;b.feed(s,ob);
            for(auto& e:oa.send)b.remote(e,ob);for(auto& e:ob.send)a.remote(e,oa);}
        double x=0,y=0;   // on foot, both at once
        void go(double tx,const std::vector<P>& ca,double ty,const std::vector<P>& cb){while(std::fabs(tx-x)>1e-9||std::fabs(ty-y)>1e-9){x+=std::clamp(tx-x,-.6,.6);y+=std::clamp(ty-y,-.6,.6);feed(x,ca,y,cb);}for(int i=0;i<2;++i)feed(x,ca,y,cb);}
        void out(){for(int i=0;i<3;++i)feed(0,{},0,{});go(20,{},20,{});}};
    const std::vector<P> two{crate(100,true),crate(100,true)},one{crate(100,true),crate(20,false)};
    {   Two w(j,Mode::Race);w.out();CHECK(w.a.state()==State::Running&&w.b.state()==State::Running);
        w.go(20,{crate(20,true),crate(18,false)},20,{});const auto t=w.a.target();CHECK(t&&t->first=="Cargo"&&t->second.x==18&&w.a.objectiveLine({20,10,0}).find("Pick up the cargo (1 of 2 with you)")==0);
        w.go(100,one,100,one);CHECK(w.a.state()==State::Running);        // one of two is not enough
        w.go(100,two,100,one);CHECK(w.a.state()==State::Finished&&taken(w.a)&&w.b.state()==State::Running);}   // his own only: hers are not in his race
    {   Two w(j,Mode::Coop);w.out();w.go(100,two,20,{});CHECK(w.a.state()==State::Running&&w.b.state()==State::Running);   // two crates are there, but hers are not
        CHECK(w.a.objectiveLine({100,10,0})=="Your crates are there. Waiting for the others: 1 of 2"&&w.b.objectiveLine({20,10,0}).find("others")==std::string::npos);
        w.go(100,two,100,one);CHECK(w.b.state()==State::Running);
        w.go(100,two,100,two);CHECK(w.a.state()==State::Finished&&w.b.state()==State::Finished&&taken(w.a)&&taken(w.b));}
    // Handle with care: one that is too damaged does not count, he is told, and with too few left the run is over; in a race over what lies there it is not.
    {   const auto care=must(replaceOnce(base,"\"each\":true","\"each\":true,\"condition\":80"));CHECK(careOf(care)==80&&formatOf(care)==Format&&canonical(must(canonical(care)))==canonical(care)&&canonical(care).find("\"each\":true,\"condition\":80}")!=std::string::npos&&!careOf(j)&&canonical(j).find("condition")==std::string::npos);
        CHECK(formatOf(must(replaceOnce(replaceOnce(replaceOnce(base,"resins_small","resins"),",\"each\":true",",\"condition\":50"),"\"format\":8","\"format\":8")))==Format&&!refusal(replaceOnce(base,"\"each\":true","\"condition\":101")).empty());
        const auto at=[&](P p,double life){p.life=life;return p;};
        Two w(care,Mode::Race);w.out();std::string said;
        w.go(100,{at(crate(100,true),.796),crate(20,false)},20,two);CHECK(w.a.state()==State::Running&&w.a.target()&&w.a.target()->second.x==20);   // 79.6 is 80
        w.go(100,{at(crate(100,true),.78),at(crate(100,true),.9)},20,two);CHECK(w.a.state()==State::Running);
        for(int i=0;i<90;++i)w.feed(100,{at(crate(100,true),.78),at(crate(100,true),.9)},20,two);CHECK(w.a.state()==State::Running);
        for(int i=0;i<20;++i)w.feed(100,{at(crate(100,true),.78),at(crate(100,true),.9)},20,two);CHECK(w.a.state()==State::Failed&&w.a.reason()=="too much of the cargo is damaged"&&w.b.state()==State::Running);
        Two z(care,Mode::Race);z.out();z.x=100;bool told=false;z.feed(20,{at(crate(20,true),.5),crate(20,true)},20,two);for(auto& n:z.oa.notes)told|=n.text=="This crate is too damaged to count: 50 percent of it is left.";CHECK(told);
        z.feed(20,{at(crate(20,true),.5),crate(20,true)},20,two);CHECK(z.oa.notes.empty());
        Two ok(care,Mode::Race);ok.out();ok.go(100,{at(crate(100,true),.8),crate(100,true)},20,two);CHECK(ok.a.state()==State::Finished&&taken(ok.a));}
    // Crates that lie in the job as well: what each began with counts for the one goal, the others for the other.
    const auto both=must(replaceOnce(replaceOnce(base,"\"objects\":[]",R"("objects":[{"id":"o1","asset":"metals","at":[50,10,0]}])"),"{\"deliver\":{\"cases\":2","{\"deliver\":{\"cases\":1,\"to\":\"finish\"}},{\"deliver\":{\"cases\":2"));
    {   Runner r(both,1,Mode::Race);Out o;uint64_t ms=1000;const auto feed=[&](double x,std::vector<P> c){Sample s;s.ms=ms+=100;s.at={x,10,0};s.vitals=Vitals::Ok;s.flagsKnown=true;s.cargo=c;r.feed(s,o);};
        const auto lies=crate(50,false,false);for(int i=0;i<3;++i)feed(0,{lies});for(double x=0;x<100;x+=.6)feed(x,{lies});
        feed(100,{crate(100,true),crate(100,true),lies});feed(100,{crate(100,true),crate(100,true),lies});CHECK(r.state()==State::Running&&r.target()&&r.target()->second.x==50);
        feed(100,{crate(100,true),crate(100,true),crate(100,true,false)});feed(100,{crate(100,true),crate(100,true),crate(100,true,false)});CHECK(r.state()==State::Finished&&taken(r));}
}
// The job's crates have numbers: each counts once, whoever brings it and whoever says so; what somebody else has is on its way in a convoy and out of
// reach in a race.
void numberedCrates(){
    using P=Sample::Piece;const std::string base=R"({"format":4,"name":"Boxes","modes":["coop","race"],"start":{"at":[0,10,0],"countdown":false},"objects":[{"id":"o1","asset":"resins","at":[20,10,0]},{"id":"o2","asset":"metals","at":[30,10,0]}],"finish":{"at":[100,10,0],"radius":10},"stages":[{"id":"s1","objectives":[{"deliver":{"cases":2,"to":"finish"}}]}]})";
    const auto j=must(base);enum Who{Lies,His,Mine,Others};
    const auto crate=[](unsigned n,double x,Who w=Lies){P p;p.at={x,10,0};p.number=n;p.carried=w==Mine;p.his=w==His||w==Mine;p.others=w==Others;return p;};
    // Counting: a union, in any order, a repeat changes nothing; one goal is not the other.
    {   Team t;uint16_t seq=0;const auto say=[&](uint64_t who,unsigned goal,unsigned block,unsigned mask){TeamEvent e;e.player=who;e.seq=++seq;e.kind=EventKind::Brought;e.arg=broughtArg(goal,block,mask);t.apply(e);};
        say(1,0,0,0b101);say(2,0,0,0b110);say(2,0,1,0b1);say(1,0,0,0b101);say(1,3,31,0x80);
        CHECK(t.brought(0)==4&&t.broughtBy(0,1)==2&&t.broughtBy(0,2)==3&&t.broughtBy(0,7)==0&&t.brought(0,1)==1&&t.brought(0,4)==0&&t.brought(0,9)==1&&t.broughtBy(0,1,9)==0&&t.broughtMask(0,0,1)==0b101&&t.broughtMask(0,1,1)==0);
        CHECK(t.brought(3)==1&&t.brought(3,BroughtMax)==1&&t.brought(1)==0&&t.brought(2)==0&&t.brought(4)==0&&broughtArg(BroughtGoals-1,BroughtMax/8-1,255)==0xffff);}
    struct Two {Runner a,b;Out oa,ob;uint64_t ms=1000;double x=0,y=0;std::vector<TeamEvent> told;
        Two(const Job& j,Mode m):a(j,1,m),b(j,2,m){}
        void feed(const std::vector<P>& ca,const std::vector<P>& cb){oa=Out();ob=Out();ms+=100;Sample s;s.ms=ms;s.cases=9;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,0};s.cargo=ca;a.feed(s,oa);s.at={y,10,0};s.cargo=cb;b.feed(s,ob);
            for(auto& e:oa.send){told.push_back(e);b.remote(e,ob);}for(auto& e:ob.send){told.push_back(e);a.remote(e,oa);}}
        void go(double tx,const std::vector<P>& ca,double ty,const std::vector<P>& cb){while(std::fabs(tx-x)>1e-9||std::fabs(ty-y)>1e-9){x+=std::clamp(tx-x,-.6,.6);y+=std::clamp(ty-y,-.6,.6);feed(ca,cb);}for(int i=0;i<3;++i)feed(ca,cb);}
        size_t said(EventKind k) const {size_t n=0;for(auto& e:told)n+=e.kind==k;return n;}
        bool both(State s) const {return a.state()==s&&b.state()==s;}
        bool done() const {return both(State::Finished)&&taken(a)&&taken(b);}};
    const std::vector<P> lie{crate(1,20),crate(2,30)};
    {   // One brings a crate and lays it down; another takes the same one up there and lays it down again: still one of two.
        Two w(j,Mode::Coop);w.go(0,lie,0,lie);w.go(20,lie,20,lie);CHECK(w.both(State::Running)&&w.a.target()&&w.a.target()->first=="Cargo"&&w.a.target()->second.x==20);
        // A has the first: B is sent to the second, and A as well.
        const std::vector<P> aHas{crate(1,20,Mine),crate(2,30)},bSees{crate(1,20,Others),crate(2,30)};w.go(20,aHas,20,bSees);CHECK(w.a.target()->second.x==30&&w.b.target()&&w.b.target()->first=="Cargo"&&w.b.target()->second.x==30);
        w.go(100,{crate(1,100,Mine),crate(2,30)},20,bSees);CHECK(w.both(State::Running)&&w.a.convoy().brought(0)==1&&w.b.convoy().brought(0)==1&&w.said(EventKind::Brought)==1&&w.said(EventKind::Delivered)==0);
        CHECK(w.a.target()&&w.a.target()->first=="Cargo"&&w.a.target()->second.x==30);          // his is there: the other one is still to be fetched
        w.go(100,{crate(1,100,His),crate(2,30)},100,{crate(1,100),crate(2,30)});w.go(100,{crate(1,100,Others),crate(2,30)},100,{crate(1,100,Mine),crate(2,30)});w.go(100,{crate(1,100),crate(2,30)},100,{crate(1,100,His),crate(2,30)});
        CHECK(w.both(State::Running)&&w.a.convoy().brought(0)==1&&w.said(EventKind::Brought)==1);
        // Carried away from there again it still counts, and nobody is sent after it.
        w.go(100,{crate(1,60,Others),crate(2,30)},60,{crate(1,60,Mine),crate(2,30)});CHECK(w.a.target()->second.x==30&&w.b.target()->second.x==30);
        // B takes the second one: whoever has nothing to fetch any more goes to the place where they all meet.
        const std::vector<P> last{crate(1,60),crate(2,40,Others)};w.go(80,last,40,{crate(1,60,His),crate(2,40,Mine)});CHECK(w.a.target()&&w.a.target()->first=="Finish"&&w.a.objectiveLine({80,10,0})=="Meet the others at the finish: 20 m");
        CHECK(w.b.target()->first=="Finish"&&w.b.objectiveLine({40,10,0})=="Bring the cargo to the finish: 60 m");
        w.go(80,last,100,{crate(1,60),crate(2,100,Mine)});CHECK(w.done()&&w.said(EventKind::Brought)==2);}
    {   // Who of them is beside him: those in the run whom his game sees now.
        Two w(j,Mode::Coop);w.go(0,lie,0,lie);w.go(20,lie,20,lie);w.a.sees(2,{30,10,4});w.a.sees(3,{31,10,4});w.a.sees(1,{20,10,0});const auto now=w.a.beside();CHECK(now.size()==1&&now.count(2)&&now.at(2).x==30&&now.at(2).z==4);
        for(int i=0;i<16;++i)w.feed(lie,lie);CHECK(w.a.beside().empty());}
    {   // Set down there by one who left at once: it counts for whoever of them comes there, also in the game of one who never had it.
        Two w(j,Mode::Coop);w.go(0,lie,0,lie);w.go(20,lie,20,lie);const std::vector<P> there{crate(1,97),crate(2,103)};w.go(20,there,100,there);CHECK(w.done()&&w.said(EventKind::Brought)==1&&w.a.convoy().brought(0)==2);}
    {   // A race: the other's crates in the zone are the other's; what he has is out of reach, so it is no aim.
        Two w(j,Mode::Race);w.go(0,lie,0,lie);w.go(20,lie,20,lie);w.go(20,{crate(1,20,Mine),crate(2,30,Others)},30,{crate(1,20,Others),crate(2,30,Mine)});CHECK(w.a.target()&&w.a.target()->first=="Finish"&&w.b.target()&&w.b.target()->first=="Finish");
        w.go(100,{crate(1,100,Mine),crate(2,30,Others)},30,{crate(1,100,Others),crate(2,30,Mine)});CHECK(w.a.convoy().broughtBy(0,1)==1);
        w.go(100,{crate(1,100,His),crate(2,30,Others)},100,{crate(1,100),crate(2,100,Mine)});CHECK(w.a.state()==State::Running&&w.b.state()==State::Running);        // one each: what the rival laid down is not theirs
        w.go(100,{crate(1,100,His),crate(2,100)},100,{crate(1,100),crate(2,100,His)});CHECK(w.a.state()==State::Running&&w.b.state()==State::Running);
        w.go(100,{crate(1,100,His),crate(2,100,Others)},100,{crate(1,100),crate(2,100,Mine)});CHECK(w.a.state()==State::Running&&w.b.state()==State::Running);
        w.go(100,{crate(1,100,His),crate(2,100,Mine)},100,{crate(1,100),crate(2,100,Others)});CHECK(w.a.state()==State::Finished&&taken(w.a)&&w.b.state()==State::Running);}       // he takes the rival's: that is a race
    {   // A truckload: a whole one is a few messages, and it is one of them for eight crates.
        std::string many=replaceOnce(base,"{\"id\":\"o1\",\"asset\":\"resins\",\"at\":[20,10,0]},{\"id\":\"o2\",\"asset\":\"metals\",\"at\":[30,10,0]}",[]{std::string s;for(int i=1;i<=40;++i)s+=(i>1?",":"")+std::string("{\"id\":\"o")+std::to_string(i)+"\",\"asset\":\"resins\",\"at\":[20,10,"+std::to_string(i)+"]}";return s;}());
        const auto k=must(replaceOnce(many,"\"cases\":2","\"cases\":40"));std::vector<P> l,m,o;for(unsigned i=1;i<=40;++i){l.push_back(crate(i,20));m.push_back(crate(i,100,Mine));o.push_back(crate(i,100,Others));}
        Two w(k,Mode::Coop);w.go(0,l,0,l);w.go(20,l,20,l);w.go(100,m,20,o);CHECK(w.done()&&w.said(EventKind::Brought)==5&&w.said(EventKind::Delivered)==0);
        // Brought one after another faster than they can be told: the last word of each eight is the one that waits.
        namespace bc=ds::broadcast;mod::jobrunner::Glue g(1);mod::jobaction::Facts f;f.inWorld=true;f.limit=Tier::Boss;std::string why;CHECK(g.load(canonical(k),"coop",f,&why));uint64_t ms=1000;double x=0;std::vector<P> now=l;
        const auto tick=[&]{ms+=100;Sample q;q.ms=ms;q.at={x,10,0};q.vitals=Vitals::Ok;q.flagsKnown=true;q.cargo=now;g.tick(q,f,ms);};for(int i=0;i<10;++i)tick();while(x<100){x+=.6;tick();}CHECK(g.runner()&&g.runner()->state()==State::Running);g.sent(g.signals().size());
        for(unsigned i=0;i<9;++i){now[i]=m[i];tick();}std::vector<unsigned> words;for(auto& e:g.signals())if(e.kind==bc::SignalKind::JobEvent&&bc::jobField(e.target)==uint32_t(EventKind::Brought))words.push_back(bc::jobArg(e.target));CHECK(words==(std::vector<unsigned>{broughtArg(0,0,255),broughtArg(0,1,1)}));
        std::vector<std::string> told;for(auto& t:g.takeLog())if(!t.rfind("JOB brought ",0))told.push_back(t);CHECK(told.size()==9&&told.back()=="JOB brought 9 of 40 to finish, 9 by him\n");}
    {   // Beyond the numbers a message can name: counted as before, each for whoever carries it, and not for everybody who stands there.
        Two w(j,Mode::Coop);const unsigned far=BroughtMax+1;const std::vector<P> l{crate(far,20),crate(far+1,30)};w.go(0,l,0,l);w.go(20,l,20,l);
        w.go(100,{crate(far,100,His),crate(far+1,30)},100,{crate(far,100),crate(far+1,30)});CHECK(w.both(State::Running)&&w.said(EventKind::Delivered)==1&&w.said(EventKind::Brought)==0&&w.a.convoy().delivered(0,0)==1);
        w.go(100,{crate(far,100,His),crate(far+1,100,Others)},100,{crate(far,100),crate(far+1,100,Mine)});CHECK(w.done());}
    {   // Each goal has its own count: what is at the one place has yet to come to the other.
        const auto k=must(replaceOnce(replaceOnce(base,"\"finish\":{",R"("checkpoints":[{"id":"c1","at":[60,10,0],"radius":5}],"finish":{)"),R"({"id":"s1","objectives":[{"deliver":{"cases":2,"to":"finish"}}]})",R"({"id":"s1","objectives":[{"deliver":{"cases":1,"to":"c1"}}]},{"id":"s2","objectives":[{"deliver":{"cases":1,"to":"finish"}}]})"));
        Two w(k,Mode::Coop);w.go(0,lie,0,lie);w.go(20,lie,20,lie);w.go(60,{crate(1,60,Mine),crate(2,30)},20,{crate(1,60,Others),crate(2,30)});CHECK(w.a.stage()==1&&w.b.stage()==1&&w.both(State::Running)&&w.a.target()&&w.a.target()->first=="Finish");
        w.go(60,{crate(1,60,His),crate(2,30)},20,{crate(1,60),crate(2,30)});CHECK(w.a.target()->first=="Cargo"&&w.a.target()->second.x==60&&w.b.target()->second.x==30);
        w.go(100,{crate(1,100,Mine),crate(2,30)},20,{crate(1,100,Others),crate(2,30)});CHECK(w.done()&&w.said(EventKind::Brought)==2&&w.b.convoy().brought(0)==1&&w.b.convoy().brought(1)==1);}
}
static void solo(){
    Job j=must(example());
    {   // One nobody named has its number, in the words of the building view, whatever that wrote for it; a name is a name.
        Job k=j;k.checkpoints[0].name="CP 7";k.checkpoints[1].name="";Walk w(k);w.at(0,0);w.to(20,0);CHECK(w.r.objectiveLine({20,10,0}).rfind("Reach Checkpoint 1: ",0)==0);
        w.to(100,0);CHECK(w.said("Checkpoint 1 reached.")&&w.r.objectiveLine({100,10,0}).rfind("Reach Checkpoint 2: ",0)==0);w.to(200,0);CHECK(w.said("Checkpoint 2 reached."));
        for(const char* n:{"CP rally","CP ","CP 2b","7"}){Checkpoint c;c.name=n;CHECK(callName(c,3)==n);}}
    {   Walk w(j);w.at(0,0);w.to(20,0);w.to(100,0);w.to(200,0);CHECK(w.r.stage()==1&&w.said("Ridge reached.")&&w.said("Pass reached."));
        w.to(300,0);CHECK(w.r.state()==State::Finished&&taken(w.r)&&w.said("finished in"));
        CHECK(w.posted(ActionKind::Rain)==1&&w.said("Something is coming."));      // a1 at 150: once
        CHECK(w.posted(ActionKind::Marker)==1);                                    // a2's polygon at 250 (its band 0..50 holds y 10)
        auto ids=w.r.firedIds();CHECK(ids.size()==2);}
    {   // Ordered: a job listing Pass first; reaching Ridge first does not count for Pass and the stage waits.
        Job k=must(replaceOnce(example(),"[\"c1\",\"c2\"]","[\"c2\",\"c1\"]"));Walk w(k);w.at(0,0);w.to(20,0);w.to(100,0);
        CHECK(!w.r.convoy().reached(0,1));        // Ridge: its zone was crossed, but not in its turn
        w.to(200,0);w.to(100,0);CHECK(w.r.stage()==1);}
    {   // The corridor: out 5 s is a fail, back within the grace is not.
        Walk w(j);w.at(0,0);w.to(20,0);w.to(50,0);w.to(50,8);for(int i=0;i<30;++i)w.at(50,8);w.to(50,0);
        CHECK(w.r.state()==State::Running&&w.said("Leaving the line's corridor")&&w.said("Back in the corridor."));
        w.to(50,30);for(int i=0;i<60;++i)w.at(50,30);CHECK(w.r.state()==State::Failed&&w.r.reason()=="left the corridor");}
    {   // No vehicles: riding fails; a penalty instead adds its seconds; a warning only says it.
        Walk w(j);w.at(0,0);w.to(20,0);w.at(21,0,10,100,true);CHECK(w.r.state()==State::Failed&&w.r.reason()=="rode a vehicle");
        Job k=must(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"no_vehicles\",\"on\":\"penalty\",\"penalty\":30}"));
        Walk p(k);p.at(0,0);p.to(20,0);p.at(21,0,10,100,true);p.at(22,0,10,100,true);p.at(23,0);p.at(24,0,10,100,true);
        CHECK(p.r.state()==State::Running&&p.r.penalty()==60000&&p.r.breaches().size()==2);
        p.to(100,0);p.to(200,0);p.to(300,0);CHECK(p.r.state()==State::Finished&&taken(p.r)&&p.r.result()==p.r.elapsed()+60000);
        // What a track does not show costs time as well: a server takes his word for it, and only where a rule costs time.
        {Job d=must(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"no_down\",\"on\":\"penalty\",\"penalty\":45}"));Walk f(d);f.at(0,0);f.to(20,0);
         Sample s;s.ms=f.ms+=100;s.at={21,10,0};s.vitals=Vitals::Down;s.flagsKnown=true;f.r.feed(s,f.out);f.to(100,0);f.to(200,0);f.to(300,0);CHECK(f.r.state()==State::Finished&&f.r.penalty()==45000&&taken(f.r));
         const Track t{digest32(d),f.r.result(),f.r.track()};Track quick=t;quick.claimedMs-=50000;CHECK(!verify(d,quick,f.r.mode()).empty());
         CHECK(unseenPenalty(d,145200,100000)==45000&&unseenPenalty(d,102900,100000)==0&&unseenPenalty(must(example()),145200,100000)==0);}
        Job q=must(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"no_vehicles\",\"on\":\"warn\"}"));
        Walk x(q);x.at(0,0);x.to(20,0);x.at(21,0,10,100,true);CHECK(x.r.state()==State::Running&&x.said("Against the rules"));}
    {   // The time limit; a teleport in a race (no_fast_travel is always on there).
        Job k=must(replaceOnce(example(),"\"seconds\":1200","\"seconds\":3"));Walk w(k);w.at(0,0);w.to(20,0);for(int i=0;i<40;++i)w.at(20,0);
        CHECK(w.r.state()==State::Failed&&w.r.reason()=="out of time");
        Walk t(j);t.at(0,0);t.to(20,0);t.at(90,0);CHECK(t.r.state()==State::Failed&&t.r.reason()=="teleported");}
    {   // Death and down, when a rule asks; cases_below and down as trigger conditions.
        Job k=must(replaceOnce(replaceOnce(example(),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"no_down\",\"on\":\"warn\"},{\"rule\":\"no_death\",\"on\":\"fail\"}"),
            "\"when\":{\"enter\":\"a2\"}","\"when\":{\"down\":true}"));
        Walk w(k);w.at(0,0);w.to(20,0);
        Sample s;s.ms=w.ms+=100;s.at={21,10,0};s.vitals=Vitals::Down;s.flagsKnown=true;w.r.feed(s,w.out);
        CHECK(w.r.state()==State::Running&&w.said("Against the rules: went down")&&w.posted(ActionKind::Marker)==1);
        s.ms=w.ms+=100;s.vitals=Vitals::Dead;w.r.feed(s,w.out);CHECK(w.r.state()==State::Failed&&w.r.reason()=="died");}
    {   // Countdown: leaving the zone starts nothing; a hold starts it at the moment for a porter at the start.
        Job k=must(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"));Walk w(k);w.at(0,0);w.to(20,0);CHECK(w.r.state()==State::Loaded);
        w.to(0,0);CHECK(w.r.state()==State::Ready&&w.r.hold(w.ms+500,42));w.at(0,0);CHECK(w.r.state()==State::Held);
        for(int i=0;i<6;++i)w.at(1,0);CHECK(w.r.state()==State::Running&&w.r.together()&&w.r.team()==42);}
}
static void triggerShapes(){
    // once: leaving and coming back does not fire again; every: again after its cooldown only.
    Job j=must(example());
    {Walk w(j);w.at(0,0);w.to(20,0);w.to(150,0);w.to(120,0);w.to(150,0);CHECK(w.posted(ActionKind::Rain)==1);}
    {Job k=must(replaceOnce(example(),"\"who\":\"first\",\"once\":true","\"who\":\"first\",\"once\":false,\"every\":10"));
     Walk w(k);w.at(0,0);w.to(20,0);w.to(150,0);w.to(120,0);w.to(150,0);CHECK(w.posted(ActionKind::Rain)==1);
     w.to(120,0);for(int i=0;i<100;++i)w.at(120,0);w.to(150,0);CHECK(w.posted(ActionKind::Rain)==2);}
    // Cargo that was lost: not while he never had so many, once he has fewer than before, and with `every` each time again.
    for(const bool again:{false,true}){
        Job k=must(replaceOnce(example(),"\"when\":{\"enter\":\"a2\"}",std::string("\"when\":{\"cases_below\":2}")+(again?",\"once\":false,\"every\":10":"")));
        Walk w(k);double x=0;auto with=[&](std::optional<unsigned> cases,int steps=5){for(int i=0;i<steps;++i){Sample q;q.ms=w.ms+=100;q.at={x,10,0};q.cases=cases;q.vitals=Vitals::Ok;q.flagsKnown=true;w.r.feed(q,w.out);}return w.posted(ActionKind::Marker);};
        with(0);for(;x<20;x+=.6)with(0,1);CHECK(w.r.state()==State::Running&&with(0)==0&&with(1)==0&&with(2)==0&&with(std::nullopt)==0);
        CHECK(with(1)==1&&with(2)==1);with(2,110);CHECK(with(0)==(again?2u:1u));
    }
    // A clock that repeats: 1 s after the start and every 10 s from then on; `once` it comes a single time.
    for(const bool again:{true,false}){
        Job k=must(std::string(R"({"format":1,"name":"Clock","modes":["race"],"start":{"at":[0,10,0],"radius":10,"countdown":false},"checkpoints":[{"id":"c1","at":[0,10,500],"radius":5}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}],"triggers":[{"id":"t1","when":{"after":1},)")+(again?"\"once\":false,\"every\":10,":"")+R"("do":[{"message":"Again."}]}]})");
        Walk w(k,Mode::Race);w.at(0,0);w.to(20,0);for(int i=0;i<355;++i)w.at(20,0);
        const auto n=std::count_if(w.out.notes.begin(),w.out.notes.end(),[](auto& x){return x.text=="Again.";});CHECK(w.r.state()==State::Running&&n==(again?4:1));}
    // A polygon: its closing edge (last corner back to the first) and a corner; its height band.
    auto fired=[&](const std::string& poly,const std::string& band,double x,double z,double y){
        std::string s=replaceOnce(example(),"\"polygon\":[[240,-10],[260,-10],[250,10]],\"y\":[0,50]","\"polygon\":"+poly+",\"y\":"+band);
        s=replaceOnce(s,"\"must_follow\":true","\"must_follow\":false");Job k=must(s);
        // Placed by hand (a jump is fine: a convoy run of a job without no_fast_travel and with the line a guide only).
        Runner r(k,1,Mode::Coop);Out o;uint64_t ms=1000;auto feed=[&](double fx,double fz,double fy){Sample q;q.ms=ms+=100;q.at={fx,fy,fz};q.flagsKnown=true;q.vitals=Vitals::Ok;r.feed(q,o);};
        feed(0,0,10);feed(15,0,10);for(int i=0;i<3;++i)feed(x,z,y);
        for(auto& a:o.actions)if(a.action.kind==ActionKind::Marker)return true;return false;};
    const std::string square="[[200,-20],[240,-20],[240,20],[200,20]]";
    CHECK(fired(square,"null",220,0,10));            // inside
    CHECK(fired(square,"null",201,19,10));           // by the corner (the first one), inside
    CHECK(fired(square,"null",201,0,10));            // just inside the closing edge (x = 200)
    CHECK(!fired(square,"null",199,0,10));           // just outside it
    CHECK(!fired(square,"null",220,21,10));
    CHECK(!fired(square,"[0,5]",220,0,10));          // above the band
    CHECK(fired(square,"[0,50]",220,0,10));
    // stage: a trigger on a stage's start; after N seconds since the start.
    {Job k=must(replaceOnce(example(),"\"when\":{\"enter\":\"a2\"}","\"when\":{\"stage\":\"s2\",\"at\":\"start\"}"));Walk w(k);w.at(0,0);w.to(20,0);w.to(100,0);
     CHECK(w.posted(ActionKind::Marker)==0);w.to(200,0);w.at(200,0);w.at(200,0);CHECK(w.posted(ActionKind::Marker)==1);}
    {Job k=must(replaceOnce(example(),"\"when\":{\"enter\":\"a2\"}","\"when\":{\"after\":2}"));Walk w(k);w.at(0,0);w.to(17,0);
     CHECK(w.posted(ActionKind::Marker)==0);for(int i=0;i<10;++i)w.at(20,0);CHECK(w.posted(ActionKind::Marker)==1);}
}
static void arena(){
    // The temporary fallback's steps on made-up flags: the room asked, the code once the room is up, the fight, the boss
    // beaten, back in the world somewhere else (no teleport counted), the defeat objective done, the job finished.
    std::string s=replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"arena\":{\"replay\":289}}");
    s=replaceOnce(s,"{\"follow\":true}","{\"defeat\":\"t1\"}");
    Job j=must(s);CHECK(usesFallback(j)&&tier(j)==Tier::Boss);
    Walk w(j,Mode::Race);w.at(0,0);w.to(20,0);w.to(100,0);w.to(150,0);
    CHECK(w.r.state()==State::Suspended&&w.posted(ActionKind::Arena)==1&&w.out.actions.back().step==0&&w.r.startedMs()>0);   // still under way for whoever wants to join
    auto flags=[&](uint64_t f,double x,double z,bool world){Sample q;q.ms=w.ms+=100;q.at={x,10,z};q.flagsKnown=true;q.flags=f;q.inWorld=world;q.vitals=Vitals::Ok;q.cases=3;w.r.feed(q,w.out);};
    for(int i=0;i<5;++i)flags(0,150,0,true);CHECK(w.posted(ActionKind::Arena)==1);
    flags(FlagPrivateRoom,5000,5000,false);CHECK(w.posted(ActionKind::Arena)==2&&w.out.actions.back().step==1&&w.out.actions.back().action.replay==289);
    flags(FlagPrivateRoom|FlagBossBattle,6000,6000,true);CHECK(w.r.arenaStep()==3);
    for(int i=0;i<20;++i)flags(FlagBossBattle,6000+i,6000,true);
    flags(FlagAfterBeat,6000,6000,true);CHECK(w.said("Boss beaten."));flags(0,6000,6000,true);CHECK(w.r.state()==State::Suspended);
    flags(FlagPrivateRoom,5000,5000,false);flags(0,170,0,false);
    flags(0,170,0,true);CHECK(w.r.state()==State::Running&&w.r.breaches().empty());
    w.px=170;w.to(200,0);w.at(200,0);CHECK(w.r.state()==State::Finished);
    // The boss won: the run fails. The room never opened: the run goes on.
    Walk l(j,Mode::Race);l.at(0,0);l.to(20,0);l.to(100,0);l.to(150,0);
    {Sample q;q.ms=l.ms+=100;q.at={5000,10,5000};q.flagsKnown=true;q.flags=FlagPrivateRoom;q.inWorld=false;l.r.feed(q,l.out);q.ms=l.ms+=100;q.flags=FlagGameOver;l.r.feed(q,l.out);}
    CHECK(l.r.state()==State::Failed&&l.r.reason()=="the boss won");
    Walk n(j,Mode::Race);n.at(0,0);n.to(20,0);n.to(100,0);n.to(150,0);for(int i=0;i<310;++i)n.at(150,0);CHECK(n.r.state()==State::Running&&n.said("never opened"));
    // Back far from where the trap fired: the run fails (the server's replay holds a track to the same bound).
    {Walk f(j,Mode::Race);f.at(0,0);f.to(20,0);f.to(100,0);f.to(150,0);CHECK(f.r.state()==State::Suspended);
     auto step=[&](uint64_t fl,double x,bool world){Sample q;q.ms=f.ms+=100;q.at={x,10,0};q.flagsKnown=true;q.flags=fl;q.inWorld=world;q.vitals=Vitals::Ok;q.cases=3;f.r.feed(q,f.out);};
     step(FlagPrivateRoom,5000,false);step(FlagPrivateRoom|FlagBossBattle,6000,true);step(FlagAfterBeat,6000,true);step(FlagPrivateRoom,5000,false);step(0,600,true);
     CHECK(f.r.state()==State::Failed&&f.r.reason().find("far from where")!=std::string::npos);}
    // The server's replay of the arena's track: the trip's points are taken where the trap fired and back near it; a
    // track whose trip comes back far, or lasts past ArenaMaxMs, is refused.
    {Track t{digest32(j),w.r.result(),w.r.track()};CHECK(verify(j,t,Mode::Race).empty());
     size_t back=0;for(size_t i=1;i<t.points.size();++i)if(t.points[i-1].suspended&&!t.points[i].suspended){back=i;break;}
     CHECK(back>0);
     auto far=t;if(back)far.points[back].at.x+=400;CHECK(verify(j,far,Mode::Race).find("far from where")!=std::string::npos);
     auto slow=t;if(back)for(size_t i=back;i<slow.points.size();++i)slow.points[i].ms+=ArenaMaxMs;slow.claimedMs+=ArenaMaxMs;
     CHECK(verify(j,slow,Mode::Race).find("took too long")!=std::string::npos);}
    // A track suspended where no arena trap fires (a job without one): the teleport it hid is not taken.
    {Job k=must(example());std::vector<TrackPoint> pts;pts.push_back({0,{0,10,0}});uint64_t ms=1000;
     for(double x=12;x<=120;x+=6){pts.push_back({ms,{x,10,0}});ms+=1000;}
     pts.push_back({ms,{120,10,0},false,true});ms+=100;pts.push_back({ms,{120,10,0},false,true});ms+=100;
     for(double x=170;x<=300;x+=6){pts.push_back({ms,{x,10,0}});ms+=1000;}
     pts.push_back({ms,{300,10,0}});
     Track t{digest32(k),ms-1000,pts};CHECK(verify(k,t,Mode::Race).find("no arena trap")!=std::string::npos);}
    // The glue could not post the first line (the fallback off): the run goes on at once.
    Walk g(j,Mode::Race);g.at(0,0);g.to(20,0);g.to(100,0);g.to(150,0);CHECK(g.r.state()==State::Suspended);g.r.arenaRefused(g.out.actions.back().trigger,g.out);CHECK(g.r.state()==State::Running);
}
static void team(){
    // Events from three members, shuffled, repeated and partly lost and sent again: the same state every time.
    std::vector<TeamEvent> ev;
    auto e=[&](uint64_t p,uint16_t q,EventKind k,uint16_t a){ev.push_back({p,q,k,a});};
    e(1,1,EventKind::Started,0);e(2,1,EventKind::Started,0);e(3,1,EventKind::Started,0);
    e(1,2,EventKind::Checkpoint,0);e(2,2,EventKind::Checkpoint,1);e(3,2,EventKind::Delivered,deliveredArg(0,1,2));e(1,3,EventKind::Delivered,deliveredArg(0,1,3));
    e(3,3,EventKind::Delivered,deliveredArg(0,1,1));e(2,3,EventKind::Trigger,4);e(1,4,EventKind::Trigger,4);e(3,4,EventKind::StageDone,0);e(2,4,EventKind::Failed,0xffff);
    Team ref;for(auto& x:ev)ref.apply(x);
    CHECK(ref.active().size()==2&&ref.reachedAny(0)&&!ref.reachedAll(0)&&ref.delivered(0,1)==5&&ref.stagesDone()==1);
    CHECK(ref.fired(4)&&ref.fired(4)->second==2&&ref.fired(4)->first==3);   // lowest sequence, then the lowest player: Bob's (seq 3) before Ann's (seq 4)
    std::mt19937 rng(11);
    for(int i=0;i<200;++i){auto v=ev;for(int k=0;k<10;++k)v.push_back(ev[rng()%ev.size()]);std::shuffle(v.begin(),v.end(),rng);
        Team t;for(auto& x:v)t.apply(x);
        CHECK(t.delivered(0,1)==5&&t.active()==ref.active()&&t.stagesDone()==1&&t.fired(4)==ref.fired(4)&&t.reachedAll(0)==ref.reachedAll(0)&&t.applied()==ev.size());}
}
// Two members of a convoy, their events passed by hand in both directions (as the relay would).
struct Pair {
    Walk a,b;
    Pair(const Job& j):a(j,Mode::Coop,1),b(j,Mode::Coop,2){}
    void pass(){for(int k=0;k<3;++k){auto x=std::move(a.out.send);a.out.send.clear();auto y=std::move(b.out.send);b.out.send.clear();
        for(auto& e:x)b.r.remote(e,b.out);for(auto& e:y)a.r.remote(e,a.out);}}
    void both(double ax,double az,double bx,double bz){a.at(ax,az);b.at(bx,bz);pass();}
};
static void convoy(){
    // by "any": Bob reaches Ridge, Ann reaches the Pass: the stage is done for both; one finish, together.
    Job j=must(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"));
    {Pair p(j);p.both(0,0,1,0);p.a.r.hold(p.a.ms+300,99);p.b.r.hold(p.b.ms+300,99);for(int i=0;i<5;++i)p.both(0,0,1,0);
     CHECK(p.a.r.state()==State::Running&&p.b.r.state()==State::Running&&p.a.r.convoy().members().size()==2);
     for(int i=1;i<=100;++i)p.both(i,0,i,0);              // both to 100: Ridge
     for(int i=101;i<=200;++i)p.both(i,0,100,0);          // Ann on to the Pass; Bob waits at Ridge
     CHECK(p.a.r.stage()==1&&p.b.r.stage()==1);
     CHECK(p.b.posted(ActionKind::Rain)==1&&p.a.posted(ActionKind::Rain)==1);   // fired by Ann (where: team): Bob's game runs it too, once
     for(int i=201;i<=300;++i)p.both(i,0,100,0);
     CHECK(p.a.r.state()==State::Finished&&p.b.r.state()==State::Finished&&taken(p.a.r)&&taken(p.b.r));}
    // by "all": both must reach Ridge; a member failing out (each) is no longer waited for.
    Job k=must(replaceOnce(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"),"\"order\":true","\"order\":true,\"by\":\"all\""));
    {Pair p(k);p.both(0,0,1,0);p.a.r.hold(p.a.ms+300,99);p.b.r.hold(p.b.ms+300,99);for(int i=0;i<5;++i)p.both(0,0,1,0);
     for(int i=1;i<=200;++i)p.both(i,0,i<20?i:20,0);CHECK(p.a.r.stage()==0);
     p.b.at(21,0,10,100,true);p.pass();CHECK(p.b.r.state()==State::Failed);   // Bob rides: no_vehicles fails him alone
     for(int i=0;i<3;++i)p.both(100,0,21,0);for(int i=0;i<3;++i)p.both(200,0,21,0);
     CHECK(p.a.r.stage()==1&&p.a.r.state()==State::Running);}
    // A team rule fails everyone.
    Job t=must(replaceOnce(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"),"{\"rule\":\"no_vehicles\",\"on\":\"fail\"}","{\"rule\":\"no_vehicles\",\"on\":\"fail\",\"who\":\"team\"}"));
    {Pair p(t);p.both(0,0,1,0);p.a.r.hold(p.a.ms+300,99);p.b.r.hold(p.b.ms+300,99);for(int i=0;i<5;++i)p.both(0,0,1,0);
     p.b.at(2,0,10,100,true);p.pass();p.both(3,0,3,0);CHECK(p.a.r.state()==State::Failed&&p.b.r.state()==State::Failed);}
    // A race: the other runner's events change nothing of this one's objectives.
    {Walk a(j,Mode::Race,1),b(j,Mode::Race,2);a.at(0,0);b.at(0,0);a.r.hold(a.ms+300,5);b.r.hold(b.ms+300,5);for(int i=0;i<5;++i){a.at(0,0);b.at(0,0);}
     for(int i=1;i<=100;++i){b.at(i,0);}for(auto& e:b.out.send)a.r.remote(e,a.out);
     CHECK(!a.r.convoy().reachedAny(0)&&a.r.field().reachedAny(0));}
}
static void replay(){
    Job j=must(example());
    Walk w(j,Mode::Race);w.at(0,0);w.to(20,0);w.to(100,0);w.to(200,0);w.to(300,0);CHECK(w.r.state()==State::Finished);
    Track t{digest32(j),w.r.result(),w.r.track()};
    auto text=mod::jobs::encodeTrack(t,j.start.at);std::string why;auto back=mod::jobs::decodeTrack(text,j.start.at,&why);
    CHECK(back&&back->points.size()==t.points.size()&&back->claimedMs==t.claimedMs);
    CHECK(back&&verify(j,*back,Mode::Race).empty());
    {auto u=*back;u.claimedMs-=10000;CHECK(verify(j,u,Mode::Race).find("claimed time")!=std::string::npos);}       // an edited time
    {auto u=*back;u.points.erase(u.points.begin()+3,u.points.begin()+6);for(size_t i=3;i<u.points.size();++i)u.points[i].ms-=0;  // a jump: points dropped
     u.points[3].ms=u.points[2].ms+400;CHECK(!verify(j,u,Mode::Race).empty());}
    {auto u=*back;u.points[4].vehicle=true;CHECK(verify(j,u,Mode::Race).find("vehicle")!=std::string::npos);}
    {Job k=must(replaceOnce(example(),"\"radius\":8,\"name\":\"Ridge\"","\"radius\":2,\"name\":\"Ridge\""));Walk v(k,Mode::Race);v.at(0,0);v.to(20,0);v.to(100,4);v.to(200,0);v.to(300,0);
     Track u{digest32(k),v.ms,v.r.track()};CHECK(verify(k,u,Mode::Race).find("does not finish")!=std::string::npos);}   // Ridge skipped
    CHECK(!mod::jobs::decodeTrack("DJT1-0000",j.start.at,&why));
    {auto u=*back;u.digest32^=1;CHECK(verify(j,u,Mode::Race).find("another job")!=std::string::npos);}
    // A convoy member's track: only his part (to Ridge and back), the rules over it and its span; not a vehicle, not longer.
    {Walk v(j,Mode::Coop);v.at(0,0);v.to(20,0);v.to(100,0);v.to(60,0);for(int i=0;i<20;++i)v.at(60,0);
     Track u{digest32(j),v.ms-1000-2000,v.r.track()};u.points.push_back({v.ms,{60,10,0},false,false});
     CHECK(verify(j,u,Mode::Coop).empty());
     auto w=u;w.claimedMs+=10000;CHECK(verify(j,w,Mode::Coop).find("longer than the track")!=std::string::npos);
     w=u;w.points[5].vehicle=true;CHECK(verify(j,w,Mode::Coop).find("vehicle")!=std::string::npos);
     w=u;w.claimedMs=0;CHECK(verify(j,w,Mode::Coop).find("shorter than the track")!=std::string::npos);}   // two points and ms 0: refused
}
static void actions(){
    using namespace mod::jobaction;
    Action a;a.kind=ActionKind::Rain;a.seconds=120;CHECK(line(a)&&line(a)->file=="puppet.cargo"&&line(a)->text=="rain 120");
    a.seconds=5;CHECK(!line(a));
    a.kind=ActionKind::Arena;a.replay=289;CHECK(line(a,0)->text=="privateroom 1"&&line(a,1)->text=="replaycode 289");a.replay=300;CHECK(!line(a));
    a.kind=ActionKind::Alarm;CHECK(line(a)->text=="mule 9");a.kind=ActionKind::MulesTo;a.east=20;CHECK(line(a)->text=="mulegoto 2000");
    a.kind=ActionKind::Catcher;CHECK(line(a)->text=="catcher 0");
    a.kind=ActionKind::BossTrap;a.boss="titan";a.at={1.5,2,-3};CHECK(!line(a));a.boss="quad";CHECK(line(a)->text=="catcherat 1.5 -3 2 1");
    // A job's words never become a command line.
    for(auto k:{ActionKind::Message,ActionKind::Succeed,ActionKind::Fail,ActionKind::Stage,ActionKind::Marker}){Action m;m.kind=k;m.text="voidout 1";m.stage="s1";CHECK(!line(m));}
    Facts f;f.limit=Tier::Enemies;f.cargoCommands=true;f.inWorld=true;
    Gate g;Dispatch d;d.action.kind=ActionKind::Rain;d.action.seconds=60;
    CHECK(g.check(d,f,1000).empty()&&!g.check(d,f,2000).empty()&&g.check(d,f,6001).empty());   // one of a kind every 5 s
    d.action.kind=ActionKind::Catcher;CHECK(g.check(d,f,9000).find("tier")!=std::string::npos);
    f.limit=Tier::Boss;CHECK(g.check(d,f,9000).find("save")!=std::string::npos);f.saves=true;CHECK(g.check(d,f,9000).empty());
    d.action.kind=ActionKind::BossTrap;d.action.boss="higgs";CHECK(g.check(d,f,9000).find("open-world spawner")!=std::string::npos);
    d.action.kind=ActionKind::Arena;d.action.replay=287;CHECK(g.check(d,f,9000).find("fallback")!=std::string::npos);
    f.fallback=true;d.trigger=3;CHECK(g.check(d,f,20000).empty());d.step=1;f.inWorld=false;CHECK(g.check(d,f,20001).empty());   // the code: in the room
    d.step=0;f.inWorld=true;CHECK(g.check(d,f,40000).find("already ran")!=std::string::npos);
    f.cargoCommands=false;d.action.kind=ActionKind::Alarm;CHECK(g.check(d,f,50000).find("puppet_probe")!=std::string::npos);
    f.cargoCommands=true;f.down=true;CHECK(g.check(d,f,60000).find("down")!=std::string::npos);
    Job j=must(example());f.limit=Tier::Message;CHECK(!Gate::allowed(j,f).empty());f.limit=Tier::Weather;CHECK(Gate::allowed(j,f).empty());
}

// Traps by the open-world spawner (spawners.h): a catcher boss trap is `catcherat X Y Z TYPE` in the game's axes, a MULE
// trap `mulereinforce N X Y Z`; whale, titan, Higgs and Cliff have no spawner. Their cleanup when the stage they fired in
// ends, or the run (finished, failed, abandoned): `catcherat_end 101`, `mulerelease 0`. A refusal from the handler is the
// trap's message and the run goes on; the catcher's fight read from the game decides a `defeat`.
static std::string trapJob(const std::string& boss="octopus",const std::string& defeat=""){
    std::string s=replaceOnce(example(),"{\"message\":\"Something is coming.\"}",
        "{\"boss_trap\":{\"boss\":\""+boss+"\",\"at\":[728,159.8,252.5]}},{\"mule_trap\":{\"count\":3,\"at\":[1330,200,216]}}");
    if(!defeat.empty())s=replaceOnce(s,"{\"follow\":true}","{\"defeat\":\"t1\"}");
    return s;
}
static void traps(){
    using namespace mod::jobaction;
    Job j=must(trapJob());CHECK(tier(j)==Tier::Boss);
    CHECK(canonical(must(canonical(j)))==canonical(j)&&canonical(j).find("\"mule_trap\":{\"count\":3,\"at\":[1330,200,216]}")!=std::string::npos);
    CHECK(!refusal(replaceOnce(trapJob(),"\"count\":3","\"count\":9")).empty());
    Action a;a.kind=ActionKind::BossTrap;a.at={728,159.75,252.5};
    for(auto [boss,type]:{std::pair<const char*,const char*>{"octopus","0"},{"quad","1"},{"catcher","8"}}){a.boss=boss;CHECK(line(a)&&line(a)->text==std::string("catcherat 728 252.5 159.75 ")+type);}
    a.kind=ActionKind::MuleTrap;a.count=3;a.at={1330,200,216};CHECK(line(a)&&line(a)->text=="mulereinforce 3 1330 216 200");
    CHECK(cleanup(ActionKind::BossTrap)->text=="catcherat_end 101"&&cleanup(ActionKind::MuleTrap)->text=="mulerelease 0"&&!cleanup(ActionKind::Rain));
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;
    for(const char* boss:{"higgs","cliff"}){Gate g;Dispatch d;d.action.kind=ActionKind::BossTrap;d.action.boss=boss;
        CHECK(!line(d.action)&&g.check(d,f,1000).find("needs the open-world spawner")!=std::string::npos);}
    for(const char* boss:{"whale","titan"}){Gate g;Dispatch d;d.action.kind=ActionKind::BossTrap;d.action.boss=boss;   // the arena driver's, not a line
        CHECK(!line(d.action)&&g.check(d,f,1000).find("job_arena_bosses")!=std::string::npos);Facts e=f;e.arenaBosses=true;CHECK(g.check(d,e,1000).empty());}
    {Gate g;Dispatch d;d.action=a;Facts e=f;e.limit=Tier::Weather;CHECK(g.check(d,e,1000).find("tier")!=std::string::npos);CHECK(g.check(d,f,1000).empty());}
    // The runner's watch of the catcher: fighting, then gone with no game over: beaten, the defeat done.
    {Job k=must(trapJob("octopus","t1"));Walk w(k);w.at(0,0);w.to(20,0);w.to(100,0);w.to(150,0);
     CHECK(w.posted(ActionKind::BossTrap)==1&&w.posted(ActionKind::MuleTrap)==1&&w.r.trapWatched());
     auto fight=[&](std::optional<bool> on){Sample q;q.ms=w.ms+=100;q.at={150,10,0};q.flagsKnown=true;q.vitals=Vitals::Ok;q.cases=3;q.fight=on;w.r.feed(q,w.out);};
     fight(false);fight(true);for(int i=0;i<10;++i)fight(true);CHECK(w.r.trapWatched());fight(false);CHECK(!w.r.trapWatched()&&w.said("Catcher beaten."));
     w.px=150;w.to(200,0);w.at(200,0);CHECK(w.r.state()==State::Finished);}
    {Job k=must(trapJob("octopus","t1"));Walk w(k);w.at(0,0);w.to(20,0);w.to(100,0);w.to(150,0);for(int i=0;i<310;++i)w.at(150,0);
     CHECK(!w.r.trapWatched()&&w.said("never came")&&w.r.state()==State::Running);}
    // The glue: the lines posted, a refusal said and the run on, the cleanup when the stage ends; on a fail; on abandon.
    auto sample=[](uint64_t ms,double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    auto texts=[](std::vector<mod::jobrunner::Post> v){std::vector<std::string> o;for(auto& p:v)o.push_back(p.text);return o;};
    auto has=[](const std::vector<std::string>& v,const std::string& x){for(auto& s:v)if(s.rfind(x,0)==0)return true;return false;};
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(trapJob(),"race",f,&why));uint64_t ms=1000;std::vector<std::string> posts,lines;
     auto go=[&](double from,double to){for(double x=from;x<=to;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);for(auto& l:g.takeLines())lines.push_back(l);}};
     g.tick(sample(ms,0),f,ms);go(0,150);
     CHECK(has(posts,"catcherat 728 252.5 159.75 0")&&has(posts,"mulereinforce 3 1330 216 200")&&g.trapsOpen()==2);
     g.spawnResult("mulereinforce","");g.spawnResult("catcherat","no loaded BT territory holds the point");
     go(150.6,151);bool said=false;for(auto& l:lines)said|=l.find("They did not come: ")!=std::string::npos&&l.find("no loaded BT territory")!=std::string::npos;
     CHECK(said&&g.runner()->state()==State::Running&&g.trapsOpen()==1&&!g.runner()->trapWatched());
     go(151,200);CHECK(g.runner()->stage()==1&&has(posts,"mulerelease 0")&&!has(posts,"catcherat_end")&&g.trapsOpen()==0);}
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(trapJob(),"race",f,&why));uint64_t ms=1000;std::vector<std::string> posts;
     for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);}
     g.spawnResult("catcherat","");g.spawnResult("mulereinforce","");
     Sample r=sample(ms+=100,151);r.vehicle=true;g.tick(r,f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);   // no vehicles: failed
     CHECK(g.runner()->state()==State::Failed&&has(posts,"catcherat_end 101")&&has(posts,"mulerelease 0")&&g.trapsOpen()==0);}
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(trapJob(),"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),f,ms);
     g.takePosts();g.abandon("stopped",ms);auto p=texts(g.takePosts());CHECK(has(p,"catcherat_end 101")&&has(p,"mulerelease 0"));}
    {mod::jobrunner::Glue g(1);std::string why;Facts e=f;e.limit=Tier::Weather;CHECK(!g.load(trapJob(),"race",e,&why)&&why.find("tier")!=std::string::npos);}
    // A convoy takes events only from its members: Bob's JobJoin at the countdown named it, Cy (the same convoy id in his
    // events, no JobJoin) is not one, nor is Di whose JobJoin named another convoy.
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(example(),"coop",f,&why));uint64_t ms=1000;const uint32_t d=digest32(must(example()));
     g.tick(sample(ms,0),f,ms);
     mod::jobrunner::SignalIn go;go.source=2;go.kind=ds::broadcast::SignalKind::RaceGo;go.serial=d;g.signal(go,ms);
     const uint32_t team=g.runner()->team();CHECK(team!=0&&g.runner()->state()==State::Held);
     auto in=[&](uint64_t who,ds::broadcast::SignalKind k,uint64_t target){mod::jobrunner::SignalIn n;n.source=who;n.kind=k;n.serial=d;n.target=target;g.signal(n,ms);};
     in(2,ds::broadcast::SignalKind::JobJoin,ds::broadcast::jobTarget(team,1,3,0));in(4,ds::broadcast::SignalKind::JobJoin,ds::broadcast::jobTarget(team^1,1,3,0));
     for(int i=0;i<60;++i)g.tick(sample(ms+=100,0),f,ms);CHECK(g.runner()->state()==State::Running);
     in(2,ds::broadcast::SignalKind::JobEvent,ds::broadcast::jobTarget(team,uint8_t(EventKind::Started),0,1));
     in(3,ds::broadcast::SignalKind::JobEvent,ds::broadcast::jobTarget(team,uint8_t(EventKind::Started),0,1));
     in(4,ds::broadcast::SignalKind::JobEvent,ds::broadcast::jobTarget(team,uint8_t(EventKind::Started),0,1));
     g.tick(sample(ms+=100,0),f,ms);
     const auto& m=g.runner()->convoy().members();CHECK(m.size()==2&&m.count(1)&&m.count(2)&&!m.count(3)&&!m.count(4));}
    // A MULE trap's lines carry its key: its cleanup releases its own MULEs only.
    {a.kind=ActionKind::MuleTrap;CHECK(line(a,0,7)->text=="mulereinforce 3 1330 216 200 7"&&cleanup(ActionKind::MuleTrap,7)->text=="mulerelease 0 7");
     mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(trapJob(),"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6){ms+=100;g.tick(sample(ms,x),f,ms);}
     auto p=texts(g.takePosts());std::string key;for(auto& t:p)if(t.rfind("mulereinforce 3 1330 216 200 ",0)==0)key=t.substr(29);
     CHECK(!key.empty()&&key!="0");g.abandon("stopped",ms);p=texts(g.takePosts());CHECK(has(p,"mulerelease 0 "+key));}
    // A trap fired by the checkpoint that ends its stage: it fired in that stage, so that stage's end (this very sample)
    // cleans it up, not the next stage's.
    {std::string doc=replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"mule_trap\":{\"count\":3,\"at\":[1330,200,216]}}");
     doc=replaceOnce(doc,"\"when\":{\"enter\":\"a1\"}","\"when\":{\"checkpoint\":\"c2\"}");
     mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(doc,"race",f,&why));uint64_t ms=1000;bool same=false,fired=false;
     for(double x=0;x<=230&&!fired;x+=0.6){ms+=mod::jobs::TriggerEveryMs;g.tick(sample(ms,x),f,ms);auto p=texts(g.takePosts());
         if(has(p,"mulereinforce 3")){fired=true;same=has(p,"mulerelease 0")&&g.runner()->stage()==1&&g.trapsOpen()==0;}}
     CHECK(fired&&same);}
}

// The spawn action (format 2, spawnkinds.h): any registry kind at a place, through the registry's `spawn ... tag K` line;
// its cleanup `despawn tag K` when the stage it fired in or the run ends; a boss kind is the boss tier, never copied
// into a convoy member's game; a refused kind is accepted in a document and refused when it would run.
static std::string spawnJob(const std::string& spawn="{\"kind\":\"soldier\",\"count\":4,\"at\":[1330,200,216]}"){
    return replaceOnce(replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"spawn\":"+spawn+"}"),"\"format\":1","\"format\":2");
}
// The objects of a job (format 4): placed by id, by one or several triggers; what the player calls them is not a rule.
static void objects(){
    auto doc=[](const std::string& objects,const std::string& does){
        return replaceOnce(replaceOnce(replaceOnce(example(),"{\"message\":\"Something is coming.\"}",does),"\"format\":1","\"format\":4"),"\"stages\":[","\"objects\":["+objects+"],\"stages\":[");};
    const std::string a="{\"id\":\"camp\",\"asset\":\"soldier\",\"count\":4,\"at\":[1330,200,216],\"options\":{\"weather\":\"off\"},\"name\":\"North gate\",\"group\":\"g1\"}",b="{\"id\":\"o7\",\"asset\":\"mule\",\"count\":2,\"at\":[1390,200,216]}";
    Job j=must(doc(a+","+b,"{\"place\":[\"camp\",\"o7\"]}"));
    CHECK(j.objects.size()==2&&j.triggers[0].actions.size()==3&&j.triggers[0].actions[0].object=="camp"&&j.triggers[0].actions[0].spawn=="soldier"&&j.triggers[0].actions[0].options.get("weather")=="off"&&j.triggers[0].actions[1].count==2);
    CHECK(canonical(must(canonical(j)))==canonical(j)&&canonical(j).find("{\"place\":[\"camp\",\"o7\"],\"where\":\"self\"}")!=std::string::npos&&canonical(j).find("\"name\":\"North gate\",\"group\":\"g1\"")!=std::string::npos);
    {Job k=j;k.objects[0].name="South gate";k.objects[0].group.clear();CHECK(digestHex(k)==digestHex(j)&&canonical(k)!=canonical(j));k.objects[0].spawn.at.x+=1;expand(k);CHECK(digestHex(k)!=digestHex(j));}
    // Changed as an object (the editor's list) or as an action (the menus): both ways the two stay one thing.
    {Job k=j;k.objects[1].spawn.count=5;expand(k);CHECK(k.triggers[0].actions[1].count==5&&canonical(k).find("\"asset\":\"mule\",\"count\":5")!=std::string::npos);}
    {Job k=j;k.triggers[0].actions[1].count=6;adopt(k);CHECK(k.objects[1].spawn.count==6&&k.objects.size()==2);
     Action fresh=k.triggers[0].actions[1];fresh.object.clear();k.triggers[0].actions.push_back(fresh);adopt(k);CHECK(k.objects.size()==3&&k.objects[2].id=="o1"&&k.triggers[0].actions.back().object=="o1");}
    // Near: it comes when a runner is within so many metres of it, not before, and once.
    {const std::string near=replaceOnce(doc(b,"{\"place\":[\"o7\"]}"),"{\"enter\":\"a1\"}","{\"near\":100}");Job k=must(near);CHECK(k.triggers[0].when.metres==100&&canonical(must(canonical(k)))==canonical(k)&&canonical(k).find("\"when\":{\"near\":100}")!=std::string::npos);
     k.objects[0].spawn.at={150,10,0};expand(k);Runner r(k,1,Mode::Race);uint64_t ms=1000;double first=-1;size_t came=0;
     for(double x=0;x<=120;x+=0.6){Sample s;s.ms=ms+=100;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;Out o;r.feed(s,o);for(auto& d:o.actions)if(d.action.kind==ActionKind::Spawn){++came;if(first<0)first=x;}}
     CHECK(came==1&&first>=49&&first<=52);
     CHECK(refusal(replaceOnce(near,"\"near\":100","\"near\":5")).find("20 to 400")!=std::string::npos&&refusal(replaceOnce(near,"{\"place\":[\"o7\"]}","{\"message\":\"x\"}")).find("near needs")!=std::string::npos);}
    // One object placed by two triggers is one object; one that nothing places yet stays in the job, and asks for nothing.
    {Job k=must(replaceOnce(doc(a,"{\"place\":[\"camp\"]}"),"{\"marker\":{\"at\":[300,10,0],\"seconds\":30}}","{\"place\":[\"camp\"],\"where\":\"team\"}"));CHECK(k.objects.size()==1&&k.triggers[1].actions[0].object=="camp"&&canonical(must(canonical(k)))==canonical(k));
     k.triggers[1].actions[0].count=3;adopt(k);CHECK(k.objects[0].spawn.count==3&&k.triggers[0].actions[0].count==3);}
    {Job k=must(doc("{\"id\":\"boss\",\"asset\":\"titan\",\"count\":1,\"at\":[1,2,3],\"behaviour\":\"hold\"}","{\"message\":\"x\"}"));CHECK(k.objects.size()==1&&tier(k)!=Tier::Boss&&must(canonical(k)).objects.size()==1);}
    CHECK(refusal(doc(a,"{\"place\":[\"nobody\"]}")).find("object nobody does not exist")!=std::string::npos);
    CHECK(refusal(doc(a,"{\"place\":[\"camp\",\"camp\"]}")).find("camp twice")!=std::string::npos&&!refusal(doc(a,"{\"place\":[]}")).empty());
    CHECK(refusal(doc(a+","+a,"{\"place\":[\"camp\"]}")).find("used twice")!=std::string::npos&&refusal(doc("{\"id\":\"c1\",\"asset\":\"mule\",\"count\":1,\"at\":[1,2,3]}","{\"message\":\"x\"}")).find("used twice")!=std::string::npos);
    CHECK(refusal(doc("{\"id\":\"x\",\"asset\":\"dragon\",\"count\":1,\"at\":[1,2,3]}","{\"message\":\"x\"}")).find("not a spawn kind")!=std::string::npos);
    // More in one place action than a trigger has actions: an ambush of twenty groups.
    {std::string many,ids;for(int i=0;i<20;++i){many+=std::string(i?",":"")+"{\"id\":\"n"+std::to_string(i)+"\",\"asset\":\"mule\",\"count\":1,\"at\":["+std::to_string(1300+i)+",200,216]}";ids+=std::string(i?",":"")+"\"n"+std::to_string(i)+"\"";}
     Job k=must(doc(many,"{\"place\":["+ids+"]}"));CHECK(k.triggers[0].actions.size()==21&&canonical(must(canonical(k)))==canonical(k));}
}
static void spawnTraps(){
    using namespace mod::jobaction;
    {Job k=must(spawnJob());CHECK(k.format==4&&tier(k)==Tier::Enemies&&canonical(must(canonical(k)))==canonical(k));
     // The old spawn action becomes an object and the action that places it.
     CHECK(canonical(k).find("\"objects\":[{\"id\":\"o1\",\"asset\":\"soldier\",\"count\":4,\"at\":[1330,200,216],\"behaviour\":\"roam\",\"spread\":6}]")!=std::string::npos);
     CHECK(canonical(k).find("{\"place\":[\"o1\"],\"where\":\"self\"}")!=std::string::npos&&canonical(k).find("\"spawn\"")==std::string::npos);}
    {Job k=must(spawnJob("{\"kind\":\"titan\",\"count\":6,\"at\":[728,159.8,252.5],\"behaviour\":\"hold\",\"spread\":25}"));CHECK(tier(k)==Tier::Boss);
     CHECK(canonical(k).find("\"behaviour\":\"hold\",\"spread\":25")!=std::string::npos);}
    CHECK(refusal(spawnJob("{\"kind\":\"cliff\",\"count\":1,\"at\":[1,2,3],\"behaviour\":\"hold\"}")).find("cannot hold")!=std::string::npos);
    CHECK(refusal(spawnJob("{\"kind\":\"dragon\",\"count\":1,\"at\":[1,2,3]}")).find("not a spawn kind")!=std::string::npos);
    CHECK(!refusal(spawnJob("{\"kind\":\"titan\",\"count\":8193,\"at\":[1,2,3]}")).empty()&&!refusal(spawnJob("{\"kind\":\"titan\",\"count\":1}")).empty());
    CHECK(!refusal(spawnJob("{\"kind\":\"btarea\",\"count\":2,\"at\":[1,2,3],\"spread\":5}")).empty()&&refusal(spawnJob("{\"kind\":\"btarea\",\"count\":2,\"at\":[1,2,3],\"spread\":80}")).empty());
    CHECK(refusal(spawnJob("{\"kind\":\"ghost\",\"count\":1,\"at\":[1,2,3]}")).empty());   // refused when it would run, not in the document
    // The line and its cleanup carry the trap's key.
    // A spawn walking a drawn route carries its points (game axes) and mode.
    {Action r;r.kind=ActionKind::Spawn;r.spawn="soldier";r.count=2;r.at={10,5,20};r.behaviour=mod::spawnkinds::Behaviour::Roam;r.spread=6;
     mod::trapopts::put(r.options,"move.mode","route");mod::trapopts::put(r.options,"move.route","r1");
     std::vector<Path> ps(1);ps[0].id="r1";ps[0].mode=PathMode::Pingpong;ps[0].decoded={{1,2,3},{4,5,6}};
     auto l=mod::jobaction::line(r,0,7,&ps);CHECK(l&&l->text.find(" route.mode=pingpong route.points=1,3,2/4,6,5")!=std::string::npos);
     l=mod::jobaction::line(r,0,7,nullptr);CHECK(l&&l->text.find("route.points")==std::string::npos);}
    Action a;a.kind=ActionKind::Spawn;a.spawn="titan";a.count=3;a.at={728,159.75,252.5};a.behaviour=mod::spawnkinds::Behaviour::Hold;a.spread=30;
    CHECK(line(a,0,7)&&line(a,0,7)->text=="spawn titan 3 728 252.5 159.75 hold spread 30 tag 7"&&!line(a,0,0));
    CHECK(cleanup(ActionKind::Spawn,7)&&cleanup(ActionKind::Spawn,7)->text=="despawn tag 7");
    // The gates: the tier of the kind, a refused kind with its reason, the arenas' switch for a boss kind.
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;f.arenaBosses=true;
    {Gate g;Dispatch d;d.action=a;Facts e=f;e.limit=Tier::Enemies;CHECK(g.check(d,e,1000).find("tier")!=std::string::npos);CHECK(g.check(d,f,1000).empty());
     CHECK(g.check(d,f,2000).find("every 5 s")!=std::string::npos);
     // Another group of the kind (another place, or another trigger) is not the same trap: both sides of an ambush come.
     Dispatch other=d;other.action.at.x+=40;CHECK(g.check(other,f,2000).empty());
     Dispatch later=d;later.trigger=d.trigger+1;CHECK(g.check(later,f,2000).empty());}
    // The longest line a job can post (a drawn route of the registry's most points, far coordinates) fits the inbox.
    {Action r=a;r.spawn="soldier";r.behaviour=mod::spawnkinds::Behaviour::Roam;mod::trapopts::put(r.options,"move.mode","route");mod::trapopts::put(r.options,"move.route","r1");
     std::vector<Path> ps(1);ps[0].id="r1";for(int i=0;i<512;++i)ps[0].decoded.push_back({-12345.25f+float(i),-1234.25f,-23456.75f});
     const auto l=mod::jobaction::line(r,0,0xffffff,&ps);CHECK(l);mod::commands::Inbox in;
     const auto text=mod::commands::line(l->text,"4294967295-0123456789abcdef");CHECK(in.post(l->file,text,0));CHECK(in.take(l->file)==text);}
    {Gate g;Dispatch d;d.action=a;Facts e=f;e.arenaBosses=false;CHECK(g.check(d,e,1000).find("job_arena_bosses")!=std::string::npos);}
    {Gate g;Dispatch d;d.action=a;d.action.spawn="soldier";d.action.behaviour=mod::spawnkinds::Behaviour::Roam;Facts e=f;e.limit=Tier::Enemies;e.arenaBosses=false;CHECK(g.check(d,e,1000).empty());}
    {mod::spawnkinds::testRefusal()={"ghost","test: refused"};   // a refused kind (tests only: every row runs in this build)
     Gate g;Dispatch d;d.action=a;d.action.spawn="ghost";d.action.behaviour=mod::spawnkinds::Behaviour::Roam;CHECK(g.check(d,f,1000).find("not available")!=std::string::npos);
     mod::spawnkinds::testRefusal()={};}
    // The glue: posted with a key when it fires, the run on after a refusal, cleaned up at the stage's end, a fail, an abandon.
    auto sample=[](uint64_t ms,double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    auto texts=[](std::vector<mod::jobrunner::Post> v){std::vector<std::string> o;for(auto& p:v)o.push_back(p.text);return o;};
    auto find=[](const std::vector<std::string>& v,const std::string& x){for(auto& s:v)if(s.rfind(x,0)==0)return s;return std::string();};
    // A trap that does not start: a lone run whose stage needs it beaten fails with the reason; not while another of its
    // groups stands. A refusal names its trap: the second line refused first leaves the first one's trap.
    {const std::string one="{\"spawn\":{\"kind\":\"soldier\",\"count\":4,\"at\":[1330,200,216]}}",two=one+",{\"spawn\":{\"kind\":\"soldier\",\"count\":2,\"at\":[1390,200,216]}}";
     const std::string needs=replaceOnce(replaceOnce(replaceOnce(spawnJob(),one,two),"\"format\":2","\"format\":3"),"{\"id\":\"s1\",\"objectives\":[","{\"id\":\"s1\",\"objectives\":[{\"defeat\":\"t1\"},");
     for(const std::string mode:{"race","coop"})for(int refusedGroups=0;refusedGroups<=2;++refusedGroups){
         mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(needs,mode,f,&why));uint64_t ms=1000;std::vector<mod::jobrunner::Post> spawns;
         for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:g.takePosts())if(p.text.rfind("spawn soldier",0)==0)spawns.push_back(p);}
         CHECK(spawns.size()==2);if(spawns.size()!=2)continue;
         CHECK(spawns[0].key&&spawns[1].key&&spawns[0].key!=spawns[1].key&&g.trapsOpen()==2);
         if(refusedGroups){g.postRefused(spawns[1],"busy");const auto t=g.spawnTraps();CHECK(t.size()==1&&t[0].second==spawns[0].key);}
         g.spawnResult("spawn",refusedGroups==2?"no ground under the point":"",spawns[0].key);g.takeLines();
         bool reason=false;for(double x=150.6;x<=152;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& l:g.takeLines())reason|=l.find("what has to be beaten did not come (no ground under the point)")!=std::string::npos;}
         CHECK(g.runner()->state()==(refusedGroups==2?State::Failed:State::Running)&&reason==(refusedGroups==2));}}
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(spawnJob(),"race",f,&why));uint64_t ms=1000;std::vector<std::string> posts;
     for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);}
     const std::string l=find(posts,"spawn soldier 4 1330 216 200 roam spread 6 tag ");CHECK(!l.empty()&&g.trapsOpen()==1);
     const std::string key=l.substr(l.rfind(' ')+1);g.spawnResult("spawn","");
     for(double x=150.6;x<=200;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);}
     CHECK(g.runner()->stage()==1&&!find(posts,"despawn tag "+key).empty()&&g.trapsOpen()==0);}
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(spawnJob(),"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),f,ms);
     auto p=texts(g.takePosts());const std::string l=find(p,"spawn soldier 4");CHECK(!l.empty());
     g.abandon("stopped",ms);p=texts(g.takePosts());CHECK(!find(p,"despawn tag "+l.substr(l.rfind(' ')+1)).empty());}
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(spawnJob(),"race",f,&why));uint64_t ms=1000;std::vector<std::string> posts;
     for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);}
     Sample r=sample(ms+=100,151);r.vehicle=true;g.tick(r,f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);   // no vehicles: failed
     CHECK(g.runner()->state()==State::Failed&&!find(posts,"despawn tag ").empty()&&g.trapsOpen()==0);}
    // A refused kind: said, the run goes on, nothing to clean up.
    {mod::spawnkinds::testRefusal()={"ghost","test: refused"};   // tests only: every row runs in this build
     mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(spawnJob("{\"kind\":\"ghost\",\"count\":1,\"at\":[1330,200,216]}"),"race",f,&why));uint64_t ms=1000;std::vector<std::string> posts,lines;
     for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);for(auto& p:texts(g.takePosts()))posts.push_back(p);for(auto& l:g.takeLines())lines.push_back(l);}
     bool said=false;for(auto& l:lines)said|=l.find("not available")!=std::string::npos;
     CHECK(said&&find(posts,"spawn ghost").empty()&&g.trapsOpen()==0&&g.runner()->state()==State::Running);mod::spawnkinds::testRefusal()={};}
}

// Trap options (format 3, trapopts.h): a spawn's `options` (only those not at their default, in the table's order, a
// group in one object) and the job's drawn `paths`; a format 2 document keeps its canonical form; options or paths need
// format 3; an option of another kind, a hold radius without hold, a route to no path are refused; the count stops at the
// kind's own ceiling; the line carries the options as key=value.
static std::string optionsJob(const std::string& options,const std::string& paths=""){
    std::string j=replaceOnce(spawnJob("{\"kind\":\"quad\",\"count\":2,\"at\":[1330,200,216],\"behaviour\":\"hold\",\"options\":"+options+"}"),"\"format\":2","\"format\":3");
    if(!paths.empty())j=replaceOnce(j,"\"checkpoints\":","\"paths\":"+paths+",\"checkpoints\":");
    return j;
}
static void trapOptions(){
    using mod::trapopts::Options;
    const std::string path="[{\"id\":\"r1\",\"points\":\""+line300()+"\",\"mode\":\"pingpong\"}]";
    {Job k=must(spawnJob());CHECK(canonical(k).find("options")==std::string::npos&&canonical(k).find("\"paths\":[]")!=std::string::npos);}
    {Job k=must(optionsJob("{\"weather\":\"off\",\"move\":{\"radius\":25},\"formation\":\"ring\",\"life\":100,\"until\":{\"seconds\":600}}"));
     const Action& a=k.triggers[0].actions[0];
     CHECK(a.options.get("move.radius")=="25"&&a.options.get("weather")=="off"&&a.options.set.size()==3);   // ring, 100: defaults dropped
     CHECK(canonical(k).find("\"spread\":20,\"options\":{\"move\":{\"radius\":25},\"weather\":\"off\",\"until\":{\"seconds\":600}}}")!=std::string::npos);
     CHECK(canonical(must(canonical(k)))==canonical(k)&&canonical(k).find("\"paths\":[]")!=std::string::npos);
     CHECK(mod::jobaction::line(a,0,9)&&mod::jobaction::line(a,0,9)->text=="spawn quad 2 1330 216 200 hold spread 20 tag 9 move.radius=25 weather=off until.seconds=600");}
    // Led by a player: for the monsters alone, and one of the wild things.
    {Job k=must(optionsJob("{\"lead\":\"ride\"}"));const Action& a=k.triggers[0].actions[0];CHECK(a.options.get("lead")=="ride"&&wild(k)&&kindsOf(k)==std::vector<std::string>{"quad"}&&canonical(k).find("{\"format\":5,")==0&&canonical(must(canonical(k)))==canonical(k));
     CHECK(mod::jobaction::line(a,0,9)&&mod::jobaction::line(a,0,9)->text.find(" lead=ride")!=std::string::npos&&mod::trapopts::unbuilt(a.options,"quad",mod::spawnkinds::Behaviour::Roam).empty());
     CHECK(swift(k)&&!swift(must(optionsJob("{\"lead\":\"no\"}"))));
     CHECK(!bossOf(k)&&bossOf(must(optionsJob("{\"lead\":\"boss\"}")))&&!bossOf(must(optionsJob("{\"lead\":\"no\"}"))));
     CHECK(!wild(must(optionsJob("{\"lead\":\"no\"}"))));Options o;CHECK(mod::trapopts::put(o,"lead","boss").empty()&&!mod::trapopts::check(o,"soldier",mod::spawnkinds::Behaviour::Roam).empty()&&mod::trapopts::check(o,"titan",mod::spawnkinds::Behaviour::Roam).empty());}
    {Job k=must(optionsJob("{\"move\":{\"mode\":\"route\",\"route\":\"r1\"}}",path));
     CHECK(k.paths.size()==1&&k.paths[0].mode==PathMode::Pingpong&&k.paths[0].decoded.size()==4&&canonical(must(canonical(k)))==canonical(k));
     // The spawn line carries the route's points in the registry's one format (route.mode, route.points in game axes).
     const Action& a=k.triggers[0].actions[0];const auto l=mod::jobaction::line(a,0,9,&k.paths);
     CHECK(l&&l->text.find(" move.mode=route move.route=r1 route.mode=pingpong route.points=")!=std::string::npos);}
    // Player names survive the option words, job JSON, paste strings and action command serializer.
    for(const std::string name:{"Ana", "Ana D", "Ana  D", "A\"B", "A=B", "A\\B", "Zoë 山", "😀 D", "-", "-1"}){
        Options o;CHECK(mod::trapopts::put(o,"games","player").empty());CHECK(mod::trapopts::put(o,"player",name).empty());
        const auto parsedJob=parse(optionsJob(mod::trapopts::json(o)));CHECK(parsedJob);if(!parsedJob)continue;const Job& k=*parsedJob;
        CHECK(k.triggers[0].actions[0].options.get("player")==name);
        const auto back=must(canonical(k));CHECK(back.triggers[0].actions[0].options==o&&digestHex(back)==digestHex(k));
        const auto paste=decodePaste(encodePaste(k));CHECK(paste&&paste->triggers[0].actions[0].options==o);
        const auto cmd=mod::jobaction::line(k.triggers[0].actions[0],0,9);CHECK(cmd.has_value());
        std::vector<std::string> words;CHECK(cmd&&mod::trapopts::splitWords(cmd->text,words));
        Options parsed;for(const auto& w:words){bool was=false;if(w.rfind("games=",0)==0||w.rfind("player=",0)==0)CHECK(mod::trapopts::word(parsed,w,was).empty()&&was);}
        CHECK(parsed==o);
    }
    for(const std::string name:std::vector<std::string>{"", " Ana", "Ana ", " ", "A\tB", "A\nB", std::string(25,'a'), std::string("A\x7f"), std::string("\xc0\xaf"), std::string("\xed\xa0\x80")}){
        Options o;CHECK(!mod::trapopts::put(o,"player",name).empty()&&!o.has("player"));
    }
    {Options o;CHECK(mod::trapopts::put(o,"player",std::string(24,'a')).empty());bool was=false;
     CHECK(mod::trapopts::word(o,"player=Old_Name-1",was).empty()&&was&&o.get("player")=="Old_Name-1");
     CHECK(!mod::trapopts::word(o,"player=\"\"",was).empty()&&o.get("player")=="Old_Name-1");}
    CHECK(refusal(optionsJob("{\"colour\":\"red\"}")).find("unknown option")!=std::string::npos);
    CHECK(refusal(optionsJob("{\"move\":{\"radius\":0}}")).find("1 to 500")!=std::string::npos);
    CHECK(refusal(optionsJob("{\"kind\":{\"dive\":true}}")).find("not an option of quad")!=std::string::npos);
    CHECK(refusal(optionsJob("{\"move\":{\"mode\":\"route\",\"route\":\"r9\"}}",path)).find("path r9 does not exist")!=std::string::npos);
    CHECK(refusal(optionsJob("{\"move\":{\"route\":\"r1\"}}",path)).find("go together")!=std::string::npos);
    CHECK(refusal(replaceOnce(optionsJob("{\"move\":{\"radius\":25}}"),"\"behaviour\":\"hold\"","\"behaviour\":\"roam\"")).find("move.radius is for hold")!=std::string::npos);
    CHECK(refusal(optionsJob("{\"weather\":\"off\",\"weather\":\"on\"}")).find("twice")!=std::string::npos);
    // The kind's own ceiling: one ghost, up to 256 gazers, 8192 soldiers.
    CHECK(refusal(spawnJob("{\"kind\":\"ghost\",\"count\":2,\"at\":[1,2,3]}")).find("1 to 1")!=std::string::npos);
    CHECK(refusal(spawnJob("{\"kind\":\"gazer\",\"count\":256,\"at\":[1,2,3]}")).empty()&&!refusal(spawnJob("{\"kind\":\"gazer\",\"count\":257,\"at\":[1,2,3]}")).empty());
    CHECK(refusal(spawnJob("{\"kind\":\"soldier\",\"count\":8192,\"at\":[1,2,3]}")).empty());
    // The table: put keeps the order and drops defaults; built or not, by kind.
    {Options o;CHECK(mod::trapopts::put(o,"weather","off").empty()&&mod::trapopts::put(o,"formation","line").empty()&&mod::trapopts::put(o,"life","100").empty());
     CHECK(o.set.size()==2&&o.set[0].first=="formation"&&mod::trapopts::words(o)==" formation=line weather=off");
     CHECK(mod::trapopts::unbuilt(o,"titan",mod::spawnkinds::Behaviour::Roam)=="not built yet: formation=line");
     Options w;mod::trapopts::put(w,"weather","off");
     CHECK(mod::trapopts::unbuilt(w,"titan",mod::spawnkinds::Behaviour::Roam).empty()&&mod::trapopts::unbuilt(w,"gazer",mod::spawnkinds::Behaviour::Roam)=="not built yet: weather=off for gazer");
     Options r;mod::trapopts::put(r,"move.radius","20");
     CHECK(mod::trapopts::unbuilt(r,"soldier",mod::spawnkinds::Behaviour::Hold).empty()&&!mod::trapopts::unbuilt(r,"titan",mod::spawnkinds::Behaviour::Hold).empty());
     // Options by asset family (assets.h): placement and lifetime options take any asset (a structure later), the enemy
     // ones only bosses and enemies.
     Options l;mod::trapopts::put(l,"life","150");Options f;mod::trapopts::put(f,"formation","line");mod::trapopts::put(f,"until.seconds","60");
     CHECK(mod::trapopts::check(l,"titan",mod::spawnkinds::Behaviour::Roam).empty()&&mod::trapopts::check(l,"crate",mod::spawnkinds::Behaviour::Roam).find("only enemy")!=std::string::npos);
     CHECK(mod::trapopts::check(f,"crate",mod::spawnkinds::Behaviour::Roam).empty());
     // sync's effective value (trapopts::syncOf): no sync with games=all and a walking kind is authority; a boss or a
     // non-all game is owner; an explicit sync always wins (and sync=owner is kept, so it still means owner).
     Options s;CHECK(mod::trapopts::put(s,"games","all").empty());
     CHECK(!s.has("sync")&&mod::trapopts::syncOf(s,"mule")=="authority"&&mod::trapopts::syncOf(s,"demens")=="authority"&&mod::trapopts::syncOf(s,"soldier")=="authority");
     CHECK(mod::trapopts::syncOf(s,"titan")=="owner"&&mod::trapopts::syncOf(s,"gazer")=="owner");
     Options t;CHECK(mod::trapopts::syncOf(t,"mule")=="owner");   // games not all
     CHECK(mod::trapopts::put(s,"sync","owner").empty()&&s.has("sync")&&s.get("sync")=="owner"&&mod::trapopts::words(s)==" games=all sync=owner");
     CHECK(mod::trapopts::syncOf(s,"mule")=="owner");
     CHECK(mod::trapopts::put(s,"sync","authority").empty()&&mod::trapopts::syncOf(s,"mule")=="authority");}
}

// Spawn traps cleared (format 3): the `cleared` condition names another trigger with a spawn; a `defeat` may name a spawn
// trap; the runner takes a trap as cleared (its defeat done, `cleared` fired) once the sample reads its groups all beaten,
// only for a trap this run set off; until.after=run keeps a trap past its stage to the run's end.
static void clearedTraps(){
    using namespace mod::jobaction;
    const std::string t3=",{\"id\":\"t3\",\"when\":{\"cleared\":\"t1\"},\"do\":[{\"message\":\"Wave two\"}]}]";
    auto three=[&](const std::string& spawn="{\"kind\":\"soldier\",\"count\":4,\"at\":[1330,200,216]}"){
        return replaceOnce(replaceOnce(spawnJob(spawn),"\"format\":2","\"format\":3"),"{\"marker\":{\"at\":[300,10,0],\"seconds\":30}}]}]","{\"marker\":{\"at\":[300,10,0],\"seconds\":30}}]}"+t3);};
    {Job k=must(three());CHECK(canonical(k).find("\"when\":{\"cleared\":\"t1\"}")!=std::string::npos&&canonical(must(canonical(k)))==canonical(k));}
    CHECK(refusal(replaceOnce(three(),"{\"cleared\":\"t1\"}","{\"cleared\":\"t2\"}")).find("not a trigger with a spawn")!=std::string::npos);
    CHECK(refusal(replaceOnce(three(),"{\"cleared\":\"t1\"}","{\"cleared\":\"t3\"}")).find("its own trigger")!=std::string::npos);
    {const std::string d=replaceOnce(three(),"{\"follow\":true}","{\"defeat\":\"t1\"}");CHECK(refusal(d).empty());}
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;f.arenaBosses=true;
    auto sample=[](uint64_t ms,double x,bool cleared){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;if(cleared)s.spawns[0].cleared=true;return s;};
    auto has=[](const std::vector<std::string>& v,const std::string& x){for(auto& l:v)if(l.find(x)!=std::string::npos)return true;return false;};
    {mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(three(),"race",f,&why));uint64_t ms=1000;std::vector<std::string> lines;
     for(double x=0;x<=100;x+=0.6){g.tick(sample(ms+=100,x,true),f,ms);for(auto& l:g.takeLines())lines.push_back(l);}   // read cleared before it fired: nothing
     CHECK(!has(lines,"They are beaten")&&!has(lines,"Wave two"));
     for(double x=100;x<=150;x+=0.6){g.tick(sample(ms+=100,x,false),f,ms);g.takePosts();for(auto& l:g.takeLines())lines.push_back(l);}
     CHECK(g.spawnTraps().size()==1&&g.spawnTraps()[0].first==0&&!has(lines,"Wave two"));g.spawnResult("spawn","");
     g.tick(sample(ms+=100,150,true),f,ms);for(auto& l:g.takeLines())lines.push_back(l);
     g.tick(sample(ms+=100,150.6,true),f,ms);for(auto& l:g.takeLines())lines.push_back(l);
     CHECK(has(lines,"They are beaten")&&has(lines,"Wave two"));}
    // also: it fires once every condition has come true, in whatever order, each remembered; not before the last one.
    {const std::string all=replaceOnce(three(),"\"when\":{\"cleared\":\"t1\"}","\"when\":{\"after\":60,\"since\":\"start\"},\"also\":[{\"enter\":\"a1\"},{\"cleared\":\"t1\"}]");
     const Job k=must(all);CHECK(k.triggers[2].also.size()==2&&canonical(k).find("\"also\":[{\"enter\":\"a1\"},{\"cleared\":\"t1\"}],\"who\"")!=std::string::npos&&canonical(must(canonical(k)))==canonical(k));
     CHECK(refusal(replaceOnce(all,"{\"enter\":\"a1\"}","{\"enter\":\"a9\"}")).find("a9 does not exist")!=std::string::npos&&refusal(replaceOnce(all,"[{\"enter\":\"a1\"},","[{\"down\":true},")).find("also")!=std::string::npos&&refusal(replaceOnce(all,"{\"cleared\":\"t1\"}","{\"cleared\":\"t3\"}")).find("its own trigger")!=std::string::npos);
     mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(all,"race",f,&why));uint64_t ms=1000;std::vector<std::string> lines;auto go=[&](double x,bool c){g.tick(sample(ms+=100,x,c),f,ms);g.takePosts();for(auto& l:g.takeLines())lines.push_back(l);};
     for(double x=0;x<=150;x+=0.6)go(x,false);
     g.spawnResult("spawn","");go(150,true);go(150.6,true);CHECK(has(lines,"They are beaten")&&!has(lines,"Wave two"));   // entered and beaten, the minute is not over
     for(int i=0;i<300;++i)go(150+(i%2)*.3,true);CHECK(!has(lines,"Wave two"));
     for(int i=0;i<150;++i)go(150+(i%2)*.3,true);unsigned n=0;for(auto& l:lines)n+=l.find("Wave two")!=std::string::npos;CHECK(n==1);}
    // beaten: so many of them are enough.
    {const std::string two=replaceOnce(three(),"{\"cleared\":\"t1\"}","{\"cleared\":\"t1\",\"beaten\":2}");const Job k=must(two);CHECK(k.triggers[2].when.beaten==2&&canonical(k).find("{\"cleared\":\"t1\",\"beaten\":2}")!=std::string::npos&&canonical(must(canonical(k)))==canonical(k)&&refusal(replaceOnce(two,"\"beaten\":2","\"beaten\":0")).find("beaten")!=std::string::npos);
     mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(two,"race",f,&why));uint64_t ms=1000;std::vector<std::string> lines;auto go=[&](double x,unsigned n){auto s=sample(ms+=100,x,false);s.spawns[0].fallen=n;g.tick(s,f,ms);g.takePosts();for(auto& l:g.takeLines())lines.push_back(l);};
     for(double x=0;x<=100;x+=0.6)go(x,3);CHECK(!has(lines,"Wave two"));   // before it was set off: another run's
     for(double x=100;x<=150;x+=0.6)go(x,0);
     g.spawnResult("spawn","");go(150,1);go(150.5,1);CHECK(!has(lines,"Wave two"));go(150,2);go(150.5,2);CHECK(has(lines,"Wave two")&&!has(lines,"They are beaten"));}
    // until.after=run: the trap is kept past its stage.
    for(const bool run:{false,true}){
        mod::jobrunner::Glue g(1);std::string why;
        const std::string spawn=std::string("{\"kind\":\"soldier\",\"count\":4,\"at\":[1330,200,216]")+(run?",\"options\":{\"until\":{\"after\":\"run\"}}":"")+"}";
        CHECK(g.load(three(spawn),"race",f,&why));uint64_t ms=1000;
        for(double x=0;x<=220;x+=0.6){g.tick(sample(ms+=100,x,false),f,ms);g.takePosts();}
        CHECK(g.runner()->stage()==1&&g.trapsOpen()==(run?1u:0u));}
}

// The server's side (jobclient.h): its policy over the config; one run's reports (the start with the convoy id, events at
// most 64 a call and one call a second, again after a 429, the result once with the track); the verdict; the worker.
static void server(){
    using namespace mod::jobclient;
    const std::string listing=R"({"jobs":[{"id":"ab12cd34ef56","version":2,"digest":"00ff","name":"Socket line","tier":"weather","runs":3,"likes":1,"modes":["race"],"traps":[]}],
        "policy":{"jobs":"everyone","job_actions":"message","job_saves":"off","job_fallback":"off","job_board":"on"}})";
    auto p=policyOf(listing);CHECK(p&&p->actions==Tier::Message&&!p->saves&&p->board);
    mod::jobaction::Facts f;f.limit=Tier::Boss;f.saves=true;f.fallback=true;
    mod::jobclient::apply(p,f);CHECK(f.limit==Tier::Message&&!f.saves&&!f.fallback);
    mod::jobaction::Facts g;g.limit=Tier::Boss;mod::jobclient::apply(std::nullopt,g);CHECK(g.limit==Tier::Boss);   // not said yet: the config stands
    {mod::jobaction::Facts h;h.limit=Tier::Boss;mod::jobclient::apply(p,h);mod::jobrunner::Glue glue(1);std::string why;CHECK(!glue.load(example(),"race",h,&why)&&why.find("tier")!=std::string::npos);}
    CHECK(!policyOf("{}")&&!policyOf("nope"));
    {   // hostile_damage: the player's consent against the server's level (a hostile mode this player did not opt in to stays off)
        using mod::hostiledmg::Level;
        auto pol=[&](const char* extra){return policyOf(std::string(R"({"policy":{"jobs":"everyone","job_actions":"message","job_saves":"off","job_fallback":"off","job_board":"on","hostile":"on")")+extra+"}}");};
        auto facts=[&](Level consent,const std::optional<Policy>& q){mod::jobaction::Facts x;x.hostile=true;x.hostileConsent=consent;mod::jobclient::apply(q,x);return x;};
        auto older=pol(""),stamina=pol(R"(,"hostile_damage":"stamina")"),full=pol(R"(,"hostile_damage":"full","hostile_hit_cap":40,"hostile_budget":90,"hostile_round_blood":25)"),odd=pol(R"(,"hostile_damage":"lethal")");
        CHECK(older&&older->damage==Level::Stamina&&older->hitCap==mod::hostiledmg::AmountCap&&older->budget==mod::hostiledmg::BudgetPerWindow);   // an older server: stamina, the default caps
        CHECK(full&&full->damage==Level::Full&&full->hitCap==40&&full->budget==90&&full->roundBlood==25&&older->roundBlood==0);
        {auto x=facts(Level::Stamina,older);CHECK(x.hostile&&x.hostileLevel==Level::Stamina);}
        {auto x=facts(Level::Stamina,stamina);CHECK(x.hostile&&x.hostileLevel==Level::Stamina);}
        {auto x=facts(Level::Stamina,full);CHECK(!x.hostile&&x.hostileLevel==Level::Stamina);}                    // opted in to stamina: a server on full switches it off
        {auto x=facts(Level::Full,full);CHECK(x.hostile&&x.hostileLevel==Level::Full&&x.hostileHitCap==40&&x.hostileBudget==90&&x.hostileRoundBlood==25);}
        {auto x=facts(Level::Full,stamina);CHECK(x.hostile&&x.hostileLevel==Level::Stamina);}                      // opted in to full: a server on stamina costs no blood
        {const auto job=pol(R"(,"hostile_damage":"job")");auto x=facts(Level::Stamina,job),y=facts(Level::Job,job),z=facts(Level::Job,full);CHECK(x.hostile&&x.hostileLevel==Level::Stamina&&y.hostile&&y.hostileLevel==Level::Job&&!z.hostile);}   // as the job says: opted in to stamina he has every hostile race but a shoot-out
        {auto x=facts(Level::Full,odd);CHECK(!x.hostile);}                                                         // a level this build does not know
        {auto x=facts(Level::Full,std::nullopt);CHECK(x.hostile&&x.hostileLevel==Level::Stamina);}                 // the server has not said: stamina applies
    }
    auto l=listOf(listing);CHECK(l.size()==1&&l[0].id=="ab12cd34ef56"&&l[0].version==2&&l[0].tier=="weather"&&!l[0].today);
    {auto day=listing;day.insert(day.rfind('}'),R"(,"today":{"id":"ab12cd34ef56","left":7200,"players":2,"board":[{"name":"Ann","ms":80000},{"name":"Bob","ms":90000}]})");const auto t=listOf(day);CHECK(t.size()==1&&t[0].today&&t[0].todayLeft==7200&&t[0].todayPlayers==2&&t[0].todayBest=="Ann, 1:20.0");}
    CHECK(serverId("ab12cd34ef56")&&!serverId("local-12345678")&&!serverId("AB12CD34EF56")&&!serverId("ab12cd34ef5i"));
    {std::string why;auto j=jobOf(R"({"job":{"format":1,"name":"x"},"digest":"d","paste":"DSJ1-0"})",&why);CHECK(j&&j->job=="{\"format\":1,\"name\":\"x\"}"&&j->digest=="d");CHECK(!jobOf("{}",&why));}
    // A run: nothing but the start until the server named the run.
    Reporter r("ab12cd34ef56",2,"00ff","coop",0x123456);
    for(uint16_t i=1;i<=100;++i){TeamEvent e;e.player=1;e.seq=i;e.kind=i==1?EventKind::Started:EventKind::Checkpoint;e.arg=uint16_t(i%3);r.event(e,i*10);}
    auto q=r.next(1000);CHECK(q&&q->tag=="run-start"&&q->body.find("\"team\":1193046")!=std::string::npos&&q->body.find("\"mode\":\"coop\"")!=std::string::npos);
    CHECK(!r.next(1000));   // one call out at a time
    r.answer(*q,{200,R"({"run":"run-1","server_ms":5})"},1000);CHECK(r.run()=="run-1");
    q=r.next(1001);CHECK(q&&q->tag=="run-event");
    auto events=[](const std::string& body){size_t n=0,at=0;while((at=body.find("\"seq\":",at))!=std::string::npos){++n;++at;}return n;};
    CHECK(q&&events(q->body)==64&&q->body.find("{\"seq\":1,\"kind\":\"started\",\"arg\":1,\"ms\":10}")!=std::string::npos);
    r.answer(*q,{429,"{\"error\":\"one event call a second\"}"},1001);CHECK(r.queued()==100);   // again later, nothing lost
    CHECK(!r.next(1500));q=r.next(1001+EventEveryMs);CHECK(q&&events(q->body)==64);r.answer(*q,{200,"{\"ok\":true}"},2101);
    r.end("finished",15000,"DJT1-ABC");
    q=r.next(2200);CHECK(q&&q->tag=="run-result"&&events(q->body)==36&&q->body.find("\"track\":\"DJT1-ABC\"")!=std::string::npos&&q->body.find("\"ms\":15000")!=std::string::npos);
    r.answer(*q,{200,R"({"verdict":"track-only","place":1,"likes":1,"convoy":["Ann","Bob"]})"},4000);
    CHECK(r.done()&&r.verdict()&&r.verdict()->place==1&&r.verdict()->convoy.size()==2&&text(*r.verdict())=="Number 1 on this server. 1 like"&&r.sent()==100);
    {Reporter s("ab12cd34ef56",1,"00","race",0);auto a=s.next(0);s.answer(*a,{403,"{\"status\":\"403\",\"code\":403,\"message\":\"job above the server settings\"}"},0);CHECK(s.done()&&s.refused().find("403")!=std::string::npos);}
    {Reporter s("ab12cd34ef56",1,"00","race",0);auto a=s.next(0);s.answer(*a,{200,"{\"run\":\"run-2\"}"},0);s.end("finished",9000,"DJT1-X");a=s.next(5000);
     s.answer(*a,{403,"{\"status\":\"403\",\"code\":403,\"message\":\"the claimed time does not match the track\"}"},5000);CHECK(s.done()&&s.verdict()->verdict=="refused"&&text(*s.verdict()).find("claimed time")!=std::string::npos);}
    // The server down or failing: a result is sent again after EventEveryMs, then twice as long, never in a storm; events a
    // 5xx refused are kept and sent again; a 400 is final.
    {Reporter s("ab12cd34ef56",1,"00","race",0);auto a=s.next(0);s.answer(*a,{200,"{\"run\":\"run-3\"}"},0);
     for(uint16_t i=1;i<=3;++i){TeamEvent e;e.player=1;e.seq=i;e.kind=EventKind::Checkpoint;s.event(e,i*10);}
     a=s.next(10);CHECK(a&&a->tag=="run-event");s.answer(*a,{503,"{\"error\":\"busy\"}"},10);CHECK(s.queued()==3&&s.sent()==0);
     CHECK(!s.next(10+EventEveryMs-1));a=s.next(10+EventEveryMs);CHECK(a&&a->tag=="run-event");
     s.answer(*a,{500,"{}"},2000);CHECK(s.queued()==3);CHECK(!s.next(2000+2*EventEveryMs-1));
     a=s.next(2000+2*EventEveryMs);CHECK(a&&a->tag=="run-event");s.answer(*a,{200,"{}"},5000);CHECK(s.sent()==3&&s.queued()==0);
     s.end("finished",9000,"DJT1-Y");a=s.next(6000);CHECK(a&&a->tag=="run-result");
     s.answer(*a,{0,""},6000);CHECK(!s.done());
     unsigned calls=0;for(uint64_t t=6000;t<6000+EventEveryMs;t+=10)if(auto b=s.next(t)){++calls;s.answer(*b,{0,""},t);}
     CHECK(calls==0);
     a=s.next(6000+EventEveryMs);CHECK(a&&a->tag=="run-result");s.answer(*a,{502,""},6000+EventEveryMs);CHECK(!s.done());
     CHECK(!s.next(6000+3*EventEveryMs-1));a=s.next(6000+3*EventEveryMs);CHECK(a&&a->tag=="run-result");
     s.answer(*a,{200,R"({"verdict":"track-only","place":2})"},9000);CHECK(s.done()&&s.verdict()&&s.verdict()->place==2);
     CHECK(backoff(0)==0&&backoff(1)==EventEveryMs&&backoff(3)==4*EventEveryMs&&backoff(100)==BackoffMax*EventEveryMs);}
    {Reporter s("ab12cd34ef56",1,"00","race",0);auto a=s.next(0);s.answer(*a,{200,"{\"run\":\"run-4\"}"},0);
     TeamEvent e;e.player=1;e.seq=1;e.kind=EventKind::Checkpoint;s.event(e,10);a=s.next(10);s.answer(*a,{400,"{}"},10);CHECK(s.queued()==0&&s.sent()==0);}
    // The loaded run's reports, by the glue's serial: a new run at the same runner address is not the old one's report.
    {Job k=must(example());k.id="ab12cd34ef56";Runner run(k,1,Mode::Race);Out o;Sample q;q.ms=1000;q.at={0,10,0};run.feed(q,o);q.ms=2000;q.at={20,10,0};run.feed(q,o);
     CHECK(run.state()==State::Running);
     Reports reps;auto none=[]{return std::string();};
     auto t=reps.tick(&run,1,{},none,0);CHECK(t.post&&t.post->tag=="run-start");reps.answer(*t.post,{200,"{\"run\":\"run-7\"}"},0);
     t=reps.tick(&run,2,{},none,100);   // another job loaded at the same address: the old report ends as abandoned
     CHECK(t.post&&t.post->tag=="run-result"&&t.post->body.find("\"outcome\":\"abandoned\"")!=std::string::npos);
     reps.answer(*t.post,{200,"{\"verdict\":\"refused\"}"},100);t=reps.tick(&run,2,{},none,200);
     CHECK(t.post&&t.post->tag=="run-start"&&!t.verdict);   // and the new run has its own
     // Unloaded (no runner): the report ends as abandoned too, and its result goes out.
     reps.answer(*t.post,{200,"{\"run\":\"run-8\"}"},200);t=reps.tick(nullptr,2,{},none,300);
     CHECK(t.post&&t.post->tag=="run-result"&&t.post->body.find("\"run\":\"run-8\"")!=std::string::npos&&t.post->body.find("abandoned")!=std::string::npos);}
    // The glue's serial changes at every load.
    {mod::jobaction::Facts h;h.limit=Tier::Boss;mod::jobrunner::Glue glue(1);std::string why;CHECK(!glue.serial());
     CHECK(glue.load(example(),"race",h,&why));const auto one=glue.serial();glue.unload();CHECK(glue.load(example(),"race",h,&why)&&glue.serial()!=one&&one);}
    // A full worker answers at once with status 0, so a reporter waiting for its answer is never left busy.
    {std::mutex m;std::condition_variable cv;bool open=false;
     Worker w([&](const Request&){std::unique_lock<std::mutex> l(m);cv.wait(l,[&]{return open;});return Answer{200,"{}"};});
     for(int i=0;i<int(QueueMax)+10;++i)w.post({"x"+std::to_string(i),"GET","/coop/jobs",""});
     std::this_thread::sleep_for(std::chrono::milliseconds(20));
     auto early=w.take();size_t zero=0;for(auto& x:early)zero+=x.second.status==0;CHECK(zero>=9&&zero<=10);
     {std::lock_guard<std::mutex> l(m);open=true;}cv.notify_all();
     size_t total=early.size();for(int i=0;i<400&&total<QueueMax+10;++i){total+=w.take().size();std::this_thread::sleep_for(std::chrono::milliseconds(5));}
     CHECK(total==QueueMax+10);}
    // The worker: in order, off the caller's thread.
    {std::vector<std::string> seen;Worker w([&](const Request& x){seen.push_back(x.tag);return Answer{200,"{}"};});
     w.post({"a","GET","/coop/jobs",""});w.post({"b","GET","/coop/jobs",""});
     std::vector<std::pair<Request,Answer>> got;for(int i=0;i<200&&got.size()<2;++i){for(auto& x:w.take())got.push_back(x);std::this_thread::sleep_for(std::chrono::milliseconds(5));}
     CHECK(got.size()==2&&got[0].first.tag=="a"&&got[1].first.tag=="b"&&got[0].second.status==200);}
}

// Live jb4 (2026-11-23): the server stored this race job (its canonical document, as world.json kept it) with digest
// f70e71b9...; the game fetched it with the same digest, but its run start sent the digest of the runner's copy, which
// had the race's own no_fast_travel added, and the server answered 403 "job digest does not match version". The runner
// keeps the document as given: one digest for the document, the signals, the reports and the server.

// Live i8jb (2026-11-23): this race job and the track the game sent with its finish (the server's world.json). The game
// reached End 9.9 m from its centre; the track's last point, quantised to half metres, lies 10.03 m from it, so the
// server's replay never finished and refused the run. The replay's zones allow ReplaySlackMetres.
static void liveReplay(){
    const std::string job=R"({"format":1,"id":"000000000001","version":1,"author":{"key":"porter0","name":"Porter"},"forked_from":null,"name":"Smoke server line","text":"The kit smoke: two checkpoints and a rain.","kind":"player","content":null,"modes":["race"],"team":{"min":1,"max":8},"start":{"at":[1157,148.25,294.5],"radius":8,"cases":0,"give":[],"countdown":true},"route":null,"checkpoints":[{"id":"c1","at":[1177,148.25,293],"radius":10,"name":"Ridge"},{"id":"c2","at":[1197,148.25,291.75],"radius":10,"name":"Pass"},{"id":"c3","at":[1217,148.25,290.25],"radius":10,"name":"End"}],"areas":[{"id":"a1","circle":{"at":[1187,148.25,292.5],"radius":8}}],"stages":[{"id":"s1","any":false,"objectives":[{"reach":["c1","c2","c3"],"order":true,"by":"any"}]}],"finish":null,"restrictions":[],"triggers":[{"id":"t1","when":{"enter":"a1"},"who":"first","once":true,"every":0,"do":[{"message":"Rain on the line.","where":"self"},{"rain":{"seconds":60},"where":"self"}]}],"pvp":null})";
    const std::string track="DJT1-CY3DH-VM788-0002R-00000-00000-00000-00000-00000-2G000-00B00-001ZZ-ZZZZG-00004-80000-0M000-01ZQZ-ZZZG2-0006W-00000-Z0000-1ZQZZ-ZZG20-009C0-00019-00001-ZFZZZ-ZG200-0BW00-001R0-0001Z-7ZZZZ-G2000-CR000-01W00-001Z7-ZZZZG-2000F-80000-28000-01YZZ-ZZZG2-000HR-00002-F0000-1YQZZ-ZZG20-00M80-0002Y-00001-YFZZZ-ZG200-0N800-00340-0001Y-FZZZZ-G2000";
    Job j=must(job);std::string why;auto k=mod::jobs::decodeTrack(track,j.start.at,&why);CHECK(k&&k->points.size()==11&&k->claimedMs==17031);
    if(!k)return;
    k->digest32=digest32(j);   // the job reads as the present format, whose digest is another
    CHECK(mod::route::ground(k->points.back().at,j.checkpoints[2].at)>j.checkpoints[2].radius);   // outside End as the track has it
    CHECK(verify(j,*k,Mode::Race,true).empty());   // started together (the server: its team is not 0)
    // Still refused when the porter stopped clearly short of End (2 m short of the zone).
    auto u=*k;u.points.back().at.x-=2;CHECK(verify(j,u,Mode::Race,true).find("does not finish")!=std::string::npos);
}
static void freeReplay(){
    // The last ready sample and the first running sample can round to the same place on the start boundary.
    // The first running sample reaches an early checkpoint; waiting for a later sample to leave loses it.
    Job j=must(R"({"format":1,"name":"Free start","modes":["race"],
        "start":{"at":[0,0,0],"radius":10,"countdown":false},
        "checkpoints":[{"id":"c1","at":[12,0,0],"radius":2},{"id":"c2","at":[30,0,0],"radius":2}],
        "stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}],
        "finish":{"at":[30,0,0],"radius":2}})");
    Runner r(j,1,Mode::Race);Out out;
    for(auto p:std::vector<TrackPoint>{{1000,{9.9,0,0}},{1100,{10.1,0,0}},{3100,{18,0,0}},{6100,{28.1,0,0}}}){
        Sample s;s.ms=p.ms;s.at=p.at;r.feed(s,out);}
    CHECK(r.state()==State::Finished&&r.result()==5000&&taken(r));
    CHECK(r.team()!=0&&!r.together());   // relay identity is not a start-together stamp
    mod::jobclient::Reporter reporter(r);auto request=reporter.next(0);
    CHECK(request&&json::parse(request->body).get("team").integer()==0);
    {Runner together(j,1,Mode::Race);together.hold(1000,123);Sample s;s.ms=1000;s.at={0,0,0};Out o;together.feed(s,o);
     mod::jobclient::Reporter rep(together);auto q=rep.next(0);CHECK(q&&json::parse(q->body).get("team").integer()==123);}
    auto t=mod::jobs::decodeTrack(mod::jobs::encodeTrack({digest32(j),r.result(),r.track()},j.start.at),j.start.at);
    CHECK(t&&t->points[0].at.x==10&&t->points[1].at.x==10);
    if(!t)return;
    CHECK(verify(j,*t,Mode::Race,false).empty());
    auto shortRun=*t;shortRun.points.back().at.x=27;CHECK(!verify(j,shortRun,Mode::Race,false).empty());
    auto wrongTime=*t;wrongTime.claimedMs+=10000;CHECK(!verify(j,wrongTime,Mode::Race,false).empty());
    // A countdown job still needs a start together; replay tolerance must not grant a free start to it.
    j.start.countdown=true;t->digest32=digest32(j);CHECK(!verify(j,*t,Mode::Race,false).empty());
}
static void liveDigest(){
    const std::string stored=R"({"format": 1, "id": "000000000001", "version": 1, "author": {"key": "porter0", "name": "Porter"}, "forked_from": null, "name": "Smoke server line", "text": "The kit smoke: two checkpoints and a rain.", "kind": "player", "content": null, "modes": ["race"], "team": {"min": 1, "max": 8}, "start": {"at": [1053.5, 143.75, 408.75], "radius": 8, "cases": 0, "give": [], "countdown": true}, "route": null, "checkpoints": [{"id": "c1", "at": [1064, 143.75, 391.75], "radius": 6, "name": "Ridge"}, {"id": "c2", "at": [1074.5, 143.75, 374.75], "radius": 6, "name": "Pass"}, {"id": "c3", "at": [1085, 143.75, 357.5], "radius": 6, "name": "End"}], "areas": [{"id": "a1", "circle": {"at": [1069.25, 143.75, 383.25], "radius": 6}}], "stages": [{"id": "s1", "any": false, "objectives": [{"reach": ["c1", "c2", "c3"], "order": true, "by": "any"}]}], "finish": null, "restrictions": [], "triggers": [{"id": "t1", "when": {"enter": "a1"}, "who": "first", "once": true, "every": 0, "do": [{"message": "Rain on the line.", "where": "self"}, {"rain": {"seconds": 60}, "where": "self"}]}], "pvp": null})";
    Job j=must(stored);const std::string want=digestHex(j);CHECK(want!="f70e71b9b70a09ed607e58756ad729b8"&&digestHex(must(canonical(j)))==want);   // the digest it had in format 1
    for(auto m:{Mode::Race}){Runner r(j,1,m);CHECK(r.digest()==want&&digestHex(r.job())==want&&r.job().restrictions.empty());}
    // A job with a line to follow and no corridor rule: the same in a convoy.
    {Job k=must(example());Runner r(k,1,Mode::Coop);CHECK(r.digest()==digestHex(k)&&r.job().restrictions.size()==k.restrictions.size());}
    // The glue's run start for that job: the stored digest, its version and id.
    mod::jobaction::Facts f;f.limit=Tier::Boss;mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(json::parse(stored).dump(),"race",f,&why));
    mod::jobclient::Reporter rep(g.runner()->job().id,g.runner()->job().version,g.runner()->digest(),"race",0);
    auto q=rep.next(0);CHECK(q&&q->body=="{\"id\":\"000000000001\",\"version\":1,\"digest\":\""+want+"\",\"mode\":\"race\",\"team\":0}");
}

// The caption on the common telop (live jb7: shown four times a second with no hide, the game's telop queue grew while its
// HUD task walked it and the game read a freed record): hidden before every show once one is up, at most one show a
// second, only on a change, never again unchanged; another caption's telop is never touched.
static void caption(){
    mod::jobrunner::Caption c;size_t shows=0,hides=0,bare=0;bool up=false;
    for(uint64_t ms=0;ms<=10000;ms+=100){
        auto s=c.tick("Job - 0:"+std::to_string(ms/100),false,ms);   // a new text every tick
        if(s.hide){++hides;up=false;}
        if(s.show){if(up)++bare;++shows;up=true;}}
    CHECK(shows>=10&&shows<=11&&bare==0&&hides==shows-1);
    for(uint64_t ms=20000;ms<40000;ms+=100)CHECK(!c.tick("same",false,ms).show||ms==20000);
    CHECK(!c.tick("same",false,50000).show);                       // unchanged: never shown again
    auto b=c.tick("other",true,60000);CHECK(!b.show&&!b.hide&&!c.up());   // another caption has the telop
    auto s=c.tick("other",false,60100);CHECK(s.show&&!s.hide);       // ours was gone: no hide of theirs
    auto e=c.tick("",false,60200);CHECK(e.hide&&!e.show&&!c.up());
    CHECK(!c.tick("",false,60300).hide);
    // The job's caption and Strandbox's share the telop: the editor's show hides the job's first; the job's caption,
    // taken over, does not hide the editor's; the job's show after the editor hid needs no second hide.
    using W=mod::jobrunner::Telop::Who;mod::jobrunner::Telop t;
    CHECK(!t.show(W::Job)&&t.show(W::Editor)&&!t.hide(W::Job)&&t.owner()==W::Editor);
    CHECK(t.hide(W::Editor)&&!t.show(W::Job)&&t.hide(W::Job)&&t.owner()==W::None);
}
// Traps in a convoy (jobrunner.h "Traps in a convoy"): two glues passing their signals as the relay would. Ann sets off
// a catcher boss trap and a MULE trap near the start, where Bob waits: her game posts both; his posts its own MULEs at the
// same place (once) and no second catcher fight, only a cleanup for the copy he shows as a visitor. A MULE trap 500 m
// from Bob is not made in his game. When the stage ends both clean up their part.
// A spawn set off while Bob was far: his copy comes once he is near, one time, with what is left of its wait; not when it is over by then.
static void lateTraps(){
    using namespace mod::jobaction;using mod::jobrunner::Glue;namespace bc=ds::broadcast;
    for(const bool over:{false,true}){
    const std::string text=replaceOnce(replaceOnce(replaceOnce(replaceOnce(example(),"\"must_follow\":true","\"must_follow\":false"),"\"countdown\":false","\"countdown\":true"),"\"format\":1","\"format\":2"),"{\"message\":\"Something is coming.\"}","{\"spawn\":{\"kind\":\"mule\",\"count\":3,\"at\":[150,10,0],\"options\":{\"wait\":120}}}");
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;Glue a(1),b(2);std::string why;CHECK(a.load(text,"coop",f,&why)&&b.load(text,"coop",f,&why));
    std::vector<std::string> pb;uint64_t ms=1000;bool cleared=false;
    auto relay=[&](Glue& from,uint64_t id,Glue& to){for(auto& x:from.signals()){if(x.kind==bc::SignalKind::RaceStart){for(Glue* g:{&from,&to})g->signal({id,"",bc::SignalKind::RaceGo,x.serial,x.target},ms);}else to.signal({id,"",x.kind,x.serial,x.target},ms);}from.sent(from.signals().size());};
    auto sample=[&](double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    auto tick=[&](double ax,double bx){ms+=100;auto sa=sample(ax);if(cleared)sa.spawns[0].cleared=true;a.tick(sa,f,ms);b.tick(sample(bx),f,ms);a.takePosts();for(auto& p:b.takePosts())pb.push_back(p.text);relay(a,1,b);relay(b,2,a);};
    auto spawns=[&]{size_t n=0;for(auto& p:pb)n+=p.rfind("spawn mule",0)==0;return n;};
    for(int i=0;i<30;++i)tick(0,0);
    CHECK(a.go(ms,true).empty());for(int i=0;i<60;++i)tick(0,0);
    for(double x=0;x>=-400;x-=0.6)tick(0,x);                       // Bob walks the other way
    for(double x=0;x<=140;x+=0.6)tick(x,-400);                     // Ann sets it off
    CHECK(spawns()==0);
    if(over){a.spawnResult("spawn","");cleared=true;}for(int i=0;i<300;++i)tick(140,-400);
    for(double x=-400;x<=0;x+=0.6)tick(140,x);
    CHECK(spawns()==(over?0u:1u));if(!over)for(auto& p:pb)if(p.rfind("spawn mule",0)==0)CHECK(p.find(" wait=")!=std::string::npos&&p.find("wait=120")==std::string::npos);
    for(int i=0;i<50;++i)tick(140,0);
    CHECK(spawns()==(over?0u:1u));}
}
// A run under way joined: Cid is told what Ann and Bob did before, his clock is theirs, the enemies already set off come to him, and in a
// team match he goes to the smaller side while nobody else changes his. With nobody left in it he is told so.
static void joinedLate(){
    using namespace mod::jobaction;using mod::jobrunner::Glue;namespace bc=ds::broadcast;Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;
    struct Net {std::vector<std::unique_ptr<Glue>> g;uint64_t ms=1000;std::vector<double> x;std::vector<std::vector<std::string>> posts,lines;const Facts& f;std::vector<uint32_t> team;
        void add(const std::string& text,const char* mode,double at){std::string why;g.push_back(std::make_unique<Glue>(g.size()+1));CHECK(g.back()->load(text,mode,f,&why));x.push_back(at);posts.emplace_back();lines.emplace_back();team.push_back(0);}
        void tick(){ms+=100;for(size_t i=0;i<g.size();++i){Sample s;s.ms=ms;s.at={x[i],10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;g[i]->tick(s,f,ms);for(auto& p:g[i]->takePosts())posts[i].push_back(p.text);for(auto& l:g[i]->takeLines())lines[i].push_back(l);}
            // The relay: a start to all at the start, a join naming a convoy makes a member, a member's signals to the others of it.
            for(size_t i=0;i<g.size();++i){auto out=g[i]->signals();g[i]->sent(out.size());for(auto& k:out){const auto t=bc::jobTeam(k.target);if(k.kind==bc::SignalKind::JobJoin&&t)team[i]=t;
                for(size_t j=0;j<g.size();++j){if(k.kind==bc::SignalKind::RaceStart){if(x[j]<5)g[j]->signal({i+1,"",bc::SignalKind::RaceGo,k.serial,k.target},ms);}else if(j!=i&&(!t||team[j]==t))g[j]->signal({i+1,"P"+std::to_string(i+1),k.kind,k.serial,k.target},ms);}}}}
        void run(int n){while(n--)tick();}
        void walk(size_t i,double to){while(std::fabs(x[i]-to)>.6){x[i]+=x[i]<to?.6:-.6;tick();}}};
    const std::string coop=replaceOnce(replaceOnce(replaceOnce(replaceOnce(example(),"\"must_follow\":true","\"must_follow\":false"),"\"countdown\":false","\"countdown\":true"),"\"format\":1","\"format\":2"),"{\"message\":\"Something is coming.\"}","{\"spawn\":{\"kind\":\"mule\",\"count\":3,\"at\":[150,10,0]}}");
    {Net n{{},1000,{},{},{},f,{}};n.add(coop,"coop",0);n.add(coop,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);const uint64_t began=n.ms-1000;n.walk(0,140);n.run(20);
     CHECK(n.g[0]->runner()->joinable()&&n.g[0]->runner()->convoy().reached(0,1));
     n.add(coop,"coop",0);n.run(30);CHECK(!n.g[2]->join(0,began,n.ms).empty()&&n.g[2]->join(n.g[0]->runner()->team(),began,n.ms).empty());n.run(200);
     {const auto& r=*n.g[2]->runner();CHECK(r.state()==State::Running&&r.isLate()&&r.convoy().reached(0,1)&&r.convoy().active().size()==3&&n.g[0]->runner()->convoy().active().count(3)==1&&n.g[1]->runner()->convoy().active().count(3)==1);
     const auto apart=std::llabs(int64_t(r.elapsed())-int64_t(n.g[0]->runner()->elapsed()));CHECK(apart<1500);}
     unsigned mules=0;for(auto& p:n.posts[2])mules+=p.rfind("spawn mule 3",0)==0;CHECK(mules==1);unsigned told=0;for(auto& l:n.lines[0])told+=l=="P3 joins.";CHECK(told==1);
     n.run(200);mules=0;for(auto& p:n.posts[2])mules+=p.rfind("spawn mule 3",0)==0;CHECK(mules==1);
     // He leaves and comes back: he is in it again, with what happened, and his new events count.
     n.g[2]->abandon("gone",n.ms);n.run(10);CHECK(!n.g[0]->runner()->convoy().active().count(3));std::string why;CHECK(n.g[2]->load(coop,"coop",f,&why));n.x[2]=0;n.team[2]=0;n.run(30);
     CHECK(n.g[2]->join(n.g[0]->runner()->team(),began,n.ms).empty());n.run(200);CHECK(n.g[0]->runner()->convoy().active().count(3)==1&&n.g[1]->runner()->convoy().active().count(3)==1&&n.g[2]->runner()->convoy().reached(0,1)&&n.g[2]->runner()->convoy().active().size()==3);
     n.walk(0,201);n.run(20);CHECK(n.g[2]->runner()->stage()==1);}                                                                                                                             // the stage ends for him too
    // What only the host's game makes is not made in his: he knows whoever began it by the number of the team. Ann, back in what she began, is its host again.
    {const auto only=replaceOnce(coop,"\"count\":3,","\"count\":3,\"options\":{\"games\":\"host\"},");Net n{{},1000,{},{},{},f,{}};n.add(only,"coop",0);n.add(only,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);const uint64_t began=n.ms-1000;const auto team=n.g[0]->runner()->team();
     n.add(only,"coop",0);n.run(30);CHECK(n.g[2]->join(team,began,n.ms).empty()&&!n.g[2]->mayHost());n.run(200);CHECK(n.g[2]->runner()->state()==State::Running&&n.g[2]->host()==1&&!n.g[2]->mayHost()&&!n.g[1]->mayHost()&&n.g[0]->mayHost());
     n.walk(1,140);n.run(20);auto mules=[&](size_t i){unsigned m=0;for(auto& p:n.posts[i])m+=p.rfind("spawn mule 3",0)==0;return m;};CHECK(mules(0)==1&&mules(1)==0&&mules(2)==0);
     n.g[0]->abandon("gone",n.ms);n.run(10);std::string why;CHECK(n.g[0]->load(only,"coop",f,&why));n.team[0]=0;n.run(30);CHECK(n.g[0]->join(team,began,n.ms).empty());n.run(100);CHECK(n.g[0]->runner()->state()==State::Running&&n.g[0]->mayHost()&&n.g[2]->host()==1);}
    // Whoever is nearest gets them: her alone who stands there; of two who stand together one; and when each could think the other is nearer, both rather than nobody.
    {const auto one=replaceOnce(coop,"\"count\":3,","\"count\":3,\"options\":{\"games\":\"nearest\"},");const auto of=[&](double first,double second,double firstSeen,double secondSeen){
        Net n{{},1000,{},{},{},f,{}};n.add(one,"coop",0);n.add(one,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);n.g[0]->others({{2,{secondSeen,10,0}}});n.g[1]->others({{1,{firstSeen,10,0}}});n.x[0]=first;n.x[1]=second;n.run(20);
        std::pair<unsigned,unsigned> m{};for(auto& p:n.posts[0])m.first+=p.rfind("spawn mule 3",0)==0;for(auto& p:n.posts[1])m.second+=p.rfind("spawn mule 3",0)==0;return m;};
     using P=std::pair<unsigned,unsigned>;const auto a=of(0,140,0,140),b=of(140,60,140,60),c=of(140,140,140,140),d=of(140,142.5,139.5,143),e=of(140,141.5,140,142.5);CHECK(a==P(0,1)&&b==P(1,0)&&c==P(1,0)&&d==P(1,1)&&e==P(1,0));
     // One who gave up stands nearer: they are not his any more. In a race it is his who met it, wherever the others are.
     const auto met=[&](const char* mode,bool leaves){Net n{{},1000,{},{},{},f,{}};n.add(one,mode,0);n.add(one,mode,0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);n.g[0]->others({{2,{148,10,0}}});if(leaves)n.g[1]->abandon("gone",n.ms);n.run(10);n.walk(0,140);n.run(20);
        unsigned m=0;for(auto& p:n.posts[0])m+=p.rfind("spawn mule 3",0)==0;return m;};CHECK(met("coop",false)==0&&met("coop",true)==1&&met("race",false)==1);}
    // A boss that says nothing is everybody's: made in each game near, and for who joins late. In a race it is his alone who met it.
    {const auto boss=replaceOnce(coop,"\"kind\":\"mule\",\"count\":3,","\"kind\":\"octopus\",\"count\":1,");const auto made=[](const Net& n,size_t i){unsigned m=0;for(auto& p:n.posts[i])m+=p.rfind("spawn octopus 1",0)==0;return m;};
     auto arenas=f;arenas.arenaBosses=true;Net n{{},1000,{},{},{},arenas,{}};n.add(boss,"coop",0);n.add(boss,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);const uint64_t began=n.ms-1000;n.walk(0,140);n.run(20);CHECK(made(n,0)==1&&made(n,1)==1);
     n.add(boss,"coop",0);n.run(30);CHECK(n.g[2]->join(n.g[0]->runner()->team(),began,n.ms).empty());n.run(200);CHECK(made(n,2)==1);
     Action a;a.kind=ActionKind::Spawn;a.spawn="octopus";CHECK(everyones(a,Mode::Coop).options.get("games")=="all"&&!everyones(a,Mode::Race).options.has("games")&&!everyones(a,Mode::Hostile).options.has("games"));
     mod::trapopts::put(a.options,"games","host");CHECK(everyones(a,Mode::Coop).options.get("games")=="host");a.options=decltype(a.options)();a.spawn="mule";CHECK(!everyones(a,Mode::Coop).options.has("games"));}
    // Enemies that came to Ann (near) are hers for him who joins late too: beside her, not around him, and only once he knows where she is.
    {const auto near=replaceOnce(replaceOnce(coop,"\"count\":3,","\"count\":3,\"options\":{\"near\":0},"),"\"format\":2","\"format\":3");
     Net n{{},1000,{},{},{},f,{}};n.add(near,"coop",0);n.add(near,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);const uint64_t began=n.ms-1000;n.walk(0,140);n.run(20);
     n.add(near,"coop",0);n.run(30);CHECK(n.g[2]->join(n.g[0]->runner()->team(),began,n.ms).empty());n.run(200);auto mules=[&]{unsigned m=0;for(auto& p:n.posts[2])m+=p.rfind("spawn mule 3",0)==0;return m;};CHECK(mules()==0);
     n.g[2]->others({{1,{140,10,0}}});n.run(5);bool there=false;for(auto& p:n.posts[2])there|=p.rfind("spawn mule 3 140 0",0)==0;CHECK(mules()==1&&there);}
    // Nothing to go to: ahead is the way who set it off walks, in every game.
    {Job k=must(replaceOnce(replaceOnce(coop,"\"count\":3,","\"count\":3,\"options\":{\"near\":50},"),"\"format\":2","\"format\":3"));k.stages={k.stages[0]};k.stages[0].objectives={Objective{}};k.stages[0].objectives[0].kind=ObjectiveKind::Survive;k.stages[0].objectives[0].seconds=900;k.finish.reset();k.line.reset();
     for(auto& t:k.triggers)for(auto& a:t.actions)if(a.kind==ActionKind::Spawn){t.when=When();t.when.kind=WhenKind::After;t.when.seconds=20;}
     Net n{{},1000,{},{},{},f,{}};const auto text=canonical(k);n.add(text,"coop",0);n.add(text,"coop",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);
     while(n.ms<1000000&&n.posts[0].empty()){n.x[0]-=.5;n.x[1]+=.3;n.g[1]->others({{1,{n.x[0],10,0}}});n.g[0]->others({{2,{n.x[1],10,0}}});n.tick();}n.run(3);
     double a=0,b=0,z=9;CHECK(!n.posts[0].empty()&&std::sscanf(n.posts[0][0].c_str(),"spawn mule 3 %lf %lf",&a,&z)==2&&std::fabs(a-(n.x[0]-50))<2&&std::fabs(z)<.1);
     CHECK(!n.posts[1].empty()&&std::sscanf(n.posts[1][0].c_str(),"spawn mule 3 %lf",&b)==1&&(std::fabs(b-a)<2||std::fabs(b-(n.x[1]+50))<2));}
    {const std::string match=R"({"format":4,"name":"Hill","modes":["race"],"team":{"min":1,"max":8},"start":{"at":[0,10,0],"radius":10,"countdown":true},"areas":[{"id":"a1","circle":{"at":[100,10,0],"radius":12},"capture":true}],"stages":[{"id":"s1","objectives":[{"points":{"to":400,"seconds":600,"teams":2}}]}]})";
     Net n{{},1000,{},{},{},f,{}};for(int i=0;i<3;++i)n.add(match,"race",0);n.run(30);CHECK(n.g[0]->go(n.ms,true).empty());n.run(60);const uint64_t began=n.ms-1000;n.walk(0,100);n.run(100);
     std::array<unsigned,3> was{};for(unsigned i=0;i<3;++i)was[i]=n.g[0]->runner()->side(i+1);CHECK(was==(std::array<unsigned,3>{0,1,0}));
     n.add(match,"race",0);n.run(30);CHECK(n.g[3]->join(n.g[0]->runner()->team(),began,n.ms).empty());n.run(150);
     for(auto& g:n.g){for(unsigned i=0;i<3;++i)CHECK(g->runner()->side(i+1)==was[i]);CHECK(g->runner()->side(4)==1);}CHECK(n.g[3]->runner()->field().points(1)>0&&n.g[3]->runner()->pointsRival()==n.g[0]->runner()->pointsMine());}
    {Net n{{},1000,{},{},{},f,{}};n.add(coop,"coop",0);n.run(30);CHECK(n.g[0]->join(77,500,n.ms).empty());n.run(200);CHECK(n.g[0]->runner()->state()==State::Abandoned);}
}
static void convoyTraps(){
    using namespace mod::jobaction;using mod::jobrunner::Glue;namespace bc=ds::broadcast;
    std::string text=replaceOnce(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"),"{\"message\":\"Something is coming.\"}",
        "{\"boss_trap\":{\"boss\":\"octopus\",\"at\":[150,10,0]}},{\"mule_trap\":{\"count\":2,\"at\":[160,10,0]}}");
    text=replaceOnce(text,"\"triggers\":[","\"triggers\":[{\"id\":\"t9\",\"when\":{\"checkpoint\":\"c1\"},\"do\":[{\"mule_trap\":{\"count\":1,\"at\":[500,10,0]}}]},");
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;
    Glue a(1),b(2);std::string why;CHECK(a.load(text,"coop",f,&why)&&b.load(text,"coop",f,&why));
    std::vector<mod::jobrunner::Post> pa,pb;uint64_t ms=1000;
    auto relay=[&](Glue& from,uint64_t id,Glue& to){
        for(auto& x:from.signals()){
            if(x.kind==bc::SignalKind::RaceStart){for(Glue* g:{&from,&to})g->signal({id,"",bc::SignalKind::RaceGo,x.serial,x.target},ms);}
            else to.signal({id,"",x.kind,x.serial,x.target},ms);}
        from.sent(from.signals().size());};
    auto sample=[&](double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    auto tick=[&](double ax,double bx){ms+=100;a.tick(sample(ax),f,ms);b.tick(sample(bx),f,ms);
        for(auto& p:a.takePosts()){pa.push_back(p);}
        for(auto& p:b.takePosts()){pb.push_back(p);}
        relay(a,1,b);relay(b,2,a);};
    auto count=[](const std::vector<mod::jobrunner::Post>& v,const std::string& x,bool visit=false){size_t n=0;for(auto& p:v)if(p.text.rfind(x,0)==0&&p.visit==visit)++n;return n;};
    for(int i=0;i<30;++i){tick(0,0);}
    CHECK(a.go(ms,true).empty());
    for(int i=0;i<60;++i){tick(0,0);}
    CHECK(a.runner()->state()==State::Running&&b.runner()->state()==State::Running&&a.runner()->team()==b.runner()->team());
    for(double x=0;x<=140;x+=0.6){tick(x,0);}   // Ann: c1 (t9, far from Bob), then a1 (t1)
    for(int i=0;i<5;++i){tick(140,0);}
    CHECK(count(pa,"catcherat 150 0 10 0")==1&&count(pa,"mulereinforce 2 160 0 10")==1&&count(pa,"mulereinforce 1 500 0 10")==1);
    CHECK(count(pb,"mulereinforce 2 160 0 10")==1);    // Bob's own MULEs at the trap's place
    CHECK(count(pb,"catcherat")==0);                   // no second catcher fight: Ann's, joined as a visitor
    CHECK(count(pb,"mulereinforce 1 ")==0);            // 500 m from Bob: not made in his game
    CHECK(a.trapsOpen()==3&&b.trapsOpen()==2);
    for(double x=140;x<=201;x+=0.6){tick(x,0);}   // Ann reaches the Pass: the stage ends for both
    for(int i=0;i<5;++i){tick(201,0);}
    CHECK(a.runner()->stage()==1&&b.runner()->stage()==1);
    CHECK(count(pa,"catcherat_end 101")==1&&count(pa,"mulerelease 0")==2&&a.trapsOpen()==0);
    CHECK(count(pb,"catcherat_end 101",true)==1&&count(pb,"catcherat_end 101")==0&&count(pb,"mulerelease 0")==1&&b.trapsOpen()==0);
}

// Co-op traps (trapsync, format 3): two games in one convoy. games picks which games make a spawn trap (all: each its
// own copy at the same place, bosses too; trigger; host: the convoy's starter; player: by name); a boss member's life
// read in one game lowers the other's copy (TrapLife -> traplife K M P); beaten in one game counts as cleared once for
// both and the other's copy is given back; given back by its lifetime in one game, the other's goes too; none of these
// events is reported to the server.
static void coopTraps(){
    using namespace mod::jobaction;using mod::jobrunner::Glue;namespace bc=ds::broadcast;
    auto job=[&](const std::string& opts){
        std::string t=replaceOnce(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"),"{\"message\":\"Something is coming.\"}",
            "{\"spawn\":{\"kind\":\"titan\",\"count\":1,\"at\":[150,10,0],\"options\":"+opts+"}}");
        return replaceOnce(t,"\"format\":1","\"format\":3");};
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;f.arenaBosses=true;
    struct Two {Glue a{1},b{2};std::vector<std::string> pa,pb,la,lb,ga,gb;uint64_t ms=1000;std::map<unsigned,unsigned> ea,eb;std::vector<mod::jobrunner::SignalOut> sa;};   // ea, eb: JobEvents sent by kind; sa: Ann's
    auto run=[&](Two& w,const std::string& opts){
        std::string why;w.a.selfName("Ann");w.b.selfName("Bob");CHECK(w.a.load(job(opts),"coop",f,&why)&&w.b.load(job(opts),"coop",f,&why));};
    auto relay=[](Two& w,Glue& from,uint64_t id,Glue& to){
        for(auto& x:from.signals()){
            if(x.kind==bc::SignalKind::JobEvent){++(id==1?w.ea:w.eb)[bc::jobField(x.target)];if(id==1)w.sa.push_back(x);}
            if(x.kind==bc::SignalKind::RaceStart){for(Glue* g:{&from,&to})g->signal({id,"",bc::SignalKind::RaceGo,x.serial,x.target},w.ms);}
            else to.signal({id,"",x.kind,x.serial,x.target},w.ms);}
        from.sent(from.signals().size());};
    auto tick=[&](Two& w,double ax,double bx,const Sample::SpawnSeen* sa=nullptr,const Sample::SpawnSeen* sb=nullptr){
        w.ms+=100;
        auto sample=[&](double x,const Sample::SpawnSeen* t){Sample s;s.ms=w.ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;if(t)s.spawns[0]=*t;return s;};
        w.a.tick(sample(ax,sa),f,w.ms);w.b.tick(sample(bx,sb),f,w.ms);
        for(auto& p:w.a.takePosts())w.pa.push_back(p.text);for(auto& p:w.b.takePosts())w.pb.push_back(p.text);
        for(auto& l:w.a.takeLines())w.la.push_back(l);for(auto& l:w.b.takeLines())w.lb.push_back(l);
        for(auto& l:w.a.takeLog())w.ga.push_back(l);for(auto& l:w.b.takeLog())w.gb.push_back(l);
        relay(w,w.a,1,w.b);relay(w,w.b,2,w.a);};
    auto start=[&](Two& w){for(int i=0;i<30;++i)tick(w,0,0);CHECK(w.a.go(w.ms,true).empty());for(int i=0;i<60;++i)tick(w,0,0);
        CHECK(w.a.runner()->state()==State::Running&&w.b.runner()->state()==State::Running&&w.a.host()==1&&w.b.host()==1);
        for(double x=0;x<=140;x+=0.6)tick(w,x,0);for(int i=0;i<5;++i)tick(w,140,0);};
    auto has=[](const std::vector<std::string>& v,const std::string& x){size_t n=0;for(auto& l:v)n+=l.find(x)!=std::string::npos;return n;};
    auto key=[](const std::vector<std::string>& v){for(auto& l:v)if(l.rfind("spawn titan",0)==0)return l.substr(l.find(" tag ")+5,l.find(' ',l.find(" tag ")+5)-l.find(" tag ")-5);return std::string();};
    // pick: of several one comes, in both games the same, not always the same one; the document keeps it and refuses what makes no sense.
    {const std::string three="{\"spawn\":{\"kind\":\"mule\",\"count\":1,\"at\":[150,10,0]}},{\"spawn\":{\"kind\":\"soldier\",\"count\":2,\"at\":[150,10,5]}},{\"spawn\":{\"kind\":\"demens\",\"count\":3,\"at\":[150,10,9]}},{\"message\":\"There\"}";
     std::string t=replaceOnce(replaceOnce(example(),"\"countdown\":false","\"countdown\":true"),"{\"message\":\"Something is coming.\"}",three);t=replaceOnce(t,"\"format\":1","\"format\":3");
     const auto do1=t.rfind("\"do\":[",t.find(three));CHECK(do1!=std::string::npos);const std::string p=t.substr(0,do1)+"\"pick\":true,"+t.substr(do1);
     const Job k=must(p);unsigned at=99;for(unsigned i=0;i<k.triggers.size();++i)if(k.triggers[i].pick)at=i;CHECK(at!=99&&canonical(must(canonical(k)))==canonical(k)&&canonical(k).find("\"pick\":true")!=std::string::npos&&canonical(must(t)).find("pick")==std::string::npos);
     CHECK(refusal(replaceOnce(p,"\"once\":true,\"pick\":true,","\"once\":false,\"every\":30,\"pick\":true,")).find("pick is for once")!=std::string::npos&&refusal(replaceOnce(p,three,"{\"message\":\"a\"},{\"spawn\":{\"kind\":\"mule\",\"count\":1,\"at\":[150,10,0]}}")).find("pick needs two")!=std::string::npos);
     CHECK(triggerOf(triggerArg(499,8))==499&&pickOf(triggerArg(499,8))==8&&pickOf(triggerArg(499,0))==0);
     // More of them the more play: as whoever set it off counted, the same in both games; a boss gets more life instead. Alone it is as written.
     {const std::string many=replaceOnce(t,three,"{\"spawn\":{\"kind\":\"mule\",\"count\":3,\"at\":[150,10,0],\"options\":{\"crowd\":50}}}");const Job q=must(many);CHECK(grows(q)&&!grows(must(t))&&formatOf(q)==Format&&canonical(must(canonical(q)))==canonical(q)&&canonical(q).find("\"crowd\":50")!=std::string::npos);
      Two w;std::string why;w.a.selfName("Ann");w.b.selfName("Bob");CHECK(w.a.load(many,"coop",f,&why)&&w.b.load(many,"coop",f,&why));start(w);for(int i=0;i<5;++i)tick(w,140,60);
      CHECK(has(w.ga,"spawn mule 5 ")==1&&has(w.gb,"spawn mule 5 ")==1&&has(w.ga,"crowd")==0);
      {   // What each sends takes a second to the other, and there is something to call as soon as they begin: both call as many.
          std::string near=replaceOnce(many,"\"when\":{\"enter\"","\"when\":{\"near\"");const auto from=near.find("\"near\":");near.replace(from,near.find('}',from)-from,"\"near\":300");const Job e=must(near);
          Runner a(e,1,Mode::Coop),b(e,2,Mode::Coop);std::vector<std::pair<uint64_t,TeamEvent>> toA,toB;std::vector<unsigned> ca,cb;uint64_t ms=1000;
          for(int i=0;i<80;++i){ms+=100;Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at=e.start.at;if(i==5){CHECK(a.hold(ms+500,7)&&b.hold(ms+500,7));}
              Out oa,ob;a.feed(s,oa);b.feed(s,ob);for(auto& x:oa.send)toB.push_back({ms+1000,x});for(auto& x:ob.send)toA.push_back({ms+1000,x});
              for(auto& [at,x]:toA)if(at==ms)a.remote(x,oa);
              for(auto& [at,x]:toB)if(at==ms)b.remote(x,ob);
              for(auto& x:oa.actions)if(x.action.kind==ActionKind::Spawn)ca.push_back(x.action.count);
              for(auto& x:ob.actions)if(x.action.kind==ActionKind::Spawn)cb.push_back(x.action.count);}
          CHECK(a.state()==State::Running&&ca==std::vector<unsigned>{5}&&cb==ca);}
      Action boss;boss.kind=ActionKind::Spawn;boss.spawn="titan";boss.count=1;mod::trapopts::put(boss.options,"crowd","50");CHECK(crowded(boss,1).options.number("life",100)==100&&crowded(boss,3).options.number("life",100)==200&&crowded(boss,3).count==1&&!crowded(boss,1).options.has("crowd")&&crowded(boss,100).options.number("life",100)==1000);
      Action mules=boss;mules.spawn="mule";mules.count=4;CHECK(crowded(mules,2).count==6&&crowded(mules,1).count==4&&crowded(mules,4000).count<=mod::spawnkinds::find("mule")->limit);}
     // A song for whoever comes, and one for the whole convoy.
     {std::string sky=replaceOnce(p,three,"{\"song\":21}");sky=replaceOnce(sky,"\"pick\":true,","");const Job q=must(sky);CHECK(canonical(q).find("{\"song\":21,\"where\":\"self\"}")!=std::string::npos&&canonical(must(canonical(q)))==canonical(q)&&actionName(ActionKind::Song)==std::string("song"));
      for(const bool all:{false,true}){Two w;std::string why;w.a.selfName("Ann");w.b.selfName("Bob");const auto x=all?replaceOnce(sky,"{\"song\":21}","{\"song\":21,\"where\":\"team\"}"):sky;CHECK(w.a.load(x,"coop",f,&why)&&w.b.load(x,"coop",f,&why));start(w);for(int i=0;i<5;++i)tick(w,140,60);
        const auto a=w.a.takeSong(),b=w.b.takeSong();CHECK(a&&*a==21&&bool(b)==all&&(!all||*b==21)&&!w.a.takeSong());}}
     // A piece of scenery that shines, in a colour a later version may have; nothing else can.
     {const std::string ruin="\"objects\":[{\"id\":\"ruin\",\"asset\":\"scenery:ruin_buld_p005\",\"at\":[5,0,3],\"yaw\":45,\"shine\":\"red\"}],\"stages\":";const std::string lit=replaceOnce(t,"\"stages\":",ruin);const Job q=must(lit);
      CHECK(q.objects.size()==4&&q.objects[0].shine=="red"&&lights(q)&&formatOf(q)==FormatStory&&canonical(must(canonical(q)))==canonical(q)&&canonical(q).find("\"yaw\":45,\"shine\":\"red\"}")!=std::string::npos);
      CHECK(must(replaceOnce(lit,"\"red\"","\"a-colour-to-come\"")).objects[0].shine=="a-colour-to-come"&&!refusal(replaceOnce(lit,"\"red\"","\"Bright red\"")).empty()&&!refusal(replaceOnce(lit,"\"red\"","7")).empty()&&!refusal(replaceOnce(lit,"scenery:ruin_buld_p005","shelter")).empty());}
     // A single mesh of the game's at another size: only what nothing touches, and at most 100 m.
     {const std::string one="\"objects\":[{\"id\":\"ruin\",\"asset\":\"scenery:figure_amelie\",\"at\":[5,0,3],\"yaw\":45,\"size\":900}],\"stages\":";const std::string big=replaceOnce(t,"\"stages\":",one);const Job q=must(big);
      CHECK(q.objects[0].size==900&&formatOf(q)==FormatStory&&canonical(must(canonical(q)))==canonical(q)&&canonical(q).find("\"yaw\":45,\"size\":900}")!=std::string::npos&&canonical(must(replaceOnce(big,",\"size\":900",",\"size\":100"))).find("size")==std::string::npos);
      CHECK(!refusal(replaceOnce(big,"figure_amelie","ruin_buld_p005")).empty()&&!refusal(replaceOnce(big,"\"size\":900","\"size\":4")).empty()&&!refusal(replaceOnce(big,"figure_amelie","helicopter")).empty()&&!refusal(replaceOnce(big,"\"size\":900","\"size\":\"big\"")).empty());}
     // A light: for whoever comes, or for all of them; a job with one is of the newest format, and it says how long the change takes.
     {std::string dark=replaceOnce(p,three,"{\"light\":{\"to\":\"night\"}}");dark=replaceOnce(dark,"\"pick\":true,","");const Job q=must(dark);
      CHECK(canonical(q).find("{\"light\":{\"to\":\"night\",\"seconds\":4},\"where\":\"self\"}")!=std::string::npos&&canonical(must(canonical(q)))==canonical(q)&&formatOf(q)==FormatStory&&lights(q)&&actionName(ActionKind::Light)==std::string("light"));
      for(const char* bad:{"{\"light\":\"night\"}","{\"light\":{\"seconds\":4}}","{\"light\":{\"to\":\"night\",\"seconds\":121}}","{\"light\":{\"to\":\"Night fall\"}}","{\"light\":{\"to\":\"night\",\"at\":[0,0,0]}}"})CHECK(!refusal(replaceOnce(dark,"{\"light\":{\"to\":\"night\"}}",bad)).empty());
      for(const bool all:{false,true}){Two w;std::string why;w.a.selfName("Ann");w.b.selfName("Bob");const auto x=all?replaceOnce(dark,"{\"light\":{\"to\":\"night\"}}","{\"light\":{\"to\":\"night\",\"seconds\":9},\"where\":\"team\"}"):dark;CHECK(w.a.load(x,"coop",f,&why)&&w.b.load(x,"coop",f,&why));start(w);for(int i=0;i<5;++i)tick(w,140,60);
        const auto a=w.a.takeLight(),b=w.b.takeLight();CHECK(a&&a->to=="night"&&a->seconds==(all?9u:4u)&&bool(b)==all&&(!all||b->to=="night")&&!w.a.takeLight());}}
     // A piece of scenery that moves, all the time or when it is told; a trigger tells it in everyone's game, in a convoy and in a race.
     {const std::string bar="\"objects\":[{\"id\":\"bar\",\"asset\":\"scenery:mnmd_beam_b009_c005\",\"at\":[5,0,3],\"yaw\":45,\"moves\":{\"as\":\"slide\",\"on\":80,\"up\":-30,\"seconds\":5,\"wait\":2}}],\"stages\":";
      const std::string all=replaceOnce(t,"\"stages\":",bar);const Job q=must(all);const auto& m=q.objects[0].moves;
      CHECK(moving(q)&&formatOf(q)==FormatStory&&m.as=="slide"&&m.on==80&&m.side==0&&m.up==-30&&m.seconds==5&&m.wait==2&&m.after==0&&!m.told&&canonical(must(canonical(q)))==canonical(q)&&canonical(q).find("\"moves\":{\"as\":\"slide\",\"on\":80,\"up\":-30,\"seconds\":5,\"wait\":2}}")!=std::string::npos);
      auto with=[&](const std::string& how){return replaceOnce(all,"{\"as\":\"slide\",\"on\":80,\"up\":-30,\"seconds\":5,\"wait\":2}",how);};
      for(const char* good:{"{\"as\":\"door\",\"seconds\":2}","{\"as\":\"door\",\"turn\":-110,\"far\":true,\"seconds\":2}","{\"as\":\"bridge\",\"far\":true,\"seconds\":600,\"wait\":600,\"after\":600}","{\"as\":\"round\",\"on\":200,\"turn\":-360,\"seconds\":9}","{\"as\":\"mill\",\"seconds\":9}","{\"as\":\"round\",\"seconds\":9,\"wait\":20}","{\"as\":\"wheel\",\"turn\":90,\"seconds\":1}"}){
        const Job g=must(with(good));CHECK(canonical(g).find(std::string("\"moves\":")+good)!=std::string::npos&&canonical(must(canonical(g)))==canonical(g));}
      CHECK(must(with("{\"as\":\"door\",\"seconds\":2}")).objects[0].moves.turn==90&&canonical(must(with("{\"as\":\"door\",\"turn\":90,\"seconds\":2}"))).find("\"turn\"")==std::string::npos);
      for(const char* bad:{"\"slide\"","{\"as\":\"slide\"}","{\"seconds\":5}","{\"as\":\"spiral\",\"seconds\":5}","{\"as\":\"slide\",\"on\":2001,\"seconds\":5}","{\"as\":\"slide\",\"on\":1.5,\"seconds\":5}","{\"as\":\"slide\",\"seconds\":0}","{\"as\":\"slide\",\"seconds\":5,\"far\":true}","{\"as\":\"door\",\"on\":10,\"seconds\":5}",
          "{\"as\":\"door\",\"turn\":0,\"seconds\":5}","{\"as\":\"round\",\"on\":-10,\"seconds\":5}","{\"as\":\"mill\",\"on\":10,\"seconds\":5}","{\"as\":\"round\",\"seconds\":5,\"told\":true}","{\"as\":\"slide\",\"seconds\":5,\"speed\":3}"})CHECK(!refusal(with(bad)).empty());
      CHECK(!swift(q)&&swift(must(with("{\"as\":\"round\",\"seconds\":2}")))&&!swift(must(with("{\"as\":\"round\",\"seconds\":9}"))));
      // Along one of the job's routes: what older builds do not know, so the job says the newest format; without the route it goes nowhere.
      {const std::string way=line300();const auto on=[&](const std::string& how){return replaceOnce(with(how),"\"objects\":","\"paths\":[{\"id\":\"r1\",\"points\":\""+way+"\",\"mode\":\"pingpong\"}],\"objects\":");};
       const Job g=must(on("{\"as\":\"route\",\"path\":\"r1\",\"pace\":70,\"level\":true,\"wait\":5,\"after\":2}"));const auto& w=g.objects[0].moves;
       CHECK(mod::movekinds::routed(w)&&w.path=="r1"&&w.pace==70&&w.level&&w.wait==5&&w.after==2&&party(g)&&formatOf(g)==FormatParty&&canonical(must(canonical(g)))==canonical(g)&&canonical(g).find("\"moves\":{\"as\":\"route\",\"path\":\"r1\",\"pace\":70,\"level\":true,\"wait\":5,\"after\":2}")!=std::string::npos);
       CHECK(must(on("{\"as\":\"route\",\"path\":\"r1\"}")).objects[0].moves.pace==mod::movekinds::PaceDefault&&swift(must(on("{\"as\":\"route\",\"path\":\"r1\",\"pace\":400}")))&&!swift(must(on("{\"as\":\"route\",\"path\":\"r1\"}"))));
       for(const char* bad:{"{\"as\":\"route\"}","{\"as\":\"route\",\"path\":\"r2\"}","{\"as\":\"route\",\"path\":\"r1\",\"pace\":4}","{\"as\":\"route\",\"path\":\"r1\",\"pace\":601}","{\"as\":\"route\",\"path\":\"r1\",\"seconds\":5}","{\"as\":\"route\",\"path\":\"r1\",\"turn\":5}","{\"as\":\"slide\",\"path\":\"r1\",\"seconds\":5}"})CHECK(!refusal(on(bad)).empty());}
      CHECK(!refusal(replaceOnce(all,"scenery:mnmd_beam_b009_c005","shelter")).empty());                       // a building of the game's stands where it stands
      std::string tell=replaceOnce(replaceOnce(p,"\"pick\":true,",""),"\"stages\":",bar);tell=replaceOnce(tell,three,"{\"move\":[\"bar\"]}");const Job k2=must(tell);
      CHECK(k2.objects[0].moves.told&&canonical(k2).find("{\"move\":[\"bar\"],\"where\":\"team\"}")!=std::string::npos&&canonical(must(canonical(k2)))==canonical(k2)&&actionName(ActionKind::Move)==std::string("move"));
      for(const char* bad:{"{\"move\":\"bar\"}","{\"move\":[]}","{\"move\":[\"bar\",\"bar\"]}","{\"move\":[\"nobody\"]}","{\"move\":[\"bar\"],\"seconds\":3}"})CHECK(!refusal(replaceOnce(tell,"{\"move\":[\"bar\"]}",bad)).empty());
      CHECK(refusal(replaceOnce(tell,"\"wait\":2}}","\"wait\":2},\"name\":\"The bar\"}")).empty()&&!refusal(replaceOnce(tell,",\"moves\":{\"as\":\"slide\",\"on\":80,\"up\":-30,\"seconds\":5,\"wait\":2}","")).empty());   // told, but it does not move
      // Called again after a second, when all it does is tell things to move.
      {const auto d=tell.find("{\"move\":[\"bar\"]}"),o=tell.rfind("\"once\":true",d);CHECK(o!=std::string::npos);const std::string again=tell.substr(0,o)+"\"once\":false,\"every\":1,\"do\":[{\"move\":[\"bar\"]}]"+tell.substr(tell.find("]}",d+16)+1);   // (that and nothing else)
        CHECK(refusal(again).empty()&&refusal(replaceOnce(again,"{\"move\":[\"bar\"]}","{\"message\":\"a\"}")).find("every must be")!=std::string::npos);}
      for(const char* mode:{"coop","race"}){Two w;std::string why;w.a.selfName("Ann");w.b.selfName("Bob");CHECK(w.a.load(tell,mode,f,&why)&&w.b.load(tell,mode,f,&why));start(w);CHECK(w.a.runner()->startedMs()>0);for(int i=0;i<5;++i)tick(w,140,60);
        const auto a=w.a.takeTold(),b=w.b.takeTold();CHECK(a==std::vector<std::string>{"bar"}&&b==a&&w.a.takeTold().empty());
        for(int i=0;i<20;++i)tick(w,140,140);CHECK(w.a.takeTold().empty()&&w.b.takeTold().empty());}}   // once is once for all of them
     std::set<std::string> came;for(uint64_t s=0;s<24;++s){Two w;w.ms=1000+s*137;std::string why;w.a.selfName("Ann");w.b.selfName("Bob");CHECK(w.a.load(p,"coop",f,&why)&&w.b.load(p,"coop",f,&why));start(w);for(int i=0;i<5;++i)tick(w,140,60);
        auto one=[&](const std::vector<std::string>& v){std::string r;unsigned n=0;for(auto& l:v)if(l.rfind("spawn ",0)==0){r=l.substr(0,l.find(" tag "));++n;}CHECK(n==1);return r;};
        const auto a=one(w.pa),b=one(w.pb);CHECK(a==b&&w.a.runner()->convoy().picked(at)==w.b.runner()->convoy().picked(at)&&w.a.runner()->convoy().picked(at)>0&&has(w.la,"There")==1);came.insert(a);}
     CHECK(came.size()==3);}
    {Two w;run(w,"{\"games\":\"all\"}");start(w);
     CHECK(has(w.pa,"spawn titan 1 150 0 10")==1&&has(w.pb,"spawn titan 1 150 0 10")==1);   // a boss in both games, one place
     const std::string kb=key(w.pb);CHECK(!kb.empty());
     Sample::SpawnSeen life;life.lives={std::optional<float>(70.f)};
     tick(w,140,0,&life,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.pb,"traplife "+kb+" 0 70")==1);                                              // Ann's damage lowers Bob's titan
     Sample::SpawnSeen beat;beat.cleared=true;
     tick(w,140,0,&beat,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.la,"They are beaten.")==1&&has(w.lb,"They are beaten (by the convoy).")==1&&has(w.pb,"despawn tag "+kb)==1);
     tick(w,140,0,&beat,&beat);tick(w,140,0,&beat,&beat);CHECK(has(w.la,"They are beaten")==1&&has(w.lb,"They are beaten")==1);   // once
     bool reported=false;for(auto& [e,at]:w.a.takeOwn())reported|=trapSync(e.kind);CHECK(!reported);}
    // sync=authority: beaten in Ann's game, Bob's copies are left (their authorities' conditions put them down, they lie like
    // a trap beaten here); a give-back still takes them. The same by default for a walking kind with games=all (syncOf);
    // an explicit sync=owner keeps the owner's place (the old behaviour).
    {Two w;const auto mules=[&](Two& x,const std::string& opts){std::string why;x.a.selfName("Ann");x.b.selfName("Bob");
        const auto t=replaceOnce(job(opts),"\"kind\":\"titan\"","\"kind\":\"mule\"");
        CHECK(x.a.load(t,"coop",f,&why)&&x.b.load(t,"coop",f,&why));};
     auto keyOf=[](const std::vector<std::string>& v){for(auto& l:v)if(l.rfind("spawn mule",0)==0)return l.substr(l.find(" tag ")+5,l.find(' ',l.find(" tag ")+5)-l.find(" tag ")-5);return std::string();};
     mules(w,"{\"games\":\"all\",\"sync\":\"authority\"}");start(w);const std::string kb=keyOf(w.pb);CHECK(!kb.empty());
     Sample::SpawnSeen beat;beat.cleared=true;
     tick(w,140,0,&beat,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.lb,"They are beaten (by the convoy).")==1&&has(w.pb,"despawn tag "+kb)==0);
     for(int i=0;i<30;++i)tick(w,140,0);CHECK(has(w.pb,"despawn tag "+kb)==1);                  // nothing fell here in FallMs: given back
     {Two fell;mules(fell,"{\"games\":\"all\"}");start(fell);const std::string kf=keyOf(fell.pb);Sample::SpawnSeen b2;b2.cleared=true;
      tick(fell,140,0,&b2,nullptr);tick(fell,140,0);for(int i=0;i<60;++i)tick(fell,140,0,&b2,&b2);CHECK(has(fell.pb,"despawn tag "+kf)==0);}   // they fell: they lie
     Two g;mules(g,"{\"games\":\"all\",\"sync\":\"authority\"}");start(g);const std::string kg=keyOf(g.pb);
     Sample::SpawnSeen gone;gone.gone=true;tick(g,140,0,&gone,nullptr);tick(g,140,0);tick(g,140,0);
     CHECK(has(g.pb,"despawn tag "+kg)==1);}
    {Two w;const auto mules=[&](Two& x,const std::string& opts){std::string why;x.a.selfName("Ann");x.b.selfName("Bob");
        const auto t=replaceOnce(job(opts),"\"kind\":\"titan\"","\"kind\":\"mule\"");
        CHECK(x.a.load(t,"coop",f,&why)&&x.b.load(t,"coop",f,&why));};
     auto keyOf=[](const std::vector<std::string>& v){for(auto& l:v)if(l.rfind("spawn mule",0)==0)return l.substr(l.find(" tag ")+5,l.find(' ',l.find(" tag ")+5)-l.find(" tag ")-5);return std::string();};
     mules(w,"{\"games\":\"all\"}");start(w);const std::string kb=keyOf(w.pb);CHECK(!kb.empty());   // no sync: a walking kind is authority
     Sample::SpawnSeen beat;beat.cleared=true;
     tick(w,140,0,&beat,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.lb,"They are beaten (by the convoy).")==1&&has(w.pb,"despawn tag "+kb)==0);}
    {Two w;const auto mules=[&](Two& x,const std::string& opts){std::string why;x.a.selfName("Ann");x.b.selfName("Bob");
        const auto t=replaceOnce(job(opts),"\"kind\":\"titan\"","\"kind\":\"mule\"");
        CHECK(x.a.load(t,"coop",f,&why)&&x.b.load(t,"coop",f,&why));};
     auto keyOf=[](const std::vector<std::string>& v){for(auto& l:v)if(l.rfind("spawn mule",0)==0)return l.substr(l.find(" tag ")+5,l.find(' ',l.find(" tag ")+5)-l.find(" tag ")-5);return std::string();};
     mules(w,"{\"games\":\"all\",\"sync\":\"owner\"}");start(w);const std::string kb=keyOf(w.pb);CHECK(!kb.empty());   // explicit owner keeps the old behaviour
     Sample::SpawnSeen beat;beat.cleared=true;
     tick(w,140,0,&beat,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.lb,"They are beaten (by the convoy).")==1&&has(w.pb,"despawn tag "+kb)==1);}
    {Two w;run(w,"{\"games\":\"all\"}");start(w);const std::string kb=key(w.pb);
     Sample::SpawnSeen gone;gone.gone=true;tick(w,140,0,&gone,nullptr);tick(w,140,0);tick(w,140,0);
     CHECK(has(w.pb,"despawn tag "+kb)==1&&has(w.lb,"They are beaten")==0);}                    // given back in Ann's game: Bob's too
    // Despawned in one game (`despawn tag K`, the Strandbox's despawn now): the others' copies given back at once, with
    // their own reason (not cleared, not its lifetime); once: no echo when Bob's registry then reads his copy given back,
    // nothing more when it comes again or after Bob despawned his own, nothing when Bob's copy is gone already.
    const auto kind=[](EventKind k){return unsigned(k);};
    {Two w;run(w,"{\"games\":\"all\"}");start(w);const std::string kb=key(w.pb),ka=key(w.pa);CHECK(!kb.empty()&&!ka.empty());
     Sample::SpawnSeen gone;gone.despawned=true;
     tick(w,140,0,&gone,nullptr);const uint64_t sentAt=w.ms;tick(w,140,0);
     CHECK(has(w.pb,"despawn tag "+kb)==1&&has(w.lb,"Trap despawned (by the convoy).")==1&&has(w.la,"Trap despawned: the convoy's copies go too.")==1);
     CHECK(has(w.gb,"despawned in a member's game")==1&&has(w.gb,"beaten in a member's game")==0&&w.b.trapsOpen()==0&&w.ms-sentAt<=100);
     CHECK(w.ea[kind(EventKind::TrapDespawned)]==1&&w.ea[kind(EventKind::TrapGone)]==0&&w.ea[kind(EventKind::TrapCleared)]==0);
     for(int i=0;i<5;++i)tick(w,140,0,&gone,&gone);                                           // both registries read it given back
     CHECK(w.eb[kind(EventKind::TrapDespawned)]==0&&w.ea[kind(EventKind::TrapDespawned)]==1);  // no echo, no repeat
     CHECK(has(w.pa,"despawn tag "+ka)==0&&has(w.pb,"despawn tag "+kb)==1&&has(w.la,"They are beaten")==0&&has(w.lb,"They are beaten")==0);
     mod::jobrunner::SignalOut x;for(auto& y:w.sa)if(bc::jobField(y.target)==kind(EventKind::TrapDespawned))x=y;CHECK(x.serial!=0);
     w.b.signal({1,"",x.kind,x.serial,x.target},w.ms);                                          // the same one twice
     w.b.signal({1,"",x.kind,x.serial,bc::jobTarget(bc::jobTeam(x.target),bc::jobField(x.target),bc::jobArg(x.target),uint16_t(bc::jobSeq(x.target)+40))},w.ms);   // another
     tick(w,140,0);CHECK(has(w.lb,"Trap despawned (by the convoy).")==1&&has(w.pb,"despawn tag "+kb)==1&&w.eb[kind(EventKind::TrapDespawned)]==0);}
    {Two w;run(w,"{\"games\":\"all\"}");start(w);const std::string kb=key(w.pb);   // both despawn in the same tick
     Sample::SpawnSeen gone;gone.despawned=true;tick(w,140,0,&gone,&gone);tick(w,140,0,&gone,&gone);tick(w,140,0);
     CHECK(w.ea[kind(EventKind::TrapDespawned)]==1&&w.eb[kind(EventKind::TrapDespawned)]==1&&has(w.lb,"Trap despawned (by the convoy).")==0&&has(w.pb,"despawn tag "+kb)==0);}
    {Two w;run(w,"{\"games\":\"all\"}");start(w);const std::string ka=key(w.pa),kb=key(w.pb);   // Bob's copy gone by its lifetime as Ann despawns
     Sample::SpawnSeen life;life.gone=true;Sample::SpawnSeen gone;gone.despawned=true;
     tick(w,140,0,&gone,&life);tick(w,140,0);tick(w,140,0);
     CHECK(w.ea[kind(EventKind::TrapDespawned)]==1&&w.eb[kind(EventKind::TrapGone)]==1&&has(w.lb,"Trap despawned (by the convoy).")==0);
     CHECK(has(w.pb,"despawn tag "+kb)==0&&has(w.pa,"despawn tag "+ka)==0);}
    {Two w;run(w,"{\"games\":\"trigger\"}");start(w);CHECK(has(w.pa,"spawn titan")==1&&has(w.pb,"spawn titan")==0);}
    // trapsteer: one owner for the members' places in every game: who set it off (default) or the host.
    {Two w;run(w,"{\"games\":\"all\"}");start(w);const auto sa=w.a.steerTraps(),sb=w.b.steerTraps();
     CHECK(sa.size()==1&&sb.size()==1&&sa[0].owner==1&&sb[0].owner==1&&sa[0].team==sb[0].team&&sa[0].trigger==sb[0].trigger);}
    {Two w;run(w,"{\"games\":\"all\"}");for(int i=0;i<30;++i)tick(w,0,0);CHECK(w.a.go(w.ms,true).empty());for(int i=0;i<60;++i)tick(w,0,0);
     for(double x=0;x<=140;x+=0.6)tick(w,0,x);for(int i=0;i<5;++i)tick(w,0,140);   // Bob sets it off
     CHECK(w.a.steerTraps().size()==1&&w.a.steerTraps()[0].owner==2&&w.b.steerTraps()[0].owner==2);}
    {Two w;run(w,"{\"games\":\"all\",\"owner\":\"host\"}");for(int i=0;i<30;++i)tick(w,0,0);CHECK(w.a.go(w.ms,true).empty());for(int i=0;i<60;++i)tick(w,0,0);
     for(double x=0;x<=140;x+=0.6)tick(w,0,x);for(int i=0;i<5;++i)tick(w,0,140);
     CHECK(w.a.steerTraps().size()==1&&w.a.steerTraps()[0].owner==1&&w.b.steerTraps()[0].owner==1);}   // Ann started the convoy
    CHECK(refusal(job("{\"games\":\"trigger\",\"owner\":\"host\"}")).find("owner is for games all")!=std::string::npos);
    {Two w;run(w,"{\"games\":\"host\"}");start(w);CHECK(has(w.pa,"spawn titan")==1&&has(w.pb,"spawn titan")==0);}
    {Two w;run(w,"{\"games\":\"player\",\"player\":\"bob\"}");start(w);CHECK(has(w.pa,"spawn titan")==0&&has(w.pb,"spawn titan")==1);}
    // games=rival: in a race it comes in the other runner's game and not in his who set it off, once however many pass; alone he gets it himself, to try it.
    {auto race=[&](Two& w,const char* mode){std::string why;w.a.selfName("Ann");w.b.selfName("Bob");CHECK(w.a.load(job("{\"games\":\"rival\"}"),mode,f,&why)&&w.b.load(job("{\"games\":\"rival\"}"),mode,f,&why));};
     auto said=[](const std::vector<std::string>& v,const char* x){for(auto& l:v)if(l.find(x)!=std::string::npos)return true;return false;};
     {Two w;race(w,"race");start(w);CHECK(has(w.pa,"spawn titan")==0&&has(w.pb,"spawn titan 1 150 0 10")==1&&said(w.lb,"sent you trouble")&&!said(w.la,"sent you trouble"));
      for(double x=0;x<=140;x+=0.6)tick(w,140,x);for(int i=0;i<5;++i)tick(w,140,140);CHECK(has(w.pa,"spawn titan")==1&&has(w.pb,"spawn titan")==1);}   // Bob passes it too: Ann gets hers
     {Two far;std::string why;const auto close=job("{\"games\":\"rival\",\"range\":100}");CHECK(far.a.load(close,"race",f,&why)&&far.b.load(close,"race",f,&why));start(far);
      CHECK(has(far.pb,"spawn titan")==0);for(double x=0;x<=45;x+=0.6)tick(far,140,x);CHECK(has(far.pb,"spawn titan")==0);for(double x=45;x<=70;x+=0.6)tick(far,140,x);CHECK(has(far.pb,"spawn titan")==1&&has(far.pa,"spawn titan")==0);}   // too far away: once he comes near
     {Two w;race(w,"coop");start(w);CHECK(has(w.pa,"spawn titan")==1&&has(w.pb,"spawn titan")==1);}                                                  // no race: everyone near
     {Glue g{1};std::string why;CHECK(g.load(job("{\"games\":\"rival\"}"),"race",f,&why));uint64_t ms=1000;std::vector<std::string> p;auto step=[&](double x){ms+=100;Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;g.tick(s,f,ms);for(auto& l:g.takePosts())p.push_back(l.text);};
      for(int i=0;i<30;++i)step(0);g.go(ms,false);for(int i=0;i<60;++i)step(0);for(double x=0;x<=140;x+=0.6)step(x);CHECK(has(p,"spawn titan")==1);}}
    // near: it comes that far ahead of who set it off, on his way; the others' copies at the same place, when they know where he is; what one sends the
    // others comes to each of them.
    {auto where=[](const std::vector<std::string>& v){Point p{-1,0,0};for(auto& l:v)if(l.rfind("spawn titan",0)==0)std::sscanf(l.c_str(),"spawn titan 1 %lf %lf %lf",&p.x,&p.z,&p.y);return p;};
     Two at,on,rival,lost;run(at,"{\"games\":\"all\",\"near\":0}");at.b.others({{1,{100,12,40}}});start(at);const auto here=where(at.pa),there=where(at.pb);
     CHECK(here.x>0&&here.x<140&&here.z==0&&here.y==10&&there.x==100&&there.z==40&&there.y==12&&has(at.pa,"near")==0);
     run(on,"{\"games\":\"all\",\"near\":60}");on.a.floor([](const Point& p){return std::optional<double>(p.x>100?33:20);});on.b.others({{1,here}});start(on);const auto a=where(on.pa),b=where(on.pb);
     CHECK(std::fabs(mod::route::ground(a,here)-60)<1&&a.x>here.x+30&&a.y==33&&std::fabs(mod::route::ground(b,a))<1&&b.y==10);
     run(lost,"{\"games\":\"all\",\"near\":60}");start(lost);CHECK(has(lost.pa,"spawn titan")==1&&has(lost.pb,"spawn titan")==0&&has(lost.gb,"not in sight")==1);
     lost.b.others({{1,{100,12,40}}});for(int i=0;i<5;++i)tick(lost,140,0);CHECK(has(lost.pb,"spawn titan")==1&&std::fabs(mod::route::ground(where(lost.pb),{100,12,40})-60)<1);   // seen at last: there
     std::string why;for(auto* g:{&rival.a,&rival.b})CHECK(g->load(job("{\"games\":\"rival\",\"near\":0,\"range\":50}"),"race",f,&why));start(rival);const auto his=where(rival.pb);CHECK(has(rival.pa,"spawn titan")==0&&his.x==0&&his.z==0);}
    // What comes as he lies there or BTs hold him waits until he is up, and comes once.
    {Two w;run(w,"{\"games\":\"trigger\",\"near\":0}");for(int i=0;i<30;++i)tick(w,0,0);CHECK(w.a.go(w.ms,true).empty());for(int i=0;i<60;++i)tick(w,0,0);
     f.down=true;for(double x=0;x<=140;x+=0.6)tick(w,x,0);CHECK(has(w.pa,"spawn titan")==0&&has(w.pa,"rain")==0&&has(w.ga,"waits until he is up")==2&&has(w.la,"did not come")==0);
     f.down=false;for(int i=0;i<20;++i)tick(w,130,0);CHECK(has(w.pa,"spawn titan")==1&&has(w.pa,"rain")==1&&has(w.pa,"spawn titan 1 130 0")==1);}
    // BTs catch him: the trigger sees it a tick before the facts do; what it brings still waits.
    {Glue g{1};std::string why;auto t=replaceOnce(example(),"{\"message\":\"Something is coming.\"}","{\"spawn\":{\"kind\":\"titan\",\"count\":1,\"at\":[150,10,0],\"options\":{\"near\":0}}}");t=replaceOnce(t,"\"format\":1","\"format\":3");
     Job k=must(t);for(auto& x:k.triggers)for(auto& a:x.actions)if(a.kind==ActionKind::Spawn){x.when=When();x.when.kind=WhenKind::Caught;}
     CHECK(g.load(canonical(k),"coop",f,&why));uint64_t ms=1000;std::vector<std::string> p;auto step=[&](double x,Vitals v){ms+=100;Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=v;s.cases=3;g.tick(s,f,ms);for(auto& l:g.takePosts())p.push_back(l.text);};
     for(int i=0;i<30;++i)step(0,Vitals::Ok);g.go(ms,false);for(int i=0;i<60;++i)step(0,Vitals::Ok);for(double x=0;x<=20;x+=0.6)step(x,Vitals::Ok);
     for(int i=0;i<20;++i)step(20,Vitals::Caught);CHECK(has(p,"spawn titan")==0);for(int i=0;i<5;++i)step(20,Vitals::Ok);CHECK(has(p,"spawn titan 1 20 0")==1);}
    CHECK(refusal(job("{\"near\":301}")).find("0 to 300")!=std::string::npos&&canonical(must(job("{\"near\":0}"))).find("\"near\":0")!=std::string::npos);
    CHECK(refusal(job("{\"games\":\"player\"}")).find("go together")!=std::string::npos);
    CHECK(trapLifeTrigger(trapLifeArg(63,7,100))==63&&trapLifeMember(trapLifeArg(63,7,100))==7&&trapLifePercent(trapLifeArg(5,2,42))==42);
}

// Titan and whale traps (jobrunner.h ArenaWant, bosstrap.h): no command line; the arena driver is asked for the arena
// ahead of the trap (within the preload distance, with its slack) and for the fight from the trigger to its stage's end;
// a fight the driver could not make is the trap's message and the run goes on; the job abandoned or unloaded wants
// nothing; beaten only by the boss's life; a Game Over in the fight fails the run; a convoy member hears of it and makes
// no copy of it.
static void arenaTraps(){
    using namespace mod::jobaction;using mod::jobrunner::Glue;
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;f.arenaBosses=true;
    {Gate g;Dispatch d;d.action.kind=ActionKind::BossTrap;d.action.boss="titan";Facts e=f;e.limit=Tier::Enemies;CHECK(g.check(d,e,9000).find("tier")!=std::string::npos);}
    // The runner: the boss's life decides.
    auto fight=[](Walk& w,std::optional<bool> on,std::optional<float> life,uint64_t flags=0){Sample q;q.ms=w.ms+=100;q.at={150,10,0};q.flagsKnown=true;q.flags=flags;q.vitals=Vitals::Ok;q.cases=3;q.fight=on;q.bossLife=life;w.r.feed(q,w.out);};
    auto fired=[](const std::string& boss){Walk* w=new Walk(must(trapJob(boss,"t1")));w->at(0,0);w->to(20,0);w->to(100,0);w->to(150,0);return std::unique_ptr<Walk>(w);};
    {auto w=fired("titan");CHECK(w->posted(ActionKind::BossTrap)==1&&w->r.trapArena());
     fight(*w,false,std::nullopt);fight(*w,true,100);fight(*w,true,40);CHECK(w->r.trapWatched());
     fight(*w,false,40);CHECK(!w->r.trapWatched()&&w->said("The titan left the fight with 40% of its life: not beaten")&&w->r.state()==State::Running);
     w->px=150;w->to(200,0);w->to(300,0);w->at(300,0);CHECK(w->r.state()==State::Running&&w->r.stage()==1);}   // the defeat not done
    {auto w=fired("whale");fight(*w,true,100);fight(*w,true,0);CHECK(!w->r.trapWatched()&&w->said("Whale beaten."));
     w->px=150;w->to(200,0);w->at(200,0);CHECK(w->r.state()==State::Finished);}
    {auto w=fired("titan");fight(*w,true,10);fight(*w,false,0);CHECK(w->said("Titan beaten."));}
    {auto w=fired("titan");fight(*w,true,10);fight(*w,false,std::nullopt);CHECK(w->said("with 10% of its life")&&!w->said("Titan beaten."));}   // the life read last counts
    {auto w=fired("titan");fight(*w,true,std::nullopt);fight(*w,false,std::nullopt);CHECK(w->said("its life not read")&&!w->said("Titan beaten."));}
    {auto w=fired("titan");fight(*w,true,60);fight(*w,true,60,FlagGameOver);CHECK(w->r.state()==State::Failed&&w->r.reason()=="the titan won");}
    {auto w=fired("titan");for(int i=0;i<100;++i)w->at(150,0,10,1000);CHECK(w->r.trapWatched());   // the arena may still stream
     for(int i=0;i<25;++i)w->at(150,0,10,1000);CHECK(!w->r.trapWatched()&&w->said("The trap's titan never came."));}
    // A titan and a whale in one trigger (research/multiple-bosses.md): both watched, each by its own fight (arenas, by
    // arenaKey); the trigger's defeat once both are beaten, not when one leaves unbeaten.
    const std::string both=replaceOnce(trapJob("titan","t1"),"{\"mule_trap\":{\"count\":3,\"at\":[1330,200,216]}}","{\"boss_trap\":{\"boss\":\"whale\",\"at\":[740,159.8,252.5]}}");
    auto fired2=[&both]{Walk* w=new Walk(must(both));w->at(0,0);w->to(20,0);w->to(100,0);w->to(150,0);return std::unique_ptr<Walk>(w);};
    auto fight2=[](Walk& w,std::optional<bool> t,std::optional<float> tl,std::optional<bool> wh,std::optional<float> wl){
        unsigned trigger=0;for(unsigned i=0;i<w.r.job().triggers.size();++i)if(w.r.job().triggers[i].id=="t1")trigger=i;
        Sample q;q.ms=w.ms+=100;q.at={150,10,0};q.flagsKnown=true;q.vitals=Vitals::Ok;q.cases=3;
        q.arenas[arenaKey(trigger,"titan")]={t,tl};q.arenas[arenaKey(trigger,"whale")]={wh,wl};w.r.feed(q,w.out);};
    {auto w=fired2();CHECK(w->posted(ActionKind::BossTrap)==2&&w->r.arenaTraps().size()==2);
     fight2(*w,true,100,true,100);fight2(*w,true,0,true,100);CHECK(w->said("Titan beaten.")&&w->r.arenaTraps().size()==1&&!w->said("Whale beaten."));
     fight2(*w,false,0,true,0);CHECK(w->said("Whale beaten.")&&!w->r.trapWatched());
     w->px=150;w->to(200,0);w->at(200,0);CHECK(w->r.state()==State::Finished);}
    {auto w=fired2();fight2(*w,true,100,true,100);fight2(*w,false,40,true,100);CHECK(w->said("The titan left the fight with 40% of its life"));
     fight2(*w,false,40,true,0);CHECK(w->said("Whale beaten."));
     w->px=150;w->to(200,0);w->to(300,0);w->at(300,0);CHECK(w->r.state()==State::Running&&w->r.stage()==1);}   // the titan was not beaten
    // Catcher notify feed consumer in Jobs: matched Defeat beats an arena trap even if the 500 ms life poll missed the
    // final drop below ArenaBeatenPercent; matched Annihilate prevents a catcher or arena trap from counting as beaten;
    // Unknown preserves existing fallback.
    auto fightOut=[](Walk& w,std::optional<bool> on,std::optional<float> life,CatchOutcome out){
        Sample q;q.ms=w.ms+=100;q.at={150,10,0};q.flagsKnown=true;q.vitals=Vitals::Ok;q.cases=3;q.fight=on;q.bossLife=life;q.fightOutcome=out;w.r.feed(q,w.out);};
    {auto w=fired("titan");fightOut(*w,true,12,CatchOutcome::Unknown);fightOut(*w,false,std::nullopt,CatchOutcome::Defeated);
     CHECK(!w->r.trapWatched()&&w->said("Titan beaten."));
     w->px=150;w->to(200,0);w->at(200,0);CHECK(w->r.state()==State::Finished);}
    {auto w=fired("titan");fightOut(*w,true,0.1f,CatchOutcome::Annihilated);fightOut(*w,false,0.1f,CatchOutcome::Annihilated);
     CHECK(!w->r.trapWatched()&&w->said("caused a voidout: not beaten")&&!w->said("Titan beaten."));}
    {auto w=fired("octopus");fightOut(*w,true,std::nullopt,CatchOutcome::Unknown);fightOut(*w,false,std::nullopt,CatchOutcome::Annihilated);
     CHECK(!w->r.trapWatched()&&w->said("caused a voidout: not beaten")&&!w->said("Catcher beaten."));}
    {auto w=fired("octopus");fightOut(*w,true,std::nullopt,CatchOutcome::Unknown);fightOut(*w,false,std::nullopt,CatchOutcome::Unknown);
     CHECK(!w->r.trapWatched()&&w->said("Catcher beaten."));}   // Unknown preserves existing catcher fallback
    // A world change forgets a latched outcome: a Defeat seen while the fight was not readable must not beat the trap
    // after the reset (the next world's fight is judged by its own edges and life).
    {auto w=fired("titan");fightOut(*w,true,12,CatchOutcome::Unknown);
     fightOut(*w,std::nullopt,std::nullopt,CatchOutcome::Defeated);   // latched while the fight state is unread
     w->r.resetCatchOutcomes();
     fightOut(*w,false,40,CatchOutcome::Unknown);
     CHECK(!w->r.trapWatched()&&w->said("The titan left the fight with 40% of its life")&&!w->said("Titan beaten."));}
    // The glue.
    auto sample=[](uint64_t ms,double x,double z=0){Sample s;s.ms=ms;s.at={x,10,z};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    std::string near=replaceOnce(trapJob("titan","t1"),"[728,159.8,252.5]","[150,10,300]");
    {Glue g(1);std::string why;CHECK(g.load(replaceOnce(near,"{\"defeat\":\"t1\"}","{\"follow\":true}"),"race",f,&why));uint64_t ms=1000;g.tick(sample(ms,0),f,ms);   // no defeat: its stage's
     CHECK(!g.arenaWant({0,10,0},0).on);                                   // no preload distance: loaded when the trap fires
     CHECK(!g.arenaWant({0,10,0},300).on);                                 // 335 m: not from 300 m
     auto w=g.arenaWant({0,10,0},500);CHECK(w.on&&!w.fight&&w.boss=="titan"&&w.serial==0);   // ... loaded ahead from 500 m
     CHECK(g.arenaWant({0,10,0},240).on);                                  // preloading: 100 m more
     CHECK(!g.arenaWant({0,10,0},200).on&&!g.arenaWant({0,10,0},240).on);
     std::vector<std::string> lines;
     for(double x=0;x<=150;x+=0.6){g.tick(sample(ms+=100,x),f,ms);g.takePosts();for(auto& l:g.takeLines())lines.push_back(l);}
     w=g.arenaWant({150,10,0},500);CHECK(w.on&&w.fight&&w.serial==1&&w.at.x==150&&w.at.z==300);
     bool posted=false;for(auto& p:g.posted())posted|=p=="arena titan 150 300 10";CHECK(posted);
     for(auto& p:g.posted())CHECK(p.find("catcherat")==std::string::npos);
     g.arenaFight(1,true,"");CHECK(g.arenaWant({150,10,0},500).fight);
     for(double x=150;x<=201;x+=0.6)g.tick(sample(ms+=100,x),f,ms);   // the Pass: stage 1 over
     CHECK(g.runner()->stage()==1&&!g.arenaWant({201,10,0},500).on);   // fired: nothing ahead, the fight over
     bool told=false;for(auto& l:g.takeLog())told|=l.find("JOB cleanup of boss_trap (titan or whale, fight 1)")!=std::string::npos;CHECK(told);}
    // Set off by the checkpoint that ends stage 1, "defeat" it the objective of stage 2: the trap is stage 2's, whether the
    // trigger's sample (10 Hz) is the one that reached the checkpoint (here: every sample is one, as in a hitch) or a later
    // one. A titan's fight and a catcher's both stay until they are beaten, not given back in the sample that made them.
    for(const std::string boss:{"titan","octopus"}){
     std::string doc=replaceOnce(replaceOnce(trapJob(boss,"t1"),"[728,159.8,252.5]","[200,10,300]"),"\"when\":{\"enter\":\"a1\"}","\"when\":{\"checkpoint\":\"c2\"}");
     Glue g(1);std::string why;CHECK(g.load(doc,"race",f,&why));uint64_t ms=1000;bool fired=false;
     for(double x=0;x<=230&&!fired;x+=0.6){g.tick(sample(ms+=mod::jobs::TriggerEveryMs,x),f,ms);fired=g.runner()->convoy().firedBy(0,1);}
     CHECK(fired&&g.runner()->stage()==1&&g.runner()->state()==State::Running);
     for(int i=0;i<5;++i)g.tick(sample(ms+=mod::jobs::TriggerEveryMs,201),f,ms);
     bool cleaned=false;for(auto& l:g.takeLog())cleaned|=l.find("cleanup of")!=std::string::npos;
     std::vector<std::string> p;for(auto& x:g.takePosts())p.push_back(x.text);
     auto has=[&p](const std::string& x){for(auto& l:p)if(l.rfind(x,0)==0)return true;return false;};
     if(boss=="titan"){CHECK(!cleaned&&g.arenaWant({201,10,0},500).fight&&g.trapsOpen()==2);}
     else{CHECK(has("catcherat 200 300 10 0")&&!has("catcherat_end 101")&&!cleaned&&g.trapsOpen()==2);}}   // the catcher, and the MULEs of its trigger
    {Glue g(1);std::string why;CHECK(g.load(near,"race",f,&why));uint64_t ms=1000;   // fired in stage 1, passed by: stage 2 still has its fight to beat
     for(double x=0;x<=201;x+=0.6)g.tick(sample(ms+=100,x),f,ms);
     CHECK(g.runner()->stage()==1&&g.arenaWant({201,10,0},500).fight&&g.trapsOpen()==2);
     g.arenaFight(1,true,"");
     for(float life:{100.f,0.f}){Sample q=sample(ms+=100,201);q.arenas[arenaKey(0,"titan")]={true,life};g.tick(q,f,ms);}   // beaten: the run's last stage done, given back
     bool told=false;for(auto& l:g.takeLog())told|=l.find("JOB cleanup of boss_trap (titan or whale, fight 1)")!=std::string::npos;
     CHECK(told&&!g.arenaWant({201,10,0},500).on&&g.trapsOpen()==0);}
    {std::string pair=replaceOnce(both,"[728,159.8,252.5]","[150,10,300]");Glue g(1);std::string why;CHECK(g.load(pair,"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),f,ms);
     auto w=g.arenaWants({150,10,0},500);CHECK(w[0].fight&&w[0].boss=="titan"&&w[1].fight&&w[1].boss=="whale"&&w[0].serial!=w[1].serial);   // a driver each, at once
     g.arenaFight(w[0].serial,true,"");g.arenaFight(w[1].serial,true,"");g.arenaFight(w[0].serial,false,"its fight ended");
     auto after=g.arenaWants({150,10,0},500);CHECK(!after[0].fight&&after[1].fight&&after[1].serial==w[1].serial);
     bool over=false;for(auto& l:g.takeLines())over|=l.find("The trap's fight is over (boss_trap titan)")!=std::string::npos;CHECK(over);}
    {Glue g(1);std::string why;CHECK(g.load(near,"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),f,ms);
     CHECK(g.arenaWant({150,10,0},500).fight&&g.runner()->trapWatched());g.takeLines();
     g.arenaFight(1,false,"the arena did not load in 90 s");
     bool said=false;for(auto& l:g.takeLines())said|=l.find("The trap did not start (boss_trap titan): the arena did not load")!=std::string::npos;
     CHECK(said&&!g.runner()->trapWatched()&&g.runner()->state()==State::Running&&!g.arenaWant({150,10,0},500).on);}
    for(int how=0;how<3;++how){Glue g(1);std::string why;CHECK(g.load(near,"race",f,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),f,ms);CHECK(g.arenaWant({150,10,0},500).fight);
     if(how==0)g.abandon("stopped",ms);else if(how==1){g.abandon("unloaded",ms);g.unload();}else{Sample r=sample(ms+=100,151);r.vehicle=true;g.tick(r,f,ms);}   // no vehicles: failed
     CHECK(!g.arenaWant({150,10,0},500).on);}
    {Facts e=f;e.arenaBosses=false;Glue g(1);std::string why;CHECK(g.load(near,"race",e,&why));uint64_t ms=1000;
     for(double x=0;x<=150;x+=0.6)g.tick(sample(ms+=100,x),e,ms);
     CHECK(!g.arenaWant({150,10,0},500).on);bool refused=false;for(auto& r:g.refused())refused|=r.find("job_arena_bosses")!=std::string::npos;CHECK(refused);}
    // Two members: Ann sets it off; Bob at the start, 150 m from its place, hears of it and makes nothing of it.
    {using namespace mod::jobrunner;namespace bc=ds::broadcast;
     std::string text=replaceOnce(replaceOnce(near,"[150,10,300]","[150,10,0]"),"\"countdown\":false","\"countdown\":true");
     Glue a(1),b(2);std::string why;CHECK(a.load(text,"coop",f,&why)&&b.load(text,"coop",f,&why));uint64_t ms=1000;
     auto relay=[&](Glue& from,uint64_t id,Glue& to){
        for(auto& x:from.signals()){
            if(x.kind==bc::SignalKind::RaceStart){for(Glue* g:{&from,&to})g->signal({id,"",bc::SignalKind::RaceGo,x.serial,x.target},ms);}
            else to.signal({id,"",x.kind,x.serial,x.target},ms);}
        from.sent(from.signals().size());};
     std::vector<std::string> lb;
     auto tick=[&](double ax,double bx,double bz=0){ms+=100;a.tick(sample(ms,ax),f,ms);b.tick(sample(ms,bx,bz),f,ms);a.takePosts();b.takePosts();for(auto& l:b.takeLines())lb.push_back(l);relay(a,1,b);relay(b,2,a);};
     for(int i=0;i<30;++i)tick(0,0);CHECK(a.go(ms,true).empty());for(int i=0;i<60;++i)tick(0,0);
     CHECK(a.runner()->state()==State::Running&&b.runner()->state()==State::Running);
     CHECK(b.arenaWant({0,10,0},500).on&&!b.arenaWant({0,10,0},500).fight);   // ahead of Bob too, before it fires
     for(double x=0;x<=140;x+=0.6)tick(x,0);for(int i=0;i<5;++i)tick(140,0);
     CHECK(a.arenaWant({140,10,0},500).fight&&!b.arenaWant({0,10,0},500).on);   // Bob: no fight, and nothing ahead now
     bool heard=false;for(auto& l:lb)heard|=l=="A convoy member set off a titan trap: the fight is in their game only.";CHECK(heard);
     for(auto& p:b.posted())CHECK(p.find("arena")==std::string::npos&&p.find("catcherat")==std::string::npos);}
}

// ---- Story jobs (docs/reference/features/jobs.md "Story jobs") --------------------------------------------------------
// The built-in catalogue: verified entries run, the others are refused with their reason; a story job is started where
// the porter is by the countdown; a Boss Battle replay goes the arena's way and is done only when the boss is beaten; a
// standard order starts only when this save has it available, and is done only after it was under way and then completed.
static std::string storyDoc(const std::string& entry,const std::string& stages="[{\"id\":\"s1\",\"objectives\":[{\"story\":true}]}]",const std::string& kind="story"){
    return R"({"format":1,"name":"Story again","kind":")"+kind+R"(","content":{"catalogue":"ds-dc-13300582","entry":")"+entry+R"("},"modes":["coop","race"],"stages":)"+stages+"}";
}
static void storyFormat(){
    const auto& c=storyCatalogue();CHECK(c.size()>=10);
    unsigned bosses=0;for(auto& e:c)if(e.kind==StoryKind::BossReplay&&e.verified){++bosses;CHECK(e.replay>=287&&e.replay<=292&&!e.evidence.empty());}
    CHECK(bosses==6);
    for(auto& e:c)if(!e.verified)CHECK(!e.why.empty());
    Job j=must(storyDoc("boss-titan"));
    CHECK(j.story&&j.start.anywhere&&j.start.countdown&&tier(j)==Tier::Boss&&suspends(j)&&!usesFallback(j));
    CHECK(storyOf(j)&&storyOf(j)->replay==289);
    const std::string t=canonical(j);CHECK(canonical(must(t))==t&&t.find("\"kind\":\"story\",\"content\":{\"catalogue\":\"ds-dc-13300582\",\"entry\":\"boss-titan\"}")!=std::string::npos&&t.find("\"start\":null")!=std::string::npos);
    CHECK(decodePaste(encodePaste(j))&&canonical(*decodePaste(encodePaste(j)))==t);
    CHECK(digestHex(must(storyDoc("boss-titan")))!=digestHex(must(storyDoc("boss-higgs"))));
    // Refused, each with why.
    CHECK(refusal(storyDoc("boss-cliff2")).find("not verified")!=std::string::npos);
    CHECK(refusal(storyDoc("boss-ranked")).find("not verified")!=std::string::npos);
    CHECK(refusal(storyDoc("story-orders")).find("not verified")!=std::string::npos);
    CHECK(refusal(storyDoc("boss-nobody")).find("no story entry")!=std::string::npos);
    CHECK(refusal(replaceOnce(storyDoc("boss-titan"),"ds-dc-13300582","ds-dc-1")).find("not this build")!=std::string::npos);
    CHECK(refusal(storyDoc("boss-titan","[{\"id\":\"s1\",\"objectives\":[{\"story\":true}]}]","content")).find("player or story")!=std::string::npos);
    CHECK(refusal(storyDoc("boss-titan","[{\"id\":\"s1\",\"objectives\":[{\"survive\":{\"seconds\":5}}]}]")).find("one story objective")!=std::string::npos);
    CHECK(refusal(storyDoc("boss-titan","[{\"id\":\"s1\",\"objectives\":[{\"survive\":{\"seconds\":5}}]},{\"id\":\"s2\",\"objectives\":[{\"story\":true}]}]")).find("first stage")!=std::string::npos);
    CHECK(refusal(replaceOnce(example(),"{\"follow\":true}","{\"story\":true}")).find("for a story job")!=std::string::npos);
    CHECK(refusal(R"({"format":1,"name":"x","kind":"story","stages":[{"id":"s1","objectives":[{"story":true}]}]})").find("needs content")!=std::string::npos);
    CHECK(refusal(R"({"format":1,"name":"x","stages":[{"id":"s1","objectives":[{"survive":{"seconds":5}}]}]})").find("needs start")!=std::string::npos);
    // A story job with a start place: the ordinary zone.
    {Job k=must(replaceOnce(storyDoc("boss-octopus"),"\"modes\"","\"start\":{\"at\":[5,0,5],\"radius\":4},\"modes\""));CHECK(!k.start.anywhere&&k.start.radius==4);}
    // Standard orders: the listed one, and any standard order by its native id.
    {Job k=must(storyDoc("order-36330"));auto e=storyOf(k);CHECK(e&&e->order==0x36330&&e->display==414&&e->kind==StoryKind::StandardOrder&&tier(k)==Tier::Message&&!suspends(k));}
    {auto e=storyEntry(CatalogueId,"order-1f2e");CHECK(e&&e->order==0x1f2e&&e->verified&&!e->family);}
    {auto e=storyEntry(CatalogueId,"order-36330");CHECK(e&&e->display==414);}   // listed: its own entry
    std::string why;
    for(auto bad:{"order-","order-0","order-zz","order-ffffffff","order-123456789","order-*"})CHECK(!storyEntry(CatalogueId,bad,&why));
    // The job a board row loads.
    for(auto& e:c)if(e.verified&&!e.family){Job k=storyJob(e);std::string w;auto p=parse(canonical(k),&w);CHECK(p&&canonical(*p)==canonical(k)&&p->id==localId(*p));}
    // The catalogue's own checks.
    CHECK(!parseCatalogue(R"({"catalogue":"ds-dc-13300582","entries":[{"id":"a","name":"A","kind":"boss_replay","replay":287,"verified":true,"why":"x"}]})",&why));
    CHECK(!parseCatalogue(R"({"catalogue":"ds-dc-13300582","entries":[{"id":"a","name":"A","kind":"fly","verified":false,"why":"x"}]})",&why)&&why.find("unknown kind")!=std::string::npos);
    CHECK(!parseCatalogue(R"({"catalogue":"ds-dc-13300582","entries":[{"id":"a","name":"A","kind":"activity","verified":false,"why":"x"},{"id":"a","name":"B","kind":"activity","verified":false,"why":"y"}]})",&why)&&why.find("twice")!=std::string::npos);
    CHECK(!parseCatalogue(R"({"catalogue":"other","entries":[]})",&why));
}
static void storyBoss(){
    Job j=must(storyDoc("boss-titan"));
    auto flags=[](Walk& w,uint64_t f,double x,double z,bool world){Sample q;q.ms=w.ms+=100;q.at={x,10,z};q.flagsKnown=true;q.flags=f;q.inWorld=world;q.vitals=Vitals::Ok;q.cases=0;w.r.feed(q,w.out);};
    auto go=[&](Walk& w){w.at(500,500);CHECK(w.r.state()==State::Ready);CHECK(w.r.hold(w.ms+500,7));for(int i=0;i<6;++i)w.at(500,500);};
    Walk w(j,Mode::Race);go(w);
    CHECK(w.r.state()==State::Suspended&&w.out.actions.size()==1&&w.out.actions[0].story&&w.out.actions[0].step==0&&w.out.actions[0].action.replay==289);
    flags(w,0,500,500,true);CHECK(w.out.actions.size()==1);
    flags(w,FlagPrivateRoom,9000,9000,false);CHECK(w.out.actions.size()==2&&w.out.actions[1].story&&w.out.actions[1].step==1);
    flags(w,FlagPrivateRoom|FlagBossBattle,9000,9000,true);CHECK(w.r.arenaStep()==3);
    for(int i=0;i<30;++i)flags(w,FlagBossBattle,9000+i,9000,true);
    CHECK(!w.r.storyDone());
    flags(w,FlagAfterBeat,9000,9000,true);CHECK(w.r.storyDone()&&w.said("Boss beaten."));
    CHECK(w.r.state()==State::Finished&&w.r.breaches().empty()&&taken(w.r));   // beaten is the job's end
    // Started in the private room: the replay's code at once, no room request.
    {Walk m(j,Mode::Race);flags(m,FlagPrivateRoom,700,700,false);CHECK(m.r.state()==State::Ready);CHECK(m.r.hold(m.ms+500,7));
     for(int i=0;i<6;++i)flags(m,FlagPrivateRoom,700,700,false);
     CHECK(m.r.state()==State::Suspended&&m.out.actions.size()==1&&m.out.actions[0].story&&m.out.actions[0].step==1&&m.r.arenaStep()==2);
     flags(m,FlagPrivateRoom|FlagBossBattle,9000,9000,true);flags(m,FlagAfterBeat,9000,9000,true);CHECK(m.r.state()==State::Finished);}
    // A player job is not ready in the room.
    {Walk p(must(example()),Mode::Race);flags(p,FlagPrivateRoom,0,0,false);CHECK(p.r.state()==State::Loaded);}
    // Its track: the replay finishes where the boss was beaten and the porter came back, at the claimed time.
    {Track k{digest32(j),w.r.result(),w.r.track()};bool flagged=false;for(auto& p:k.points)flagged|=p.story;CHECK(flagged);
     auto t=mod::jobs::decodeTrack(mod::jobs::encodeTrack(k,j.start.at),j.start.at);CHECK(t&&verify(j,*t,Mode::Race,true).empty());
     if(t){auto u=*t;for(auto& p:u.points)p.story=false;CHECK(!verify(j,u,Mode::Race,true).empty());}}   // no end in the track: no finish
    // The boss won.
    Walk l(j,Mode::Race);go(l);flags(l,FlagPrivateRoom,9000,9000,false);flags(l,FlagPrivateRoom|FlagBossBattle,9000,9000,true);
    for(int i=0;i<5;++i)flags(l,FlagBossBattle,9000,9000,true);
    flags(l,FlagGameOver,9000,9000,true);CHECK(l.r.state()==State::Failed&&l.r.reason()=="the boss won"&&!l.r.storyDone());
    // The room never opened: the run fails (it was the whole job).
    Walk n(j,Mode::Race);go(n);for(int i=0;i<320;++i)n.at(500,500);CHECK(n.r.state()==State::Failed&&n.r.reason()=="the private room never opened");
    // The glue could not post it: the run fails with why.
    Walk g(j,Mode::Race);go(g);g.r.storyRefused("off here",g.out);CHECK(g.r.state()==State::Failed&&g.r.reason().find("off here")!=std::string::npos);
}
static void storyOrder(){
    using mod::jobrunner::OrderSeen;using mod::jobrunner::OrderWatch;
    const std::string text=canonical(must(storyDoc("order-36330")));
    mod::jobaction::Facts f;f.limit=Tier::Message;f.cargoCommands=true;f.inWorld=true;
    // A boss replay above the server's tier is refused at load; an order is the message tier.
    {mod::jobrunner::Glue g(1);std::string why;CHECK(!g.load(canonical(must(storyDoc("boss-octopus"))),"race",f,&why)&&why.find("boss")!=std::string::npos);}
    mod::jobrunner::Glue g(1);std::string why;CHECK(g.load(text,"race",f,&why));
    CHECK(g.storyOrder()==0x36330);
    uint64_t now=1000;auto sample=[&](){Sample s;s.ms=now+=100;s.at={10,0,10};s.flagsKnown=true;s.vitals=Vitals::Ok;g.tick(s,f,now);};
    sample();CHECK(g.runner()->state()==State::Ready);
    CHECK(g.go(now,false).find("not read")!=std::string::npos);
    OrderSeen o;o.found=true;o.detail=2;o.state=4;g.orderSeen(o,now);CHECK(g.go(now,false).find("not available")!=std::string::npos);
    o.detail=0;o.state=1;g.orderSeen(o,now);CHECK(g.go(now,false).find("not a standard")!=std::string::npos);   // a main order
    o.found=false;g.orderSeen(o,now);CHECK(g.go(now,false).find("no order")!=std::string::npos);
    o={};o.found=true;o.detail=2;o.state=1;o.units=2;g.orderSeen(o,now);
    CHECK(g.go(now,false).empty());
    for(int i=0;i<60&&g.runner()->state()!=State::Running;++i)sample();
    CHECK(g.runner()->state()==State::Running);
    auto posts=g.takePosts();CHECK(posts.size()==1&&posts[0].file=="puppet.cargo"&&posts[0].text=="order 222000");
    // Completed without ever being under way (a stale read): not done.
    o.state=1;o.result=4;g.orderSeen(o,now);sample();CHECK(g.runner()->state()==State::Running&&!g.runner()->storyDone());
    o.state=4;o.result=2;g.orderSeen(o,now);sample();CHECK(g.order().started());
    o.delivered=1;g.orderSeen(o,now);o.delivered=2;g.orderSeen(o,now);sample();CHECK(g.runner()->state()==State::Running);
    o.state=16;o.result=4;g.orderSeen(o,now);sample();sample();
    CHECK(g.runner()->state()==State::Finished&&g.statusJson().find("\"done\":true")!=std::string::npos);
    bool told=false;for(auto& l:g.takeLog())told|=l.find("2 of 2 cases delivered")!=std::string::npos;CHECK(told);
    // Given up, failed, never started.
    auto run=[&](uint16_t endState,uint64_t waitMs,const std::string& reason){
        mod::jobrunner::Glue h(1);std::string w;CHECK(h.load(text,"coop",f,&w));uint64_t t=1000;
        auto s=[&](){Sample q;q.ms=t+=100;q.at={0,0,0};q.flagsKnown=true;q.vitals=Vitals::Ok;h.tick(q,f,t);};
        OrderSeen x;x.found=true;x.detail=3;x.state=1;s();h.orderSeen(x,t);CHECK(h.go(t,false).empty());
        for(int i=0;i<60&&h.runner()->state()!=State::Running;++i)s();
        if(endState){x.state=4;h.orderSeen(x,t);s();x.state=endState;h.orderSeen(x,t);s();s();}
        else{for(uint64_t e=0;e<=waitMs;e+=500){t+=500;h.orderSeen(x,t);s();}}
        CHECK(h.runner()->state()==State::Failed&&h.runner()->reason().find(reason)!=std::string::npos);};
    run(1,0,"given up");run(8,0,"failed");run(32,0,"cancelled");run(0,mod::jobrunner::OrderStartMs+1000,"did not start");
    // The watch alone.
    OrderWatch w(5);OrderSeen x;x.found=true;x.detail=2;x.state=1;w.see(x,0,nullptr);CHECK(w.ready().empty());w.ask(0);
    x.state=16;x.result=4;std::string said;CHECK(w.see(x,100,&said)==OrderWatch::Step::None);   // never under way
    // The start refused by the glue's gates (no cargo commands here): the run fails with why.
    {mod::jobaction::Facts h=f;h.cargoCommands=false;mod::jobrunner::Glue k(1);std::string w2;CHECK(k.load(text,"race",h,&w2));uint64_t t=1000;
     OrderSeen y;y.found=true;y.detail=2;y.state=1;Sample q;q.ms=t;q.at={0,0,0};q.flagsKnown=true;k.tick(q,h,t);k.orderSeen(y,t);CHECK(k.go(t,false).empty());
     for(int i=0;i<60&&k.runner()->state()==State::Held;++i){q.ms=t+=100;k.tick(q,h,t);}
     q.ms=t+=100;k.tick(q,h,t);
     CHECK(k.runner()->state()==State::Failed&&k.runner()->reason().find("puppet_probe")!=std::string::npos&&k.takePosts().empty());}
    // The lines: the arena's two, and the order request; nothing for an entry that is not verified.
    {using mod::jobaction::storyLine;auto e=storyEntry(CatalogueId,"boss-whale");CHECK(e&&storyLine(*e,0)->text=="privateroom 1"&&storyLine(*e,1)->text=="replaycode 291");
     StoryEntry u=*e;u.verified=false;CHECK(!storyLine(u,0));}
}
static void board(){
    using namespace mod::jobboard;
    std::vector<std::string> lines;Board b([&](const std::string& l){lines.push_back(l);return true;});
    b.story(storyCatalogue());
    b.open(true);CHECK(b.shown()&&lines.size()==1&&lines[0]=="list");
    CHECK(b.body().find("Asking the server")!=std::string::npos);
    const std::string listing=R"({"jobs":[{"id":"ab12cd34ef56","version":2,"digest":"00ff","name":"Socket line","tier":"weather","runs":3,"likes":1,"modes":["race"],"traps":[]},
        {"id":"cd34ef56ab12","version":1,"digest":"11aa","name":"Hill convoy","tier":"message","runs":0,"likes":0,"modes":["coop"],"traps":[]}]})";
    b.community(mod::jobclient::listOf(listing));CHECK(b.communityRows()==2&&b.visible().size()==2);
    CHECK(b.body().find("Socket line (race) - weather, 3 runs, 1 like")!=std::string::npos);
    // A community row's actions.
    b.key(Key::Enter);CHECK(b.level()==1);
    auto c=choices(*b.selected());CHECK(c.size()==4&&c[0].line=="fetch ab12cd34ef56 race"&&c[1].line=="go"&&c[2].line=="board ab12cd34ef56 00ff"&&c[3].line=="like ab12cd34ef56");
    b.key(Key::Enter);CHECK(lines.back()=="fetch ab12cd34ef56 race");
    b.key(Key::Down);b.key(Key::Down);b.key(Key::Enter);CHECK(lines.back()=="board ab12cd34ef56 00ff");
    b.scores("ab12cd34ef56",{"1. Ann 0:42.0 verified"});CHECK(b.body().find("1. Ann 0:42.0")!=std::string::npos);
    b.key(Key::Back);CHECK(b.level()==0);
    // The mode filter.
    b.key(Key::PageDown);CHECK(b.filter()==Filter::Convoy&&b.visible().size()==1&&b.visible()[0].name=="Hill convoy");
    b.key(Key::PageDown);CHECK(b.filter()==Filter::Race&&b.visible().size()==1&&b.visible()[0].name=="Socket line");
    b.key(Key::PageDown);CHECK(b.filter()==Filter::All);
    // The story list: verified rows load, the others say why and post nothing.
    b.key(Key::Right);CHECK(b.source()==Source::Story&&b.visible().size()+1==storyCatalogue().size());
    size_t titan=99,cliff2=99;auto v=b.visible();for(size_t i=0;i<v.size();++i){if(v[i].id=="boss-titan")titan=i;if(v[i].id=="boss-cliff2")cliff2=i;}
    CHECK(titan!=99&&cliff2!=99&&v[titan].why.empty()&&v[cliff2].why.find("not verified")==0);
    for(size_t i=0;i<titan;++i)b.key(Key::Down);
    b.key(Key::Enter);b.key(Key::Enter);CHECK(lines.back()=="story boss-titan coop");
    b.key(Key::Down);b.key(Key::Enter);CHECK(lines.back()=="story boss-titan race");
    b.key(Key::Down);b.key(Key::Enter);CHECK(lines.back()=="go");
    b.key(Key::Back);while(b.row())b.key(Key::Up);for(size_t i=0;i<cliff2;++i)b.key(Key::Down);
    const size_t before=lines.size();b.key(Key::Enter);b.key(Key::Enter);b.key(Key::Down);b.key(Key::Enter);
    CHECK(lines.size()==before&&b.refused()>=1&&b.body().find("Not available")!=std::string::npos);
    // Every line the board posts is one of puppet.job's own verbs.
    for(auto& l:lines){const auto verb=l.substr(0,l.find(' '));CHECK(verb=="list"||verb=="fetch"||verb=="story"||verb=="go"||verb=="board"||verb=="like");}
    b.key(Key::Back);b.key(Key::Back);CHECK(!b.shown());
    // Without the server: the community list says what it needs.
    Board n;n.open(false);CHECK(n.body().find("need the server")!=std::string::npos&&n.posts()==0);
}

// The last run's record (`lastrun`, Glue::lastRunJson): kept after the job is unloaded and over a later load, replaced
// only when another run ends; an abandoned load that never started says so; the referee's verdict joins its own run.
static void lastRun(){
    using namespace mod::jobaction;
    Facts f;f.limit=Tier::Boss;f.cargoCommands=true;f.inWorld=true;f.spawner=true;
    auto sample=[](uint64_t ms,double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    mod::jobrunner::Glue g(1);std::string why;uint64_t ms=1000;
    {auto v=json::parse(g.lastRunJson(ms));CHECK(!v.get("run").boolean(true)&&v.get("outcome").string()=="none"&&!v.get("loaded").boolean(true));}
    CHECK(g.load(example(),"race",f,&why));g.markDry();
    for(double x=0;x<=300&&g.runner()->state()!=State::Finished;x+=0.6){ms+=100;g.tick(sample(ms,x),f,ms);};
    CHECK(g.runner()->state()==State::Finished);
    const uint64_t ended=ms,result=g.runner()->result();
    g.abandon("unloaded",ms+500);g.unload();   // what puppet.job unload does after a finish: the finish stays
    {auto v=json::parse(g.lastRunJson(ended+3000));
     CHECK(v.get("run").boolean()&&v.get("outcome").string()=="finished"&&v.get("started").boolean()&&v.get("dry").boolean());
     CHECK(v.get("time_ms").integer()==int64_t(result)&&v.get("ended_ms").integer()==int64_t(ended)&&v.get("ago_ms").integer()==3000);
     CHECK(v.get("name").string()=="Mountain express"&&v.get("mode").string()=="race"&&v.get("digest").string()==digestHex(must(example()))&&v.get("stages").integer()==2);
     CHECK(!v.get("loaded").boolean(true)&&!v.get("current").boolean(true));}
    g.verdict("verified");CHECK(json::parse(g.lastRunJson(ms)).get("verdict").string()=="verified");
    // A new load keeps the last run until it ends; its verdict is not the old run's.
    CHECK(g.load(example(),"race",f,&why));
    {auto v=json::parse(g.lastRunJson(ms));CHECK(v.get("outcome").string()=="finished"&&v.get("loaded").boolean()&&!v.get("current").boolean(true));}
    ms+=100;g.tick(sample(ms,0),f,ms);g.abandon("unloaded",ms);g.unload();   // loaded, never left the start: abandoned, not started
    {auto v=json::parse(g.lastRunJson(ms));CHECK(v.get("outcome").string()=="abandoned"&&!v.get("started").boolean(true)&&v.get("reason").string()=="unloaded"&&!v.get("dry").boolean(true)&&v.get("verdict").string().empty());}
    // A run under way, then failed: failed with its reason and its time.
    CHECK(g.load(example(),"race",f,&why));
    for(double x=0;x<=30;x+=0.6){ms+=100;g.tick(sample(ms,x),f,ms);};
    {ms+=100;Sample r=sample(ms,31);r.vehicle=true;g.tick(r,f,ms);}
    CHECK(g.runner()->state()==State::Failed);g.unload();
    {auto v=json::parse(g.lastRunJson(ms));CHECK(v.get("outcome").string()=="failed"&&v.get("started").boolean()&&v.get("reason").string()=="rode a vehicle"&&v.get("time_ms").integer()>0);}
}

// Hostile mode (hostile.h): the mode in the format (never a default), the stamina drain and its floor, the shove's target,
// the shoved runner's gate (consent, mode, convoy, safe zones, once, the immunity), a race's places, and two glues
// through a made-up relay: the shove lands once and is answered.
static std::string hostileJob(){return replaceOnce(replaceOnce(example(),"\"modes\":[\"coop\",\"race\"]","\"modes\":[\"race\",\"hostile\"]"),"\"countdown\":false","\"countdown\":true");}
static void hostileMode(){
    namespace h=mod::hostile;namespace bc=ds::broadcast;const auto npos=std::string::npos;
    Job j=must(hostileJob());CHECK(j.has(Mode::Hostile)&&j.has(Mode::Race)&&!j.has(Mode::Coop)&&canonical(j).find("\"modes\":[\"race\",\"hostile\"]")!=npos);
    CHECK(canonical(must(canonical(j)))==canonical(j)&&digestHex(j)!=digestHex(must(replaceOnce(hostileJob(),"\"race\",\"hostile\"","\"race\""))));
    CHECK(!must(example()).has(Mode::Hostile)&&!must(replaceOnce(example(),",\"modes\":[\"coop\",\"race\"]","")).has(Mode::Hostile));   // never a default
    CHECK(!refusal(replaceOnce(example(),"\"modes\":[\"coop\",\"race\"]","\"modes\":[\"hostile\",\"hostile\"]")).empty());
    CHECK(refusal(replaceOnce(example(),"\"modes\":[\"coop\",\"race\"]","\"modes\":[\"coop\",\"race\",\"hostile\"]")).empty());
    // Explicit action rules, strict types, protected teams and digest/paste round trips.
    {auto text=replaceOnce(hostileJob(),"\"pvp\":null","\"pvp\":{\"actions\":[\"shove\",\"battery\"],\"friendly_fire\":false}");
     auto k=must(text);CHECK(k.pvp&&k.pvp->battery&&k.pvp->shove&&digestHex(k)!=digestHex(j));
     CHECK(canonical(must(canonical(k)))==canonical(k)&&decodePaste(encodePaste(k))->pvp->battery);
     CHECK(!refusal(replaceOnce(text,"\"friendly_fire\":false","\"friendly_fire\":true")).empty());
     CHECK(!refusal(replaceOnce(text,"\"battery\"","\"stagger\"")).empty());
     CHECK(!refusal(replaceOnce(text,"\"battery\"","\"shove\"")).empty());}
    {h::DamageLedger d;d.observe({{1,100}},true);d.observe({{1,80}},true);d.observe({{1,50}},false);d.observe({{1,50}},true);
     CHECK(d.known&&d.own==20&&d.total==50);d.observe({},true);d.observe({{1,100}},true);CHECK(d.own==20&&d.total==50);}
    // The drain: 40 % of the maximum, never below 20 %, nothing from a gauge at its floor or not sane.
    CHECK(h::drained(100,100)==60.f&&h::drained(30,100)==20.f&&!h::drained(20,100)&&!h::drained(10,100));
    CHECK(!h::drained(std::nanf(""),100)&&!h::drained(50,0)&&!h::drained(150,100)&&!h::drained(-1,100));
    // The real gauge writer against fake memory: battery only, sane gauges, writable memory and readback.
    {std::map<uint64_t,std::vector<uint8_t>> memory;unsigned writes=0;
     auto put=[&](uint64_t at,const void* value,size_t n){auto p=static_cast<const uint8_t*>(value);memory[at]={p,p+n};};
     auto read=[&](uint64_t at,void* value,size_t n){auto i=memory.find(at);if(i==memory.end()||i->second.size()!=n)return false;std::memcpy(value,i->second.data(),n);return true;};
     auto poke=[&](uint64_t at,const void* value,size_t n){++writes;put(at,value,n);};
     auto allow=[](uint64_t,size_t){return true;};
     const uint64_t entity=0x1000,status=0x8000,battery=0xc000;uint64_t pointer=battery;
     float stamina=100,full=100,charge=1000,maxCharge=1000;
     put(entity+0x54c8,&pointer,8);put(status+0x110,&stamina,4);put(status+0x104,&full,4);put(battery+0x4810,&charge,4);put(battery+0x4814,&maxCharge,4);
     auto effect=h::applyDrain(entity,status,true,read,allow,poke);CHECK(effect.refused.empty()&&effect.before==1000&&effect.after==600&&writes==1);
     read(status+0x110,&stamina,4);CHECK(stamina==100);
     effect=h::applyDrain(entity,status,true,read,[](uint64_t,size_t){return false;},poke);CHECK(!effect.refused.empty()&&writes==1);
     effect=h::applyDrain(entity,status,true,read,allow,[](uint64_t,const void*,size_t){});CHECK(!effect.refused.empty()&&writes==1);
     charge=200;put(battery+0x4810,&charge,4);CHECK(!h::applyDrain(entity,status,true,read,allow,poke).refused.empty()&&writes==1);
     maxCharge=std::nanf("");put(battery+0x4814,&maxCharge,4);CHECK(!h::applyDrain(entity,status,true,read,allow,poke).refused.empty()&&writes==1);}
    // The target: the nearest runner of the convoy within 3 m.
    std::vector<h::Rival> rv{{7,{2,0,0},true},{8,{1,0,0},true},{9,{10,0,0},true}};
    CHECK(h::target({0,0,0},rv,{7,9})==std::optional<uint64_t>(7));   // 8 is nearer, but not in this race
    CHECK(!h::target({0,0,0},rv,{9}));                                 // 9 is 10 m away
    // The shoved runner's gate.
    h::Facts f;f.optedIn=true;f.hostileRun=true;f.running=true;f.team=5;f.inWorld=true;
    const uint32_t s1=bc::hostileSerial(5,1),s2=bc::hostileSerial(5,2);
    {h::Gate g;auto o=f;o.optedIn=false;CHECK(!g.accept(7,s1,o,1000).empty());}
    {h::Gate g;auto o=f;o.hostileRun=false;CHECK(!g.accept(7,s1,o,1000).empty());}
    {h::Gate g;auto o=f;o.safeZone=true;CHECK(!g.accept(7,s1,o,1000).empty());}
    {h::Gate g;auto o=f;o.running=false;CHECK(!g.accept(7,s1,o,1000).empty());}
    {h::Gate g;CHECK(!g.accept(7,bc::hostileSerial(6,1),f,1000).empty());}   // another convoy's
    {h::Gate g;CHECK(g.accept(7,s1,f,1000).empty());
     CHECK(g.accept(8,s2,f,5000).find("a moment ago")!=npos);              // the immunity
     CHECK(g.accept(7,s1,f,20000).find("already")!=npos);                  // once
     CHECK(g.accept(7,s2,f,20000).empty());}
    // Places: ahead by score until someone finishes; first finished first; those out not counted.
    std::map<uint64_t,h::Standing> st{{7,{2,false,false,0}},{8,{5,false,true,0}},{9,{1,false,false,0}}};
    h::Standing me{1,false,false,0};CHECK(h::place(me,st)==2&&h::field(st)==3);
    me.finished=true;me.finishedAt=500;CHECK(h::place(me,st)==1);
    st[7].finished=true;st[7].finishedAt=400;CHECK(h::place(me,st)==2);
    {std::map<uint64_t,h::Standing> level;level[3].score=2;level[3].scoreAt=900;h::Standing mine;mine.score=2;mine.scoreAt=1000;CHECK(h::place(mine,level)==2);mine.scoreAt=800;CHECK(h::place(mine,level)==1);level[3].scoreAt=0;mine.scoreAt=1000;CHECK(h::place(mine,level)==1);}   // level: who was there first
    // The glue: off unless this player opted in (and the server's policy says on, jobclient.h apply).
    mod::jobaction::Facts fa;fa.limit=Tier::Boss;fa.inWorld=true;
    {mod::jobrunner::Glue g(1);std::string why;CHECK(!g.load(hostileJob(),"hostile",fa,&why)&&why.find("hostile mode is off")!=npos);}
    {mod::jobaction::Facts o=fa;o.hostile=true;mod::jobclient::Policy p;p.hostile=false;mod::jobclient::apply(p,o);
     mod::jobrunner::Glue g(1);std::string why;CHECK(!g.load(hostileJob(),"hostile",o,&why));}
    fa.hostile=true;
    mod::jobrunner::Glue a(1),b(2);std::string why;CHECK(a.load(hostileJob(),"hostile",fa,&why)&&b.load(hostileJob(),"hostile",fa,&why));
    uint64_t ms=1000;double ax=0,bx=0;
    auto sample=[&](double x){Sample s;s.ms=ms;s.at={x,10,0};s.flagsKnown=true;s.vitals=Vitals::Ok;s.cases=3;return s;};
    std::vector<mod::jobrunner::SignalIn> hits;   // the hits the made-up relay passed, kept to repeat one
    auto pass=[&](mod::jobrunner::Glue& from,uint64_t id,mod::jobrunner::Glue& to){
        for(auto& x:from.signals()){mod::jobrunner::SignalIn n{id,id==1?"Ann":"Bob",x.kind,x.serial,x.target};
            if(x.kind==bc::SignalKind::HostileHit)hits.push_back(n);
            if(x.kind!=bc::SignalKind::RaceStart)to.signal(n,ms);}   // JobJoin too: a convoy takes events only from its members
        from.sent(from.signals().size());};
    auto step=[&](){ms+=100;a.tick(sample(ax),fa,ms);b.tick(sample(bx),fa,ms);pass(a,1,b);pass(b,2,a);};
    step();step();CHECK(a.runner()->state()==State::Ready&&b.runner()->state()==State::Ready);
    CHECK(a.go(ms,true).empty());const uint32_t d32=a.signals().back().serial;a.sent(a.signals().size());
    for(auto* g:{&a,&b})g->signal({1,"Ann",bc::SignalKind::RaceGo,d32,0},ms);
    for(int i=0;i<60;++i)step();
    CHECK(a.runner()->state()==State::Running&&b.runner()->state()==State::Running&&a.runner()->team()==b.runner()->team()&&a.runner()->team()!=0);
    CHECK(!a.shove({0,10,0},{{2,{1,10,0},true}},ms,true).empty());
    b.signal({1,"Ann",bc::SignalKind::HostileBattery,bc::hostileSerial(b.runner()->team(),99),2},ms);
    CHECK(b.takeHits().empty());
    // In the start zone nobody can be shoved (a shove sent there is refused by the shoved runner's game).
    CHECK(a.shove({0,10,0},{{2,{1,10,0},true}},ms).empty());pass(a,1,b);
    CHECK(b.takeHits().empty()&&b.statusJson().find("\"hits_refused\":2")!=npos);
    // Out of the start zone, side by side: a shove at Bob 2 m away lands once and is answered; the next is too soon.
    while(ax<20){ax+=0.6;bx+=0.6;step();}
    ms+=2000;step();
    CHECK(a.shove({ax,10,0},{{2,{bx+2,10,0},true}},ms).empty());   // Bob is 2 m away
    hits.clear();pass(a,1,b);CHECK(hits.size()==1);
    auto got=b.takeHits();CHECK(got.size()==1&&got[0].source==1);
    if(got.size()==1)b.landed(got[0],100,60);
    pass(b,2,a);CHECK(a.statusJson().find("\"landed_out\":1")!=npos&&b.statusJson().find("\"hits_landed\":1")!=npos);
    if(!hits.empty()){ms+=11000;b.signal(hits[0],ms);CHECK(b.takeHits().empty());}   // the same shove again: nothing
    CHECK(!a.shove({ax,10,0},{{2,{bx+5,10,0},true}},ms+2000).empty());              // 5 m: out of reach
    CHECK(!a.shove({ax,10,0},{{3,{bx+1,10,0},true}},ms+2000).empty());              // not a runner of this race
    a.bossTotals(10,20,true);a.bossTotals(20,60,true);
    {auto score=json::parse(a.scoreJson());CHECK(score.get("hits_landed").integer()==1&&score.get("hits_taken").integer()==0);
     CHECK(score.get("boss_damage_milli").integer()==10000&&score.get("boss_total_milli").integer()==40000&&score.get("boss_share_bp").integer()==2500);}
    {mod::jobclient::Reporter report("000000000001",1,digestHex(j),"hostile",a.runner()->team());
     auto start=report.next(ms);CHECK(start.has_value());if(start)report.answer(*start,{200,"{\"run\":\"run-1\"}"},ms);
     report.end("finished",a.runner()->elapsed(),"track",a.scoreJson());auto result=report.next(ms);
     CHECK(result&&json::parse(result->body).get("score").get("hits_landed").integer()==1);}
    // Places: Ann reaches Ridge first: Bob's caption says he is second of two.
    while(ax<101){ax+=0.6;step();}
    CHECK(b.telop({bx,10,0},ms).find("Hostile race - place 2 of 2")!=npos&&a.telop({ax,10,0},ms).find("place 1 of 2")!=npos);
    CHECK(a.load(hostileJob(),"hostile",fa,&why));CHECK(json::parse(a.scoreJson()).get("hits_landed").integer()==0);
}
// A points match of two games: a zone held alone gives a point a second, a rival in it stops both, the first there ends it for both.
void pointsMatch(){
    std::string why;const auto j=parse(R"({"format":4,"name":"Hill","start":{"at":[0,10,0],"countdown":false},"modes":["race","coop"],"areas":[{"id":"z1","circle":{"at":[50,10,0],"radius":20},"capture":true}],"checkpoints":[{"id":"c1","at":[100,10,0]}],"stages":[{"id":"s1","objectives":[{"points":{"to":30,"seconds":120}}]}]})",&why);
    CHECK(j&&pointsOf(*j));if(!j){std::puts(why.c_str());return;}
    for(const Mode m:{Mode::Race,Mode::Coop}){
        Runner a(*j,1,m),b(*j,2,m);a.hold(500,77);b.hold(500,77);uint64_t ms=1000;double xa=0,xb=0;
        auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;Out oa,ob;Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={xa,10,0};a.feed(s,oa);s.at={xb,10,0};b.feed(s,ob);
            for(auto& e:oa.send)b.remote(e,ob);for(auto& e:ob.send)a.remote(e,oa);}};
        step(80);CHECK(a.state()==State::Running&&b.state()==State::Running);
        xa=50;step(60);const unsigned first=a.points();CHECK(first>=5&&first<=6&&b.points()==0);
        if(m==Mode::Race)CHECK(b.pointsRival()+1>=first&&a.target()&&a.target()->first=="Zone");
        xb=50;step(50);
        if(m==Mode::Race){CHECK(a.points()<=first+1&&b.points()==0&&a.objectiveLine({50,10,0}).find("contested")!=std::string::npos);}
        else CHECK(a.points()+b.points()<=first+6);                                      // one of them counts, not both
        xb=100;step(20);CHECK(b.points()==(m==Mode::Race?10u:10u));                      // the checkpoint, once
        step(20);CHECK(b.points()==10);
        step(300);CHECK(a.state()==State::Finished&&b.state()==State::Finished&&taken(a)&&taken(b));
        if(m==Mode::Race)CHECK(a.points()>=30&&b.points()==10&&b.pointsRival()>=30);else CHECK(b.pointsTeam()>=30&&b.pointsTeam()<=32);}
    // Dead in the zone, or in the Seam under it: he neither scores nor contests; back on his feet he does both.
    {Runner a(*j,1,Mode::Race),b(*j,2,Mode::Race);a.hold(500,77);b.hold(500,77);uint64_t ms=1000;uint64_t fb=0;double x=0;bool out=false;
     auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;Out oa,ob;Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,0};a.feed(s,oa);s.flags=fb;s.out=out;b.feed(s,ob);for(auto& e:oa.send)b.remote(e,ob);for(auto& e:ob.send)a.remote(e,oa);}};
     step(20);for(;x<45;x+=0.6)step(1);step(20);const unsigned both=a.points();step(30);CHECK(a.points()<=both+1&&b.points()==0);
     fb=uint64_t(1)<<9|uint64_t(1)<<42;step(10);const unsigned from=a.points();step(50);CHECK(a.points()>=from+4&&b.points()==0);
     fb=0;step(10);const unsigned again=a.points();step(40);CHECK(a.points()<=again+1&&b.points()==0);
     out=true;step(10);const unsigned gone=a.points();step(30);CHECK(a.points()>=gone+2&&b.points()==0);}   // knocked out (comeback.h): the same
    {Runner r(*j,1,Mode::Race);Out o;uint64_t ms=1000;for(int i=0;i<1400;++i){Sample s;s.ms=ms+=100;s.at={i<20?0.0:30.0*0+20,10,0};s.vitals=Vitals::Ok;s.flagsKnown=true;r.feed(s,o);}CHECK(r.state()==State::Finished&&r.points()==0);}   // the time over
}
// The most a match can give in a minute, one thing that gives points after another: a server refuses whatever goes beyond it, so nothing may be left out (0.10.0,
// live ps6: whoever won at hide and seek was turned away).
void mostPoints(){
    const std::string base=R"({"format":7,"name":"Hill","start":{"at":[0,10,0],"countdown":false},"modes":["race"]MORE,"stages":[{"id":"s1","objectives":[{"points":{"to":300,"seconds":120GOAL}}]}]})";
    const auto most=[&](const std::string& more,const std::string& goal="",uint64_t ms=60000){return pointsMost(must(replaceOnce(replaceOnce(base,"MORE",more),"GOAL",goal)),ms);};
    const std::string plain=R"(,"checkpoints":[{"id":"c1","at":[100,10,0]}])";CHECK(most(plain)==10);
    CHECK(most(R"(,"areas":[{"id":"z1","circle":{"at":[50,10,0],"radius":20},"capture":true},{"id":"z2","circle":{"at":[90,10,0],"radius":5},"capture":true},{"id":"z3","circle":{"at":[9,10,0],"radius":5}}])")==2*63);
    CHECK(most(plain,R"(,"catch":"tag","lead":5)")==10+63&&most(plain,R"(,"catch":"spread","hide":true)",0)==10+3);                       // free all the time
    const auto foes=[](const std::string& kind){return R"(,"triggers":[{"id":"t1","when":{"after":5},"do":[{"spawn":{"kind":")"+kind+R"(","count":1,"at":[20,10,0]}}]},{"id":"t2","when":{"after":6},"do":[{"message":"Look out."}]}])";};
    CHECK(most(foes("soldier"))==PointsTrap&&most(foes("titan"))==PointsBoss);
    CHECK(most(R"(,"objects":[{"id":"o1","asset":"pick:crystal","at":[20,10,0],"worth":100,"back":30},{"id":"o2","asset":"pick:crystal","at":[30,10,0],"worth":7}])")==307);
    CHECK(most(plain,"",60000)+63*PointsKnock==most(plain+R"(,"powers":{"giant":300})")&&most(plain+R"(,"pvp":{"actions":["shoot"]})")==10+63*PointsKnock);
    CHECK(most(R"(,"areas":[{"id":"b1","circle":{"at":[-60,10,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,10,0],"radius":9},"side":2}])",R"(,"teams":2,"crate":50)")==21*50);
    CHECK(pointsMost(must(example()),60000)>=20);   // no match: what it could be is of no matter
}
// Two sides of two: a side scores once however many hold the zone, the other side stops it, and its points count together.
void teamMatch(){
    std::string why;const auto j=parse(R"({"format":4,"name":"Sides","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"areas":[{"id":"z1","circle":{"at":[20,10,0],"radius":5},"capture":true}],"stages":[{"id":"s1","objectives":[{"points":{"to":20,"teams":2}}]}]})",&why);
    CHECK(j&&pointsOf(*j)->sides==2);if(!j){std::puts(why.c_str());return;}
    std::vector<Runner> r;for(uint64_t id:{1,2,3,4})r.emplace_back(*j,id,Mode::Race);for(auto& x:r)x.hold(500,77);
    uint64_t ms=1000;double at[4]={0,0,0,0},to[4]={0,0,0,0};
    auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(4);for(int k=0;k<4;++k){at[k]+=std::clamp(to[k]-at[k],-0.6,0.6);Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={at[k],10,0};r[size_t(k)].feed(s,o[size_t(k)]);}
        for(int k=0;k<4;++k)for(auto& e:o[size_t(k)].send)for(int m=0;m<4;++m)if(m!=k)r[size_t(m)].remote(e,o[size_t(m)]);}};
    step(20);CHECK(r[0].side()==0&&r[1].side()==1&&r[2].side()==0&&r[3].side()==1);
    to[0]=to[2]=20;step(40);const unsigned was=r[0].pointsMine();step(50);
    CHECK(r[0].pointsMine()>=was+4&&r[0].pointsMine()<=was+6&&r[2].pointsMine()+1>=r[0].pointsMine()&&r[1].pointsRival()+1>=r[0].pointsMine()&&r[1].pointsMine()==0);
    to[1]=20;step(40);const unsigned stop=r[0].pointsMine();step(40);CHECK(r[0].pointsMine()<=stop+1&&r[3].pointsMine()==0&&r[1].objectiveLine({20,10,0}).find("You are Orange")==0);
    to[1]=0;step(260);for(auto& x:r)CHECK(x.state()==State::Finished&&taken(x));
    CHECK(r[2].sidePlace()==std::make_pair(1u,2u)&&r[3].sidePlace()==std::make_pair(2u,2u));
}
// A match between the sides of the server (../common/factions.h): everybody plays for the one they are on, whoever is on none is dealt out, and who comes later says his own too.
void sidesOfTheServer(){
    const std::string text=R"({"format":8,"name":"Against","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"areas":[{"id":"z1","circle":{"at":[20,10,0],"radius":5},"capture":true},{"id":"b1","circle":{"at":[-60,10,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,10,0],"radius":9},"side":2},{"id":"b3","circle":{"at":[0,10,60],"radius":9},"side":3}],"stages":[{"id":"s1","objectives":[{"points":{"to":20,"teams":3,"factions":true}}]}]})";
    std::string why;const auto j=parse(text,&why);CHECK(j&&pointsOf(*j)->factions&&formatOf(*j)==8&&workOf(*j)==factions::Shared&&eventMode(*j).empty()&&eventMode(must(replaceOnce(text,"\"to\":20","\"to\":20,\"seconds\":300")))=="race");if(!j){std::puts(why.c_str());return;}{auto one=must(replaceOnce(text,"\"to\":20","\"to\":20,\"seconds\":300"));one.after="0123456789ab";CHECK(eventMode(one).empty());one.after.clear();one.faction="mules";CHECK(eventMode(one).empty());one.faction.clear();CHECK(eventMode(one)=="race");}
    const auto c=canonical(*j);CHECK(canonical(must(c))==c&&c.find(R"("teams":3,"factions":true,)")!=std::string::npos);
    CHECK(refusal(replaceOnce(text,"\"teams\":3","\"teams\":2")).find("needs teams 3")!=std::string::npos&&!refusal(replaceOnce(text,"\"factions\":true","\"factions\":1")).empty());
    const auto plain=must(replaceOnce(text,"\"factions\":true","\"factions\":false"));CHECK(canonical(plain).find("factions")==std::string::npos&&workOf(plain)==1&&eventMode(plain).empty());
    CHECK(sideName(*j,1)=="MULEs"&&sideName(*j,1,true)=="MULE"&&sideName(*j,2)=="The Drowned"&&sideName(plain,1)=="Orange"&&sideName(plain,1,true)=="Orange");
    std::vector<Runner> r;for(uint64_t id:{1,2,3,4})r.emplace_back(*j,id,Mode::Race);
    const int on[4]={2,1,-1,2};for(size_t k=0;k<4;++k)r[k].faction(on[k]);
    CHECK(r[0].side()==2&&r[0].base()->id=="b3"&&r[1].side()==1&&r[1].base()->id=="b2");   // before it begins he is told where he will be
    for(auto& x:r)x.hold(500,77);
    uint64_t ms=1000;double at[4]={0,0,0,0},to[4]={0,0,0,0};
    auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(4);for(int k=0;k<4;++k){at[k]+=std::clamp(to[k]-at[k],-0.6,0.6);Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={at[k],10,0};r[size_t(k)].feed(s,o[size_t(k)]);}
        for(int k=0;k<4;++k)for(auto& e:o[size_t(k)].send)for(int m=0;m<4;++m)if(m!=k)r[size_t(m)].remote(e,o[size_t(m)]);}};
    step(20);for(auto& x:r){CHECK(x.side(1)==2&&x.side(2)==1&&x.side(3)==0&&x.side(4)==2);CHECK(x.base(4)->id=="b3");}   // everybody knows everybody's
    CHECK(r[0].ally(4)&&!r[0].ally(2)&&r[1].objectiveLine({0,10,0}).find("You play for MULEs: ")==0);
    r[1].faction(0);step(5);CHECK(r[1].side()==1&&r[0].side(2)==1);   // who changes meanwhile plays this one to its end
    to[0]=to[3]=20;step(330);for(auto& x:r)CHECK(x.state()==State::Finished&&taken(x));
    CHECK(r[3].sidePlace().first==1&&r[1].sidePlace().first!=1);
    Runner alone(plain,1,Mode::Race);alone.faction(2);CHECK(alone.side()==0);Runner odd(*j,1,Mode::Race);odd.faction(7);CHECK(odd.side()==0);
}
// Players who shoot each other (docs/design/shootout.md): who is out says by whom, that one's side has the points, and everyone begins in a base of his own side.
void shootOut(){
    const std::string text=R"({"format":6,"name":"Shoot-out","start":{"at":[0,10,0],"countdown":false},"modes":["hostile"],"areas":[{"id":"b1","circle":{"at":[-60,10,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,10,0],"radius":9},"side":2}],"stages":[{"id":"s1","objectives":[{"points":{"to":40,"teams":2,"back":5}}]}],"pvp":{"actions":["shoot"]}})";
    std::string why;const auto j=parse(text,&why);CHECK(j&&shoots(*j)&&formatOf(*j)==6&&!wild(*j));if(!j){std::puts(why.c_str());return;}
    const auto c=canonical(*j);CHECK(canonical(must(c))==c&&c.find("{\"format\":6,")==0&&c.find(R"("radius":9},"side":2})")!=std::string::npos&&c.find(R"("actions":["shoot"])")!=std::string::npos);
    auto with=[&](const std::string& a,const std::string& b){return replaceOnce(text,a,b);};
    CHECK(!refusal(with("\"side\":2","\"side\":5")).empty()&&!refusal(with("\"side\":2","\"side\":2,\"capture\":true")).empty()&&!refusal(with("[\"shoot\"]","[\"shove\"]")).empty()&&refusal(with("[\"shoot\"]","[\"shoot\",\"shove\"]")).empty());
    std::vector<Runner> r;for(uint64_t id:{11,12,13,14})r.emplace_back(*j,id,Mode::Hostile);for(auto& x:r)x.hold(500,77);uint64_t ms=1000;
    std::vector<Knock> told;auto pass=[&](std::vector<Out>& o){for(int k=0;k<4;++k)for(auto& e:o[size_t(k)].send)for(int m=0;m<4;++m)if(m!=k){Out x;r[size_t(m)].remote(e,x);r[size_t(m)].remote(e,x);for(auto& q:x.knocks)if(m==1)told.push_back(q);}};   // each twice: signals come again
    auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(4);for(int k=0;k<4;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};r[size_t(k)].feed(s,o[size_t(k)]);}pass(o);}};
    step(20);CHECK(r[0].side()==0&&r[1].side()==1&&r[0].base()&&r[0].base()->id=="b1"&&r[3].base()->id=="b2"&&r[0].base(12)->id=="b2"&&r[0].sheltered(r[0].self(),{-55,10,3})&&!r[0].sheltered(r[0].self(),{0,10,0})&&!r[0].sheltered(r[1].self(),{-55,10,3}));
    CHECK(r[0].foe(12)&&!r[0].foe(13)&&!r[0].foe(11)&&!r[0].foe(99));
    CHECK(!r[0].ally(12)&&r[0].ally(13)&&!r[0].ally(11)&&!r[0].ally(99));   // his side, without himself and strangers
    auto out=[&](int who,uint64_t by){std::vector<Out> o(4);r[size_t(who)].knocked(by,ms,o[size_t(who)]);pass(o);};
    out(1,11);step(12);CHECK(r[0].points()==PointsKnock&&r[2].pointsMine()==PointsKnock&&r[1].pointsRival()==PointsKnock&&r[1].points()==0&&told.empty());   // his own he knows already
    out(0,0);step(12);CHECK(r[1].points()==0&&told.size()==1&&told[0].who==11&&told[0].by==0);          // a fall: nobody has it
    out(0,13);step(12);CHECK(r[2].points()==0&&told.size()==2&&told[1].by==13);                         // his own side: nothing for it
    out(3,13);step(12);CHECK(r[2].points()==PointsKnock);for(auto& x:r)CHECK(x.state()==State::Finished&&taken(x));  // 40 together
    // Without sides the bases are dealt out one after the other, and a job without any has none.
    const auto alone=must(replaceOnce(text,"\"teams\":2,",""));Runner a(alone,5,Mode::Hostile);CHECK(a.base()&&a.base(5)->id=="b1");CHECK(!Runner(must(R"({"format":4,"name":"W","start":{"at":[0,0,0]},"checkpoints":[{"id":"c1","at":[50,0,0]}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})"),5,Mode::Race).base());
    std::set<uint16_t> tags;for(uint64_t id=200;id<232;++id)tags.insert(playerTag(id));CHECK(tags.size()==32&&!tags.count(0)&&playerTag(0)!=0);
}
// Crates that sides steal from each other (raid.h) in a whole match: every game has them in the same place, whoever brings one home has the points, and nothing is lost for good.
void steals(){namespace raid=mod::raid;
    const std::string text=R"({"format":6,"name":"Steal","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"areas":[{"id":"b1","circle":{"at":[-60,10,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,12,0],"radius":9},"side":2}],"stages":[{"id":"s1","objectives":[{"points":{"to":100,"teams":2,"back":5,"crate":50}}]}]})";
    std::string why;const auto j=parse(text,&why);CHECK(j&&pointsOf(*j)->crate==50&&formatOf(*j)==6);if(!j){std::puts(why.c_str());return;}
    const auto c=canonical(*j);CHECK(canonical(must(c))==c&&c.find(R"("crate":50}})")!=std::string::npos);
    auto with=[&](const std::string& a,const std::string& b){return replaceOnce(text,a,b);};
    CHECK(refusal(with("\"side\":2","\"side\":1")).find("a base for every side")!=std::string::npos&&refusal(with("\"teams\":2,","")).find("needs teams")!=std::string::npos&&!refusal(with(":50}",":9}")).empty()&&!refusal(with(":50}",":501}")).empty());
    {const auto zone=[&](const std::string& a,const std::string& b){return must(replaceOnce(with(a,b),"\"side\":1}","\"side\":1},{\"id\":\"z1\",\"circle\":{\"at\":[0,10,0],\"radius\":5},\"capture\":true}"));};
     const auto none=zone(",\"crate\":50","");CHECK(canonical(zone(":50}",":0}"))==canonical(none)&&canonical(none).find("crate")==std::string::npos);}
    CHECK(refusal(with(",\"crate\":50","")).find("nothing gives points")!=std::string::npos);
    std::vector<Runner> r;for(uint64_t id:{21,22,23,24})r.emplace_back(*j,id,Mode::Race);for(auto& x:r)x.hold(500,77);uint64_t ms=1000;
    double at[4]={0,0,0,0};bool out[4]={},drives[4]={},page[4]={};std::vector<Raided> news[4];
    auto step=[&](int n){for(int i=0;i<n;++i){ms+=250;std::vector<Out> o(4);for(int k=0;k<4;++k)for(int m=0;m<4;++m)if(m!=k)r[size_t(k)].sees(r[size_t(m)].self(),{at[m],10,0});
        for(int k=0;k<4;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={at[k],10,0};s.out=out[k];s.vehicle=drives[k];s.inWorld=!page[k];r[size_t(k)].feed(s,o[size_t(k)]);}
        for(int k=0;k<4;++k){for(auto& e:o[size_t(k)].send)for(int m=0;m<4;++m)if(m!=k){Out x;r[size_t(m)].remote(e,x);r[size_t(m)].remote(e,x);for(auto& q:x.raids)news[m].push_back(q);}for(auto& q:o[size_t(k)].raids)news[k].push_back(q);}}};
    auto go=[&](int k,double x){while(at[k]!=x){at[k]+=std::clamp(x-at[k],-10.,10.);step(1);}step(3);};   // on foot, not from one place to another at once
    auto told=[&](int k,uint64_t who,raid::Did did,unsigned side){size_t n=0;for(auto& q:news[k])n+=q.who==who&&q.what.did==did&&q.what.side==side;return n;};auto all=[&](auto f){bool ok=true;for(auto& x:r)ok&=f(x.raid().crates());return ok;};
    step(8);CHECK(r[0].side()==0&&r[1].side()==1&&r[0].raid().on()&&all([](auto& c){return c[0].there&&c[1].there&&!c[2].there&&c[0].is==raid::Is::Home&&c[1].home[0]==60&&c[1].home[1]==12;}));
    CHECK(r[0].target()&&r[0].target()->first=="Orange crate"&&r[1].target()->first=="Blue crate"&&r[0].objectiveLine({0,10,0}).find("Orange crate: 60 m")!=std::string::npos);
    go(0,59);CHECK(all([](auto& c){return c[1].is==raid::Is::Carried&&c[1].by==21;})&&r[0].target()->first=="Your base"&&r[1].target()->first=="Your crate");for(int k=0;k<4;++k)CHECK(told(k,21,raid::Did::Took,1)==1);
    go(0,20);CHECK(all([](auto& c){return std::fabs(c[1].at[0]-20)<.1;})&&std::fabs(r[1].target()->second.x-20)<.1);page[0]=true;step(4);CHECK(r[2].raid().carries(21)==1u);page[0]=false;   // a look at the map
    go(0,-59);CHECK(r[0].points()==50&&r[2].pointsMine()==50&&r[1].pointsRival()==50&&all([](auto& c){return c[1].is==raid::Is::Home;}));for(int k=0;k<4;++k)CHECK(told(k,21,raid::Did::Brought,1)==1);
    // Orange takes the blue one, is knocked out on the way, and blue sends it home; then he loses it to a truck, and it goes home by itself.
    go(1,-58);CHECK(all([](auto& c){return c[0].is==raid::Is::Carried&&c[0].by==22;}));go(1,5);out[1]=true;at[1]=60;step(3);   // and is set down in his base at once
    CHECK(all([](auto& c){return c[0].is==raid::Is::Lies&&std::fabs(c[0].at[0]-5)<.1;})&&r[0].target()->first=="Your crate");
    go(2,6);CHECK(all([](auto& c){return c[0].is==raid::Is::Home;})&&told(1,23,raid::Did::SentHome,0)==1);out[1]=false;go(2,0);
    go(1,-58);go(1,10);drives[1]=true;step(2);CHECK(all([](auto& c){return c[0].is==raid::Is::Lies;}));go(1,80);step(int(raid::LiesMs/250)+4);CHECK(all([](auto& c){return c[0].is==raid::Is::Home;}));drives[1]=false;
    // Whoever leaves the match with one loses it where he was.
    go(3,-58);CHECK(r[0].raid().carries(24)==0u);go(3,0);{TeamEvent e;e.player=24;e.kind=EventKind::Failed;e.arg=0xffff;for(int m=0;m<3;++m){Out x;r[size_t(m)].remote(e,x);}Out x;Sample s;s.ms=ms+=250;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={at[0],10,0};r[0].feed(s,x);}CHECK(r[0].raid().crates()[0].is==raid::Is::Lies&&r[0].raid().crates()[0].at[0]==0);
    // A second one, and blue has won. Alone or as a convoy there are none.
    go(0,60);go(0,-60);step(4);CHECK(r[0].state()==State::Finished&&r[1].state()==State::Finished&&taken(r[0])&&taken(r[1])&&r[0].sidePlace()==std::make_pair(1u,2u));
    Runner lone(*j,5,Mode::Race);lone.hold(500,0);{uint64_t t=1000;for(int i=0;i<30;++i){Out x;Sample s;s.ms=t+=250;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={i<4?0:i<20?60.:-60.,10,0};lone.feed(s,x);}}CHECK(lone.points()==50);   // to try it out by himself
}
// People who stand in a job (docs/design/people.md): what a document may say of them, and what follows when somebody has heard one out or given an answer.
void people(){namespace personkinds=mod::personkinds;
    const std::string text=R"({"format":6,"name":"Marta","start":{"at":[0,10,0],"countdown":false},"modes":["coop","race"],"checkpoints":[{"id":"c1","at":[500,10,0]}],"objects":[{"id":"o1","asset":"shelter","at":[5,10,5]},)"
        R"({"id":"p1","asset":"person:prepper","at":[3,10,0],"yaw":180,"lift":4,"pose":"sit","name":"Old Marta","talk":{"lines":["You made it.","Will you go round?"],"answers":["I will","Not today"],"call":"Over here!"}},{"id":"p2","asset":"person:fragile","at":[9,10,0],"looks":false}],)"
        R"("stages":[{"id":"s1","objectives":[{"talk":"p1"},{"reach":["c1"]}]}],"triggers":[{"id":"t1","when":{"talk":"p1"},"do":[{"message":"Heard."}]},{"id":"t2","when":{"talk":"p1","answer":2},"once":false,"every":10,"do":[{"message":"Not today, then."}]},{"id":"t3","when":{"talk":"p1","answer":1},"do":[{"message":"Off you go."}]}]})";
    std::string why;const auto j=parse(text,&why);CHECK(j&&formatOf(*j)==6&&peopleOf(*j)==2&&personIndex(*j,"p2")==1&&personIndex(*j,"o1")==-1&&!personOf(*j,"o1"));if(!j){std::puts(why.c_str());return;}
    const auto* p=personOf(*j,"p1");CHECK(p&&p->pose=="sit"&&p->lift==4&&p->looks&&p->talk.lines.size()==2&&p->talk.answers[1]=="Not today"&&callName(*p)=="Old Marta"&&callName(*personOf(*j,"p2"))=="Fragile"&&!personOf(*j,"p2")->looks&&p->fixed());
    const auto c=canonical(*j);CHECK(canonical(must(c))==c&&c.find(R"("talk":{"lines":["You made it.","Will you go round?"],"answers":["I will","Not today"],"call":"Over here!"})")!=std::string::npos&&c.find(R"("asset":"person:fragile","at":[9,10,0],"yaw":0,"looks":false,)")==std::string::npos&&c.find(R"("looks":false})")!=std::string::npos&&c.find(R"({"talk":"p1","answer":2})")!=std::string::npos);
    CHECK(rulesText(*j).find("Old Marta")==std::string::npos&&rulesText(*j).find("Will you go round?")!=std::string::npos);
    auto with=[&](const std::string& a,const std::string& b){return replaceOnce(text,a,b);};auto says=[&](const std::string& a,const std::string& b,const char* what){return refusal(with(a,b)).find(what)!=std::string::npos;};
    CHECK(says("person:prepper","person:nobody","nobody called")&&says("person:prepper","person:sam","nobody called")&&says("person:prepper","person:fragile_naked","nobody called")&&says("person:prepper","person:sam_child","nobody called")&&says("person:prepper","person:Fragile","nobody called"));
    CHECK(says("\"pose\":\"sit\"","\"pose\":\"fly\"","no such pose")&&says("\"answer\":2","\"answer\":3","takes no answer 3")&&says("{\"talk\":\"p1\"},{\"reach\"","{\"talk\":\"p2\"},{\"reach\"","nothing to say")&&says("{\"talk\":\"p1\"},{\"reach\"","{\"talk\":\"p9\"},{\"reach\"","nobody called p9")&&says("\"lines\":[\"You made it.\",\"Will you go round?\"]","\"lines\":[]","something to answer"));
    CHECK(!refusal(with("\"You made it.\"","\"\"")).empty()&&!refusal(with("\"You made it.\"","\""+std::string(personkinds::LineMax+1,'a')+"\"")).empty()&&refusal(with("\"You made it.\"","\""+std::string(personkinds::LineMax,'a')+"\"")).empty()&&!refusal(with("[\"I will\",\"Not today\"]","[\"1\",\"2\",\"3\",\"4\"]")).empty());
    CHECK(canonical(must(with("\"pose\":\"sit\"","\"pose\":\"stand\""))).find("\"pose\"")==std::string::npos);
    {std::string many;for(size_t i=0;i<=personkinds::PeopleMax;++i)many+=(i?",":"")+std::string(R"({"id":"x)")+std::to_string(i)+R"(","asset":"person:guard","at":[1,2,3]})";const auto full=with("{\"id\":\"o1\",\"asset\":\"shelter\",\"at\":[5,10,5]}",many);CHECK(refusal(full).find("people")!=std::string::npos);}
    // Two together: the one talks, both have it done; what an answer sets off comes once or each time, as the trigger says.
    for(const Mode mode:{Mode::Coop,Mode::Race}){std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(*j,id,mode);for(auto& x:r)x.hold(500,77);uint64_t ms=1000;std::vector<std::string> heard[2];
        auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(2);for(int k=0;k<2;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};r[size_t(k)].feed(s,o[size_t(k)]);}
            for(int k=0;k<2;++k){for(auto& e:o[size_t(k)].send){Out x;r[size_t(1-k)].remote(e,x);r[size_t(1-k)].remote(e,x);for(auto& n:x.notes)heard[1-k].push_back(n.text);}for(auto& n:o[size_t(k)].notes)heard[k].push_back(n.text);}}};
        auto talk=[&](int k,const char* who,unsigned a){Out o;r[size_t(k)].talked(who,a,o);for(auto& e:o.send){Out x;r[size_t(1-k)].remote(e,x);}step(3);};auto times=[&](int k,const char* t){return std::count(heard[k].begin(),heard[k].end(),std::string(t));};
        step(5);CHECK(r[0].target()&&r[0].target()->first=="Old Marta"&&r[0].objectiveLine({0,10,0})=="Talk to Old Marta: 3 m"&&r[0].seeks()&&r[0].seeks()->id=="p1"&&!r[0].heardOut("p1"));
        talk(0,"p1",2);CHECK(r[0].heardOut("p1")&&times(0,"Not today, then.")==1&&times(0,"Heard.")==1&&times(0,"Off you go.")==0);CHECK(r[1].heardOut("p1")==(mode==Mode::Coop));
        CHECK(r[0].target()->first!="Old Marta"&&(r[1].target()->first=="Old Marta")==(mode==Mode::Race));
        step(110);talk(0,"p1",2);CHECK(times(0,"Not today, then.")==2&&times(0,"Heard.")==1);talk(0,"p1",1);CHECK(times(0,"Off you go.")==1);talk(0,"nobody",1);talk(0,"p2",0);CHECK(times(0,"Heard.")==1);
        talk(1,"p1",1);CHECK(r[1].heardOut("p1")&&times(1,"Off you go.")==(mode==Mode::Race?1:0));}                            // in a convoy that has happened already
    // One of several conditions: the other one may come first.
    {const auto two=must(with(R"({"id":"t3","when":{"talk":"p1","answer":1},)",R"({"id":"t3","when":{"after":2,"since":"start"},"also":[{"talk":"p1","answer":1}],)"));Runner a(two,5,Mode::Race);a.hold(500,0);uint64_t t=1000;size_t n=0;auto go=[&](int k){for(int i=0;i<k;++i){Out o;Sample s;s.ms=t+=100;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};a.feed(s,o);for(auto& x:o.notes)n+=x.text=="Off you go.";}};
     go(40);CHECK(n==0);Out o;a.talked("p1",2,o);go(3);CHECK(n==0);a.talked("p1",1,o);go(3);CHECK(n==1);}
    // A race with somebody to hear out: no track shows that, so its time is the track's, neither shorter nor longer, and the rules hold all along.
    {CHECK(endsUnseen(*j)&&!endsUnseen(must(with(R"({"talk":"p1"},{"reach":["c1"]})",R"({"reach":["c1"]})"))));
     const auto ends=must(with(R"({"talk":"p1"},{"reach":["c1"]})",R"({"reach":["c1"]}]},{"id":"s2","objectives":[{"talk":"p1"})"));Runner r(ends,5,Mode::Race);r.hold(500,0);uint64_t ms=1000;Out o;auto at=[&](double x){Sample s;s.ms=ms+=100;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,0};r.feed(s,o);};
     for(double x=0;x<=500;x+=.6)at(x);for(double x=500;x>=3;x-=.6)at(x);CHECK(r.state()==State::Running);r.talked("p1",1,o);at(3);CHECK(r.state()==State::Finished&&taken(r));
     Track t{digest32(ends),r.result(),r.track()};CHECK(verify(ends,t,Mode::Race).empty());auto x=t;x.claimedMs-=10000;CHECK(verify(ends,x,Mode::Race).find("shorter than the track")!=std::string::npos);x=t;x.claimedMs+=10000;CHECK(verify(ends,x,Mode::Race).find("longer than the track")!=std::string::npos);
     x=t;x.points[x.points.size()/2].at.x+=3000;CHECK(!verify(ends,x,Mode::Race).empty());}
    // What they say the next time: an answer that only showed something can be given again; one that brought somebody is final, for the whole convoy.
    {const auto brings=must(with(R"("do":[{"message":"Off you go."}])",R"("do":[{"spawn":{"kind":"mule","count":2,"at":[40,10,0]}}])"));std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(brings,id,Mode::Coop);for(auto& x:r)x.hold(500,77);
     for(auto& x:r){Out o;for(int i=0;i<6;++i){Sample s;s.ms=1000+uint64_t(i)*100;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};x.feed(s,o);}}
     auto say=[&](unsigned a){Out o;r[0].talked("p1",a,o);for(auto& e:o.send){Out x;r[1].remote(e,x);}};auto asks=[&](size_t k){return r[k].says("p1").answers.size();};
     CHECK(asks(0)==2&&asks(1)==2&&r[0].says("p1").lines.size()==2&&!r[0].says("p2").any()&&!r[0].says("nobody").any());say(2);CHECK(asks(0)==2&&asks(1)==2);say(1);CHECK(asks(0)==0&&asks(1)==0&&r[1].says("p1").lines==std::vector<std::string>{"You made it."});}
    // Back at the last checkpoint: after a fall, and out of a place that sends him back, every time he gets in there.
    {const std::string back=R"({"format":6,"name":"Back","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"falls":5,"checkpoints":[{"id":"c1","at":[100,10,0],"radius":10},{"id":"c2","at":[500,10,0]}],"areas":[{"id":"a1","circle":{"at":[50,10,0],"radius":10}}],)"
        R"("stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}],"triggers":[{"id":"t1","when":{"enter":"a1"},"who":"each","once":false,"every":1,"do":[{"back":true}]}]})";
     const auto f=must(back);CHECK(f.falls==5&&sendsBack(f)&&formatOf(f)==6);const auto c=canonical(f);CHECK(canonical(must(c))==c&&c.find(",\"falls\":5}")!=std::string::npos&&c.find(R"({"back":true,"where":"self"})")!=std::string::npos);
     const auto plain=must(replaceOnce(back,"\"falls\":5,",""));CHECK(!plain.falls&&formatOf(plain)==6);CHECK(!refusal(replaceOnce(back,"\"falls\":5","\"falls\":2")).empty()&&!refusal(replaceOnce(back,"\"falls\":5","\"falls\":51")).empty()&&!refusal(replaceOnce(back,"{\"back\":true}","{\"back\":false}")).empty());
     // The world leaves whoever plays it alone: said only when it is so, and such a job is of the newest format.
     const auto calm=must(replaceOnce(back,"\"falls\":5","\"falls\":5,\"calm\":true"));CHECK(calm.calm&&!f.calm&&formatOf(calm)==Format);const auto cc=canonical(calm);CHECK(canonical(must(cc))==cc&&cc.find(",\"falls\":5,\"calm\":true}")!=std::string::npos&&c.find("calm")==std::string::npos);
     CHECK(canonical(must(replaceOnce(back,"\"falls\":5","\"falls\":5,\"calm\":false")))==c&&!refusal(replaceOnce(back,"\"falls\":5","\"calm\":1")).empty());
     CHECK(!refusal(replaceOnce(back,"{\"back\":true}","{\"back\":true},{\"message\":\"No\"}")).empty());                          // a message every second is no message
     Runner r(f,5,Mode::Race);r.hold(500,0);uint64_t ms=1000;int sent=0;double at=0;auto feed=[&](double x){Out o;Sample s;s.ms=ms+=100;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={at=x,10,0};r.feed(s,o);sent+=o.back;};
     auto walk=[&](double to){while(std::fabs(to-at)>.5)feed(at+(to>at?.5:-.5));};feed(0);walk(45);CHECK(sent==1&&r.lastCheckpoint()==-1);feed(0);CHECK(r.state()==State::Running);walk(45);CHECK(sent==2&&r.state()==State::Running);   // sent back over 45 m at once: no fast travel
     walk(95);CHECK(r.lastCheckpoint()==0&&sent==2);walk(140);feed(100);CHECK(r.state()==State::Running);walk(140);feed(300);CHECK(r.state()==State::Failed&&r.reason().find("teleported")!=std::string::npos);}   // but forward, it is
    // Cameras: what a trigger shows, to whoever it is for; the others are the opening.
    {const std::string film=R"({"format":6,"name":"Film","start":{"at":[0,10,0],"countdown":false},"modes":["coop","race"],"checkpoints":[{"id":"c1","at":[500,10,0]}],"areas":[{"id":"a1","circle":{"at":[50,10,0],"radius":10}}],"objects":[{"id":"k1","asset":"camera","at":[5,31.5,5],"yaw":120,"tilt":-14,"seconds":7,"move":"round","lens":"long","text":"The camp."},{"id":"k2","asset":"camera","at":[6,30,5]},{"id":"k3","asset":"camera","at":[7,30,5],"move":"nearer","lens":"normal"}],)"
        R"("stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}],"triggers":[{"id":"t1","when":{"enter":"a1"},"who":"each","do":[{"show":["k1","k2"]}]}]})";
     const auto f=must(film);CHECK(formatOf(f)==6&&camerasOf(f)==3&&opening(f).size()==1&&opening(f)[0]->id=="k3"&&f.objects[0].camera&&f.objects[0].tilt==-14&&f.objects[0].shot.seconds==7&&f.objects[0].fixed()&&f.objects[1].shot==mod::shotkinds::Shot());
     const auto c=canonical(f);CHECK(canonical(must(c))==c&&c.find(R"({"show":["k1","k2"],"where":"self"})")!=std::string::npos&&c.find(R"({"id":"k3","asset":"camera","at":[7,30,5],"yaw":0,"seconds":5})")!=std::string::npos&&c.find(R"("move":"round","lens":"long","text":"The camp.")")!=std::string::npos);
     auto no=[&](const std::string& a,const std::string& b,const char* what){return refusal(replaceOnce(film,a,b)).find(what)!=std::string::npos;};
     CHECK(no("\"round\"","\"loop\"","no such one")&&no("\"long\"","\"fish\"","wide, normal or long")&&no("\"seconds\":7","\"seconds\":1","seconds")&&no("\"tilt\":-14","\"tilt\":-90","tilt")&&no("[\"k1\",\"k2\"]","[\"k1\",\"k9\"]","no camera")&&no("[\"k1\",\"k2\"]","[\"k1\",\"k1\"]","twice")&&no("[\"k1\",\"k2\"]","[]","lists cameras")&&no("{\"show\":[\"k1\",\"k2\"]}","{\"place\":[\"k1\"]}","is a camera"));
     std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(f,id,Mode::Coop);for(auto& x:r)x.hold(500,77);std::vector<std::string> seen[2];uint64_t ms=1000;
     auto step=[&](double x0,double x1){for(int i=0;i<4;++i){ms+=100;Out o[2];for(int k=0;k<2;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={k?x1:x0,10,0};r[size_t(k)].feed(s,o[k]);}for(int k=0;k<2;++k){for(auto& e:o[k].send){Out x;r[size_t(1-k)].remote(e,x);for(auto& q:x.shots)seen[1-k].push_back(q);}for(auto& q:o[k].shots)seen[k].push_back(q);}}};
     step(0,0);CHECK(seen[0].empty());step(50,0);CHECK((seen[0]==std::vector<std::string>{"k1","k2"})&&seen[1].empty());step(0,0);step(50,0);CHECK(seen[0].size()==2);step(0,50);CHECK(seen[1].size()==2);}   // each of them, once
    // Where to look at the start: the first goal, not the start itself.
    {Job k;k.start.at={0,0,0};CHECK(!looksTo(k));Object o;o.id="o1";o.structure=std::string(mod::scenerykinds::Prefix)+"mnmd_road_b006_c002";o.spawn.at={30,0,10};k.objects={o};CHECK(!firstGoal(k)&&looksTo(k)&&looksTo(k)->x==30);o.spawn.at={900,0,0};k.objects.push_back(o);CHECK(looksTo(k)->x==30);}   // nowhere to go: he looks at what stands there
    {CHECK(std::fabs(firstGoal(*j)->x-3)<1e-9);const auto far=must(with(R"({"talk":"p1"},{"reach":["c1"]})",R"({"reach":["c1"]})"));CHECK(firstGoal(far)&&firstGoal(far)->x==500);}
}
// People who walk (walkkinds.h): what a document may say of them, whether they can ever get where they have to, who leads them, and what follows once they are there.
void walkers(){
    const auto way=[](std::vector<Point> l){mod::route::Route r;r.name="Path";r.points=std::move(l);return mod::route::encode(r);};
    const std::string text=R"({"format":6,"name":"Bring them home","start":{"at":[0,10,0],"countdown":false},"finish":{"at":[200,10,0],"radius":10},"modes":["coop","race"],"checkpoints":[{"id":"c1","at":[60,10,40],"radius":8,"name":"The gate"}],"objects":[)"
        R"({"id":"p1","asset":"person:prepper","at":[3,10,0],"name":"Old Marta","talk":{"lines":["Will you take me home?"],"answers":["Come along","Not today"],"call":""},"walks":{"as":"along","answer":1}},)"
        R"({"id":"p2","asset":"person:fragile","at":[9,10,0],"walks":{"as":"about","within":6}},)"
        R"({"id":"p3","asset":"person:guard","at":[20,10,0],"name":"Guide","talk":{"lines":["Follow me."],"answers":[],"call":""},"walks":{"as":"route","path":"r1","pace":"hurry","wait":4,"told":true}}],)"
        R"("paths":[{"id":"r1","points":")"+way({{20,10,0},{60,10,20},{60,10,44}})+R"(","mode":"once"}],"stages":[{"id":"s1","objectives":[{"bring":"p1","to":"finish"},{"bring":"p3","to":"c1"}]}],"triggers":[{"id":"t1","when":{"arrived":"p3"},"who":"each","do":[{"message":"There it is."}]},{"id":"t3","when":{"arrived":"p3"},"do":[{"message":"Once."}]},{"id":"t2","when":{"talk":"p1","answer":2},"once":false,"every":10,"do":[{"message":"Then go."}]}]})";
    std::string why;const auto j=parse(text,&why);if(!j)std::puts(why.c_str());CHECK(j);if(!j)return;
    const auto& w1=personOf(*j,"p1")->walks;const auto& w2=personOf(*j,"p2")->walks;const auto& w3=personOf(*j,"p3")->walks;CHECK(w1.as=="along"&&w1.answer==1&&!w1.told&&w2.within==6&&w2.pace=="walk"&&w3.path=="r1"&&w3.told&&w3.wait==4&&std::fabs(w3.metres()-2.1)<1e-9&&!personOf(*j,"p1")->walks.path.size());
    const auto c=canonical(*j);CHECK(canonical(must(c))==c&&c.find(R"("walks":{"as":"along","answer":1})")!=std::string::npos&&c.find(R"("walks":{"as":"about","within":6})")!=std::string::npos&&c.find(R"("walks":{"as":"route","path":"r1","pace":"hurry","wait":4,"told":true})")!=std::string::npos&&c.find(R"({"bring":"p1","to":"finish"})")!=std::string::npos&&c.find(R"("when":{"arrived":"p3"})")!=std::string::npos);
    CHECK(rulesText(*j).find("\"walks\"")!=std::string::npos&&formatOf(*j)==FormatStory&&endsUnseen(*j)&&firstGoal(*j)&&std::fabs(firstGoal(*j)->x-3)<1e-9);
    auto with=[&](const std::string& a,const std::string& b){return replaceOnce(text,a,b);};auto says=[&](const std::string& a,const std::string& b,const char* what){const auto r=refusal(with(a,b));if(r.find(what)==std::string::npos)std::printf("\"%s\" is not in \"%s\"\n",what,r.c_str());return r.find(what)!=std::string::npos;};
    CHECK(says("\"as\":\"about\"","\"as\":\"fly\"","knows no")&&says("\"within\":6","\"within\":1","within")&&says("\"within\":6","\"wait\":6","walks a route")&&says("\"pace\":\"hurry\"","\"pace\":\"crawl\"","walk, hurry or run")&&says("\"path\":\"r1\"","\"path\":\"r9\"","r9 does not exist")&&says("\"path\":\"r1\",","","needs the path"));
    CHECK(says("{\"as\":\"along\",\"answer\":1}","{\"as\":\"along\",\"answer\":3}","no answer 3")&&says("{\"as\":\"along\",\"answer\":1}","{\"as\":\"along\",\"pace\":\"run\"}","as quick as you")&&says("\"lines\":[\"Follow me.\"]","\"lines\":[]","nothing to say yet")&&says("{\"as\":\"about\",\"within\":6}","{\"as\":\"along\"}","nothing to say yet"));
    CHECK(says("\"bring\":\"p1\"","\"bring\":\"p9\"","nobody called p9")&&says("\"to\":\"c1\"","\"to\":\"c9\"","c9")&&says("\"walks\":{\"as\":\"route\",\"path\":\"r1\",\"pace\":\"hurry\",\"wait\":4,\"told\":true}","\"looks\":false","stays where they are")&&says("{\"bring\":\"p3\",\"to\":\"c1\"}","{\"bring\":\"p1\",\"to\":\"c1\"}","only be brought to one place"));
    // Whether their way ever comes there: the ways of the first and the last of them end elsewhere, and one who walks about gets no further than he may.
    CHECK(says("{\"bring\":\"p3\",\"to\":\"c1\"}","{\"bring\":\"p3\",\"to\":\"finish\"}","never comes to finish")&&says("{\"bring\":\"p3\",\"to\":\"c1\"}","{\"bring\":\"p2\",\"to\":\"c1\"}","never comes to c1")&&says("{\"arrived\":\"p3\"}","{\"arrived\":\"p2\"}","has no end"));
    {auto free=must(with(",{\"bring\":\"p3\",\"to\":\"c1\"}",""));const auto& p3=*personOf(free,"p3");CHECK(getsThere(free,p3,"")&&getsThere(free,p3,"c1")&&!getsThere(free,p3,"finish")&&!bringOf(free,"p3")&&bringOf(free,"p1")->area=="finish");free.paths[0].mode=PathMode::Loop;CHECK(!getsThere(free,p3,"")&&getsThere(free,p3,"c1"));
     CHECK(refusal(replaceOnce(with(",{\"bring\":\"p3\",\"to\":\"c1\"}",""),"\"mode\":\"once\"","\"mode\":\"loop\"")).find("the way of p3 has no end")!=std::string::npos);
     free.checkpoints[0].at={40,10,-6};free.checkpoints[0].radius=5;CHECK(!getsThere(free,p3,"c1"));free.checkpoints[0].at={30,10,8};CHECK(getsThere(free,p3,"c1"));free.checkpoints[0].at={30,10,30};CHECK(!getsThere(free,p3,"c1"));free.paths[0].mode=PathMode::Once;CHECK(!getsThere(free,p3,"c1"));}
    // In a convoy and in a race.
    for(const Mode mode:{Mode::Coop,Mode::Race}){const bool coop=mode==Mode::Coop;std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(*j,id,mode);for(auto& x:r)x.hold(500,77);uint64_t ms=1000;double x[2]={0,0};std::vector<std::string> heard[2];
        const auto pass=[&](int k,Out& o){for(auto& e:o.send){Out y;r[size_t(1-k)].remote(e,y);r[size_t(1-k)].remote(e,y);for(auto& n:y.notes)heard[1-k].push_back(n.text);}for(auto& n:o.notes)heard[k].push_back(n.text);};
        const auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(2);for(int k=0;k<2;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x[k],10,0};r[size_t(k)].feed(s,o[size_t(k)]);}for(int k=0;k<2;++k)pass(k,o[size_t(k)]);}};
        const auto talk=[&](int k,const char* who,unsigned a){Out o;r[size_t(k)].talked(who,a,o);pass(k,o);};const auto lead=[&](int k,const char* who,bool comes){Out o;r[size_t(k)].lead(who,comes,o);pass(k,o);};const auto arrive=[&](int k,const char* who){Out o;r[size_t(k)].arrived(who,o);pass(k,o);};
        CHECK(!r[0].setOut("p2"));step(5);const auto began=r[0].setOut("p2");CHECK(began>0&&began<=ms&&!r[0].setOut("p1")&&!r[0].setOut("p3")&&!r[0].setOut("p9")&&!r[0].leader("p1"));
        CHECK(r[0].target()->first=="Old Marta"&&r[0].seeks()&&r[0].seeks()->id=="p1"&&r[0].objectiveLine({0,10,0})=="Talk to Old Marta: 3 m");
        // The wrong answer, and nobody goes; the right one, and he leads them, for everybody in the convoy.
        talk(0,"p1",2);step(2);CHECK(!r[0].setOut("p1"));lead(0,"p1",true);CHECK(!r[0].setOut("p1"));talk(0,"p1",1);step(2);CHECK(r[0].setOut("p1")==ms-200&&r[0].leader("p1")==31&&!r[0].waits("p1")&&(r[1].leader("p1")==31)==coop&&(r[1].setOut("p1")>0)==coop);
        CHECK(r[0].target()->first=="Finish"&&!r[0].seeks()&&r[0].objectiveLine({0,10,0})=="Bring Old Marta to the finish: 200 m");
        // Told to wait they are to be fetched where they are by now; the other one takes them on.
        r[0].whereabouts("p1",{40,10,0});lead(0,"p1",false);step(1);CHECK(!r[0].leader("p1")&&r[0].waits("p1")&&r[1].waits("p1")==coop&&r[0].objectiveLine({0,10,0})=="Fetch Old Marta: 40 m"&&r[0].seeks()&&r[0].seeks()->id=="p1"&&r[0].setOut("p1")==ms-300);
        if(coop){lead(1,"p1",true);CHECK(r[0].leader("p1")==32&&r[1].leader("p1")==32&&!r[0].waits("p1"));}else{lead(0,"p1",true);CHECK(r[0].leader("p1")==31&&!r[1].leader("p1"));talk(1,"p1",1);CHECK(r[1].leader("p1")==32&&r[0].leader("p1")==31);}
        // Home. Then the guide: heard out they go, to the gate; what follows is told once.
        arrive(0,"p1");step(3);CHECK(r[0].hasArrived("p1")&&r[1].hasArrived("p1")==coop&&r[0].state()==State::Running&&r[0].target()->first=="Guide");talk(0,"p3",0);step(100);const auto off=r[0].setOut("p3");CHECK(off&&off==ms-10000&&r[0].leader("p3")==31&&r[0].objectiveLine({0,10,0}).rfind("Bring Guide to The gate: ",0)==0);
        // Who comes later has them where they are by now, not at the beginning of their way.
        if(coop){Runner late(*j,33,mode);late.hold(500,77);{Out o;Sample s;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};s.ms=ms;late.feed(s,o);s.ms=ms+100;late.feed(s,o);}Out had,y;had.send.push_back({31,uint16_t(900),EventKind::Talk,uint16_t(personIndex(*j,"p3"))});late.remote(had.send[0],y);CHECK(late.setOut("p3")>ms-1000);
            Out o;r[0].welcome(o);CHECK(o.send.size()==1&&o.send[0].kind==EventKind::Lead&&o.send[0].arg>>7==5);late.remote(o.send[0],y);CHECK(late.walked("p3")>=9900&&late.walked("p3")<12200&&late.leader("p3")==31u);const auto was=r[1].setOut("p3");Out z;r[1].remote(o.send[0],z);CHECK(r[1].setOut("p3")==was);Out n;r[1].welcome(n);CHECK(n.send.empty());}
        arrive(0,"p3");arrive(0,"p3");step(3);CHECK(std::count(heard[0].begin(),heard[0].end(),std::string("There it is."))==1&&r[0].state()==State::Finished&&taken(r[0]));CHECK(std::count(heard[0].begin(),heard[0].end(),std::string("Once."))==1&&!std::count(heard[1].begin(),heard[1].end(),std::string("Once.")));CHECK(coop?r[1].state()==State::Finished&&std::count(heard[1].begin(),heard[1].end(),std::string("There it is."))==1:r[1].state()==State::Running);
        lead(0,"p1",true);arrive(0,"nobody");}
    // What is said of the very thing a job ends with is heard, however it falls between two looks at the triggers (live pq4: one of two never heard that they were home).
    {const auto home=must(with(R"([{"bring":"p1","to":"finish"},{"bring":"p3","to":"c1"}])",R"([{"bring":"p3","to":"c1"}])"));
     const auto told=must(replaceOnce(with(R"([{"bring":"p1","to":"finish"},{"bring":"p3","to":"c1"}])",R"([{"reach":["c1"]}])"),R"({"id":"t1","when":{"arrived":"p3"})",R"({"id":"t1","when":{"checkpoint":"c1"})"));
     for(const Mode mode:{Mode::Coop,Mode::Race})for(const bool person:{true,false})for(uint64_t late:{10u,30u,70u,99u,100u}){Runner r(person?home:told,31,mode);r.hold(500,77);std::vector<std::string> heard;uint64_t ms=1000;double x=0,z=0;
        const auto feed=[&]{Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,z};Out o;r.feed(s,o);for(auto& n:o.notes)heard.push_back(n.text);};
        const auto said=[&]{return std::count(heard.begin(),heard.end(),std::string("There it is."));};
        for(int i=0;i<6;++i){feed();ms+=100;}Out o;r.talked("p3",0,o);for(int i=0;i<150;++i){x=60*i/149.;z=30*i/149.;feed();ms+=100;}CHECK(r.state()==State::Running&&!said());
        ms+=late-100;if(person){Out a;r.arrived("p3",a);}else z=33;feed();CHECK(r.state()==State::Finished&&taken(r)&&said()==1);ms+=100;feed();CHECK(said()==1);}}
}
// A guide (strolls.h Guide): the time of their way stands still while they wait; the others hear of it when it adds up, and who comes later has them where they are. And a light with them.
void guides(){
    const auto way=[](std::vector<Point> l){mod::route::Route r;r.name="Path";r.points=std::move(l);return mod::route::encode(r);};
    const std::string text=R"({"format":6,"name":"Follow me","start":{"at":[0,10,0],"countdown":false},"finish":{"at":[200,10,0],"radius":10},"modes":["coop","race"],"objects":[{"id":"p1","asset":"person:guard","at":[20,10,0],"shine":"warm","talk":{"lines":["Follow me."],"answers":[],"call":""},"walks":{"as":"route","path":"r1","told":true,"guides":true}}],)"
        R"("paths":[{"id":"r1","points":")"+way({{20,10,0},{100,10,20},{200,10,0}})+R"(","mode":"once"}],"stages":[{"id":"s1","objectives":[{"bring":"p1","to":"finish"}]}]})";
    const auto j=must(text);const auto c=canonical(j);CHECK(personOf(j,"p1")->walks.guides&&personOf(j,"p1")->shine=="warm"&&canonical(must(c))==c&&c.find(R"("told":true,"guides":true})")!=std::string::npos&&c.find(R"("shine":"warm","talk":)")!=std::string::npos);
    CHECK(refusal(replaceOnce(text,"\"told\":true,","")).find("guides")!=std::string::npos&&refusal(replaceOnce(text,"\"as\":\"route\",\"path\":\"r1\"","\"as\":\"about\"")).find("guides")!=std::string::npos);
    for(const Mode mode:{Mode::Coop,Mode::Race}){std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(j,id,mode);for(auto& x:r)x.hold(500,77);uint64_t ms=1000;int told=0;
        const auto step=[&](int n,int64_t late){for(int i=0;i<n;++i){ms+=100;std::vector<Out> o(2);for(int k=0;k<2;++k){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};r[size_t(k)].feed(s,o[size_t(k)]);}if(late)r[0].delayed("p1",late,o[0]);
            for(int k=0;k<2;++k)for(auto& e:o[size_t(k)].send){told+=e.kind==EventKind::Lead;Out x;r[size_t(1-k)].remote(e,x);}}};
        step(5,0);{Out o;r[0].delayed("p1",500,o);CHECK(o.send.empty()&&!r[0].walked("p1"));r[0].talked("p1",0,o);for(auto& e:o.send){Out x;r[1].remote(e,x);}}step(50,0);CHECK(r[0].walked("p1")==5000&&(r[1].walked("p1")==5000)==(mode==Mode::Coop)&&!told);
        // Twelve seconds they wait: in his game they are where they were; the other one is told, now and then, and no further off than a few steps.
        step(120,100);CHECK(r[0].walked("p1")==5000);if(mode==Mode::Race){CHECK(!told&&!r[1].walked("p1"));continue;}
        CHECK(told>=1&&told<=3&&std::llabs(int64_t(r[1].walked("p1"))-5000)<8000);step(100,0);step(80,-100);CHECK(r[0].walked("p1")==5000+10000+16000&&std::llabs(int64_t(r[1].walked("p1"))-int64_t(r[0].walked("p1")))<7000);
        Runner late(j,33,mode);late.hold(500,77);{Out o;Sample s;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={0,10,0};s.ms=ms;late.feed(s,o);s.ms=ms+100;late.feed(s,o);Out x;late.remote({31,uint16_t(900),EventKind::Talk,0},x);r[0].welcome(o);for(auto& e:o.send)late.remote(e,x);}CHECK(std::llabs(int64_t(late.walked("p1"))-int64_t(r[0].walked("p1")))<2300&&late.leader("p1")==31u);}
}
// Things to pick up (picks.h): the document, who has them in a convoy, a race and a match, what follows, and the server's replay of a race for them.
void pickedUp(){
    const std::string base=R"({"format":6,"name":"Crystals","start":{"at":[0,10,0],"countdown":false},"modes":["coop","race"],"checkpoints":[],"objects":[)"
        R"({"id":"o1","asset":"pick:crystal","at":[20,10,0],"tint":"red"},{"id":"o2","asset":"pick:crystal","at":[40,10,0],"tint":"red","worth":25,"lift":0,"group":"g1","name":"The big one"},)"
        R"({"id":"o3","asset":"pick:crystal","at":[60,10,0]},{"id":"o4","asset":"pick:leap","at":[60,10,30],"back":5,"first":true},{"id":"o5","asset":"pick:shield","at":[30,10,30],"back":30,"first":false}],)"
        R"("stages":[{"id":"s1","objectives":[{"collect":"any","count":0}]}],"triggers":[{"id":"t1","when":{"crystals":"red","count":0},"do":[{"message":"All the red ones."}]},{"id":"t2","when":{"picked":"o5"},"do":[{"message":"Nothing hurts you now."}]}]})";
    const auto j=must(base);
    CHECK(formatOf(j)==6&&picksOf(j)==5&&crystalsOf(j)==3&&crystalsOf(j,"red")==2&&!crystalsOf(j,"blue")&&pickIndex(j,"o4")==3&&pickIndex(j,"o9")==-1&&j.objects[0].fixed()&&swift(j)&&!wild(j)&&firstGoal(j)&&firstGoal(j)->x==20);
    CHECK(j.objects[1].worth==25&&!j.objects[1].lift&&j.objects[0].worth==5&&j.objects[0].lift==11&&j.objects[2].tint=="gold"&&j.objects[3].first&&j.objects[3].back==5&&j.objects[4].back==30&&j.objects[4].tint.empty());
    const auto c=canonical(j);CHECK(canonical(must(c))==c&&c.find(R"({"id":"o3","asset":"pick:crystal","at":[60,10,0]})")!=std::string::npos&&c.find(R"({"id":"o5","asset":"pick:shield","at":[30,10,30]})")!=std::string::npos
        &&c.find(R"({"id":"o2","asset":"pick:crystal","at":[40,10,0],"lift":0,"worth":25,"tint":"red","name":"The big one","group":"g1"})")!=std::string::npos&&c.find(R"("lift":11)")==std::string::npos&&c.find(R"({"collect":"any","count":0})")!=std::string::npos&&c.find(R"("when":{"crystals":"red","count":0})")!=std::string::npos);
    CHECK(rulesText(j).find("The big one")==std::string::npos&&rulesText(j).find("\"tint\":\"red\"")!=std::string::npos);
    auto no=[&](const std::string& a,const std::string& b,const char* what){return refusal(replaceOnce(base,a,b)).find(what)!=std::string::npos;};
    CHECK(no("\"tint\":\"red\"}","\"tint\":\"pink\"}","no such colour")&&no("\"back\":5","\"back\":4","5 to 600")&&no("\"back\":5","\"worth\":9","worth")&&no("\"worth\":25","\"first\":true","first")&&no("\"worth\":25","\"worth\":0","worth")&&no("pick:leap","pick:wings","no pick:wings"));
    CHECK(no("\"collect\":\"any\",\"count\":0","\"collect\":\"blue\",\"count\":0","no blue crystals")&&no("\"collect\":\"any\",\"count\":0","\"collect\":\"any\",\"count\":4","only 3")&&no("\"collect\":\"any\"","\"collect\":\"pink\"","colour")&&no("\"picked\":\"o5\"","\"picked\":\"o9\"","nothing to pick up")
        &&no("\"crystals\":\"red\",\"count\":0","\"crystals\":\"red\",\"count\":3","only 2")&&no("{\"message\":\"All the red ones.\"}","{\"place\":[\"o1\"]}","without a trigger"));
    CHECK(refusal(replaceOnce(replaceOnce(base,"\"collect\":\"any\",\"count\":0","\"collect\":\"any\",\"count\":40"),"[60,10,0]}","[60,10,0],\"back\":10}")).empty());   // one of them comes back
    auto sample=[](uint64_t ms,double x,double z){Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x,10,z};return s;};
    // A convoy: what one takes is gone for all of them, and counts for all.
    {std::vector<Runner> r;for(uint64_t id:{31,32})r.emplace_back(j,id,Mode::Coop);for(auto& x:r)x.hold(500,77);std::vector<std::string> said[2];uint64_t ms=1000;double x[2]={0,0},z[2]={0,0};unsigned took=0;
     auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;Out o[2];for(int k=0;k<2;++k)r[size_t(k)].feed(sample(ms,x[k],z[k]),o[k]);for(int k=0;k<2;++k){took+=unsigned(o[k].picks.size());for(auto& e:o[k].send){Out y;r[size_t(1-k)].remote(e,y);took+=unsigned(y.picks.size());for(auto& m:y.notes)said[1-k].push_back(m.text);}for(auto& m:o[k].notes)said[k].push_back(m.text);}}};
     auto go=[&](int k,double tx,double tz){while(std::hypot(tx-x[k],tz-z[k])>.4){const double d=std::hypot(tx-x[k],tz-z[k]);x[k]+=(tx-x[k])/d*.5;z[k]+=(tz-z[k])/d*.5;step(1);}};
     auto heard=[&](int k,const char* t){return std::count(said[k].begin(),said[k].end(),std::string(t));};
     step(3);CHECK(!r[0].target()&&r[0].objectiveLine({0,10,0})=="Collect the crystals: 0 of 3, the nearest 20 m away");
     go(0,20,0);step(8);CHECK(!r[1].picks().there(0,ms)&&r[1].picks().found()==1&&r[1].objectiveLine({0,10,0})=="Collect the crystals: 1 of 3, the nearest 40 m away"&&!heard(0,"All the red ones."));
     go(1,30,30);CHECK(heard(1,"Nothing hurts you now.")==1&&r[1].picks().left(32,mod::pickkinds::Id::Shield,ms)>9000&&!r[1].picks().left(31,mod::pickkinds::Id::Shield,ms));step(8);CHECK(r[0].picks().left(32,mod::pickkinds::Id::Shield,ms)>7000);
     go(1,40,0);step(8);CHECK(heard(0,"All the red ones.")+heard(1,"All the red ones.")>=1&&r[0].state()==State::Running);
     go(0,60,0);step(8);CHECK(r[0].state()==State::Finished&&r[1].state()==State::Finished&&taken(r[0])&&taken(r[1])&&took==8);}
    // A race: each has his own, and the server's replay finds all of them where he did; one who left one out is not done.
    {uint64_t claimed=0;for(int miss=0;miss<2;++miss){Runner r(j,5,Mode::Race);r.quiet(true);Track t;t.digest32=digest32(j);uint64_t ms=1000;Out o;r.feed(sample(ms,0,0),o);
        const auto to=[&](double x0,double z0,double x1,double z1){const int n=int(std::ceil(std::hypot(x1-x0,z1-z0)/.7));for(int i=1;i<=n&&r.state()!=State::Finished;++i)r.feed(sample(ms+=100,x0+(x1-x0)*i/n,z0+(z1-z0)*i/n),o);};
        to(0,0,20,0);CHECK(!r.picks().there(0,ms));Out other;r.remote({9,3,EventKind::Pick,mod::picks::word(0,7)},other);CHECK(r.picks().there(1,ms)&&r.picks().there(2,ms)&&other.picks.size()==3);
        to(20,0,30,9);if(miss){to(30,9,60,9);to(60,9,60,3);CHECK(r.state()==State::Running);}else to(30,9,40,0);
        if(miss){to(60,3,60,0);to(60,0,80,0);}else{to(40,0,50,12);to(50,12,60,0);CHECK(r.state()==State::Finished);claimed=r.result();}
        t.points=r.track();if(miss){CHECK(r.state()==State::Running);t.claimedMs=claimed;CHECK(verify(j,t,Mode::Race)=="the replay does not finish");continue;}
        t.claimedMs=r.result();std::string why;const auto again=mod::jobs::decodeTrack(encodeTrack(t,j.start.at),j.start.at,&why);CHECK(again&&verify(j,*again,Mode::Race).empty());
        if(again){auto quick=*again;quick.claimedMs-=4000;CHECK(verify(j,quick,Mode::Race).find("is not the track's")!=std::string::npos);}}}
    // A match: whoever is there first has it and its points; it is there again after a while.
    {const auto m=must(replaceOnce(replaceOnce(base,R"({"collect":"any","count":0})",R"({"points":{"to":60,"seconds":0,"teams":0,"back":8}})"),"\"worth\":25,","\"worth\":25,\"back\":10,"));
     Runner a(m,1,Mode::Race),b(m,2,Mode::Race);a.hold(500,77);b.hold(500,77);uint64_t ms=1000;double ax=30,bx=0;
     auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;Out o,p,q;a.feed(sample(ms,ax,0),o);b.feed(sample(ms,bx,0),p);for(auto& e:o.send)b.remote(e,q);for(auto& e:p.send)a.remote(e,q);}};
     ax=0;step(3);ax=40;step(16);CHECK(a.points()==30&&b.pointsRival()==30);bx=40;step(3);CHECK(!b.points()&&b.picks().times(0)==1&&b.picks().times(1)==1);   // both on his way there: gone
     bx=60.5;step(110);CHECK(a.points()==55&&a.picks().times(1)==2&&b.points()==5&&b.picks().times(1)==2);}
    // Put back to his last checkpoint he does not take what lies on the way.
    {const auto f=must(replaceOnce(base,"\"checkpoints\":[]","\"falls\":5,\"checkpoints\":[]"));Runner r(f,5,Mode::Race);r.hold(500,0);uint64_t ms=1000;Out o;for(double x=0;x<=35;x+=.5)r.feed(sample(ms+=100,x,x>10?8:0),o);CHECK(!r.picks().found());
     r.feed(sample(ms+=100,35,0),o);r.feed(sample(ms+=100,0,0),o);CHECK(r.state()==State::Running&&!r.picks().found());for(double x=0;x<=22;x+=.5)r.feed(sample(ms+=100,x,0),o);CHECK(r.picks().found()==1);}
    // Who comes later hears what is gone, also before he plays; and who is down has nothing of it any more.
    {Runner r(j,9,Mode::Coop);Out o;r.remote({3,4,EventKind::Started,0},o);r.remote({3,5,EventKind::Pick,mod::picks::word(0,5)},o);CHECK(r.picks().found()==2&&!r.picks().there(0,1)&&r.picks().there(1,1));
     r.hold(500,77);r.feed(sample(1000,0,0),o);CHECK(r.state()==State::Running&&r.objectiveLine({0,10,0}).find("2 of 3")!=std::string::npos);
     for(double z=0;z<=30;z+=.5)r.feed(sample(uint64_t(1100+z*200),30*z/30,z),o);CHECK(r.picks().left(9,mod::pickkinds::Id::Shield,r.now())>5000);auto s=sample(r.now()+100,30,30);s.vitals=Vitals::Down;r.feed(s,o);CHECK(!r.picks().left(9,mod::pickkinds::Id::Shield,r.now()));}
}
// Signs (docs/design/signs.md): what a document may say of them; the lines of their text.
void signs(){
    const std::string base=R"({"format":6,"name":"Signs","start":{"at":[0,10,0],"countdown":false},"modes":["coop","race"],"objects":[{"id":"w1","asset":"sign","at":[5,10,5],"text":"Down here|and mind the tar","lift":0,"size":30,"tint":"red","look":"board","yaw":90,"name":"Gate"},{"id":"w2","asset":"sign","at":[9,10,5],"text":"Hello"},{"id":"w3","asset":"sign","at":[9,10,9],"text":"This way","look":"arrow"}],"checkpoints":[{"id":"c1","at":[60,10,0]}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})";
    const Job j=must(base);CHECK(signsOf(j)==3&&formatOf(j)==FormatStory&&j.objects[0].fixed()&&!j.objects[0].sign.turns&&j.objects[1].sign.turns&&j.objects[2].sign.turns&&j.objects[1].lift==mod::signkinds::LiftDefault&&j.objects[0].sign.size==30&&swift(j)==false&&!shoots(j));
    const auto c=canonical(j);CHECK(canonical(must(c))==c&&c.find(R"({"id":"w1","asset":"sign","at":[5,10,5],"text":"Down here|and mind the tar","lift":0,"size":30,"tint":"red","look":"board","yaw":90,"name":"Gate"})")!=std::string::npos&&c.find(R"({"id":"w2","asset":"sign","at":[9,10,5],"text":"Hello"})")!=std::string::npos&&c.find(R"("text":"This way","look":"arrow","yaw":0})")!=std::string::npos);
    auto no=[&](const std::string& a,const std::string& b,const char* what){return refusal(replaceOnce(base,a,b)).find(what)!=std::string::npos;};
    CHECK(no("\"Hello\"","\"\"","w2")&&no("\"Hello\"","\"|\"","says something")&&no("\"red\"","\"pink\"","no such colour")&&no("\"board\"","\"neon\"","light, board or arrow")&&no("\"size\":30","\"size\":101","size")&&no("\"lift\":0","\"lift\":2001","lift")&&no("\"lift\":0","\"tilt\":3","tilt"));
    CHECK(refusal(replaceOnce(base,"\"checkpoints\":","\"triggers\":[{\"id\":\"t1\",\"when\":{\"after\":1},\"do\":[{\"place\":[\"w2\"]}]}],\"checkpoints\":")).find("without a trigger")!=std::string::npos);
    using mod::signkinds::lines;CHECK(lines("a|b|c|d e")==(std::vector<std::string>{"a","b","c d e"})&&lines("| a ||")==std::vector<std::string>{"a"}&&lines("  ").empty()&&lines("|").empty()&&mod::signkinds::far(5)==200);
}
int main(){
    walkers();
    guides();
    signs();
    pickedUp();
    people();
    steals();
    shootOut();
    wildThings();partyThings();
    skyGates();
    floorIsTar();
    teamMatch();sidesOfTheServer();
    pointsMatch();mostPoints();
    ownCargoRuns();
    givenRuns();
    numberedCrates();
    format();paste();imported();solo();triggerShapes();arena();team();convoy();replay();actions();traps();objects();spawnTraps();trapOptions();clearedTraps();coopTraps();convoyTraps();lateTraps();joinedLate();arenaTraps();server();liveDigest();caption();liveReplay();freeReplay();storyFormat();storyBoss();storyOrder();board();lastRun();hostileMode();
    if(failures){std::fprintf(stderr,"%u failures\n",failures);return 1;}
    std::puts("jobs tests passed");return 0;
}
