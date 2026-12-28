#include "world.h"
#include "voidouts.h"
#include "idtag.h"
#include "../common/characters.h"
#include "../common/hash.h"
#include "../common/random.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
namespace world {
namespace {
using json::Value;
Reply ok(const Value& v){return Reply{200,v.dump()};}
// The answer of findQpidObjects and getQpidObjects alike: the game reads both as OTGCFindQpidObjectsResponse, one set
// `n` with roads `ro`, missions `m` and the object lists `oa` (the objects), `ob`, `od`, `oe`, `op`.
Reply qpidAnswer(Value objects,Value roads=Value::array()){
    Value set=Value::object();set.set("ro",std::move(roads));set.set("m",Value::array());set.set("oa",std::move(objects));
    for(const char* k:{"ob","od","oe","op"})set.set(k,Value::array());
    Value out=Value::object();out.set("n",set);return ok(out);}
// The ids a call asks about: each string once, in the order asked, at most `most` of them (the rest are not answered).
std::vector<std::string> askedIds(const Value& list,size_t most){
    std::vector<std::string> out;std::set<std::string> seen;
    for(auto& v:list.items()){
#ifndef MUTANT_WORLD_IDS_UNCAPPED
        if(out.size()>=most)break;
        if(!v.isString()||!seen.insert(v.string()).second)continue;
#endif
        out.push_back(v.string());}
    return out;}
Reply refuse(int status,const char* code,const std::string& message){
    Value e=Value::object();e.set("status",std::to_string(status));e.set("code",status);e.set("message",message+" ("+code+")");return Reply{status,e.dump()};}
// Session tokens, sign-in tickets and relay tokens are secrets: each is drawn from the system's generator, never from a
// generator whose state its earlier outputs give away.
std::string defaultToken(){return common::randomHex(64);}
// The same time for any two texts of at most `most` bytes: no early exit on the first byte that differs.
bool sameText(const std::string& a,const std::string& b,size_t most){
    unsigned char diff=a.size()>most||b.size()>most?1:0;
    for(size_t i=0;i<most;++i)diff|=static_cast<unsigned char>((i<a.size()?a[i]:0)^(i<b.size()?b[i]:0));
    return diff==0;}
bool passText(const std::string& t){
    if(t.empty()||t.size()>PassBytes)return false;
    for(char c:t)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')))return false;
    return true;}
using common::randomHex;   // the public server id and epoch: the system's generator too
using common::Digits62;
const char* DocumentKind="coop-world-objects";
[[noreturn]] void bad(const std::string& why){throw std::runtime_error(why);}
bool lettersAndDigits(const std::string& s,size_t least,size_t most,const char* also=""){
    if(s.size()<least||s.size()>most)return false;
    for(char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||(c&&std::strchr(also,c))))return false;
    return true;}
std::string trim(const std::string& s){size_t b=0,e=s.size();while(b<e&&(s[b]==' '||s[b]=='\t'))++b;while(e>b&&(s[e-1]==' '||s[e-1]=='\t'))--e;return s.substr(b,e-b);}
std::vector<std::string> split(const std::string& s,char by){std::vector<std::string> out;size_t at=0;while(true){size_t end=s.find(by,at);if(end==std::string::npos){out.push_back(trim(s.substr(at)));return out;}out.push_back(trim(s.substr(at,end-at)));at=end+1;}}
// The kinds whose letter is known (mod/game_offsets.md, "Online protocol"); any other kind is named by its letter.
const std::pair<const char*,char> TypeNames[]={{"post",'p'},{"charger",'c'},{"safehouse",'s'},{"watchtower",'w'},{"bridge",'b'},{"shelter",'n'},{"rope",'r'},
    {"ladder",'l'},{"bike",'v'},{"cairn",'e'},{"road",'o'},{"mushroom",'x'},{"chiralbridge",'g'},{"jumpstand",'j'},{"sign",'t'},{"zipline",'z'},{"catapult",'a'}};
bool oneOf(const std::string& s,std::initializer_list<const char*> allowed){for(auto a:allowed)if(s==a)return true;return false;}
// An account key as the API takes it (api.h accountKeyText): 1..MaxKeyBytes letters, digits, '_', '-', '.'.
bool keyText(const std::string& k){
    if(k.empty()||k.size()>MaxKeyBytes)return false;
    for(char c:k)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;
    return true;}
bool wholeNumber(const std::string& s,int64_t& out){
    if(s.empty()||s.size()>18)return false;
    size_t i=s[0]=='-'?1:0;
    if(i==s.size())return false;
    for(size_t k=i;k<s.size();++k)if(s[k]<'0'||s[k]>'9')return false;
    out=std::stoll(s);return true;}
// An object id of the game's own shape for a type letter: the letter and 12 letters or digits (what the game reads the
// kind from, and the ids this server makes).
}
bool gameIdText(const std::string& id,const std::string& type){
    if(id.size()!=13||type.size()!=1||id[0]!=type[0])return false;
    for(size_t i=1;i<id.size();++i)if(!id[i]||!std::strchr(Digits62,id[i]))return false;
    return true;}
namespace {
Value triple(const Value& post,const char* a,const char* b,const char* c){Value v=Value::array();v.push(post.get(a).integer());v.push(post.get(b).integer());v.push(post.get(c).integer());return v;}
// UTF-8: how many bytes the character that starts with `c` has (a byte that starts none counts as one), and how many
// characters a text has.
size_t charBytes(unsigned char c){return c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:(c>>3)==30?4:1;}
size_t chars(const std::string& s){size_t n=0;for(unsigned char c:s)if((c>>6)!=2)++n;return n;}
// Well-formed UTF-8 without control characters (the copy here let overlong forms and encoded surrogates through).
bool utf8Text(const std::string& s){return unicode::validText(s);}
}
int64_t supplyParty(const std::string& id){return 1+common::key52(id,0x5199ull);}
bool serverNameText(const std::string& s){
    return !s.empty()&&s.front()!=' '&&s.back()!=' '&&s.size()<=MaxHomeBytes&&utf8Text(s)&&chars(s)<=MaxHomeChars;}
std::string cutText(const std::string& s,size_t most,size_t bytes){
    std::string out;size_t n=0;
    for(size_t i=0;i<s.size();){
        size_t len=1,want=charBytes(static_cast<unsigned char>(s[i]));
        while(len<want&&i+len<s.size()&&(static_cast<unsigned char>(s[i+len])>>6)==2)++len;
        if(n+1>most||out.size()+len>bytes)break;
        out.append(s,i,len);++n;i+=len;}
    while(!out.empty()&&out.back()==' ')out.pop_back();
    return out;
}
std::string builderLabel(const std::string& name,const std::string& home){
    const std::string h=cutText(home,MaxHomeChars,MaxHomeBytes),dot=" \xC2\xB7 ";   // " · "
    if(h.empty())return name;
#ifndef MUTANT_LOOKUP_CUT
    // The name part is cut, never the server's: a long name still says where its builder is from.
    std::string n=cutText(name,MaxLabelChars-3-chars(h),MaxLabelBytes-dot.size()-h.size());
    if(n.empty())n="Porter";
    return n+dot+h;
#else
    return cutText((name.empty()?std::string("Porter"):name)+dot+h,MaxLabelChars,MaxLabelBytes);
#endif
}
std::string heldText(const std::string& why){
    return why=="build"?"nobody builds on this server":why=="member"?"only members build on this server":why=="limit"?"this server's limit of objects per player":why;}
std::string typeName(const std::string& letter){for(auto& n:TypeNames)if(letter.size()==1&&letter[0]==n.second)return n.first;return letter;}
std::string unwrap(const std::string& body){
    const std::string head="{\"data\":\"",tail="\"}";
    if(body.size()>=head.size()+tail.size()&&body.compare(0,head.size(),head)==0&&body.compare(body.size()-tail.size(),tail.size(),tail)==0)
        return body.substr(head.size(),body.size()-head.size()-tail.size());
    return body;
}
std::string playerId(const std::string& key){
    const char* digits=common::Digits62;
    std::string id="zygo_";
    for(uint64_t part=0;id.size()<32;++part){uint64_t h=common::fnv1a64Seeded(key,part*0x9e3779b97f4a7c15ull);for(int i=0;i<9&&id.size()<32;++i){id+=digits[h%62];h/=62;}}
    return id;
}
std::string collectionBuilderId(const std::string& importer){return playerId(importer+"/collection");}
World::World(std::function<std::string()> randomToken):random_(randomToken?std::move(randomToken):defaultToken),serverId_(randomHex(16)),epoch_(randomHex(8)){}
const World::Player* World::playerById(const std::string& id) const {
    if(byIdSize_!=players_.size()){byId_.clear();for(auto& p:players_)byId_.emplace(p.second.id,p.first);byIdSize_=players_.size();}
    auto i=byId_.find(id);if(i==byId_.end())return nullptr;
    auto p=players_.find(i->second);return p!=players_.end()&&p->second.id==id?&p->second:nullptr;}
void World::pruneStamps(){
    if(byStamp_.size()<=2*objects_.size()+1024)return;
    byStamp_.clear();for(auto& o:objects_)if(o.second.stamp)byStamp_[o.second.stamp]=o.first;}
// Who the games are told built an object (../docs/COLLECTIONS.md, "Who the games are told built it"): its builder, but
// for a structure imported from a collection its importer's collection builder. The importer's own game sets an object
// whose builder is its own player and that its save lacks to Fail and never builds it; told another builder, it builds
// it with the other players' structures. On the server the object stays the importer's (`creator`).
std::string World::shownCreator(const Object& o) const {
#ifndef MUTANT_COLLECTION_CREATOR_SELF
    if(!o.collection.empty()&&o.originServer.empty())return collectionBuilderId(o.creator);
#endif
    return o.creator;}
// A friend's objects come first where the policy orders by likes (curate): his friends by their player ids.
std::set<std::string> World::friendsOf(const std::string& player) const {
    std::set<std::string> out;
#ifndef MUTANT_CURATE_FRIENDS_NONE
    if(auto* p=playerById(player))for(auto& f:p->friends)out.insert(playerId(f));
#else
    (void)player;
#endif
    return out;}
// Strand contracts (README "Strand contracts"): the builders whose objects, locker cases and lost cargo come first for
// this player, while the rule is on: his contracts, and the players of this world his game names in findQpidObjects `u`.
std::set<std::string> World::preferred(const Player& me,const Value& users) const {
    std::set<std::string> out;
#ifndef MUTANT_CONTRACTS_RULE
    if(policy_.contracts!="on")return out;
#endif
    out=contracts_.ids(me.id);
#ifndef MUTANT_CONTRACTS_USERS
    size_t n=0;
    for(auto& u:users.items()){if(++n>contracts::Batch)break;if(u.isString()&&u.string()!=me.id&&playerById(u.string()))out.insert(u.string());}
#else
    (void)users;
#endif
    return out;}
// getRelationships {"uid"}: his contracts (`strand`) and the players he met (`history`: whose likes he had or who had
// his, the latest first), each {"uid","t"} with t the server's seconds. Only his own: a uid naming another player of
// this world is answered with empty lists; none, or one in a form not known here, is taken as his.
Reply World::relationships(const Player& me,const Value& in) const {
    const std::string uid=in.get("uid").string();
    Value strand=Value::array(),history=Value::array(),out=Value::object();
    const Player* whose=&me;
    if(!uid.empty()&&uid!=me.id&&uid!=me.key){
        const Player* named=playerById(uid);
        if(!named)if(auto k=players_.find(uid);k!=players_.end())named=&k->second;
#ifndef MUTANT_CONTRACTS_OTHERS_LIST
        if(named){out.set("strand",strand);out.set("history",history);return ok(out);}
#else
        if(named)whose=named;
#endif
    }
    for(auto& e:contracts_.of(whose->id)){Value v=Value::object();v.set("uid",e.id);v.set("t",e.since);strand.push(v);}
    std::map<std::string,int64_t> met;
    for(auto& l:likes_){
        const std::string other=l.to==whose->id?l.from:l.from==whose->id?l.to:std::string();
        if(other.empty()||other==whose->id||!playerById(other))continue;
        auto& t=met[other];t=std::max(t,l.time);}
    std::vector<std::pair<int64_t,std::string>> order;for(auto& m:met)order.emplace_back(m.second,m.first);
    std::sort(order.begin(),order.end(),[](auto& a,auto& b){return a.first!=b.first?a.first>b.first:a.second<b.second;});
    for(size_t i=0;i<order.size()&&i<contracts::History;++i){Value v=Value::object();v.set("uid",order[i].second);v.set("t",order[i].first);history.push(v);}
    out.set("strand",strand);out.set("history",history);return ok(out);}
