#include "livebuild.h"
#include "image.h"
#include "fast_timers.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace mod::livebuild {
uint8_t netType(char letter,const std::string& st){
    // The Net variant of each kind (own_strand.cpp letter, read the other way): safe house 4, post 7, watchtower 10,
    // catapult 13, charger 16, rain shelter 19, zipline 23, ladder 26, rope 29, bridge 30 m 32 / 45 m 35, chiral bridge 42,
    // jump stand 45.
    switch(letter){
        case 's':return 4;case 'p':return 7;case 'w':return 10;case 'a':return 13;case 'c':return 16;case 'n':return 19;
        case 'z':return 23;case 'l':return 26;case 'r':return 29;case 'g':return 42;case 'j':return 45;
#ifndef MUTANT_LIVEBUILD_BRIDGE
        case 'b':return st=="30"?32:35;
#else
        case 'b':return 35;
#endif
        default:return 0;
    }
}
std::array<float,9> rotationOf(double rxDegrees,double ryDegrees,double rzDegrees){
    // The game reads ry = asin(-m02), rx = atan2(m12, m22), rz = atan2(m01, m00) from the rows m: so m is this.
    const double k=3.14159265358979323846/180;
    const double x=rxDegrees*k,y=ryDegrees*k,z=rzDegrees*k,cx=std::cos(x),sx=std::sin(x),cy=std::cos(y),sy=std::sin(y),cz=std::cos(z),sz=std::sin(z);
#ifndef MUTANT_LIVEBUILD_ROTATION
    return {float(cy*cz),float(cy*sz),float(-sy),
            float(sx*sy*cz-cx*sz),float(sx*sy*sz+cx*cz),float(sx*cy),
            float(cx*sy*cz+sx*sz),float(cx*sy*sz-sx*cz),float(cx*cy)};
#else
    return {float(cz),float(sz),0,float(-sz),float(cz),0,0,0,1};
#endif
}
Rope ropeOf(int64_t pitch,int64_t heading,int64_t length,int64_t exp){
    Rope r;
    const float k=0.017453292f;
    const float angles=std::pow(10.0f,float(std::clamp<int64_t>(exp,0,18))),lengths=std::pow(10.0f,float(exp<=0?2:std::min<int64_t>(exp,18)));
    const float l=float(length)/lengths;
#ifndef MUTANT_LIVEBUILD_ROPE_ZERO
    if(!(l>0)||!std::isfinite(l))return r;
#endif
    const float p=(float(pitch)/angles)*k,h=(float(heading)/angles)*k;
    r.length=l;
#ifndef MUTANT_LIVEBUILD_ROPE_AXES
    r.direction={-(std::sin(h)*std::cos(p)),std::cos(h)*std::cos(p),std::sin(p)};
#else
    r.direction={std::cos(h)*std::cos(p),std::sin(h)*std::cos(p),std::sin(p)};
#endif
    return r;
}
float angleOf(uint8_t netType,int64_t a,int64_t exp){
    // 0x2c5f850, cases 9 (bridges), 0x14 (chiral bridge) and 0x15 (jump stand): degrees to radians by 0.017453292.
    const float k=0.017453292f;
    if(netType>=30&&netType<=35){
#ifndef MUTANT_LIVEBUILD_ANGLE_SCALE
        if(exp<1)return float(a)*0.001f*k;
#endif
        return float(a)/std::pow(10.0f,float(std::min<int64_t>(std::max<int64_t>(exp,0),18)))*k;}
    return float(a)/std::pow(10.0f,float(std::clamp<int64_t>(exp,0,18)))*k;
}
namespace {
bool number(const json::Value& v,double& out){if(v.isInt()){out=double(v.integer());return true;}return false;}
}
Answer parse(const std::string& body){
    Answer a;
    try{
        auto d=json::parse(body);
        if(d.get("format").integer()!=1||!d.get("version").isString())return a;
        a.version=d.get("version").string();a.full=d.get("full").boolean();a.more=d.get("more").boolean();
        const auto& t=mod::activeTimers();
        a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.liveBuildWaitMinMs),int64_t(t.liveBuildWaitMaxMs)));
        for(auto& o:d.get("objects").items()){
            Piece p;p.id=o.get("id").string();p.said=o.get("said").integer()==1;
#ifndef MUTANT_SOCIAL_PARSE
            p.social.creator=o.get("c").string();p.social.name=o.get("builder_name").string();p.social.likes=o.get("lp").integer(-1);
#endif
            const std::string t=o.get("t").string();
            p.type=t.size()==1?netType(t[0],o.get("st").string()):0;
            auto& l=o.get("l").items();auto& r=o.get("r").items();double pos[3],rot[3]={0,0,0};
            bool good=!p.id.empty()&&p.id.size()<=64&&p.type&&l.size()==3;
            for(int i=0;good&&i<3;++i)good=number(l[i],pos[i]);
            for(int i=0;good&&i<3&&r.size()==3;++i)good=number(r[i],rot[i]);
            if(!good){++a.skipped;continue;}
            // The game's own reading: l / 10^exp, an exp of zero or less counts as 2; angles are degrees x 10^5.
            int64_t e=o.get("exp").integer();if(e<=0)e=2;if(e>18)e=18;const double scale=std::pow(10.0,double(e));
            for(int i=0;i<3;++i)p.at.position[i]=pos[i]/scale;
            p.at.rotation=rotationOf(rot[0]/1e5,rot[1]/1e5,rot[2]/1e5);
#ifndef MUTANT_LIVEBUILD_ROPE_UNREAD
            if(isRope(p.type)){const auto& ri=o.get("ri");
                if(ri.isObject()&&ri.get("p").isInt()&&ri.get("h").isInt()&&ri.get("l").isInt())
                    p.rope=ropeOf(ri.get("p").integer(),ri.get("h").integer(),ri.get("l").integer(),o.get("exp").integer());}
#endif
            if(isRope(p.type))p.data=structures::KindData{p.rope.length,p.rope.direction[0],p.rope.direction[1],p.rope.direction[2]};
            else if(structures::isAngled(p.type)){
                float angle=0;const auto& bi=o.get("bi");
#ifndef MUTANT_LIVEBUILD_ANGLE_UNREAD
                if(bi.isObject()&&bi.get("a").isInt())angle=angleOf(p.type,bi.get("a").integer(),o.get("exp").integer());
#endif
                if(!std::isfinite(angle)||std::fabs(angle)>3.14159265f)angle=0;   // a jump stand past pi would be taken down
                p.data=structures::KindData{0,angle,0,0};}
            a.pieces.push_back(p);}
        for(auto& v:d.get("removed").items())if(v.isString()&&!v.string().empty()&&v.string().size()<=64)a.removed.push_back(v.string());
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
unsigned onlySaid(Answer& a){
    const auto all=a.pieces.size();
#ifndef MUTANT_LIVEBUILD_SAID
    a.pieces.erase(std::remove_if(a.pieces.begin(),a.pieces.end(),[](const Piece& p){return !p.said;}),a.pieces.end());
#endif
    return unsigned(all-a.pieces.size());
}
uint64_t delayAfter(const Answer& a,unsigned& failures){
    if(a.read){failures=0;return a.waitMs;}
    const auto& t=mod::activeTimers();
    failures=std::min(failures+1,6u);return std::min<uint64_t>(t.liveBuildFailWaitMs<<(failures-1),t.liveBuildWaitMaxMs);
}
Reader::Reader(Get get,std::function<void(const std::string&)> log):get_(std::move(get)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Reader::~Reader(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
std::vector<Answer> Reader::take(){std::lock_guard<std::mutex> g(lock_);std::vector<Answer> out;out.swap(answers_);return out;}
void Reader::run(){
    unsigned failures=0;bool told=false;std::string since;
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        g.unlock();
        Result r;try{r=get_(since);}catch(const std::exception&){r=Result{};}
        Answer a;if(r.status==200)a=parse(r.body);
        if(a.read&&!told){told=true;log_("LIVEBUILD the server lists "+std::to_string(a.pieces.size())+" structures of other players\n");}
        if(!a.read&&r.status&&r.status!=200&&failures==0)log_("LIVEBUILD read refused: status "+std::to_string(r.status)+"\n");
        reads_.fetch_add(1,std::memory_order_relaxed);
        const uint64_t wait=delayAfter(a,failures);
        g.lock();
        if(a.read){
            if(answers_.size()>=AnswersKept){answers_.clear();since.clear();}   // not taken: read everything again next time
            else{since=a.version;answers_.push_back(std::move(a));}}
        wake_.wait_for(g,std::chrono::milliseconds(wait),[&]{return stop_;});
    }
}
void Plan::take(const Answer& a){
    if(!a.read)return;
    version_=a.version;
    if(a.full){
        std::map<std::string,Piece> next;for(auto& p:a.pieces)next[p.id]=p;
#ifndef MUTANT_LIVEBUILD_FULL_KEEPS
        for(auto& w:wanted_)if(!next.count(w.first))drop_.insert(w.first);   // made from an older read, gone since
#endif
        wanted_=std::move(next);}
    else for(auto& p:a.pieces){wanted_[p.id]=p;drop_.erase(p.id);givenUp_.erase(p.id);tries_.erase(p.id);askedAt_.erase(p.id);}
    for(auto& id:a.removed){
#ifndef MUTANT_LIVEBUILD_REMOVED_KEPT
        wanted_.erase(id);drop_.insert(id);
#endif
    }
}
Step Plan::step(const std::vector<Seen>& records,const std::array<double,3>& porter,bool porterKnown,uint64_t now){
    Step s;std::map<std::string,std::vector<const Seen*>> held;
    for(auto& r:records)if(!r.online.empty())held[r.online].push_back(&r);
    for(auto& h:held)if(h.second.size()>1)++s.twice;
    // One online id held twice: the game's own find built a structure the mod had built (it does not look for the id
    // first). The mod's copies go, the game's stays; with none of the game's, the mod's first stays.
    for(auto& h:held){
        if(h.second.size()<2)continue;
        std::vector<const Seen*> ours;bool theirs=false;
        for(auto* r:h.second){
            if(r->state==Removing)continue;
            auto m=made_.find(r->id);
            if(r->owner==2&&m!=made_.end()&&m->second==h.first)ours.push_back(r);else theirs=true;}
        std::sort(ours.begin(),ours.end(),[](const Seen* a,const Seen* b){return a->id<b->id;});
#ifndef MUTANT_LIVEBUILD_TWICE_KEPT
        for(size_t i=theirs?0:1;i<ours.size();++i){s.extra.push_back(*ours[i]);made_.erase(ours[i]->id);}
#endif
    }
    std::set<std::string> standing;   // held by at least one record the game is not taking down
    for(auto& r:records)
#ifndef MUTANT_LIVEBUILD_REMOVING_STANDS
        if(!r.online.empty()&&r.state!=Removing)standing.insert(r.online);
#else
        if(!r.online.empty())standing.insert(r.online);
#endif
    // Taken down: only the Net copies of what was removed (never the player's own, never the game's).
    for(auto it=drop_.begin();it!=drop_.end();){
        auto h=held.find(*it);
        // Asked of the game a moment ago and not there yet: it is taken down when it appears.
        if(h==held.end())if(auto a=askedAt_.find(*it);a!=askedAt_.end()&&now<a->second+mod::activeTimers().liveBuildRetryMs){++it;continue;}
        if(h!=held.end())for(auto* r:h->second)
#ifndef MUTANT_LIVEBUILD_REMOVE_OWN
            if(r->owner==2)
#endif
                s.remove.push_back(*r);
        tries_.erase(*it);askedAt_.erase(*it);givenUp_.erase(*it);it=drop_.erase(it);}
    // Built: what is wanted and not held, nearest first, within reach of the porter.
    std::vector<std::pair<double,const Piece*>> order;
    for(auto& w:wanted_){
        if(standing.count(w.first)){   // it stands (ours, or the game's own); kept once it has stood a while since asked
            auto a=askedAt_.find(w.first);
#ifndef MUTANT_LIVEBUILD_STOOD_ONCE_KEPT
            if(a!=askedAt_.end()&&now<a->second+KeptAfterWaits*mod::activeTimers().liveBuildRetryMs)continue;
#else
            (void)a;
#endif
            tries_.erase(w.first);askedAt_.erase(w.first);continue;}
        if(held.count(w.first)&&!askedAt_.count(w.first))continue;   // the game's own being taken down: not ours to make
        double d=0;
        if(porterKnown){double dx=w.second.at.position[0]-porter[0],dy=w.second.at.position[1]-porter[1];d=std::sqrt(dx*dx+dy*dy);
#ifndef MUTANT_LIVEBUILD_FAR
            if(d>NearMetres)continue;
#endif
        }
        order.push_back({d,&w.second});}
    std::sort(order.begin(),order.end(),[](auto& a,auto& b){return a.first!=b.first?a.first<b.first:a.second->id<b.second->id;});
    for(auto& o:order){
        const std::string& id=o.second->id;
        if(givenUp_.count(id))continue;
#ifndef MUTANT_LIVEBUILD_RETRY_AT_ONCE
        if(auto a=askedAt_.find(id);a!=askedAt_.end()&&now<a->second+mod::activeTimers().liveBuildRetryMs)continue;   // asked: give the game time
#endif
        if(tries_[id]>=TriesPerPiece){givenUp_.insert(id);s.givenUp.push_back(id);continue;}
        if(s.build.size()>=BuildsPerStep)break;
        ++tries_[id];askedAt_[id]=now;s.build.push_back(*o.second);}
    return s;
}
bool takeDown(const Read& read,const Write& write,mod::ImageBase base,const Seen& c){
    uint32_t id=0;uint8_t owner=0,flags[2]={};
    if(!c.object||!read(c.object+0x30,&id,4)||id!=c.id||!read(c.object+0xb2,&owner,1)||owner!=2||!read(c.object+0xaa,flags,2))return false;
    if((flags[0]&0x40)||(flags[1]&1))return false;   // marked already
    const uint64_t empty=base+EmptyString;
#ifndef MUTANT_LIVEBUILD_TWICE_ID_KEPT
    if(!write(c.object+0xb8,&empty,8))return false;
#else
    (void)empty;
#endif
    const uint8_t marked[2]={uint8_t(flags[0]|0x40),uint8_t(flags[1]|1)};
    return write(c.object+0xaa,marked,2);
}
}
