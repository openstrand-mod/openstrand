#include "storydialog_native.h"
#include "codepins.h"
#include "image.h"
#include "codepatch.h"
#include "ui_native.h"
#include "dialog.h"
#include "cutfollow.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::storydialog {
#ifndef _WIN32
std::unique_ptr<Port> makePort(const discovery::Sampler&,std::string& why){why="the decision dialogs need Windows";return nullptr;}
bool restoreSlots(){return false;}
#else
namespace {
using namespace mod::uinative;
constexpr uint32_t HashCommon=0x063949d3,HashMessage=0x703e5228;
std::string hexs(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
// What the hooks share with the game thread (the menu update may not be the mod's tick).
struct Shared {
    std::mutex m;std::vector<std::u16string> extra;uint64_t ds=0,filled=0;int chosen=-1;bool cancelled=false;
};
Shared sh;std::mutex code;mod::ImageBase base={};bool decideIn=false,fillIn=false;std::atomic<bool> armed{false};
using TextHolder=uint64_t;
// OnDecide's method slot and the dialogue DataSource's fill slot while a dialogue of ours is up (codepatch.h): put back
// when it closes, unless someone else wrote the slot since.
codepatch::Group& slots(){static codepatch::Group g("story dialog");return g;}
uint64_t slotValue(uint64_t at){uint64_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(at),8);return v;}
void setText(uint64_t ds,uint64_t node,const std::u16string& text){
    const auto make=reinterpret_cast<void(*)(TextHolder*,const char16_t*)>(base+MakeStringRva);const auto drop=reinterpret_cast<void(*)(TextHolder*)>(base+ReleaseRva);
    const auto assign=reinterpret_cast<void(*)(uint64_t,const TextHolder*)>(base+AssignRva);
    (void)ds;TextHolder str=0;make(&str,text.c_str());assign(node+NodeValue,&str);drop(&str);*reinterpret_cast<uint8_t*>(node+NodeHasValue)=1;}
void dsFill(uint64_t ds){
    reinterpret_cast<void(*)(uint64_t)>(base+DsFillRva)(ds);
    try{
        if(!armed.load(std::memory_order_acquire))return;
        std::vector<std::u16string> rows;
        {std::lock_guard<std::mutex> g(sh.m);sh.ds=ds;if(sh.filled==ds||sh.extra.empty())return;sh.filled=ds;rows=sh.extra;}
        using ChildFn=uint64_t(*)(uint64_t,uint64_t,const uint32_t*,int32_t);const auto child=reinterpret_cast<ChildFn>(base+ChildRva);
        const auto chars=reinterpret_cast<void(*)(uint64_t,const char*)>(base+AssignCharsRva);
        for(size_t k=0;k<rows.size();++k){
            const uint32_t hi=HashSlctItem,hv=HashIsVisible,ht=HashItemText;
            const uint64_t node=child(ds+DsTree,ds+DsRootNode,&hi,int32_t(3+k));if(!node)break;
            const uint64_t v=child(ds+DsTree,node,&hv,0);const uint64_t t=child(ds+DsTree,node,&ht,0);if(!v||!t)break;
            *reinterpret_cast<uint8_t*>(v+NodeBool)=1;chars(v+NodeValue,"true");*reinterpret_cast<uint8_t*>(v+NodeHasValue)=1;
            setText(ds,t,rows[k]);}
        *reinterpret_cast<uint8_t*>(ds+DsChanged)=1;
    }catch(...){}}
void onDecide(uint64_t tag,uint64_t a,uint64_t c,uint64_t e){
    int row=-1;
    try{
        if(armed.load(std::memory_order_acquire)){
            uint64_t view=0;std::memcpy(&view,reinterpret_cast<const void*>(tag+FnSelectView),8);
            if(view)row=reinterpret_cast<int32_t(*)(uint64_t)>(base+FocusedRva)(view);
            {std::lock_guard<std::mutex> g(sh.m);sh.chosen=row;}
            uint64_t U=0,dlg=0,menu=0;std::memcpy(&U,reinterpret_cast<const void*>(base+HubGlobal),8);
            if(U)std::memcpy(&dlg,reinterpret_cast<const void*>(U+HubDialog),8);
            if(dlg)*reinterpret_cast<uint8_t*>(dlg+DlgUp)=0;
            std::memcpy(&menu,reinterpret_cast<const void*>(base+MenuGlobal),8);
            if(menu)reinterpret_cast<void(*)(uint64_t)>(base+QuitMenuRva)(menu);
            return;}
    }catch(...){}
    reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint64_t)>(base+DecideThunk)(tag,a,c,e);}