std::string World::playerOf(const std::string& token) const {std::lock_guard<std::mutex> g(lock_);auto t=tokens_.find(token);return t==tokens_.end()?std::string():t->second;}
std::string World::requestAccount(const std::string& token,const std::string& kind,int64_t now) const {
#ifdef MUTANT_PLAYER_CREDENTIALS
    (void)token;(void)kind;(void)now;return {};
#else
    std::lock_guard<std::mutex> g(lock_);
    if(kind=="session"){
        auto t=tokens_.find(token);if(t==tokens_.end())return {};
        const auto* p=playerById(t->second);return p?p->key:std::string();}
    const auto& passes=kind=="ticket"?tickets_:kind=="job"?jobTokens_:kind=="dashboard"?dashboardTokens_:noticeTokens_;
    auto t=passes.find(token);if(t==passes.end())return {};
    const auto& p=t->second;
    const auto until=p.used?p.used+(kind=="dashboard"?DashboardTokenIdleSeconds:NoticeTokenIdleSeconds):p.issued+NoticeTokenUnusedSeconds;
#ifndef MUTANT_PLAYER_EXPIRED
    if(now<p.issued||(kind=="ticket"?!ticketGood(p,now):now>until))return {};
#else
    (void)now;(void)until;
#endif
    return p.account;
#endif
}
void World::admitAccount(const AccountSource& source){
    if(!accountLimits_.admit(source,policy_.newAccounts,policy_.accountWindow))throw Refused(429,"new accounts from this address have reached the window limit");
}
Reply World::signIn(const std::string& key,const std::string& displayName,const std::string& gateway,const AccountSource& source){
    std::lock_guard<std::mutex> g(lock_);
#ifndef MUTANT_IDENTITY_NAME_SIGN_IN
    // Under keys the account comes from a launcher's ticket only: not from an address anyone can write, nor from a
    // Steam ticket the server does not check.
    if(policy_.identity=="keys"){note("sign-in refused: this server takes a ticket from the launcher (identity keys)");return refuse(403,"keys","sign in through the launcher: this server knows players by their keys");}
#endif
#ifndef MUTANT_IDENTITY_KEY_NAME
    if(identity::accountIsKey(key)){note("sign-in refused: an account of a key signs in with a ticket");return refuse(403,"key-account","an account of a key signs in with a ticket from its launcher");}
#endif
    return signInLocked(key,displayName,gateway,source);
}
bool World::ticketGood(const Pass& t,int64_t now) const {
#ifndef MUTANT_TICKET_EXPIRY
    if(!t.used)return now<=t.issued+TicketUnusedSeconds;
#else
    if(!t.used)return true;
#endif
#ifndef MUTANT_TICKET_REUSE
    if(now<=t.used+TicketGraceSeconds)return true;
#ifndef MUTANT_TICKET_AGAIN
    for(const auto* passes:{&relayTokens_,&noticeTokens_})for(const auto& p:*passes)
#ifndef MUTANT_TICKET_ANYONE
        if(p.second.account==t.account)
#endif
            if(p.second.used&&now<=p.second.used+TicketTouchSeconds)return true;
#endif
    return false;
#else
    return true;
#endif
}
Reply World::signInTicket(const std::string& ticket,const std::string& displayName,const std::string& gateway,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto t=passText(ticket)?tickets_.find(ticket):tickets_.end();
#ifdef MUTANT_NOTICES_TOKEN_TICKET
    if(t==tickets_.end()&&passText(ticket))if(auto n=noticeTokens_.find(ticket);n!=noticeTokens_.end())t=tickets_.emplace(ticket,n->second).first;
#endif
    bool good=t!=tickets_.end();
    good=good&&ticketGood(t->second,now);
    if(!good){note("sign-in refused: unknown or expired ticket");return refuse(403,"ticket","the sign-in ticket is unknown or expired: start the game from the launcher again");}
    if(!t->second.used){t->second.used=now;dirty_=true;}
    // Under player keys the name comes from the player's launcher (apiTicket), never from the game: the game names
    // the player by his Steam name, which strangers on this server must not see.
#ifndef MUTANT_TICKET_STEAM_NAME
    (void)displayName;return signInLocked(t->second.account,"",gateway);
#else
    return signInLocked(t->second.account,displayName,gateway);
#endif
}
World::Player& World::playerFor(const std::string& account,const char* why,const AccountSource& source){
    auto found=players_.find(account);
#ifndef MUTANT_BAN_PASS
    if(found!=players_.end()&&found->second.banned){note(std::string(why)+" refused: "+found->second.id+" is banned");bad("this player is banned from this server");}
#endif
    if(found!=players_.end())return found->second;
    size_t room=std::min(MaxAccounts,size_t(policy_.players));
    if(players_.size()>=room){note(std::string(why)+" refused: world is full ("+std::to_string(room)+" players)");bad("this world has all its players");}
    admitAccount(source);
    Player p;p.colour=colours::assigned(players_.size());p.key=account;p.id=playerId(account);p.name="Porter";note("new player "+p.id+" ("+why+")");
    dirty_=true;++changes_;return players_.emplace(account,p).first->second;
}
// One good pass of a kind per player: a new one ends his older one, and passes that can no longer be used are dropped.
std::string World::pass(std::map<std::string,Pass>& passes,const std::string& account,uint64_t relayId,int64_t now){
    const bool ticket=&passes==&tickets_,notice=&passes==&noticeTokens_||&passes==&jobTokens_;
    for(auto it=passes.begin();it!=passes.end();){
        const Pass& p=it->second;
        bool over=ticket?!ticketGood(p,now):
                  notice?(p.used?now>p.used+NoticeTokenIdleSeconds:now>p.issued+NoticeTokenUnusedSeconds):(p.used?now>p.used+RelayTokenIdleSeconds:now>p.issued+RelayTokenUnusedSeconds);
#ifndef MUTANT_TICKET_REPLACE
        over=over||p.account==account;
#endif
        if(over)it=passes.erase(it);else ++it;}
    std::string text;
    for(int tries=0;tries<8&&(!passText(text)||passes.count(text));++tries)text=random_().substr(0,PassBytes);
    if(!passText(text)||passes.count(text))bad("no fresh ticket could be made");
    passes[text]=Pass{account,relayId,now,0};dirty_=true;return text;
}
// The launcher's name for its player (short, letters of any language): what the others see, instead of a placeholder or Steam name.
static bool playerNameText(const std::string& name){return name.size()<=MaxNameBytes&&unicode::playerText(name,MaxNameBytes);}
json::Value World::apiTicket(const std::string& account,int64_t now,const std::string& name,const AccountSource& source){
    std::lock_guard<std::mutex> g(lock_);
    if(policy_.identity!="keys")bad("this server has no player keys (identity none): its game sign-in needs no ticket");
    if(!identity::accountIsKey(account))bad("a ticket is for a player's key");
    auto& player=playerFor(account,"ticket",source);
    const bool printable=playerNameText(name);
#ifndef MUTANT_TICKET_NAME
    if(printable&&player.name!=name){player.name=name;++changes_;}
#else
    (void)printable;
#endif
    Value out=Value::object();out.set("format",1);out.set("ticket",pass(tickets_,account,0,now));out.set("expires",now+TicketUnusedSeconds);
    note("sign-in ticket for "+playerId(account));return out;
}
json::Value World::apiRelayToken(const std::string& account,uint64_t relayId,int64_t now,const AccountSource& source){
    std::lock_guard<std::mutex> g(lock_);
    if(policy_.identity!="keys")bad("this server has no player keys (identity none): its relay takes the group's key");
    if(!identity::accountIsKey(account)||!relayId)bad("a relay token is for a player's key and their relay id");
    playerFor(account,"relay token",source);
    Value out=Value::object();out.set("format",1);out.set("token",pass(relayTokens_,account,relayId,now));out.set("relay_id",int64_t(relayId));out.set("expires",now+RelayTokenUnusedSeconds);
    note("relay token for "+playerId(account));return out;
}
json::Value World::apiNoticeToken(const std::string& account,int64_t now,const std::string& colour,uint64_t relayId,const AccountSource& source,const std::string& name){
    std::lock_guard<std::mutex> g(lock_);
    if(account.empty()||account.size()>MaxKeyBytes)bad("a notice token is for a player's account");
    colours::preference(colour);   // validate before allocating an account or changing it
    Player& p=playerFor(account,"notice token",source);
#ifndef MUTANT_NOTICE_NAME
    if(playerNameText(name)&&p.name!=name){p.name=name;dirty_=true;++changes_;}   // also where there are no keys, and so no ticket with the name
#endif
    unsigned chosen=colours::selected(p.colour,colour);
    if(p.colour!=chosen||(relayId&&p.relayId!=relayId)){p.colour=chosen;if(relayId){p.relayId=relayId;
#ifndef MUTANT_WORLD_RELAY_INDEX
        byRelayStale_=true;
#endif
    }dirty_=true;}
#ifndef MUTANT_COLOURS_UNIQUE
    // A relay id names one player: the newest account to claim it takes it (identity none lets a reinstall claim its id).
    if(relayId)for(auto& other:players_)if(&other.second!=&p&&other.second.relayId==relayId){other.second.relayId=0;dirty_=true;}
#endif

    Value out=Value::object();out.set("format",1);out.set("token",pass(noticeTokens_,account,0,now));out.set("expires",now+NoticeTokenUnusedSeconds);
    note("notice token for "+p.id);return out;
}
Reply World::playerColours(const std::string& token,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
#ifndef MUTANT_COLOURS_TOKEN
    if(!chatPlayer(token,now))return noticeTokenRefused();
#else
    (void)token;
#endif
    return Reply{200,colours::roster(players_,spots_,now,MapFreshSeconds,timers().coloursWaitMs).dump()};
}
json::Value World::apiJobToken(const std::string& account,bool publish,int64_t now,const AccountSource& source){
    std::lock_guard<std::mutex> g(lock_);
    playerFor(account,"job token",source);
    const auto token=pass(jobTokens_,account,0,now);jobTokens_.at(token).publish=publish;
    Value out=Value::object();out.set("token",token);out.set("publish",publish);
    out.set("expires",now+NoticeTokenUnusedSeconds);out.set("idle_seconds",NoticeTokenIdleSeconds);return out;
}
std::string World::jobAccount(const std::string& token,bool publishing,int64_t now){
    {
    std::lock_guard<std::mutex> g(lock_);
    auto t=passText(token)?jobTokens_.find(token):jobTokens_.end();
    if(t!=jobTokens_.end()){
#ifndef MUTANT_JOB_TOKEN_EXPIRY
        if(now<t->second.issued||now>(t->second.used?t->second.used+NoticeTokenIdleSeconds:t->second.issued+NoticeTokenUnusedSeconds))return {};
#endif
#ifndef MUTANT_JOB_TOKEN_PUBLISH
        if(publishing&&!t->second.publish)return {};
#else
        (void)publishing;
#endif
        const auto p=players_.find(t->second.account);
        if(p==players_.end()||p->second.banned)return {};
        if(!t->second.used||now>=t->second.used+NoticeTokenSaveSeconds)dirty_=true;
        t->second.used=std::max(now,t->second.used);return p->first;
    }
    }
    // The job editor of the dashboard (dashboard-editor.js) publishes with the browser token of the dashboard, nothing else.
#ifndef MUTANT_JOB_DASH_ANY
    if(!publishing)return {};
#endif
    return dashboardAccount(token,now);
}
// A dashboard (browser) token as the credential of the account it was made for, while the token lives and the dashboard rule
// still lets that account in (as dashboardRead decides). Only the publishing of a job accepts it (jobAccount).
std::string World::dashboardAccount(const std::string& token,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto t=passText(token)?dashboardTokens_.find(token):dashboardTokens_.end();
    if(t==dashboardTokens_.end())return {};
#ifndef MUTANT_JOB_DASH_EXPIRED
    if(now<t->second.issued||now>(t->second.used?t->second.used+NoticeTokenIdleSeconds:t->second.issued+NoticeTokenUnusedSeconds))return {};
#endif
    const std::string account=t->second.account;
#ifndef MUTANT_JOB_DASH_OFF
    if(policy_.dashboard=="off")return {};
#endif
    const bool owner=!owner_.empty()&&account==owner_;
    auto me=players_.find(account);
#ifndef MUTANT_JOB_DASH_POLICY
    if(!owner&&(policy_.dashboard!="players"||me==players_.end()||me->second.banned))return {};
#endif
    t->second.used=std::max(now,t->second.used);
    return account;
}
std::string World::jobPlayerName(const std::string& account,const AccountSource& source){
    std::lock_guard<std::mutex> g(lock_);return playerFor(account,"jobs",source).name;
}
bool World::jobReward(const std::string& account,const std::string& once,const std::string& run,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto p=players_.find(account);if(p==players_.end()||p->second.banned)return false;
    if(!p->second.stats.once(once,1))return false;
    Like l;l.to=p->second.id;l.from=p->second.id;l.object=run;l.type="job";l.time=now;l.autoPoints=1;
    if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
    likes_.push_back(l);p->second.stats.add(stats::LikesReceived,1);dirty_=true;return true;
}
Reply World::noticeTokenRefused(){return refuse(403,"notice-token","the notice token is unknown or expired: start the game from the launcher again");}
const World::Player* World::chatPlayer(const std::string& token,int64_t now){
    auto t=passText(token)?noticeTokens_.find(token):noticeTokens_.end();
    if(t==noticeTokens_.end())return nullptr;
#ifndef MUTANT_CHAT_EXPIRY
    if(t->second.used?now>t->second.used+NoticeTokenIdleSeconds:now>t->second.issued+NoticeTokenUnusedSeconds)return nullptr;
#endif
    auto found=players_.find(t->second.account);
    if(found==players_.end()||found->second.banned)return nullptr;
    if(!t->second.used||now>=t->second.used+NoticeTokenSaveSeconds)dirty_=true;
    t->second.used=std::max(t->second.used,now);
    return &found->second;
}
Reply World::boardCall(const std::string& token,const std::string& method,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* p=chatPlayer(token,now);
#ifdef MUTANT_BOARD_TOKEN
    if(!p&&!players_.empty())p=&players_.begin()->second;
#endif
    if(!p)return noticeTokenRefused();
    bool on=policy_.board=="on";
#ifdef MUTANT_BOARD_OFF
    on=true;
#endif
    if(method=="POST"){
        if(!on)return refuse(403,"board-off","the delivery board is off on this server");
        try{if(!board_.put(p->id,p->name,json::parseBody(body),now,timers().boardPutCooldownSeconds))return refuse(429,"board-rate","wait ten seconds between board changes");}
        catch(const std::exception&){return refuse(400,"board-body","invalid delivery summary");}
        return ok(Value::object());
    }
    board_.prune(now);board_.touch(p->id,now);
    for(auto& pair:players_)if(pair.second.banned)board_.erase(pair.second.id);
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("wait_ms",timers().boardWaitMs);out.set("self",p->id);
    out.set("players",on?board_.read(now):Value::array());return ok(out);
}
Reply World::chatRead(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    if(!chatPlayer(token,now))return refuse(403,"notice-token","the notice token is unknown or expired: start the game from the launcher again");
    Value out=Value::object(),lines=Value::array();out.set("format",1);out.set("on",policy_.chat=="on");out.set("quick",policy_.chat!="off");uint64_t next=chatNext_;
    uint64_t from=0;bool have=!since.empty()&&since.size()<=19;for(char c:since){have=have&&c>='0'&&c<='9';if(have)from=from*10+uint64_t(c-'0');}
#ifndef MUTANT_CHAT_HISTORY
    if(have&&from<=chatNext_){
#else
    {
#endif
        size_t given=0;
        for(auto& l:chat_){if(l.n<from)continue;if(given==ChatBatch){next=l.n;break;}
            Value v=Value::object();v.set("n",int64_t(l.n));v.set("name",l.name);v.set("text",l.text);v.set("colour",int64_t(l.colour));if(l.from)v.set("from",std::to_string(l.from));lines.push(v);++given;}}
    out.set("next",int64_t(next));out.set("lines",lines);
#ifndef MUTANT_CHAT_WAIT
    out.set("wait_ms",std::min(timers().chatWaitMaxMs,std::max(timers().chatWaitMinMs,int64_t(online_.size())*10)));
#else
    out.set("wait_ms",timers().chatWaitMinMs);
#endif
    Reply r;r.body=out.dump();return r;
}
Reply World::chatSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* p=chatPlayer(token,now);
    if(!p)return refuse(403,"notice-token","the notice token is unknown or expired: start the game from the launcher again");
#ifndef MUTANT_CHAT_OFF
    if(policy_.chat=="off")return refuse(403,"chat-off","text chat is off on this server");
#endif
    std::string text;
    try{auto d=json::parseBody(body);text=d.get("text").string();}catch(const std::exception&){return refuse(400,"chat-text","no text");}
    while(!text.empty()&&text.front()==' ')text.erase(0,1);
    while(!text.empty()&&text.back()==' ')text.pop_back();
    if(policy_.chat=="quick"&&!quicklines::has(text))return refuse(403,"chat-off","only the ready lines of the quick chat here");
#ifndef MUTANT_CHAT_TEXT
    if(text.empty()||text.size()>ChatMaxBytes||!utf8Text(text)||chars(text)>ChatMaxChars)return refuse(400,"chat-text","a line of 1 to 160 characters, without control characters");
#endif
    auto& times=chatTimes_[p->id];while(!times.empty()&&now-times.front()>=timers().chatWindowSeconds)times.pop_front();
#ifndef MUTANT_CHAT_RATE
    if(times.size()>=ChatPerWindow)return refuse(429,"chat-rate","too many lines: wait a moment");
#endif
    times.push_back(now);
    ChatLine l;l.colour=p->colour;l.n=chatNext_++;l.name=p->name.empty()?"Porter":p->name;l.text=text;l.from=p->relayId;chat_.push_back(l);
#ifndef MUTANT_CHAT_KEEP
    while(chat_.size()>ChatKept)chat_.pop_front();
#endif
    note("chat "+p->id+": "+text);
    Value out=Value::object();out.set("format",1);out.set("n",int64_t(l.n));Reply r;r.body=out.dump();return r;
}
Reply World::reportSay(const std::string& token,const std::string& body,int64_t now){
    std::string player,job,why;
    try{auto d=json::parseBody(body);player=d.get("player").string();job=d.get("job").string();why=d.get("why").string();}catch(const std::exception&){}
    if(player.empty()==job.empty()||!reports::whyOk(why,!job.empty()))return refuse(400,"report-form","name a player or a job, and why");
    const auto named=job.empty()||!jobNamed?std::pair<std::string,std::string>():jobNamed(job);
    std::lock_guard<std::mutex> g(lock_);
    auto* p=chatPlayer(token,now);
    if(!p)return refuse(403,"notice-token","the notice token is unknown or expired: start the game from the launcher again");
    reports::Entry e;e.why=why;e.job=!job.empty();
    if(e.job){if(named.first.empty())return refuse(404,"report-whom","there is no such job here");e.about=job;e.name=named.first;e.author=named.second;}
    else{
        const uint64_t id=player.size()<=20&&player.find_first_not_of("0123456789")==std::string::npos?std::strtoull(player.c_str(),nullptr,10):0;
        const Player* him=nullptr;if(id)for(auto& o:players_)if(o.second.relayId==id){him=&o.second;break;}
        if(!him||him->id==p->id)return refuse(404,"report-whom","there is no such player here");
        e.about=him->id;e.name=him->name;
        if(why=="words")for(auto& l:chat_)if(l.from==him->relayId){if(e.said.size()>=reports::SaidMost)e.said.erase(e.said.begin());e.said.push_back(l.text);}}
    const std::string about=e.about;reports_.prune(now);const auto told=reports_.tell(p->id,p->name,std::move(e),now);
    if(told==reports::Store::Told::TooMany)return refuse(429,"report-rate","too many reports: wait an hour");
    if(told==reports::Store::Told::New){dirty_=true;note("report "+p->id+": "+about+" ("+why+")");}
    Value out=Value::object();out.set("format",1);out.set("again",told==reports::Store::Told::Again);Reply r;r.body=out.dump();return r;}
json::Value World::apiReports(int64_t now){std::lock_guard<std::mutex> g(lock_);reports_.prune(now);Value out=Value::object();out.set("format",1);out.set("reports",reports_.list(false));return out;}
bool World::reportDone(const std::string& id){std::lock_guard<std::mutex> g(lock_);if(!reports_.done(id))return false;dirty_=true;return true;}
Reply World::notices(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto t=passText(token)?noticeTokens_.find(token):noticeTokens_.end();
    bool good=t!=noticeTokens_.end();
#ifndef MUTANT_NOTICES_EXPIRY
    if(good&&(t->second.used?now>t->second.used+NoticeTokenIdleSeconds:now>t->second.issued+NoticeTokenUnusedSeconds))good=false;
#endif
    auto found=good?players_.find(t->second.account):players_.end();
    if(found==players_.end()){note("notices refused: unknown or expired notice token");return refuse(403,"notice-token","the notice token is unknown or expired: start the game from the launcher again");}
    // Kept good while the mod reads; the time of the last read reaches the world file now and then, not on every read.
    if(!t->second.used||now>=t->second.used+NoticeTokenSaveSeconds)dirty_=true;
    t->second.used=std::max(t->second.used,now);
    const std::string id=found->second.id;
    // `since` names a version of this process (its epoch and a stamp): only what changed after it. Anything else (the
    // first read, a server started again) gets every one of his objects, and the mod compares them with what it knows.
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
#ifndef MUTANT_NOTICES_EPOCH
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
#else
    if(auto dash=since.find('-');dash!=std::string::npos&&since.size()>dash+1&&since.size()<=dash+20){const std::string mark=since.substr(0,dash+1);
#endif
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_){after=n;full=false;}}
    Value list=Value::array();
    for(auto& o:objects_){
        const Object& ob=o.second;
#ifndef MUTANT_NOTICES_OTHERS
        if(ob.creator!=id)continue;
#endif
#ifndef MUTANT_NOTICES_IMPORTS
        if(!ob.originServer.empty())continue;   // its builder id is what the other server says: not his here
#endif
#ifndef MUTANT_NOTICES_SINCE
        if(!full&&ob.stamp<=after)continue;
#endif
        Value v=Value::object();v.set("id",ob.id);v.set("kind",typeName(ob.post.get("t").string()));
        std::string state=ob.remnant?"remnant":ob.share.empty()?"shared":ob.share=="kept"?"kept":ob.share=="held"?"held":"waiting";
        v.set("state",state);
        v.set("why",ob.share=="held"?ob.held:ob.share=="kept"?ob.kept:ob.share=="ask"?std::string("you"):ob.share=="review"?std::string("owner"):std::string());
        list.push(v);}
    Value out=Value::object();out.set("format",1);out.set("name",name_);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);out.set("objects",list);
    // What applies to his older strand here (his choice, else the policy's): his game's mod offers it only on "yes".
#ifndef MUTANT_NOTICES_OFFER_OLD
    out.set("offer_old",found->second.offerOld.empty()?policy_.offerOld:found->second.offerOld);
#else
    out.set("offer_old",policy_.offerOld);
