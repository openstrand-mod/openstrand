#include "protocol.h"
#include <algorithm>
#include <set>

namespace directory {
namespace id=world::identity;
namespace {
bool token(const std::string& s,size_t min,size_t max){
    if(s.size()<min||s.size()>max)return false;
    for(unsigned char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;
}
bool text(const std::string& s,size_t max){
    if(s.empty()||s.size()>max)return false;
    // Keep the whole list valid UTF-8 even when a hostile host signs malformed JSON string bytes.
    for(size_t i=0;i<s.size();){
        unsigned char c=static_cast<unsigned char>(s[i++]);
        if(c<0x80){if(c<32||c==127)return false;continue;}
        unsigned n=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
        if(!n||i+n>s.size())return false;
        uint32_t code=c&((1u<<(6-n))-1);
        for(unsigned k=0;k<n;++k){auto next=static_cast<unsigned char>(s[i++]);if((next&0xc0)!=0x80)return false;code=(code<<6)|(next&63);}
        if((n==1&&code<0x80)||(n==2&&code<0x800)||(n==3&&code<0x10000)||code>0x10ffff||(code>=0xd800&&code<=0xdfff))return false;
    }
    return true;
}
bool text(const json::Value& v,size_t max){return v.isString()&&text(v.string(),max);}
bool hex(const std::string& s,size_t bytes){std::vector<uint8_t> b(bytes);return id::unhex(s,b.data(),b.size());}
Reply error(int status){return {status,"{}","application/json"};}
}
bool ipv4(const std::string& s,bool loopback){
    unsigned octets[4]{};size_t pos=0;
    for(int i=0;i<4;++i){size_t start=pos;unsigned n=0;
        while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9'){n=n*10+unsigned(s[pos++]-'0');if(n>255)return false;}
        if(pos==start||pos-start>3||(pos-start>1&&s[start]=='0'))return false;
        octets[i]=n;if(i<3){if(pos>=s.size()||s[pos++]!='.')return false;}}
    if(pos!=s.size())return false;
#ifdef MUTANT_DIRECTORY_PUBLIC
    return true;
#endif
    const auto a=octets[0],b=octets[1],c=octets[2];
    if(a==127)return loopback;
    // No callback to local, shared, link-local, documentation, multicast or reserved networks.
    return a!=0&&a!=10&&a<224&&!(a==100&&b>=64&&b<=127)&&!(a==169&&b==254)&&
        !(a==172&&b>=16&&b<=31)&&!(a==192&&(b==168||b==0||b==2))&&
        !(a==198&&(b==18||b==19||(b==51&&c==100)))&&!(a==203&&b==0&&c==113);
}
bool endpoint(const std::string& url,Endpoint& e){
    if(url.compare(0,7,"http://")!=0)return false;
    auto colon=url.find(':',7);if(colon==std::string::npos)return false;
    auto slash=url.find('/',colon);auto p=url.substr(colon+1,slash==std::string::npos?slash:slash-colon-1);
    if(p.empty()||p.size()>5||p.find_first_not_of("0123456789")!=std::string::npos)return false;
    e.address=url.substr(7,colon-7);e.port=std::stoi(p);e.prefix=slash==std::string::npos?"":url.substr(slash+1);
    return ipv4(e.address,true)&&e.port>0&&e.port<=65535&&token(e.prefix,0,64);
}
bool listing(const json::Value& v,bool loopback){
    static const std::set<std::string> fields={"format","server_id","name","address","port","relay_port","prefix","region","preset","version","players","capacity"};
    // "group" is the one optional field: the tag of a region group (groupTag), 16 hex digits.
    if(!v.isObject()||v.members().size()<fields.size()||v.members().size()>fields.size()+1)return false;
    std::set<std::string> found;for(auto& m:v.members())if((!fields.count(m.first)&&m.first!="group")||!found.insert(m.first).second)return false;
    if(v.members().size()!=fields.size()+(found.count("group")?1:0))return false;
#ifndef MUTANT_DIRECTORY_GROUP
    if(found.count("group")&&!(v.get("group").isString()&&v.get("group").string().size()==16&&hex(v.get("group").string(),8)))return false;
#endif
    auto integer=[&](const char* key,int min,int max){auto& x=v.get(key);return x.isInt()&&x.integer()>=min&&x.integer()<=max;};
    const auto preset=v.get("preset").string();
    bool valid=integer("format",1,1)&&hex(v.get("server_id").string(),8)&&text(v.get("name"),64)&&
        ipv4(v.get("address").string(),loopback)&&integer("port",1,65535)&&integer("relay_port",1,65535)&&
        v.get("prefix").isString()&&token(v.get("prefix").string(),0,64)&&text(v.get("region"),32)&&
        (preset=="friends"||preset=="solo"||preset=="public")&&text(v.get("version"),64)&&
        integer("capacity",1,4096)&&integer("players",0,int(v.get("capacity").integer()));
#ifdef MUTANT_DIRECTORY_SCHEMA
    (void)valid;return true;
#else
    return valid;
#endif
}
std::string answerTarget(const json::Value& v,const std::string& challenge,const std::string& digest){
    return (v.get("prefix").string().empty()?"":"/"+v.get("prefix").string())+"/coop/directory?challenge="+challenge+"&digest="+digest;
}
std::string answerText(const std::string& challenge,const std::string& digest){return "openstrand-directory-answer-v1\n"+challenge+"\n"+digest;}
std::string groupTag(const std::string& secret){return id::sha512Hex("openstrand-region-group-v1\ntag\n"+secret).substr(0,16);}
std::string pairKey(const std::string& secret,const std::string& a,const std::string& b){
    // Order independent: both servers derive the same key. Needs the secret, so a stranger in the region cannot.
    const auto& low=a<b?a:b;const auto& high=a<b?b:a;
    return id::sha512Hex("openstrand-region-group-v1\nkey\n"+id::sha512Hex(secret)+"\n"+low+"\n"+high).substr(0,48);
}
bool parseQuery(const std::string& target,std::string& path,std::map<std::string,std::string>& params){
    params.clear();auto q=target.find('?');path=target.substr(0,q);
    if(q==std::string::npos)return true;
    const auto rest=target.substr(q+1);if(rest.empty()||rest.size()>512)return false;
    auto digit=[](char c)->int{return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;};
    auto decode=[&](const std::string& in,std::string& out){
        out.clear();
        for(size_t i=0;i<in.size();++i){
            if(in[i]=='%'){if(i+2>=in.size())return false;
                int hi=digit(in[i+1]),lo=digit(in[i+2]);if(hi<0||lo<0)return false;out+=char(hi*16+lo);i+=2;}
            else out+=in[i];}
        return true;};
    size_t pos=0;
    while(pos<=rest.size()){
        auto end=rest.find('&',pos);if(end==std::string::npos)end=rest.size();
        auto pair=rest.substr(pos,end-pos);auto eq=pair.find('=');
        if(eq==std::string::npos||eq==0)return false;
        std::string key,value;if(!decode(pair.substr(0,eq),key)||!decode(pair.substr(eq+1),value))return false;
        if(!params.emplace(key,value).second)return false;
        pos=end+1;}
    return true;
}
Request Publisher::heartbeat(const json::Value& value,const std::string& instance,int64_t now){
    Request r{"POST","/v1/heartbeat",value.dump(),{}};
    {std::lock_guard<std::mutex> g(lock_);body_=r.body;}
    for(auto& h:id::signRequest(keys_,r.method,r.target,"openstrand-directory-v1:"+instance,r.body,now,id::newNonce())){
        auto name=h.first;std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});r.headers[name]=h.second;}
    return r;
}
Reply Publisher::answer(const Request& r) const {
    std::lock_guard<std::mutex> g(lock_);
    if(body_.empty()||r.method!="GET")return error(404);
    const auto v=json::parse(body_);const auto digest=id::sha512Hex(body_);
    auto q=r.target.find("?challenge=");if(q==std::string::npos)return error(404);
    const auto challenge=r.target.substr(q+11,32);
    if(!hex(challenge,16)||r.target!=answerTarget(v,challenge,digest))return error(404);
    return {200,id::hex(id::sign(keys_,answerText(challenge,digest))),"text/plain"};
}
// The server a new player should join: the least full (players plus those placed since its last heartbeat, over capacity)
// of the region's listed servers with the player's version (and preset), full ones left out. Ties go to the lowest
// server id. The server chosen last for the same question stays chosen until another is PlaceMarginPercent points less
// full, and one peer asking again within PlaceHoldSeconds is given the same server and no second place.
Reply Directory::place(const std::map<std::string,std::string>& q,const std::string& peer,int64_t now){
    for(auto& p:q)if(p.first!="region"&&p.first!="preset"&&p.first!="version")return error(400);
    auto region=q.find("region");if(region==q.end()||!text(region->second,32))return error(400);
    auto preset=q.find("preset"),version=q.find("version");
    if(preset!=q.end()&&preset->second!="friends"&&preset->second!="solo"&&preset->second!="public")return error(400);
    if(version!=q.end()&&!text(version->second,64))return error(400);
    const std::string question=region->second+"\n"+(preset==q.end()?"":preset->second)+"\n"+(version==q.end()?"":version->second);
    std::vector<std::map<std::string,Entry>::iterator> open;
    for(auto it=entries_.begin();it!=entries_.end();++it){
        auto& v=it->second.value;
#ifndef MUTANT_DIRECTORY_PLACE_REGION
        if(v.get("region").string()!=region->second)continue;
#endif
        if(preset!=q.end()&&v.get("preset").string()!=preset->second)continue;
#ifndef MUTANT_DIRECTORY_PLACE_VERSION
        if(version!=q.end()&&v.get("version").string()!=version->second)continue;
#endif
        open.push_back(it);}
    auto taken=[](std::map<std::string,Entry>::iterator it){return it->second.reserved+it->second.value.get("players").integer();};
    auto capacity=[](std::map<std::string,Entry>::iterator it){return it->second.value.get("capacity").integer();};
    auto fill=[](std::map<std::string,Entry>::iterator it){   // taken places and capacity
        auto& v=it->second.value;return std::make_pair(int64_t(v.get("players").integer())+it->second.reserved,int64_t(v.get("capacity").integer()));};
    auto build=[&](std::map<std::string,Entry>::iterator it){
        auto row=it->second.value;row.set("owner_key",it->second.key);row.set("last_seen",it->second.seen);row.set("expires_at",it->second.seen+ExpirySeconds);return row;};
    auto answer=[&](json::Value server){auto v=json::Value::object();v.set("format",1);v.set("time",now);v.set("region",region->second);v.set("server",std::move(server));return Reply{200,v.dump()};};
    for(auto it=assigned_.begin();it!=assigned_.end();)if(now-it->second.at>=PlaceHoldSeconds||!entries_.count(it->second.server))it=assigned_.erase(it);else ++it;
    for(auto it=chosen_.begin();it!=chosen_.end();)if(!entries_.count(it->second))it=chosen_.erase(it);else ++it;
    const auto holdKey=peer+"\n"+question;
#ifndef MUTANT_DIRECTORY_PLACE_HOLD
    if(!peer.empty()){
        // The place this peer holds is its own: the server is still offered while it has room besides that place.
        auto held=assigned_.find(holdKey);
        if(held!=assigned_.end())for(auto it:open)if(it->first==held->second.server&&taken(it)-1<capacity(it))return answer(build(it));}
#endif
#ifndef MUTANT_DIRECTORY_PLACE_FULL
    open.erase(std::remove_if(open.begin(),open.end(),[&](auto it){return taken(it)>=capacity(it);}),open.end());
#endif
    if(open.empty())return answer(json::Value());
    auto best=open[0];
    for(auto it:open){
        auto a=fill(it),b=fill(best);
        // a.first/a.second < b.first/b.second, without division; equal fill: the lower server id.
        auto less=a.first*b.second-b.first*a.second;
#ifdef MUTANT_DIRECTORY_PLACE_LEAST
        less=-less;
#endif
#ifdef MUTANT_DIRECTORY_PLACE_TIE
        if(less<0||(less==0&&it->first>best->first))best=it;
#else
        if(less<0||(less==0&&it->first<best->first))best=it;
#endif
    }
    auto pick=best;
    auto last=chosen_.find(question);
    if(last!=chosen_.end()){
        for(auto it:open)if(it->first==last->second){
            auto c=fill(it),b=fill(best);
            // Stay unless the best is at least the margin less full: 100*(c/cc - b/cb) < margin.
#ifndef MUTANT_DIRECTORY_PLACE_HYSTERESIS
            if(100*(c.first*b.second-b.first*c.second)<int64_t(PlaceMarginPercent)*c.second*b.second)pick=it;
#endif
            break;}}
    chosen_[question]=pick->first;
#ifndef MUTANT_DIRECTORY_PLACE_RESERVE
    ++pick->second.reserved;
#endif
    if(!peer.empty()&&(assigned_.size()<PlaceAssignedMax||assigned_.count(holdKey)))assigned_[holdKey]={pick->first,now};
    return answer(build(pick));
}
Reply Directory::handle(const Request& r,const std::string& peer,int64_t now,const Probe& probe){
    std::unique_lock<std::mutex> g(lock_);
    if(r.method=="GET"&&r.target=="/v1/info"){
        auto v=json::Value::object();v.set("format",1);v.set("instance",instance_);v.set("time",now);v.set("heartbeat_seconds",HeartbeatSeconds);v.set("expiry_seconds",ExpirySeconds);return {200,v.dump()};}
    for(auto it=entries_.begin();it!=entries_.end();){
#ifndef MUTANT_DIRECTORY_EXPIRY
        if(now>=it->second.seen+ExpirySeconds){it=entries_.erase(it);continue;}
#endif
        ++it;}
    if(r.method=="GET"&&r.target=="/v1/servers"){
        auto v=json::Value::object(),rows=json::Value::array();v.set("format",1);v.set("time",now);
        for(auto& pair:entries_){auto row=pair.second.value;row.set("owner_key",pair.second.key);row.set("last_seen",pair.second.seen);row.set("expires_at",pair.second.seen+ExpirySeconds);rows.push(row);}
        v.set("servers",rows);return {200,v.dump()};}
    if(r.method=="GET"&&r.target.compare(0,9,"/v1/place")==0){
        std::string path;std::map<std::string,std::string> params;
        if(parseQuery(r.target,path,params)&&path=="/v1/place")return place(params,peer,now);
        if(path=="/v1/place")return error(400);}
    if(r.method!="POST"||r.target!="/v1/heartbeat")return error(404);
    if(r.body.size()>4096)return error(413);
    json::Value value;try{value=json::parse(r.body);}catch(const std::exception&){return error(400);}
    if(!listing(value,loopback_))return error(400);
#ifndef MUTANT_DIRECTORY_ADDRESS
    if(value.get("address").string()!=peer)return error(403);
#endif
    std::string signer,why;
    auto checked=signatures_.check(r.headers,r.method,r.target,r.body,"openstrand-directory-v1:"+instance_,now,signer,why);
#ifndef MUTANT_DIRECTORY_UNSIGNED
    if(checked!=id::Checker::Result::Ok)return error(401);
#else
    (void)checked;signer=id::AccountPrefix+std::string(64,'0');
#endif
    const auto key=signer.substr(8),server=value.get("server_id").string();
    auto old=entries_.find(server);
#ifndef MUTANT_DIRECTORY_OWNER
    if(old!=entries_.end()&&old->second.key!=key)return error(403);
#endif
    const auto attemptId=key+server;
    for(auto it=attempts_.begin();it!=attempts_.end();)if(it->second+id::WindowSeconds<now)it=attempts_.erase(it);else ++it;
#ifndef MUTANT_DIRECTORY_RATE
    auto attempt=attempts_.find(attemptId);if(attempt!=attempts_.end()&&now-attempt->second<15)return error(429);
#endif
    if((entries_.size()>=1024&&old==entries_.end())||(attempts_.size()>=4096&&!attempts_.count(attemptId)))return error(429);
    attempts_[attemptId]=now;
    const auto challenge=id::newNonce(),digest=id::sha512Hex(r.body);
    Endpoint e{value.get("address").string(),"",int(value.get("port").integer())};
    g.unlock(); // A slow callback must not block list reads or unrelated registrations.
    Reply answer;try{answer=probe(e,{"GET",answerTarget(value,challenge,digest),"",{}});}catch(const std::exception&){return error(502);}
    id::PublicKey pub{};id::Signature signature{};
    bool matches=id::unhex(key,pub.data(),pub.size())&&id::unhex(answer.body,signature.data(),signature.size())&&id::verify(pub,answerText(challenge,digest),signature);
#ifndef MUTANT_DIRECTORY_ANSWER
    if(answer.status!=200||!matches)return error(502);
#else
    (void)matches;
#endif
    g.lock();old=entries_.find(server);
#ifndef MUTANT_DIRECTORY_OWNER
    if(old!=entries_.end()&&old->second.key!=key)return error(403);
#endif
    if(old==entries_.end()&&entries_.size()>=1024)return error(429);
    if(old!=entries_.end()&&old->second.seen>now)return error(409);
    entries_[server]={value,key,now};return {200,"{\"format\":1,\"expires_at\":"+std::to_string(now+ExpirySeconds)+"}"};
}
}
