// The group's menu in the game (groupmenu.h, docs/design/group-menu.md): the server's journal read in the background, what the game and the ledger know of his
// cargo, the names of things and orders, the keys, the mouse and the controller. What it looks like is overlay_ui.cpp's; mod_runtime_cards.cpp puts it in the picture.
#include "runtime.h"
#include "suitcolor.h"
#include "../core/api.h"
#include "groupmenu.h"
#include "icons.h"
#include "featuretext.h"
#include "hudcover.h"
#include "itemnames.h"
#include "board.h"
#include "roster.h"
#include "serverinfo.h"
#include "cardhands.h"
#include <chrono>
#include <ctime>
#include <fstream>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
namespace gm=mod::groupmenu;
constexpr uint64_t ReadMs=30000,OpenReadMs=4000,AfterMs=400,LostMs=15000,ThingsMs=300,StoryMs=1000,NextMs=2000,CalmMs=6000,PeopleMs=500,PolicyMs=15000,StatusMs=1000;   // how often the journal is read, and while the menu is open; how long after something was done; again after no answer; his things; what the story is at; what the launcher says of the next start; so long nothing goes on before the card comes; who is here; what the server says of itself; what the mod does
constexpr unsigned JournalMs=3000;
constexpr double Reached=4;                                                                     // so near nobody needs to be shown the way
int64_t seconds(uint64_t now){return int64_t(now/1000);}
}
struct Runtime::GroupMenu {
    std::unique_ptr<gm::Menu> menu;std::unique_ptr<mod::jobclient::Worker> worker;gm::OneKey sticks;bool group=true;std::map<unsigned,bool> keyWas;
    uint64_t peopleAt=0,policyAt=0,statusAt=0;std::future<mod::strand::Fetched> policy;mod::serverinfo::Policy says;gm::Server::Is server=gm::Server::Is::None;
    uint64_t readAt=0,thingsAt=0,storyAt=0,nextAt=0,calmFrom=0,nextAsk=1;bool reading=false,told=false,dirty=false;int status=-1;
    // What was asked of the ledger: one act may be several requests, answered one by one.
    struct Open { gm::Act act;size_t left=0;uint64_t moved=0;int status=200;std::string code; };std::vector<std::shared_ptr<Open>> open;std::map<uint64_t,std::shared_ptr<Open>> asked;
    std::map<std::string,gm::Act> posted;uint64_t nextPost=1;
    mod::itemnames::Reader items;std::map<int64_t,std::string> orders;uint64_t ordersAt=0;
    mod::cardhands::Hands hands;
    std::string way,wayName;std::optional<mod::overlay::Vec3> wayAt;uint64_t waySeen=0;std::filesystem::path command;
    world::menusettings::Wishes set,atStart;                                                       // the settings: what he changed while this game runs, and what it began with
};
bool Runtime::groupMenuShown() const {return groupMenu&&groupMenu->menu->shown();}
bool Runtime::groupMenuFresh(){return groupMenu&&std::exchange(groupMenu->dirty,false);}
// The panel of the game's text that shows while the key is held (mod_runtime_hudtext.cpp): only where the menu cannot be drawn, which says all of it and more.
bool Runtime::groupPanelHeld() const {
    return (!groupMenu||!mod::overlay::trouble().empty())&&modKey(config.storyPanelKey);}
void Runtime::groupMenuStart(){
    groupMenuTried=true;
    if(!config.groupMenu||!config.overlay)return;
    // Without a group there is no cargo of his to tell of: only who is here, the settings and what the mod does.
    const auto at=serverAt();const bool group=at&&!config.strandToken.empty()&&(config.caseLedger||config.storyShared)&&(config.groupMenuKey||(config.storyPanel&&config.storyPanelKey));
    const bool people=at&&(config.serverInfo||config.groupBoard||config.groupRoster);if(!group&&!people&&!config.statusScreen)return;
    auto g=std::make_shared<GroupMenu>();g->group=group;const auto name=group?keyName(config.groupMenuKey?config.groupMenuKey:config.storyPanelKey):std::string();
    g->menu=std::make_unique<gm::Menu>(name,group&&config.groupMenuNews,group);
    if(people)g->menu->people({},{},0);
    if(config.statusScreen)g->menu->status({});
    gm::Names n;GroupMenu* raw=g.get();
    n.item=[this,raw](uint32_t hash,double amount){return sampler?raw->items.name(*sampler,sampler->base,hash,amount,mod::nowMs()):std::string();};
    n.weight=[this,raw](uint32_t hash,double amount){const auto* i=sampler?raw->items.find(*sampler,sampler->base,hash,mod::nowMs()):nullptr;return i?mod::itemnames::heavy(*i,amount):-1.;};
    n.order=[raw](int64_t m){const auto o=raw->orders.find(m);return o==raw->orders.end()?std::string():o->second;};
    g->menu->names(std::move(n));
    if(group){const uint32_t address=at->address;const uint16_t port=at->port;const std::string base=at->base,token=config.strandToken;
    g->worker=std::make_unique<mod::jobclient::Worker>([=](const mod::jobclient::Request& r){
        auto f=r.method=="GET"?mod::strand::get(address,port,base+r.path,token,JournalMs):mod::strand::post(address,port,base+r.path,token,r.body,JournalMs);return mod::jobclient::Answer{f.status,f.body};});}
    if(!modFolder.empty())g->command=modFolder/"puppet.groupmenu";
    groupMenu=std::move(g);note(("GROUPMENU on: "+(group?name:std::string("no group"))+"\n").c_str());}
