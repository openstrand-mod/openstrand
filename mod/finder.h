#pragma once
// Something to play (docs/reference/features/job-finder.md; config `job_finder`, on by itself on a server with the rule open_play): the
// server's jobs and matches on the overlay's catalogue, who wants to play what right now, and one key (`play_key`, F11) that always does
// the next thing: look, join a player who asks, go to the start, begin. What a press does is a puppet.job line (fetch, go, unload) or a
// move of the porter; the caller carries it out. Pure: no game, no server, no clock but the caller's.
#include "jobclient.h"
#include "overlay.h"
#include "here.h"
#include "places.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::finder {
std::shared_ptr<const overlay::Plan> planOf(const jobs::Job&);   // its places from above; nullptr when it has none
constexpr uint64_t AskMs=45000,HelloMs=15000,SayMs=6000,AfterMs=40000,HoldMs=450,LandMs=8000;   // how long an ask is offered, the first hint shown, a line said, what comes next asked after a run, the key held for the list, how long he is in a land before he is told whose it is
inline std::string linkOf(const std::string& id,const std::string& name={}){const auto n=unicode::slug(name);return "https://openstrand-mod.github.io/openstrand/join/#job="+id+(n.empty()?"":"/"+n);}   // as the launcher's jobLinkOf; the name is for who reads the link
constexpr double HereMetres=100;   // so near its middle he is in the hub already
constexpr uint64_t EventAheadMs=45000,EventTurnMs=6000,EventNearMs=300000,EventSoonMs=90000;   // taken to its start so long before; who is next on the list begins it if the one before did not; told so long before, and in its last minute and a half
constexpr double GoMetres=60;                              // farther from the start than this the key takes him there
// The job loaded in this game, as the key needs it.
struct Run { enum class Is : uint8_t { None,Loaded,Ready,Starting,Running,Over } is=Is::None;std::string name,why;double metres=0;unsigned here=0,coming=0,min=1;bool reachable=true;uint32_t digest=0,team=0; };   // why: he cannot go there now; team: the convoy of a run that is over for him, 0 when he dropped it (he may come back)
struct Act { std::string line,say;bool go=false,back=false,refresh=false;std::string build,along;uint64_t visit=0,quiet=0;std::string name,report;int64_t event=0;bool comes=false;std::string home,change,down,hide,side,crew,share,shareAs; };   // share: that home of his, shareAs: "crew" may build on it, he "alone", or "back" to what he left; crew: to send as it is (api::JobCrew); side: he plays for this one now, "none" nobody's; home: to this place; change: open it in the Strandbox; down: take it down; hide: not in his game (or in it again)
     // line: for puppet.job; go: to the loaded job's start; back: where he came from; build: open this job in the Strandbox; visit: to this player; along: build along with those who build this one; quiet: turn this player (name) silent or not; report: to send to the host (api::Report)
