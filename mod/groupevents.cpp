#include "groupevents.h"
#include "../common/hash.h"
#include "fast_timers.h"
#include "../world/storycases.h"
#include "../world/orderdone.h"
#include "../world/orderflags.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
namespace mod::groupevents {
namespace {
bool categoryOk(const std::string& s){
    return s=="main"||s=="sub"||s=="standard_delivery"||s=="standard_collection"||s=="race"||s=="firing_range"||s=="unknown";
}
bool printable(const std::string& s){for(unsigned char c:s)if(c<0x20||c==0x7f)return false;return true;}
}
Answer parse(const std::string& text){
    Answer a;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1||!d.get("version").isString())return a;
        a.version=d.get("version").string();a.on=d.get("on").boolean(true);a.orders=d.get("orders").boolean(true);a.full=d.get("full").boolean();a.you=d.get("you").integer();   // the reader's own party (optional: an older server sends none)
        const auto& t=mod::activeTimers();
        a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.groupEventsWaitMinMs),int64_t(t.groupEventsWaitMaxMs)));
        for(auto& e:d.get("events").items()){
            Event v;v.kind=e.get("kind").string();
            #ifndef MUTANT_GROUPEVENTS_BOSSLIFE
            if(v.kind=="bosslife"){v.key=e.get("key").integer();v.value=e.get("value").integer();if(e.get("key").isInt()&&v.value>=0&&v.value<=1000)a.events.push_back(v);continue;}   // a gazer's life share (bts.h GazerHp, key with the gazer bit) and a boss part's (groupreplay.h)
#endif
            if((v.kind!="mule"&&v.kind!="camp"&&v.kind!="gazer"&&v.kind!="level"&&v.kind!="rain"&&v.kind!="order"&&v.kind!="unit"&&v.kind!="caseready"&&v.kind!="finishask"&&v.kind!="finishvote"&&v.kind!="supply"&&v.kind!="voidout"&&v.kind!="cleared"&&v.kind!="wear"&&v.kind!="cutscene"&&v.kind!="timer"&&v.kind!="cutplan"&&v.kind!="step"&&v.kind!="fact"&&v.kind!="orderdone"&&v.kind!="orderclaim"&&v.kind!="orderhide"&&v.kind!="setting"&&v.kind!="subtitle"&&v.kind!="titleflow")||!e.get("key").isInt()||!e.get("value").isInt())continue;
            v.key=e.get("key").integer();v.value=e.get("value").integer();
            if(v.kind=="supply"){   // groupsupply.h: whose (party) and twelve counts
                if(!e.get("party").isInt()||e.get("party").integer()<=0)continue;
                v.party=e.get("party").integer();bool fine=true;
                for(auto& x:e.get("data").items()){if(!x.isInt())fine=false;else v.data.push_back(double(x.integer()));}
                if(!fine||v.data.size()!=SupplyCounts)continue;}
            if(v.kind=="wear"){   // groupwear.h: whose (party), the durability and 0 or 1 (he built it)
                if(!e.get("party").isInt()||e.get("party").integer()<=0||e.get("data").items().size()!=2)continue;
                v.party=e.get("party").integer();const double d=e.get("data").items()[0].real(std::nan("")),b=e.get("data").items()[1].real(std::nan(""));
                if(!std::isfinite(d)||d<0||(b!=0&&b!=1))continue;
                v.data={d,b};}
            if(v.kind=="fact"){   // storyfacts.h: the group's value of one story fact (no party); the server says its age, who said it last, whether the leader did, and whether it was this player
                v.name=e.get("name").string();v.age=std::max<int64_t>(0,e.get("age").integer());v.stamp=uint64_t(std::max<int64_t>(0,e.get("stamp").integer()));
                v.own=e.get("own").boolean();v.leader=e.get("leader").boolean();
                if(v.key<1||v.value<0||v.name.size()>128||!printable(v.name))continue;}
            if(v.kind=="orderdone"){   // onehandin.h: a story order somebody handed in, and the facility's state it gave
                v.name=e.get("name").string();v.age=std::max<int64_t>(0,e.get("age").integer());v.own=e.get("own").boolean();
                for(auto& x:e.get("data").items())v.data.push_back(x.real(std::nan("")));
                if(v.name.size()>128||!printable(v.name)||!world::orderdone::valid(v.key,v.value,v.data))continue;}
            if(v.kind=="titleflow"){   // titleflow.h (B9): shared-story title coordination (server sets party, name, age, stamp, own, leader)
                namespace of=world::orderflags;
                if(!e.get("party").isInt()||e.get("party").integer()<=0||v.value<0||e.get("data").items().size()!=4)continue;
                v.party=e.get("party").integer();v.name=e.get("name").string();v.age=std::max<int64_t>(0,e.get("age").integer());
                v.stamp=uint64_t(std::max<int64_t>(0,e.get("stamp").integer()));v.own=e.get("own").boolean();v.leader=e.get("leader").boolean();
                if(v.name.size()>128||!printable(v.name))continue;
                bool fine=true;
                for(auto& x:e.get("data").items()){if(!x.isInt()||x.integer()<0||x.integer()>of::TitleNonceMost)fine=false;else v.data.push_back(double(x.integer()));}
                if(!fine||!of::titleValid(v.key,v.value,v.data))continue;
            }
            if(v.kind=="orderclaim"||v.kind=="orderhide"||v.kind=="setting"||v.kind=="subtitle"){   // orderflags.h: an order's completion claim and hide state, a setting, a subtitle line (the server sets the party, name, age and order of the stamps)
                namespace of=world::orderflags;
                if(!e.get("party").isInt()||e.get("party").integer()<=0||v.value<0)continue;
                v.party=e.get("party").integer();v.name=e.get("name").string();v.age=std::max<int64_t>(0,e.get("age").integer());
                v.stamp=uint64_t(std::max<int64_t>(0,e.get("stamp").integer()));v.own=e.get("own").boolean();
                if(v.name.size()>128||!printable(v.name))continue;
                if((v.kind=="orderclaim"||v.kind=="orderhide")&&(!of::missionKey(v.key)||v.value>1))continue;
                if(v.kind=="orderclaim"){v.since=e.get("since").integer();if(v.since<1)continue;}
                if(v.kind=="setting"&&(v.key>of::SettingIdMost||v.value>of::SettingValueMost))continue;
                if(v.kind=="subtitle"){
                    if(v.key>of::SubtitleKeyMost||v.value>1)continue;
                    if(v.value==1){
                        v.text=e.get("text").string();v.speaker=e.get("speaker").string();
                        if(v.text.empty()||!of::text(v.text,of::SubtitleTextMost)||!of::text(v.speaker,of::SubtitleSpeakerMost)||e.get("data").items().size()!=4)continue;
                        bool fine=true;for(auto& x:e.get("data").items()){if(!x.isInt()||x.integer()<0||x.integer()>of::SubtitleWordMost)fine=false;else v.data.push_back(double(x.integer()));}
                        if(!fine||v.data[0]>3||v.data[3]>2)continue;}}
            }
            if(v.kind=="order"||v.kind=="unit"||v.kind=="caseready"||world::storycases::finishKind(v.kind)||v.kind=="voidout"||v.kind=="cleared"||v.kind=="cutscene"||v.kind=="timer"||v.kind=="cutplan"||v.kind=="step"){   // cutscene: cutscenevote.h; timer: ordertimers.h
                if(v.kind!="voidout"&&v.kind!="cleared"&&(!e.get("party").isInt()||e.get("party").integer()<=0))continue;
                v.name=e.get("name").string();v.party=e.get("party").integer();v.age=std::max<int64_t>(0,e.get("age").integer());
                bool fine=true;
                auto numbers=[&](const char* k,std::vector<double>& out){for(auto& x:e.get(k).items()){const double n=x.real(std::nan(""));if(!std::isfinite(n))fine=false;else out.push_back(n);}};
                numbers("place",v.place);numbers("data",v.data);
                v.stamp=uint64_t(std::max<int64_t>(0,e.get("stamp").integer()));v.own=e.get("own").boolean();
                if(!fine||(!v.place.empty()&&v.place.size()!=3)||v.data.size()>(v.kind=="finishask"?unsigned(world::storycases::AskUnitsMax):v.kind=="cutplan"?5u:v.kind=="cutscene"||v.kind=="timer"?4u:3u)||((v.kind=="cutscene"||v.kind=="timer")&&v.data.size()!=4)||(v.kind=="cutplan"&&v.data.size()!=4&&v.data.size()!=5)||(v.kind=="step"&&!v.data.empty()))continue;}   // cutplan: cutfollow.h (a fifth number: the transition integer); step: missionsteps.h
            if(v.kind=="caseready"&&(v.key<1||uint64_t(v.key)>0xffffffffull||v.value<0||v.value>2||!v.place.empty()||!v.data.empty()))continue;
            if(v.kind=="caseready"){   // the order text the announcing mod reported (mod/ordernames.h); optional
                const auto& n=e.get("number");
                if(n.kind()!=json::Value::Null){if(!n.isInt()||n.integer()<0||n.integer()>1000000000)continue;v.number=n.integer();}
                const auto& c=e.get("category");
                if(c.kind()!=json::Value::Null){const std::string text=c.string();if(!c.isString()||!categoryOk(text))continue;v.category=text;}
                if(v.name.size()>128||!printable(v.name))continue;
#ifndef MUTANT_STORYSTATE_NO_BY_NAME
                const auto& b=e.get("by_name");if(b.isString()&&b.string().size()<=128&&printable(b.string()))v.byName=b.string();   // optional: an older server sends none
#endif
            }
#ifndef MUTANT_EARLY_PARSE
            if(world::storycases::finishKind(v.kind)&&!world::storycases::finishValid(v.kind,v.key,v.value,v.place,v.data))continue;
#endif
            a.events.push_back(v);}
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
int64_t levelKey(const std::string& online){return common::key52(online);}
std::string body(const Event& e){json::Value v=json::Value::object();v.set("kind",e.kind);v.set("key",e.key);v.set("value",e.value);if(e.dealt>=0)v.set("dealt",e.dealt);
    const bool finishing=world::storycases::finishKind(e.kind);
    if((e.kind=="caseready"||finishing)&&e.serial)v.set("serial",int64_t(e.serial));
    if(e.kind=="caseready"){
        if(e.number)v.set("number",e.number);
        if(!e.category.empty())v.set("category",e.category);
        if(!e.name.empty())v.set("name",e.name);
    }
    if(e.kind=="subtitle"&&e.value==1){v.set("text",e.text);v.set("speaker",e.speaker);json::Value a=json::Value::array();for(double x:e.data)a.push(int64_t(x));v.set("data",a);}   // the server sets the party
    if(e.kind=="titleflow"){json::Value a=json::Value::array();for(double x:e.data)a.push(int64_t(x));v.set("data",a);return v.dump();}   // the server sets the party and leader
#ifndef MUTANT_GROUPEVENTS_ORDERDONE_DATA
    if(e.kind=="orderdone"&&!e.data.empty()){json::Value a=json::Value::array();for(double x:e.data)a.push(int64_t(x));v.set("data",a);}   // the facility and its state (onehandin.h)
#endif
    if(e.kind=="supply"){json::Value a=json::Value::array();for(double x:e.data)a.push(int64_t(x));v.set("data",a);}   // the server sets the party
    if(e.party||finishing||e.kind=="voidout"||e.kind=="cleared"||e.kind=="wear"||e.kind=="cutscene"||e.kind=="timer"||e.kind=="cutplan"){if(e.party&&!finishing&&e.kind!="cutscene"&&e.kind!="timer"&&e.kind!="cutplan")v.set("party",e.party);   // the server sets a cutscene, timer or plan entry's party
        auto numbers=[&](const char* k,const std::vector<double>& in){if(in.empty())return;json::Value a=json::Value::array();for(double x:in)a.push(std::floor(x)==x&&std::fabs(x)<9e15?json::Value(int64_t(x)):json::Value(x));v.set(k,a);};
        numbers("place",e.place);numbers("data",e.data);}
    return v.dump();}
