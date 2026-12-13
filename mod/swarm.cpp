// coop-swarm: many stand-in players for one relay (world/relay.h), to put a crowd around a game copy or to load a
// server without any game. Each player has a socket of its own, says HELLO to the relay and walks a circle, with the
// mod's wire identity, so a game on the same relay cannot tell them from real copies. Each runs the real broadcast
// client (core/broadcast_client.h) and posts its name as the mod does (crowd.h).
//
//   coop-swarm --relay HOST:PORT --count K --centre X Y Z --radius R [--mode broadcast]
//              [--key TEXT] [--speed M/S] [--area N] [--first-id N]
//              [--seconds N] [--stop FILE] [--require-connected] [--replay FILE [--with-animation [--with-skeleton]]] [--names]
//              [--gear [--weapon] [--cases N|MIN-MAX|varied [--case-items ID,...]]]
//
//   --mode     broadcast, the only mode (one client each, the server copying every update to everybody near); accepted
//              so older command lines still run. The pairs mode was removed in 0.3.5.
//   --relay    the server's relay address (numeric IPv4) and UDP port (openstrand-server --relay-port)
//   --count    how many players (1..1000)
//   --centre   the middle of the circle, in the core's axes: metres, x, y up, z
//   --radius   the circle's radius in metres (0: everyone stands at the centre); the players start evenly spread
//   --key      the relay's key (openstrand-server --relay-key, or its --prefix); default none
//   --speed    walking speed in metres a second (default 1.6; above 3.7 they sprint)
//   --area     the area number reported to the relay (default 0)
//   --first-id the players' ids are N, N+1, ... (default 1001); nicknames are "Sam N"
//   --seconds  stop after this long (default one hour); --stop FILE: stop when the file exists
//   --require-connected  exit 1 unless, at the end, every player is known to the relay and sees every player near
//   --replay FILE        a presence log of a real game (presence-*.jsonl). Every player
//              keeps to the circle and walks it at the recording's speed of the moment (standing when the recorded
//              player stood, sprinting when he sprinted); --speed is not used. Player i starts i/K of the way into the
//              recording, so no two move alike, and the recording loops.
//   --names    broadcast: at the end, one line for every player near a stand-in, with the name he shows as the mod
//              reads it from his state (crowd.h, nametag.h): SWARM name id=ID "NAME" (a linked server's player shows
//              his name, " · " and his server's name; world/README.md, "Presence across linked servers")
//   --signals  broadcast: the first player (--first-id) goes through a 30 s cycle of presence flags, as a game with
//              group_signals reads them from its porter (groupsignals.h): down 0..6 s, caught by BTs 10..16 s, calling out
//              20..21.5 s, nothing in between; every player publishes blood 80 % and stamina 50 % in the presence's
//              health and stamina bytes. One SWARM signals line each time the first player's flags change.
//   --pings    broadcast: every stand-in pings where it stands every 2 s (the mod's group_pings), and every ping or like
//              the server passes on gives a line at once: SWARM signal id=ID from=ID name="NAME" kind=ping|like (a linked
//              server's player's: world/README.md, "Pings and likes across a link"); a last line SWARM signals sent=N got=N
//   --gear     broadcast: every stand-in posts a gear set as a porter's game does (standin.h): the backpack, the wrist cuff on
//              about half; a game with others_gear copies those of its own porter's pieces onto the stand-in's body
//   --weapon   with --gear: the set also names a weapon (gear.h WeaponHash, an ordinal from the id); a lab game with
//              others_weapon hangs a copy of one of its porter's weapons on the body (in the hand, or where his hangs)
//   --cases N | MIN-MAX | varied   with --gear: every stand-in posts what it carries on its back, N cases, or MIN..MAX
//              (at most 12), or varied (2..5), the count and each case chosen from the id; a game with others_carry
//              draws them on the copy of the backpack, for the nearest others_carry stand-ins
//   --case-items ID,...  the item ids the cases are chosen from (default 0x0782598d,0: the small resins crate and the
//              plain medium case a game draws for an id it does not know)
//              One SWARM dressed line per stand-in says what it posted.
//   --with-animation     with --replay: also sends the animation samples recorded in FILE (mod lab option
//              record_animation) at their moment of the recording, to every player near, the controls only (as
//              the mod sends other players). Without it the stand-ins send presence only and a game shows them gliding.
//   --with-skeleton      with --with-animation: the recorded skeleton pose goes too (a recording made with partner_skeleton),
//              so a game with partner_skeleton poses every stand-in's body as it would a player's (the crowd cost of skeletons).
//
// Prints one SWARM line a second: players the relay answered, players near, sessions (always 0), the players
// near whose presence was taken within 3 s (live), presence samples accepted, and the core's last refusal
// if there was one; then the last second's traffic for each player on average (in, in_bytes: datagrams and bytes from
// the relay; out, out_bytes: to it) and heard (the pairs of a stand-in and a player near from whom it received a
// presence sample in that second, all stand-ins together), the same in both modes so they can be compared. The
// animation samples that arrive are read by the clients and counted: animation_in (samples
// taken), animation_in_bytes (pairs: the frames' sizes; broadcast: the samples' payloads) and animation_out (samples
// sent) are printed once there is any. Before the last line a SWARM traffic line gives the same averages over the whole
// run; with --replay the last line also says how far the first player walked.
#include "walk.h"
#include "crowd.h"
#include "groupsignals.h"
#include "standin.h"
#include "build/identity.h"
#include "../core/relay.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket=SOCKET;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket=int;
#endif
using namespace mod::walk;
namespace {
uint64_t nowMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
struct Player {
    uint64_t id=0;Socket socket{};ds::State state{};std::unique_ptr<CircleWalker> walker;
    std::unique_ptr<ds::broadcast::Client> client;AnimationCursor cursor;
    uint64_t nextPing=0;uint32_t pingSerial=0;                            // --pings
    uint64_t in=0,inBytes=0,out=0,outBytes=0;std::set<uint64_t> heard;         // traffic; who was heard this second
};
// Broadcast: the sources of the presence samples in a FRAME, and the animation payload bytes it carries.
size_t frameSources(const uint8_t* d,size_t n,Player& p){
    ds::broadcast::Message m;if(ds::broadcast::parse(d,n,m)!=ds::relay::Error::None||m.type!=ds::broadcast::Type::Frame)return 0;
    size_t animation=0;
    for(auto& e:m.frame.entries){if(e.parts&ds::broadcast::HasPresence)p.heard.insert(e.player);animation+=e.animationSize;}
    return animation;
}
[[noreturn]] void usage(const char* why){std::fprintf(stderr,"coop-swarm: %s\n(see the comment at the top of swarm.cpp)\n",why);std::exit(2);}
}
int main(int argc,char** argv){
    std::string relayText,key,stopFile,replayFile,mode="broadcast";bool withAnimation=false,withSkeleton=false,names=false,signals=false,pings=false;unsigned count=0;std::array<double,3> centre{};bool haveCentre=false,requireConnected=false;
    double radius=-1,speed=Walk,seconds=3600;uint64_t firstId=1001;uint32_t area=0;
    bool gear=false,weapon=false;std::string casesText,itemsText;unsigned casesLeast=0,casesMost=0;std::vector<uint32_t> caseItems{mod::standin::Resins,mod::standin::PlainCase};
    for(int i=1;i<argc;++i){
        std::string a=argv[i];auto next=[&]{if(i+1>=argc)usage(("missing value after "+a).c_str());return std::string(argv[++i]);};
        try{
            if(a=="--relay")relayText=next();else if(a=="--count")count=unsigned(std::stoul(next()));
            else if(a=="--centre"||a=="--center"){for(auto& x:centre)x=std::stod(next());haveCentre=true;}
            else if(a=="--mode")mode=next();
            else if(a=="--radius")radius=std::stod(next());else if(a=="--key")key=next();
            else if(a=="--speed")speed=std::stod(next());else if(a=="--area")area=uint32_t(std::stoul(next()));
            else if(a=="--first-id")firstId=std::stoull(next());
            else if(a=="--seconds")seconds=std::stod(next());else if(a=="--stop")stopFile=next();
            else if(a=="--require-connected")requireConnected=true;
            else if(a=="--gear")gear=true;else if(a=="--weapon")weapon=true;else if(a=="--cases")casesText=next();else if(a=="--case-items")itemsText=next();
            else if(a=="--replay")replayFile=next();else if(a=="--with-animation")withAnimation=true;else if(a=="--with-skeleton")withSkeleton=true;else if(a=="--names")names=true;else if(a=="--signals")signals=true;else if(a=="--pings")pings=true;
            else usage(("unknown option "+a).c_str());
        }catch(const std::exception&){usage(("not a number after "+a).c_str());}
    }
    auto colon=relayText.rfind(':');
    if(colon==std::string::npos)usage("--relay HOST:PORT is required");
    sockaddr_in relayAddress{};relayAddress.sin_family=AF_INET;
    int port=std::atoi(relayText.c_str()+colon+1);
    if(port<1||port>65535||inet_pton(AF_INET,relayText.substr(0,colon).c_str(),&relayAddress.sin_addr)!=1)usage("--relay needs a numeric IPv4 address and a port");
    relayAddress.sin_port=htons(uint16_t(port));
    if(count<1||count>1000)usage("--count 1..1000 is required");
    if(!haveCentre||!ds::relay::positionValid(centre))usage("--centre X Y Z is required (metres, within 100 km)");
    if(!(radius>=0&&radius<=10000))usage("--radius 0..10000 metres is required");
    if(!(speed>=0&&speed<=30))usage("--speed 0..30 metres a second");
    if(!firstId||firstId+count<firstId)usage("--first-id must not be 0");
    if(!ds::relay::tokenText(key))usage("--key: at most 32 letters, digits, - and _");
    if(mode!="broadcast")usage(mode=="pairs"?"--mode pairs was removed in 0.3.5; broadcast is the only mode":"--mode is broadcast");
    if((weapon||!casesText.empty())&&!gear)usage("--weapon and --cases need --gear (the weapon is a gear piece; the cases hang on the backpack)");
    if(!itemsText.empty()&&casesText.empty())usage("--case-items needs --cases");
    if(!casesText.empty()){
        // N, MIN-MAX or varied; at most 12 (the stack a game draws).
        auto dash=casesText.find('-');
        try{
            if(casesText=="varied"){casesLeast=mod::standin::VariedLeast;casesMost=mod::standin::VariedMost;}
            else if(dash==std::string::npos){size_t used=0;casesLeast=casesMost=unsigned(std::stoul(casesText,&used));if(used!=casesText.size())throw std::invalid_argument("");}
            else{size_t a=0,b=0;casesLeast=unsigned(std::stoul(casesText.substr(0,dash),&a));casesMost=unsigned(std::stoul(casesText.substr(dash+1),&b));
                 if(a!=dash||b!=casesText.size()-dash-1)throw std::invalid_argument("");}
        }catch(const std::exception&){usage("--cases is N, MIN-MAX or varied");}
        if(casesMost<1||casesLeast>casesMost||casesMost>12)usage("--cases: 1..12 cases");
    }
    if(!itemsText.empty()){
        caseItems.clear();std::stringstream list(itemsText);std::string one;
        while(std::getline(list,one,',')){try{size_t used=0;auto v=std::stoull(one,&used,0);if(used!=one.size()||v>0xffffffffull)throw std::invalid_argument("");caseItems.push_back(uint32_t(v));}
            catch(const std::exception&){usage("--case-items is a list of item ids (decimal or 0x hex), separated by commas");}}
        if(caseItems.empty()||caseItems.size()>16)usage("--case-items: 1..16 item ids");
    }
    if(!ds::relay::positionValid({centre[0]+radius,centre[1],centre[2]+radius})||!ds::relay::positionValid({centre[0]-radius,centre[1],centre[2]-radius}))usage("the circle leaves the map (100 km)");
    std::optional<Replay> replay;std::vector<std::pair<double,ds::Animation>> recorded;
    if(!replayFile.empty()){
        std::ifstream f(replayFile,std::ios::binary);if(!f)usage("cannot read the replay file");
        std::stringstream text;text<<f.rdbuf();Replay r(parseRecording(text.str()));
        if(!r.usable()||r.span()<1000)usage("the replay file has no usable walk (need presence rows over at least a second)");
        if(withAnimation){recorded=parseAnimations(text.str());if(recorded.empty())usage("--with-animation: the replay file has no animation rows (record_animation)");}
        replay=std::move(r);
    }
    else if(withAnimation)usage("--with-animation needs --replay");
    if(withSkeleton&&!withAnimation)usage("--with-skeleton needs --with-animation");
#ifdef _WIN32
    WSADATA wsa;if(WSAStartup(MAKEWORD(2,2),&wsa))usage("winsock unavailable");
#endif
    std::vector<std::unique_ptr<Player>> players;
    for(unsigned i=0;i<count;++i){
        auto p=std::make_unique<Player>();p->id=firstId+i;
        p->walker=std::make_unique<CircleWalker>(centre,radius,2*Pi*i/count);   // evenly spread around the circle
        // A connected socket: the system picks the local address of the route to the relay and hands over only what
        // the relay itself sends.
        p->socket=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(connect(p->socket,reinterpret_cast<const sockaddr*>(&relayAddress),sizeof relayAddress)!=0)usage("cannot open a socket to the relay");
#ifdef _WIN32
        u_long nb=1;ioctlsocket(p->socket,FIONBIO,&nb);
#else
        fcntl(p->socket,F_SETFL,fcntl(p->socket,F_GETFL)|O_NONBLOCK);
#endif
        auto s=p->socket;auto* counted=p.get();
        auto out=[s,counted](const uint8_t* d,size_t n){++counted->out;counted->outBytes+=n;send(s,reinterpret_cast<const char*>(d),int(n),0);};
        {
            ds::broadcast::ClientConfig c;c.id=p->id;c.token=key;c.nickname="Sam "+std::to_string(p->id);
            std::copy(mod::WireBuild.begin(),mod::WireBuild.end(),c.build.begin());   // the server puts only the same build near
            p->client=std::make_unique<ds::broadcast::Client>(c,out);
            p->client->setState(ds::broadcast::StateKind::Name,mod::crowd::pack(mod::nametag::encode(c.nickname)));   // the name, as the mod posts it
            // Dressed (standin.h): the gear set and what is carried, each one complete sender output as a game posts it.
            if(gear){
                auto worn=mod::standin::wears(p->id,weapon);auto blob=mod::crowd::pack(mod::gear::encode(worn,1));
                if(blob.empty()||!p->client->setState(ds::broadcast::StateKind::Gear,blob))usage("a gear set does not fit the wire");
                size_t cases=0;
                if(casesMost){auto carried=mod::standin::carries(p->id,casesLeast,casesMost,caseItems);cases=carried.size();
                    auto b=mod::crowd::pack(mod::carry::encode(carried,1));
                    if(b.empty()||!p->client->setState(ds::broadcast::StateKind::Carry,b))usage("a carry summary does not fit the wire");}
                std::printf("SWARM dressed id=%llu pieces=%zu weapon=%d cases=%zu\n",(unsigned long long)p->id,worn.size()-(weapon?1:0),weapon?1:0,cases);
            }
        }
        players.push_back(std::move(p));
    }
    std::printf("SWARM %u players (ids %llu..%llu) -> relay %s, broadcast, circle of %.1f m around %.1f,%.1f,%.1f\n",count,
        (unsigned long long)firstId,(unsigned long long)(firstId+count-1),relayText.c_str(),radius,centre[0],centre[1],centre[2]);
    if(replay)std::printf("SWARM replays %s: a walk of %.1f s, %zu animation samples%s\n",replayFile.c_str(),replay->span()/1000,recorded.size(),withAnimation?"":" (--with-animation not given)");
    std::fflush(stdout);
    auto start=nowMs(),last=start;uint64_t nextStatus=start+1000,accepted=0;
    uint64_t animationIn=0,animationInBytes=0,animationOut=0;
    unsigned online=0,nearby=0,connected=0;uint64_t marks=0,signalsSent=0,signalsGot=0;
    auto census=[&]{
        online=nearby=connected=0;accepted=0;
        for(auto& p:players){
            // "connected" counts the players near whose presence is being taken.
            auto now=nowMs();online+=p->client->online();nearby+=unsigned(p->client->nearby().size());accepted+=p->client->counters().accepted;
            for(auto& n:p->client->nearby())connected+=p->client->live(n.first,now);}};
    // Traffic: datagrams and bytes each way and who was heard, per second and over the run (per player on average).
    struct Traffic {uint64_t in=0,inBytes=0,out=0,outBytes=0;};Traffic lastTraffic;uint64_t heardTotal=0,statusSeconds=0;
    auto traffic=[&]{Traffic t;for(auto& p:players){t.in+=p->in;t.inBytes+=p->inBytes;t.out+=p->out;t.outBytes+=p->outBytes;}return t;};
    auto heardNow=[&]{uint64_t n=0;for(auto& p:players){n+=p->heard.size();p->heard.clear();}return n;};
    while(nowMs()-start<seconds*1000){
        if(!stopFile.empty()&&std::ifstream(stopFile))break;
        auto now=nowMs();double t=double(now-start)/1000,dt=double(now-last)/1000;last=now;
        for(unsigned i=0;i<count;++i){
            auto& p=*players[i];
            // Around the circle (CircleWalker, walk.h). With a recording: at the recorded player's speed of this
            // player's moment of it, each player a share of the recording further on than the one before.
            double moment=replay?double(now-start)+replay->span()*i/count:0,pace=speed;
            if(replay){auto r=replay->at(moment,{0,0,0});pace=std::min(30.,std::hypot(r.velocity[0],r.velocity[2]));}
            auto s=p.walker->step(pace,dt);
            if(signals){
                s.health=mod::groupsignals::gauge(80,false);s.stamina=mod::groupsignals::gauge(50,false);
                if(i==0){double c=std::fmod(t,30.);uint16_t f=c<6?ds::Down:c>=10&&c<16?ds::Caught:c>=20&&c<21.5?ds::Call:0;s.flags|=f;
                    static uint16_t was=0;if(f!=was){was=f;std::printf("SWARM signals %llu: %s\n",(unsigned long long)p.id,f==ds::Down?"down":f==ds::Caught?"caught":f==ds::Call?"calling":"none");std::fflush(stdout);}}
            }
            p.state=s;
            {
                // This stand-in published once a tick; the server copies it to everybody near.
                p.client->setPosition(s.position,area);p.client->setLocal(s,true,false,now,false);
                for(;;){
                    uint8_t raw[2048];auto n=recv(p.socket,reinterpret_cast<char*>(raw),sizeof raw,0);
                    if(n<=0)break;
                    ++p.in;p.inBytes+=uint64_t(n);animationInBytes+=frameSources(raw,size_t(n),p);
                    p.client->receive(raw,size_t(n),now);
                }
                p.client->tick(now);p.client->takeEvents();
                // Bug marks the server passed on (F2 of a player near): one line each, as a game's log has one.
                for(auto& m:p.client->takeMarks()){++marks;std::printf("SWARM mark id=%llu from=%llu name=\"%s\" mark=%u\n",(unsigned long long)p.id,(unsigned long long)m.source,m.name.c_str(),m.mark);}
                for(auto& k:p.client->takeSignals()){++signalsGot;std::printf("SWARM signal id=%llu from=%llu name=\"%s\" kind=%s\n",(unsigned long long)p.id,(unsigned long long)k.source,k.name.c_str(),k.kind==ds::broadcast::SignalKind::Like?"like":"ping");}
                if(pings&&p.client->online()&&now>=p.nextPing){p.nextPing=now+2000;if(p.client->signal(ds::broadcast::SignalKind::Ping,++p.pingSerial,0,s.position,now))++signalsSent;}
                for(auto& n:p.client->nearby())p.client->takeAnimation(n.first,now);   // taken as a game would, so the queues stay short
                if(!recorded.empty()){
                    long due=p.cursor.due(recorded,moment,replay->span());
                    try{if(due>=0&&p.client->offerAnimation(withSkeleton?controlsAndPose(recorded[size_t(due)].second):controlsOnly(recorded[size_t(due)].second),now)){p.cursor.sent(due);++animationOut;}}
                    catch(const std::invalid_argument&){p.cursor.sent(due);}
                }
            }
        }
        if(now>=nextStatus){
            nextStatus+=1000;census();
            {uint64_t taken=0;for(auto& p:players)taken+=p->client->counters().animationsTaken;animationIn=taken;}
            auto total=traffic();uint64_t heard=heardNow();heardTotal+=heard;++statusSeconds;
            std::printf("SWARM t=%.0f online=%u/%u near=%u sessions=0 connected=%u accepted=%llu",t,online,count,nearby,connected,(unsigned long long)accepted);
            std::printf(" in=%.1f in_bytes=%.0f out=%.1f out_bytes=%.0f heard=%llu",double(total.in-lastTraffic.in)/count,double(total.inBytes-lastTraffic.inBytes)/count,
                        double(total.out-lastTraffic.out)/count,double(total.outBytes-lastTraffic.outBytes)/count,(unsigned long long)heard);
            lastTraffic=total;
            if(animationIn||animationOut)std::printf(" animation_out=%llu animation_in=%llu animation_in_bytes=%llu",(unsigned long long)animationOut,(unsigned long long)animationIn,(unsigned long long)animationInBytes);
            for(auto& p:players){
                auto r=p->client->refusal();if(r!=ds::broadcast::Refusal::None){std::printf(" relay_refused=%s",r==ds::broadcast::Refusal::Full?"full":r==ds::broadcast::Refusal::IdInUse?"id-in-use":"build");break;}}
            std::printf("\n");std::fflush(stdout);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    census();
    {uint64_t taken=0;for(auto& p:players)taken+=p->client->counters().animationsTaken;animationIn=taken;}
    if(names){
        // The name every player near shows, read as the mod reads it: the whole set of name events of his state.
        std::map<uint64_t,std::string> shown;
        for(auto& p:players)for(auto& other:p->client->nearby()){
            if(shown.count(other.first))continue;
            std::string name="(none)";
            if(auto* b=p->client->state(other.first,ds::broadcast::StateKind::Name)){
                name="(not a name)";
                if(auto events=mod::crowd::unpack(*b,mod::nametag::WireType)){
                    mod::nametag::Receiver r;
                    for(size_t i=0;i<events->size();++i)if(auto n=r.feed((*events)[i])){if(i+1==events->size())name=*n;break;}}}
            shown[other.first]=name;}
        for(auto& [id,name]:shown)std::printf("SWARM name id=%llu \"%s\"\n",(unsigned long long)id,name.c_str());}
    {auto total=traffic();double span=std::max(1e-3,double(nowMs()-start)/1000)*count;
     std::printf("SWARM traffic mode=%s seconds=%.1f per player and second: in=%.1f in_bytes=%.0f out=%.1f out_bytes=%.0f heard=%.1f\n",mode.c_str(),double(nowMs()-start)/1000,
                 double(total.in)/span,double(total.inBytes)/span,double(total.out)/span,double(total.outBytes)/span,statusSeconds?double(heardTotal)/double(statusSeconds):0.);}
    if(pings||signalsGot)std::printf("SWARM signals sent=%llu got=%llu\n",(unsigned long long)signalsSent,(unsigned long long)signalsGot);
    for(auto& p:players)p->client->bye();
    std::printf("SWARM done mode=broadcast online=%u/%u near=%u live=%u accepted=%llu",online,count,nearby,connected,(unsigned long long)accepted);
    if(marks)std::printf(" marks=%llu",(unsigned long long)marks);
    if(animationIn||animationOut)std::printf(" animation_out=%llu animation_in=%llu animation_in_bytes=%llu",(unsigned long long)animationOut,(unsigned long long)animationIn,(unsigned long long)animationInBytes);
    if(replay)std::printf(" walked=%.1f",players.front()->walker->walked());
    std::printf("\n");
    if(requireConnected&&(online!=count||connected!=nearby))return 1;
    return 0;
}