// The keys of its pages are the menu's wherever it can be drawn; the game's own text shows them otherwise (serverinfo.h, roster.h, modstatus.h).
bool Runtime::groupMenuTakes(gm::Menu::Page p) const {return groupMenu&&groupMenu->menu->has(p)&&mod::overlay::trouble().empty();}
void Runtime::groupMenuHands(bool on){
    auto& h=groupMenu->hands;if(on==h.held())return;
    if(on&&!h.locks()&&sampler)h.lock(mod::dialog::nativeLock(*sampler,0x4d475250));   // 'MGRP'
    h.hold(on,chatBox&&chatBox->typing());
    listKey.store(!on?0u:groupMenu->group?(config.groupMenuKey?config.groupMenuKey:config.storyPanelKey):0xffu,std::memory_order_relaxed);}
void Runtime::groupMenuStop(){
    if(!groupMenu)return;
    if(groupMenu->menu)groupMenu->menu->close();
    groupMenuHands(false);groupMenu->hands.release();groupMenu.reset();}
void Runtime::groupMenuFrame(){if(groupMenu)groupMenu->hands.frame();}   // every frame
void Runtime::groupMenuDo(const gm::Act& a,uint64_t now){
    using Is=gm::Act::Is;if(!a)return;
    auto& g=*groupMenu;const auto bodies=gm::bodies(a);
    if(a.is==Is::Way){g.way=a.ids.empty()?std::string():a.ids[0];g.wayName=a.name;g.wayAt=a.at;g.waySeen=now;g.menu->way(g.way);g.menu->close();note(("GROUPMENU shows the way to "+g.way+"\n").c_str());return;}
    if(a.is==Is::Go){   // as from the server's page: the server decides, and what comes of it is said on the display
        const bool busy=travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling;g.menu->close();
        if(!busy){travelWanted=a.key;travelVisit=false;travelNextPoll=0;chatLines.emplace_back(u"Asking the server for travel...");}
        note(busy?"GROUPMENU goes to nobody: he is being set down\n":"GROUPMENU asks to go to another player\n");return;}
    if(a.is==Is::Watch){g.menu->close();const uint64_t id=a.ids.empty()||a.ids[0].size()<2?0:std::strtoull(a.ids[0].c_str()+1,nullptr,10);
        const bool did=id&&spectateWatch(id,a.name);if(!did)chatLines.emplace_back(u"They cannot be watched right now.");note(did?"GROUPMENU watches another player\n":"GROUPMENU cannot watch that player\n");return;}
    if(a.is==Is::NoWay){g.way.clear();g.wayAt.reset();g.menu->way({});return;}
    if(a.is==Is::Undo||a.is==Is::Seen){for(auto& b:bodies){const auto tag="say "+std::to_string(g.nextPost++);g.posted[tag]=a;g.worker->post({tag,"POST",api::Journal,b});}if(a.is==Is::Undo)note(("GROUPMENU asks to take back line "+std::to_string(a.line)+"\n").c_str());return;}
    if(a.is==Is::Answer){using R=mod::earlyfinish::Finish::Reply;bool took=false;
        {std::lock_guard<std::mutex> guard(earlyLock);took=earlyFinish.reply(uint64_t(a.mission),a.party,a.nonce,a.key=="back"?R::Back:a.key=="yes"?R::Yes:R::No,now);}
        note(("GROUPMENU answers the question about order "+std::to_string(a.mission)+": "+a.key+(took?"":", which is over")+"\n").c_str());
        g.menu->answered(a,took?200:409,took?"":"over",0,now);g.storyAt=0;return;}
    if(a.is==Is::Wish){std::error_code ec;const auto file=storyFolder/world::groupstory::WishFile;
        if(!a.wish)std::filesystem::remove(file,ec);
        else{auto part=file;part+=".part";{std::ofstream f(part,std::ios::binary|std::ios::trunc);f<<world::groupstory::document(*a.wish).dump();f.close();if(!f)ec=std::make_error_code(std::errc::io_error);}if(!ec)std::filesystem::rename(part,file,ec);}
        note(("GROUPMENU the next start: "+(a.wish?a.wish->say:std::string("nothing decided"))+(ec?", not written: "+ec.message():std::string())+"\n").c_str());
        g.menu->answered(a,ec?500:200,{},0,now);g.nextAt=0;groupMenuNext(now);return;}
    if(a.is==Is::Set){namespace ms=world::menusettings;std::error_code ec;auto w=groupMenuWishes();w[a.key]=a.value;
        const auto file=storyFolder/ms::WishesFile;auto part=file;part+=".part";{std::ofstream f(part,std::ios::binary|std::ios::trunc);f<<ms::document(w).dump();f.close();if(!f)ec=std::make_error_code(std::errc::io_error);}if(!ec)std::filesystem::rename(part,file,ec);
        if(!ec){g.set[a.key]=a.value;settingNow(a.key,a.value);}
        note(("GROUPMENU setting "+a.key+" is to be "+a.value+(ec?", not written: "+ec.message():std::string())+"\n").c_str());
        g.menu->answered(a,ec?500:200,{},0,now);g.nextAt=0;groupMenuNext(now);return;}
    if(a.is!=Is::Fetch&&a.is!=Is::Aside)return;
    if(!caseCore){g.menu->answered(a,0,{},0,now);return;}
    auto o=std::make_shared<GroupMenu::Open>();o->act=a;
    auto ask=[&](mod::caseledger::Core::Asked q){q.id=g.nextAsk++;g.asked[q.id]=o;++o->left;caseCore->ask(std::move(q));};
    if(a.is==Is::Aside)ask({0,true,{},{},a.ids});else for(auto& [batch,items]:a.batches)ask({0,false,batch,items,{}});
    note(("GROUPMENU asks to "+std::string(a.is==Is::Aside?"put "+std::to_string(a.ids.size())+" back":"fetch from "+std::to_string(a.batches.size())+" batches")+"\n").c_str());}
