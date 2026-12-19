// The cargo menu's move (shelfmove.h): what a move is, who may veto it, the pins and the post add's code. Each protection has a
// MUTANT_SHELFMOVE_* build of shelfmove.cpp that must fail it.
#include "shelfmove.h"
#include "fakexbox.h"
#include <memory>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::shelfmove;

namespace {
Loc loc(uint8_t c,uint8_t s){return Loc{c,s};}
const Loc Back=loc(carrier::Sam,slot::BackPack),Locker=loc(carrier::Terminal,slot::Private),Shared=loc(carrier::Terminal,slot::Public),
          Received=loc(carrier::Terminal,slot::PublicReceived),Post=loc(carrier::Post,0x10),MulePost=loc(carrier::MulePost,0x10),
          MuleBack=loc(carrier::Mule,0x10),Recycle=loc(carrier::Terminal,slot::ShelfDonation),Donation=loc(carrier::Terminal,slot::ShelfBridgesDonation),
          Order=loc(carrier::Terminal,slot::ShelfOrder),Ground=loc(carrier::Ground,0x10),Room=loc(carrier::PrivateRoom,0x20);
Move_ mv(std::initializer_list<Loc> from,Loc to){Move_ m;m.dst=to;uint64_t i=1;for(auto f:from){Piece p;p.bag=0x1000*i;p.id=i;p.at=f;m.pieces.push_back(p);++i;}return m;}
}

