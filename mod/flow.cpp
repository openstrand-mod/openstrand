#include "flow.h"
#include <cstring>
namespace mod::flow {
namespace {
template<class T> std::optional<T> get(const Read& r,uint64_t at){T v{};if(!at||!r(at,&v,sizeof v))return std::nullopt;return v;}
bool is(const Read& r,uint64_t object,uint64_t vtable){const auto v=get<uint64_t>(r,object);return v&&*v==vtable;}
}
std::optional<Scenes> scenesOf(const std::string& s){for(auto x:{Scenes::Off,Scenes::Repeated,Scenes::All})if(s==scenesName(x))return x;return std::nullopt;}
const char* scenesName(Scenes s){return s==Scenes::All?"all":s==Scenes::Repeated?"repeated":"off";}
bool Camera::tick(const Read& r,const Write& w,uint64_t options,uint64_t player){
    bool any=false;const uint8_t one=1;
    if(options){const uint64_t at=options+OptionCameraOnce;const auto v=get<uint8_t>(r,at);
        if(v&&at_!=at){at_=at;was_=*v;}
        if(v&&*v!=one)any|=w(at,&one,1);}
    if(player){const auto v=get<std::array<uint8_t,2>>(r,player+PlayerSeen);const std::array<uint8_t,2> both{1,1};if(v&&*v!=both)any|=w(player+PlayerSeen,both.data(),2);}
    return any;}
void Camera::restore(const Write& w){if(at_&&was_)w(at_,&*was_,1);at_=0;was_.reset();}
bool Tips::tick(const Read& r,const Write& w,uint64_t options){
    if(!options)return false;
    const uint64_t at=options+OptionTips;const auto v=get<uint8_t>(r,at);
    if(!v||*v==TipsNever||*v==TipsNone)return false;
    if(!w(at,&TipsNever,1))return false;
    at_=at;was_=*v;return true;}
void Tips::restore(const Write& w){if(at_&&was_)w(at_,&*was_,1);at_=0;was_.reset();}
Page Results::tick(const Read& r,const Write& w,uint64_t o,const std::function<uint64_t(uint64_t)>& code){
    if(!is(r,o,code(ResultsVtable))){confirmed_=0;return Page::None;}
    const auto part=get<uint8_t>(r,o+ResultsPart),held=get<uint8_t>(r,o+ResultsAuto);
    if(!part||!held||(*part!=1&&*part!=2)){confirmed_=0;return Page::None;}   // the question whether to run it again is his
    Page did=Page::None;const uint8_t one=1;
    if(*held!=one){if(!w(o+ResultsAuto,&one,1))return Page::None;did=Page::Held;}
    // The last page is the one the game's auto-skip leaves to him (0x324edf0, the same rule).
    const auto page=get<uint64_t>(r,o+(*part==1?ResultsOrder:ResultsPorter));
    if(!page||!is(r,*page,code(*part==1?OrderPageVtable:PorterPageVtable)))return did;
    const auto done=get<uint8_t>(r,*page+PageDone);const auto menu=get<uint64_t>(r,*page+PageMenu);
    if(!done||!*done||!menu||!is(r,*menu,code(MenuVtable))){if(done&&!*done)confirmed_=0;return did;}
    const auto up=get<uint8_t>(r,*menu+MenuUp),busy=get<uint8_t>(r,*menu+MenuBusy),next=get<uint8_t>(r,*menu+MenuNext);
    if(!up||!*up||!busy||*busy||!next||*next)return did;
    const auto parts=get<uint64_t>(r,o+ResultsParts);const auto which=parts?get<uint8_t>(r,*parts):std::nullopt;const auto count=get<int32_t>(r,o+ResultsCount),now=get<int32_t>(r,o+ResultsNow);
    if(!which||!count||!now)return did;
    const bool last=(*which&0x20)?*part==2:(*which&0x40)&&*now>=*count-1;
    if(!last)return did;                                                      // the auto-skip goes on by itself
    const uint64_t mark=*page^(uint64_t(uint32_t(*now)+1)<<48);if(confirmed_==mark)return did;
    if(!w(*menu+MenuNext,&one,1))return did;
    confirmed_=mark;return Page::Confirmed;}
bool Listed::has(const Read& r,uint64_t list,const std::array<uint8_t,16>& root){
    bool any=false;for(auto b:root)any|=b!=0;
    if(!any)return false;
    if(all_.empty()){std::string t(ScenesListed*16,'\0');if(!list||!r(list,t.data(),t.size()))return false;
        bool filled=false;for(char c:t)filled|=c!=0;if(!filled)return false;                 // not made yet
        all_=std::move(t);}
    for(size_t i=0;i<ScenesListed;++i)if(std::memcmp(all_.data()+16*i,root.data(),16)==0)return true;
    return false;}
bool Skipper::ask(uint64_t occurrence,bool active,bool skippable,bool wanted,bool others,uint64_t now){
    if(!active){seen_=false;return false;}
    if(!seen_||occurrence!=occurrence_){seen_=true;asked_=0;occurrence_=occurrence;since_=now;}
    if(asked_>=Most||!skippable||!wanted||now<since_+(asked_?AgainMs:others?GroupMs:AloneMs))return false;
    ++asked_;since_=now;return true;}
}
