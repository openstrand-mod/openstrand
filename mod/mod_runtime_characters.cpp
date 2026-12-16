// Other players drawn as the characters they chose (docs/design/character-choice.md stage 3: spawn, validate, remove, place).
// Driven from the presence tick (tickOthers), before the bodies are driven: for every shown player the wanted character is
// decided (character_rules.h: the player's pick, the debounce, the budget), charbody.h makes and places the bodies, and a
// player whose character body is shown has their Sam body hidden (their Want's goal cleared). The body is posed by tickCharacterPoses (charpose.h).
// Nothing happens unless a player is wanted as a character other than Sam, which with the default settings nobody is.
#include "runtime_characters.h"
#include "runtime_others.h"
#include "commands.h"
#include <cmath>
namespace mod_runtime {
namespace {
// ---- What a player chose and what this game allows ----
// The character a player chose: the id of their character event (charwire.h), when one arrived.
std::optional<uint8_t> characterEvent(const mod::others::Shown& s){return s.character;}
// The server rule `characters` as the launcher wrote it: one that does not parse allows only Sam (the safe reading).
characters::Rule serverRule(const std::string& text){characters::Rule r;std::string why;if(!characters::parseRule(text,r,why))r.kind=characters::Rule::Kind::SamOnly;return r;}
// ---------------------------------------------------------------------------------------------------------------------
double dist(const std::array<double,3>& a,const std::array<double,3>& b){
    return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
// `character <player id | all> <key> <stamp>`: the lab forces that character for that player (every shown player with all).
// `sam` or `off` as the key clears it. A key that is not in the table is refused. The body must still load and validate.
void Runtime::takeCharacterCommand(){
    auto& st=*charState;
    if(!commandWaiting(characterCommand))return;
    const auto text=takeCommand(characterCommand);
    const auto args=mod::commands::arguments(text,"character",mod::runStamp());
    std::string who,key;
    if(args){const size_t sp=args->find(' ');if(sp!=std::string::npos&&args->find(' ',sp+1)==std::string::npos){who=args->substr(0,sp);key=args->substr(sp+1);}}
    if(who.empty()||key.empty()){note("CHARACTER ignored malformed or foreign command (character <player id|all> <key> <stamp>)\n");return;}
    uint8_t id=0;
    if(key=="off"||key=="sam")id=0;
    else if(const characters::Body* b=characters::findByKey(key.c_str()))id=b->id;
    else{note(("CHARACTER refused the command: no character '"+key+"' in the table\n").c_str());return;}
    if(who=="all"){st.forcedAll=id;if(!id)st.forced.clear();}
    else{
        char* end=nullptr;const unsigned long long player=std::strtoull(who.c_str(),&end,10);
        if(who.empty()||*end||!player){note(("CHARACTER refused the command: '"+who+"' is not a player id or all\n").c_str());return;}
        if(id)st.forced[player]=id;else st.forced.erase(player);}
    note(("CHARACTER lab: "+who+" is drawn as "+(id?key:std::string("what they chose"))+"\n").c_str());
}
uint64_t Runtime::charBodyOf(uint64_t player){
    auto& st=*charState;
    return st.bodies&&st.bodies->samHidden(player)?st.bodies->entity(player):0;
}
void Runtime::tickCharacters(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
    auto& st=*charState;
    takeCharacterCommand();
    auto& wants=othersState->othersPlan.wants;
    std::map<uint64_t,const mod::others::Shown*> byId;
    for(const auto& s:othersShown)byId[s.id]=&s;
    // The numbers of config.json (section 3.9), as the budget, the debounce and the bodies read them.
    {mod::characterrules::Settings s;
     s.showCharacters=config.showCharacters;s.bodies=config.characterBodies;s.kinds=config.characterKinds;s.metres=config.characterMetres;
     s.holdS=config.characterHoldS;s.stableMs=config.characterStableMs;s.retries=config.characterRetries;s.retryS=config.characterRetryS;
     s.loadMs=config.characterLoadMs;s.hideS=config.characterHideS;
     st.planner.settings(s);}
    // A cutscene or other event (not Photo Mode, which keeps the bodies frozen) takes every body away; a pick, a hold or a
    // retry does not outlive it, and the remake waits for the quiet time (charbody.h).
    const bool away=event&&!photoGuard.paused();
    mod::charplan::Frame frame;frame.now=now;frame.world=anchor.entity;frame.event=away;
    frame.showCharacters=config.showCharacters;frame.rule=serverRule(config.characters);
    if(anchor.pose.available)frame.here=mod::puppet::transform(anchor.pose).position;
    std::vector<mod::charplan::Player> players;players.reserve(wants.size());
    for(const auto& w:wants){
        mod::charplan::Player p;p.id=w.key;
        auto s=byId.find(w.key);
        if(s!=byId.end())p.chose=characterEvent(*s->second);
        if(w.goal)p.goal=*w.goal;
        auto f=st.forced.find(w.key);
        p.forced=f!=st.forced.end()?f->second:st.forcedAll;
        players.push_back(p);
    }
    const std::vector<mod::charbody::Want> asked=st.planner.plan(frame,players);
    bool any=false;for(const auto& a:asked)if(a.id!=characters::SamId)any=true;
    // Nothing is wanted as a character and nothing is made: nothing happens at all.
    if(!any&&(!st.bodies||st.bodies->size()==0))return;
    if(!st.bodies&&!st.tried){
        st.tried=true;
        try{
            auto api=mod::charbody::nativeApi(*sampler,[this]{return charState->porter;},[this](const std::string& r){note(r.c_str());},[this]{return processMb();});
            // The pose registration of a body goes first (before its entity is freed), and a new world forgets them too.
            api.detach=[this](uint64_t entity){charGearDetach(*this,entity);if(charState->poser)charState->poser->detach(entity);};   // its gear copies come off first (stage 7)
            auto forget=api.forgetWorld;
            api.forgetWorld=[this,forget]{if(charState->poser)charState->poser->forget();if(forget)forget();};
            st.bodies=std::make_unique<mod::charbody::Bodies>(std::move(api),st.planner.settings(),[this](const std::string& r){note(r.c_str());});
            note("CHARACTER bodies ready: other players can be drawn as the characters they chose (unposed)\n");
        }catch(const std::exception& e){note((std::string("CHARACTER unavailable: ")+e.what()+" (every player stays Sam)\n").c_str());}
    }
    if(!st.bodies)return;
    st.porter=anchor.entity;
    mod::charbody::Context ctx;ctx.now=now;ctx.world=anchor.entity;
    ctx.stopped=(event||cache.gated)||!anchor.entity;
    ctx.event=away;
    st.bodies->tick(ctx,asked);
    // A shown character body: the Sam body of that player is hidden (their goal cleared), and comes back the tick it goes.
    for(auto& w:wants)if(st.bodies->samHidden(w.key)){w.goal=nullptr;w.sample=nullptr;}
    const std::array<size_t,4> state{{st.planner.wanted(),st.planner.chosen(),st.bodies->size(),st.bodies->live()}};
    if(state!=st.noted&&now-st.notedAt>=2000){st.noted=state;st.notedAt=now;
        note(("CHARACTER wanted "+std::to_string(state[0])+" budget "+std::to_string(state[1])+" bodies "+std::to_string(state[2])+" shown "+std::to_string(state[3])+(away?" (an event is on)":"")+"\n").c_str());}
}
}  // namespace mod_runtime
