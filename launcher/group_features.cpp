#include "group_features.h"
#include "core.h"
#include "strand.h"
#include "../common/characters.h"
#include "../mod/suitcolor.h"
#include <algorithm>
#include <cctype>

namespace launcher {
std::string groupFeaturesConfig(const Session& s) {
    if(s.group==Group::None)return {};
    std::string json;
    // The launcher's group config always has game_thread, puppet_probe and online_server, and no peer. Hand-over needs the server's
    // notice token (the case ledger) and other players drawn; an older server without a token goes without it.
#ifndef MUTANT_GROUP_PAIRS
    if(s.othersDrawn&&!s.noticeToken.empty()){
#ifndef MUTANT_GROUP_NO_HANDOVER
        json+=",\"group_handover\":true";
#ifndef MUTANT_GROUP_NO_HANDOVER_KEY
        json+=",\"handover_key\":"+std::to_string(sessionKeys(s).handover);   // H unless chosen; distinct from rescue N, passenger J and the route key
#endif
#endif
    }
#endif
    return json;
}

namespace {
unsigned metres(const std::string& v,unsigned fallback){
    if(v.empty()||v.size()>5||v.find_first_not_of("0123456789")!=std::string::npos)return fallback;
    auto n=unsigned(std::stoul(v));return n>BodyMetresMax?fallback:n;
}
}
const std::vector<Extra>& extras() {
    static const std::vector<Extra> v={
        {"group_pull_free",&GroupChoices::groupPullFree,true},{"group_carry",&GroupChoices::groupCarry,true},{"group_load",&GroupChoices::groupLoad,true},{"gestures",&GroupChoices::gestures,true},
        {"group_roster",&GroupChoices::groupRoster,true},{"group_scan",&GroupChoices::groupScan,false},{"group_markers",&GroupChoices::groupMarkers,true},
        {"rider_pose",&GroupChoices::riderPose,true},{"vehicle_push",&GroupChoices::vehiclePush,true},
        {"parked_vehicles",&GroupChoices::parkedVehicles,true},{"group_voidouts",&GroupChoices::groupVoidouts,true},{"group_footpaths",&GroupChoices::groupFootpaths,true},
        {"group_wear",&GroupChoices::groupWear,true},{"group_ziplines",&GroupChoices::groupZiplines,true},{"group_board",&GroupChoices::groupBoard,true},
        {"group_replays",&GroupChoices::groupReplays,false},
        {"group_signals",&GroupChoices::groupSignals,true},{"group_shout",&GroupChoices::groupShout,true},{"group_rescue",&GroupChoices::groupRescue,true},
        {"lost_cargo_notices",&GroupChoices::lostCargoNotices,true},{"group_materials",&GroupChoices::groupMaterials,true},{"group_signs",&GroupChoices::groupSigns,true},{"story_panel",&GroupChoices::storyPanel,true},
        {"case_markers",&GroupChoices::caseMarkers,true},{"status_screen",&GroupChoices::statusScreen,true},{"overlay",&GroupChoices::overlay,true},{"group_menu",&GroupChoices::groupMenu,true},{"group_menu_news",&GroupChoices::groupMenuNews,true},{"replace_ruined_cargo",&GroupChoices::replaceRuinedCargo,true},{"keep_own_look",&GroupChoices::keepOwnLook,true},{"story_catch_up",&GroupChoices::storyCatchUp,true},{"story_offer",&GroupChoices::storyOffer,true},{"people_on_way",&GroupChoices::peopleOnWay,true},
        {"skip_bt_camera",&GroupChoices::skipBtCamera,false},{"hide_tips",&GroupChoices::hideTips,false},{"skip_results",&GroupChoices::skipResults,false},{"skip_loading_wait",&GroupChoices::skipLoadingWait,false},{"skip_known_scenes",&GroupChoices::skipKnownScenes,false},{"skip_all_scenes",&GroupChoices::skipAllScenes,false},
        {"few_cargo_labels",&GroupChoices::fewCargoLabels,false},{"no_cargo_labels",&GroupChoices::noCargoLabels,false}};
    return v;
}
const std::vector<KeyOption>& keyOptions() {
    static const std::vector<KeyOption> v=[]{
        std::vector<KeyOption> o;
        static const char* letters[]={"A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z"};
        for(unsigned i=0;i<26;++i)o.push_back({'A'+i,letters[i],letters[i]});
        o.push_back({0x73,"F4","F4"});o.push_back({0x74,"F5","F5"});o.push_back({0x75,"F6","F6"});o.push_back({0x77,"F8","F8"});
        o.push_back({0x7a,"F11","F11"});o.push_back({0x7b,"F12","F12"});
        o.push_back({0x2d,"INSERT","Insert"});o.push_back({0x2e,"DELETE","Delete"});o.push_back({0x24,"HOME","Home"});o.push_back({0x23,"END","End"});
        return o;
    }();
    return v;
}
unsigned parseKey(const std::string& name,unsigned fallback) {
    if(name=="off")return 0;
    for(auto& o:keyOptions())if(name==o.name)return o.vk;
    return fallback;
}
std::string keyName(unsigned vk) {
    for(auto& o:keyOptions())if(o.vk==vk)return o.name;
    return "off";
}
std::string keyUse(unsigned vk,unsigned own) {
    if(!vk||vk==own)return {};
    struct Use {unsigned vk;const char* what;};
    static const Use uses[]={
        {0x70,"the guide"},{0x71,"marking a bug"},{0x72,"the test-mode switches"},{0x75,"Strandbox"},{0x76,"the debug menu and the job board"},
        {0x77,"the game's own key bindings"},{0x78,"giving back put-aside cargo"},{0x42,"pings"},{0x4c,"likes"},{0x50,"the server page"},{0x58,"quick chat"},
        {0x59,"text chat"},{0x4e,"giving blood"},{0x48,"handing over, loading and carrying cargo"},{0x4f,"the player list"},{0x4a,"riding along"},
        {0x4b,"recording a route"},{0x55,"test mode's material crates"}};
    for(auto& u:uses)if(u.vk==vk)return u.what;
    return {};
}
bool routeKeyUsable(unsigned vk,unsigned handoverKey) {
    if(!vk||vk>0xfe)return false;
#ifndef MUTANT_CHOICES_ROUTE_KEY_ANY
    if(vk==0x71||vk==0x4a||vk==0x78)return false;
    return !(handoverKey&&vk==handoverKey);
#else
    (void)handoverKey;return true;
#endif
}
bool handoverKeyUsable(unsigned vk,unsigned routeKey,bool testMode) {
    if(!vk||vk>0xfe)return false;
#ifndef MUTANT_CHOICES_HANDOVER_KEY_ANY
    if(vk==0x4a||vk==0x78||vk==routeKey||mod::testKeyRefused(vk))return false;   // J riding along, F9 put-aside cargo back, the route key, the mod's reserved keys
    return !(testMode&&vk==mod::TestMaterialsKey);
#else
    (void)routeKey;(void)testMode;return true;
#endif
}
SessionKeys resolveKeys(const GroupChoices& c,bool on,bool test) {
    const GroupChoices dflt;
    SessionKeys k;
    // The hand-over key by its own rules first (H when the choice is not one), the route key beside it, then a hand-over key
    // that is the route key goes back to H (the race start needs the route key).
    unsigned hand=handoverKeyUsable(c.handoverKey,0,test)?c.handoverKey:dflt.handoverKey;
    k.route=routeKeyUsable(c.routeKey,on?hand:0)?c.routeKey:dflt.routeKey;
#ifndef MUTANT_CHOICES_KEYS_CLASH
    if(on)k.handover=hand==k.route?dflt.handoverKey:hand;
#else
    if(on)k.handover=hand;
#endif
    return k;
}
SessionKeys sessionKeys(const Session& s) {
    const bool on=s.group!=Group::None&&!s.noticeToken.empty()&&s.othersDrawn>0;   // group_handover, as groupFeaturesConfig writes it
    return resolveKeys(s.choices,on,s.serverTestMode);
}
std::string keyNote(const GroupChoices& c) {
    const GroupChoices dflt;
    std::string note;
    auto resolved=resolveKeys(c,true,false);
    auto say=[&](const std::string& what,unsigned vk,const std::string& why,const char* kept){note+=what+": "+keyName(vk)+" "+why+"; "+kept+". ";};
    if(resolved.route!=c.routeKey)say("Route key",c.routeKey,c.routeKey==c.handoverKey?"is also the hand-over key":"cannot be used","the game keeps K");
    if(resolved.handover!=c.handoverKey)say("Hand-over key",c.handoverKey,c.handoverKey==c.routeKey?"is also the route key":"cannot be used","the game keeps H");
    struct Pick {const char* what;unsigned vk,own;};
    const Pick picks[]={{"Route key",resolved.route,dflt.routeKey},{"Hand-over key",resolved.handover,dflt.handoverKey},{"Strandbox key",c.strandboxKey,dflt.strandboxKey},
                        {"Job board key",c.jobBoardKey,0},{"Shove key",c.hostileKey,0}};
    for(size_t i=0;i<5;++i){
        auto& a=picks[i];
        if(!a.vk)continue;
        const Pick* twin=nullptr;
        for(size_t j=0;j<i&&!twin;++j)if(picks[j].vk==a.vk)twin=&picks[j];
        if(twin){note+=std::string(a.what)+": "+keyName(a.vk)+" is also the "+twin->what+" (both would react). ";continue;}
        auto use=keyUse(a.vk,a.own);
        if(!use.empty())note+=std::string(a.what)+": "+keyName(a.vk)+" is also used for "+use+". ";
    }
    if(!note.empty()&&note.back()==' ')note.pop_back();
    return note;
}
GroupChoices groupChoicesFromIni(const std::string& ini) {
    GroupChoices c;
    if(strand::iniGet(ini,"launcher","story_finish")=="together")c.storyFinish="together";
    // "host" is hidden until the host-finish flow is ready: a launcher.ini that says it reads as the default each
#ifdef MUTANT_CHOICES_FINISH_HOST_READ
    if(strand::iniGet(ini,"launcher","story_finish")=="host")c.storyFinish="host";
#endif
    if(strand::iniGet(ini,"launcher","story_lead")=="one")c.storyLead="one";
    {auto early=strand::iniGet(ini,"launcher","story_early_finish");if(early=="ask"||early=="all")c.storyEarly=early;}
    auto skip=strand::iniGet(ini,"launcher","cutscene_skip");
    if(skip=="majority"||skip=="all"||skip=="host")c.cutsceneSkip=skip;
    {auto w=strand::iniGet(ini,"launcher","cutscene_watch");if(w=="off"||w=="near"||w=="anywhere")c.cutsceneWatch=w;}
    {auto m=strand::iniGet(ini,"launcher","cutscene_watch_metres");if(!m.empty()&&m.size()<=6&&m.find_first_not_of("0123456789")==std::string::npos&&std::stoul(m)<=100000)c.cutsceneWatchMetres=unsigned(std::stoul(m));}
    {auto m=strand::iniGet(ini,"launcher","cutscene_short_seconds");if(!m.empty()&&m.size()<=3&&m.find_first_not_of("0123456789")==std::string::npos&&std::stoul(m)<=600)c.cutsceneShortSeconds=unsigned(std::stoul(m));}
    auto vote=strand::iniGet(ini,"launcher","cutscene_vote_seconds");
    if(!vote.empty()&&vote.size()<=3&&vote.find_first_not_of("0123456789")==std::string::npos){auto n=unsigned(std::stoul(vote));if(n>=CutsceneVoteMin&&n<=CutsceneVoteMax)c.cutsceneVote=n;}
    c.spectate=strand::iniGet(ini,"launcher","spectate")!="0";c.storyBosses=strand::iniGet(ini,"launcher","group_bosses")!="0";   // on unless turned off
    c.fights=strand::iniGet(ini,"launcher","group_fights")!="0";   // on unless turned off (an old file's host_fights and join_fights lines are ignored)
    c.enemyAuthority=strand::iniGet(ini,"launcher","group_enemy_authority")!="0";   // on by default: absent is on
    c.storyDialogs=strand::iniGet(ini,"launcher","story_dialogs")!="0";   // on by default: absent is on
    c.bodyDetail=metres(strand::iniGet(ini,"launcher","body_detail_metres"),c.bodyDetail);
    c.bodyHide=metres(strand::iniGet(ini,"launcher","body_hide_metres"),c.bodyHide);
    for(auto& e:extras()){   // the extras: their own key, else their default (the old umbrella new_group_features no longer matters: they are on)
        auto v=strand::iniGet(ini,"launcher",e.key);
        c.*e.field=v.empty()?e.on:v=="1";
    }
    {auto k=strand::iniGet(ini,"launcher","my_character");   // kept as saved: an unknown or unavailable key is told when it is used
     if(!k.empty()&&k.size()<=64&&k.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos)c.myCharacter=k;}
    {auto j=strand::iniGet(ini,"launcher","joiner_cargo");if(j=="host"||j=="order"||j=="merge")c.joinerCargo=j;}   // anything else asks
    {auto g=strand::iniGet(ini,"launcher","story_take_gear");if(g=="both"||g=="save")c.takeGear=g;}
    {auto g=strand::iniGet(ini,"launcher","suit_color");if(mod::suitcolor::choice(g))c.suitColor=g;}
    c.showCharacters=strand::iniGet(ini,"launcher","show_characters")!="0";   // on by default: absent is on
    c.selfCharacter=strand::iniGet(ini,"launcher","self_character")!="0";     // on by default: absent is on
    auto window=strand::iniGet(ini,"launcher","cutscene_window_seconds");
    if(!window.empty()&&window.size()<=3&&window.find_first_not_of("0123456789")==std::string::npos){auto n=unsigned(std::stoul(window));if(n>=CutsceneWindowMin&&n<=CutsceneWindowMax)c.cutsceneWindow=n;}
    auto key=[&](const char* k,unsigned fallback,bool allowOff){auto v=strand::iniGet(ini,"launcher",k);auto n=parseKey(v,fallback);return n==0&&!allowOff?fallback:n;};
    c.routeKey=key("route_record_key",c.routeKey,false);c.jobBoardKey=key("job_board_key",c.jobBoardKey,true);c.hostileKey=key("hostile_key",c.hostileKey,true);
    c.handoverKey=key("handover_key",c.handoverKey,false);c.strandboxKey=key("strandbox_key",c.strandboxKey,true);
    return c;
}
std::vector<std::pair<std::string,std::string>> groupChoicesPairs(const GroupChoices& c) {
    auto b=[](bool v){return std::string(v?"1":"0");};
    std::vector<std::pair<std::string,std::string>> pairs{{"story_finish",c.storyFinish},
            {"cutscene_skip",c.cutsceneSkip},{"cutscene_vote_seconds",std::to_string(c.cutsceneVote)},{"cutscene_watch",c.cutsceneWatch},
            {"cutscene_watch_metres",std::to_string(c.cutsceneWatchMetres)},{"cutscene_short_seconds",std::to_string(c.cutsceneShortSeconds)},
            {"spectate",b(c.spectate)},{"group_bosses",b(c.storyBosses)},{"group_fights",b(c.fights)},
            {"group_enemy_authority",b(c.enemyAuthority)},
            {"story_dialogs",b(c.storyDialogs)},
            {"body_detail_metres",std::to_string(c.bodyDetail)},{"body_hide_metres",std::to_string(c.bodyHide)}};
    for(auto& e:extras())pairs.push_back({e.key,b(c.*e.field)});
    pairs.push_back({"story_early_finish",c.storyEarly});pairs.push_back({"story_lead",c.storyLead});
    pairs.push_back({"cutscene_window_seconds",std::to_string(c.cutsceneWindow)});
    pairs.push_back({"joiner_cargo",c.joinerCargo});pairs.push_back({"story_take_gear",c.takeGear});pairs.push_back({"suit_color",c.suitColor});pairs.push_back({"my_character",c.myCharacter});pairs.push_back({"show_characters",b(c.showCharacters)});pairs.push_back({"self_character",b(c.selfCharacter)});
    pairs.push_back({"route_record_key",keyName(c.routeKey)});pairs.push_back({"job_board_key",keyName(c.jobBoardKey)});pairs.push_back({"hostile_key",keyName(c.hostileKey)});
    pairs.push_back({"handover_key",keyName(c.handoverKey)});pairs.push_back({"strandbox_key",keyName(c.strandboxKey)});
    return pairs;
}
CharacterPick resolveCharacter(const std::string& saved,const std::string& serverRule) {
    CharacterPick pick;
    if(saved.empty()||saved=="sam")return pick;
    const characters::Body* body=characters::findByKey(saved.c_str());
    if(!body){pick.note="Your character \""+saved+"\" is not known to this launcher: you appear as Sam.";return pick;}
#ifndef MUTANT_LAUNCHER_CHARACTER_UNOFFERED
    if(!characters::isOffered(body->id)){pick.note=std::string(body->label)+" is not offered: it draws nothing outside its cutscene, or is not tested yet. You appear as Sam.";return pick;}
#endif
#ifndef MUTANT_LAUNCHER_CHARACTER_DISALLOWED
    {characters::Rule rule;std::string why;
     if(!serverRule.empty()&&characters::parseRule(serverRule,rule,why)&&!characters::allowed(rule,body->id)){
         pick.note="This server does not allow "+std::string(body->label)+". "+characters::ruleText(rule)+" You appear as Sam.";return pick;}}
#endif
#ifdef MUTANT_LAUNCHER_CHARACTER_DISALLOWED
    (void)serverRule;
#endif
    pick.key=body->key;
    return pick;
}
std::vector<CharacterEntry> characterEntries(const std::string& serverRule) {
    characters::Rule rule;std::string why;
    const bool ruled=!serverRule.empty()&&characters::parseRule(serverRule,rule,why);
    std::vector<CharacterEntry> out;
    for(std::size_t i=0;i<characters::count();++i){
        const auto& b=characters::at(i);
        CharacterEntry e;e.key=b.key;e.label=b.label;e.recommended=(b.flags&characters::kRecommended)!=0;
        if(!characters::isOffered(b.id)){e.usable=false;e.why="not offered yet";}
        else if(ruled&&!characters::allowed(rule,b.id)){e.usable=false;e.why="this server does not allow it";}
        out.push_back(e);
    }
    // Sam first, then the recommended ones, then the rest by label.
    std::stable_sort(out.begin(),out.end(),[](const CharacterEntry& a,const CharacterEntry& b){
        auto rank=[](const CharacterEntry& e){return e.key=="sam"?0:e.recommended?1:2;};
        if(rank(a)!=rank(b))return rank(a)<rank(b);
        return rank(a)==2&&a.label<b.label;});
    return out;
}
std::string characterConfig(const Session& s) {
    if(s.group==Group::None)return {};
    std::string json;
    auto pick=resolveCharacter(s.choices.myCharacter,s.serverCharacters);
#ifndef MUTANT_LAUNCHER_CHARACTER_ALWAYS_WRITTEN
    if(pick.key!="sam")
#endif
        json+=",\"my_character\":\""+pick.key+"\"";
    if(!s.serverCharacters.empty())json+=",\"characters\":\""+s.serverCharacters+"\"";
    if(!s.choices.showCharacters)json+=",\"show_characters\":false";
#ifndef MUTANT_LAUNCHER_SELF_CHARACTER_DROPPED
    if(!s.choices.selfCharacter)json+=",\"self_character\":false";
#endif
    return json;
}
std::string ownLookConfig(const Session& s) {
#ifndef MUTANT_OWN_LOOK_OFF_DROPPED
    if(!s.choices.keepOwnLook)return ",\"keep_own_look\":false";
#else
    (void)s;
#endif
    std::string out;
    if(s.account)out+=",\"look_player\":"+std::to_string(s.account);
#ifndef MUTANT_OWN_LOOK_FROM_OTHER
    if(s.lookFromOther)out+=",\"look_from_other\":true";
#else
    out+=",\"look_from_other\":true";   // the mutant: every start is told it loaded another player's save
#endif
    return out;
}
bool launcherOnly(const std::string& key) {return key=="story_catch_up"||key=="story_offer"||key=="story_take_gear";}
bool veteran(const std::string& key) {return key=="skip_bt_camera"||key=="hide_tips"||key=="skip_results"||key=="skip_loading_wait"||key=="skip_known_scenes"||key=="skip_all_scenes"||key=="few_cargo_labels"||key=="no_cargo_labels";}
mod::comfort::Settings comfortOf(const GroupChoices& c) {
    mod::comfort::Settings s;s.btCamera=c.skipBtCamera;s.tips=c.hideTips;s.results=c.skipResults;s.loadingWait=c.skipLoadingWait;
    s.scenes=c.skipAllScenes?mod::flow::Scenes::All:c.skipKnownScenes?mod::flow::Scenes::Repeated:mod::flow::Scenes::Off;
    s.labels=c.noCargoLabels?mod::cargolabels::Show::None:c.fewCargoLabels?mod::cargolabels::Show::Few:mod::cargolabels::Show::All;return s;}
std::string veteranConfig(const Session& s) {
    std::string out;const auto& c=s.choices;
    if(c.skipBtCamera)out+=",\"skip_bt_camera\":true";
    if(c.hideTips)out+=",\"hide_tips\":true";
    if(c.skipResults)out+=",\"skip_results\":true";
    if(c.skipLoadingWait)out+=",\"skip_loading_wait\":true";
    if(c.skipAllScenes||c.skipKnownScenes)out+=std::string(",\"skip_scenes\":\"")+(c.skipAllScenes?"all":"repeated")+"\"";
    if(c.noCargoLabels||c.fewCargoLabels)out+=std::string(",\"cargo_labels\":\"")+(c.noCargoLabels?"none":"few")+"\"";
    return out;
}
std::string joinerConfig(const Session& s) {
    std::string out;
#ifndef MUTANT_JOINER_PREFER_DROPPED
    if(s.group!=Group::None&&s.choices.joinerCargo!="ask")out=",\"joiner_cargo\":\""+s.choices.joinerCargo+"\"";
#endif
#ifndef MUTANT_JOINER_ORIGIN_ALWAYS
    if(s.hostGeneration.empty()||s.group==Group::None)return out;
#else
    if(s.group==Group::None)return out;
#endif
    return out+",\"joiner_origin\":\"host-save\",\"joiner_generation\":\""+s.hostGeneration+"\"";
}
bool onUnlessOff(const std::string& k){return k=="status_screen"||k=="overlay"||k=="group_menu"||k=="group_menu_news"||k=="replace_ruined_cargo"||k=="people_on_way"||k=="keep_own_look";}
std::string statusScreenConfig(const Session& s) {
#ifndef MUTANT_STATUS_SCREEN_OFF_DROPPED
    return (s.choices.statusScreen?std::string():std::string(",\"status_screen\":false"))+(s.choices.overlay?std::string():std::string(",\"overlay\":false"))
#ifndef MUTANT_GROUP_MENU_OFF_DROPPED
        +(s.choices.groupMenu?std::string():std::string(",\"group_menu\":false"))+(s.choices.groupMenuNews?std::string():std::string(",\"group_menu_news\":false"))
#endif
#ifndef MUTANT_RUINED_CARGO_OFF_DROPPED
        +(s.choices.replaceRuinedCargo?std::string():std::string(",\"replace_ruined_cargo\":false"))
#endif
#ifndef MUTANT_SUIT_COLOR_DROPPED
        +(s.choices.suitColor=="game"?std::string():",\"suit_color\":\""+s.choices.suitColor+"\"")
#endif
        +(s.choices.peopleOnWay?std::string():std::string(",\"people_on_way\":false"))+(s.language.empty()?std::string():",\"language\":\""+s.language+"\"");
#else
    (void)s;return {};
#endif
}
std::string groupChoicesConfig(const Session& s) {
    if(s.group==Group::None)return {};
    const auto& c=s.choices;
    std::string json;
    // group_orders (and group_enemies) are written with the server's notice token: without it a choice that needs them
    // is left out. Other players drawn (`others`) is 0 when the player chose to draw none.
    bool token=!s.noticeToken.empty(),others=s.othersDrawn>0;
    // Split story cargo is always on in group play (the case ledger shares the cases whatever the style): written with the server's
    // notice token, which the ledger needs. The story choices follow it. The mod's own key stays for a hand-written config.
#ifndef MUTANT_CHOICES_STORY_CASES
    if(token) {
        json+=",\"share_story_cases\":true";
#ifndef MUTANT_CHOICES_STORY_DIALOGS
        json+=std::string(",\"story_dialogs\":")+(c.storyDialogs?"true":"false");   // the questions to the group as the game's own dialogs
#endif
#ifndef MUTANT_CHOICES_STORY_OPTIONS
#ifndef MUTANT_CHOICES_STORY_FINISH
        json+=",\"story_finish\":\""+std::string(c.storyFinish=="host"?"host":c.storyFinish=="together"?"together":"each")+"\"";
#endif
#ifndef MUTANT_CHOICES_STORY_LEAD
        json+=",\"story_lead\":\""+std::string(c.storyLead=="one"?"one":"each")+"\"";   // nobody is refused unless one player leads each order
#endif
#ifndef MUTANT_CHOICES_STORY_SHARED
        if(s.sharedStory)json+=",\"story_shared\":true";   // the mod's word that the story is one shared story (mod/storymode.h); nothing is written otherwise
#endif
#ifndef MUTANT_CHOICES_STORY_EARLY
        json+=",\"story_early_finish\":\""+std::string(c.storyEarly=="ask"||c.storyEarly=="all"?c.storyEarly:"allow")+"\"";
#endif
#endif
    }
#endif
    // Shared cutscenes: with the server's notice token only (the mod refuses them without it); the defaults are not written.
#ifndef MUTANT_CHOICES_CUTSCENE
    if(token) {
        const GroupChoices dflt;
        if(c.cutsceneSkip!=dflt.cutsceneSkip&&(c.cutsceneSkip=="majority"||c.cutsceneSkip=="all"||c.cutsceneSkip=="host"))json+=",\"cutscene_skip\":\""+c.cutsceneSkip+"\"";
        {   // auto: near in a shared story, off in each one's own; the mod reads only off, near and anywhere. The server's rule still beats it.
            const std::string watch=c.cutsceneWatch=="auto"?(s.ownStory?"off":"near"):c.cutsceneWatch;
#ifdef MUTANT_CHOICES_WATCH_AUTO
            const std::string watchUsed=c.cutsceneWatch=="auto"?"near":watch;
#else
            const std::string& watchUsed=watch;
#endif
            if(watchUsed!="near")json+=",\"cutscene_watch\":\""+watchUsed+"\"";
            if(c.cutsceneWatchMetres!=dflt.cutsceneWatchMetres&&c.cutsceneWatchMetres<=100000)json+=",\"cutscene_watch_metres\":"+std::to_string(c.cutsceneWatchMetres);
            if(c.cutsceneShortSeconds!=dflt.cutsceneShortSeconds&&c.cutsceneShortSeconds<=600)json+=",\"cutscene_short_seconds\":"+std::to_string(c.cutsceneShortSeconds);}
        if(c.cutsceneVote!=dflt.cutsceneVote&&c.cutsceneVote>=CutsceneVoteMin&&c.cutsceneVote<=CutsceneVoteMax)json+=",\"cutscene_vote_seconds\":"+std::to_string(c.cutsceneVote);
#ifndef MUTANT_CHOICES_WINDOW_RANGE
        if(c.cutsceneWindow!=dflt.cutsceneWindow&&c.cutsceneWindow>=CutsceneWindowMin&&c.cutsceneWindow<=CutsceneWindowMax)
#else
        if(c.cutsceneWindow!=dflt.cutsceneWindow)
#endif
            json+=",\"cutscene_window_seconds\":"+std::to_string(c.cutsceneWindow);
    }
#else
    if(token)json+=",\"cutscene_skip\":\""+c.cutsceneSkip+"\",\"cutscene_vote_seconds\":"+std::to_string(c.cutsceneVote);
#endif
#ifndef MUTANT_CHOICES_NEEDS
    if(c.spectate&&others)json+=",\"spectate\":true";
    // Story bosses together covers the human bosses too (Higgs, Cliff): the mod turns them on with group_bosses
    if(c.storyBosses&&others)json+=",\"group_bosses\":true";
#ifndef MUTANT_CHOICES_OFF_UNWRITTEN
    else if(!c.storyBosses)json+=",\"group_bosses\":false";   // the mod's default is on in group play: a turned-off choice is written
#endif
    if(c.enemyAuthority&&others&&token){json+=",\"group_enemy_authority\":true";
#ifndef MUTANT_CHOICES_ENEMY_APPLY
        // with it: a tie-up counts in the game that runs the MULE, enemies notice, aim at and chase every player, a BT is run by the game of whoever it hears,
        // and another player's hunt is there for everybody near
        json+=",\"group_gazer_authority\":true,\"group_bt_hunts\":true,\"group_enemy_restrain\":true,\"group_enemy_perceive_apply\":true,\"group_enemy_perceive_pick_apply\":true";
#endif
    }
#else
    if(c.spectate)json+=",\"spectate\":true";
    if(c.storyBosses)json+=",\"group_bosses\":true";
#ifndef MUTANT_CHOICES_OFF_UNWRITTEN
    else json+=",\"group_bosses\":false";
#endif
    if(c.enemyAuthority)json+=",\"group_enemy_authority\":true";
#endif
    // The fights are on in the mod where it can run them: a turned-off choice is written as false, never left out.
    // One box, two mod keys (separate modules: the mod offers my fights, and joins the fights others offer): both get the box's value.
#ifndef MUTANT_CHOICES_FIGHTS_ONE_KEY
    if(c.fights)json+=",\"host_fights\":true,\"join_fights\":true";
#else
    if(c.fights)json+=",\"host_fights\":true";
#endif
#ifndef MUTANT_CHOICES_OFF_UNWRITTEN
    if(!c.fights)json+=",\"host_fights\":false,\"join_fights\":false";
#endif
    // The features with no control before: each is written only where the mod's configuration accepts it, so a choice that
    // cannot work in this session (no notice token, no other players drawn, a feature it builds on switched off) is left
    // out, never refused. Written with their own key, in the order of extras().
    {
        const bool handover=token&&others;                                        // group_handover, as groupFeaturesConfig writes it
        for(auto& e:extras()){
            std::string k=e.key;
            if(k=="case_markers"||onUnlessOff(k)||launcherOnly(k)||veteran(k))continue;   // written by the group config itself, true or false, with the case ledger
            if(!(c.*e.field))continue;
            bool met=true;
            if(k=="group_markers"||k=="parked_vehicles"||k=="group_voidouts"||k=="group_footpaths"||k=="group_wear"||k=="group_board"||k=="group_replays"||k=="lost_cargo_notices"||k=="group_materials"||k=="group_signs")met=token;
            else if(k=="group_ziplines")met=token&&s.buildReceived;
            else if(k=="rider_pose"||k=="vehicle_push"||k=="group_pull_free"||k=="group_scan"||k=="group_roster"||k=="group_carry"||k=="group_signals"||k=="group_rescue")met=others;
#ifndef MUTANT_CHOICES_SHOUT_ALONE
            else if(k=="group_shout")met=others&&c.groupSignals;   // the mod refuses shouts without signals
#endif
            else if(k=="group_load")met=handover;
#ifdef MUTANT_CHOICES_EXTRA_NEEDS
            met=true;
#endif
#ifdef MUTANT_CHOICES_EXTRA_OFF
            met=false;
#endif
            if(met)json+=",\""+k+"\":true";
#ifndef MUTANT_CHOICES_REPLAY_BOSS
            // Boss Battle replays together is one box: with the story bosses the replay is one shared story boss too (the mod's
            // group_boss_replays, which needs group_bosses); without them the replay's own life share runs.
            if(met&&k=="group_replays"&&c.storyBosses&&others)json+=",\"group_boss_replays\":true";
#endif
#ifndef MUTANT_CHOICES_DRIVE_APPLY
            if(met&&others&&k=="parked_vehicles")json+=",\"vehicle_drive_apply\":true";   // the others' vehicles as real ones; the mod needs the parked vehicles for it
#endif
        }
    }
#ifndef MUTANT_CHOICES_BODY_DEFAULT
    GroupChoices dflt;
    if(c.bodyDetail!=dflt.bodyDetail&&c.bodyDetail<=BodyMetresMax)json+=",\"body_detail_metres\":"+std::to_string(c.bodyDetail);
    if(c.bodyHide!=dflt.bodyHide&&c.bodyHide<=BodyMetresMax)json+=",\"body_hide_metres\":"+std::to_string(c.bodyHide);
#else
    json+=",\"body_detail_metres\":"+std::to_string(c.bodyDetail)+",\"body_hide_metres\":"+std::to_string(c.bodyHide);
#endif
    return json;
}
std::string routeKeyConfig(const Session& s) {
    const GroupChoices dflt;
#ifdef MUTANT_CHOICES_ROUTE_KEY_DROPPED
    return {};
#endif
    if(s.group==Group::None){   // a two-player session: no hand-over, the choice itself is judged
        return s.choices.routeKey==dflt.routeKey||!routeKeyUsable(s.choices.routeKey,0)?std::string():",\"route_record_key\":"+std::to_string(s.choices.routeKey);
    }
    auto route=sessionKeys(s).route;
    if(route==dflt.routeKey)return {};
    return ",\"route_record_key\":"+std::to_string(route);
}
std::string openPlayConfig(const Session& s,const std::string& soFar) {
    if(s.group==Group::None||!s.openPlay||s.jobToken.empty())return {};
    std::string json;auto add=[&](const char* key,const std::string& value){if(soFar.find(std::string("\"")+key+"\":")==std::string::npos)json+=std::string(",\"")+key+"\":"+value;};
    add("jobs","true");add("job_token","\""+s.jobToken+"\"");
    if(!s.jobActions.empty())add("job_actions","\""+s.jobActions+"\"");
    if(s.jobActions=="boss")add("job_arena_bosses","true");
    if(s.openPublish){add("strandbox","true");add("strandbox_key",std::to_string(s.choices.strandboxKey?s.choices.strandboxKey:0x75u));}
    if(s.jobHostile){add("hostile","true");add("hostile_damage",s.jobHostileDamage=="job"?"\"job\"":"\"stamina\"");if(!s.choices.hostileKey)add("hostile_key",std::to_string(OpenShoveKey));}
    add("job_finder","true");add("play_key",std::to_string(PlayKey));if(s.mainServer)add("job_links","true");if(!s.playAs.empty())add("play_as","\""+s.playAs+"\"");if(!s.openJob.empty())add("job_open","\""+s.openJob+"\"");
    return json;}
std::string keyChoicesConfig(const Session& s,const std::string& soFar) {
    if(s.group==Group::None)return {};
    std::string json;
    const auto& c=s.choices;
    auto has=[&](const char* k){return soFar.find(std::string("\"")+k+"\":true")!=std::string::npos;};
#ifndef MUTANT_CHOICES_BOARD_KEY_ALWAYS
    if(c.jobBoardKey&&c.jobBoardKey<=0xfe&&has("jobs"))json+=",\"job_board_key\":"+std::to_string(c.jobBoardKey);
#else
    if(c.jobBoardKey)json+=",\"job_board_key\":"+std::to_string(c.jobBoardKey);
#endif
#ifndef MUTANT_CHOICES_HOSTILE_KEY_ALWAYS
    if(c.hostileKey&&c.hostileKey<=0xfe&&has("hostile"))json+=",\"hostile_key\":"+std::to_string(c.hostileKey);
#else
    if(c.hostileKey)json+=",\"hostile_key\":"+std::to_string(c.hostileKey);
#endif
    return json;
}
std::string strandboxKeyConfig(const Session& s) {
#ifndef MUTANT_CHOICES_STRANDBOX_KEY_DROPPED
    const auto k=s.choices.strandboxKey;
    return ",\"strandbox_key\":"+std::to_string(k<=0xfe?k:mod::StrandboxKey);
#else
    (void)s;return ",\"strandbox_key\":"+std::to_string(mod::StrandboxKey);
#endif
}
}
