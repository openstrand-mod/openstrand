// The case ledger's mod-side core (caseledger.h), without a game. See docs/design/case-ledger.md.
#include "caseledger.h"
#include "mulecargo.h"
#include "orderload.h"
#include "worldpost.h"
#include "../world/json.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <set>
#include <stdexcept>
namespace mod::caseledger {
constexpr uint64_t AskGraceMs=3000;   // after the question's time the game says `timeout` itself (the dialog normally does at the deadline)
using cargo::InWorld; using cargo::OnPorter;
bool arrivalOrderUnderWay(const std::vector<orders::Order>& current,uint64_t mission){
#ifndef MUTANT_CASELEDGER_ARRIVE_STALE_ORDER
    const auto matches=[mission](const orders::Order& order){return order.id==mission;};
    const auto row=std::find_if(current.begin(),current.end(),matches);
    return mission&&row!=current.end()&&orders::story(*row)&&row->state==orders::Progress&&
        row->result!=orders::Completed&&std::none_of(std::next(row),current.end(),matches);
#else
    (void)current;(void)mission;return true;
#endif
}
namespace {
double dist(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(std::hypot(a[0]-b[0],a[1]-b[1]),a[2]-b[2]);}
bool finite(const std::array<double,3>& a){return std::isfinite(a[0])&&std::isfinite(a[1])&&std::isfinite(a[2]);}
// H7a: location 2 means on a carrier, including hands, beds and storage. Unknown/menu carriers retain
// the staged-pickup path; unsupported known carriers never become a porter case.
constexpr uint8_t OnVehicle=20,OnCart=21,OnShelf=22,InRoom=23,OnMule=24;
// The server's world_cargo rule covers map items (w), generated items (g) and MULE loot (m); with it off none of them is shared.
static bool worldKindId(const std::string& id){return !id.empty()&&(id[0]=='w'||id[0]=='g'
#ifndef MUTANT_CASELEDGER_MULE_RULE
    ||id[0]=='m'
#endif
    );}
bool stored(uint8_t where){return where>=OnVehicle&&where<=InRoom;}
// The kinds a set-down becomes a case of (cargo.h shareableKind): every kind but a cart and a body, not only raw materials.
bool shares(uint8_t kind){
#ifndef MUTANT_CASELEDGER_MATERIALS_ONLY
    return cargo::shareableKind(kind);
#else
    return kind==cargo::KindMaterial;
#endif
}
// Worn and carried equipment: a weapon, a piece of equipment, a PCC, a ladder or a climbing anchor, and whatever sits in a place
// of Sam's for gear (the spare boots on their clip are no other kind of thing than a crate is). Said in every hello (`gear`) so the
// server never puts it aside by default (joiner_cargo_gear): a player stripped of their weapons cannot play. The case type is read
// only for the records of the kinds that can be gear (the runtime), so a record whose type is not known is not named gear by it.
bool isGear(const cargo::Record& r){
    const uint8_t k=cargo::kind(r);
#ifndef MUTANT_CASELEDGER_GEAR_BY_KIND_ONLY
    if(cargo::location(r)==OnPorter&&r.carrier==worldpost::CarrierSam&&worldpost::gearPlace(r.postSlot))return true;
#endif
    return k==cargo::KindMainWeapon||k==cargo::KindSubWeapon||k==6||r.caseType==cargo::CaseWeapon||r.caseType==cargo::CaseEquipment||r.caseType==cargo::CaseMachine||r.caseType==cargo::CaseLadder||r.caseType==cargo::CaseRope;
}
bool stored(const std::string& where){return where=="vehicle"||where=="cart"||where=="shelf";}
// A record on a MULE post whose construction is known (worldpost.h): the shelf the place `post` names. A post is nobody's storage.
bool atPost(uint8_t where,const std::string& storage){return where==OnShelf&&storage.compare(0,5,"post-")==0;}
uint8_t placeOf(const cargo::Record& r){
    const auto loc=cargo::location(r);
#ifndef MUTANT_CASELEDGER_LOCKER_UNREPORTED
    if(loc==9)return OnShelf;   // set aside for a delivery point / post box (H7a)
#endif
    if(loc!=OnPorter)return loc;
    switch(r.carrier){
#ifndef MUTANT_CASELEDGER_MULE_PORTER
        case 8:return OnMule;
#endif
#ifndef MUTANT_CASELEDGER_TRUCK_PORTER
        case 3:case 4:return OnVehicle;
#else
        case 3:case 4:return OnPorter;
#endif
        case 2:return OnCart;
#ifndef MUTANT_CASELEDGER_LOCKER_UNREPORTED
        // 14 TerminalShelf; 7 Terminal, the facility's own carrier: a private locker at an online terminal (live
        // 2026-12-03, Lake Knot, carrier 7 with id 0x8bc8 after Place in Private Locker).
        case 7:case 14:return OnShelf;
#ifndef MUTANT_CASELEDGER_MULE_SHELF_IGNORED
        case 9:return OnShelf;
#endif
        case 17:return InRoom;
#endif
        case 0:case cargo::CarrierPlayer:case cargo::CarrierGround:return OnPorter;
        default:return 0;}
}
const char* placeName(uint8_t where){
    switch(where){case OnPorter:return "porter";case OnVehicle:return "vehicle";case OnCart:return "cart";
        case OnMule:return "mule";case OnShelf:case InRoom:return "shelf";default:return "";}
}
std::string storageOf(const cargo::Record& r){
    const auto where=placeOf(r);
    if(where==OnVehicle||where==OnCart)return std::to_string(r.carrierId);
    if(where==InRoom)return "private-room";
    if(where==OnShelf){
#ifndef MUTANT_CASELEDGER_POST_LOCKER
        // A MULE post is held by its construction id and slot kind, never by the local carrier id (worldpost.h). Other
        // shelves keep `locker`: the record alone does not establish a terminal facility's construction id.
        const std::string post=worldpost::carrier(r);if(!post.empty())return post;
#endif
#ifndef MUTANT_CASELEDGER_LOCKER_UNNAMED
        // A facility's locker by the facility's construction id and the slot's kind, the same in every game (live gs5a..gs6a: 107 facilities).
        const std::string locker=worldpost::locker(r);if(!locker.empty())return locker;
#endif
        return "locker";}
    return {};
}
// A place whose things are one player's own (world/cases.h personal): on him, his vehicles, his private locker and room.
bool personal(const std::string& where,const std::string& carrier){
    return where!="shelf"||carrier=="private-room"||(worldpost::lockerName(carrier)&&carrier.compare(carrier.size()-3,3,"-19")==0);
}
bool readCase(const json::Value& v,Case& c){
    if(!v.isObject())return false;
    c.id=v.get("id").string();c.where=v.get("where").string();
    if(c.id.empty()||c.id.size()>64||c.where.empty())return false;
    c.holder=v.get("holder").string();c.holderName=v.get("holder_name").string();c.carrier=v.get("carrier").string();c.owner=v.get("owner").string();c.lease=v.get("lease").string();
    c.hash=uint32_t(uint64_t(v.get("hash").integer()));c.item=uint32_t(uint64_t(v.get("item").integer()));
    auto& life=v.get("life").items();if(life.size()>=2){c.life[0]=float(life[0].real());c.life[1]=float(life[1].real());}
    if(v.has("amount")){
        const auto& amount=v.get("amount");double n=amount.real();
        if((!amount.isInt()&&amount.kind()!=json::Value::Real)||!std::isfinite(n)||n<0||n>1e6)return false;
        c.amount=float(n);}
    c.at={v.get("x").real(),v.get("y").real(),v.get("z").real()};if(!finite(c.at))return false;
    c.yaw=v.get("yaw").real();c.area=v.get("area").integer();c.mission=uint64_t(v.get("mission").integer());
    c.until=v.get("until").integer();c.changed=v.get("changed").integer();
    c.unit=int(v.get("unit").integer(-1));c.flags=uint8_t(v.get("flags").integer());c.type=uint8_t(v.get("type").integer());
    c.by=v.get("by").string();c.custodian=v.get("custodian").string();c.delivered=v.get("delivered").integer();c.job=uint32_t(uint64_t(v.get("job").integer()));c.crate=uint32_t(uint64_t(v.get("crate").integer()));
    if(c.unit<-1||c.unit>63)return false;
    return true;
}
json::Value lifeArray(const float* l){json::Value a=json::Value::array();a.push(double(l[0]));a.push(double(l[1]));return a;}
}
Feed parseFeed(const std::string& text){
    Feed f;
    try{
        auto d=json::parse(text);
        // The server's version is a number (world/cases.h); a text version is taken as it is.
        const auto& v=d.get("version");
        if(d.get("format").integer()!=1||!(v.isString()||v.isInt()))return f;
        f.version=v.isString()?v.string():std::to_string(v.integer());f.full=d.get("full").boolean();f.on=d.get("on").boolean(true);f.more=d.get("more").boolean();f.me=d.get("me").string();
        f.worldOn=d.get("world_on").boolean(true);f.worldSetKnown=d.get("world_set").isArray();
        for(auto& v:d.get("world_set").items())if(v.isString())f.worldSet.insert(v.string());
        for(auto& v:d.get("retired").items())if(v.get("id").isString())f.retired.insert(v.get("id").string());
        f.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(3000),500,60000));
        for(auto& v:d.get("cases").items()){Case c;if(readCase(v,c))f.cases.push_back(std::move(c));}
        for(auto& v:d.get("removed").items())if(v.isString()&&!v.string().empty()&&v.string().size()<=64)f.removed.push_back(v.string());
        if(d.get("made").isArray()){f.runSaid=true;f.run=uint32_t(uint64_t(d.get("job").integer()));
            for(auto& v:d.get("made").items())if(v.isInt()&&v.integer()>0&&v.integer()<=0xffff)f.made.insert(uint32_t(v.integer()));}
        for(auto& e:d.get("mules").items()){
            const auto uuid=e.get("uuid").string();const auto n=e.get("round").integer(-1),wait=e.get("restock_in").integer(-1);
            if(uuid.size()!=32||uuid.find_first_not_of("0123456789abcdef")!=std::string::npos||uuid==std::string(32,'0')||n<0||n>0xffffffffll||wait<0||wait>2592000)continue;
            MuleRound r{uuid,uint32_t(n),uint64_t(wait)*1000};
            if(e.has("item")){auto item=e.get("item").integer(-1);const auto& a=e.get("amount");auto amount=a.real();
                if(!e.get("item").isInt()||item<1||item>0xffffffffll||(!a.isInt()&&a.kind()!=json::Value::Real)||!std::isfinite(amount)||amount<0||amount>1e6)continue;
                r.item=uint32_t(item);r.amount=float(amount);}
            f.mules.push_back(r);}
        f.read=true;
    }catch(const std::exception&){f=Feed{};}
    return f;
}
Reply parseReply(int status,const std::string& text){
    Reply r;r.status=status;
    if(status!=200&&status!=409)return r;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1)return r;
        r.code=d.get("code").string();
        r.hasCase=readCase(d.get("case"),r.c);r.existing=d.get("existing").boolean();
        r.ok=status==200&&r.hasCase;
    }catch(const std::exception&){r=Reply{};r.status=status;}
    return r;
}
HelloReply parseHello(int status,const std::string& text){
    HelloReply h;
    if(status!=200)return h;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1)return h;
        for(auto& v:d.get("answers").items()){
            HelloAnswer a;a.index=int(v.get("i").integer(-1));a.action=v.get("do").string();a.hasCase=readCase(v.get("case"),a.c);
            if(const auto& life=v.get("life").items();life.size()==2&&std::isfinite(life[0].real())&&std::isfinite(life[1].real())){a.become=true;a.life[0]=float(life[0].real());a.life[1]=float(life[1].real());a.amount=float(std::clamp(v.get("amount").real(),0.0,1e6));}
            if(a.index>=0&&(a.action=="keep"||a.action=="remove"||a.action=="adopt"||a.action=="aside"))h.answers.push_back(std::move(a));}
        h.book=d.get("book").string();
        for(auto& v:d.get("lying").items()){LyingAnswer a;a.index=int(v.get("i").integer(-1));a.remove=v.get("do").string()=="remove";a.hasCase=readCase(v.get("case"),a.c);if(a.index>=0)h.lying.push_back(std::move(a));}
        if(const auto& o=d.get("own");o.isObject()){h.own.state=o.get("state").string();h.own.kept=unsigned(std::max<int64_t>(0,o.get("kept").integer(0)));h.own.stored=unsigned(std::max<int64_t>(0,o.get("stored").integer(0)));h.own.waiting=unsigned(std::max<int64_t>(0,o.get("waiting").integer(0)));
            for(auto& p:o.get("places").items()){const auto slot=p.get("slot").integer(0);if(p.get("id").isString()&&slot>0&&slot<256)h.own.places[p.get("id").string()]=uint8_t(slot);}
            for(auto& e:o.get("ended").items())if(e.isString()&&h.own.ended.size()<OwnMax)h.own.ended.push_back(e.string());
            for(auto& g:o.get("cases").items()){Case c;if(readCase(g.get("case"),c))h.own.given.push_back({std::move(c),uint8_t(std::clamp<int64_t>(g.get("slot").integer(0),0,255))});}}
        h.ok=true;h.first=d.get("first").boolean();h.batch=d.get("batch").string();h.decided=d.get("decided").string();h.aside=unsigned(d.get("aside").integer(0));
        if(d.get("question").isObject()){auto& q=h.question;auto v=d.get("question");q.asked=true;q.have=unsigned(v.get("have").integer(0));q.order=unsigned(v.get("order").integer(0));q.merge=unsigned(v.get("merge").integer(0));q.seconds=v.get("seconds").integer(0);}
    }catch(const std::exception&){h=HelloReply{};}
    return h;
}
const char* opName(Op o){
    switch(o){case Op::Hello:return "hello";case Op::Make:return "make";case Op::Reserve:return "reserve";case Op::Release:return "release";
              case Op::Take:return "take";case Op::Put:return "put";case Op::Give:return "give";case Op::Deliver:return "deliver";
              case Op::Lose:return "lose";case Op::Gone:return "gone";case Op::Life:return "life";case Op::Fix:return "fix";case Op::Confirm:return "confirm";case Op::Restore:return "restore";case Op::Aside:return "aside";}
    return "";
}
static std::string metres(double x){char b[32];std::snprintf(b,sizeof b,"%.1f",x);return b;}
std::string describe(const Request& q){
    std::string t;
    if(!q.fromWhere.empty())t=q.fromWhere+(q.fromHolder.empty()?std::string():" ("+q.fromHolder+")")+" -> ";
    if(q.op==Op::Give)return t+"give to "+(q.to.empty()?q.toRelay:q.to)+" "+q.dest+(q.carrier.empty()?std::string():" "+q.carrier);
    if(q.op==Op::Put||q.op==Op::Make||q.op==Op::Lose){
        t+=(q.op==Op::Lose?std::string("lost"):q.where)+(q.carrier.empty()?std::string():" "+q.carrier);
        t+=" at "+metres(q.at[0])+","+metres(q.at[1])+","+metres(q.at[2])+" area "+std::to_string(q.area);}
    else t+=opName(q.op);
    return t;
}
std::string answerLine(const std::string& op,const std::string& id,const std::string& asked,int status,const std::string& text){
    std::string code;
    if(status!=200)try{code=json::parse(text).get("code").string();}catch(const std::exception&){}
    std::string line="CASES "+op+" "+id+(asked.empty()?std::string():" ("+asked+")")+" -> status "+std::to_string(status)+(code.empty()?std::string():" ("+code+")");
#ifndef MUTANT_CASELEDGER_ANSWER_CUT
    if(status!=200)line+=": "+text;
#else
    if(status!=200)line+=": "+text.substr(0,160);
#endif
    for(auto& ch:line)if(ch=='\r'||ch=='\n')ch=' ';
    return line;
}
json::Value itemsDocument(const std::vector<OwnItem>& items){
    json::Value out=json::Value::array();
    for(auto& x:items){json::Value o=json::Value::object();o.set("hash",int64_t(x.hash));o.set("life",lifeArray(x.life));if(x.amount>0)o.set("amount",double(x.amount));if(x.where!="porter")o.set("where",x.where);if(!x.carrier.empty())o.set("carrier",x.carrier);if(x.slot)o.set("slot",int64_t(x.slot));if(!x.id.empty())o.set("id",x.id);out.push(o);}
    return out;}
std::vector<OwnItem> itemsFrom(const json::Value& v){
    std::vector<OwnItem> out;
    for(auto& o:v.items()){if(out.size()>=OwnMax)break;
        OwnItem x;const auto hash=o.get("hash").integer(0);const auto& life=o.get("life").items();const double amount=o.get("amount").real();
        if(hash<1||hash>0xffffffffll||life.size()!=2||!(std::fabs(life[0].real())<=1e7)||!(std::fabs(life[1].real())<=1e7)||!(amount>=0&&amount<=1e6))continue;
        x.hash=uint32_t(hash);x.life[0]=float(life[0].real());x.life[1]=float(life[1].real());x.amount=float(amount);
        if(o.has("where"))x.where=o.get("where").string();
        x.carrier=o.get("carrier").string();const auto slot=o.get("slot").integer(0);x.slot=slot>0&&slot<256?uint8_t(slot):uint8_t(0);x.id=o.get("id").string();if(x.id.size()>64)x.id.clear();
        const bool stored=x.where=="vehicle"||x.where=="cart"||x.where=="shelf";
        if((!stored&&x.where!="porter")||stored==x.carrier.empty()||x.carrier.size()>64)continue;
        out.push_back(std::move(x));}
    return out;}
