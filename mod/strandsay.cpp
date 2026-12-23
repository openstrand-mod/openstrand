#include "strandsay.h"
#include "../common/json.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod::strandsay {
namespace {
constexpr double Pi=3.14159265358979323846;
constexpr int64_t Exp=4;                    // tenths of a millimetre, and ten-thousandths of a degree for a rope's line and an angle
int64_t whole(double v){return int64_t(std::llround(v));}
double distance(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
}
bool idText(const std::string& id,char letter){
    if(id.size()!=13||id[0]!=letter)return false;
    return std::all_of(id.begin(),id.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z');});
}
std::string object(const own_strand::Structure& s){
    const auto& r=s.record;const char letter=own_strand::letter(r.type);
#ifndef MUTANT_STRANDSAY_ANYONE
    if(!own_strand::mine(s))return {};
#endif
    if(!letter||!idText(s.online,letter))return {};
    const auto& m=r.at.rotation;const double scale=std::pow(10.0,double(Exp)),degrees=180/Pi;
    for(double v:r.at.position)if(!std::isfinite(v)||std::fabs(v)>1e6)return {};
    for(float v:m)if(!std::isfinite(v))return {};
    auto o=json::Value::object();o.set("id",s.online);o.set("t",std::string(1,letter));
    if(letter=='b')o.set("st",r.type>=30&&r.type<=32?"30":"45");
    o.set("px",whole(r.at.position[0]*scale));o.set("py",whole(r.at.position[1]*scale));o.set("pz",whole(r.at.position[2]*scale));
    // The rows the game's own reading takes apart (livebuild.h rotationOf is the way back).
#ifndef MUTANT_STRANDSAY_ROTATION
    o.set("rx",whole(std::atan2(double(m[5]),double(m[8]))*degrees*1e5));o.set("ry",whole(std::asin(std::clamp(-double(m[2]),-1.0,1.0))*degrees*1e5));o.set("rz",whole(std::atan2(double(m[1]),double(m[0]))*degrees*1e5));
#else
    o.set("rx",0);o.set("ry",0);o.set("rz",whole(std::atan2(double(m[1]),double(m[0]))*degrees*1e5));
#endif
    o.set("exp",Exp);
    if(structures::isRope(r.type)){
#ifndef MUTANT_STRANDSAY_ROPE
        if(!r.kind)return {};
#else
        if(!r.kind)return o.dump();
#endif
        const auto& k=*r.kind;const double length=k[0],p=std::asin(std::clamp(double(k[3]),-1.0,1.0)),h=std::atan2(-double(k[1]),double(k[2]));
        if(!(length>0)||!std::isfinite(length)||!std::isfinite(p)||!std::isfinite(h))return {};
        auto ri=json::Value::object();ri.set("p",whole(p*degrees*scale));ri.set("h",whole(h*degrees*scale));ri.set("l",whole(length*scale));o.set("ri",ri);
    }else if(structures::isAngled(r.type)){
        if(!r.kind||!std::isfinite((*r.kind)[1]))return {};
        auto bi=json::Value::object();bi.set("a",whole(double((*r.kind)[1])*degrees*scale));o.set("bi",bi);
    }
    return o.dump();
}
std::optional<std::string> Say::look(const std::vector<own_strand::Structure>& all,const std::array<double,3>& porter,bool porterKnown,uint64_t now){
    if(waiting_||now<next_)return std::nullopt;
    next_=now+LookMs;
    std::set<std::string> here;std::string objects;sent_.clear();gone_.clear();
    for(auto& s:all){
        if(s.online.empty()||s.owner!=own_strand::Player)continue;
        here.insert(s.online);
        if(known_.count(s.online)||!listed_||sent_.size()>=PerCall)continue;
        const auto text=object(s);if(text.empty())continue;
        objects+=(objects.empty()?"":",")+text;sent_.push_back({s.online,s.record.at.position});
    }
    std::string gone;
    for(auto& [id,k]:known_){
        if(here.count(id)){k.missing=0;continue;}
#ifndef MUTANT_STRANDSAY_FAR
        if(!porterKnown||distance(k.at,porter)>NearMetres){k.missing=0;continue;}   // from afar nobody can tell
#else
        (void)porter;(void)porterKnown;
#endif
#ifndef MUTANT_STRANDSAY_ONE_LOOK
        if(++k.missing<MissingLooks||gone_.size()>=PerCall)continue;
#endif
        gone+=(gone.empty()?"\"":",\"")+id+"\"";gone_.push_back(id);
    }
    if(listed_&&sent_.empty()&&gone_.empty())return std::nullopt;
    waiting_=true;
    return "{\"format\":1,\"list\":"+std::string(listed_?"false":"true")+",\"objects\":["+objects+"],\"gone\":["+gone+"]}";
}
bool Say::answered(int status,const std::string& body,uint64_t now){
    waiting_=false;
    std::set<std::string> taken,refusedIds;bool good=status==200;
    if(good)try{
        const auto d=json::parse(body);good=d.get("format").integer()==1;
        for(auto& v:d.get("taken").items())taken.insert(v.string());
        for(auto& v:d.get("refused").items())refusedIds.insert(v.string());
        if(good&&!listed_){
            // What this player said here before (another start of the game): known, so that what is gone since is noticed when he comes by.
            for(auto& o:d.get("mine").items()){
                const auto& l=o.get("l").items();const auto id=o.get("id").string();if(id.empty()||l.size()!=3)continue;
                int64_t e=o.get("exp").integer();if(e<=0)e=2;
                Known k;for(int i=0;i<3;++i)k.at[size_t(i)]=double(l[size_t(i)].integer())/std::pow(10.0,double(std::min<int64_t>(e,18)));
                known_[id]=k;}
            listed_=true;}
    }catch(const std::exception&){good=false;}
    if(!good){
#ifndef MUTANT_STRANDSAY_HAMMER
        next_=now+std::min(FailMs<<std::min(failures_,3u),FailMaxMs);
#endif
        ++failures_;return false;}
    failures_=0;
    for(auto& [id,at]:sent_){
        const bool no=refusedIds.count(id)!=0;
        if(!no&&!taken.count(id))continue;                       // not answered: said again with the next look
        Known k;k.at=at;k.refused=no;known_[id]=k;++(no?refused:added);}   // a refused one is not said again by this start of the game
    for(auto& id:gone_){known_.erase(id);++removed;}
    sent_.clear();gone_.clear();
    return true;
}
}
