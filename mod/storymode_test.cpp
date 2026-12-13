// Whether the group plays one shared story (storymode.h): the launcher's word and the server's rule, each alone is not enough; and
// the config key the launcher's word comes from.
#include "storymode.h"
#include "storycases.h"
#include "../common/test_support.h"
using mod::storymode::Facts;
int main(){
    CHECK(mod::storymode::shared({true,true}));
    CHECK(!mod::storymode::shared({false,true}));    // a launcher that did not say it (own story, Own pace, a hand-written config)
    CHECK(!mod::storymode::shared({true,false}));    // the server shares no story orders
    CHECK(!mod::storymode::shared({false,false}));
    CHECK(!mod::storymode::shared(Facts{}));         // nothing known: not shared
    // the server's word is the story cases rule, as the mod reads it
    for(auto cases:{"off","on","players"})for(bool own:{false,true}){
        mod::storycases::Policy p;p.read(std::string("{\"format\":1,\"settings\":[{\"key\":\"story_cases\",\"value\":\"")+cases+"\"}]}",1000);
        const auto s=p.settings(own,true,1000);
        CHECK(mod::storymode::shared({true,s.sharing})==(std::string(cases)=="on"||(std::string(cases)=="players"&&own)));}
    return failures?1:0;
}