static json::Value savedEntry(const Saved& x){json::Value o=json::Value::object();o.set("book",x.book);o.set("id",x.id);o.set("hash",int64_t(x.hash));o.set("x",x.at[0]);o.set("y",x.at[1]);o.set("z",x.at[2]);o.set("area",x.area);return o;}
json::Value savedDocument(const std::vector<Saved>& list){auto l=json::Value::array();for(auto& x:list){auto o=savedEntry(x);o.set("slot",std::to_string(x.slot));l.push(o);}return l;}
std::vector<Saved> savedFrom(const json::Value& list){
    std::vector<Saved> out;if(!list.isArray())return out;
    for(auto& o:list.items())try{
        Saved x;x.book=o.get("book").string();x.id=o.get("id").string();const auto hash=o.get("hash").integer(0);const auto& slot=o.get("slot").string();
        if(x.book.empty()||x.book.size()>64||x.id.empty()||x.id.size()>64||hash<1||hash>0xffffffffll||slot.empty()||slot.size()>20||slot.find_first_not_of("0123456789")!=std::string::npos)continue;
        x.hash=uint32_t(hash);x.slot=std::stoull(slot);x.at={o.get("x").real(),o.get("y").real(),o.get("z").real()};x.area=o.get("area").integer(0);
        if(!std::isfinite(x.at[0])||!std::isfinite(x.at[1])||!std::isfinite(x.at[2]))continue;
        out.push_back(std::move(x));if(out.size()>=SavedMax)break;
    }catch(const std::exception&){}
    return out;}
std::string endedDocument(const std::vector<std::string>& all){auto v=json::Value::object(),l=json::Value::array();v.set("format",1);for(auto& x:all)l.push(x);v.set("ended",l);return v.dump();}
std::vector<std::string> endedFrom(const std::string& text){
    std::vector<std::string> out;
    try{const auto d=json::parse(text);if(d.get("format").integer()!=1)return out;const auto list=d.get("ended");for(auto& x:list.items())if(x.isString()&&!x.string().empty()&&x.string().size()<=130)out.push_back(x.string());}catch(const std::exception&){}
    if(out.size()>EndedMax)out.erase(out.begin(),out.end()-long(EndedMax));
    return out;}
std::string body(const Request& q){
    json::Value v=json::Value::object();
    v.set("op",opName(q.op));
    if(q.op==Op::Hello){
        json::Value held=json::Value::array();
        for(auto& h:q.held){json::Value o=json::Value::object();if(!h.tag.empty())o.set("tag",h.tag);o.set("hash",int64_t(h.hash));o.set("life",lifeArray(h.life));if(h.amount>0)o.set("amount",double(h.amount));if(h.gear)o.set("gear",true);if(!h.was.empty()){o.set("was",h.was);o.set("book",h.book);if(h.ended)o.set("ended",true);}if(h.where!="porter")o.set("where",h.where);if(!h.carrier.empty())o.set("carrier",h.carrier);held.push(o);}
        if(q.own&&q.own->any()){json::Value own=json::Value::object(),undo=json::Value::array();for(auto& b:q.own->undo)undo.push(b);if(!q.own->undo.empty())own.set("undo",undo);
            if(!q.own->batch.empty()){json::Value t=json::Value::object();t.set("batch",q.own->batch);t.set("choice",q.own->choice);t.set("fresh",q.own->fresh);if(!q.own->apart)t.set("apart",false);t.set("items",itemsDocument(q.own->items));own.set("take",t);}
            v.set("own",own);}
        if(!q.lying.empty()){json::Value l=json::Value::array();for(auto& x:q.lying){auto o=savedEntry(x.is);if(x.ended)o.set("ended",true);l.push(o);}v.set("lying",l);}
        v.set("held",held);v.set("job",int64_t(q.job));if(q.job&&q.start)v.set("start",q.start);
        if(!q.prefer.empty()&&q.prefer!="ask")v.set("prefer",q.prefer);
        if(!q.answer.empty())v.set("answer",q.answer);
#ifndef MUTANT_CASELEDGER_ORIGIN_DROPPED
        if(!q.origin.empty()&&!q.generation.empty()){v.set("origin",q.origin);v.set("generation",q.generation);}
#endif
        return v.dump();}
    if(q.op==Op::Confirm){v.set("batch",q.id);return v.dump();}
    if(q.op==Op::Restore){if(!q.id.empty())v.set("batch",q.id);if(!q.items.empty()){json::Value l=json::Value::array();for(auto n:q.items)l.push(n);v.set("items",l);}return v.dump();}
    if(q.op==Op::Aside){json::Value l=json::Value::array();for(auto& i:q.ids)l.push(i);v.set("ids",l);return v.dump();}
    if(q.op==Op::Life){
        json::Value cs=json::Value::array();
        for(auto& l:q.lives){json::Value o=json::Value::object();o.set("id",l.id);o.set("life",lifeArray(l.life));o.set("amount",double(l.amount));cs.push(o);}
        v.set("cases",cs);return v.dump();}
    if(!q.id.empty())v.set("id",q.id);
    if(!q.fromWhere.empty()){json::Value f=json::Value::object();f.set("where",q.fromWhere);f.set("holder",q.fromHolder);v.set("from",f);}
    auto place=[&]{v.set("x",q.at[0]);v.set("y",q.at[1]);v.set("z",q.at[2]);v.set("area",q.area);};
    switch(q.op){
    case Op::Fix:v.set("item",int64_t(q.hash));v.set("amount",double(q.amount));break;
    case Op::Make:   // the server wants both hash and item, item 0 when none
        if(q.unit<0&&q.id.empty())v.set("ref",q.ref);   // a story unit or generated cargo is made by its id (idempotent), not by a number of the caller
        v.set("hash",int64_t(q.hash));v.set("item",int64_t(q.item));v.set("life",lifeArray(q.life));
#ifndef MUTANT_CASELEDGER_AMOUNT_DROPPED
        v.set("amount",double(q.amount));
#endif
        v.set("where",q.where);place();v.set("yaw",q.yaw);if(q.mission)v.set("mission",q.mission);if(q.job){v.set("job",int64_t(q.job));if(q.crate)v.set("crate",int64_t(q.crate));if(q.start)v.set("start",q.start);}
        if(q.unit>=0){v.set("unit",int64_t(q.unit));v.set("flags",int64_t(q.flags));v.set("type",int64_t(q.type));}
        break;
    case Op::Put:
        v.set("where",q.where);place();v.set("yaw",q.yaw);if(!q.carrier.empty())v.set("carrier",q.carrier);break;
    case Op::Lose:place();if(q.mission)v.set("mission",q.mission);break;
    case Op::Give:if(!q.to.empty())v.set("to",q.to);if(!q.toRelay.empty())v.set("to_relay",q.toRelay);v.set("dest",q.dest.empty()?std::string("porter"):q.dest);break;
    default:break;}
    return v.dump();
}

// ---- Core ----------------------------------------------------------------------------------------------------------
// Where a case is, in words for the log: "with another porter", "on the ground elsewhere", "delivered", "gone", "lost", "in storage".
static std::string where(const Case& c){
    if(c.where=="porter")return "with another porter";
    if(c.where=="ground")return "on the ground elsewhere";
    if(c.where=="vehicle"||c.where=="cart"||c.where=="shelf")return "in another porter's storage";
    if(c.where=="post")return "in a MULE post";
    return c.where;}
// What a porter is told when the group already has a case: the holder's name as the server gives it, never his account id.
static std::string who(const Case& c){return (c.holderName.empty()?std::string("Another player"):c.holderName)+" already has it";}
bool Core::leaseOther(const Entry& e) const {return !e.c.lease.empty()&&e.c.lease!=me_&&now_-e.leaseSeen<cfg_.leaseTrustMs;}
Request Core::base(Op op,const Entry& e) const {Request q;q.op=op;q.id=e.c.id;q.fromWhere=e.c.where;q.fromHolder=e.c.holder;return q;}
uint64_t Core::send(Request q,Pending p){
    q.tag=nextTag_++;p.op=q.op;if(p.id.empty())p.id=q.id;
    pending_[q.tag]=std::move(p);out_.requests.push_back(std::move(q));return out_.requests.back().tag;
}
std::string Core::caseOf(uint64_t slot) const {auto l=locals_.find(slot);return l==locals_.end()||l->second.dead?std::string():l->second.id;}
std::optional<Case> Core::find(const std::string& id) const {auto e=cases_.find(id);if(e==cases_.end())return std::nullopt;return e->second.c;}
std::set<std::pair<uint64_t,int>> Core::deliveredByOthers() const {
    std::set<std::pair<uint64_t,int>> out;
    for(auto& [id,e]:cases_)if(e.c.where=="delivered"&&e.c.unit>=0&&e.c.mission
#ifndef MUTANT_CASELEDGER_DELIVERED_OWN
        &&!e.c.by.empty()&&e.c.by!=me_
#endif
        )out.insert({e.c.mission,e.c.unit});
    return out;}
bool Core::mirror(uint64_t slot) const {auto l=locals_.find(slot);return l!=locals_.end()&&l->second.mirror;}
size_t Core::mapped() const {size_t n=0;for(auto& l:locals_)if(!l.second.id.empty()&&!l.second.dead)++n;return n;}
void Core::delivered(uint64_t slot){auto l=locals_.find(slot);if(l!=locals_.end())l->second.delivered=true;}
void Core::lost(uint64_t slot){auto l=locals_.find(slot);if(l!=locals_.end())l->second.lost=true;}
std::string generatedId(uint32_t generator,uint32_t round){
#ifdef MUTANT_CASELEDGER_WORLD_ROUND_IGNORED
    round=0;
#endif
    return generator?"g"+std::to_string(generator)+"."+std::to_string(round):std::string();}
std::string Core::worldId(const cargo::Record& r) const {
    if(r.mission)return {};
    if(!r.mule.empty()&&(r.type==4||r.type==5||r.type==16)){
        if(!muleFeedKnown_)return {};
        auto i=muleRounds_.find(r.mule);uint32_t round=i==muleRounds_.end()?0:i->second.next;
        if(i!=muleRounds_.end()&&now_<i->second.opens&&round)--round;
        return "m"+r.mule+"."+std::to_string(round);}
    return generatedId(r);
}
std::string Core::generatedId(const cargo::Record& r){return r.mission?std::string():(!worldcargo::id(r.origin).empty()?worldcargo::id(r.origin):mod::caseledger::generatedId(r.generator,r.round));}
std::string Core::unitId(uint64_t mission,int unit){return "u"+std::to_string(mission)+"."+std::to_string(unit);}
bool Core::rowDelivered(uint64_t mission,int unit) const {auto m=missions_.find(mission);return m!=missions_.end()&&unit>=0&&m->second.delivered.count(uint8_t(unit))!=0;}

// ---- The crates of a job (docs/design/case-ledger.md, "A job's crates") ----
// Over for good. A crate that is counts by the list of those made (made_), not by its case: the same player may have begun the same job
// again, under the same number, and the crates of the run before are over too.
static bool over(const Case& c){return c.where=="delivered"||c.where=="gone"||c.where=="lost";}
const Core::Entry* Core::crateCase(uint32_t number) const {
    if(number&&run_)for(auto& [id,e]:cases_)if(e.c.job==run_&&e.c.crate==number
#ifndef MUTANT_CASELEDGER_CRATE_RUN_BEFORE
        &&!over(e.c)
#endif
        )return &e;
    return nullptr;}
// Whether the crate this game made is that one of the ledger's: it lies where the ledger has it, or it is with him, whom the ledger says has it,
// or who has just taken it up from there. Anywhere else it is a second one.
bool Core::isThat(const Local& l,const Case& c) const {
    if(l.where==InWorld)return c.where=="ground"&&dist(l.position,c.at)<=cfg_.moveRange;
    if(l.where!=OnPorter&&l.where!=OnVehicle&&l.where!=OnCart)return false;
    if(c.where=="porter"||stored(c.where))return c.holder==me_;
    return c.where=="ground"&&porterKnown_&&dist(c.at,porter_)<=cfg_.nearRange;}
void Core::crateMake(Request& q,uint64_t slot) const {
    const auto i=crates_.find(slot);if(i==crates_.end())return;
    q.job=run_;q.crate=i->second;q.start=start_;}
std::map<uint32_t,Core::CrateNow> Core::crates() const {
    std::map<uint32_t,CrateNow> out;if(!run_)return out;
    for(auto& [id,e]:cases_){const Case& c=e.c;if(c.job!=run_||!c.crate||over(c))continue;
        CrateNow n;n.id=id;n.at=c.at;n.contents=c.life[1];const bool held=c.where=="porter"||stored(c.where);
        n.is=c.where=="mule"?CrateNow::Mule:!held?CrateNow::Lies:c.holder==me_?CrateNow::Mine:CrateNow::Others;
        if(e.slot)if(const auto l=locals_.find(e.slot);l!=locals_.end()&&!l->second.dead&&l->second.id==id){n.slot=e.slot;if(l->second.where==InWorld)n.at=l->second.position;}
        out[c.crate]=std::move(n);}
    if(runKnown())for(const auto n:made_)if(!out.count(n))out[n].is=CrateNow::Gone;
    return out;}

void Core::applyCase(const Case& c){
    if(undone_.count(c.id))return;
    auto& e=cases_[c.id];
    if(e.c.id.empty())e.leaseSeen=now_;
    else{
        if(c.changed&&e.c.changed&&c.changed<e.c.changed)return;   // an older answer than what is known
        if(c.lease!=e.c.lease||c.until!=e.c.until)e.leaseSeen=now_;}
    if(c.where!="mule")e.muleSince=0;else if(!e.muleSince||e.c.where!="mule"||e.c.holder!=c.holder)e.muleSince=now_;
    e.c=c;
}
void Core::unmap(Local& l){
    if(l.id.empty())return;
    auto e=cases_.find(l.id);if(e!=cases_.end())e->second.slot=0;
    l.id.clear();l.mirror=false;
}
void Core::map(uint64_t slot,Local& l,const std::string& id,bool mirror){
    for(auto& [s,o]:locals_)if(s!=slot&&o.id==id){o.id.clear();o.mirror=false;}   // one record per case
    if(!l.id.empty()&&l.id!=id){auto old=cases_.find(l.id);if(old!=cases_.end()&&old->second.slot==slot)old->second.slot=0;}
    l.id=id;l.mirror=mirror;l.announced=true;
    auto& e=cases_[id];e.slot=slot;e.seen=true;e.again=false;
#ifndef MUTANT_CASELEDGER_ENDED_STAYS
    // The number is in use again: the server's owner put an older world back.
    if(const auto was=std::find(ended_.begin(),ended_.end(),book_+":"+id);was!=ended_.end()){ended_.erase(was);++endedVersion_;}
#endif
}
void Core::deleteLocal(uint64_t slot,Local& l){
    unmap(l);l.dead=true;l.deadAt=now_;l.vetoed=false;
    Action a;a.kind=Action::Delete;a.index=l.index;a.slot=slot;a.hash=l.hash;a.id=l.genId;
#ifndef MUTANT_CASELEDGER_DELETE_MISSION
    a.mission=l.mission;
#endif
    out_.actions.push_back(a);   // the order the cargo belongs to: the glue watches that order (orderstrip.h)
}

void Core::feed(int status,const std::string& text,uint64_t now){if(status==200)feed(parseFeed(text),now);}
void Core::feed(const Feed& f,uint64_t now){
    if(f.read)muleFeedKnown_=true;
    if(f.read)for(auto& r:f.mules){auto& old=muleRounds_[r.uuid];if(r.next>=old.next)old={r.next,now+r.waitMs,r.item,r.amount};}
    now_=now;if(!f.read)return;
#ifndef MUTANT_CASELEDGER_ACCOUNT_LATE
    if(!f.me.empty())me_=f.me;   // the server names the reader: before the next tick, whose account may not have it yet
#endif
    on_=f.on;worldOn_=f.worldOn;if(!f.on)return;
    if(f.runSaid){madeRun_=f.run;madeTurn_=f.turn;made_=f.made;}
    if(f.worldSetKnown){
        if(f.full){worldSnapshot_.clear();worldSnapshotPending_=true;}
        blocked_.insert(f.worldSet.begin(),f.worldSet.end());
        if(worldSnapshotPending_){worldSnapshot_.insert(f.worldSet.begin(),f.worldSet.end());if(!f.more){blocked_=std::move(worldSnapshot_);worldSnapshotPending_=false;}}
    }
    blocked_.insert(f.retired.begin(),f.retired.end());
    auto drop=[&](const std::string& id){
        if(!worldOn_&&worldKindId(id))return;
        auto e=cases_.find(id);if(e==cases_.end()||e->second.opTag)return;
        if((e->second.c.where=="porter"||stored(e->second.c.where))&&e->second.c.holder==me_)return;   // what he carries never leaves the feed
        if(e->second.slot){auto l=locals_.find(e->second.slot);if(l!=locals_.end()&&!l->second.dead)deleteLocal(l->first,l->second);}
        cases_.erase(e);};
    for(auto& c:f.cases)applyCase(c);
    for(auto& id:f.removed)drop(id);
    if(f.full){caseSnapshot_.clear();caseSnapshotPending_=true;}
    if(caseSnapshotPending_){for(auto& c:f.cases)caseSnapshot_.insert(c.id);
        if(!f.more){std::vector<std::string> gone;for(auto& [id,e]:cases_)if(!caseSnapshot_.count(id))gone.push_back(id);
            for(auto& id:gone)drop(id);
            caseSnapshotPending_=false;}}

}

