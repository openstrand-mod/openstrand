#include "ui.h"
#include "image.h"
#include <cstdio>
#include <cstring>
#include <tuple>
namespace mod::ui {
namespace {
// A page's name: the game's string is a pointer to the characters, its length in the 32 bits 8 bytes before them.
std::string pageName(const discovery::Sampler& s,uint64_t page){
    uint64_t text=0;uint32_t length=0;
    if(!s.read(page+PageName,&text,8)||text<0x10000||!s.read(text-8,&length,4))return {};
#ifndef MUTANT_UI_NAME_BOUND
    if(!length||length>MaxName)return {};
#else
    if(!length)return {};
#endif
    std::string name(length,'\0');
    if(!s.read(text,name.data(),length))return {};
    for(char c:name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return {};
    return name;
}
// An element resource's name (the same string as a page's), for the log: 1..64 printable ASCII characters, a space
// becomes '_'; a quote, '=' or anything else leaves it out.
std::string elementName(const discovery::Sampler& s,uint64_t resource){
    uint64_t text=0;uint32_t length=0;
    if(!resource||!s.read(resource+ElementName,&text,8)||text<0x10000||!s.read(text-8,&length,4)||!length||length>MaxElementName)return {};
    std::string name(length,'\0');
    if(!s.read(text,name.data(),length))return {};
    for(char& c:name){if(c==' ')c='_';else if(c<0x21||c>0x7e||c=='"'||c=='=')return {};}
    return name;
}
// A text tag's shown text: the engine's wide string (a pointer to a counted block: length at +8, UTF-16 from +0x10) as
// UTF-8, control characters as spaces, '"' as '\'' and '|' as '/' (they delimit the log's fields), at most MaxTextChars.
std::string tagText(const discovery::Sampler& s,uint64_t tag){
    uint64_t block=0;int32_t length=0;
    if(!s.read(tag+TextTagText,&block,8)||block<0x10000||!s.read(block+WideLength,&length,4)||length<=0)return {};
#ifndef MUTANT_UI_TEXT_BOUND
    if(length>int32_t(MaxTextChars))length=int32_t(MaxTextChars);
#endif
    std::vector<uint16_t> units(static_cast<size_t>(length));
    if(!s.read(block+WideChars,units.data(),2*units.size()))return {};
    std::string out;
    for(size_t i=0;i<units.size();++i){
        uint32_t c=units[i];
        if(c>=0xd800&&c<0xdc00&&i+1<units.size()&&units[i+1]>=0xdc00&&units[i+1]<0xe000)c=0x10000+((c-0xd800)<<10)+(units[++i]-0xdc00);
        else if(c>=0xd800&&c<0xe000)c='?';
        if(c<0x20||c==0x7f)c=' ';else if(c=='"')c='\'';else if(c=='|')c='/';
        if(c<0x80)out+=char(c);
        else if(c<0x800){out+=char(0xc0|(c>>6));out+=char(0x80|(c&0x3f));}
        else if(c<0x10000){out+=char(0xe0|(c>>12));out+=char(0x80|((c>>6)&0x3f));out+=char(0x80|(c&0x3f));}
        else {out+=char(0xf0|(c>>18));out+=char(0x80|((c>>12)&0x3f));out+=char(0x80|((c>>6)&0x3f));out+=char(0x80|(c&0x3f));}
    }
    auto first=out.find_first_not_of(' ');if(first==std::string::npos)return {};
    return out.substr(first,out.find_last_not_of(' ')-first+1);
}
// The texts of the text tags under a tag (itself included), depth first in child order, joined by '|': at most
// MaxTexts of them, MaxTextNodes tags looked at and MaxShownText characters.
std::string textsUnder(const discovery::Sampler& s,mod::ImageBase base,uint64_t root){
    std::vector<uint64_t> stack{root};std::string out;unsigned looked=0,found=0;
#ifndef MUTANT_UI_TEXT_NODES
    while(!stack.empty()&&looked<MaxTextNodes&&found<MaxTexts){
#else
    while(!stack.empty()&&looked<64&&found<MaxTexts){
#endif
        uint64_t tag=stack.back();stack.pop_back();++looked;
        uint64_t vtable=0;if(!s.read(tag,&vtable,8))continue;
#ifndef MUTANT_UI_TEXT_CLASS
        if(vtable==base+TextTagVtable)
#endif
        if(auto text=tagText(s,tag);!text.empty()){if(found++)out+='|';out+=text;}
        int32_t count=0;uint64_t children=0;
        if(!s.read(tag+TagChildCount,&count,4)||count<=0||count>int32_t(MaxChildren)||!s.read(tag+TagChildren,&children,8)||!children)continue;
        std::vector<uint64_t> list(static_cast<size_t>(count));
        if(!s.read(children,list.data(),8*list.size()))continue;
        for(auto it=list.rbegin();it!=list.rend();++it)if(*it>=0x10000)stack.push_back(*it);
    }
    if(out.size()>MaxShownText){out.resize(MaxShownText);while(!out.empty()&&(uint8_t(out.back())&0xc0)==0x80)out.pop_back();if(!out.empty()&&uint8_t(out.back())>=0xc0)out.pop_back();}
    return out;
}
// The tag a focus-path entry points to (its +0x40), 0 when the entry is empty or unreadable.
uint64_t pathTag(const discovery::Sampler& s,uint64_t array,int32_t i){
    uint64_t at=0;if(!s.read(array+PathStride*uint64_t(i),&at,8)||at<0x10000+TagEmbedded)return 0;
    return at-TagEmbedded;
}
// The focus path (the modal one when it is not empty) and the open dialog; leaves focusKnown false when unreadable.
void readFocus(const discovery::Sampler& s,mod::ImageBase base,State& out){
    int32_t count=out.layerA;uint64_t arrayAt=LayerArrayA;
#ifndef MUTANT_UI_MODAL_FIRST
    if(out.layerB>0){count=out.layerB;arrayAt=LayerArrayB;}
#endif
    uint64_t focus=0;
    if(count>0){
        uint64_t array=0;
        if(!s.read(out.layers+arrayAt,&array,8)||!array||!(focus=pathTag(s,array,0)))return;
        // The next entry is the focused tag's parent: a path that does not hold together is not read.
        uint64_t parent=0;
        if(!s.read(focus+TagParent,&parent,8))return;
#ifndef MUTANT_UI_FOCUS_PARENT
        if(count>1&&pathTag(s,array,1)!=parent)return;
#endif
        uint64_t resource=0;if(s.read(focus+TagResource,&resource,8))out.focusName=elementName(s,resource);
        int32_t siblings=0;uint64_t children=0;
        if(parent&&s.read(parent+TagChildCount,&siblings,4)&&siblings>0&&siblings<=int32_t(MaxChildren)&&s.read(parent+TagChildren,&children,8)&&children){
            std::vector<uint64_t> list(static_cast<size_t>(siblings));
            if(s.read(children,list.data(),8*list.size()))for(int32_t i=0;i<siblings;++i)if(list[size_t(i)]==focus){out.focusIndex=i;break;}
        }
        out.focusText=textsUnder(s,base,focus);
    }
    uint64_t dialog=0;
    if(!s.read(out.layers+ModalDialog,&dialog,8))return;
    if(dialog){
        uint64_t resource=0;if(s.read(dialog+TagResource,&resource,8))out.dialogName=elementName(s,resource);
        out.dialogText=textsUnder(s,base,dialog);
    }
    out.focusTag=focus;out.dialogTag=dialog;out.focusKnown=true;
}
// The device menu's current sub-page through the UI hub, -1 when unreadable.
int deviceSubPage(const discovery::Sampler& s,mod::ImageBase base){
    uint64_t hub=0,device=0,vtable=0;uint8_t sub=0;
    if(!s.read(base+game::UIHub::Slot,&hub,8)||!hub||!s.read(hub,&vtable,8)||vtable!=base+game::UIHub::Vtable)return -1;
    if(!s.read(hub+game::UIHub::Device,&device,8)||!device||!s.read(device,&vtable,8)||vtable!=base+DeviceVtable||!s.read(device+DeviceSubPage,&sub,1))return -1;
    return sub;
}
}
int terminalPage(const discovery::Sampler& s,mod::ImageBase base){return deviceSubPage(s,base);}
uint64_t pageTable(mod::ImageBase base){
#ifndef MUTANT_UI_XBOX_PAGES
    if(base.map()&&std::strcmp(base.map()->name,"xbox")==0)return XboxPageTable;
#else
    (void)base;
#endif
    return PageTable;
}
State read(const discovery::Sampler& s,mod::ImageBase base,bool inWorld,bool focus){
    State out;out.inWorld=inWorld;out.focusRead=focus;
    // The state flags.
    uint64_t state=0,vtable=0;
    if(s.read(base+game::DSGameState::Slot,&state,8)&&state&&s.read(state,&vtable,8)
#ifndef MUTANT_UI_STATE_VTABLE
       &&vtable==base+game::DSGameState::Vtable
#endif
       &&s.read(state+FlagsNow,&out.flags,8)&&s.read(state+FlagsNext,&out.next,8))out.flagsKnown=true;
    else out.flags=out.next=0;
    out.kind=classify(out.flagsKnown,out.flags,inWorld);
    // The menu and its open page.
    uint64_t menu=0;
    if(!s.read(base+game::Menu::Slot,&menu,8)||!menu||!s.read(menu,&vtable,8))return out;
#ifndef MUTANT_UI_MENU_VTABLE
    if(vtable!=base+MenuVtable)return out;
#endif
    uint64_t pages=0,owner=0,layers=0,page=0;
    if(!s.read(menu+MenuPages,&pages,8)||!pages||!s.read(pages,&vtable,8)||vtable!=base+PagesVtable||!s.read(pages+Owner,&owner,8))return out;
#ifndef MUTANT_UI_PAGES_OWNER
    if(owner!=menu)return out;
#endif
    if(!s.read(pages+PagesCurrent,&page,8)||!s.read(menu+MenuPhase,&out.phase,4))return out;
    if(s.read(menu+MenuLayers,&layers,8)&&layers&&s.read(layers,&vtable,8)&&vtable==base+LayersVtable&&
       s.read(layers+LayerCountA,&out.layerA,4)&&s.read(layers+LayerCountB,&out.layerB,4)){
#ifndef MUTANT_UI_LAYER_BOUND
        if(out.layerA<0||out.layerA>int32_t(MaxLayers)||out.layerB<0||out.layerB>int32_t(MaxLayers))return out;
#endif
        out.layers=layers;
    } else {out.layerA=out.layerB=0;return out;}
    out.menuKnown=true;out.menu=menu;out.pages=pages;out.page=page;
    if(!page)return out;
    // Which of the resource's 19 page slots it is, and its own name and identity.
    uint64_t resource=0;std::array<uint64_t,PageCount> slots{};
    if(s.read(menu+MenuResource,&resource,8)&&resource&&s.read(resource,&vtable,8)
#ifndef MUTANT_UI_RESOURCE_VTABLE
       &&vtable==base+ResourceVtable
#endif
       &&s.read(resource+pageTable(base),slots.data(),8*PageCount))
        for(unsigned i=0;i<PageCount;++i)if(slots[i]==page){out.pageId=int(i);break;}
    out.pageName=pageName(s,page);
    if(!s.read(page+PageIdentity,out.pageIdentity.data(),16))out.pageIdentity.fill(0);
    if(!focus)return out;
    // The cuff and terminal menu keeps its screens inside page 0: which one is up, then the focus and the dialog.
#ifndef MUTANT_UI_DEVICE_PAGE
    if(out.pageId==0)
#endif
        out.subPage=deviceSubPage(s,base);
    readFocus(s,base,out);
    return out;
}
bool dialogOpen(const discovery::Sampler& s,mod::ImageBase base){
    const auto now=read(s,base,true,false);uint64_t dialog=0;
    return now.menuKnown&&now.page&&now.layers&&s.read(now.layers+ModalDialog,&dialog,8)&&dialog;
}
std::vector<std::string> dump(const discovery::Sampler& s,mod::ImageBase base,bool inWorld){
    std::vector<std::string> rows;char line[160];
    auto hex=[&](const char* what,uint64_t address,size_t bytes){
        uint64_t vtable=0;std::vector<uint8_t> b(bytes);
        if(!address||!s.read(address,&vtable,8)){std::snprintf(line,sizeof line,"UI dump %s %llx unreadable",what,(unsigned long long)address);rows.push_back(line);return;}
        std::snprintf(line,sizeof line,"UI dump %s at %llx vtable image+%llx",what,(unsigned long long)address,(unsigned long long)(vtable-base));rows.push_back(line);
        if(!s.readOnce(address,b.data(),bytes))return;
        for(size_t at=0;at<bytes;at+=32){
            std::string row="UI dump  +";std::snprintf(line,sizeof line,"%03zx",at);row+=line;
            for(size_t i=at;i<at+32&&i<bytes;++i){std::snprintf(line,sizeof line,i%8?"%02x":" %02x",b[i]);row+=line;}
            rows.push_back(row);
        }
    };
    auto state=read(s,base,inWorld,true);
    rows.push_back("UI dump state: "+describe(state));
    if(!state.menuKnown){
        // Say which link of the chain stopped the read, so a build or a screen that differs can be told apart.
        uint64_t menu=0,vtable=0,pages=0,owner=0,layers=0;int32_t a=-1,b=-1;
        bool gotMenu=s.read(base+game::Menu::Slot,&menu,8)&&menu,gotVtable=gotMenu&&s.read(menu,&vtable,8);
        std::snprintf(line,sizeof line,"UI dump chain: menu %llx vtable image+%llx (want +%llx)",(unsigned long long)menu,(unsigned long long)(gotVtable?vtable-base:0),(unsigned long long)MenuVtable);rows.push_back(line);
        if(gotVtable){
            uint64_t pv=0,lv=0;
            if(s.read(menu+MenuPages,&pages,8)&&pages&&s.read(pages,&pv,8))s.read(pages+Owner,&owner,8);
            std::snprintf(line,sizeof line,"UI dump chain: pages %llx vtable image+%llx (want +%llx) owner %llx",(unsigned long long)pages,(unsigned long long)(pv?pv-base:0),(unsigned long long)PagesVtable,(unsigned long long)owner);rows.push_back(line);
            if(s.read(menu+MenuLayers,&layers,8)&&layers&&s.read(layers,&lv,8)){s.read(layers+LayerCountA,&a,4);s.read(layers+LayerCountB,&b,4);}
            std::snprintf(line,sizeof line,"UI dump chain: layers %llx vtable image+%llx (want +%llx) counts %d/%d",(unsigned long long)layers,(unsigned long long)(lv?lv-base:0),(unsigned long long)LayersVtable,a,b);rows.push_back(line);
        }
        rows.push_back("UI dump: no menu object");return rows;}
    {std::string id="UI dump page identity ";for(auto b:state.pageIdentity){std::snprintf(line,sizeof line,"%02x",b);id+=line;}rows.push_back(id);}
    hex("menu",state.menu,0x130);hex("pages",state.pages,0x60);hex("layers",state.layers,0xa0);
    for(auto [count,array,name]:{std::tuple<int32_t,uint64_t,const char*>{state.layerA,LayerArrayA,"layerA"},{state.layerB,LayerArrayB,"layerB"}}){
        uint64_t list=0;if(count<=0||!s.read(state.layers+array,&list,8)||!list)continue;
        // The whole path by name (focused tag first, then its parents), then the first four tags' bytes.
        for(int32_t i=0;i<count&&i<32;++i){
            uint64_t tag=pathTag(s,list,i),vtable=0,parent=0,resource=0;
            if(tag){s.read(tag,&vtable,8);s.read(tag+TagParent,&parent,8);s.read(tag+TagResource,&resource,8);}
            auto element=tag?elementName(s,resource):std::string();
            std::snprintf(line,sizeof line,"UI dump %s path[%d] tag %llx vtable image+%llx parent %llx element %llx ",name,i,(unsigned long long)tag,
                          (unsigned long long)(vtable?vtable-base:0),(unsigned long long)parent,(unsigned long long)resource);
            rows.push_back(line+(element.empty()?std::string("?"):element));
        }
        for(int32_t i=0;i<count&&i<4;++i){
            uint64_t tag=pathTag(s,list,i);if(!tag)continue;
            std::snprintf(line,sizeof line,"%s[%d] (tag %llx)",name,i,(unsigned long long)tag);
            hex(line,tag,0x140);
        }
    }
    {   uint64_t dialog=0;s.read(state.layers+ModalDialog,&dialog,8);
        std::snprintf(line,sizeof line,"UI dump dialog tag %llx ",(unsigned long long)dialog);rows.push_back(line+(state.dialogTag?state.dialogName+" \""+state.dialogText+"\"":std::string("-")));
        if(dialog)hex("dialog",dialog,0x140);}
    {   uint64_t hub=0,device=0;uint8_t sub[6]{};
        bool got=s.read(base+game::UIHub::Slot,&hub,8)&&hub&&s.read(hub+game::UIHub::Device,&device,8)&&device&&s.read(device+0x60,sub,6);
        std::snprintf(line,sizeof line,"UI dump device menu %llx +0x60..+0x65%s %02x %02x %02x %02x %02x %02x (type, ?, requested, current, previous, ?)",
                      (unsigned long long)device,got?"":" unreadable",sub[0],sub[1],sub[2],sub[3],sub[4],sub[5]);rows.push_back(line);}
    return rows;
}
}
