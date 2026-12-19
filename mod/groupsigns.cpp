#include "groupsigns.h"
#include "discovery.h"
#include "codepins.h"
#include "fast_timers.h"
#include "livebuild.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::groupsigns {
namespace {
bool number(const json::Value& v,double& out){if(v.isInt()){out=double(v.integer());return true;}return false;}
bool text(const json::Value& v,std::string& out,size_t most){if(!v.isString()||v.string().size()>most)return false;out=v.string();return true;}
bool comment(const json::Value& c,Comment& out){
    if(!c.isObject())return false;
    auto& p=c.get("p").items();
#ifndef MUTANT_GROUPSIGNS_PHRASES
    if(p.empty()||p.size()>MaxPhrases)return false;   // a base phrase at least; the game reads each as a u16 id
#endif
    for(auto& v:p){if(!v.isInt()||v.integer()<0||v.integer()>0xffff)return false;out.phrases.push_back(uint16_t(v.integer()));}
    if(c.has("wr")&&!text(c.get("wr"),out.writer,MaxText))return false;
    if(c.has("r")&&!text(c.get("r"),out.reference,MaxText))return false;
    const int64_t pi=c.has("pi")?c.get("pi").integer(-1):-1;if(pi<-1||pi>=int64_t(MaxComments))return false;out.parent=int8_t(pi);
    out.deleted=c.get("d").boolean(false);
    out.likes=int32_t(std::clamp<int64_t>(c.get("lp").integer(0),0,999999999));
    return true;
}
}
Answer parse(const std::string& body){
    Answer a;
    try{
        auto d=json::parse(body);
        if(d.get("format").integer()!=1||!d.get("version").isString())return a;
        a.version=d.get("version").string();a.full=d.get("full").boolean();a.more=d.get("more").boolean();
        const auto& t=mod::activeTimers();
        a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.groupSignsWaitMinMs),int64_t(t.groupSignsWaitMaxMs)));
        for(auto& o:d.get("signs").items()){
            Sign s;bool good=o.get("t").string()=="t"&&text(o.get("id"),s.id,MaxText)&&s.id.size()>=2&&text(o.get("c"),s.creator,MaxText)&&!s.creator.empty()
                            &&text(o.get("st"),s.kind,MaxText)&&!s.kind.empty();
            auto& l=o.get("l").items();auto& r=o.get("r").items();auto& m=o.get("m").items();double pos[3],rot[3]={0,0,0};
            good=good&&l.size()==3;
            for(int i=0;good&&i<3;++i)good=number(l[i],pos[i]);
            for(int i=0;good&&i<3&&r.size()==3;++i)good=number(r[i],rot[i]);
            if(good&&m.size()==3&&m[2].isInt()&&m[2].integer()>=0&&m[2].integer()<=0xffffffffll)s.area=uint32_t(m[2].integer());
            auto& cm=o.get("cm").items();good=good&&cm.size()<=MaxComments;
            for(size_t i=0;good&&i<cm.size();++i){Comment c;good=comment(cm[i],c);s.comments.push_back(std::move(c));}
            if(!good){++a.skipped;continue;}
            // The game's own reading (0x3468f00): l / 10^exp, an exp of zero or less counts as 2; angles are degrees x 10^5.
            int64_t e=o.get("exp").integer();
#ifndef MUTANT_GROUPSIGNS_EXP
            if(e<=0)e=2;
#endif
            e=std::min<int64_t>(e,18);
            const double scale=std::pow(10.0,double(e));
            for(int i=0;i<3;++i)s.at.position[i]=pos[i]/scale;
            s.at.rotation=livebuild::rotationOf(rot[0]/1e5,rot[1]/1e5,rot[2]/1e5);
            a.signs.push_back(std::move(s));}
        for(auto& v:d.get("removed").items())if(v.isString()&&!v.string().empty()&&v.string().size()<=MaxText)a.removed.push_back(v.string());
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
uint64_t delayAfter(const Answer& a,unsigned& failures){
    if(a.read){failures=0;return a.waitMs;}
    const auto& t=mod::activeTimers();
    failures=std::min(failures+1,6u);return std::min<uint64_t>(t.groupSignsFailWaitMs<<(failures-1),t.groupSignsWaitMaxMs);
}
std::vector<int32_t> likesOf(const Sign& s){
    std::vector<int32_t> out;for(auto& c:s.comments)out.push_back(c.deleted?-1-c.likes:c.likes);return out;}