uint64_t delayAfter(const Answer& a,unsigned& failures){
    if(a.read){failures=0;return a.waitMs;}
    const auto& t=mod::activeTimers();
    failures=std::min(failures+1,6u);return std::min<uint64_t>(t.groupEventsFailWaitMs<<(failures-1),t.groupEventsWaitMaxMs);
}
bool Refusals::log(const Event& e,int status){
    if(e.kind=="caseready"){
#ifndef MUTANT_STORY_FINISH_REFUSAL
        if(status>=400&&status<500)return held_.insert(-e.key).second;
#endif
        if(status==200)held_.erase(-e.key);
        return status!=200;
    }
#ifndef MUTANT_EARLY_REFUSAL
    if(world::storycases::finishKind(e.kind)){   // repeated while a question stands: one line until the server takes one
        if(status==200){finish_=false;return false;}
        const bool first=!finish_;finish_=true;return first;
    }
#endif
    return status!=200;
}
Courier::Courier(Get get,Post post,std::function<void(const std::string&)> log):get_(std::move(get)),post_(std::move(post)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Courier::~Courier(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Courier::send(std::vector<Event> events){
    if(events.empty())return;
    {std::lock_guard<std::mutex> g(lock_);for(auto& e:events)out_.push_back(std::move(e));}
    wake_.notify_all();
}
std::vector<Answer> Courier::reads(){std::lock_guard<std::mutex> g(lock_);std::vector<Answer> out;out.swap(reads_);return out;}
void Courier::run(){
    Refusals refusals;unsigned failures=0;std::string since;bool told=false,readyRefused=false,finishRefused=false;auto next=std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        while(!out_.empty()&&!stop_){
            Event e=out_.front();out_.pop_front();if(readyRefused&&e.kind=="caseready")continue;
            const bool finishing=world::storycases::finishKind(e.kind);if(finishRefused&&finishing)continue;g.unlock();
            Result r;try{r=post_(body(e));}catch(const std::exception&){r=Result{};}
            sent_.fetch_add(1,std::memory_order_relaxed);
            if(refusals.log(e,r.status))log_("ENEMYSRV "+e.kind+" refused: status "+std::to_string(r.status)+" (key "+std::to_string(e.key)+", value "+std::to_string(e.value)+")\n");
            g.lock();
            const bool unsupported=r.status==400||r.status==404||r.status==405||r.status==501;
            bool policyRefused=false;
#ifdef MUTANT_STORY_FINISH_POLICY_REFUSAL
            policyRefused=r.status==403;
#endif
            if(e.kind=="caseready"&&(unsupported||policyRefused)){
                readyRefused=true;Answer a;a.readyRefused=true;reads_.push_back(a);
            }
            // An older server knows neither kind: said once, then the question is not asked there again this session.
            if(finishing&&(unsupported||policyRefused)){finishRefused=true;Answer a;a.finishRefused=true;reads_.push_back(a);}
        }
        if(stop_)break;
        if(std::chrono::steady_clock::now()>=next){
            g.unlock();
            Result r;try{r=get_(since);}catch(const std::exception&){r=Result{};}
            Answer a;if(r.status==200)a=parse(r.body);
            if(a.read&&!told){told=true;log_("ENEMYSRV the server lists "+std::to_string(a.events.size())+" events of other players"+(a.on?"":" (enemies are each player's own there)")+"\n");}
            const uint64_t wait=delayAfter(a,failures);
            g.lock();
            if(a.read){if(reads_.size()>=16){reads_.clear();since.clear();}else{since=a.version;reads_.push_back(std::move(a));}}
            next=std::chrono::steady_clock::now()+std::chrono::milliseconds(wait);}
        wake_.wait_until(g,next,[&]{return stop_||!out_.empty();});
    }
}
}