bool Core::claimExpect(uint64_t slot,Local& l,const cargo::Record& r){
#ifdef MUTANT_CASELEDGER_ECHO
    (void)slot;(void)l;(void)r;return false;   // the record made for the ledger is not recognised: it is reported back as new
#else
    int best=-1;double bd=1e18;
    for(size_t i=0;i<expects_.size();++i){
        auto& x=expects_[i];if(x.hash!=r.hash||now_-x.issued>cfg_.expectForMs)continue;
        const auto origin=worldcargo::id(r.origin);if(!origin.empty()&&origin!=x.id)continue;
        uint8_t loc=placeOf(r);
        if(x.carried){if(loc!=OnPorter)continue;if(bd>1e17){best=int(i);bd=0;}continue;}
        if(loc!=InWorld)continue;
#ifndef MUTANT_CASELEDGER_POST_COPY_STRAY
        const double reach=x.post?cfg_.postSettle:cfg_.moveRange;
#else
        const double reach=cfg_.moveRange;
#endif
        double d=dist(x.at,r.position);if(d<=reach&&d<bd){bd=d;best=int(i);}}
    if(best<0)return false;
    const auto expected=expects_[size_t(best)];expects_.erase(expects_.begin()+best);
    map(slot,l,expected.id,true);
    if(const auto e=cases_.find(expected.id);e!=cases_.end()){
        if(!expected.carried&&e->second.c.where=="shelf")l.forLocker=true;
        if(!expected.carried)l.forBody=e->second.body;
        e->second.body=0;
#ifndef MUTANT_CASELEDGER_GIVEN_AS_NEW
        // Carried or stored, it gets the condition the ledger has once, now: from here on the holder's record leads (lifeBatch), and the game made
        // this one as good as new. What lies on the ground is settled with everything else that lies there (convergeLocal).
        const Case& c=e->second.c;
        if(cfg_.setLife&&c.where!="ground"&&c.where!="post"&&c.life[0]>0&&(std::fabs(l.life[0]-c.life[0])>cfg_.lifeDelta||std::fabs(l.life[1]-c.life[1])>cfg_.lifeDelta)){
            Action a;a.kind=Action::SetLife;a.index=l.index;a.slot=slot;a.id=expected.id;a.life[0]=c.life[0];a.life[1]=c.life[1];out_.actions.push_back(a);
            l.life[0]=c.life[0];l.life[1]=c.life[1];}
#endif
    }
    if(expected.amount>0){
        Action a;a.kind=Action::SetAmount;a.id=expected.id;a.index=l.index;a.slot=slot;a.amount=expected.amount;
        out_.actions.push_back(a);
        // The newly added record's default must not be reported as material consumption in this tick's life batch.
        l.amount=expected.amount;}
    return true;
#endif
}

void Core::matchLedger(uint64_t slot,Local& l){
    // A record the core did not make, that is the case the ledger names: the same item where the ledger has it
    // (after a restart or a load), or the same item on the porter's back for a case the ledger gives him.
    // A unit of an order is never matched by its item: its units share items, and each is the case of its own (mission, unit).
#ifndef MUTANT_CASELEDGER_UNIT_BY_HASH
    if(l.story)return;
#endif
    if(!l.genId.empty())return;   // generated lost cargo is named by its generator (matchGenerated)
#ifndef MUTANT_CASELEDGER_CRATE_ANY_NUMBER
    if(const auto number=crateOf(slot)){   // a crate of the job: only ever the ledger's of that number
        const Entry* e=crateCase(number);if(e&&!e->slot&&!e->opTag&&isThat(l,e->c))map(slot,l,e->c.id,false);
        return;}
#endif
    std::string best;double bd=1e18;
    for(auto& [id,e]:cases_){
#ifndef MUTANT_CASELEDGER_UNIT_BY_HASH
        if((!id.empty()&&id[0]=='w')||e.c.unit>=0||((!cfg_.worldCargo||!worldOn_)&&worldKindId(id)))continue;
#endif
        if(e.slot||e.opTag||e.c.hash!=l.hash||otherRun(e.c))continue;
        bool stolen=l.where==OnMule&&l.muleAuthority&&e.c.where=="mule"&&e.c.holder==l.mule;
        bool held=stolen||(e.c.holder==me_&&e.c.where==placeName(l.where)&&(!stored(l.where)||e.c.carrier==l.storage));
#ifndef MUTANT_CASELEDGER_POST_UNMATCHED
        held=held||(e.c.where=="post"&&atPost(l.where,l.storage)&&e.c.carrier==l.storage);
#endif
        bool lying=l.where==InWorld&&e.c.where=="ground"&&(e.c.area==area_||!e.c.area);
        const bool atThePost=l.where==InWorld&&e.c.where=="post"&&(e.c.area==area_||!e.c.area);   // the copy lying at its post
#ifndef MUTANT_CASELEDGER_GIVEN_IS_HIS_OWN
        if(held&&!stolen&&e.givenAt&&l.since<=e.givenAt)continue;   // he has another of the same kind already: the one he was given is still to come
#endif
        if(held){if(bd>1e17){best=id;bd=0;}continue;}
        if(!lying&&!atThePost)continue;
        double d=dist(l.position,e.c.at);if(d<=(atThePost?cfg_.postSettle:cfg_.matchRange)&&d<bd){bd=d;best=id;}}
    if(!best.empty())map(slot,l,best,false);
}

bool Core::storyCase(const cargo::Record& r) const {
    if(!r.mission||r.unit>=64||!r.hash)return false;
    auto m=missions_.find(r.mission);
#ifndef MUTANT_CASELEDGER_UNIT_OWN
    if(m!=missions_.end()&&m->second.own.count(uint8_t(r.unit)))return false;
#endif
    return m!=missions_.end();
}

void Core::matchUnit(uint64_t slot,Local& l){
#ifdef MUTANT_CASELEDGER_UNIT_BY_HASH
    (void)slot;(void)l;
#else
    if(!l.story||l.dead||!l.id.empty()||l.arrived||rowDelivered(l))return;
    const std::string id=unitId(l.mission,l.unit);
    auto e=cases_.find(id);
    if(e==cases_.end()){
        // The ledger does not know this unit: the first game to report it makes it (idempotent by its id: when another game
        // was first the answer is its case, and this copy goes). Only a unit on his back; one lying in the world is the game's.
        if(l.where!=OnPorter||l.announced||now_<l.retryAt)return;
        Request q;q.op=Op::Make;q.id=id;q.unit=l.unit;q.mission=l.mission;q.hash=l.hash;q.item=l.item;q.type=l.type;q.flags=l.flags;
        q.life[0]=l.life[0];q.life[1]=l.life[1];q.amount=l.amount;q.where="porter";q.at=porter_;q.area=area_;
        Pending p;p.slot=slot;send(q,p);l.announced=true;return;}
    Entry& en=e->second;const Case& c=en.c;
    auto m=missions_.find(l.mission);
    if(c.where=="delivered"){
        // The copy at this game's destination, made by Arrive (or still there after a load), is this game's own paperwork: it
        // stays, is never reported, and goes when its row is handed in here. Any other copy goes.
        if(l.where==InWorld&&m!=missions_.end()&&m->second.hasDestination&&dist(l.position,m->second.destination)<=cfg_.arriveNear){
            l.arrived=true;
#ifdef MUTANT_CASELEDGER_ARRIVED_REPORTED
            Request q;q.op=Op::Make;q.id=id;q.unit=l.unit;q.mission=l.mission;q.hash=l.hash;q.item=l.item;q.type=l.type;q.flags=l.flags;
            q.life[0]=l.life[0];q.life[1]=l.life[1];q.where="ground";q.at=l.position;q.area=area_;
            Pending p;p.slot=slot;send(q,p);
#endif
            return;}
#ifndef MUTANT_CASELEDGER_UNIT_DELIVERED_KEPT
        deleteLocal(slot,l);
#endif
        return;}
    const bool mine=c.where=="porter"&&c.holder==me_;
    if(mine||(stored(c.where)&&c.holder==me_)){map(slot,l,id,false);return;}
    if(c.where=="ground"&&l.where==InWorld&&dist(l.position,c.at)<=cfg_.moveRange){map(slot,l,id,false);return;}
    // Held by another, lying elsewhere, lost or gone: the unit stays where the ledger has it and this copy goes.
    if(!c.holder.empty()&&told_.insert(l.mission).second)out_.notices.push_back(who(c));
    deleteLocal(slot,l);
#endif
}

void Core::matchGenerated(uint64_t slot,Local& l){
#ifdef MUTANT_CASELEDGER_WORLD_OFF
    (void)slot;(void)l;
#else
    if(!cfg_.worldCargo||!worldOn_||l.genId.empty()||l.dead||!l.id.empty()||l.story||l.arrived)return;
    auto e=cases_.find(l.genId);
    if(l.genId[0]=='m'){
        auto i=muleRounds_.find(l.mule);const Round r=i==muleRounds_.end()?Round{}:i->second;
        auto round=uint32_t(std::stoul(l.genId.substr(34)));
        const bool claimed=e!=cases_.end()||blocked_.count(l.genId)||round!=r.next||now_<r.opens;
        // The round's loot roll is the MULE's single carried category 4 record: never category 5, 16 or a second record.
#ifndef MUTANT_CASELEDGER_MULE_FIX_CATEGORY
        const bool roll=l.type==4;
#else
        const bool roll=l.type==4||l.type==5;
#endif
        auto fix=mulecargo::fixAction(claimed,l.where==OnMule&&roll,l.muleAuthority,l.hash,r.item);
        if(fix!=mulecargo::FixAction::None){
            unsigned carried=0;for(auto& o:locals_)if(o.second.mule==l.mule&&o.second.type==4&&o.second.where==OnMule)++carried;
#ifndef MUTANT_CASELEDGER_MULE_FIX_MANY
            if(carried!=1){
                if(fixSkipped_.insert(l.mule).second)out_.log.push_back("MULECARGO fix skipped "+l.mule+": "+std::to_string(carried)+" carried category 4 records (the round names one)");
                fix=mulecargo::FixAction::None;}
#endif
        }
        if(fix==mulecargo::FixAction::Report&&!l.fixPending&&now_>=l.fixRetryAt){
#ifndef MUTANT_CASELEDGER_MULE_FIX_REPORT
            Request q;q.op=Op::Fix;q.id=l.genId;q.hash=l.hash;q.amount=l.amount;Pending p;p.slot=slot;send(q,p);l.fixPending=true;
            out_.log.push_back("MULECARGO fix report "+l.genId+" item "+std::to_string(l.hash)+" amount "+std::to_string(l.amount));
#endif
        }else if(fix==mulecargo::FixAction::Replace&&now_>=l.fixReplaceAt){
            // One replacement per round: the same record may be retried, but a different record of the round (the game rolled
            // again after the replacement) is left alone, noted once.
            const auto done=fixDone_.find(l.genId);(void)done;
#ifndef MUTANT_CASELEDGER_MULE_FIX_AGAIN
            if(done!=fixDone_.end()&&done->second!=slot){
                if(fixAgain_.insert(l.genId).second)out_.log.push_back("MULECARGO fix: the game rolled again "+l.genId+" (item "+std::to_string(l.hash)+"); not replaced again");
            }else
#endif
#ifndef MUTANT_CASELEDGER_MULE_FIX_REPLACE
            {fixDone_[l.genId]=slot;
            Action a;a.kind=Action::ReplaceMule;a.id=l.genId;a.index=l.index;a.slot=slot;a.hash=r.item;a.amount=r.amount;a.carrierId=l.carrierId;a.type=l.type;
            out_.actions.push_back(a);l.fixReplaceAt=now_+cfg_.retryMs;}
#else
            ;
#endif
        }
    }
#ifndef MUTANT_CASELEDGER_MULE_RESTOCK_KEPT
    if(l.genId[0]=='m'&&e==cases_.end()){
        const auto i=muleRounds_.find(l.mule);
        if(i!=muleRounds_.end()){
            const auto round=uint32_t(std::stoul(l.genId.substr(34)));
            if(round<i->second.next){deleteLocal(slot,l);return;}}}
#endif
    // 12 is the carrier the cargo menu stages items on: not taken yet.
#ifndef MUTANT_CASELEDGER_WORLD_STAGED_CLAIMED
    const bool taken=(l.where==OnPorter&&l.carrier!=cargo::CarrierGround)||stored(l.where);
#else
    const bool taken=l.where==OnPorter||stored(l.where);
#endif
    if(e==cases_.end()){
#ifndef MUTANT_CASELEDGER_MAP_RETIRED
        if(blocked_.count(l.genId)){out_.log.push_back("world cargo "+l.genId+" reappeared: deleted while claimed or retired");deleteLocal(slot,l);return;}
#endif
        // Untouched here: no claim is sent (a MULE fix above does not make a case). Taken: the first game to report it
        // makes the case (idempotent by id: when another game was first this copy goes, see reply).
#ifndef MUTANT_CASELEDGER_WORLD_UNTOUCHED_SENT
        if(!taken||l.where!=OnPorter||l.announced||now_<l.retryAt)return;
#else
        if(l.announced||now_<l.retryAt)return;
#endif
        Request q;q.op=Op::Make;q.id=l.genId;q.hash=l.hash;q.item=l.item;q.life[0]=l.life[0];q.life[1]=l.life[1];q.amount=l.amount;
        q.where="porter";q.at=porter_;q.area=area_;
        Pending p;p.slot=slot;send(q,p);l.announced=true;
        out_.log.push_back("world cargo "+l.genId+(l.genId[0]=='w'?" taken from the map: claimed (record ":l.genId[0]=='m'?" taken from its MULE: claimed (record ":" taken from its generator: claimed (record ")+std::to_string(l.index)+", item "+std::to_string(l.hash)+")");
        return;}
    if(l.announced)return;   // this game's own claim is in flight: its answer decides
    Entry& en=e->second;const Case& c=en.c;
    if(en.opTag)return;
    const bool mine=c.where=="porter"&&c.holder==me_;
    if(c.where=="mule"&&c.holder==l.mule&&l.muleAuthority&&l.where==OnMule&&!en.slot){map(slot,l,c.id,false);return;}
    // The case is this record: held by him and this is what he holds, or lying where the ledger says.
#ifndef MUTANT_CASELEDGER_WORLD_REGEN_KEPT
    if((mine||(stored(c.where)&&c.holder==me_))&&taken&&!en.slot){map(slot,l,c.id,false);return;}
#else
    if((mine||(stored(c.where)&&c.holder==me_))&&!en.slot){map(slot,l,c.id,false);return;}
#endif
    if(l.genId[0]!='m'&&c.where=="ground"&&l.where==InWorld&&dist(l.position,c.at)<=cfg_.moveRange&&!en.slot){map(slot,l,c.id,false);return;}
    // Anything else is a second copy of an item the group has taken (another porter has it, it lies elsewhere, it was
    // delivered, used up or lost), or the generator made the same round again while the case stands: this copy goes, and goes
    // again each time the game makes it.
    if(!c.holder.empty()&&c.holder!=me_&&porterKnown_&&dist(l.position,porter_)<=cfg_.nearRange&&logTold_.insert("w"+l.genId).second)out_.notices.push_back(who(c));
    out_.log.push_back("world cargo "+l.genId+" copy deleted (record "+std::to_string(l.index)+", item "+std::to_string(l.hash)+"): the ledger has it "+where(c));
    deleteLocal(slot,l);
#endif
}

void Core::vanished(uint64_t slot,Local& l){
    (void)slot;
    if(l.dead||l.id.empty()||((!cfg_.worldCargo||!worldOn_)&&worldKindId(l.id)))return;
    auto e=cases_.find(l.id);if(e==cases_.end())return;
    Entry& en=e->second;en.slot=0;
    if(en.opTag||helloPending_||!on_)return;
    if(otherRun(en.c))return;   // taken away here because he is out of that run, not used up: the server knows who goes on with it
    // A unit of an order that leaves this game's records is never `gone` for the group: its row says what became of it (a hand-in
    // delivers it, storyUnits), else it is shown again (at his feet when it was on his back, after unitVanishMs).
    if(en.c.unit>=0){en.vanishedAt=now_;return;}
    if(en.c.where=="ground"){
        // Gone near the porter (used, destroyed, carried off by the river): the server decides who may say so. Far
        // away it is only unloaded, and the case is shown again when he comes back.
        if(porterKnown_&&dist(l.position,porter_)<=cfg_.vanishRange){
            Request q=base(Op::Gone,en);en.opTag=send(q,Pending{});}
#ifndef MUTANT_CASELEDGER_RECYCLED_KEPT
    }else if(en.c.where=="shelf"&&en.c.holder==me_&&l.where==OnShelf){   // out of his locker and of this game's records: recycled at the terminal
        Request q=base(Op::Gone,en);en.opTag=send(q,Pending{});
#endif
    }else if(en.c.where=="porter"&&en.c.holder==me_){
#ifdef MUTANT_CASELEDGER_VANISH_LOST
        Request q=base(l.delivered?Op::Deliver:Op::Lose,en);q.at=porter_;
#else
        Request q=base(l.delivered?Op::Deliver:l.lost?Op::Lose:Op::Gone,en);q.at=porter_;
#endif
        q.area=area_;q.mission=en.c.mission;
        en.opTag=send(q,Pending{});}
}

