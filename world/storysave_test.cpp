// Story save storage and authorisation through Front, without a game. Every protection has a matching mutant.
#include "front.h"
#include <cctype>
#include <cstdio>
#include <chrono>
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace world;
namespace wire=world::storysave;
namespace id=world::identity;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;id::Keys owner=id::makeKeys(),member=id::makeKeys(),other=id::makeKeys();int64_t now=Now;
    Server():f(w,"secret"){w.setOwner(id::account(owner.pub));
        for(auto k:{&member,&other}){auto a=id::account(k->pub);w.apiChoices(a,"yes","no");}
        w.setPlayer(playerId(id::account(member.pub)),"member=yes");}
    Request request(const id::Keys* key,const std::string& method,const std::string& call,const std::string& body=""){
        Request r;r.method=method;r.target="/secret/coop/"+call;r.body=body;r.source={0x0a000002,false,now};
        if(key)for(auto& h:id::signRequest(*key,method,r.target,w.serverId(),body,now,id::newNonce())){
            auto name=h.first;for(auto& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[name]=h.second;}
        return r;}
    Reply call(const id::Keys* key,const std::string& method,const std::string& call,const std::string& body=""){return f.handle(request(key,method,call,body),now);}
    Reply post(const id::Keys* key,const json::Value& body){return call(key,"POST","owner/story-save",body.dump());}
    Reply get(const id::Keys* key){return call(key,"GET","story-save?player="+id::account((key?key:&member)->pub));}
    Reply begin(int64_t gen,const std::string& bytes,std::string title="A checkpoint",int64_t size=-1){auto b=json::Value::object();b.set("op","begin");b.set("generation",gen);b.set("size",size<0?int64_t(bytes.size()):size);b.set("sha256",wire::hash(bytes));b.set("title",title);return post(&owner,b);}
    Reply chunk(int64_t gen,const std::string& all,size_t at,const std::string& bytes){auto b=json::Value::object();b.set("op","chunk");b.set("generation",gen);b.set("sha256",wire::hash(all));b.set("offset",int64_t(at));b.set("bytes",wire::hex(bytes));return post(&owner,b);}
    Reply publish(int64_t gen,const std::string& bytes){auto r=begin(gen,bytes);if(r.status!=200)return r;for(size_t at=0;at<bytes.size();at+=wire::ChunkBytes){r=chunk(gen,bytes,at,bytes.substr(at,wire::ChunkBytes));if(r.status!=200)return r;}return r;}
};
static int64_t generation(const Reply& r){return json::parse(r.body).get("generation").integer();}
int main(){try{
    CHECK(presetPolicy("friends").storySave=="on"&&presetPolicy("public").storySave=="off"&&presetPolicy("solo").storySave=="off");
    for(auto name:{"friends","public","solo"})CHECK(presetPolicy(name).storyStart=="players");
    Policy p;for(auto v:{"players","host_first","host_always","mine","ask"}){setPolicy(p,std::string("story_start=")+v);CHECK(p.storyStart==v);}
    bool bad=false;try{setPolicy(p,"story_start=unknown");}catch(const std::exception&){bad=true;}CHECK(bad);
    CHECK(settingText("story_save","on",0).find("does not read it")!=std::string::npos&&settingText("story_save","off",0).find("kept")!=std::string::npos);
    CHECK(settingText("story_start","players",0).find("launcher")!=std::string::npos);
    CHECK(wire::title(std::string(159,'a')+"\xc3\xa9")==std::string(159,'a')&&wire::title("a\xff\r\nb")=="ab");
    for(auto call:{"story-save","story-save-range?player=x","owner/story-save"})CHECK(wire::privateTarget(std::string("/secret/coop/")+call));
    CHECK(!wire::privateTarget("/secret/coop/policy"));
    Server s;auto first=std::string("opaque checkpoint\0bytes",23); // Deliberately not a parsed game save: only the launcher parses it.
    auto begin=json::Value::object();begin.set("op","begin");begin.set("generation",1);begin.set("size",int64_t(first.size()));begin.set("sha256",wire::hash(first));begin.set("title","secret title");
    CHECK(s.post(nullptr,begin).status==401);CHECK(s.post(&s.member,begin).status==403);CHECK(s.post(&s.other,begin).status==403);
    CHECK(s.get(nullptr).status==403);
    // A group that lets everyone build lets every player of it start with the host's save, an unmarked one included; members only: marked ones.
    CHECK(s.get(&s.other).status==200);{auto stranger=id::makeKeys();CHECK(s.get(&stranger).status==200);}
    for(auto build:{"members","nobody"}){Policy p=s.w.policy();p.build=build;s.w.setPolicy(p);CHECK(s.get(&s.other).status==403&&s.get(&s.member).status==200&&s.get(&s.owner).status==200);}
    {Policy p=s.w.policy();p.build="everyone";s.w.setPolicy(p);}
    auto signedCall=s.request(&s.owner,"POST","owner/story-save",begin.dump());
    auto wrong=signedCall;wrong.headers["x-coop-signature"][0]=wrong.headers["x-coop-signature"][0]=='0'?'1':'0';CHECK(s.f.handle(wrong,s.now).status==401);
    CHECK(s.f.handle(signedCall,s.now).status==200);CHECK(s.f.handle(signedCall,s.now).status==401);
    CHECK(s.chunk(1,first,0,first).status==200);CHECK(generation(s.get(&s.member))==1);
    CHECK(s.begin(2,first).status==200&&generation(s.get(&s.member))==1); // identical hash does not create a generation
    CHECK(s.begin(2,"replacement").status==200);CHECK(s.chunk(2,"replacement",0,"repl").status==200);
    CHECK(generation(s.get(&s.member))==1); // interrupted upload preserves the complete checkpoint
    CHECK(s.chunk(2,"replacement",0,"repl").status==200);CHECK(s.chunk(2,"replacement",1,"bad").status==409);
    CHECK(s.chunk(2,"replacement",4,"acement").status==200);CHECK(generation(s.get(&s.member))==2);
    CHECK(s.begin(1,first).status==409);CHECK(s.begin(2,first).status==409);
    CHECK(s.begin(3,"x","x",int64_t(wire::MaxBytes)+1).status==413);
    CHECK(s.begin(3,"expected").status==200);CHECK(s.chunk(3,"expected",0,"damaged!").status==400);CHECK(generation(s.get(&s.member))==2);
    CHECK(s.begin(4,"title bytes",std::string("\r\n\t")+std::string(300,'T')).status==200);CHECK(s.chunk(4,"title bytes",0,"title bytes").status==200);
    auto meta=json::parse(s.get(&s.member).body);CHECK(meta.get("title").string()==std::string(wire::TitleBytes,'T'));s.now+=30;CHECK(json::parse(s.get(&s.member).body).get("age").integer()==30);
    const auto range="story-save-range?player="+id::account(s.member.pub)+"&generation=4&offset=0&size=5";
    CHECK(s.call(&s.member,"GET",range).body=="title");CHECK(s.call(&s.member,"GET",range+"0").status==416);
    CHECK(s.call(&s.member,"GET","story-save-range?player="+id::account(s.member.pub)+"&generation=2&offset=0&size=1").status==409);
    CHECK(s.call(&s.other,"GET",range).status==403);
    s.w.ban(playerId(id::account(s.member.pub)),true);CHECK(s.get(&s.member).status==403);s.w.ban(playerId(id::account(s.member.pub)),false);
    auto policy=s.w.policy();policy.storySave="off";s.w.setPolicy(policy);CHECK(s.get(&s.member).status==403);CHECK(s.begin(5,"off").status==403);CHECK(s.call(&s.member,"GET",range).status==403);
    policy.storySave="on";policy.identity="keys";s.w.setPolicy(policy);CHECK(generation(s.get(&s.member))==4);
    CHECK(s.call(nullptr,"GET","story-save?player="+id::account(s.member.pub)).status==403);
    // Identity none uses the group prefix and an existing member's account, as other member calls do.
    policy.identity="none";s.w.setPolicy(policy);s.w.apiChoices("group-member","yes","no");s.w.setPlayer(playerId("group-member"),"member=yes");
    CHECK(s.call(nullptr,"GET","story-save?player=group-member").status==200);
    policy.identity="keys";s.w.setPolicy(policy);CHECK(s.call(nullptr,"GET","story-save?player=group-member").status==403);
    {Server rate;auto p=rate.w.policy();p.playerRate=1;p.playerBurst=2;rate.w.setPolicy(p);CHECK(rate.get(&rate.member).status==200);CHECK(rate.get(&rate.member).status==200);CHECK(rate.get(&rate.member).status==429);}
    testsup::TempDir temp("story-save");const auto dir=temp.path;auto path=dir/"world.json";
    {Server disk;disk.f.storySaves.open(path);CHECK(disk.publish(1,"one").status==200);CHECK(disk.begin(2,"partial").status==200);CHECK(disk.chunk(2,"partial",0,"par").status==200);}
    {Server disk;disk.f.storySaves.open(path);CHECK(generation(disk.get(&disk.member))==1);CHECK(disk.publish(2,"two").status==200);CHECK(disk.publish(3,"three").status==200);CHECK(disk.publish(4,"four").status==200);}
    {std::ifstream f(path.string()+".story-save",std::ios::binary);std::string head;std::getline(f,head);if(!head.empty()){auto saved=json::parse(head).get("saves");CHECK(saved.items().size()==3);if(saved.items().size()==3)CHECK(saved.items()[0].get("generation").integer()==4&&saved.items()[2].get("generation").integer()==2);}else CHECK(false);}
    {Server disk;disk.f.storySaves.open(path);CHECK(generation(disk.get(&disk.member))==4);
        {std::ofstream f(path,std::ios::binary);f.seekp(std::streamoff(MaxWorldFileBytes-1));f.put('x');}
        CHECK(disk.publish(5,"disk full").status==507);CHECK(generation(disk.get(&disk.member))==4);fs::remove(path);
        CHECK(json::parse(disk.begin(5,"disk full").body).get("offset").integer()==0);CHECK(disk.publish(5,"disk full").status==200);
        CHECK(disk.call(&disk.owner,"POST","owner/story-save","{\"op\":\"remove\"}").status==200);CHECK(generation(disk.get(&disk.member))==0);CHECK(disk.begin(4,"stale").status==409);}
    {Server disk;disk.f.storySaves.open(path);CHECK(generation(disk.get(&disk.member))==0);CHECK(disk.begin(4,"stale").status==409);CHECK(disk.publish(6,"new").status==200);}
    {std::ofstream f(path.string()+".story-save",std::ios::binary|std::ios::trunc);f<<"damaged store";}
    {Server disk;bool failed=false;try{disk.f.storySaves.open(path);}catch(const std::exception&){failed=true;}CHECK(failed);CHECK(disk.get(&disk.member).status==503);CHECK(disk.call(nullptr,"GET","policy").status==200);}
    // The host's launcher says whether the host plays the group's one shared story; a joiner reads it with no save there (a New Game together).
    {Server st;auto style=[&](const id::Keys* k,const char* body){return st.call(k,"POST","owner/story-save",body);};
     auto hostShared=[&]{return json::parse(st.get(&st.member).body).get("host_shared").boolean();};
     CHECK(st.get(&st.member).status==200&&generation(st.get(&st.member))==0&&!hostShared());          // nothing said: not shared, no save
     CHECK(style(&st.owner,"{\"op\":\"shared_story\",\"shared\":true}").status==200&&hostShared()&&generation(st.get(&st.member))==0);
     CHECK(style(&st.member,"{\"op\":\"shared_story\",\"shared\":false}").status==403&&hostShared());   // only the owner's key says it
     CHECK(style(nullptr,"{\"op\":\"shared_story\",\"shared\":false}").status==401&&hostShared());
     CHECK(style(&st.owner,"{\"op\":\"shared_story\",\"shared\":\"yes\"}").status==400&&hostShared());
     CHECK(style(&st.owner,"{\"op\":\"shared_story\",\"shared\":false}").status==200&&!hostShared());
     CHECK(style(&st.owner,"{\"op\":\"shared_story\",\"shared\":true}").status==200&&st.publish(1,"one").status==200&&hostShared());   // a save does not change it
     auto off=st.w.policy();off.storySave="off";st.w.setPolicy(off);CHECK(style(&st.owner,"{\"op\":\"shared_story\",\"shared\":true}").status==403);}
    return failures?1:0;
    }catch(const std::exception& e){std::fprintf(stderr,"story save oracle: unexpected exception: %s\n",e.what());return 1;}
}