enum class Key : uint8_t { Up,Down,Left,Right,Enter,Back,PageUp,PageDown,Erase,More };   // More: what else there is to do about the card: silence a player, report him or a job
// What he came for (config `play_as`, chosen in the launcher): what the list opens on when nobody asks, whether he is asked along, what he is told first.
enum class Came : uint8_t { Matches,Deliver,People,Build };
inline Came cameFor(const std::string& w){return w=="deliver"?Came::Deliver:w=="people"?Came::People:w=="build"?Came::Build:Came::Matches;}
class Finder {
public:
    explicit Finder(uint64_t self,std::string keyName):self_(self),key_(std::move(keyName)){}
    void jobs(std::vector<jobclient::Listed>);                                     // the server's list
    void asking(const std::vector<jobclient::Asking>&,uint64_t now);               // and who wants to play
    void week(std::optional<jobclient::Week> w);                                  // the porters of the week, and what all of them do together
    const std::optional<jobclient::Week>& week() const {return week_;}
    // The porter levels. What he reached since the last answer is told once (takeReached): the first answer tells nothing, he had it before.
    void standing(std::optional<jobclient::Standing>);
    const std::optional<jobclient::Standing>& standing() const {return standing_;}
    // The next world event. eventStep: every tick; shortly before it begins whoever signed up is taken to its start, and the first of them who stands there begins it.
    void event(std::optional<jobclient::WorldEvent> e){event_=std::move(e);}
    const std::optional<jobclient::WorldEvent>& event() const {return event_;}
    Act eventStep(const Run&,uint64_t now);
    std::vector<std::string> takeReached(){return std::exchange(reached_,{});}
    void here(std::vector<travel::Here> v){here_=std::move(v);std::stable_sort(here_.begin(),here_.end(),[](auto& a,auto& b){return (a.metres<0?1e9:a.metres)<(b.metres<0?1e9:b.metres);});}   // who else is on the server, the nearest first
    void sided(int status,const std::string& why,uint64_t now);     // what the server said to the side he chose
    void crews(std::optional<jobclient::Crews>);                                   // the crews; who asks him along, or asks to come into his, is told once (takeReached)
    const std::optional<jobclient::Crews>& crews() const {return crews_;}
    void crewed(int status,const std::string& why,uint64_t now);                   // what the server said to what he did about a crew
    const jobclient::Listed* next() const;                          // what opens after the job he loaded last, for a quest line
    void homes(std::vector<places::Listed>,std::set<std::string> hidden);          // the places that stay in this world (places.h)
    void building(std::vector<jobclient::Building> v){rooms_=std::move(v);}        // jobs that others build together now
    bool heard(uint64_t player,uint32_t digest,uint64_t now);                      // a wish just told; true: the list has to be read again (not known, or no name)
    void over(uint64_t player,uint32_t digest){const auto i=wants_.find(player);if(i!=wants_.end()&&i->second.digest==digest)wants_.erase(i);}   // he wants to play it no more
    void open(uint64_t now){about_.reset();shown_=true;shelf_=card_=0;search_.clear();openedAt_=now;}
    void openAt(size_t shelf,uint64_t now){open(now);shelf_=std::min(shelf,shelves()-1);}                 // where somebody in the world sends him (personkinds::Shelves)
    std::string board(const std::string& what,uint64_t now) const;                 // what a sign says that tells the news (signkinds::Live); lines apart by '|'
    void show(const std::string& id);                                              // a job link: opens on it once the list has it
    void close(){about_.reset();shown_=false;search_.clear();}
    bool shown() const {return shown_;}
    Act press(const Run&,uint64_t now);                                            // the play key
    bool acts(const Run&,uint64_t now) const;                                      // pressed now it would do something else than open or close the list: held (HoldMs) it opens the list all the same
    Act list(const Run&,uint64_t now);                                             // the play key, held
    Act key(Key,const Run&,uint64_t now);
    void type(char32_t c);
    void quiet(std::set<uint64_t> ids){quiet_=std::move(ids);}   // whom he does not want to hear: said on their cards, their wish to play not shown
    void reported(int status,bool again,uint64_t now);           // what the server said to a report
    void hands(bool pad){pad_=pad;}                                 // a controller's buttons are named on the cards
    void speaks(std::function<std::string(const std::string&)> f){words_=std::move(f);}   // flyedit.h Hand::speaks
    void came(Came c){came_=c;}
    void builder(std::string keyName){build_=std::move(keyName);}                 // the key that builds a job here, "" none: told after the finder's own
    // Where he is: told in a line when he has come into land that a side holds, and what [the land] on a sign says. region 0: not known.
    void stands(unsigned region,const jobs::Point& at,uint64_t now);
    void hello(uint64_t now){if(!firstAt_)firstAt_=now;}                           // in the world for the first time: the key is shown for a while
    void movedFrom(bool yes){canGoBack_=yes;}
    void saw(const Run&,uint64_t now);                                             // every tick: when a run ended; he is not asked back into that one
    void say(const std::string& t,uint64_t now,bool good=false){say_=t;good_=good;sayUntil_=now+SayMs;}   // good: it went well, not a warning
    overlay::Catalogue catalogue(const Run&,unsigned region,uint64_t now) const;
    overlay::Hint hint(const Run&,uint64_t now) const;                             // on: false when there is nothing to tell
    size_t known() const {return jobs_.size();}
    // The job whose card is looked at and whose plan is not known yet, "" none: asked for once. plan: what the server sent of it (the job as text).
    std::string peek(const Run&,uint64_t now);
    size_t plan(const std::string& id,const std::string& job);                  // how many places it shows
private:
    struct Want { std::string name;uint32_t digest=0;std::string mode;uint64_t at=0;bool no=false,event=false;uint32_t team=0;uint64_t began=0;unsigned players=0; };   // team: a run under way, begun at `began`
    struct Item { enum class Is : uint8_t { Job,Leave,GoBack,Again,Like,Build,Along,Porter,Person,Choice,Me,Ever,Goal,Event,Home,Side,Pick,Crew,Begin,Asks,Mate,Named } is=Is::Job;const jobclient::Listed* job=nullptr;const Want* want=nullptr;unsigned wants=0;const jobclient::Building* room=nullptr;const travel::Here* person=nullptr;const jobclient::Porter* porter=nullptr;const char* choice="";const places::Listed* home=nullptr;int side=-1;const jobclient::Crew* crew=nullptr;const jobclient::Mate* mate=nullptr;const std::pair<uint64_t,std::string>* asks=nullptr;std::string word={}; };   // choice: quiet, words, play, broken, back
    struct About { uint64_t player=0;std::string job,name;size_t card=0;std::string home={};bool mine=false;int side=-1;uint64_t crew=0;bool naming=false,mate=false; };   // what the choices are about; card: where he was
    int holds(int land) const {return week_&&week_->sided&&land>=0?week_->held[size_t(land)]:-1;}   // the side, -1 nobody
    int land_=-1,told_=-1;uint64_t landAt_=0,landUntil_=0;                         // the land he is in, since when; the last one he was told of, shown until
    std::vector<Item> items(const Run&,uint64_t now) const;
    bool joins(const jobclient::Listed& j) const {return j.locked=="faction"&&j.side>=0&&standing_&&standing_->his.side<0;}   // the work of a side, for somebody on none: its card leads to joining them
    const jobclient::Listed* byDigest(uint32_t) const;
    overlay::Hint line(const Run&,uint64_t now) const;                            // the hint without what holding the key does
    std::pair<const Want*,const jobclient::Listed*> newest(uint64_t now) const;
    size_t shelves() const;
    std::string modeOf(const jobclient::Listed&) const;
    const Want* underWay(const Run&,uint64_t now) const;                           // he stands alone at the start of a job that others are in the middle of
    Act load(const jobclient::Listed&,const std::string& mode);
    uint64_t self_;std::string key_;std::vector<jobclient::Listed> jobs_;std::vector<jobclient::Building> rooms_;std::vector<travel::Here> here_;std::vector<places::Listed> homes_;std::set<std::string> hidden_;std::optional<jobclient::Week> week_;std::optional<jobclient::Standing> standing_;std::optional<jobclient::Crews> crews_;std::set<std::string> crewTold_;std::string typed_,crewSaid_;std::vector<std::string> reached_;std::optional<jobclient::WorldEvent> event_;int64_t eventTaken_=0;uint64_t eventGo_=0;Act signUp(uint64_t now);bool eventNear(uint64_t now) const;std::map<uint64_t,Want> wants_;std::map<std::string,std::string> mode_;
    std::pair<std::string,std::string> last_;std::set<std::string> liked_;std::map<std::string,std::shared_ptr<const overlay::Plan>> plans_;std::optional<std::pair<uint32_t,uint64_t>> join_;std::string peeked_;uint64_t peekedAt_=0;   // the job he loaded last here (id, mode); those he has liked
    Came came_=Came::Matches;bool shown_=false,leaves_=false,canGoBack_=false;size_t shelf_=0,card_=0;std::string search_,link_,say_,build_;std::set<uint64_t> quiet_;std::optional<About> about_;bool pad_=false,good_=false;std::function<std::string(const std::string&)> words_;uint64_t overAt_=0,sayUntil_=0,openedAt_=0,firstAt_=0,readAt_=0;bool goWhenLoaded_=false;std::map<uint32_t,uint64_t> done_;   // done_: the convoys whose run is over for him, since when
    bool playedOut(const jobclient::Asking&,uint64_t now) const;                   // of a run under way: the one that is over for him, not one begun since
public:
    // The run under way he chose to join: its convoy and when it began, once he stands at the start.
    std::optional<std::pair<uint32_t,uint64_t>> takeJoin(){auto j=join_;join_.reset();return j;}
    bool takeGoWhenLoaded(){return std::exchange(goWhenLoaded_,false);}             // he joined someone: to the start as soon as the job is there
};
}