void Core::sendHello(const std::vector<cargo::Record>& rs,const std::string& answer){
    Request q;q.op=Op::Hello;Pending p;std::vector<std::pair<Held,uint64_t>> untagged;q.origin=cfg_.origin;q.generation=cfg_.generation;q.answer=answer;p.answer=answer;q.job=run_;q.start=start_;
    pickSaved(rs);
    for(auto& r:rs){
        auto l=locals_.find(r.slot);
        // A unit of an order under way here is named by (mission, unit), exact.
        if((placeOf(r)==OnPorter||stored(placeOf(r)))&&l!=locals_.end()&&!l->second.dead&&l->second.story&&!l->second.arrived&&!rowDelivered(l->second)){
            Held h;h.where=placeName(placeOf(r));h.carrier=storageOf(r);h.tag=unitId(l->second.mission,l->second.unit);h.hash=r.hash;h.life[0]=r.life[0];h.life[1]=r.life[1];q.held.push_back(h);p.held.push_back(r.slot);continue;}
#ifndef MUTANT_CASELEDGER_POST_IN_HELLO
        if(atPost(placeOf(r),storageOf(r))&&l!=locals_.end()&&!l->second.genId.empty())continue;   // lost cargo a generator put in a MULE post: untouched, the camp's
#endif
        if(l!=locals_.end()&&!l->second.dead&&!l->second.genId.empty()&&!l->second.story&&(placeOf(r)==OnPorter||stored(placeOf(r)))&&l->second.id.empty()){
            // Generated lost cargo he carries is named by its generator: kept when the ledger has it his, removed when another has it.
            Held h;h.where=placeName(placeOf(r));h.carrier=storageOf(r);h.tag=l->second.genId;h.hash=r.hash;h.life[0]=r.life[0];h.life[1]=r.life[1];q.held.push_back(h);p.held.push_back(r.slot);continue;}
        if((placeOf(r)!=OnPorter&&!stored(placeOf(r)))||!shares(cargo::kind(r))||r.mission)continue;
        if(l==locals_.end()||l->second.dead)continue;
#ifndef MUTANT_CASELEDGER_POST_IN_HELLO
        // What lies in a MULE post is the camp's, not his: never named as his storage (the server would adopt the camp's loot as
        // his shelf cases, or remove a stolen case a MULE delivered). A case of his own he put there is found again by the ledger's
        // shelf after the hello (matchLedger), as any storage.
        if(atPost(placeOf(r),storageOf(r)))continue;
#endif
        Held h;h.where=placeName(placeOf(r));h.carrier=storageOf(r);h.tag=l->second.id;h.hash=r.hash;h.life[0]=r.life[0];h.life[1]=r.life[1];h.amount=r.amount;
#ifndef MUTANT_CASELEDGER_ASIDE_GEAR
        h.gear=isGear(r);
#endif
#ifndef MUTANT_CASELEDGER_SAVED_CARRIED_UNSAID
        if(h.tag.empty())if(const auto* x=savedAs(r)){h.was=x->id;h.book=x->book;h.ended=endedHere(*x);}
#endif
        if(h.tag.empty()){if(!l->second.world)untagged.push_back({h,r.slot});continue;}
        q.held.push_back(h);p.held.push_back(r.slot);}
    // Every kind but carts and bodies is named now, worn gear and full lockers too: the items without a tag (matched by their
    // item only) fill what the server takes (HelloMax) after the named ones, so a hello is never refused for its length.
    for(auto& [h,slot]:untagged){
#ifndef MUTANT_CASELEDGER_HELLO_UNBOUNDED
        if(q.held.size()>=(own_?OwnMax:HelloMax))break;
#endif
        q.held.push_back(h);p.held.push_back(slot);p.copy.insert(slot);}
    q.prefer=cfg_.prefer;q.own=own_;
    // What lies here and was a case when this save was written: the ledger may have given it away, or be done with it.
#ifndef MUTANT_CASELEDGER_LYING_UNASKED
    for(auto& r:rs){if(q.lying.size()>=HelloMax)break;
        const auto l=locals_.find(r.slot);if(placeOf(r)!=InWorld||r.mission||l==locals_.end()||l->second.dead||!l->second.id.empty()||l->second.story||!l->second.genId.empty()||l->second.world)continue;
        if(const auto* x=savedAs(r)){Request::Lies e{*x,endedHere(*x)};e.is.at=r.position;if(area_)e.is.area=area_;q.lying.push_back(std::move(e));p.lying.push_back(r.slot);}}
#endif
#ifdef MUTANT_CASELEDGER_ASIDE_BEFORE_ACK
    if(!cfg_.origin.empty())for(auto& [h,slot]:untagged)if(!h.gear){auto l=locals_.find(slot);if(l!=locals_.end())deleteLocal(slot,l->second);}   // the mutant: the copy goes before the server has stashed it
#endif
    send(q,p);helloSent_=true;helloAt_=now_;
}
static bool wasThis(const Saved& x,const cargo::Record& r){
    return x.slot==r.slot
#ifndef MUTANT_CASELEDGER_LYING_ANY_THING
        &&x.hash==r.hash&&(placeOf(r)!=InWorld||dist(x.at,r.position)<=LyingNear)
#endif
        ;}
const Saved* Core::savedAs(const cargo::Record& r) const {
    for(auto& x:saved_)if(wasThis(x,r))return &x;
    return nullptr;}
void Core::pickSaved(const std::vector<cargo::Record>& rs){
    std::map<uint64_t,const cargo::Record*> has;for(auto& r:rs)has.emplace(r.slot,&r);
    // A thing found counts for a save, one that is missing against it: half as much, for something may not be in the world yet.
    long best=0;size_t at=0,found=0;
    for(size_t i=0;i<saves_.size();++i){
        size_t n=0;for(auto& x:saves_[i])if(const auto r=has.find(x.slot);r!=has.end()&&wasThis(x,*r->second))++n;
        const long fits=2*long(n)-long(saves_[i].size()-n);
#ifndef MUTANT_CASELEDGER_NEWEST_SAVE
        if(!i||fits>best){best=fits;at=i;found=n;}
#else
        if(!i){best=fits;at=i;found=n;}
#endif
    }
    saved_=saves_.empty()?std::vector<Saved>():saves_[at];
    if(saves_.size()>1)out_.log.push_back("the save of this world is number "+std::to_string(at+1)+" of the "+std::to_string(saves_.size())+" noted, newest first: "+std::to_string(found)+" of its "+std::to_string(saved_.size())+" shared cases are here");}
bool Core::endedHere(const Saved& x) const {
#ifndef MUTANT_CASELEDGER_ENDED_UNSAID
    return std::find(ended_.begin(),ended_.end(),x.book+":"+x.id)!=ended_.end();
#else
    (void)x;return false;
#endif
}
// Only cases with a number of the server's own: an order's cargo and what the world made are named by what they are, in every save.
void Core::end(const std::string& id){
    if(book_.empty()||id.empty()||id[0]!='c')return;
    const auto key=book_+":"+id;if(std::find(ended_.begin(),ended_.end(),key)!=ended_.end())return;
    ended_.push_back(key);if(ended_.size()>EndedMax)ended_.erase(ended_.begin());++endedVersion_;}
std::vector<Saved> Core::holds() const {
    std::vector<Saved> out;if(book_.empty())return out;
    for(auto& [slot,l]:locals_)if(!l.dead&&!l.id.empty()&&l.id[0]=='c'&&out.size()<SavedMax)out.push_back({book_,l.id,slot,l.hash,l.position,area_});
    return out;}
void Core::applyHello(const Pending& p,const HelloReply& h){
    helloPending_=false;std::set<std::string> named;unsigned aside=0;   // one notice per holder, not one per case
    if(h.ok)book_=h.book;
    {unsigned keep=0,remove=0,adopt=0;for(auto& a:h.answers){if(a.action=="keep")++keep;else if(a.action=="remove")++remove;else if(a.action=="adopt")++adopt;}
     out_.log.push_back("hello applied: "+std::to_string(p.held.size())+" carried items asked, keep "+std::to_string(keep)+", remove "+std::to_string(remove)+", adopt "+std::to_string(adopt)+(h.ok?"":" (the server did not accept the hello: nothing applied)"));}
    for(auto& a:h.answers){
        if(size_t(a.index)>=p.held.size())continue;
        uint64_t slot=p.held[size_t(a.index)];
        auto l=locals_.find(slot);if(l==locals_.end()||l->second.dead)continue;
        if(a.hasCase)applyCase(a.c);
#ifndef MUTANT_CASELEDGER_ACCOUNT_LATE
        // A kept case he holds names his account. The first hello is answered before the tick that would tell the core (the
        // runtime learns it from this answer), and a read in the same frame must not take what he carries away (live st28a).
        if(a.action=="keep"&&a.hasCase&&me_.empty()&&!a.c.holder.empty()&&(a.c.where=="porter"||stored(a.c.where)))me_=a.c.holder;
#endif
        if(a.become&&(a.action=="adopt"||a.action=="keep")){   // the same thing in the same place in both saves: as worn as his
            Action life;life.kind=Action::SetLife;life.index=l->second.index;life.slot=slot;life.life[0]=a.life[0];life.life[1]=a.life[1];out_.actions.push_back(life);l->second.life[0]=a.life[0];l->second.life[1]=a.life[1];
            if(a.amount>0){Action n;n.kind=Action::SetAmount;n.index=l->second.index;n.slot=slot;n.amount=a.amount;out_.actions.push_back(n);l->second.amount=a.amount;}}
        if(a.action=="aside"){
            // Put aside by the server: it wrote the stash before it answered, so the copy goes now, and the server is told it went.
            deleteLocal(slot,l->second);++aside;}
        else if(a.action=="remove"){
#ifndef MUTANT_CASELEDGER_HELLO_IGNORED
            deleteLocal(slot,l->second);
            if(a.hasCase&&!a.c.holder.empty()&&named.insert(a.c.holder).second)out_.notices.push_back(who(a.c));
#endif
        }else if(a.hasCase)map(slot,l->second,a.c.id,false);   // keep: the ledger agrees; adopt: his own, now in the ledger
    }
    if(h.ok)helloDoneAt_=now_;
    unsigned gone=0;
    for(auto& a:h.lying){
        if(size_t(a.index)>=p.lying.size())continue;
        const auto l=locals_.find(p.lying[size_t(a.index)]);if(l==locals_.end()||l->second.dead||!l->second.id.empty())continue;
        if(a.hasCase)applyCase(a.c);
#ifndef MUTANT_CASELEDGER_LYING_KEPT
        if(a.remove){deleteLocal(l->first,l->second);++gone;continue;}
#endif
        if(a.hasCase)if(const auto e=cases_.find(a.c.id);e!=cases_.end()&&!e->second.slot)map(l->first,l->second,a.c.id,false);}   // the same thing, wherever the ledger has it now
    if(!p.lying.empty())out_.log.push_back("cases lying in this save: "+std::to_string(p.lying.size())+" asked, "+std::to_string(gone)+" removed (taken or used up meanwhile)");
    if(!h.own.state.empty()&&own_){
        ownState_=h.own.state;places_=h.own.places;
#ifndef MUTANT_CASELEDGER_OWN_UNDONE_FOLLOWED
        // What an undone take had made is over, and the things in his save of before are not it, though they are the same items in the same places: a
        // read from the moment before may have named them so, and the next one would have them deleted (live gs11: eight things of his own gone).
        for(auto& id:h.own.ended){undone_.insert(id);const auto e=cases_.find(id);if(e==cases_.end())continue;
            for(auto& kv:locals_)if(kv.second.id==id){kv.second.id.clear();kv.second.mirror=false;}
            cases_.erase(e);}
#endif
        // Named again after every load of this session (a load of the save as it was taken brings the other player's things back); undone once.
        if(own_->batch.empty())own_.reset();else if(!own_->undo.empty()){auto rest=*own_;rest.undo.clear();own_=std::make_shared<const OwnThings>(std::move(rest));}
        size_t onHim=0,stored=0;for(auto& [c,slot]:h.own.given){applyCase(c);auto& e=cases_[c.id];e.again=true;e.givenAt=now_;e.body=slot;++(c.where=="porter"?onHim:stored);}
        out_.log.push_back("own things: "+h.own.state+", kept "+std::to_string(h.own.kept)+", made again "+std::to_string(onHim)+" on this porter and "+std::to_string(stored)+" in lockers, waiting "+std::to_string(h.own.waiting)+", put aside "+std::to_string(aside));
        if(h.own.state=="done"&&(onHim||stored||h.own.kept||h.own.stored))out_.notices.push_back("You keep your own gear. With you: "+std::to_string(onHim+h.own.kept)+". In your lockers: "+std::to_string(stored+h.own.stored)+".");
        if(h.own.waiting)out_.notices.push_back("Things of yours without a place in this save: "+std::to_string(h.own.waiting)+"."+(cfg_.restoreKey.empty()?std::string():" "+cfg_.restoreKey+" gives them to you."));
    }
    // The question: the copy's items wait (nothing is reported for them) until the answer; an answer, or another game's, ends it.
    if(h.question.asked&&h.ok){
        const bool again=question_.active;
        question_.active=true;question_.have=h.question.have;question_.order=h.question.order;question_.merge=h.question.merge;
        question_.deadline=now_+uint64_t(std::max<int64_t>(1,h.question.seconds))*1000;if(!again)question_.id=++askCount_;
        askSlots_=p.copy;answerInFlight_=false;
        if(!again)out_.log.push_back("joiner cargo: asked what to do with the host's copy ("+std::to_string(h.question.have)+" items; "+std::to_string(h.question.order)+" would be put aside for order, "+std::to_string(h.question.merge)+" for merge; "+std::to_string(h.question.seconds)+" s)");
    }else if(question_.active){
        question_=Question{};askSlots_.clear();answerInFlight_=false;
        if(p.answer=="timeout"&&!aside)out_.notices.push_back("No answer in time: you keep the copy of the other player's cargo.");
        else if(!h.decided.empty()&&p.answer!=h.decided&&!(h.decided=="timeout"))out_.notices.push_back("Your other game has already answered this for this save. That answer stands.");
        answerWanted_.clear();answerSent_=p.answer;
        out_.log.push_back("joiner cargo: the question is closed"+(p.answer.empty()?std::string():" (answer "+p.answer+")")+(h.decided.empty()?std::string():", decided: "+h.decided));}
    if(aside&&!h.batch.empty()){
        confirmBatch_=h.batch;confirmSent_=false;confirmAt_=0;
        if(h.own.state.empty())out_.notices.push_back(std::to_string(aside)+(aside==1?" item":" items")+" of the other player's cargo "+(aside==1?"was":"were")+" put aside, kept safe on the server.");
        out_.log.push_back("joiner cargo: "+std::to_string(aside)+" items put aside (batch "+h.batch+")");}
}

void Core::addFailed(const std::string& id,uint64_t now){
    now_=now;auto e=cases_.find(id);if(e==cases_.end())return;
    Entry& en=e->second;
    Action a;a.kind=Action::Create;a.atFeet=true;a.id=id;a.hash=en.c.hash;a.item=en.c.item;a.at=porter_;a.area=area_;a.life[0]=en.c.life[0];a.life[1]=en.c.life[1];
    a.amount=en.c.amount;
    if(en.c.unit>=0){a.mission=en.c.mission;a.unit=en.c.unit;a.type=en.c.type;a.flags=en.c.flags;}
    out_.actions.push_back(a);
    expects_.push_back({id,en.c.hash,false,porter_,now,en.c.amount});en.createdAt=now;
    if(en.c.unit<0)en.body=worldpost::SlotBack;   // the game's give does not take every kind (boots, live gs8): once more with the call that puts a thing in a place
    Request q=base(Op::Put,en);q.where="ground";q.at=porter_;q.area=area_;
    en.opTag=send(q,Pending{});
}
std::optional<Request> Core::give(uint64_t slot,const std::string& to,const std::string& dest,uint64_t now){
    now_=now;auto l=locals_.find(slot);if(l==locals_.end()||l->second.id.empty())return std::nullopt;
    auto e=cases_.find(l->second.id);if(e==cases_.end()||e->second.opTag)return std::nullopt;
    Entry& en=e->second;if(en.c.where!="porter"||en.c.holder!=me_)return std::nullopt;
    Request q=base(Op::Give,en);q.to=to;q.dest=dest;
    size_t n=out_.requests.size();   // registered like any request, but the caller sends this one
    en.opTag=send(q,Pending{});Request r=out_.requests.back();out_.requests.resize(n);
    return r;
}

// A give the server refused (409: the case is not where this game believed; 403: the receiver is too far, or the case is not
// the giver's; 404: no such case). The case stays on the giver's back; he is told once per refusal.
void Core::giveRefused(int status,const std::string& text){
    std::string code;try{code=json::parse(text).get("code").string();}catch(const std::exception&){}
    std::string why=status==403&&code=="far"?"they are too far away":status==409?"it is no longer yours to give":status==404?"the server does not know it":"the server refused";
    out_.notices.push_back("Could not hand the cargo over: "+why);
}

