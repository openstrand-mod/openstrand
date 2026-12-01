// Game-free check of the recommendations (advice.h): the styles set what they say, saved choices are never taken away, every
// group choice has a consequence for each of its values, and a style's configuration is one the mod accepts.
#include "advice.h"
#include "core.h"
#include "options_text.h"
#include "strand.h"
#include "../mod/config.h"
#include <cstdio>
#include <set>
#include <string>

namespace {
int failures=0;
void check(bool ok,const std::string& what){if(!ok){++failures;std::printf("FAIL: %s\n",what.c_str());}}
}
int main(){
    namespace ad=launcher::advice;using S=ad::Style;
    const ad::Set none;
    check(ad::styles().size()==4&&ad::styles().front().style==S::Story,"four styles, the recommended one first");
    for(auto& t:ad::styles()){
        std::string n=t.label;
        check(std::string(t.label).size()<=20&&*t.who&&!t.means.empty()&&*t.watch,"a style says who it is for, what it means and what to watch: "+n);
        auto s=ad::apply(t.style,none);
        check(ad::styleOf(s)==t.style,"a style is recognised: "+n);
        check(ad::styleOf(ad::apply(t.style,ad::apply(S::Everything,none)))==t.style,"a style clears what another turned on: "+n);
        check(!s.choices.groupScan&&!s.choices.othersDeathPose,"no style turns on an unfinished option: "+n);
        // saved and read back it is the same style
        std::string ini;for(auto& kv:launcher::groupChoicesPairs(s.choices))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
        ad::Set back{launcher::groupChoicesFromIni(ini),s.quickChat,s.newFeatures};
        check(ad::styleOf(back)==t.style,"a style survives the settings file: "+n);
        // the mod takes the configuration, on a server with and without a notice token
        for(bool token:{true,false}){
            launcher::Session x;x.group=launcher::Group::Host;x.server="100.70.1.2";x.playerId=77;x.noticeToken=token?"Ab12cd34":"";
            x.choices=s.choices;x.quickChat=s.quickChat;x.newGroupFeatures=s.newFeatures;
            std::string why;try{mod::parseConfig(launcher::config(x));}catch(const std::exception& e){why=e.what();}
            check(why.empty(),"the mod accepts the style "+n+(token?" with":" without")+" a notice token: "+why);
        }
    }
    check(ad::styleOf(none)==S::Own,"everything off is Own pace");
    {   auto s=ad::apply(S::Story,none);
        check(s.choices.storyCases&&s.choices.storyTake=="keep"&&s.choices.storyDelivered=="remove"&&s.choices.storyLast=="delivered"&&s.choices.storyFinish=="each"&&s.choices.storyEarly=="ask"
              &&s.choices.cutsceneSkip=="majority"&&s.choices.enemyPositions&&!s.choices.storyBosses&&!s.quickChat&&!s.newFeatures,"what Story with friends sets");
        check(ad::differences(s).empty(),"the recommended style differs in nothing");
        s.choices.storyEarly="allow";
        check(ad::styleOf(s)==S::Custom,"one change is Custom");
        auto d=ad::differences(s);check(d.size()==1&&d[0]=="Finishing early: As the game allows (recommended: Only when everyone with the order agrees)","the difference in words: "+(d.empty()?std::string():d[0]));
        auto same=ad::apply(S::Custom,s);check(same.choices.storyEarly=="allow","Custom changes nothing");
        auto t=ad::apply(S::Together,none);check(t.choices.storyFinish=="together"&&t.choices.storyEarly=="all"&&t.choices.cutsceneSkip=="all","what Stay together sets");
    }
    {   // keys, distances and the vote's seconds are the player's own
        ad::Set s;s.choices.routeKey=0x77;s.choices.bodyDetail=75;s.choices.cutsceneVote=45;
        for(auto& t:ad::styles()){auto r=ad::apply(t.style,s);check(r.choices.routeKey==0x77&&r.choices.bodyDetail==75&&r.choices.cutsceneVote==45,"a style leaves keys, distances and seconds alone");}
    }
    // every group choice that is not a key or a number has an entry, with a consequence for each value
    std::set<std::string> keys{"quick_chat","new_group_features"},own{"cutscene_vote_seconds","cutscene_window_seconds","body_detail_metres","body_hide_metres","route_record_key","job_board_key","hostile_key","handover_key","strandbox_key"},seen;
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
    // only a launcher that was never started begins with the recommended style
    check(ad::fresh("")&&ad::fresh("[launcher]\ngame=C:\\x\n"),"a new launcher is fresh");
    check(!ad::fresh("[launcher]\nplayer_id=12\n")&&!ad::fresh("[launcher]\nshare_story_cases=0\n"),"a launcher with a player number or saved choices is not");
    if(failures){std::printf("%d failures\n",failures);return 1;}
    std::printf("advice: %zu settings, %zu styles\n",ad::settings().size(),ad::styles().size());
    return 0;
}
