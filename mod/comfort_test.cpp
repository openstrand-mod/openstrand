// The file of the comfort switches (comfort.h): what is on it is on, everything else refuses the whole file.
#include "comfort.h"
#define TEST_LABEL "comfort"
#include "../common/test_support.h"
#include <cstdio>
#include <string>
using namespace mod;
static bool refused(const std::string& text,const std::string& why=""){
    try{comfort::parse(text);}catch(const std::exception& e){return why.empty()||std::string(e.what()).find(why)!=std::string::npos;}
    return false;}
int main() {
    {const auto none=comfort::parse("{}");CHECK(!none.any()&&comfort::text(none)=="{}\n"&&comfort::words(none).empty());}
    comfort::Settings all;all.btCamera=all.tips=all.results=all.loadingWait=true;all.scenes=flow::Scenes::All;all.labels=cargolabels::Show::None;
    const auto back=comfort::parse(comfort::text(all));
    CHECK(back.btCamera&&back.tips&&back.results&&back.loadingWait&&back.scenes==flow::Scenes::All&&back.labels==cargolabels::Show::None&&back.any());
    // Each alone is said and read back, and turns nothing else on.
    for(auto* key:comfort::Keys){const std::string k=key,v=k=="skip_scenes"?"\"repeated\"":k=="cargo_labels"?"\"few\"":"true";
        const auto one=comfort::parse("{\""+k+"\":"+v+"}");check_msg(one.any()&&comfort::text(one)=="{\""+k+"\":"+v+"}\n"&&comfort::words(one).find(',')==std::string::npos,k);}
    // Any other key of the mod, a made-up one, a key twice, another type, another value: the whole file is refused.
    for(auto* key:{"jobs","strandbox","online_server","server","relay","puppet_probe","game_thread","virtual_pad","skip_logos","group_enemies","overlay","nothing"})
        check_msg(refused("{\"skip_results\":true,\""+std::string(key)+"\":true}","no comfort switch"),key);
    CHECK(refused("{\"skip_results\":true,\"skip_results\":false}"));
    CHECK(refused("{\"skip_results\":1}","true or false")&&refused("{\"skip_results\":\"true\"}")&&refused("{\"skip_scenes\":true}")&&refused("{\"skip_scenes\":\"some\"}")&&refused("{\"cargo_labels\":\"most\"}"));
    CHECK(refused("")&&refused("[]")&&refused("true")&&refused("{\"skip_results\":true")&&refused("{} {}")&&refused("{\"skip_results\":true}"+std::string(2000,' ')));
    std::puts("comfort: only the comfort switches, or the file is refused");return failures?1:0;
}