// The record's callback object: its first virtual function gets the button type; backing out answers 4.
struct Answered;using AnswerFn=void(*)(Answered*,uint8_t);struct Answered {const AnswerFn* table;};
void answeredFn(Answered*,uint8_t type){if(type==4){std::lock_guard<std::mutex> g(sh.m);if(sh.chosen<0)sh.cancelled=true;}}
const AnswerFn answerTable[1]={answeredFn};Answered answered{answerTable};
bool restoreLocked(){
    bool any=false;if(!base)return false;
    armed.store(false,std::memory_order_release);
    any=decideIn||fillIn;slots().restore();decideIn=false;fillIn=false;
    {std::lock_guard<std::mutex> g(sh.m);sh.ds=0;sh.filled=0;sh.extra.clear();}
    return any;}
class GamePort:public Port {
public:
    explicit GamePort(const discovery::Sampler& s):s_(&s),b_(s.base){}
    ~GamePort() override {restore();}
    std::string open(const std::vector<std::u16string>& rows,const std::u16string& body,bool overMenu) override {
        uint64_t U=0,dlg=0;uint8_t up=1;int32_t waiting=1;
        if(!s_->read(b_+HubGlobal,&U,8)||!U||!s_->read(U+HubDialog,&dlg,8)||!dlg)return "no dialogue object";
        if(!s_->read(dlg+DlgUp,&up,1)||up||!s_->read(dlg+DlgWaiting,&waiting,4)||waiting)return "the dialogue is up or has a queue";
        // The game's own UI-busy test; over a terminal menu it is busy by definition, and the dialogue is tried there anyway.
        if(!overMenu&&reinterpret_cast<uint8_t(*)(uint64_t,uint8_t)>(b_+BusyRva)(U,0)!=0)return "the game's UI is busy";
        {std::lock_guard<std::mutex> g(code);
            const bool xbox=xboxBuild(*s_);   // the OnDecide method slot sits elsewhere in its image (ui_native.h)
            const uint64_t decide=xbox?b_.only(XboxDecideSlot):b_+DecideSlot,fill=b_+DialogDsVtable+DsFillSlot;
            const uint64_t myDecide=reinterpret_cast<uint64_t>(&onDecide),myFill=reinterpret_cast<uint64_t>(&dsFill);
            const uint64_t cd=slotValue(decide),cf=slotValue(fill);
            if(cd!=b_+DecideThunk&&cd!=myDecide)return "OnDecide's method slot holds "+hexs(cd);
            if(cf!=b_+DsFillRva&&cf!=myFill)return "the dialogue DataSource's fill slot holds "+hexs(cf);
            base=b_;
            {std::lock_guard<std::mutex> g2(sh.m);sh.chosen=-1;sh.cancelled=false;sh.ds=0;sh.filled=0;
             sh.extra.assign(rows.size()>3?rows.begin()+3:rows.end(),rows.end());}
            std::vector<codepatch::Item> items;
            if(cd!=myDecide)items.push_back(codepatch::slot("OnDecide slot",decide,myDecide));
            if(cf!=myFill)items.push_back(codepatch::slot("fill slot",fill,myFill));
            if(std::string why;!slots().apply(items,why)){restoreLocked();return why;}
            decideIn=true;fillIn=true;
            armed.store(true,std::memory_order_release);}
        using Text=uint64_t;
        const auto fillRec=reinterpret_cast<void(*)(uint64_t,void*,uint8_t)>(b_+FillRecordRva);
        const auto make=reinterpret_cast<void(*)(Text*,const char16_t*)>(b_+MakeStringRva);const auto drop=reinterpret_cast<void(*)(Text*)>(b_+ReleaseRva);
        const auto assign=reinterpret_cast<void(*)(Text*,const Text*)>(b_+AssignRva);const auto empty=[this](Text* t){emptyText(*s_,t);};
        alignas(16) uint8_t record[0x48]{};auto field=[&](size_t at){return reinterpret_cast<Text*>(record+at);};
        for(size_t at:{0x10,0x18,0x20,0x28})empty(field(at));
        const size_t shown=std::min<size_t>(rows.size(),3);const uint8_t kind=shown==1?0:shown==2?3:4;   // OK, Yes/No, Yes/No/Cancel
        fillRec(dlg,record,kind);
        auto put=[&](size_t at,const std::u16string& text){Text t=0;make(&t,text.c_str());assign(field(at),&t);drop(&t);};
        for(size_t i=0;i<shown;++i)put(0x10+8*i,rows[i]);
        put(0x28,body);
        record[0x3a]=1;Answered* cb=&answered;std::memcpy(record+0x40,&cb,8);   // backing out answers type 4 (the callback)
        // 0x30f3540's non-queued branch, without the pause.
        *reinterpret_cast<uint16_t*>(dlg+DlgUp)=1;*reinterpret_cast<uint8_t*>(dlg+DlgAnswer)=0;
        reinterpret_cast<void(*)(uint64_t,void*)>(b_+CopyRecordRva)(dlg+DlgRecord,record);
        const uint64_t res=reinterpret_cast<uint64_t(*)(uint64_t)>(b_+MenuResourceRva)(U);
        // The menu resource's members sit 0x10 later on the Xbox build (dialog.h), and its fact set is the FactDatabase's own bool set
        // (the pinned build's two helpers are inlined there): the same calls dialog.cpp makes.
        const bool xbox=xboxBuild(*s_);
        uint64_t page=0;std::memcpy(&page,reinterpret_cast<const void*>(res+(xbox?dialog::XboxPageDialog:PageDialog)),8);
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(b_+OpenPageRva)(U,dlg,page,0);
        uint64_t fact=0;std::memcpy(&fact,reinterpret_cast<const void*>(res+(xbox?dialog::XboxFactOpened:FactOpened)),8);
        if(xbox){
            uint64_t db=0;std::memcpy(&db,reinterpret_cast<const void*>(b_+cutfollow::FactDatabase),8);
            if(db)reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(b_+cutfollow::BoolSet)(db,b_+cutfollow::FactContext,fact,1);
        }else{
            const uint64_t ctx=reinterpret_cast<uint64_t(*)()>(b_+FactContextRva)();
            reinterpret_cast<void(*)(uint64_t,uint8_t,uint64_t)>(b_+SetFactRva)(fact,1,ctx);}
        for(size_t at:{0x28,0x20,0x18,0x10})drop(field(at));
        return "";}
    // The message node of the dialogue's data source (the same tree the extra rows go into). Not proven live: both places the
    // node may sit are written, and a failure changes nothing else.
    bool retitle(const std::u16string& title) override {
        uint64_t ds=0;{std::lock_guard<std::mutex> g(sh.m);ds=sh.ds;}
        if(!ds)return false;
        try{
            using ChildFn=uint64_t(*)(uint64_t,uint64_t,const uint32_t*,int32_t);const auto child=reinterpret_cast<ChildFn>(b_+ChildRva);
            const uint32_t hc=HashCommon,hm=HashMessage;bool any=false;
            if(const uint64_t direct=child(ds+DsTree,ds+DsRootNode,&hm,0)){setText(ds,direct,title);any=true;}
            if(const uint64_t top=child(ds+DsTree,ds+DsRootNode,&hc,0))if(const uint64_t msg=child(ds+DsTree,top,&hm,0)){setText(ds,msg,title);any=true;}
            if(any)*reinterpret_cast<uint8_t*>(ds+DsChanged)=1;
            return any;
        }catch(...){return false;}}
    void close() override {
        uint64_t U=0,dlg=0,menu=0;uint8_t up=0;
        if(s_->read(b_+HubGlobal,&U,8)&&U&&s_->read(U+HubDialog,&dlg,8)&&dlg&&s_->read(dlg+DlgUp,&up,1)&&up){
            const uint8_t zero=0;std::memcpy(reinterpret_cast<void*>(dlg+DlgUp),&zero,1);}
        if(s_->read(b_+MenuGlobal,&menu,8)&&menu)reinterpret_cast<void(*)(uint64_t)>(b_+QuitMenuRva)(menu);}
    void restore() override {std::lock_guard<std::mutex> g(code);try{if(restoreLocked())Sleep(0);}catch(...){}}
    // The game's input lock on player 0's controller (all functions), as dialog.cpp takes it for the mod's own dialogues,
    // under an id of its own; given back only to the controller it was taken on (a load makes a new one, the lock goes with it).
    bool lockControls() override {
        std::string why;const auto pc=controller(*s_,b_,why);if(!pc)return false;
        reinterpret_cast<void(*)(uint64_t,uint32_t,uint8_t)>(b_+LockAllRva)(*pc,ControlsLock,0);locked_=*pc;return true;}
    void unlockControls() override {
        std::string why;const auto pc=controller(*s_,b_,why);
        if(pc&&*pc==locked_)reinterpret_cast<void(*)(uint64_t,uint32_t)>(b_+UnlockRva)(*pc,ControlsLock);
        locked_=0;}
    Seen seen() override {
        Seen out;uint64_t U=0,dlg=0;
        if(!s_->read(b_+HubGlobal,&U,8)||!U||!s_->read(U+HubDialog,&dlg,8)||!dlg)return out;
        uint8_t up=0;uint64_t cur=0,pend=0;
        s_->read(dlg+DlgUp,&up,1);s_->read(U+HubMenuCurrent,&cur,8);s_->read(U+HubMenuPending,&pend,8);
        out.up=up!=0;out.current=cur==dlg||pend==dlg;
        {std::lock_guard<std::mutex> g(sh.m);out.chosen=sh.chosen;out.cancelled=sh.cancelled;}
        return out;}
private:
    static constexpr uint32_t ControlsLock=0x53444c47;   // 'SDLG'
    const discovery::Sampler* s_;mod::ImageBase b_;uint64_t locked_=0;
};
std::string checkDialogPins(const discovery::Sampler& s){
    static const uint64_t need[]={OpenPageRva,MenuResourceRva,CopyRecordRva,FactContextRva,SetFactRva,BusyRva,FillRecordRva,EmptyStringRva,AssignRva,AssignCharsRva,QuitMenuRva,FocusedRva,ChildRva,DecideThunk,DsFillRva,LockAllRva,UnlockRva};
    std::vector<Pin> list;
    for(const auto& p:playerPins())if(std::find(std::begin(need),std::end(need),p.rva)!=std::end(need))list.push_back(p);
    // through codepins.h: on a mapped build the OnDecide thunk's moved rel32 is the same code; a pin the Xbox build has no function for
    // (the fact helpers, the empty string) is left out there (checkPinList)
    if(auto why=checkPinList(s,s.base,list);!why.empty())return why;
    if(xboxBuild(s)){
        // Its fact set: the FactDatabase bool set (dialog.cpp's check, the same pin as cutfollow.cpp's), and the slot of OnDecide.
        static const codepins::Table factSet={
            {"dialogue fact set (FactDatabase bool set)",cutfollow::BoolSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8d,0x59,0x18,0x44,0x88,0x4c},
                {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8d,0x59,0x18,0x44,0x88,0x4c,0x24,0x50,0x48,0x8b,0xe9,0x49,0x8b,0xf0,0x48,0x8b,0xcb,0x4c,0x8b,0xe2}}}}};
        static codepins::Once factChecked;
        if(auto why=factChecked.verify(s,factSet);!why.empty())return why;}
    return {};}
}
std::unique_ptr<Port> makePort(const discovery::Sampler& s,std::string& why){
    why=checkDialogPins(s);if(!why.empty())return nullptr;
    return std::make_unique<GamePort>(s);}
bool restoreSlots(){std::lock_guard<std::mutex> g(code);try{return restoreLocked();}catch(...){return false;}}
#endif
}
