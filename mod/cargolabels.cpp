#include "cargolabels.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <tuple>
namespace mod::cargolabels {
std::optional<Show> showOf(const std::string& s){
    if(s=="all")return Show::All;
    if(s=="few")return Show::Few;
    if(s=="none")return Show::None;
    return std::nullopt;}
std::vector<uint64_t> hidden(const std::vector<Case>& cases,Show show){
    std::vector<uint64_t> v;if(show==Show::All)return v;
    // The one that stays is the lowest handle, not the nearest one: the label does not jump about while he walks.
    std::map<std::tuple<uint32_t,uint32_t,uint64_t>,uint64_t> stays;
    auto on=[](const Case& c){return c.handle&&(c.on==Cart||c.on==Truck||c.on==Bike);};
    if(show==Show::Few)for(auto& c:cases)if(on(c)){auto& s=stays[{c.carrier,c.item,c.order}];if(!s||c.handle<s)s=c.handle;}
    for(auto& c:cases)if(on(c)&&(show==Show::None||stays[{c.carrier,c.item,c.order}]!=c.handle))v.push_back(c.handle);
    std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());if(v.size()>Most)v.resize(Most);
    return v;}
bool Board::Picture::has(uint64_t h) const {return std::binary_search(handles.begin(),handles.begin()+count,h);}
void Board::publish(const std::vector<uint64_t>& v){
    const unsigned at=current_.load(std::memory_order_relaxed);const auto& old=slots_[at];
    if(old.count==v.size()&&std::equal(v.begin(),v.end(),old.handles.begin()))return;
    const unsigned next=(at+1)%slots_.size();auto& p=slots_[next];p.count=uint32_t(std::min(v.size(),Most));std::copy_n(v.begin(),p.count,p.handles.begin());
    current_.store(next,std::memory_order_release);}
Counts apply(uint8_t* records,int32_t count,const Board::Picture& hide){
    Counts c;if(!records||count<=0||count>4096)return c;
    c.records=uint32_t(count);
    for(int32_t i=0;i<count;++i){
        uint8_t* r=records+size_t(i)*RecordSize;if(!cargo(r[RecordKind]))continue;
        const uint8_t* m=nullptr;std::memcpy(&m,r+RecordMarker,sizeof m);if(!m||m[MarkerType]!=BaggageMarker)continue;
        ++c.cargo;
        uint64_t id=0;std::memcpy(&id,r+RecordId,sizeof id);
        if(!hide.count||!ours(r[RecordKind])||(m[MarkerState]&Reached)||!hide.has(id))continue;
        r[RecordKind]=0;++c.hidden;}   // as the game itself does with one it leaves out
    return c;}
}
