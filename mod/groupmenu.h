#pragma once
// The group's menu (docs/design/group-menu.md; config `group_menu`): what happened while the player was away, where his cargo is, what waits for him, what
// can be taken back, and the switches. Plain data in (the server's journal, the things the game and the ledger know, names), rows and previews out; what he
// chooses comes back as an Act the caller carries out. Nothing moves before its preview was shown. Pure: no game, no server, no clock but the caller's.
#include "overlay.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::groupmenu {
constexpr uint64_t SayMs=6000,CardMs=20000;constexpr size_t CardRows=5;
// ---- One key for the menu and for the panel that shows while it is held: a short press is for the menu
constexpr uint64_t HoldMs=350;
class OneKey {
public:
    struct Now { bool press=false,held=false; };                                          // press: the menu opens, or closes; held: the panel shows
    Now look(bool down,bool open,uint64_t now){
        Now r;
        if(down&&!down_){since_=now;done_=open;r.press=open;}                             // it closes at once
        else if(!down&&down_)r.press=!done_&&now-since_<HoldMs;
        down_=down;
#ifndef MUTANT_GROUPMENU_KEY_CLOSES_AND_SHOWS
        r.held=down&&!done_&&now-since_>=HoldMs;
#else
        r.held=down&&now-since_>=HoldMs;
#endif
        return r;}
private:
    bool down_=false,done_=false;uint64_t since_=0;
};
// ---- What the server says (GET /coop/journal, world/journal.h)
struct Line { uint64_t id=0;int64_t at=0;std::string kind,by,whom;bool mine=false,everybody=false,undone=false;uint32_t hash=0;int64_t count=1,order=0,kept=0,made=0,waiting=0,undo=0;std::vector<int64_t> orders; };   // at: the caller's seconds; whom: whose thing it was, when he did it
struct Item { int64_t n=0;uint32_t hash=0;double amount=0;std::string where="porter",carrier;int slot=0; };
struct Batch { std::string id,how;int64_t at=0;bool ready=false;std::vector<Item> items; };
struct Far { std::string id,where,who;uint32_t hash=0;double amount=0;int64_t order=0,area=0;int unit=-1;bool placed=false;std::array<double,3> at{}; };   // a thing of his that is not with him, or one of an order; at: as the mod says places (y up); unit: of the order's
struct Journal { std::string version;bool unchanged=false;uint64_t seen=0;std::vector<Line> lines;std::vector<Batch> waiting;std::set<std::string> fetched;std::vector<Far> elsewhere; };   // lines: the newest first; fetched: the cases that can be put back
std::optional<Journal> journalOf(const std::string& body,int64_t seconds);   // nothing when it is no such answer
// ---- What the game and the ledger say about his cargo now
struct Thing {
    enum class Is : uint8_t { With,Vehicle,Locker,Other,Ground,Mule } is=Is::With;
    uint32_t hash=0;double amount=0;std::string id={},who={},place={};int64_t order=0;double metres=-1;std::optional<overlay::Vec3> at={}; };   // id: the case, "" none; who: has it; place: the name of the locker's place, "" not known
