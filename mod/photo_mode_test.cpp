// Photo mode with other players (photo_mode.h), game-free.
#include "photo_mode.h"
#include <cstdio>
#include <vector>
using namespace mod::photomode;
using mod::others::Local;using mod::others::Plan;using mod::others::Shown;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"photo_mode oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
Shown visiblePlayer(uint64_t id,double x){
    Shown v;v.id=id;v.connected=v.visible=v.render.visible=true;v.render.state.position={x,0,0};return v;
}
void detection(){
    mod::ui::State s;CHECK(!active(s));
    s.menuKnown=true;s.page=0x5000;s.pageId=mod::ui::PagePhotoMode;s.flagsKnown=true;s.flags=mod::ui::bit(2);   // PauseMenu + PhotoModeMenu
    CHECK(active(s));
    s.flags=mod::ui::bit(28);CHECK(active(s));   // SystemPause + PhotoModeMenu
    s.flags=0;CHECK(active(s));
    // Other pages are not Photo Mode.
    s.pageId=3;CHECK(!active(s));   // InGamePauseMenu
    s.pageId=13;CHECK(!active(s));  // PrivateRoomPhotoMenu
    s.pageId=mod::ui::PagePhotoMode;s.page=0;CHECK(!active(s));
    // Disallowed states (Loading, Cutscene, PrivateRoom) are never Photo Mode.
    s.page=0x5000;
    for(uint64_t bad:{mod::ui::bit(22),mod::ui::bit(6),mod::ui::bit(3)}){s.flags=bad;CHECK(!active(s));}
}
void lifecycle(){
    Guard g;
    // Normal pose remembered.
    Local ok;ok.available=true;ok.gated=false;ok.sampledAt=1000;ok.area=226;ok.state.position={10,2,20};
    auto out=g.filterLocal(ok);CHECK(out.available&&!out.gated&&out.state.position[0]==10);
    // Enter photo mode with bodies 50 and 60 present.
    g.step(true,2000,{50,60});
    CHECK(g.paused()&&!g.inGrace(2000)&&g.frozen()==2&&g.pauses()==1);
    // If PoseReader flickers unavailable while paused, last valid position stays held for the relay.
    Local lost;lost.available=false;lost.gated=true;lost.sampledAt=2500;
    auto held=g.filterLocal(lost);
    CHECK(held.available&&!held.gated&&held.area==226&&held.state.position[0]==10&&held.sampledAt==2500&&!held.jumped);
    // While paused: player 60 leaves shown, player 50 stays; both stay frozen (neither driven nor removed) and gear stays on.
    auto s50=visiblePlayer(50,15);Plan p;
    mod::others::plan({s50},true,true,true,p);
    std::vector<uint64_t> gone{60};g.protectUndress(gone,2500);CHECK(gone.empty());
    g.apply({s50},2500,p);
    CHECK(p.wants.size()==2);
    bool saw50=false,saw60=false;
    for(auto& w:p.wants){if(w.key==50){saw50=true;CHECK(w.freeze);}if(w.key==60){saw60=true;CHECK(w.freeze);}}
    CHECK(saw50&&saw60&&g.keptPause()>=1);
    // Exit photo mode -> ResumeGraceMs grace begins.
    g.step(false,10000,{50,60});
    CHECK(!g.paused()&&g.inGrace(10000)&&g.inGrace(10000+ResumeGraceMs-1));
    // During grace: player 50 is visible -> resumes with grace=true (no freeze); player 60 still absent -> stays frozen!
    mod::others::plan({s50},true,true,true,p);
    std::vector<uint64_t> goneGrace{60};g.protectUndress(goneGrace,11000);CHECK(goneGrace.empty());
    g.apply({s50},11000,p);
    CHECK(p.wants.size()==2);
    for(auto& w:p.wants){if(w.key==50)CHECK(!w.freeze&&w.grace);if(w.key==60)CHECK(w.freeze);}
    CHECK(g.keptGrace()>=1);
    // Player 50 temporarily stale during grace -> frozen instead of hidden!
    Shown s50Stale=s50;s50Stale.visible=false;
    mod::others::plan({s50Stale},true,true,true,p);g.apply({s50Stale},11500,p);
    for(auto& w:p.wants)if(w.key==50)CHECK(w.freeze);
    // After ResumeGraceMs: grace expires, frozen keys clear, absent player 60 is undressed and removed!
    g.step(false,10000+ResumeGraceMs,{50,60});
    CHECK(!g.inGrace(10000+ResumeGraceMs)&&g.frozen()==0);
    std::vector<uint64_t> goneAfter{60};g.protectUndress(goneAfter,10000+ResumeGraceMs);CHECK(goneAfter.size()==1&&goneAfter[0]==60);
    mod::others::plan({s50},true,true,true,p);g.apply({s50},10000+ResumeGraceMs,p);
    CHECK(p.wants.size()==1&&p.wants[0].key==50&&!p.wants[0].freeze&&!p.wants[0].grace);
    // When not paused, unavailable pose is passed through normally.
    auto unheld=g.filterLocal(lost);CHECK(!unheld.available&&unheld.gated);
}
}
int main(){
    detection();lifecycle();
    if(failures){std::fprintf(stderr,"photo_mode: %u checks failed\n",failures);return 1;}
    std::puts("photo_mode: detection, pause freeze, relay position hold, gear protection, resume grace and expiry passed");
    return 0;
}
