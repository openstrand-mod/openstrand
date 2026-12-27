// The server policy (world.h, README "Server policy"): presets and settings, who builds and how much, the players'
// sharing choices, what waits for the builder or the owner and is handed to nobody else meanwhile, withdrawal that
// leaves remnants or removes, the owner removing one builder's objects, what linked servers are given, the saved world.
#include "world.h"
#include <algorithm>
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
static unsigned counter=0;
static bool throws(const std::function<void()>& f){try{f();}catch(const std::exception&){return true;}return false;}
struct Server {
    World w;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}){
        // The sharing rules only: identity keys (the public preset's) is keys_test.cpp's.
        Policy p=presetPolicy(preset);p.identity="none";p.world="save";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}   // what the others are handed; a player's own coming back is serverworld_test.cpp's
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    unsigned placed=0;   // every object 100 m from the others, so the spread setting leaves them all
    Reply build(const std::string& token,const char* type="l",int area=226,int64_t now=100){
        return w.call(token,"createObject",std::string("{\"t\":\"")+type+"\",\"q\":"+std::to_string(area)+",\"px\":"+std::to_string(++placed*10000)+",\"py\":2,\"pz\":3}",now);}
    std::string make(const std::string& token,const char* type="l",int area=226,int64_t now=100){
        auto r=build(token,type,area,now);CHECK(r.status==200);return json::parse(r.body).get("id").string();}
    size_t found(const std::string& token,int area=226,const char* counts=""){
        return json::parse(w.call(token,"findQpidObjects","{\"q\":"+std::to_string(area)+counts+"}",1).body).get("n").get("oa").items().size();}
    bool got(const std::string& token,const std::string& id){
        return json::parse(w.call(token,"getQpidObjects","{\"ids\":[\""+id+"\"]}",1).body).get("n").get("oa").items().size()==1;}
    int64_t likes(const std::string& token,const std::string& id){
        auto l=json::parse(w.call(token,"getQpidObjects","{\"ids\":[\""+id+"\"]}",1).body).get("n").get("oa");return l.items().empty()?-1:l.items()[0].get("lp").integer();}
    size_t history(const std::string& token){return json::parse(w.call(token,"getLikeHistory","{\"since\":0}",900).body).get("like_histories").items().size();}
    json::Value object(const std::string& id){auto all=w.snapshot();for(auto& o:all.get("objects").items())if(o.get("id").string()==id)return o;return {};}
    World::PlayerInfo info(const std::string& id){for(auto& i:w.playerList())if(i.id==id)return i;return {};}
};
static const std::string Ann=playerId("steam-a"),Bob=playerId("steam-b");