void Core::reply(uint64_t tag,int status,const std::string& text,uint64_t now){
    now_=now;
    auto p=pending_.find(tag);if(p==pending_.end())return;
    Pending pd=std::move(p->second);pending_.erase(p);
    auto find=[&]()->Entry*{if(pd.id.empty())return nullptr;auto e=cases_.find(pd.id);return e==cases_.end()?nullptr:&e->second;};
    if(Entry* en=find()){if(en->opTag==tag)en->opTag=0;if(en->reserveTag==tag)en->reserveTag=0;}
    bool transient=status==0||status>=500;
    if(pd.op==Op::Fix){
        auto l=locals_.find(pd.slot);if(l!=locals_.end()){l->second.fixPending=false;l->second.fixRetryAt=now+cfg_.retryMs;}
        if(status==200||status==409)try{auto d=json::parse(text);if(d.get("format").integer()==1&&d.get("mule").isObject()){
            auto f=json::Value::object(),ms=json::Value::array();f.set("format",1);f.set("version",0);f.set("on",on_);f.set("world_on",worldOn_);ms.push(d.get("mule"));f.set("mules",ms);feed(parseFeed(f.dump()),now);}}
        catch(const std::exception&){}
        return;
    }
    if(pd.op==Op::Confirm){
        if(transient){confirmSent_=false;confirmAt_=now+cfg_.retryMs;}else confirmBatch_.clear();
        return;}
    if(pd.op==Op::Aside){
        Told t;t.id=pd.asked.id;t.status=transient?0:status;
        try{const auto d=json::parse(text);t.code=d.get("code").string();if(status==200)t.moved=uint64_t(std::max<int64_t>(0,d.get("aside").integer(0)));}catch(const std::exception&){}
        // They are his no longer: this game's own record of each goes at the next look at the cargo, without waiting for the feed.
#ifndef MUTANT_CASELEDGER_ASIDE_KEPT
        if(status==200)for(auto& id:pd.asked.ids)if(auto e=cases_.find(id);e!=cases_.end()){e->second.c.where="gone";e->second.c.holder.clear();}
#endif
        answered_.push_back(std::move(t));return;}
    if(pd.op==Op::Restore){
        const bool menu=pd.asked.id!=0;if(transient&&menu){answered_.push_back({pd.asked.id,0,{},0});return;}
        if(transient){restoreWanted_=true;return;}
        const size_t said=out_.notices.size();Told t;t.id=pd.asked.id;t.status=status;
        try{const auto d=json::parse(text);t.code=d.get("code").string();if(status==200)t.moved=uint64_t(std::max<int64_t>(0,d.get("restored").integer(0)));}catch(const std::exception&){}
        try{auto d=json::parse(text);if(status==200){const auto n=d.get("restored").integer(0),w=d.get("waiting").integer(0),left=d.get("remaining").integer(0),stored=d.get("stored").integer(0);
#ifndef MUTANT_CASELEDGER_RESTORE_PLACES
            // Made at once: back in the locker it lay in, or at its place on his body.
            for(auto& p:d.get("places").items()){const auto slot=p.get("slot").integer(0);if(p.get("id").isString()&&slot>0&&slot<256)places_[p.get("id").string()]=uint8_t(slot);}
            for(auto& v:d.get("cases").items()){Case c;if(!readCase(v,c))continue;applyCase(c);auto& e=cases_[c.id];e.givenAt=now;if(c.where=="shelf")e.again=true;}
#endif
            out_.notices.push_back(n&&stored?"Given back to you. With you: "+std::to_string(n-stored)+". In your lockers: "+std::to_string(stored)+"."+(left?" More when there is room: "+std::to_string(left)+".":""):
                n?std::to_string(n)+(n==1?" item":" items")+" given back to you"+(left?" ("+std::to_string(left)+" more when there is room)":""):w?"The items put aside are not confirmed yet; try again in a moment":"No items are put aside for you");}
            else out_.notices.push_back("The items put aside could not be given back: the server refused");}
        catch(const std::exception&){}
#ifndef MUTANT_CASELEDGER_ASKED_TWICE_SAID
        if(menu)out_.notices.resize(said);
#endif
        if(menu)answered_.push_back(std::move(t));
        return;}
    if(pd.op==Op::Hello){
        if(transient){if(!pd.answer.empty()){answerInFlight_=false;answerAt_=now+cfg_.retryMs;}else{helloSent_=false;helloAt_=now;}return;}
        applyHello(pd,parseHello(status,text));return;   // a refusal (cargo off) ends the wait with nothing applied
    }
    if(transient){
        if(pd.op==Op::Make){auto l=locals_.find(pd.slot);if(l!=locals_.end()){l->second.announced=false;l->second.retryAt=now+cfg_.retryMs;}}
        else if(Entry* en=find())en->retryAt=now+cfg_.retryMs;
        return;}
    Reply r=parseReply(status,text);
    if(r.hasCase)applyCase(r.c);
    Entry* en=find();
    if(status==200&&(pd.op==Op::Gone||pd.op==Op::Lose||pd.op==Op::Deliver))end(pd.id);
    if(pd.op==Op::Make){
        // Another game had made that crate of the job already: this one is it when it lies there too, else it goes; so does one whose crate is gone.
        if((status==200&&r.hasCase&&r.existing&&r.c.crate)||(status==409&&r.code=="crate-gone")){
            auto l=locals_.find(pd.slot);if(l==locals_.end()||l->second.dead||!l->second.id.empty())return;
#ifndef MUTANT_CASELEDGER_CRATE_SECOND_KEPT
            const auto e=status==200?cases_.find(r.c.id):cases_.end();const auto other=e==cases_.end()||!e->second.slot?locals_.end():locals_.find(e->second.slot);
            if(e==cases_.end()||!isThat(l->second,r.c)||(other!=locals_.end()&&other->first!=pd.slot&&!other->second.dead)){deleteLocal(l->first,l->second);return;}
#else
            if(status!=200)return;
#endif
            map(pd.slot,l->second,r.c.id,false);return;}
        if(status==200&&r.hasCase){auto l=locals_.find(pd.slot);if(l!=locals_.end()&&!l->second.dead&&l->second.id.empty()){
            map(pd.slot,l->second,r.c.id,false);
            // A unit another game had already made: it is that game's (or delivered, or lying elsewhere); this copy goes.
            if(r.c.unit>=0&&r.existing&&!(r.c.where=="porter"&&r.c.holder==me_)&&!rowDelivered(l->second)){
                if(!r.c.holder.empty()&&told_.insert(l->second.mission).second)out_.notices.push_back(who(r.c));
                deleteLocal(l->first,l->second);}
            // Generated lost cargo another game took first: this porter took a second copy of it.
#ifndef MUTANT_CASELEDGER_WORLD_LOSER_KEEPS
            else if(!l->second.genId.empty()&&r.existing&&!(r.c.where=="porter"&&r.c.holder==me_)){
                if(!r.c.holder.empty())out_.notices.push_back(who(r.c));
                out_.log.push_back("world cargo "+r.c.id+" claim lost: the ledger has it "+where(r.c)+"; this copy (record "+std::to_string(l->second.index)+") goes");
                deleteLocal(l->first,l->second);}
#endif
            }}
        return;}   // refused: the record stays his own, never retried
    if(pd.op==Op::Give&&status!=200)giveRefused(status,text);   // the case stays with the giver; he is told once
    if(status==200){
        if(en&&pd.op==Op::Reserve)en->reserved=en->c.lease==me_;
        if(en&&pd.op==Op::Take)en->takeRefused=0;
        return;}
    if(status==409){
        if(!en)return;
        if(pd.op==Op::Reserve)en->reserved=false;
        if(pd.op==Op::Take){
            // The loser: the case is somebody else's. His copy leaves his back (or the ground) and he is told.
            if(en->slot){auto l=locals_.find(en->slot);
                if(l!=locals_.end()&&!l->second.dead){
#ifndef MUTANT_CASELEDGER_LOSER_KEEPS
                    deleteLocal(l->first,l->second);
                    en->createdAt=0;   // if it lies somewhere now, it is shown there at once
#else
                    unmap(l->second);
#endif
                }}
            if(!en->c.holder.empty())out_.notices.push_back(who(en->c));}
        return;}
    if(status==404){
        if(!en)return;
        if(en->slot){auto l=locals_.find(en->slot);
            if(l!=locals_.end()&&!l->second.dead){if(en->c.where=="porter"&&en->c.holder==me_)unmap(l->second);else deleteLocal(l->first,l->second);}}
        cases_.erase(pd.id);return;}
    if(en&&pd.op==Op::Take){
        // A refused take leaves the item on his back and the ledger elsewhere. It is asked again with his position of the moment, each
        // time later than the last (15 s, 30 s ... 5 min), never in a tight loop; he is told once, and the item is never taken from him.
#ifndef MUTANT_CASELEDGER_TAKE_RETRY_FLAT
        const unsigned n=++en->takeRefused;
        en->retryAt=now+std::min<uint64_t>(300000,(5*cfg_.retryMs)<<std::min(n-1,6u));
#else
        ++en->takeRefused;en->retryAt=now+5*cfg_.retryMs;
#endif
#ifndef MUTANT_CASELEDGER_TAKE_REFUSED_SILENT
        if(en->takeRefused==3){
            std::string code;try{code=json::parse(text).get("code").string();}catch(const std::exception&){}
            out_.log.push_back("case "+pd.id+": the server keeps refusing the take ("+std::to_string(status)+(code.empty()?"":" "+code)+"); it stays on your back and is asked again at longer intervals");
            out_.notices.push_back("The server would not take note of that cargo ("+(code.empty()?std::string("refused"):code)+"); it is still yours and will be asked again");}
#endif
        return;}
    if(en)en->retryAt=now+5*cfg_.retryMs;   // 403 (too far, not yours, cargo off), 429 (caps): not at once again
}

// Put on the cargo menu's ground by the porter. The menu also takes up every loose piece near him (those never left his back:
// menuDownAt stays 0), and gives each back to the world when it closes.
bool Core::menuDown(const Local& l) const {
    return porterKnown_&&l.menuDownAt&&now_-l.menuDownAt>=cfg_.menuDownMs;}
bool Core::sayMenuDown(uint64_t slot,Local& l){
    if(!menuDown(l)||l.dead||((!cfg_.worldCargo||!worldOn_)&&worldKindId(l.id)))return false;
    if(l.id.empty()){
        // An item that is no case yet: made at the porter's place, as one set down by hand is made where it lies.
        if(l.story||!l.genId.empty()||l.world||!shares(l.kind)||l.mission||l.announced||now_<l.retryAt)return false;
        if(crates_.count(slot)&&!run_)return false;
        if(!l.makeRef)l.makeRef=nextRef_++;
        Request q;q.op=Op::Make;q.ref=l.makeRef;q.hash=l.hash;q.item=l.item;q.life[0]=l.life[0];q.life[1]=l.life[1];q.where="ground";
        q.amount=l.amount;q.at=porter_;q.area=area_;crateMake(q,slot);
        Pending p;p.slot=slot;send(q,p);l.announced=true;l.menuPut=true;return true;}
    auto e=cases_.find(l.id);if(e==cases_.end())return false;
    Entry& en=e->second;const Case& c=en.c;
    if(en.opTag||now_<en.retryAt||(c.unit>=0&&!missions_.count(c.mission))||c.holder!=me_||!(c.where=="porter"||stored(c.where)))return false;
    Request q=base(Op::Put,en);q.where="ground";q.at=porter_;q.area=area_;
    l.menuPut=true;en.opTag=send(q,Pending{});return true;}
