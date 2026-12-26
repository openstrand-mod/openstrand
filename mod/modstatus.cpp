#include "modstatus.h"
#include "featuretext.h"
#include "hudtext.h"
#include <algorithm>
#include <cstring>

namespace mod::modstatus {
// Every Health method holds its own lock for the whole call: the table is read and written from the game thread, the network
// thread and the status document's reader. (The mutant drops it: the thread test must then lose the table.)
#ifdef MUTANT_MODSTATUS_NO_LOCK
#define HEALTH_LOCK (void)0
#else
#define HEALTH_LOCK std::lock_guard<std::mutex> g(lock)
#endif
const char* stateName(State s){
    switch(s){case State::Off:return "off";case State::On:return "on";case State::Waiting:return "waiting";case State::Unavailable:return "unavailable";case State::Failing:return "failing";}
    return "off";}

// Parents come before their children. The first group wired: the story and cargo features.
const std::vector<Feature>& registry(){
    static const std::vector<Feature> r{
        {"case_ledger","","Story","Story cases"},
        {"order_cargo","case_ledger","Story","A friend's dropped case"},
        {"case_markers","case_ledger","Story","Case markers"},
        {"story_panel","","Story","Story panel"},
        {"status_screen","","Status","Status screen"},
        {"online_server","","Server","Link to the group server"},
        {"login_ticket_guard","","Server","Steam sign-in guard"},
        {"server_world","online_server","Server","This server's structures"},
        {"offer_strand","online_server","Server","Offering your save to the group"},
        {"group_roster","","Players","Player list"},
        {"gestures","","Players","Gestures"},
        {"group_pings","","Players","Pings and likes"},
        {"group_signals","","Players","Signals of players near"},
        {"group_shout","group_signals","Players","Shouts"},
        {"group_rescue","","Players","Blood for a player who is down"},
        {"group_pull_free","","Players","Help a caught player struggle free"},
        {"group_carry","","Players","Carry a player who is down"},
        {"group_scan","","Players","Share Odradek scans"},
        {"spectate","","Players","Watch other players' deliveries"},
        {"others_bodies","","Players","Other players' characters"},
        {"others_gear","others_bodies","Players","Other players' gear"},
        {"auto_continue","","Start","Loading the last save at start"},
        {"own_look","","Players","Your own look"},
        {"partner_tag","","Players","Names above other players"},
        {"chat","online_server","Players","Text chat"},
        {"travel","online_server","Players","Travel through the server page"},
        {"player_map","online_server","Map","Other players on the map"},
        {"player_hud","player_map","Map","Other players as HUD markers"},
        {"group_markers","online_server","Map","Share map pins"},
        {"group_handover","","Cargo","Hand cargo over"},
        {"group_load","group_handover","Cargo","Load cargo onto a friend's vehicle"},
        {"parked_vehicles","","World","Vehicles left for the others"},
        {"others_vehicles","","World","Other players' vehicles"},
        {"vehicle_push","","World","Solid vehicles"},
        {"vehicle_drive_apply","","World","Driven vehicles"},
        {"rider_pose","","World","Seated riders"},
        {"others_carts","","World","Other players' carriers"},
        {"build_received","","World","Other players' structures"},
        {"build_social","","World","Likes on structures"},
        {"group_materials","","World","Materials and repairs together"},
        {"group_signs","","World","Signs at once"},
        {"group_ziplines","","World","Ziplines across players"},
        {"group_roads","","World","Roads and structure levels together"},
        {"group_footpaths","","World","Footpaths walked together"},
        {"group_wear","","World","Timefall wear in step"},
        {"group_voidouts","","World","Share voidout craters"},
        {"group_orders","","World","Standard orders taken together"},
        {"group_replays","","World","Boss Battle replays together"},
        {"story_lead","","Story","Leading story orders"},
        {"cutscene_skip","","Story","Skipping cutscenes together"},
        {"story_dialogs","","Story","Questions as dialogs"},
        {"group_bosses","","Enemies","Story bosses together"},
        {"host_fights","","Enemies","Fights together"},
        {"group_gazer_authority","","Enemies","Gazers react to every Sam"},
        {"group_bt_hunts","","Enemies","Another player's BT hunt"},
        {"catch_feed","","Enemies","Catcher events seen (capture only)"},
        {"share_world_cargo","case_ledger","Cargo","Shared lost cargo"},
        {"world_cargo_veto","share_world_cargo","Cargo","Lost cargo made once"},
        {"mule_cargo","case_ledger","Cargo","MULE loot"},
    };
    return r;}
static const Feature* declared(const std::string& key){
    for(auto& f:registry())if(key==f.key)return &f;
    return nullptr;}
std::string titleOf(const std::string& key){
#ifndef MUTANT_MODSTATUS_TITLE_FALLBACK
    for(auto& t:featuretext::Table)if(key==t.key)return t.title;
#endif
    if(auto* f=declared(key))return f->title;
    return key;}
std::string groupOf(const std::string& key){
    if(auto* f=declared(key))return f->group;
    for(auto& t:featuretext::Table)if(key==t.key)return t.group;
    return "Other";}

bool noticeWorthy(State from,State to){
    const bool bad=to==State::Unavailable||to==State::Failing;
    const bool wasBad=from==State::Unavailable||from==State::Failing;
#ifdef MUTANT_MODSTATUS_NOTICE_ANY_CHANGE
    return bad;
#else
    return bad&&!wasBad;
#endif
}
std::string notice(std::set<std::string>& told,const std::string& key,const std::string& title,State from,State to,const std::string& reasonId,const std::string& keyName){
    if(!noticeWorthy(from,to))return "";
#ifndef MUTANT_MODSTATUS_NOTICE_REPEATS
    if(!told.insert(key+"\n"+reasonId).second)return "";
#else
    (void)told;
#endif
    return "OpenStrand: "+title+" not working fully"+(keyName.empty()?std::string(" - see the log"):" - "+keyName+" for details");}
std::string addressKind(const std::string& url){
    size_t at=url.find("://");at=at==std::string::npos?0:at+3;
    size_t end=url.find_first_of(":/",at);std::string host=url.substr(at,end==std::string::npos?std::string::npos:end-at);
    auto num=[&](const std::string& s,size_t& i)->int{int n=-1;size_t j=i;while(j<s.size()&&s[j]>='0'&&s[j]<='9'){n=(n<0?0:n)*10+(s[j]-'0');if(n>999)return -1;++j;}if(j==i)return -1;i=j;return n;};
    int o[4]{};size_t i=0;bool ip=true;
    for(int k=0;k<4&&ip;++k){o[k]=num(host,i);if(o[k]<0||o[k]>255)ip=false;else if(k<3){if(i>=host.size()||host[i]!='.')ip=false;else ++i;}}
    if(ip&&i!=host.size())ip=false;
    if(!ip)return host.empty()?"":"internet address";
    if(o[0]==100&&o[1]>=64&&o[1]<=127)return "Tailscale address";
    if(o[0]==127||o[0]==10||(o[0]==192&&o[1]==168)||(o[0]==172&&o[1]>=16&&o[1]<=31))return "local network";
    return "internet address";}
std::string keyLabel(unsigned vk){
    if(!vk)return "";
    if(vk>=0x70&&vk<=0x87)return "F"+std::to_string(vk-0x6f);
    if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9'))return std::string(1,char(vk));
    return "key "+std::to_string(vk);}

Health::Slot& Health::slot(const std::string& key){
    if(slots.empty())for(auto& f:registry()){slots.emplace_back(f.key,Slot{});}   // declared features first, so a parent is evaluated before its children
    for(auto& s:slots)if(s.first==key)return s.second;
    slots.emplace_back(key,Slot{});return slots.back().second;}
static std::string join(unsigned n,const std::string& what){
    return what+" ("+std::to_string(n)+(n==1?" time":" times")+" in the last 10 minutes)";}
void Health::setKeyName(const std::string& name){HEALTH_LOCK;keyName=name;}
void Health::evaluate(uint64_t now){
    // The declared features first, in order, then any other key that was reported.
    for(auto& f:registry())slot(f.key);
    for(auto& kv:slots){
        Slot& s=kv.second;const std::string& key=kv.first;
        // The window slides: a failure older than WindowMs no longer counts (exactly WindowMs old: gone).
        s.failed.erase(std::remove_if(s.failed.begin(),s.failed.end(),[&](uint64_t t){
#ifdef MUTANT_MODSTATUS_WINDOW_FOREVER
            (void)t;return false;
#else
#ifdef MUTANT_MODSTATUS_WINDOW_EDGE
            return now>=t&&now-t>WindowMs;
#else
            return now>=t&&now-t>=WindowMs;
#endif
#endif
        }),s.failed.end());
        State state=State::On;std::string reason,reasonId;
        const Feature* f=declared(key);
        const Slot* parent=nullptr;
        if(f&&f->parent[0])for(auto& o:slots)if(o.first==f->parent)parent=&o.second;
#ifdef MUTANT_MODSTATUS_PARENT_FAILING_WAITS
        const bool parentWaits=parent&&parent->state!=State::On;
#else
        const bool parentWaits=parent&&parent->state!=State::On&&parent->state!=State::Failing;
#endif
#ifdef MUTANT_MODSTATUS_PARENT_IGNORED
        const bool parentNeeded=false;
#else
        const bool parentNeeded=parentWaits;
#endif
#ifdef MUTANT_MODSTATUS_OFF_LAST
        const bool off=!s.asked&&!s.refused&&s.unavailableWhy.empty();
#else
#ifdef MUTANT_MODSTATUS_REFUSE_OFF
        const bool off=!s.asked;
#else
        const bool off=!s.asked&&!s.refused;
#endif
#endif
#ifdef MUTANT_MODSTATUS_FAILING_ONE
        const size_t failingAt=1;
#else
        const size_t failingAt=FailingAt;
#endif
        auto becomeWaiting=[&]{
            if(parentNeeded){
                state=State::Waiting;const std::string t=titleOf(f->parent);
                reason="needs "+t;
                if(parent->state==State::Waiting)reason+=", which is waiting";
                else if(parent->state==State::Unavailable)reason+=", which is not working";
                reasonId=reason;return true;}
            if(!s.waitingWhy.empty()){state=State::Waiting;reason=reasonId=s.waitingWhy;return true;}
            return false;};
        auto becomeUnavailable=[&]{
            if(s.unavailableWhy.empty())return false;
            state=State::Unavailable;reason=reasonId=s.unavailableWhy;return true;};
        if(off){state=State::Off;}
#ifdef MUTANT_MODSTATUS_WAITING_FIRST
        else if(becomeWaiting()){}
        else if(becomeUnavailable()){}
#else
        else if(becomeUnavailable()){}
        else if(becomeWaiting()){}
#endif
        else if(s.failed.size()>=failingAt){state=State::Failing;reason=join(unsigned(s.failed.size()),s.failKind);reasonId="failing:"+s.failKind;}
        #ifdef MUTANT_MODSTATUS_SINCE_ALWAYS
        if(true){
#else
        if(!s.seen||state!=s.state||reasonId!=s.reasonId){
#endif
            const State from=s.seen?s.state:State::Off;
            const std::string n=notice(told,key,titleOf(key),from,state,reasonId,keyName);
            if(!n.empty())pending.push_back(n);
            s.state=state;s.reasonId=reasonId;s.since=now;s.seen=true;}
        s.reason=reason;
    }
}
void Health::ask(const std::string& key,bool asked,uint64_t now){HEALTH_LOCK;slot(key).asked=asked;evaluate(now);}
void Health::unavailable(const std::string& key,const std::string& why,uint64_t now){HEALTH_LOCK;slot(key).unavailableWhy=why;evaluate(now);}
void Health::available(const std::string& key,uint64_t now){HEALTH_LOCK;auto& s=slot(key);s.unavailableWhy.clear();s.refused=false;evaluate(now);}
void Health::refuse(const std::string& key,const std::string& why,uint64_t now){HEALTH_LOCK;auto& s=slot(key);s.unavailableWhy=why;s.refused=true;evaluate(now);}
void Health::unsupported(const std::string& key,const std::string& why,uint64_t now){
#ifdef MOD_FAKE_NETWORK
    // The fake network build deliberately carries no game code, so a feature that cannot install its native calls here is
    // not an unhealthy live feature: it must not raise a player-facing problem or notice. The log line still says why.
    (void)key;(void)why;(void)now;
#else
    refuse(key,why,now);
#endif
}
void Health::waiting(const std::string& key,const std::string& why,uint64_t now){HEALTH_LOCK;slot(key).waitingWhy=why;evaluate(now);}
void Health::fail(const std::string& key,const std::string& what,uint64_t now){
    HEALTH_LOCK;auto& s=slot(key);s.failKind=what;s.failed.push_back(now);
    if(s.failed.size()>1000)s.failed.erase(s.failed.begin());
    evaluate(now);}
void Health::nowText(const std::string& key,const std::string& text){HEALTH_LOCK;slot(key).now=text;}
void Health::tick(uint64_t now){HEALTH_LOCK;evaluate(now);}
std::vector<Entry> Health::entries(uint64_t now){
    HEALTH_LOCK;evaluate(now);
    std::vector<Entry> out;
    for(auto& kv:slots){
        const Slot& s=kv.second;Entry e;e.key=kv.first;e.title=titleOf(kv.first);e.group=groupOf(kv.first);
        if(auto* f=declared(kv.first))e.parent=f->parent;
        e.state=s.state;e.reason=s.reason;e.now=s.now;e.since=s.since;e.failures=unsigned(s.failed.size());
        out.push_back(std::move(e));}
    return out;}
std::vector<std::string> Health::takeNotices(){HEALTH_LOCK;auto out=std::move(pending);pending.clear();return out;}

static std::string escape(const std::string& t){
    std::string o;for(unsigned char c:t){if(c=='"'||c=='\\'){o+='\\';o+=char(c);}else if(c<0x20||c>=0x7f)o+='?';else o+=char(c);}return o;}
std::string Health::json(uint64_t now){
    const auto es=entries(now);
    std::string o="{\"problems\":"+std::to_string(problemCount(es))+",\"features\":{";
    for(size_t i=0;i<es.size();++i){const auto& e=es[i];
        o+=(i?",":"");o+="\""+escape(e.key)+"\":{\"state\":\""+stateName(e.state)+"\",\"reason\":\""+escape(e.reason)+"\",\"since\":"+std::to_string(e.since)
          +",\"failures\":"+std::to_string(e.failures)+",\"now\":\""+escape(e.now)+"\"}";}
    return o+"}}";}

size_t problemCount(const std::vector<Entry>& entries){
    size_t n=0;for(auto& e:entries)if(e.state==State::Unavailable||e.state==State::Failing)++n;return n;}

namespace {
// Rows filled into pages of MaxRowsPerPage: `items` are (group, row); a group starts with its heading, which stays with the
// group's first row on the page, and a group that goes on to the next page repeats it as "<group> (continued)".
std::vector<std::vector<Row>> paginate(const std::vector<std::pair<std::string,Row>>& items){
    std::vector<std::vector<Row>> pages(1);std::string current;
    for(auto& it:items){
        const bool same=it.first==current;
        bool heading=!it.first.empty()&&!same;
#ifndef MUTANT_MODSTATUS_HEADING_ORPHAN
        const size_t need=heading?2:1;
#else
        const size_t need=1;
#endif
#ifndef MUTANT_MODSTATUS_ROW_LIMIT
        const size_t limit=MaxRowsPerPage;
#else
        const size_t limit=MaxRowsPerPage+1;
#endif
        if(limit<pages.back().size()+need){pages.emplace_back();heading=!it.first.empty();}
        if(heading)pages.back().push_back({
#ifndef MUTANT_MODSTATUS_NO_CONTINUED
            same?it.first+" (continued)":
#endif
            it.first,Tone::Heading});
        pages.back().push_back(it.second);current=it.first;}
    return pages;}
}

std::vector<Page> pages(const std::vector<Entry>& entries,const Summary& summary){
    std::vector<Page> out;
    const size_t problems=problemCount(entries);
    {Page p;p.title="OpenStrand";
     p.rows.push_back({summary.version.empty()?"OpenStrand":summary.version,Tone::White});
     {const ServerFacts& v=summary.server;
      if(!v.configured)p.rows.push_back({"Server: none",Tone::White});
      else if(!v.online)p.rows.push_back({"Server: "+(v.kind.empty()?std::string("group server"):v.kind)+", not connected",Tone::Yellow});
      else{std::string t="Server: "+(v.kind.empty()?std::string("group server"):v.kind);
#ifndef MUTANT_MODSTATUS_PING_ALWAYS
           if(v.pingMs>=0)t+=", ping "+std::to_string(v.pingMs)+" ms";
#else
           t+=", ping "+std::to_string(v.pingMs)+" ms";
#endif
           p.rows.push_back({t,Tone::White});
           if(v.players>=0){std::string q="Players: "+std::to_string(v.players)+" online";if(v.near>=0)q+=", "+std::to_string(v.near)+" near";p.rows.push_back({q,Tone::White});}}}
     p.rows.push_back({"Mode: "+(summary.mode.empty()?std::string("not in group play"):summary.mode),Tone::White});
     if(problems)p.rows.push_back({std::to_string(problems)+(problems==1?" problem":" problems")+": see the next page",Tone::Yellow});
     else p.rows.push_back({"No problems.",Tone::White});
     out.push_back(std::move(p));}
    // Problems: what is asked for and not working (yellow), then what waits for something (white).
    std::vector<std::pair<std::string,Row>> problemRows;
    for(auto& e:entries)if(e.state==State::Unavailable||e.state==State::Failing)problemRows.push_back({"Not working",{e.title+": "+e.reason,Tone::Yellow}});
    for(auto& e:entries)if(e.state==State::Waiting)problemRows.push_back({"Waiting",{e.title+": "+e.reason,Tone::White}});
    std::vector<std::pair<std::string,Row>> onRows;
    // The groups in the order of their first feature, so the page reads Story, Cargo, ... like the registry.
    std::vector<std::string> groups;
    for(auto& e:entries)if(e.state==State::On&&std::find(groups.begin(),groups.end(),e.group)==groups.end())groups.push_back(e.group);
    for(auto& g:groups)for(auto& e:entries)if(e.state==State::On&&e.group==g)onRows.push_back({g,{e.now.empty()?e.title:e.title+": "+e.now,Tone::White}});
    auto add=[&](const std::string& title,std::vector<std::pair<std::string,Row>> rows,const std::string& empty){
        if(rows.empty())rows.push_back({"",{empty,Tone::White}});
        const auto ps=paginate(rows);
        for(size_t i=0;i<ps.size();++i){Page p;p.title=ps.size()>1?title+" ("+std::to_string(i+1)+"/"+std::to_string(ps.size())+")":title;p.rows=ps[i];
            out.push_back(std::move(p));}};
    add("Problems",std::move(problemRows),"No problems.");
    add("On in this game",std::move(onRows),"Nothing is on.");
    return out;}

bool allowedNow(bool inWorld,bool cutscene,bool loading,bool paused,bool photoMode){
#ifdef MUTANT_MODSTATUS_PAUSED_OK
    paused=false;
#endif
    return inWorld&&!cutscene&&!loading&&!paused&&!photoMode;}
Screen step(Screen s,const Input& in,size_t pageCount){
    if(!pageCount)pageCount=1;
    if(!in.allowed)return {};
    if(!s.open){
#ifndef MUTANT_MODSTATUS_OPEN_LAST
        return in.pressed?Screen{true,0}:Screen{};
#else
        return in.pressed?Screen{true,pageCount-1}:Screen{};
#endif
    }
#ifndef MUTANT_MODSTATUS_ESCAPE_IGNORED
    if(in.escape)return {};
#endif
    if(in.pressed){
#ifndef MUTANT_MODSTATUS_NO_CLOSE
        if(s.page+1>=pageCount)return {};
#else
        if(s.page+1>=pageCount)return s;
#endif
        return {true,s.page+1};}
    if(s.page>=pageCount)s.page=pageCount-1;   // pages came and went (a problem cleared): stay on the last
    return s;}
std::vector<std::u16string> render(const Page& page,size_t index,size_t count,const std::string& key){
    std::vector<std::u16string> out;
    const size_t visible=84;
    {hudtext::Line l(visible);l.text("OPENSTRAND STATUS "+std::to_string(index+1)+"/"+std::to_string(count)+": "+page.title);out.push_back(l.str());}
    constexpr size_t Wrap=78,BodyLines=MaxPanelRows-2;
    size_t used=0;
    for(size_t i=0;i<page.rows.size();++i){
        const Row& r=page.rows[i];
        std::string first=r.text,second;
        // A long row goes on to a second line (cut at a space) while the lines still fit the panel, else it is cut by the line itself.
        const size_t rowsLeft=page.rows.size()-i;
        if(first.size()>Wrap&&r.tone!=Tone::Heading&&used+rowsLeft+1<=BodyLines){
            size_t cut=first.rfind(' ',Wrap);if(cut==std::string::npos||cut<Wrap/2)cut=Wrap;
            second="  "+first.substr(cut==Wrap&&first[cut]!=' '?cut:cut+1);first=first.substr(0,cut);}
        for(const std::string* t:{&first,&second}){
            if(t->empty())continue;
            hudtext::Line l(visible);
            switch(r.tone){
            case Tone::Heading:{std::string up=*t;for(auto& c:up)if(c>='a'&&c<='z')c=char(c-32);l.text(up);break;}
#ifndef MUTANT_MODSTATUS_NO_YELLOW
            case Tone::Yellow:l.colour("yellow",*t);break;
#else
            case Tone::Yellow:l.text(*t);break;
#endif
            default:l.text(*t);}
            out.push_back(l.str());++used;}}
    {hudtext::Line l(visible);
     const bool last=index+1>=count;
     if(key.empty())l.text("Esc closes");
     else l.text(last?"Press "+key+" or Esc to close":"Press "+key+" for the next page, Esc to close");
     out.push_back(l.str());}
    return out;}
}
