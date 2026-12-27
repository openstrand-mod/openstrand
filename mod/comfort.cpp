#include "comfort.h"
#include "../common/json.h"
#include <set>
#include <stdexcept>
namespace mod::comfort {
Settings parse(const std::string& text) {
    if(text.empty()||text.size()>FileMax)throw std::runtime_error("comfort.json: empty or too large");
    const auto file=json::parse(text);
    if(!file.isObject())throw std::runtime_error("comfort.json: not an object");
    Settings s;std::set<std::string> seen;
    for(auto& [key,value]:file.members()){
#ifndef MUTANT_COMFORT_TWICE
        if(!seen.insert(key).second)throw std::runtime_error("comfort.json: "+key+" is there twice");
#endif
        const auto yes=[&]{
#ifndef MUTANT_COMFORT_TYPE
            if(value.kind()!=json::Value::Bool)throw std::runtime_error("comfort.json: "+key+" is true or false");
#endif
            return value.boolean();};
        if(key=="skip_bt_camera")s.btCamera=yes();
        else if(key=="hide_tips")s.tips=yes();
        else if(key=="skip_results")s.results=yes();
        else if(key=="skip_loading_wait")s.loadingWait=yes();
        else if(key=="skip_scenes"){const auto v=flow::scenesOf(value.string());if(!v)throw std::runtime_error("comfort.json: skip_scenes is off, repeated or all");s.scenes=*v;}
        else if(key=="cargo_labels"){const auto v=cargolabels::showOf(value.string());if(!v)throw std::runtime_error("comfort.json: cargo_labels is all, few or none");s.labels=*v;}
#ifndef MUTANT_COMFORT_OTHER_KEYS
        else throw std::runtime_error("comfort.json: "+key+" is no comfort switch");
#endif
    }
    return s;
}
std::string text(const Settings& s) {
    auto o=json::Value::object();
    if(s.btCamera)o.set("skip_bt_camera",true);
    if(s.tips)o.set("hide_tips",true);
    if(s.results)o.set("skip_results",true);
    if(s.loadingWait)o.set("skip_loading_wait",true);
    if(s.scenes!=flow::Scenes::Off)o.set("skip_scenes",std::string(flow::scenesName(s.scenes)));
    if(s.labels!=cargolabels::Show::All)o.set("cargo_labels",s.labels==cargolabels::Show::None?"none":"few");
    return o.dump()+"\n";
}
std::string words(const Settings& s) {
    std::string out;const auto add=[&](bool on,const char* what){if(on)out+=(out.empty()?"":", ")+std::string(what);};
    add(s.btCamera,"no camera swing at BTs");add(s.tips,"no tip cards");add(s.results,"pages after a delivery go by");add(s.loadingWait,"loading screens close");
    add(s.scenes==flow::Scenes::Repeated,"repeated scenes skipped");add(s.scenes==flow::Scenes::All,"every scene skipped");
    add(s.labels==cargolabels::Show::Few,"fewer labels on loaded cargo");add(s.labels==cargolabels::Show::None,"no labels on loaded cargo");
    return out;
}
}
