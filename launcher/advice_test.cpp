// Game-free check of the recommendations (advice.h): the styles set what they say, saved choices are never taken away, every
// group choice has a consequence for each of its values, and a style's configuration is one the mod accepts.
#include "advice.h"
#include "core.h"
#include "options_text.h"
#include "strand.h"
#include "../mod/config.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include "../common/test_support.h"

namespace {
}
int main(){
    // "I have played this before" is each player's own: no style turns it on or off, and it does not make a mix of a style.
    for(auto st:{launcher::advice::Style::Story,launcher::advice::Style::Together,launcher::advice::Style::Own}){launcher::advice::Set s;s.choices.skipResults=s.choices.skipAllScenes=true;s=launcher::advice::apply(st,s);
        if(!(s.choices.skipResults&&s.choices.skipAllScenes&&!s.choices.skipBtCamera&&launcher::advice::styleOf(s)==st&&!launcher::advice::shared("skip_results")&&launcher::advice::rule(s).find("skip_")==std::string::npos)){std::puts("advice: a style touches what the player goes through by himself");return 1;}}
    namespace ad=launcher::advice;using S=ad::Style;
    const ad::Set none=ad::apply(S::Own,ad::Set{});   // every choice off (what a defaulted Set has on is on in every style but Own)
    check_msg(ad::styles().size()==3&&ad::styles().front().style==S::Story,"three styles, the recommended one first");
    for(auto& t:ad::styles()){
        std::string n=t.label;
        check_msg(std::string(t.label).size()<=28&&*t.who&&!t.means.empty()&&*t.watch,"a style says who it is for, what it means and what to watch: "+n);
        auto s=ad::apply(t.style,none);
        check_msg(ad::styleOf(s)==t.style,"a style is recognised: "+n);
        check_msg(ad::styleOf(ad::apply(t.style,ad::apply(S::Story,none)))==t.style,"a style clears what another turned on: "+n);
        check_msg(!s.choices.groupScan,"no style turns on an unfinished option: "+n);
        // saved and read back it is the same style
        std::string ini;for(auto& kv:launcher::groupChoicesPairs(s.choices))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
        ad::Set back{launcher::groupChoicesFromIni(ini),s.quickChat};
        check_msg(ad::styleOf(back)==t.style,"a style survives the settings file: "+n);
        // the mod takes the configuration, on a server with and without a notice token
        for(bool token:{true,false}){
            launcher::Session x;x.group=launcher::Group::Host;x.server="100.70.1.2";x.playerId=77;x.noticeToken=token?"Ab12cd34":"";
            x.choices=s.choices;x.quickChat=s.quickChat;
            std::string why;try{mod::parseConfig(launcher::config(x));}catch(const std::exception& e){why=e.what();}
            check_msg(why.empty(),"the mod accepts the style "+n+(token?" with":" without")+" a notice token: "+why);
        }
    }
    check_msg(ad::styleOf(none)==S::Own,"everything off is Own pace");
    {   // story_lead: nobody is refused in any play style; a style takes a changed choice back; one is the host's to choose for everyone
        for(auto st:{S::Story,S::Together,S::Own}){ad::Set led=none;led.choices.storyLead="one";
            check_msg(ad::apply(st,led).choices.storyLead=="each"&&ad::valueOf(ad::apply(st,none),"story_lead")=="each","a play style has nobody refused");}
        ad::Set led=ad::apply(S::Story,none);led.choices.storyLead="one";
        check_msg(ad::styleOf(led)==S::Custom&&ad::differences(led).size()==1&&ad::differences(led)[0].find("Leading story orders: One player leads each order")==0,"one leader is a change from the style");
        auto r=ad::rule(led);check_msg(r=="story+story_lead=one"&&ad::shared("story_lead"),"the host's choice travels: "+r);
        check_msg(!ad::shared("my_character")&&!ad::shared("show_characters")&&!ad::shared("self_character"),"the character choices are personal: never the host's style");
        {auto mine=ad::Set{};mine.choices.myCharacter="fragile";mine.choices.showCharacters=false;auto f=ad::follow("together+my_character=sam+show_characters=1",mine);check_msg(f.choices.myCharacter=="fragile"&&!f.choices.showCharacters&&ad::apply(ad::Style::Own,mine).choices.myCharacter=="fragile"&&ad::rule(mine).find("character")==std::string::npos,"a style and a host rule leave the character alone");}
        auto g=ad::follow(r,none);check_msg(g.choices.storyLead=="one"&&ad::follow("story",led).choices.storyLead=="each","a joiner follows it and a plain style takes it back");
        check_msg(ad::effect(led,"story_lead").find("leave")!=std::string::npos&&ad::setting("story_lead")->recommended=="each","each is the recommended choice");}
    {   auto s=ad::apply(S::Story,none);
        check_msg(s.choices.storyFinish=="each"&&s.choices.storyEarly=="ask"
              &&s.choices.cutsceneSkip=="majority"&&s.choices.enemyAuthority&&s.choices.storyBosses&&s.quickChat&&s.choices.groupLoad&&s.choices.groupMaterials&&s.choices.groupSigns&&s.choices.groupSignals,"what Story with friends sets");
        check_msg(ad::differences(s).empty(),"the recommended style differs in nothing");
        s.choices.storyEarly="allow";
        check_msg(ad::styleOf(s)==S::Custom,"one change is Custom");
        auto d=ad::differences(s);check_msg(d.size()==1&&d[0]=="Finishing early: As the game allows (recommended: Only when everyone with the order agrees)","the difference in words: "+(d.empty()?std::string():d[0]));
        auto same=ad::apply(S::Custom,s);check_msg(same.choices.storyEarly=="allow","Custom changes nothing");
        {auto st=ad::apply(S::Story,none),tg=ad::apply(S::Together,none),ow=ad::apply(S::Own,none);
         {auto old=ow;old.choices.cutsceneWatch="auto";check_msg(ad::styleOf(old)==S::Own,"a file from before the watching choice is still Own pace");}
         check_msg(st.choices.cutsceneWatch=="auto"&&tg.choices.cutsceneWatch=="anywhere"&&ow.choices.cutsceneWatch=="off","what each style sets for watching a friend's cutscene");}
        auto t=ad::apply(S::Together,none);check_msg(t.choices.storyFinish=="together"&&t.choices.storyEarly=="all"&&t.choices.cutsceneSkip=="all","what Stay together sets");
    }
    {   // owner, 2026-12-04: hand-over and loading are part of Story with friends and Stay together; Own pace has no loading;
        // owner, 2026-12-04: every new feature is on by default and in Story with friends; Own pace is the light preset;
        // what is in development and what is unfinished is off in every style
        check_msg(ad::apply(S::Together,none).choices.groupLoad&&!ad::apply(S::Own,none).choices.groupLoad,"loading is in Story and Together, not in Own pace");
        for(auto st:{S::Story,S::Together}){
            auto all=ad::apply(st,none);
            check_msg(all.choices.groupSignals&&all.choices.groupShout&&all.choices.groupRescue&&all.choices.lostCargoNotices&&all.choices.groupLoad&&all.choices.storyBosses&&all.choices.spectate&&all.choices.groupRoster
                  &&all.choices.groupZiplines&&all.choices.groupVoidouts&&all.choices.groupWear&&all.choices.groupBoard&&all.choices.groupFootpaths&&all.choices.groupMarkers&&all.choices.gestures&&all.choices.riderPose&&all.choices.vehiclePush&&all.choices.parkedVehicles&&all.choices.groupPullFree&&all.choices.groupCarry&&all.choices.fights&&all.quickChat,"Story and Together turn on every new story co-op feature, the shared catcher fights included");
            check_msg(!all.choices.groupReplays&&!all.choices.groupScan,"and leave the modes in development and the unfinished off");
        }
        {auto own=ad::apply(S::Own,ad::Set{});
         check_msg(!own.choices.groupSignals&&!own.choices.storyBosses&&!own.choices.spectate&&!own.choices.gestures&&!own.choices.fights&&!own.quickChat&&own.choices.groupMaterials&&own.choices.groupSigns,"Own pace keeps the new features off");}
        {launcher::GroupChoices d;ad::Set def{d,true};
         check_msg(d.spectate&&d.storyBosses&&d.groupSignals&&d.groupShout&&d.groupRoster&&d.groupZiplines&&!d.groupScan&&!d.groupReplays,"the defaults of GroupChoices are everything new on");}
        for(auto& t:ad::styles())for(auto m:t.means)check_msg(std::string(m).find("waits at your destination")==std::string::npos,"no pre-ledger wording in a style");
        check_msg(!ad::setting("share_story_cases"),"split story cargo is not a setting: it is always on");
    }
    {   // keys, distances and the vote's seconds are the player's own
        ad::Set s;s.choices.ownKeys="ping=G,like=B";s.choices.bodyDetail=75;s.choices.cutsceneVote=45;
        for(auto& t:ad::styles()){auto r=ad::apply(t.style,s);check_msg(r.choices.ownKeys=="ping=G,like=B"&&r.choices.bodyDetail==75&&r.choices.cutsceneVote==45,"a style leaves keys, distances and seconds alone");}
    }
    // every group choice that is not a key or a number has an entry, with a consequence for each value
    std::set<std::string> keys{"quick_chat"},own{"cutscene_vote_seconds","cutscene_watch_metres","cutscene_short_seconds","cutscene_window_seconds","body_detail_metres","body_hide_metres","own_keys","job_board_key","hostile_key","defaults_version","my_character","show_characters","self_character"},seen;   // joiner_cargo has an entry (advice.cpp)
    for(auto& kv:launcher::groupChoicesPairs(launcher::GroupChoices{}))if(!own.count(kv.first))keys.insert(kv.first);
    for(auto& x:ad::settings()){
        check_msg(seen.insert(x.key).second&&keys.count(x.key),"one entry per choice, and only for a choice: "+x.key);
        auto o=launcher::optiontext::forIni(x.key);check_msg(o&&x.label==o->label,"the same name as in the help: "+x.key+" / "+x.label);
        std::set<std::string> values;
        for(auto& v:x.values){
            check_msg(values.insert(v.value).second&&!v.label.empty(),"a value once, with its words: "+x.key);
            check_msg(v.effect.size()>=12&&v.effect.size()<=230&&v.effect.back()=='.',"a consequence in whole sentences: "+x.key+"="+v.value);
            check_msg(v.effect.find('_')==std::string::npos&&v.effect.find(" he ")==std::string::npos&&v.effect.find("untested")==std::string::npos&&v.effect.find("not tried")==std::string::npos,"plain words, no test label: "+x.key);
        }
        check_msg(x.recommended.empty()||values.count(x.recommended),"the recommended value is one of them: "+x.key);
        check_msg(x.recommended.empty()||ad::valueOf(ad::apply(S::Story,none),x.key)==x.recommended,"the recommended value is what the recommended style sets: "+x.key);
        check_msg(!x.recommended.empty()||ad::valueOf(ad::apply(S::Story,none),x.key)=="0","what is not recommended is off in the recommended style: "+x.key);
        check_msg(values.count(ad::valueOf(none,x.key)),"the value before any choice is one of them: "+x.key);
        check_msg(!ad::effect(none,x.key).empty(),"the present value has a consequence: "+x.key);
        if(!x.recommended.empty()){int marks=0;for(auto& v:x.values)marks+=ad::listLabel(x,v).find("(recommended)")!=std::string::npos;check_msg(marks==1,"one value is marked: "+x.key);}
    }
    for(auto& k:keys)check_msg(seen.count(k),"a choice without a consequence: "+k);
    check_msg(ad::switchEffect(none,"group_roster").find("Off: ")==0&&ad::switchEffect(none,"group_roster").find("\nOn: Hold O")!=std::string::npos,"an off switch says what on would do");
    {ad::Set on;on.choices.groupRoster=true;check_msg(ad::switchEffect(on,"group_roster")==ad::effect(on,"group_roster"),"an on switch says what it does");}
    check_msg(!ad::setting("no_such")&&ad::effect(none,"no_such").empty(),"an unknown key has none");
    // ---- the host's choices for everyone who joins
    for(auto& t:ad::styles()){
        auto host=ad::apply(t.style,none);auto r=ad::rule(host);
        check_msg(r.find('+')==std::string::npos&&ad::ruleWords(r)==t.label,"a style is its name in the rule: "+r);
        auto guest=ad::follow(r,none);
        for(auto& x:ad::settings())check_msg(ad::valueOf(guest,x.key)==ad::valueOf(ad::shared(x.key)?host:none,x.key),"a joiner takes what is shared and keeps what is theirs: "+r+" "+x.key);
    }
    {   ad::Set host=ad::apply(S::Together,none);host.choices.storyBosses=false;host.choices.storyFinish="each";host.quickChat=true;
        auto r=ad::rule(host);check_msg(r=="together+story_finish=each+group_bosses=0","the host's own changes, never quick chat: "+r);
        check_msg(ad::ruleWords(r)=="Stay together, with the host's own changes","the words of a changed style");
        ad::Set me;me.choices.gestures=true;me.choices.ownKeys="ping=G,like=B";me.choices.bodyDetail=75;me.choices.cutsceneVote=45;
        auto g=ad::follow(r,me);check_msg(g.choices.storyFinish=="each"&&!g.choices.storyBosses&&g.choices.storyEarly=="all"&&g.choices.gestures&&!g.quickChat,"a joiner follows");
        check_msg(g.choices.ownKeys=="ping=G,like=B"&&g.choices.bodyDetail==75&&g.choices.cutsceneVote==45,"keys, distances and seconds stay the joiner's");}
    {   // the host's hand-in is hidden until ready: not a listed value, and a rule that names it changes nothing
        auto x=ad::setting("story_finish");bool listed=false;for(auto& v:x->values)listed=listed||v.value=="host";
        check_msg(x&&x->values.size()==3&&!listed,"Finish story orders lists each, together and one");
        auto g=ad::follow("together+story_finish=host",none);check_msg(g.choices.storyFinish=="together","a rule that names the hidden host hand-in is not followed: the style's own value stays");}
    for(auto bad:{"","players","Story","nonsense+group_bosses=1","+group_bosses=1"}){ad::Set me;me.choices.storyBosses=false;auto g=ad::follow(bad,me);check_msg(ad::styleOf(g)==ad::styleOf(me)&&!g.choices.storyBosses&&ad::ruleWords(bad).empty(),std::string("not a rule: nothing changes: ")+bad);}
    {auto g=ad::follow("story+test_mode=1+quick_chat=1+group_bosses=yes+future_thing=1+group_bosses",none);check_msg(!g.quickChat&&g.choices.storyBosses&&g.choices.storyEarly=="ask","only known shared settings with known values");}
    {   // the settings in the game's menu: everything but what holds the menu itself, in three parts, the host's where he decides
        ad::Set me=none;me.choices.storyEarly="all";me.choices.hideTips=true;ad::Set host=none;host.choices.storyEarly="allow";
        auto at=[](const std::vector<world::menusettings::Choice>& v,const std::string& k)->const world::menusettings::Choice*{for(auto& c:v)if(c.key==k)return &c;return nullptr;};
        const auto own=ad::forMenu(me,nullptr),hosted=ad::forMenu(me,&host);
        check_msg(own.size()==ad::settings().size()-2&&!at(own,"group_menu")&&!at(own,"overlay"),"all but the menu itself: "+std::to_string(own.size()));
        check_msg(at(own,"story_early_finish")->value=="all"&&!at(own,"story_early_finish")->host&&at(hosted,"story_early_finish")->value=="allow"&&at(hosted,"story_early_finish")->host,"the host's choice where he decides");
        check_msg(at(hosted,"hide_tips")->value=="1"&&!at(hosted,"hide_tips")->host&&own[0].part=="Comfort"&&at(own,"gestures")->part=="Only for you"&&own.back().part=="For the whole group","what is his own stays his");
        const auto text=world::menusettings::document(own).dump();if(const char* f=std::getenv("SETTINGS")){std::ofstream out(f,std::ios::binary);out<<text;}   // for the pictures of the menu (mod/overlay_shot.cpp)
        check_msg(text.size()<world::menusettings::FileBytes/2&&world::menusettings::choices(json::parseFile(text,world::menusettings::FileBytes)).size()==own.size(),"the game reads the list: "+std::to_string(text.size())+" bytes");
        const world::menusettings::Wishes w={{"story_early_finish","ask"},{"hide_tips","0"},{"quick_chat","1"},{"overlay","0"},{"my_character","x"},{"story_lead","nobody"}};
        const auto a=ad::wished(me,w,false),b=ad::wished(me,w,true);
        check_msg(a.choices.storyEarly=="ask"&&!a.choices.hideTips&&a.quickChat&&a.choices.overlay==me.choices.overlay&&a.choices.storyLead==me.choices.storyLead,"what was changed in the game");
        check_msg(b.choices.storyEarly=="all"&&!b.choices.hideTips&&b.quickChat,"nothing the host decides");
        for(auto& c:own)for(auto& o:c.options){auto s=ad::wished(me,{{c.key,o.value}},false);if(ad::valueOf(s,c.key)!=o.value)check_msg(false,"every value can be chosen: "+c.key+" "+o.value);}}
    {   // the longest rule: every mix of shared settings fits what the server takes
        size_t longest=0;unsigned seed=7;
        for(int i=0;i<4000;++i){
            ad::Set s;std::string ini;
            for(auto& x:ad::settings()){seed=seed*1103515245u+12345u;auto v=x.values[(seed>>16)%x.values.size()].value;if(x.key=="quick_chat")s.quickChat=v=="1";else ini=launcher::strand::iniSet(ini,"launcher",x.key,v);}
            s.choices=launcher::groupChoicesFromIni(ini);auto r=ad::rule(s);longest=std::max(longest,r.size());
            auto g=ad::follow(r,none);for(auto& x:ad::settings())if(ad::shared(x.key)&&ad::valueOf(g,x.key)!=ad::valueOf(s,x.key)){check_msg(false,"a mix travels whole: "+r+" "+x.key);i=4000;break;}
        }
        check_msg(longest<=ad::MaxRule,"the longest rule fits: "+std::to_string(longest));
        std::printf("advice: longest rule %zu characters\n",longest);}
    // only a launcher that was never started begins with the recommended style
    check_msg(ad::fresh("")&&ad::fresh("[launcher]\ngame=C:\\x\n"),"a new launcher is fresh");
    check_msg(!ad::fresh("[launcher]\nplayer_id=12\n")&&!ad::fresh("[launcher]\nstory_finish=each\n"),"a launcher with a player number or saved choices is not");
    if(failures){std::printf("%d failures\n",failures);return 1;}
    std::printf("advice: %zu settings, %zu styles\n",ad::settings().size(),ad::styles().size());
    return 0;
}