std::vector<Held> readHeld(const Read& read,uint64_t manager){
    std::vector<Held> out;uint32_t count=0;uint64_t list=0;
    if(!manager||!read(manager+0x28,&count,4)||!read(manager+0x30,&list,8)||count>MaxHeld||(count&&!list))return out;
    std::vector<uint64_t> signs(count);if(count&&!read(list,signs.data(),8*size_t(count)))return out;
    for(uint32_t i=0;i<count;++i){
        uint8_t raw[0x88];if(!signs[i]||!read(signs[i],raw,sizeof raw))continue;
        Held h;h.address=signs[i];h.index=i;std::memcpy(h.position.data(),raw+8,24);
        uint32_t owner=0;std::memcpy(&owner,raw+0x74,4);h.owner=uint8_t(std::min<uint32_t>(owner,255));h.kind=raw[0x80];
        uint64_t chars=0;std::memcpy(&chars,raw+0x50,8);uint32_t n=0;
        if(chars&&read(chars-8,&n,4)&&n<=MaxText&&n){h.id.resize(n);if(!read(chars,h.id.data(),n))h.id.clear();}
        out.push_back(std::move(h));}
    return out;
}
void Plan::take(const Answer& a){
    if(!a.read)return;
    if(a.full){
        std::map<std::string,Sign> next;for(auto& s:a.signs)next[s.id]=s;
#ifndef MUTANT_GROUPSIGNS_FULL_KEEPS
        for(auto& w:wanted_)if(!next.count(w.first))drop_.insert(w.first);   // put up from an older read, gone since
#endif
        wanted_=std::move(next);}
    else for(auto& s:a.signs){
        // A sign listed again (liked, or handed again): its likes are shown again; a sign the game refused stays refused
        // unless it moved or changed kind.
        auto was=wanted_.find(s.id);
        if(was==wanted_.end()||was->second.kind!=s.kind||was->second.at.position!=s.at.position){givenUp_.erase(s.id);tries_.erase(s.id);askedAt_.erase(s.id);}
        wanted_[s.id]=s;drop_.erase(s.id);}
    for(auto& id:a.removed){
#ifndef MUTANT_GROUPSIGNS_REMOVED_KEPT
        wanted_.erase(id);drop_.insert(id);
#endif
    }
}
void Plan::refused(const std::string& id){givenUp_.insert(id);}
Step Plan::step(const std::vector<Held>& held,const std::array<double,3>& porter,bool porterKnown,uint64_t now){
    Step s;std::map<std::string,const Held*> byId;size_t net=0;
    for(auto& h:held){if(h.owner==Net)++net;if(!h.id.empty()&&!byId.count(h.id))byId[h.id]=&h;}
    // Taken down: only Net signs under a removed id (never the player's own, never the game's).
    for(auto it=drop_.begin();it!=drop_.end();){
        auto h=byId.find(*it);
        if(h==byId.end())if(auto a=askedAt_.find(*it);a!=askedAt_.end()&&now<a->second+mod::activeTimers().groupSignsRetryMs){++it;continue;}   // put up a moment ago
        if(h!=byId.end()){
#ifndef MUTANT_GROUPSIGNS_REMOVE_OWN
            if(h->second->owner==Net)
#endif
                s.remove.push_back(*h->second);}
        tries_.erase(*it);askedAt_.erase(*it);givenUp_.erase(*it);shown_.erase(*it);it=drop_.erase(it);}
    std::vector<std::pair<double,const Sign*>> order;
    for(auto& w:wanted_){
        if(auto h=byId.find(w.first);h!=byId.end()){
            // It stands (put up here, or handed by the game's own area load): its likes as the server has them now.
            tries_.erase(w.first);askedAt_.erase(w.first);
            const auto likes=likesOf(w.second);auto& shown=shown_[w.first];
#ifndef MUTANT_GROUPSIGNS_LIKES_STALE
            if(h->second->owner==Net&&shown!=likes){shown=likes;s.update.push_back({w.second,*h->second});}
#endif
            continue;}
        double d=0;
        if(porterKnown){double dx=w.second.at.position[0]-porter[0],dy=w.second.at.position[1]-porter[1];d=std::sqrt(dx*dx+dy*dy);
#ifndef MUTANT_GROUPSIGNS_FAR
            if(d>NearMetres)continue;
#endif
        }
        order.push_back({d,&w.second});}
    std::sort(order.begin(),order.end(),[](auto& a,auto& b){return a.first!=b.first?a.first<b.first:a.second->id<b.second->id;});
    for(auto& o:order){
        const std::string& id=o.second->id;
        if(givenUp_.count(id))continue;
#ifndef MUTANT_GROUPSIGNS_RETRY_AT_ONCE
        if(auto a=askedAt_.find(id);a!=askedAt_.end()&&now<a->second+mod::activeTimers().groupSignsRetryMs)continue;   // put up: give the game time
#endif
        if(tries_[id]>=TriesPerSign){givenUp_.insert(id);s.givenUp.push_back(id);continue;}
        if(s.make.size()>=PerStep)break;
#ifndef MUTANT_GROUPSIGNS_CAP
        if(net+s.make.size()>=MaxNet)break;
#endif
        ++tries_[id];askedAt_[id]=now;shown_[id]=likesOf(*o.second);s.make.push_back(*o.second);}
    return s;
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
        if(a.read&&!told){told=true;log_("SIGNS the server lists "+std::to_string(a.signs.size())+" signs of other players\n");}
        if(!a.read&&r.status&&r.status!=200&&failures==0)log_("SIGNS read refused: status "+std::to_string(r.status)+"\n");
        const uint64_t wait=delayAfter(a,failures);
        g.lock();
        if(a.read){
            if(answers_.size()>=AnswersKept){answers_.clear();since.clear();}   // not taken: read everything again next time
            else{since=a.version;answers_.push_back(std::move(a));}}
        wake_.wait_for(g,std::chrono::milliseconds(wait),[&]{return stop_;});
    }
}
// The routines a served sign goes through in the game's own consumer (0x3468f00; game_offsets.md, "Signs at once").
constexpr uint64_t Create=0x34651e0,RemoveAt=0x34675b0,CommentSlot=0x34650e0,SetComment=0x3468c50,RecordDone=0x3464da0,UserFind=0x34b0100,
                   UserAssign=0x34ac430,UserDone=0x34abff0,UserIsSelf=0x34adf30,EnumParse=0x19f24b0,StringFromC=0x190aa00,StringDone=0x190ad20,
                   PhraseBase=0x3466590,PhraseOption=0x3466790,RefDone=0x19f5e50;