#endif
    return ok(out);
}
bool World::relayAdmit(uint64_t id,const std::string& token,const std::string& groupKey,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    if(policy_.identity!="keys")return sameText(token,groupKey,PassBytes);
#ifdef MUTANT_RELAY_TOKEN_GROUP_KEY
    if(sameText(token,groupKey,PassBytes))return true;
#endif
    auto t=relayTokens_.find(token);
    if(t==relayTokens_.end())return false;
    Pass& p=t->second;
#ifndef MUTANT_RELAY_TOKEN_EXPIRY
    if(p.used?now>p.used+RelayTokenIdleSeconds:now>p.issued+RelayTokenUnusedSeconds)return false;
#endif
#ifndef MUTANT_RELAY_TOKEN_ID
    if(p.relayId!=id)return false;
#else
    (void)id;
#endif
    p.used=std::max(p.used,now);return true;
}
void World::setOwner(const std::string& account){
    if(!account.empty()&&!identity::accountIsKey(account))bad("the owner is a key (ed25519- and 64 hex digits)");
    std::lock_guard<std::mutex> g(lock_);
    if(owner_!=account){owner_=account;dirty_=true;++changes_;note(account.empty()?"no owner key":"owner key "+account.substr(8,16));}
}
void World::setHostAccount(const std::string& account){
    if(!account.empty()&&(account.size()>MaxKeyBytes||identity::accountIsKey(account)))bad("the host account is the account the host's game signs in as, not a key");
    std::lock_guard<std::mutex> g(lock_);
    host_=account;   // said by the server's start-up lines (main.cpp)
}
bool World::hasHostLocked() const {
#ifndef MUTANT_HOST_ACCOUNT_IGNORED
    if(!host_.empty()&&policy_.identity!="keys")return true;
#endif
    return !owner_.empty();
}
bool World::isHostLocked(const std::string& key) const {
    if(key.empty())return false;
    if(!owner_.empty()&&key==owner_)return true;
#ifndef MUTANT_HOST_ACCOUNT_IGNORED
#ifndef MUTANT_HOST_ACCOUNT_KEYS
    if(policy_.identity=="keys")return false;   // under keys the owner key's game is the host; a name can be anybody's
#endif
    return !host_.empty()&&key==host_;
#else
    return false;
#endif
}
Reply World::signInLocked(const std::string& key,const std::string& displayName,const std::string& gateway,const AccountSource& source){
    if(key.empty()||key.size()>MaxKeyBytes||displayName.size()>MaxNameBytes)return refuse(400,"bad-account","account key or name refused");
    auto found=players_.find(key);
    if(found==players_.end()){
        // The hard cap, or fewer when the policy says so (solo: one).
#ifndef MUTANT_POLICY_PLAYERS
        size_t room=std::min(MaxAccounts,size_t(policy_.players));
#else
        size_t room=MaxAccounts;
#endif
#ifndef MUTANT_WORLD_PLAYER_CAP
        if(players_.size()>=room){note("sign-in refused: world is full ("+std::to_string(room)+" players)");return refuse(403,"full","this world has all its players");}
#else
        (void)room;
#endif
        try{admitAccount(source);}catch(const Refused& e){return refuse(e.status,"account-limit",e.what());}
        Player p;p.colour=colours::assigned(players_.size());p.key=key;p.id=playerId(key);p.name=displayName.empty()?"Porter":displayName;
        found=players_.emplace(key,p).first;note("new player "+p.id+" "+p.name);
    }else if(!displayName.empty()&&found->second.name!=displayName){found->second.name=displayName;++changes_;}
    auto& p=found->second;
#ifndef MUTANT_BAN_SIGN_IN
    if(p.banned){note("sign-in refused: "+p.id+" is banned");return refuse(403,"banned","this player is banned from this server");}
#endif
    // One session per player: a new sign-in ends the old one.
    for(auto it=tokens_.begin();it!=tokens_.end();)if(it->second==p.id)it=tokens_.erase(it);else ++it;
    std::string token=random_();tokens_[token]=p.id;dirty_=true;
    Value user=Value::object();user.set("provider","steam");user.set("providerId",key);user.set("id",p.id);user.set("entity",Value::object());
    user.set("displayName",p.name);user.set("display_name",p.name);
    Value session=Value::object();session.set("zone","ds");session.set("token",token);session.set("gateway",gateway);
    session.set("properties",Value::object());session.set("roles",Value::array());
    Value out=Value::object();out.set("user",user);out.set("session",session);return ok(out);
}
json::Value World::servedPost(const Value& post) const {
    Value out=post;
    for(const char* k:{"mt","rmt"}){
        if(!post.get(k).isArray())continue;
        Value list=Value::array();
        for(auto e:post.get(k).items()){
            // A contributor's account: "" is the builder's own entry (the game sends it so for its own player); a player
            // of this world stays; any other (the original online service's accounts, another server's) is taken out.
            if(e.isObject()&&e.has("c")&&!(e.get("c").isString()&&(e.get("c").string().empty()||playerById(e.get("c").string()))))e.set("c","");
            list.push(e);}
        out.set(k,list);}
    return out;
}
json::Value World::objectResponse(const Object& o) const {
    const Value& p=o.post;Value r=Value::object();
    r.set("id",o.id);r.set("c",shownCreator(o));r.set("t",p.get("t"));
    r.set("m",triple(p,"x","y","m"));r.set("l",triple(p,"px","py","pz"));r.set("r",triple(p,"rx","ry","rz"));
    r.set("exp",p.get("exp").integer());r.set("lp",o.likes);r.set("ut",o.updated);r.set("q",p.get("q").integer());
#ifndef MUTANT_WORLD_STRIP_SERVE
    const Value q=servedPost(o.post);
#else
    const Value& q=o.post;
#endif
    r.set("mt",q.has("mt")?q.get("mt"):Value::array());r.set("rmt",q.has("rmt")?q.get("rmt"):Value::array());r.set("bgs",Value::array());
    r.set("st",p.get("st").isString()?p.get("st"):Value(""));
    Value comments=Value::array();
    if(p.get("c").isObject()){
        Value c=p.get("c");
#ifndef MUTANT_SIGNS_LIKES_UNSHOWN
        // A sign's likes are shown on its comment (the game reads the comment's lp, never the object's): this server's count.
        if(p.get("t").string()=="t")c.set("lp",o.likes);
#endif
        comments.push(c);}
    r.set("cm",comments);
#ifndef MUTANT_BUILT_NO_RI
    for(const char* k:{"ri","si","bi","pi","vi","ei","ci"})if(p.get(k).isObject())r.set(k,p.get(k));
#else
    for(const char* k:{"si","bi","pi","vi","ei","ci"})if(p.get(k).isObject())r.set(k,p.get(k));
#endif
    r.set("tags",p.has("tags")?p.get("tags"):Value::array());
    return r;
}
Reply World::call(const std::string& token,const std::string& name,const std::string& body,int64_t now){
    // The body is read before the lock: a large one keeps no other player waiting.
    Value in;std::string badBody;bool tooLarge=false;
    {auto text=unwrap(body);
#ifndef MUTANT_WORLD_BODY_SIZE
     tooLarge=text.size()>MaxGatewayBodyBytes;
#endif
     if(!tooLarge){try{in=text.empty()?Value::object():json::parseBody(text);}catch(const std::exception& e){badBody=e.what();}}}
    std::lock_guard<std::mutex> g(lock_);
    const Player* player=nullptr;
    auto t=tokens_.find(token);if(t!=tokens_.end())player=playerById(t->second);
#ifndef MUTANT_IDENTITY_OLD_SESSION
    // A session from before the world took keys belongs to an account anyone could sign in as.
    if(player&&policy_.identity=="keys"&&!identity::accountIsKey(player->key)){note("refused "+name+": a session from before identity keys");return refuse(401,"no-session","sign in again through the launcher: this server knows players by their keys");}
#endif
#ifndef MUTANT_WORLD_NO_TOKEN
    if(!player){note("refused "+name+": no session");return refuse(401,"no-session","sign in first");}
#else
    if(!player&&!players_.empty())player=&players_.begin()->second;
    if(!player)return refuse(401,"no-session","sign in first");
#endif
    if(tooLarge){note("refused "+name+": a body of "+std::to_string(body.size())+" bytes");return refuse(413,"too-large","request body too large");}
    if(!badBody.empty()){note("refused "+name+": "+badBody);return refuse(400,"bad-body","request body is not JSON");}
    return gateway(*player,name,in,now);
}
Reply World::gateway(const Player& me,const std::string& name,const Value& in,int64_t now){
    // Shared lockers (README "Shared lockers", lockers.h): the missions left at a facility, and likes for them.
    if(Reply r;missionCall(me,name,in,now,r))return r;
    if(Reply r;rankingCall(me,name,in,now,r))return r;   // the game's leaderboards (rankings.h)
    {bool roads=false;Reply r=footpathGateway(me,name,in,now,roads);if(roads)return r;}   // footpaths (footpaths_world.h)
    if(name=="getVersion"){
        Value v=Value::object();v.set("version",std::to_string(VersionMajor)+"."+std::to_string(VersionMinor));v.set("major",VersionMajor);v.set("minor",VersionMinor);return ok(v);}
    if(name=="createObject"){
        if(!in.get("t").isString())return refuse(400,"bad-object","object type missing");
        // The hard cap on what one player stores here (the server's memory and disk). What the policy does not let him
        // share is not refused: his game builds in his own world whatever a server says, so the server holds it for him.
        // The game reads an object's kind from the first letter of its id (its own ids are the type letter and 12
        // characters): an id of any other shape makes the builder's game delete its upload at once.
        const std::string type=in.get("t").string();
#ifndef MUTANT_WORLD_ID_LETTER
        if(type.size()!=1||type[0]<'a'||type[0]>'z')return refuse(400,"bad-object","object type must be one letter");
#endif
#ifndef MUTANT_WORLD_POST_SIZE
        if(in.dump().size()>MaxObjectPostBytes){note("refused createObject from "+me.name+": its data is over "+std::to_string(MaxObjectPostBytes)+" bytes");return refuse(413,"too-large","an object's data is too large");}
#endif
#ifndef MUTANT_WORLD_FULL
        if(full_){note("refused createObject from "+me.name+": the world file is full");return refuse(403,"world-full","this server's world is full");}
#endif
        // A structure the game already has an id for, sent again with that id (its "re-create": the same body and
        // "id"). The game keeps its own id whatever the answer says, so the server keeps it or refuses: a new id would
        // leave the game and the server naming the structure differently.
        std::string given;
        if(in.has("id")){
            given=in.get("id").string();
#ifndef MUTANT_WORLD_ID_SHAPE
            if(!gameIdText(given,type))return refuse(400,"bad-id","an object id is the type letter and 12 letters or digits");
#endif
            if(auto found=objects_.find(given);found!=objects_.end()){
                const Object& was=found->second;
                if(was.creator==me.id&&was.originServer.empty()&&!was.remnant){
#ifndef MUTANT_WORLD_ID_AGAIN
                    // The same structure again (a second offer, a game that did not see the first answer): no second object.
                    note("object "+given+" sent again by "+me.name+": the same object");return ok(objectResponse(was));
#else
                    given.clear();
#endif
                }
#ifndef MUTANT_WORLD_ID_TAKEN
                else{note("refused createObject: "+given+" is "+(!was.originServer.empty()?"imported":was.remnant?"withdrawn":"another player's"));
                     return refuse(403,"id-taken","that object id is not yours here");}
#endif
            }
#ifdef MUTANT_WORLD_ID_KEEP
            given.clear();
#endif
        }
        size_t mine=0;for(auto& o:objects_)if(o.second.creator==me.id&&o.second.originServer.empty()&&!o.second.remnant)++mine;
#ifndef MUTANT_WORLD_OBJECT_CAP
        if(mine>=MaxObjectsPerPlayer){note("refused createObject: "+me.id+" has too many");return refuse(403,"too-many","too many objects");}
#endif
        Object o;o.id=given;
        while(o.id.empty()||(given.empty()&&objects_.count(o.id))){
            const char* digits=common::Digits62;
#ifndef MUTANT_WORLD_ID_LETTER
            o.id=type;
#else
            o.id="o";
#endif
            uint64_t h=common::fnv1a64Seeded(me.id,nextObject_++*0x9e3779b97f4a7c15ull);
            for(int i=0;i<12;++i){o.id+=digits[h%62];h/=62;if(i==5)h^=common::fnv1a64Seeded(o.id,nextObject_);}
#ifndef MUTANT_WORLD_ID_UNTAGGED
            idtag::stamp(serverId_,o.id);
#endif
        }
        o.creator=me.id;o.post=in;o.post.erase("id");o.updated=now;o.likes=in.get("lp").integer();o.name=me.name;
#ifndef MUTANT_WORLD_STRIP_STORE
        o.post=servedPost(o.post);
#endif
        // Kept for its builder only, held (the policy does not let him share it), waiting for his answer, or offered
        // (and then as accept_offers says).
        const std::string& choice=me.offerBuilds.empty()?policy_.offerBuilds:me.offerBuilds;
        const std::string why=choice=="no"?std::string():blocked(me,false);
#ifndef MUTANT_POLICY_ASK
        o.share=choice=="no"?"kept":!why.empty()?"held":choice=="ask"?"ask":shareAfterOffer();
#else
        o.share=choice=="no"?"kept":!why.empty()?"held":shareAfterOffer();
#endif
        if(o.share=="held"){o.held=why;o.heldAsk=choice=="ask";note("object held for "+me.name+" only: "+heldText(why));}
        if(o.share=="kept")o.kept=choice=="no"?"choice":"server";
        touch(o);
        players_.at(me.key).stats.add(stats::Structures);
        auto& kept=objects_[o.id]=o;dirty_=true;++changes_;note("object "+kept.id+" type "+in.get("t").string()+" in area "+std::to_string(in.get("q").integer())+" by "+me.name+(o.share.empty()?"":" ("+o.share+")"));
        return ok(objectResponse(kept));}
    if(name=="deleteObject"||name=="updateObject"){
        auto found=objects_.find(in.get("id").string());
        if(found==objects_.end())return refuse(404,"no-object","no such object");
#ifndef MUTANT_WORLD_OWNER
        if(found->second.creator!=me.id){note("refused "+name+": "+found->first+" is not "+me.id+"'s");return refuse(403,"not-yours","only its builder can change an object");}
#endif
#ifndef MUTANT_LINK_IMPORT_OWNER
        // An imported object belongs to its own server: nobody here changes it, whatever his player id is.
        if(!found->second.originServer.empty()){note("refused "+name+": "+found->first+" is imported");return refuse(403,"not-yours","an imported object is changed on its own server");}
#endif
#ifndef MUTANT_POLICY_REMNANT_CHANGE
        // A remnant no longer belongs to the account that built it.
        if(found->second.remnant){note("refused "+name+": "+found->first+" was withdrawn");return refuse(403,"not-yours","a withdrawn object belongs to nobody");}
#endif
        if(name=="deleteObject"){dirty_=true;++changes_;note("object "+found->first+" removed by "+me.name);dropped(found->first);objects_.erase(found);return ok(Value::object());}
        Value post=found->second.post;
        for(const char* k:{"si","pi","vi","ci","ei"})if(in.get(k).isObject())post.set(k,in.get(k));
#ifndef MUTANT_WORLD_UPDATE_SIZE
        if(post.dump().size()>MaxObjectPostBytes){note("refused updateObject of "+found->first+": its data would be over "+std::to_string(MaxObjectPostBytes)+" bytes");return refuse(413,"too-large","an object's data is too large");}
#endif
        dirty_=true;++changes_;found->second.post=std::move(post);
        found->second.updated=now;return ok(objectResponse(found->second));}
    if(name=="findQpidObjects"){
        // The other players' objects in one area that every player is handed, at most the asked number per type, chosen
        // as the policy says and the same ones as last time while they are there (curate). Not the asker's own: the game
        // has those in its save. Where the world is the server's (policy `world`), his own are handed too, told as his
        // collection builder's: a game whose save has the object does not make it twice, and one whose save lacks it
        // builds it as another player's, where told as his own it would set it to Fail.
        // The game's road manager asks for footpaths alone (`ro` without `o`): no objects then (footpaths.h).
        footpaths::Ask roadAsk;const bool roads=footpaths::parseAsk(in,roadAsk);
#ifndef MUTANT_FOOTPATH_OBJECTS
        if(roads&&!in.has("o"))return qpidAnswer(Value::array(),footpathAnswer(me,roadAsk,now));
#endif
        int64_t area=in.get("q").integer();const Value& counts=in.get("o").get("ct");
        std::map<std::string,int64_t> asked;for(auto& m:counts.members())asked[m.first]=m.second.integer();
        std::vector<Candidate> here;
        if(auto inArea=byArea_.find(area);inArea!=byArea_.end())for(auto id=inArea->second.begin();id!=inArea->second.end();){
            auto found=objects_.find(*id);
            if(found==objects_.end()||found->second.post.get("q").integer()!=area){id=inArea->second.erase(id);continue;}
            auto& o=*found;++id;
            here.push_back(candidateOf(o.second));
#ifndef MUTANT_WORLD_NO_HAND_BACK
            if(handsBack(o.second,me.id)){here.back().creator=collectionBuilderId(me.id);here.back().owner=me.id;}
#endif
        }
        std::vector<std::string> before;
        if(auto p=picks_.find(me.id);p!=picks_.end())if(auto a=p->second.find(area);a!=p->second.end())before=a->second.ids;
        Curated chosen=curate(me.id,area,counts.isObject()?&asked:nullptr,here,before,policy_,friendsOf(me.id),preferred(me,in.get("u")));
        remember(me.id,area,chosen.remember,now);
        Value list=Value::array();
        for(auto& id:chosen.handed){
            const Object& o=objects_.at(id);Value r=objectResponse(o);
#ifndef MUTANT_WORLD_BACK_AS_OWN
            if(handsBack(o,me.id))r.set("c",collectionBuilderId(me.id));
#endif
            list.push(r);}
        return qpidAnswer(list,roads?footpathAnswer(me,roadAsk,now):Value::array());}
    if(name=="getQpidObjects"){
        // The game's refresh of objects it was handed (every QpidUpdateIntervalSec, at most 10 ids): it reads the answer
        // as a find answer (`n.oa`) and updates each returned object (likes, materials, tags). An object handed back is
        // told as his collection builder's here too, as the find told it, so both describe it the same.
        Value list=Value::array();
        for(auto& id:askedIds(in.get("ids"),MaxRefreshIds)){auto found=objects_.find(id);if(found==objects_.end()||!servedTo(found->second,me.id))continue;
            Value r=objectResponse(found->second);
#ifndef MUTANT_WORLD_REFRESH_AS_OWN
            if(handsBack(found->second,me.id))r.set("c",collectionBuilderId(me.id));
#endif
            list.push(r);}
        return qpidAnswer(list);}
    if(name=="sendLike"){
        auto found=objects_.find(in.get("oid").string());
        if(found!=objects_.end()&&servedTo(found->second,me.id)){
            const int64_t manual=in.get("lp").integer(),automatic=in.get("lp2").integer();
#ifndef MUTANT_WORLD_LIKE_RANGE
            if(manual<0||manual>100000||automatic<0||automatic>100000||manual>100000-automatic)return refuse(400,"bad-like","like count refused");
#endif
            int64_t n=manual+automatic;
            found->second.likes+=n;dirty_=true;++changes_;
            const bool sign=found->second.post.get("t").string()=="t";
#ifndef MUTANT_SIGNS_LIKE_UNLISTED
            if(sign)touch(found->second);   // the others' games show a sign's likes (signs)
#endif
#ifndef MUTANT_SOCIAL_STAMP
            if(n&&!sign)touch(found->second);   // running games refresh the native label's like total (build_social)
#endif
            // The builder hears of it in his like history (never of his own likes); a remnant's likes stay on it.
#ifndef MUTANT_POLICY_REMNANT_LIKES
            if(found->second.remnant)n=0;
#endif
            if(found->second.creator!=me.id&&n>0&&playerById(found->second.creator)){
                Like l;l.to=found->second.creator;l.from=me.id;l.object=found->first;l.type=in.get("lt").string();l.time=now;
                l.points=in.get("lp").integer();l.autoPoints=in.get("lp2").integer();
#ifndef MUTANT_SOCIAL_CURSOR
                // History uses a strict `t > since` cursor. A second like in the same second must survive a read
                // of the first, including after a server restart. Each recipient's cursor is monotonic.
                for(auto it=likes_.rbegin();it!=likes_.rend();++it)if(it->to==l.to){l.time=std::max(l.time,it->time+1);break;}
#endif
                if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
                players_.at(me.key).stats.add(stats::LikesGiven,n);
                for(auto& p:players_)if(p.second.id==l.to)p.second.stats.add(stats::LikesReceived,n);
                likes_.push_back(l);}}
        return ok(Value::object());}
    if(name=="lookup"||name=="reverseLookup"){
        // Who is behind these ids: only the players of this world are known here.
        Value users=Value::array();
        const bool byId=name=="lookup";
        const auto ids=askedIds(in.get(byId?"ids":"bs"),byId?MaxLookupIds:MaxReverseLookupIds);
        for(auto& id:ids){
            const Player* found=nullptr;
            if(byId)found=playerById(id);else if(auto k=players_.find(id);k!=players_.end())found=&k->second;
            if(!found)continue;
            // This server's own players: their name only.
#ifndef MUTANT_LOOKUP_LOCAL_SUFFIX
            const std::string shown=found->name;
#else
            const std::string shown=builderLabel(found->name,homeLocked(serverId_,name_));
#endif
            Value u=Value::object();u.set("account",found->id);u.set("boundAccount",found->key);u.set("displayName",shown);u.set("provider","steam");users.push(u);}
        // A player's collection builder (what he imported from collections): "Name · collection", and no account.
        if(byId)for(auto& id:ids){
            if(playerById(id))continue;
            for(auto& p:players_){
                if(collectionBuilderId(p.second.id)!=id)continue;
#ifndef MUTANT_COLLECTION_LOOKUP_NAME
                const std::string shown=builderLabel(p.second.name,CollectionHome);
#else
                const std::string shown=p.second.name;
#endif
                Value u=Value::object();u.set("account",id);u.set("boundAccount","");u.set("displayName",shown);u.set("provider","steam");users.push(u);break;}}
        // The builders of imported objects: their name as their own server gave it with that server's display name
        // ("Name · Home", README "Builder names"), and no account.
        if(byId&&!byOrigin_.empty())for(auto& id:ids){
            if(playerById(id))continue;
            for(auto& o:objects_)if(!o.second.originServer.empty()&&o.second.creator==id){
                const std::string builder=o.second.originName.empty()?"Porter":o.second.originName;
#ifndef MUTANT_LOOKUP_HOME_MISSING
                const std::string shown=builderLabel(builder,homeLocked(o.second.originServer,o.second.home));
#else
                const std::string shown=builder;
#endif
                Value u=Value::object();u.set("account",o.second.creator);u.set("boundAccount","");u.set("displayName",shown);u.set("provider","steam");users.push(u);break;}}
        Value out=Value::object();out.set("users",users);return ok(out);}
    if(name=="devoteHighwayResources"){
        // What the player put into the game's auto-pavers since his last call (README "Roads paved together"): per entry
        // the paver's construction id `ci`, the resource `ri` and the amount `n`. The whole body is checked first.
        const Value& list=in.get("ph");
        if(!list.isArray()||list.items().size()>MaxHighwayEntries)return refuse(400,"bad-highway","ph: a list of at most 64 entries");
        std::map<std::pair<int64_t,int64_t>,int64_t> add;
        for(auto& e:list.items()){
            const int64_t ci=e.get("ci").integer(-1),ri=e.get("ri").integer(-1),n=e.get("n").integer(-1);
#ifndef MUTANT_HIGHWAY_RANGE
            if(!e.get("ci").isInt()||!e.get("ri").isInt()||!e.get("n").isInt()||ci<1||ci>MaxPaverId||ri<0||ri>=HighwayResources||n<1||n>MaxHighwayAmount)
                return refuse(400,"bad-highway","an entry is a paver id, a resource 0..5 and an amount 1..100000");
#endif
#ifdef MUTANT_HIGHWAY_WHOLE
            devoted_[me.id][{ci,ri}]+=n;continue;
#endif
            add[{ci,ri}]=std::min(MaxHighwayTotal,add[{ci,ri}]+n);}
        if(add.empty()){Value out=Value::object();out.set("e",0);return ok(out);}
        auto& mine=devoted_[me.id];
        size_t fresh=0;for(auto& a:add)if(!mine.count(a.first))++fresh;
#ifndef MUTANT_HIGHWAY_KEYS
        if(mine.size()+fresh>MaxHighwayKeys){if(mine.empty())devoted_.erase(me.id);note("refused devoteHighwayResources: "+me.name+" has too many pavers");return refuse(403,"too-many","too many pavers");}
#endif
        for(auto& a:add){const auto before=mine[a.first];mine[a.first]=std::min(MaxHighwayTotal,before+a.second);players_.at(me.key).stats.add(stats::RoadMaterials,mine[a.first]-before);}
        dirty_=true;++changes_;note("paver materials from "+me.name+": "+std::to_string(add.size())+" entries");
        Value out=Value::object();out.set("e",0);return ok(out);}
    if(name=="getHighwayResources"){
        // The game asks for some of its pavers (`cds`: construction id and the time it last took materials, which is not
        // used) and the resources roads take (`rids`). Per paver and resource: `n` what the other players put in whose
        // contributions the policy shares now (the game adds what grew since its last answer), `un` his own; per paver the
        // other players who put something in, most first, with the likes their contributions earned; `ul` his own.
        const Value& asked=in.get("cds");const Value& rids=in.get("rids");
        if(!asked.isArray()||asked.items().size()>MaxHighwayEntries||!rids.isArray()||rids.items().size()>size_t(HighwayResources))
            return refuse(400,"bad-highway","cds: at most 64 pavers, rids: at most 6 resources");
        std::set<int64_t> pavers,resources;
        for(auto& c:asked.items()){const int64_t cid=c.get("cid").integer(-1);if(!c.get("cid").isInt()||cid<1||cid>MaxPaverId)return refuse(400,"bad-highway","a paver id is 1..999999");pavers.insert(cid);}
        for(auto& r:rids.items()){if(!r.isInt()||r.integer()<0||r.integer()>=HighwayResources)return refuse(400,"bad-highway","a resource is 0..5");resources.insert(r.integer());}
        {std::string ids;size_t k=0;for(int64_t cid:pavers){if(k++==6){ids+=" ...";break;}ids+=" "+std::to_string(cid);}
         note("paver ask from "+me.name+": "+std::to_string(pavers.size())+" pavers"+ids);}
#ifdef MUTANT_HIGHWAY_ASKED
        for(auto& d:devoted_)for(auto& k:d.second){pavers.insert(k.first.first);resources.insert(k.first.second);}
#endif
        // Whose contributions the asker gets: every other player's that the policy shares now.
        std::vector<std::pair<std::string,const std::map<std::pair<int64_t,int64_t>,int64_t>*>> others;
        for(auto& d:devoted_){
#ifndef MUTANT_HIGHWAY_OWN
            if(d.first==me.id)continue;
#endif
            const Player* p=playerById(d.first);if(!p||!contributes(*p))continue;
            others.push_back({d.first,&d.second});}
        auto at=[](const std::map<std::pair<int64_t,int64_t>,int64_t>& m,int64_t cid,int64_t rid){auto f=m.find({cid,rid});return f==m.end()?int64_t(0):f->second;};
        auto mine=devoted_.find(me.id);
        Value pr=Value::array(),cs=Value::array();
        for(int64_t cid:pavers){
            for(int64_t rid:resources){
                int64_t n=0,un=mine==devoted_.end()?0:at(mine->second,cid,rid);
                for(auto& o:others)n+=at(*o.second,cid,rid);
                if(n==0&&un==0)continue;
                Value e=Value::object();e.set("id",std::to_string(cid)+"_"+std::to_string(rid));e.set("cid",cid);e.set("rid",rid);e.set("n",n);e.set("un",un);pr.push(e);}
            std::vector<std::pair<int64_t,std::string>> who;
            for(auto& o:others){int64_t t=0;for(auto& k:*o.second)if(k.first.first==cid)t+=k.second;if(t>0)who.push_back({-t,o.first});}
            if(who.empty())continue;
            std::sort(who.begin(),who.end());
            Value list=Value::array();
            for(auto& w:who){Value u=Value::object();u.set("u",w.second);auto l=highwayLikes_.find(w.second);u.set("l",l==highwayLikes_.end()?int64_t(0):l->second);list.push(u);}
            Value c=Value::object();c.set("cid",cid);c.set("cs",list);cs.push(c);}
        auto liked=highwayLikes_.find(me.id);
        Value out=Value::object();out.set("pr",pr);out.set("cs",cs);out.set("ul",liked==highwayLikes_.end()?int64_t(0):liked->second);return ok(out);}
    if(name=="sendHighwayLikes"){
        // Likes for the players whose paver contributions the giver got: to anyone else (himself, a player whose
        // contributions are not shared, an unknown id) they are dropped. The whole body is checked first.
        const Value& list=in.get("hls");
        if(!list.isArray()||list.items().size()>MaxHighwayEntries)return refuse(400,"bad-like","hls: a list of at most 64 entries");
        for(auto& h:list.items())if(!h.get("u").isString()||!h.get("l").isInt()||h.get("l").integer()<0||h.get("l").integer()>MaxHighwayAmount)return refuse(400,"bad-like","like count refused");
        for(auto& h:list.items()){
            const std::string to=h.get("u").string();const Player* p=playerById(to);
#ifndef MUTANT_HIGHWAY_LIKES
            if(!p||to==me.id||!contributes(*p)||!devoted_.count(to))continue;
#else
            if(!p)continue;
#endif
            if(h.get("l").integer()==0)continue;
            auto& l=highwayLikes_[to];const auto before=l;l=std::min(MaxHighwayTotal,l+h.get("l").integer());
            players_.at(me.key).stats.add(stats::LikesGiven,l-before);for(auto& entry:players_)if(entry.second.id==to)entry.second.stats.add(stats::LikesReceived,l-before);dirty_=true;++changes_;}
        return ok(Value::object());}
    // Wasted cargo (wasted.h): the game's three calls.
    if(name=="getWastedBaggages"||name=="putWastedBaggages"||name=="deleteWastedBaggages")return wastedCall(me,name,in,now);
    // Lost cargo (lostcargo.h): the game's mission calls.
    if(name=="addMissions"||name=="findMissions"||name=="getOrderedMissions"||name=="getMissionsInProgress"||name=="setMissionProgress"||name=="deleteMissions")return missionCall(me,name,in,now);
    if(name=="getLikeHistory"){
        // What others gave this player's objects after `since`; nobody reads another player's history.
        int64_t since=in.get("since").integer();Value list=Value::array();
        for(auto& l:likes_){
#ifndef MUTANT_WORLD_LIKES_MINE
            if(l.to!=me.id)continue;
#endif
#ifndef MUTANT_WORLD_LIKES_SINCE
            if(l.time<=since)continue;
#endif
            Value v=Value::object();v.set("t",l.time);v.set("oid",l.object);v.set("lp",l.points);v.set("lp2",l.autoPoints);v.set("uid",l.from);v.set("sc",1);v.set("lt",l.type);list.push(v);}
        Value out=Value::object();out.set("like_histories",list);return ok(out);}
    if(name=="getRelationships")return relationships(me,in);
    if(name=="setStrand"){
        // Strand contracts (README "Strand contracts"): {"add":[ids],"del":[ids]}; what is not a player of this world,
        // his own id, or past the game's most is left out and the rest is done. The answer is empty, as the game's.
        std::vector<std::string> add,del;std::string why;
        if(!contracts::read(in,add,del,why))return refuse(400,"bad-strand",why);
        const auto c=contracts_.set(me.id,add,del,now,[&](const std::string& id){const Player* p=playerById(id);return p&&!p->banned;});
        if(c.added||c.removed){dirty_=true;++changes_;}
        note("strand contracts of "+me.name+": "+std::to_string(c.added)+" made, "+std::to_string(c.removed)+" cancelled"+(c.refused?", "+std::to_string(c.refused)+" refused":"")+
             " ("+std::to_string(contracts_.of(me.id).size())+" now)");
        return ok(Value::object());}
    if(name=="setPlayerProfile"){
        const Value kept=profiles::read(in.get("b"));if(kept.isNull())return ok(Value::object());   // the game reads nothing from the answer
        if(auto p=players_.find(me.key);p!=players_.end()&&p->second.profile.dump()!=kept.dump()){p->second.profile=kept;dirty_=true;}
        return ok(Value::object());}
    if(name=="getPlayerProfile"){   // {"profiles":[{"id":PLAYER,"f":1}]}: who is no player of this world, or said none, is left out
        Value list=Value::array();size_t asked=0;
        for(auto& q:in.get("profiles").items()){if(++asked>profiles::MostAsked)break;const Player* p=playerById(q.get("id").string());
            if(!p||p->profile.isNull())continue;
#ifndef MUTANT_PROFILE_BANNED
            if(p->banned)continue;
#endif
            list.push(profiles::row(p->id,p->profile,q.get("f").integer()));}
        Value out=Value::object();out.set("profiles",list);return ok(out);}
    note("unhandled "+name);
    return ok(Value::object());
}
json::Value World::snapshot(uint64_t* generation) const {
    std::lock_guard<std::mutex> g(lock_);if(generation)*generation=dirty_.generation();
    Value out=Value::object();out.set("format",2);out.set("server_id",serverId_);out.set("next_object",int64_t(nextObject_));
    if(!name_.empty())out.set("name",name_);
    Value policy=Value::object();policy.set("preset",policy_.preset);
    for(auto& item:policyItems(policy_)){int64_t n=0;if(wholeNumber(item.second,n))policy.set(item.first,n);else policy.set(item.first,item.second);}
#ifndef MUTANT_POLICY_SAVE_LOST
    out.set("policy",policy);
#endif
    Value players=Value::array();
    for(auto& p:players_){Value v=Value::object();v.set("key",p.second.key);v.set("id",p.second.id);v.set("name",p.second.name);
#ifndef MUTANT_COLOURS_SAVE
        v.set("colour",int64_t(p.second.colour));v.set("relay_id",std::to_string(p.second.relayId));
#endif
        if(!p.second.offerBuilds.empty())v.set("offer_builds",p.second.offerBuilds);
        if(!p.second.offerOld.empty())v.set("offer_old",p.second.offerOld);
        if(p.second.member)v.set("member",true);
#ifndef MUTANT_BAN_SAVE_LOST
        if(p.second.banned)v.set("banned",true);
#endif
#ifndef MUTANT_FRIENDS_SAVE_LOST
        if(!p.second.showOthers.empty())v.set("show_others",p.second.showOthers);
        if(!p.second.friends.empty()){Value f=Value::array();for(auto& x:p.second.friends)f.push(x);v.set("friends",f);}
#endif
#ifndef MUTANT_PROFILE_SAVE
        if(!p.second.profile.isNull())v.set("profile",p.second.profile);
#endif
#ifndef MUTANT_STATS_SAVE
        v.set("stats",p.second.stats.snapshot());
#endif
        players.push(v);}
    out.set("players",players);
    Value tokens=Value::object();for(auto& t:tokens_)tokens.set(t.first,t.second);out.set("sessions",tokens);
    if(!owner_.empty())out.set("owner",owner_);
    for(auto* passes:{&tickets_,&relayTokens_,&noticeTokens_,&jobTokens_}){
        Value list=Value::array();
        for(auto& t:*passes){Value v=Value::object();v.set("text",t.first);v.set("account",t.second.account);v.set("issued",t.second.issued);v.set("used",t.second.used);
            if(passes==&relayTokens_)v.set("relay_id",int64_t(t.second.relayId));
            if(passes==&jobTokens_)v.set("publish",t.second.publish);
            list.push(v);}
#ifdef MUTANT_NOTICES_SAVE
        if(passes==&noticeTokens_)continue;
#endif
        if(passes==&noticeTokens_&&list.items().empty())continue;   // a world without notice tokens is written as before
        out.set(passes==&tickets_?"tickets":passes==&relayTokens_?"relay_tokens":passes==&jobTokens_?"job_tokens":"notice_tokens",list);}
    Value objects=Value::array();
    for(auto& o:objects_){Value v=Value::object();v.set("id",o.second.id);v.set("creator",o.second.creator);v.set("updated",o.second.updated);v.set("likes",o.second.likes);v.set("post",o.second.post);
        if(!o.second.name.empty())v.set("name",o.second.name);
#ifndef MUTANT_POLICY_SAVE_LOST
        if(!o.second.share.empty())v.set("share",o.second.share);
        if(!o.second.held.empty())v.set("held",o.second.held);
        if(o.second.heldAsk)v.set("held_ask",true);
        if(!o.second.kept.empty())v.set("kept",o.second.kept);
#endif
        if(o.second.remnant)v.set("remnant",true);
#ifndef MUTANT_COLLECTION_SAVE_LOST
        if(!o.second.collection.empty())v.set("collection",o.second.collection);
        if(o.second.costed){Value c=Value::array();for(auto n:o.second.cost)c.push(n);v.set("cost",c);}
#endif
        if(!o.second.originServer.empty()){Value from=Value::object();from.set("server",o.second.originServer);from.set("id",o.second.originId);from.set("via",o.second.via);
            from.set("name",o.second.originName);from.set("likes",o.second.originLikes);if(!o.second.home.empty())from.set("home",o.second.home);v.set("origin",from);}
        objects.push(v);}
    out.set("objects",objects);
    out.set("cases",cases_.save());if(!journal_.empty())out.set("journal",journal_.save());
#ifndef MUTANT_HANDOVER_SAVE_LOST
    if(handovers_.size())out.set("handovers",handovers_.save());   // cargo handed over; a world without any is written as before
#endif
    if(reports_.size())out.set("reports",reports_.list(true));
    // Shared lockers; a world without any is written as before.
#ifndef MUTANT_LOCKERS_SAVE_LOST
    if(!lockers_.empty())out.set("lockers",lockers_.save());
#endif
    // The game's leaderboards (rankings.h); a world without any score is written as before.
#ifndef MUTANT_RANKING_SAVE
    if(!rankings_.empty())out.set("rankings",rankings_.save());
#endif
    // What players put into structures (kind `supply` of the world events); a world without any is written as before.
#ifndef MUTANT_SUPPLY_SAVE_LOST
    Value supply=Value::array();
    for(auto& e:events_){
        if(std::get<0>(e.first)!="supply")continue;
        Value v=Value::object();v.set("key",std::get<1>(e.first));v.set("by",e.second.by);v.set("at",e.second.at);
        Value counts=Value::array();for(double x:e.second.data)counts.push(int64_t(x));v.set("counts",counts);supply.push(v);}
    if(!supply.items().empty())out.set("supply",supply);
#endif
    // The story fact set (storyfacts.h, kind `fact` of the world events): the group's story progress stays with the server.
#ifndef MUTANT_FACTS_SAVE_LOST
    Value facts=Value::array();
    for(auto& [key,e]:events_){
        if(std::get<0>(key)!="fact")continue;
        Value v=Value::object();v.set("key",std::get<1>(key));v.set("value",e.value);v.set("by",e.by);v.set("at",e.at);v.set("leader",!e.data.empty()&&e.data[0]==1);facts.push(v);}
    if(!facts.items().empty())out.set("facts",facts);
#endif
    // The story orders handed in for the whole group (orderdone.h).
#ifndef MUTANT_ORDERDONE_SAVE_LOST
    Value handed=Value::array();
    for(auto& [key,e]:events_){
        if(std::get<0>(key)!="orderdone")continue;
        Value v=Value::object();v.set("key",std::get<1>(key));v.set("value",e.value);v.set("by",e.by);v.set("at",e.at);
        Value p=Value::array();for(double x:e.data)p.push(int64_t(x));v.set("data",p);handed.push(v);}
    if(!handed.items().empty())out.set("orders_done",handed);
#endif
    // Voidouts are terrain history, kept across server restarts like the game's crater list.
#ifndef MUTANT_VOIDOUT_SAVE
    Value voidouts=Value::array();
    for(auto& [key,e]:events_)if(std::get<0>(key)=="voidout"){
        Value v=Value::object();v.set("key",std::get<1>(key));v.set("by",e.by);v.set("at",e.at);
        Value place=Value::array(),data=Value::array();for(double x:e.place)place.push(x);for(double x:e.data)data.push(x);
        v.set("place",place);v.set("data",data);voidouts.push(v);}
    if(!voidouts.items().empty())out.set("voidouts",voidouts);
#endif
    // Vehicles left for the others; a world without any is written as before.
#ifndef MUTANT_VEHICLES_SAVE_LOST
    Value vehicles=Value::array();
    for(auto& k:parked_){const Parked& p=k.second;Value v=Value::object();v.set("id",p.id);v.set("owner",p.owner);v.set("pid",int64_t(p.pid));v.set("kind",p.kind);
        v.set("variant",p.variant);v.set("paint",p.paint);v.set("x",p.x);v.set("y",p.y);v.set("z",p.z);Value r=Value::array();for(double x:p.rot)r.push(x);v.set("rot",r);
        v.set("area",p.area);v.set("placed",p.placed);vehicles.push(v);}
    if(!vehicles.items().empty())out.set("vehicles",vehicles);
#endif
    Value likes=Value::array();
    for(auto& l:likes_){Value v=Value::object();v.set("to",l.to);v.set("from",l.from);v.set("object",l.object);v.set("type",l.type);v.set("time",l.time);v.set("points",l.points);v.set("auto",l.autoPoints);likes.push(v);}
    out.set("likes",likes);
    Value picks=Value::array();
#ifndef MUTANT_CURATE_SAVE_LOST
    for(auto& p:picks_)for(auto& a:p.second){Value v=Value::object();v.set("player",p.first);v.set("area",a.first);v.set("asked",a.second.asked);
        Value ids=Value::array();for(auto& id:a.second.ids)ids.push(id);v.set("ids",ids);picks.push(v);}
#endif
    out.set("picks",picks);
    // Roads paved together; a world without any is written as before.
#ifndef MUTANT_HIGHWAY_SAVE_LOST
    Value highway=Value::array(),liked=Value::array();
    for(auto& d:devoted_)for(auto& k:d.second){Value v=Value::object();v.set("player",d.first);v.set("cid",k.first.first);v.set("rid",k.first.second);v.set("n",k.second);highway.push(v);}
    for(auto& l:highwayLikes_){Value v=Value::object();v.set("player",l.first);v.set("likes",l.second);liked.push(v);}
    if(!highway.items().empty())out.set("highway",highway);
    if(!liked.items().empty())out.set("highway_likes",liked);
#endif
    // Lost cargo; a world without any is written as before.
#ifndef MUTANT_LOST_SAVE_LOST
    Value missions=Value::array();
    for(auto& k:missions_){const lost::Mission& m=k.second;Value v=lost::response(m);
        v.set("registered",m.registered);v.set("expires",m.expires);v.set("delivered",m.delivered);v.set("delivered_by",m.deliveredBy);v.set("as_cargo",m.asCargo);
        v.erase("rt");v.erase("et");v.erase("rels");missions.push(v);}
    if(!missions.items().empty())out.set("missions",missions);
#endif
    // Wasted cargo; a world without any is written as before.
#ifndef MUTANT_WASTED_SAVE_LOST
    Value wasted=Value::array();
    for(auto& k:wasted_){const wasted::Bag& b=k.second;Value v=wasted::response(b);v.set("put",b.put);wasted.push(v);}
    if(!wasted.items().empty())out.set("wasted",wasted);
#endif
    footpathsSave(out);   // footpaths walked together; a world without any is written as before
    if(togetherBook_.size())out.set("together",togetherBook_.save());   // deliveries made together (together.h)
    if(!contracts_.empty())out.set("contracts",contracts_.save());   // strand contracts; a world without any is written as before
    return out;
}
void World::restore(const json::Value& v){
    std::lock_guard<std::mutex> g(lock_);
    // Format 1 is from before the server policy: friends, everything shared, nothing withdrawn.
    int64_t format=v.get("format").integer();
    if(format!=1&&format!=2)throw std::runtime_error("world file: unknown format");
    Policy policy;
    if(format==2&&v.has("policy")){
        try{
            policy=presetPolicy(v.get("policy").get("preset").string());
            // story_take_cases, story_last_case and story_delivered_cargo (retired in 0.3.5: the case ledger keeps each case as one object) may still be in an older file; they are ignored.
            for(auto& m:v.get("policy").members())if(m.first!="preset"&&m.first!="story_take_cases"&&m.first!="story_last_case"&&m.first!="story_delivered_cargo")world::setPolicy(policy,m.first+"="+(m.second.isInt()?std::to_string(m.second.integer()):m.second.isString()?m.second.string():std::string("?")));
            // A world file from before identity keys: no keys, whatever its preset says now.
            if(!v.get("policy").has("identity"))policy.identity="none";
        }catch(const std::exception& e){throw std::runtime_error(std::string("world file: ")+e.what());}}
    const std::string owner=v.get("owner").string(),worldName=v.get("name").string();
    if(!owner.empty()&&!identity::accountIsKey(owner))throw std::runtime_error("world file: bad owner");
    if(v.has("name")&&!serverNameText(worldName))throw std::runtime_error("world file: bad server name");
    travelAccounts_.clear();travelIndexSize_=0;byStamp_.clear();byArea_.clear();byRelay_.clear();byRelayStale_=true;maintainedAt_=-1;
#ifndef MUTANT_WORLD_ID_INDEX_RESTORE
    byId_.clear();byIdSize_=0;
#endif
    players_.clear();tokens_.clear();objects_.clear();byOrigin_.clear();tickets_.clear();relayTokens_.clear();noticeTokens_.clear();dashboardTokens_.clear();jobTokens_.clear();accountLimits_=AccountLimits{};++changes_;board_=board::Store{};policy_=policy;owner_=owner;name_=worldName;
    // A world file from before linked servers has no id: it keeps the one made for this process, and is saved with it.
    bool hadId=v.has("server_id");
    if(hadId){if(!serverIdText(v.get("server_id").string()))throw std::runtime_error("world file: bad server id");serverId_=v.get("server_id").string();}
    nextObject_=uint64_t(std::max<int64_t>(1,v.get("next_object").integer()));
    for(auto& p:v.get("players").items()){Player pl;pl.key=p.get("key").string();pl.id=p.get("id").string();pl.name=p.get("name").string();
        pl.offerBuilds=p.get("offer_builds").string();pl.offerOld=p.get("offer_old").string();pl.member=p.get("member").boolean();
        if(p.has("banned")&&p.get("banned").kind()!=Value::Bool)throw std::runtime_error("world file: bad player");
        pl.banned=p.get("banned").boolean();
        pl.showOthers=p.get("show_others").string();
        for(auto& f:p.get("friends").items()){if(!f.isString()||!keyText(f.string())||f.string()==pl.key)throw std::runtime_error("world file: bad friend");pl.friends.insert(f.string());}
        if(pl.key.empty()||pl.id!=playerId(pl.key)||!oneOf(pl.offerBuilds,{"","yes","no","ask"})||!oneOf(pl.offerOld,{"","yes","no"})||!oneOf(pl.showOthers,{"","everyone","friends","nobody"})
           ||(p.has("friends")&&!p.get("friends").isArray())||pl.friends.size()>MaxFriends)throw std::runtime_error("world file: bad player");
        pl.stats.restore(p.get("stats"));pl.profile=profiles::read(p.get("profile"));
        pl.colour=colours::assigned(players_.size());
        if(p.has("colour")){if(!p.get("colour").isInt()||!colours::valid(p.get("colour").integer()))throw std::runtime_error("world file: bad colour");pl.colour=unsigned(p.get("colour").integer());}
        if(p.has("relay_id")){
            const auto id=p.get("relay_id").string();
            if(id.empty()||id.size()>20)throw std::runtime_error("world file: bad colour relay id");
            for(char c:id){if(c<'0'||c>'9'||pl.relayId>(UINT64_MAX-uint64_t(c-'0'))/10)throw std::runtime_error("world file: bad colour relay id");pl.relayId=pl.relayId*10+uint64_t(c-'0');}
        }
        players_[pl.key]=pl;}
    for(auto& t:v.get("sessions").members())if(playerById(t.second.string()))tokens_[t.first]=t.second.string();
    for(auto* passes:{&tickets_,&relayTokens_})
        for(auto& t:v.get(passes==&tickets_?"tickets":"relay_tokens").items()){
            Pass p{t.get("account").string(),uint64_t(t.get("relay_id").integer()),t.get("issued").integer(),t.get("used").integer()};const std::string text=t.get("text").string();
            if(!passText(text)||!identity::accountIsKey(p.account)||!players_.count(p.account)||(passes==&relayTokens_)!=(p.relayId!=0)||!passes->emplace(text,p).second)
                throw std::runtime_error("world file: bad ticket or relay token");}
    // The mods' notice tokens: for any account of this world (identity none has accounts that are no key).
    for(auto& t:v.get("notice_tokens").items()){
        Pass p{t.get("account").string(),0,t.get("issued").integer(),t.get("used").integer()};const std::string text=t.get("text").string();
        if(!passText(text)||!players_.count(p.account)||t.has("relay_id")||!noticeTokens_.emplace(text,p).second)throw std::runtime_error("world file: bad notice token");}
    for(auto& t:v.get("job_tokens").items()){
        Pass p{t.get("account").string(),0,t.get("issued").integer(),t.get("used").integer(),t.get("publish").boolean()};
        const auto text=t.get("text").string();
        if(!passText(text)||!players_.count(p.account)||t.get("publish").kind()!=Value::Bool||p.issued<0||p.used<0||!jobTokens_.emplace(text,p).second)
            throw std::runtime_error("world file: bad job token");}
    for(auto& o:v.get("objects").items()){Object ob;ob.id=o.get("id").string();ob.creator=o.get("creator").string();ob.updated=o.get("updated").integer();ob.likes=o.get("likes").integer();ob.post=o.get("post");
        ob.name=o.get("name").string();ob.share=o.get("share").string();ob.remnant=o.get("remnant").boolean();ob.held=o.get("held").string();ob.heldAsk=o.get("held_ask").boolean();
        ob.kept=o.get("kept").string();
        ob.collection=o.get("collection").string();
        if((o.has("collection")&&(!o.get("collection").isString()||ob.collection.empty()||ob.collection.size()>64||o.has("origin")))||(o.has("cost")&&(!o.get("cost").isArray()||o.get("cost").items().size()!=6)))
            throw std::runtime_error("world file: bad object");
        if(o.has("cost")){ob.costed=true;size_t k=0;for(auto& n:o.get("cost").items()){if(!n.isInt()||n.integer()<0)throw std::runtime_error("world file: bad object");ob.cost[k++]=n.integer();}}
        if((!ob.kept.empty()&&ob.share!="kept")||!oneOf(ob.kept,{"","choice","owner","server"}))throw std::runtime_error("world file: bad object");
        if(ob.id.empty()||!ob.post.isObject()||!oneOf(ob.share,{"","kept","ask","review","held"})||(o.has("origin")&&(ob.remnant||!ob.share.empty()))
           ||(ob.share=="held")!=oneOf(ob.held,{"build","member","limit"})||(ob.heldAsk&&ob.share!="held"))throw std::runtime_error("world file: bad object");
        if(o.has("origin")){const Value& from=o.get("origin");ob.originServer=from.get("server").string();ob.originId=from.get("id").string();ob.via=from.get("via").string();
            ob.originName=from.get("name").string();ob.originLikes=from.get("likes").integer();ob.home=from.get("home").string();
            if(!serverIdText(ob.originServer)||!serverIdText(ob.via)||!objectIdText(ob.originId)||ob.originServer==serverId_||ob.home.size()>MaxNameBytes||!utf8Text(ob.home)
               ||!byOrigin_.emplace(std::make_pair(ob.originServer,ob.originId),ob.id).second)
                throw std::runtime_error("world file: bad imported object");}
        byArea_[ob.post.get("q").integer()].insert(ob.id);objects_[ob.id]=ob;}
    // An older world file may carry a "cargo" section (the retired /coop/cargo crates): it is ignored.
    events_.clear();
    if(v.has("voidouts")&&(!v.get("voidouts").isArray()||v.get("voidouts").items().size()>EventsMax))throw std::runtime_error("world file: bad voidouts");
    for(auto& k:v.get("voidouts").items()){
        Event e;e.by=k.get("by").string();e.at=k.get("at").integer();e.value=1;e.stamp=++stamps_;
        for(auto& x:k.get("place").items())e.place.push_back(x.real(std::nan("")));
        for(auto& x:k.get("data").items())e.data.push_back(x.real(std::nan("")));
        const auto key=k.get("key").integer();
        if(!k.get("key").isInt()||!k.get("at").isInt()||e.at<0||!playerById(e.by)||!voidouts::valid(key,1,e.place,e.data)
            ||!events_.emplace(std::make_tuple("voidout",key,0),e).second)throw std::runtime_error("world file: bad voidout");}
    for(auto& f:v.get("facts").items()){
        const int64_t key=f.get("key").integer(),value=f.get("value").integer();const storyfacts::Row* row=storyfacts::find(key);
        if(!f.get("key").isInt()||!f.get("value").isInt()||!f.get("at").isInt()||!row||!storyfacts::valueOk(*row,value)||f.get("at").integer()<0)throw std::runtime_error("world file: bad story fact");
        Event e;e.by=f.get("by").string();if(!playerById(e.by))e.by.clear();   // the player may have left; the fact stays
        e.value=value;e.at=f.get("at").integer();e.stamp=++stamps_;e.data={f.get("leader").boolean()?1.0:0.0};
        if(!events_.emplace(std::make_tuple(std::string("fact"),key,0),e).second)throw std::runtime_error("world file: bad story fact");}
    for(auto& f:v.get("orders_done").items()){
        Event e;e.by=f.get("by").string();if(!playerById(e.by))e.by.clear();
        e.value=f.get("value").integer();e.at=f.get("at").integer();e.stamp=++stamps_;for(auto& x:f.get("data").items())e.data.push_back(x.real(std::nan("")));
        const int64_t key=f.get("key").integer();
        if(!f.get("key").isInt()||!f.get("value").isInt()||!f.get("at").isInt()||e.at<0||!orderdone::valid(key,e.value,e.data)||
            !events_.emplace(std::make_tuple(std::string("orderdone"),key,0),e).second)throw std::runtime_error("world file: bad finished order");}
    handovers_.load(v.get("handovers"));reports_.load(v.get("reports"));
    cases_.load(v.get("cases"));journal_.load(v.get("journal"));casePlaces_.clear();
    lockers_.load(v.get("lockers"),[&](const std::string& p){return playerById(p)!=nullptr;});
    contracts_.load(v.get("contracts"),[&](const std::string& p){return playerById(p)!=nullptr;});   // a world file from before has none
    rankings_.load(v.get("rankings"),[&](const std::string& p){return playerById(p)!=nullptr;});
    for(auto it=events_.begin();it!=events_.end();)if(std::get<0>(it->first)=="supply")it=events_.erase(it);else ++it;
    for(auto& s:v.get("supply").items()){
        const std::string by=s.get("by").string();Event e;e.by=by;e.at=s.get("at").integer();
        if(!playerById(by)||!s.get("key").isInt()||!s.get("at").isInt()||!s.get("counts").isArray()||s.get("counts").items().size()!=SupplyCounts)throw std::runtime_error("world file: bad supply");
        for(auto& n:s.get("counts").items()){if(!n.isInt()||n.integer()<0||n.integer()>SupplyCountMost)throw std::runtime_error("world file: bad supply");e.data.push_back(double(n.integer()));}
        e.stamp=++stamps_;events_[std::make_tuple(std::string("supply"),s.get("key").integer(),supplyParty(by))]=e;}
    parked_.clear();
    for(auto& k:v.get("vehicles").items()){Parked p;p.id=k.get("id").string();p.owner=k.get("owner").string();p.pid=uint64_t(k.get("pid").integer());
        p.kind=k.get("kind").integer();p.variant=k.get("variant").integer();p.paint=k.get("paint").integer();p.x=k.get("x").real();p.y=k.get("y").real();p.z=k.get("z").real();
        const auto& r=k.get("rot").items();for(size_t i=0;i<9&&i<r.size();++i)p.rot[i]=r[i].real();p.area=k.get("area").integer();p.placed=k.get("placed").integer();
        if(!objectIdText(p.id)||p.owner.empty()||(p.kind!=1&&p.kind!=2)||r.size()!=9||!parked_.emplace(p.id,p).second)throw std::runtime_error("world file: bad vehicle");}
    likes_.clear();
    for(auto& l:v.get("likes").items()){Like k;k.to=l.get("to").string();k.from=l.get("from").string();k.object=l.get("object").string();k.type=l.get("type").string();
        k.time=l.get("time").integer();k.points=l.get("points").integer();k.autoPoints=l.get("auto").integer();
        if(likes_.size()<MaxLikes)likes_.push_back(k);}
    // What each player's game was handed per area; a world file from before has none.
    picks_.clear();
    for(auto& p:v.get("picks").items()){
        const std::string player=p.get("player").string();auto& mine=picks_[player];
        if(!playerById(player)||!p.get("area").isInt()||!p.get("asked").isInt()||!p.get("ids").isArray()||p.get("ids").items().empty()||p.get("ids").items().size()>MaxPicksPerArea
           ||mine.count(p.get("area").integer())||mine.size()>=MaxPickAreas)throw std::runtime_error("world file: bad picks");
        Picks k;k.asked=p.get("asked").integer();
        for(auto& id:p.get("ids").items()){if(!id.isString()||!objectIdText(id.string()))throw std::runtime_error("world file: bad picks");k.ids.push_back(id.string());}
        mine[p.get("area").integer()]=k;}
    // Roads paved together: what each player put into each paver, and the likes for it; a world file from before has
    // neither.
    devoted_.clear();highwayLikes_.clear();
    if(v.has("highway")&&!v.get("highway").isArray())throw std::runtime_error("world file: bad highway");
    for(auto& h:v.get("highway").items()){
        const std::string player=h.get("player").string();const int64_t cid=h.get("cid").integer(-1),rid=h.get("rid").integer(-1),n=h.get("n").integer(-1);
        if(!playerById(player)||!h.get("cid").isInt()||!h.get("rid").isInt()||!h.get("n").isInt()
           ||cid<1||cid>MaxPaverId||rid<0||rid>=HighwayResources||n<1||n>MaxHighwayTotal)throw std::runtime_error("world file: bad highway");
        auto& mine=devoted_[player];
        if(mine.count({cid,rid})||mine.size()>=MaxHighwayKeys)throw std::runtime_error("world file: bad highway");
        mine[{cid,rid}]=n;}
    if(v.has("highway_likes")&&!v.get("highway_likes").isArray())throw std::runtime_error("world file: bad highway likes");
    for(auto& l:v.get("highway_likes").items()){
        const std::string player=l.get("player").string();const int64_t n=l.get("likes").integer(-1);
        if(!playerById(player)||!l.get("likes").isInt()||n<1||n>MaxHighwayTotal||highwayLikes_.count(player))throw std::runtime_error("world file: bad highway likes");
        highwayLikes_[player]=n;}
    // Lost cargo: each mission as lostcargo.h reads one, with what the server added; a world file from before has none.
    missions_.clear();
    if(v.has("missions")&&!v.get("missions").isArray())throw std::runtime_error("world file: bad missions");
    for(auto& e:v.get("missions").items()){
        lost::Mission m;const std::string why=lost::read(e,m);
        m.id=e.get("id").string();m.creator=e.get("cr").string();m.worker=e.get("wkr").string();m.state=e.get("pr").string();
        m.did=e.get("did").integer(-1);m.registered=e.get("registered").integer();m.expires=e.get("expires").integer();m.delivered=e.get("delivered").integer();
        m.deliveredBy=e.get("delivered_by").string();m.asCargo=e.get("as_cargo").boolean();m.stamp=++stamps_;
        if(!lost::detail::location(e.get("ddi"),m.ddi)||!why.empty()||m.id.empty()||m.id.size()>lost::MaxTextBytes||!playerById(m.creator)||!lost::named(lost::states(),m.state)
           ||m.worker.size()>lost::MaxTextBytes||m.deliveredBy.size()>lost::MaxTextBytes||missions_.count(m.id)||missions_.size()>=lost::MaxMissions)
            throw std::runtime_error("world file: bad missions");
        missions_[m.id]=m;}
    // Wasted cargo: each case as the game reads one, with when it was put; a world file from before has none. Read in
    // the order put (the ids say nothing of it), so the caps drop the oldest first after a restart too.
    wasted_.clear();
    if(v.has("wasted")&&(!v.get("wasted").isArray()||v.get("wasted").items().size()>wasted::MaxWasted))throw std::runtime_error("world file: bad wasted cargo");
    {std::vector<wasted::Bag> bags;
     for(auto& e:v.get("wasted").items()){
        wasted::Bag b;b.id=e.get("bid").string();b.creator=e.get("uid").string();b.qid=e.get("qid").integer(-1);b.put=e.get("put").integer(-1);
        if(!wasted::readCase(e.get("wb"),b)||!objectIdText(b.id)||!playerById(b.creator)||!e.get("qid").isInt()||b.qid<0||b.qid>wasted::MaxQpid||!e.get("put").isInt()||b.put<0)
            throw std::runtime_error("world file: bad wasted cargo");
        bags.push_back(b);}
     std::stable_sort(bags.begin(),bags.end(),[](const wasted::Bag& a,const wasted::Bag& b){return a.put<b.put;});
     for(auto& b:bags){b.stamp=++stamps_;if(!wasted_.emplace(b.id,b).second)throw std::runtime_error("world file: bad wasted cargo");}}
    footpathsLoad(v);   // footpaths walked together; a world file from before has none
    togetherBook_.load(v.get("together"),[this]{return ++stamps_;});   // deliveries made together (together.h)
    dirty_=!hadId;
}
// ---- Linked servers: filters, the travelling form of an object, export, import, forget.
bool serverIdText(const std::string& s){return lettersAndDigits(s,4,32);}
bool objectIdText(const std::string& s){return lettersAndDigits(s,2,64);}
Filter parseFilter(const std::string& text){
    Filter f;std::string all=trim(text);
    if(all=="all")return f;
    if(all=="none"){f.none=true;return f;}
    if(all.empty())bad("filter: empty (write all, none or terms such as types=l,r;areas=226)");
    std::set<std::string> seen;
    for(auto& term:split(all,';')){
        auto eq=term.find('=');if(eq==std::string::npos)bad("filter: '"+term+"' is not key=value");
        std::string key=trim(term.substr(0,eq)),value=trim(term.substr(eq+1));
        if(!seen.insert(key).second)bad("filter: "+key+" is given twice");
        if(value.empty())bad("filter: "+key+" has no value");
        if(key=="types"){
            for(auto& t:split(value,',')){
                std::string letter;
                if(t.size()==1&&t[0]>='a'&&t[0]<='z')letter=t;
                else for(auto& n:TypeNames)if(t==n.first)letter=std::string(1,n.second);
                if(letter.empty())bad("filter: unknown object type '"+t+"'");
                f.types.insert(letter);}}
        else if(key=="owners"){
            for(auto& o:split(value,',')){if(o.empty()||o.size()>MaxNameBytes)bad("filter: bad owner");f.owners.insert(o);}}
        else if(key=="areas"){
            for(auto& a:split(value,',')){int64_t n=0;if(!wholeNumber(a,n))bad("filter: area '"+a+"' is not a number");f.areas.insert(n);}}
        else if(key=="max-age"){
            int64_t n=0;char unit=value.back();int64_t scale=unit=='s'?1:unit=='m'?60:unit=='h'?3600:unit=='d'?86400:0;
            if(!scale||!wholeNumber(value.substr(0,value.size()-1),n)||n<0||n>1000000)bad("filter: max-age is a number and s, m, h or d (30d)");
            f.maxAgeSeconds=n*scale;}
        else if(key=="likes"||key=="imported"){
            if(value!="yes"&&value!="no")bad("filter: "+key+" is yes or no");
            (key=="likes"?f.likes:f.imported)=value=="yes";}
        else bad("filter: unknown term '"+key+"'");}
    return f;
}
bool passes(const Filter& f,const Shared& s,bool imported,int64_t now){
    if(f.none)return false;
#ifndef MUTANT_LINK_PASS_IMPORTED
    if(imported&&!f.imported)return false;
#else
    (void)imported;
#endif
#ifndef MUTANT_LINK_FILTER_TYPE
    if(!f.types.empty()&&!f.types.count(s.type()))return false;
#endif
#ifndef MUTANT_LINK_FILTER_OWNER
    if(!f.owners.empty()&&!f.owners.count(s.creator)&&(s.name.empty()||!f.owners.count(s.name)))return false;
#endif
#ifndef MUTANT_LINK_FILTER_AREA
    if(!f.areas.empty()&&!f.areas.count(s.area()))return false;
#endif
#ifndef MUTANT_LINK_FILTER_AGE
    if(f.maxAgeSeconds>=0&&now-s.updated>f.maxAgeSeconds)return false;
#else
    (void)now;
#endif
    return true;
}
json::Value writeShared(const Shared& s){
    Value v=Value::object();v.set("server",s.server);v.set("id",s.id);v.set("creator",s.creator);v.set("name",s.name);v.set("updated",s.updated);v.set("likes",s.likes);v.set("post",s.post);
    if(!s.home.empty())v.set("home",s.home);   // only when its server has a display name: the form from before otherwise
    return v;}