static void presets(){
    auto f=presetPolicy("friends"),s=presetPolicy("solo"),p=presetPolicy("public");
    for(auto name:{"friends","solo","public"}){auto c=presetPolicy(name);CHECK(c.storyEarlyFinish=="players"&&c.storyFinish=="players"&&c.storyCases=="players");}
    {auto c=f;
     for(auto good:{"story_early_finish=allow","story_early_finish=ask","story_early_finish=all","story_early_finish=players","story_finish=players","story_finish=each","story_finish=together","story_finish=host","story_cases=off","story_cases=on","story_cases=players"})CHECK(!throws([&]{setPolicy(c,good);}));
     CHECK(c.storyCases=="players");
     for(auto bad:{"story_early_finish=","story_early_finish=each","story_early_finish=Ask","story_finish=unknown","story_finish=","story_finish=Together","story_cases=","story_cases=yes","story_cases=On"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,bad);})&&policyItems(c)==before);}
     // The story cargo rules of the old transport are retired: no setting, no item.
     for(auto retired:{"story_take_cases=share","story_take_cases=keep","story_last_case=always","story_delivered_cargo=keep"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,retired);})&&policyItems(c)==before);}
     setPolicy(c,"story_early_finish=ask");setPolicy(c,"story_finish=together");setPolicy(c,"story_cases=on");
     auto items=policyItems(c);for(auto kv:{std::make_pair("story_early_finish","ask"),std::make_pair("story_finish","together"),std::make_pair("story_cases","on")})CHECK(std::count(items.begin(),items.end(),std::make_pair(std::string(kv.first),std::string(kv.second)))==1);
     for(auto& item:items)CHECK(item.first!="story_take_cases"&&item.first!="story_last_case"&&item.first!="story_delivered_cargo");
     Server server;server.w.setPolicy(c);World restored;restored.restore(server.w.snapshot());CHECK(policyItems(restored.policy())==items);
     // A world file from before 0.3.5 may carry the retired rules: it loads and they are dropped.
     auto retiredDoc=server.w.snapshot();auto retiredPolicy=retiredDoc.get("policy");retiredPolicy.set("story_take_cases","share");retiredPolicy.set("story_last_case","always");retiredPolicy.set("story_delivered_cargo","keep");retiredDoc.set("policy",retiredPolicy);
     World loaded;loaded.restore(retiredDoc);CHECK(policyItems(loaded.policy())==items);
     auto old=server.w.snapshot();auto oldPolicy=old.get("policy");for(auto key:{"story_early_finish","story_cases","story_finish"})oldPolicy.erase(key);old.set("policy",oldPolicy);
     restored.restore(old);CHECK(restored.policy().storyEarlyFinish=="players"&&restored.policy().storyFinish=="players"&&restored.policy().storyCases=="players");}

    {   // characters: all, recommended, sam or a list of keys; canonical text, validated, Sam kept, an older world has all
     auto c=f;for(auto name:{"friends","solo","public"})CHECK(presetPolicy(name).characters=="all");
     for(auto good:{"characters=all","characters=recommended","characters=sam","characters=porter,fragile_suit"})CHECK(!throws([&]{setPolicy(c,good);}));
     for(auto bad:{"characters=nobody","characters=sam,,porter","characters=porter,","characters=all,sam","characters=87"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,bad);})&&policyItems(c)==before);}
     setPolicy(c,"characters= Porter , SAM ,porter");CHECK(c.characters=="porter,sam");   // trimmed, case folded, duplicates collapsed, Sam kept where listed
     setPolicy(c,"characters=SAM");CHECK(c.characters=="sam");setPolicy(c,"characters=");CHECK(c.characters=="all");
     setPolicy(c,"characters=fragile_suit,sam");auto items=policyItems(c);CHECK(std::count(items.begin(),items.end(),std::make_pair(std::string("characters"),std::string("fragile_suit,sam")))==1&&items.back().first=="characters");
     try{setPolicy(c,"characters=nobody");CHECK(false);}catch(const std::exception& e){CHECK(std::string(e.what()).find("nobody")!=std::string::npos);}
     Server server;server.w.setPolicy(c);World restored;restored.restore(server.w.snapshot());CHECK(restored.policy().characters=="fragile_suit,sam"&&policyItems(restored.policy())==items);
     auto old=server.w.snapshot();auto oldPolicy=old.get("policy");oldPolicy.erase("characters");old.set("policy",oldPolicy);World older;older.restore(old);CHECK(older.policy().characters=="all");}
    {   // joiner_cargo: ask by default; the fallback, gear and timeout rules; each saved and restored, an older world has the defaults
     auto c=f;for(auto name:{"friends","solo","public"}){auto d=presetPolicy(name);CHECK(d.joinerCargo=="ask"&&d.joinerCargoFallback=="host"&&d.joinerCargoGear=="keep"&&d.joinerCargoTimeout==120);}
     for(auto good:{"joiner_cargo=ask","joiner_cargo=host","joiner_cargo=order","joiner_cargo=merge","joiner_cargo_fallback=host","joiner_cargo_fallback=order","joiner_cargo_gear=keep","joiner_cargo_gear=aside","joiner_cargo_timeout_seconds=10","joiner_cargo_timeout_seconds=600"})CHECK(!throws([&]{setPolicy(c,good);}));
     for(auto bad:{"joiner_cargo=","joiner_cargo=on","joiner_cargo=Ask","joiner_cargo_fallback=merge","joiner_cargo_fallback=ask","joiner_cargo_gear=all","joiner_cargo_timeout_seconds=9","joiner_cargo_timeout_seconds=601","joiner_cargo_timeout_seconds=x"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,bad);})&&policyItems(c)==before);}
     setPolicy(c,"joiner_cargo=merge");setPolicy(c,"joiner_cargo_fallback=order");setPolicy(c,"joiner_cargo_gear=aside");setPolicy(c,"joiner_cargo_timeout_seconds=45");auto items=policyItems(c);
     for(auto kv:{std::make_pair("joiner_cargo","merge"),std::make_pair("joiner_cargo_fallback","order"),std::make_pair("joiner_cargo_gear","aside"),std::make_pair("joiner_cargo_timeout_seconds","45")})CHECK(std::count(items.begin(),items.end(),std::make_pair(std::string(kv.first),std::string(kv.second)))==1);
     Server server;server.w.setPolicy(c);World restored;restored.restore(server.w.snapshot());CHECK(restored.policy().joinerCargo=="merge"&&restored.policy().joinerCargoFallback=="order"&&restored.policy().joinerCargoGear=="aside"&&restored.policy().joinerCargoTimeout==45&&policyItems(restored.policy())==items);
     auto old=server.w.snapshot();auto oldPolicy=old.get("policy");for(auto key:{"joiner_cargo","joiner_cargo_fallback","joiner_cargo_gear","joiner_cargo_timeout_seconds"})oldPolicy.erase(key);old.set("policy",oldPolicy);World older;older.restore(old);CHECK(older.policy().joinerCargo=="ask"&&older.policy().joinerCargoTimeout==120);}
    {   // story_lead: players, each or one; each player's own unless the host chooses; an older world has players
     auto c=f;for(auto name:{"friends","solo","public"})CHECK(presetPolicy(name).storyLead=="players");
     for(auto good:{"story_lead=players","story_lead=each","story_lead=one"})CHECK(!throws([&]{setPolicy(c,good);}));
     for(auto bad:{"story_lead=","story_lead=on","story_lead=One","story_lead=host","story_lead=all"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,bad);})&&policyItems(c)==before);}
     setPolicy(c,"story_lead=one");auto items=policyItems(c);CHECK(std::count(items.begin(),items.end(),std::make_pair(std::string("story_lead"),std::string("one")))==1);
     Server server;server.w.setPolicy(c);World restored;restored.restore(server.w.snapshot());CHECK(restored.policy().storyLead=="one"&&policyItems(restored.policy())==items);
     auto old=server.w.snapshot();auto oldPolicy=old.get("policy");oldPolicy.erase("story_lead");old.set("policy",oldPolicy);restored.restore(old);CHECK(restored.policy().storyLead=="players");
     }
    {   // play_style: the form is checked, the text is kept, handed out with words and saved; an older world has each player's own
     auto c=f;CHECK(c.playStyle=="players"&&s.playStyle=="players"&&p.playStyle=="players");
     for(auto good:{"play_style=story","play_style=together","play_style=own","play_style=everything","play_style=story+story_early_finish=all+group_bosses=1","play_style=players"})CHECK(!throws([&]{setPolicy(c,good);}));
     for(auto bad:{"play_style=","play_style=Story","play_style=any","play_style=story+","play_style=story+x","play_style=story+x=","play_style=story+=1","play_style=story+a=b c","play_style=story+a=b=c","play_style=players+a=1","play_style=story+A=1"}){auto before=policyItems(c);CHECK(throws([&]{setPolicy(c,bad);})&&policyItems(c)==before);}
     CHECK(throws([&]{setPolicy(c,"play_style=story"+std::string(40,'x'));})&&throws([&]{std::string v="play_style=story";while(v.size()<420)v+="+abcdefgh=1";setPolicy(c,v);}));
     setPolicy(c,"play_style=together+group_bosses=1");Server server;server.w.setPolicy(c);World restored;restored.restore(server.w.snapshot());CHECK(restored.policy().playStyle=="together+group_bosses=1");
     auto old=server.w.snapshot();auto oldPolicy=old.get("policy");oldPolicy.erase("play_style");old.set("policy",oldPolicy);restored.restore(old);CHECK(restored.policy().playStyle=="players");}

    CHECK(f.build=="everyone"&&f.acceptOffers=="auto"&&f.limit==0&&f.withdrawal=="go"&&f.players==int64_t(MaxAccounts)&&f.offerBuilds=="yes"&&f.offerOld=="no");
    CHECK(s.build=="everyone"&&s.acceptOffers=="auto"&&s.limit==0&&s.withdrawal=="go"&&s.players==1);
    CHECK(p.build=="members"&&p.acceptOffers=="review"&&p.limit==200&&p.withdrawal=="stay"&&p.join=="open"&&p.offerOld=="no");
    CHECK(f.order=="newest"&&f.perBuilder==0&&f.spread==20&&s.order=="newest"&&s.perBuilder==0&&s.spread==20&&p.order=="liked"&&p.perBuilder==3&&p.spread==20);
    {Policy c=f;for(const char* good:{"order=liked","per_builder=1000","spread=0","spread=1000"})CHECK(!throws([&]{setPolicy(c,good);}));
     CHECK(c.order=="liked"&&c.perBuilder==1000&&c.spread==1000);
     for(const char* wrong:{"order=best","order=","per_builder=-1","per_builder=1001","spread=-1","spread=1001","spread=8m"}){Policy before=c;CHECK(throws([&]{setPolicy(c,wrong);}));CHECK(policyItems(c)==policyItems(before));}}
    CHECK(throws([]{presetPolicy("open");})&&throws([]{presetPolicy("");}));
    Policy q=f;
    for(const char* good:{"join=open","build=nobody","accept_offers=never","limit=0","limit=4000","withdrawal=stay","players=1","players=65536","offer_builds=ask","offer_old=yes"," build = members "})
        CHECK(!throws([&]{setPolicy(q,good);}));
    CHECK(q.build=="members"&&q.join=="open"&&q.acceptOffers=="never"&&q.limit==4000&&q.players==65536&&q.offerBuilds=="ask"&&q.offerOld=="yes");
    for(const char* wrong:{"","build","build=","build=all","limit=-1","limit=4001","limit=x","players=0","players=65537","offer_builds=maybe","offer_old=ask","withdraw=go","colour=red","accept_offers=Auto"}){
        Policy before=q;CHECK(throws([&]{setPolicy(q,wrong);}));CHECK(policyItems(q)==policyItems(before));}
    // Test mode (README "Server policy"): off in every preset, on only when the owner sets it; nothing else accepted.
    CHECK(f.testMode=="off"&&s.testMode=="off"&&p.testMode=="off");
    {Policy c=f;CHECK(!throws([&]{setPolicy(c,"test_mode=on");})&&c.testMode=="on"&&[&]{auto it=policyItems(c);return std::find(it.begin(),it.end(),std::make_pair(std::string("test_mode"),std::string("on")))!=it.end();}());
     for(const char* wrong:{"test_mode=","test_mode=yes","test_mode=On","test_mode=1","test_mode=true"}){Policy before=c;CHECK(throws([&]{setPolicy(c,wrong);}));CHECK(policyItems(c)==policyItems(before));}
     CHECK(!throws([&]{setPolicy(c,"test_mode=off");})&&c.testMode=="off");}
    CHECK(f.voice=="off"&&s.voice=="off"&&p.voice=="off");
    // Hostile mode and friendly fire: off in every preset, on only when the owner sets them.
    CHECK(f.hostile=="off"&&s.hostile=="off"&&p.hostile=="off"&&f.friendlyFire=="off"&&s.friendlyFire=="off"&&p.friendlyFire=="off");
    // How hard players can hurt each other: stamina (what players were promised) in every preset, full only when the owner says so; the caps are settings.
    CHECK(f.hostileDamage=="job"&&s.hostileDamage=="job"&&p.hostileDamage=="job"&&f.hostileHitCap==100&&f.hostileBudget==450&&f.hostileRoundBlood==0&&s.hostileRoundBlood==0&&p.hostileRoundBlood==0);
    {Policy c=f;setPolicy(c,"hostile_damage=full");setPolicy(c,"hostile_hit_cap=40");setPolicy(c,"hostile_budget=90");setPolicy(c,"hostile_round_blood=25");CHECK(c.hostileDamage=="full"&&c.hostileHitCap==40&&c.hostileBudget==90&&c.hostileRoundBlood==25);
     auto it=policyItems(c);CHECK(std::find(it.begin(),it.end(),std::make_pair(std::string("hostile_damage"),std::string("full")))!=it.end()&&std::find(it.begin(),it.end(),std::make_pair(std::string("hostile_budget"),std::string("90")))!=it.end());
     CHECK(throws([&]{setPolicy(c,"hostile_damage=lethal");})&&throws([&]{setPolicy(c,"hostile_hit_cap=0");})&&throws([&]{setPolicy(c,"hostile_budget=10001");})&&throws([&]{setPolicy(c,"hostile_round_blood=-1");})&&throws([&]{setPolicy(c,"hostile_round_blood=1001");})&&c.hostileDamage=="full"&&c.hostileHitCap==40);
     Server server;server.w.setPolicy(c);World restored([]{return std::string("fresh");});restored.restore(server.w.snapshot());
     CHECK(restored.policy().hostileDamage=="full"&&restored.policy().hostileHitCap==40&&restored.policy().hostileBudget==90&&restored.policy().hostileRoundBlood==25);}
    {Policy c=f;setPolicy(c,"hostile=on");setPolicy(c,"friendly_fire=on");CHECK(c.hostile=="on"&&c.friendlyFire=="on");
     auto it=policyItems(c);CHECK(std::find(it.begin(),it.end(),std::make_pair(std::string("hostile"),std::string("on")))!=it.end());
     CHECK(throws([&]{setPolicy(c,"hostile=yes");})&&throws([&]{setPolicy(c,"friendly_fire=1");})&&c.hostile=="on");
     Server server;server.w.setPolicy(c);World restored([]{return std::string("fresh");});restored.restore(server.w.snapshot());CHECK(restored.policy().hostile=="on"&&restored.policy().friendlyFire=="on");}
    {Policy c=f;setPolicy(c,"voice=on");CHECK(c.voice=="on"&&[&]{auto it=policyItems(c);return std::find(it.begin(),it.end(),std::make_pair(std::string("voice"),std::string("on")))!=it.end();}());
     CHECK(throws([&]{setPolicy(c,"voice=yes");})&&c.voice=="on");
     Server server;server.w.setPolicy(c);World restored([]{return std::string("fresh");});restored.restore(server.w.snapshot());CHECK(restored.policy().voice=="on");
     setPolicy(c,"voice=off");CHECK(c.voice=="off");}
    {Policy c=f;CHECK(c.powers=="jobs"&&p.powers=="jobs"&&s.powers=="jobs");setPolicy(c,"powers=on");CHECK(c.powers=="on"&&throws([&]{setPolicy(c,"powers=off");})&&c.powers=="on");
     Server server;server.w.setPolicy(c);World restored([]{return std::string("fresh");});restored.restore(server.w.snapshot());auto all=policyItems(restored.policy());CHECK(restored.policy().powers=="on"&&std::count(all.begin(),all.end(),std::make_pair(std::string("powers"),std::string("on")))==1);}
    auto items=policyItems(p);CHECK(items.size()==75&&std::count(items.begin(),items.end(),std::make_pair(std::string("group_story"),std::string("off")))==1&&std::count(items.begin(),items.end(),std::make_pair(std::string("ready_world"),std::string("on")))==1&&items[35]==std::make_pair(std::string("rankings"),std::string("off"))&&items[34]==std::make_pair(std::string("contracts"),std::string("on"))&&items[33]==std::make_pair(std::string("board"),std::string("on"))&&items[30]==std::make_pair(std::string("travel"),std::string("nobody"))&&items[29]==std::make_pair(std::string("voice"),std::string("off"))&&items[28]==std::make_pair(std::string("dashboard"),std::string("owner"))&&items[27]==std::make_pair(std::string("stats"),std::string("own"))&&items[19]==std::make_pair(std::string("cargo"),std::string("on"))&&items[20]==std::make_pair(std::string("free_build"),std::string("off"))&&items[21]==std::make_pair(std::string("enemies"),std::string("on"))&&items[22]==std::make_pair(std::string("lockers"),std::string("on"))&&items[23]==std::make_pair(std::string("together"),std::string("on"))&&items[24]==std::make_pair(std::string("test_mode"),std::string("off"))&&items[0].first=="join"&&items[3]==std::make_pair(std::string("limit"),std::string("200"))&&items[11]==std::make_pair(std::string("identity"),std::string("keys"))&&items[36].first=="jobs"&&items[37]==std::make_pair(std::string("job_actions"),std::string("enemies"))&&items[40].first=="job_board");
    CHECK(f.identity=="none"&&s.identity=="none"&&p.identity=="keys");
    // The web dashboard (README "Live web dashboard"): the owner only in every preset.
    CHECK(f.dashboard=="owner"&&s.dashboard=="owner"&&p.dashboard=="owner");
    // How many players near one player he is shown on the relay: generous for friends, 16 for a public server.
    CHECK(f.nearCap==32&&s.nearCap==32&&p.nearCap==16&&items[12]==std::make_pair(std::string("near_cap"),std::string("16")));
    {Policy c=f;for(const char* good:{"near_cap=0","near_cap=1024","near_cap=16"})CHECK(!throws([&]{setPolicy(c,good);}));CHECK(c.nearCap==16);
     for(const char* wrong:{"near_cap=","near_cap=-1","near_cap=1025","near_cap=many"}){Policy before=c;CHECK(throws([&]{setPolicy(c,wrong);}));CHECK(policyItems(c)==policyItems(before));}}
    // Who may publish a route challenge (challenges.h): everyone on friends and solo servers, members on public ones.
    CHECK(f.challenges=="everyone"&&s.challenges=="everyone"&&p.challenges=="members"&&items[13]==std::make_pair(std::string("challenges"),std::string("members")));
    {Policy c=f;for(const char* good:{"challenges=owner","challenges=nobody","challenges=members","challenges=everyone"})CHECK(!throws([&]{setPolicy(c,good);}));CHECK(c.challenges=="everyone");
     for(const char* wrong:{"challenges=","challenges=all","challenges=Owner"}){Policy before=c;CHECK(throws([&]{setPolicy(c,wrong);}));CHECK(policyItems(c)==policyItems(before));}}
    {Policy c=f;CHECK(!throws([&]{setPolicy(c,"identity=keys");})&&c.identity=="keys");for(const char* wrong:{"identity=","identity=yes","identity=Keys"})CHECK(throws([&]{setPolicy(c,wrong);})&&c.identity=="keys");}
    CHECK(Server().w.policy().preset=="friends");
}
static void building(){
    // Nobody builds: the upload is answered as any other (the builder's game keeps its structure) and held for him:
    // nobody else is handed it, nor a linked server, and it is not shared while the policy does not allow it.
    {Server s("friends",{"build=nobody"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
     auto r=s.build(ann);CHECK(r.status==200);auto id=json::parse(r.body).get("id").string();
     CHECK(id.size()==13&&id[0]=='l'&&s.w.objects()==1&&s.object(id).get("share").string()=="held"&&s.object(id).get("held").string()=="build");
     CHECK(s.found(bob)==0&&!s.got(bob,id)&&s.got(ann,id)&&s.w.exportObjects(parseFilter("all"),"",200).get("objects").items().empty());
     CHECK(throws([&]{s.w.offer(Ann,id,true);})&&throws([&]{s.w.review(id,true);})&&s.w.offer(Ann,"",true)==0&&s.w.reviewPlayer(Ann)==0&&s.found(bob)==0);
     {auto w=s.w.waiting();CHECK(w.size()==1&&w[0].held=="build"&&!w[0].forBuilder);}
     CHECK(s.info(Ann).held==1&&s.info(Ann).shared==0);
     {World saved([]{return std::string("fresh");});saved.restore(json::parse(s.w.snapshot().dump()));
      CHECK(json::parse(saved.call(bob,"getQpidObjects","{\"ids\":[\""+id+"\"]}",1).body).get("n").get("oa").items().empty());}
     Policy p=s.w.policy();setPolicy(p,"build=everyone");s.w.setPolicy(p);
     CHECK(s.w.offer(Ann,id,true)==1&&s.found(bob)==1&&s.got(bob,id));}
    // Members only: a non-member's upload is held; once he is a member the owner may share it.
    {Server s("public",{"accept_offers=auto"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
     auto id=s.make(ann);CHECK(s.object(id).get("held").string()=="member"&&s.found(bob)==0&&!s.got(bob,id));
     CHECK(throws([&]{s.w.review(id,true);}));
     s.w.setPlayer(Ann,"member=yes");auto shared=s.make(ann);CHECK(s.found(bob)==1&&s.got(bob,shared));
     CHECK(s.w.review(id,true)==1&&s.found(bob)==2);
     auto bobs=s.make(bob);CHECK(s.found(ann)==0&&!s.got(ann,bobs));
     s.w.setPlayer(Ann,"member=no");auto later=s.make(ann);CHECK(s.object(later).get("held").string()=="member"&&s.found(bob)==2);
     CHECK(s.w.offer(Ann,later,false)==1&&s.object(later).get("share").string()=="kept"&&!s.object(later).has("held"));}
    // Held while its builder is still to be asked: his answer comes first, the owner cannot share it for him.
    {Server s("friends",{"build=nobody"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");s.w.setPlayer(Ann,"offer_builds=ask");
     auto id=s.make(ann);CHECK(s.object(id).get("held_ask").boolean());{auto w=s.w.waiting();CHECK(w.size()==1&&w[0].forBuilder);}
     Policy p=s.w.policy();setPolicy(p,"build=everyone");s.w.setPolicy(p);
     CHECK(throws([&]{s.w.review(id,true);})&&s.w.reviewPlayer(Ann)==0&&s.found(bob)==0);
     CHECK(s.w.offer(Ann,id,true)==1&&s.found(bob)==1);}
    // The limit counts what is shared or waits: past it an upload is held; kept ones do not count; a withdrawal, or a
    // higher limit, makes room again.
    {Server s("friends",{"limit=2","withdrawal=stay"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
     auto first=s.make(ann);s.make(ann,"r");auto third=s.make(ann,"e");
     CHECK(s.object(third).get("held").string()=="limit"&&s.w.objects()==3&&s.found(bob)==2&&!s.got(bob,third)&&s.build(bob).status==200);
     CHECK(throws([&]{s.w.offer(Ann,third,true);})&&throws([&]{s.w.review(third,true);}));
     s.w.setPlayer(Ann,"offer_builds=no");auto kept=s.make(ann,"b");CHECK(s.object(kept).get("share").string()=="kept");s.w.setPlayer(Ann,"offer_builds=default");
     CHECK(s.w.withdraw(Ann,first).remnants==1);CHECK(s.w.offer(Ann,"",true)==1&&s.got(bob,third)&&s.found(bob)==3);
     auto fourth=s.make(ann,"e");CHECK(s.object(fourth).get("held").string()=="limit"&&!s.got(bob,fourth));
     Policy p=s.w.policy();setPolicy(p,"limit=0");s.w.setPolicy(p);CHECK(s.w.reviewPlayer(Ann)==1&&s.got(bob,fourth));}
    {Server s("public",{"build=everyone","limit=1"});auto ann=s.signIn("steam-a","Ann");auto one=s.make(ann),two=s.make(ann,"r");
     CHECK(s.object(one).get("share").string()=="review"&&s.object(two).get("held").string()=="limit");
     CHECK(s.w.reviewPlayer(Ann)==1&&s.object(one).get("share").isNull()&&s.object(two).get("share").string()=="held");}
    // One player (solo): a second account is refused, the first signs in again.
    {Server s("solo");s.signIn("steam-a","Ann");CHECK(s.w.signIn("steam-b","Bob","g").status==403&&s.w.signIn("steam-a","Ann","g").status==200);}
    // Every object records its builder: his id and his name when he built it.
    {Server s;auto ann=s.signIn("steam-a","Ann");auto id=s.make(ann);auto o=s.object(id);CHECK(o.get("creator").string()==Ann&&o.get("name").string()=="Ann"&&!o.has("share"));}
}
static void choices(){
    // offer_builds=no: stored for its builder, handed to nobody else, not by list, not by id, not to like.
    Server s;auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
    CHECK(throws([&]{s.w.setPlayer(Ann,"offer_builds=maybe");})&&throws([&]{s.w.setPlayer("zygo_nobody","offer_builds=no");})&&throws([&]{s.w.setPlayer(Ann,"colour=red");}));
    s.w.setPlayer(Ann,"offer_builds=no");
    auto kept=s.make(ann);CHECK(s.w.objects()==1&&s.object(kept).get("share").string()=="kept");
    CHECK(s.found(bob)==0&&!s.got(bob,kept)&&s.got(ann,kept));
    CHECK(s.w.call(bob,"sendLike","{\"oid\":\""+kept+"\",\"lp\":3}",300).status==200&&s.likes(ann,kept)==0&&s.history(ann)==0);
    // Kept ones do not use up what the asker may be handed of a kind.
    s.w.setPlayer(Ann,"offer_builds=yes");auto shared=s.make(ann);
    for(int i=0;i<3;++i){s.w.setPlayer(Ann,"offer_builds=no");s.make(ann);}
    CHECK(s.found(bob,226,",\"o\":{\"ct\":{\"l\":1}}")==1&&s.found(bob)==1&&s.got(bob,shared));
    // ask: waits for its builder's answer, handed to nobody else meanwhile; yes shares it, no keeps it his.
    s.w.setPlayer(Ann,"offer_builds=ask");auto asked=s.make(ann),second=s.make(ann,"r");
    CHECK(s.object(asked).get("share").string()=="ask"&&s.found(bob)==1&&!s.got(bob,asked)&&s.got(ann,asked));
    {auto w=s.w.waiting();CHECK(w.size()==2&&w[0].forBuilder&&w[0].name=="Ann");}
    CHECK(throws([&]{s.w.review(asked,true);}));                           // not the owner's to answer
    auto bobs=s.make(bob);CHECK(throws([&]{s.w.offer(Ann,bobs,true);}));    // nor another player's
    CHECK(s.w.offer(Ann,asked,true)==1&&s.found(bob)==2&&s.got(bob,asked));
    CHECK(throws([&]{s.w.offer(Ann,asked,true);}));                         // answered already
    CHECK(s.w.offer(Ann,"",false)==1&&s.object(second).get("share").string()=="kept"&&!s.got(bob,second));
    // A player who chose nothing has the server's choice, and "default" goes back to it.
    {Server t("friends",{"offer_builds=no"});auto a=t.signIn("steam-a","Ann"),b=t.signIn("steam-b","Bob");
     t.make(a);CHECK(t.found(b)==0);t.w.setPlayer(Ann,"offer_builds=yes");t.make(a);CHECK(t.found(b)==1);
     t.w.setPlayer(Ann,"offer_builds=default");t.make(a);CHECK(t.found(b)==1);
     t.w.setPlayer(Ann,"offer_old=yes");CHECK(t.info(Ann).offerOld=="yes"&&t.info(Ann).offerBuilds.empty());}
}
static void review(){
    // accept_offers=review: an offered upload waits for the owner and is handed to nobody else until he accepts it.
    Server s("public",{"build=everyone"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
    auto one=s.make(ann),two=s.make(ann,"r"),three=s.make(ann,"e");
    CHECK(s.object(one).get("share").string()=="review"&&s.found(bob)==0&&!s.got(bob,one)&&s.got(ann,one));
    {auto w=s.w.waiting();CHECK(w.size()==3&&!w[0].forBuilder);}
    CHECK(s.w.review(one,true)==1&&s.found(bob)==1&&s.got(bob,one));
    CHECK(s.w.review(two,false)==1&&s.found(bob)==1&&!s.got(bob,two)&&s.object(two).get("share").string()=="kept");
    CHECK(throws([&]{s.w.review(two,true);})&&throws([&]{s.w.review("lnothing00000",true);}));
    auto four=s.make(ann);CHECK(s.w.reviewPlayer(Ann)==2&&s.found(bob)==3&&s.got(bob,three)&&s.got(bob,four)&&s.w.waiting().empty());
    CHECK(throws([&]{s.w.reviewPlayer("zygo_nobody");}));
    // The builder's yes on an "ask" goes on to the owner's review.
    s.w.setPlayer(Ann,"offer_builds=ask");auto five=s.make(ann);CHECK(s.w.offer(Ann,five,true)==1&&s.object(five).get("share").string()=="review"&&!s.got(bob,five));
    // never: an offered upload is kept for its builder.
    {Server t("friends",{"accept_offers=never"});auto a=t.signIn("steam-a","Ann"),b=t.signIn("steam-b","Bob");auto id=t.make(a);
     CHECK(t.object(id).get("share").string()=="kept"&&t.found(b)==0);}
}
static void withdrawal(){
    // stay: what was shared stays as a remnant under its builder's name; what was never shared goes.
    Server s("friends",{"withdrawal=stay"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
    auto shared=s.make(ann),other=s.make(ann,"r");s.w.setPlayer(Ann,"offer_builds=no");auto kept=s.make(ann,"e");s.w.setPlayer(Ann,"offer_builds=ask");auto asked=s.make(ann,"e");
    auto bobs=s.make(bob);
    CHECK(throws([&]{s.w.withdraw(Ann,bobs);})&&s.found(ann)==1);                           // only his own
    CHECK(throws([&]{s.w.withdraw("zygo_nobody","");})&&throws([&]{s.w.withdraw(Ann,"lnothing00000");}));
    auto r=s.w.withdraw(Ann,shared);CHECK(r.remnants==1&&r.removed==0&&s.found(bob)==2&&s.object(shared).get("remnant").boolean());
    CHECK(throws([&]{s.w.withdraw(Ann,shared);}));                                         // withdrawn already
    r=s.w.withdraw(Ann,"");CHECK(r.remnants==1&&r.removed==2&&s.w.objects()==3&&s.found(bob)==2&&s.object(kept).isNull()&&s.object(asked).isNull()&&!s.object(other).isNull());
    CHECK(s.info(Ann).remnants==2&&s.info(Ann).shared==0&&s.info(Ann).kept==0&&s.info(Ann).pending==0);
    // Nobody changes a remnant, its builder included; its likes stay on it and reach nobody's history.
    CHECK(s.w.call(ann,"deleteObject","{\"id\":\""+shared+"\"}",500).status==403&&s.w.call(ann,"updateObject","{\"id\":\""+shared+"\",\"ci\":{\"cp\":1}}",500).status==403);
    CHECK(s.w.call(bob,"deleteObject","{\"id\":\""+shared+"\"}",500).status==403&&s.w.objects()==3);
    CHECK(s.w.call(bob,"sendLike","{\"oid\":\""+shared+"\",\"lp\":4}",600).status==200&&s.likes(bob,shared)==4&&s.history(ann)==0);
    // Ann's name changes; the remnant keeps the one it was built under, also for a linked server.
    s.signIn("steam-a","Annabel");
    {auto out=s.w.exportObjects(parseFilter("all"),"",700);bool seen=false;
     for(auto& o:out.get("objects").items())if(o.get("creator").string()==Ann){seen=true;CHECK(o.get("name").string()=="Ann");}
     CHECK(seen&&out.get("objects").items().size()==3);}
    // go: removed for everyone.
    Server g;auto a=g.signIn("steam-a","Ann"),b=g.signIn("steam-b","Bob");auto id=g.make(a);g.make(a,"r");g.make(b);
    r=g.w.withdraw(Ann,id);CHECK(r.removed==1&&r.remnants==0&&g.found(b)==1&&!g.got(b,id));
    r=g.w.withdraw(Ann,"");CHECK(r.removed==1&&g.w.objects()==1&&g.found(a)==1);
}
static void removal(){
    // The owner removes everything one builder has: built, waiting, kept and remnants, and his likes' history with it.
    Server s("friends",{"withdrawal=stay"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
    auto remnant=s.make(ann);s.make(ann,"r");s.w.setPlayer(Ann,"offer_builds=ask");s.make(ann,"e");s.w.setPlayer(Ann,"offer_builds=no");s.make(ann,"e");
    CHECK(s.w.withdraw(Ann,remnant).remnants==1);
    auto bobs=s.make(bob);s.w.call(ann,"sendLike","{\"oid\":\""+bobs+"\",\"lp\":2}",300);CHECK(s.history(bob)==1);
    s.w.setPlayer(Ann,"offer_builds=yes");auto annNew=s.make(ann);s.w.call(bob,"sendLike","{\"oid\":\""+annNew+"\",\"lp\":2}",300);CHECK(s.history(ann)==1);
    // Objects of two builders from one linked server, both in the same area as the rest.
    auto far=[](const char* id,const char* creator){Shared x;x.server="serverF1";x.id=id;x.creator=creator;x.name=creator;x.updated=10;x.post=json::parse("{\"t\":\"l\",\"q\":226}");return writeShared(x);};
    json::Value doc=json::Value::object();doc.set("format",1);doc.set("kind","coop-world-objects");doc.set("server","serverF1");
    {json::Value list=json::Value::array();list.push(far("lfar100000000","zygo_farone"));list.push(far("lfar200000000","zygo_farone"));list.push(far("lfar300000000","zygo_fartwo"));doc.set("objects",list);}
    s.w.importObjects(doc,parseFilter("all"),false,100);CHECK(s.w.imported()==3&&s.w.objects()==9);
    {auto list=s.w.playerList();CHECK(list.size()==4&&!list[2].known&&!list[3].known&&s.info("zygo_farone").imported==2);}
    CHECK(s.w.removePlayer(Ann)==5&&s.w.objects()==4&&s.found(bob)==3&&s.history(ann)==0&&s.history(bob)==1);
    CHECK(s.info(Ann).known&&s.info(Ann).shared+s.info(Ann).remnants+s.info(Ann).pending+s.info(Ann).kept==0);   // the player stays
    // A builder from a linked server: only what came from him goes, not the others' from the same server.
    CHECK(s.w.removePlayer("zygo_farone")==2&&s.w.imported()==1&&s.w.objects()==2&&s.found(bob)==1&&s.found(ann)==2);
    CHECK(throws([&]{s.w.removePlayer("zygo_nobody");})&&s.w.removePlayer(Ann)==0);
    // ... and it comes back from an import that still has it (the import filter is what keeps it out).
    s.w.importObjects(doc,parseFilter("all"),false,200);CHECK(s.w.imported()==3);
}
static void linked(){
    // A linked server is given only what every player here is handed, remnants included, under their builder's name.
    Server s("public",{"build=everyone","withdrawal=stay"});auto ann=s.signIn("steam-a","Ann");
    auto waits=s.make(ann);auto accepted=s.make(ann,"r");s.w.review(accepted,true);auto rejected=s.make(ann,"e");s.w.review(rejected,false);
    auto remnant=s.make(ann,"b");s.w.review(remnant,true);s.w.withdraw(Ann,remnant);
    auto out=s.w.exportObjects(parseFilter("all"),"",500);CHECK(out.get("objects").items().size()==2);
    for(auto& o:out.get("objects").items())CHECK(o.get("post").get("t").string()=="r"||o.get("post").get("t").string()=="b");
    auto page=json::parse(s.w.linkPull(parseFilter("all"),"{\"format\":1,\"server\":\"serverT1\",\"have\":\"\",\"after\":\"\"}",500).body);CHECK(page.get("objects").items().size()==2);
    // Imports stay read-only, also for the policy commands.
    Server t;t.w.importObjects(out,parseFilter("all"),false,600);auto bea=t.signIn("steam-x","Bea");CHECK(t.found(bea)==2);
    auto annHere=t.signIn("steam-a","Ann");auto all=t.w.snapshot();std::string imported=all.get("objects").items()[0].get("id").string();
    CHECK(throws([&]{t.w.withdraw(Ann,imported);})&&t.w.withdraw(Ann,"").removed==0&&t.w.objects()==2);
    CHECK(t.w.call(annHere,"deleteObject","{\"id\":\""+imported+"\"}",700).status==403);
    (void)waits;
}
static void saved(){
    // The saved world keeps the policy, the players' choices, what waits, what is kept and the remnants.
    Server s("public",{"build=everyone","limit=3"});auto ann=s.signIn("steam-a","Ann"),bob=s.signIn("steam-b","Bob");
    s.w.setPlayer(Bob,"member=yes");s.w.setPlayer(Ann,"offer_old=yes");
    auto waits=s.make(ann),remnant=s.make(ann,"r");s.w.review(remnant,true);s.w.withdraw(Ann,remnant);s.w.setPlayer(Ann,"offer_builds=no");auto kept=s.make(ann,"e");
    auto doc=s.w.snapshot();World r([]{return std::string("fresh");});r.restore(json::parse(doc.dump()));
    CHECK(r.snapshot().dump()==doc.dump()&&doc.get("format").integer()==2);
    CHECK(policyItems(r.policy())==policyItems(s.w.policy())&&r.policy().preset=="public"&&r.policy().limit==3);
    auto rb=json::parse(r.call(bob,"findQpidObjects","{\"q\":226}",1).body).get("n").get("oa").items();
    CHECK(rb.size()==1&&rb[0].get("id").string()==remnant);
    CHECK(json::parse(r.call(bob,"getQpidObjects","{\"ids\":[\""+waits+"\",\""+kept+"\"]}",1).body).get("n").get("oa").items().empty());
    CHECK(r.call(ann,"deleteObject","{\"id\":\""+remnant+"\"}",1).status==403);
    {bool member=false,old=false;for(auto& i:r.playerList()){if(i.id==Bob)member=i.member;if(i.id==Ann)old=i.offerOld=="yes"&&i.offerBuilds=="no";}CHECK(member&&old);}
    // A world file from before the policy: friends, every object shared.
    {auto old=doc;old.set("format",1);old.erase("policy");json::Value objects=json::Value::array();
     for(auto o:doc.get("objects").items()){o.erase("share");o.erase("kept");o.erase("remnant");o.erase("name");objects.push(o);}old.set("objects",objects);
     World o([]{return std::string("fresh");});o.restore(old);
     CHECK(policyItems(o.policy())==policyItems(presetPolicy("friends"))&&o.policy().preset=="friends");
     CHECK(json::parse(o.call(bob,"findQpidObjects","{\"q\":226}",1).body).get("n").get("oa").items().size()==3);}
    // Values that are not allowed refuse the file.
    auto broken=[&](const std::function<void(json::Value&)>& change){auto d=json::parse(doc.dump());change(d);World o([]{return std::string("fresh");});return throws([&]{o.restore(d);});};
    CHECK(broken([](json::Value& d){d.set("format",3);}));
    CHECK(broken([](json::Value& d){json::Value p=d.get("policy");p.set("build","anyone");d.set("policy",p);}));
    CHECK(broken([](json::Value& d){json::Value p=d.get("policy");p.set("preset","club");d.set("policy",p);}));
    CHECK(broken([](json::Value& d){json::Value p=d.get("policy");p.set("speed",1);d.set("policy",p);}));
    CHECK(broken([](json::Value& d){json::Value p=d.get("policy");p.set("limit",-4);d.set("policy",p);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto o:d.get("objects").items()){o.set("share","later");list.push(o);}d.set("objects",list);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto p:d.get("players").items()){p.set("offer_builds","maybe");list.push(p);}d.set("players",list);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto o:d.get("objects").items()){o.set("share","held");list.push(o);}d.set("objects",list);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto o:d.get("objects").items()){o.set("share","held");o.set("held","mood");list.push(o);}d.set("objects",list);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto o:d.get("objects").items()){o.set("held_ask",true);list.push(o);}d.set("objects",list);}));
    CHECK(broken([](json::Value& d){json::Value list=json::Value::array();for(auto o:d.get("objects").items()){json::Value from=json::Value::object();from.set("server","serverF1");from.set("id","lfar100000000");
        from.set("via","serverF1");o.set("origin",from);o.set("remnant",true);list.push(o);break;}d.set("objects",list);}));
    CHECK(!broken([](json::Value&){}));
}
int main(){
    for(auto part:{presets,building,choices,review,withdrawal,removal,linked,saved}){
        try{part();}catch(const std::exception& e){std::fprintf(stderr,"policy oracle: threw %s\n",e.what());++failures;}}
    if(failures)return 1;
    std::puts("policy tests passed");return 0;
}
