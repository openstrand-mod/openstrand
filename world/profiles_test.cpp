// Porter profiles (../docs/reference/server-api.md, "Porter profiles", profiles.h): what a player's game says of him with `setPlayerProfile` is
// handed to another player's game that asks with `getPlayerProfile`: only players of this world who said one, only the numbers the game
// knows, never a banned player's; the world file keeps them. The bodies are a real game's.
#include "world.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
using json::Value;
static unsigned counter=0;
constexpr int64_t T0=1700000000;
static const std::string Said="{\"id\":\"\",\"b\":{\"nm\":0,\"dr\":3,\"esp\":1040,\"esf\":2139,\"edl\":5116,\"esv\":16670,\"ebr\":15046,\"rlo\":15165,\"rln\":25052,\"md\":119600,\"dw\":2378,\"db\":237,\"lc\":0,\"slc\":0,"
    "\"sslc\":0,\"mot\":17463297710849,\"ll\":1672511844,\"rmdl\":0,\"pmdl\":0,\"gmdl\":0,\"smdl\":0,\"bmdl\":0,\"rmd\":0,\"pmd\":0,\"gmd\":0,\"smd\":0,\"bmd\":0,\"bid\":7}}";
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};std::map<std::string,std::string> tokens;
    Server(){Policy p=presetPolicy("friends");p.identity="none";w.setPolicy(p);}
    void signIn(const std::string& key){tokens[key]=json::parse(w.signIn(key,key,"g").body).get("session").get("token").string();}
    // As the game sends it: the body in "data", its quotes as they are.
    Reply call(const std::string& who,const char* name,const std::string& body){return w.call(tokens[who],name,"{\"data\":\""+body+"\"}",T0);}
    std::vector<Value> ask(const std::string& who,const std::vector<std::string>& ids,int f=1){
        std::string l;for(auto& i:ids)l+=std::string(l.empty()?"":", ")+"{\"id\":\""+i+"\", \"f\":"+std::to_string(f)+"}";
        const auto r=call(who,"getPlayerProfile","{\"profiles\":["+l+"]}");CHECK(r.status==200);return json::parse(r.body).get("profiles").items();}
};
int main(){
    const std::string Ann=playerId("ann"),Bob=playerId("bob"),Carl=playerId("carl");
    Server s;for(auto k:{"ann","bob","carl"})s.signIn(k);
    CHECK(s.ask("bob",{Ann,Bob}).empty());                                                 // nobody said one yet
    CHECK(s.call("ann","setPlayerProfile",Said).status==200);
    auto v=s.ask("bob",{"steam_76500000000000000",Ann,Carl});
    CHECK(v.size()==1&&v[0].get("id").string()==Ann&&v[0].get("b").get("md").integer()==119600&&v[0].get("b").get("mot").integer()==17463297710849&&v[0].get("b").get("bid").integer()==7&&!v[0].has("d"));
    CHECK(v[0].get("b").members().size()==28);
    v=s.ask("bob",{Ann},2);CHECK(v.size()==1&&!v[0].has("b")&&v[0].get("d").members().size()==8&&v[0].get("d").get("rln").integer()==25052);
    v=s.ask("bob",{Ann},3);CHECK(v.size()==1&&v[0].has("b")&&v[0].has("d"));
    // The newest one counts; what is no number of the game's, or below zero, is not kept; an empty one changes nothing.
    CHECK(s.call("ann","setPlayerProfile","{\"b\":{\"dr\":4,\"md\":-5,\"esp\":\"many\",\"name\":1,\"rlo\":9}}").status==200);
    v=s.ask("bob",{Ann});CHECK(v.size()==1&&v[0].get("b").members().size()==2&&v[0].get("b").get("dr").integer()==4&&v[0].get("b").get("rlo").integer()==9);
    for(auto body:{"{}","{\"b\":{}}","{\"b\":[1]}","{\"b\":{\"x\":1}}"})CHECK(s.call("ann","setPlayerProfile",body).status==200);
    CHECK(s.ask("bob",{Ann}).size()==1);
    // The game's own twenty at once are answered; one request does not ask for a whole world.
    CHECK(s.ask("bob",std::vector<std::string>(200,Ann)).size()==profiles::MostAsked);
    // Kept in the world file.
    {World again{[]{return "tok"+std::to_string(++counter);}};again.restore(s.w.snapshot());const auto t=json::parse(again.signIn("bob","bob","g").body).get("session").get("token").string();
     const auto r=json::parse(again.call(t,"getPlayerProfile","{\"profiles\":[{\"id\":\""+Ann+"\",\"f\":1}]}",T0).body).get("profiles").items();CHECK(r.size()==1&&r[0].get("b").get("dr").integer()==4);}
    // Who is banned is not shown.
    s.w.ban(Ann,true);CHECK(s.ask("bob",{Ann}).empty());
    if(failures){std::fprintf(stderr,"%u profiles oracle failures\n",failures);return 1;}
    std::puts("profiles ok");return 0;
}