Shared readShared(const json::Value& v){
    // Seven fields, or eight with `home` (since display names): a document from before is read as it was.
    if(!v.isObject()||!(v.members().size()==7||(v.members().size()==8&&v.has("home"))))bad("import: an object is not in the export form");
    if(v.has("home")&&(!v.get("home").isString()||v.get("home").string().empty()||v.get("home").string().size()>MaxNameBytes||!utf8Text(v.get("home").string())))
        bad("import: an object's home server name is not a name");
    for(const char* k:{"server","id","creator","name"})if(!v.get(k).isString())bad(std::string("import: an object has no ")+k);
    Shared s;s.server=v.get("server").string();s.id=v.get("id").string();s.creator=v.get("creator").string();s.name=v.get("name").string();
    if(!serverIdText(s.server))bad("import: bad origin server id");
    if(!objectIdText(s.id))bad("import: bad object id");
    if(!lettersAndDigits(s.creator,1,64,"_"))bad("import: bad builder id");
    if(s.name.size()>MaxNameBytes)bad("import: builder name too long");
    for(unsigned char c:s.name)if(c<0x20||c==0x7f)bad("import: control character in a builder name");
    if(!v.get("updated").isInt()||!v.get("likes").isInt())bad("import: an object's time or likes is not a whole number");
    s.updated=v.get("updated").integer();s.likes=v.get("likes").integer();
    if(s.updated<0||s.likes<0||s.likes>1000000000000ll)bad("import: an object's time or likes is out of range");
    s.post=v.get("post");s.home=v.get("home").string();
    if(!s.post.isObject())bad("import: an object has no data");
    const Value& t=s.post.get("t");
    if(!t.isString()||t.string().size()!=1||t.string()[0]<'a'||t.string()[0]>'z')bad("import: object type must be one letter");
    if(s.post.has("q")&&!s.post.get("q").isInt())bad("import: an object's area is not a number");
#ifndef MUTANT_LINK_SIZE
    if(s.post.dump().size()>MaxSharedPostBytes)bad("import: an object is too large");
#endif
    return s;
}
void World::setServerId(const std::string& id){
    std::lock_guard<std::mutex> g(lock_);if(!serverIdText(id))bad("server id: 4 to 32 letters and digits");
    serverId_=id;dirty_=true;}