void Runtime::groupMenuAnswers(uint64_t now){
    auto& g=*groupMenu;
    for(auto& [q,r]:g.worker->take()){
        if(q.tag=="read"){g.reading=false;const auto j=r.status==200?gm::journalOf(r.body,seconds(now)):std::nullopt;
            if(j){const bool same=j->unchanged;g.menu->read(*j,now);g.dirty|=!same;g.thingsAt=0;
                if(!g.told){g.told=true;note(("GROUPMENU journal read: "+std::to_string(j->lines.size())+" lines, "+std::to_string(g.menu->news())+" new, "+std::to_string(g.menu->waits())+" things wait\n").c_str());}}
            else{g.readAt=now+LostMs;if(r.status!=g.status)note(("GROUPMENU journal not read: status "+std::to_string(r.status)+"\n").c_str());}
            g.status=r.status;continue;}
        const auto p=g.posted.find(q.tag);if(p==g.posted.end())continue;
        const auto a=p->second;g.posted.erase(p);std::string code;
        if(r.status!=200)code=gm::codeOf(r.body);
        if(a.is==gm::Act::Is::Undo)note(("GROUPMENU take back: status "+std::to_string(r.status)+(code.empty()?"":" "+code)+"\n").c_str());
        g.menu->answered(a,r.status,code,0,now);g.dirty=true;g.readAt=std::min(g.readAt,now+AfterMs);}
    if(caseCore)for(auto& t:caseCore->takeTold()){
        const auto i=g.asked.find(t.id);if(i==g.asked.end())continue;
        const auto o=i->second;g.asked.erase(i);o->moved+=t.moved;if(t.status!=200){o->status=t.status;o->code=t.code;}
        if(--o->left)continue;
        note(("GROUPMENU answered: status "+std::to_string(o->status)+(o->code.empty()?"":" "+o->code)+", "+std::to_string(o->moved)+" things\n").c_str());
        g.menu->answered(o->act,o->moved?200:o->status,o->code,o->moved,now);g.dirty=true;g.readAt=std::min(g.readAt,now+AfterMs);}}