constexpr uint64_t UserGlobal=0x7c1d780,RecordVtable=0x3edcf50,RecordType=0x34668f0,KindEnum=0x4c478e8;
// The Xbox app's build (another compile; docs/design/xbox.md): the same routines with their own first bytes. There the
// sign create, the phrase lookups and the comment fill read the sign manager global themselves (the manager the mod
// passes in rcx is not read: the same call does the same), and the "is it this player" test (0x34adf30, `cmp dword
// [rcx],1; sete al`) is inlined, so the mod makes that test itself there.
const codepins::Table Pins={
    {"Create",Create,{0x40,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0xc5,0xf8,0x29,0x74,0x24,0x60,0x48,0x8b},
     {{"xbox",{0x40,0x53,0x56,0x41,0x54,0x41,0x57,0x48,0x81,0xec,0xb8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}},
    {"RemoveAt",RemoveAt,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x79,0x68,0x48,0x63,0xea,0x48,0x8b,0xf1,0x48,0x8b},
     {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8d,0x69,0x68,0x4c,0x63}}}},
    {"CommentSlot",CommentSlot,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0x8b,0x19,0x48,0x8b,0xf9,0x48,0x8b,0x49},
     {{"xbox",{0x40,0x53,0x41,0x57,0x48,0x83,0xec,0x28,0x48,0x8b,0x51,0x08,0x45,0x33,0xff,0x48,0x89,0x74,0x24,0x48,0x48,0x8b,0xd9,0x8b}}}},
    {"SetComment",SetComment,{0x40,0x53,0x55,0x41,0x54,0x48,0x83,0xec,0x50,0x4c,0x8b,0xa4,0x24,0x90,0x00,0x00,0x00,0x48,0x8b,0xea,0x49,0x63,0xc0,0x48},
     {{"xbox",{0x4c,0x8b,0xdc,0x57,0x41,0x55,0x41,0x57,0x48,0x83,0xec,0x60,0x4c,0x8b,0xbc,0x24,0xa0,0x00,0x00,0x00,0x4c,0x8b,0xea,0x49}}}},
    {"RecordDone",RecordDone,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x8b,0x51,0x6c,0x48,0x8d,0x05,0x97,0x81,0xa7},
     {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x8b,0x51,0x6c,0x48,0x8d,0x05,-1,-1,-1}}}},
    {"UserFind",UserFind,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05,0x20,0x0f,0xab,0x01,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x38},
     {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x38}}}},
    {"UserAssign",UserAssign,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x0d,0x39,0x13,0x77,0x04,0x48},
     {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48}}}},
    {"UserDone",UserDone,{0x48,0x8b,0xd1,0x48,0x8b,0x0d,0x86,0x17,0x77,0x04,0x48,0x85,0xc9,0x0f,0x85,0x8d,0x2c,0x00,0x00,0xc3},
     {{"xbox",{0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x74,0x08,0x48,0x8b,0xd1,0xe9,-1,-1,-1,-1,0xc3}}}},
    {"EnumParse",EnumParse,{0x40,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x70,0xeb,0x56,0x03,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30},
     {{"xbox",{0x48,0x8b,0xc4,0x55,0x41,0x55,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0xe9,0x4d,0x8b,0xf0,0x0f,0xb6,0x49,0x04,0x4c,0x8b}}}},
    {"StringFromC",StringFromC,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x01,0x00,0x00,0x00,0x00,0x49,0xc7,0xc0,0xff,0xff,0xff,0xff,0x66}},
    {"StringDone",StringDone,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19,0x48,0x8d,0x05,0x70,0x7f,0xc5,0x02,0x48,0x83,0xeb,0x10,0x48,0x3b,0xd8,0x74},
     {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19,0x48,0x8d,0x05,-1,-1,-1,-1,0x48,0x83,0xeb,0x10,0x48,0x3b,0xd8,0x74}}}},
    {"PhraseBase",PhraseBase,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x41,0x0f,0xb7,0xf0,0x48,0x89,0x3a,0x48,0x8b,0xda,0x4c,0x8b,0x49,0x48},
     {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x45,0x33,0xdb,0x4c,0x89,0x1a,0x41}}}},
    {"PhraseOption",PhraseOption,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x41,0x0f,0xb7,0xf0,0x48,0x89,0x3a,0x48,0x8b,0xda,0x4c,0x8b,0x49,0x58},
     {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x45,0x33,0xdb,0x4c,0x89,0x1a,0x41}}}},
    {"RefDone",RefDone,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x41,0x18,0x25,0xff,0xff,0x3f,0x00}}};