void World::setName(const std::string& n){
    if(!n.empty()&&!serverNameText(n))bad("server name: 1 to "+std::to_string(MaxHomeChars)+" characters (at most "+std::to_string(MaxHomeBytes)+" bytes of UTF-8), no control characters, no space at either end");
    std::lock_guard<std::mutex> g(lock_);
    if(name_!=n){name_=n;dirty_=true;++changes_;note(n.empty()?"no server name":"server name "+n);}   // what an export carries changed
}
void World::setLinkName(const std::string& server,const std::string& n){std::lock_guard<std::mutex> g(lock_);if(serverIdText(server)&&!n.empty())linkNames_[server]=n;}
std::string World::homeLocked(const std::string& server,const std::string& given) const {
    if(!given.empty())return given;
    auto l=linkNames_.find(server);if(l!=linkNames_.end())return l->second;
    return server.substr(0,HomeIdChars);
}
std::string World::homeName(const std::string& server) const {
    std::lock_guard<std::mutex> g(lock_);
    for(auto& o:objects_)if(o.second.originServer==server&&!o.second.home.empty())return homeLocked(server,o.second.home);   // what it calls itself
    return homeLocked(server,{});
}
Shared World::sharedOf(const Object& o) const {
    Shared s;bool imported=!o.originServer.empty();
    s.server=imported?o.originServer:serverId_;s.id=imported?o.originId:o.id;s.creator=o.creator;s.updated=o.updated;s.likes=o.likes;s.post=servedPost(o.post);
    s.home=imported?o.home:name_;   // an import passes on what its first server said of itself, nothing made up here
    if(imported)s.name=o.originName;else if(o.remnant)s.name=o.name;else if(auto* p=playerById(o.creator))s.name=p->name;else s.name=o.name;
    return s;
}
json::Value World::exportObjects(const Filter& f,const std::string& forServer,int64_t now,const std::string& after,size_t limit,size_t bytes) const {
    std::lock_guard<std::mutex> g(lock_);
    Value out=Value::object();out.set("format",1);out.set("kind",DocumentKind);out.set("server",serverId_);out.set("time",now);out.set("version",versionLocked());
    Value list=Value::array();bool more=false;std::string next;size_t size=0;
    for(auto it=after.empty()?objects_.begin():objects_.upper_bound(after);it!=objects_.end();++it){
        const Object& o=it->second;bool imported=!o.originServer.empty();
#ifndef MUTANT_POLICY_EXPORT_PENDING
        if(!o.share.empty())continue;   // kept or held for its builder, or waiting: nobody else is handed it, nor is another server
#endif
#ifndef MUTANT_LINK_ECHO
        // Never back to where it came from, whatever the filter says.
        if(imported&&!forServer.empty()&&(o.originServer==forServer||o.via==forServer))continue;
#endif
        Shared s=sharedOf(o);
        if(!passes(f,s,imported,now))continue;
        if(!f.likes)s.likes=0;
        // What the other side would refuse never leaves: an object of a shape or size the travelling form does not allow.
        if(!objectIdText(s.id)||s.type().size()!=1||s.type()[0]<'a'||s.type()[0]>'z'||(s.post.has("q")&&!s.post.get("q").isInt()))continue;
        if(s.name.size()>MaxNameBytes)s.name.clear();
        if(s.home.size()>MaxNameBytes||!utf8Text(s.home))s.home.clear();
        Value v=writeShared(s);size_t n=v.dump().size();
        if(s.post.dump().size()>MaxSharedPostBytes)continue;
        if(list.items().size()>=limit||(size+n>bytes&&!list.items().empty())){more=true;break;}
        size+=n;list.push(std::move(v));next=it->first;}
    out.set("objects",list);out.set("more",more);out.set("next",next);return out;
}
std::string World::importedId(char type,const std::pair<std::string,std::string>& origin) const {
#ifdef MUTANT_LINK_KEEP_ID
    (void)type;return origin.second;
#else
    // The game's own shape (the type letter and 12 characters), made from where the object was first built: the same
    // origin gets the same id here every time, and an id that is taken (by anything) is stepped past.
    for(uint64_t n=0;;++n){
        std::string id(1,type);
        uint64_t a=common::fnv1a64Seeded(origin.first+"/"+origin.second,n*0x9e3779b97f4a7c15ull),b=common::fnv1a64Seeded(origin.second+"/"+origin.first,~n*0xbf58476d1ce4e5b9ull);
        for(int i=0;i<6;++i){id+=Digits62[a%62];a/=62;}
        for(int i=0;i<6;++i){id+=Digits62[b%62];b/=62;}
        if(!objects_.count(id))return id;}
#endif
}
ImportResult World::importObjects(const json::Value& document,const Filter& f,bool prune,int64_t now){
    if(!document.isObject()||document.get("format").integer()!=1||document.get("kind").string()!=DocumentKind)bad("import: not an export of OpenStrand server objects (format 1)");
    if(!document.get("server").isString()||!document.get("objects").isArray())bad("import: no server id or no object list");
    std::vector<Shared> list;
    for(auto& v:document.get("objects").items()){
#ifndef MUTANT_LINK_STRICT
        list.push_back(readShared(v));
#else
        try{list.push_back(readShared(v));}catch(const std::exception&){}
#endif
    }
    return importShared(document.get("server").string(),list,f,prune,now);
}
ImportResult World::importShared(const std::string& via,const std::vector<Shared>& list,const Filter& f,bool prune,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    using Key=std::pair<std::string,std::string>;
    if(!serverIdText(via))bad("import: bad server id");
    if(via==serverId_)bad("import: this is this server's own export");
    ImportResult r;std::set<Key> listed,kept;std::vector<const Shared*> take;size_t adds=0;
    for(auto& s:list){
        Key k{s.server,s.id};
        if(!listed.insert(k).second)bad("import: an object is listed twice");
#ifndef MUTANT_LINK_IMPORT_OWN
        if(s.server==serverId_){++r.own;continue;}   // built here: it is already here, or was removed here
#endif
        if(!passes(f,s,s.server!=via,now)){++r.filtered;continue;}
        kept.insert(k);take.push_back(&s);if(!byOrigin_.count(k))++adds;}
    size_t have=0;for(auto& o:objects_)if(o.second.via==via)++have;
#ifndef MUTANT_LINK_CAP
    if(prune?take.size()>MaxImportedPerServer:have+adds>MaxImportedPerServer)bad("import: too many objects from one server");
#endif
    for(auto* s:take){
        Key k{s->server,s->id};int64_t likes=f.likes?s->likes:0;
        auto found=byOrigin_.find(k);
#ifdef MUTANT_LINK_DUPLICATE
        found=byOrigin_.end();
#endif
        if(found!=byOrigin_.end()&&!objects_.count(found->second)){byOrigin_.erase(found);found=byOrigin_.end();}
        if(found!=byOrigin_.end()){
            Object& o=objects_.find(found->second)->second;
            if(o.id[0]==s->type()[0]){
                // Held already. From another server than the one it was taken from, only a newer state replaces it.
                if(o.via!=via&&s->updated<=o.updated){++r.unchanged;continue;}
                if(o.updated==s->updated&&o.originLikes==likes&&o.creator==s->creator&&o.originName==s->name&&o.home==s->home&&o.post.dump()==s->post.dump()){++r.unchanged;continue;}
#ifndef MUTANT_LINK_LIKES
                o.likes=std::max<int64_t>(0,o.likes+likes-o.originLikes);   // the likes given here stay
#else
                o.likes=likes;
#endif
                o.originLikes=likes;o.creator=s->creator;o.originName=s->name;o.home=s->home;o.updated=s->updated;o.post=s->post;touch(o);++r.updated;continue;}
            dropped(found->second);objects_.erase(found->second);byOrigin_.erase(found);   // another kind now: another id (the id says the kind)
        }
        Object o;o.id=importedId(s->type()[0],k);o.creator=s->creator;o.post=s->post;o.updated=s->updated;o.likes=o.originLikes=likes;
        o.originServer=k.first;o.originId=k.second;o.via=via;o.originName=s->name;o.home=s->home;touch(o);
        byOrigin_[k]=o.id;objects_[o.id]=std::move(o);++r.added;}
#ifndef MUTANT_LINK_NO_PRUNE
    if(prune)for(auto it=objects_.begin();it!=objects_.end();){
        if(it->second.via==via&&!kept.count({it->second.originServer,it->second.originId})){byOrigin_.erase({it->second.originServer,it->second.originId});dropped(it->first);it=objects_.erase(it);++r.removed;}
        else ++it;}
#endif
    if(r.added||r.updated||r.removed){dirty_=true;++changes_;}
    return r;
}
size_t World::forget(const std::string& server){
    std::lock_guard<std::mutex> g(lock_);size_t n=0;
    for(auto it=objects_.begin();it!=objects_.end();){
        const Object& o=it->second;
#ifndef MUTANT_LINK_FORGET_ANY
        bool gone=!o.originServer.empty()&&(o.originServer==server||o.via==server);
#else
        bool gone=!o.originServer.empty();
#endif
        if(gone){byOrigin_.erase({o.originServer,o.originId});dropped(it->first);it=objects_.erase(it);++n;}else ++it;}
    if(n){dirty_=true;++changes_;note("forgot "+std::to_string(n)+" objects of server "+server);}
    return n;
}
std::vector<World::Origin> World::origins() const {
    std::lock_guard<std::mutex> g(lock_);std::map<std::pair<std::string,std::string>,size_t> count;
    for(auto& o:objects_)if(!o.second.originServer.empty())++count[{o.second.originServer,o.second.via}];
    std::vector<Origin> out;for(auto& c:count)out.push_back({c.first.first,c.first.second,c.second});return out;
}
Reply World::linkPull(const Filter& f,const std::string& body,int64_t now) const {
    std::string server,have,after;
    try{
        if(body.size()>MaxLinkRequestBytes)bad("too long");
        Value in=json::parseBody(body);
        if(!in.isObject())bad("not an object");
        for(auto& m:in.members())if(m.first!="format"&&m.first!="server"&&m.first!="have"&&m.first!="after")bad("unknown field");
        if(!in.get("format").isInt()||in.get("format").integer()!=1)bad("format");
        for(const char* k:{"server","have","after"})if(!in.get(k).isString())bad(k);
        server=in.get("server").string();have=in.get("have").string();after=in.get("after").string();
        if(!serverIdText(server)||have.size()>64||(!after.empty()&&!objectIdText(after)))bad("value");
    }catch(const std::exception& e){note(std::string("link request refused: ")+e.what());return refuse(400,"bad-link","link request refused");}
    {std::lock_guard<std::mutex> g(lock_);
     if(server==serverId_){note("link request refused: the asking server has this server's id");return refuse(400,"bad-link","link request refused");}
     if(!have.empty()&&after.empty()&&have==versionLocked()){
         Value same=Value::object();same.set("format",1);same.set("kind",DocumentKind);same.set("server",serverId_);same.set("version",versionLocked());same.set("same",true);return ok(same);}}
    return ok(exportObjects(f,server,now,after,LinkPageObjects,LinkPageBytes));
}
// ---- Which objects a game is handed (README, "Which objects a game is handed").
Curated curate(const std::string& player,int64_t area,const std::map<std::string,int64_t>* counts,const std::vector<Candidate>& candidates,
               const std::vector<std::string>& previous,const Policy& policy,const std::set<std::string>& friends,
               const std::set<std::string>& contracts){
    // Who may be handed what: every player's shared objects of this area, never the asker's own (by the builder the
    // games are told: what he imported from a collection is told as another builder's, ../docs/COLLECTIONS.md).
    // Whose an object is (`owner`): its builder, or the importer of a structure from a collection.
    auto owner=[](const Candidate& c)->const std::string&{return c.owner.empty()?c.creator:c.owner;};
    std::vector<const Candidate*> pool;std::map<std::string,const Candidate*> byId;
    for(auto& c:candidates){
        if(c.area!=area)continue;
#if !defined(MUTANT_WORLD_OWN)&&!defined(MUTANT_CURATE_OWN)
        if(c.creator==player)continue;
#endif
        // Kept, held or waiting: nobody's but its owner's. His own builds are gone already; what is left of his is what
        // he imported, which only the server has, so he is handed it in any state (it is his, as getQpidObjects says).
#ifndef MUTANT_CURATE_UNSHARED
#ifndef MUTANT_COLLECTION_UNSHARED_HIDDEN
        if(!c.shared&&owner(c)!=player)continue;
#else
        if(!c.shared)continue;
#endif
#endif
        pool.push_back(&c);byId[c.id]=&c;}
    // The order: newest first; with `liked`, the asker's friends first, then the most liked, then the newest. Before all of
    // it, the builders he has a strand contract with.
    const bool liked=policy.order=="liked";
    auto contracted=[&](const Candidate& c){
#ifndef MUTANT_CONTRACTS_CURATE
        return contracts.count(owner(c))>0;
#else
        (void)c;return false;
#endif
    };
    std::stable_sort(pool.begin(),pool.end(),[&](const Candidate* a,const Candidate* b){
        if(contracted(*a)!=contracted(*b))return contracted(*a);
#ifndef MUTANT_CURATE_ORDER
        if(liked){bool fa=friends.count(owner(*a))>0,fb=friends.count(owner(*b))>0;if(fa!=fb)return fa;if(a->likes!=b->likes)return a->likes>b->likes;}
        if(a->updated!=b->updated)return a->updated>b->updated;
#else
        (void)liked;
#endif
        return a->id<b->id;});
    Curated out;std::set<std::string> taken;std::map<std::string,int64_t> left;if(counts)left=*counts;
    std::map<std::pair<std::string,std::string>,int64_t> byBuilder;std::map<std::string,std::vector<const Candidate*>> placed;
    auto room=[&](const Candidate& c){
        if(!counts)return true;
        auto l=left.find(c.type);
#ifndef MUTANT_CURATE_COUNTS
        return l!=left.end()&&l->second>0;
#else
        return l!=left.end()&&l->second>=0;
#endif
    };
    auto take=[&](const Candidate& c){out.handed.push_back(c.id);taken.insert(c.id);if(counts)--left[c.type];++byBuilder[{c.type,owner(c)}];if(c.placed)placed[c.type].push_back(&c);};
    // What this game was handed here before comes first, as long as it is still there and shared; a contracted builder's
    // objects before it (what was handed of them before first), so a contract made since takes room from the others.
    auto before=[&](bool ofContracts){
#ifndef MUTANT_CURATE_UNSTABLE
        for(auto& id:previous){auto f=byId.find(id);if(f!=byId.end()&&!taken.count(id)&&contracted(*f->second)==ofContracts&&room(*f->second))take(*f->second);}
#else
        (void)ofContracts;
#endif
    };
    auto rest=[&](bool ofContracts){
        for(auto* c:pool){
            if(contracted(*c)!=ofContracts)continue;
            if(taken.count(c->id)||!room(*c))continue;
#ifndef MUTANT_CURATE_BUILDER_CAP
            // No one builder fills a kind of an area.
            if(policy.perBuilder>0&&byBuilder[{c->type,owner(*c)}]>=policy.perBuilder)continue;
#endif
#ifndef MUTANT_CURATE_SPREAD
            // The game fails an object placed too close to another of its kind: one farther away is handed instead.
            if(policy.spread>0&&c->placed){
                bool near=false;double d2=double(policy.spread)*double(policy.spread);
                for(auto* o:placed[c->type]){double dx=c->x-o->x,dy=c->y-o->y,dz=c->z-o->z;if(dx*dx+dy*dy+dz*dz<d2){near=true;break;}}
                if(near)continue;}
#endif
            take(*c);}};
    if(!contracts.empty()){before(true);rest(true);}
    before(false);rest(false);
    // Remembered for next time: what was handed now, then what was handed before and is still there (a kind the game
    // did not ask for this time, or fewer of it).
    out.remember=out.handed;
    for(auto& id:previous)if(out.remember.size()<MaxPicksPerArea&&byId.count(id)&&!taken.count(id)){out.remember.push_back(id);taken.insert(id);}
    if(out.remember.size()>MaxPicksPerArea)out.remember.resize(MaxPicksPerArea);
    return out;
}
Candidate World::candidateOf(const Object& o) const {
    Candidate c;const Value& p=o.post;
    c.id=o.id;c.creator=shownCreator(o);c.owner=o.creator;c.type=p.get("t").string();c.area=p.get("q").integer();c.updated=o.updated;c.likes=o.likes;c.shared=o.share.empty();
    // The game's own reading: l / 10^exp, and an exp of zero or less counts as 2 (mod/game_offsets.md).
    if(p.get("px").isInt()&&p.get("py").isInt()&&p.get("pz").isInt()){
        int64_t e=p.get("exp").integer();if(e<=0)e=2;if(e>18)e=18;double scale=std::pow(10.0,double(e));
        c.placed=true;c.x=double(p.get("px").integer())/scale;c.y=double(p.get("py").integer())/scale;c.z=double(p.get("pz").integer())/scale;}
    return c;
}
void World::remember(const std::string& player,int64_t area,const std::vector<std::string>& ids,int64_t now){
    auto mine=picks_.find(player);
    if(ids.empty()){
        if(mine!=picks_.end()&&mine->second.erase(area)){dirty_=true;if(mine->second.empty())picks_.erase(mine);}
        return;}
    auto& areas=picks_[player];auto& p=areas[area];
    if(p.ids!=ids){p.ids=ids;dirty_=true;}
    p.asked=now;
#ifndef MUTANT_CURATE_UNBOUNDED
    // Bounded: the areas this player asked for longest ago are forgotten first.
    while(areas.size()>MaxPickAreas){
        auto oldest=areas.end();
        for(auto it=areas.begin();it!=areas.end();++it)if(it->first!=area&&(oldest==areas.end()||it->second.asked<oldest->second.asked))oldest=it;
        areas.erase(oldest);dirty_=true;}
#endif
}
// ---- Server policy (README, "Server policy"): presets, settings, the players' choices, withdrawal, moderation.
Policy presetPolicy(const std::string& name){
    Policy p;p.preset=name;
#ifdef MUTANT_STORYSAVE_DEFAULT
    p.storySave="off";
#endif
#ifdef MUTANT_STORY_POLICY_PRESET
    p.storyCases="on";
#endif
#ifdef MUTANT_CUTSCENE_PRESET
    p.cutsceneSkip="majority";
#endif
#ifdef MUTANT_CUTPLAN_PRESET_EACH
    p.cutsceneSkip="each";
#endif
#ifdef MUTANT_CUTWATCH_PRESET
    p.cutsceneWatch="off";
#endif
    if(name=="friends")return p;
    p.storySave="off";p.groupStory="off";
#ifndef MUTANT_JOURNAL_UNDO_PUBLIC
    p.cargoUndo="off";   // among strangers it would copy cargo
#endif
    if(name=="solo"){p.stats="own";p.players=1;p.board="off";p.chat="off";p.map="off";p.cargo="off";p.enemies="off";p.footpaths="nobody";p.lockers="off";p.together="off";return p;}
    // Everyone on a public server sees the same world: the server's. Friends and a solo server keep what each save holds.
    if(name=="public"){p.stats="own";p.chat="quick";p.map="off";p.world="server";p.join="open";p.build="members";p.acceptOffers="review";p.limit=200;p.withdrawal="stay";p.order="liked";p.perBuilder=3;p.identity="keys";p.nearCap=16;p.challenges="members";p.jobs="members";p.jobActions="enemies";p.importWho="members";
        p.footpaths="members";p.footpathDays=14;return p;}
    bad("policy: unknown preset '"+name+"' (friends, solo or public)");
}
bool validPlayStyle(const std::string& v){
#ifdef MUTANT_PLAY_STYLE_FORM
    return true;
#endif
    if(v=="players")return true;
    if(v.size()>MaxPlayStyle)return false;
    size_t at=v.find('+');std::string style=v.substr(0,at);
    if(!oneOf(style,{"story","together","own","everything"}))return false;
    while(at!=std::string::npos){
        auto next=v.find('+',at+1);auto part=v.substr(at+1,next==std::string::npos?std::string::npos:next-at-1);
        auto eq=part.find('=');if(eq==0||eq==std::string::npos||eq+1>=part.size())return false;
        for(size_t i=0;i<part.size();++i){char c=part[i];if(i!=eq&&!((c>='a'&&c<='z')||(c>='0'&&c<='9')||(c=='_'&&i<eq)))return false;}
        at=next;
    }
    return true;
}
void setPolicy(Policy& p,const std::string& keyValue){
    auto eq=keyValue.find('=');if(eq==std::string::npos)bad("policy: '"+keyValue+"' is not KEY=VALUE");
    const std::string key=trim(keyValue.substr(0,eq)),value=trim(keyValue.substr(eq+1));
    auto pick=[&](std::string& field,std::initializer_list<const char*> allowed){
#ifdef MUTANT_STORYSAVE_RULES
        if(key=="story_save"||key=="story_start"){field=value;return;}
#endif
#ifdef MUTANT_EARLY_RULE
        if(key=="story_early_finish"){field=value;return;}
#endif
#ifdef MUTANT_STORY_POLICY_UNKNOWN
        if(key=="story_cases"){field=value;return;}
#endif
#ifdef MUTANT_CUTSCENE_UNKNOWN
        if(key=="cutscene_skip"){field=value;return;}
#endif
#ifdef MUTANT_CUTWATCH_UNKNOWN
        if(key=="cutscene_watch"){field=value;return;}
#endif
#ifdef MUTANT_STORY_LEAD_UNKNOWN
        if(key=="story_lead"){field=value;return;}
#endif
        if(oneOf(value,allowed)){field=value;return;}
        std::string list;for(auto a:allowed)list+=std::string(list.empty()?"":", ")+a;bad("policy: "+key+" is one of "+list);};
    auto number=[&](int64_t& field,int64_t least,int64_t most){
        int64_t n=0;if(!wholeNumber(value,n)||n<least||n>most)bad("policy: "+key+" is a number from "+std::to_string(least)+" to "+std::to_string(most));field=n;};
    if(key=="join")pick(p.join,{"invite","open"});
    else if(key=="build")pick(p.build,{"everyone","members","nobody"});
    else if(key=="accept_offers")pick(p.acceptOffers,{"auto","review","never"});
    else if(key=="withdrawal")pick(p.withdrawal,{"stay","go"});
    else if(key=="offer_builds")pick(p.offerBuilds,{"yes","no","ask"});
    else if(key=="offer_old")pick(p.offerOld,{"yes","no"});
    else if(key=="limit")number(p.limit,0,int64_t(MaxObjectsPerPlayer));
    else if(key=="players")number(p.players,1,int64_t(MaxAccounts));
    else if(key=="order")pick(p.order,{"newest","liked"});
    else if(key=="per_builder")number(p.perBuilder,0,1000);
    else if(key=="spread")number(p.spread,0,1000);
    else if(key=="identity")pick(p.identity,{"none","keys"});
    else if(key=="near_cap")number(p.nearCap,0,MaxNearCap);
    else if(key=="jobs")pick(p.jobs,{"everyone","members","owner","nobody"});
    else if(key=="job_actions")pick(p.jobActions,{"message","weather","enemies","boss"});
    else if(key=="job_saves")pick(p.jobSaves,{"on","off"});
    else if(key=="job_fallback")pick(p.jobFallback,{"on","off"});
    else if(key=="job_board")pick(p.jobBoard,{"on","off"});
    else if(key=="open_play")pick(p.openPlay,{"off","on"});
    else if(key=="job_events")number(p.jobEvents,0,120);
    else if(key=="homes")number(p.homes,0,20);
    else if(key=="passers")number(p.passers,0,12);
    else if(key=="ready_world")pick(p.readyWorld,{"on","off"});
    else if(key=="hostile")pick(p.hostile,{"off","on"});
    else if(key=="friendly_fire")pick(p.friendlyFire,{"off","on"});
    else if(key=="hostile_damage")pick(p.hostileDamage,{"job","stamina","full"});
    else if(key=="hostile_hit_cap")number(p.hostileHitCap,1,1000);
    else if(key=="hostile_budget")number(p.hostileBudget,1,10000);
    else if(key=="hostile_round_blood")number(p.hostileRoundBlood,0,1000);
    else if(key=="challenges")pick(p.challenges,{"everyone","members","owner","nobody"});
    else if(key=="import")pick(p.importWho,{"everyone","members","owner","nobody"});
    else if(key=="import_cost")pick(p.importCost,{"free","materials"});
    else if(key=="voice")pick(p.voice,{"on","off"});
    else if(key=="chat")pick(p.chat,{"on","quick","off"});
    else if(key=="cargo")pick(p.cargo,{"on","off"});
    else if(key=="world_cargo")pick(p.worldCargo,{"on","off"});
    else if(key=="mule_restock_minutes")number(p.muleRestockMinutes,0,43200);
    else if(key=="case_absent_seconds")number(p.caseAbsentSeconds,0,2592000);
    else if(key=="enemies")pick(p.enemies,{"on","off"});
    else if(key=="lockers")pick(p.lockers,{"on","off"});
    else if(key=="story_cases")pick(p.storyCases,{"players","off","on"});
    else if(key=="story_save")pick(p.storySave,{"off","on"});
    else if(key=="group_story")pick(p.groupStory,{"off","owner","members","everyone"});
    else if(key=="story_start")pick(p.storyStart,{"players","host_first","host_always","mine","ask"});
    else if(key=="joiner_cargo")pick(p.joinerCargo,{"ask","host","order","merge"});
    else if(key=="joiner_cargo_fallback")pick(p.joinerCargoFallback,{"host","order"});
    else if(key=="cargo_undo")pick(p.cargoUndo,{"on","off"});
    else if(key=="joiner_cargo_gear")pick(p.joinerCargoGear,{"keep","aside"});
    else if(key=="joiner_cargo_timeout_seconds")number(p.joinerCargoTimeout,10,600);
    else if(key=="story_finish")pick(p.storyFinish,{"players","each","together","one","host"});
    else if(key=="story_early_finish")pick(p.storyEarlyFinish,{"players","allow","ask","all"});
    else if(key=="story_lead")pick(p.storyLead,{"players","each","one"});
    else if(key=="cutscene_skip")pick(p.cutsceneSkip,{"players","each","majority","all","host"});
    else if(key=="characters"){
        // The owner's rule on which characters players may appear as (common/characters.h): all, recommended, sam or a list of keys.
        // Kept in its canonical text; a bad word is named and changes nothing.
#ifdef MUTANT_POLICY_CHARACTERS_ANY
        p.characters=value;return;
#endif
        characters::Rule r;std::string why;
        if(!characters::parseRule(value,r,why))bad("policy: characters is all, recommended, sam or a comma list of character keys ("+why+")");
#ifdef MUTANT_POLICY_CHARACTERS_NO_SAM
        if(r.kind==characters::Rule::Kind::List)r.ids.erase(std::remove(r.ids.begin(),r.ids.end(),characters::SamId),r.ids.end());
#endif
        p.characters=characters::formatRule(r);
    }
    else if(key=="cutscene_watch")pick(p.cutsceneWatch,{"players","off","near","anywhere"});
    else if(key=="play_style"){if(!validPlayStyle(value))bad("policy: play_style is players, or story, together, own or everything with +key=value parts");p.playStyle=value;}
    else if(key=="together")pick(p.together,{"on","off"});   // deliveries made together (together.h)
    else if(key=="rankings")pick(p.rankings,{"on","off"});
    else if(key=="map")pick(p.map,{"on","off"});
    else if(key=="world")pick(p.world,{"save","server"});
    else if(key=="free_build")pick(p.freeBuild,{"off","on"});
    else if(key=="powers")pick(p.powers,{"jobs","on"});
    else if(key=="stats")pick(p.stats,{"everyone","own"});
    else if(key=="dashboard")pick(p.dashboard,{"owner","players","off"});
    else if(key=="travel")pick(p.travel,{"everyone","friends","nobody"});
    else if(key=="travel_cases")number(p.travelCases,0,1000);
    else if(key=="travel_cooldown")number(p.travelCooldown,10,3600);
    else if(key=="test_mode")pick(p.testMode,{"off","on"});
    else if(key=="footpaths")pick(p.footpaths,{"everyone","members","nobody"});
    else if(key=="footpath_days")number(p.footpathDays,0,footpaths::MaxDays);
    else if(key=="board")pick(p.board,{"on","off"});
    else if(key=="contracts")pick(p.contracts,{"on","off"});
    else if(key=="player_rate")number(p.playerRate,0,10000);
    else if(key=="player_burst")number(p.playerBurst,1,100000);
    else if(key=="new_accounts")number(p.newAccounts,0,int64_t(MaxAccounts));
    else if(key=="account_window")number(p.accountWindow,1,604800);
    else bad("policy: unknown setting '"+key+"' (join, build, accept_offers, limit, withdrawal, players, offer_builds, offer_old, order, per_builder, spread, identity, near_cap, challenges, jobs, job_actions, job_saves, job_fallback, job_board, open_play, job_events, homes, passers, ready_world, hostile, friendly_fire, import, import_cost, chat, map, world, cargo, cargo_undo, free_build, powers, enemies, lockers, together, story_cases, story_finish, cutscene_skip, cutscene_watch, story_early_finish, play_style, test_mode, footpaths, footpath_days, stats, dashboard, voice, travel, travel_cases, travel_cooldown, board, contracts, rankings, player_rate, player_burst, new_accounts, account_window, hostile_damage, hostile_hit_cap, hostile_budget, hostile_round_blood, story_lead, characters)");
}
std::vector<std::pair<std::string,std::string>> policyItems(const Policy& p){
    return {{"join",p.join},{"build",p.build},{"accept_offers",p.acceptOffers},{"limit",std::to_string(p.limit)},{"withdrawal",p.withdrawal},
            {"players",std::to_string(p.players)},{"offer_builds",p.offerBuilds},{"offer_old",p.offerOld},
            {"order",p.order},{"per_builder",std::to_string(p.perBuilder)},{"spread",std::to_string(p.spread)},{"identity",p.identity},{"near_cap",std::to_string(p.nearCap)},{"challenges",p.challenges},
            {"import",p.importWho},{"import_cost",p.importCost},{"chat",p.chat},{"map",p.map},{"world",p.world},{"cargo",p.cargo},{"free_build",p.freeBuild},{"enemies",p.enemies},{"lockers",p.lockers},{"together",p.together},{"test_mode",p.testMode},
            {"footpaths",p.footpaths},{"footpath_days",std::to_string(p.footpathDays)},{"stats",p.stats},{"dashboard",p.dashboard},{"voice",p.voice},{"travel",p.travel},{"travel_cases",std::to_string(p.travelCases)},{"travel_cooldown",std::to_string(p.travelCooldown)},{"board",p.board},{"contracts",p.contracts},{"rankings",p.rankings},
             {"jobs",p.jobs},{"job_actions",p.jobActions},{"job_saves",p.jobSaves},{"job_fallback",p.jobFallback},{"job_board",p.jobBoard},{"hostile",p.hostile},{"friendly_fire",p.friendlyFire},{"hostile_damage",p.hostileDamage},{"hostile_hit_cap",std::to_string(p.hostileHitCap)},{"hostile_budget",std::to_string(p.hostileBudget)},{"hostile_round_blood",std::to_string(p.hostileRoundBlood)},
             {"player_rate",std::to_string(p.playerRate)},{"player_burst",std::to_string(p.playerBurst)},{"new_accounts",std::to_string(p.newAccounts)},{"account_window",std::to_string(p.accountWindow)},
             {"story_save",p.storySave},{"cargo_undo",p.cargoUndo},{"group_story",p.groupStory},{"story_start",p.storyStart},{"world_cargo",p.worldCargo},{"story_cases",p.storyCases},{"story_finish",p.storyFinish},{"cutscene_skip",p.cutsceneSkip},{"story_early_finish",p.storyEarlyFinish},{"play_style",p.playStyle},{"case_absent_seconds",std::to_string(p.caseAbsentSeconds)},{"mule_restock_minutes",std::to_string(p.muleRestockMinutes)},{"cutscene_watch",p.cutsceneWatch},{"story_lead",p.storyLead},{"joiner_cargo",p.joinerCargo},{"joiner_cargo_fallback",p.joinerCargoFallback},{"joiner_cargo_gear",p.joinerCargoGear},{"joiner_cargo_timeout_seconds",std::to_string(p.joinerCargoTimeout)},{"open_play",p.openPlay},{"job_events",std::to_string(p.jobEvents)},{"homes",std::to_string(p.homes)},{"passers",std::to_string(p.passers)},{"ready_world",p.readyWorld},{"powers",p.powers},{"characters",p.characters}};
}
void World::setPolicy(const Policy& p){std::lock_guard<std::mutex> g(lock_);policy_=p;dirty_=true;++changes_;}
bool World::handsBack(const Object& o,const std::string& player) const {
    return policy_.world=="server"&&o.creator==player&&o.collection.empty()&&o.originServer.empty()&&!o.remnant;}
