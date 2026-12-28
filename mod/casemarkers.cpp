#include "casemarkers.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::casemarkers {
namespace {
// FNV-1a over the case id: the same case always gets the same marker and pin.
uint64_t hash(const std::string& s){return common::fnv1a64(s,common::Fnv64ShortBasis);}
std::u16string number(int64_t n){
    std::string s=std::to_string(n);std::u16string w;for(char c:s)w.push_back(char16_t(static_cast<unsigned char>(c)));return w;
}
std::u16string hex4(uint64_t n){
    char b[16];std::snprintf(b,sizeof b,"%llx",static_cast<unsigned long long>(n&0xffff));
    std::u16string w;for(const char* p=b;*p;++p)w.push_back(char16_t(*p));return w;
}
// UTF-8 to UTF-16, control characters dropped (a server's name must not break the label).
std::u16string clean(const std::string& s){
    std::u16string out;
    for(size_t i=0;i<s.size();){
        const unsigned c=static_cast<unsigned char>(s[i]);
        uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}
        else if((c&0xe0)==0xc0){cp=c&0x1f;n=2;}
        else if((c&0xf0)==0xe0){cp=c&0x0f;n=3;}
        else if((c&0xf8)==0xf0){cp=c&0x07;n=4;}
        else{++i;continue;}
        if(i+n>s.size())break;
        bool ok=true;
        for(size_t k=1;k<n;++k){const unsigned cc=static_cast<unsigned char>(s[i+k]);if((cc&0xc0)!=0x80){ok=false;break;}cp=(cp<<6)|(cc&0x3f);}
        i+=n;if(!ok)continue;
        if(cp<0x20||(cp>=0x7f&&cp<0xa0))continue;
        if(cp=='<'||cp=='>'||cp=='{'||cp=='}')continue;   // the name tag's markup characters
        if(cp>=0x10000){cp-=0x10000;out.push_back(char16_t(0xd800+(cp>>10)));out.push_back(char16_t(0xdc00+(cp&0x3ff)));}
        else out.push_back(char16_t(cp));
    }
    return out;
}
bool inside(const std::array<double,3>& a){return std::isfinite(a[0])&&std::isfinite(a[1])&&std::isfinite(a[2]);}
double distance(const std::array<double,3>& a,const std::array<double,3>& b){
    const double dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2];return std::sqrt(dx*dx+dy*dy+dz*dz);}
