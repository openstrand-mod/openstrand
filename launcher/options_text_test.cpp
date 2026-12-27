// Game-free check of the launcher's option text (options_text.h): every control of the launcher window and every key of
// launcher.ini has a plain explanation, and the explanations follow docs/STYLE.md. It reads main.cpp as text for the
// controls (`control(page,Identifier,L"BUTTON"...)`) and the launcher.ini keys, and asks the portable code for the keys
// it writes (updates, voice, the public list, the job queue, the challenge, the group choices).
// usage: options-text-test main.cpp
#include "options_text.h"
#include "advice.h"
#include "challenges.h"
#include "group_features.h"
#include "jobs.h"
#include "playflow.h"
#include "publiclist.h"
#include "settings.h"
#include "update.h"
#include "voice_client.h"
#include "../common/characters.h"
#include <cstdio>
#include <fstream>
#include <cctype>
#include <iterator>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include "../common/test_support.h"

namespace {
std::string readFile(const char* path){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});}
std::set<std::string> matches(const std::string& text,const std::regex& re,size_t group=1){
    std::set<std::string> out;
    for(std::sregex_iterator it(text.begin(),text.end(),re),end;it!=end;++it)out.insert((*it)[group].str());
    return out;
}
bool jargon(const std::string& s){
    if(s.find('_')!=std::string::npos)return true;   // an internal key name
    for(auto w:{"launcher.ini","mod.json","config","DSR1","DSJ1","DSG-","RVA","UDP","TCP","HTTP","JSON"})if(s.find(w)!=std::string::npos)return true;
    return false;
}
bool endsWithSentence(const std::string& s){return !s.empty()&&(s.back()=='.'||s.back()=='!'||s.back()=='?');}
}