bool World::servedTo(const Object& o,const std::string& player) const {
    if(o.creator==player)return true;   // his own, whatever its state (the game never asks a list of those)
#ifndef MUTANT_POLICY_PENDING_SERVED
    if(o.share=="ask"||o.share=="review")return false;
#endif
#ifndef MUTANT_POLICY_OFFER_NO_SERVED
    if(o.share=="kept")return false;
#endif
#ifndef MUTANT_POLICY_HELD_SERVED
    if(o.share=="held")return false;
#endif
    return true;
}
// What the policy says to one more shared object of this player (`counted`: it counts for the limit already, as an
// object that waits does): "" when it may be shared, else build, member or limit.
std::string World::blocked(const Player& p,bool counted) const {
#ifndef MUTANT_POLICY_BUILD_NOBODY
    if(policy_.build=="nobody")return "build";
#endif
#ifndef MUTANT_POLICY_BUILD_MEMBERS
    if(policy_.build=="members"&&!p.member)return "member";
#endif
#ifndef MUTANT_POLICY_LIMIT
    if(policy_.limit>0&&!counted&&offered(p.id)>=size_t(policy_.limit))return "limit";
#else
    (void)counted;
#endif
    return "";
}
size_t World::offered(const std::string& player) const {
    size_t n=0;
    for(auto& o:objects_)if(o.second.creator==player&&o.second.originServer.empty()&&!o.second.remnant&&oneOf(o.second.share,{"","ask","review"}))++n;
    return n;
}
// Roads paved together: a player's paver contributions reach the others exactly while an upload of his would be shared
// at once (his standing yes, a server that takes offers without review, and he may build here). Nobody can be asked
// about a delivery, and there is no review of one; whatever stops them now also stops what he put in before.
bool World::contributes(const Player& p) const {
#ifndef MUTANT_HIGHWAY_CHOICE
    if((p.offerBuilds.empty()?policy_.offerBuilds:p.offerBuilds)!="yes")return false;
#endif
#ifndef MUTANT_HIGHWAY_REVIEW
    if(policy_.acceptOffers!="auto")return false;
#endif
#ifndef MUTANT_HIGHWAY_BUILD
    if(policy_.build=="nobody"||(policy_.build=="members"&&!p.member))return false;
#endif
    return true;
}
std::string World::shareAfterOffer() const {
#ifndef MUTANT_POLICY_REVIEW
    if(policy_.acceptOffers=="review")return "review";
#endif
    return policy_.acceptOffers=="never"?"kept":"";
}
void World::setPlayer(const std::string& id,const std::string& keyValue){
    std::lock_guard<std::mutex> g(lock_);
    Player* p=nullptr;for(auto& q:players_)if(q.second.id==id)p=&q.second;
    if(!p)bad("no player "+id+" on this server (openstrand-server players lists them)");
    auto eq=keyValue.find('=');if(eq==std::string::npos)bad("'"+keyValue+"' is not KEY=VALUE");
    const std::string key=trim(keyValue.substr(0,eq)),value=trim(keyValue.substr(eq+1));
    if(key=="offer_builds"&&oneOf(value,{"yes","no","ask","default"}))p->offerBuilds=value=="default"?"":value;
    else if(key=="offer_old"&&oneOf(value,{"yes","no","default"}))p->offerOld=value=="default"?"":value;
    else if(key=="member"&&oneOf(value,{"yes","no"}))p->member=value=="yes";
    else if(key=="banned"&&oneOf(value,{"yes","no"})){p->banned=value=="yes";byRelayStale_=true;if(p->banned)kickLocked(*p);note(p->id+(p->banned?" banned":" no longer banned"));}
    else bad("'"+keyValue+"': offer_builds=yes|no|ask|default, offer_old=yes|no|default, member=yes|no or banned=yes|no");
    dirty_=true;++changes_;
}
// Kick and ban (README, "Kick and ban"): every session and pass of the player ends at once.
size_t World::kickLocked(Player& p){
    size_t n=0;
#ifndef MUTANT_BAN_KEEP_SESSION
    for(auto it=tokens_.begin();it!=tokens_.end();)if(it->second==p.id){it=tokens_.erase(it);++n;}else ++it;
#endif
#ifndef MUTANT_BAN_RELAY_KEEP
    if(identity::accountIsKey(p.key))evictions_.push_back(p.key);
#endif
#ifndef MUTANT_BAN_KEEP_PASSES
    for(auto* passes:{&tickets_,&relayTokens_,&noticeTokens_,&jobTokens_
#ifndef MUTANT_DASH_REVOKE
        ,&dashboardTokens_
#endif
    })
        for(auto it=passes->begin();it!=passes->end();)if(it->second.account==p.key){it=passes->erase(it);++n;}else ++it;
#endif
#ifndef MUTANT_PINS_KICK
    pins_.forget(p.id);
#endif
#ifndef MUTANT_CUTSCENE_KICK
    for(auto it=events_.begin();it!=events_.end();)if(std::get<0>(it->first)=="cutscene"&&it->second.by==p.id){it=events_.erase(it);++n;}else ++it;   // the others stop counting him
    cutsceneSays_.erase(p.id);
#endif
#ifndef MUTANT_TITLEFLOW_KICK
    for(auto it=events_.begin();it!=events_.end();)if(std::get<0>(it->first)=="titleflow"&&it->second.by==p.id){it=events_.erase(it);++n;}else ++it;   // a kicked/banned player cannot hold a title gate
    titleSays_.erase(p.id);
#endif
    dirty_=true;return n;
}
size_t World::kick(const std::string& id){
    std::lock_guard<std::mutex> g(lock_);
    for(auto& q:players_)if(q.second.id==id){size_t n=kickLocked(q.second);note(id+" kicked: "+std::to_string(n)+" sessions and passes ended");return n;}
    bad("no player "+id+" on this server (openstrand-server players lists them)");return 0;
}
void World::ban(const std::string& id,bool yes){setPlayer(id,std::string("banned=")+(yes?"yes":"no"));}
bool World::banned(const std::string& account) const {
    std::lock_guard<std::mutex> g(lock_);auto it=players_.find(account);return it!=players_.end()&&it->second.banned;}