// The name a ground case was dropped by: the holder's when the ledger names one, else the case's owner.
std::u16string droppedBy(const Case& c,const Input& in){
    if(!c.holderName.empty())return clean(c.holderName);
    auto it=in.names.find(c.owner);if(it!=in.names.end())return it->second;
    it=in.names.find(c.holder);if(it!=in.names.end())return it->second;
    return {};
}
bool friendHolds(const Friend& f,const Case& c){
#ifndef MUTANT_CASEMARKERS_MINE
    if(c.mine)return false;   // his own, also where a friend has the same name
#endif
    if(!c.holder.empty()&&!f.id.empty()&&c.holder==f.id)return true;
    if(!c.holderName.empty()&&!f.name.empty()&&f.name==clean(c.holderName))return true;
    return false;
}
}
std::u16string caseTag(int unit){
    std::u16string w=u"Case ";w+=number(int64_t(unit)+1);return w;
}
std::u16string groundLabel(int unit,const std::u16string& name){
    std::u16string w=caseTag(unit);
    if(!name.empty()){w+=u" . dropped by ";w+=name;}
    return w;
}
std::u16string friendLabel(const std::vector<int>& units){
    std::vector<int> sorted=units;std::sort(sorted.begin(),sorted.end());
    sorted.erase(std::unique(sorted.begin(),sorted.end()),sorted.end());
    std::u16string w=u"carries case ";
    for(size_t i=0;i<sorted.size();++i){if(i)w+=u", ";w+=number(int64_t(sorted[i])+1);}
    return w;
}
std::u16string pinLabel(uint64_t mission,int unit,const std::map<uint64_t,uint64_t>& numbers){
    std::u16string w=u"Order ";
    auto it=numbers.find(mission);
    if(it!=numbers.end()&&it->second)w+=number(int64_t(it->second));
    else w+=hex4(mission);
    w+=u" case ";w+=number(int64_t(unit)+1);w+=u" (ground)";
    return w;
}
uint64_t markId(const std::string& caseId){return 0x434d000000000000ull|(hash(caseId)&0xffffffffffffull);}
uint64_t pinId(const std::string& caseId){return 0x4d43000000000000ull|(hash(caseId)&0xffffffffffffull);}
Result Tracker::update(const Input& in){
    Result r;
    std::vector<std::pair<double,Marker>> near;
    for(const auto& c:in.cases){
        if(c.unit<0||!c.mission||!in.orders.count(c.mission))continue;
        if(c.where!="ground"||!inside(c.at))continue;
        const auto name=droppedBy(c,in);
        Pin pin;pin.key=pinId(c.id);pin.at=c.at;pin.label=pinLabel(c.mission,c.unit,in.numbers);pin.mission=c.mission;pin.unit=c.unit;
        pin.area=c.area<0||c.area>65535?0:uint32_t(c.area);
        r.pins.push_back(pin);
#ifndef MUTANT_CASEMARKERS_RANGE
        if(!in.porterKnown||distance(c.at,in.porter)>GroundRange)continue;
#endif
        Marker m;m.key=markId(c.id);m.at=c.at;m.label=groundLabel(c.unit,name);
        near.push_back({in.porterKnown?distance(c.at,in.porter):0.0,m});}
    std::sort(near.begin(),near.end(),[](const auto& a,const auto& b){return a.first!=b.first?a.first<b.first:a.second.key<b.second.key;});
    for(auto& n:near){if(r.ground.size()>=MaxMarkers)break;r.ground.push_back(std::move(n.second));}
    std::sort(r.pins.begin(),r.pins.end(),[](const Pin& a,const Pin& b){return a.key<b.key;});
#ifndef MUTANT_CASEMARKERS_PIN_KEEP
    {
        std::set<uint64_t> before,after;
        for(auto& p:last_)before.insert(p.key);
        for(auto& p:r.pins)after.insert(p.key);
        for(uint64_t k:after)if(!before.count(k))r.added.push_back(k);
        for(uint64_t k:before)if(!after.count(k))r.removed.push_back(k);
    }
#endif
    last_=r.pins;
    // A friend holding cases of an order under way: text on his existing marker, never one of the mod's markers.
    std::map<uint64_t,std::vector<int>> held;
    for(const auto& c:in.cases){
        if(c.where!="porter"||c.unit<0||!c.mission||!in.orders.count(c.mission))continue;
        for(const auto& f:in.friends)if(friendHolds(f,c))held[f.key].push_back(c.unit);}
    for(auto& [key,units]:held){FriendTag t;t.key=key;t.text=friendLabel(units);r.friends.push_back(std::move(t));}
    std::sort(r.friends.begin(),r.friends.end(),[](const FriendTag& a,const FriendTag& b){return a.key<b.key;});
    return r;
}
namespace {
std::string utf8(const std::u16string& w){
    std::string o;
    for(size_t i=0;i<w.size();++i){uint32_t c=w[i];
        if(c>=0xd800&&c<0xdc00&&i+1<w.size()&&w[i+1]>=0xdc00&&w[i+1]<0xe000){c=0x10000+((c-0xd800)<<10)+(w[i+1]-0xdc00);++i;}
        if(c<0x20||c=='"'){o+='?';continue;}
        if(c<0x80)o+=char(c);
        else if(c<0x800){o+=char(0xc0|(c>>6));o+=char(0x80|(c&0x3f));}
        else if(c<0x10000){o+=char(0xe0|(c>>12));o+=char(0x80|((c>>6)&0x3f));o+=char(0x80|(c&0x3f));}
        else{o+=char(0xf0|(c>>18));o+=char(0x80|((c>>12)&0x3f));o+=char(0x80|((c>>6)&0x3f));o+=char(0x80|(c&0x3f));}}
    return o;}
std::string place(const std::array<double,3>& a){
    char b[96];std::snprintf(b,sizeof b,"%.0f,%.0f,%.0f",a[0],a[1],a[2]);return b;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%016llx",static_cast<unsigned long long>(v));return b;}
}
std::vector<std::string> changeLines(const Result& r,std::string& last){
    std::vector<std::string> out;
    for(auto k:r.added)for(auto& p:r.pins)if(p.key==k){out.push_back("CASEMARK pin added "+hex(k)+" \""+utf8(p.label)+"\" at "+place(p.at));break;}
    for(auto k:r.removed)out.push_back("CASEMARK pin removed "+hex(k));
    std::string marks;
    for(auto& m:r.ground){if(!marks.empty())marks+="; ";marks+="\""+utf8(m.label)+"\" at "+place(m.at);}
#ifndef MUTANT_CASEMARKERS_LOG_EVERY
    if(marks!=last)
#endif
    {last=marks;out.push_back("CASEMARK marks "+std::to_string(r.ground.size())+(marks.empty()?std::string():": "+marks));}
    return out;
}
}