Output Core::menuTick(const std::vector<cargo::Record>& records,uint64_t now){
    now_=now;
    if(!primed_||helloPending_)return {};
    for(auto& r:records){
        auto it=locals_.find(r.slot);if(it==locals_.end()||it->second.hash!=r.hash)continue;
        Local& l=it->second;   // as the last full tick left it: where the case was before the menu took it
        if(placeOf(r)!=OnPorter||r.carrier!=cargo::CarrierGround){l.menuDownAt=0;continue;}
#ifndef MUTANT_CASELEDGER_MENU_TICK_ADOPTED
        if(!l.menuDownAt&&((l.where==OnPorter&&l.carrier==cargo::CarrierPlayer)||l.where==OnVehicle||l.where==OnCart))l.menuDownAt=now_;
#else
        if(!l.menuDownAt)l.menuDownAt=now_;
#endif
        sayMenuDown(r.slot,l);}
    Output o;std::swap(o.requests,out_.requests);return o;   // nothing is done to the game while its menu is up: the actions wait for the next tick
}
Output Core::sceneTick(const std::set<uint64_t>& completed,uint64_t now){
    now_=now;
    if(!primed_||helloPending_)return {};
    for(auto& [id,en]:cases_){
        const Case& c=en.c;
        if(c.unit<0||en.opTag||!completed.count(c.mission)||c.where!="porter"||c.holder!=me_||now_<en.retryAt)continue;
#ifndef MUTANT_CASELEDGER_SCENE_SILENT
        Request q=base(Op::Deliver,en);en.opTag=send(q,Pending{});
        out_.log.push_back("unit "+id+" delivered: its order "+std::to_string(c.mission)+" completed here (said during the scenes)");
#endif
    }
    Output o;std::swap(o.requests,out_.requests);std::swap(o.log,out_.log);return o;
}
void Core::convergeLocal(uint64_t slot,Local& l){
    if((!cfg_.worldCargo||!worldOn_)&&worldKindId(l.id))return;
    if(l.dead){
        if(now_-l.deadAt>=cfg_.deadResendMs){Action a;a.kind=Action::Delete;a.index=l.index;a.slot=slot;a.hash=l.hash;a.mission=l.mission;out_.actions.push_back(a);l.deadAt=now_;}
        return;}
    // A unit whose row is delivered here was handed in here: its record is the game's own, left alone.
    if(l.story&&rowDelivered(l)){unmap(l);return;}
    if(l.id.empty()){
        if(l.story)return;   // a unit of an order: matchUnit makes it; an arrived copy is never reported
        if(!l.genId.empty())return;   // generated lost cargo: matchGenerated claims it when it is taken; an untouched one is never sent
#ifndef MUTANT_CASELEDGER_WORLD_ITEM_MADE
        if(l.world)return;   // world cargo with share_world_cargo off (or not linked): each game keeps its own, now that every kind is shared
#endif
        // A crate of the job that another game had made before this one, and that is somewhere else by now or gone: this one goes, and the
        // other is shown where it is.
        if(const auto number=crateOf(slot)){
            const Entry* e=crateCase(number);
            if(e||(runKnown()&&made_.count(number))){
#ifndef MUTANT_CASELEDGER_CRATE_KEPT_TWICE
                if(!e||!e->opTag)deleteLocal(slot,l);
#endif
                return;}}
#ifndef MUTANT_CASELEDGER_MENU_MAKE_LATE
        if(sayMenuDown(slot,l))return;
#endif
        // Not a case of the ledger: a shared-kind record set down by this porter becomes `make` on the ground. What he
        // picked up from the game is his own until he sets it down.
        // A crate of the job he plays with others, which this game makes for all of them: said wherever it lies, not once he has been near it
        // (friends saw nothing until then), and at once when he has it already, so that nobody makes it a second time. With the run over
        // it is taken away, not left to everybody.
        const bool crate=crates_.count(slot)>0;
#ifndef MUTANT_CASELEDGER_CRATE_CARRIED_UNSAID
        const bool has=crate&&((l.where==OnPorter&&l.carrier!=cargo::CarrierGround)||l.where==OnVehicle||l.where==OnCart);
#else
        const bool has=false;
#endif
        if(!shares(l.kind)||l.mission||(l.where!=InWorld&&!has)||l.announced||menu_==Menu::Open||now_<l.retryAt)return;
        if(crate&&!run_)return;
        bool settled=now_-l.stillSince>=cfg_.settleMs;
        double dp=porterKnown_?dist(l.position,porter_):1e9;
        bool carryFrame=l.downAt&&dist(l.position,l.carriedAt)<=cfg_.still&&(now_-l.downAt<cfg_.carryWaitMs||dp>cfg_.dropRange);
        bool ours=(l.fresh&&dp<=cfg_.nearRange)||(l.heldAt&&now_-l.heldAt<=cfg_.heldMemoryMs&&dp<=cfg_.dropRange);
        bool letGo=l.putDown||dp>=cfg_.awayRange||l.fresh;
#ifndef MUTANT_CASELEDGER_CRATE_WHEN_NEAR
        if(!has&&(!settled||(!crate&&!(ours&&letGo&&!carryFrame))))return;
#else
        if(!(settled&&ours&&letGo&&!carryFrame))return;
#endif
        if(!l.makeRef)l.makeRef=nextRef_++;
        Request q;q.op=Op::Make;q.ref=l.makeRef;q.hash=l.hash;q.item=l.item;q.life[0]=l.life[0];q.life[1]=l.life[1];q.where=has?"porter":"ground";
        q.amount=l.amount;
        q.at=has?porter_:l.position;q.area=area_;crateMake(q,slot);
        Pending p;p.slot=slot;send(q,p);l.announced=true;return;}
    auto e=cases_.find(l.id);
    if(e==cases_.end()){l.id.clear();l.mirror=false;return;}
    Entry& en=e->second;en.slot=slot;
    if(en.opTag)return;
    const Case& c=en.c;
    if(c.unit>=0&&!missions_.count(c.mission))return;   // this game's order is no longer under way: nothing is done with its units
    // A crate of a run he is out of leaves this game. One he still has goes when the server says where it is now: down where he stood, or gone with the run.
    if(otherRun(c)){if(c.holder!=me_||!(c.where=="porter"||stored(c.where)))deleteLocal(slot,l);return;}
    if(l.homed){if(c.where=="mule")l.homed=false;else if(c.where!="post"){deleteLocal(slot,l);return;}}   // home refused: the MULE keeps it, tried again
    bool mine=c.where=="porter"&&c.holder==me_;
    // On a MULE or on the MULEs' truck: the MULE's custody, wherever the porter stands (the truck is never his vehicle).
#ifndef MUTANT_CASELEDGER_MULE_TRUCK_VEHICLE
    const bool truck=l.where==OnVehicle&&l.muleTruck&&!l.mule.empty();
#else
    const bool truck=false;
#endif
    const bool onMule=l.where==OnMule||truck;
    // The MULE's authority reports theft and landing; sleepy copies never draw the case.
#ifndef MUTANT_CASELEDGER_MULE_STOLEN_IGNORED
    if(onMule&&!l.homed){
        bool taken=mine;
#ifndef MUTANT_CASELEDGER_MULE_GROUND_IGNORED
        taken=taken||c.where=="ground";
#endif
#ifndef MUTANT_CASELEDGER_POST_KEPT_FROM_MULE
        taken=taken||(c.where=="post"&&l.posted);   // a MULE takes it out of the post again
#endif
        // At the post while this game's record never left its MULE or its truck (another game took it home, or its MULE delivered it
        // there): not taken, so this record goes below, and the copy at the post follows.
        // Taken from the ground or from this porter's back, it is this game's own MULE AI that has it (a puppet never gathers): this game
        // reports it whichever game runs that MULE now (the camp may have changed hands since; the new runner's MULE never had it).
        // Taken from the ground, only the game whose porter is nearest the case says so: at once when it runs the MULE, else when the
        // server still says `ground` Config::theftWaitMs later (the camp may have changed hands since the theft, and the new runner's
        // MULE never had it). A farther game's MULE runs its own copy of the camp (it may not know the nearer game's claim) and never
        // reports a theft the nearer game's world did not see (live mf1, mf4: the far game's MULE took its copy, the crate vanished in
        // front of the near porter); its record stays on its MULE until the nearer game says where the case is.
        bool nearest=true;
#ifndef MUTANT_CASELEDGER_THEFT_FAR_FIRST
        if(c.where=="ground"&&porterKnown_)for(auto& o:others_)if(dist(o,c.at)<dist(porter_,c.at))nearest=false;
#endif
#ifndef MUTANT_CASELEDGER_MULE_THEFT_AUTHORITY_ONLY
        const bool late=c.where=="ground"&&l.muleAt&&now_-l.muleAt>=cfg_.theftWaitMs;
#else
        const bool late=false;
#endif
        const bool reporter=mine||(nearest&&(l.muleAuthority||late));
        if(taken&&reporter&&!l.mule.empty()&&now_>=en.retryAt){
            Request q=base(Op::Put,en);q.where="mule";q.carrier=l.mule;q.at=l.position;q.area=area_;
            en.opTag=send(q,Pending{});return;}
#ifndef MUTANT_CASELEDGER_FOREIGN_CUSTODY_KEPT
        // Another game reported the MULE (the server's custodian): only that game follows and lands it. This game's own copy of the
        // MULE (an unclaimed MULE runs in every game near it) carries a copy of its own: it goes (live mci2: the far game's MULE had put
        // its copy in the post while the near game's MULE held the case, a second crate for 4 minutes).
        if(c.where=="mule"&&!c.custodian.empty()&&c.custodian!=me_){deleteLocal(slot,l);return;}
#endif
        if(c.where=="mule"&&c.holder==l.mule&&l.muleAuthority){
            if(now_>=en.movedAt+cfg_.moveEveryMs&&dist(l.position,c.at)>cfg_.moveRange){Request q=base(Op::Put,en);q.where="mule";q.carrier=l.mule;q.at=l.position;q.area=area_;en.opTag=send(q,Pending{});en.movedAt=now_;}
            return;}
        // A pending/unknown authority is left alone until it can report; never call it used-up.
        if(taken)return;
        deleteLocal(slot,l);return;}
    if(c.where=="mule"){
#ifndef MUTANT_CASELEDGER_FOREIGN_CUSTODY_KEPT
        // Another game is the MULE's custodian: a copy this game's own MULE copy dropped, put in a post or loaded onto a truck is not the
        // case (that game says where it lands); it goes. Taken off by this porter himself, it is the ordinary take below.
        if(!c.custodian.empty()&&c.custodian!=me_&&!(l.where==OnPorter&&l.carrier==cargo::CarrierPlayer)){deleteLocal(slot,l);return;}
#endif
#ifndef MUTANT_CASELEDGER_MULE_TRUCK_VEHICLE
        // Loaded onto the MULEs' truck (rob_truck_baggage; live: a truck drove its round with it for 12 minutes): still the MULE's,
        // never the porter's vehicle; its MULE takes it home (home).
        if(l.where==OnVehicle&&!l.mule.empty()&&l.mule==c.holder)return;
#endif
#ifndef MUTANT_CASELEDGER_MULE_TAKEN_BACK_DELETED
        // Taken off the MULE or its truck by this porter with the game's menu: it lies by him for a moment, then the ordinary take.
        if(l.where==OnPorter&&l.carrier==cargo::CarrierPlayer&&menu_!=Menu::Open&&porterKnown_){
            if(now_>=en.retryAt){Request q=base(Op::Put,en);q.where="ground";q.at=porter_;q.area=area_;en.opTag=send(q,Pending{});}
            return;}
#endif
#ifndef MUTANT_CASELEDGER_LANDING_RETRY_DELETED
        if(l.muleAuthority&&(l.where==InWorld||stored(l.where))){
            // A refused landing is asked again later; meanwhile the record stays where its MULE put it (live mf2: refused as far, the
            // crate the MULE dropped at its post was deleted in front of the porter until the home 8 minutes later).
            if(now_<en.retryAt)return;
#ifndef MUTANT_CASELEDGER_LANDING_FAR_FIRST
            // The MULE runs in a farther game too (it may not know the nearer game's claim) and lands its own copy there on its own
            // time: the game whose porter is nearest where the server has the MULE says where it lands; a farther one only when the
            // MULE has kept it as long as a home by another game waits (live mf3: the far game's MULE had put its copy in the post
            // 6 minutes before, and the moment the near game's MULE took the case the far game reported it delivered).
            // The custodian itself lands it at once; the nearest rule is for a case nobody is the custodian of now.
            if(porterKnown_&&en.muleSince&&now_-en.muleSince<2*cfg_.homeAfterMs&&c.custodian!=me_){
                bool nearest=true;for(auto& o:others_)if(dist(o,c.at)<dist(porter_,c.at))nearest=false;
                if(!nearest)return;}
#endif
#else
        if(l.muleAuthority&&(l.where==InWorld||stored(l.where))&&now_>=en.retryAt){
#endif
            Request q=base(Op::Put,en);q.where=l.where==InWorld?"ground":placeName(l.where);q.carrier=stored(l.where)?l.storage:std::string();q.at=l.position;q.area=area_;
            // Delivered to its camp's post: the place `post`, nobody's, which every game near it shows and any porter there takes.
#ifndef MUTANT_CASELEDGER_POST_AS_SHELF
            if(atPost(l.where,l.storage))q.where="post";
#endif
            en.opTag=send(q,Pending{});return;}
        deleteLocal(slot,l);return;}
    if(c.where=="post"){
        // In a MULE post: the copy there (or lying at the post where this game could not place it in one) stays; taken onto the
        // porter's back it is his (the server checks he stands at it); anywhere else this game leaves it as the game has it.
        if(l.where==OnPorter&&l.carrier==cargo::CarrierPlayer&&menu_!=Menu::Open&&now_>=en.retryAt){
#ifndef MUTANT_CASELEDGER_POST_TAKE_SILENT
            Request q=base(Op::Take,en);en.opTag=send(q,Pending{});
#endif
            return;}
        if(atPost(l.where,l.storage)){
            l.posted=true;
            if(l.storage!=c.carrier&&l.muleAuthority&&now_>=en.retryAt){
                Request q=base(Op::Put,en);q.where="post";q.carrier=l.storage;q.at=l.position;q.area=area_;en.opTag=send(q,Pending{});}
            return;}
        // Not in the post yet: the copy made at it, or the record its MULE kept that this game took home, goes in it with the game's
        // own calls, once. A record taken home that is still not there goes, and the copy at the post follows (convergeCases).
#ifndef MUTANT_CASELEDGER_INTO_POST_NEVER
        if(!l.intoPostAt&&(l.where==InWorld||l.homed)){
            Action a;a.kind=Action::IntoPost;a.index=l.index;a.slot=slot;a.id=c.id;a.post=c.carrier;out_.actions.push_back(a);l.intoPostAt=now_;return;}
#endif
        if(l.homed&&(!l.intoPostAt||now_-l.intoPostAt>=cfg_.intoPostWaitMs))deleteLocal(slot,l);
        return;}
#endif
    if(l.forLocker&&intoLocker(slot,l,c))return;
    if(l.forBody&&intoBody(slot,l,c))return;
    // Storage belongs to its holder. Taking it back is a take; a move into storage is a put, never a Create.
    if(stored(c.where)&&c.holder!=me_){deleteLocal(slot,l);return;}
    if((mine||(stored(c.where)&&c.holder==me_))&&menu_!=Menu::Open&&now_>=en.retryAt){
        if(stored(l.where)&&(c.where!=placeName(l.where)||c.carrier!=l.storage)){
            Request q=base(Op::Put,en);q.where=placeName(l.where);q.carrier=l.storage;q.at=porter_;q.area=area_;
            en.opTag=send(q,Pending{});return;}
        if(stored(c.where)&&l.where==OnPorter&&l.carrier==cargo::CarrierPlayer){
            Request q=base(Op::Take,en);en.opTag=send(q,Pending{});return;}
    }
#ifdef MUTANT_CASELEDGER_LIFE_HOLDER
    // Wrong: restoring the ledger's old condition while carried fights damage applied by the holder's game.
    if(cfg_.setLife&&mine&&l.where==OnPorter){
        Action a;a.kind=Action::SetLife;a.index=l.index;a.slot=slot;a.id=c.id;a.life[0]=c.life[0];a.life[1]=c.life[1];out_.actions.push_back(a);}
#endif
    if(c.where=="ground"){
        // The porter takes what lies by them. A copy that left the ground while the porter is far from where the case lies was moved
        // by the game itself (this game's MULEs carry off a copy of a case the camp's other game shows, live ms4: into a MULE post,
        // carrier 9): it is not this porter's take, which the server would refuse as far. It is left as the game has it, said once.
#ifndef MUTANT_CASELEDGER_TAKE_FAR_REPORTED
        const bool byPorter=porterKnown_&&dist(c.at,porter_)<=cfg_.nearRange;
#else
        const bool byPorter=true;
#endif
        if(!byPorter&&(stored(l.where)||l.where==OnPorter)){
            if(logTold_.insert("away"+c.id).second)out_.log.push_back("case "+c.id+": this game's copy left the ground ("+(stored(l.where)?"into storage":"onto the porter")+") while the porter is "+std::to_string(int(porterKnown_?dist(c.at,porter_):-1))+" m from where the case lies: not reported as a take");
            return;}
        if(stored(l.where)&&menu_!=Menu::Open&&now_>=en.retryAt){
            Request q=base(Op::Take,en);en.opTag=send(q,Pending{});return;}
        if(l.where==OnPorter){
            // Picked up: report at once, except while the cargo menu stages items (it puts back what the porter leaves;
            // reported when it closes with the case still carried). Without the menu state the record's carrier tells:
            // the menu stages on a Ground carrier (12), a real pick-up is on the Player (1) (live 2026-12-02); with
            // neither known, after a short walk.
            bool walked=l.stagedPath>cfg_.stagedMove;
#ifndef MUTANT_CASELEDGER_STAGED_TAKEN
            if(l.carrier==cargo::CarrierGround)walked=false;
            else if(l.carrier==cargo::CarrierPlayer)walked=true;
#else
            if(l.carrier)walked=true;
#endif
            bool report;
            switch(menu_){
                case Menu::Closed:
#ifdef MUTANT_CASELEDGER_WALK_RULE
                    report=walked;
#else
                    report=true;
#endif
                    break;
                case Menu::Open:report=false;break;
                default:report=walked;}
            if(report&&now_>=en.retryAt){
                Request q=base(Op::Take,en);en.opTag=send(q,Pending{});}
            return;}
        if(l.where!=InWorld)return;
        // Set down through the cargo menu and said at the porter's place: now that the menu has let go of it, where it lies.
        if(l.menuPut){
            if(now_-l.stillSince<cfg_.settleMs||(porterKnown_&&now_-l.downAt<cfg_.carryWaitMs&&dist(l.position,porter_)>cfg_.nearRange))return;
            l.menuPut=false;
#ifndef MUTANT_CASELEDGER_MENU_PLACE_KEPT
            if(dist(l.position,c.at)>cfg_.menuPlaceDelta&&dist(l.position,c.at)<=cfg_.releaseRange){
                Request q=base(Op::Put,en);q.where="ground";q.at=l.position;q.area=area_;en.opTag=send(q,Pending{});return;}
#endif
        }
        // Veto: another porter holds the lease, so this copy cannot be taken. Only near him: the game's area and load
        // passes may free a far record that carries the veto bit (it is also the game's removal mark).
        double d=porterKnown_?dist(l.position,porter_):1e9;
#ifndef MUTANT_CASELEDGER_VETO_ANYWHERE
        bool want=leaseOther(en)&&d<=cfg_.vetoRange;
#else
        bool want=leaseOther(en);
#endif
        if(want!=l.vetoed||(want&&l.vetoIndex!=l.index)){
            Action a;a.kind=Action::Veto;a.index=l.index;a.slot=slot;a.on=want;out_.actions.push_back(a);l.vetoed=want;l.vetoIndex=l.index;}
        // Moved: the ledger's place wins when nobody holds it.
        if(dist(l.position,c.at)>cfg_.moveRange&&now_-l.stillSince>=cfg_.settleMs&&(!en.movedAt||now_-en.movedAt>=cfg_.moveEveryMs)){
            Action a;a.kind=Action::Move;a.index=l.index;a.slot=slot;a.id=c.id;a.at=c.at;a.yaw=c.yaw;out_.actions.push_back(a);en.movedAt=now_;}
        // On the ground condition only goes down: a lower local value is reported (lifeBatch), a higher one is lowered to
        // the ledger's; it is never written upward (nobody may report a rise, so the old value would be restored forever).
        // A copy the game made for the ledger starts at the game's default: its first write may go either way, once.
        const bool equal=std::fabs(l.life[0]-c.life[0])<=cfg_.lifeDelta&&std::fabs(l.life[1]-c.life[1])<=cfg_.lifeDelta;
#ifndef MUTANT_CASELEDGER_GROUND_LIFE_UP
        const bool worn=l.life[0]<c.life[0]-cfg_.lifeDelta||l.life[1]<c.life[1]-cfg_.lifeDelta;   // the container or what is in it: said first (lifeBatch), and the rest is written then
        const bool lifeDiffers=!equal&&(!l.lifeSynced||!worn);
#else
        const bool lifeDiffers=!equal;
#endif
        if(equal)l.lifeSynced=true;
        if(equal)l.lifeWrites=0;
        // A write the game undoes (live 2026-12-04, a generated item's copy: the record went back to another value each time and the
        // two sides kept disagreeing): after three writes that did not stick it is left alone and the case's condition is the game's.
#ifndef MUTANT_CASELEDGER_LIFE_WRITES_UNBOUNDED
        if(cfg_.setLife&&lifeDiffers&&l.lifeWrites>=cfg_.lifeWritesMax){
#else
        if(false){
#endif
            if(l.lifeWrites==cfg_.lifeWritesMax){++l.lifeWrites;out_.log.push_back("life of "+c.id+" not written any more: the record went back to "+std::to_string(l.life[0])+","+std::to_string(l.life[1])+" after "+std::to_string(cfg_.lifeWritesMax)+" writes of "+std::to_string(c.life[0])+","+std::to_string(c.life[1])+" (the game keeps this item's condition itself)");}}
        else
        if(cfg_.setLife&&lifeDiffers&&(!en.lifeAt||now_-en.lifeAt>=cfg_.lifeEveryMs)){
            ++l.lifeWrites;
            Action a;a.kind=Action::SetLife;a.index=l.index;a.slot=slot;a.id=c.id;a.life[0]=c.life[0];a.life[1]=c.life[1];out_.actions.push_back(a);en.lifeAt=now_;}
        // Reserve on approach, renewed while he stays, released when he leaves.
        bool sameArea=!c.area||c.area==area_;
        // Reserve on approach only when asked (Config::reserveNear); otherwise the take is the claim (see the Config).
#ifndef MUTANT_CASELEDGER_RESERVE_NEAR
        const bool wanted=cfg_.reserveNear&&d<=cfg_.reserveRange&&sameArea;
#else
        const bool wanted=d<=cfg_.reserveRange&&sameArea;
#endif
        if(wanted){
#ifndef MUTANT_CASELEDGER_NO_RESERVE
            if(!want&&!en.reserveTag&&now_>=en.retryAt&&(!en.reserved||now_-en.reservedAt>=cfg_.reserveRenewMs)){
                Request q=base(Op::Reserve,en);en.reserveTag=send(q,Pending{});en.reserved=true;en.reservedAt=now_;}
#endif
        }else if(en.reserved&&(d>cfg_.releaseRange||!cfg_.reserveNear)){
            Request q=base(Op::Release,en);send(q,Pending{});en.reserved=false;}
        return;}
    if(mine||(stored(c.where)&&c.holder==me_)){
#ifndef MUTANT_CASELEDGER_MENU_DROP_LATE
        if(sayMenuDown(slot,l))return;
#endif
        if(l.where!=InWorld||menu_==Menu::Open)return;
        // Set down (or dropped by the game): the case lies here. Not while the record still keeps its carry-frame place.
        bool settled=now_-l.stillSince>=cfg_.settleMs;
        double dp=porterKnown_?dist(l.position,porter_):1e9;
        bool carryFrame=l.downAt&&dist(l.position,l.carriedAt)<=cfg_.still&&(now_-l.downAt<cfg_.carryWaitMs||dp>cfg_.dropRange);
        if(!settled||carryFrame||now_<en.retryAt)return;
        Request q=base(Op::Put,en);q.where="ground";q.at=l.position;q.area=area_;
        en.opTag=send(q,Pending{});return;}
    // The ledger gave it to someone else, or it is delivered, gone or lost: this game's copy goes.
#ifdef MUTANT_CASELEDGER_UNIT_DELIVERED_KEPT
    if(c.unit>=0&&c.where=="delivered")return;
#endif
    if(c.where=="porter"||c.where=="delivered"||c.where=="gone"||c.where=="lost")deleteLocal(slot,l);
}

// ---- The player's own things (docs/design/group-story-save.md, "Keeping your own things") ----
void Core::own(OwnThings t){if(t.any()){own_=std::make_shared<const OwnThings>(std::move(t));ownState_.clear();}}
void Core::ownPlayedOn(){if(own_&&own_->fresh){auto now=*own_;now.fresh=false;own_=std::make_shared<const OwnThings>(std::move(now));}}
std::vector<OwnItem> Core::things() const {
    std::vector<OwnItem> out;
    for(auto& [slot,l]:locals_){
        if(out.size()>=OwnMax)break;
        const auto known=l.id.empty()?cases_.end():cases_.find(l.id);const bool his=known!=cases_.end()&&known->second.c.holder==me_&&known->second.c.unit<0&&!known->second.c.job;
        if(l.dead||(!l.id.empty()&&!his)||l.story||l.mission||(l.world&&!his)||l.muleTruck||!l.hash||!shares(l.kind)||(l.where!=OnPorter&&!stored(l.where)))continue;
        OwnItem x;if(his)x.id=l.id;x.hash=l.hash;x.life[0]=l.life[0];x.life[1]=l.life[1];x.amount=l.amount;x.where=placeName(l.where);x.carrier=l.storage;x.slot=l.where==OnPorter?l.body:uint8_t(0);
#ifndef MUTANT_CASELEDGER_OWN_ANY_SHELF
        if(!personal(x.where,x.carrier))continue;
#endif
        out.push_back(std::move(x));}
    return out;}
std::vector<Core::Mine> Core::mine(const std::set<uint64_t>& orders) const {
    std::vector<Mine> out;
    for(auto& [slot,l]:locals_){(void)slot;
        const auto known=l.id.empty()?cases_.end():cases_.find(l.id);
        if(l.dead||!l.hash||l.muleTruck||out.size()>=OwnMax)continue;
        if(l.where==InWorld){
#ifdef MUTANT_CASELEDGER_MINE_GROUND_ALL
            if(!l.mission)continue;
#else
            if(!orders.count(l.mission)||l.unit<0||l.unit>=64||l.arrived||!l.id.empty()||rowDelivered(l)||cases_.count(unitId(l.mission,l.unit)))continue;   // (one the ledger knows is told by the server, with its true place)
#endif
            Mine x;x.is=Mine::Ground;x.hash=l.hash;x.amount=l.amount;x.id=unitId(l.mission,l.unit);x.mission=l.mission;x.at=l.position;out.push_back(std::move(x));continue;}
        if(l.where!=OnPorter&&!stored(l.where))continue;
#ifndef MUTANT_CASELEDGER_MINE_ANYONES
        if(known!=cases_.end()&&(known->second.c.job||(!known->second.c.holder.empty()&&known->second.c.holder!=me_)||over(known->second.c)))continue;
#endif
        Mine x;x.hash=l.hash;x.amount=l.amount;x.id=l.id;x.carrier=l.storage;x.mission=l.mission;const std::string where=placeName(l.where);
        if(l.where==OnPorter)x.is=Mine::With;
        else if(where=="vehicle"||where=="cart"){if(l.id.empty())continue;x.is=Mine::Vehicle;}   // (what is on a vehicle and no case of his may be anybody's)
        else if(personal(where,l.storage))x.is=Mine::Locker;
        else continue;
        out.push_back(std::move(x));}
    return out;}
std::vector<OwnItem> thingsOf(const std::vector<cargo::Record>& records){
    std::vector<OwnItem> out;
    for(auto& r:records){
        if(out.size()>=OwnMax)break;
        const auto where=placeOf(r);const bool world=r.generator||std::any_of(r.origin.begin(),r.origin.end(),[](uint8_t b){return b!=0;});
        if(r.mission||world||!r.hash||!shares(cargo::kind(r))||(where!=OnPorter&&!stored(where)))continue;
        OwnItem x;x.hash=r.hash;x.life[0]=r.life[0];x.life[1]=r.life[1];x.amount=r.amount;x.where=placeName(where);x.carrier=storageOf(r);x.slot=where==OnPorter&&r.carrier==worldpost::CarrierSam?r.postSlot:uint8_t(0);
        if(personal(x.where,x.carrier))out.push_back(std::move(x));}
    return out;}
bool Core::needsLockers() const {for(auto& [id,e]:cases_)if(e.c.where=="shelf"&&e.c.holder==me_&&!e.seen&&e.c.unit<0)return true;return false;}
// His locker as the ledger names it; a facility this save does not have: the nearest one.
const Tick::PostAt* Core::lockerFor(const Case& c) const {
    const Tick::PostAt* near=nullptr;double best=1e18;
#ifndef MUTANT_CASELEDGER_LOCKER_ANY_SHELF
    if(!personal("shelf",c.carrier)&&c.carrier!="locker")return nullptr;
#endif
    for(auto& x:lockers_){if(x.carrier==c.carrier)return &x;const double d=dist(x.at,porter_);if(d<best){best=d;near=&x;}}
    return near;}
// Made for his locker: put in with the game's own calls, once. true while that is under way; one the game does not take lies at the facility.
bool Core::intoLocker(uint64_t slot,Local& l,const Case& c){
    if(l.where==OnShelf||c.where!="shelf"||c.holder!=me_){l.forLocker=false;return false;}
    if(l.where!=InWorld)return false;
    if(!l.intoPostAt){const auto* at=lockerFor(c);if(!at){l.forLocker=false;return false;}
        Action a;a.kind=Action::IntoPost;a.index=l.index;a.slot=slot;a.id=c.id;a.post=at->carrier;out_.actions.push_back(a);l.intoPostAt=now_;return true;}
    if(now_-l.intoPostAt<cfg_.intoPostWaitMs)return true;
    l.forLocker=false;return false;}

// Made at his feet to be worn or carried where he had it (the boot clip, a pouch, an arm): put there with the game's own calls, on his back when
// the game has no room there. true while that is under way; one the game does not take at all lies at his feet, and the ledger is told as of any
// set-down.
bool Core::intoBody(uint64_t slot,Local& l,const Case& c){
    if(l.where!=InWorld||!((c.where=="porter"&&c.holder==me_)||c.where=="ground")){l.forBody=0;l.intoPostAt=0;return false;}
    if(l.intoPostAt&&now_-l.intoPostAt<cfg_.intoBodyWaitMs)return true;
    if(l.intoPostAt){
#ifndef MUTANT_CASELEDGER_OWN_ONE_PLACE
        l.forBody=l.forBody==worldpost::SlotBack?uint8_t(0):worldpost::SlotBack;
#else
        l.forBody=0;
#endif
        l.intoPostAt=0;if(!l.forBody)return false;}
#ifdef MUTANT_CASELEDGER_OWN_ON_THE_BACK
    l.forBody=worldpost::SlotBack;   // wrong: everything on his back
#endif
    Action a;a.kind=Action::IntoPost;a.index=l.index;a.slot=slot;a.id=c.id;a.post="sam-"+std::to_string(unsigned(l.forBody));out_.actions.push_back(a);l.intoPostAt=now_;return true;}

void Core::convergeCases(){
    std::vector<std::pair<double,std::string>> creates;
    for(auto& [id,en]:cases_){
        if(en.opTag)continue;
        bool has=false;if(en.slot){auto l=locals_.find(en.slot);has=l!=locals_.end()&&l->second.id==id&&!l->second.dead;}
        if(has)continue;
        bool expecting=false;for(auto& x:expects_)if(x.id==id&&now_-x.issued<=cfg_.expectForMs)expecting=true;
        if(expecting||(en.createdAt&&now_-en.createdAt<cfg_.createCooldownMs))continue;
        const Case& c=en.c;
        if(((!cfg_.worldCargo||!worldOn_)&&worldKindId(id))||otherRun(c))continue;
        if(c.where=="shelf"&&c.holder==me_){
            // A thing in his locker that this save does not have (an older save, or a friend's): made at that facility and put in. One this
            // game has had since the load and that is gone was taken out or recycled here: never made a second time.
            const auto* at=lockerFor(c);
#ifndef MUTANT_CASELEDGER_LOCKER_MADE_TWICE
            if(en.seen)at=nullptr;
#endif
            if(at&&c.unit<0&&(en.again||now_-helloDoneAt_>=cfg_.lockerWaitMs))creates.push_back({-1,id});
            continue;}
#ifndef MUTANT_CASELEDGER_CRATE_COMING_DOUBLED
        if(c.job&&c.crate&&coming_.count(c.crate))continue;   // this game has just asked for that crate itself: its record is taken for it (matchLedger), not joined by a second
#endif
        // A unit is shown only in a game that has its order under way, and not once its row is handed in here.
        if(c.unit>=0&&(!missions_.count(c.mission)||rowDelivered(c.mission,c.unit)))continue;
        if(c.where=="ground"
#ifndef MUTANT_CASELEDGER_POST_NOT_SHOWN
           ||c.where=="post"
#endif
          ){
            if(!porterKnown_||(c.area&&c.area!=area_))continue;
            double d=dist(c.at,porter_);if(d>cfg_.createRange)continue;
            creates.push_back({d,id});}
        else if(c.where=="porter"&&c.holder==me_&&c.unit>=0){
            // The game's own add cannot carry the order's tag: made at his feet with it and set down there, after the pause that
            // lets a hand-in finish (a unit that left his back with its row delivered is delivered instead, storyUnits).
            if(en.vanishedAt&&now_-en.vanishedAt<cfg_.unitVanishMs)continue;
            addFailed(id,now_);}
#ifndef MUTANT_CASELEDGER_OWN_GIVEN
        else if(c.where=="porter"&&c.holder==me_&&(en.body||places_.count(id))){
            if(const auto p=places_.find(id);p!=places_.end()){en.body=p->second;places_.erase(p);}
            // His own thing, with its place on his body: the game's give knows cargo only.
            Action a;a.kind=Action::Create;a.atFeet=true;a.id=id;a.hash=c.hash;a.item=c.item;a.at=porter_;a.area=area_;a.life[0]=c.life[0];a.life[1]=c.life[1];a.amount=c.amount;
            out_.actions.push_back(a);expects_.push_back({id,c.hash,false,porter_,now_,c.amount});en.createdAt=now_;}
#endif
        else if(c.where=="porter"&&c.holder==me_){
            Action a;a.kind=Action::AddToPorter;a.id=id;a.hash=c.hash;a.item=c.item;a.life[0]=c.life[0];a.life[1]=c.life[1];
            a.amount=c.amount;
            out_.actions.push_back(a);expects_.push_back({id,c.hash,true,{},now_,c.amount});en.createdAt=now_;}}
    std::sort(creates.begin(),creates.end());
    for(size_t i=0;i<creates.size()&&i<cfg_.makesPerTick;++i){
        Entry& en=cases_[creates[i].second];const Case& c=en.c;
        Action a;a.kind=Action::Create;a.id=c.id;a.hash=c.hash;a.item=c.item;a.at=c.at;a.yaw=c.yaw;a.area=c.area;a.life[0]=c.life[0];a.life[1]=c.life[1];
        const auto* locker=c.where=="shelf"?lockerFor(c):nullptr;if(locker){a.at=locker->at;a.area=0;a.post=locker->carrier;}
        a.amount=c.amount;if(c.where=="post")a.post=c.carrier;   // made where the post stands; the runtime puts it in the post when it can
        if(c.unit>=0){a.mission=c.mission;a.unit=c.unit;a.type=c.type;a.flags=c.flags;}
        out_.actions.push_back(a);expects_.push_back({c.id,c.hash,false,a.at,now_,c.amount,c.where=="post"||locker});en.createdAt=now_;}
}

// A stolen case its MULE keeps too long goes home to the camp's post: only the game that runs that MULE does it, with no porter
// near the MULE (one may still knock it down and take the case back), to the MULE post nearest the MULE. Whatever this game holds of
// it (on the MULE, on its truck) goes once the server says `post`; every game near the post then shows it there (convergeCases).
void Core::home(){
#ifndef MUTANT_CASELEDGER_HOME_NEVER
    for(auto& [id,en]:cases_){
        const Case& c=en.c;
        if(c.where!="mule"||en.opTag||!en.muleSince||now_<en.retryAt||now_<en.homeAt)continue;
#ifndef MUTANT_CASELEDGER_HOME_AT_ONCE
        if(now_-en.muleSince<cfg_.homeAfterMs)continue;
#endif
        const Tick::MuleAt* m=nullptr;for(auto& x:mulesRun_)if(x.uuid==c.holder)m=&x;
        // This game's record of it is on that MULE or on the MULEs' truck: its own MULE took it.
        bool holds=false;const Local* held=nullptr;
        if(en.slot){auto l=locals_.find(en.slot);holds=l!=locals_.end()&&l->second.id==id&&!l->second.dead&&(l->second.where==OnMule||(l->second.where==OnVehicle&&l->second.muleTruck));if(holds)held=&l->second;}
        const bool onTruck=held&&held->where==OnVehicle;
#ifndef MUTANT_CASELEDGER_HOME_TRUCK_NEEDS_MULE
        // On the truck in this game, the custodian's: the MULE may have got off, be down or out of this game's list (live mci3: it
        // fought the porter 40 m off for 15 minutes); the truck still has it.
        if(!m&&!(onTruck&&c.custodian==me_))continue;
#else
        if(!m)continue;
#endif
#ifndef MUTANT_CASELEDGER_HOME_HOLDER_NOT_FIRST
        // A MULE nobody claimed runs in every game near it, and the MULE as it runs in another game never had the case: a game that
        // holds it goes first, any other only after twice the time (live mcr2: both games sent it home, to two posts; one was refused).
        if(m&&!m->claimed&&!holds&&now_-en.muleSince<2*cfg_.homeAfterMs)continue;
#endif
        // No porter where the case is: by the MULE that carries it (he may knock it down and take it back), or at the truck it lies on
        // (he may take it off); a fight with the MULE away from its truck keeps nothing there (live mci3: the MULE fought the porter at
        // his standoff, the truck stood parked 41 m from him, and the case never went home).
#ifndef MUTANT_CASELEDGER_HOME_TRUCK_BY_MULE
        const auto& where=onTruck?held->position:m->at;const double reach=onTruck?cfg_.truckClear:cfg_.homeClear;
#else
        const auto& where=m?m->at:held->position;const double reach=cfg_.homeClear;
#endif
        bool clear=!porterKnown_||dist(porter_,where)>reach;
#ifndef MUTANT_CASELEDGER_HOME_IN_A_FIGHT
        for(auto& o:others_)if(dist(o,where)<=reach)clear=false;
#endif
#ifndef MUTANT_CASELEDGER_HOME_EVERY_RUNNER
        // Of the games that do not hold it, the one whose porter is nearest the MULE takes it home (the server may refuse the others
        // as too far).
        if(m&&!m->claimed&&!holds&&porterKnown_)for(auto& o:others_)if(dist(o,m->at)<dist(porter_,m->at))clear=false;
#endif
        if(!clear)continue;
        // The post nearest where the server has the case (the MULE or its truck as last reported): the server takes a home within 250 m
        // of that place, not of the MULE's place in this game (live mcr2: a post near this game's MULE, 250 m off the truck: refused).
        const Tick::PostAt* p=nullptr;double best=cfg_.homeRange;
#ifndef MUTANT_CASELEDGER_HOME_FROM_MULE
        const auto& from=c.at;
#else
        const auto& from=m?m->at:held->position;
#endif
        for(auto& x:posts_){const double d=dist(x.at,from);if(d<=best){best=d;p=&x;}}
        if(!p){if(logTold_.insert("nohome"+id).second)out_.log.push_back("case "+id+": its MULE has kept it "+std::to_string((now_-en.muleSince)/1000)+" s but no MULE post stands within "+std::to_string(int(cfg_.homeRange))+" m of where it is here");continue;}
        Request q=base(Op::Put,en);q.where="post";q.carrier=p->carrier;q.at=p->at;q.area=area_;
        en.opTag=send(q,Pending{});en.retryAt=now_+5*cfg_.retryMs;en.homeAt=now_+cfg_.homeRetryMs;
        if(en.slot){auto l=locals_.find(en.slot);if(l!=locals_.end()&&l->second.id==id)l->second.homed=true;}
        out_.log.push_back("case "+id+": its MULE kept it "+std::to_string((now_-en.muleSince)/1000)+" s; taken home to "+p->carrier+" ("+std::to_string(int(best))+" m from where the MULE has it"+(onTruck?", on this game's MULE truck":holds?", on this game's MULE":"")+")");}
#endif
}

// A job's crate on a MULE that is no longer there. The group it belonged to was beaten in another game, and this game took its own
// copy of the group away with what it carried (live ps44: two of three crates gone for good, the job never to be finished). The
// server still has the crate on the MULE: its custodian says it lies where the MULE was last, and every game in the run makes it
// there. (A custodian who leaves the run or is not heard of leaves it there too: world/cases.h `lay`.)
void Core::strays(){
#ifndef MUTANT_CASELEDGER_STRAY_CRATE_GONE
    for(auto& [id,en]:cases_){
        const Case& c=en.c;
        bool there=c.where!="mule"||!c.job||otherRun(c)||en.slot||c.custodian!=me_;
#ifndef MUTANT_CASELEDGER_STRAY_MULE_STILL_THERE
        for(auto& x:mulesRun_)if(x.uuid==c.holder)there=true;
#endif
        if(there){en.strayAt=0;continue;}
        if(!en.strayAt)en.strayAt=now_;
#ifndef MUTANT_CASELEDGER_STRAY_AT_ONCE
        if(now_-en.strayAt<cfg_.strayAfterMs)continue;
#endif
        if(en.opTag||now_<en.retryAt)continue;
        Request q=base(Op::Put,en);q.where="ground";q.at=c.at;q.area=c.area;
        en.opTag=send(q,Pending{});en.retryAt=now_+5*cfg_.retryMs;
        out_.log.push_back("case "+id+": its MULE is gone from this game; the job's crate lies where it was");}
#endif
}

// The rules for a unit of an order that need this game's rows: a row handed in here delivers the unit, a unit the group delivered
// is shown at this game's destination as its arrived copy (never reported to the ledger). When the order completes here, the
// arrived copies go too: they are this game's own paperwork, removed through the ledger's own delete once completion is proven.
void Core::storyUnits(){
#ifndef MUTANT_CASELEDGER_COMPLETED_ARRIVED_KEPT
    // An order this game completed is done with the copies the ledger shows for it: an arrived copy matchUnit marked
    // (Local::arrived) or a copy the ledger made itself (Local::mirror, mapped from its own make). They go through the
    // ledger's own delete (Action::Delete -> the game's delete of that record index), only after Tick::completed proves
    // the order completed. The game's own pieces (neither flag) and any copy of an abandoned order are never touched.
    for(auto& [slot,l]:locals_)
        if(!l.dead&&(l.arrived||l.mirror)&&completed_.count(l.mission)){
            const std::string key="completed."+std::to_string(l.mission)+"."+std::to_string(l.unit);
            if(logTold_.insert(key).second)out_.log.push_back("order "+std::to_string(l.mission)+" completed: "+(l.arrived?"arrived copy":"ledger copy")+" of unit "+std::to_string(l.unit)+" removed");
            deleteLocal(slot,l);}
#endif
    for(auto& [id,en]:cases_){
        const Case& c=en.c;
        if(c.unit<0||en.opTag)continue;
        auto m=missions_.find(c.mission);
        if(m==missions_.end()){
            // The order was completed here: the last hand-in ends it before its row is read delivered. A unit the ledger still has
            // on this porter went in with it (live: the order left the orders under way in the same look as its last record).
#ifndef MUTANT_CASELEDGER_COMPLETED_UNDELIVERED
            if(completed_.count(c.mission)&&c.where=="porter"&&c.holder==me_&&now_>=en.retryAt){Request q=base(Op::Deliver,en);en.opTag=send(q,Pending{});
                out_.log.push_back("unit "+id+" delivered because its order "+std::to_string(c.mission)+" completed here while the case was still on this porter");}
#endif
            continue;}
        if(m->second.delivered.count(uint8_t(c.unit))){
            if(now_<en.retryAt)continue;
            if(c.where=="porter"&&c.holder==me_){Request q=base(Op::Deliver,en);en.opTag=send(q,Pending{});}
            else if(c.where=="ground"&&porterKnown_&&dist(c.at,porter_)<=cfg_.takeStagedRange){   // staged by the terminal like a put-down
                Request q=base(Op::Take,en);en.opTag=send(q,Pending{});}
            continue;}
        // Why the arrived copy of a delivered unit is not made, said once per unit and reason (it is expected while the order is under way here).
        auto skip=[&](const char* kind,const std::string& why){if(c.where=="delivered"&&logTold_.insert(id+kind).second)out_.log.push_back("unit "+id+" arrived copy not made: "+why);};
        if(c.where!="delivered")continue;
        if(!m->second.hasDestination){skip("dest","this game has no destination for order "+std::to_string(c.mission)+" yet");continue;}
        if(!porterKnown_){skip("porter","the porter's place is not known");continue;}
        if(dist(porter_,m->second.destination)>cfg_.arriveRange){skip("far","the porter is "+std::to_string(int(dist(porter_,m->second.destination)))+" m from the destination (made within "+std::to_string(int(cfg_.arriveRange))+" m)");continue;}
        bool has=false;for(auto& [slot,l]:locals_)if(!l.dead&&l.arrived&&l.mission==c.mission&&l.unit==c.unit)has=true;
        if(has)continue;   // this game already shows its copy: nothing to explain
        if(en.arriveAt&&now_-en.arriveAt<cfg_.createCooldownMs){skip("cool","one was made "+std::to_string(now_-en.arriveAt)+" ms ago (cooldown "+std::to_string(cfg_.createCooldownMs)+" ms)");continue;}
        Action a;a.kind=Action::Arrive;a.id=c.id;a.hash=c.hash;a.item=c.item;a.area=area_;a.life[0]=c.life[0];a.life[1]=c.life[1];a.amount=c.amount;
        a.mission=c.mission;a.unit=c.unit;a.type=c.type;a.flags=c.flags;
        // The cases lie around the goal, each unit in its own place (spread around it). The game's floor decides where exactly.
        const double angle=c.unit*2.399963229728653,radius=0.5+double(c.unit%3)*0.45;
        a.goal=a.at=m->second.destination;a.at[0]+=std::cos(angle)*radius;a.at[2]+=std::sin(angle)*radius;
        out_.actions.push_back(a);en.arriveAt=now_;}
}

void Core::lifeBatch(){
    Request q;q.op=Op::Life;
    for(auto& [slot,l]:locals_){
        if(l.dead||l.id.empty()||((!cfg_.worldCargo||!worldOn_)&&worldKindId(l.id)))continue;
        auto e=cases_.find(l.id);if(e==cases_.end())continue;Entry& en=e->second;
        if(l.where==InWorld&&en.c.where=="ground"){
            // A case on the ground that is worn down here, its container (the first value) or what is in it (the second): anyone near it
            // may report what is lower. Same range and area as the reserve on approach.
            if(!cfg_.setLife||!porterKnown_||dist(l.position,porter_)>cfg_.lifeRange||(en.c.area&&en.c.area!=area_))continue;
            float low[2];bool worn=false;for(int k=0;k<2;++k){const bool less=l.life[k]<en.c.life[k]-cfg_.lifeDelta;worn|=less;low[k]=less?l.life[k]:en.c.life[k];}
#ifdef MUTANT_CASELEDGER_CONTENTS_MADE_WHOLE
            worn=l.life[0]<en.c.life[0]-cfg_.lifeDelta;   // the mutant: what is in it is as good as new again on the ground
#endif
            if(!l.lifeSynced||!worn)continue;
#ifndef MUTANT_CASELEDGER_LIFE_ZERO_REPORTED
            // A copy that reads zero condition is not worn, it is what the game does to it (live 2026-12-04: a created copy of a generated
            // item went to 0 and the ledger followed it down, then every game wrote 0): a case that is really used up is reported gone.
            if((l.life[0]<=0&&en.c.life[0]>0)||(l.life[1]<=0&&en.c.life[1]>0))continue;
#endif
            if(en.lifeAt&&now_-en.lifeAt<cfg_.lifeEveryMs)continue;
            LifeOf lo;lo.id=en.c.id;lo.life[0]=low[0];lo.life[1]=low[1];lo.amount=en.c.amount;q.lives.push_back(lo);
            en.lifeAt=now_;en.c.life[0]=low[0];en.c.life[1]=low[1];continue;}
        if(l.where!=OnPorter)continue;
        if(en.c.where!="porter"||en.c.holder!=me_)continue;
        if(std::fabs(l.life[0]-en.c.life[0])<=cfg_.lifeDelta&&std::fabs(l.life[1]-en.c.life[1])<=cfg_.lifeDelta&&l.amount==en.c.amount)continue;
        if(en.lifeAt&&now_-en.lifeAt<cfg_.lifeEveryMs)continue;
        LifeOf lo;lo.id=en.c.id;lo.life[0]=l.life[0];lo.life[1]=l.life[1];lo.amount=l.amount;q.lives.push_back(lo);
        en.lifeAt=now_;en.c.life[0]=l.life[0];en.c.life[1]=l.life[1];en.c.amount=l.amount;}
    if(!q.lives.empty())send(q,Pending{});
}

Output Core::tick(const Tick& in){
    now_=in.now;
#ifndef MUTANT_CASELEDGER_ACCOUNT_LATE
    if(!in.account.empty())   // an account learned from an answer stays until the runtime has one
#endif
    me_=in.account;
    area_=in.area;menu_=in.menu;porter_=in.porter;porterKnown_=in.porterKnown;missions_=in.missions;completed_=in.completed;
    mulesRun_=in.mules;posts_=in.posts;if(!in.lockers.empty())lockers_=in.lockers;others_=in.others;run_=in.run;start_=in.start;turn_=in.turn;crates_=in.crates;coming_=in.coming;
    const auto& rs=in.records;
    expects_.erase(std::remove_if(expects_.begin(),expects_.end(),[&](const Expect& x){return now_-x.issued>cfg_.expectForMs;}),expects_.end());
    std::vector<uint64_t> cur;for(auto& r:rs)cur.push_back(r.slot);std::sort(cur.begin(),cur.end());
    // A load changes most records' slot handles at once: what was mapped is gone, and the ledger is asked again.
    bool load=false;
    if(primed_){
        size_t fresh=0,gone=0;
        for(auto& r:rs){
            auto l=locals_.find(r.slot);if(l!=locals_.end()&&l->second.hash==r.hash)continue;
            bool expected=false;for(auto& x:expects_)if(x.hash==r.hash)expected=true;
            if(!expected)++fresh;}
        for(auto s:prevSlots_)if(!std::binary_search(cur.begin(),cur.end(),s))++gone;
        bool bigBefore=prevSlots_.size()>=4;
        load=rs.size()>=4&&fresh*2>rs.size()&&((bigBefore&&gone*2>prevSlots_.size())||(!bigBefore&&fresh==rs.size()));
#ifndef MUTANT_CASELEDGER_WORLD_LOAD_MISSED
        // Continue from the title screen loads the same save in the same order: every handle comes back the same (live
        // 2026-12-03), so only the new porter entity tells it was a load.
        if(in.world&&world_&&in.world!=world_)load=true;
#endif
#ifndef MUTANT_CASELEDGER_LOAD_SCREEN_MISSED
        // Loading the same save twice in a row (a reload after a death) gives the same handles and the same porter entity:
        // only the game's own loading screen tells (live 2026-12-05).
        if(in.loads!=loads_)load=true;
#endif
    }
    loads_=in.loads;
    if(in.world)world_=in.world;
    if(load){
        out_.log.push_back("a load was detected ("+std::to_string(rs.size())+" records, another world or most with new handles): mappings dropped, hello follows");
        question_=Question{};askSlots_.clear();answerWanted_.clear();answerInFlight_=false;   // a reload asks again (the server keeps the question) and repeats nothing
        locals_.clear();for(auto& [id,e]:cases_){e.slot=0;e.seen=false;e.opTag=0;e.reserveTag=0;e.reserved=false;e.createdAt=0;e.movedAt=0;e.givenAt=0;}
        expects_.clear();pending_.clear();out_.actions.clear();told_.clear();logTold_.clear();}
    bool start=!primed_||load;
    if(start){helloPending_=true;helloSent_=false;helloAt_=0;}
    // The records: new ones (a mirror made for the ledger is recognised), changed ones, and the ones that vanished.
    for(auto& r:rs){
        uint8_t loc=placeOf(r);
        auto it=locals_.find(r.slot);
        if(it!=locals_.end()&&it->second.hash!=r.hash){vanished(it->first,it->second);locals_.erase(it);it=locals_.end();}
        if(it==locals_.end()){
            Local l;l.index=r.index;l.hash=r.hash;l.where=loc;if(loc==OnMule)l.muleAt=now_;l.carrier=r.carrier;l.carrierId=r.carrierId;l.storage=storageOf(r);l.body=r.carrier==worldpost::CarrierSam?r.postSlot:uint8_t(0);if(!r.mule.empty()){l.mule=r.mule;l.muleAuthority=r.muleAuthority;}l.kind=cargo::kind(r);l.position=r.position;l.mission=r.mission;l.item=r.item;
            l.life[0]=r.life[0];l.life[1]=r.life[1];l.amount=r.amount;l.fresh=!start;l.since=l.stillSince=now_;
            l.unit=r.unit;l.type=r.type;l.story=storyCase(r);
            if(cfg_.worldCargo&&worldOn_&&!l.story)l.genId=worldId(r);
            l.world=!l.story&&!generatedId(r).empty();
            if(l.story)l.flags=orderload::FlagStory|((r.flags2&2)?orderload::FlagResourceA:0)|((r.flags2&(1u<<12))?orderload::FlagResourceB:0);
            if(loc==OnPorter){l.lifeSynced=true;l.heldAt=now_;l.carriedAt=r.position;l.stagedPorter=porter_;}
            auto& ref=locals_.emplace(r.slot,l).first->second;
            claimExpect(r.slot,ref,r);
            continue;}
        Local& l=it->second;uint8_t was=l.where;
        if(loc==OnPorter&&r.carrier==cargo::CarrierGround){
#ifndef MUTANT_CASELEDGER_MENU_ADOPTED_DROPPED
            if((was==OnPorter&&l.carrier==cargo::CarrierPlayer)||was==OnVehicle||was==OnCart)l.menuDownAt=now_;
#else
            if(!l.menuDownAt)l.menuDownAt=now_;
#endif
        }else{l.menuDownAt=0;if(loc!=InWorld)l.menuPut=false;}
        l.index=r.index;l.where=loc;l.carrier=r.carrier;l.carrierId=r.carrierId;l.storage=storageOf(r);l.body=r.carrier==worldpost::CarrierSam?r.postSlot:uint8_t(0);if(!r.mule.empty()){l.mule=r.mule;l.muleAuthority=r.muleAuthority;}l.kind=cargo::kind(r);l.mission=r.mission;l.item=r.item;l.life[0]=r.life[0];l.life[1]=r.life[1];l.amount=r.amount;
        // The MULEs' truck is a vehicle the record went onto straight from a MULE (live mcr2, mcs1: MULE, then carrier 3 id 131081);
        // a vehicle it reached any other way (his own truck after he took it back) is a porter's.
#ifndef MUTANT_CASELEDGER_MULE_TRUCK_ANY_VEHICLE
        if(loc!=OnVehicle)l.muleTruck=false;else if(was!=OnVehicle)l.muleTruck=was==OnMule;
#else
        l.muleTruck=loc==OnVehicle;
#endif
        if(loc==OnMule&&!l.muleAt)l.muleAt=now_;else if(loc!=OnMule&&!l.muleTruck)l.muleAt=0;
        l.unit=r.unit;l.type=r.type;l.story=storyCase(r);
        if(!l.story&&!generatedId(r).empty())l.world=true;   // kept when the game unlinks it on pick-up
        if(cfg_.worldCargo&&worldOn_&&!l.story&&l.genId.empty()&&l.id.empty())l.genId=worldId(r);   // named when the generator's history or the MULE's round shows it (the game may unlink it later)
        if(l.story)l.flags=orderload::FlagStory|((r.flags2&2)?orderload::FlagResourceA:0)|((r.flags2&(1u<<12))?orderload::FlagResourceB:0);
        if(dist(l.position,r.position)>cfg_.still){l.position=r.position;l.stillSince=now_;}
        if(loc==OnPorter){
            l.heldAt=now_;l.lifeSynced=true;
            if(was!=OnPorter){l.carriedAt=r.position;l.stagedPath=0;l.stagedPorter=porter_;l.putDown=false;if(l.id.empty())l.announced=false;}
            else if(porterKnown_){l.stagedPath+=dist(porter_,l.stagedPorter);l.stagedPorter=porter_;}}
        else if(was==OnPorter&&loc==InWorld){l.downAt=now_;l.putDown=true;l.stagedPath=0;}
    }
#ifndef MUTANT_CASELEDGER_MAP_TAG
    if(cfg_.worldCargo&&worldOn_)for(const auto& r:rs){auto it=locals_.find(r.slot);if(it==locals_.end()||it->second.dead)continue;
        worldcargo::Guid g{};if(worldcargo::guid(it->second.id,g)&&r.origin!=g){Action a;a.kind=Action::Tag;a.id=it->second.id;a.index=r.index;a.slot=r.slot;out_.actions.push_back(a);}}
#endif
    for(auto it=locals_.begin();it!=locals_.end();){
        if(std::binary_search(cur.begin(),cur.end(),it->first)){++it;continue;}
        vanished(it->first,it->second);it=locals_.erase(it);}
    prevSlots_=cur;primed_=true;
    if(!confirmBatch_.empty()&&!confirmSent_&&now_>=confirmAt_){Request q;q.op=Op::Confirm;q.id=confirmBatch_;Pending p;p.op=Op::Confirm;send(q,p);confirmSent_=true;}
    if(!helloPending_&&on_)for(auto& a:std::exchange(asked_,{})){Request q;q.op=a.aside?Op::Aside:Op::Restore;q.id=a.batch;q.items=a.items;q.ids=a.ids;Pending p;p.op=q.op;p.asked=std::move(a);send(q,p);}
    if(restoreWanted_&&!helloPending_&&on_){restoreWanted_=false;Request q;q.op=Op::Restore;Pending p;p.op=Op::Restore;send(q,p);}
    // The question's time is over without an answer: nobody could be asked; the server's fallback decides.
#ifndef MUTANT_CASELEDGER_ASK_TIMEOUT_NONE
    if(question_.active&&answerWanted_.empty()&&now_>=question_.deadline+AskGraceMs)answerWanted_="timeout";
#endif
    if(question_.active&&!answerWanted_.empty()&&!answerInFlight_&&!helloPending_&&now_>=answerAt_){sendHello(rs,answerWanted_);answerInFlight_=true;}
    if(helloPending_){
        if(!helloSent_&&(!helloAt_||now_-helloAt_>=cfg_.retryMs))sendHello(rs);
        // nothing else until the answer is applied
    }else if(on_){
        for(auto& [slot,l]:locals_)if(!l.dead&&l.id.empty())matchUnit(slot,l);
        for(auto& [slot,l]:locals_)if(!l.dead&&l.id.empty())matchGenerated(slot,l);
#ifndef MUTANT_CASELEDGER_ASK_REPORTS
        for(auto& [slot,l]:locals_)if(!l.dead&&l.id.empty()&&!askSlots_.count(slot))matchLedger(slot,l);
        for(auto& [slot,l]:locals_)if(!askSlots_.count(slot))convergeLocal(slot,l);
#else
        for(auto& [slot,l]:locals_)if(!l.dead&&l.id.empty())matchLedger(slot,l);
        for(auto& [slot,l]:locals_)convergeLocal(slot,l);
#endif
        home();
        strays();
        convergeCases();
        storyUnits();
        lifeBatch();}
    Output o;o.requests.swap(out_.requests);o.actions.swap(out_.actions);o.notices.swap(out_.notices);o.log.swap(out_.log);
    return o;
}
}
