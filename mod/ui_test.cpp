#include "ui.h"
#include "image.h"
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::ui;
int main(){
    // Sparse fake memory: only bytes that were written can be read.
    const uint64_t base=0x140000000,heap=0x9000000;std::map<uint64_t,uint8_t> mem;
    auto put=[&](uint64_t a,const void* v,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=static_cast<const uint8_t*>(v)[i];};
    auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};auto d=[&](uint64_t a,uint32_t v){put(a,&v,4);};
    mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){
        for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},base};
    const uint64_t state=heap+0x100,menu=heap+0x1000,pages=heap+0x2000,layers=heap+0x3000,resource=heap+0x4000,page=heap+0x6000,text=heap+0x7000,list=heap+0x8000;
    auto zero=[&](uint64_t a,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=0;};
    // Nothing there yet: everything unknown, and unknown matches nothing, negated or not.
    auto none=read(s,base,true);
    CHECK(!none.flagsKnown&&!none.menuKnown&&none.kind==Kind::Unknown);
    CHECK(describe(none)=="unknown flags=unknown page=unknown world=1 item=unknown");
    CHECK(describe(read(s,base,true,true))=="unknown flags=unknown page=unknown world=1 item=unknown menu=unknown focus=unknown dialog=unknown");
    CHECK(!matches(none,"gameplay")&&!matches(none,"!paused")&&!matches(none,"!PauseMenu")&&!matches(none,"page:none")&&!matches(none,"!page:any"));
    // The state object.
    q(base+mod::game::DSGameState::Slot,state);q(state,base+mod::game::DSGameState::Vtable);q(state+FlagsNow,0);q(state+FlagsNext,0);
    auto play=read(s,base,true);
    CHECK(play.flagsKnown&&play.kind==Kind::Gameplay&&!play.menuKnown);
    CHECK(read(s,base,false).kind==Kind::Frontend);
    CHECK(matches(play,"gameplay")&&matches(play,"!paused")&&matches(play,"!PauseMenu+!Loading")&&!matches(play,"page:none"));
    // The terminal's menu (the hand-in card): its two flags, not while paused or loading, not from unknown flags.
    {State t;CHECK(!cargoMenuOpen(t));t.flags=bit(4)|bit(8)|bit(31+19);CHECK(!cargoMenuOpen(t));t.flagsKnown=true;CHECK(cargoMenuOpen(t));   // live: BaggageSelect+Subspace+StaySubspace
     for(uint64_t other:{bit(0),bit(1),bit(2),bit(3),bit(6),bit(13),bit(22),bit(28),bit(31+11)}){t.flags=bit(4)|other;CHECK(!cargoMenuOpen(t));t.flags=bit(4);t.next=other;CHECK(!cargoMenuOpen(t));t.next=0;}
     t.flags=bit(5)|bit(8);CHECK(!cargoMenuOpen(t));}
    {State t;t.flagsKnown=true;t.flags=bit(0);CHECK(terminalOpen(t));t.flags=bit(1);CHECK(terminalOpen(t));t.flags=0;t.next=bit(0);CHECK(terminalOpen(t));
     t.next=0;t.flags=bit(4);CHECK(!terminalOpen(t));t.flags=bit(0)|bit(2);CHECK(!terminalOpen(t));t.flags=bit(0)|bit(22);CHECK(!terminalOpen(t));
     // The terminal's own Cutscene flag (seen live with every terminal menu) keeps it open; a real cutscene closes it.
     t.flags=bit(0)|bit(6);CHECK(terminalOpen(t));t.flags=bit(0)|bit(6)|bit(11);CHECK(terminalOpen(t));t.flags=bit(0)|bit(5)|bit(6);CHECK(terminalOpen(t));
     t.flags=bit(0)|bit(6)|bit(18);CHECK(!terminalOpen(t));t.flags=bit(0)|bit(19);CHECK(!terminalOpen(t));t.flags=bit(0)|bit(31+22);CHECK(!terminalOpen(t));t.flags=bit(0);t.flagsKnown=false;CHECK(!terminalOpen(t));}
    // Kinds by priority; the flags' names.
    auto kind=[&](uint64_t f){q(state+FlagsNow,f);return read(s,base,true).kind;};
    CHECK(kind(bit(2))==Kind::Paused&&kind(bit(28))==Kind::Paused&&kind(bit(0))==Kind::Menu&&kind(bit(4))==Kind::Menu&&kind(bit(7))==Kind::Menu);
    CHECK(kind(bit(6))==Kind::Cutscene&&kind(bit(31+22))==Kind::Cutscene&&kind(bit(22))==Kind::Loading&&kind(bit(3))==Kind::Busy);
    CHECK(kind(bit(6)|bit(2))==Kind::Paused);                 // a paused cutscene is paused
    CHECK(kind(bit(0)|bit(2))==Kind::Paused&&kind(bit(2)|bit(22))==Kind::Loading);
    CHECK(kind(bit(31)|bit(31+4))==Kind::Gameplay);           // night, path recording: not a screen
    CHECK(flagNames(bit(2)|bit(6))=="PauseMenu+Cutscene"&&flagNames(0)=="-"&&flagNames(bit(31+15))=="SignboardMenu"&&flagNames(bit(63))=="bit63");
    q(state+FlagsNow,bit(0));q(state+FlagsNext,bit(0)|bit(2));
    auto term=read(s,base,true);
    CHECK(describe(term)=="menu flags=TerminalOperation next=TerminalOperation+PauseMenu page=unknown world=1 item=unknown");
    CHECK(matches(term,"TerminalOperation")&&matches(term,"menu+TerminalOperation")&&!matches(term,"menu+PauseMenu")&&matches(term,"paused|menu")&&!matches(term,"!menu"));
    // A state object of another class is not read.
    q(state,base+mod::game::DSGameState::Vtable+8);CHECK(!read(s,base,true).flagsKnown&&read(s,base,true).kind==Kind::Unknown);q(state,base+mod::game::DSGameState::Vtable);
    // The menu: no page open.
    zero(menu,0x130);zero(pages,0x60);zero(layers,0xa0);zero(page,0x240);
    q(base+mod::game::Menu::Slot,menu);q(menu,base+MenuVtable);q(menu+MenuResource,resource);d(menu+MenuPhase,0);q(menu+MenuPages,pages);q(menu+MenuLayers,layers);
    q(pages,base+PagesVtable);q(pages+Owner,menu);q(pages+PagesCurrent,0);
    q(layers,base+LayersVtable);d(layers+LayerCountA,0);d(layers+LayerCountB,0);q(layers+LayerArrayA,0);q(layers+LayerArrayB,0);
    q(resource,base+ResourceVtable);for(unsigned i=0;i<PageCount;++i)q(resource+PageTable+8*i,heap+0x10000+0x100*i);
    q(state+FlagsNow,0);q(state+FlagsNext,0);
    auto closed=read(s,base,true);
    CHECK(closed.menuKnown&&!closed.page&&closed.pageId==-1);
    CHECK(describe(closed)=="gameplay flags=- page=none phase=0 layers=0/0 world=1 item=unknown");
    CHECK(describe(read(s,base,true,true))=="gameplay flags=- page=none phase=0 layers=0/0 world=1 item=unknown menu=- focus=none dialog=none");
    CHECK(matches(closed,"gameplay+page:none")&&!matches(closed,"page:any")&&matches(closed,"!page:3"));
    // The pause menu's page: slot 3, with its own name and identity.
    q(resource+PageTable+8*3,page);q(pages+PagesCurrent,page);q(state+FlagsNow,bit(2));q(state+FlagsNext,bit(2));d(layers+LayerCountA,1);
    uint8_t identity[16];for(int i=0;i<16;++i)identity[i]=uint8_t(0xa0+i);put(page+PageIdentity,identity,16);
    for(int i=0;i<256;++i)mem[text+uint64_t(i)]='A';   // more characters behind the name
    const char name[]="InGamePauseMenuPage";q(page+PageName,text);d(text-8,uint32_t(sizeof name-1));put(text,name,sizeof name-1);
    auto paused=read(s,base,true);
    CHECK(paused.pageId==3&&paused.pageName==name&&paused.pageIdentity[15]==0xaf&&paused.layerA==1);
    CHECK(describe(paused)=="paused flags=PauseMenu page=3:InGamePauseMenuPage phase=0 layers=1/0 world=1 item=unknown");
    // The Xbox app's build keeps the same slots 16 bytes later; what lies before them there is no page.
    {   static const mod::image::Run whole[]={{0,0,0x10000000}};static const mod::image::Map xbox{"xbox","",whole,1},epic{"epic","",whole,1};
        CHECK(pageTable(mod::ImageBase(base,&xbox))==0x1f8&&pageTable(mod::ImageBase(base,&epic))==0x1e8&&pageTable(base)==0x1e8);
        const auto kept=mem;q(resource+XboxPageTable+8*(PageCount-1),0);q(resource+XboxPageTable-16,0);q(resource+XboxPageTable-8,0);
        for(unsigned i=0;i<PageCount;++i)q(resource+XboxPageTable+8*i,heap+0x10000+0x100*i);
        q(resource+XboxPageTable+8*8,page);
        CHECK(read(s,mod::ImageBase(base,&xbox),true).pageId==8&&read(s,base,true).pageId==10);
        mem=kept;CHECK(read(s,base,true).pageId==3);
    }
    // Asked with the focus: a path of one entry and no list is not read.
    CHECK(describe(read(s,base,true,true))=="paused flags=PauseMenu page=3:InGamePauseMenuPage phase=0 layers=1/0 world=1 item=unknown menu=- focus=unknown dialog=unknown");
    CHECK(matches(paused,"page:3")&&matches(paused,"page:InGamePauseMenu")&&matches(paused,"page:InGamePauseMenuPage")&&matches(paused,"paused+page:any")&&!matches(paused,"page:DeviceMenu")&&!matches(paused,"page:none"));
    // A page that is in no slot keeps its name; an unreadable or absurd name is left out.
    q(pages+PagesCurrent,page+0x800);
    auto other=read(s,base,true);CHECK(other.menuKnown&&other.page&&other.pageId==-1&&other.pageName.empty());
    CHECK(describe(other).find("page=other:?")!=std::string::npos&&matches(other,"page:any")&&!matches(other,"page:3"));
    q(pages+PagesCurrent,page);
    d(text-8,200);CHECK(read(s,base,true).pageName.empty()&&read(s,base,true).pageId==3);d(text-8,uint32_t(sizeof name-1));
    mem[text+2]=' ';CHECK(read(s,base,true).pageName.empty());mem[text+2]='G';
    // Guards: each object's class, the page manager's owner, the resource's class, the layer counts.
    q(menu,base+MenuVtable+8);CHECK(!read(s,base,true).menuKnown&&read(s,base,true).flagsKnown);q(menu,base+MenuVtable);
    q(pages,base+PagesVtable+8);CHECK(!read(s,base,true).menuKnown);q(pages,base+PagesVtable);
    q(pages+Owner,menu+8);CHECK(!read(s,base,true).menuKnown);q(pages+Owner,menu);
    q(layers,base+LayersVtable+8);CHECK(!read(s,base,true).menuKnown);q(layers,base+LayersVtable);
    d(layers+LayerCountB,5000);CHECK(!read(s,base,true).menuKnown);d(layers+LayerCountB,0);
    q(resource,base+ResourceVtable+8);{auto r=read(s,base,true);CHECK(r.menuKnown&&r.page==page&&r.pageId==-1&&r.pageName==name);}q(resource,base+ResourceVtable);
    CHECK(read(s,base,true).pageId==3);
    // Expressions: the form is checked without a state.
    for(const char* good:{"gameplay","!paused","PauseMenu","menu+TerminalOperation|paused","page:none","page:any","page:3","page:DeviceMenu","!page:Some_Page1","gameplay+!page:any|loading"})
        CHECK(validExpression(good));
    for(const char* bad:{"","play","pausemenu","unknown","menu+","|menu","menu||paused","page:","page:a b","page:123","page:19","!!menu","menu,paused","Gameplay"})
        CHECK(!validExpression(bad));
    CHECK(!validExpression(std::string(121,'a')));
    // The change log: one line per change.
    Watch w;CHECK(w.due(0)&&w.changed(paused,1000)&&!w.due(1100)&&w.due(1250)&&!w.changed(paused,1250)&&w.changed(closed,1500)&&w.text()==describe(closed));
    // The dump never fails, with or without a menu.
    q(list,page+0x40);q(layers+LayerArrayA,list);
    auto rows=dump(s,base);CHECK(rows.size()>8&&rows[0].find("UI dump state: paused")==0);
    bool sawIdentity=false;for(auto& r:rows)sawIdentity=sawIdentity||r=="UI dump page identity a0a1a2a3a4a5a6a7a8a9aaabacadaeaf";CHECK(sawIdentity);
    q(base+mod::game::Menu::Slot,0);{auto none=dump(s,base,true);CHECK(none.size()==3&&none[0].find("world=1")!=std::string::npos&&none[1].find("UI dump chain: menu 0 ")==0);}
    // The terminal's screens (page 0 for all of them): the device menu's sub-page, the focus path and the in-page dialog.
    {   q(base+mod::game::Menu::Slot,menu);
        const uint64_t device0=heap+0x20000,hub=heap+0x21000,device=heap+0x22000,tags=heap+0x30000,res=heap+0x60000,blocks=heap+0x80000,path=heap+0x90000,modal=heap+0x91000;
        const uint64_t itemVtable=base+0x3bc8db8;
        zero(device0,0x40);const char dname[]="ui_device_menu_view";q(device0+PageName,device0+0x30);d(device0+0x28,sizeof dname-1);put(device0+0x30,dname,sizeof dname-1);
        q(resource+PageTable,device0);q(pages+PagesCurrent,device0);q(state+FlagsNow,bit(0));q(state+FlagsNext,bit(0));
        // Element resources (named like pages), tags (children counted at +0x20, array +0x28, parent +0x30, resource +0x50)
        // and wide strings (length at +8, UTF-16 from +0x10).
        auto resource_=[&](unsigned i,const std::string& n){uint64_t r=res+0x100*i;q(r+ElementName,r+0x40);d(r+0x38,uint32_t(n.size()));put(r+0x40,n.data(),n.size());return r;};
        auto wide=[&](unsigned i,const std::u16string& t,int32_t length=-1){uint64_t b=blocks+0x400*i;d(b+WideLength,uint32_t(length<0?int32_t(t.size()):length));put(b+WideChars,t.data(),2*t.size());return b;};
        auto tagAt=[&](unsigned i){return tags+0x400*i;};
        auto tag=[&](unsigned i,uint64_t vtable,uint64_t parent,uint64_t element,std::vector<uint64_t> kids,uint64_t text=0){
            uint64_t t=tagAt(i);zero(t,0x110);q(t,vtable);q(t+TagParent,parent);q(t+TagResource,element);d(t+TagChildCount,uint32_t(kids.size()));q(t+TagChildren,t+0x200);
            for(size_t k=0;k<kids.size();++k)q(t+0x200+8*k,kids[k]);
            if(text)q(t+TextTagText,text);
            return t;};
        const uint64_t textVtable=base+TextTagVtable;
        // root > list > three rows; row 2 holds a text, a panel with a text, and a non-text tag with a string at +0x100.
        uint64_t root=tagAt(0),list_=tagAt(1),row0=tagAt(2),row1=tagAt(3),row2=tagAt(4);
        tag(0,itemVtable,0,resource_(0,"ui_device_menu_view"),{list_});
        tag(1,itemVtable,root,resource_(1,"lst_mission"),{row0,row1,row2});
        tag(2,itemVtable,list_,resource_(2,"lst_item"),{});tag(3,itemVtable,list_,resource_(2,"lst_item"),{});
        tag(4,itemVtable,list_,resource_(2,"lst_item"),{tagAt(5),tagAt(6),tagAt(8)});
        tag(5,textVtable,row2,resource_(3,"txt_name"),{},wide(0,u"  Order No. 12 "));
        tag(6,itemVtable,row2,resource_(4,"pnl"),{tagAt(7)});
        tag(7,textVtable,tagAt(6),resource_(5,"txt_dest"),{},wide(1,u"Lake \"Knot\"|City é\U0001F600"));
        tag(8,itemVtable,row2,resource_(6,"img"),{},wide(2,u"not a text"));
        auto entry=[&](uint64_t at,int i,uint64_t t){q(at+PathStride*uint64_t(i),t?t+TagEmbedded:0);};
        entry(path,0,row2);entry(path,1,list_);entry(path,2,root);
        q(layers+LayerArrayA,path);d(layers+LayerCountA,3);d(layers+LayerCountB,0);q(layers+LayerArrayB,0);q(layers+ModalDialog,0);
        // Without the focus asked for, nothing more is read and the line is as before.
        CHECK(read(s,base,true).subPage==-1&&!read(s,base,true).focusKnown&&describe(read(s,base,true)).find(" menu=")==std::string::npos);
        // No hub yet: the sub-page is unknown, the focus is read.
        auto noHub=read(s,base,true,true);
        CHECK(noHub.pageId==0&&noHub.subPage==-1&&noHub.focusKnown&&noHub.focusTag==row2&&noHub.focusIndex==2&&noHub.focusName=="lst_item");
        const std::string shown="text=\"Order No. 12|Lake 'Knot'/City \xc3\xa9\xf0\x9f\x98\x80\"";
        CHECK(describe(noHub)=="menu flags=TerminalOperation page=0:ui_device_menu_view phase=0 layers=3/0 world=1 item=unknown menu=unknown focus=lst_item#2 "+shown+" dialog=none");
        CHECK(!matches(noHub,"menu:Mission")&&!matches(noHub,"!menu:Mission")&&matches(noHub,"focus:lst_item+dialog:none")&&!matches(noHub,"dialog:any"));
        // The hub's device menu: sub-page 3 (Mission).
        zero(device,0x80);q(base+mod::game::UIHub::Slot,hub);q(hub,base+mod::game::UIHub::Vtable);q(hub+mod::game::UIHub::Device,device);q(device,base+DeviceVtable);mem[device+DeviceSubPage]=3;
        auto orders=read(s,base,true,true);
        CHECK(orders.subPage==3&&describe(orders).find(" menu=Mission focus=lst_item#2 ")!=std::string::npos);
        CHECK(matches(orders,"menu+menu:Mission+focus:lst_item")&&!matches(orders,"menu:Top")&&matches(orders,"!menu:Top")&&matches(orders,"focus:any+!focus:none"));
        mem[device+DeviceSubPage]=9;CHECK(describe(read(s,base,true,true)).find(" menu=Preparation ")!=std::string::npos);
        mem[device+DeviceSubPage]=0x25;CHECK(describe(read(s,base,true,true)).find(" menu=sub37 ")!=std::string::npos&&!matches(read(s,base,true,true),"menu:None"));
        mem[device+DeviceSubPage]=3;
        q(device,base+DeviceVtable+8);CHECK(read(s,base,true,true).subPage==-1);q(device,base+DeviceVtable);
        q(hub,base+mod::game::UIHub::Vtable+8);CHECK(read(s,base,true,true).subPage==-1);q(hub,base+mod::game::UIHub::Vtable);
        // Another page: the device menu's byte is not its screen.
        q(pages+PagesCurrent,page);{auto p=read(s,base,true,true);CHECK(p.pageId==3&&p.subPage==-1&&describe(p).find(" menu=- focus=lst_item#2 ")!=std::string::npos&&!matches(p,"menu:Mission"));}
        q(pages+PagesCurrent,device0);
        // A path that does not hold together (the next entry is not the focused tag's parent) is not read.
        entry(path,1,row0);{auto broken=read(s,base,true,true);CHECK(!broken.focusKnown&&describe(broken).find(" menu=Mission focus=unknown dialog=unknown")!=std::string::npos);
            CHECK(!matches(broken,"focus:none")&&!matches(broken,"!focus:none")&&!matches(broken,"dialog:none"));}
        entry(path,1,list_);
        entry(path,0,0);CHECK(!read(s,base,true,true).focusKnown);entry(path,0,row2);
        // An empty path: no focus.
        d(layers+LayerCountA,0);{auto empty=read(s,base,true,true);CHECK(empty.focusKnown&&!empty.focusTag&&describe(empty).find(" focus=none dialog=none")!=std::string::npos&&matches(empty,"focus:none"));}
        d(layers+LayerCountA,3);
        // A parent with absurdly many children: no index. A name with a space, one with a quote.
        d(list_+TagChildCount,5000);CHECK(read(s,base,true,true).focusIndex==-1&&describe(read(s,base,true,true)).find(" focus=lst_item text=")!=std::string::npos);d(list_+TagChildCount,3);
        resource_(2,"lst item");CHECK(read(s,base,true,true).focusName=="lst_item");resource_(2,"lst\"item");CHECK(read(s,base,true,true).focusName.empty()&&describe(read(s,base,true,true)).find(" focus=?#2 ")!=std::string::npos);
        resource_(2,"lst_item");
        // A long text is cut, not dropped (its stated length runs past the readable characters).
        wide(0,std::u16string(MaxTextChars,u'x'),100000);CHECK(read(s,base,true,true).focusText.substr(0,10)=="xxxxxxxxxx"&&read(s,base,true,true).focusText.size()==MaxShownText);
        wide(0,u"  Order No. 12 ");
        // The "Head out?" dialog: the modal path holds the focused button and the dialog; it wins over the normal path.
        uint64_t dlg=tagAt(10),ok=tagAt(11),cancel=tagAt(12);
        tag(10,itemVtable,root,resource_(10,"dlg_head_out"),{tagAt(13),ok,cancel});
        tag(13,textVtable,dlg,resource_(11,"txt_msg"),{},wide(10,u"Head out?"));
        tag(11,textVtable,dlg,resource_(12,"btn_ok"),{},wide(11,u"OK"));
        tag(12,textVtable,dlg,resource_(13,"btn_cancel"),{},wide(12,u"Cancel"));
        entry(modal,0,ok);entry(modal,1,dlg);q(layers+LayerArrayB,modal);d(layers+LayerCountB,2);q(layers+ModalDialog,dlg);
        auto head=read(s,base,true,true);
        CHECK(head.focusTag==ok&&head.dialogTag==dlg&&head.focusIndex==1&&dialogOpen(s,base));
        CHECK(describe(head).find(" menu=Mission focus=btn_ok#1 text=\"OK\" dialog=dlg_head_out dialogtext=\"Head out?|OK|Cancel\"")!=std::string::npos);
        CHECK(matches(head,"dialog:dlg_head_out+focus:btn_ok")&&matches(head,"dialog:any")&&!matches(head,"focus:lst_item"));
        entry(modal,0,cancel);CHECK(describe(read(s,base,true,true)).find(" focus=btn_cancel#2 text=\"Cancel\" ")!=std::string::npos);
        // The dump lists both paths by name and the dialog.
        auto rows=dump(s,base,true);bool sawPath=false,sawModal=false,sawDialog=false;
        for(auto& r:rows){sawPath=sawPath||(r.find("UI dump layerA path[1] tag ")==0&&r.find(" lst_mission")!=std::string::npos);
            sawModal=sawModal||(r.find("UI dump layerB path[0] ")==0&&r.find(" btn_cancel")!=std::string::npos);
            sawDialog=sawDialog||(r.find("UI dump dialog tag ")==0&&r.find("dlg_head_out \"Head out?|OK|Cancel\"")!=std::string::npos);}
        CHECK(sawPath&&sawModal&&sawDialog);
        // The dialog closed: back to the list.
        d(layers+LayerCountB,0);q(layers+ModalDialog,0);CHECK(!dialogOpen(s,base));CHECK(read(s,base,true,true).focusTag==row2&&matches(read(s,base,true,true),"dialog:none"));
        // A real order list row carries its decorative panels and cursor variants before its text panel: more than
        // 64 tags. The reader must reach the text, not stop at 64 nodes (the Mission rows' text= was empty live).
        {
            const uint64_t deepList=tagAt(20),deep=tagAt(21),deepText=tagAt(102);
            uint64_t decorParent[40],decorChild[40];
            for(unsigned i=0;i<40;++i){decorParent[i]=tagAt(22+i);decorChild[i]=tagAt(62+i);}
            tag(20,itemVtable,root,resource_(20,"lst_deep"),{deep});
            std::vector<uint64_t> kids;for(unsigned i=0;i<40;++i)kids.push_back(decorParent[i]);kids.push_back(deepText);
            tag(21,itemVtable,deepList,resource_(21,"itm_mission_menu_list_item"),kids);
            for(unsigned i=0;i<40;++i){
                tag(22+i,itemVtable,deep,resource_(22,"pnl_decor"),{decorChild[i]});
                tag(62+i,itemVtable,decorParent[i],resource_(23,"txu_decor"),{});
            }
            tag(102,textVtable,deep,resource_(24,"txt_mission_menu_list_item_name_listfocus"),{},
                wide(30,u"Emergency Provisions Delivery: South KC"));
            entry(path,0,deep);entry(path,1,deepList);entry(path,2,root);
            auto many=read(s,base,true,true);
            CHECK(many.focusName=="itm_mission_menu_list_item"&&
                  many.focusText.find("Emergency Provisions Delivery: South KC")!=std::string::npos);
            entry(path,0,row2);entry(path,1,list_);entry(path,2,root);
        }
        for(const char* good:{"menu:Mission","focus:lst_item","dialog:none","!dialog:any+menu:Top"})CHECK(validExpression(good));
        for(const char* bad:{"menu:","focus:a b","dialog:x-y","menu:Mission!"})CHECK(!validExpression(bad));
    }
    // The room exit only in a settled room (bd4: asked during the room's load, the game faulted and hung).
    {   const uint64_t room=bit(3),loadingInRoom=room|bit(26)|bit(28)|bit(30)|bit(31+10);
        CHECK(privateRoomSettled(true,room)&&privateRoomSettled(true,room|bit(31+8)));   // + StayPrivateRoom
        CHECK(!privateRoomSettled(true,loadingInRoom)&&!privateRoomSettled(true,room|bit(6))&&!privateRoomSettled(true,room|bit(22))&&!privateRoomSettled(true,room|bit(26))
              &&!privateRoomSettled(true,0)&&!privateRoomSettled(false,room));}
    if(!failures)std::puts("ui state, page, guard, expression and log checks passed");
    return failures?1:0;
}
