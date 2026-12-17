// Portable client oracle: lossy ranged downloads, checkpoint validation, signed publishing and stable-file policy.
#include "storysave.h"
#include "finishflow.h"
#include "owner.h"
#include "saves_vectors.h"
#include "../world/front.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <chrono>
#include <ctime>
#include <map>
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace launcher;
namespace wire=world::storysave;
namespace id=world::identity;
#define VEC(v) std::string(v,sizeof(v)-1)
static std::string readText(const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
static void write(const fs::path& p,const std::string& s){std::ofstream f(p,std::ios::binary|std::ios::trunc);f.write(s.data(),std::streamsize(s.size()));}
static std::string big(){auto a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));auto block=a.substr(24+meta+picture)+std::string(wire::ChunkBytes*2,'x');std::string out;
    for(size_t n:{meta,picture,block.size()}){auto s=std::to_string(n);s.resize(8,'\0');out+=s;}return out+a.substr(24,meta+picture)+block;}
struct Server {
    world::World w;world::Front f;id::Keys keys=id::makeKeys();strand::Target t;int gets=0,posts=0,lost=0,truncated=0,lostPosts=0;bool corrupt=false,change=false,changeAfter=false,loseFinal=false;std::string replacement;
    Server():f(w,"secret"){w.setOwner(id::account(keys.pub));w.apiChoices(id::account(keys.pub),"yes","no");t.prefix="secret";t.keys=&keys;t.account=id::account(keys.pub);t.server=w.serverId();t.sign=true;}
    strand::Transport fetch(){return [this](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){
        world::Request r;r.method=method;r.target=path;r.body=body;for(auto& pair:headers){auto k=pair.first;for(auto& c:k)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[k]=pair.second;}
        bool range=path.find("story-save-range")!=std::string::npos;
        if(range){++gets;if(lost){--lost;return false;}if(change){change=false;publish(replacement,2);}}
        auto reply=f.handle(r,std::time(nullptr));h={reply.status,reply.body};if(method=="POST"&&path.find("owner/story-save")!=std::string::npos){++posts;
            if(h.status==200){if(lostPosts){--lostPosts;return false;}if(loseFinal&&json::parse(body).get("op").string()=="chunk"&&json::parse(h.body).get("complete").boolean()){loseFinal=false;return false;}}}
        if(range&&h.status==200){if(truncated){--truncated;h.body.pop_back();}else if(corrupt)h.body.back()^=1;
            if(changeAfter){changeAfter=false;publish(replacement,2);}}
        return true;};}
    void publish(const std::string& bytes,int64_t gen=1){auto call=[&](json::Value in){return f.storySaves.api(w,"POST","owner/story-save","",in.dump(),id::account(keys.pub),std::time(nullptr));};
        auto b=json::Value::object();b.set("op","begin");b.set("generation",gen);b.set("size",int64_t(bytes.size()));b.set("sha256",wire::hash(bytes));b.set("title","checkpoint");CHECK(call(b).status==200);
        for(size_t at=0;at<bytes.size();at+=wire::ChunkBytes){auto c=json::Value::object();c.set("op","chunk");c.set("generation",gen);c.set("offset",int64_t(at));c.set("sha256",wire::hash(bytes));c.set("bytes",wire::hex(bytes.substr(at,wire::ChunkBytes)));CHECK(call(c).status==200);}}
};
static void hostFinish(const fs::path& dir,const std::string& a,const std::string& b){
    namespace ff=launcher::finishflow;
    Server s;s.f.storySaves.open(dir/"covered-world");auto fetch=s.fetch();std::string why;storysave::Meta m;
    CHECK(ff::authorisedPublisher(s.t,fetch));auto stranger=id::makeKeys();auto other=s.t;other.keys=&stranger;other.account=id::account(stranger.pub);CHECK(!ff::authorisedPublisher(other,fetch));
    world::storyfinish::Coverage coverage{"host1","shared1",s.w.serverId(),"host1-0",1,{10,11}};
    auto extra=world::storyfinish::document(coverage);extra.set("future","kept opaquely");
    CHECK(storysave::put(s.t,fetch,{"autosave1",a,""},1,m,why,extra));CHECK(m.coverage.dump()==extra.dump());
    storysave::Description d;CHECK(storysave::describe(s.t,fetch,d,why)&&d.finished&&d.finished->hash==wire::hash(a));auto covered=m;
    for(int i=2;i<=5;++i)CHECK(storysave::put(s.t,fetch,{"autosave0",i%2?a:b,""},i,m,why));
    CHECK(storysave::describe(s.t,fetch,d,why)&&d.finished&&d.finished->generation==1);
    auto got=storysave::download(s.t,fetch,covered,dir/"covered.part");CHECK(got.ok&&got.bytes==a);
    s.f.storySaves.open(dir/"covered-world");CHECK(storysave::describe(s.t,fetch,d,why)&&d.finished&&d.finished->coverage.dump()==extra.dump());
    strand::Policy rules;CHECK(strand::fetchPolicy(s.t,fetch,rules)==strand::Fetch::Ok&&rules.hostFinish);
    ff::Session guest{"guest1","gueststory",s.w.serverId(),true,false,"",{},""};
    using O=ff::Offer;ff::Taken none;const int64_t next=100;
    CHECK(ff::eligible(guest,covered,none,"shared1",next)==O::Continue);
    // Never an older or the same save than what was taken (generation, bytes), nor a generation the server cannot have made yet.
    {ff::Taken took;took.generation=1;took.hash=covered.hash;CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::None);took.hash.clear();CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::None);
     took.generation=7;CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::None);
     took.generation=5;took.timeline="host1-0";took.sequence=0;CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::Continue);took.sequence=1;CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::None);
     took=none;took.hash=covered.hash;CHECK(ff::eligible(guest,covered,took,"shared1",next)==O::None);}
    CHECK(ff::eligible(guest,covered,none,"shared1",covered.generation)==O::None);CHECK(ff::eligible(guest,covered,none,"shared1",covered.generation+1)==O::Continue);
    // Another host playthrough is neither refused for ever nor offered in the words of the pinned one.
    CHECK(ff::eligible(guest,covered,none,"otherstory",next)==O::OtherStory);CHECK(ff::offerText(O::OtherStory)!=ff::offerText(O::Continue)&&ff::offerText(O::OtherStory).find("another story")!=std::string::npos);
    auto wrong=guest;wrong.server="another";CHECK(ff::eligible(wrong,covered,none,"shared1",next)==O::None);wrong=guest;wrong.shared=false;CHECK(ff::eligible(wrong,covered,none,"",next)==O::None);
    auto noCoverage=covered;noCoverage.coverage={};CHECK(ff::eligible(guest,noCoverage,none,"",next)==O::None);
    CHECK(ff::offerAtStart(playthroughs::Kind::Shared,playthroughs::Start::HostFirst,covered,none,guest.server,"shared1",next)==O::Continue);
    CHECK(ff::offerAtStart(playthroughs::Kind::Own,playthroughs::Start::HostAlways,covered,none,guest.server,"shared1",next)==O::None);
    CHECK(ff::offerAtStart(playthroughs::Kind::Shared,playthroughs::Start::Mine,covered,none,guest.server,"shared1",next)==O::None);
    CHECK(ff::offerAtStart(playthroughs::Kind::Shared,playthroughs::Start::HostFirst,covered,none,guest.server,"otherstory",next)==O::OtherStory);
    // The finished save replaces only a plan that would keep the player's own save under host_first.
    {playflow::Plan p;p.start=playthroughs::Start::HostFirst;p.act=playflow::Plan::Mine;CHECK(ff::offerInstead(p,O::Continue)&&p.act==playflow::Plan::Ask&&p.serverStory&&p.decision.reason==ff::offerText(O::Continue));
     p={};p.start=playthroughs::Start::HostFirst;p.act=playflow::Plan::Mine;CHECK(ff::offerInstead(p,O::OtherStory)&&p.decision.reason==ff::offerText(O::OtherStory));
     for(auto act:{playflow::Plan::Take,playflow::Plan::Ask,playflow::Plan::Warn}){p={};p.start=playthroughs::Start::HostFirst;p.act=act;CHECK(!ff::offerInstead(p,O::Continue)&&p.act==act&&p.decision.reason.empty());}
     p={};p.start=playthroughs::Start::HostAlways;p.act=playflow::Plan::Mine;CHECK(!ff::offerInstead(p,O::Continue)&&p.act==playflow::Plan::Mine);
     p={};p.start=playthroughs::Start::HostFirst;p.act=playflow::Plan::Mine;CHECK(!ff::offerInstead(p,O::None)&&p.act==playflow::Plan::Mine);}
    // What a join remembers: every take, "use my own" to the finished offer; never Cancel.
    {using A=playflow::Answer;playflow::Plan p;
     p.act=playflow::Plan::Take;CHECK(ff::recordAfter(p,A::Take,false)==ff::Record::Taken);p.act=playflow::Plan::Ask;CHECK(ff::recordAfter(p,A::Take,true)==ff::Record::Taken);p.act=playflow::Plan::Warn;CHECK(ff::recordAfter(p,A::Take,false)==ff::Record::Taken);
     p.act=playflow::Plan::Ask;CHECK(ff::recordAfter(p,A::Mine,true)==ff::Record::Declined);CHECK(ff::recordAfter(p,A::Mine,false)==ff::Record::None);CHECK(ff::recordAfter(p,A::Cancel,true)==ff::Record::None);
     p.act=playflow::Plan::Take;CHECK(ff::recordAfter(p,A::Cancel,false)==ff::Record::None);p.act=playflow::Plan::Mine;CHECK(ff::recordAfter(p,A::Take,false)==ff::Record::None);
     std::map<std::string,std::string> kept;for(auto& f:ff::recordFields(ff::Record::Taken,covered))kept[f.first]=f.second;
     CHECK(kept["finish_generation"]=="1"&&kept["finish_hash"]==covered.hash&&kept["finish_timeline"]=="host1-0"&&kept["finish_sequence"]=="1"&&kept["finish_host_playthrough"]=="shared1");
     auto back=ff::readTaken([&](const std::string& k){return kept[k];});CHECK(back.generation==1&&back.hash==covered.hash&&back.timeline=="host1-0"&&back.sequence==1);
     kept.clear();for(auto& f:ff::recordFields(ff::Record::Declined,covered))kept[f.first]=f.second;CHECK(kept["finish_generation"]=="1"&&!kept.count("finish_host_playthrough"));
     auto plain=covered;plain.coverage={};kept.clear();for(auto& f:ff::recordFields(ff::Record::Taken,plain))kept[f.first]=f.second;CHECK(kept["finish_generation"]=="1"&&kept["finish_hash"]==covered.hash&&!kept.count("finish_host_playthrough"));
     CHECK(ff::recordFields(ff::Record::None,covered).empty());}
    // The download file has one name, and the leftovers of other downloads go.
    {auto folder=dir/"parts";fs::create_directories(folder);write(folder/"aaa.part","x");write(folder/"bbb.part","y");write(folder/"keep.dat","z");auto part=ff::partFile(folder);CHECK(part==folder/"finished.part"&&!fs::exists(folder/"aaa.part")&&!fs::exists(folder/"bbb.part")&&fs::exists(folder/"keep.dat"));}
    // What a launch does with the coverage that is already there.
    {ff::Session h{"host1","shared1",guest.server,true,true,"",{},""};world::storyfinish::Coverage mine{"old","shared1",guest.server,"old-0",2,{10}},other{"old","another",guest.server,"old-0",2,{10}},elsewhere=mine;elsewhere.server="x";
     auto p=ff::planStart(h,mine,std::nullopt);CHECK(!p.forget&&!p.dropReady&&p.covered&&p.covered->orders==mine.orders);
     p=ff::planStart(h,other,std::nullopt);CHECK(p.forget&&!p.covered);p=ff::planStart(h,elsewhere,std::nullopt);CHECK(p.forget);
     p=ff::planStart(h,std::nullopt,mine);CHECK(!p.dropReady&&p.covered&&p.covered->sequence==2);p=ff::planStart(h,std::nullopt,other);CHECK(p.dropReady&&!p.covered);
     auto newer=mine;newer.sequence=3;p=ff::planStart(h,mine,newer);CHECK(p.covered&&p.covered->sequence==3&&!p.forget);
     p=ff::planStart(h,std::nullopt,std::nullopt);CHECK(!p.forget&&!p.dropReady&&!p.covered);
     auto each=h;each.shared=false;p=ff::planStart(each,mine,mine);CHECK(p.forget&&p.dropReady&&!p.covered);}
    auto staged=ff::stage(guest,covered,a,123,dir/"staging"/"checkpoint.dat","Host");
    CHECK(staged.hash==wire::hash(saves::resign(a,saves::userForAccount(123))));
    auto offer=ff::document(staged,guest);CHECK(offer.get("instance").string()=="guest1"&&offer.get("generation").integer()==1&&offer.get("next_start").boolean());
    {auto folder=dir/"staging";write(folder/"offer.json",ff::document(staged,guest).dump());auto again=ff::loadStaged(folder,123);CHECK(again&&again->generation==1&&again->hash==staged.hash&&!again->otherStory&&again->covered.timeline=="host1-0");
     CHECK(!ff::loadStaged(folder,124));auto pointed=staged;pointed.otherStory=true;write(folder/"offer.json",ff::document(pointed,guest).dump());CHECK(ff::loadStaged(folder,123)->otherStory);
     write(folder/"checkpoint.dat",b);CHECK(!ff::loadStaged(folder,123));CHECK(!ff::loadStaged(dir/"nowhere",123));}
    {   // the Epic copy: the guest's staged save is signed "epic_<id>" and only that account takes it
        auto eid=*saves::epicAccount("0123456789abcdef0123456789abcdef");auto other=*saves::epicAccount("ffffffffffffffffffffffffffffffff");
        auto st=ff::stage(guest,covered,a,eid,dir/"epic-staging"/"checkpoint.dat","Host");
        CHECK(st.hash==wire::hash(saves::resign(a,"epic_0123456789abcdef0123456789abcdef"))&&saves::inspect(readText(dir/"epic-staging"/"checkpoint.dat")).user=="epic_0123456789abcdef0123456789abcdef");
        write(dir/"epic-staging"/"offer.json",ff::document(st,guest).dump());
        CHECK(ff::loadStaged(dir/"epic-staging",eid)&&!ff::loadStaged(dir/"epic-staging",other)&&!ff::loadStaged(dir/"epic-staging",123));
        bool none=false;try{ff::stage(guest,covered,a,saves::Account::unknownEpic(),dir/"epic-none.dat","Host");}catch(const std::exception&){none=true;}CHECK(none);
    }
    struct Corrupt:playthroughs::Fs {void write(const fs::path& file,const std::string&) override{launcher::atomicWrite(file,"bad readback");}} corrupt;
    bool refused=false;try{ff::stage(guest,covered,a,123,dir/"bad-stage.dat","Host",&corrupt);}catch(const std::exception&){refused=true;}CHECK(refused);
    CHECK(!fs::exists(dir/"manualsave0"));
    ff::Session host{"host1","shared1",guest.server,true,true,"",{},""};auto account=dir/"account",mod=dir/"mod";fs::create_directories(account/"autosave1");fs::create_directories(mod);write(account/"autosave1"/"checkpoint.dat",a);
    auto manifest=world::storyfinish::document(coverage);manifest.set("file","autosave1");manifest.set("stamp",1);manifest.set("size",int64_t(a.size()));manifest.set("sha256",wire::hash(a));manifest.set("time",1800000000);write(mod/"story-finish-ready.json",manifest.dump());
    json::Value exactCoverage;CHECK(ff::exact(mod,account,host,exactCoverage).has_value());
    host.instance="newlaunch";CHECK(ff::exact(mod,account,host,exactCoverage).has_value());host.instance="host1";   // an unpublished capture of an earlier launch is kept
    host.playthrough="another";CHECK(!ff::exact(mod,account,host,exactCoverage));host.playthrough="shared1";host.server="another";CHECK(!ff::exact(mod,account,host,exactCoverage));host.server=guest.server;
    host.shared=false;CHECK(!ff::exact(mod,account,host,exactCoverage));host.shared=true;
    write(account/"autosave1"/"checkpoint.dat",b);CHECK(!ff::exact(mod,account,host,exactCoverage));
    auto huge=extra;huge.set("future",std::string(world::storyfinish::MaxCoverage,'x'));bool bounded=false;try{auto v=wire::document(covered,1800000000);v.set("coverage",huge);wire::metadata(v);}catch(const std::exception&){bounded=true;}CHECK(bounded);
    // Servers keep bounded unknown fields without interpreting mission ids.
    auto begin=json::Value::object();begin.set("op","begin");begin.set("generation",10);begin.set("size",int64_t(a.size()));begin.set("sha256",wire::hash(a));begin.set("title","");begin.set("coverage",huge);
    CHECK(s.f.storySaves.api(s.w,"POST","owner/story-save","",begin.dump(),id::account(s.keys.pub),std::time(nullptr)).status==400);
    CHECK(storysave::forgetFinished(s.t,fetch,why));CHECK(storysave::describe(s.t,fetch,d,why)&&!d.finished&&d.save.generation>0);
    // The host's play style: nothing said is "not shared"; the owner's launcher says it, a joiner's describe reads it, with no save there.
    {Server st;st.f.storySaves.open(dir/"style-world");auto sfetch=st.fetch();std::string w;storysave::Description sd;
     CHECK(storysave::describe(st.t,sfetch,sd,w)&&!sd.hostShared&&sd.save.generation==0);
     CHECK(storysave::announceStyle(st.t,sfetch,true,w)&&storysave::describe(st.t,sfetch,sd,w)&&sd.hostShared&&sd.save.generation==0);
     CHECK(storysave::announceStyle(st.t,sfetch,false,w)&&storysave::describe(st.t,sfetch,sd,w)&&!sd.hostShared);}
    // One sharing round: the covered save first, then always the ordinary one; the covered upload does not settle the phase.
    for(int failing=0;failing<2;++failing){
        Server r;r.f.storySaves.open(dir/("round-world"+std::to_string(failing)));auto base=r.fetch();bool failed=false;
        storysave::Fetch fetch2=[&](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){
            if(failing&&method=="POST"&&path.find("owner/story-save")!=std::string::npos&&body.find("coverage")!=std::string::npos){failed=true;return false;}
            return base(method,path,headers,body,h);};
        ff::Session mine{"host1","shared1",r.w.serverId(),true,true,"",{},""};auto acc=dir/("acc"+std::to_string(failing)),mod2=dir/("mod"+std::to_string(failing));fs::create_directories(acc/"autosave1");fs::create_directories(mod2);
        write(acc/"autosave1"/"checkpoint.dat",a);world::storyfinish::Coverage cov{"host1","shared1",r.w.serverId(),"host1-0",1,{10}};
        auto ready=world::storyfinish::document(cov);ready.set("file","autosave1");ready.set("stamp",1);ready.set("size",int64_t(a.size()));ready.set("sha256",wire::hash(a));ready.set("time",1800000000);write(mod2/"story-finish-ready.json",ready.dump());
        auto file=dir/("own"+std::to_string(failing)+".dat");write(file,b);saves::Checkpoint own{"manualsave0",b,""};
        storysave::Publisher pub;std::string reset,note;
        auto first=ff::sharingRound(pub,r.t,fetch2,mine,mod2,acc,own,file,1000,false,true,0,reset,note);
        CHECK(first.what==playflow::Shared::Waiting);   // the covered upload did not settle the round
        storysave::Description d2;CHECK(storysave::describe(r.t,fetch2,d2,why));
        if(!failing){CHECK(d2.finished&&d2.finished->hash==wire::hash(a)&&note.empty());
            auto published=json::parseFile(readText(mod2/"story-finish-published.json"),512);CHECK(world::storyfinish::publishedMatches(published,cov,wire::hash(a)));}
        else{CHECK(failed&&!note.empty()&&!d2.finished&&!fs::exists(mod2/"story-finish-published.json"));}
        auto second=ff::sharingRound(pub,r.t,fetch2,mine,mod2,acc,own,file,1001,false,true,0,reset,note);
        CHECK(second.what==playflow::Shared::Uploaded);CHECK(storysave::describe(r.t,fetch2,d2,why)&&d2.save.hash==wire::hash(b));
        if(!failing)CHECK(d2.finished&&d2.finished->hash==wire::hash(a));
        auto third=ff::sharingRound(pub,r.t,fetch2,mine,mod2,acc,own,file,1002,false,true,0,reset,note);CHECK(third.what==playflow::Shared::Unchanged);
        // A forget request of another launch is not this launch's.
        if(!failing){auto req=world::storyfinish::document(mine);req.set("reset",true);auto old=req;old.set("instance","oldlaunch");write(mod2/"story-finish-reset.json",old.dump());
            ff::sharingRound(pub,r.t,fetch2,mine,mod2,acc,own,file,1003,false,true,0,reset,note);CHECK(storysave::describe(r.t,fetch2,d2,why)&&d2.finished);}
    }
}
int main(int argc,char** argv){
    CHECK(std::string(storysave::DefaultStart)=="host_first");
    if(argc==2&&std::string(argv[1])=="--owner-public"){id::Seed seed{};seed[0]=17;std::puts(id::hex(id::keysFromSeed(seed).pub).c_str());return 0;}
    const auto a=VEC(VectorA),b=VEC(VectorB),large=big();auto dir=fs::temp_directory_path()/("story-client-test-"+id::newNonce());fs::create_directories(dir);auto temp=dir/"download.tmp";
    if(argc==3&&(std::string(argv[1])=="--socket"||std::string(argv[1])=="--socket-read")){
        strand::Target t;t.address="127.0.0.1";t.port=unsigned(std::stoul(argv[2]));t.prefix="secret";
        // The socket harness provides the owner's RFC8032 seed in this test-only process, never a game account.
        id::Seed seed{};seed[0]=17;auto keys=id::keysFromSeed(seed);t.keys=&keys;t.account=id::account(keys.pub);
        auto send=strand::transport(t);strand::Policy policy;std::string why;CHECK(owner::connect(t,send,policy,why));
        storysave::Description description;CHECK(storysave::describe(t,send,description,why));storysave::Meta m;
        if(std::string(argv[1])=="--socket")CHECK(storysave::put(t,send,{"manualsave0",large,""},description.nextGeneration,m,why));else m=description.save;
        CHECK(m.size==int64_t(large.size()));
        auto d=storysave::download(t,send,m,temp);CHECK(d.ok&&d.bytes==large);
        if(std::string(argv[1])=="--socket-read")CHECK(storysave::remove(t,send,why));
        fs::remove_all(dir);return failures?1:0;}
    {Server s;s.publish(large);storysave::Meta m;std::string why;CHECK(storysave::describe(s.t,s.fetch(),m,why));
        s.lost=1;s.truncated=1;auto d=storysave::download(s.t,s.fetch(),m,temp);CHECK(d.ok&&d.bytes==large&&s.gets>=5);fs::remove(temp);
        s.lost=3;d=storysave::download(s.t,s.fetch(),m,temp);CHECK(!d.ok&&d.bytes.empty());
        write(temp,large.substr(0,wire::ChunkBytes));s.gets=0;d=storysave::download(s.t,s.fetch(),m,temp);CHECK(d.ok&&d.bytes==large&&s.gets==2);fs::remove(temp);
        s.corrupt=true;d=storysave::download(s.t,s.fetch(),m,temp);CHECK(!d.ok&&d.bytes.empty());s.corrupt=false;fs::remove(temp);
        d=storysave::download(s.t,s.fetch(),m,temp,m.generation+1);CHECK(!d.ok&&d.bytes.empty());fs::remove(temp);
        s.change=true;s.replacement=b;d=storysave::download(s.t,s.fetch(),m,temp);CHECK(!d.ok&&d.bytes.empty());fs::remove(temp);}
    {Server s;s.publish(a);storysave::Meta m;std::string why;CHECK(storysave::describe(s.t,s.fetch(),m,why));s.changeAfter=true;s.replacement=b;auto d=storysave::download(s.t,s.fetch(),m,temp);CHECK(!d.ok&&d.bytes.empty());fs::remove(temp);}
    {Server s;s.publish(VEC(VectorProfile));storysave::Meta m;std::string why;CHECK(storysave::describe(s.t,s.fetch(),m,why));auto d=storysave::download(s.t,s.fetch(),m,temp);CHECK(!d.ok&&d.bytes.empty());fs::remove(temp);}
    {Server s;storysave::Meta m;std::string why;s.t.sign=false;s.lostPosts=1;s.loseFinal=true;
        CHECK(storysave::put(s.t,s.fetch(),{"manualsave0",large,"untrusted supplied title"},1,m,why));CHECK(m.hash==wire::hash(large)&&s.posts==6&&m.title==saves::inspect(large).title);
        CHECK(storysave::put(s.t,s.fetch(),{"manualsave0",large,""},2,m,why)&&m.generation==1);
        CHECK(!storysave::put(s.t,s.fetch(),{"manualsave0",b,""},1,m,why));CHECK(storysave::remove(s.t,s.fetch(),why));}
    auto file=dir/"checkpoint.dat";write(file,a);storysave::Publisher publisher;storysave::Meta m;saves::Checkpoint c{"manualsave0",a,""};
    CHECK(!publisher.newestToPublish(c,file,m,1000,true));CHECK(publisher.newestToPublish(c,file,m,1001,true).has_value());
    CHECK(!publisher.newestToPublish(c,file,m,1002,true));CHECK(publisher.newestToPublish(c,file,m,1121,true).has_value());
    CHECK(!publisher.newestToPublish(c,file,m,900,true));
    CHECK(publisher.newestToPublish(c,file,m,1122,true,true).has_value());m.hash=wire::hash(a);CHECK(!publisher.newestToPublish(c,file,m,1123,false));m={};
    write(file,b);c.bytes=b;CHECK(!publisher.newestToPublish(c,file,m,1300,true));CHECK(publisher.newestToPublish(c,file,m,1301,true).has_value());
    // Same length but different mtime, then a stale saves::newest snapshot, are both unstable.
    fs::last_write_time(file,fs::last_write_time(file)+std::chrono::seconds(1));CHECK(!publisher.newestToPublish(c,file,m,1500,false));
    c.bytes=a;CHECK(!publisher.newestToPublish(c,file,m,1501,false));write(file,VEC(VectorProfile));c.bytes=VEC(VectorProfile);CHECK(!publisher.newestToPublish(c,file,m,1502,false));CHECK(!publisher.newestToPublish(c,file,m,1503,false));
    hostFinish(dir,a,b);
    fs::remove_all(dir);return failures?1:0;
}
