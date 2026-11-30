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
namespace fs=std::filesystem;
using namespace launcher;
namespace wire=world::storysave;
namespace id=world::identity;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"story client oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
#define VEC(v) std::string(v,sizeof(v)-1)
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
    ff::Session guest{"guest1","gueststory",s.w.serverId(),true,false};
    CHECK(ff::eligible(guest,covered,0,"shared1"));CHECK(!ff::eligible(guest,covered,1,"shared1"));CHECK(!ff::eligible(guest,covered,0,"otherstory"));
    auto wrong=guest;wrong.server="another";CHECK(!ff::eligible(wrong,covered,0,"shared1"));wrong=guest;wrong.shared=false;CHECK(!ff::eligible(wrong,covered,0,""));
    auto none=covered;none.coverage={};CHECK(!ff::eligible(guest,none,0,""));
    CHECK(ff::offerAtStart(playthroughs::Kind::Shared,playthroughs::Start::HostFirst,covered,0,guest.server,"shared1"));
    CHECK(!ff::offerAtStart(playthroughs::Kind::Own,playthroughs::Start::HostAlways,covered,0,guest.server,"shared1"));
    CHECK(!ff::offerAtStart(playthroughs::Kind::Shared,playthroughs::Start::Mine,covered,0,guest.server,"shared1"));
    auto staged=ff::stage(guest,covered,a,123,dir/"staging"/"checkpoint.dat","Host");
    CHECK(staged.hash==wire::hash(saves::resign(a,saves::userForAccount(123))));
    auto offer=ff::document(staged,guest);CHECK(offer.get("instance").string()=="guest1"&&offer.get("generation").integer()==1&&offer.get("next_start").boolean());
    struct Corrupt:playthroughs::Fs {void write(const fs::path& file,const std::string&) override{launcher::atomicWrite(file,"bad readback");}} corrupt;
    bool refused=false;try{ff::stage(guest,covered,a,123,dir/"bad-stage.dat","Host",&corrupt);}catch(const std::exception&){refused=true;}CHECK(refused);
    CHECK(!fs::exists(dir/"manualsave0"));
    ff::Session host{"host1","shared1",guest.server,true,true};auto account=dir/"account",mod=dir/"mod";fs::create_directories(account/"autosave1");fs::create_directories(mod);write(account/"autosave1"/"checkpoint.dat",a);
    auto manifest=world::storyfinish::document(coverage);manifest.set("file","autosave1");manifest.set("stamp",1);manifest.set("size",int64_t(a.size()));manifest.set("sha256",wire::hash(a));manifest.set("time",1800000000);write(mod/"story-finish-ready.json",manifest.dump());
    json::Value exactCoverage;CHECK(ff::exact(mod,account,host,exactCoverage).has_value());host.instance="oldhost";CHECK(!ff::exact(mod,account,host,exactCoverage));host.instance="host1";
    write(account/"autosave1"/"checkpoint.dat",b);CHECK(!ff::exact(mod,account,host,exactCoverage));
    auto huge=extra;huge.set("future",std::string(world::storyfinish::MaxCoverage,'x'));bool bounded=false;try{auto v=wire::document(covered,1800000000);v.set("coverage",huge);wire::metadata(v);}catch(const std::exception&){bounded=true;}CHECK(bounded);
    // Servers keep bounded unknown fields without interpreting mission ids.
    auto begin=json::Value::object();begin.set("op","begin");begin.set("generation",10);begin.set("size",int64_t(a.size()));begin.set("sha256",wire::hash(a));begin.set("title","");begin.set("coverage",huge);
    CHECK(s.f.storySaves.api(s.w,"POST","owner/story-save","",begin.dump(),id::account(s.keys.pub),std::time(nullptr)).status==400);
    CHECK(storysave::forgetFinished(s.t,fetch,why));CHECK(storysave::describe(s.t,fetch,d,why)&&!d.finished&&d.save.generation>0);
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
