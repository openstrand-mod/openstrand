// The group's story save through Front, without a game (docs/design/group-story-save.md). Every protection has a matching mutant.
#include "front.h"
#include <cctype>
#include <cstdio>
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace world;
namespace wire=world::storysave;
namespace gs=world::groupstory;
namespace id=world::identity;
using Orders=gs::Orders;
static json::Value body(const Reply& r){return json::parse(r.body);}
static std::string verdict(const Reply& r){return body(r).get("verdict").string();}
struct Server {
    World w;Front f;id::Keys owner=id::makeKeys(),anna=id::makeKeys(),ben=id::makeKeys();int64_t now=1800000000;
    Server():f(w,"secret"){w.setOwner(id::account(owner.pub));for(auto k:{&anna,&ben})w.apiChoices(id::account(k->pub),"yes","no");}
    void policy(const std::string& rule){auto p=w.policy();setPolicy(p,rule);w.setPolicy(p);}
    Reply call(const id::Keys* key,const std::string& method,const std::string& call,const std::string& text=""){
        Request r;r.method=method;r.target="/secret/coop/"+call;r.body=text;r.source={0x0a000002,false,now};
        if(key)for(auto& h:id::signRequest(*key,method,r.target,w.serverId(),text,now,id::newNonce())){auto name=h.first;for(auto& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[name]=h.second;}
        return f.handle(r,now);}
    Reply get(const id::Keys& key){return call(&key,"GET","group-story?player="+id::account(key.pub));}
    Reply range(const id::Keys& key,int64_t gen,int64_t at,int64_t n){return call(&key,"GET","group-story-range?player="+id::account(key.pub)+"&generation="+std::to_string(gen)+"&offset="+std::to_string(at)+"&size="+std::to_string(n));}
    json::Value beginning(const Orders& done,const std::string& save,int64_t epoch=1){auto b=json::Value::object();b.set("op","begin");b.set("epoch",epoch);b.set("size",int64_t(save.size()));b.set("sha256",wire::hash(save));b.set("title","After the order");b.set("store","steam");b.set("orders",gs::document(done));return b;}
    Reply begin(const id::Keys* key,const Orders& done,const std::string& save,int64_t epoch=1){return call(key,"POST","group-story",beginning(done,save,epoch).dump());}
    Reply chunk(const id::Keys* key,const std::string& save,size_t at,const std::string& bytes){auto b=json::Value::object();b.set("op","chunk");b.set("sha256",wire::hash(save));b.set("offset",int64_t(at));b.set("bytes",wire::hex(bytes));return call(key,"POST","group-story",b.dump());}
    Reply upload(const id::Keys& key,const Orders& done,const std::string& save,int64_t epoch=1){auto r=begin(&key,done,save,epoch);if(r.status!=200)return r;return chunk(&key,save,0,save);}
    Reply decide(const id::Keys* key,const std::string& op,int64_t gen=0){auto b=json::Value::object();b.set("op",op);b.set("generation",gen);return call(key,"POST","owner/group-story",b.dump());}
    Orders current(){auto v=body(get(anna));return v.has("save")?gs::orders(v.get("save").get("orders")):Orders{};}
    int64_t epoch(){return body(get(anna)).get("epoch").integer();}
};
static void comparing(){
    using R=gs::Relation;const Orders a{10,20},ab{10,20,30},ac{10,20,40};
    CHECK(gs::relation(a,a)==R::Same&&gs::relation(a,ab)==R::Ahead&&gs::relation(ab,a)==R::Behind&&gs::relation(ab,ac)==R::Split);
    CHECK(gs::relation(ab,{10,40,50,60})==R::Split);   // more finished orders is not further on
    const auto bad=[](const char* text){try{gs::orders(json::parse(text));return false;}catch(const std::exception&){return true;}};
    CHECK(bad("[]")&&bad("[2,1]")&&bad("[1,1]")&&bad("[0]")&&bad("[100000]")&&bad("[\"1\"]")&&bad("{}")&&!bad("[1,2]"));
    Orders many;for(int i=1;i<=int(gs::MaxOrders);++i)many.push_back(i);CHECK(gs::orders(gs::document(many))==many);many.push_back(1000);CHECK(bad(gs::document(many).dump().c_str()));
    CHECK(gs::cut(std::string(63,'a')+"\xc3\xa9",64)==std::string(63,'a')&&gs::cut("Anna",64)=="Anna");}
static void rules(){
    CHECK(presetPolicy("friends").groupStory=="everyone"&&presetPolicy("public").groupStory=="off"&&presetPolicy("solo").groupStory=="off");
    Policy p;for(auto v:{"off","owner","members","everyone"}){setPolicy(p,std::string("group_story=")+v);CHECK(p.groupStory==v);}
    bool bad=false;try{setPolicy(p,"group_story=yes");}catch(const std::exception&){bad=true;}CHECK(bad);
    CHECK(settingText("group_story","everyone",0).find("does not read")!=std::string::npos&&settingText("group_story","off",0)!=settingText("group_story","owner",0));
    for(auto call:{"group-story","group-story-range?player=x","owner/group-story"})CHECK(wire::privateTarget(std::string("/secret/coop/")+call));
    Server s;const auto ann=[&](const id::Keys* k){return s.begin(k,{1},"x").status;};
    CHECK(ann(nullptr)==401&&ann(&s.anna)==200);
    {auto p=s.w.policy();p.identity="none";s.w.setPolicy(p);CHECK(ann(nullptr)==401);p.identity="keys";s.w.setPolicy(p);}   // signed on every server
    {   // Without keys the account the game signs in with says who that is; the key is only the launcher's. Nobody is named by somebody else's key.
        auto p=s.w.policy();p.identity="none";s.w.setPolicy(p);s.w.apiChoices("p503453535066748","yes","no");s.w.apiNoticeToken("p503453535066748",s.now,"",1,{},"Ben P");
        const auto as=[&](const std::string& who){return s.call(&s.ben,"GET","group-story?player="+who);};
        CHECK(body(as("p503453535066748")).get("may_publish").boolean()&&as(id::account(s.anna.pub)).status==403&&as("").status!=200);
        s.policy("group_story=members");CHECK(!body(as("p503453535066748")).get("may_publish").boolean());s.w.setPlayer(playerId("p503453535066748"),"member=yes");CHECK(body(as("p503453535066748")).get("may_publish").boolean());
        s.w.ban(playerId("p503453535066748"),true);CHECK(as("p503453535066748").status==403);
        s.policy("group_story=everyone");p=s.w.policy();p.identity="keys";s.w.setPolicy(p);CHECK(as("p503453535066748").status==403);}
    s.policy("group_story=members");CHECK(ann(&s.ben)==403);s.w.setPlayer(playerId(id::account(s.ben.pub)),"member=yes");CHECK(ann(&s.ben)==200&&ann(&s.owner)==200);
    s.policy("group_story=owner");CHECK(ann(&s.ben)==403&&ann(&s.owner)==200&&!body(s.get(s.ben)).get("may_publish").boolean()&&body(s.get(s.owner)).get("may_publish").boolean());
    s.policy("group_story=off");CHECK(ann(&s.owner)==403&&s.get(s.anna).status==403);
    s.policy("group_story=everyone");s.policy("story_save=off");CHECK(ann(&s.anna)==403&&s.get(s.anna).status==403);
    s.policy("story_save=on");s.w.ban(playerId(id::account(s.anna.pub)),true);CHECK(ann(&s.anna)==403&&s.get(s.anna).status==403);
    CHECK(s.call(nullptr,"GET","group-story?player="+id::account(s.ben.pub)).status==403);
    CHECK(s.call(&s.ben,"POST","group-story-range","{}").status==404&&s.call(&s.owner,"GET","owner/group-story").status==404);}
static void goingOn(){
    Server s;CHECK(s.get(s.anna).status==200&&!body(s.get(s.anna)).has("save"));
    CHECK(verdict(s.upload(s.owner,{1,2},"host at two"))=="current"&&s.current()==Orders({1,2}));
    CHECK(verdict(s.upload(s.anna,{1,2,3},"anna at three"))=="current"&&s.current()==Orders({1,2,3}));
    // The host comes back with the old save: nothing of it goes to the group.
    auto old=s.upload(s.owner,{1,2},"host at two, later");CHECK(old.status==409&&verdict(old)=="behind"&&s.current()==Orders({1,2,3}));
    auto same=s.upload(s.ben,{1,2,3},"ben at three");CHECK(same.status==409&&verdict(same)=="same");
    auto v=body(s.get(s.owner)).get("save");CHECK(v.get("by").string()==id::account(s.anna.pub)&&v.get("store").string()=="steam"&&v.get("generation").integer()==2&&v.get("title").string()=="After the order");
    CHECK(s.range(s.owner,2,5,5).body=="at th"&&s.range(s.owner,1,0,1).status==409&&s.range(s.owner,2,5,900).status==416&&s.range(s.owner,2,0,0).status==416);
    CHECK(s.call(&s.owner,"GET","group-story-range?player="+id::account(s.owner.pub)+"&generation=x&offset=0&size=1").status==400);
    auto b=s.beginning({3,1},"x");CHECK(s.call(&s.ben,"POST","group-story",b.dump()).status==400);
    b=s.beginning({1,2,3,4},"x");b.set("size",int64_t(wire::MaxBytes)+1);CHECK(s.call(&s.ben,"POST","group-story",b.dump()).status==413);
    b=s.beginning({1,2,3,4},"expected");CHECK(s.call(&s.ben,"POST","group-story",b.dump()).status==200&&s.chunk(&s.ben,"expected",0,"damaged!").status==400&&s.current()==Orders({1,2,3}));}
static void atOnce(){
    // Two finish an order in the same minute: neither upload throws the other one away, and the slower one is refused when it is whole.
    Server s;const std::string a="anna's save",b="ben's save";
    CHECK(s.begin(&s.anna,{1,2},a).status==200&&s.chunk(&s.anna,a,0,"anna").status==200&&s.begin(&s.ben,{1,2},b).status==200);
    CHECK(body(s.begin(&s.anna,{1,2},a)).get("offset").integer()==4);   // goes on where it stopped
    CHECK(s.chunk(&s.anna,a,0,"anna").status==200&&s.chunk(&s.anna,a,1,"xx").status==409&&s.chunk(&s.anna,a,7,"x").status==409);
    CHECK(verdict(s.chunk(&s.anna,a,4,a.substr(4)))=="current");auto late=s.chunk(&s.ben,b,0,b);CHECK(late.status==409&&verdict(late)=="same"&&body(s.get(s.ben)).get("save").get("name").isString());
    CHECK(s.chunk(&s.ben,b,0,b).status==409);   // and is gone
    std::vector<id::Keys> more;for(size_t i=0;i<=gs::MostStaged;++i)more.push_back(id::makeKeys());
    for(size_t i=0;i<gs::MostStaged;++i)CHECK(s.begin(&more[i],{1,2,3},"m"+std::to_string(i)).status==200);
    CHECK(s.begin(&more.back(),{1,2,3},"one more").status==429);s.now+=gs::StageIdle+1;CHECK(s.begin(&more.back(),{1,2,3},"one more").status==200);
    Server r;int went=0;for(int i=0;i<40;++i)went+=r.begin(&r.anna,{1},"try "+std::to_string(i)).status==200;CHECK(went==gs::UploadsAnHour);
    r.now+=gs::Hour;CHECK(r.begin(&r.anna,{1},"later").status==200);}
static void splits(){
    Server s;s.upload(s.owner,{18},"start");CHECK(verdict(s.upload(s.anna,{18,19},"anna: 19"))=="current");
    auto split=s.upload(s.ben,{18,20},"ben: 20");CHECK(split.status==200&&verdict(split)=="split"&&s.current()==Orders({18,19}));
    auto v=body(s.get(s.anna));const auto other=v.get("split").get("generation").integer();CHECK(gs::orders(v.get("split").get("orders"))==Orders({18,20})&&s.range(s.anna,other,0,1).status==409);
    auto third=s.upload(s.owner,{18,21},"owner: 21");CHECK(third.status==409&&verdict(third)=="split-open");
    CHECK(verdict(s.upload(s.ben,{18,20,21},"ben: 20, 21"))=="split");const auto newer=body(s.get(s.anna)).get("split").get("generation").integer();CHECK(newer>other);
    CHECK(s.decide(&s.anna,"choose",newer).status==403&&s.decide(nullptr,"choose",newer).status==401&&s.decide(&s.owner,"choose",other).status==409);
    CHECK(s.decide(&s.owner,"choose",newer).status==200&&s.current()==Orders({18,20,21})&&s.epoch()==2&&!body(s.get(s.anna)).has("split")&&body(s.get(s.anna)).get("older").items().size()==2);
    auto put=s.upload(s.anna,{18,19,22},"anna goes on");CHECK(put.status==409&&verdict(put)=="moved"&&!body(s.get(s.anna)).has("split"));
    CHECK(verdict(s.upload(s.anna,{18,20,21,22},"anna caught up",2))=="current");
    // Over by itself once somebody has done both.
    CHECK(verdict(s.upload(s.ben,{18,20,21,23},"ben again",2))=="split"&&verdict(s.upload(s.anna,{18,20,21,22,23},"anna both",2))=="current"&&!body(s.get(s.anna)).has("split"));
    // Staying with the group's own save settles it too.
    s.upload(s.ben,{18,20,21,24},"ben once more",2);const auto stay=body(s.get(s.anna)).get("save").get("generation").integer();
    CHECK(s.decide(&s.owner,"choose",stay).status==200&&s.epoch()==3&&!body(s.get(s.anna)).has("split")&&gs::orders(body(s.get(s.anna)).get("older").items()[0].get("orders"))==Orders({18,20,21,24})&&s.decide(&s.owner,"choose",stay).status==409);}
static void goingBack(){
    Server s;for(int64_t n=1;n<=5;++n){Orders o;for(int64_t i=1;i<=n;++i)o.push_back(i);CHECK(verdict(s.upload(s.anna,o,"save "+std::to_string(n)))=="current");}
    auto older=body(s.get(s.anna)).get("older");CHECK(older.items().size()==2&&older.items()[1].get("generation").integer()==3);
    CHECK(s.decide(&s.anna,"rollback",4).status==403&&s.decide(&s.owner,"rollback",1).status==409&&s.decide(&s.owner,"rollback",5).status==409);
    CHECK(s.decide(&s.owner,"rollback",4).status==200&&s.current()==Orders({1,2,3,4})&&s.range(s.ben,4,0,6).body=="save 4");
    const auto kept=[&]{std::vector<int64_t> v;const auto all=body(s.get(s.anna)).get("older");for(auto& m:all.items())v.push_back(m.get("generation").integer());return v;};
    CHECK(kept()==std::vector<int64_t>({5,3}));   // the newer one is still there: a wrong click is taken back the same way
    CHECK(s.decide(&s.owner,"rollback",5).status==200&&s.current()==Orders({1,2,3,4,5})&&kept()==std::vector<int64_t>({4,3})&&s.decide(&s.owner,"rollback",4).status==200&&s.epoch()==4);
    auto again=s.upload(s.anna,{1,2,3,4,5},"save 5");CHECK(again.status==409&&verdict(again)=="moved"&&s.current()==Orders({1,2,3,4}));   // not back by itself
    CHECK(verdict(s.upload(s.ben,{1,2,3,4,6},"another way",4))=="current");
    s.policy("group_story=off");CHECK(s.decide(&s.owner,"rollback",4).status==403&&s.decide(&s.owner,"remove").status==200);s.policy("group_story=everyone");CHECK(s.current().empty()&&s.epoch()==5);
    CHECK(s.decide(&s.owner,"something").status==400);}
static void onDisk(){
    testsup::TempDir temp("group-story");const auto path=temp.path/"world.json",file=temp.path/"world.json.group-story";
    {Server s;s.f.groupStory.open(path);CHECK(verdict(s.upload(s.anna,{1},"one"))=="current"&&verdict(s.upload(s.anna,{1,2},"one two"))=="current"&&verdict(s.upload(s.ben,{1,3},"one three"))=="split"&&s.begin(&s.anna,{1,2,4},"half").status==200);}
    {Server s;s.f.groupStory.open(path);auto v=body(s.get(s.anna));CHECK(s.current()==Orders({1,2})&&gs::orders(v.get("split").get("orders"))==Orders({1,3})&&v.get("older").items().size()==1);
        CHECK(s.chunk(&s.anna,"half",0,"half").status==409);CHECK(s.decide(&s.owner,"choose",3).status==200&&s.range(s.anna,3,0,9).body=="one three");}
    // The old story save beside it is another store: it neither reads nor empties this one.
    {Server s;s.f.storySaves.open(path);s.f.groupStory.open(path);CHECK(s.epoch()==2&&s.current()==Orders({1,3})&&s.call(&s.owner,"POST","owner/story-save","{\"op\":\"remove\"}").status==200&&s.current()==Orders({1,3}));}
    {Server s;s.f.groupStory.open(path);fs::permissions(temp.path,fs::perms::owner_read|fs::perms::owner_exec);auto full=s.upload(s.anna,{1,3,4},"no room",2);fs::permissions(temp.path,fs::perms::owner_all);
        CHECK(full.status==507&&s.current()==Orders({1,3})&&verdict(s.chunk(&s.anna,"no room",0,"no room"))=="current");}   // the last piece again, once there is room
    {std::string all;{std::ifstream f(file,std::ios::binary);all.assign(std::istreambuf_iterator<char>(f),{});}all[all.size()-1]^=1;std::ofstream(file,std::ios::binary|std::ios::trunc)<<all;}
    {Server s;bool failed=false;try{s.f.groupStory.open(path);}catch(const std::exception&){failed=true;}CHECK(failed&&s.get(s.anna).status==503&&s.call(nullptr,"GET","policy").status==200);}}
// Who was away reads in the journal who finished what, and that the owner chose another save (journal.h).
static void journalLines(){
    Server s;const auto lines=[&](const id::Keys& k){auto r=s.call(nullptr,"GET","journal");CHECK(r.status==403);Request q;q.method="GET";q.target="/secret/coop/journal";q.headers["x-coop-token"]=s.w.apiNoticeToken(id::account(k.pub),s.now,"",id::relayId(k.pub)).get("token").string();
        std::string out;const auto d=body(s.f.handle(q,s.now));const auto list=d.get("lines");for(auto& l:list.items()){out+=l.get("kind").string()+(l.get("mine").boolean()?"!":"")+":";const auto o=l.get("orders");for(auto& n:o.items())out+=std::to_string(n.integer())+",";out+=" ";}return out;};
    s.upload(s.owner,{1,2},"start");CHECK(lines(s.anna).empty());
    s.upload(s.anna,{1,2,3,4},"anna");CHECK(lines(s.ben)=="story:3,4, "&&lines(s.anna)=="story!:3,4, ");
    s.upload(s.ben,{1,2,3,5},"ben");CHECK(lines(s.anna)=="split:5, story!:3,4, ");
    s.decide(&s.owner,"choose",2);CHECK(lines(s.anna)=="split:5, story!:3,4, ");          // the group stays where it was: no news
    s.decide(&s.owner,"rollback",1);CHECK(lines(s.anna)=="moved: split:5, story!:3,4, ");}
// The shared cases a save holds travel with it: to whoever takes it, over a restart of the server, and nothing but what is known of them.
static void casesInIt(){
    testsup::TempDir temp("group-story-cases");const auto path=temp.path/"world.json";
    const auto one=[](int n){auto o=json::Value::object();o.set("book","77");o.set("id","c"+std::to_string(n));o.set("slot","18446741874686296064");o.set("hash",n);o.set("x",1);o.set("y",2.5);o.set("z",3);o.set("area",226);return o;};
    const auto list=[&](int from,int n){auto l=json::Value::array();for(int i=0;i<n;++i)l.push(one(from+i));return l;};
    const auto up=[&](Server& s,const id::Keys& key,const Orders& done,const std::string& save,const json::Value& cases){auto b=s.beginning(done,save);b.set("cases",cases);const auto r=s.call(&key,"POST","group-story",b.dump());return r.status==200?s.chunk(&key,save,0,save):r;};
    // A broken version lists nothing: that fails the check, it does not end the test.
    const auto nth=[](const json::Value& list,size_t n){const auto l=list.items();return n<l.size()?l[n]:json::Value::object();};
    const auto names=[](const json::Value& save){std::string out;const auto l=save.get("cases");for(auto& c:l.items())out+=c.get("id").string()+" ";return out;};
    {Server s;s.f.groupStory.open(path);auto more=one(1);more.set("secret","x");auto l=json::Value::array();l.push(more);l.push(one(2));
     CHECK(verdict(up(s,s.anna,{1},"one",l))=="current");const auto v=body(s.get(s.ben));CHECK(names(v.get("save"))=="c1 c2 "&&!nth(v.get("save").get("cases"),0).has("secret")&&nth(v.get("save").get("cases"),1).get("y").real()==2.5);
     // The most of them, in every save that is kept: the list still fits what the server writes.
     const int most=int(gs::CasesMost);
     CHECK(verdict(up(s,s.anna,{1,2},"two",list(1000,most)))=="current"&&verdict(up(s,s.anna,{1,2,3},"three",list(2000,most)))=="current"&&verdict(up(s,s.ben,{1,2,4},"four",list(3000,most)))=="split");
     CHECK(up(s,s.anna,{1,2,3,5},"five",list(1,most+1)).status==400&&s.current()==Orders({1,2,3}));}
    {Server s;s.f.groupStory.open(path);auto v=body(s.get(s.anna));CHECK(v.get("save").get("cases").items().size()==gs::CasesMost&&nth(v.get("save").get("cases"),0).get("id").string()=="c2000");
     CHECK(v.get("split").isObject()&&!v.get("split").has("cases")&&!nth(v.get("older"),0).has("cases"));
     // The other side of the split is the group's now, with what lies in it.
     CHECK(s.decide(&s.owner,"choose",v.get("split").get("generation").integer()).status==200);CHECK(nth(body(s.get(s.anna)).get("save").get("cases"),0).get("id").string()=="c3000");}
    const auto bad=[&](const char* field,const json::Value& value){auto o=one(1);o.set(field,value);auto l=json::Value::array();l.push(o);try{gs::cases(l);return false;}catch(const std::exception&){return true;}};
    CHECK(!bad("id","c1")&&bad("id","")&&bad("id",std::string(25,'c'))&&bad("slot",5)&&bad("hash",0)&&bad("x",1e9)&&bad("area","1")&&bad("book","a\nb")&&gs::cases(json::Value()).items().empty());
}
int main(){journalLines();try{comparing();casesInIt();rules();goingOn();atOnce();splits();goingBack();onDisk();if(!failures)std::puts("group story oracles passed");return failures?1:0;}
    catch(const std::exception& e){std::fprintf(stderr,"group story oracle: unexpected exception: %s\n",e.what());return 1;}}