// What the group's story is at: the document everything else that shows it goes by.
void Runtime::groupMenuStory(uint64_t now){
    auto& g=*groupMenu;if(!config.storyShared||now<g.storyAt)return;
    g.storyAt=now+StoryMs;
    auto s=gm::storyOf(storyStateDocument().dump());if(!s)return;
    const bool order=g.way.size()>1&&g.way[0]=='o';bool led=false;
    for(auto& o:s->orders){if(const auto m=orderGoals.find(uint64_t(o.mission));o.here&&m!=orderGoals.end())gm::put(o.at,o.metres,m->second,cache.local.position);
        if(order&&g.way=="o"+std::to_string(o.mission)&&o.at){g.wayAt=o.at;g.waySeen=now;led=true;}}
    if(order&&!led&&now>g.waySeen+OpenReadMs)groupMenuWayEnds();                       // handed in, or not his any more
    g.menu->story(std::move(*s),now);if(g.menu->shown())g.dirty=true;}
// What the launcher writes about the next start, and what he said to it so far.
void Runtime::groupMenuNext(uint64_t now){
    auto& g=*groupMenu;if(now<g.nextAt||storyFolder.empty())return;
    g.nextAt=now+NextMs;namespace gs=world::groupstory;
    const auto slurp=[&](const char* name){std::ifstream f(storyFolder/name,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});};
    gm::Turn t;std::optional<gm::Wish> w;
    try{if(const auto text=slurp(gs::TurnFile);!text.empty())t=gs::turn(json::parseFile(text,gs::TurnBytes));}catch(const std::exception& e){noteLimited("groupmenu-turn",60000,std::string("GROUPMENU what the launcher says of the next start is not readable: ")+e.what());}
    try{if(const auto text=slurp(gs::WishFile);!text.empty())w=gs::wish(json::parseFile(text,gs::TurnBytes));}catch(const std::exception&){}
    if(!t.of.empty()&&w&&!gm::standing(t,w)){std::error_code ec;std::filesystem::remove(storyFolder/gs::WishFile,ec);w.reset();note("GROUPMENU the group's story has gone on: what was decided about the next start is open again\n");}
    if(t.of.empty())w.reset();
    groupMenuSettings();
    g.menu->next(std::move(t),std::move(w),int64_t(std::time(nullptr)),now);if(g.menu->shown())g.dirty=true;}
// What he has changed and the launcher has not taken over yet.
world::menusettings::Wishes Runtime::groupMenuWishes(){
    namespace ms=world::menusettings;std::ifstream f(storyFolder/ms::WishesFile,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(f)),{});if(text.empty())return {};
    try{return ms::wishes(json::parseFile(text,ms::FileBytes));}catch(const std::exception& e){noteLimited("groupmenu-wishes",60000,std::string("GROUPMENU what was changed on the page Settings is not readable: ")+e.what());return {};}}
void Runtime::groupMenuSettings(){
    namespace ms=world::menusettings;auto& g=*groupMenu;std::ifstream f(storyFolder/ms::SettingsFile,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(f)),{});if(text.empty())return;
    try{auto all=ms::choices(json::parseFile(text,ms::FileBytes));if(g.atStart.empty())for(auto& c:all)g.atStart[c.key]=c.value;
        auto w=groupMenuWishes();for(auto& [k,v]:g.set)w[k]=v;                                 // (the launcher may have taken a change over already: the list is of the start)
        g.menu->settings(gm::settingsOf(std::move(all),w,g.atStart));}
    catch(const std::exception& e){noteLimited("groupmenu-settings",60000,std::string("GROUPMENU the settings are not readable: ")+e.what());}}
// A change the running game takes at once (gm::countsNow).
void Runtime::settingNow(const std::string& key,const std::string& value){
    if(!gm::countsNow(key))return;
    const bool on=value=="1";
    const auto other=[&](const char* k){for(auto* m:{&groupMenu->set,&groupMenu->atStart})if(const auto i=m->find(k);i!=m->end())return i->second=="1";return false;};   // two switches, one setting of the game
    if(key=="skip_bt_camera"){config.skipBtCamera=on;if(!on&&comfortStep_)comfortStep_->cameraOff();}
    else if(key=="hide_tips"){config.hideTips=on;if(!on&&comfortStep_)comfortStep_->tipsOff();}
    else if(key=="skip_results")config.skipResults=on;
    else if(key=="skip_loading_wait")config.skipLoadingWait=on;
    else if(key=="skip_all_scenes")config.skipScenes=on?"all":other("skip_known_scenes")?"repeated":"off";
    else if(key=="skip_known_scenes")config.skipScenes=other("skip_all_scenes")?"all":on?"repeated":"off";
    else if(key=="no_cargo_labels")config.cargoLabels=on?"none":other("few_cargo_labels")?"few":"all";
    else if(key=="few_cargo_labels")config.cargoLabels=other("no_cargo_labels")?"none":on?"few":"all";
    else if(key=="case_markers")config.caseMarkers=on;
    else if(key=="people_on_way")config.peopleOnWay=on;
    else if(key=="suit_color"){if(auto c=mod::suitcolor::choice(value))config.suitColor=*c;}}
