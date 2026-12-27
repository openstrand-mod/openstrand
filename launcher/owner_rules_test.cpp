// The owner's rule words (owner_rules.h) against the server's own policy code: every rule of world/world.cpp setPolicy has a
// name and an explanation here, with the same allowed values or range, and nothing is described that the server does not have.
// Usage: owner-rules-test ../world/world.cpp ../world/world.h ../world/footpaths.h. MUTANT_OWNERRULES_* must fail here.
#include "owner_rules.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include "../common/test_support.h"
using namespace launcher::ownerrules;
#define SAY(...) do{std::fprintf(stderr,"owner rules oracle: " __VA_ARGS__);std::fputc('\n',stderr);++failures;}while(0)
static std::string slurp(const char* path){std::ifstream f(path,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}

int main(int argc,char** argv) {
    if(argc<4){std::fprintf(stderr,"usage: owner-rules-test world.cpp world.h footpaths.h\n");return 2;}
    auto world=slurp(argv[1]),header=slurp(argv[2])+slurp(argv[3]);
    CHECK(!world.empty()&&!header.empty());
    // The constants the server's ranges are written with.
    std::map<std::string,long long> constants;
    for(auto name:{"MaxObjectsPerPlayer","MaxAccounts","MaxNearCap","MaxDays"}) {
        std::smatch m;std::regex re(std::string(name)+"\\s*=\\s*(\\d+)");
        if(std::regex_search(header,m,re))constants[name]=std::stoll(m[1]);else SAY("the constant %s is not in the server's headers",name);
    }
    auto value=[&](std::string t)->long long{
        std::smatch m;
        if(std::regex_search(t,m,std::regex("(MaxObjectsPerPlayer|MaxAccounts|MaxNearCap|MaxDays)")))return constants[m[1]];
        return std::stoll(t);
    };
    // setPolicy: `if(key=="K")pick(p.f,{"a","b"});` and `if(key=="K")number(p.f,least,most);`
    std::regex rule("(?:if|else if)\\(key==\"(\\w+)\"\\)(pick|number)\\(p\\.\\w+,([^;]*)\\);");
    std::set<std::string> seen;
    for(auto it=std::sregex_iterator(world.begin(),world.end(),rule);it!=std::sregex_iterator();++it) {
        std::string key=(*it)[1],kind=(*it)[2],args=(*it)[3];
        seen.insert(key);
        // Retired with the case ledger: the server still reads and saves them (old world.json files, mods without the ledger) but the
        // owner is not offered them.
        if(key=="story_take_cases"||key=="story_last_case"||key=="story_delivered_cargo"){CHECK(!find(key));continue;}
        auto r=find(key);
        if(!r){SAY("the server's rule '%s' has no name and explanation",key.c_str());continue;}
        if(kind=="pick") {
            CHECK(r->kind==Kind::Choice);
            std::vector<std::string> server;
            std::regex quoted("\"(\\w+)\"");
            for(auto v=std::sregex_iterator(args.begin(),args.end(),quoted);v!=std::sregex_iterator();++v)server.push_back((*v)[1]);
            std::vector<std::string> ours;for(auto& c:r->choices)ours.push_back(c.value);
            // The server still accepts story_finish=host (lab, tests); the launcher hides it until the host hand-in is ready.
            if(key=="story_finish"){CHECK(!server.empty()&&server.back()=="host");server.pop_back();}
            if(server!=ours)SAY("'%s': the server allows a different set of values",key.c_str());
        } else {
            CHECK(r->kind==Kind::Number);
            std::string a=args;auto comma=a.find(',');
            long long least=value(a.substr(0,comma)),most=value(a.substr(comma+1));
            if(r->least!=least||r->most!=most)SAY("'%s': the server's range is %lld to %lld, the table's %lld to %lld",key.c_str(),least,most,r->least,r->most);
        }
    }
    if(world.find("else if(key==\"play_style\"){if(!validPlayStyle(value))")!=std::string::npos)seen.insert("play_style");   // rules that are text
    if(world.find("else if(key==\"characters\"){")!=std::string::npos){seen.insert("characters");if(!find("characters"))SAY("the server's rule 'characters' has no name and explanation");}
    CHECK(seen.size()>=40);
    for(auto& r:all())if(!seen.count(r.key))SAY("'%s' is described but the server has no such rule",r.key);
    // Every rule is explained in words.
    std::set<std::string> keys;
    for(auto& r:all()) {
        CHECK(keys.insert(r.key).second);
        CHECK(r.name[0]&&r.what[0]);
        CHECK(std::string(r.what).size()<=260);
        bool grouped=false;for(auto g:groups())grouped|=g==r.group;
        CHECK(grouped);
        if(r.kind==Kind::Choice) {
            CHECK(r.choices.size()>=2);
            std::set<std::string> values;
            for(auto& c:r.choices){CHECK(c.value[0]&&c.means[0]);CHECK(values.insert(c.value).second);CHECK(allowed(r.key,c.value));CHECK(valueWords(r.key,c.value)!=c.value);}
            CHECK(!allowed(r.key,"zz-not-a-value"));
        } else if(r.kind==Kind::Text) {
            if(std::string(r.key)=="characters"){
                CHECK(r.group==Group::Other&&valueWords("characters","all").find("offered")!=std::string::npos&&valueWords("characters","sam").find("Sam")!=std::string::npos);
                CHECK(valueWords("characters","recommended").find("recommended")!=std::string::npos&&valueWords("characters","sam,porter")=="only these: sam,porter");
                auto d=details("characters","all","","friends","all");
                for(auto form:{"all:","recommended:","sam:","a list of keys"})CHECK(d.find(form)!=std::string::npos);
                CHECK(d.find("everything")==std::string::npos);
                CHECK(allowed("characters","anything")&&details("characters","x","","friends","").find(r.name)!=std::string::npos);
                continue;}
            CHECK(std::string(r.key)=="play_style"&&valueWords(r.key,"players").find("own")!=std::string::npos&&valueWords(r.key,"together")=="the host's: Stay together");
            CHECK(details(r.key,"story","","friends","players").find("everything")!=std::string::npos);
        } else {
            CHECK(r.least<=r.most);CHECK(rangeText(r).find(std::to_string(r.most))!=std::string::npos);
            CHECK(allowed(r.key,std::to_string(r.least))&&allowed(r.key,std::to_string(r.most)));
            CHECK(!allowed(r.key,std::to_string(r.most+1))&&!allowed(r.key,"")&&!allowed(r.key,"-1")&&!allowed(r.key,"ten"));
        }
        CHECK(details(r.key,"x","","friends","").find(r.name)!=std::string::npos);
    }
    for(auto key:{"story_early_finish","story_cases","story_finish"}){
        auto r=find(key);CHECK(r&&r->group==Group::Story&&std::string(r->what).find("Story cargo: ")==0&&std::string(r->what).size()>40);
        CHECK(valueWords(key,"players").find("own")!=std::string::npos);
    }
    CHECK(!allowed("story_finish","host")&&allowed("story_finish","together")&&allowed("story_finish","each")&&std::string(find("story_finish")->what).find("hand in")==std::string::npos);   // the host's hand-in is not offered to a player running a server
    {auto r=find("story_lead");CHECK(r&&r->group==Group::Story&&std::string(r->what).find("Whether one player leads")==0);
     CHECK(valueWords("story_lead","players").find("own")!=std::string::npos&&valueWords("story_lead","each").find("nobody is refused")!=std::string::npos&&valueWords("story_lead","one").find("leads")!=std::string::npos);}
    {auto r=find("cutscene_skip");CHECK(r&&r->group==Group::Story&&std::string(r->what).find("same cutscene")!=std::string::npos);}
    {auto r=find("cutscene_watch");CHECK(r&&r->group==Group::Story&&std::string(r->what).find("friend starts")!=std::string::npos);}
    CHECK(valueWords("cutscene_watch","off").find("nobody is moved")!=std::string::npos&&valueWords("cutscene_watch","near").find("keep playing")!=std::string::npos);
    CHECK(valueWords("cutscene_skip","players").find("own")!=std::string::npos&&valueWords("cutscene_skip","host").find("host decides")!=std::string::npos);
    CHECK(valueWords("cutscene_skip","majority").find("more than half")!=std::string::npos&&valueWords("cutscene_skip","all").find("every player")!=std::string::npos);
    CHECK(valueWords("story_cases","on").find("without a local")!=std::string::npos);
    CHECK(find("story_save")&&find("story_save")->group==Group::Story&&valueWords("story_save","off").find("kept")!=std::string::npos);
    CHECK(find("group_story")&&find("group_story")->group==Group::Story&&valueWords("group_story","everyone").find("any player")!=std::string::npos&&valueWords("group_story","off").find("own save")!=std::string::npos);
    CHECK(find("story_start")&&find("story_start")->group==Group::Story&&valueWords("story_start","players").find("own")!=std::string::npos);
    CHECK(valueWords("story_cases","off").find("nobody")!=std::string::npos);
    for(auto g:groups())CHECK(std::string(groupName(g)).size()>3);
    // The owner's rule (2026-12-01): a built rule is not labelled, tried or not. Only what is unfinished says so, as "Unfinished: what is
    // missing". No word for how far a rule was tried appears in any text the owner reads.
    {
        auto words=[&](std::string where,std::string t){
            for(auto& ch:t)ch=char(std::tolower(static_cast<unsigned char>(ch)));
            for(auto w:{"experimental","in development","not yet tried","untested"})if(t.find(w)!=std::string::npos)SAY("no word for how far it was tried (%s) in %s",w,where.c_str());};
        for(auto& r:all()){
            words(r.key,std::string(r.name)+" "+r.what+" "+r.warning+" "+r.unit+" "+r.zero);
            for(auto& c:r.choices)words(std::string(r.key)+"="+c.value,c.means);
            words(std::string(r.key)+" (details)",details(r.key,"x","","friends",""));
        }
        for(auto p:{"friends","solo","public"})words(p,presetSentence(p));
        for(auto g:groups())words("group",groupName(g));
        CHECK(std::string(find("join")->what).find("Unfinished: ")!=std::string::npos);   // the one rule whose value is only recorded says so
    }
    // The words around the values.
    CHECK(valueWords("limit","0")=="0: no limit");
    CHECK(valueWords("limit","200")=="200 objects");
    CHECK(valueWords("join","invite").find("invitation")!=std::string::npos);
    CHECK(valueWords("never_heard_of","x")=="x");
    CHECK(valueShort("join","invite").find("invitation")!=std::string::npos&&valueShort("join","invite").find("invite")==std::string::npos);
    CHECK(valueShort("limit","200")=="200 objects"&&valueShort("nothing","7")=="7");
    CHECK(allowed("never_heard_of","anything"));                       // a newer server's rule is still editable
    auto d=details("rankings","on","The leaderboards rank you.","friends","off");
    CHECK(d.find("Warning:")!=std::string::npos&&d.find("crash")!=std::string::npos);   // the one rule with a known crash
    CHECK(d.find("friends preset has it as off: off")!=std::string::npos);
    CHECK(details("chat","on","","public","off").find("Warning")==std::string::npos);
    auto u=details("never_heard_of","7","","public","9");
    CHECK(u.find("no words for yet")!=std::string::npos&&u.find("9")!=std::string::npos);
    for(auto p:{"friends","solo","public"})CHECK(std::string(presetSentence(p)).size()>40);
    CHECK(std::string(presetSentence("other"))=="");
    if(failures){std::fprintf(stderr,"%d owner rules checks failed\n",failures);return 1;}
    std::puts("owner rules: every rule of the server has its words");
    return 0;
}
