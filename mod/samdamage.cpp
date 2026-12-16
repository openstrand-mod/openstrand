#include "samdamage.h"
#include "image.h"
#include "wrapguard.h"
#include <atomic>
#include <cmath>
#include <cstring>
#ifdef _WIN32
#include "safecopy.h"
#endif
namespace mod::samdamage {
const detour::Spec Site{"Sam MsgDamage handler",Handler,codepatch::Jump::R11_13,
    {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9}};
View read(const Reader& rd,uint64_t sam,uint64_t msg){
    View v;v.sam=sam;v.msg=msg;
    if(!sam||!msg||!rd)return v;
    const uint64_t di=msg+DamageInfo;
    uint64_t ref=0,ctx=0;float a=0;double h[3]={};
    if(!rd(di+OffRef,&ref,8)||!rd(di+OffCtx,&ctx,8)||!rd(di+OffAmount,&a,4)||!rd(di+OffHit,h,24))return v;
    v.ref=ref;v.ctx=ctx;
    if(ctx){uint64_t r=0;if(rd(ctx+CtxAttacker,&r,8)&&r)v.attacker=r-AttackerBias;}
    if(!std::isfinite(a)||!std::isfinite(h[0])||!std::isfinite(h[1])||!std::isfinite(h[2]))return v;
    v.amount=a;std::memcpy(v.hit,h,sizeof h);v.readable=true;return v;}
#ifdef _WIN32
namespace {
using Fn=void(*)(uint64_t,uint64_t);
Fn original=nullptr;bool in=false;
codepatch::Group group("samdamage");
Observer obs[Max]={};std::atomic<unsigned> nobs{0};
Filter flt[Max]={};const char* fltName[Max]={};std::atomic<unsigned> nflt{0};
std::atomic<unsigned> nseen{0},ndrop[Max]={};
bool readSafe(uint64_t a,void* p,size_t n){return safecopy::copy(p,reinterpret_cast<const void*>(a),n);}
void hook(uint64_t sam,uint64_t msg){
    wrapguard::Scope scope;
    nseen.fetch_add(1,std::memory_order_relaxed);
    const unsigned no=nobs.load(std::memory_order_acquire),nf=nflt.load(std::memory_order_acquire);
    if(no||nf){
        const View v=read(readSafe,sam,msg);
        for(unsigned i=0;i<no&&i<Max;++i)obs[i](v);
        for(unsigned i=0;i<nf&&i<Max;++i){
            const Result r=flt[i](v);
            if(r.verdict==Verdict::keep&&r.amount>=0&&msg&&std::isfinite(r.amount)){const float a=r.amount;std::memcpy(reinterpret_cast<void*>(msg+DamageInfo+OffAmount),&a,4);}
            if(r.verdict==Verdict::drop){
                ndrop[i].fetch_add(1,std::memory_order_relaxed);
                const uint8_t one=1;uint8_t* p=reinterpret_cast<uint8_t*>(msg+OffHandled);
                if(msg)std::memcpy(p,&one,1);   // the handler's own mark for a refused message (the message is the game's, just handed to us)
                return;}}}
    original(sam,msg);}
}
bool install(mod::ImageBase base,std::string& why){
    if(in)return true;
    uint64_t entry=0;
    if(!safecopy::install()){why="no fault-safe reads";return false;}
    if(!detour::install(group,codepatch::process(),codepatch::arena(),base,Site,reinterpret_cast<uint64_t>(&hook),entry,why))return false;
    original=reinterpret_cast<Fn>(entry);in=true;return true;}
bool installed(){return in;}
bool uninstall(std::string& why){if(!in)return true;if(!group.restore(why))return false;in=false;return true;}
bool observe(Observer o){if(!o)return false;const unsigned n=nobs.load();if(n>=Max)return false;obs[n]=o;nobs.store(n+1,std::memory_order_release);return true;}
bool filter(Filter f,const char* name){if(!f)return false;const unsigned n=nflt.load();if(n>=Max)return false;flt[n]=f;fltName[n]=name;nflt.store(n+1,std::memory_order_release);return true;}
unsigned dropped(unsigned i){return i<Max?ndrop[i].load():0;}
unsigned seen(){return nseen.load();}
#else
bool install(uint64_t,std::string& why){why="needs the game";return false;}
bool installed(){return false;}
bool uninstall(std::string&){return true;}
bool observe(Observer){return false;}
bool filter(Filter,const char*){return false;}
unsigned dropped(unsigned){return 0;}
unsigned seen(){return 0;}
#endif
}
