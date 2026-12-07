// ui_native.h on fake memory: the pin check, a draw root's listing, the text inside our own layer, and the text resource
// found by its style name (the look the story display borrows).
#define TEST_LABEL "ui_native"
#include "ui_native.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::uinative;
namespace {
constexpr uint64_t Image=0x140000000ULL;
struct World:testsup::Memory {
    mod::discovery::Sampler sampler() const {return mod::discovery::Sampler(reader(),Image);}
    // Element e: vtable, children, resource.
    void el(uint64_t e,uint64_t vt,const std::vector<uint64_t>& kids,uint64_t res=0){
        put<uint64_t>(e,vt);put<int32_t>(e+ElChildCount,int32_t(kids.size()));put<uint64_t>(e+ElChildren,e+0x800);
        for(size_t i=0;i<kids.size();++i)put<uint64_t>(e+0x800+8*i,kids[i]);
        put<uint64_t>(e+ElResource,res);}
    void roots(uint64_t H,int layer,const std::vector<uint64_t>& els){
        const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(layer),data=H+0x900+0x100*uint64_t(layer);
        put<int32_t>(a,int32_t(els.size()));put<uint64_t>(a+8,data);
        for(size_t i=0;i<els.size();++i)put<uint64_t>(data+8*i,els[i]);}
    void style(uint64_t res,uint64_t text,const char* name){
        put<uint64_t>(res+TrStyle,text);char b[24]{};std::strncpy(b,name,sizeof b-1);put_bytes(text,b,sizeof b);}
};
void pinCheck(){
    World w;auto s=w.sampler();
    CHECK(!checkPinList(s,Image,playerPins()).empty());                        // nothing readable
    for(const auto& p:playerPins())for(size_t i=0;i<p.bytes.size();++i)w.put<uint8_t>(Image+p.rva+i,p.bytes[i]<0?uint8_t(0x5a):uint8_t(p.bytes[i]));
    CHECK(checkPinList(s,Image,playerPins()).empty());
    const auto& first=playerPins().front();w.put<uint8_t>(Image+first.rva,uint8_t(first.bytes[0]^0xff));
    const auto why=checkPinList(s,Image,playerPins());CHECK(why.find(first.name)!=std::string::npos&&why.find("differs")!=std::string::npos);
    // Every call the HUD text and the dialogues make is pinned.
    for(uint64_t rva:{MakeStringRva,ReleaseRva,SetTextRva,TextResCtorRva,StringCopyRva,FactoryRva,AddRootRva,RemoveRootRva,ShowElementRva,PreUpdateOriginal,
                      OpenPageRva,MenuResourceRva,CopyRecordRva,FactContextRva,SetFactRva,LockAllRva,UnlockRva}){
        bool found=false;for(const auto& p:playerPins())found=found||p.rva==rva;CHECK(found);}
}
void listed(){
    World w;auto s=w.sampler();const uint64_t H=0x36000000ULL,A=0x36100000ULL,B=0x36101000ULL;
    w.roots(H,0,{A});w.roots(H,1,{});
    CHECK(rootListed(s,H,0,A)&&!rootListed(s,H,1,A)&&!rootListed(s,H,0,B));
    CHECK(!rootListed(s,H,2,A)&&!rootListed(s,H,0,0));
}
void boxed(){
    World w;auto s=w.sampler();const uint64_t Root=0x36200000ULL,Text=0x36201000ULL,Bare=0x36202000ULL;
    w.el(Root,Image+0x3f1bba8,{Text});w.el(Text,Image+HudTextVtable,{});w.el(Bare,Image+HudTextVtable,{});
    CHECK(textOf(s,Root)==Text);    // our layer: the text is its one child
    CHECK(textOf(s,Bare)==Bare);    // a bare text: itself
}
void looks(){
    World w;auto s=w.sampler();
    const uint64_t H=0x37000000ULL,L=0x37100000ULL,Info=0x37101000ULL,Tracker=0x37102000ULL,Loop=0x37103000ULL;
    const uint64_t InfoRes=0x37200000ULL,TrackerRes=0x37201000ULL;
    w.el(L,Image+0x3f1bba8,{Info,Loop});w.el(Info,Image+HudTextVtable,{},InfoRes);w.el(Loop,Image+0x3f1bcf0,{L,Tracker});   // Loop lists L again: a cycle
    w.el(Tracker,Image+HudTextVtable,{},TrackerRes);
    w.style(InfoRes,0x37300000ULL,"infolog");w.style(TrackerRes,0x37301000ULL,"dropshadow");
    w.roots(H,0,{});w.roots(H,1,{L});
    std::vector<std::string> names;
    CHECK(textResourceWithStyle(s,Image,H,"dropshadow",&names)==TrackerRes);
    CHECK(names.size()==2&&names[0]=="infolog"&&names[1]=="dropshadow");
    CHECK(textResourceWithStyle(s,Image,H,"infolog")==InfoRes);
    CHECK(textResourceWithStyle(s,Image,H,"none")==0);
}
}
int main(){
    pinCheck();listed();boxed();looks();
    if(failures){std::fprintf(stderr,"ui_native oracle: %u failures\n",failures);return 1;}
    std::puts("ui_native oracle: PASS");return 0;
}
