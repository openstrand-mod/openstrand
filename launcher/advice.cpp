#include "advice.h"
#include "strand.h"

namespace launcher::advice {
const std::vector<StyleText>& styles() {
    static const std::vector<StyleText> v{
        {Style::Story,"Story with friends","Recommended. For 2 to 4 friends at about the same place in the story, with every new co-op feature on.",
         {"Friends with the same story order share its cases through the server: each case is in one porter's hands at a time. Whoever takes it has it, and the others' copies go. Each of you still hands in and finishes your own order, so everyone's story moves on.",
          "You can hand cargo to a friend next to you (H) and load it onto their vehicle.",
          "Finishing an order with cases missing needs a friend to agree (hold F10).",
          "A cutscene is skipped when more than half of you vote for it.",
          "Players near each other meet the same MULEs in the same places and fight story bosses and catchers together.",
          "Signals, shouts, blood and rescue, lost-cargo notices, craters, vehicles, ziplines, map pins, gestures, quick chat and the player list are on. Options that are in development or unfinished stay off."},
         "More keys to know. A case a friend carries stays theirs: finish early only with their agreement, or wait. If they leave, their cases go back to the ground where they were after about ten minutes (the server owner can change this).",
         "Share orders, cargo, fights and vehicles. Best for 2 to 4 friends."},
        {Style::Together,"Stay together","For a group that always plays at the same time and wants to do everything side by side.",
         {"Missing cases appear once everyone with the order is at the destination.",
          "Everything else is on as in Story with friends.",
          "An order is finished only with every case.",
          "A cutscene is skipped only when everyone votes for it."},
         "One player who is away or idle holds up the others. Choose another style when someone has to leave for a while.",
         "The same, but always all at once: nobody goes ahead alone."},
        {Style::Own,"Own pace","For friends who each play their own story side by side and want company, without the newer co-op features.",
         {"You see each other and each other's structures, and deliver alone.",
          "The new features (signals, rescue, story bosses, catcher fights, vehicles and the rest) are off; you can switch any of them on.",
          "Nobody waits for anybody, and everyone skips cutscenes on their own."},
         "Your stories drift apart quickly, and then you no longer have the same orders. A shared order still shares its cases.",
         "See each other and share the world. Everyone does their own thing."},
    };
    return v;
}
const StyleText& text(Style s) {
    for(auto& t:styles())if(t.style==s)return t;
    return styles().front();
}
namespace {
// The options that show a known fault or a missing part (options_text.cpp "Unfinished") are never turned on by a style.
bool unfinished(const std::string& key){return key=="group_scan";}
std::string flag(bool b){return b?"1":"0";}
}
Set apply(Style style,Set s) {
    if(style==Style::Custom)return s;
    const GroupChoices d;
    auto& c=s.choices;
    c.storyFinish=d.storyFinish;c.storyEarly=d.storyEarly;c.cutsceneSkip=d.cutsceneSkip;c.cutsceneWatch=d.cutsceneWatch;
#ifndef MUTANT_ADVICE_LEAD
    c.storyLead=d.storyLead;   // nobody is refused in any style (owner, 2026-12-13)
#endif
    c.fights=style!=Style::Own;   // catcher fights together are in Story and Together, not in Own pace
    c.enemyAuthority=d.enemyAuthority;   // on in every style
    if(style==Style::Own){
        c.cutsceneWatch="off";   // each at their own pace: a friend's cutscene moves nobody
        // company only: the features that were not on before the new ones stay off, loading too
        c.spectate=c.storyBosses=false;s.quickChat=false;
        for(auto& e:extras()){const std::string k=e.key;if(veteran(k)||launcherOnly(k))continue;c.*e.field=k=="group_materials"||k=="group_signs"||k=="story_panel"||onUnlessOff(k);}
        return s;
    }
    // every new feature on, the shared catcher fights too; the in-development modes and the unfinished stay off (extras() has them off)
    c.storyEarly="ask";c.cutsceneSkip="majority";
    c.spectate=c.storyBosses=true;s.quickChat=true;
    for(auto& e:extras()){
        if(veteran(e.key)||launcherOnly(e.key))continue;   // his own, whatever the style
#ifndef MUTANT_ADVICE_UNFINISHED
        c.*e.field=e.on&&!unfinished(e.key);
#else
        c.*e.field=e.on||unfinished(e.key);
#endif
    }
    if(style==Style::Together){c.storyFinish="together";c.storyEarly="all";c.cutsceneSkip="all";c.cutsceneWatch="anywhere";}
    return s;
}
Style styleOf(const Set& s) {
    for(auto& t:styles()){
        auto want=apply(t.style,s);bool same=true;
        for(auto& x:settings()){
            // A file from before cutscene_watch has "auto": for Own pace that is the same as its off (it is a way to play, not a leftover; upgradeDefaults)
            if(x.key=="cutscene_watch"&&t.style==Style::Own&&valueOf(s,x.key)=="auto")continue;
            same&=valueOf(s,x.key)==valueOf(want,x.key);}
        if(same)return t.style;
    }
    return Style::Custom;
}
// The names are the game's own, in the order of its colour list (DSUIUniformCustomizeColorListResource SuitsColorList, live 2026-12-28).
constexpr const char* SuitWorn="Sam wears this colour, for you and for your friends, also when you have not earned it yet.";
const std::vector<Setting>& settings() {
    static const std::vector<Setting> v=[]{
        std::vector<Setting> o{
            {"story_finish","Finish story orders","each",{
                {"each","Each player on their own","Nobody waits for the others to finish. Your stories drift apart if someone delivers much later."},
                {"together","Everyone meets at their destinations","Missing cases appear when everyone with the order is within 60 m of their destination. One player who is away holds up the rest."},
                {"one","One hand-in for everyone","When one of you hands in a story order, it is finished for everyone who has it, wherever they are. Orders with scenes of their own still wait for you at the terminal."}}},
            {"joiner_cargo","Host's cargo in my game","ask",{
                {"ask","Ask me in the game","On your first join of a shared story, a question in the game asks what to do with your copy of the host's loose cargo."},
                {"host","Keep the host's cargo","Your game keeps its copy of the host's loose cargo."},
                {"order","Keep story cargo and gear","Story cargo and gear stay. The rest of the host's loose cargo is put aside, kept safe on the server, and F9 gives it back."},
                {"merge","Put aside what the host carries","What the host already carries is put aside, kept safe on the server, and F9 gives it back. The rest stays in your game."}}},
            {"story_take_gear","My gear when I go on from another save","own",{
                {"own","Keep my own","Your gear and your lockers stay yours when you go on from another player's save. What that save has instead is put aside, and F9 in the game gives it to you."},
                {"both","Both","You get the gear of that save and your own besides."},
                {"save","Use the gear of that save","You play with what that save has. Your own is kept for you, and F9 in the game gives it to you."}}},
            {"suit_color","Colour of Sam's suit","game",{
                {"game","As chosen in the private room","The colour your save has. Choose it in the private room as usual."},
                {"0","SDT Blue",SuitWorn},
                {"1","CDT Orange",SuitWorn},
                {"2","Medic Red",SuitWorn},
                {"3","Security Black",SuitWorn},
                {"4","Engineer Ivory",SuitWorn},
                {"5","Porter White",SuitWorn},
                {"6","MULE Brown",SuitWorn},
                {"7","MULE Purple",SuitWorn},
                {"8","MULE Violet",SuitWorn},
                {"9","MULE Yellow",SuitWorn},
                {"10","MULE Red",SuitWorn},
                {"11","MULE Gray",SuitWorn},
                {"12","Terrorist Green",SuitWorn},
                {"13","Fragile Blue",SuitWorn},
                {"14","BB Pink",SuitWorn},
                {"15","Silver",SuitWorn},
                {"16","Gold",SuitWorn}}},
            {"story_lead","Leading story orders","each",{
                {"each","Each player on their own","Nobody is refused: you start and finish your own orders, whoever else has them. The group is still told who is on which."},
                {"one","One player leads each order","The first player on a main or sub order leads it. The others' games leave its start and finish to that player and take the outcome from the group; if that player leaves, their finish is repeated."}}},
            {"story_early_finish","Finishing early","ask",{
                {"allow","As the game allows","Anyone can finish with cases missing and move on alone. The others keep the order."},
                {"ask","Only when everyone with the order agrees","Each friend with the order holds F10 to agree. If someone does not answer, nothing is finished: ask again or bring the rest. Alone, you can always finish."},
                {"all","Only with every case","Nobody leaves a case behind. A long order takes as long as its slowest case."}}},
            {"cutscene_skip","Skipping cutscenes","majority",{
                {"each","Each skips on their own","Skip whenever you like. A friend may still be watching while you are already outside."},
                {"majority","More than half vote to skip","One player cannot skip it for everyone, and one player cannot hold everyone up. Holding F10 for 3 seconds always skips it for you."},
                {"all","Everyone votes to skip","Anyone who wants to watch decides for the group. Holding F10 for 3 seconds still skips it for you."},
                {"host","The host decides","Only the host's vote counts. Holding F10 for 3 seconds still skips it for you."}}},
            {"cutscene_watch","Watching a friend's cutscene","auto",{
                {"auto","Near friends, and only in a shared story","A friend's cutscene starts for you when you are within a distance of it (120 m), and you are moved there. In a story of your own, nothing starts and nobody moves you."},
                {"off","Never","A friend's cutscene never starts in your game and never moves you. You are told in one line that a friend started one."},
                {"near","Near friends","A friend's cutscene starts for you when you are within a distance of it, and you are moved there. Others keep playing and are told where it is."},
                {"anywhere","Always","Every friend's cutscene starts for you and moves you to it from any distance in the same area. Short ones and private rooms are still skipped."}}},
            {"group_enemy_authority","MULEs and BTs react to every Sam","1",{
                {"1","On","A camp's MULEs and Homo Demens share themselves out over the players near them, and your hits count for everyone. BTs go for whoever they hear, and you see it."},
                {"0","Off","Each of you fights your own camp: your MULEs never go for a friend."}}},
        };
        struct T {const char* key;const char* label;const char* on;const char* off;};
        static const T toggles[]={
            {"quick_chat","Quick chat wheel","Hold X for eight ready lines. While it is open, keys 1 to 8 belong to it.","You talk by text chat or voice only."},
            {"spectate","Watch other players' deliveries","You can watch a friend's view. Your own porter stands still meanwhile, so stop somewhere safe.","You see friends when they are near you or on the map."},
            {"group_bosses","Story bosses together","Players near each other fight one boss with one health bar. Those who do not want it should keep away.","Each of you fights your own boss, side by side."},
            {"group_fights","Fights together","Friends near you may enter your fight with catchers as visitors, and your game joins a friend's fight when you are near. You can be hurt in it.","You fight catchers alone and are left out of friends' fights."},
            {"group_signals","Signals of players near","Friends near you who are down, caught or calling are told to you by name.","You are not told when a friend near you is down or caught."},
            {"group_shout","Shouts","A friend's call within 80 m is voiced on their body. Needs signals.","Calls are silent."},
            {"group_rescue","Blood for a player who is down","Press N next to a friend who is down or caught to give them blood.","You cannot give a friend blood."},
            {"lost_cargo_notices","Lost cargo notices","You are told when a friend delivers cargo you lost.","You are not told."},
            {"group_materials","Materials and repairs together","Materials and repairs of a structure follow the structure, whoever pays.","Materials and repairs stay in each game."},
            {"group_signs","Signs at once","Signs your friends put up stand in your world within seconds.","Signs reach you only the slow way."},
            {"story_panel","Story orders on screen","A short strip under the order tracker says what a shared story order waits for, and holding F4 shows the whole group panel with the game's own text.","You see story orders only in the game's own tracker and in short messages."},
            {"status_screen","Mod status screen","F5 shows what OpenStrand is doing in this game: the server, which features run and which do not work and why. A short message also says when a feature stops working.","You see nothing of this in the game; the log still has it."},
            {"overlay","Drawing over the game","The title screen says what to do, matches have a scoreboard, and the Strandbox builds from the air. Turn it off if the picture flickers or the game stops at the start.","None of these are drawn; the game's own captions say the rest."},
            {"group_menu","Group menu","One menu in the game for what the group shares: what waits for you, what you have and who has your things, what happened, and what can be taken back. Tap the key of the group panel (F4); held, it shows the panel.","There is no menu: F4 only shows the group panel, and F9 fetches everything that waits for you at once."},
            {"group_menu_news","What happened while I was away","When you come back, a card says once what your friends did with your cargo and how far the story got.","No card comes up. The menu still has the list."},
            {"story_finish_myself","Hand in story orders myself","With one hand-in for everyone, your story orders wait for you all the same: you bring your cargo to the terminal and see every scene.","What a friend hands in is finished for you too, if the group plays that way."},
            {"replace_ruined_cargo","Ruined story packages can be replaced","When a package of a main order is ruined, the order goes on. Open any terminal and you get a new one, also for one you left behind. Bombs, people you carry and voidouts still end the order.","A ruined package of a main order is Game Over, and you load your last save, as in the game without the mod."},
            {"people_on_way","People on the way","On a server with people on its roads you meet porters and preppers, on paths that players walked. The way you go on foot becomes one too: its points are sent, without your name.","You meet none of them, and nothing of where you walk is sent."},
            {"keep_own_look","Keep my own look in the host's save","Your own glasses, cap, suit colour and worn hats are put back once the host's save has loaded, and a change at a locker is remembered.","The host's save brings the host's look."},
            {"story_catch_up","Tell me when the group is further on","When others finished orders while you were away, the launcher asks at the start whether you go on from there. Your own save is kept and can be put back.","You are never asked. You go on from your own save."},
            {"story_offer","Offer my story to the group","After an order you finished, your save goes to the group's server, so whoever was away can go on from it. It holds your account number.","Your saves stay on this PC. The others cannot catch up with what you finished alone."},
            {"skip_bt_camera","No camera swing at BTs","When BTs are near, the picture stays where you look. The scanner still points at them.","When BTs come near, the camera swings round to the scanner on your shoulder."},
            {"hide_tips","No tip cards","The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links.","Cards with tips come up on the right of the picture."},
            {"skip_results","Pages after a delivery go by themselves","The score, the likes and the grade run through without a key. You still get all of it.","You confirm the pages after each delivery."},
            {"skip_loading_wait","Loading screens close by themselves","A loading screen that is done goes away without a key.","A loading screen that is done waits until you press Resume Game."},
            {"skip_known_scenes","Skip scenes the game repeats","Scenes the game shows again and again (handing in an order, the private room, the lift) are skipped by themselves. New ones play.","You skip the scenes you know yourself."},
            {"skip_all_scenes","Skip every cutscene","Every cutscene that can be skipped is skipped by itself, the story too. In a group with a vote, it votes for you.","Cutscenes play."},
            {"few_cargo_labels","Fewer labels on loaded cargo","On your vehicles and carriers one package of each kind keeps its name and light, the rest have none. Cargo on the ground is marked as before.","Every package on a vehicle has its name and a strand of light."},
            {"no_cargo_labels","No labels on loaded cargo","Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before, and so is the vehicle.","Every package on a vehicle has its name and a strand of light."},
            {"story_dialogs","Questions as dialogs","A friend's question to finish a story order early opens as a dialog of the game's own, where you agree or decline.","Questions to finish early come as short messages; you answer with the group panel's keys."},
            {"case_markers","Story cases on the map","Cases of a shared story order show where they lie on the ground, and the map marks each one. A friend carrying one is marked on their own marker.","You see shared story cases only in the game's own view and the story panel."},
            {"group_pull_free","Help a caught player struggle free","Press N next to a caught friend to help them.","A caught player has to struggle free alone."},
            {"group_carry","Carry a player who is down","Press H next to a friend who is down or caught. H also hands over cargo: while a friend near you is down or caught, or you carry one, H carries; otherwise it hands over.","A player who is down waits for the game to bring them back."},
            {"group_load","Load cargo onto a friend's vehicle","Your hand-over key puts the cargo you hold onto a friend's vehicle. A case that does not fit is left beside it.","Only the owner loads a vehicle."},
            {"gestures","Gestures","Keys 1 to 5 on the number pad. Friends near you see it.","No gestures."},
            {"group_roster","Player list","Hold O to see who is on the server, how far away and in what state.","You find friends on the map only."},
            {"group_scan","Share Odradek scans","Friends near you are told what your scan found, as a message and marks.","Your scans are yours alone."},
            {"group_markers","Share map pins","Your pins show on your friends' maps with your name, and theirs on yours. The map gets busier.","Your pins are yours alone."},
            {"rider_pose","Seated riders","A friend who rides along sits in the seat.","A friend who rides along stands on the vehicle."},
            {"vehicle_push","Solid vehicles","You cannot walk or drive through a friend's vehicle, and it can block your way.","Friends' vehicles do not block you."},
            {"parked_vehicles","Vehicles left for the others","A vehicle you leave for 3 seconds may be taken by a friend, and the first to get in has it.","Nobody else can take your vehicle."},
            {"group_voidouts","Share voidout craters","A friend's voidout leaves its crater in your world too, with what it does to the ground there.","A voidout changes only the world of the player who caused it."},
            {"group_footpaths","Footpaths walked together","Paths your friends walk often appear in your world.","Only your own walking makes paths."},
            {"group_wear","Timefall wear in step","A shared structure wears down the same for everyone, following its builder.","A shared structure may be worn in one game and whole in another."},
            {"group_ziplines","Ziplines across players","You can ride on through friends' ziplines. Missing links are repaired and levels raised in your world.","Friends' ziplines may not connect to yours."},
            {"group_board","Shared delivery board","P, then Next page, lists what the others are delivering and where.","You have to ask what the others are delivering."},
            {"group_replays","Boss Battle replays together","A replay you start also starts for friends in their private rooms who chose this, whatever they are doing there, and you fight one boss together; with story bosses together on, a whale or titan replay is that one shared boss.","Each of you replays alone."},
        };
        // what the recommended style turns on is recommended ("1"); the modes in development and the unfinished are the player's taste
        const Set story=apply(Style::Story,Set{});
        for(auto& t:toggles){const bool on=valueOf(story,t.key)=="1";
            o.push_back({t.key,t.label,on?"1":"",{{"1","On",t.on},{"0","Off",t.off}}});}
#ifdef MUTANT_ADVICE_FINISH_HOST
        for(auto& x:o)if(x.key=="story_finish")x.values.push_back({"host","The host hands in","Only the story host hands in."});
#endif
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
const std::pair<const char*,Style> RuleNames[]={{"story",Style::Story},{"together",Style::Together},{"own",Style::Own},{"everything",Style::Story}};
// `s` with one setting at `value` (one of its values).
Set with(Set s,const std::string& key,const std::string& value) {
    if(key=="quick_chat"){s.quickChat=value=="1";return s;}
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
    for(auto own:{"quick_chat","spectate","gestures","group_roster","rider_pose","vehicle_push","story_dialogs","status_screen","overlay","group_menu","group_menu_news","replace_ruined_cargo","story_finish_myself","people_on_way","keep_own_look","story_catch_up","story_offer","skip_bt_camera","hide_tips","skip_results","skip_loading_wait","skip_known_scenes","skip_all_scenes","few_cargo_labels","no_cargo_labels","suit_color","my_character","show_characters","self_character","joiner_cargo","story_take_gear"})if(key==own)return false;   // personal: never the host's style
    return setting(key)!=nullptr;
}
std::string rule(const Set& s) {
    std::string best;
    for(auto& n:RuleNames){
        if(std::string(n.first)=="everything")continue;   // a server's older name for the recommended style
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
namespace {
// Without these there is no menu to turn them on again in.
bool holdsTheMenu(const std::string& key){return key=="group_menu"||key=="overlay";}
}
std::vector<world::menusettings::Choice> forMenu(const Set& mine,const Set* hosts) {
    std::vector<world::menusettings::Choice> out;
    for(const char* part:{"Comfort","Only for you","For the whole group"})for(auto& x:settings()){
        const bool whole=shared(x.key);
        if(holdsTheMenu(x.key)||part!=std::string(veteran(x.key)?"Comfort":whole?"For the whole group":"Only for you"))continue;
        world::menusettings::Choice c;c.key=x.key;c.name=x.label;c.part=part;c.host=whole&&hosts;c.value=valueOf(c.host?*hosts:mine,x.key);
        for(auto& v:x.values)c.options.push_back({v.value,v.label,v.effect});
        if(world::menusettings::option(c,c.value))out.push_back(std::move(c));}   // (a value of an older file that is not offered any more)
    return out;
}
Set wished(Set s,const world::menusettings::Wishes& w,bool hosted) {
    for(auto& [key,value]:w){
        const auto x=setting(key);
#ifndef MUTANT_ADVICE_WISH_HOSTS
        if(hosted&&shared(key))continue;
#endif
        if(!x||holdsTheMenu(key))continue;
        for(auto& v:x->values)if(v.value==value)s=with(s,key,value);}
    return s;
}
std::string ruleWords(const std::string& text) {
    auto at=text.find('+');Style style;
    if(!styleNamed(text.substr(0,at),style))return {};
    return std::string(advice::text(style).label)+(at==std::string::npos?"":", with the host's own changes");
}
namespace {
// Settings the one-time upgrade leaves as the player has them: none by themselves. A player whose chosen style is Own pace is
// skipped as a whole (their features follow the style).
[[maybe_unused]] bool exemptFromUpgrade(const std::string& key){(void)key;return false;}
}
Upgrade upgradeDefaults(const std::string& ini) {
    Upgrade u;u.ini=ini;
#ifndef MUTANT_UPGRADE_NEVER
    const std::string recorded=strand::iniGet(ini,"launcher",DefaultsKey);
    if(recorded==DefaultsVersion)return u;
    u.ini=strand::iniSet(u.ini,"launcher",DefaultsKey,DefaultsVersion);
#ifndef MUTANT_UPGRADE_FRESH_LISTS
    if(fresh(ini))return u;   // nothing was ever saved: the defaults apply, there is nothing to change or tell
#endif
#ifndef MUTANT_UPGRADE_OWN
    if(styleOf(Set{groupChoicesFromIni(ini),strand::iniGet(ini,"launcher","quick_chat")!="0"})==Style::Own)return u;   // Own pace is a way to play, not a leftover
#endif
    // Version 1 turned on the whole list; version 2 added the shared catcher fights. A file recorded at 1 gets only what version 2 added.
    std::vector<std::string> keys;
#ifndef MUTANT_UPGRADE_V2_ALL
    if(recorded!="1")
#endif
    {
        keys={"spectate","group_bosses","quick_chat","group_enemy_authority"};
        for(auto& e:extras())if(e.on)keys.push_back(e.key);
    }
    for(auto& k:keys){
        if(exemptFromUpgrade(k)||strand::iniGet(ini,"launcher",k)!="0")continue;
#ifndef MUTANT_UPGRADE_NO_WRITE
        u.ini=strand::iniSet(u.ini,"launcher",k,"1");
#endif
        u.turnedOn.push_back(k);
    }
#else
    (void)ini;
#endif
    return u;
}
std::string upgradeNotice(const std::vector<std::string>& keys) {
    if(keys.empty())return {};
    std::string names;
    for(auto& k:keys){auto x=setting(k);names+=(names.empty()?"":", ")+(x?x->label:k);}
    return "This version turned on: "+names+".\n\nThe new co-op features are on by default now. You can switch any of them off again on the Group settings page; it will stay as you set it.";
}
bool fresh(const std::string& ini) {
#ifndef MUTANT_ADVICE_FRESH
    return strand::iniGet(ini,"launcher","player_id").empty()&&strand::iniGet(ini,"launcher","story_finish").empty();
#else
    (void)ini;return true;
#endif
}
}
