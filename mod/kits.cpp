#include "kits.h"
#include "personkinds.h"
#include "gate.h"
#include "../common/json.h"
#include "scenerykinds.h"
#include <cmath>
namespace mod::kits {
using json::Value;using scene::Kind;using scene::Object;
namespace {
constexpr Kind Kept[]={Kind::Checkpoint,Kind::Area,Kind::Enemy,Kind::Structure,Kind::Cargo,Kind::Vehicle,Kind::Weather,Kind::Force,Kind::Person,Kind::Camera,Kind::Pick,Kind::Sign};
bool kept(Kind k){for(auto x:Kept)if(x==k)return true;return false;}
bool plain(const std::string& s,size_t most){if(s.size()>most)return false;for(unsigned char c:s)if(c<0x20||c==0x7f)return false;return true;}
bool near(double v,double most){return std::isfinite(v)&&std::fabs(v)<=most;}
}
std::string idOf(const std::string& name){
    std::string s;for(char c:name){if(c>='A'&&c<='Z')c=char(c+32);if((c>='a'&&c<='z')||(c>='0'&&c<='9'))s+=c;else if(!s.empty()&&s.back()!='-')s+='-';}
    while(!s.empty()&&s.back()=='-')s.pop_back();return s.empty()?"thing":s.substr(0,NameMax);}
std::optional<Kit> of(const std::string& name,const std::vector<Object>& chosen,std::string* why){
    Kit k;k.name=name;k.id=idOf(name);auto no=[&](const char* w)->std::optional<Kit>{if(why)*why=w;return std::nullopt;};
    if(name.empty()||!plain(name,NameMax))return no("a name is 1 to 32 letters");
    for(auto o:chosen){if(!kept(o.kind))continue;
        o.id.clear();o.group.clear();for(auto* x:{"move.route","move.mode"})o.options.erase(x);if(o.options.erase("path"))for(auto* x:{"walks","rest","sets out","guides"})o.options.erase(x);k.things.push_back(std::move(o));}
    if(k.things.empty())return no("choose something to keep first: enemies, structures, zones, cargo");
    if(k.things.size()>ThingsMax)return no("at most 200 things in one");
    const auto from=k.things.front().at;for(auto& o:k.things){o.at.x-=from.x;o.at.y-=from.y;o.at.z-=from.z;}
    return k;}
std::string encode(const Kit& k){
    auto v=Value::object();v.set("format",1);v.set("name",k.name);auto l=Value::array();
    for(auto& o:k.things){auto x=Value::object();x.set("kind",scene::kindName(o.kind));if(!o.asset.empty())x.set("asset",o.asset);if(!o.name.empty())x.set("name",o.name);
        auto at=Value::array();at.push(o.at.x);at.push(o.at.y);at.push(o.at.z);x.set("at",at);if(o.yaw)x.set("yaw",double(o.yaw));if(o.lift)x.set("lift",int64_t(o.lift));if(o.tilt)x.set("tilt",int64_t(o.tilt));if(o.radius)x.set("radius",double(o.radius));if(o.count!=1)x.set("count",int64_t(o.count));if(!o.behaviour.empty())x.set("behaviour",o.behaviour);
        if(!o.corners.empty()){auto c=Value::array();for(auto& q:o.corners){auto p=Value::array();p.push(q[0]);p.push(q[1]);c.push(p);}x.set("corners",c);}
        if(o.band){x.set("low",o.low);x.set("high",o.high);}
        if(!o.options.empty()){auto m=Value::object();for(auto& p:o.options)m.set(p.first,p.second);x.set("options",m);}
        l.push(x);}
    v.set("things",l);return v.dump();}
std::optional<Kit> decode(const std::string& text,std::string* why){
    auto no=[&](const char* w)->std::optional<Kit>{if(why)*why=w;return std::nullopt;};
    Value v;try{if(text.size()>BytesMax)return no("too large");v=json::parse(text);}catch(const std::exception&){return no("not a file of the Strandbox");}
    if(!v.isObject()||v.get("format").integer()!=1||!v.get("things").isArray())return no("not a file of the Strandbox");
    Kit k;k.name=v.get("name").string();k.id=idOf(k.name);if(k.name.empty()||!plain(k.name,NameMax))return no("no name");
    for(auto& x:v.get("things").items()){
        Object o;bool known=false;const auto& kind=x.get("kind").string();for(auto q:Kept)if(kind==scene::kindName(q)){o.kind=q;known=true;}
        const auto& at=x.get("at").items();if(!known||at.size()!=3||k.things.size()>=ThingsMax)return no("a thing in it is not known");
        o.at={at[0].real(),at[1].real(),at[2].real()};o.asset=x.get("asset").string();o.name=x.get("name").string();o.behaviour=x.get("behaviour").string();
        o.yaw=float(x.get("yaw").real());const double lift=x.get("lift").real(),tilt=x.get("tilt").real();if(!near(lift,o.kind==Kind::Checkpoint?double(gate::UpMax)*10:scenerykinds::LiftMax)||!near(tilt,scenerykinds::TiltMax))return no("a thing in it is out of range");o.lift=std::max(scenerykinds::LiftMin,int(lift));o.tilt=int(tilt);o.radius=float(x.get("radius").real());const auto n=x.has("count")?x.get("count").integer():1;
        if(!near(o.at.x,5000)||!near(o.at.y,1000)||!near(o.at.z,5000)||!near(o.yaw,360)||!near(o.radius,500)||o.radius<0||n<1||n>8192||!plain(o.asset,64)||!plain(o.name,48)||!plain(o.behaviour,16))return no("a thing in it is out of range");
        o.count=unsigned(n);
        for(auto& q:x.get("corners").items()){if(q.items().size()!=2||o.corners.size()>=32||!near(q.items()[0].real(),1000)||!near(q.items()[1].real(),1000))return no("a zone in it is out of range");o.corners.push_back({q.items()[0].real(),q.items()[1].real()});}
        if(x.has("low")&&x.has("high")){o.band=true;o.low=x.get("low").real();o.high=x.get("high").real();if(!near(o.low,1000)||!near(o.high,1000)||o.low>o.high)return no("a zone in it is out of range");}
        for(auto& p:x.get("options").members()){if(!plain(p.first,40)||!plain(p.second.string(),personkinds::LineMax)||o.options.size()>=40)return no("a setting in it is not known");o.options[p.first]=p.second.string();}
        k.things.push_back(std::move(o));}
    if(k.things.empty())return no("nothing is in it");
    return k;}
}
