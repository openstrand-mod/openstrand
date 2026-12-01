#include "advice.h"
#include "strand.h"

namespace launcher::advice {
const std::vector<StyleText>& styles() {
    static const std::vector<StyleText> v{
        {Style::Story,"Story with friends","Recommended. For 2 to 4 friends at about the same place in the story.",
         {"One set of an order's cases is enough. Each of you still hands in and finishes your own order, so everyone's story moves on.",
          "Finishing an order with cases missing needs a friend to agree (hold F10).",
          "A cutscene is skipped when more than half of you vote for it.",
          "Players near each other meet the same MULEs in the same places."},
         "You may wait for a friend who carries the last case, and for up to about two minutes after they leave."},
        {Style::Together,"Stay together","For a group that always plays at the same time and wants to do everything side by side.",
         {"Missing cases appear once everyone with the order is at the destination.",
          "An order is finished only with every case.",
          "A cutscene is skipped only when everyone votes for it."},
         "One player who is away or idle holds up the others. Choose another style when someone has to leave for a while."},
        {Style::Own,"Own pace","For friends who want company, not shared deliveries.",
         {"You see each other and each other's structures, and deliver alone.",
          "Nobody waits for anybody, and everyone skips cutscenes on their own."},
         "Your stories drift apart quickly, and then you can no longer share orders."},
        {Style::Everything,"Try everything","For testers. Turns on every finished option.",
         {"Story cargo as in Story with friends.",
          "Shared bosses, fights, craters, vehicles, ziplines, map pins, gestures, quick chat and more."},
         "More keys to know and more that can go wrong. Back up your saves first (Saves page), and choose it only when the whole group does."},
    };
    return v;
}
const StyleText& text(Style s) {
    for(auto& t:styles())if(t.style==s)return t;
    return styles().front();
}
namespace {
// The options that show a known fault or a missing part (options_text.cpp "Unfinished") are never turned on by a style.
bool unfinished(const std::string& key){return key=="group_scan"||key=="others_death_pose";}
std::string flag(bool b){return b?"1":"0";}
}
Set apply(Style style,Set s) {
    if(style==Style::Custom)return s;
    const GroupChoices d;
    auto& c=s.choices;
    c.storyCases=d.storyCases;c.storyTake=d.storyTake;c.storyFinish=d.storyFinish;c.storyLast=d.storyLast;c.storyDelivered=d.storyDelivered;c.storyEarly=d.storyEarly;
    c.cutsceneSkip=d.cutsceneSkip;
    c.spectate=c.storyBosses=c.hostFights=c.joinFights=c.enemyPositions=false;
    c.enemyAuthority=d.enemyAuthority;   // on in every style
    for(auto& e:extras())c.*e.field=false;
    s.quickChat=s.newFeatures=false;
    if(style==Style::Own)return s;
    c.storyCases=true;c.storyEarly="ask";c.cutsceneSkip="majority";c.enemyPositions=true;
    if(style==Style::Together){c.storyFinish="together";c.storyEarly="all";c.cutsceneSkip="all";}
    if(style==Style::Everything){
        c.spectate=c.storyBosses=c.hostFights=c.joinFights=true;s.quickChat=s.newFeatures=true;
#ifndef MUTANT_ADVICE_UNFINISHED
        for(auto& e:extras())c.*e.field=!unfinished(e.key);
#else
        for(auto& e:extras())c.*e.field=true;
#endif
    }
    return s;
}
Style styleOf(const Set& s) {
    for(auto& t:styles()){
        auto want=apply(t.style,s);bool same=true;
        for(auto& x:settings())same&=valueOf(s,x.key)==valueOf(want,x.key);
        if(same)return t.style;
    }
    return Style::Custom;
}
const std::vector<Setting>& settings() {
    static const std::vector<Setting> v=[]{
        std::vector<Setting> o{
            {"share_story_cases","Split story cargo","1",{
                {"1","On","One set of cases is enough: a case a friend hands in waits at your destination, and you hand it in yourself. Works with friends who have the same order under way."},
                {"0","Off","Nothing is shared: each of you carries and delivers every case."}}},
            {"story_take_cases","Cases when you take an order","keep",{
                {"keep","Keep all its cases","You start with every case, so nobody is stuck when a friend stops or leaves. Your load is heavier."},
                {"share","Leave out cases a friend already carries","Your load is lighter, but the first to take the order has every case and must put some down for you. If they leave, their cases come back after a few minutes."}}},
            {"story_delivered_cargo","Cases others delivered","remove",{
                {"remove","Take them from my load","Your load gets lighter as friends deliver. The case waits at your destination instead."},
                {"keep","Let me keep them","You carry your copy to the end, although a friend already delivered it."}}},
            {"story_last_case","Last case","delivered",{
                {"delivered","Wait while a friend carries it","Their delivery counts: you finish after they hand it in, or about two minutes after they leave."},
                {"always","Make it at my destination","You never wait, but a friend still on the way carried their case for nothing."}}},
            {"story_finish","Finish story orders","each",{
                {"each","Each player on their own","Nobody waits for the others to finish. Your stories drift apart if someone delivers much later."},
                {"together","Everyone meets at their destinations","Missing cases appear when everyone with the order is within 60 m of their destination. One player who is away holds up the rest."},
                {"host","The host hands in; their save is offered at next start","Only the story host hands in. At their next start the others may take the host's save, which replaces their place in the story; their own save is kept."}}},
            {"story_early_finish","Finishing early","ask",{
                {"allow","As the game allows","Anyone can finish with cases missing and move on alone. The others keep the order."},
                {"ask","Only when everyone with the order agrees","Each friend with the order holds F10 to agree. If someone does not answer, nothing is finished: ask again or bring the rest. Alone, you can always finish."},
                {"all","Only with every case","Nobody leaves a case behind. A long order takes as long as its slowest case."}}},
            {"cutscene_skip","Skipping cutscenes","majority",{
                {"each","Each skips on their own","Skip whenever you like. A friend may still be watching while you are already outside."},
                {"majority","More than half vote to skip","One player cannot skip it for everyone, and one player cannot hold everyone up. Holding F10 for 3 seconds always skips it for you."},
                {"all","Everyone votes to skip","Anyone who wants to watch decides for the group. Holding F10 for 3 seconds still skips it for you."},
                {"host","The host decides","Only the host's vote counts. Holding F10 for 3 seconds still skips it for you."}}},
            {"group_enemy_positions","MULEs in the same place","1",{
                {"1","On","A camp looks the same to players near each other, so you can plan together."},
                {"0","Off","Each of you has your own MULEs: a friend may be chased by someone you cannot see."}}},
            {"group_enemy_authority","MULEs react to every Sam","1",{
                {"1","On","A camp's MULEs and Homo Demens share themselves out over the players near them, and your hits count for everyone."},
                {"0","Off","Each of you fights your own camp: your MULEs never go for a friend."}}},
        };
        struct T {const char* key;const char* label;const char* on;const char* off;};
        static const T toggles[]={
            {"new_group_features","New group-play features","Adds signals, shouts, giving blood, handing over cargo, lost-cargo notices, materials and signs. More keys to know.","You cannot hand cargo to a friend, give blood or signal."},
            {"quick_chat","Quick chat wheel","Hold X for eight ready lines. While it is open, keys 1 to 8 belong to it.","You talk by text chat or voice only."},
            {"spectate","Watch other players' deliveries","You can watch a friend's view. Your own porter stands still meanwhile, so stop somewhere safe.","You see friends when they are near you or on the map."},
            {"group_bosses","Story bosses together","Players near each other fight one boss with one health bar. Those who do not want it should keep away.","Each of you fights your own boss, side by side."},
            {"host_fights","Offer my fights","Friends near you may enter your fight with catchers as visitors.","You fight catchers alone."},
            {"join_fights","Join offered fights","Your game joins a friend's fight when you are near. You can be hurt in it.","You are left out of friends' fights."},
            {"group_pull_free","Help a caught player struggle free","Press N next to a caught friend to help them.","A caught player has to struggle free alone."},
            {"group_carry","Carry a player who is down","Press H next to a friend who is down or caught. H also hands over cargo, when nobody near is down.","A player who is down waits for the game to bring them back."},
            {"group_load","Load cargo onto a friend's vehicle","Your hand-over key puts the cargo you hold onto a friend's vehicle. A case that does not fit is left beside it.","Only the owner loads a vehicle."},
            {"gestures","Gestures","Keys 1 to 5 on the number pad. Friends near you see it.","No gestures."},
            {"group_roster","Player list","Hold O to see who is on the server, how far away and in what state.","You find friends on the map only."},
            {"group_scan","Share Odradek scans","Friends near you are told what your scan found, as a message and marks.","Your scans are yours alone."},
            {"group_markers","Share map pins","Your pins show on your friends' maps with your name, and theirs on yours. The map gets busier.","Your pins are yours alone."},
            {"others_death_pose","Death animation of others","A friend who dies should collapse where they fell.","A friend who dies is shown standing."},
            {"rider_pose","Seated riders","A friend who rides along sits in the seat.","A friend who rides along stands on the vehicle."},
            {"vehicle_push","Solid vehicles","You cannot walk or drive through a friend's vehicle, and it can block your way.","Friends' vehicles do not block you."},
            {"parked_vehicles","Vehicles left for the others","A vehicle you leave for 3 seconds may be taken by a friend, and the first to get in has it.","Nobody else can take your vehicle."},
            {"group_voidouts","Share voidout craters","A friend's voidout leaves its crater in your world too, with what it does to the ground there.","A voidout changes only the world of the player who caused it."},
            {"group_footpaths","Footpaths walked together","Paths your friends walk often appear in your world.","Only your own walking makes paths."},
            {"group_wear","Timefall wear in step","A shared structure wears down the same for everyone, following its builder.","A shared structure may be worn in one game and whole in another."},
            {"group_ziplines","Ziplines across players","You can ride on through friends' ziplines. Missing links are repaired and levels raised in your world.","Friends' ziplines may not connect to yours."},
            {"group_board","Shared delivery board","P, then Next page, lists what the others are delivering and where.","You have to ask what the others are delivering."},
            {"group_replays","Boss Battle replays together","A replay you start also starts for friends in their private rooms who chose this, whatever they are doing there.","Each of you replays alone."},
            {"group_boss_replays","Story boss on demand","Fight a whale or titan replay together without the story save.","Those bosses are met in the story only."},
            {"fight_handoff","Fights carry on when a player leaves","Another player takes the fight over.","The fight ends for everyone when its player leaves."},
        };
        for(auto& t:toggles)o.push_back({t.key,t.label,"",{{"1","On",t.on},{"0","Off",t.off}}});
        return o;
    }();
    return v;
}
const Setting* setting(const std::string& key) {
    for(auto& s:settings())if(s.key==key)return &s;
    return nullptr;
}
std::string valueOf(const Set& s,const std::string& key) {
    if(key=="quick_chat")return flag(s.quickChat);
    if(key=="new_group_features")return flag(s.newFeatures);
    for(auto& kv:groupChoicesPairs(s.choices))if(kv.first==key)return kv.second;
    return {};
}
std::string effect(const Set& s,const std::string& key) {
    auto x=setting(key);if(!x)return {};
    auto now=valueOf(s,key);
    for(auto& v:x->values)if(v.value==now)return v.effect;
    return {};
}
std::string switchEffect(const Set& s,const std::string& key) {
    auto x=setting(key);if(!x)return {};
    auto on=std::string(),off=std::string();
    for(auto& v:x->values)(v.value=="1"?on:off)=v.effect;
    return valueOf(s,key)=="1"?on:"Off: "+off+"\nOn: "+on;
}
std::string listLabel(const Setting& s,const Value& v) {
#ifndef MUTANT_ADVICE_NO_MARK
    return v.label+(v.value==s.recommended?" (recommended)":"");
#else
    return v.label;
#endif
}
std::vector<std::string> differences(const Set& s) {
    std::vector<std::string> out;
    const auto want=apply(Style::Story,s);
    for(auto& x:settings()){
        auto have=valueOf(s,x.key),good=valueOf(want,x.key);
        if(have==good)continue;
        std::string a,b;for(auto& v:x.values){if(v.value==have)a=v.label;if(v.value==good)b=v.label;}
        out.push_back(x.label+": "+a+" (recommended: "+b+")");
    }
    return out;
}
namespace {
const std::pair<const char*,Style> RuleNames[]={{"story",Style::Story},{"together",Style::Together},{"own",Style::Own},{"everything",Style::Everything}};
// `s` with one setting at `value` (one of its values).
Set with(Set s,const std::string& key,const std::string& value) {
    if(key=="quick_chat"){s.quickChat=value=="1";return s;}
    if(key=="new_group_features"){s.newFeatures=value=="1";return s;}
    std::string ini;
    for(auto& kv:groupChoicesPairs(s.choices))ini=strand::iniSet(ini,"launcher",kv.first,kv.first==key?value:kv.second);
    s.choices=groupChoicesFromIni(ini);return s;
}
bool styleNamed(const std::string& name,Style& out) {
    for(auto& n:RuleNames)if(name==n.first){out=n.second;return true;}
    return false;
}
}
bool shared(const std::string& key) {
    for(auto own:{"quick_chat","spectate","gestures","group_roster","others_death_pose","rider_pose","vehicle_push"})if(key==own)return false;
    return setting(key)!=nullptr;
}
std::string rule(const Set& s) {
    std::string best;
    for(auto& n:RuleNames){
        auto base=apply(n.second,s);std::string text=n.first;
        for(auto& x:settings())if(shared(x.key)&&valueOf(s,x.key)!=valueOf(base,x.key))text+="+"+x.key+"="+valueOf(s,x.key);
        if(best.empty()||text.size()<best.size())best=text;
    }
    return best;
}
Set follow(const std::string& text,Set s) {
    auto at=text.find('+');Style style;
    if(!styleNamed(text.substr(0,at),style))return s;
    const auto base=apply(style,s);
#ifndef MUTANT_ADVICE_FOLLOW_ALL
    for(auto& x:settings())if(shared(x.key))s=with(s,x.key,valueOf(base,x.key));
#else
    s=base;
#endif
    while(at!=std::string::npos){
        auto next=text.find('+',at+1);auto part=text.substr(at+1,next==std::string::npos?std::string::npos:next-at-1);
        auto eq=part.find('=');
        if(eq!=std::string::npos){
            auto key=part.substr(0,eq),value=part.substr(eq+1);auto x=setting(key);
#ifndef MUTANT_ADVICE_FOLLOW_OWN
            if(x&&shared(key))
#else
            if(x)
#endif
                for(auto& v:x->values)if(v.value==value)s=with(s,key,value);
        }
        at=next;
    }
    return s;
}
std::string ruleWords(const std::string& text) {
    auto at=text.find('+');Style style;
    if(!styleNamed(text.substr(0,at),style))return {};
    return std::string(advice::text(style).label)+(at==std::string::npos?"":", with the host's own changes");
}
bool fresh(const std::string& ini) {
#ifndef MUTANT_ADVICE_FRESH
    return strand::iniGet(ini,"launcher","player_id").empty()&&strand::iniGet(ini,"launcher","share_story_cases").empty();
#else
    (void)ini;return true;
#endif
}
}
