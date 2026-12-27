#include "groupflow.h"
#include "../core/api.h"
#include "core.h"
#include "swallow.h"
#include <algorithm>
#include <fstream>
#include <iterator>
namespace launcher::groupflow {
namespace {
namespace gs=world::groupstory;namespace fs=std::filesystem;
using json::Value;
constexpr size_t ReplyBytes=512*1024;
std::string call(const char* path){return api::callOf(path);}
std::string slurp(const fs::path& p,size_t most){std::ifstream f(p,std::ios::binary);if(!f)return {};std::string b((std::istreambuf_iterator<char>(f)),{});return b.size()>most?std::string():b;}
State stateOf(const std::string& body,std::string* verdict=nullptr,int64_t* offset=nullptr){
    const auto v=json::parseFile(body,ReplyBytes);State s;if(!v.get("epoch").isInt()||v.get("epoch").integer()<=0)throw std::runtime_error("invalid group story");
    s.epoch=v.get("epoch").integer();s.rule=v.get("rule").string();s.mayPublish=v.get("may_publish").boolean();s.fromOwner=v.get("from_owner").boolean();
    if(v.has("save"))s.save=gs::metadata(v.get("save"));
    if(v.has("split"))s.split=gs::metadata(v.get("split"));
    const auto older=v.get("older");for(auto& x:older.items())s.older.push_back(gs::metadata(x));
    if(verdict)*verdict=v.get("verdict").string();
    if(offset)*offset=v.get("offset").integer(-1);
    return s;}
std::string verdictOf(const strand::Http& h){try{return json::parseFile(h.body,ReplyBytes).get("verdict").string();}catch(const std::exception&){return {};}}
Sent refusal(const strand::Http& h){const auto v=verdictOf(h);
    if(v=="same")return Sent::Same;
    if(v=="behind")return Sent::Behind;
    if(v=="moved")return Sent::Moved;
    if(v=="split-open")return Sent::SplitOpen;
    return h.status>=400&&h.status<500&&h.status!=409&&h.status!=429?Sent::Refused:Sent::Failed;}   // 429 and 5xx pass: tried again
Orders without(const Orders& a,const Orders& b){Orders out;std::set_difference(a.begin(),a.end(),b.begin(),b.end(),std::back_inserter(out));return out;}
}
bool introduce(strand::Target& t,const strand::Policy& rules,int64_t localNow,std::string& why){
    if(rules.keys())return strand::identify(t,rules,localNow,why);
    if(!t.keys)return true;                              // read only: a save is signed by the player it comes from
#ifndef MUTANT_GROUPFLOW_UNSIGNED
    t.server=rules.server;t.clockOffset=rules.time?rules.time-localNow:0;t.sign=true;
#endif
    return true;}
Look describe(const strand::Target& t,const Fetch& fetch,State& out,std::string& why){
    strand::Http h;
    if(!storysave::exchange(t,fetch,"GET",call(api::GroupStory)+"?player="+t.account,"",h,why))return h.status==404||h.status==403?Look::None:Look::Failed;
    try{out=stateOf(h.body);return Look::Ok;}catch(const std::exception&){why="The group's story save could not be read.";return Look::Failed;}}
storysave::Download download(const strand::Target& t,const Fetch& fetch,const Meta& m,const fs::path& temp,const std::function<bool(int64_t,int64_t)>& progress){
    return storysave::ranged(t,fetch,{call(api::GroupStory)+"-range",m.generation,m.size,m.hash,[&]{State s;std::string why;return describe(t,fetch,s,why)==Look::Ok&&s.save&&s.save->generation==m.generation&&s.save->hash==m.hash;}},temp,progress);}
Sent put(const strand::Target& t,const Fetch& fetch,const std::string& bytes,const std::string& title,const Orders& done,int64_t epoch,saves::Store store,State& after,std::string& why,const json::Value& cases){
    try{if(bytes.empty()||bytes.size()>world::storysave::MaxBytes||!saves::inspect(bytes).checkpoint){why="The story save is not a checkpoint.";return Sent::Failed;}}
    catch(const std::exception&){why="The story save is not a checkpoint.";return Sent::Failed;}
    const auto hash=world::storysave::hash(bytes);Value begin=Value::object();begin.set("op","begin");begin.set("epoch",epoch);begin.set("size",int64_t(bytes.size()));begin.set("sha256",hash);
    begin.set("title",world::storysave::title(title));begin.set("store",store==saves::Store::Epic?"epic":store==saves::Store::Xbox?"xbox":"steam");begin.set("orders",gs::document(done));if(!cases.items().empty())begin.set("cases",cases);
    for(int whole=0;whole<2;++whole){   // the server may have dropped the upload meanwhile (a restart): once from the beginning
        strand::Http h;if(!storysave::exchange(t,fetch,"POST",call(api::GroupStory)+"?player="+t.account,begin.dump(),h,why))return refusal(h);
        bool again=false;int64_t last=-1;
        while(!again){
            std::string verdict;int64_t at=-1;
            try{after=stateOf(h.body,&verdict,&at);}catch(const std::exception&){why="Invalid story upload answer.";return Sent::Failed;}
            if(verdict=="current"||(last>=0&&verdict=="split"))return verdict=="current"?Sent::Current:Sent::Split;
            if(at<=last||at>=int64_t(bytes.size())){why="The story upload made no progress.";return Sent::Failed;}
            last=at;Value chunk=Value::object();chunk.set("op","chunk");chunk.set("sha256",hash);chunk.set("offset",at);chunk.set("bytes",world::storysave::hex(bytes.substr(size_t(at),world::storysave::ChunkBytes)));
            if(!storysave::exchange(t,fetch,"POST",call(api::GroupStory)+"?player="+t.account,chunk.dump(),h,why)){
                const auto v=verdictOf(h);
#ifdef MUTANT_GROUPFLOW_RESTART
                return Sent::Failed;
#endif
                if(v!="begin")return refusal(h);
                // The last piece may have arrived although its answer was lost: then the save is there and the staging is gone.
#ifdef MUTANT_GROUPFLOW_LOST
                again=true;continue;
#endif
                State now;std::string ignored;if(describe(t,fetch,now,ignored)==Look::Ok){
                    if(now.save&&now.save->hash==hash){after=now;return Sent::Current;}
                    if(now.split&&now.split->hash==hash){after=now;return Sent::Split;}}
                again=true;}
        }
    }
    return Sent::Failed;}
bool settle(const strand::Target& t,const Fetch& fetch,const std::string& op,int64_t generation,State& after,std::string& why){
    Value in=Value::object();in.set("op",op);in.set("generation",generation);strand::Http h;
    if(!storysave::exchange(t,fetch,"POST",call(api::OwnerGroupStory),in.dump(),h,why))return false;
    try{after=stateOf(h.body);return true;}catch(const std::exception&){why="The group's story save could not be read.";return false;}}

Book readBook(const fs::path& mod){
    const auto text=slurp(mod/BookFile,gs::BookBytes);if(text.empty())return {};
    try{return gs::book(json::parseFile(text,gs::BookBytes));}catch(const std::exception& e){logSwallow("the orders of the saves",e);return {};}}
namespace {
gs::Gears readCases(const fs::path& mod){
    const auto text=slurp(mod/gs::CasesFile,gs::GearBytes);if(text.empty())return {};
    try{return gs::casesList(json::parseFile(text,gs::GearBytes));}catch(const std::exception& e){logSwallow("the shared cargo of the saves",e);return {};}}
// The newest of them, when the save holds more than the server keeps: records are numbered as they are made.
Value casesIn(const fs::path& mod,const std::string& hash){
    const auto all=readCases(mod);const auto* g=gs::find(all,hash);auto out=Value::array();if(!g)return out;
    const auto& have=g->items.items();for(size_t i=have.size()>gs::CasesMost?have.size()-gs::CasesMost:0;i<have.size();++i)out.push(have[i]);
    try{return gs::cases(out);}catch(const std::exception& e){logSwallow("the shared cargo of the save",e);return Value::array();}}
}
void noteTaken(const fs::path& mod,const fs::path& account,const std::string& playthrough,const Meta& m){
#ifdef MUTANT_GROUPFLOW_NOTED
    return;
#endif
    const auto c=saves::newest(account);if(!c)return;
    auto b=readBook(mod);const auto hash=world::storysave::hash(c->bytes);gs::note(b,hash,m.done);atomicWrite(mod/BookFile,gs::document(b).dump());
#ifndef MUTANT_GROUPFLOW_CASES_DROPPED
    auto all=readCases(mod);gs::noteCases(all,{hash,m.cases,true,playthrough,json::Value::array(),c->folder});atomicWrite(mod/gs::CasesFile,gs::document(all).dump());
#endif
}
Mine mine(const fs::path& account,const Book& book){
    Mine out;std::error_code ec;std::vector<std::pair<fs::file_time_type,std::string>> all;
    for(fs::directory_iterator it(account,ec),end;!ec&&it!=end;it.increment(ec)){
        const auto name=it->path().filename().string();std::error_code no;if(!saves::saveFolder(name)||!fs::is_regular_file(it->path()/"checkpoint.dat",no))continue;
        const auto at=fs::last_write_time(it->path()/"checkpoint.dat",no);if(!no)all.push_back({at,name});}
    std::sort(all.begin(),all.end(),[](auto& a,auto& b){return a.first!=b.first?a.first>b.first:a.second>b.second;});
    out.any=!all.empty();
    for(size_t i=0;i<all.size();++i){
        auto c=saves::named(account,all[i].second);if(!c)continue;
        const auto* line=gs::find(book,world::storysave::hash(c->bytes));if(!line)continue;
        out.known=true;
#ifdef MUTANT_GROUPFLOW_NEWEST
        i=0;
#endif
        out.newest=i==0;out.save=std::move(*c);out.done=line->done;break;}
    return out;}

Decision decide(const State& s,const Mine& m,int64_t epoch,int64_t declined,const std::string& me){
    Decision d;
    if(!s.save){if(m.known&&!m.done.empty()){d.next=Next::Publish;d.adopt=true;}else if(m.any&&!m.known)d.next=Next::Unknown;return d;}
    if(!m.any)return d;                                  // a first start: the join decides which save it begins from
#ifndef MUTANT_GROUPFLOW_UNKNOWN
    if(!m.known){d.next=Next::Unknown;return d;}
#endif
    const auto r=gs::relation(s.save->done,m.done);d.gained=without(s.save->done,m.done);d.lost=without(m.done,s.save->done);d.name=s.save->name;d.sure=m.newest;
    if(r==Relation::Same){d.adopt=true;return d;}
    // The group's save was put back, or the other side of a split was chosen, since this story was the group's.
    bool moved=epoch&&epoch!=s.epoch;
#ifdef MUTANT_GROUPFLOW_EPOCH
    moved=false;
#endif
    if(r==Relation::Behind){d.next=Next::CatchUp;return d;}
    if(moved){d.next=declined&&declined==s.save->generation?Next::Own:Next::Moved;
#ifdef MUTANT_GROUPFLOW_DECLINED
        d.next=Next::Moved;
#endif
        return d;}
    if(r==Relation::Ahead){d.next=Next::Publish;return d;}
    if(!s.split||(s.split->by==me&&gs::relation(s.split->done,m.done)==Relation::Ahead))d.next=Next::Publish;   // the group does not know this side yet, or it went on
    else d.next=Next::Waiting;
    return d;}
bool firstFrom(const State& s){
#ifdef MUTANT_GROUPFLOW_FIRST
    return s.save.has_value();
#endif
    return s.save&&!s.fromOwner;}
storysave::Meta plain(const Meta& m){storysave::Meta o;o.generation=m.generation;o.size=m.size;o.created=m.created;o.age=m.age;o.hash=m.hash;o.title=m.title;return o;}

std::string numbers(const Orders& all){
    std::vector<int> n;for(auto id:all)if(int x=gs::number(id))n.push_back(x);
    std::sort(n.begin(),n.end());std::string out;
    for(size_t i=0;i<n.size();++i)out+=(i?i+1==n.size()?" and ":", ":"")+std::to_string(n[i]);
    return out;}
Question question(const Decision& d,const State& s,const playthroughs::Summary& mine,const std::string& gear){
    Question q;const auto who=d.name.empty()?std::string("Your group"):d.name;std::string again;
    if(d.next==Next::Moved){
        q.title="The group went on from another save";
        q.text="The group's story goes on from another point than yours: "+(d.gained.empty()?std::string("an earlier save was put back."):"there, "+(d.gained.size()==1?"order "+numbers(d.gained)+" is finished.":"orders "+numbers(d.gained)+" are finished."));
        q.yes="Go along with the group";q.no="Stay on my own save";
        again="\n\nIf you stay on your own save, you are asked again when the group has got further.";
    }else{
        q.title="Your group is further on";
        q.text=d.gained.size()==1?who+" finished order "+numbers(d.gained)+" while you were away.":who+" finished orders "+numbers(d.gained)+" while you were away.";
        q.yes="Catch up";q.no="Not this time";
    }
    if(!d.lost.empty())q.text+="\n\nYou have finished "+std::string(d.lost.size()==1?"order ":"orders ")+numbers(d.lost)+", and the group has not. In the group's save that is still to do.";
    if(!d.sure)q.text+="\n\nYou have played on since this was last compared, so you may have finished some of it yourself.";
    q.text+="\n\nYou then go on from the save of "+(s.save&&!s.save->name.empty()?s.save->name:std::string("another player"))+(s.save&&!s.save->title.empty()?": "+s.save->title+".":".")+
        " Likes, porter grade and finished side orders are theirs from then on.";
    if(!gear.empty())q.text+="\n\n"+gear;
    if(mine.known)q.text+="\n\nYour own save ("+mine.title+") is kept. You can put it back: Playthroughs, Undo last host save.";
    q.text+=again;
    return q;}

namespace {
std::string whose(const Meta& m){return m.name.empty()?std::string("another player"):m.name;}
// What `a` has finished and `b` has not, as one sentence; "" when there is nothing.
std::string ahead(const Meta& a,const Meta& b){const auto d=without(a.done,b.done);return d.empty()?std::string():(a.name.empty()?std::string("Another player"):a.name)+(d.size()==1?" finished order ":" finished orders ")+numbers(d)+". "+(b.name.empty()||b.name==a.name?std::string("The other save"):b.name)+(d.size()==1?" does not have it.":" does not have them.");}
std::string sides(const Meta& a,const Meta& b){const auto x=ahead(a,b),y=ahead(b,a);return x+(x.empty()||y.empty()?"":"\n")+y;}
const char* const EveryoneAsked="Everyone else is asked at their next start whether they go along. Nobody loses a save: Playthroughs keeps them.";
}
std::vector<OwnerRow> ownerRows(const State& s,const std::function<std::string(int64_t)>& when){
    std::vector<OwnerRow> out;if(!s.save)return out;
    auto row=[&](const char* head,const char* op,const char* ask,const Meta& m,const Orders& leaves){
        OwnerRow r;r.op=op;r.generation=m.generation;r.text=std::string(head)+": "+whose(m)+", main orders finished: "+std::to_string(m.done.size())+", "+when(m.created);
        r.ask=ask+whose(m)+"?";const auto n=without(leaves,m.done);
        if(!n.empty())r.ask+="\n\n"+std::string(n.size()==1?"Order ":"Orders ")+numbers(n)+(n.size()==1?" is then still to do for the group.":" are then still to do for the group.");
        r.ask+=std::string("\n\n")+EveryoneAsked;out.push_back(std::move(r));};
    // Chosen or not, a split is over with the owner's word: the group's own save can be chosen, too.
    row("The group's save",s.split?"choose":"","Stay with the save of ",*s.save,s.split?s.split->done:Orders{});
#ifndef MUTANT_GROUPFLOW_OWNER_SPLIT
    if(s.split)row("The other side of the split","choose","Go on from the save of ",*s.split,s.save->done);
#endif
    for(auto& m:s.older)row("Kept from before","rollback",m.generation>s.save->generation?"Go on from the save of ":"Go back to the save of ",m,s.save->done);
    return out;}
std::string ownerText(const State& s){
    if(!s.save)return "The server keeps no story save of the group yet. It gets one when somebody who plays the group's story has finished a main order.";
    if(s.split)return "Your group's story has split.\n"+sides(*s.save,*s.split)+"\nSelect the save the group goes on from.";
    return "Players who are behind can catch up to the group's save. The ones from before are kept in case something went wrong.";}
Question splitQuestion(const State& s){
    Question q;q.title="Your group's story has split";if(!s.save||!s.split)return q;
    const auto of=[](const Meta& m){return "Go on from the save of "+whose(m)+" (main orders finished: "+std::to_string(m.done.size())+")";};
    q.text=sides(*s.save,*s.split)+"\n\nThe group goes on from one of the two saves, and you run the server: which one?\n\n"+EveryoneAsked;
    q.yes=of(*s.save);q.no=of(*s.split);return q;}

json::Value sessionDocument(bool offer){auto v=Value::object();v.set("format",1);v.set("offer",offer);return v;}
Round round(const strand::Target& t,const Fetch& fetch,const Session& c,const fs::path& mod,const fs::path& account,std::string& refused){
    Round r;r.look=describe(t,fetch,r.state,r.message);
    if(r.look!=Look::Ok)return r;
    const auto m=mine(account,readBook(mod));r.decision=decide(r.state,m,c.epoch,c.declined,t.sign&&t.keys?world::identity::account(t.keys->pub):t.account);r.adopt=r.decision.adopt;
    if(r.decision.next!=Next::Publish)return r;
    r.adopt=false;                                       // only once the save is there
    bool offer=c.offer&&r.state.mayPublish;
#ifdef MUTANT_GROUPFLOW_OFFER
    offer=true;
#endif
    if(!offer)return r;
    const auto print=world::storysave::hash(m.save.bytes)+"/"+std::to_string(r.state.epoch);if(print==refused)return r;
    // Which state of the group this story comes from. Where the owner emptied the store there is nothing it could displace: the first one starts anew.
    auto epoch=c.epoch?c.epoch:r.state.epoch;
#ifndef MUTANT_GROUPFLOW_EMPTIED
    if(!r.state.save)epoch=r.state.epoch;
#endif
    State after;r.sent=put(t,fetch,m.save.bytes,m.save.title,m.done,epoch,c.store,after,r.message,casesIn(mod,world::storysave::hash(m.save.bytes)));
    if(*r.sent==Sent::Current||*r.sent==Sent::Split){r.state=after;r.adopt=true;r.message.clear();}
#ifndef MUTANT_GROUPFLOW_REFUSED
    else if(*r.sent!=Sent::Failed)refused=print;
#endif
    return r;}
std::string line(const Round& r){
    if(r.look==Look::None)return "this server keeps none";
    if(r.look==Look::Failed)return "not looked at: "+r.message;
    static const char* next[]={"the same point","cannot be compared yet","this story is further on","the group is further on","the group went on from another save","split, the owner chooses","goes on with a story of their own"};
    static const char* sent[]={"sent","sent as the other side of a split","not needed: the same is there","not needed: the group is further on","not taken: the group went on from another save","not taken: split already","refused by the server","not sent this time"};
    return std::string(next[int(r.decision.next)])+(r.sent?std::string("; ")+sent[int(*r.sent)]:std::string());}
namespace { const char* const BackLine="Your group's server is back. Close the game and join again to play together."; }
std::string playLine(const Round& r,bool away,bool owner){
    if(away){const auto rest=playLine(r,false,owner);return r.look!=Look::Ok?rest:rest+(rest.empty()?"":" ")+BackLine;}
    const auto who=r.decision.name.empty()?std::string("Your group"):r.decision.name;
    if(r.sent==Sent::Current)return "Your group can go on from your save.";
    if(r.sent==Sent::Split||r.decision.next==Next::Waiting)return owner?"Your group's story has split. Choose which way it goes on: Server owner, Group's story.":"Your group's story has split. Whoever runs the server chooses which way it goes on.";
    if(r.decision.next==Next::CatchUp)return who+" is further on in the story. You are asked at your next start whether you go on from there.";
    if(r.decision.next==Next::Moved)return "The group goes on from another save now. You are asked at your next start.";
    if(r.decision.next==Next::Own)return "You play a story of your own since the group went on from another save. You are asked again when the group has got further.";
    return {};}
json::Value news(const Round& r,const std::string& playthrough,bool away){
    auto v=Value::object();v.set("format",1);v.set("playthrough",playthrough);
    const auto& d=r.decision;const char* kind=r.sent==Sent::Split||(d.next==Next::Waiting)?"split":d.next==Next::CatchUp?"ahead":d.next==Next::Moved?"moved":r.sent==Sent::Current?"sent":away&&r.look==Look::Ok?"back":"";
    if(away&&r.look==Look::Ok)v.set("back",true);
    v.set("kind",kind);v.set("name",d.name);v.set("orders",numbers(d.gained));v.set("generation",r.state.save?r.state.save->generation:int64_t(0));v.set("epoch",r.state.epoch);return v;}
Turn turn(const Round& r,const std::string& playthrough,const std::string& gear){
    Turn t;t.of=playthrough;if(r.look!=Look::Ok||!r.state.save)return t;
    const auto& d=r.decision;const bool split=r.sent==Sent::Split||d.next==Next::Waiting;
    t.kind=split?"split":d.next==Next::CatchUp?"ahead":d.next==Next::Moved?"moved":d.next==Next::Own?"own":"";if(t.kind.empty())return t;
    t.name=r.state.save->name;t.title=r.state.save->title;t.gear=gear;t.epoch=r.state.epoch;t.generation=r.state.save->generation;t.gained=d.gained;t.lost=d.lost;t.sure=d.sure;return t;}
std::optional<Turn::Back> back(const playthroughs::Store& store,const std::string& id,const saves::Account& account,const std::function<fs::path(const std::string&)>& folder,const Book& book,const Mine& now){
    const auto p=store.get(id);if(!p||p->hostFingerprint.empty())return {};
    for(auto& e:store.history(id)){
        if(!(e.account==account)||e.reason!="before-host-save")continue;   // the one Store::undo puts back
        Turn::Back b;b.of=p->hostFingerprint;b.at=e.time;const auto by=store.field(id,TakenByField);
#ifndef MUTANT_GROUPFLOW_TAKEN_BY
        if(by.rfind(b.of+" ",0)==0)
#endif
            b.by=by.substr(std::min(by.size(),b.of.size()+1));
        const auto at=folder(e.name);const auto was=mine(at,book);if(const auto c=saves::newest(at))b.title=c->title;if(was.known&&now.known)b.again=without(now.done,was.done);
        return b;}
    return {};}
std::optional<Wish> readWish(const fs::path& mod){
    const auto text=slurp(mod/gs::WishFile,gs::TurnBytes);if(text.empty())return {};
    try{return gs::wish(json::parseFile(text,gs::TurnBytes));}catch(const std::exception& e){logSwallow("what was wished for in the game",e);return {};}}
std::optional<bool> answered(const std::optional<Wish>& w,const std::string& playthrough,const Round& r){
    if(!w||!r.state.save||!gs::about(*w,playthrough,r.state.epoch,r.state.save->generation))return {};
    const auto n=r.decision.next;if(n!=Next::CatchUp&&n!=Next::Moved&&n!=Next::Own)return {};
    return w->say=="yes";}
std::optional<playthroughs::Playthrough> awayStory(const playthroughs::Store& store,const std::string& hash){
    std::optional<playthroughs::Playthrough> out;if(hash.empty())return out;
    for(auto& p:store.list()){
#ifndef MUTANT_GROUPFLOW_AWAY_ANY
        if(p.kind!=playthroughs::Kind::Shared||p.start==playthroughs::Start::Mine||store.field(p.id,"group_hash")!=hash||!store.hasProgress(p.id))continue;
#else
        if(p.kind!=playthroughs::Kind::Shared||!store.hasProgress(p.id))continue;
#endif
        if(!out||p.lastPlayed>out->lastPlayed)out=p;}
    return out;}
Question awayQuestion(const std::string& story,const playthroughs::Summary& mine,bool kept,bool offer){
    Question q;q.title="Your group's server is not there";
    q.text="The server of \""+story+"\" does not answer. Perhaps the host's PC is off.\n\nYou can play on alone in the group's story"+(mine.known?", from "+mine.title+".":std::string("."));
#ifndef MUTANT_GROUPFLOW_AWAY_PROMISE
    if(!kept)q.text+="\n\nThis group keeps no story save for you to add to, so the orders you finish stay yours alone.";
    else if(!offer)q.text+="\n\nYou chose not to offer your story to the group, so the orders you finish stay yours alone.";
    else
#endif
        q.text+="\n\nThe orders you finish go to the group as soon as its server is back, and everyone can catch up with you. Leave OpenStrand open for that, or join again later.";
    q.text+="\n\nYou do not see the others and their new buildings until you join again.";
    q.yes="Play on alone";q.no="Not now";
    return q;}
}
