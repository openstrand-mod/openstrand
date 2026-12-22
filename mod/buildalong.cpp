#include "buildalong.h"
#include "scene.h"
#include "../core/api.h"
#include "../world/json.h"
#include <cmath>
#include <cstdlib>
namespace mod::buildalong {
namespace {
std::optional<json::Value> parsed(const std::string& s){try{auto v=json::parse(s);if(v.isObject())return v;}catch(const std::exception&){}return std::nullopt;}
double held(double v){return std::isfinite(v)&&std::fabs(v)<200000?v:0;}
std::string number(double v){char b[32];std::snprintf(b,sizeof b,"%.1f",held(v));return b;}
}
std::optional<jobclient::Request> Along::leave(){
    const bool told=!id_.empty()&&state_!=State::Off;const std::string id=id_;*this=Along();scene::tail().clear();
    if(!told)return std::nullopt;
    return jobclient::Request{"along-left","POST",api::JobBuild,"{\"id\":"+json::quote(id)+",\"leave\":true}"};}
std::optional<jobclient::Request> Along::next(const jobeditor::Editor& e,const Look& look,uint64_t now){
    if(state_==State::Off||out_)return std::nullopt;
    if(e.revision()!=revision_){revision_=e.revision();changedAt_=now;}
    held_=e.dragging();
    // What he changed goes as soon as he rests for a moment; else a call now and then says where he is and hears of the others.
    const bool news=state_==State::On&&!held_&&changedAt_&&now>=changedAt_+SoonMs&&e.ahead();
    if(now<at_&&!(news&&at_-now<=EveryMs-SoonMs))return std::nullopt;
    std::string b="{";
    if(!id_.empty())b+="\"id\":"+json::quote(id_)+",\"rev\":"+std::to_string(rev_)+",";
    sent_.clear();
    if((state_==State::Opening&&!joining_)||(state_==State::On&&!held_&&e.ahead())){sent_=e.text();b+="\"job\":"+json::quote(sent_)+",";}
    b+="\"at\":["+number(look.at[0])+","+number(look.at[1])+","+number(look.at[2])+","+number(look.heading)+"],\"chosen\":[";
    size_t n=0;if(!joining_)for(auto& id:e.selected())if(n<16)b+=(n++?",":"")+json::quote(id);
    out_=true;at_=now+EveryMs;return jobclient::Request{"along","POST",api::JobBuild,b+"]}"};}
Along::Told Along::answer(const jobclient::Answer& a,jobeditor::Editor& e,uint64_t now){
    if(state_==State::Off||!out_)return {};
    out_=false;
    auto over=[&](const std::string& why){*this=Along();scene::tail().clear();return Told{News::Over,why};};
    const bool began=state_==State::Opening;
    if(a.status==404&&began)return over(joining_?"It is no longer built":"This server cannot do that yet");
    if(a.status==404){   // the server was started anew, or nobody was there for long: whoever opened it opens it again
        if(!mine_)return over("The job is no longer built together. You keep it as it is");
        id_.clear();rev_=0;state_=State::Opening;at_=now;return {};}
    if(a.status==0||a.status==429||a.status>=500){if(began&&!mine_)return over("The server does not answer");at_=now+RetryMs;return {};}
    const auto v=a.status==200?parsed(a.body):std::nullopt;
    if(!v){auto why=jobclient::errorOf(a.body);return over(why.empty()?"The server said no":why);}
    id_=v->get("id").string();by_=v->get("by").string();mine_=v->get("mine").boolean();const auto rev=v->get("rev").integer();const auto& tail=v->get("tail").string();
    if(tail.size()<=4&&tail.find_first_not_of("abcdefghijklmnopqrstuvwxyz")==std::string::npos)scene::tail()=tail;
    who_.clear();
    for(auto& w:v->get("who").items()){Builder b;b.name=w.get("name").string();const auto& at=w.get("at").items();if(at.size()==4){for(size_t i=0;i<3;++i)b.at[i]=held(at[i].real());b.heading=held(at[3].real());}
        for(auto& c:w.get("chosen").items())if(c.isString()&&b.chosen.size()<16)b.chosen.push_back(c.string());
        if(who_.size()<64)who_.push_back(std::move(b));}
    state_=State::On;
    if(!v->get("job").isString()){
        if(!sent_.empty()||began){rev_=rev;if(!sent_.empty())e.agreed(sent_);sent_.clear();}
        return {began?News::Began:News::None,{}};}
    const auto& theirs=v->get("job").string();std::string why;
    if(joining_){if(!e.load(theirs,&why,true))return over("It cannot be opened: "+why);
        joining_=false;e.agreed();rev_=rev;return {News::Opened,{}};}
    if(held_)return {};                                       // he has something in his hand: at the next call
    if(!e.take(theirs,&why))return over("What the others did cannot be read: "+why);
    rev_=rev;at_=now;return {News::Changed,{}};}               // and his own on top of it goes at once
}
