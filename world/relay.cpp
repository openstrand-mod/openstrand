#include "relay.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace world {
using namespace ds::relay;
namespace bc=ds::broadcast;
namespace {
std::string hex(uint64_t v){static const char* d="0123456789abcdef";std::string s(16,'0');for(int i=15;i>=0;--i,v>>=4)s[size_t(i)]=d[v&15];return s;}
std::string text(const RelayAddress& a){
    return std::to_string(a.ip>>24)+"."+std::to_string((a.ip>>16)&255)+"."+std::to_string((a.ip>>8)&255)+"."+std::to_string(a.ip&255)+":"+std::to_string(a.port);}
double distance2(const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return d;}
uint64_t mix(uint64_t x){x+=0x9e3779b97f4a7c15ull;x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return x^(x>>31);}
bool nameText(const std::string& s,size_t least,size_t most){
    if(s.size()<least||s.size()>most)return false;
    for(char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;}
}
Relay::Relay(RelayConfig c,Send send):config_(std::move(c)),timers_(world::timers(config_.fastTimers)),send_(std::move(send)){
    if(!tokenText(config_.token))throw std::invalid_argument("relay token: at most 32 letters, digits, - and _");
    if(!(config_.enterMetres>=1&&config_.leaveMetres>=config_.enterMetres&&config_.leaveMetres<=65535))throw std::invalid_argument("relay distances: 1 <= enter <= leave <= 65535 metres");
    if(config_.maxPlayers<1||config_.maxPlayers>RelayPlayersMax)throw std::invalid_argument("relay players: 1..1024");
    if(config_.timeoutMs<1000||config_.timeoutMs>600000)throw std::invalid_argument("relay timeout: 1..600 seconds");
    if(!(config_.fullMetres>=0&&config_.fullMetres<=65535&&config_.animationMetres>=0&&config_.animationMetres<=65535))throw std::invalid_argument("broadcast distances: 0..65535 metres");
    if(config_.intervalMs>5000)throw std::invalid_argument("broadcast interval: 0..5000 ms");
    if(config_.budget<256||config_.budget>bc::MaxDatagram)throw std::invalid_argument("broadcast budget: 256..1200 bytes");
    if(config_.flushMs>200)throw std::invalid_argument("broadcast flush: 0..200 ms");
    if(config_.broadcastRate<10||config_.broadcastRate>100000)throw std::invalid_argument("broadcast rate: 10..100000 datagrams a second");
    if(config_.nearCap>RelayPlayersMax)throw std::invalid_argument("broadcast near: 0..1024 players");
    if(!(config_.nearMargin>=0&&config_.nearMargin<=1000))throw std::invalid_argument("broadcast near margin: 0..1000 metres");
    if(config_.fightVisitors>bc::FightVisitorsMax)throw std::invalid_argument("fight visitors: 0..32");
    if(config_.fightSilentMs<1000||config_.fightSilentMs>60000)throw std::invalid_argument("fight silence: 1..60 seconds");
    if(config_.links.size()>LinksMax)throw std::invalid_argument("relay links: at most 16");
    if(!config_.links.empty()||config_.regionLinks){
        bool id=config_.serverId.size()>=4&&config_.serverId.size()<=presence::ServerIdBytes;
        for(char c:config_.serverId)id=id&&((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'));
        if(!id)throw std::invalid_argument("relay links: this server's id (4..32 letters and digits)");}
    uint64_t world=presence::siphash(1,2,reinterpret_cast<const uint8_t*>(config_.serverId.data()),config_.serverId.size());
    for(size_t i=0;i<config_.links.size();++i){
        auto& c=config_.links[i];
        if(!nameText(c.name,1,32))throw std::invalid_argument("relay link: a name of 1..32 letters, digits, - and _");
        if(!nameText(c.key,8,64))throw std::invalid_argument("relay link "+c.name+": a key of 8..64 letters, digits, - and _");
        for(size_t k=0;k<i;++k)if(config_.links[k].name==c.name||config_.links[k].key==c.key)throw std::invalid_argument("relay link "+c.name+": every link needs a name and a key of its own");
        if(c.budget<2000||c.budget>100000000)throw std::invalid_argument("relay link "+c.name+": budget 2000..100000000 bytes a second");
        if(c.players<1||c.players>RelayPlayersMax)throw std::invalid_argument("relay link "+c.name+": players 1..1024");
        Link l;l.config=c;l.key=presence::keyOf(c.key);l.configured=c.peer.ip!=0;l.address=c.peer;
        do l.mine=mix(world^mix(uint64_t(config_.seed)<<8^i));while(!l.mine);
        l.salt=mix(l.mine^0x6c696e6b73616c74ull);l.tokens=double(c.budget);
        links_.push_back(std::move(l));}
}
Relay::Added Relay::addLink(const RelayLink& c){
    if(!nameText(c.name,1,32)||!nameText(c.key,8,64)||c.budget<2000||c.budget>100000000||c.players<1||c.players>RelayPlayersMax||!c.peer.ip||!c.peer.port)return Added::Refused;
    for(auto& l:links_){
#ifndef MUTANT_REGION_KEY
        if(l.config.key==c.key){
            if(l.address==c.peer)return Added::Same;
#ifndef MUTANT_REGION_MOVED
            l.address=c.peer;l.configured=true;linkDown(l,"its server moved");
#endif
            return Added::Moved;}
#endif
#ifndef MUTANT_REGION_NAME
        if(l.config.name==c.name)return Added::Refused;
#endif
    }
#ifndef MUTANT_REGION_CAP
    if(links_.size()>=LinksMax)return Added::Refused;
#endif
    uint64_t world=presence::siphash(1,2,reinterpret_cast<const uint8_t*>(config_.serverId.data()),config_.serverId.size());
    Link l;l.config=c;l.key=presence::keyOf(c.key);l.configured=true;l.address=c.peer;
    do l.mine=mix(world^mix(uint64_t(config_.seed)<<8^links_.size()));while(!l.mine);
    l.salt=mix(l.mine^0x6c696e6b73616c74ull);l.tokens=double(c.budget);
    links_.push_back(std::move(l));
    note("link "+c.name+": presence of broadcast players with the relay at "+text(c.peer));
    return Added::Added;
}
bool Relay::areNear(uint64_t a,uint64_t b) const {auto it=players_.find(a);return it!=players_.end()&&it->second.nearby.count(b)!=0;}
bool Relay::shows(uint64_t a,uint64_t b) const {auto it=players_.find(a);return it!=players_.end()&&it->second.shown.count(b)!=0;}
size_t Relay::shown(uint64_t a) const {auto it=players_.find(a);return it==players_.end()?0:it->second.shown.size();}
uint32_t Relay::fightOf(uint64_t a) const {auto it=players_.find(a);return it!=players_.end()&&it->second.fight.on?it->second.fight.info.fight:0;}
size_t Relay::visitorsOf(uint64_t a) const {auto it=players_.find(a);return it!=players_.end()&&it->second.fight.on?it->second.fight.visitors.size():0;}
uint64_t Relay::visiting(uint64_t a) const {auto it=players_.find(a);return it==players_.end()?0:it->second.visits;}
// The same time for any token: no early exit on the first wrong byte.
bool Relay::rightToken(const std::string& t,uint64_t id) const {
#ifndef MUTANT_RELAY_ADMIT
    if(config_.admit)return config_.admit(id,t);
#else
    (void)id;
#endif
#ifndef MUTANT_RELAY_NO_TOKEN
    unsigned char diff=0;
    for(size_t i=0;i<TokenBytes;++i)diff|=static_cast<unsigned char>((i<t.size()?t[i]:0)^(i<config_.token.size()?config_.token[i]:0));
    return diff==0&&t.size()<=TokenBytes;
#else
    (void)t;return true;
#endif
}
bool Relay::allow(Player& p,uint64_t now){
#ifndef MUTANT_RELAY_NO_RATE
    // One update a tick whoever is near.
    double rate=double(config_.broadcastRate);
    if(now>p.bucketAt)p.tokens=std::min(rate,p.tokens+double(now-p.bucketAt)*rate/1000.);
    p.bucketAt=std::max(p.bucketAt,now);
    if(p.tokens<1)return false;
    p.tokens-=1;
#else
    (void)p;(void)now;
#endif
    return true;
}
void Relay::setSealedReceiver(std::function<void(const RelayAddress&,const uint8_t*,size_t,uint64_t)> sealed){
    sealedReceiver_=std::move(sealed);
}
void Relay::setSealedSender(std::function<bool(uint64_t,const RelayAddress&,const uint8_t*,size_t)> sealed){
    sealedSender_=std::move(sealed);
}
bool Relay::sendPlayer(const Player& p,const uint8_t* data,size_t size){
#ifndef MUTANT_RELAY_SEALED_SEND
    if(p.sealed){
        if(!sealedSender_||!sealedSender_(p.id,p.address,data,size)){++stats_.sealedDropped;return false;}
        return true;
    }
#else
    // The mutant sends a sealed slot's response in plaintext.
    (void)p;(void)size;
#endif
    send_(p.address,data,size);return true;
}
void Relay::receive(const RelayAddress& from,const uint8_t* data,size_t size,uint64_t now){
    ++stats_.received;now_=std::max(now_,now);
    if(bc::versionOf(data,size)==presence::Version){receiveLink(from,data,size,now);return;}
#ifndef MUTANT_RELAY_SEALED_SEAM
    // The opt-in seam: version 4 goes to the sealed adapter, which calls receiveSealed() with an authenticated player.
    // Unset (the server's default): the datagram follows the old path below and is counted malformed.
    if(sealedReceiver_&&bc::versionOf(data,size)==ds::seal::Version){sealedReceiver_(from,data,size,now);return;}
#endif
    Player* sender=nullptr;
    if(auto a=byAddress_.find(from);a!=byAddress_.end())sender=&players_.find(a->second)->second;
#ifndef MUTANT_RELAY_SEALED_PLAINTEXT
    // A sealed player is driven by its authenticated session only: plaintext cannot take the slot back.
    if(sender&&sender->sealed){++stats_.sealedPlaintext;return;}
#endif
    if(sender&&!allow(*sender,now)){++stats_.rateDropped;return;}
    if(bc::versionOf(data,size)==bc::Version){receiveBroadcast(from,sender,data,size,now);return;}
    // Version 1 (the old pairs mode) is gone: such a datagram is counted and dropped, with no answer. Version 4 never
    // comes here: the opt-in adapter (sealed.h) hands only its authenticated inner datagrams to receiveSealed.
    if(bc::versionOf(data,size)==1)++stats_.wrongMode;else ++stats_.malformed;
}
// A version 4 DATA payload the adapter authenticated: attribute it to the handshake's player, bind its address on the
// first inner HELLO, and hand it to the broadcast path with the sender already known. This is the session/slot
// boundary: the relay never learns a player id or an address from an unauthenticated version 4 datagram.
void Relay::receiveSealed(uint64_t playerId,const RelayAddress& from,const uint8_t* data,size_t size,uint64_t now){
    ++stats_.received;++stats_.sealedReceived;now_=std::max(now_,now);
    if(playerId==0){++stats_.sealedSpoofed;return;}
    Player* sender=nullptr;
    if(auto it=players_.find(playerId);it!=players_.end()){
        sender=&it->second;
#ifndef MUTANT_RELAY_SEALED_ROAM
        // No roaming decision here: a session stays at the address of its first authenticated DATA.
        if(!(sender->address==from)){++stats_.sealedMoved;return;}
#endif
    }
#ifndef MUTANT_RELAY_SEALED_RATE
    if(sender&&!allow(*sender,now)){++stats_.rateDropped;return;}
#endif
    if(size==0||bc::versionOf(data,size)!=bc::Version){++stats_.malformed;return;}
#ifndef MUTANT_RELAY_SEALED_FIRST_HELLO
    // The handshake proves who the session is; the inner HELLO is what binds that id to a relay slot. Anything else
    // before it has no slot to be attributed to and is dropped.
    if(!sender||!sender->sealed){
        bc::Message m;
        if(bc::parse(data,size,m)!=Error::None||m.type!=bc::Type::Hello){++stats_.sealedUnknown;return;}
    }
#endif
    receiveBroadcast(from,sender,data,size,now,true,playerId);
}
void Relay::refuse(const RelayAddress& to,uint64_t id,uint32_t sequence,bc::Refusal reason,uint64_t sealedPlayer){
    bc::Refused r;r.id=id;r.sequence=sequence;r.reason=reason;
    Buffer b=bc::encode(r);
#ifndef MUTANT_RELAY_SEALED_REFUSE
    if(sealedPlayer){
        if(!sealedSender_||!sealedSender_(sealedPlayer,to,b.data(),b.size())){++stats_.sealedDropped;return;}
    }else
#else
    // The mutant sends a refusal to a sealed origin in plaintext.
    (void)sealedPlayer;
#endif
    send_(to,b.data(),b.size());
    ++stats_.refused;}
// Two players can be near each other: the same game and mod build (the receiver's decoder trusts the server for that).
bool Relay::compatible(const Player& p,const Player& q) const {
    if(p.link&&q.link)return false;   // linked servers' players are shown by their own servers to each other
#ifndef MUTANT_RELAY_BCAST_BUILD
    if((p.game!=q.game||p.build!=q.build)
#ifdef MUTANT_LINK_PRESENCE_BUILD
       &&!p.link&&!q.link
#endif
      )return false;
#endif
    return true;
}
bool Relay::helloAllowed(uint32_t ip,uint64_t now){
    auto take=[now](HelloBucket& b,double rate,double burst){
        if(now>b.at)b.tokens=std::min(burst,b.tokens+double(now-b.at)*rate/1000.);
        b.at=std::max(b.at,now);
        if(b.tokens<1)return false;
        b.tokens-=1;return true;};
    auto it=helloBuckets_.find(ip);
    if(it==helloBuckets_.end()){
        if(helloBuckets_.size()>=HelloAddresses)   // forget the addresses whose share is whole again
            for(auto b=helloBuckets_.begin();b!=helloBuckets_.end();)b=b->second.tokens+double(now>b->second.at?now-b->second.at:0)*HelloRate/1000.>=HelloBurst?helloBuckets_.erase(b):std::next(b);
        if(helloBuckets_.size()>=HelloAddresses)return false;
        it=helloBuckets_.emplace(ip,HelloBucket{HelloBurst,now}).first;}
    return take(it->second,HelloRate,HelloBurst)&&take(hellos_,HellosRate,HellosBurst);
}
void Relay::hello(const RelayAddress& from,const bc::Hello& v2,uint64_t now,bool authenticated,uint64_t authenticatedId){
    const Hello& h=v2.base;
#ifndef MUTANT_RELAY_SEALED_HELLO_ID
    if(authenticated&&h.id!=authenticatedId){++stats_.sealedSpoofed;return;}
#endif
    const uint64_t id=authenticated?authenticatedId:h.id;
#ifndef MUTANT_RELAY_HELLO_FLOOD
    // Loopback is exempt: it cannot arrive from the network, and several copies, tests and stand-ins share it.
    if(!byAddress_.count(from)&&(from.ip>>24)!=127&&!helloAllowed(from.ip,now)){++stats_.helloDropped;return;}
#endif
#ifndef MUTANT_RELAY_SEALED_TOKEN
    if(!authenticated&&!rightToken(h.token,h.id)){++stats_.badToken;return;}
#else
    if(!rightToken(h.token,h.id)){++stats_.badToken;return;}
#endif
#ifndef MUTANT_RELAY_SEALED_PLAINTEXT
    // A plaintext HELLO cannot take a slot a sealed session has bound (receive() has already dropped datagrams from a
    // known sealed address; this catches a HELLO from another address naming the same id).
    if(!authenticated){
        auto sealed=players_.find(id);
        if(sealed!=players_.end()&&sealed->second.sealed){++stats_.sealedPlaintext;return;}
    }
#endif
    entered_.clear();
    auto it=players_.find(id);
#ifndef MUTANT_RELAY_SEALED_CROSS
    // An authenticated second id cannot take an address a sealed slot already holds: that would replace (cross) the
    // sealed session's player slot, which only its own id may use. A plain slot keeps the existing same-address
    // restart rule below.
    if(authenticated){
        auto at=byAddress_.find(from);
        if(at!=byAddress_.end()&&at->second!=id){
            auto owner=players_.find(at->second);
            if(owner!=players_.end()&&owner->second.sealed){++stats_.sealedCrossed;return;}}}
#endif
#ifndef MUTANT_LINK_PRESENCE_LOCAL_FIRST
    // A linked server's player has this id here: a player of this server takes it, and the other one is given
    // another with the next list from his server.
    if(it!=players_.end()&&it->second.link){remove(id,"gave their id to a player here");it=players_.end();}
#endif
    if(it!=players_.end()&&!(it->second.address==from)){
#ifndef MUTANT_RELAY_REBIND
        refuse(from,id,h.sequence,bc::Refusal::IdInUse,authenticated?authenticatedId:0);return;
#else
        if(auto other=byAddress_.find(from);other!=byAddress_.end())remove(other->second,"replaced");
        it=players_.find(id);byAddress_.erase(it->second.address);it->second.address=from;byAddress_[from]=id;
#endif
    }
    if(config_.pinBuild&&(v2.game!=config_.game||v2.build!=config_.build)){
        if(it!=players_.end())remove(id,"another build");
        refuse(from,id,h.sequence,bc::Refusal::Build,authenticated?authenticatedId:0);return;}
    bool fresh=false;
    if(it==players_.end()){
        // The same address under a new id is the same sender starting again.
        if(auto old=byAddress_.find(from);old!=byAddress_.end())remove(old->second,"replaced");
#ifndef MUTANT_RELAY_PLAYER_CAP
        if(players()>=config_.maxPlayers){refuse(from,id,h.sequence,bc::Refusal::Full,authenticated?authenticatedId:0);return;}
#endif
        Player p;p.id=id;p.address=from;p.tokens=double(config_.broadcastRate);p.bucketAt=now;
        p.game=v2.game;p.build=v2.build;p.sealed=authenticated;
        it=players_.emplace(id,std::move(p)).first;byAddress_[from]=id;fresh=true;restartStream(it->second);
        note("relay: player "+hex(id)+" ("+h.nickname+") joined from "+text(from)+", "+std::to_string(players())+" players");
    }
    Player& p=it->second;
    if(authenticated)p.sealed=true;
#ifndef MUTANT_RELAY_HELLO_STALE
    // A HELLO that arrives after a later one says where the player was, not where he is.
    if(!fresh&&h.stream!=0&&int32_t(h.sequence-p.lastHello)<=0)return;
#endif
    p.lastHello=h.sequence;p.lastSeen=now;p.nickname=h.nickname;p.area=h.area;p.have=h.havePosition;p.position=h.position;
    {
        // Who he is shown: the server's record of his choice first, else his HELLO's; his friends and his cap.
        RelayViewer v;if(config_.viewer)v=config_.viewer(p.id);
#ifndef MUTANT_RELAY_SHOW_HELLO_FIRST
        p.show=v.chosen?v.show:v2.show;
#else
        p.show=v2.show!=bc::Show::Everyone||!v.chosen?v2.show:v.show;
#endif
        p.friends=std::move(v.friends);p.cap=v.cap>=0?size_t(std::min<long>(v.cap,long(RelayPlayersMax))):config_.nearCap;}
    if(!h.havePosition)p.haveAt=false;
    if(!fresh){
        if(h.stream==0){
            restartStream(p);   // the player knows nobody: tell him everyone again
            // A broadcast player that knows nobody is a game that started again: what it showed is gone too, and
            // everyone near is handed out to it again.
            p.states={};p.jobTeam=0;p.jobDigest=0;p.jobGroup=0;++p.generation;p.havePublish=false;p.haveAt=false;p.feeds.clear();
            if(p.fight.on)endFight(p,bc::FightStatus::Gone,"its game started again");
            if(p.visits)leaveVisit(p,bc::FightStatus::Gone);
            for(auto id:p.shown)entered_.push_back({p.id,id});
        }
        else if(h.stream==p.stream&&uint32_t(h.ack-p.acked)<=p.pending.size()){
            p.pending.erase(p.pending.begin(),p.pending.begin()+long(h.ack-p.acked));p.acked=h.ack;}
    }
    place(p);
    {
        bc::Welcome w;w.base.id=p.id;w.base.sequence=h.sequence;w.base.stream=p.stream;w.base.enterMetres=uint16_t(config_.enterMetres);w.base.leaveMetres=uint16_t(config_.leaveMetres);
        w.base.timeoutSeconds=uint16_t((config_.timeoutMs+999)/1000);w.base.nearby=uint16_t(p.shown.size());
        w.t0=v2.t0;w.serverTime=std::min<uint64_t>(now,1ull<<53);for(size_t k=0;k<bc::StateKinds;++k)w.versions[k]=p.states[k].version;
        w.fullMetres=uint16_t(config_.fullMetres);w.animationMetres=uint16_t(config_.animationMetres);w.intervalMs=uint16_t(config_.intervalMs);w.budget=uint16_t(config_.budget);
        // Players who would be near but are not, for another build: the reason a group sees nobody is easy to miss.
        if(p.have){double enter=config_.enterMetres*config_.enterMetres;unsigned others=0;
            for(auto& [id,q]:players_)if(id!=p.id&&q.have&&q.area==p.area&&!compatible(p,q)&&distance2(p.position,q.position)<=enter)++others;
            w.otherBuild=uint16_t(std::min(others,65535u));}
        Buffer b=bc::encode(w);
        sendPlayer(p,b.data(),b.size());
    }
    flush(p);
    // After the ENTERs that went out (to the others in place(), to this player just now): the state of each one who came near.
    handOut();
}
void Relay::handOut(){
#ifndef MUTANT_RELAY_BCAST_ENTER_STATE
    auto pairs=std::move(entered_);entered_.clear();
    for(auto& [to,source]:pairs){
        auto t=players_.find(to),f=players_.find(source);
        if(t==players_.end()||f==players_.end()||!t->second.shown.count(source))continue;
        for(size_t k=0;k<bc::StateKinds;++k)if(f->second.states[k].version)share(t->second,f->second,k);}
#endif
}
void Relay::restartStream(Player& p){
    do{p.stream=config_.seed+ ++streams_;}while(!p.stream);
    p.acked=0;p.pending.clear();
    // A player is told of the players he is shown.
    for(auto id:p.shown)p.pending.push_back({true,id,players_.find(id)->second.nickname});
}
// The caller has already changed `to.nearby`: a stream that grew too long starts again from that set.
void Relay::event(Player& to,bool enter,const Player& who){
    if(to.link)return;   // a linked server's player is told nothing here
    if(to.pending.size()>=RelayPendingMax){restartStream(to);return;}
    to.pending.push_back({enter,who.id,enter?who.nickname:std::string()});
}
void Relay::flush(Player& p){
    if(p.link||p.pending.empty())return;
    Roster r;r.stream=p.stream;r.first=p.acked+1;
    size_t count=std::min(p.pending.size(),RosterEventsMax);
    r.events.assign(p.pending.begin(),p.pending.begin()+long(count));
    auto b=bc::encodeRoster(r);sendPlayer(p,b.data(),b.size());
#ifdef MUTANT_RELAY_ROSTER_ONCE
    p.pending.erase(p.pending.begin(),p.pending.begin()+long(count));p.acked+=uint32_t(count);
#endif
}
// Who is near `p` now that he has said where he is; who is shown to whom is chosen again (select) for `p` and for
// everyone whose players near changed.
void Relay::place(Player& p){
    double enter=config_.enterMetres*config_.enterMetres,leave=config_.leaveMetres*config_.leaveMetres;
    std::vector<Player*> changed;
    for(auto& entry:players_){
        Player& q=entry.second;if(q.id==p.id)continue;
        bool was=p.nearby.count(q.id)!=0;
#ifndef MUTANT_RELAY_NO_POSITION
        bool can=p.have&&q.have;
#else
        bool can=true;
#endif
#ifndef MUTANT_RELAY_AREA
        can=can&&p.area==q.area;
#endif
        can=can&&compatible(p,q);
        double d=0;for(unsigned i=0;i<3;++i)d+=(p.position[i]-q.position[i])*(p.position[i]-q.position[i]);
#ifndef MUTANT_RELAY_NO_HYSTERESIS
        bool now=can&&d<=(was?leave:enter);
#else
        (void)leave;bool now=can&&d<=enter;
#endif
        if(now==was)continue;
        if(now){p.nearby.insert(q.id);q.nearby.insert(p.id);}
        else{p.nearby.erase(q.id);q.nearby.erase(p.id);p.feeds.erase(q.id);q.feeds.erase(p.id);}
        changed.push_back(&q);
    }
    for(auto* q:changed){select(*q);flush(*q);}
    select(p);   // he moved: who is nearest may have changed (his ROSTER goes with his WELCOME, or the caller's flush)
}
// Of the players near a broadcast player, those he is shown: what his choice lets through (everyone, his friends,
// nobody), his friends first, then the nearest, at most his cap. One already shown counts `nearMargin` metres nearer
// than he is, so the set does not change with every step while two players stand about as far away. Who stops being
// shown leaves his roster (and his feed: nothing more of him is sent), who starts enters it and is handed out (his
// state goes before anyone asks: handOut). The caller sends the ROSTER (flush).
void Relay::select(Player& r){
    if(r.link)return;   // a linked player is told of nobody here
    struct Candidate {bool stranger;double d;uint64_t id;bool operator<(const Candidate& o) const {return stranger!=o.stranger?!stranger:d!=o.d?d<o.d:id<o.id;}};
    std::vector<Candidate> candidates;auto at=where(r);
    for(auto id:r.nearby){
        const Player& q=players_.at(id);
        // A linked server's player is a friend by his id on his own server (made from his key there, as here).
        bool friendly=r.friends.count(q.link?q.theirs:q.id)!=0;
#ifndef MUTANT_RELAY_SHOW_NOBODY
        if(r.show==bc::Show::Nobody)continue;
#endif
#ifndef MUTANT_RELAY_SHOW_FRIENDS
        if(r.show==bc::Show::Friends&&!friendly)continue;
#endif
#ifdef MUTANT_RELAY_NEAR_FRIENDS_FIRST
        friendly=false;
#endif
        // A runner of his convoy (the same job's convoy, his last job signals and theirs: a race's rivals, a convoy's
        // members) comes first as a friend does, so that the others of a race never vanish in a crowd. Not a choice: who
        // he chose not to be shown is left out above.
#ifndef MUTANT_RELAY_NEAR_CONVOY
        if(r.jobTeam&&!q.link&&q.jobTeam==r.jobTeam&&q.jobDigest==r.jobDigest)friendly=true;
#endif
        double d=std::sqrt(distance2(at,where(q)));
#ifndef MUTANT_RELAY_NEAR_HYSTERESIS
        if(r.shown.count(id))d-=config_.nearMargin;
#endif
#ifdef MUTANT_RELAY_NEAR_NEAREST
        d=double(id);
#endif
        candidates.push_back({!friendly,d,id});}
#ifndef MUTANT_RELAY_NEAR_CAP
    size_t cap=r.cap;
#ifdef MUTANT_RELAY_NEAR_LINKED
    // The mutant: linked servers' players are shown besides the cap.
    size_t remote=0;for(auto& c:candidates)remote+=players_.at(c.id).link!=0;cap=cap?cap+remote:0;
    std::sort(candidates.begin(),candidates.end());
    std::stable_partition(candidates.begin(),candidates.end(),[&](const Candidate& c){return players_.at(c.id).link!=0;});
    if(cap&&candidates.size()>cap)candidates.resize(cap);
#else
    if(cap&&candidates.size()>cap){std::nth_element(candidates.begin(),candidates.begin()+long(cap),candidates.end());candidates.resize(cap);}
#endif
#endif
    std::set<uint64_t> next;for(auto& c:candidates)next.insert(c.id);
    for(auto it=r.shown.begin();it!=r.shown.end();){
        if(next.count(*it)){++it;continue;}
        // What is queued for him goes before the LEAVE: no entry arrives from a player his roster no longer has.
        sendBatch(r,now_);
        uint64_t id=*it;it=r.shown.erase(it);r.feeds.erase(id);event(r,false,players_.at(id));}
    for(auto id:next)if(r.shown.insert(id).second){event(r,true,players_.at(id));entered_.push_back({r.id,id});}
}
void Relay::remove(uint64_t id,const char* why){
    auto it=players_.find(id);if(it==players_.end())return;
    // His fight ends for its visitors (the fight is his game's), and he is no longer a visitor of another.
#ifndef MUTANT_RELAY_FIGHT_OWNER_GONE
    if(it->second.fight.on)endFight(it->second,bc::FightStatus::Gone,"its owner left");
#endif
    if(it->second.visits)leaveVisit(it->second,bc::FightStatus::Gone);
    for(auto& [other,q]:players_)q.fight.offeredAt.erase(id);
    fightNames_[id]={it->second.link,it->second.theirs};
    Player gone=std::move(it->second);players_.erase(it);
    if(gone.link){--remotes_;auto& l=links_[gone.link-1];l.remote.erase(gone.theirs);++l.stats.left;}
    else{byAddress_.erase(gone.address);for(auto& l:links_)if(l.exported.erase(id))l.presentDue=true;}
    for(auto other:gone.nearby){
        Player& q=players_.find(other)->second;q.nearby.erase(id);q.feeds.erase(id);
        bool told=q.shown.erase(id)!=0;
        if(told)sendBatch(q,now_);   // his entries already queued go before the LEAVE
#ifndef MUTANT_RELAY_NO_LEAVE
        if(told)event(q,false,gone);
#else
        (void)told;
#endif
        select(q);flush(q);   // a broadcast player may now be shown another one in his place
    }
    handOut();
    note("relay: player "+hex(id)+(gone.link?" ("+gone.nickname+")":std::string())+" "+why+", "+std::to_string(players())+" players"+(remotes_?" and "+std::to_string(remotes_)+" of linked servers":""));
}
void Relay::tick(uint64_t now){
    now_=std::max(now_,now);
    if(config_.regionLinks)for(auto& l:config_.regionLinks())addLink(l);
    if(config_.everyFew&&now_>=nextFew_){nextFew_=now_+5000;config_.everyFew(players());}
#ifndef MUTANT_RELAY_EVICT
    if(config_.evicted)for(auto id:config_.evicted()){auto it=players_.find(id);if(it!=players_.end()&&!it->second.link)remove(id,"removed by the owner");}
#endif
#ifndef MUTANT_RELAY_NO_TIMEOUT
    std::vector<uint64_t> silent;
    for(auto& entry:players_)if(!entry.second.link&&now>entry.second.lastSeen&&now-entry.second.lastSeen>config_.timeoutMs)silent.push_back(entry.first);
    for(auto id:silent){++stats_.timedOut;remove(id,"timed out");}
#else
    (void)now;
#endif
    fightTick(now);
    for(size_t i=0;i<links_.size();++i)linkTick(links_[i],i,now);
    flush(now);
    // Where each player of this server is, for the server's collections: about once a second, only with a position.
    if(config_.spotted)for(auto& entry:players_){
        Player& p=entry.second;
        if(p.link||now<p.spottedAt+timers_.relaySpottedMs)continue;
#ifndef MUTANT_RELAY_SPOT_NO_POSITION
        if(!p.have)continue;
#endif
        p.spottedAt=now;config_.spotted(p.id,p.area,where(p),p.haveYaw,p.yaw,p.nickname);}
    if(config_.online){
        std::vector<std::string> names;
#ifndef MUTANT_RELAY_ONLINE_LINKS
        for(auto& entry:players_)if(!entry.second.link)names.push_back(entry.second.nickname);
#else
        for(auto& entry:players_)names.push_back(entry.second.nickname);
#endif
        std::sort(names.begin(),names.end());
#ifndef MUTANT_RELAY_ONLINE_STALE
        if(!onlineTold_||names!=onlineSaid_){onlineTold_=true;onlineSaid_=names;config_.online(std::move(names));}
#else
        if(!onlineTold_){onlineTold_=true;onlineSaid_=names;config_.online(std::move(names));}
#endif
    }
}

// ---- Broadcast mode ---------------------------------------------------------------------------------------------------
void Relay::receiveBroadcast(const RelayAddress& from,Player* sender,const uint8_t* data,size_t size,uint64_t now,bool authenticated,uint64_t authenticatedId){
    bc::Message m;
    if(bc::parse(data,size,m)!=Error::None){++stats_.malformed;return;}
    // The player a PUBLISH, STATE or FETCH is from: the one this address belongs to, never the id it names. A sealed
    // datagram is attributed to the id the handshake proved and to nothing else.
    auto from2=[&](uint64_t named)->Player*{
        if(!sender){++stats_.unknownSource;return nullptr;}
        if(authenticated){
#ifndef MUTANT_RELAY_SEALED_NAMED
            if(named!=authenticatedId||sender->id!=authenticatedId){++stats_.sealedSpoofed;return nullptr;}
#endif
            return sender;
        }
#ifndef MUTANT_RELAY_BCAST_SPOOF
        if(named!=sender->id){++stats_.spoofed;return nullptr;}
        return sender;
#else
        auto it=players_.find(named);return it==players_.end()?sender:&it->second;
#endif
    };
    switch(m.type){
    case bc::Type::Hello:hello(from,m.hello,now,authenticated,authenticatedId);return;
    case bc::Type::Publish:if(auto* p=from2(m.publish.player))publish(*p,m.publish,now);return;
    case bc::Type::State:if(auto* p=from2(m.state.player))state(*p,m.state);return;
    case bc::Type::Fetch:if(auto* p=from2(m.fetch.player))fetch(*p,m.fetch.source,now);return;
    case bc::Type::Fight:if(auto* p=from2(m.fight.player))fight(*p,m.fight,now);return;
    case bc::Type::Join:if(auto* p=from2(m.join.player))join(*p,m.join);return;
    case bc::Type::Post:if(auto* p=from2(m.post.player))post(*p,m.post);return;
    case bc::Type::Mark:
#ifdef MUTANT_RELAY_MARK_ANY_SOURCE
        if(!sender){auto it=players_.find(m.mark.player);if(it!=players_.end()){mark(it->second,m.mark,now);return;}}
#endif
        if(auto* p=from2(m.mark.player))mark(*p,m.mark,now);
        return;
    case bc::Type::Signal:if(auto* p=from2(m.signal.player))signal(*p,m.signal,now);return;
    case bc::Type::Steer:if(auto* p=from2(m.steer.player))steer(*p,m.steer,size,now);return;
    case bc::Type::Act:if(auto* p=from2(m.act.player))act(*p,m.act,size,now);return;
    case bc::Type::Shot:if(auto* p=from2(m.act.player))shot(*p,m.act,size,now);return;
    case bc::Type::Sound:if(auto* p=from2(m.act.player))sound(*p,m.act,size,now);return;
    case bc::Type::Drive:if(auto* p=from2(m.act.player))drive(*p,m.act,size,now);return;
    case bc::Type::Bye:
#ifndef MUTANT_RELAY_SEALED_BYE
        // The handshake spoke for this player; a sealed BYE needs no inner token.
        if(authenticated){if(sender&&sender->id==m.bye.id)remove(sender->id,"left");return;}
#endif
        if(sender&&sender->id==m.bye.id&&rightToken(m.bye.token,m.bye.id))remove(sender->id,"left");
        return;
    default:++stats_.malformed;return;   // the server's own message types are not for the server
    }
}
bool Relay::publish(Player& s,const bc::Update& u,uint64_t now){
#ifndef MUTANT_RELAY_BCAST_ORDER
    if(s.havePublish&&(!bc::later(u.sequence,s.publishSequence)||u.stamp<=s.publishStamp)){++stats_.staleUpdates;return false;}
#endif
#ifndef MUTANT_RELAY_BCAST_STAMP
    // The stamp is on this clock (the player learnt it from WELCOME): a sample from the future or long ago is no sample.
    if(u.stamp>now+BroadcastStampAheadMs||u.stamp+BroadcastStampBehindMs<now){++stats_.badStamps;return false;}
#endif
    s.havePublish=true;s.publishSequence=u.sequence;s.publishStamp=u.stamp;
    bool teleport=false;
    if(u.parts&bc::HasPresence){
        auto at=bc::presencePosition(u.presence);
        if(positionValid(at)){s.at=at;s.haveAt=s.have;
#ifndef MUTANT_STATS_RELAY_HOOK
            // The server's travel totals (stats.h): this server's own players' accepted samples only.
            if(!s.link&&config_.travelled)config_.travelled(s.id,s.area,at,bc::presenceFlags(u.presence),now);
#endif
        }
#ifndef MUTANT_RELAY_SPOT_YAW
        // His facing (collections): the core's yaw, int16 of pi at frame byte 90 (block byte 22).
        s.yaw=double(int16_t(uint16_t(ds::relay::detail::get(u.presence+22,2))))*3.14159265358979323846/32767.;s.haveYaw=true;
#endif
        teleport=(bc::presenceFlags(u.presence)&bc::TeleportFlag)!=0;}
    ++stats_.published;
    Reach reach{config_.fullMetres*config_.fullMetres,config_.animationMetres*config_.animationMetres,config_.intervalMs};
    Buffer merged;
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_NEAR_HIDDEN
        if(!r.shown.count(s.id)){++stats_.unshown;continue;}   // near, but not one he is shown: he is sent nothing of him
#endif
        bc::Update out;
        if(!interest(r.feeds[s.id],u,distance2(where(s),where(r)),reach,teleport,now,out,merged,stats_.thinned))continue;
        out.player=s.id;out.generation=s.generation;
        enqueue(r,out,now);
    }
    // To the linked servers this player is sent to (only a player of this server: none is sent on, so no loops).
#ifndef MUTANT_LINK_PRESENCE_REEXPORT
    if(!s.link)
#endif
        for(auto& l:links_){auto e=l.exported.find(s.id);if(e!=l.exported.end())linkUpdate(l,e->second,s,u,teleport,now);}
    return true;
}
// What one receiver d2 (squared metres) away is sent of an update: false for nothing (left out by interest, its
// one-frame pulses kept in the feed for the next one sent). out may point into `merged`.
bool Relay::interest(Player::Feed& f,const bc::Update& u,double d,const Reach& reach,bool teleport,uint64_t now,bc::Update& out,Buffer& merged,uint64_t& thinned){
#ifndef MUTANT_RELAY_BCAST_ANIMATION_FAR
    bool withAnimation=(u.parts&bc::HasAnimation)&&d<=reach.animation2;
#else
    bool withAnimation=(u.parts&bc::HasAnimation)!=0;
#endif
#ifndef MUTANT_RELAY_BCAST_TELEPORT
    bool always=teleport;
#else
    bool always=false;(void)teleport;
#endif
#ifndef MUTANT_RELAY_BCAST_INTEREST
    bool due=d<=reach.full2||always||!f.sent||now>=f.lastSent+reach.intervalMs;
#else
    bool due=true;(void)always;
#endif
    if(!due){
#ifndef MUTANT_RELAY_BCAST_ROSE
        // Left out: its one-frame pulses go with the next sample this receiver is sent.
        if(withAnimation){size_t n=u.animation[0];for(size_t k=0;k<n;++k)f.rose[k]|=u.animation[1+n+k];f.roseBytes=uint8_t(std::max<size_t>(f.roseBytes,n));}
#endif
        ++thinned;return false;}
    out=u;
    if(!withAnimation){out.parts&=uint8_t(~bc::HasAnimation);out.animation=nullptr;out.animationSize=0;}
    else if(f.roseBytes){
        // The pulses gathered while samples were left out, merged into this one (its bool bytes widened if need be).
        size_t n=u.animation[0],wide=std::max<size_t>(n,f.roseBytes),size=u.animationSize+2*(wide-n);
        if(size<=bc::AnimationMax){
            merged.assign(1,uint8_t(wide));
            for(size_t k=0;k<wide;++k)merged.push_back(k<n?u.animation[1+k]:0);
            for(size_t k=0;k<wide;++k)merged.push_back(uint8_t((k<n?u.animation[1+n+k]:0)|f.rose[k]));
            merged.insert(merged.end(),u.animation+1+2*n,u.animation+u.animationSize);
            out.animation=merged.data();out.animationSize=merged.size();}
    }
    if(withAnimation){f.rose={};f.roseBytes=0;}
    if(!out.parts)return false;   // an animation sample alone for a receiver beyond the animation distance
    f.sent=true;f.lastSent=now;
    return true;
}
void Relay::enqueue(Player& r,const bc::Update& u,uint64_t now){
    size_t size=bc::entrySize(u);
#ifndef MUTANT_RELAY_BCAST_BUDGET
    if(!r.batch.empty()&&r.batch.size()+size>config_.budget)sendBatch(r,now);
#else
    if(!r.batch.empty()&&r.batch.size()+size>bc::MaxDatagram)sendBatch(r,now);
#endif
    if(r.batch.empty()){bc::beginFrame(r.batch);r.batchSince=now;}
    bc::appendEntry(r.batch,u);++stats_.entries;
    if(config_.flushMs==0||r.batch[16]==255)sendBatch(r,now);
}
void Relay::sendBatch(Player& r,uint64_t now){
    if(r.batch.empty())return;
    bc::finishFrame(r.batch,std::min<uint64_t>(now,1ull<<53));sendPlayer(r,r.batch.data(),r.batch.size());
    ++stats_.frames;stats_.frameBytes+=r.batch.size();r.batch.clear();
}
void Relay::flush(uint64_t now){
    for(auto& [id,p]:players_)if(!p.batch.empty()&&now>=p.batchSince+config_.flushMs)sendBatch(p,now);
    for(auto& l:links_)if(!l.batch.empty()&&now>=l.batchSince+config_.flushMs)linkBatch(l,now);
}
uint64_t Relay::flushDue() const {
    uint64_t due=std::numeric_limits<uint64_t>::max();
    for(auto& [id,p]:players_)if(!p.batch.empty())due=std::min(due,p.batchSince+config_.flushMs);
    for(auto& l:links_)if(!l.batch.empty())due=std::min(due,l.batchSince+config_.flushMs);
    return due;
}
void Relay::state(Player& s,const bc::StatePost& st){
    size_t k=size_t(st.kind)-1;auto& blob=s.states[k];
#ifndef MUTANT_RELAY_BCAST_STATE_OLD
    if(blob.version&&!bc::later(st.version,blob.version)){++stats_.staleStates;return;}   // a repeat, or one that arrived late
#endif
    ++stats_.states;takeState(s,k,st.version,st.payload,st.size);
}
// New bytes of one kind (version 0: none any more): kept, counted in the generation, and handed to everyone near and
// to the linked servers he is sent to. Nothing goes out for version 0: the receivers ask, seeing the generation.
bool Relay::takeState(Player& s,size_t k,uint32_t version,const uint8_t* bytes,size_t size){
    auto& blob=s.states[k];
    if(!version){if(!blob.version)return false;blob={};++s.generation;return true;}
    blob.version=version;blob.bytes.assign(bytes,bytes+size);++s.generation;
    for(auto id:s.nearby){auto it=players_.find(id);if(it!=players_.end()&&it->second.shown.count(s.id))share(it->second,s,k);}
    if(!s.link)for(auto& l:links_)if(l.exported.count(s.id))linkSendShare(l,s,k);
    return true;
}
void Relay::fetch(Player& r,uint64_t source,uint64_t now){
    auto it=players_.find(source);
#ifndef MUTANT_RELAY_BCAST_FETCH_FAR
    if(it==players_.end()||!r.shown.count(source)){++stats_.notNear;return;}
#else
    if(it==players_.end()||it->first==r.id){++stats_.notNear;return;}
#endif
    auto& f=r.feeds[source];
    if(f.fetchAt&&now<f.fetchAt)return;   // one answer in relayFetchEveryMs: a FETCH costs four datagrams out
    f.fetchAt=now+timers_.relayFetchEveryMs;++stats_.fetches;
    // Every kind, the empty ones too (version 0): the asker learns what is not there any more.
    for(size_t k=0;k<bc::StateKinds;++k)share(r,it->second,k);
}
void Relay::share(Player& to,const Player& from,size_t k){
    if(to.link)return;
    bc::Share h;h.source=from.id;h.kind=bc::StateKind(k+1);h.version=from.states[k].version;h.generation=from.generation;
    for(size_t i=0;i<bc::StateKinds;++i)h.versions[i]=from.states[i].version;
    h.payload=from.states[k].bytes.data();h.size=h.version?from.states[k].bytes.size():0;
    auto b=bc::encode(h);sendPlayer(to,b.data(),b.size());++stats_.shares;
}

// ---- Bug marks (README.md, "Bug marks") -------------------------------------------------------------------------------
// One line in the server's log, and the mark to the players near who are sent this player's updates (shown him).
void Relay::mark(Player& s,const bc::Mark& k,uint64_t now){
    if(s.link)return;   // a linked server's player sends nothing here
    while(!s.marks.empty()&&s.marks.front()+bc::MarkHourMs<=now)s.marks.pop_front();
#ifndef MUTANT_RELAY_MARK_RATE
    if((!s.marks.empty()&&now<s.marks.back()+timers_.relayMarkEveryMs)||s.marks.size()>=bc::MarksPerHour){++stats_.marksRefused;return;}
#endif
    s.marks.push_back(now);++stats_.marks;
    note("bugmark "+std::to_string(k.mark)+" from "+hex(s.id)+" ("+(s.nickname.empty()?std::string("no name"):s.nickname)+") at "+std::to_string(utc?utc():now));
    bc::Mark out;out.player=s.id;out.mark=k.mark;Buffer b=bc::encodeMarked(out);
#ifndef MUTANT_RELAY_MARK_FAR
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_MARK_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.marksSent;}
#else
    for(auto& [id,r]:players_)if(id!=s.id&&!r.link){sendPlayer(r,b.data(),b.size());++stats_.marksSent;}
#endif
}

// ---- MULEs in the same place (README.md, "MULEs in the same place") --------------------------------------------------
// The groups one game holds, to the players near who are shown it: the rule, the rate and the reach of every cell first.
void Relay::steer(Player& s,const bc::Steer& k,size_t bytes,uint64_t now){
    if(s.link)return;   // a linked server's player sends nothing here
    auto refuse=[&]{++stats_.steersRefused;};
#ifndef MUTANT_RELAY_STEER_RULE
    if(config_.steer&&!config_.steer())return refuse();
#endif
#ifndef MUTANT_RELAY_STEER_RATE
    if(s.steered&&now<s.steerAt+timers_.relaySteerEveryMs)return refuse();
#endif
    if(!s.have&&!s.haveAt)return refuse();
    // Where the relay has him, in the game's flat axes (the core's State is x, up, then the game's y).
    const auto here=where(s);
#ifndef MUTANT_RELAY_STEER_REACH
    for(auto& g:k.groups){auto c=bc::steerCentre(g.x,g.y);if(std::hypot(c[0]-here[0],c[1]-here[2])>bc::SteerReachMetres)return refuse();}
#else
    (void)here;
#endif
    s.steered=true;s.steerAt=now;++stats_.steers;stats_.steerBytesIn+=bytes;
    bc::Steer out=k;out.player=s.id;Buffer b=bc::encodeSteered(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_STEER_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.steersSent;stats_.steerBytesOut+=b.size();}
}

// ---- Enemy animation (README.md, "Enemy animation (ACT)") ---------------------------------------------------------------
// The payload is the mod's own: the relay checks the rule, the rate and that it has a place for the sender, nothing else.
void Relay::act(Player& s,const bc::Act& k,size_t bytes,uint64_t now){
    if(s.link)return;   // a linked server's player sends nothing here
    auto refuse=[&]{++stats_.actsRefused;};
#ifndef MUTANT_RELAY_ACT_RULE
    if(config_.steer&&!config_.steer())return refuse();
#endif
#ifndef MUTANT_RELAY_ACT_RATE
    if(s.acted&&now<s.actAt+timers_.relayActEveryMs)return refuse();
#endif
    if(!s.have&&!s.haveAt)return refuse();
    s.acted=true;s.actAt=now;++stats_.acts;stats_.actBytesIn+=bytes;
    bc::Act out=k;out.player=s.id;Buffer b=bc::encodeActed(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_ACT_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.actsSent;stats_.actBytesOut+=b.size();}
}

// ---- Shots (core/broadcast.h types 118, 119): the payload is the mod's own; the relay checks the rate and that it has a place for
// the sender, nothing else, and passes it on as an ACT goes.
void Relay::shot(Player& s,const bc::Act& k,size_t bytes,uint64_t now){
    if(s.link)return;
    auto refuse=[&]{++stats_.shotsRefused;};
#ifndef MUTANT_RELAY_SHOT_RATE
    if(s.shotted&&now<s.shotAt+timers_.relayActEveryMs)return refuse();
#endif
    if(!s.have&&!s.haveAt)return refuse();
    s.shotted=true;s.shotAt=now;++stats_.shots;stats_.shotBytesIn+=bytes;
    bc::Act out=k;out.player=s.id;Buffer b=bc::encodeShotted(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_SHOT_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.shotsSent;stats_.shotBytesOut+=b.size();}
}

// ---- Sound and voice (core/broadcast.h types 120, 121): the payload is the mod's own; the relay checks the rate and that it has a place for
// the sender, nothing else, and passes it on as an ACT goes: to the players near who are shown him (the interest cull: nobody far hears him).
void Relay::sound(Player& s,const bc::Act& k,size_t bytes,uint64_t now){
    if(s.link)return;
    auto refuse=[&]{++stats_.soundsRefused;};
#ifndef MUTANT_RELAY_SOUND_RATE
    if(s.sounded&&now<s.soundAt+timers_.relayActEveryMs)return refuse();
#endif
    if(!s.have&&!s.haveAt)return refuse();
    s.sounded=true;s.soundAt=now;++stats_.sounds;stats_.soundBytesIn+=bytes;
    bc::Act out=k;out.player=s.id;Buffer b=bc::encodeSounded(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_SOUND_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.soundsSent;stats_.soundBytesOut+=b.size();}
}

// ---- Driven vehicles (core/broadcast.h types 122, 123): the payload is the mod's own; the relay checks the rate (four fifths of
// DriveEveryMs, for the network's jitter) and that it has a place for the sender, nothing else, and passes it on as an ACT goes.
void Relay::drive(Player& s,const bc::Act& k,size_t bytes,uint64_t now){
    if(s.link)return;
    auto refuse=[&]{++stats_.drivesRefused;};
#ifndef MUTANT_RELAY_DRIVE_RATE
    if(s.drove&&now<s.driveAt+bc::DriveEveryMs*4/5)return refuse();
#endif
    if(!s.have&&!s.haveAt)return refuse();
    s.drove=true;s.driveAt=now;++stats_.drives;stats_.driveBytesIn+=bytes;
    bc::Act out=k;out.player=s.id;Buffer b=bc::encodeDriven(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_DRIVE_HIDDEN
        if(!r.shown.count(s.id))continue;   // near, but not shown him: he is sent nothing of him
#endif
        sendPlayer(r,b.data(),b.size());++stats_.drivesSent;stats_.driveBytesOut+=b.size();}
}

// ---- Pings and likes (README.md, "Pings and likes") ------------------------------------------------------------------
// A ping to the players near who are shown the sender; a like to the one player it names, while he is near, shown the
// sender and within LikeReachMetres of where the server has him; blood for a downed or caught player and a carry's ask
// the same way within RescueReachMetres and CarryReachMetres, their other messages as a like. The rate is per player,
// every kind together. An Odradek scan (kind Scan, with what it marked; README.md "Odradek scans") goes where a ping
// goes, under the same rate, and stays on this server.
void Relay::signal(Player& s,const bc::Signal& k,uint64_t now){
    if(s.link)return;
    auto refuse=[&]{++stats_.signalsRefused;};
    if(!s.have&&!s.haveAt)return refuse();
    {   // Jobs first: their rate is their own.
        const auto here=where(s);
        auto apart=[](const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(int i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);};
        bc::Signal out=k;out.player=s.id;
    // Jobs (../docs/reference/features/jobs.md, "Interfaces as built"): their own rate; JobJoin to the players near who are shown the
    // sender; JobEvent and JobLeave to them and to every member of the same convoy and job wherever he is. Never across
    // a link.
    if(bc::jobKind(k.kind)){
        while(!s.jobs.empty()&&s.jobs.front()+bc::SignalMinuteMs<=now)s.jobs.pop_front();
#ifndef MUTANT_RELAY_JOB_RATE
#ifndef MUTANT_RELAY_JOB_GAP
        // Not one every JobEveryMs here: the player keeps that by its clock, and two can arrive closer (a stall, the network).
        if((s.jobs.size()>=bc::JobBurst&&now<s.jobs[s.jobs.size()-bc::JobBurst]+bc::JobBurstMs)||s.jobs.size()>=bc::JobsPerMinute)return refuse();
#else
        if((!s.jobs.empty()&&now<s.jobs.back()+bc::JobEveryMs)||s.jobs.size()>=bc::JobsPerMinute)return refuse();   // the mutant: a jittered one lost
#endif
#endif
        if(apart(k.place,here)>bc::PingReachMetres)return refuse();
        s.jobs.push_back(now);++stats_.signals;++stats_.jobSignals;
        const uint32_t team=bc::jobTeam(k.target),team0=s.jobTeam,digest0=s.jobDigest;
        // Membership comes only from a JobJoin naming the convoy (sent at the countdown, at the start): he joins the group
        // of a member near him, or starts one. A JobEvent or JobLeave goes beyond the players near only from a member, to
        // his group: naming a convoy is not joining it.
        const bool member=s.jobTeam&&s.jobTeam==team&&s.jobDigest==k.serial,open=config_.askEveryone&&config_.askEveryone();
#ifndef MUTANT_RELAY_JOB_MEMBER
        if(k.kind==bc::SignalKind::JobJoin&&team&&!member){
            uint64_t group=s.id;
            for(auto id:s.nearby){auto it=players_.find(id);if(it!=players_.end()&&it->second.jobTeam==team&&it->second.jobDigest==k.serial&&it->second.jobGroup){group=it->second.jobGroup;break;}}
            // On a server open to everyone a run is found in its list, and who joins it comes from anywhere.
            if(group==s.id&&open)for(auto& [id,q]:players_)if(id!=s.id&&!q.link&&q.jobTeam==team&&q.jobDigest==k.serial&&q.jobGroup){group=q.jobGroup;break;}
            s.jobTeam=team;s.jobDigest=k.serial;s.jobGroup=group;}
#else
        if(k.kind!=bc::SignalKind::JobLeave&&team&&!member){s.jobTeam=team;s.jobDigest=k.serial;s.jobGroup=1;}
#endif
        // The mode of the convoy he is a member of, as his JobJoin says it (3: a hostile race).
        if(k.kind==bc::SignalKind::JobJoin&&team&&s.jobTeam==team&&s.jobDigest==k.serial)s.jobMode=bc::jobField(k.target);
        const uint64_t group=s.jobGroup;const bool routed=(open||k.kind!=bc::SignalKind::JobJoin)&&team&&s.jobTeam==team&&s.jobDigest==k.serial;
        if(routed&&k.kind==bc::SignalKind::JobJoin&&bc::jobArg(k.target)==bc::JobStateRunning&&config_.running)config_.running(s.id,s.nickname,k.serial,bc::jobField(k.target),team);
        if(k.kind==bc::SignalKind::JobLeave&&routed){if(config_.ranOut)config_.ranOut(s.id,k.serial,team);s.jobTeam=0;s.jobDigest=0;s.jobGroup=0;s.jobMode=0;}
        if(s.jobTeam!=team0||s.jobDigest!=digest0){   // another convoy: who comes first for him, and for those near him, changed
            select(s);flush(s);for(auto id:s.nearby){auto it=players_.find(id);if(it!=players_.end()&&!it->second.link){select(it->second);flush(it->second);}}}
        Buffer b=bc::encodeSignalled(out);std::set<uint64_t> told;
        for(auto id:s.nearby){
            auto it=players_.find(id);if(it==players_.end())continue;
            Player& r=it->second;if(r.link||!r.shown.count(s.id))continue;
            sendPlayer(r,b.data(),b.size());++stats_.signalsSent;told.insert(id);}
        if(k.kind==bc::SignalKind::JobJoin&&!team&&open&&bc::jobArg(k.target)==bc::JobStateNone){   // his wish is over: whoever heard of it hears that too
            s.askedAt=0;if(config_.askedNoMore)config_.askedNoMore(s.id,k.serial);
            for(auto& [id,r]:players_){if(id==s.id||told.count(id)||r.link)continue;sendPlayer(r,b.data(),b.size());++stats_.signalsSent;}}
        else if(k.kind==bc::SignalKind::JobJoin&&!team&&open&&(!s.askedAt||now>=s.askedAt+RelayConfig::AskEveryMs)){
            s.askedAt=now;if(config_.asked)config_.asked(s.id,s.nickname,k.serial,bc::jobField(k.target));
            for(auto& [id,r]:players_){if(id==s.id||told.count(id)||r.link)continue;sendPlayer(r,b.data(),b.size());++stats_.signalsSent;}}
#ifndef MUTANT_RELAY_JOB_TEAM
        if(routed)
            for(auto& [id,r]:players_){
                if(id==s.id||told.count(id)||r.link||r.jobTeam!=team||r.jobDigest!=k.serial||r.jobGroup!=group)continue;
                sendPlayer(r,b.data(),b.size());++stats_.signalsSent;}
#endif
        return;}
    }
    if(bc::hostileKind(k.kind))return hostile(s,k,now);
    if(k.kind==bc::SignalKind::CasesChanged)return casePoke(s,k,now);
    while(!s.signals.empty()&&s.signals.front()+bc::SignalMinuteMs<=now)s.signals.pop_front();
#ifndef MUTANT_RELAY_SIGNAL_RATE
    if((!s.signals.empty()&&now<s.signals.back()+timers_.relaySignalEveryMs)||s.signals.size()>=bc::SignalsPerMinute)return refuse();
#endif
    const auto here=where(s);
    auto apart=[](const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(int i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);};
    bc::Signal out=k;out.player=s.id;
#ifndef MUTANT_RELAY_SCAN_LIKE
    if(k.kind==bc::SignalKind::Ping||k.kind==bc::SignalKind::Scan||k.kind==bc::SignalKind::QuickChat){   // a scan goes where a ping goes, with its marks; so does quick chat
#else
    if(k.kind==bc::SignalKind::Ping||k.kind==bc::SignalKind::QuickChat){
#endif
        if(k.kind!=bc::SignalKind::QuickChat){
#ifndef MUTANT_RELAY_SIGNAL_REACH
            if(apart(k.place,here)>bc::PingReachMetres)return refuse();   // a ping is where its porter is, or looks
#endif
        }else out.place=here;   // quick chat: always stamped with the server's own place of the sender
        s.signals.push_back(now);++stats_.signals;
        Buffer b=bc::encodeSignalled(out);
        for(auto id:s.nearby){
            auto it=players_.find(id);if(it==players_.end())continue;
            Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_SIGNAL_HIDDEN
            if(!r.shown.count(s.id))continue;   // near, but not shown him
#endif
            sendPlayer(r,b.data(),b.size());++stats_.signalsSent;}
        // And to every linked server he is sent to that takes signals (it judges who of its players gets it). A scan's
        // marks have no place in the link's SIGNAL: it stays on this server; so does quick chat (its target is a line).
#ifndef MUTANT_LINK_SCAN_ACROSS
        if(k.kind==bc::SignalKind::Ping)
#endif
        for(auto& l:links_){
#ifndef MUTANT_LINK_SIGNAL_SEND_OFF
            if(!l.config.signals)continue;
#endif
            if(!l.up||!l.exported.count(s.id))continue;
            auto c=presence::encodeSignal(out);linkSend(l,presence::Type::Signal,c.data(),c.size());++l.stats.signalsOut;}
        return;}
    // A route challenge started together (../docs/ROUTES.md, "Starting together"): the start is now, for him and for the
    // players near who are shown him and within RaceReachMetres of him, all told at once. Never across a link.
    if(k.kind==bc::SignalKind::RaceGo)return refuse();   // the server's answer, never a player's
    if(k.kind==bc::SignalKind::RaceStart){
        if(apart(k.place,here)>bc::PingReachMetres)return refuse();
#ifndef MUTANT_RELAY_RACE_EVERY
        if(s.raceAt&&now<s.raceAt+timers_.relayRaceEveryMs)return refuse();
#endif
        s.signals.push_back(now);s.raceAt=now;++stats_.signals;++stats_.races;
        out.kind=bc::SignalKind::RaceGo;out.place=here;Buffer b=bc::encodeSignalled(out);
        sendPlayer(s,b.data(),b.size());++stats_.signalsSent;
        for(auto id:s.nearby){
            auto it=players_.find(id);if(it==players_.end())continue;
            Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_RACE_REACH
            if(!r.shown.count(s.id)||apart(where(r),here)>bc::RaceReachMetres)continue;
#endif
            sendPlayer(r,b.data(),b.size());++stats_.signalsSent;}
        return;}
    // A like, blood for a downed or caught player (BloodGive) and his game's answer (BloodGiven), or a carry's messages
    // (an ask within CarryReachMetres): one named player.
#ifdef MUTANT_STATS_RELAY_LIKE
    if(config_.liked&&k.kind==bc::SignalKind::Like)config_.liked(s.id,k.target,k.serial);   // the mutant: counted before it is accepted
#endif
    auto it=players_.find(k.target);
    if(it!=players_.end()&&it->second.link){
        // For a linked server's player: near him and within reach here; whether he is shown the sender, and his reach
        // there, his own server decides. It goes as his id there.
        Player& t=it->second;Link& l=links_[t.link-1];
        if(k.kind!=bc::SignalKind::Like)return refuse();   // blood for a downed player stays between players of one server
#ifndef MUTANT_LINK_SIGNAL_SEND_OFF
        if(!l.config.signals)return refuse();
#endif
        if(!l.up||!l.exported.count(s.id)||!s.nearby.count(t.id)||apart(where(t),here)>bc::LikeReachMetres)return refuse();
        s.signals.push_back(now);++stats_.signals;
        out.target=t.theirs;out.place=here;auto c=presence::encodeSignal(out);linkSend(l,presence::Type::Signal,c.data(),c.size());++l.stats.signalsOut;
        return;}
#ifndef MUTANT_RELAY_SIGNAL_LIKE_ANY
    if(it==players_.end()||it->second.link||!s.nearby.count(k.target)||!it->second.shown.count(s.id))return refuse();
#if !defined(MUTANT_RELAY_RESCUE_REACH)&&!defined(MUTANT_RELAY_CARRY_REACH)
    const double reach=(k.kind==bc::SignalKind::BloodGive||k.kind==bc::SignalKind::PullFree||k.kind==bc::SignalKind::PullOrBlood)?bc::RescueReachMetres
                      :k.kind==bc::SignalKind::CarryAsk?bc::CarryReachMetres:bc::LikeReachMetres;
#elif defined(MUTANT_RELAY_RESCUE_REACH)
    const double reach=k.kind==bc::SignalKind::CarryAsk?bc::CarryReachMetres:bc::LikeReachMetres;
#else
    const double reach=k.kind==bc::SignalKind::BloodGive?bc::RescueReachMetres:bc::LikeReachMetres;
#endif
    if(apart(where(it->second),here)>reach)return refuse();
#else
    if(it==players_.end())return refuse();
#endif
    s.signals.push_back(now);++stats_.signals;
#ifndef MUTANT_STATS_RELAY_LIKE
    if(config_.liked&&k.kind==bc::SignalKind::Like)config_.liked(s.id,k.target,k.serial);   // only an accepted like counts in the server's statistics (blood given is not a like)
#endif
    out.place=here;Buffer b=bc::encodeSignalled(out);sendPlayer(it->second,b.data(),b.size());++stats_.signalsSent;
}

// ---- Cases changed (core/broadcast.h; docs/design/case-ledger.md, "The poke") --------------------------------------------
// "Cases changed here, read the ledger now" to the players shown the sender within CasePokeReachMetres of where the server
// has him. Its own rate (CasePokesPerSecond in any second, CasePokesPerMinute in a minute), not the pings'. Never across a link.
void Relay::casePoke(Player& s,const bc::Signal& k,uint64_t now){
    auto refuse=[&]{++stats_.casePokesRefused;++stats_.signalsRefused;};
    while(!s.pokes.empty()&&s.pokes.front()+bc::SignalMinuteMs<=now)s.pokes.pop_front();
#ifndef MUTANT_RELAY_POKE_RATE
    size_t lastSecond=0;for(auto t:s.pokes)if(t+bc::CasePokeSecondMs>now)++lastSecond;
    if(lastSecond>=bc::CasePokesPerSecond||s.pokes.size()>=bc::CasePokesPerMinute)return refuse();
#endif
    const auto here=where(s);
    s.pokes.push_back(now);++stats_.signals;++stats_.casePokes;
    bc::Signal out=k;out.player=s.id;out.place=here;Buffer b=bc::encodeSignalled(out);
    for(auto id:s.nearby){
        auto it=players_.find(id);if(it==players_.end())continue;
        Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_RELAY_POKE_HIDDEN
        if(!r.shown.count(s.id))continue;
#endif
#ifndef MUTANT_RELAY_POKE_REACH
        {const auto th=where(r);double d=0;for(int i=0;i<3;++i)d+=(th[i]-here[i])*(th[i]-here[i]);if(std::sqrt(d)>bc::CasePokeReachMetres)continue;}
#endif
        sendPlayer(r,b.data(),b.size());++stats_.signalsSent;++stats_.casePokesSent;}
}

// ---- Hostile mode (core/broadcast.h; ../docs/reference/features/jobs.md, "Hostile mode") ------------------------------
// A shove (HostileHit) to the runner it names, only while the policy `hostile` is on, both runners' last job signals
// named the same convoy and job and the convoy is a hostile race, he is near, shown the sender and within
// HostileReachMetres of where the server has the sender, and they are not friends (unless `friendly_fire`). His game's
// answer (HostileAck) to the shover under the like's rule, in the same convoy. Their own rate; never across a link.
// A battery drain (HostileBattery) under the same rules. For both, the job's own rules are asked last (hostileAction).
void Relay::hostile(Player& s,const bc::Signal& k,uint64_t now){
    auto refuse=[&]{++stats_.hostileRefused;++stats_.signalsRefused;};
#ifndef MUTANT_RELAY_HOSTILE_POLICY
    if(!config_.hostile||!config_.hostile())return refuse();
#endif
    while(!s.hostile.empty()&&s.hostile.front()+bc::SignalMinuteMs<=now)s.hostile.pop_front();
#ifndef MUTANT_RELAY_HOSTILE_RATE
    if((!s.hostile.empty()&&now<s.hostile.back()+bc::HostileEveryMs)||s.hostile.size()>=bc::HostilePerMinute)return refuse();
#endif
    auto it=players_.find(k.target);
    if(it==players_.end()||it->second.link)return refuse();
    Player& t=it->second;
    const uint32_t team=bc::hostileTeam(k.serial);
#ifndef MUTANT_RELAY_HOSTILE_CONVOY
    if(!team||s.jobTeam!=team||t.jobTeam!=team||s.jobDigest!=t.jobDigest||s.jobMode!=bc::JobModeHostile||t.jobMode!=bc::JobModeHostile)return refuse();
#endif
    if(!s.nearby.count(t.id)||!t.shown.count(s.id))return refuse();
    const auto here=where(s);
    double d=0;{const auto th=where(t);for(int i=0;i<3;++i)d+=(th[i]-here[i])*(th[i]-here[i]);d=std::sqrt(d);}
    if(k.kind!=bc::SignalKind::HostileAck){
#ifndef MUTANT_RELAY_HOSTILE_REACH
        if(d>bc::HostileReachMetres)return refuse();
#endif
#ifndef MUTANT_RELAY_HOSTILE_FRIENDS
        if((s.friends.count(t.id)||t.friends.count(s.id))&&!(config_.friendlyFire&&config_.friendlyFire()))return refuse();
#endif
    }else if(d>bc::LikeReachMetres)return refuse();
#ifndef MUTANT_RELAY_HOSTILE_ACTION
    if(k.kind!=bc::SignalKind::HostileAck&&config_.hostileAction&&!config_.hostileAction(s.jobDigest,k.kind==bc::SignalKind::HostileBattery,s.friends.count(t.id)||t.friends.count(s.id)))return refuse();
#endif
    s.hostile.push_back(now);++stats_.signals;
    if(k.kind!=bc::SignalKind::HostileAck)++stats_.hostileHits;else ++stats_.hostileAcks;
    bc::Signal out=k;out.player=s.id;out.place=here;Buffer b=bc::encodeSignalled(out);sendPlayer(t,b.data(),b.size());++stats_.signalsSent;
}

// ---- Fights with visitors (README.md, "The fight channel") ------------------------------------------------------------
// Within reach of the owner's fight: the same area, a known place, at most the radius (and `extra`) from the fight's place.
bool Relay::fightCompatible(const Player& p,const Player& q) const {
    return p.game==q.game&&p.build==q.build;
}
bool Relay::inReach(const Player& o,const Player& q,double extra) const {
#ifndef MUTANT_RELAY_FIGHT_REACH
    if(!q.have||q.area!=o.fight.info.area)return false;
    double r=double(o.fight.info.radius)+extra;
    return distance2(where(q),o.fight.info.place)<=r*r;
#else
    (void)o;(void)q;(void)extra;return true;
#endif
}
// A player is offered (and may join) only the fights of players his own choice of who he is shown lets through.
bool Relay::sees(const Player& r,const Player& o) const {
    if(r.show==bc::Show::Nobody)return false;
    return r.show!=bc::Show::Friends||r.friends.count(o.id)!=0;
}
void Relay::fightStatus(const Player& to,uint64_t owner,uint32_t fight,bc::FightStatus s,size_t visitors){
    bc::Status x;x.owner=owner;x.fight=fight;x.status=s;x.visitors=uint8_t(std::min<size_t>(visitors,bc::FightVisitorsMax));
    auto b=bc::encode(x);fightSend(to,b);}
void Relay::deliver(const Player& to,uint64_t source,uint64_t owner,uint32_t fight,uint32_t version,const uint8_t* bytes,size_t size){
    bc::Post p;p.player=source;p.owner=owner;p.fight=fight;p.version=version;p.payload=bytes;p.size=size;
    auto b=bc::encodeDeliver(p);fightSend(to,b);++stats_.delivered;}
void Relay::fight(Player& o,const bc::Fight& f,uint64_t now){
    if(o.fightRoute&&!o.link){
        if(o.fight.on&&o.fight.info.fight==f.info.fight)o.election.clear();
        linkFightSend(links_[o.fightRoute-1],0,bc::encode(f));
#ifndef MUTANT_LINK_FIGHT_CLOSE
        if(f.op==bc::FightOp::Close&&o.fight.info.fight==f.info.fight){o.fightRoute=0;o.visits=0;o.fight=Player::Hosted{};}
#endif
        return;}
    if(o.retiredFights.count(f.info.fight)){if(!o.election.empty())fightSend(o,o.election);else fightStatus(o,o.id,f.info.fight,bc::FightStatus::Gone,0);return;}
    o.election.clear();
    if(!config_.fightVisitors){fightStatus(o,o.id,f.info.fight,bc::FightStatus::Off,0);return;}
    if(f.op==bc::FightOp::Close){if(o.fight.on&&o.fight.info.fight==f.info.fight)endFight(o,bc::FightStatus::Closed,"closed by its owner");return;}
    // One role at a time: a visitor whose own game starts a fight leaves the one he visits.
    if(o.visits)leaveVisit(o,bc::FightStatus::Left);
    if(o.fight.on&&o.fight.info.fight!=f.info.fight)endFight(o,bc::FightStatus::Closed,"replaced by another");
    if(!o.fight.on){o.fight=Player::Hosted{};o.fight.on=true;++stats_.fights;
        note("relay: player "+hex(o.id)+" owns fight "+std::to_string(f.info.fight)+" (kind "+std::to_string(f.info.kind)+", "+std::to_string(f.info.radius)+" m)");}
    o.fight.info=f.info;o.fight.keptAt=now;
    fightStatus(o,o.id,f.info.fight,bc::FightStatus::Open,o.fight.visitors.size());
    offer(o,now);fightAnnounce(o);
}
// The fight to every player of the same build in reach who would be shown its owner, owns no fight and is not its
// visitor yet, at most once a FightOfferEveryMs each.
void Relay::offer(Player& o,uint64_t now){
    bc::Offer x;x.owner=o.id;x.info=o.fight.info;x.visitors=uint8_t(std::min<size_t>(o.fight.visitors.size(),bc::FightVisitorsMax));
    Buffer b;
    for(auto& [id,q]:players_){
        bool sameStoryBoss=
#ifndef MUTANT_RELAY_STORYBOSS_MERGE
            bc::storyBossFightKind(o.fight.info.kind)&&q.fight.on&&q.fight.info.kind==o.fight.info.kind;
#else
            false;
#endif
        if(id==o.id||(q.link&&!links_[q.link-1].config.fights)||!fightCompatible(o,q)||(q.fight.on&&!sameStoryBoss)||q.visits==o.id||!sees(q,o)||!inReach(o,q,0))continue;
        auto& at=o.fight.offeredAt[id];if(at&&now<at+timers_.relayFightOfferEveryMs)continue;
        at=now;if(b.empty())b=bc::encode(x);
        fightSend(q,b);++stats_.offers;}
}
void Relay::join(Player& v,const bc::Join& j){
    // An old JOIN can race a lost election datagram. Repair it instead of ending the visit with NoFight.
    if(!v.election.empty()){
        bc::Message pending;if(bc::parse(v.election.data(),v.election.size(),pending)==Error::None&&
           pending.transfer.previous==j.owner&&pending.transfer.fight==j.fight){fightSend(v,v.election);return;}}
    auto it=players_.find(j.owner);
    if(j.op==bc::JoinOp::Yield&&(v.link||v.fightRoute)){++stats_.yieldsRefused;return;}   // the coordinating relay elects only
    if(!v.link&&(v.fightRoute||(it!=players_.end()&&it->second.fightRoute))){
        size_t route=v.fightRoute?v.fightRoute:it->second.fightRoute;
        if(!links_[route-1].config.fights)return;
        if(j.op==bc::JoinOp::Join){
            if(v.visits==j.owner&&v.fight.info.fight==j.fight)v.election.clear();
            v.fightRoute=route;v.visits=j.owner;v.fight.info.fight=j.fight;}
        linkFightSend(links_[route-1],0,bc::encode(j));
        if(j.op==bc::JoinOp::Leave&&v.visits==j.owner&&v.fight.info.fight==j.fight){v.fightRoute=0;v.visits=0;v.fight=Player::Hosted{};v.election.clear();}
        return;}
    if(j.op==bc::JoinOp::Yield){yield(v,j);return;}
    v.takeover=j.takeover;
    if(j.op==bc::JoinOp::Leave){
        if(v.visits&&v.visits==j.owner&&it!=players_.end()&&it->second.fight.info.fight==j.fight)leaveVisit(v,bc::FightStatus::Left);
        return;}
    auto refuse=[&](bc::FightStatus why){++stats_.joinsRefused;fightStatus(v,j.owner,j.fight,why,0);};
    if(it==players_.end()||j.owner==v.id||!it->second.fight.on||it->second.fight.info.fight!=j.fight||!fightCompatible(v,it->second)||!sees(v,it->second)){
        refuse(bc::FightStatus::NoFight);return;}
    Player& o=it->second;
    if(v.visits==o.id){v.election.clear();fightStatus(v,o.id,j.fight,bc::FightStatus::Joined,o.fight.visitors.size());return;}   // a JOIN whose answer was lost
#ifndef MUTANT_RELAY_FIGHT_ONE_ROLE
    if(v.fight.on||v.visits){refuse(bc::FightStatus::Busy);return;}
#endif
    if(!inReach(o,v,0)){refuse(bc::FightStatus::Far);return;}
#ifndef MUTANT_RELAY_FIGHT_CAP
    if(o.fight.visitors.size()>=std::min<size_t>(config_.fightVisitors,o.fight.info.most)){refuse(bc::FightStatus::Full);return;}
#endif
    o.fight.visitors.insert(v.id);v.visits=o.id;++stats_.joined;
    note("relay: player "+hex(v.id)+" visits the fight of "+hex(o.id)+" ("+std::to_string(o.fight.visitors.size())+" visitors)");
    fightStatus(v,o.id,j.fight,bc::FightStatus::Joined,o.fight.visitors.size());
    fightStatus(o,o.id,j.fight,bc::FightStatus::Open,o.fight.visitors.size());
    // What he joins: the owner's latest state at once.
    if(o.fight.version)deliver(v,o.id,o.id,j.fight,o.fight.version,o.fight.state.data(),o.fight.state.size());
}
// The owner's POST goes to its joined visitors only; a joined visitor's to the owner only; nothing else goes anywhere.
void Relay::post(Player& s,const bc::Post& p){
    if(s.fightRoute&&!s.link){linkFightSend(links_[s.fightRoute-1],0,bc::encodePost(p));return;}
    ++stats_.fightPosts;
    if(s.fight.on&&p.owner==s.id&&p.fight==s.fight.info.fight){
        if(s.fight.version&&!bc::later(p.version,s.fight.version)){++stats_.fightRefused;return;}
        s.election.clear();s.fight.version=p.version;s.fight.state.assign(p.payload,p.payload+p.size);
#ifndef MUTANT_RELAY_FIGHT_STATE_ANY
        for(auto id:s.fight.visitors)deliver(players_.at(id),s.id,s.id,p.fight,p.version,p.payload,p.size);
#else
        for(auto id:s.nearby)deliver(players_.at(id),s.id,s.id,p.fight,p.version,p.payload,p.size);
#endif
        return;}
    auto it=players_.find(p.owner);
#ifndef MUTANT_RELAY_FIGHT_UNJOINED
    bool visitor=s.visits&&s.visits==p.owner&&it!=players_.end()&&it->second.fight.on&&it->second.fight.info.fight==p.fight&&it->second.fight.visitors.count(s.id);
#else
    bool visitor=it!=players_.end()&&it->first!=s.id&&it->second.fight.on&&it->second.fight.info.fight==p.fight;
#endif
    if(!visitor){++stats_.fightRefused;return;}
    Player& o=it->second;auto& last=o.fight.reports[s.id];
    if(last&&!bc::later(p.version,last)){++stats_.fightRefused;return;}
    last=p.version;
#ifndef MUTANT_RELAY_FIGHT_SOURCE
    deliver(o,s.id,o.id,p.fight,p.version,p.payload,p.size);
#else
    deliver(o,p.owner,o.id,p.fight,p.version,p.payload,p.size);
#endif
#ifdef MUTANT_RELAY_FIGHT_VISITOR_STATE
    for(auto id:o.fight.visitors)if(id!=s.id)deliver(players_.at(id),s.id,o.id,p.fight,p.version,p.payload,p.size);
#endif
}
void Relay::endFight(Player& o,bc::FightStatus why,const char* text){
    if(!o.fight.on)return;
    if(why==bc::FightStatus::Gone&&handoff(o))return;
    auto visitors=std::move(o.fight.visitors);uint32_t id=o.fight.info.fight;o.fight=Player::Hosted{};
    for(auto v:visitors){auto it=players_.find(v);if(it==players_.end())continue;it->second.visits=0;++stats_.released;fightStatus(it->second,o.id,id,why,0);}
    note("relay: fight "+std::to_string(id)+" of "+hex(o.id)+" "+text+", "+std::to_string(visitors.size())+" visitors released");
}
void Relay::leaveVisit(Player& v,bc::FightStatus why){
    auto it=players_.find(v.visits);v.visits=0;
    if(it==players_.end()||!it->second.fight.on)return;
    Player& o=it->second;o.fight.visitors.erase(v.id);o.fight.reports.erase(v.id);++stats_.released;
    fightStatus(v,o.id,o.fight.info.fight,why,o.fight.visitors.size());
    fightStatus(o,o.id,o.fight.info.fight,bc::FightStatus::Open,o.fight.visitors.size());
}
// Owners who kept nothing for fightSilentMs have left their fights; visitors out of reach are released.
void Relay::fightTick(uint64_t now){
    std::vector<uint64_t> silent;
    for(auto& [id,o]:players_){
        if(!o.election.empty()&&now>=o.electionAt+250){fightSend(o,o.election);o.electionAt=now;}
        if(!o.fight.on||o.fightRoute)continue;
#ifndef MUTANT_RELAY_FIGHT_SILENT
        if(now>o.fight.keptAt&&now-o.fight.keptAt>config_.fightSilentMs){silent.push_back(id);continue;}
#endif
        std::vector<uint64_t> away;
        for(auto v:o.fight.visitors){auto& q=players_.at(v);if(q.have&&!inReach(o,q,FightMarginMetres))away.push_back(v);}
        for(auto v:away)leaveVisit(players_.at(v),bc::FightStatus::Released);
    }
    for(auto id:silent)endFight(players_.at(id),bc::FightStatus::Gone,"went silent");
}

// Election is performed only by the coordinating relay. Mirrors never elect on a link partition.
// The owner's JOIN yield: its running handoff fight to one of its visitors, the owner staying as a visitor.
void Relay::yield(Player& o,const bc::Join& j){
    bool ok=o.fight.on&&o.fight.info.fight==j.fight&&o.fight.visitors.count(j.owner)&&handoff(o,j.owner,true);
    if(ok)++stats_.yields;else ++stats_.yieldsRefused;
}
bool Relay::handoff(Player& old,uint64_t to,bool stays){
#ifndef MUTANT_RELAY_FIGHT_HANDOFF
    if(old.fightRoute||!old.fight.info.handoff||old.fight.state.size()<4||old.fight.state[0]!=2||old.fight.state[1]!=1)return false;
    Player* next=nullptr;double best=0;
    for(auto id:old.fight.visitors){auto& p=players_.at(id);
#ifndef MUTANT_RELAY_YIELD_ANY
        if(to&&id!=to)continue;
#endif
        if(!p.takeover||!inReach(old,p,0)||(p.link&&(!links_[p.link-1].up||!links_[p.link-1].reach.fights)))continue;
        double d=distance2(where(p),old.fight.info.place);
        if(!next||d<best||(d==best&&p.id<next->id)){next=&p;best=d;}}
    if(!next)return false;
    uint32_t previous=old.fight.info.fight;auto hosted=std::move(old.fight);old.fight=Player::Hosted{};
    old.retiredFights.insert(previous); // reject delayed keeps from the previous owner
    do {if(++hosted.info.fight==0)++hosted.info.fight;}
#ifndef MUTANT_RELAY_FIGHT_REUSE
    while(next->retiredFights.count(hosted.info.fight));
#else
    while(false);
#endif
    hosted.keptAt=now_;hosted.version=0;hosted.reports.clear();hosted.offeredAt.clear();hosted.visitors.erase(next->id);
#ifndef MUTANT_RELAY_YIELD_DROPS
    if(stays){hosted.visitors.insert(old.id);old.visits=next->id;}   // the old owner goes on as a visitor (it is told below)
#endif
    next->visits=0;next->fight=std::move(hosted);
#ifdef MUTANT_RELAY_FIGHT_TWO_OWNERS
    old.fight=next->fight;
#endif
    bc::Transfer t;t.previous=old.id;t.owner=next->id;t.fight=previous;t.info=next->fight.info;t.state=next->fight.state;
    auto bytes=bc::encode(t);
    auto tell=[&](Player& p){p.election=bytes;p.electionAt=now_;fightSend(p,bytes);};
    tell(old);tell(*next);
    for(auto id:next->fight.visitors){if(id==old.id)continue;auto& p=players_.at(id);p.visits=next->id;tell(p);}
    note("relay: fight "+std::string(stays?"yielded":"hand-off")+" from "+hex(old.id)+" to "+hex(next->id)+" with "+std::to_string(next->fight.visitors.size())+" visitors");
    return true;
#else
    (void)old;(void)to;(void)stays;return false;
#endif
}
// The ids in a linked fight datagram have explicit namespaces. The bit for an id says it belongs to the receiver's
// own players; otherwise it belongs to the sender's players and is translated through the presence mapping.
static std::vector<size_t> fightRefs(bc::Type type){
    switch(type){
    case bc::Type::Fight:case bc::Type::Offer:case bc::Type::Status:return {8};
    case bc::Type::Join:case bc::Type::Post:case bc::Type::Deliver:return {8,16};
    case bc::Type::Transfer:return {8,44};
    default:return {};}
}
static void fightPut(Buffer& b,size_t at,uint64_t id){for(unsigned i=0;i<8;++i)b[at+i]=uint8_t(id>>(8*i));}
void Relay::linkFightSend(Link& l,uint64_t target,Buffer b){
#ifndef MUTANT_LINK_FIGHT_SEND_OFF
    if(!l.config.fights||!l.reach.fights)return;
#endif
    if(!l.up)return;
    auto refs=fightRefs(bc::Type(b[6]));if(refs.empty())return;
    uint8_t mask=0;size_t index=size_t(&l-links_.data())+1;
    for(size_t i=0;i<refs.size();++i){uint64_t id=ds::relay::detail::get(b.data()+refs[i],8);
        auto p=players_.find(id);size_t home=0;uint64_t theirs=id;
        if(p!=players_.end()){home=p->second.link;theirs=p->second.theirs;}
        else if(auto it=fightNames_.find(id);it!=fightNames_.end()){home=it->second.first;theirs=it->second.second;}
        else return;
        if(home){if(home!=index)return;mask|=uint8_t(1u<<i);fightPut(b,refs[i],theirs);}}
    Buffer out;ds::relay::detail::put(out,target,8);out.push_back(mask);out.insert(out.end(),7,0);out.insert(out.end(),b.begin(),b.end());
    if(out.size()>presence::BodyMax)return;
    // Combat shares the configured link budget with presence; cumulative reports repair a dropped packet.
    size_t cost=out.size()+presence::HeaderSize+presence::TagBytes;
    if(l.tokens<double(cost)){++l.stats.budgetDropped;return;}
    linkSend(l,presence::Type::Fight,out.data(),out.size()); // linkSend debits the complete datagram once
}
void Relay::fightSend(const Player& p,const Buffer& bytes){
    if(p.link){linkFightSend(links_[p.link-1],p.theirs,bytes);return;}
    sendPlayer(p,bytes.data(),bytes.size());
}
void Relay::fightAnnounce(Player& p){
    if(p.link||p.fightRoute||!p.fight.on)return;
    bc::Fight f;f.player=p.id;f.info=p.fight.info;auto b=bc::encode(f);
    for(auto& l:links_)if(l.exported.count(p.id))linkFightSend(l,0,b);
}
void Relay::linkFight(Link& l,const uint8_t* body,size_t n,uint64_t now){
#ifndef MUTANT_LINK_FIGHT_TAKE_OFF
    if(!l.config.fights||!l.reach.fights)return;
#endif
    if(n<24||ds::relay::detail::get(body+9,7)){++l.stats.malformed;return;}
    uint64_t target=ds::relay::detail::get(body,8);uint8_t mask=body[8];Buffer b(body+16,body+n);
    bc::Message m;if(bc::parse(b.data(),b.size(),m)!=Error::None){++l.stats.malformed;return;}
    auto refs=fightRefs(m.type);if(refs.empty()||(mask>>refs.size())){++l.stats.malformed;return;}
    for(size_t i=0;i<refs.size();++i){uint64_t id=ds::relay::detail::get(b.data()+refs[i],8);
        if(mask&(1u<<i)){auto it=players_.find(id);if(it==players_.end()||it->second.link)return;}
        else {auto it=l.remote.find(id);
            if(it!=l.remote.end())id=it->second;
            else {auto past=l.fightRemote.find(id);if(past==l.fightRemote.end())return;id=past->second;}}
        fightPut(b,refs[i],id);}
    if(bc::parse(b.data(),b.size(),m)!=Error::None)return;
    size_t route=size_t(&l-links_.data())+1;
    if(target){
        auto it=players_.find(target);if(it==players_.end()||it->second.link)return;auto& p=it->second;
        // Only the relay this local player joined may change the role of his game.
        if(m.type==bc::Type::Transfer){
            if(p.fightRoute!=route)return;
            auto& t=m.transfer;
            bool owned=p.fight.on&&p.id==t.previous;
#ifdef MUTANT_LINK_FIGHT_DEMOTE
            owned=false;
#endif
            if(p.fight.info.fight!=t.fight||(!owned&&p.visits!=t.previous))return;
            p.fight=Player::Hosted{};p.fight.info=t.info;p.fight.on=t.owner==p.id;p.visits=owned||t.owner==p.id?0:t.owner;
            if(owned){p.retiredFights.insert(t.fight);p.fightRoute=0;}
#ifndef MUTANT_LINK_FIGHT_RETRY
            // The coordinator's datagram can arrive while the last hop to the game is lost. Keep the election
            // locally until a keep/join for the new role acknowledges it, just as the coordinating relay does.
            p.election=b;p.electionAt=now;
#endif
            if(auto old=players_.find(t.previous);old!=players_.end()&&old->second.fightRoute==route)old->second.fight=Player::Hosted{};
        }else if(m.type==bc::Type::Status){
            if(p.fightRoute!=route||p.fight.info.fight!=m.status.fight||(p.fight.on?p.id:p.visits)!=m.status.owner)return;
            if(m.status.status==bc::FightStatus::Joined){p.visits=m.status.owner;p.fight.info.fight=m.status.fight;}
            else if(m.status.status!=bc::FightStatus::Open){p.visits=0;p.fightRoute=0;p.fight=Player::Hosted{};}
        }else if(m.type==bc::Type::Deliver){if(p.fightRoute!=route)return;}
        else if(m.type!=bc::Type::Offer)return;
        fightSend(p,b);return;
    }
    uint64_t source=m.type==bc::Type::Fight?m.fight.player:m.type==bc::Type::Join?m.join.player:m.type==bc::Type::Post?m.post.player:0;
    auto it=players_.find(source);
#ifndef MUTANT_LINK_FIGHT_SOURCE
    if(it==players_.end()||it->second.link!=route)return;
#else
    if(it==players_.end())return;
#endif
    Player& p=it->second;
    if(m.type==bc::Type::Fight){
        if(p.fight.on&&!p.fightRoute){fight(p,m.fight,now);return;} // successor kept through his home server
        // An announcement is only a mirror for finding the coordinator; it has no visitors and never elects.
        p.fightRoute=route;p.fight.on=m.fight.op==bc::FightOp::Open;p.fight.info=m.fight.info;p.fight.keptAt=now;
    }else if(m.type==bc::Type::Join){
        auto owner=players_.find(m.join.owner);if(owner==players_.end()||owner->second.fightRoute)return;
        join(p,m.join);
    }else if(m.type==bc::Type::Post){
        auto owner=players_.find(m.post.owner);if(owner==players_.end()||owner->second.fightRoute)return;
        post(p,m.post);
    }
}

// ---- Linked servers' presence (README.md, "Presence across linked servers"; presence.h) --------------------------------
bool Relay::linkUp(size_t i) const {return i<links_.size()&&links_[i].up;}
size_t Relay::exported(size_t i) const {return i<links_.size()?links_[i].exported.size():0;}
bool Relay::exports(size_t i,uint64_t id) const {return i<links_.size()&&links_[i].exported.count(id)!=0;}
uint64_t Relay::remoteId(size_t i,uint64_t theirs) const {
    if(i>=links_.size())return 0;
    auto it=links_[i].remote.find(theirs);return it==links_[i].remote.end()?0:it->second;}
const RelayLinkStats& Relay::linkStats(size_t i) const {return links_.at(i).stats;}
// receiver: the other side's session this datagram names (default: the one held, or the one being answered).
void Relay::linkSend(Link& l,presence::Type type,const uint8_t* body,size_t size,uint64_t receiver){
    if(!l.address.ip&&!l.address.port)return;   // no address yet: it has to say HELLO first
    presence::Header h;h.type=type;h.sender=l.mine;h.receiver=receiver?receiver:l.up?l.peer:l.candidate;h.sequence=++l.sequence;
    auto b=presence::seal(h,body,size,l.key);send_(l.address,b.data(),b.size());
    ++l.stats.sent;l.stats.sentBytes+=b.size();l.tokens-=double(b.size());
}
// This server's id for a linked server's player: never one that is taken here, and not his id there (two servers'
// players can have the same id).
uint64_t Relay::localId(Link& l,uint64_t theirs) const {
#ifndef MUTANT_LINK_PRESENCE_REMAP
    uint64_t x=l.salt^theirs;
    while(true){x=mix(x);uint64_t id=x&((1ull<<53)-1);if(id&&!players_.count(id))return id;}
#else
    (void)l;return theirs;
#endif
}
// The name a linked server's player shows here: his own (or, when his state is no name, his nickname), " · ", and the
// name this server gave the link. The other server cannot change or leave out that last part.
std::string Relay::linkName(const Link& l,const uint8_t* blob,size_t size,const std::string& nickname) const {
    auto name=presence::nameOf(blob,size);
#ifndef MUTANT_LINK_PRESENCE_NAME
    return presence::shownName(name?*name:nickname,l.config.name);
#else
    return name?*name:nickname;
#endif
}
void Relay::receiveLink(const RelayAddress& from,const uint8_t* data,size_t size,uint64_t now){
    presence::Header h;const uint8_t* body=nullptr;size_t n=0;
    // The link whose key made the tag (the one whose session the datagram names first).
    Link* found=nullptr;size_t index=0;
    uint64_t names=size>=presence::HeaderSize?ds::relay::detail::get(data+16,8):0;
    for(int pass=0;pass<2&&!found;++pass)
        for(size_t i=0;i<links_.size();++i){
            if((pass==0)!=(names==links_[i].mine))continue;
            if(presence::open(data,size,links_[i].key,h,body,n)){found=&links_[i];index=i;break;}}
    if(!found){
        bool attributed=false;
        for(auto& l:links_)if(names&&names==l.mine){++l.stats.forged;attributed=true;}
        if(!attributed)++stats_.malformed;
        return;}
    Link& l=*found;auto& s=l.stats;
    // What one linked server can make this one do is bounded, the right tag or not.
    if(now>l.rateAt)l.rateTokens=std::min<double>(LinkReceiveRate,l.rateTokens+double(now-l.rateAt)*LinkReceiveRate/1000.);
    l.rateAt=std::max(l.rateAt,now);
    if(l.rateTokens<1){++s.rateDropped;return;}
    l.rateTokens-=1;++s.received;s.receivedBytes+=size;
    if(h.type==presence::Type::Hello){linkHello(l,index,from,h,body,n,now);return;}
    if(!l.up||h.sender!=l.peer||h.receiver!=l.mine||!(from==l.address)){++s.stale;return;}
    if(!l.window.take(h.sequence)){++s.replayed;return;}
    l.lastHeard=now;
    switch(h.type){
    case presence::Type::Present:linkPresent(l,index,body,n,now);return;
    case presence::Type::Interest:{
        presence::List list;std::vector<presence::Cell> cells;
        if(!presence::parse(body,n,list,cells)){++s.malformed;return;}
        if(l.cellsIn.take(list,cells)){l.cells=std::move(l.cellsIn.items);l.cellsIn.items.clear();}
        return;}
    case presence::Type::Frame:linkFrame(l,body,n,now);return;
    case presence::Type::Share:linkShare(l,body,n,now);return;
    case presence::Type::Fetch:linkFetch(l,body,n,now);return;
    case presence::Type::Signal:linkSignal(l,body,n,now);return;
    case presence::Type::Fight:linkFight(l,body,n,now);return;
    default:++s.malformed;return;
    }
}
// HELLO: the other side's session, its clock and distances. A session is taken only from a HELLO that names this side's
// own session (so it was made after this side started, not recorded before), and never one given up before.
void Relay::linkHello(Link& l,size_t,const RelayAddress& from,const presence::Header& h,const uint8_t* body,size_t n,uint64_t now){
    auto& s=l.stats;presence::Hello hello;
    if(!presence::parse(body,n,hello)||hello.server==config_.serverId){++s.malformed;return;}   // the same world twice is no link
    if(l.configured&&!(from==l.address)){++s.stale;return;}
    for(auto r:l.retired)if(r==h.sender){++s.stale;return;}
    if(h.receiver!=l.mine){
        // Not yet a proof that it is new: answered (it learns this side's session), nothing more.
        if(h.sender==l.peer)return;
        if(!l.up){
            if(l.candidate!=h.sender)l.nextHello=now;   // answered at once
            l.candidate=h.sender;if(!l.configured)l.address=from;}
        else if(now>=l.probeAt){
            // The other side started again while this side still holds its old session: one HELLO naming the new one.
            l.probeAt=now+timers_.linkHelloMs;
            presence::Hello mine;mine.fights=l.config.fights;mine.server=config_.serverId;mine.t0=std::min<uint64_t>(now,1ull<<53);
            mine.enter=uint16_t(config_.enterMetres);mine.leave=uint16_t(config_.leaveMetres);mine.full=uint16_t(config_.fullMetres);
            mine.animation=uint16_t(config_.animationMetres);mine.interval=uint16_t(config_.intervalMs);
            auto b=presence::encode(mine);linkSend(l,presence::Type::Hello,b.data(),b.size(),h.sender);}
        return;}
    if(h.sender!=l.peer){
        if(l.peer){l.retired.push_back(l.peer);if(l.retired.size()>16)l.retired.erase(l.retired.begin());linkDown(l,"its server started again");}
        l.peer=h.sender;l.window={};l.up=true;l.lastHeard=now;l.nextLists=now;++s.sessions;
        note("link "+l.config.name+": presence with server "+hello.server+" at "+text(from));}
    if(!l.window.take(h.sequence)){++s.replayed;return;}
    if(!l.configured)l.address=from;
    l.lastHeard=now;l.peerServer=hello.server;l.reach=hello;
    // The clock: a round trip of one of this side's HELLOs, less the time the other side held it.
    if(hello.echo&&std::find(l.sentT0.begin(),l.sentT0.end(),hello.echo)!=l.sentT0.end()&&now>=hello.echo+hello.held){
        double rtt=double(now-hello.echo-hello.held);
        if(rtt<=5000){
            double offset=double(hello.t0)-double(hello.held)-double(hello.echo)-rtt/2;   // theirs minus ours
#ifdef MUTANT_LINK_PRESENCE_CLOCK
            offset=0;
#endif
            l.samples.push_back({rtt,offset});if(l.samples.size()>16)l.samples.pop_front();
            auto best=*std::min_element(l.samples.begin(),l.samples.end());l.offset=best.second;l.clock=true;}}
    l.echo=hello.t0;l.echoAt=now;
}
void Relay::linkDown(Link& l,const char* why){
    // Down before the fight releases and removals below, so none of them is sent over or elects across this link.
    size_t route=size_t(&l-links_.data())+1;bool wasUp=l.up;l.up=false;
    for(auto& [id,p]:players_)if(!p.link&&p.fightRoute==route){
        if(p.visits||p.fight.on)fightStatus(p,p.fight.on?p.id:p.visits,p.fight.info.fight,bc::FightStatus::Gone,0);
        if(p.fight.on)p.retiredFights.insert(p.fight.info.fight);
        p.fightRoute=0;p.visits=0;p.fight=Player::Hosted{};p.election.clear();}

    std::vector<uint64_t> ids;for(auto& entry:l.remote)ids.push_back(entry.second);
    for(auto id:ids)remove(id,"left with their server's link");
    if(wasUp)note("link "+l.config.name+": presence lost ("+why+"), "+std::to_string(ids.size())+" of its players gone");
    l.up=false;l.peer=0;l.candidate=0;l.window={};l.cells.clear();l.cellsIn={};l.presentIn={};l.exported.clear();l.batch.clear();
    l.clock=false;l.samples.clear();l.sentT0.clear();l.echo=0;l.presentDue=false;
}
void Relay::linkTick(Link& l,size_t,uint64_t now){
    if(now>l.bucketAt)l.tokens=std::min<double>(l.config.budget,l.tokens+double(now-l.bucketAt)*l.config.budget/1000.);
    l.bucketAt=std::max(l.bucketAt,now);
#ifndef MUTANT_LINK_PRESENCE_TIMEOUT
    if(l.up&&now>l.lastHeard&&now-l.lastHeard>timers_.linkSilentMs)linkDown(l,"silent");
#endif
    if(now>=l.nextHello){
        presence::Hello h;h.fights=l.config.fights;h.server=config_.serverId;h.t0=std::min<uint64_t>(now,1ull<<53);
        if(l.up&&l.echo){h.echo=l.echo;h.held=uint32_t(std::min<uint64_t>(now-l.echoAt,0xffffffffu));}
        h.enter=uint16_t(config_.enterMetres);h.leave=uint16_t(config_.leaveMetres);h.full=uint16_t(config_.fullMetres);
        h.animation=uint16_t(config_.animationMetres);h.interval=uint16_t(config_.intervalMs);
        auto b=presence::encode(h);linkSend(l,presence::Type::Hello,b.data(),b.size());
        l.sentT0.push_back(h.t0);if(l.sentT0.size()>16)l.sentT0.pop_front();
        l.nextHello=now+timers_.linkHelloMs;}
    if(!l.up)return;
    // Which of this server's players it is sent, and what it is told: the list when it changed (before the state of a
    // player who starts to be sent) and every linkListsMs, with where this server's players are.
    std::vector<uint64_t> fresh;linkExports(l,now);
    for(auto& [id,e]:l.exported)if(!e.listed){fresh.push_back(id);e.listed=true;}
    bool lists=now>=l.nextLists;
    if(lists||l.presentDue){
        std::vector<presence::Present> list;
        for(auto& entry:l.exported){
            auto& p=players_.at(entry.first);presence::Present x;
            x.id=p.id;x.area=p.area;x.generation=p.generation;x.position=where(p);x.game=p.game;x.build=p.build;x.nickname=p.nickname;list.push_back(std::move(x));}
        for(auto& b:presence::encodePresent(++l.lists,list))linkSend(l,presence::Type::Present,b.data(),b.size());
        l.presentDue=false;}
    for(auto id:fresh){auto& p=players_.at(id);for(size_t k=0;k<bc::StateKinds;++k)if(p.states[k].version)linkSendShare(l,p,k);}
    if(lists){
        std::set<presence::Cell> cells;
        for(auto& [id,p]:players_)if(!p.link&&p.have)cells.insert(presence::cellOf(p.area,where(p)));
        for(auto& b:presence::encodeCells(++l.lists,{cells.begin(),cells.end()}))linkSend(l,presence::Type::Interest,b.data(),b.size());
        l.nextLists=now+timers_.linkListsMs;}
    if(now>=l.reportAt){
        if(l.reportAt){
            auto& a=l.stats;auto& b=l.reported;double seconds=timers_.linkReportMs/1000.;
            note("link "+l.config.name+": presence, "+std::to_string(int(seconds))+" s: sent "+std::to_string(a.sent-b.sent)+" datagrams, "+std::to_string(a.sentBytes-b.sentBytes)+" bytes ("
                 +std::to_string(uint64_t(double(a.sentBytes-b.sentBytes)/seconds))+" a second, budget "+std::to_string(l.config.budget)+"), "+std::to_string(a.entries-b.entries)+" updates, "
                 +std::to_string(a.budgetDropped-b.budgetDropped)+" left out and "+std::to_string(a.stripped-b.stripped)+" without animation for the budget; "
                 +std::to_string(l.exported.size())+" players sent, "+std::to_string(l.remote.size())+" held from it"
                 +(l.config.signals?"; pings and likes: "+std::to_string(a.signalsOut-b.signalsOut)+" sent, "+std::to_string(a.signalsIn-b.signalsIn)+" taken, "
                   +std::to_string(a.signalsRefused-b.signalsRefused)+" refused":std::string()));}
        l.reported=l.stats;l.reportAt=now+timers_.linkReportMs;}
}
// This server's players sent to the link: those near one of its players' cells (from the leave distance it gave and a
// margin; kept until a margin more), nearest first, at most its number of players.
void Relay::linkExports(Link& l,uint64_t){
    double start=double(l.reach.leave)+LinkMarginMetres,stay=start+LinkMarginMetres;
    std::vector<std::pair<double,uint64_t>> want;
    for(auto& [id,p]:players_){
#ifndef MUTANT_LINK_PRESENCE_REEXPORT
        if(p.link)continue;   // a linked server's player is sent by his own server only: no loops
#endif
        if(!p.have)continue;
        auto at=where(p);double d=std::numeric_limits<double>::infinity();
        for(auto& c:l.cells)if(c.area==p.area)d=std::min(d,presence::distanceTo(c,at));
#ifdef MUTANT_LINK_PRESENCE_INTEREST
        d=0;
#endif
        if(d<=(l.exported.count(id)?stay:start))want.push_back({d,id});}
    std::sort(want.begin(),want.end());if(want.size()>l.config.players)want.resize(l.config.players);
    std::map<uint64_t,Link::Export> next;
    for(auto& [d,id]:want){
        auto it=l.exported.find(id);
        Link::Export e;if(it!=l.exported.end())e=std::move(it->second);else l.presentDue=true;
        e.d=d;next.emplace(id,std::move(e));}
    for(auto& entry:l.exported)if(!next.count(entry.first))l.presentDue=true;
    l.exported=std::move(next);
}
// One update of a player sent to the link: thinned by the other side's distances (with the margin, as if a receiver
// stood at the nearest of its cells), then within the byte budget: an update beyond its full distance only while a
// quarter of a second's budget is left (less the longer that player has waited, none after a second, so every player
// sent gets about one a second), its animation dropped before its presence (its pulses go with the next one).
void Relay::linkUpdate(Link& l,Link::Export& e,const Player& s,const bc::Update& u,bool teleport,uint64_t now){
    double m=LinkMarginMetres,full=l.reach.full+m,animation=l.reach.animation+m;
    Reach reach{full*full,animation*animation,uint32_t(l.reach.interval/2)};
    auto saved=e.feed;bc::Update out;Buffer merged;uint64_t thinned=0;
    if(!interest(e.feed,u,e.d*e.d,reach,teleport,now,out,merged,thinned))return;
    out.player=s.id;out.generation=s.generation;
    auto keep=[&](const bc::Update& x){
        if(!(x.parts&bc::HasAnimation))return;
        size_t k=x.animation[0];for(size_t i=0;i<k;++i)e.feed.rose[i]|=x.animation[1+k+i];
        e.feed.roseBytes=uint8_t(std::max<size_t>(e.feed.roseBytes,k));};
    double available=l.tokens-double(l.batch.empty()?0:l.batch.size()+presence::HeaderSize+presence::TagBytes);
    double waited=saved.sent?double(now-saved.lastSent):1000.;
    double reserve=(e.d*e.d<=reach.full2||teleport)?0:double(l.config.budget)/4*std::max(0.,1.-waited/1000.);
    auto fits=[&](const bc::Update& x){
        size_t size=bc::entrySize(x);if(size>presence::BodyMax-bc::FrameHeader)return false;
#ifndef MUTANT_LINK_PRESENCE_BUDGET
        if(available<double(size)+reserve)return false;
#endif
        return true;};
    if(!fits(out)){
        bc::Update bare=out;bare.parts=uint8_t(bare.parts&bc::HasPresence);bare.animation=nullptr;bare.animationSize=0;
        if(bare.parts&&(out.parts&bc::HasAnimation)&&fits(bare)){keep(out);out=bare;++l.stats.stripped;}
        else{e.feed=saved;keep(u);++l.stats.budgetDropped;return;}}
    if(!l.batch.empty()&&l.batch.size()+bc::entrySize(out)>presence::BodyMax)linkBatch(l,now);
    if(l.batch.empty()){bc::beginFrame(l.batch);l.batchSince=now;}
    bc::appendEntry(l.batch,out);++l.stats.entries;
    if(config_.flushMs==0||l.batch[16]==255)linkBatch(l,now);
}
void Relay::linkBatch(Link& l,uint64_t now){
    if(l.batch.empty())return;
    bc::finishFrame(l.batch,std::min<uint64_t>(now,1ull<<53));
    auto b=std::move(l.batch);l.batch.clear();linkSend(l,presence::Type::Frame,b.data(),b.size());
}
void Relay::linkSendShare(Link& l,const Player& p,size_t k){
    bc::Share h;h.source=p.id;h.kind=bc::StateKind(k+1);h.version=p.states[k].version;h.generation=p.generation;
    for(size_t i=0;i<bc::StateKinds;++i)h.versions[i]=p.states[i].version;
    h.payload=p.states[k].bytes.data();h.size=h.version?p.states[k].bytes.size():0;
    auto b=bc::encode(h);linkSend(l,presence::Type::Share,b.data(),b.size());++l.stats.shares;
}
void Relay::linkFetchFrom(Link& l,Player& r,uint64_t now){
    if(now<r.fetchAt)return;
    r.fetchAt=now+2*timers_.relayFetchEveryMs;
    bc::Fetch f;f.player=r.id;f.source=r.theirs;auto b=bc::encode(f);linkSend(l,presence::Type::Fetch,b.data(),b.size());++l.stats.fetches;
}
// FETCH from the linked server: every kind of a player of this server it is sent (at most once in relayFetchEveryMs).
void Relay::linkFetch(Link& l,const uint8_t* body,size_t n,uint64_t now){
    bc::Message m;if(bc::parse(body,n,m)!=Error::None||m.type!=bc::Type::Fetch){++l.stats.malformed;return;}
    auto e=l.exported.find(m.fetch.source);if(e==l.exported.end()){++l.stats.unknown;return;}
    if(e->second.fetchAt&&now<e->second.fetchAt)return;
    e->second.fetchAt=now+timers_.relayFetchEveryMs;
    auto& p=players_.at(e->first);for(size_t k=0;k<bc::StateKinds;++k)linkSendShare(l,p,k);
}
// The linked server's list of the players it sends: new ones are players here from now on (under an id of this
// server's), the listed ones are updated, and those no longer listed leave.
void Relay::linkPresent(Link& l,size_t index,const uint8_t* body,size_t n,uint64_t now){
    presence::List list;std::vector<presence::Present> part;
    if(!presence::parse(body,n,list,part)){++l.stats.malformed;return;}
    if(!l.presentIn.take(list,part))return;
    auto all=std::move(l.presentIn.items);l.presentIn.items.clear();
    std::set<uint64_t> listed;
    for(auto& e:all){
        if(!listed.insert(e.id).second)continue;
        if(config_.pinBuild&&(e.game!=config_.game||e.build!=config_.build)){++l.stats.otherBuild;listed.erase(e.id);continue;}
        Player* r=nullptr;
        if(auto it=l.remote.find(e.id);it!=l.remote.end()){
            r=&players_.at(it->second);
            if(r->game!=e.game||r->build!=e.build){remove(r->id,"changed build");r=nullptr;}}
        if(!r){
            if(l.remote.size()>=l.config.players){++l.stats.overCap;listed.erase(e.id);continue;}
            uint64_t id=localId(l,e.id);
            Player p;p.id=id;p.link=index+1;p.theirs=e.id;p.game=e.game;p.build=e.build;p.fetchAt=now+300;
#ifndef MUTANT_LINK_PRESENCE_REMAP
            players_.emplace(id,std::move(p));
#else
            players_[id]=std::move(p);
#endif
            r=&players_.at(id);l.remote[e.id]=id;l.fightRemote[e.id]=id;++remotes_;++l.stats.joined;
            note("relay: player "+hex(id)+" ("+linkName(l,nullptr,0,e.nickname)+") of link "+l.config.name+" joined, "+std::to_string(players())+" players and "+std::to_string(remotes_)+" of linked servers");}
        bool named=r->name!=e.nickname||r->nickname.empty();
        r->area=e.area;r->name=e.nickname;r->lastSeen=now;
        if(named)r->nickname=linkName(l,nullptr,0,e.nickname);
        // Where he is: from his updates while they come, else from the list (a player near nobody sends none).
        if(!r->framedAt||now>r->framedAt+1000){r->position=e.position;r->have=true;r->haveAt=false;r->placedAt=now;entered_.clear();place(*r);handOut();}
        if(!r->haveTheirGeneration&&e.generation==0)r->haveTheirGeneration=true;
        else if(!r->haveTheirGeneration||r->theirGeneration!=e.generation)linkFetchFrom(l,*r,now);
    }
#ifndef MUTANT_LINK_PRESENCE_GONE
    std::vector<uint64_t> gone;for(auto& [theirs,id]:l.remote)if(!listed.count(theirs))gone.push_back(id);
    for(auto id:gone)remove(id,"is no longer sent by their server");
#endif
}
// Updates of the linked server's players: on its clock, taken here on this one, then as any player's.
void Relay::linkFrame(Link& l,const uint8_t* body,size_t n,uint64_t now){
    bc::Message m;if(bc::parse(body,n,m)!=Error::None||m.type!=bc::Type::Frame){++l.stats.malformed;return;}
    if(!l.clock){++l.stats.clockless;return;}
    for(auto& u:m.frame.entries){
        auto it=l.remote.find(u.player);if(it==l.remote.end()){++l.stats.unknown;continue;}
        Player& r=players_.at(it->second);
        double stamp=std::round(double(u.stamp)-l.offset);
        if(!(stamp>=1&&stamp<=double(1ull<<53))){++l.stats.clockless;continue;}
        bc::Update v=u;v.player=r.id;v.stamp=uint64_t(stamp);
        if(!publish(r,v,now))continue;
        if((v.parts&bc::HasPresence)&&positionValid(bc::presencePosition(v.presence))){
            r.have=r.haveAt=true;r.position=r.at;r.lastSeen=now;r.framedAt=now;
            if(!r.placedAt||now>=r.placedAt+250){r.placedAt=now;entered_.clear();place(r);handOut();}}
    }
}
// One kind of a linked server's player's state. The name gets this server's name for the link.
void Relay::linkShare(Link& l,const uint8_t* body,size_t n,uint64_t now){
    bc::Message m;if(bc::parse(body,n,m)!=Error::None||m.type!=bc::Type::Share){++l.stats.malformed;return;}
    auto& sh=m.share;
#ifndef MUTANT_LINK_PRESENCE_STATE_ANY
    auto it=l.remote.find(sh.source);if(it==l.remote.end()){++l.stats.unknown;return;}
    Player& r=players_.at(it->second);
#else
    auto found=players_.find(sh.source);
    if(found==players_.end()){auto it=l.remote.find(sh.source);if(it==l.remote.end()){++l.stats.unknown;return;}found=players_.find(it->second);}
    Player& r=found->second;
#endif
    if(r.haveTheirGeneration&&bc::later16(r.theirGeneration,sh.generation))return;   // older than what was taken
    r.theirGeneration=sh.generation;r.haveTheirGeneration=true;
    size_t k=size_t(sh.kind)-1;Buffer bytes;
    if(sh.version&&k==0)bytes=presence::nameBlob(linkName(l,sh.payload,sh.size,r.name));
    else if(sh.version)bytes.assign(sh.payload,sh.payload+sh.size);
    if(sh.version!=r.states[k].version||bytes!=r.states[k].bytes)takeState(r,k,sh.version,bytes.data(),bytes.size());
    for(size_t i=0;i<bc::StateKinds;++i)if(sh.versions[i]!=r.states[i].version){linkFetchFrom(l,r,now);break;}
}
// A ping or like of a linked server's player (README.md, "Pings and likes across a link"). That server took it from its
// own player by its rules; this one is the authority for its own players and checks everything again by its own: only
// while this side's link takes signals, only from a player of that link held here, at most its own rate for him, a
// ping within reach of where it has him to the players near who are shown him, a like only for a player of this server
// near him, shown him and within reach, with the place it has him at.
void Relay::linkSignal(Link& l,const uint8_t* body,size_t n,uint64_t now){
    auto& st=l.stats;auto refuse=[&]{++st.signalsRefused;};
    bc::Signal k;if(!presence::parse(body,n,k)){++st.malformed;return;}
#ifndef MUTANT_LINK_SIGNAL_TAKE_OFF
    if(!l.config.signals)return refuse();
#endif
#ifndef MUTANT_LINK_SIGNAL_SOURCE
    auto from=l.remote.find(k.player);if(from==l.remote.end()){++st.unknown;return;}
    Player& s=players_.at(from->second);
#else
    auto found=players_.find(k.player);
    if(found==players_.end()){auto from=l.remote.find(k.player);if(from==l.remote.end()){++st.unknown;return;}found=players_.find(from->second);}
    Player& s=found->second;
#endif
    if(!s.have&&!s.haveAt)return refuse();
    while(!s.signals.empty()&&s.signals.front()+bc::SignalMinuteMs<=now)s.signals.pop_front();
#ifndef MUTANT_LINK_SIGNAL_RATE
    if((!s.signals.empty()&&now<s.signals.back()+timers_.relaySignalEveryMs)||s.signals.size()>=bc::SignalsPerMinute)return refuse();
#endif
    const auto here=where(s);
    auto apart=[](const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(int i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);};
    bc::Signal out=k;out.player=s.id;
    if(k.kind==bc::SignalKind::Ping){
#ifndef MUTANT_LINK_SIGNAL_REACH
        if(apart(k.place,here)>bc::PingReachMetres)return refuse();
#endif
        s.signals.push_back(now);++st.signalsIn;
        Buffer b=bc::encodeSignalled(out);
        for(auto id:s.nearby){
            auto it=players_.find(id);if(it==players_.end())continue;
            Player& r=it->second;if(r.link)continue;
#ifndef MUTANT_LINK_SIGNAL_HIDDEN
            if(!r.shown.count(s.id))continue;
#endif
            sendPlayer(r,b.data(),b.size());++st.signalsSent;}
        return;}
    auto it=players_.find(k.target);
#ifndef MUTANT_LINK_SIGNAL_LIKE_ANY
    if(it==players_.end()||it->second.link||!s.nearby.count(k.target)||!it->second.shown.count(s.id))return refuse();
    if(apart(where(it->second),here)>bc::LikeReachMetres)return refuse();
#else
    if(it==players_.end())return refuse();
#endif
    s.signals.push_back(now);++st.signalsIn;
    out.place=here;Buffer b=bc::encodeSignalled(out);sendPlayer(it->second,b.data(),b.size());++st.signalsSent;
}
}