void Runtime::groupMenuWayEnds(){auto& g=*groupMenu;note("GROUPMENU the way ends\n");g.way.clear();g.wayAt.reset();g.menu->way({});}
void Runtime::groupMenuThings(uint64_t now){
    auto& g=*groupMenu;if(now<g.thingsAt)return;
    g.thingsAt=now+ThingsMs;
    std::vector<gm::Thing> his;std::set<int64_t> under(ordersInWork.begin(),ordersInWork.end());
    if(caseCore)for(auto& m:caseCore->mine(ordersInWork)){using M=mod::caseledger::Core::Mine;gm::Thing t;t.is=m.is==M::With?gm::Thing::Is::With:m.is==M::Vehicle?gm::Thing::Is::Vehicle:m.is==M::Ground?gm::Thing::Is::Ground:gm::Thing::Is::Locker;t.hash=m.hash;t.amount=double(m.amount);t.id=m.id;t.order=int64_t(m.mission);
        if(m.is==M::Ground)gm::put(t,m.at,cache.local.position);his.push_back(std::move(t));}
    auto all=gm::thingsOf(std::move(his),g.menu->elsewhere(),under,int64_t(gameArea),cache.local.position);
    // The way goes with the thing; it ends when he has it, or nobody knows where it is any more.
    if(!g.way.empty()&&g.way[0]!='o'&&g.way[0]!='@'){const auto t=std::find_if(all.begin(),all.end(),[&](const gm::Thing& x){return x.id==g.way;});
        if(t!=all.end()&&t->at){g.wayAt=t->at;g.waySeen=now;}
        else if((t!=all.end()&&t->is==gm::Thing::Is::With)||now>g.waySeen+OpenReadMs)groupMenuWayEnds();}
    // The names of the orders that are spoken of.
    if(sampler&&now>=g.ordersAt){g.ordersAt=now+OpenReadMs;std::vector<uint64_t> ids;for(auto m:g.menu->orders())if(m>0&&!g.orders.count(m))ids.push_back(uint64_t(m));for(auto& t:all)if(t.order>0&&!g.orders.count(t.order))ids.push_back(uint64_t(t.order));
        if(!ids.empty())for(auto& o:orderNames.read(*sampler,sampler->base,ids))if(o.found&&(o.number||o.named)&&g.items.order(*sampler,sampler->base,o.address))g.orders[int64_t(o.mission)]=(o.number?"[Order No. "+std::to_string(o.number)+"] ":std::string())+o.name;}
    g.menu->things(std::move(all));if(g.menu->shown())g.dirty=true;}
// Who is here: those the player list knows, with the server's own list of names; what the server says of itself is asked for while the page is open.
void Runtime::groupMenuPeople(uint64_t now){
    auto& g=*groupMenu;auto& m=*g.menu;const bool page=m.shown()&&m.page()==gm::Menu::Page::Players,led=!g.way.empty()&&g.way[0]=='@';
    if(!m.has(gm::Menu::Page::Players)||(!m.shown()&&!led)||now<g.peopleAt)return;
    g.peopleAt=now+PeopleMs;
    if(g.policy.valid()&&g.policy.wait_for(std::chrono::seconds(0))==std::future_status::ready){const auto got=g.policy.get();auto p=got.status==200?mod::serverinfo::parse(got.body):mod::serverinfo::Policy{};
        g.server=p.read?gm::Server::Is::Read:gm::Server::Is::Silent;g.says=std::move(p);}
    if(page&&!g.policy.valid()&&now>=g.policyAt)if(const auto at=serverAt()){g.policyAt=now+PolicyMs;g.policy=policyRead(*at);if(g.server!=gm::Server::Is::Read)g.server=gm::Server::Is::Asking;}
    const bool canGo=config.travel&&travelAnswer.read&&travelAnswer.on;bool found=false;std::vector<gm::Person> seen;
    for(auto& r:rosterRows){gm::Person p;p.id="@"+std::to_string(r.key);p.name=r.name;p.nearby=r.nearby;p.otherArea=r.otherArea;p.state=mod::hudcover::plain(mod::roster::stateText(r.state));if(const auto c=r.nearby?playerColour(r.key):0;c)p.tint=mod::overlay::ofRgb(c);
        if(r.placeKnown&&!r.otherArea){p.metres=r.metres;p.heading=mod::hudcover::plain(mod::roster::direction(r.east,r.north));p.at=mod::overlay::Vec3{r.at[0],r.at[1],r.at[2]};}
        if(canGo)for(auto& t:travelAnswer.players){const auto id=std::strtoull(t.id.c_str(),nullptr,10);if(r.nearby?id==r.key:mod::hudmarkers::iconId(id)==r.key)p.go=t.id;}
        p.watch=r.nearby&&r.placeKnown&&config.spectate&&spectator;
        if(led&&g.way==p.id&&p.at){g.wayAt=p.at;g.waySeen=now;found=true;}
        seen.push_back(std::move(p));}
    if(led&&!found&&now>g.waySeen+LostMs)groupMenuWayEnds();                                  // gone, or in another region
    gm::Server s;s.is=g.server;s.name=g.says.name;s.preset=g.says.preset;s.known=g.says.known;s.limit=g.says.limit;s.online=g.says.onlineKnown?g.says.online:-1;s.rules=g.says.rules;for(auto& t:g.says.players)s.boards.push_back(mod::hudcover::plainLines(t));
    if(deliveryBoard)for(auto& o:deliveryBoard->underWay())s.deliveries.push_back({int64_t(o.mission),o.number,long(o.cargo),o.mine,o.premium,std::move(o.who)});
    m.people(gm::peopleOf(std::move(seen),g.says.names,config.nickname),std::move(s),now);if(page)g.dirty=true;}
