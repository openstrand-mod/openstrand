// Who is drawn as which character, end to end without the game (charplan.h driving charbody.h against a fake game): 20 fake
// players of 6 characters under the budget (the nearest 8 within 80 m and at most 4 kinds, the same set whatever the order
// players arrive in), no flapping on a boundary walk, a cutscene taking every body away and the remake waiting for the quiet
// time, show_characters off and the server rule on the receiving side, the retry ladder up to character_retries, the load
// clock that stands while the game is stopped, the hide time, a world change, and the lab's forced character (which is rationed
// like a pick). docs/design/character-choice.md 3.7, 3.9 and stage 5.
#define TEST_LABEL "charplan"
#include "charplan.h"
#include "../common/test_support.h"
#include <algorithm>
using namespace mod;using namespace mod::charplan;using mod::charbody::State;
using entityspawn::Poll;
namespace {
constexpr uint8_t Porter=2,Fragile=3,Die=4,Cliff=5,Dead=7,FragileSuit=16;   // the ids this test offers
const uint8_t Six[]={Porter,Fragile,Die,Cliff,Dead,FragileSuit};
struct Game {
    std::map<uint64_t,uint8_t> spawns;uint64_t next=0x1000;std::set<uint64_t> released;
    unsigned begins=0,ends=0,forgets=0;bool refuseBegin=false,failLoad=false,neverLoad=false;
    std::vector<uint8_t> beganIds;
    charbody::Api api(){
        charbody::Api a;
        a.begin=[this](const characters::Body& b,const puppet::Transform&)->uint64_t{
            if(refuseBegin)return 0;
            ++begins;beganIds.push_back(b.id);const uint64_t t=next+=0x10;spawns[t]=b.id;return t;};
        a.poll=[this](uint64_t t,uint64_t& e)->Poll{if(failLoad)return Poll::Failed;if(neverLoad)return Poll::Loading;e=t+8;return Poll::Ready;};
        a.inspect=[](uint64_t,const characters::Body&){charbody::Facts f;f.read=f.guidMatches=f.controlledResource=f.skinnedModel=f.namesMatch=true;f.joints=77;return f;};
        a.collisionOff=[](uint64_t){return charbody::Collision{true,0,false};};
        a.place=[](uint64_t,const puppet::Transform&){};a.visible=[](uint64_t,bool){};
        a.alive=[](uint64_t){return true;};
        a.end=[this](uint64_t t,uint64_t){++ends;released.insert(t);};
        a.forgetWorld=[this]{++forgets;spawns.clear();};
        return a;}
};
struct Rig {
    Game g;characterrules::Settings s;Planner pl;charbody::Bodies b;Frame f;std::vector<Player> players;
    uint64_t now=0,world=7;bool stopped=false;std::vector<std::string> log;
    explicit Rig(characterrules::Settings st=characterrules::Settings()):s(st),pl(st),b(g.api(),st,[this](const std::string& l){log.push_back(l);}){
        f.here=std::array<double,3>{0,0,0};}
    void tick(uint64_t dt=100){
        now+=dt;f.now=now;f.world=world;
        auto w=pl.plan(f,players);
        charbody::Context c;c.now=now;c.world=world;c.stopped=stopped||f.hushed;c.event=f.event||f.hushed;
        b.tick(c,w);}
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=100)tick();}
    std::set<uint64_t> live() const {std::set<uint64_t> r;for(const auto& p:players)if(b.state(p.id)==State::Live)r.insert(p.id);return r;}
    bool has(const std::string& part) const {for(auto& l:log)if(l.find(part)!=std::string::npos)return true;return false;}
};
Player player(uint64_t id,uint8_t chose,double x,bool visible=true){
    Player p;p.id=id;p.chose=chose;if(visible){puppet::Transform t;t.position={x,0,0};p.goal=t;}return p;}
