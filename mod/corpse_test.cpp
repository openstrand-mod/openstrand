#include "xboxpins_test.h"
#include "corpse.h"
#include <cstdio>
#include <set>
#include "../common/test_support.h"
using namespace mod::corpse;
static Look look(uint64_t key,bool dead,bool carried=false,bool realized=true,bool hidden=false,bool removed=false){Look l;l.key=key;l.dead=dead;l.carried=carried;l.realized=realized;l.hidden=hidden;l.removed=removed;return l;}
static bool has(const std::vector<Fate>& v,uint64_t key,uint8_t value){for(auto& f:v)if(f.key==key&&f.value==value)return true;return false;}
int main(){
    REQUIRE(mod::corpse::hidePin().size()==1);REQUIRE(mod::corpse::hidePin()[0].builds.size()==1);REQUIRE(mod::xboxpins::problems(mod::corpse::hidePin()).empty());
    // The wire values: 3 lying, 4 carried, 5 gone; everything else is a live down or unknown.
    CHECK(fromValue(3)==State::Lying&&fromValue(4)==State::Carried&&fromValue(5)==State::Gone);
    CHECK(!fromValue(0)&&!fromValue(1)&&!fromValue(2)&&!fromValue(6)&&!fromValue(255));
    CHECK(toValue(State::Lying)==3&&toValue(State::Carried)==4&&toValue(State::Gone)==5&&!toValue(State::Hidden)&&!toValue(State::Unloaded)&&!toValue(State::None));
    // What a look is: alive none; dead and carried; unrealized is unloaded (never a "gone"); hidden; lying.
    CHECK(stateOf(look(1,false))==State::None&&stateOf(look(1,true,true))==State::Carried);
    CHECK(stateOf(look(1,true,false,false))==State::Unloaded&&stateOf(look(1,true,false,true,true))==State::Hidden&&stateOf(look(1,true))==State::Lying);
    // The sender: the first look only learns; a corpse picked up and put down is said both ways; the first death is the down event's, not ours.
    {   Watch w;CHECK(w.observe({look(1,true)}).empty());
        CHECK(w.observe({look(1,true,true)}).size()==1);                                   // picked up
        CHECK(w.observe({look(1,true,true)}).empty());                                     // still carried: once
        auto d=w.observe({look(1,true)});CHECK(d.size()==1&&has(d,1,ValueLying));          // put down
        CHECK(has(w.observe({look(1,true,true)}),1,ValueCarried)); }
    {   Watch w;w.observe({look(1,false)});
        CHECK(w.observe({look(1,true)}).empty());                                          // died: Sync's down event says it
        CHECK(w.observe({look(2,false),look(1,true)}).empty()); }
    {   Watch w;w.observe({look(1,false)});CHECK(w.observe({look(1,true,true)}).empty()); }   // died carried between looks: no edge from alive
    // Gone: only after GoneLooks looks missing, and once. A removed corpse counts as missing. An unloaded one is not missing.
    {   Watch w;w.observe({look(1,true)});
        CHECK(w.observe({}).empty());CHECK(w.observe({}).empty());
        auto g=w.observe({});CHECK(g.size()==1&&has(g,1,ValueGone));
        CHECK(w.observe({}).empty()&&w.tracked()==0); }
    {   Watch w;w.observe({look(1,true)});w.observe({});w.observe({look(1,true)});            // back: the count starts again
        CHECK(w.observe({}).empty()&&w.observe({}).empty()&&w.observe({look(1,true)}).empty()); }
    {   Watch w;w.observe({look(1,true)});
        w.observe({look(1,true,false,true,false,true)});w.observe({look(1,true,false,true,false,true)});
        CHECK(has(w.observe({look(1,true,false,true,false,true)}),1,ValueGone)); }
    {   Watch w;w.observe({look(1,true)});for(int i=0;i<6;++i)CHECK(w.observe({look(1,true,false,false)}).empty()); }   // unrealized: unloaded, not gone
    {   Watch w;w.observe({look(1,true)});w.reset();for(int i=0;i<5;++i)CHECK(w.observe({}).empty()); }       // a world change forgets
    // A key another game holds (carried or gone there) is not said again from here, except a corpse this porter picks up.
    {   std::set<uint64_t> held{1};auto h=[&](uint64_t k){return held.count(k)>0;};
        Watch w;w.observe({look(1,true),look(2,true)},h);
        CHECK(w.observe({look(1,true,false,true,true),look(2,true)},h).empty());          // hid it for the other's news
        CHECK(w.observe({look(1,true),look(2,true)},h).empty());                           // shown again: not an edge to say
        Watch v;v.observe({look(1,true)},h);v.observe({},h);v.observe({},h);CHECK(v.observe({},h).empty());   // vanishes on unload: not our news
        Watch p;p.observe({look(1,true)},h);CHECK(has(p.observe({look(1,true,true)},h),1,ValueCarried)); }
    // The table: the newest revision wins, an older one never does, gone is final.
    {   Table t;CHECK(t.merge(7,State::Lying,10)&&t.get(7)==State::Lying&&!t.held(7));
        CHECK(t.merge(7,State::Carried,11)&&t.get(7)==State::Carried&&t.held(7));
        CHECK(!t.merge(7,State::Lying,9)&&t.get(7)==State::Carried);                      // older
        CHECK(t.merge(7,State::Lying,12)&&t.get(7)==State::Lying&&!t.held(7));            // put down
        CHECK(t.merge(7,State::Gone,13)&&t.held(7));
        CHECK(!t.merge(7,State::Lying,99)&&!t.merge(7,State::Carried,100)&&t.get(7)==State::Gone);   // gone is final
        CHECK(t.get(8)==State::None&&!t.held(8));t.clear();CHECK(t.size()==0&&t.get(7)==State::None); }
    // What this game does to its copy.
    {   Local up;up.present=true;                                                            // a copy still standing
        CHECK(act(State::Lying,up)==Act::None&&act(State::Carried,up)==Act::PutDown&&act(State::Gone,up)==Act::PutDown);   // lying is the down event's
        Local dead;dead.present=true;dead.dead=true;
        CHECK(act(State::Lying,dead)==Act::None);                                           // lies here too: nothing
        CHECK(act(State::Carried,dead)==Act::Hide&&act(State::Gone,dead)==Act::Hide);
        Local mine=dead;mine.carriedHere=true;
        CHECK(act(State::Carried,mine)==Act::None&&act(State::Gone,mine)==Act::None);      // never taken from his hands
        Local hidden=dead;hidden.hidden=true;
        CHECK(act(State::Carried,hidden)==Act::None&&act(State::Lying,hidden)==Act::None);   // hidden by the game: left alone
        hidden.hiddenByUs=true;CHECK(act(State::Lying,hidden)==Act::Show);                   // put down again, and we hid it: shown
        Local away;away.dead=true;CHECK(act(State::Gone,away)==Act::None);                   // no body here: nothing to act on (the record stays for later)
        CHECK(act(State::None,dead)==Act::None&&act(State::Hidden,dead)==Act::None&&act(State::Unloaded,up)==Act::None); }
    CHECK(contested(State::Carried,true)&&!contested(State::Carried,false)&&!contested(State::Lying,true)&&!contested(State::Gone,true));
    if(!failures)std::puts("corpse checks passed");
    return failures?1:0;
}