const codepins::Table SelfPins={
    {"UserIsSelf",UserIsSelf,{0x83,0x39,0x01,0x0f,0x94,0xc0,0xc3},
     {{"xbox",{}}}}};   // no such function on the Xbox build (inlined at its callers): userIsSelf() is the same test
const codepins::Table& routinePins(){return Pins;}
const codepins::Table& selfPins(){return SelfPins;}
bool userIsSelf(const uint8_t* user){uint32_t kind=0;std::memcpy(&kind,user,4);
#ifndef MUTANT_GROUPSIGNS_SELF_ANY
    return kind==1;
#else
    return kind!=0;
#endif
}
bool xboxBuild(const discovery::Sampler& s){
#ifndef MUTANT_GROUPSIGNS_XBOX_AS_PINNED
    return codepins::buildName(s)=="xbox";
#else
    (void)s;return false;
#endif
}
#ifndef _WIN32
std::unique_ptr<Game> openGame(discovery::Sampler&){throw std::runtime_error("the game's signs need Windows");}
#else
namespace {
// An engine string the mod made (0x190aa00) and gives back (0x190ad20): the game adds its own reference when it keeps one.
struct Text {
    uint64_t slot=0;void(*done)(void*);
    Text(mod::ImageBase base,const std::string& s):done(reinterpret_cast<void(*)(void*)>(base+StringDone)){reinterpret_cast<void(*)(void*,const char*)>(base+StringFromC)(&slot,s.c_str());}
    ~Text(){done(&slot);}
    Text(const Text&)=delete;Text& operator=(const Text&)=delete;
};
// The fields of an OTGCComment that 0x3468c50 reads: +0x20 the phrases (count, capacity, int32*), +0x30 the writer,
// +0x38 likes, +0x3c parent, +0x3d deleted, +0x40 the reference (engine strings).
struct alignas(16) FakeComment { uint8_t bytes[0x48]{}; };
class Native final : public Game {
public:
    explicit Native(discovery::Sampler& s):s_(s),base_(s.base){
        if(auto why=codepins::check(s,Pins);!why.empty())throw std::runtime_error("sign routine differs: "+why);
        xbox_=xboxBuild(s);
        if(!xbox_)if(auto why=codepins::check(s,SelfPins);!why.empty())throw std::runtime_error("sign routine differs: "+why);
        uint64_t slot0=0;if(!s.read(base_+RecordVtable,&slot0,8)||slot0!=base_+RecordType)throw std::runtime_error("sign record type differs");
    }
    uint64_t manager() const {uint64_t m=0;s_.read(base_+ManagerGlobal,&m,8);return m;}
    std::vector<Held> held() override {
        const uint64_t m=manager();if(!m)return {};
        auto* lock=reinterpret_cast<PSRWLOCK>(m+0x68);AcquireSRWLockShared(lock);
        auto out=readHeld([this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);},m);
        ReleaseSRWLockShared(lock);return out;
    }
    Made make(const Sign& sign) override {
        Made made;const uint64_t m=manager();uint64_t users=0;s_.read(base_+UserGlobal,&users,8);
        if(!m||!users){made.why="no sign manager yet";made.transient=true;return made;}
        // The phrases: the game's consumer refuses a sign whose phrase ids its tables lack (a sign of another version).
        for(size_t c=0;c<sign.comments.size();++c)for(size_t i=0;i<sign.comments[c].phrases.size();++i){
            void* found=nullptr;
            reinterpret_cast<void*(*)(void*,void**,uint32_t)>(base_+(i==0?PhraseBase:PhraseOption))(reinterpret_cast<void*>(m),&found,sign.comments[c].phrases[i]);
            if(!found){made.why="phrase "+std::to_string(sign.comments[c].phrases[i])+" unknown";return made;}
            reinterpret_cast<void(*)(void*)>(base_+RefDone)(found);}
        uint8_t kind[8]{};
        {Text name(base_,sign.kind);
         if(!reinterpret_cast<bool(*)(void*,void*,void*)>(base_+EnumParse)(reinterpret_cast<void*>(base_+KindEnum),&name.slot,kind)){made.why="kind "+sign.kind+" unknown";return made;}}
        // The record (DSNetSignboard, 0x88 bytes) as the consumer fills it: id, builder, area, Net, place, kind.
        alignas(16) uint8_t rec[0x90]{};
        const uint64_t vt=base_+RecordVtable;std::memcpy(rec,&vt,8);
        reinterpret_cast<void(*)(void*,const char*)>(base_+StringFromC)(rec+0x50,sign.id.c_str());
        {Text creator(base_,sign.creator);uint8_t user[8]{};
         void* id=reinterpret_cast<void*(*)(void*,void*,void*)>(base_+UserFind)(reinterpret_cast<void*>(users),user,&creator.slot);
         reinterpret_cast<void(*)(void*,void*)>(base_+UserAssign)(rec+RecordUser,id);reinterpret_cast<void(*)(void*)>(base_+UserDone)(user);}
        std::memcpy(rec+0x4c,&sign.area,4);
        const bool self=xbox_?userIsSelf(rec+RecordUser):reinterpret_cast<bool(*)(void*)>(base_+UserIsSelf)(rec+RecordUser);
        const uint32_t net=self?0:1;std::memcpy(rec+0x74,&net,4);
        rec[0x80]=kind[0];const uint16_t none=0xffff;std::memcpy(rec+0x82,&none,2);rec[0x84]=0x40;
        std::memcpy(rec+8,sign.at.position.data(),24);std::memcpy(rec+0x20,sign.at.rotation.data(),36);
        uint64_t sb=0;
        if(self)made.why="their own sign";   // the server never lists those; his game has it
        else{uint8_t list[16]{};
             sb=reinterpret_cast<uint64_t(*)(void*,void*,void*)>(base_+Create)(reinterpret_cast<void*>(m),rec,list);
             if(!sb)made.why="refused by the game (another sign near, its limit, or a place signs may not stand)";}
        if(sb)for(auto& c:sign.comments){
            const int idx=reinterpret_cast<int(*)(void*)>(base_+CommentSlot)(reinterpret_cast<void*>(sb+0x58));
            fill(c,idx,sb,true);}
        reinterpret_cast<void(*)(void*)>(base_+RecordDone)(rec);
        made.ok=sb!=0;made.address=sb;return made;
    }
    bool remove(const Held& h) override {
        const uint64_t m=manager();if(!m||h.owner!=Net)return false;
        if(!still(m,h))return false;
        reinterpret_cast<void(*)(void*,int)>(base_+RemoveAt)(reinterpret_cast<void*>(m),int(h.index));
        return true;
    }
    bool update(const Update& u) override {
        const uint64_t m=manager();if(!m)return false;
        // Checked under the lock, filled after it as the game's consumer fills comments (0x3468c50 takes the like
        // registry's own lock; holding the manager's meanwhile could order the two locks against another thread).
        if(!still(m,u.held))return false;
        uint32_t count=0;s_.read(u.held.address+0x58,&count,4);
        for(uint32_t i=0;i<count&&i<u.sign.comments.size();++i)fill(u.sign.comments[i],int(i),u.held.address,false);
        return true;
    }
private:
    bool stillLocked(uint64_t m,const Held& h){
        auto now=readHeld([this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);},m);
        return h.index<now.size()&&now[h.index].address==h.address&&now[h.index].id==h.id&&now[h.index].owner==h.owner;
    }
    bool still(uint64_t m,const Held& h){
        auto* lock=reinterpret_cast<PSRWLOCK>(m+0x68);AcquireSRWLockShared(lock);bool ok=stillLocked(m,h);ReleaseSRWLockShared(lock);return ok;}
    // One comment through 0x3468c50: `whole` the phrases, writer and reference too (a new sign), else its deleted flag
    // and likes only (a new answer for a sign that stands).
    void fill(const Comment& c,int idx,uint64_t sign,bool whole){
        std::vector<int32_t> phrases(c.phrases.begin(),c.phrases.end());
        Text writer(base_,c.writer),reference(base_,c.reference);FakeComment f;
        const uint32_t n=uint32_t(phrases.size());void* p=phrases.data();
        std::memcpy(f.bytes+0x20,&n,4);std::memcpy(f.bytes+0x24,&n,4);std::memcpy(f.bytes+0x28,&p,8);
        std::memcpy(f.bytes+0x30,&writer.slot,8);std::memcpy(f.bytes+0x38,&c.likes,4);f.bytes[0x3c]=uint8_t(c.parent);f.bytes[0x3d]=c.deleted;
        std::memcpy(f.bytes+0x40,&reference.slot,8);
        void* ref=f.bytes;
        reinterpret_cast<void(*)(void*,void*,int,bool,void**)>(base_+SetComment)(nullptr,reinterpret_cast<void*>(sign),idx,whole,&ref);
    }
    discovery::Sampler& s_;mod::ImageBase base_;bool xbox_=false;
};
}
std::unique_ptr<Game> openGame(discovery::Sampler& s){return std::make_unique<Native>(s);}
#endif
}