std::vector<Thing> thingsOf(std::vector<Thing> his,const std::vector<Far>&,const std::set<int64_t>& underWay,int64_t area,const std::array<double,3>& me);   // his: what is with him; underWay: the orders whose cases he asks after; me: as Far::at
void put(Thing&,const std::array<double,3>& at,const std::array<double,3>& me);           // where it lies and how far that is; both as Far::at
struct Setting { std::string key,name,text;bool on=false,later=false; };                 // later: from the next start on
struct Names { std::function<std::string(uint32_t hash,double amount)> item;std::function<std::string(int64_t mission)> order;std::function<double(uint32_t hash,double amount)> weight; };   // in the player's language, "" (below 0) not known
// ---- What he does
enum class Key : uint8_t { Up,Down,Left,Right,Enter,Back,PageUp,PageDown,More };          // Left, Right, PageUp, PageDown: the page before and after; More: the second thing that can be done
struct Act {
    enum class Is : uint8_t { None,Fetch,Aside,Undo,Seen,Way,NoWay,Set } is=Is::None;
    std::vector<std::pair<std::string,std::vector<int64_t>>> batches;                      // Fetch: which things of which batch
    std::vector<std::string> ids;uint64_t line=0;                                          // Aside; Undo, Seen
    std::string name,key;std::optional<overlay::Vec3> at;bool on=false;                    // Way; Set
    explicit operator bool() const {return is!=Is::None;}
    bool operator==(const Act& o) const {return is==o.is&&batches==o.batches&&ids==o.ids&&line==o.line&&key==o.key&&on==o.on;}
};
std::string codeOf(const std::string& body);                                              // why the server refused, the word at the end of its message: "found"
std::vector<std::string> bodies(const Act&);                                               // the requests of it: Fetch and Aside to the ledger, Undo and Seen to the journal
class Menu {
public:
    enum class Page : uint8_t { Away,Cargo,History,Settings };
    Menu(std::string keyName,bool card):key_(std::move(keyName)),card_(card){}
    void names(Names n){names_=std::move(n);}
    void read(Journal,uint64_t now);
    void things(std::vector<Thing> v){things_=std::move(v);}
    void settings(std::vector<Setting> v){settings_=std::move(v);}
    void room(float points){room_=points;}                                                // how high the list is (overlay::MenuLayout::room)
    void hands(bool pad){pad_=pad;}
    void way(const std::string& id){way_=id;}                                             // the case the way is shown to, "" none
    void open();
    void close(){shown_=false;ask_.reset();looked_=told_;}
    bool shown() const {return shown_;}
    Act key(Key,uint64_t now);
    Act click(size_t page,size_t row,size_t act,uint64_t now);                            // the mouse, on one of them; npos: not on it
    static constexpr size_t npos=size_t(-1);
    Act step();                                                               // every tick: what he has in front of him is read
    void answered(const Act&,int status,const std::string& code,uint64_t moved,uint64_t now);   // what the server said to it; moved: how many things
    size_t news() const;                                                                  // lines since he was here last that he has not looked at
    size_t waits() const;                                                                 // things that wait for him
    std::set<int64_t> orders() const;                                                     // those the lines speak of
    const std::string& version() const {return journal_.version;}
    const std::vector<Far>& elsewhere() const {return journal_.elsewhere;}
    overlay::Menu picture(uint64_t now) const;
    void calm(uint64_t now){if(card_&&!cardAt_&&!cardDone_&&known_&&since_&&!recent().empty())cardAt_=now;}   // he stands in the world and nothing goes on: the card may come
    overlay::Tidings tidings(uint64_t now) const;
private:
    struct Offer { std::string text;Act act;std::string why={};std::optional<overlay::Menu::Detail> ask={};std::optional<Page> to={}; };   // why: it cannot be done; ask: shown first; to: only leads there
    struct Entry { std::string id;overlay::Menu::Row row;overlay::Menu::Detail detail;std::vector<Offer> offers; };
    std::vector<Page> pages() const;
    std::vector<Entry> entries(uint64_t now) const;
    std::vector<Entry> away(uint64_t now) const;std::vector<Entry> cargo(uint64_t now) const;std::vector<Entry> history(uint64_t now) const;std::vector<Entry> switches() const;
    Entry entry(const Line&,uint64_t now) const;
    Offer undo(const Line&) const;Offer fetch(const std::vector<std::pair<const Batch*,const Item*>>&,bool all) const;
    std::vector<const Line*> recent() const;                                              // what others did, and what became of his own things, since he was here last
    std::string item(uint32_t,double amount=0) const;std::string order(int64_t) const;
    size_t chosen(const std::vector<Entry>&) const;
    void choose(const std::vector<Entry>&,size_t);void turn(Page);void check(uint64_t now);void say(std::string t,uint64_t now,bool good=false){say_=std::move(t);good_=good;sayUntil_=now+SayMs;}
    Act offer(const Entry&,size_t,uint64_t now);
    std::string key_;bool card_;Names names_;Journal journal_;std::vector<Thing> things_;std::vector<Setting> settings_;
    bool cardDone_=false,known_=false,shown_=false,pad_=false,good_=false;std::optional<uint64_t> since_;uint64_t looked_=0,told_=0,cardAt_=0,sayUntil_=0;float room_=670;
    Page page_=Page::Away;std::map<Page,std::pair<std::string,size_t>> at_;std::map<Page,size_t> first_;std::string say_,way_;   // at_: the row he chose on a page, by its name and by its place
    struct Ask { Act act;overlay::Menu::Detail detail; };std::optional<Ask> ask_;
};
}