std::vector<World::PlayerInfo> World::playerList() const {
    std::lock_guard<std::mutex> g(lock_);std::vector<PlayerInfo> out;std::map<std::string,size_t> at;
    for(auto& p:players_){PlayerInfo i;i.id=p.second.id;i.name=p.second.name;i.key=p.second.key;i.offerBuilds=p.second.offerBuilds;i.offerOld=p.second.offerOld;i.member=p.second.member;i.banned=p.second.banned;
        at[i.id]=out.size();out.push_back(i);}
    for(auto& o:objects_){
        const Object& ob=o.second;auto found=at.find(ob.creator);
        // A builder known here only from imports is named as the game names him ("Name · Home").
        if(found==at.end()){PlayerInfo i;i.id=ob.creator;i.name=ob.originServer.empty()?ob.name:builderLabel(ob.originName.empty()?"Porter":ob.originName,homeLocked(ob.originServer,ob.home));
            i.known=false;found=at.emplace(ob.creator,out.size()).first;out.push_back(i);}
        PlayerInfo& i=out[found->second];
        if(!ob.originServer.empty())++i.imported;else if(ob.remnant)++i.remnants;else if(ob.share.empty())++i.shared;else if(ob.share=="kept")++i.kept;
        else if(ob.share=="held")++i.held;else ++i.pending;
        if(ob.originServer.empty()&&!ob.remnant)i.likes+=ob.likes;}
    return out;
}
std::vector<World::Waiting> World::waiting() const {
    std::lock_guard<std::mutex> g(lock_);std::vector<Waiting> out;
    for(auto& o:objects_)if(oneOf(o.second.share,{"ask","review","held"})){
        Waiting w;w.id=o.first;w.creator=o.second.creator;w.type=o.second.post.get("t").string();w.area=o.second.post.get("q").integer();w.updated=o.second.updated;
        w.forBuilder=o.second.share=="ask"||o.second.heldAsk;w.held=o.second.held;auto* p=playerById(o.second.creator);w.name=p?p->name:o.second.name;out.push_back(w);}
    return out;
}
size_t World::review(const std::string& object,bool accept){
    std::lock_guard<std::mutex> g(lock_);
    auto found=objects_.find(object);
    if(found==objects_.end()||(found->second.share!="review"&&found->second.share!="held"))bad("review: "+object+" does not wait for the owner and is not held (openstrand-server review lists what does)");
    Object& o=found->second;
    if(accept&&o.share=="held"){
        if(o.heldAsk)bad("review: "+object+" waits for its builder's answer first (openstrand-server offer)");
        const Player* p=playerById(o.creator);if(!p)bad("review: "+object+" has no builder here");
        std::string why=blocked(*p,false);
#ifdef MUTANT_POLICY_HELD_RELEASE
        why.clear();
#endif
        if(!why.empty())bad("review: "+object+" stays held: "+heldText(why));}
#ifndef MUTANT_NOTICES_KEPT_WHY
    o.kept=accept?"":"owner";
#else
    o.kept=accept?"":"choice";
#endif
    o.share=accept?"":"kept";o.held.clear();o.heldAsk=false;
#ifndef MUTANT_NOTICES_STAMP
    touch(o);
#endif
    dirty_=true;++changes_;return 1;
}
size_t World::reviewPlayer(const std::string& player){
    std::lock_guard<std::mutex> g(lock_);
    if(!playerById(player))bad("no player "+player+" on this server (openstrand-server players lists them)");
    const Player* p=playerById(player);size_t n=0;
    for(auto& o:objects_){
        Object& ob=o.second;if(ob.creator!=player)continue;
        if(ob.share=="held"&&!ob.heldAsk){
            std::string why=blocked(*p,false);
#ifdef MUTANT_POLICY_HELD_RELEASE
            why.clear();
#endif
            if(!why.empty()){if(ob.held!=why){ob.held=why;touch(ob);}continue;}}
        else if(ob.share!="review")continue;
        ob.share="";ob.held.clear();ob.heldAsk=false;ob.kept.clear();
#ifndef MUTANT_NOTICES_STAMP
        touch(ob);
#endif
        ++n;}
    if(n){dirty_=true;++changes_;}
    return n;
}
World::Object& World::ownObject(const std::string& player,const std::string& object){
    auto found=objects_.find(object);
    if(found==objects_.end())bad("no object "+object);
    Object& o=found->second;
#ifndef MUTANT_POLICY_PLAYER_ANY
    if(o.creator!=player)bad(object+" is not "+player+"'s");
#endif
    if(!o.originServer.empty())bad(object+" came from another server: only that server changes it");
    if(o.remnant)bad(object+" is withdrawn already");
    return o;
}
size_t World::offer(const std::string& player,const std::string& object,bool yes){
    std::lock_guard<std::mutex> g(lock_);
    const Player* p=playerById(player);
    if(!p)bad("no player "+player+" on this server (openstrand-server players lists them)");
    std::vector<Object*> list;
    if(!object.empty()){Object& o=ownObject(player,object);if(o.share!="ask"&&o.share!="held")bad(object+" does not wait for its builder's answer and is not held");list.push_back(&o);}
    else for(auto& o:objects_)if(o.second.creator==player&&(o.second.share=="ask"||o.second.share=="held"))list.push_back(&o.second);
    size_t n=0;
    for(auto* o:list){
        if(yes){
            // Shared only as far as the policy allows: what it does not stays held, with the reason of now.
            std::string why=blocked(*p,o->share=="ask");
#ifdef MUTANT_POLICY_HELD_RELEASE
            why.clear();
#endif
            if(!why.empty()){
                if(!object.empty())bad(object+" stays held: "+heldText(why));
                if(o->share=="held"&&o->held!=why){o->held=why;touch(*o);}
                continue;}}
        o->share=yes?shareAfterOffer():"kept";o->held.clear();o->heldAsk=false;o->kept=o->share!="kept"?"":yes?"server":"choice";
#ifndef MUTANT_NOTICES_STAMP
        touch(*o);
#endif
        ++n;}
    if(n){dirty_=true;++changes_;}
    return n;
}
World::Withdrawn World::withdraw(const std::string& player,const std::string& object){
    std::lock_guard<std::mutex> g(lock_);
    const Player* p=playerById(player);
    if(!p)bad("no player "+player+" on this server (openstrand-server players lists them)");
    std::vector<std::string> ids;
    if(!object.empty())ids.push_back(ownObject(player,object).id);
    else for(auto& o:objects_)if(o.second.creator==player&&o.second.originServer.empty()&&!o.second.remnant)ids.push_back(o.first);
    Withdrawn r;
    for(auto& id:ids){
        Object& o=objects_[id];
        // What was never handed to anyone just goes; what was shared stays behind under "stay".
#ifndef MUTANT_POLICY_WITHDRAW_STAY_REMOVES
        bool stay=policy_.withdrawal=="stay"&&o.share.empty();
#else
        bool stay=false;
#endif
#ifdef MUTANT_POLICY_WITHDRAW_GO_KEEPS
        stay=o.share.empty();
#endif
        if(stay){o.remnant=true;if(o.name.empty())o.name=p->name;touch(o);++r.remnants;}
        else{dropped(id);objects_.erase(id);++r.removed;}}
    if(!ids.empty()){dirty_=true;++changes_;note("withdrawn for "+player+": "+std::to_string(r.remnants)+" stay as remnants, "+std::to_string(r.removed)+" removed");}
    // Taking back everything takes back what he put into pavers too, under either setting: nobody else's road loses
    // what it has (the game never takes materials back), the others only get no more of his. A remnant of it would be
    // counted as someone else's in his own game, which has it already.
#ifndef MUTANT_HIGHWAY_WITHDRAW
    if(object.empty()&&devoted_.erase(player)+highwayLikes_.erase(player)){dirty_=true;++changes_;note("paver materials of "+player+" taken back");}
#endif
    // And his lost cargo, under either setting: nobody delivers it any more (what is already in others' worlds stays).
#ifndef MUTANT_LOST_WITHDRAW
    if(object.empty()){size_t n=0;for(auto it=missions_.begin();it!=missions_.end();)if(it->second.creator==player){it=missions_.erase(it);++n;}else ++it;
        if(n){dirty_=true;++changes_;note("lost cargo of "+player+" taken back: "+std::to_string(n));}}
#endif
#ifndef MUTANT_WASTED_WITHDRAW
    // And his wasted cargo: nobody is handed it any more (what is in others' worlds already stays).
    if(object.empty()){size_t n=0;for(auto it=wasted_.begin();it!=wasted_.end();)if(it->second.creator==player){it=wasted_.erase(it);++n;}else ++it;
        if(n){dirty_=true;++changes_;note("wasted cargo of "+player+" taken back: "+std::to_string(n));}}
#endif
#ifndef MUTANT_FOOTPATH_WITHDRAW
    if(object.empty())footpathsDrop(player);   // and his walks: a footpath is nobody's remnant
#endif
    return r;
}
size_t World::removePlayer(const std::string& id){
    std::lock_guard<std::mutex> g(lock_);
    std::set<std::string> gone;std::set<std::string> fromServers;
    for(auto& o:objects_)if(o.second.creator==id){gone.insert(o.first);if(!o.second.originServer.empty())fromServers.insert(o.second.originServer);}
#ifdef MUTANT_POLICY_REMOVE_PLAYER_OTHERS
    for(auto& o:objects_)if(fromServers.count(o.second.originServer))gone.insert(o.first);
#endif
    if(gone.empty()&&!playerById(id))bad("no player or builder "+id+" here (openstrand-server players lists them)");
    for(auto& k:gone){auto& o=objects_[k];if(!o.originServer.empty())byOrigin_.erase({o.originServer,o.originId});dropped(k);objects_.erase(k);}
    likes_.erase(std::remove_if(likes_.begin(),likes_.end(),[&](const Like& l){return gone.count(l.object)>0;}),likes_.end());
    if(!gone.empty()){dirty_=true;++changes_;note("removed "+std::to_string(gone.size())+" objects of "+id);}
    // And what he left in shared lockers, with the likes given for it.
    {bool touched=false;const auto left=lockers_.dropPlayer(id,touched);
     const std::set<std::string> ids(left.begin(),left.end());
     likes_.erase(std::remove_if(likes_.begin(),likes_.end(),[&](const Like& l){return ids.count(l.object)>0;}),likes_.end());
     if(touched){dirty_=true;++changes_;note("removed "+std::to_string(ids.size())+" locker missions of "+id);}}
    // And his scores on the game's leaderboards.
    if(size_t n=rankings_.dropPlayer(id)){dirty_=true;++changes_;note("removed "+std::to_string(n)+" ranking records of "+id);}
    // And what he put into pavers, with its likes.
#ifndef MUTANT_HIGHWAY_REMOVE
    if(devoted_.erase(id)+highwayLikes_.erase(id)){dirty_=true;++changes_;note("removed the paver materials of "+id);}
#endif
    // And his lost cargo; what he was delivering is there for anyone again.
#ifndef MUTANT_LOST_REMOVE
    {size_t n=0;for(auto it=missions_.begin();it!=missions_.end();){
        if(it->second.creator==id){it=missions_.erase(it);++n;continue;}
        if(it->second.worker==id&&it->second.state=="Progress"){it->second.worker.clear();it->second.state="Available";it->second.stamp=++stamps_;++n;}
        ++it;}
     if(n){dirty_=true;++changes_;note("removed the lost cargo of "+id);}}
#endif
#ifndef MUTANT_WASTED_REMOVE
    {size_t n=0;for(auto it=wasted_.begin();it!=wasted_.end();)if(it->second.creator==id){it=wasted_.erase(it);++n;}else ++it;
     if(n){dirty_=true;++changes_;note("removed the wasted cargo of "+id);}}
#endif
    footpathsDrop(id);
    // And his strand contracts, and everyone's with him.
    if(size_t n=contracts_.drop(id)){dirty_=true;++changes_;note("removed "+std::to_string(n)+" strand contracts of or with "+id);}
    return gone.size();
}
// ---- Lost cargo (README "Lost cargo"; lostcargo.h): the game's mission calls, kept per owner, handed to the others as
// the rule `cargo` and the owner's standing say, delivered once, and told to the owner.
// A player's lost cargo reaches the others while the server shares cargo (rule `cargo` on), he has not said no to
// sharing what he makes here (offer_builds), and he may build here (build). Nobody reviews or is asked about lost cargo:
// `ask` and `review` do not hold it back. The rule applies when the others ask: a change applies to what was lost before.
bool World::lostShared(const Player& p) const {
#ifndef MUTANT_LOST_RULE
    if(policy_.cargo!="on")return false;
#endif
#ifndef MUTANT_LOST_CHOICE
    if((p.offerBuilds.empty()?policy_.offerBuilds:p.offerBuilds)=="no")return false;
#endif
#ifndef MUTANT_LOST_BUILD
    if(policy_.build=="nobody"||(policy_.build=="members"&&!p.member))return false;
#endif
    return !p.banned;
}
// Lost cargo nobody delivered goes after lost::KeepSeconds; a delivered or ended one after lost::EndedSeconds more.
void World::lostPrune(int64_t now){
    for(auto it=missions_.begin();it!=missions_.end();){
        const lost::Mission& m=it->second;const bool open=m.state=="Available"||m.state=="Progress";
#ifndef MUTANT_LOST_FOREVER
        if(now>=(open?m.expires:std::max(m.expires,m.delivered)+lost::EndedSeconds)){it=missions_.erase(it);dirty_=true;++changes_;continue;}
#endif
        ++it;}
}
Reply World::missionCall(const Player& me,const std::string& name,const Value& in,int64_t now){
    lostPrune(now);
    if(name=="addMissions"){
        // What his game lost (or otherwise sends as a mission): every entry is read first, a body in the wrong form changes
        // nothing. Each gets an id here and is answered in the same order (the game pairs answer and entry by place).
        const Value& list=in.get("ms");
        if(!list.isArray()||list.items().size()>lost::MaxPerCall)return refuse(400,"bad-mission","ms: a list of at most 64 missions");
        std::vector<lost::Mission> fresh;
        for(auto& e:list.items()){lost::Mission m;const std::string why=lost::read(e,m);if(!why.empty())return refuse(400,"bad-mission",why);fresh.push_back(std::move(m));}
        size_t mine=0;for(auto& m:missions_)if(m.second.creator==me.id)++mine;
#ifndef MUTANT_LOST_UNLIMITED
        if(mine+fresh.size()>lost::MaxPerPlayer||missions_.size()+fresh.size()>lost::MaxMissions){note("refused addMissions: "+me.name+" has too many missions here");return refuse(403,"too-many","too many missions");}
#endif
        // His cases lying in the world for the others (the case ledger), to tell a case that is shared already from cargo really lost.
        std::vector<lost::Crate> crates;
        cases_.eachLying(me.id,[&](const cases::Case& c){crates.push_back({c.owner,c.hash,c.at.x,c.at.y,c.at.z});});
        Value ms=Value::array();
        for(auto& m:fresh){
            do{m.id=freshId("m",me.id);}while(missions_.count(m.id));
            m.creator=me.id;m.registered=now;m.expires=now+lost::KeepSeconds;m.state="Available";m.stamp=++stamps_;
#ifndef MUTANT_LOST_TWICE
            m.asCargo=lost::lostKind(m)&&lost::sharedAsCargo(m,crates);
#endif
            note("mission "+m.id+" ("+m.mt+(m.omt.empty()?"":" "+m.omt)+", "+std::to_string(m.b.items().size())+" cases, pot "+std::to_string(m.qid)+") from "+me.name+(m.asCargo?" (shared as cargo set down)":""));
            ms.push(lost::response(m));missions_[m.id]=m;}
        dirty_=true;++changes_;
        Value out=Value::object();out.set("ms",ms);return ok(out);}
    if(name=="findMissions"){
        // Other players' lost cargo in the pots his game asks for, as lostcargo.h picks it from those the policy shares.
        lost::Ask ask;const std::string why=lost::readAsk(in,ask);if(!why.empty())return refuse(400,"bad-mission",why);
#ifndef MUTANT_CONTRACTS_LOST
        ask.contracts=preferred(me);   // his strand contracts' lost cargo first (README "Strand contracts")
#endif
        std::vector<const lost::Mission*> candidates;
        for(auto& m:missions_){
            const Player* owner=playerById(m.second.creator);
#ifndef MUTANT_LOST_POLICY
            if(!owner||!lostShared(*owner))continue;
#else
            (void)owner;
#endif
            candidates.push_back(&m.second);}
        Value list=Value::array();
        for(auto* m:lost::pick(me.id,ask,candidates,now))list.push(lost::response(*m));
        if(!list.items().empty())note("lost cargo for "+me.name+": "+std::to_string(list.items().size())+" missions");
        Value out=Value::object();out.set("missions",list);return ok(out);}
    if(name=="getOrderedMissions"){
        // His own missions as they stand here (a delivered one says by whom: `wkr`, `pr` Success), newest first.
        std::vector<const lost::Mission*> own;
        for(auto& m:missions_)
#ifndef MUTANT_LOST_ORDERED_OTHERS
            if(m.second.creator==me.id)
#endif
                own.push_back(&m.second);
        std::sort(own.begin(),own.end(),[](auto* a,auto* b){return a->stamp>b->stamp;});
        Value list=Value::array();for(auto* m:own){if(list.items().size()>=lost::MaxFound)break;list.push(lost::response(*m));}
        Value out=Value::object();out.set("missions",list);return ok(out);}
    if(name=="getMissionsInProgress"){
        Value list=Value::array();
        for(auto& m:missions_)if(m.second.worker==me.id&&m.second.state=="Progress"&&list.items().size()<lost::MaxFound)list.push(lost::response(m.second));
        Value out=Value::object();out.set("missions",list);return ok(out);}
    if(name=="setMissionProgress"){
        // By its owner `cr` and id. The answer is the mission as it stands after the change (OTGCMission).
        auto found=missions_.find(in.get("id").string());
        if(found==missions_.end()||(in.has("cr")&&in.get("cr").string()!=found->second.creator))return refuse(404,"no-mission","no such mission");
        lost::Mission m=found->second;std::string why;
        const int status=lost::progress(m,me.id,in.get("pr").string(),why);
        if(status!=200){note("refused setMissionProgress of "+m.id+" by "+me.name+": "+why);return refuse(status,status==409?"mission-taken":"bad-mission",why);}
        if(in.has("did")&&in.get("did").isInt())m.did=in.get("did").integer();
        if(in.has("ddi")){Value d;if(!lost::detail::location(in.get("ddi"),d))return refuse(400,"bad-mission","ddi is a place");m.ddi=d;}
        if(in.has("bgs")&&!in.get("bgs").isNull()){Value b;if(!lost::detail::baggages(in.get("bgs"),b))return refuse(400,"bad-mission","bgs: at most 64 cases");if(!b.items().empty())m.b=b;}
        const bool delivered=m.state=="Success"&&found->second.state!="Success"&&me.id!=m.creator;
        if(delivered){
            // Delivered by another player: its owner hears of it (his game's next getOrderedMissions, his like history
            // and the mod's read) and gets the likes; once.
            m.delivered=now;m.deliveredBy=me.id;
#ifndef MUTANT_LOST_NO_LIKES
            if(playerById(m.creator)){
                Like l;l.to=m.creator;l.from=me.id;l.object=m.id;l.type="lost_cargo";l.time=now;l.points=lost::LikesPerDelivery;
                if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
                likes_.push_back(l);}
#endif
            note("lost cargo "+m.id+" of "+m.creator+" delivered by "+me.name);}
        else if(m.state=="Available")m.delivered=0;
        m.stamp=++stamps_;found->second=m;dirty_=true;++changes_;
        return ok(lost::response(m));}
    if(name=="deleteMissions"){
        // Only its owner removes a mission; anyone else's entry is left as it is. A body in the wrong form changes nothing.
        const Value& list=in.get("missions");
        if(!list.isArray()||list.items().size()>lost::MaxPerCall)return refuse(400,"bad-mission","missions: a list of at most 64");
        size_t removed=0;
        for(auto& e:list.items()){
            auto found=missions_.find(e.get("id").string());if(found==missions_.end())continue;
#ifndef MUTANT_LOST_DELETE_ANY
            if(found->second.creator!=me.id){note("refused deleteMissions of "+found->first+" by "+me.name+": not theirs");continue;}
#endif
            missions_.erase(found);++removed;}
        if(removed){dirty_=true;++changes_;}
        return ok(Value::object());}
    return ok(Value::object());
}
Reply World::lostRead(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_LOST_READ_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    lostPrune(now);
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_){after=n;full=false;}}
    Value list=Value::array();
    for(auto& k:missions_){
        const lost::Mission& m=k.second;
#ifndef MUTANT_LOST_READ_OTHERS
        if(m.creator!=myId)continue;
#endif
        if(m.deliveredBy.empty()||(!full&&m.stamp<=after))continue;
        if(list.items().size()>=lost::MaxFound)break;
        const Player* by=playerById(m.deliveredBy);
        Value v=Value::object();v.set("id",m.id);v.set("by",by?by->name:std::string("Porter"));v.set("cases",int64_t(m.b.items().size()));
        v.set("likes",lost::LikesPerDelivery);v.set("at",m.delivered);list.push(v);}
    Value out=Value::object();out.set("format",1);out.set("on",policy_.cargo=="on");out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("delivered",list);
    return ok(out);
}
// ---- Wasted cargo (README "Wasted cargo"; wasted.h): the cases a player's game reports wasted at a place, kept per
// place, handed to the others' games that ask for that place as the rule `cargo` and the owner's standing say (the
// same rule as lost cargo: lostShared), gone for everyone once one game takes it, and kept in the world file.
void World::wastedPrune(int64_t now){
    for(auto it=wasted_.begin();it!=wasted_.end();){
#ifndef MUTANT_WASTED_FOREVER
        if(now-it->second.put>wasted::KeepSeconds){it=wasted_.erase(it);dirty_=true;++changes_;continue;}
#endif
        ++it;}
}
Reply World::wastedCall(const Player& me,const std::string& name,const Value& in,int64_t now){
    wastedPrune(now);
    if(name=="putWastedBaggages"){
        // What his game wasted at one place: every case read first, a body in the wrong form changes nothing. Each gets
        // an id here; the caps drop the oldest first (his own at that place before anyone else's).
        std::vector<wasted::Bag> fresh;const std::string why=wasted::readPut(in,fresh);
        if(!why.empty()){note("refused putWastedBaggages from "+me.name+": "+why);return refuse(400,"bad-wasted",why);}
        for(auto& b:fresh){
            for(auto& id:wasted::evict(wasted_,me.id,b.qid))wasted_.erase(id);
            do{b.id=freshId("w",me.id);}while(wasted_.count(b.id));
            b.creator=me.id;b.put=now;b.stamp=++stamps_;wasted_[b.id]=b;}
        if(!fresh.empty()){dirty_=true;++changes_;note("wasted cargo from "+me.name+": "+std::to_string(fresh.size())+" cases at place "+std::to_string(fresh.front().qid));}
        return ok(Value::object());}
    if(name=="getWastedBaggages"){
        // The others' cases at the places his game asks for, as wasted.h picks them from those the policy shares.
        std::map<int64_t,int64_t> asks;const std::string why=wasted::readGet(in,asks);
        if(!why.empty())return refuse(400,"bad-wasted",why);
        std::vector<const wasted::Bag*> candidates;
        for(auto& k:wasted_){
            const Player* owner=playerById(k.second.creator);
#ifndef MUTANT_WASTED_RULE
            if(!owner||!lostShared(*owner))continue;
#else
            (void)owner;
#endif
            candidates.push_back(&k.second);}
        Value list=Value::array();
        for(auto* b:wasted::pick(me.id,asks,candidates,now))list.push(wasted::response(*b));
        if(!list.items().empty())note("wasted cargo for "+me.name+": "+std::to_string(list.items().size())+" cases");
        Value out=Value::object();out.set("ws",list);out.set("ud",now);return ok(out);}
    // deleteWastedBaggages: a game took a case (or its owner's game removed his own). Its owner, or another player while
    // it is shared with him; the owner named must be its owner. A body in the wrong form changes nothing.
    std::vector<std::pair<std::string,std::string>> reqs;const std::string why=wasted::readDelete(in,reqs);
    if(!why.empty())return refuse(400,"bad-wasted",why);
    size_t removed=0;
    for(auto& [uid,bid]:reqs){
        auto found=wasted_.find(bid);if(found==wasted_.end())continue;
#ifndef MUTANT_WASTED_DELETE_UID
        if(found->second.creator!=uid)continue;
#endif
        const Player* owner=playerById(found->second.creator);
#ifndef MUTANT_WASTED_DELETE_HIDDEN
        if(found->second.creator!=me.id&&(!owner||!lostShared(*owner))){note("refused deleteWastedBaggages of "+bid+" by "+me.name+": not shared with them");continue;}
#else
        (void)owner;
#endif
        wasted_.erase(found);++removed;}
    if(removed){dirty_=true;++changes_;note("wasted cargo taken by "+me.name+": "+std::to_string(removed)+" cases");}
    return ok(Value::object());
}
// ---- The game's leaderboards (README "Rankings", rankings.h): getRankingSchedules, putRankingRecords,
// updateRankingRecords, getPlayerRankingRecords, getLatestRank, deletePlayerRankingRecords. Under rankings=off the game
// is told no season is open (as before this store) and every other call is answered empty and keeps nothing.
bool World::ranked(const std::string& player) const {const Player* p=playerById(player);return p&&!p->banned;}
bool World::rankingCall(const Player& me,const std::string& name,const Value& in,int64_t now,Reply& out){
    static const std::set<std::string> calls={"getRankingSchedules","putRankingRecords","updateRankingRecords","getPlayerRankingRecords","getLatestRank","deletePlayerRankingRecords"};
    if(!calls.count(name))return false;
#ifndef MUTANT_RANKING_POLICY
    if(policy_.rankings!="on"){
        Value v=Value::object();
        if(name=="getRankingSchedules"){v.set("rs",Value::array());v.set("ut",now);}
        else if(name!="deletePlayerRankingRecords"){Value rw=Value::object();rw.set("ms",Rankings::medals());v.set("rs",Value::array());v.set("rw",rw);v.set("ut",now);}
        out=ok(v);return true;}
#endif
    const Rankings::Counts counts=[this](const std::string& p){return ranked(p);};
    Rankings::Answer a;
    if(name=="getRankingSchedules"){out=ok(Rankings::schedules(now));return true;}
    if(name=="putRankingRecords"||name=="updateRankingRecords"){
        a=rankings_.put(me.id,in,counts,now);
        if(a.status==200)note("ranking records from "+me.name+": "+std::to_string(a.body.get("rs").items().size())+(a.changed?" (a best kept)":""));}
    else if(name=="getPlayerRankingRecords")a=rankings_.player(me.id,counts,now);
    else if(name=="getLatestRank")a=rankings_.latest(me.id,in,counts,now);
    else{size_t gone=0;a=rankings_.remove(me.id,in,gone);if(gone)note("ranking records of "+me.name+" deleted by their game: "+std::to_string(gone)+" (season "+std::to_string(in.get("sid").integer())+")");}
    if(a.status!=200){note("refused "+name+" from "+me.name+": "+a.why);out=refuse(a.status,a.code.c_str(),a.why);return true;}
    if(a.changed){dirty_=true;++changes_;}
    out=ok(a.body);return true;
}
// ---- Shared lockers (README "Shared lockers", lockers.h): the game's own mission calls for what players leave at a
// facility. Any other mission (lost cargo in the open) is left to the calls after this one.
bool World::lockerShares(const std::string& creator) const {
#ifndef MUTANT_LOCKERS_RULE
    if(policy_.lockers!="on")return false;
#endif
    const Player* p=playerById(creator);
    return p&&!p->banned;
}
bool World::missionCall(const Player& me,const std::string& name,const Value& in,int64_t now,Reply& out){
    static const std::set<std::string> calls={"addMissions","findMissions","setMissionProgress","getOrderedMissions","getMissionsInProgress","deleteMissions","sendLike"};
    if(!calls.count(name))return false;
    if(name=="sendLike"&&objects_.count(in.get("oid").string()))return false;   // a structure's like: the objects' own
    if(size_t n=lockers_.prune(now)){dirty_=true;++changes_;note("locker missions expired: "+std::to_string(n));}
    const Lockers::Shares shares=[this](const std::string& creator){return lockerShares(creator);};
    Lockers::Answer a;
    // Lost cargo (missionCall above) shares these calls: an addMissions item that is not a locker's is lost cargo's, and
    // the lists asked for are both kinds joined (lockers first).
    Reply lostRefused;   // a call lost cargo refuses is refused (it reads the ask more strictly)
    auto joinLost=[&](){
        if(a.status!=200)return;
        const Reply r=missionCall(me,name,in,now);if(r.status!=200){lostRefused=r;return;}
        const Value lost=json::parse(r.body);if(!lost.get("missions").isArray()||lost.get("missions").items().empty())return;
        Value all=Value::array();for(auto& m:a.body.get("missions").items())all.push(m);for(auto& m:lost.get("missions").items())all.push(m);
        a.body.set("missions",all);};
    if(name=="addMissions"){
        const Value& items=in.get("ms");size_t lockerItems=0;
        auto toLockers=[](const Value& e){return Lockers::locker(e);};   // supplies and what starts at a place
        if(items.isArray())for(auto& e:items.items())if(toLockers(e))++lockerItems;
#ifndef MUTANT_MISSIONS_ALL_LOCKERS
        if(items.isArray()&&lockerItems==0&&!items.items().empty())return false;   // all lost cargo
        if(items.isArray()&&lockerItems<items.items().size()){   // both kinds: each answered by its own, in the order sent
            Value lockerMs=Value::array(),lostMs=Value::array();
            for(auto& e:items.items())(toLockers(e)?lockerMs:lostMs).push(e);
            Value lockerIn=Value::object();lockerIn.set("ms",lockerMs);Value lostIn=Value::object();lostIn.set("ms",lostMs);
#ifndef MUTANT_MISSIONS_HALF_KEPT
            if(Lockers::Answer bad=Lockers::check(lockerIn);bad.status!=200){out=refuse(bad.status,bad.code.c_str(),bad.why);return true;}   // nothing kept
#endif
            const Reply lr=missionCall(me,name,lostIn,now);if(lr.status!=200){out=lr;return true;}
            a=lockers_.add(me.id,lockerIn,lockerShares(me.id),now);
            if(a.status!=200){out=refuse(a.status,a.code.c_str(),a.why);return true;}
            const Value lost=json::parse(lr.body);size_t li=0,oi=0;Value ms=Value::array();
            for(auto& e:items.items())ms.push(toLockers(e)?a.body.get("ms").items().at(li++):lost.get("ms").items().at(oi++));
            a.body.set("ms",ms);dirty_=true;++changes_;out=ok(a.body);return true;}
#endif
        const size_t before=lockers_.size();a=lockers_.add(me.id,in,lockerShares(me.id),now);
        if(a.status==200)note("missions from "+me.name+": "+std::to_string(a.body.get("ms").items().size())+", "+std::to_string(lockers_.size()-std::min(before,lockers_.size()))+" kept in shared lockers");}
    else if(name=="findMissions"){
#ifndef MUTANT_CONTRACTS_LOCKERS
        a=lockers_.find(me.id,in,shares,now,preferred(me));   // his strand contracts' cases first (README "Strand contracts")
#else
        a=lockers_.find(me.id,in,shares,now);
#endif
        joinLost();}
    else if(name=="getOrderedMissions"){a=lockers_.ordered(me.id,now);joinLost();}
    else if(name=="getMissionsInProgress"){a=lockers_.inProgress(me.id);joinLost();}
    else if(name=="deleteMissions"){std::vector<std::string> gone;a=lockers_.remove(me.id,in,gone);
        if(a.status==200)missionCall(me,name,in,now);   // lost cargo's own (an id of neither is left)
        if(!gone.empty()){const std::set<std::string> ids(gone.begin(),gone.end());
            likes_.erase(std::remove_if(likes_.begin(),likes_.end(),[&](const Like& l){return ids.count(l.object)>0;}),likes_.end());}}
    else if(name=="setMissionProgress"){
        bool handled=false;std::string likeTo;a=lockers_.progress(me.id,in,shares,now,handled,likeTo);
        if(!handled)return false;
        if(a.status==409)note("locker mission "+in.get("id").string()+": "+me.name+" was too late");
        // The depositor's like for a take, as the game shows a like from a player (getLikeHistory).
        if(!likeTo.empty()&&playerById(likeTo)){
            Like l;l.to=likeTo;l.from=me.id;l.object=in.get("id").string();l.type="normal";l.time=now;l.autoPoints=1;
            if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
            likes_.push_back(l);note("locker mission "+l.object+" taken by "+me.name);}}
    else{   // sendLike for a mission kept here
        const int64_t lp=in.get("lp").integer(),lp2=in.get("lp2").integer();
        if(lp<0||lp2<0||lp+lp2>LockerMaxLike){if(lockers_.get(in.get("oid").string())){out=refuse(400,"bad-like","like count refused");return true;}return false;}
        bool handled=false;std::string to;const int64_t n=lockers_.like(me.id,in.get("oid").string(),lp+lp2,to,handled);
        if(!handled)return false;
        if(n>0&&playerById(to)){
            Like l;l.to=to;l.from=me.id;l.object=in.get("oid").string();l.type=in.get("lt").string();l.time=now;l.points=n;
            if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
            likes_.push_back(l);a.changed=true;}
        a.body=Value::object();}
    if(a.changed){dirty_=true;++changes_;}
    if(a.status==200&&lostRefused.status!=200){out=lostRefused;return true;}
    out=a.status==200?ok(a.body):refuse(a.status,a.code.c_str(),a.why);
    return true;
}
}
#include "footpaths_world.h"