int main(){
    // ---- which box a slot is
    CHECK(boxOf(Locker)==Box::Locker&&boxOf(Room)==Box::Locker&&boxOf(Shared)==Box::Shared&&boxOf(Received)==Box::Shared);
    CHECK(boxOf(Post)==Box::Post&&boxOf(MulePost)==Box::Mule&&boxOf(MuleBack)==Box::Mule);
    CHECK(boxOf(Recycle)==Box::Recycle&&boxOf(Donation)==Box::Donation);
    CHECK(boxOf(Back)==Box::None&&boxOf(Order)==Box::None&&boxOf(Ground)==Box::None&&boxOf(Loc{})==Box::None);
    // ---- what a move is
    { auto v=classify(mv({Back},Locker));CHECK(v.kind==Kind::Store&&v.box==Box::Locker);
      v=classify(mv({Locker},Back));CHECK(v.kind==Kind::Take&&v.box==Box::Locker&&v.piece==0);
      v=classify(mv({Back,Shared,Locker},Back));CHECK(v.kind==Kind::Take&&v.box==Box::Shared&&v.piece==1);     // the first piece in a box decides
      v=classify(mv({Back},Recycle));CHECK(v.kind==Kind::Recycle&&v.box==Box::Recycle);
      v=classify(mv({Back},Donation));CHECK(v.kind==Kind::Recycle&&v.box==Box::Donation);
      v=classify(mv({Recycle},Back));CHECK(v.kind==Kind::None);                                              // the undo of a recycle
      v=classify(mv({Donation,Recycle},Ground));CHECK(!v.touches());
      v=classify(mv({Post},Back));CHECK(v.kind==Kind::Take&&v.box==Box::Post);
      v=classify(mv({MulePost},Back));CHECK(v.kind==Kind::Take&&v.box==Box::Mule);
      v=classify(mv({Back},Post));CHECK(v.kind==Kind::Store&&v.box==Box::Post);
      v=classify(mv({Back,Ground},Order));CHECK(!v.touches());                                               // a terminal's order shelf is none of the boxes
      v=classify(mv({Locker},Shared));CHECK(v.kind==Kind::Store&&v.box==Box::Shared);                         // the destination decides before the source
      v=classify(Move_{});CHECK(!v.touches()); }
    // ---- the policy
    { int calls=0;Policy veto=[&](const Move_&,const Verdict&){++calls;return Decision::Veto;};
      Policy allow=[&](const Move_&,const Verdict&){++calls;return Decision::Allow;};
      auto o=judge(mv({Back},Locker),veto);CHECK(o.veto&&calls==1&&o.verdict.box==Box::Locker);
      o=judge(mv({Back},Ground),veto);CHECK(!o.veto&&calls==1);                                               // a move that touches no box never reaches the policy
      o=judge(mv({Locker},Back),allow);CHECK(!o.veto&&calls==2);
      o=judge(mv({Locker},Back),nullptr);CHECK(!o.veto);
      // the policy sees the pieces and their cargo ids
      uint64_t seen=0;Policy look=[&](const Move_& m,const Verdict& v){seen=m.pieces[size_t(v.piece)].id;return Decision::Allow;};
      judge(mv({Back,Post},Back),look);CHECK(seen==2);
      // only a chosen box is vetoed
      Policy mule=[](const Move_&,const Verdict& v){return v.box==Box::Mule?Decision::Veto:Decision::Allow;};
      CHECK(!judge(mv({Back},Locker),mule).veto&&judge(mv({MulePost},Back),mule).veto&&judge(mv({Back},MulePost),mule).veto); }
    // ---- the lab's mask policy and box names
    { CHECK(parseBox("locker")==(1u<<unsigned(Box::Locker))&&parseBox("mule")==(1u<<unsigned(Box::Mule))&&parseBox("post")==(1u<<unsigned(Box::Post))&&parseBox("nothing")==0&&parseBox("none")==0);
      auto p=vetoMask(parseBox("locker")|parseBox("recycle"));
      CHECK(judge(mv({Back},Locker),p).veto&&judge(mv({Back},Recycle),p).veto&&!judge(mv({Back},Post),p).veto&&!judge(mv({Back},Ground),p).veto); }
    // ---- the MULE post's add
    CHECK(pieceCode(5)==5&&pieceCode(0x1fff)==0x1fff&&pieceCode(0x2005)==5&&PostSlot==0x13&&PostPointType==20);
    CHECK(pieceCode(0x1e97)==0x1e97);
    // ---- the pins are this build's bytes
    { constexpr uint64_t Base=0x140000000ull;std::map<uint64_t,uint8_t> mem;
      for(auto& p:pinTable())for(size_t i=0;i<p.bytes.size();++i)mem[Base+p.rva+i]=p.bytes[i]<0?0xaa:uint8_t(p.bytes[i]);
      auto make=[&](std::map<uint64_t,uint8_t>& m,uint64_t base){
          mod::discovery::Sampler s([&m](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},base);
          s.sections={{base+0x1000,0x4000000,true}};return s;};
      CHECK(pinTable().size()==3);
      // A bad image is checked under its own base: verify() remembers a pass per image, as the game needs it to.
      { auto s=make(mem,Base);CHECK(verify(s).empty());auto line=lab(s,"verify");CHECK(line.find("SHELFMOVE verify: ok")==0&&line.find("3 pins")!=std::string::npos); }
      for(auto& p:pinTable()){const uint64_t badBase=Base+0x40000000ull;auto bad=mem;for(auto& q:pinTable())for(size_t i=0;i<q.bytes.size();++i)bad[badBase+q.rva+i]=q.bytes[i]<0?0xaa:uint8_t(q.bytes[i]);
          bad[badBase+p.rva+2]^=0x40;auto s=make(bad,badBase);auto only=mod::codepins::check(s,{p});CHECK(only.find(p.name)!=std::string::npos);
          const auto line=lab(s,"verify");CHECK(line.find("SHELFMOVE verify: ")!=std::string::npos&&line.find("SHELFMOVE verify: ok")!=0);}
      { const uint64_t wildBase=Base+0x80000000ull;auto wild=mem;for(auto& p:pinTable())for(size_t i=0;i<p.bytes.size();++i)wild[wildBase+p.rva+i]=p.bytes[i]<0?0x11:uint8_t(p.bytes[i]);auto s=make(wild,wildBase);CHECK(mod::codepins::check(s,pinTable()).empty()); }
      // the detour is not there without the game: installing refuses, nothing is hooked
      auto s=make(mem,Base);bool threw=false;try{install(s,nullptr);}catch(const std::exception&){threw=true;}CHECK(threw&&!installed()&&hookAddress()==0);
      std::string why;uint8_t guid[16]{};CHECK(!addToPost(s,0x1000,guid,&why)&&!why.empty()); }
    // ---- the Xbox app's build: its own bytes pass, the pinned build's do not; the detour's stolen 15 bytes are the same three
    // stores there (no rip-relative operand to move)
    { auto img=std::make_unique<mod::fakexbox::Image>();img->put(pinTable());CHECK(verify(img->sampler).empty()); }
    { auto img=std::make_unique<mod::fakexbox::Image>();for(auto p:pinTable()){p.builds.clear();img->put(p);}CHECK(!verify(img->sampler).empty()); }
    { const auto& mv=pinTable()[0];CHECK(mv.rva==Move&&mv.builds.size()==1);
      for(size_t i=0;i<15;++i)CHECK(mv.builds[0].bytes[i]==mv.bytes[i]&&mv.bytes[i]>=0); }
    if(!failures)std::puts("cargo menu move checks passed");
    return failures?1:0;
}
