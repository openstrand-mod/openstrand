#include "board.h"
#include "../world/board.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
namespace mod::board {
namespace {
std::string hex(uint64_t v){std::ostringstream o;o<<std::hex<<v;return o.str();}
template<class T> bool field(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
std::optional<std::vector<uint64_t>> refs(const discovery::Sampler& s,uint64_t at){
    int32_t count=0;uint64_t data=0;
    if(!field(s,at,count)||count<0||count>64||!field(s,at+8,data))return {};
    std::vector<uint64_t> out(size_t(count),0);if(count&&(!data||!s.read(data,out.data(),out.size()*8)))return {};return out;
}
}
std::optional<std::string> read(const discovery::Sampler& s,uint64_t base){
    uint64_t system=0,array=0,data=0;int32_t count=0;
    if(!field(s,base+0x7c0aff8,system)||!system||!field(s,system+0x108,array)||!array||!field(s,array,count)||count<0||count>8192||!field(s,array+8,data))return {};
    std::vector<uint8_t> blob(size_t(count)*0xa0);
    if(count&&(!data||!s.readOnce(data,blob.data(),blob.size())))return {};
    std::map<uint64_t,json::Value> sorted;
    for(int32_t i=0;i<count;++i){auto* e=blob.data()+size_t(i)*0xa0;uint16_t state=0;uint64_t id=0,resource=0;
        std::memcpy(&state,e+0x2c,2);std::memcpy(&id,e+0x38,8);std::memcpy(&resource,e,8);
#ifndef MUTANT_BOARD_INACTIVE
        if(state!=4)continue;
#endif
        if(!id||!resource)continue;
        uint8_t detail=255;if(!field(s,resource+0x46,detail))return {};
        // Standard deliveries and collections have a reflected DeliveryPoints array at +c0. Other active orders
        // are still listed, with metadata unknown, rather than interpreted using a different resource layout.
        uint32_t number=0;json::Value o=json::Value::object();o.set("id",hex(id));
        o.set("number",field(s,resource+0x40,number)?int64_t(number):-1);
        o.set("destination","unknown");o.set("cargo",-1);o.set("weight","unknown");uint32_t flags=0;std::memcpy(&flags,e+0x30,4);o.set("premium",bool(flags&(1u<<9)));o.set("grade","unknown");
        if(detail==2||detail==3){
            if(auto points=refs(s,resource+0xc0);points&&!points->empty()){
                std::string to;
                for(auto p:*points){int32_t locator=-1;uint16_t area=0;
                    if(!p||!field(s,p+0x70,locator)||locator<0||!field(s,p+0x68,area)){to.clear();break;}
                    if(!to.empty())to+=", ";
                    to+="terminal "+std::to_string(locator)+" (area "+std::to_string(area)+")";}
                if(!to.empty()&&to.size()<=128)o.set("destination",to);}
            // Delivery resource BaggageResources is an array of refs; collection's +d0 instead holds appear rows.
            std::optional<std::vector<uint64_t>> bags;
            if(detail==2)bags=refs(s,resource+0xd0);
            else { // collection: DSMissionAppearPosInfo is a 0x48-byte row, BaggageResource at +28
                int32_t n=0;uint64_t rows=0;
                if(field(s,resource+0xd0,n)&&n>=0&&n<=64&&field(s,resource+0xd8,rows)&&(n==0||rows)){
                    bags=std::vector<uint64_t>{};
                    for(int32_t j=0;j<n;++j){uint64_t b=0;if(!field(s,rows+uint64_t(j)*0x48+0x28,b)){bags.reset();break;}bags->push_back(b);}}}
            if(bags){
                o.set("cargo",int64_t(bags->size()));std::set<unsigned> classes;bool known=true;
                for(auto b:*bags){uint64_t item=0;uint8_t volume=255;
                    if(!b||!field(s,b+0x20,item)||!item||!field(s,item+0x3e,volume)||volume>4){known=false;break;}classes.insert(volume);}
                if(known&&!classes.empty()){const char* names[]={"S","M","L","LL","Human"};std::string weight;
                    for(auto c:classes){if(!weight.empty())weight+="/";weight+=names[c];}o.set("weight",weight);}}
        }
        sorted[id]=o;if(sorted.size()>world::board::OrdersMax)return {};
    }
    auto orders=json::Value::array();for(auto& p:sorted)orders.push(p.second);
    auto out=json::Value::object();out.set("orders",orders);return out.dump();
}
bool Changes::due(const std::string& snapshot,uint64_t now) const {
#ifndef MUTANT_BOARD_REPEAT
    if(snapshot==acknowledged_)return false;
#endif
#ifndef MUTANT_BOARD_RATE
    if(attempted_&&now<next_)return false;
#else
    (void)now;
#endif
    return true;
}
std::vector<std::string> lines(const std::string& response){
    std::vector<std::string> out;
    try{auto v=json::parse(response);
        if(v.get("format").integer()!=1||v.get("on").kind()!=json::Value::Bool||!v.get("players").isArray())throw std::runtime_error("board format");
        if(!v.get("on").boolean())return {"Delivery board is off on this server."};
        if(v.get("players").items().size()>world::board::PlayersMax)throw std::runtime_error("board players");
        for(auto& p:v.get("players").items()){
            auto summary=json::Value::object();summary.set("orders",p.get("orders"));world::board::summary(summary);
            std::string name=p.get("name").string();if(name.size()>64)name.resize(64);
            name.erase(std::remove_if(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}),name.end());
            if(name.empty())name="Player";
            for(auto& o:p.get("orders").items()){
                const auto count=o.get("cargo").integer(-1),number=o.get("number").integer(-1);
                std::string text=name+": order "+(number<0?o.get("id").string():std::to_string(number))+" to "+o.get("destination").string()+", "+(count<0?"unknown":std::to_string(count))+" cargo, class "+o.get("weight").string();
                if(o.get("premium").boolean())text+=", premium grade "+o.get("grade").string();
                else if(o.get("premium").isNull())text+=", premium/grade unknown";
                out.push_back(text);if(out.size()==64){out.push_back("More orders on this server.");return out;}
            }}
        if(out.empty())out.push_back("Delivery board: no active orders reported.");
    }catch(const std::exception&){out={"Delivery board: the server did not answer."};}
    return out;
}
Link::Link(Get get,Post post):get_(std::move(get)),post_(std::move(post)),thread_([this]{run();}){}
Link::~Link(){{std::lock_guard<std::mutex> g(mutex_);stop_=true;}wake_.notify_all();thread_.join();}
void Link::publish(std::string snapshot){std::lock_guard<std::mutex> g(mutex_);pending_=std::move(snapshot);}
std::vector<std::string> Link::picture(){std::lock_guard<std::mutex> g(mutex_);return lines_;}
void Link::run(){
    Changes changes;const auto start=std::chrono::steady_clock::now();auto next=start;
    std::unique_lock<std::mutex> g(mutex_);
    while(!stop_){
        auto pending=pending_;g.unlock();Result r;
        try{r=get_();}catch(const std::exception&){}
        auto picture=lines(r.status==200?r.body:std::string());bool on=false;
        try{auto v=json::parse(r.body);on=r.status==200&&v.get("format").integer()==1&&v.get("on").boolean();
            // A restart, timeout or moderation removed our row: establish it again, still at the same pace.
            const auto self=v.get("self").string();bool listed=false;
            for(auto& p:v.get("players").items())listed=listed||p.get("id").string()==self;
            if(on&&!self.empty()&&!listed)changes.forget();}catch(const std::exception&){}
        const uint64_t now=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count());
        if(on&&pending&&changes.due(*pending,now)){changes.attempted(now);Result sent;
            try{sent=post_(*pending);}catch(const std::exception&){}
            if(sent.status==200)changes.accepted(*pending);}
        g.lock();lines_=std::move(picture);next=std::chrono::steady_clock::now()+std::chrono::milliseconds(mod::activeTimers().boardWaitMs);
        wake_.wait_until(g,next,[this]{return stop_;});
    }
}
}
