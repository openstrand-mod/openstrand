#pragma once
// The launcher's settings in the game's own menu (mod/groupmenu.h, page Settings). The launcher writes down what can be chosen and what is chosen now, in its
// own words (launcher/advice.h); the game shows them and writes down what the player wants. The launcher takes that over: at once while it runs, else when it is
// started next. Neither writes into the other's file.
#include "json.h"
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace world::menusettings {
inline constexpr const char* SettingsFile="menu-settings.json";    // the launcher's
inline constexpr const char* WishesFile="menu-wishes.json";        // the game's
constexpr size_t FileBytes=128u<<10,Most=96,MostOptions=12,TextBytes=800;
struct Option {std::string value,label,text;};                     // a switch has "0" and "1"
struct Choice {std::string key,name,part,value;bool host=false;std::vector<Option> options;};   // part: the heading it stands under; host: the host of the group decides it, not this player
using Wishes=std::map<std::string,std::string>;
inline bool word(const std::string& w,size_t most){return !w.empty()&&w.size()<=most&&w.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos;}
inline bool isSwitch(const Choice& c){return c.options.size()==2&&((c.options[0].value=="0"&&c.options[1].value=="1")||(c.options[0].value=="1"&&c.options[1].value=="0"));}
inline const Option* option(const Choice& c,const std::string& value){for(auto& o:c.options)if(o.value==value)return &o;return nullptr;}
inline json::Value document(const std::vector<Choice>& all){
    auto v=json::Value::object(),list=json::Value::array();v.set("format",1);
    for(auto& c:all){auto x=json::Value::object(),o=json::Value::array();x.set("key",c.key);x.set("name",c.name);x.set("part",c.part);x.set("value",c.value);if(c.host)x.set("host",true);
        for(auto& p:c.options){auto y=json::Value::object();y.set("value",p.value);y.set("label",p.label);y.set("text",p.text);o.push(y);}
        x.set("options",o);list.push(x);}
    v.set("settings",list);return v;}
inline std::vector<Choice> choices(const json::Value& v){
    const auto bad=[]{throw std::runtime_error("not a list of settings");};if(!v.isObject()||v.get("format").integer()!=1)bad();
    std::vector<Choice> out;const auto list=v.get("settings");if(!list.isArray()||list.items().size()>Most)bad();
    const auto text=[&](const json::Value& t){const auto& s=t.string();if(s.size()>TextBytes)bad();return s;};
    for(auto& x:list.items()){
        if(!x.isObject())bad();
        Choice c;c.key=text(x.get("key"));c.name=text(x.get("name"));c.part=text(x.get("part"));c.value=text(x.get("value"));c.host=x.has("host")&&x.get("host").boolean();
        const auto options=x.get("options");if(!word(c.key,40)||!options.isArray()||options.items().empty()||options.items().size()>MostOptions)bad();
        for(auto& y:options.items()){Option o;o.value=text(y.get("value"));o.label=text(y.get("label"));o.text=text(y.get("text"));if(!word(o.value,16))bad();c.options.push_back(std::move(o));}
        if(!option(c,c.value))bad();
        out.push_back(std::move(c));}
    return out;}
inline json::Value document(const Wishes& w){auto v=json::Value::object(),o=json::Value::object();v.set("format",1);for(auto& [k,x]:w)o.set(k,x);v.set("wishes",o);return v;}
inline Wishes wishes(const json::Value& v){
    const auto bad=[]{throw std::runtime_error("not a list of wishes");};if(!v.isObject()||v.get("format").integer()!=1)bad();
    Wishes w;const auto o=v.get("wishes");if(!o.isObject()||o.members().size()>Most)bad();
    for(auto& [k,x]:o.members()){if(!x.isString()||!word(k,40)||!word(x.string(),16))bad();w[k]=x.string();}
    return w;}
}
