#include "ownlook.h"
#include "looks.h"
#include <algorithm>
#include <cstdio>
#include <sstream>
#include <vector>
namespace mod::ownlook {
namespace {
const char* const Names[Fields]={"glasses A lens","glasses B lens","glasses A frame","glasses B frame","cap colour","suit colour",
    "glasses A","glasses B","Bridges cap","Santa hat","headcrab","hair ornament","cyphead"};
constexpr uint64_t Outfit=looks::InventoryOutfit;
}
const char* fieldName(unsigned f){return f<Fields?Names[f]:"?";}
int typeIndex(uint8_t type){for(unsigned i=0;i<Types;++i)if(TypeId[i]==type)return int(i);return -1;}
bool byteOk(unsigned i,uint8_t v){
#ifndef MUTANT_OWNLOOK_RANGE
    return i<Bytes&&v<=ByteMax[i];
#else
    return i<Bytes;   // the mutant: any byte value is written and remembered
#endif
}
uint8_t field(const Look& l,unsigned f){
    if(f>=Fields)return 0xff;
    if(f<Bytes)return l.b[f];
    const unsigned i=f-Bytes;
    if(!(l.have&(1u<<i)))return 0xff;
    return (l.worn&(1u<<i))?1:0;
}
bool same(const Look& a,const Look& b){
    for(unsigned f=0;f<Fields;++f)if(field(a,f)!=field(b,f))return false;
    return true;
}
Plan makePlan(const Look& mine,const Look& now,uint32_t skip){
    Plan p;
    if(!mine.valid||!now.valid)return p;
    for(unsigned f=0;f<Bytes;++f){
        if((skip|~mine.known)&(1u<<f))continue;
        if(byteOk(f,mine.b[f])&&byteOk(f,now.b[f])&&mine.b[f]!=now.b[f])p.w[p.n++]=Write{f,mine.b[f]};
    }
    // Every take-off before every put-on: pass 0 takes off, pass 1 puts on.
    for(unsigned pass=0;pass<2;++pass){
        for(unsigned i=0;i<Types;++i){
            const unsigned f=Bytes+i;
            if((skip|~mine.known)&(1u<<f))continue;
            const uint16_t bit=uint16_t(1u<<i);
            const bool want=(mine.have&bit)&&(mine.worn&bit);
            if(!(now.have&bit)){   // no entry of that type in this world: it is not forced, said as missing
#ifndef MUTANT_OWNLOOK_MISSING
                if(pass==0&&want)p.missing|=1u<<f;
                continue;
#else
                if(want&&pass==1)p.w[p.n++]=Write{f,1};   // the mutant: put on an accessory the save does not list
                continue;
#endif
            }
            const bool is=(now.worn&bit)!=0;
            if(want==is)continue;
#ifndef MUTANT_OWNLOOK_ORDER
            if((pass==0)==!want)p.w[p.n++]=Write{f,uint8_t(want?1:0)};
#else
            if(pass==0)p.w[p.n++]=Write{f,uint8_t(want?1:0)};   // the mutant: in list order
#endif
        }
    }
    return p;
}
uint32_t refresh(Look& mine,const Look& now,uint32_t& hold,const Look& atDone,uint32_t only){
    if(!now.valid)return 0;
    Look out=mine;
    if(!mine.valid){out=Look{};out.known=0;hold=0;}
    uint32_t changed=0;
    for(unsigned f=0;f<Fields;++f){
        const uint32_t fb=1u<<f;
        if(!(only&fb))continue;
        const uint8_t v=field(now,f);
        if((hold&fb)&&mine.valid){
#ifndef MUTANT_OWNLOOK_HOLD
            if(v==field(atDone,f))continue;   // still what the other player's save shows: the player has not changed it
#endif
            hold&=~fb;
        }
        if(f<Bytes){
            if(!byteOk(f,v))continue;
            out.b[f]=v;
        }else{
            const unsigned i=f-Bytes;const uint16_t bit=uint16_t(1u<<i);
            if(v==0xff)continue;   // no entry in this world: the remembered state stays
            out.have|=bit;
            if(v)out.worn|=bit;else out.worn=uint16_t(out.worn&~bit);
        }
        out.known|=fb;
    }
    out.valid=true;
    for(unsigned f=0;f<Fields;++f)if(field(out,f)!=field(mine,f)||((out.known^mine.known)&(1u<<f))||!mine.valid)changed|=1u<<f;
    mine=out;
    return changed;
}
uint32_t learn(Look& mine,const Look& now,const Look& baseline){
    if(!now.valid||!baseline.valid)return 0;
    Look out=mine;if(!mine.valid){out=Look{};out.known=0;}
    uint32_t learnt=0;
    for(unsigned f=0;f<Fields;++f){
        const uint32_t fb=1u<<f;
        if(out.known&fb)continue;
        const uint8_t v=field(now,f);
        if(v==field(baseline,f))continue;   // what the save showed: not the player's
        if(f<Bytes){if(!byteOk(f,v))continue;out.b[f]=v;}
        else{
            if(v==0xff)continue;
            const uint16_t bit=uint16_t(1u<<(f-Bytes));out.have|=bit;
            if(v)out.worn|=bit;else out.worn=uint16_t(out.worn&~bit);
        }
        out.known|=fb;learnt|=fb;
    }
    if(learnt){out.valid=true;mine=out;}
    return learnt;
}
std::string encode(const Look& l){
    char b[160];
    std::snprintf(b,sizeof b,"ownlook v1 %u %u %u %u %u %u %u %u %u\n",l.b[0],l.b[1],l.b[2],l.b[3],l.b[4],l.b[5],unsigned(l.have),unsigned(l.worn),unsigned(l.known));
    return b;
}
std::optional<Look> decode(const std::string& text){
    unsigned v[9]={};
    if(std::sscanf(text.c_str(),"ownlook v1 %u %u %u %u %u %u %u %u %u",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7],&v[8])!=9)return std::nullopt;
    Look l;
    for(unsigned i=0;i<Bytes;++i){if(v[i]>0xff)return std::nullopt;l.b[i]=uint8_t(v[i]);}
    const unsigned all=(1u<<Types)-1;
    if((v[6]&~all)||(v[7]&~all)||(v[7]&~v[6])||(v[8]&~AllFields)||!v[8])return std::nullopt;
    l.have=uint16_t(v[6]);l.worn=uint16_t(v[7]);l.known=v[8];l.valid=true;
    return l;
}
std::string fileName(uint64_t player){
#ifndef MUTANT_OWNLOOK_FILE
    return "own-look-"+std::to_string(player)+".txt";
#else
    (void)player;return "own-look-0.txt";   // the mutant: one file for every player
#endif
}
std::string describeMask(uint32_t m){
    std::string out;
    for(unsigned f=0;f<Fields;++f)if(m&(1u<<f)){if(!out.empty())out+=", ";out+=fieldName(f);}
    return out.empty()?"none":out;
}
std::string describe(const Look& l){
    if(!l.valid)return "none";
    std::string worn;
    for(unsigned i=0;i<Types;++i)if(l.have&l.worn&(1u<<i)){if(!worn.empty())worn+=", ";worn+=fieldName(Bytes+i);}
    std::ostringstream o;
    o<<"glasses A lens "<<unsigned(l.b[0])<<" frame "<<unsigned(l.b[2])<<", B lens "<<unsigned(l.b[1])<<" frame "<<unsigned(l.b[3])<<", cap colour "<<unsigned(l.b[4])<<", suit colour "<<unsigned(l.b[5])
      <<"; worn: "<<(worn.empty()?"none":worn);
    if(l.known!=AllFields)o<<" (known: "<<describeMask(l.known)<<")";
    return o.str();
}
std::string describe(const Plan& p){
    std::string out;
    for(unsigned i=0;i<p.n;++i){
        const unsigned f=p.w[i].field;
        if(!out.empty())out+=", ";
        out+=std::string(fieldName(f))+(f<Bytes?" "+std::to_string(p.w[i].value):p.w[i].value?" on":" off");
    }
    return out.empty()?"nothing":out;
}
bool readLook(const Inventory& inv,Look& out,Entries* entries){
    if(!inv.at||!inv.read)return false;
    Look l;
    if(!inv.read(inv.at+Outfit,l.b,sizeof l.b))return false;
    std::vector<uint8_t> block(AccessoryCount*AccessoryStride);
    if(!inv.read(inv.at+AccessoryList,block.data(),block.size()))return false;
    Entries e;
    for(unsigned i=0;i<AccessoryCount;++i){
        const int t=typeIndex(block[i*AccessoryStride]);
        if(t<0)continue;
        const uint16_t bit=uint16_t(1u<<t);
        l.have|=bit;
        if(block[i*AccessoryStride+AccessoryWorn])l.worn|=bit;
        e.of[t]|=1ull<<i;
    }
    l.valid=true;out=l;
    if(entries)*entries=e;
    return true;
}
bool writable(uint64_t inventory,uint64_t a,size_t n){
#ifdef MUTANT_OWNLOOK_GATE
    (void)inventory;(void)a;(void)n;return true;   // the mutant: anything the plan names is written
#else
    if(!inventory||n!=1||a<inventory)return false;
    const uint64_t at=a-inventory;
    if(at>=Outfit&&at<Outfit+Bytes)return true;
    if(at<AccessoryList)return false;
    const uint64_t in=at-AccessoryList;
    return in<AccessoryCount*AccessoryStride&&in%AccessoryStride==AccessoryWorn;
#endif
}
bool RewriteCap::allow(uint64_t now){
    if(tripped)return false;
    if(!started||now-from>WindowMs){started=true;from=now;n=0;}
#ifndef MUTANT_OWNLOOK_CAP
    if(n>=Max){tripped=true;return false;}
#endif
    ++n;return true;
}
unsigned writePlan(const Plan& p,const Inventory& inv,const Entries& e,RewriteCap (&caps)[Fields],uint64_t now,const std::function<void(const std::string&)>& say){
    unsigned done=0;
    // One byte, written and read back.
    auto put=[&](uint64_t at,uint8_t v){
        uint8_t back=uint8_t(v^0xff);
        if(!writable(inv.at,at,1)||!inv.write||!inv.write(at,&v,1))return false;
#ifndef MUTANT_OWNLOOK_READBACK
        return inv.read&&inv.read(at,&back,1)&&back==v;
#else
        (void)back;return true;
#endif
    };
    for(unsigned k=0;k<p.n;++k){
        const unsigned f=p.w[k].field;
        if(f>=Fields)continue;
        if(!caps[f].allow(now)){
            if(say)say(std::string(fieldName(f))+" was put back more than "+std::to_string(RewriteCap::Max)+" times in "+std::to_string(RewriteCap::WindowMs/1000)+" s: not written again in this world (the game keeps setting it)");
            continue;
        }
        bool ok=false;
        if(f<Bytes){
            ok=byteOk(f,p.w[k].value)&&put(inv.at+Outfit+f,p.w[k].value);
        }else{
            const unsigned t=f-Bytes;bool any=false;ok=true;
            for(unsigned i=0;i<AccessoryCount;++i){
                if(!(e.of[t]&(1ull<<i)))continue;
                const uint64_t entry=inv.at+AccessoryList+AccessoryStride*i;
                uint8_t type=0;
#ifndef MUTANT_OWNLOOK_TYPE
                if(!inv.read(entry,&type,1)||type!=TypeId[t]){ok=false;continue;}   // the list moved under us: never write a flag of another entry
#endif
                any=true;
                ok=put(entry+AccessoryWorn,p.w[k].value)&&ok;
                if(p.w[k].value)break;   // put on: the first entry of the type; taken off: every one
            }
            ok=ok&&any;
        }
        if(ok)++done;
    }
    return done;
}
Act Watch::step(uint64_t w,bool busy,uint64_t now){
    if(!w){ready=false;return Act::None;}
    if(!any||w!=world){any=true;world=w;phase=Phase::Waiting;readySince=now;round=0;ready=true;}
    if(!ready){ready=true;readySince=now;}
#ifndef MUTANT_OWNLOOK_BUSY
    if(busy)return Act::None;
#endif
    switch(phase){
    case Phase::Waiting:
        if(now-readySince<SettleMs)return Act::None;
        phase=Phase::Restoring;round=1;next=now+VerifyMs;return Act::Restore;
    case Phase::Restoring:
        if(now<next)return Act::None;
        ++round;next=now+VerifyMs;return Act::Verify;
    case Phase::Steady:
        if(now<next)return Act::None;
        next=now+SnapEveryMs;return Act::Snapshot;
    }
    return Act::None;
}
Keeper::Keeper(bool fromOther,Store store,Say say):fromOther_(fromOther),store_(std::move(store)),say_(std::move(say)){
    if(store_.load)if(auto l=decode(store_.load())){mine_=*l;if(say_)say_("remembered look: "+describe(mine_));}
    if(!mine_.valid&&say_)say_(fromOther_?"no look of yours is remembered yet: it is learnt from the changes you make":"no look of yours is remembered yet: this world's is taken as yours");
}
void Keeper::restore(const Inventory& inv,uint64_t now){
    Look cur;Entries ents;
    auto say=[&](const std::string& s){if(say_)say_(s);};
    if(!readLook(inv,cur,&ents)){
        if(!readTold_)say("your Sam's look was not read (the inventory does not check out): nothing written");
        readTold_=true;watch_.done(now);return;
    }
    readTold_=false;
#ifndef MUTANT_OWNLOOK_OWN_WORLD
    if(!fromOther_){watch_.done(now);return;}   // a start from the player's own save: nothing to put back
#endif
    if(watch_.round<=1)baseline_=cur;
    const Plan plan=makePlan(mine_,cur,0);
    std::string missing;
    if(plan.missing)missing="; not in this save's accessory list: "+describeMask(plan.missing)+" (not put on; still remembered)";
    if(!mine_.valid){
        if(!unknownTold_)say("no look of yours is remembered yet: this save's look is kept, and what you change is remembered");
        unknownTold_=true;watch_.done(now);return;
    }
    if(plan.n==0){
        say(watch_.round<=1?"your look is this world's already: "+describe(cur)+missing:"after the restore (round "+std::to_string(watch_.round-1)+"): your look is back: "+describe(cur)+missing);
        hold_=0;watch_.done(now);return;
    }
    uint32_t mask=0;for(unsigned k=0;k<plan.n;++k)mask|=1u<<plan.w[k].field;
#ifndef MUTANT_OWNLOOK_ROUNDS
    if(watch_.round>Watch::Rounds){
#else
    if(false){
#endif
        say("your look is NOT restored: "+describe(plan)+" differ after "+std::to_string(Watch::Rounds)+" rounds (held: the remembered look keeps them); this world: "+describe(cur)+missing);
        ++n_.gaveUp;hold_=mask;atDone_=cur;watch_.done(now);return;
    }
    if(watch_.round<=1)++n_.restores;
    const unsigned written=writePlan(plan,inv,ents,caps_,now,say_);
    n_.writes+=written;n_.failed+=plan.n-written;
    say(std::string(watch_.round<=1?"your look restored":"your look written again")+" (round "+std::to_string(watch_.round)+"): "+describe(plan)+": "+std::to_string(written)+" of "+std::to_string(plan.n)
        +" written into your Sam's inventory"+missing+"; this world gave: "+describe(cur));
}
void Keeper::snapshot(const Inventory& inv,uint64_t){
    Look cur;
    if(!readLook(inv,cur))return;
    // A change counts when it held over two reads 2 s apart: a locker's or Fragile's preview flickers the colours before it is chosen.
#ifndef MUTANT_OWNLOOK_STABLE
    if(!candidate_.valid||!same(cur,candidate_)){candidate_=cur;return;}
#endif
    uint32_t changed=0;
    if(fromOther_){
#ifndef MUTANT_OWNLOOK_UNKNOWN
        changed=learn(mine_,cur,baseline_);
        if(mine_.valid)changed|=refresh(mine_,cur,hold_,atDone_,mine_.known&~changed);
#else
        changed=refresh(mine_,cur,hold_,atDone_,AllFields);   // the mutant: another player's look is taken as the player's
#endif
    }else changed=refresh(mine_,cur,hold_,atDone_,AllFields);
    ++n_.snapshots;
    if(!changed)return;
#ifndef MUTANT_OWNLOOK_SAVE
    if(store_.save)store_.save(encode(mine_));
#endif
    if(say_)say_("remembered look changed ("+describeMask(changed)+"): "+describe(mine_));
}
void Keeper::tick(uint64_t now,uint64_t world,const Inventory* inv,bool busy){
    if(!inv||!inv->at)world=0;
    if(world&&world!=world_){world_=world;for(auto& c:caps_)c.reset();capTold_=0;candidate_=Look{};readTold_=false;}   // a new world: its own caps
    switch(watch_.step(world,busy,now)){
    case Act::Restore:case Act::Verify:restore(*inv,now);break;
    case Act::Snapshot:snapshot(*inv,now);break;
    case Act::None:break;
    }
}
}
