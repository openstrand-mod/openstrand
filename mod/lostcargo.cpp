#include "../common/utf8.h"
#include "lostcargo.h"
#include "../core/api.h"
#include "fast_timers.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <tuple>
namespace mod::lostcargo {
namespace {
std::u16string wide(const std::string& s){
    // Names are UTF-8; the info log takes UTF-16. Anything that is not well-formed becomes '?'.
    std::u16string out;
    for(size_t i=0;i<s.size();){
        const unsigned char c=static_cast<unsigned char>(s[i]);uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}else if((c>>5)==6){cp=c&0x1f;n=2;}else if((c>>4)==14){cp=c&0x0f;n=3;}else if((c>>3)==30){cp=c&0x07;n=4;}
        bool good=n>0&&i+n<=s.size();
        for(size_t k=1;good&&k<n;++k){const unsigned char d=static_cast<unsigned char>(s[i+k]);good=(d>>6)==2;cp=(cp<<6)|(d&0x3f);}
        if(!good||cp<0x20||(cp>=0x7f&&cp<0xa0)||(cp>=0xd800&&cp<0xe000)||cp>0x10ffff){out+=u'?';i+=n?std::min(n,s.size()-i):1;continue;}
        if(cp>=0x10000){cp-=0x10000;out+=char16_t(0xd800+(cp>>10));out+=char16_t(0xdc00+(cp&0x3ff));}else out+=char16_t(cp);
        i+=n;}
    return out;}
std::u16string number(int64_t n){std::string s=std::to_string(n);return unicode::units(s);}
}
std::optional<Answer> parse(const std::string& body){
    try{
        auto v=json::parseFile(body,MaxAnswerBytes);
        if(!v.isObject()||v.get("format").integer()!=1||!v.get("version").isString()||v.get("version").string().size()>64||v.get("full").kind()!=json::Value::Bool
           ||v.get("on").kind()!=json::Value::Bool||!v.get("delivered").isArray()||v.get("delivered").items().size()>MaxDeliveries)return std::nullopt;
        Answer a;a.on=v.get("on").boolean();a.full=v.get("full").boolean();a.version=v.get("version").string();
        for(auto& d:v.get("delivered").items()){
            Delivery x;x.id=d.get("id").string();x.by=d.get("by").string();x.cases=d.get("cases").integer(-1);x.likes=d.get("likes").integer(-1);
#ifndef MUTANT_LOSTCARGO_PARSE
            if(!d.get("id").isString()||x.id.empty()||x.id.size()>64||!d.get("by").isString()||x.by.size()>MaxNameBytes||!d.get("cases").isInt()||x.cases<0||x.cases>1000
               ||!d.get("likes").isInt()||x.likes<0||x.likes>1000000)return std::nullopt;
#endif
            a.delivered.push_back(x);}
        return a;
    }catch(const std::exception&){return std::nullopt;}
}
std::u16string sentence(const std::string& by,size_t count,int64_t cases,int64_t likes){
    std::u16string who=by.empty()?u"A porter":wide(by);
    std::u16string out=who+(count==1?u" delivered your lost cargo: ":u" delivered "+number(int64_t(count))+u" of your lost cargo: ");
    out+=number(cases)+(cases==1?u" case":u" cases");
    if(likes>0)out+=u", "+number(likes)+(likes==1?u" like":u" likes");
    return out+u".";
}
std::vector<std::u16string> Tracker::take(const Answer& a){
    since_=a.version;
    std::vector<std::u16string> out;
    // Per porter, in the order of the answer: how many, cases, likes.
    std::vector<std::string> order;std::map<std::string,std::tuple<size_t,int64_t,int64_t>> by;
    for(auto& d:a.delivered){
#ifndef MUTANT_LOSTCARGO_TWICE
        if(!seen_.insert(d.id).second)continue;
#endif
        if(!by.count(d.by))order.push_back(d.by);
        auto& t=by[d.by];++std::get<0>(t);std::get<1>(t)+=d.cases;std::get<2>(t)+=d.likes;}
#ifndef MUTANT_LOSTCARGO_FIRST
    if(first_){first_=false;return out;}   // there before this game ran
#endif
    for(auto& name:order){auto& t=by[name];out.push_back(sentence(name,std::get<0>(t),std::get<1>(t),std::get<2>(t)));}
    return out;
}
uint64_t delayAfter(int status,bool good,unsigned& failures){
    if(status==401||status==403)return 0;
    const auto& t=mod::activeTimers();
    if(good){failures=0;return t.lostCargoPollMs;}
    ++failures;return std::min<uint64_t>(t.lostCargoBackoffMs,t.lostCargoPollMs*(uint64_t(1)<<std::min(failures,3u)));
}
Reader::Reader(std::string base,Fetch fetch,Schedule schedule):base_(std::move(base)),fetch_(std::move(fetch)),schedule_(schedule?std::move(schedule):Schedule(delayAfter)){thread_=std::thread([this]{run();});}
Reader::~Reader(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();if(thread_.joinable())thread_.join();}
std::vector<std::u16string> Reader::lines(){std::lock_guard<std::mutex> g(lock_);std::vector<std::u16string> out(lines_.begin(),lines_.end());lines_.clear();return out;}
std::vector<std::string> Reader::logs(){std::lock_guard<std::mutex> g(lock_);std::vector<std::string> out(logs_.begin(),logs_.end());logs_.clear();return out;}
Reader::Counters Reader::counters() const {std::lock_guard<std::mutex> g(lock_);return counters_;}
void Reader::run(){
    unsigned failures=0;bool wasDown=false,first=true;
    while(true){
        {std::lock_guard<std::mutex> g(lock_);if(stop_)return;}
        auto got=fetch_(base_+api::Lost+(tracker_.since().empty()?std::string():"?since="+tracker_.since()));
        std::optional<Answer> answer;if(got.status==200)answer=parse(got.body);
        std::vector<std::u16string> told;if(answer)told=tracker_.take(*answer);
        const uint64_t wait=schedule_(got.status,answer.has_value(),failures);
        {
            std::lock_guard<std::mutex> g(lock_);
            ++counters_.reads;if(answer)++counters_.answers;else ++counters_.failures;counters_.told+=unsigned(told.size());
            if(answer&&first){first=false;logs_.push_back("LOST first answer: "+std::string(answer->on?"lost cargo is shared on this server":"this server does not share lost cargo")+"\n");}
            for(auto& line:told){if(lines_.size()>=16)lines_.pop_front();lines_.push_back(line);}
            if(!told.empty())logs_.push_back("LOST told "+std::to_string(told.size())+" line(s)\n");
            if(!answer&&!wasDown&&wait)logs_.push_back(got.status?"LOST the server answered "+std::to_string(got.status)+" or an answer this mod cannot read; trying again\n":std::string("LOST the server did not answer; trying again\n"));
            wasDown=!answer;
            if(!wait){counters_.refused=true;logs_.push_back("LOST the server refused this game's notice token: no lost cargo notices until the game is started again from the launcher\n");return;}
            while(logs_.size()>64)logs_.pop_front();
        }
        std::unique_lock<std::mutex> l(lock_);
        wake_.wait_for(l,std::chrono::milliseconds(wait),[this]{return stop_;});
        if(stop_)return;
    }
}
}
