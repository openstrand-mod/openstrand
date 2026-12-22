#include "dialog.h"
#include "image.h"
#include "gamelayout.h"
#include "codepins.h"
#ifdef _WIN32
#include "ui_native.h"
#include "cutfollow.h"
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <memory>
#include <stdexcept>
namespace mod::dialog {
uint8_t setting(size_t rows){return rows==1?0:rows==2?3:rows==3?4:0xff;}
unsigned rowOf(size_t rows,uint8_t type){
    if(rows==1)return type==1?0:Dismissed;
    if(rows==2||rows==3){
        if(type==2)return 0;
        if(type==3)return 1;
#ifndef MUTANT_DIALOG_CANCEL
        if(type==4&&rows==3)return 2;
#else
        if(type==4)return rows-1;
#endif
    }
    return Dismissed;
}
void show(const Game& g,uint64_t hub,uint64_t dlg,const void* record){
    const uint16_t up=1;const uint8_t none=0;g.write(dlg+DlgUp,&up,2);g.write(dlg+DlgAnswer,&none,1);
    g.copyRecord(dlg+DlgRecord,record);
    const uint64_t res=g.resource(hub);uint64_t page=0,fact=0;
    if(!g.read(res+g.pageDialog,&page,8))return;
#ifndef MUTANT_DIALOG_PAUSE
    g.openPage(hub,dlg,page,0);
#else
    g.openPage(hub,dlg,page,1);
#endif
    const uint64_t context=g.factContext();
    if(g.read(res+g.factOpened,&fact,8))g.setFact(fact,1,context);
}
void Hold::opened(){
    closed_=false;quiet_=false;
#ifndef MUTANT_DIALOG_NO_LOCK
    if(!locked_)locked_=lock_.take&&lock_.take();
#endif
}
void Hold::tick(bool showing,bool held,uint64_t now){
    if(!locked_)return;
    if(showing){closed_=false;quiet_=false;return;}
    if(!closed_){closed_=true;closedAt_=now;}
    if(held)quiet_=false;else if(!quiet_){quiet_=true;quietSince_=now;}
#ifndef MUTANT_DIALOG_HOLD_EARLY
    const bool settled=quiet_&&now-quietSince_>=SettleMs;
#else
    const bool settled=true;
#endif
    if(settled||now-closedAt_>=MaxHeldMs)release();
}
void Hold::release(){
    if(!locked_)return;
    locked_=false;closed_=false;quiet_=false;
    if(lock_.give)lock_.give();
}
#ifdef _WIN32
namespace {
// The game keeps a pointer to this and calls its first virtual function with the button type, on the game thread. It
// lives as long as the process, so a dialogue that outlasts anything of the mod's still calls valid code.
struct Answered;
using AnswerFn=void(*)(Answered*,uint8_t);
struct Answered {const AnswerFn* table;};
std::atomic<unsigned> answer{0};
void answeredFn(Answered*,uint8_t type){answer.store(type+1u,std::memory_order_release);}
const AnswerFn answerTable[1]={answeredFn};
Answered answered{answerTable};
}
#endif
Lock nativeLock(discovery::Sampler& sampler,uint32_t id){
    Lock lock;
#ifdef _WIN32
    auto* sp=&sampler;const auto b=sampler.base;auto lockedPc=std::make_shared<uint64_t>(0);
    lock.take=[sp,b,lockedPc,id]{std::string why;const auto pc=uinative::controller(*sp,b,why);if(!pc)return false;
        reinterpret_cast<void(*)(uint64_t,uint32_t,uint8_t)>(b+uinative::LockAllRva)(*pc,id,0);*lockedPc=*pc;return true;};
    lock.give=[sp,b,lockedPc,id]{std::string why;const auto pc=uinative::controller(*sp,b,why);
        if(pc&&*pc==*lockedPc)reinterpret_cast<void(*)(uint64_t,uint32_t)>(b+uinative::UnlockRva)(*pc,id);
        *lockedPc=0;};
#else
    (void)sampler;(void)id;
#endif
    return lock;
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native dialogue API requires Windows");
#else
    static const codepins::Table entries={
        {"dialogue fill record",0x30e7c10,{0x40,0x53,0x48,0x83,0xec,0x20,0x41,0x0f,0xb6,0xc0,0x48,0x8b,0xda,0x44,0x88,0x42,0x08,0xc7,0x42,0x38,0x00,0x01,0x00,0x00,0xc6,0x42,0x30,0x01,0x83,0xf8,0x06,0x0f},   // fill a record for a setting
            // Xbox app build (0x366d3c0): rcx kept in its shadow slot, a 0x30 frame; the same stores and the same 7-way switch
            {{"xbox",{0x48,0x89,0x4c,0x24,0x08,0x53,0x48,0x83,0xec,0x30,0x41,0x0f,0xb6,0xc0,0x48,0x8b,0xda,0x44,0x88,0x42,0x08,0xc7,0x42,0x38,0x00,0x01,0x00,0x00,0xc6,0x42,0x30,0x01,0x83,0xf8,0x06,0x0f,0x87,-1,-1,-1,-1}}}},
        {"dialogue string from UTF-16",0x191ca20,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66,0x44,0x39,0x02,0x74,0x18,0x48,0x8b,0xc2},   // a string from UTF-16
            // Xbox (0x196b410): the length count and the shared-string step (Steam's 0x191d390) inlined into it; the same (out, text) call
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x33,0xed,0x48,0x8b,0xf2,0x8b,0xdd,0x48,0x89,0x29,0x48,0x8b,0xf9,0x66,0x39,0x1a,0x74,0x53,0x48,0x8b,0xc2}}}},
        {"dialogue string release",0x191cad0,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f,0x84,0x8b,0x8d,0x0b,0x00,0xc3,0xcc,0xcc}},   // release
        {"dialogue string assign",0x191caf0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x09,0x48,0x3b,0x0a,0x74,0x22},   // assign
            // Xbox (0x196bb80): the whole function (its first 24 bytes also begin an identical copy at 0x35e5090): je +0x1c, the new
            // string's reference taken with lock inc
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x09,0x48,0x3b,0x0a,0x74,0x1c,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x75,0x05,0xe8,-1,-1,-1,-1,0x48,0x8b,0x07,0xf0,0xff,0x00,0x48,0x89,0x03,0x48,0x8b,0xc3,0x48,0x8b,0x5c,0x24,0x30,0x48,0x83,0xc4,0x20,0x5f,0xc3}}}}};
    static codepins::Once checked;checked.require(s,entries,"dialogue functions");
    // The unpaused show's calls (show() above): ui_native.h's pins, checked by its own rule (codepins.h: never by hand). The Xbox app
    // build has no fact context or fact set function: both are inlined into its callers (its own show, 0x366d640, sets the
    // dialogue-opened fact with the FactDatabase bool set 0x1b7a480 on [the database slot] and the context object), so there
    // the show sets the fact the same way, through cutfollow's FactDatabase bool set (checked by the pin below).
    const bool xbox=s.base.map()&&std::strcmp(s.base.map()->name,"xbox")==0;
    std::vector<uinative::Pin> calls;
    for(const auto& p:uinative::playerPins()){
        if(p.rva!=uinative::CopyRecordRva&&p.rva!=uinative::MenuResourceRva&&p.rva!=uinative::OpenPageRva&&p.rva!=uinative::FactContextRva&&p.rva!=uinative::SetFactRva&&
           p.rva!=uinative::LockAllRva&&p.rva!=uinative::UnlockRva)continue;
        if(xbox&&(p.rva==uinative::FactContextRva||p.rva==uinative::SetFactRva))continue;
        calls.push_back(p);}
    if(const auto why=uinative::checkPinList(s,s.base,calls);!why.empty())throw std::runtime_error("dialogue show call: "+why);
    static const codepins::Table factSet={
        {"dialogue fact set (FactDatabase bool set)",cutfollow::BoolSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8d,0x59,0x18,0x44,0x88,0x4c},
            // Xbox (0x1b7a480): four more pushes, a 0x68 frame, the value at [rsp+0x50]; the same (db, context, fact, value) call
            {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8d,0x59,0x18,0x44,0x88,0x4c,0x24,0x50,0x48,0x8b,0xe9,0x49,0x8b,0xf0,0x48,0x8b,0xcb,0x4c,0x8b,0xe2}}}}};
    if(xbox){static codepins::Once factChecked;factChecked.require(s,factSet,"dialogue fact set");}
    using Text=uint64_t;
    auto fill=reinterpret_cast<void(*)(uint64_t,void*,uint8_t)>(s.base+entries[0].rva);
    auto make=reinterpret_cast<void(*)(Text*,const char16_t*)>(s.base+entries[1].rva);auto drop=reinterpret_cast<void(*)(Text*)>(s.base+entries[2].rva);
    auto assign=reinterpret_cast<void(*)(Text*,const Text*)>(s.base+entries[3].rva);
    const mod::ImageBase b=s.base;
    Game game;   // in process, on the game thread: plain memory and the game's own functions
    game.read=[](uint64_t at,void* out,size_t n){std::memcpy(out,reinterpret_cast<const void*>(at),n);return true;};
    game.write=[](uint64_t at,const void* p,size_t n){std::memcpy(reinterpret_cast<void*>(at),p,n);};
    game.copyRecord=[b](uint64_t at,const void* r){reinterpret_cast<void(*)(uint64_t,const void*)>(b+uinative::CopyRecordRva)(at,r);};
    game.resource=[b](uint64_t hub){return reinterpret_cast<uint64_t(*)(uint64_t)>(b+uinative::MenuResourceRva)(hub);};
    game.openPage=[b](uint64_t hub,uint64_t d,uint64_t page,uint8_t pause){reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(b+uinative::OpenPageRva)(hub,d,page,pause);};
    if(!xbox){
        game.factContext=[b]{return reinterpret_cast<uint64_t(*)()>(b+uinative::FactContextRva)();};
        game.setFact=[b](uint64_t fact,uint8_t on,uint64_t ctx){reinterpret_cast<void(*)(uint64_t,uint8_t,uint64_t)>(b+uinative::SetFactRva)(fact,on,ctx);};
    }else{
        // Its own show: 0x1b7a480(db=[0x548d760], ctx=0x4343f08, fact, 1), the map of BoolSet(db=[FactDatabase], ctx=FactContext, ...).
        game.factContext=[b]{return uint64_t(b+cutfollow::FactContext);};
        game.setFact=[b](uint64_t fact,uint8_t on,uint64_t ctx){const uint64_t db=*reinterpret_cast<const uint64_t*>(b+cutfollow::FactDatabase);
            if(db)reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(b+cutfollow::BoolSet)(db,ctx,fact,on);};
        game.pageDialog=XboxPageDialog;game.factOpened=XboxFactOpened;
    }
    auto* sp=&s;const uint64_t ownerSlot=s.base+game::UIHub::Slot,menuSlot=s.base+game::Menu::Slot;
    auto hub=[sp,ownerSlot]{uint64_t owner=0;return sp->read(ownerSlot,&owner,8)?owner:uint64_t(0);};
    auto box=[sp,hub]{uint64_t owner=hub(),dlg=0;return owner&&sp->read(owner+0x2c0,&dlg,8)?dlg:uint64_t(0);};
    auto rows=std::make_shared<size_t>(0);
    // The player's controls while a dialogue of ours is up (Hold): the game's own lock on player 0's controller, given
    // back only to the controller it was taken on (a load makes a new controller, and the old lock goes with it).
    const Lock lock=nativeLock(*sp,0x4d444c47);   // 'MDLG'
    auto hold=std::make_shared<Hold>(lock);
    Api a;
    a.free=[sp,menuSlot,box]{
        uint64_t dlg=box(),menu=0,stack=0,page=0;uint8_t up=1;int waiting=1;
        if(!dlg||!sp->read(dlg+0x20,&up,1)||up||!sp->read(dlg+0x78,&waiting,4)||waiting)return false;
        if(!sp->read(menuSlot,&menu,8))return false;
        if(!menu)return true;                           // in the world the game has no menu layer at all (seen live)
        if(!sp->read(menu+0xb0,&stack,8))return false;
        return !stack||(sp->read(stack+0x10,&page,8)&&!page);};
    a.showing=[sp,box]{uint64_t dlg=box();uint8_t up=0;return dlg&&sp->read(dlg+0x20,&up,1)&&up;};
    a.open=[=](const Request& r){
        const uint8_t kind=setting(r.rows.size());const uint64_t dlg=box();if(kind==0xff||!dlg)return false;
        uint8_t up=1;int waiting=1;   // the game's call queued behind a dialogue that is up; this one opens only on a free one
        if(!sp->read(dlg+DlgUp,&up,1)||up||!sp->read(dlg+0x78,&waiting,4)||waiting)return false;
        // The record as the game's own simple call (0x30f3760) builds it, with this body and these labels.
        alignas(16) uint8_t record[0x48]{};auto field=[&](size_t at){return reinterpret_cast<Text*>(record+at);};
        // An empty string in each text field, made the way the game makes "" (the shared empty string, one more reference): the
        // Xbox app build has no function of its own for that (Steam's 0x191caa0 is inlined everywhere there).
        for(size_t at:{0x10,0x18,0x20,0x28})make(field(at),u"");
        fill(dlg,record,kind);
        auto put=[&](size_t at,const std::u16string& text){Text t=0;make(&t,text.c_str());assign(field(at),&t);drop(&t);};
        for(size_t i=0;i<r.rows.size();++i)put(0x10+8*i,r.rows[i]);
        put(0x28,r.body);
        int32_t start=int32_t(std::min<size_t>(r.start,r.rows.size()-1));std::memcpy(record+4,&start,4);
        record[0x3a]=1;                                 // the back button leaves it
        Answered* callback=&answered;std::memcpy(record+0x40,&callback,8);
        answer.store(0,std::memory_order_release);*rows=r.rows.size();
        show(game,hub(),dlg,record);hold->opened();
        for(size_t at:{0x28,0x20,0x18,0x10})drop(field(at));
        return true;};
    a.take=[rows]{const unsigned v=answer.exchange(0,std::memory_order_acq_rel);return v?rowOf(*rows,uint8_t(v-1)):NoAnswer;};
    a.settle=[hold,sp,box](bool held,uint64_t now){const uint64_t dlg=box();uint8_t up=0;hold->tick(dlg&&sp->read(dlg+DlgUp,&up,1)&&up,held,now);};
    a.release=[hold]{hold->release();};
    return a;
#endif
}
}
