// Game-free check of the recommendations (advice.h): the styles set what they say, saved choices are never taken away, every
// group choice has a consequence for each of its values, and a style's configuration is one the mod accepts.
#include "advice.h"
#include "core.h"
#include "options_text.h"
#include "strand.h"
#include "../mod/config.h"
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>

namespace {
int failures=0;
void check(bool ok,const std::string& what){if(!ok){++failures;std::printf("FAIL: %s\n",what.c_str());}}
}
int main(){
    namespace ad=launcher::advice;using S=ad::Style;
    const ad::Set none=ad::apply(S::Own,ad::Set{});   // every choice off (what a defaulted Set has on is on in every style but Own)
    check(ad::styles().size()==3&&ad::styles().front().style==S::Story,"three styles, the recommended one first");
    for(auto& t:ad::styles()){
        std::string n=t.label;
        check(std::string(t.label).size()<=28&&*t.who&&!t.means.empty()&&*t.watch,"a style says who it is for, what it means and what to watch: "+n);
        auto s=ad::apply(t.style,none);
        check(ad::styleOf(s)==t.style,"a style is recognised: "+n);
        check(ad::styleOf(ad::apply(t.style,ad::apply(S::Story,none)))==t.style,"a style clears what another turned on: "+n);
        check(!s.choices.groupScan,"no style turns on an unfinished option: "+n);
        // saved and read back it is the same style
        std::string ini;for(auto& kv:launcher::groupChoicesPairs(s.choices))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
        ad::Set back{launcher::groupChoicesFromIni(ini),s.quickChat};
        check(ad::styleOf(back)==t.style,"a style survives the settings file: "+n);
        // the mod takes the configuration, on a server with and without a notice token
        for(bool token:{true,false}){
            launcher::Session x;x.group=launcher::Group::Host;x.server="100.70.1.2";x.playerId=77;x.noticeToken=token?"Ab12cd34":"";
            x.choices=s.choices;x.quickChat=s.quickChat;
            std::string why;try{mod::parseConfig(launcher::config(x));}catch(const std::exception& e){why=e.what();}
            check(why.empty(),"the mod accepts the style "+n+(token?" with":" without")+" a notice token: "+why);
        }
    }
    check(ad::styleOf(none)==S::Own,"everything off is Own pace");
    {   auto s=ad::apply(S::Story,none);
        check(s.choices.storyFinish=="each"&&s.choices.storyEarly=="ask"
              &&s.choices.cutsceneSkip=="majority"&&s.choices.enemyPositions&&s.choices.enemyAuthority&&s.choices.storyBosses&&s.quickChat&&s.choices.groupLoad&&s.choices.groupMaterials&&s.choices.groupSigns&&s.choices.groupSignals,"what Story with friends sets");
        check(ad::differences(s).empty(),"the recommended style differs in nothing");
        s.choices.storyEarly="allow";
        check(ad::styleOf(s)==S::Custom,"one change is Custom");
        auto d=ad::differences(s);check(d.size()==1&&d[0]=="Finishing early: As the game allows (recommended: Only when everyone with the order agrees)","the difference in words: "+(d.empty()?std::string():d[0]));
        auto same=ad::apply(S::Custom,s);check(same.choices.storyEarly=="allow","Custom changes nothing");
        auto t=ad::apply(S::Together,none);check(t.choices.storyFinish=="together"&&t.choices.storyEarly=="all"&&t.choices.cutsceneSkip=="all","what Stay together sets");
    }
    {   // owner, 2026-12-04: hand-over and loading are part of Story with friends and Stay together; Own pace has no loading;
        // owner, 2026-12-04: every new feature is on by default and in Story with friends; Own pace is the light preset;
        // what is in development and what is unfinished is off in every style
        check(ad::apply(S::Together,none).choices.groupLoad&&!ad::apply(S::Own,none).choices.groupLoad,"loading is in Story and Together, not in Own pace");
        for(auto st:{S::Story,S::Together}){
            auto all=ad::apply(st,none);
            check(all.choices.groupSignals&&all.choices.groupShout&&all.choices.groupRescue&&all.choices.lostCargoNotices&&all.choices.groupLoad&&all.choices.storyBosses&&all.choices.spectate&&all.choices.groupRoster
                  &&all.choices.groupZiplines&&all.choices.groupVoidouts&&all.choices.groupWear&&all.choices.groupBoard&&all.choices.groupFootpaths&&all.choices.groupMarkers&&all.choices.gestures&&all.choices.riderPose&&all.choices.vehiclePush&&all.choices.parkedVehicles&&all.choices.groupPullFree&&all.choices.groupCarry&&all.quickChat,"Story and Together turn on every new story co-op feature");
            check(!all.choices.groupReplays&&!all.choices.groupBossReplays&&!all.choices.fightHandoff&&!all.choices.hostFights&&!all.choices.joinFights&&!all.choices.groupScan,"and leave the modes in development and the unfinished off");
        }
        {auto own=ad::apply(S::Own,ad::Set{});
         check(!own.choices.groupSignals&&!own.choices.storyBosses&&!own.choices.spectate&&!own.choices.gestures&&!own.quickChat&&own.choices.groupMaterials&&own.choices.groupSigns,"Own pace keeps the new features off");}
        {launcher::GroupChoices d;ad::Set def{d,true};
         check(d.spectate&&d.storyBosses&&d.groupSignals&&d.groupShout&&d.groupRoster&&d.groupZiplines&&!d.groupScan&&!d.groupReplays&&!d.fightHandoff,"the defaults of GroupChoices are everything new on");}
        for(auto& t:ad::styles())for(auto m:t.means)check(std::string(m).find("waits at your destination")==std::string::npos,"no pre-ledger wording in a style");
        check(!ad::setting("share_story_cases"),"split story cargo is not a setting: it is always on");
    }
    {   // keys, distances and the vote's seconds are the player's own
        ad::Set s;s.choices.routeKey=0x77;s.choices.bodyDetail=75;s.choices.cutsceneVote=45;
        for(auto& t:ad::styles()){auto r=ad::apply(t.style,s);check(r.choices.routeKey==0x77&&r.choices.bodyDetail==75&&r.choices.cutsceneVote==45,"a style leaves keys, distances and seconds alone");}
    }
    // every group choice that is not a key or a number has an entry, with a consequence for each value
    std::set<std::string> keys{"quick_chat"},own{"cutscene_vote_seconds","cutscene_window_seconds","body_detail_metres","body_hide_metres","route_record_key","job_board_key","hostile_key","handover_key","strandbox_key","defaults_version"},seen;
    for(auto& kv:launcher::groupChoicesPairs(launcher::GroupChoices{}))if(!own.count(kv.first))keys.insert(kv.first);
    for(auto& x:ad::settings()){
        check(seen.insert(x.key).second&&keys.count(x.key),"one entry per choice, and only for a choice: "+x.key);
        auto o=launcher::optiontext::forIni(x.key);check(o&&x.label==o->label,"the same name as in the help: "+x.key+" / "+x.label);
        std::set<std::string> values;
        for(auto& v:x.values){
            check(values.insert(v.value).second&&!v.label.empty(),"a value once, with its words: "+x.key);
            check(v.effect.size()>=12&&v.effect.size()<=230&&v.effect.back()=='.',"a consequence in whole sentences: "+x.key+"="+v.value);
            check(v.effect.find('_')==std::string::npos&&v.effect.find(" he ")==std::string::npos&&v.effect.find("untested")==std::string::npos&&v.effect.find("not tried")==std::string::npos,"plain words, no test label: "+x.key);
        }
        check(x.recommended.empty()||values.count(x.recommended),"the recommended value is one of them: "+x.key);
        check(x.recommended.empty()||ad::valueOf(ad::apply(S::Story,none),x.key)==x.recommended,"the recommended value is what the recommended style sets: "+x.key);
        check(!x.recommended.empty()||ad::valueOf(ad::apply(S::Story,none),x.key)=="0","what is not recommended is off in the recommended style: "+x.key);
        check(values.count(ad::valueOf(none,x.key)),"the value before any choice is one of them: "+x.key);
        check(!ad::effect(none,x.key).empty(),"the present value has a consequence: "+x.key);
        if(!x.recommended.empty()){int marks=0;for(auto& v:x.values)marks+=ad::listLabel(x,v).find("(recommended)")!=std::string::npos;check(marks==1,"one value is marked: "+x.key);}
    }
    for(auto& k:keys)check(seen.count(k),"a choice without a consequence: "+k);
    check(ad::switchEffect(none,"group_roster").find("Off: ")==0&&ad::switchEffect(none,"group_roster").find("\nOn: Hold O")!=std::string::npos,"an off switch says what on would do");
    {ad::Set on;on.choices.groupRoster=true;check(ad::switchEffect(on,"group_roster")==ad::effect(on,"group_roster"),"an on switch says what it does");}
    check(!ad::setting("no_such")&&ad::effect(none,"no_such").empty(),"an unknown key has none");
    // ---- the host's choices for everyone who joins
    for(auto& t:ad::styles()){
        auto host=ad::apply(t.style,none);auto r=ad::rule(host);
        check(r.find('+')==std::string::npos&&ad::ruleWords(r)==t.label,"a style is its name in the rule: "+r);
        auto guest=ad::follow(r,none);
        for(auto& x:ad::settings())check(ad::valueOf(guest,x.key)==ad::valueOf(ad::shared(x.key)?host:none,x.key),"a joiner takes what is shared and keeps what is theirs: "+r+" "+x.key);
    }
    {   ad::Set host=ad::apply(S::Together,none);host.choices.storyBosses=false;host.choices.storyFinish="host";host.quickChat=true;
        auto r=ad::rule(host);check(r=="together+story_finish=host+group_bosses=0","the host's own changes, never quick chat: "+r);
        check(ad::ruleWords(r)=="Stay together, with the host's own changes","the words of a changed style");
        ad::Set me;me.choices.gestures=true;me.choices.routeKey=0x77;me.choices.bodyDetail=75;me.choices.cutsceneVote=45;
        auto g=ad::follow(r,me);check(g.choices.storyFinish=="host"&&!g.choices.storyBosses&&g.choices.storyEarly=="all"&&g.choices.gestures&&!g.quickChat,"a joiner follows");
        check(g.choices.routeKey==0x77&&g.choices.bodyDetail==75&&g.choices.cutsceneVote==45,"keys, distances and seconds stay the joiner's");}
    for(auto bad:{"","players","Story","nonsense+group_bosses=1","+group_bosses=1"}){ad::Set me;me.choices.storyBosses=false;auto g=ad::follow(bad,me);check(ad::styleOf(g)==ad::styleOf(me)&&!g.choices.storyBosses&&ad::ruleWords(bad).empty(),std::string("not a rule: nothing changes: ")+bad);}
    {auto g=ad::follow("story+test_mode=1+quick_chat=1+group_bosses=yes+future_thing=1+group_bosses",none);check(!g.quickChat&&g.choices.storyBosses&&g.choices.storyEarly=="ask","only known shared settings with known values");}
    {   // the longest rule: every mix of shared settings fits what the server takes
        size_t longest=0;unsigned seed=7;
        for(int i=0;i<4000;++i){
            ad::Set s;std::string ini;
            for(auto& x:ad::settings()){seed=seed*1103515245u+12345u;auto v=x.values[(seed>>16)%x.values.size()].value;if(x.key=="quick_chat")s.quickChat=v=="1";else ini=launcher::strand::iniSet(ini,"launcher",x.key,v);}
            s.choices=launcher::groupChoicesFromIni(ini);auto r=ad::rule(s);longest=std::max(longest,r.size());
            auto g=ad::follow(r,none);for(auto& x:ad::settings())if(ad::shared(x.key)&&ad::valueOf(g,x.key)!=ad::valueOf(s,x.key)){check(false,"a mix travels whole: "+r+" "+x.key);i=4000;break;}
        }
        check(longest<=ad::MaxRule,"the longest rule fits: "+std::to_string(longest));
        std::printf("advice: longest rule %zu characters\n",longest);}
    // only a launcher that was never started begins with the recommended style
    check(ad::fresh("")&&ad::fresh("[launcher]\ngame=C:\\x\n"),"a new launcher is fresh");
    check(!ad::fresh("[launcher]\nplayer_id=12\n")&&!ad::fresh("[launcher]\nstory_finish=each\n"),"a launcher with a player number or saved choices is not");
    if(failures){std::printf("%d failures\n",failures);return 1;}
    std::printf("advice: %zu settings, %zu styles\n",ad::settings().size(),ad::styles().size());
    return 0;
}
