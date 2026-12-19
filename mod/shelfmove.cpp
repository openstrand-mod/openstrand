#include "shelfmove.h"
#include "image.h"
#include "codepatch.h"
#include "gamelayout.h"
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <stdexcept>
namespace mod::shelfmove {
Box boxOf(Loc l){
    if(l.slot==slot::ShelfDonation)return Box::Recycle;
    if(l.slot==slot::ShelfBridgesDonation)return Box::Donation;
    if(l.carrier==carrier::MulePost||l.carrier==carrier::Mule)return Box::Mule;
    if(l.carrier==carrier::Post)return Box::Post;
    if(l.slot==slot::Private||l.carrier==carrier::PrivateRoom)return Box::Locker;
    if(l.slot==slot::Public||l.slot==slot::PublicReceived)return Box::Shared;
    return Box::None;
}
const char* boxName(Box b){
    switch(b){
        case Box::None:return "none";
        case Box::Locker:return "private locker";
        case Box::Shared:return "shared locker";
        case Box::Post:return "postbox";
        case Box::Mule:return "MULE post";
        case Box::Recycle:return "recycle";
        case Box::Donation:return "donation";
    }
    return "?";
}
const char* kindName(Kind k){
    switch(k){
        case Kind::None:return "none";
        case Kind::Take:return "take";
        case Kind::Store:return "store";
        case Kind::Recycle:return "recycle";
    }
    return "?";
}
Verdict classify(const Move_& m){
    Verdict v;const Box d=boxOf(m.dst);
#ifdef MUTANT_SHELFMOVE_DST
    if(d==Box::Recycle||d==Box::Donation){v.kind=Kind::Store;v.box=d;return v;}
#else
    if(d==Box::Recycle||d==Box::Donation){v.kind=Kind::Recycle;v.box=d;return v;}
#endif
#ifndef MUTANT_SHELFMOVE_NO_STORE
    if(d!=Box::None){v.kind=Kind::Store;v.box=d;return v;}
#endif
    for(size_t i=0;i<m.pieces.size();++i){
        const Box s=boxOf(m.pieces[i].at);
#ifdef MUTANT_SHELFMOVE_UNDO
        if(s==Box::None)continue;
#else
        if(s==Box::None||s==Box::Recycle||s==Box::Donation)continue;   // the menu's undo of a recycle
#endif
        v.kind=Kind::Take;v.box=s;v.piece=int(i);return v;
    }
    return v;
}
Outcome judge(const Move_& m,const Policy& policy){
    Outcome o;o.verdict=classify(m);
#ifdef MUTANT_SHELFMOVE_ALL
    if(policy&&policy(m,o.verdict)==Decision::Veto)o.veto=true;
#else
    if(o.verdict.touches()&&policy&&policy(m,o.verdict)==Decision::Veto)o.veto=true;
#endif
    return o;
}
Policy vetoMask(uint32_t mask){
    return [mask](const Move_&,const Verdict& v){
#ifdef MUTANT_SHELFMOVE_MASK
        return Decision::Veto;
#else
        return (mask>>unsigned(v.box)&1)?Decision::Veto:Decision::Allow;
#endif
    };
}
uint32_t parseBox(const std::string& w){
    for(unsigned b=1;b<BoxCount;++b){
        std::string n=boxName(Box(b));const std::string key=n=="private locker"?"locker":n=="shared locker"?"shared":n=="postbox"?"post":n=="MULE post"?"mule":n;
        if(w==key)return 1u<<b;
    }
    return 0;
}
uint32_t pieceCode(uint32_t index){
#ifdef MUTANT_SHELFMOVE_INDEX
    return index&0xfff;
#else
    return index&IndexMask;
#endif
}
namespace {
using codepins::Pin;
const std::vector<Pin>& pins(){
    static const std::vector<Pin> t={
        {"cargo menu move",Move,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x4d,0x8b,0xe0,0x48,0x8b,0xf2,0x4c,0x8b,0xf9,0xf6,0x80,0xb9,0x11,0x00,0x00,0x40,0x0f,0x85,-1,-1,-1,-1},
         // The Xbox app's build: the same move (list, slot, extra; 3 when refused), its own register use after the same three
         // stores the detour steals (Stolen: 15 bytes, no rip-relative operand in them on either build).
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x4d,0x8b,0xe8,0x48,0x8b,0xf2,0x4c,0x8b,0xe1,0xf6,0x80,0xb9,0x11,0x00,0x00,0x40,0x0f,0x85,-1,-1,-1,-1}}}},
        {"add to a construction point (thunk)",AddToPost,{0xe9,0x1b,0x4f,0x00,0x00}},
        {"add to a construction point (body)",AddToPostBody,{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xd0,0x00,0x00,0x00,0x8b,0x05,-1,-1,-1,-1,0xc5,0xf9,0x57,0xc0,0xc5,0xf8,0x11,0x44,0x24,0x68},
         // The Xbox app's build: the same request (type 1, piece, slot, the GUID, into the construction manager +0x46d9f0), a
         // smaller frame.
         {{"xbox",{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xc8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xb0,0x00,0x00,0x00,0x8b,0x05,-1,-1,-1,-1,0xc5,0xf9,0x57,0xc0,0xc5,0xfb,0x11,0x44,0x24,0x48}}}},
    };
    return t;
}
codepins::Once checked;
}
std::string verify(const discovery::Sampler& s){return checked.verify(s,pins());}
const std::vector<codepins::Pin>& pinTable(){return pins();}
#ifdef _WIN32
namespace {
struct State { Policy policy; };
std::shared_ptr<const State> state=std::make_shared<State>();
std::atomic<bool> hooked{false};std::atomic<uint64_t> nMoves{0},nTouched{0},nVetoed{0},nUnread{0},nBox[BoxCount];
mod::ImageBase image={};discovery::Sampler* reader=nullptr;uint8_t* trampolinePiece=nullptr;
codepatch::Group entries("shelfmove");
using MoveFn=uint64_t(*)(void*,void*,void*);
constexpr size_t Stolen=15;     // three whole instructions of the entry
template<class T> bool rd(uint64_t at,T& v){return at&&reader&&reader->read(at,&v,sizeof v);}
// The menu's list, pieces and slots (the game's own data, read through the sampler: a bad pointer is a failed read).
bool readMove(uint64_t list,uint64_t dst,Move_& m){
    int32_t n=0;if(!rd(list+ListCount,n)||n<=0||unsigned(n)>ListMax||!dst)return false;
    if(!rd(dst+SlotCarrier,m.dst.carrier)||!rd(dst+SlotType,m.dst.slot))return false;
    for(int32_t i=0;i<n;++i){
        uint64_t p=0;if(!rd(list+ListPieces+8*uint64_t(i),p))return false;
        Piece pc;pc.bag=p;if(p){uint64_t s=0;if(rd(p+game::DSBaggage2::CarrierSlot,s)&&s){rd(s+SlotCarrier,pc.at.carrier);rd(s+SlotType,pc.at.slot);}rd(p+game::DSBaggage2::Handle,pc.id);}
        m.pieces.push_back(pc);
    }
    return true;
}
uint64_t hook(void* list,void* dst,void* extra){
    ++nMoves;const auto st=std::atomic_load(&state);
    if(st->policy&&list){
        Move_ m;
        if(!readMove(reinterpret_cast<uint64_t>(list),reinterpret_cast<uint64_t>(dst),m))++nUnread;   // an unreadable move is the game's own
        else{
            const auto o=judge(m,st->policy);
            if(o.verdict.touches()){++nTouched;++nBox[unsigned(o.verdict.box)];}
            if(o.veto){++nVetoed;return Refused;}
        }
    }
    return reinterpret_cast<MoveFn>(trampolinePiece)(list,dst,extra);
}
}
void install(discovery::Sampler& s,Policy policy){
    if(!hooked.load()){
        if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
        image=s.base;reader=&s;
        if(!trampolinePiece)trampolinePiece=codepatch::arena().take(48);
        if(!trampolinePiece)throw std::runtime_error("shelf move trampoline allocation failed");
        std::array<uint8_t,Stolen> b{};
        if(!s.readStrict(image+Move,b.data(),b.size()))throw std::runtime_error("the cargo menu's move is unreadable");
        std::memcpy(trampolinePiece,b.data(),Stolen);
        const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(trampolinePiece)+Stolen,image+Move+Stolen);
        std::memcpy(trampolinePiece+Stolen,back.data(),back.size());codepatch::process().flush(trampolinePiece,Stolen+back.size());
        std::string why;
        if(!entries.apply({codepatch::code("cargo menu move entry",image+Move,codepatch::jump(codepatch::Jump::Rax12,image+Move,reinterpret_cast<uint64_t>(&hook),Stolen))},why))
            throw std::runtime_error(why);
        hooked=true;
    }
    setPolicy(std::move(policy));
}
void uninstall(){if(!hooked.exchange(false))return;setPolicy(nullptr);entries.restore();}   // the trampoline stays: a move may be returning through it
bool installed(){return hooked.load();}
void setPolicy(Policy p){auto s=std::make_shared<State>();s->policy=std::move(p);std::atomic_store(&state,std::shared_ptr<const State>(s));}
Counts counts(){Counts c;c.moves=nMoves;c.touched=nTouched;c.vetoed=nVetoed;c.unread=nUnread;for(unsigned i=0;i<BoxCount;++i)c.byBox[i]=nBox[i];return c;}
uint64_t hookAddress(){return hooked.load()?reinterpret_cast<uint64_t>(&hook):0;}
bool addToPost(discovery::Sampler& s,uint64_t bag,const uint8_t guid[16],std::string* why){
    auto fail=[&](const char* t){if(why)*why=t;return false;};
    if(const auto bad=verify(s);!bad.empty()){if(why)*why=bad;return false;}
    uint64_t mgr=0;if(!s.read(s.base+game::DSBaggage2Manager::Slot,&mgr,8)||!mgr)return fail("the baggage manager is not there");
    const uint64_t first=mgr+game::DSBaggage2Manager::Records;
    if(bag<first||(bag-first)%game::DSBaggage2Manager::RecordStride)return fail("not a cargo record");
    const uint64_t index=(bag-first)/game::DSBaggage2Manager::RecordStride;
    if(index>=game::DSBaggage2Manager::RecordCount)return fail("not a cargo record");
    alignas(16) uint64_t g[2];std::memcpy(g,guid,16);
    using Add=void(*)(uint32_t,uint8_t,uint64_t*);
    reinterpret_cast<Add>(s.base+AddToPostBody)(pieceCode(uint32_t(index)),PostSlot,g);
    return true;
}
#else
void install(discovery::Sampler&,Policy){throw std::runtime_error("the cargo menu's move hook requires the game");}
void uninstall(){}
bool installed(){return false;}
void setPolicy(Policy){}
Counts counts(){return {};}
uint64_t hookAddress(){return 0;}
bool addToPost(discovery::Sampler&,uint64_t,const uint8_t*,std::string* why){if(why)*why="the post add requires the game";return false;}
#endif
std::string lab(discovery::Sampler& s,const std::string& args){
    std::string cmd,rest;{const auto i=args.find_first_not_of(' ');if(i!=std::string::npos){const auto j=args.find(' ',i);cmd=args.substr(i,j==std::string::npos?j:j-i);rest=j==std::string::npos?"":args.substr(j+1);}}
    if(cmd=="status"||cmd.empty()){
        const auto c=counts();std::string r="SHELFMOVE ";r+=installed()?"hooked":"not hooked";
        r+=": "+std::to_string(c.moves)+" moves, "+std::to_string(c.touched)+" touched a box, "+std::to_string(c.vetoed)+" vetoed, "+std::to_string(c.unread)+" unread";
        for(unsigned b=1;b<BoxCount;++b)if(c.byBox[b])r+=std::string(", ")+boxName(Box(b))+" "+std::to_string(c.byBox[b]);
        return r;
    }
    if(cmd=="verify"){
        const std::string why=verify(s);
        return why.empty()?"SHELFMOVE verify: ok ("+std::to_string(pinTable().size())+" pins match this image)":"SHELFMOVE verify: "+why;
    }
    if(cmd=="off"){uninstall();return "SHELFMOVE off";}
    if(cmd=="veto"){
        uint32_t mask=0;size_t at=0;std::string bad;
        while(at<rest.size()){const auto j=rest.find(' ',at);const std::string w=rest.substr(at,j==std::string::npos?j:j-at);at=j==std::string::npos?rest.size():j+1;
            if(w.empty())continue;const uint32_t m=parseBox(w);if(!m)bad=w;mask|=m;}
        if(!mask||!bad.empty())return "SHELFMOVE usage: veto locker|shared|post|mule|recycle|donation ... (unknown: "+bad+")";
        try{install(s,vetoMask(mask));}catch(const std::exception& e){return std::string("SHELFMOVE refused: ")+e.what();}
        return "SHELFMOVE veto on (mask "+std::to_string(mask)+")";
    }
    return "SHELFMOVE usage: status | verify | veto BOX... | off";
}
}