int main(int argc,char** argv){
    namespace op=launcher::optiontext;
    std::string main_=argc>1?readFile(argv[1]):std::string();
    check_msg(main_.size()>10000,"main.cpp is read (give its path as the argument)");

    // ---- the entries themselves
    std::set<std::string> controls,inis;
    for(auto& o:op::all()){
        std::string name=std::string(o.control)+"/"+o.ini;
        check_msg(*o.control||*o.ini,"an entry names a control or a launcher.ini key: "+std::string(o.label));
        check_msg(*o.label&&*o.what,"an entry has a label and a text: "+name);
        check_msg(std::string(o.label).size()<=40,"label short enough for a tooltip title: "+name);
        check_msg(endsWithSentence(o.what),"the text is whole sentences: "+name);
        check_msg(!jargon(o.label)&&!jargon(o.what),"no internal names or jargon: "+name);
        auto h=op::help(o);
        check_msg(h.size()<=op::MaxHelp,"help fits the help line ("+std::to_string(h.size())+" characters): "+name);
        const auto tag=op::badge(o);
        check_msg(h.find(o.what)!=std::string::npos&&(tag.empty()||o.status==op::Status::Unfinished?h.find(o.what)==0:h.find("["+tag+"] "+o.what)==0),"help has what the option does, after its tag in brackets: "+name);
        check_msg(h.find("Takes effect")!=std::string::npos||h.find("Applies only")!=std::string::npos||h.find("Happens when")!=std::string::npos,"help says when it applies: "+name);
        check_msg(h.find("Affects only you")!=std::string::npos||h.find("Everyone in the group")!=std::string::npos||h.find("The host decides")!=std::string::npos,"help says who it affects: "+name);
        // Every option has a status, and the player sees it (owner, 2026-12-04): New (a story co-op feature to test), In development (not ready for testing), Unfinished (a part missing), or finished and untagged.
        check_msg(tag.empty()==(o.status==op::Status::Plain),"a tag exactly when the option is not finished: "+name);
        check_msg(o.status!=op::Status::New||tag=="New \xe2\x80\x94 please test","the tag of a new option: "+name);
        check_msg(o.status!=op::Status::InDevelopment||tag=="In development \xe2\x80\x94 not ready for testing","the tag of an option in development: "+name);
        check_msg((o.status==op::Status::Unfinished)==(h.find("Unfinished: ")!=std::string::npos),"help says Unfinished exactly when it is: "+name);
        check_msg(o.status!=op::Status::Unfinished||(*o.missing&&std::string(o.missing).size()>=20&&h.find(std::string("Unfinished: ")+o.missing+".")!=std::string::npos),"an unfinished option says what is missing: "+name);
        check_msg(o.status==op::Status::Unfinished||!*o.missing,"only an unfinished option has a missing part: "+name);
        {std::string low=std::string(o.what)+" "+o.label;for(auto& ch:low)ch=char(std::tolower(static_cast<unsigned char>(ch)));
         for(auto w:{"experimental","in development","not yet tried","not tried","tried with","worked in a test","may still fail"})check_msg(low.find(w)==std::string::npos,std::string("the status is in the tag, not in the words (")+w+"): "+name);}
        check_msg((o.who==op::Who::Group)==(h.find("must choose the same")!=std::string::npos),"help says the group must agree exactly when it must: "+name);
        if(*o.control)check_msg(controls.insert(o.control).second,"one entry per control: "+name);
        if(*o.ini)check_msg(inis.insert(o.ini).second,"one entry per launcher.ini key: "+name);
    }
    check_msg(op::all().size()>=100,"the table has its entries");
    check_msg(op::forControl("Port")&&op::forIni(op::forControl("Port")->ini)==op::forControl("Port"),"a control and its key find the same entry");
    check_msg(!op::forControl("NoSuchControl")&&!op::forControl("")&&!op::forIni("no_such_key")&&!op::forIni(""),"an unknown name finds nothing");
    check_msg(op::helpLine("NoSuchControl").empty()&&op::helpLine("Name").find(std::string(op::forControl("Name")->label)+": ")==0,"the help line is the label, then the help");

    // ---- every control of the window
    auto found=matches(main_,std::regex(R"re(\bcontrol\(\w+,(\w+),L"(?:BUTTON|EDIT|COMBOBOX|LISTBOX)")re"));
    for(auto& c:matches(main_,std::regex(R"re(\bpopupControl\(h,(Pt\w+),L"(?:BUTTON|EDIT|COMBOBOX|LISTBOX)")re")))found.insert(c);   // the Playthroughs window's controls
    check_msg(found.size()>=80,"the controls of main.cpp are found ("+std::to_string(found.size())+")");
    for(auto& c:found)check_msg(controls.count(c)>0,"control without an explanation: "+c);
    for(auto& c:controls)check_msg(found.count(c)>0,"explanation for a control that does not exist: "+c);

    // ---- every launcher.ini key
    std::set<std::string> keys;
    {   // settings.h: the pairs the launcher writes for its own values; main.cpp: every key it reads
        for(auto& kv:launcher::settings::pairs(launcher::settings::Values{},"",""))keys.insert(kv.first);
        for(auto& k:matches(main_,std::regex(R"re(L"launcher",L"([a-z_]+)")re")))keys.insert(k);
        for(auto& k:matches(main_,std::regex(R"re((?:read|settingNumber)\(L"([a-z_]+)")re")))keys.insert(k);
    }
    check_msg(keys.size()>=15,"the launcher.ini keys of main.cpp are found ("+std::to_string(keys.size())+")");
    auto add=[&](const std::vector<std::pair<std::string,std::string>>& pairs){for(auto& kv:pairs)keys.insert(kv.first);};
    add(launcher::update::settingsPairs(launcher::update::Settings{}));
    add(ds::voice::settingsPairs(ds::voice::Settings{}));
    add(launcher::publiclist::settingPairs("http://127.0.0.1:1"));
    add(launcher::groupChoicesPairs(launcher::GroupChoices{}));
    keys.insert(launcher::advice::DefaultsKey);   // written by the one-time upgrade of the defaults (advice.h)
    add(launcher::playflow::hostPairs(launcher::playflow::HostSettings{}));
    {   // the job queue and the challenge write their own keys into the file's text
        auto ini=launcher::jobs::remember("",launcher::jobs::Queue{"p","s","m",""});
        ini=launcher::challenges::choose(ini,"");
        for(auto& k:matches(ini,std::regex(R"(\n?([a-z_]+)=)")))keys.insert(k);
    }
    for(auto& k:keys)check_msg(inis.count(k)>0,"launcher.ini key without an explanation: "+k);
    for(auto& k:inis)check_msg(keys.count(k)>0,"explanation for a launcher.ini key nothing writes or reads: "+k);

    // ---- the options added with the Group settings page
    for(auto key:{"cutscene_skip","cutscene_vote_seconds"}){   // built, the whole group must choose the same, no label
        auto o=op::forIni(key);
        check_msg(o&&o->who==op::Who::Group&&o->status!=op::Status::Unfinished,std::string("the cutscene choices are built and the group's: ")+key);
    }
    {auto o=op::forIni("cutscene_skip");check_msg(o&&std::string(o->what).find("F10")!=std::string::npos&&std::string(o->what).find("3 seconds")!=std::string::npos,"the skip help names the real key");}
    check_msg(!op::forControl("CutsceneTogether")&&!op::forIni("cutscene_together"),"the unwired cutscene wait is not offered");
    {auto o=op::forIni("cutscene_skip");check_msg(o&&std::string(o->what).find("The host may have set this")!=std::string::npos&&o->control==std::string("CutsceneSkip"),"the cutscene rule explains the host rule");}
    for(auto key:{"story_finish","story_lead","story_early_finish"}){
        auto o=op::forIni(key);
        check_msg(o&&std::string(o->what).find("The host may have set this.")!=std::string::npos,std::string("story choices explain the host rule: ")+key);
        check_msg(o&&o->who==op::Who::Group,std::string("the story choices say the whole group must agree: ")+key);
        check_msg(o&&o->status!=op::Status::Unfinished,std::string("the story choices are built, so not labelled: ")+key);
    }
    {auto o=op::forIni("story_early_finish");check_msg(o&&o->status==op::Status::New&&o->who==op::Who::Group&&o->control==std::string("StoryEarly")&&std::string(o->what).find("The host may have set this.")!=std::string::npos&&std::string(o->what).find("F10")!=std::string::npos,"the early finish names its key and the host rule, and has no label");}
    {auto o=op::forIni("story_finish");check_msg(o&&o->status==op::Status::New&&o->who==op::Who::Group,"the finish style affects the group");
     check_msg(o&&std::string(o->what).find("hand in")==std::string::npos&&std::string(o->what).find("not ready")==std::string::npos&&std::string(o->what).find("next start")==std::string::npos,"the hidden host hand-in is not offered in the text");}
    // Split story cargo is always on in group play (owner, 2026-12-04): it has no control, and no story choice says it needs one.
    check_msg(!op::forIni("share_story_cases")&&!op::forControl("StoryCases"),"split story cargo is not a choice");
    for(auto key:{"story_finish","story_lead","story_early_finish"}){auto o=op::forIni(key);check_msg(o&&std::string(o->what).find("Split story cargo")==std::string::npos,std::string("a story choice does not ask for a switch that is gone: ")+key);}
    for(auto key:{"cutscene_vote_seconds","cutscene_window_seconds"}){auto o=op::forIni(key);check_msg(o&&std::string(o->what).find("Does nothing while everyone skips alone.")!=std::string::npos,std::string("a vote setting says when it does nothing: ")+key);}
    {std::vector<std::string> order;for(auto& o:op::all())if(std::string(o.ini).rfind("story_",0)==0)order.push_back(o.ini);
     check_msg(order==std::vector<std::string>({"story_finish","story_lead","story_early_finish","story_dialogs","story_panel","story_catch_up","story_offer","story_take_gear"}),"the story choices are listed in the order the page shows them");}
    for(auto key:{"spectate","group_fights","group_bosses","group_enemy_authority"}){
        auto o=op::forIni(key);check_msg(o&&o->status!=op::Status::Unfinished,std::string("a built group option has no label: ")+key);}
    check_msg(op::forIni("group_fights")&&!op::forIni("host_fights")&&!op::forIni("join_fights")&&!op::forControl("FightsHost")&&!op::forControl("FightsJoin")&&std::string(op::forIni("group_fights")->control)=="FightsBox","one box for the fights: the mod's host_fights and join_fights have no launcher option of their own");
    check_msg(op::forIni("body_detail_metres")&&op::forIni("body_hide_metres"),"the far-character distances are explained");
    {   // My character and Show characters (character choice): personal, new, and the text says what the others see and what is offered
        auto o=op::forIni("my_character");
        check_msg(o&&o->who==op::Who::Me&&o->status==op::Status::New&&o->control==std::string("MyCharacter"),"My character is a personal new option");
        check_msg(o&&std::string(o->what).find("Others see you as this character, and with See myself as my character on, so do you.")==0&&std::string(o->what).find("are not offered, and a server may allow only some")!=std::string::npos,"My character says what the others see and that only Sam is offered");
        auto t=op::forIni("show_characters");
        check_msg(t&&t->who==op::Who::Me&&t->status==op::Status::New&&t->control==std::string("ShowCharacters"),"Show characters is a personal new option");
        // A naked body is chosen on purpose (testers took one for a fault, 2026-12-15): both texts name every offered body
        // whose label says naked, by its character's name.
        unsigned naked=0;
        for(std::size_t i=0;i<characters::count();++i){const auto& b=characters::at(i);std::string label=b.label;
            if(label.find("(naked)")==std::string::npos||!characters::isOffered(b.id))continue;
            ++naked;const std::string who=label.substr(0,label.find(' '));
            check_msg(o&&std::string(o->what).find("naked on purpose")!=std::string::npos&&std::string(o->what).find(who)!=std::string::npos,"My character names the naked body of "+who);
            check_msg(t&&std::string(t->what).find("naked body on purpose")!=std::string::npos&&std::string(t->what).find(who)!=std::string::npos,"Show characters names the naked body of "+who);}
        check_msg(naked==3,"three naked bodies are offered (Sam, Fragile, Cliff): the texts name them");
        auto v=op::forIni("self_character");
        check_msg(v&&v->who==op::Who::Me&&v->status==op::Status::New&&v->control==std::string("SelfCharacter")&&std::string(v->what).find("private room")!=std::string::npos,"See myself as my character is a personal new option that says where Sam comes back");
    }

    // ---- the Play page's host choices and the Playthroughs window
    for(auto c:{"LegacyLobby","YourColour","OthersDeath","NewGroupFeatures","TestModeBox","EnemyPos","FightHandoff"})check_msg(!op::forControl(c),std::string("a removed control has no entry: ")+c);
    for(auto k:{"your_colour","others_death_pose","new_group_features","test_mode","fight_handoff","show_advanced"})check_msg(!op::forIni(k),std::string("a removed key has no entry: ")+k);
    for(auto c:{"Rows","Leave","Ready","HostSave","HostLegacy","Lan","Tailscale","Privacy","World"})check_msg(!op::forControl(c),std::string("the retired two-player lobby has no entry: ")+c);
    for(auto k:{"lan","tailscale","privacy","world","legacy_lobby"})check_msg(!op::forIni(k),std::string("a retired lobby key has no entry: ")+k);
    for(auto c:{"HostShared","HostOwn","PlayChange","PtList","PtStart","PtNew","PtUse","PtUndo","BuildReceived","OthersDrawn"}){auto o=op::forControl(c);check_msg(o&&o->status==op::Status::Plain,std::string("a finished option has no tag: ")+c);}
    // owner, 2026-12-04: the testing focus is story co-op; every other new mode is in development
    for(auto c:{"StoryFinish","StoryLead","StoryEarly","CutsceneSkip","CutsceneVote","StoryBosses","EnemyAuth","GroupLoad","HandoverKey","GroupRoster","RiderPose","GroupSignals","GroupRescue","GroupMaterials","GroupSigns","LostCargoNotices","StoryPanel","CaseMarkers"}){auto o=op::forControl(c);check_msg(o&&o->status==op::Status::New,std::string("a story co-op feature to test: ")+c);}
    for(auto c:{"ChRecorded","ChRun","PublishJobs","StrandboxKey","HostileKey","BoardKey","GroupReplays","PubOther","Strand","Owner"}){auto o=op::forControl(c);check_msg(o&&o->status==op::Status::InDevelopment,std::string("a mode that is not ready: ")+c);}
    check_msg(!op::forIni("group"),"the earlier group server key is not an option any more (playflow migrates it)");
    for(auto c:{"HostShared","HostOwn"}){auto o=op::forControl(c);check_msg(o&&o->who==op::Who::Host&&op::help(*o).find("The host decides")!=std::string::npos,std::string("a host choice shows that the host decides: ")+c);}
    {auto o=op::forControl("HostShared");check_msg(o&&o->status==op::Status::Plain&&std::string(o->ini)=="host_story","the shared story is finished (released in 0.3.0)");}
    for(auto c:{"PlayChange","PtList","PtStart","PtName","PtNew","PtRename","PtUse","PtUndo","PtRemove"}){auto o=op::forControl(c);check_msg(o&&o->status!=op::Status::Unfinished,std::string("a playthrough control is built: ")+c);}
    {auto o=op::forControl("PtStart");check_msg(o&&std::string(o->what).find("the host decides")!=std::string::npos,"the start choice says that a server's host can decide");}
    // ---- the built features that had no control (group_features.h extras()), and the key choices
    {
        std::set<std::string> listed;
        for(auto& e:launcher::extras()){
            auto o=op::forIni(e.key);listed.insert(e.key);
            check_msg(o&&*o->control,std::string("a built feature has a control: ")+e.key);
            check_msg(o&&o->who!=op::Who::Host,std::string("a group feature is not the host's choice: ")+e.key);
            check_msg(o&&(o->when==op::When::NextGame),std::string("a group feature applies the next game start: ")+e.key);
            // a feature that needs another choice, the server or other players shown says so in its own text
            if(o)check_msg(std::string(o->what).find("Needs")!=std::string::npos||std::string(o->what).find("must allow")!=std::string::npos||std::string(o->what).find("Group play only")!=std::string::npos,std::string("it says what it needs: ")+e.key);
        }
        check_msg(listed.size()==38,"thirty-eight group features have a box, not "+std::to_string(listed.size()));
        auto load=op::forIni("group_load");check_msg(load&&std::string(load->what).find("keeps the cases")!=std::string::npos,"load needs the server that keeps the cases, and says so");
        auto br=op::forIni("group_replays");check_msg(br&&std::string(br->what).find("Story bosses together")!=std::string::npos&&!op::forIni("group_boss_replays")&&!op::forControl("BossReplays"),"one box for Boss Battle replays together: it says what the story bosses add, and the boss on demand has no box of its own");
        auto zip=op::forIni("group_ziplines");check_msg(zip&&std::string(zip->what).find("Build other players")!=std::string::npos,"ziplines need the received structures, and say so");
        for(auto key:{"route_record_key","job_board_key","hostile_key","handover_key","strandbox_key"}){auto o=op::forIni(key);check_msg(o&&*o->control&&o->who==op::Who::Me,std::string("a key choice: ")+key);}
        {auto o=op::forIni("job_board_key");check_msg(o&&std::string(o->what).find("Needs jobs")!=std::string::npos,"the job board key says it needs jobs");}
        {auto o=op::forIni("handover_key");check_msg(o&&std::string(o->what).find("H is the default")!=std::string::npos&&std::string(o->what).find("carries")!=std::string::npos&&std::string(o->what).find("hands over")!=std::string::npos&&std::string(o->what).find("New group-play features")==std::string::npos,"the hand-over key names its default and says how it shares H with carrying");
         auto carry=op::forIni("group_carry");check_msg(carry&&std::string(carry->what).find("hands over")!=std::string::npos,"the carry box says how it shares H with the hand-over");}
        {auto o=op::forIni("strandbox_key");check_msg(o&&std::string(o->what).find("F6 is the default")!=std::string::npos&&std::string(o->what).find("Publish jobs from Strandbox")!=std::string::npos&&std::string(o->what).find("Off keeps F7 only")!=std::string::npos,"the Strandbox key names its default, what it needs and what off does");}
        {auto o=op::forIni("route_record_key");check_msg(o&&std::string(o->what).find("hand-over key")!=std::string::npos,"the route key says the hand-over key cannot be used");}
        {auto o=op::forIni("hostile_key");check_msg(o&&std::string(o->what).find("hostile")!=std::string::npos,"the shove key says it needs a hostile job");}
        // what is unfinished, from the code and docs/status/features.toml (the Odradek reveal is not made; the colour is not drawn)
        std::set<std::string> unfinished;
        for(auto& o:op::all())if(o.status==op::Status::Unfinished)unfinished.insert(*o.ini?o.ini:o.control);
        check_msg(unfinished==std::set<std::string>({"group_scan"}),"the unfinished options are exactly the ones the code says (the Odradek reveal is not shown)");
        // keys the mod does not read at all are not offered
        for(auto key:{"cutscene_together","share_story_orders"})check_msg(!op::forIni(key),std::string("an option the mod does not act on is not offered: ")+key);
    }
    for(auto& o:op::all()){std::string l=std::string(o.what)+" "+o.label;for(auto& ch:l)ch=char(std::tolower(static_cast<unsigned char>(ch)));
        for(auto w:{"checkpoint","fingerprint","opaque"})check_msg(l.find(w)==std::string::npos,std::string("a word the style keeps out: ")+w+" in "+o.label);}

    if(failures){std::printf("%d failures\n",failures);return 1;}
    std::printf("options text: %zu entries, %zu controls, %zu launcher.ini keys\n",op::all().size(),found.size(),keys.size());
    return 0;
}
