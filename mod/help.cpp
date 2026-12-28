#include "../common/utf8.h"
#include "help.h"
#include "image.h"
#include "gamelayout.h"
#include "codepins.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <vector>
namespace mod::help {
std::u16string keyName(unsigned vk){
    if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9'))return std::u16string(1,char16_t(vk));
    if(vk>=0x70&&vk<=0x87){auto n=std::to_string(vk-0x6f);return u"F"+unicode::units(n);}
    return u"?";
}
std::u16string safe(const std::u16string& t){
    std::u16string out;out.reserve(t.size());
    for(size_t i=0;i<t.size();++i){
        bool tag=t[i]!=u'<';
        if(!tag)for(const char16_t* name:{u"<br",u"<color",u"</color",u"<ds-ficon",u"<icon"}){
            const std::u16string_view n(name);const size_t end=i+n.size();
            if(t.compare(i,n.size(),n)==0&&end<t.size()&&(t[end]==u' '||t[end]==u'>'||t[end]==u'/')&&t.find(u'>',end)<t.find(u'<',i+1)){tag=true;break;}}
#ifdef MUTANT_HELP_ANY_TAG
        tag=true;
#endif
        if(tag)out+=t[i];else out+=u"&lt;";}
    return out;}
std::u16string folded(const std::u16string& t,float x){
    constexpr float Letter=19.5f,Right=1900;   // of a 1920 screen: an average letter took 18.3 (live, German)
    const size_t most=size_t(std::max(20.f,(Right-x)/Letter));std::u16string out;
    for(size_t at=0;at<=t.size();){
        const size_t e=std::min(t.find(u'\n',at),t.size());size_t i=at,wide=0,space=0,from=at;
#ifndef MUTANT_HELP_UNFOLDED
        if(t.find(u'<',at)>=e)for(;i<e;++i){
            const auto c=t[i];const bool two=(c>=0x2e80&&c<0xa4d0)||(c>=0xac00&&c<0xd7b0)||(c>=0xff00&&c<0xff61);
            if(c==u' '&&i&&t[i-1]!=u' '&&wide>most/3)space=i;
            wide+=two?2:1;
            if(wide<=most)continue;
            const size_t cut=space?space:i;if(!space&&!two)continue;   // one endless word stays
            out.append(t,from,cut-from);out+=u"\n      ";from=cut;while(from<e&&t[from]==u' ')++from;
            i=from;wide=6;space=0;--i;}
#endif
        out.append(t,from,e-from);if(e<t.size())out+=u'\n';
        at=e+1;}
    return out;}
float risen(const std::u16string& t,float y){
    constexpr float Title=75,Line=51.2f,Bottom=1065,Top=20;   // of a 1080 screen (live: 17 lines from 180 ended at 1075)
#ifndef MUTANT_HELP_NOT_RISEN
    return std::min(y,std::max(Top,Bottom-Title-Line*float(1+std::count(t.begin(),t.end(),u'\n'))));
#else
    (void)Title;(void)Line;(void)Bottom;(void)Top;(void)t;return y;
#endif
}
std::u16string body(const Facts& f){
    std::u16string out=keyName(Key)+u" (hold)  This page\n"+keyName(0x71)+u"  Mark a bug for the report";
    auto line=[&out](unsigned key,const char16_t* what){if(key)out+=u"\n"+keyName(key)+u"  "+what;};
    line(f.play,u"Find something to play");
    line(f.build,u"Build your own job, from the air");
    line(f.ping,f.pingAim?u"Ping (hold: where you look)":u"Ping");
    line(f.like?0x4c:0,u"Like the nearest player");
#ifndef MUTANT_HELP_HANDOVER_MISSING
#ifndef MUTANT_HELP_HANDOVER_OFF
    line(f.handover,u"Hand the cargo you hold to the player next to you");
#else
    line(f.handover?f.handover:0x48,u"Hand the cargo you hold to the player next to you");
#endif
#endif
#ifndef MUTANT_HELP_CARRY_MISSING
    line(f.carry,u"Carry a nearby player who is down or caught by BTs (again: set them down)");
#endif
#ifndef MUTANT_HELP_LOAD_MISSING
    line(f.load,u"Next to another player's vehicle: load the cargo you hold onto it");
#endif
#ifndef MUTANT_HELP_RESCUE_MISSING
#ifndef MUTANT_HELP_RESCUE_OFF
    line(f.rescue,f.pullFree?u"Help a nearby player caught by BTs struggle free, or give blood to one who is down or caught":u"Give blood to a nearby player who is down or caught by BTs");
#else
    line(f.rescue?f.rescue:0x4e,u"Give blood to a nearby player who is down or caught by BTs");
#endif
#endif
    line(f.route,f.routeTogether?u"Record a route; at a loaded challenge's start: start it with the players near":u"Record a route");
#ifndef MUTANT_HELP_MATERIALS
    line(f.materials,u"Drop test materials");
#else
    line(f.materials?f.materials:0x55,u"Drop test materials");
#endif
    line(f.story,u"Catch up with the story");
    line(f.server,u"Server and players");
    line(f.chat,u"Text chat");
    if(f.quickChat)out+=u"\n"+keyName(f.quickChat)+u" (hold)  Quick chat";
    line(f.debug,u"Test mode switches");
    if(f.gestures)out+=u"\nNumPad 1-5  Gestures";
#ifndef MUTANT_HELP_ROSTER_MISSING
    if(f.roster)out+=u"\nO (hold)  Players near you; [ and ] watch one, Esc stops";
#endif
    return out;
}
std::vector<Group> groups(const Facts& f,const std::function<std::string(unsigned)>& cap){
    std::vector<Group> out;
    const auto group=[&out](const char* title){out.push_back({title,{}});};
    const auto row=[&](unsigned key,const char* what){if(key)out.back().rows.push_back({cap(key),what});};
    group("Your group");
    row(f.group,"Your group: cargo, orders, players");
    row(f.roster?0x4f:0,"Players near you");
    row(f.ping,f.pingAim?"Ping (hold: where you look)":"Ping");
    row(f.like?0x4c:0,"Like the nearest player");
    row(f.server,"This server");
    group("Next to a friend");
    row(f.handover,"Hand over the cargo you hold");
    row(f.load,"Load it onto their vehicle");
    row(f.carry,"Carry them when they are down, set them down");
    row(f.rescue,f.pullFree?"Help them struggle free, or give blood":"Give them blood when they are down");
    row(f.ride,"Get on and off their vehicle");
    group("Talk");
    row(f.chat,"Text chat");
    row(f.quickChat,"Quick chat (hold)");
    if(f.gestures)out.back().rows.push_back({"NumPad 1-5","Gestures"});
    group("The mod");
    row(Key,"This page (hold)");
    row(f.play,"Find something to play");
    row(f.build,"Build your own job, from the air");
    row(f.route,"Record a route");
    row(f.status,"Is everything working?");
    row(0x71,"Mark a bug for the report");
    row(f.materials,"Drop test materials");
    row(f.debug,"Test mode switches");
#ifndef MUTANT_HELP_EMPTY_GROUP
    out.erase(std::remove_if(out.begin(),out.end(),[](const Group& g){return g.rows.empty();}),out.end());
#endif
    return out;}
void Page::close(){
    if(!shown_)return;
    api_.hide();shown_=false;log_("HELP hidden\n");
}
void Page::tick(bool held,bool allowed,const Facts& facts,uint64_t now){
#ifndef MUTANT_HELP_EVENT
    const bool want=held&&allowed;
#else
    const bool want=held;
#endif
#ifndef MUTANT_HELP_RELEASE
    if(!want){close();return;}
#else
    if(!want)return;
#endif
#ifndef MUTANT_HELP_AGAIN
    if(shown_)return;
#endif
#ifndef MUTANT_HELP_RETRY
    if(now<retryAt_)return;
#endif
    if(api_.show(Title,body(facts),place)){shown_=true;log_("HELP shown\n");}
    else retryAt_=now+RetryMs;
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native help API requires Windows");
#else
    // DSUINodeGraphBindings_sShowCommonTelop (pivot, x, y, text, text, seconds) and its hide (kind, immediately).
    static const codepins::Table entries={
        {"help show",0x3055f40,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x57,0x48,0x81,0xec,0xa0,0x01,0x00,0x00,0xc5,0xf8,0x29,0x70,0xe8,0xc5,0xf8,0x29,0x78,0xd8,0x48,0x8b,0x05},
            // Xbox app build (0x356ce70, reached the same way: the "DSUINodeGraphBindings_sShowCommonTelop" binding's jmp thunk
            // 0x35721b0): rbx/rbp/rsi/rdi saved, an rbp frame, the same 0x1a0 stack; the same six arguments and telop array
            {{"xbox",{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x55,0x56,0x57,0x48,0x8d,0xa8,0x48,0xff,0xff,0xff,0x48,0x81,0xec,0xa0,0x01,0x00,0x00,0xc5,0xf8,0x29,0x70,0xd8,0xc5,0xf8,0x29,0x78,0xc8,0x48,0x8b,0x05,-1,-1,-1,-1}}}},
        {"help hide",0x3054b10,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0x8b,0xf9,0xe8,0x7c,0xda,0xfb,0xff}}};
    static codepins::Once checked;checked.require(s,entries,"help functions");
    using ShowFn=void(*)(int,float,float,const char16_t*,const char16_t*,float);using HideFn=void(*)(int,uint8_t);
    auto show=reinterpret_cast<ShowFn>(s.base+entries[0].rva);auto hide=reinterpret_cast<HideFn>(s.base+entries[1].rva);
    auto* sp=&s;const uint64_t ownerSlot=s.base+game::UIHub::Slot;
    auto ready=[sp,ownerSlot]{uint64_t owner=0,telops=0;return sp->read(ownerSlot,&owner,8)&&owner&&sp->read(owner+0xa0,&telops,8)&&telops;};
    Api a;
    a.show=[show,ready](const std::u16string& title,const std::u16string& text,const Place& p){
        if(!ready())return false;
        show(p.pivot,p.x,p.y,safe(title).c_str(),safe(text).c_str(),ShowSeconds);return true;};
    a.hide=[hide,ready]{if(ready())hide(0,1);};
    return a;
#endif
}
}