// 20 fake players of 6 characters at 10, 12, ... metres: ids 100..119
std::vector<Player> crowd(){std::vector<Player> v;for(unsigned i=0;i<20;++i)v.push_back(player(100+i,Six[i%6],10+2.0*i));return v;}
using V=std::set<uint64_t>;
}
int main(){
    characters::setOfferedOverride({Porter,Fragile,Die,Cliff,Dead,FragileSuit});
    const V nearest8{100,101,102,103,106,107,108,109};   // the nearest, four kinds (2,3,4,5), the fifth and sixth kinds skipped
    // ---- 20 players, 6 characters: the nearest 8 within 80 m and at most 4 kinds ----
    {
        Rig r;r.players=crowd();r.run(15000);
        CHECK(r.live()==nearest8);
        std::set<uint8_t> kinds;for(auto p:r.live())kinds.insert(r.g.spawns.at(r.b.entity(p)-8));
        CHECK(kinds.size()==4&&r.b.size()==8&&r.pl.wanted()==20&&r.pl.chosen()==8);
        // the same set whatever order the players arrive in (every game picks alike)
        Rig o;o.players=crowd();std::reverse(o.players.begin(),o.players.end());o.run(15000);
        CHECK(o.live()==nearest8);
        // a player beyond 80 m is never given a body, however few others there are
        Rig far;far.players={player(1,Fragile,60),player(2,Fragile,85),player(3,Cliff,200)};far.run(10000);
        CHECK(far.live()==V({1}));
        // character_bodies = 1: the nearer is a character, the farther stays Sam
        characterrules::Settings one;one.bodies=1;Rig n(one);n.players={player(7,Fragile,30),player(8,Cliff,10)};n.run(10000);
        CHECK(n.live()==V({8}));
    }
    // ---- no flapping: a player walking over the 80 m boundary keeps one body ----
    {
        Rig r;r.players={player(100,Fragile,70)};r.run(8000);CHECK(r.live()==V({100}));
        const unsigned begun=r.g.begins;
        for(int i=0;i<300;++i){r.players[0]=player(100,Fragile,i%2?78:82);r.tick();}
        CHECK(r.live()==V({100})&&r.g.begins==begun&&r.g.ends==0);
    }
    // ---- a player who walks beyond character_metres is drawn as Sam, and the log says it is the distance ----
    {
        Rig r;r.players={player(100,Fragile,70)};r.run(8000);CHECK(r.live()==V({100}));
        r.players[0]=player(100,Fragile,120.4);r.run(12000);   // past the hold (character_hold_s)
        CHECK(r.live().empty()&&r.g.ends==1);
        CHECK(r.has("CHARACTER removed fragile for player 100: the player is 120 m away, beyond character_metres (80 m)"));
        CHECK(!r.has("the player is Sam again"));
        // a player who really picks Sam again is still told so
        Rig s;s.players={player(100,Fragile,30)};s.run(8000);CHECK(s.live()==V({100}));
        s.players[0]=player(100,characters::SamId,30);s.run(3000);
        CHECK(s.live().empty()&&s.has("CHARACTER removed fragile for player 100: the player is Sam again")&&!s.has("character_metres"));
        // past character_bodies (not the distance): the log names the budget
        characterrules::Settings one;one.bodies=1;one.holdS=0;Rig n(one);n.players={player(7,Fragile,30)};n.run(8000);CHECK(n.live()==V({7}));
        n.players.push_back(player(8,Fragile,5));n.run(3000);
        CHECK(n.live()==V({8})&&n.has("CHARACTER removed fragile for player 7: other players are nearer (character_bodies / character_kinds)")&&!n.has("Sam again"));
    }
    // ---- a cutscene takes every body; the remake waits for the quiet time ----
    {
        Rig r;r.players=crowd();r.run(15000);CHECK(r.live()==nearest8&&r.g.ends==0);
        const unsigned begun=r.g.begins;
        r.f.event=true;r.run(1000);
        CHECK(r.live().empty()&&r.b.size()==0&&r.g.ends==begun);
        r.run(4000);CHECK(r.g.begins==begun);   // still in the event
        r.f.event=false;r.run(charbody::QuietMs-1500);
        CHECK(r.g.begins==begun&&r.b.size()==0);   // the quiet time: nothing is made
        r.run(12000);CHECK(r.live()==nearest8&&r.g.begins>begun);
        CHECK(r.has("a cutscene or other event is on"));
    }
    // ---- a menu or a terminal only hides them: the same bodies are back in the tick it ends ----
    {
        Rig r;r.players=crowd();r.run(15000);CHECK(r.live()==nearest8);
        const unsigned begun=r.g.begins;const auto all=r.players;
        const auto shown=[&]{V v;for(const auto& p:all)if(r.b.shownEntity(p.id))v.insert(p.id);return v;};
        CHECK(shown()==nearest8);
        r.f.hushed=true;r.players.clear();r.run(300000);   // the caller lists nobody meanwhile; minutes at a terminal
        CHECK(shown().empty()&&r.b.size()==8&&r.g.ends==0&&r.pl.chosen()==8);
        r.f.hushed=false;r.players=all;r.tick();
        CHECK(shown()==nearest8&&r.g.begins==begun);
        // a load meanwhile takes them at once
        r.f.hushed=true;r.players.clear();r.run(1000);CHECK(r.b.size()==8);
        r.f.event=true;r.tick();CHECK(r.b.size()==0);
        r.f.event=false;r.tick();CHECK(r.b.size()==0&&r.pl.wanted()==0);
        // switched off meanwhile: gone; another world: forgotten
        r.f.hushed=false;r.players=all;r.run(20000);CHECK(shown()==nearest8);
        r.f.hushed=true;r.f.showCharacters=false;r.tick();CHECK(r.b.size()==0);
        r.f.showCharacters=true;r.f.hushed=false;r.run(20000);CHECK(shown()==nearest8);
        r.f.hushed=true;r.world=8;r.players.clear();r.tick();CHECK(r.b.size()==0&&r.pl.wanted()==0);
        // a player who left meanwhile goes when it ends
        Rig q;q.players={player(1,Fragile,10),player(2,Cliff,12)};q.run(12000);CHECK(q.live()==V({1,2}));
        const auto two=q.players;q.f.hushed=true;q.players.clear();q.run(1000);
        q.f.hushed=false;q.players={two[0]};q.tick();CHECK(q.b.size()==1&&q.b.shownEntity(1));
    }
    // ---- show_characters off removes all at once, on brings them back ----
    {
        Rig r;r.players=crowd();r.run(15000);CHECK(r.live()==nearest8);
        r.f.showCharacters=false;r.tick();
        CHECK(r.b.size()==0&&r.g.ends==8);
        r.run(5000);CHECK(r.b.size()==0&&r.g.begins==8);
        r.f.showCharacters=true;r.run(8000);CHECK(r.live()==nearest8);
    }
    // ---- the server rule is applied by the receiver ----
    {
        Rig r;r.players=crowd();
        std::string why;CHECK(characters::parseRule("porter,fragile",r.f.rule,why));
        r.run(15000);
        V want;for(unsigned i=0;i<20;++i)if(Six[i%6]==Porter||Six[i%6]==Fragile)want.insert(100+i);
        CHECK(!want.empty()&&r.live()==V(want.begin(),std::next(want.begin(),std::min<size_t>(8,want.size()))));
        for(auto p:r.live())CHECK(r.g.spawns.at(r.b.entity(p)-8)==Porter||r.g.spawns.at(r.b.entity(p)-8)==Fragile);
        Rig sam;sam.players=crowd();sam.f.rule.kind=characters::Rule::Kind::SamOnly;sam.run(10000);
        CHECK(sam.b.size()==0&&sam.g.begins==0);
    }
    // ---- the retry ladder: a failed id waits, comes back, and stops at character_retries ----
    {
        characterrules::Settings s;s.retries=2;s.retryS={10,20};
        Rig r(s);r.players={player(7,Fragile,10)};r.g.failLoad=true;
        r.run(6000);CHECK(r.g.begins==1&&r.b.size()==0&&r.has("tried again later"));
        r.run(8000);CHECK(r.g.begins==1);                        // 10 s have not passed
        r.run(3000);CHECK(r.g.begins==2);                        // the first retry
        r.run(15000);CHECK(r.g.begins==2);                       // the second wait is 20 s
        r.run(8000);CHECK(r.g.begins==3&&r.b.ladder().givenUp(Fragile)&&r.has("given up for this world"));
        r.g.failLoad=false;r.run(120000);CHECK(r.g.begins==3&&r.b.size()==0);   // given up: the player stays Sam
        // a new world starts the ladder again
        r.world=9;r.run(charbody::QuietMs+2000);CHECK(r.live()==V({7})&&r.g.begins==4);
        // a body that is not started at all is on the same ladder
        Rig q(s);q.players={player(7,Fragile,10)};q.g.refuseBegin=true;q.run(30000);CHECK(q.g.begins==0&&q.b.counters().failed>=2&&q.b.counters().failed<=3);
        // character_retries = 0: never again
        characterrules::Settings none;none.retries=0;Rig z(none);z.players={player(7,Fragile,10)};z.g.failLoad=true;z.run(8000);z.g.failLoad=false;z.run(400000);
        CHECK(z.g.begins==1&&z.b.size()==0);
    }
    // ---- the load clock stands while the game is stopped (character_load_ms) ----
    {
        characterrules::Settings s;s.loadMs=3000;
        Rig r(s);r.players={player(7,Fragile,10)};r.g.neverLoad=true;r.run(charbody::QuietMs+500);
        CHECK(r.g.begins==1);
        r.stopped=true;r.run(20000);CHECK(r.b.counters().timeouts==0&&r.b.state(7)==State::Loading);
        r.stopped=false;r.run(4000);CHECK(r.b.counters().timeouts==1&&r.b.size()==0);
    }
    // ---- a hidden player's body is removed after character_hide_s; a hidden player takes no budget place ----
    {
        characterrules::Settings s;s.hideS=2;
        Rig r(s);r.players={player(7,Fragile,10)};r.run(8000);CHECK(r.live()==V({7}));
        r.players[0]=player(7,Fragile,10,false);r.run(1000);CHECK(r.b.state(7)==State::Live);
        r.run(2000);CHECK(r.b.size()==0&&r.has("hidden too long"));
        characterrules::Settings two;two.bodies=2;Rig h(two);
        for(unsigned i=0;i<4;++i)h.players.push_back(player(1+i,Fragile,5+i,false));   // nearer, but hidden and without a body
        h.players.push_back(player(10,Cliff,20));h.players.push_back(player(11,Cliff,25));h.players.push_back(player(12,Cliff,30));
        h.run(10000);CHECK(h.live()==V({10,11}));
    }
    // ---- a world change forgets everything without native calls ----
    {
        Rig r;r.players=crowd();r.run(15000);CHECK(r.live()==nearest8);
        const unsigned ends=r.g.ends;
        r.world=8;r.tick();
        CHECK(r.b.size()==0&&r.g.ends==ends&&r.g.forgets>=1&&r.has("a new world"));
        r.run(charbody::QuietMs+8000);CHECK(r.live()==nearest8);
    }
    // ---- the lab's forced character bypasses the pick, not the budget ----
    {
        Rig r;for(unsigned i=0;i<20;++i){Player p=player(100+i,characters::SamId,10+2.0*i);p.chose.reset();p.forced=Cliff;r.players.push_back(p);}
        r.run(15000);CHECK(r.b.size()==8&&r.live().size()==8&&*r.live().begin()==100);
        r.f.showCharacters=false;r.tick();CHECK(r.b.size()==0);
    }
    characters::clearOfferedOverride();
    return failures?1:0;
}