void Runtime::groupMenuStatus(uint64_t now){
    auto& g=*groupMenu;auto& m=*g.menu;if(!m.shown()||!m.has(gm::Menu::Page::Status)||now<g.statusAt)return;
    g.statusAt=now+StatusMs;gm::Status s;const auto sum=statusSummary();s.version=sum.version;s.kind=sum.server.kind;s.server=sum.server.configured;s.online=sum.server.online;s.ping=sum.server.pingMs;s.players=sum.server.players;s.nearby=sum.server.near;
    s.mode=config.onlineServer.empty()?"On your own":config.shareStoryCases?"One story together":"Everyone their own story";
    for(auto& e:health.entries(now)){using H=mod::modstatus::State;if(e.state==H::Off)continue;
        gm::Part p;p.is=e.state==H::On?gm::Part::Is::On:e.state==H::Waiting?gm::Part::Is::Waiting:gm::Part::Is::Broken;p.key=e.key;p.name=e.title;p.group=e.group;p.reason=e.reason;p.now=e.now;
        for(auto& t:mod::featuretext::Table)if(e.key==t.key){p.about=t.first;break;}
        s.parts.push_back(std::move(p));}
    m.status(std::move(s));if(m.page()==gm::Menu::Page::Status)g.dirty=true;}
void Runtime::groupMenuOpen(std::optional<gm::Menu::Page> page,uint64_t now){
    auto& g=*groupMenu;if(!page)g.menu->open();else if(!g.menu->open(*page))return;
    g.readAt=0;g.thingsAt=0;g.ordersAt=0;g.storyAt=0;g.nextAt=0;g.peopleAt=0;g.policyAt=0;g.statusAt=0;
    if(g.group){groupMenuThings(now);groupMenuStory(now);}
    groupMenuNext(now);groupMenuPeople(now);groupMenuStatus(now);note(("GROUPMENU opened"+std::string(page?*page==gm::Menu::Page::Status?" on the mod's status":" on the players":"")+"\n").c_str());}
void Runtime::tickGroupMenu(uint64_t now){
    if(!groupMenuTried){if(!inWorldNow())return;groupMenuStart();}
    if(!groupMenu)return;
    auto& g=*groupMenu;auto& m=*g.menu;using K=gm::Key;
    if(g.worker)groupMenuAnswers(now);
    const bool world=inWorldNow()&&!pauseOnlyNow;
    if(g.worker&&world&&!g.reading&&now>=g.readAt){g.reading=true;g.readAt=now+(m.shown()||!g.way.empty()?OpenReadMs:ReadMs);g.worker->post({"read","GET",std::string(api::Journal)+"?where=1&version="+m.version(),""});}
    if(g.group&&(m.shown()||!g.way.empty()||now>=g.thingsAt+ReadMs))groupMenuThings(now);
    if(g.group&&(m.shown()||!g.way.empty()))groupMenuStory(now);
    groupMenuPeople(now);groupMenuStatus(now);
    if(m.shown())groupMenuNext(now);
    const bool other=(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||flyEditing||(jobBoard&&jobBoard->shown())||(finder&&finder->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown())||statusOpen||spectating()||terminalNow||photoModeNow||askUp();
    const bool may=world&&!other&&!inEvent&&!vitalsSeen.dead&&!vitalsSeen.caught;
    if(m.shown()&&!may)m.close();
    const bool was=m.shown(),can=may&&mod::overlay::trouble().empty()&&(!dialogApi||!dialogApi->free||dialogApi->free());
    // Its own key, and those of its pages: on another page they turn to theirs, on theirs they close it.
    using Page=gm::Menu::Page;struct Way { unsigned vk;std::optional<Page> to; };
    const Way ways[]={{g.group?(config.groupMenuKey?config.groupMenuKey:config.storyPanelKey):0u,{}},{(config.serverInfo||config.groupBoard)&&infoKeyFree()?mod::serverinfo::Key:0u,Page::Players},{config.groupRoster&&keyFree(mod::roster::ListKey)?mod::roster::ListKey:0u,Page::Players},{config.statusScreen?config.statusKey:0u,Page::Status}};
    for(auto& w:ways){if(!w.vk||(w.to&&!m.has(*w.to)))continue;
        const bool down=m.shown()?ownKey(w.vk):modKey(w.vk),press=down&&!g.keyWas[w.vk];g.keyWas[w.vk]=down;if(!press)continue;
        if(m.shown()&&(!w.to||m.page()==*w.to))m.close();else if(m.shown()||can)groupMenuOpen(w.to,now);}
    // Both sticks of a controller: a tap is the menu, held it is Strandbox where that is on (mod_runtime_interface.cpp). The lab's debug menu keeps them for itself.
    if(!mod::debugmenu::enabled(config)){
        const auto s=g.sticks.look((flyPad().buttons&mod::debugmenu::PadOpen)==mod::debugmenu::PadOpen,m.shown(),now);
        if(s.held&&!sticksHeld&&!m.shown())sticksLong=true;else if(!s.held)sticksLong=false;
        sticksHeld=s.held;
        if(s.press){if(m.shown())m.close();else if(can){groupMenuOpen({},now);m.hands(true);}}}
    if(m.shown()!=g.hands.held())groupMenuHands(m.shown());
    auto act=[&](const gm::Act& a){g.dirty=true;groupMenuDo(a,now);};
    {const auto z=mod::overlay::size();const auto l=mod::overlay::MenuLayout::of(float(z.first?z.first:1920),float(z.second?z.second:1080));m.room(l.room());
     const auto did=g.hands.look(flyPad().buttons,rawKeyDown);g.dirty|=did.pointed;using P=mod::cardhands::Press;
     if(did.click&&z.first){const float x=did.x,y=did.y;const auto p=m.picture(now);size_t page=gm::Menu::npos,row=gm::Menu::npos,button=gm::Menu::npos;m.hands(false);
        for(size_t i=0;i<p.pages.size();++i)if(l.page(i).has(x,y))page=i;
        for(size_t i=p.first;i<p.rows.size();++i)if(l.row(p,i).has(x,y))row=i;
        for(size_t i=0;i<p.detail.acts.size();++i)if(l.act(p.detail,i).has(x,y))button=i;
        if(button!=gm::Menu::npos||page!=gm::Menu::npos||row!=gm::Menu::npos||p.detail.ask)act(m.click(page,row,button,now));
        else if(!l.window.has(x,y)){m.close();g.dirty=true;}}
     for(auto& k:did.keys){if(!m.shown()||k.is==P::Digit)continue;
        m.hands(k.pad);act(m.key(k.is==P::Up?K::Up:k.is==P::Down?K::Down:k.is==P::Left?K::Left:k.is==P::Right?K::Right:k.is==P::Enter?K::Enter:k.is==P::Back?K::Back:k.is==P::PageUp?K::PageUp:k.is==P::PageDown?K::PageDown:k.is==P::Third?K::Third:K::More,now));}
     if(did.pad)m.hands(true);}
    if(!g.command.empty()&&commandWaiting(g.command))groupMenuCommand(takeCommand(g.command,"groupmenu"),now);
    if(m.shown())if(const auto a=m.step())groupMenuDo(a,now);
    if(m.shown()!=g.hands.held())groupMenuHands(m.shown());
    g.hands.settle(flyPad().buttons,rawKeyDown,now);   // given back once nothing is pressed any more: the B that closes the menu is no B in the game
    if(m.shown()!=was)g.dirty=true;
    // The card once nothing goes on for a while.
    const bool calm=may&&!m.shown()&&!(jobGlue&&jobGlue->runner())&&!(welcomeGuide&&welcomeGuide->shown(now))&&(!dialogApi||!dialogApi->free||dialogApi->free());
    if(!calm)g.calmFrom=0;else if(!g.calmFrom)g.calmFrom=now;else if(now>=g.calmFrom+CalmMs)m.calm(now);}
// The lab's hands: puppet.groupmenu "open [players|status]", "close", "key up|down|left|right|enter|back|more|third", "row TEXT", "state".
void Runtime::groupMenuCommand(const std::string& text,uint64_t now){
    auto& g=*groupMenu;auto& m=*g.menu;using K=gm::Key;static const std::map<std::string,K> keys={{"up",K::Up},{"down",K::Down},{"left",K::Left},{"right",K::Right},{"enter",K::Enter},{"back",K::Back},{"more",K::More},{"third",K::Third}};
    std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(w.size()<2||w.back()!=mod::runStamp()){note("GROUPMENU ignored a command for another process\n");return;}
    if(w[0]=="open")groupMenuOpen(w.size()==3&&w[1]=="players"?std::optional(gm::Menu::Page::Players):w.size()==3&&w[1]=="status"?std::optional(gm::Menu::Page::Status):std::nullopt,now);
    else if(w[0]=="close")m.close();
    else if(w[0]=="key"&&w.size()==3&&keys.count(w[1]))groupMenuDo(m.key(keys.at(w[1]),now),now);
    else if(w[0]=="row"&&w.size()>2){std::string part=w[1];for(size_t i=2;i+1<w.size();++i)part+=" "+w[i];const auto p=m.picture(now);size_t at=gm::Menu::npos;for(size_t i=p.rows.size();i--;)if((p.rows[i].text+" "+p.rows[i].sub+" "+p.rows[i].head).find(part)!=std::string::npos)at=i;
        if(at==gm::Menu::npos)note(("GROUPMENU no row says "+part+"\n").c_str());else groupMenuDo(m.click(gm::Menu::npos,at,gm::Menu::npos,now),now);}
    else if(w[0]!="state"){note("GROUPMENU command refused (open, close, key KEY, row TEXT, state)\n");return;}
    g.dirty=true;const auto p=m.picture(now);std::string t="GROUPMENU state "+std::string(p.open?"open":"closed")+", page "+(p.page<p.pages.size()?p.pages[p.page].name:std::string("none"))+", "+p.under+"\n";
    for(size_t i=0;i<p.rows.size();++i){const auto& r=p.rows[i];t+="GROUPMENU "+std::string(i==p.row?"> ":"  ")+(r.head.empty()?"":"["+r.head+"] ")+r.text+" | "+r.sub+" | "+r.side+(r.fresh?" (new)":"")+"\n";}
    t+="GROUPMENU detail "+p.detail.title+": "+p.detail.text;for(auto& f:p.detail.facts)t+=" | "+f.first+"="+f.second;for(auto& q:p.detail.points)t+=" | "+q;for(auto& a:p.detail.acts)t+=" <"+a.key+" "+a.text+(a.able?">":" (not now)>");
    t+=(p.say.empty()?"":" SAYS "+p.say)+"\n";note(t.c_str());}
void Runtime::groupMenuPaint(mod::overlay::Scene& scene,std::string& key,uint64_t now){
    if(!groupMenu||!config.overlay)return;
    auto& g=*groupMenu;auto& m=*g.menu;const bool world=inWorldNow()&&!inEvent&&!pauseOnlyNow;if(!world)return;
    if(m.shown()){
        scene.play=true;scene.menu=m.picture(now);scene.cursor=g.hands.cursor();scene.cx=g.hands.x();scene.cy=g.hands.y();scene.hint={};scene.steps={};scene.goal.reset();
        key+=(key.empty()?"menu|":"+menu|")+std::to_string(now/100);return;}
    if(scene.catalogue.open)return;
    if(auto t=m.tidings(now);t.on){scene.play=true;scene.tidings=std::move(t);key+=(key.empty()?"news|":"+news|")+std::to_string(scene.tidings.rows.size());}
    if(g.wayAt&&!scene.goal){
        if(!arenaCamera)placesLook();
        const auto& at=cache.local.position;const double metres=std::hypot((*g.wayAt)[0]-at[0],(*g.wayAt)[1]-at[2]);
        if(arenaCamera){mod::overlay::Vec3 to=*g.wayAt;to[2]+=1;constexpr uint32_t Gold=0xff5ccfff;const auto icon=uint16_t(g.way[0]=='o'?mod::icons::Flag:g.way[0]=='@'?mod::icons::Person:mod::icons::Crate);
            char far[24];if(metres<1000)std::snprintf(far,sizeof far,"%.0f m",metres);else std::snprintf(far,sizeof far,"%.1f km",metres/1000);
            if(metres>Reached)scene.goal=mod::overlay::Goal{to,g.wayName,far,Gold,icon};
            mod::overlay::Label l;l.at=to;l.text=g.wayName;l.sub=far;l.color=Gold;l.icon=icon;scene.labels.push_back(std::move(l));
            scene.play=true;key+=(key.empty()?"way|":"+way|")+std::to_string(now/100);}}}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
