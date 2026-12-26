#pragma once
// The relay for the real-time layer, without sockets: one datagram in, datagrams out through `send`, time passed in.
// Broadcast is its only mode (envelope version 2, core/broadcast.h). The old version 1 (pairs) is gone: a version 1
// datagram from anyone is counted (`wrongMode`) and dropped, never answered. Players say HELLO with the group's token
// and where they are; the relay works out who is near whom and passes each player's updates on to the players near him.
// It never looks inside a core datagram's payload beyond the envelope.
//
// What it holds to:
//   - a player's address is learned from a HELLO with the right token and nothing else; while the player is known, a
//     HELLO for the same id from another address is refused, and any other message from an address that has not said
//     HELLO is dropped;
//   - two players are near from `enterMetres` or closer until they are farther than `leaveMetres` apart (straight-line
//     distance in three dimensions), in the same area, both with a position, of the same game and mod build;
//   - a player who says no HELLO for `timeoutMs` is gone (LEAVE for everyone near);
//   - at most `maxPlayers` players, `broadcastRate` datagrams a second per player (a second's worth can be saved up),
//     and no datagram longer than the envelope allows.
// The relay answers nothing to a sender without the token.
//
// A player publishes one update a tick and the relay copies it to every player near him, the source id taken from its
// own record of the sender's address and the stamp checked against its own clock (WELCOME tells each player the
// server's time). Updates for one receiver are packed into FRAMEs of at most `budget` bytes, each sent within
// `flushMs`. Interest: every update of a player within `fullMetres`, beyond that at most one every `intervalMs` (a
// teleport always), animation only within `animationMetres` (the one-frame pulses of the updates left out are carried
// by the next one sent). The state a player only shows (name, gear, carried cases and their places) is kept, the latest
// version of each kind, and handed out: to a player who comes near, to everyone near when it changes, and again to a
// player who asks (FETCH) for a player near. Players of different builds are never near each other.
//
// Who a player is shown (README.md, "How many players one player sees"): of the players near him, those his
// choice lets through (everyone, his friends, nobody: the server's record of it first, else his HELLO's), his friends
// first, then the nearest, at most his cap; one who is shown stays until one who is not is `nearMargin` metres nearer.
// He is told of exactly those (ENTER, LEAVE), and sent their updates and state and nothing of anyone else near: a
// crowd beyond the cap costs him nothing. A linked server's player counts like any other.
//
// Fights with visitors (README.md, "The fight channel"; core/broadcast.h types 11..16): a broadcast player whose game
// runs a fight announces it (FIGHT: kind, place, radius) and keeps it every second; the relay offers it to the players
// of the same build in reach of its place who would be shown him, and takes a JOIN from one in reach while the fight has
// room (its owner's number and the relay's `fightVisitors`, whichever is less). The owner's POSTs go to its joined
// visitors and nobody else; a joined visitor's POSTs go to the owner and nobody else; any other POST is dropped. The
// source of every DELIVER is the relay's record of the sender. One role at a time: an owner joins nothing, and a
// visitor who opens a fight of his own leaves the one he visits. The visitors are released (STATUS) when the owner
// closes the fight, opens another, leaves, restarts or keeps nothing for `fightSilentMs`, and a visitor when he goes
// more than FightMarginMetres beyond the radius. Linked fights are opt-in on both ends; the original relay coordinates them and any ownership hand-off.
//
// Bug marks (README.md, "Bug marks"; core/broadcast.h types 17, 18): a broadcast player's F2 mark (MARK) is written to
// the server's log, "bugmark <n> from <relay id> (<name>) at <UTC ms>", and passed on (MARKED, with the relay's record of
// the sender as its source) to the players near who are shown him (the players his updates go to), and to nobody else:
// not to a player near who is not shown him, not to a linked server. At most one mark every 2 s and 30 in an hour from
// one player (core/broadcast.h MarkEveryMs, MarksPerHour); more are dropped and counted.
//
// Pings and likes (README.md, "Pings and likes"; core/broadcast.h types 19, 20): a broadcast player's ping (SIGNAL) is
// passed on (SIGNALLED, the relay's record of the sender as its source) to the players near who are shown him, when its
// place is within PingReachMetres of where the relay has him; a like only to the player it names, while that player is
// near, shown the sender and within LikeReachMetres. At most one signal every 500 ms and 20 a minute from one player.
//
// MULEs in the same place in group play (README.md, "MULEs in the same place"; core/broadcast.h types 106, 107): a
// broadcast player's STEER (the MULEs of the enemy groups his game holds) is passed on (STEERED, the relay's record of
// the sender as its source) to the players near who are shown him, and to nobody else: not to a player near who is not
// shown him, not to a linked server. At most one every SteerEveryMs from one player; none while `steer` says no (the
// server's rule `enemies`), none with a cell whose centre is more than SteerReachMetres (flat) from where the relay has
// him. Each is counted with its bytes, out and in, for the budget.
//
// Enemy animation (README.md, "Enemy animation (ACT)"; core/broadcast.h types 116, 117): a broadcast player's ACT (an
// opaque payload the relay never reads) is passed on (ACTED, the relay's record of the sender as its source) the same
// way as a STEER: to the players near who are shown him and speak this version, not to a linked server, under the same
// `steer` rule. At most one every relayActEveryMs from one player; none while the relay has no place for him.
//
// Shots (mod/shotsync.h; core/broadcast.h types 118, 119): a player's SHOT (an opaque payload of his own gunfire) is passed on
// (SHOTTED) exactly as an ACT is, to the players near who are shown him, with no rule of the server's and at most one every
// relayActEveryMs from one player.
// Sound and voice (mod/soundsync.h; core/broadcast.h types 120, 121): a player's SOUND (an opaque payload of the sounds and voice lines of his own
// Sam) is passed on (SOUNDED) exactly as an ACT is, to the players near who are shown him, with no rule of the server's and at most one every
// relayActEveryMs from one player; none while the relay has no place for him.
// Driven vehicles (mod/drivewire.h; core/broadcast.h types 122, 123): a player's DRIVE (an opaque payload: the owner's input bytes
// and chassis velocities) is passed on (DRIVEN) exactly as an ACT is, to the players near who are shown him, with no rule of the
// server's and at most one every four fifths of DriveEveryMs from one player.
//
// Linked servers' presence (README.md, "Presence across linked servers"; the envelope is presence.h): the relays of two
// linked servers tell each other where their broadcast players are (cells of 8 m), and each sends the other the players
// of its own that are near one of the other's, with their updates and shown state, within a byte budget a second. A
// player of a linked server is a player here like the others, near the players here by the same rules, under an id
// of this server's (never one a player here holds: a player here who says HELLO with it takes it, and the linked one
// gets another), with his own build, and his name followed by " · " and the name this server gave the link. He is never
// sent anything, never near another linked server's player, and never sent on to a third server. The link's key makes
// a tag on every datagram; a link silent for LinkSilentMs loses its players (LEAVE to everyone near them).
//
// Pings and likes across a link (README.md, "Pings and likes across a link"), when both sides' link says `signals`: a
// ping or like this server took from its own player (its rate and reach) also goes to a linked server he is sent to, and
// a like for a linked server's player only there. The receiving server is the authority for its own players: it takes a
// signal only from a player of that link it holds, with its own rate per player, and passes it on by its own rules
// (near, shown, the ping's reach and the like's target and reach, measured where it has both players).
#include "fast_timers.h"
#include "presence.h"
#include "voice.h"
#include "../core/seal.h"
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
namespace world {
struct RelayAddress {
    uint32_t ip=0; uint16_t port=0;   // host byte order
    bool operator<(const RelayAddress& o) const {return ip!=o.ip?ip<o.ip:port<o.port;}
    bool operator==(const RelayAddress& o) const {return ip==o.ip&&port==o.port;}
};
constexpr size_t RelayPlayersMax=1024,RelayPendingMax=4096;
constexpr uint32_t BroadcastStampAheadMs=500,BroadcastStampBehindMs=2000,BroadcastFetchEveryMs=250;
constexpr uint32_t LinkHelloMs=500,LinkListsMs=500,LinkSilentMs=3000,LinkReportMs=5000,LinkReceiveRate=4000;
constexpr double LinkMarginMetres=25;   // how far a place may move between two lists of cells
constexpr double FightMarginMetres=50;  // a visitor is released this far beyond the fight's radius
constexpr uint64_t FightOfferEveryMs=900;    // a fight is offered to one player at most this often (each keep of its owner, once a second)
constexpr size_t LinksMax=16;
// A linked server whose broadcast players this relay exchanges with its own.
struct RelayLink {
    std::string name,key;   // the link's name (shown after its players' names) and key (8..64 letters, digits, - and _)
    RelayAddress peer;      // the other server's relay; ip 0: learned from its first HELLO with the right tag
    uint32_t budget=250000; // bytes a second sent to it (2000..100000000; a second's worth can be saved up)
    size_t players=64;      // players sent to it, and taken from it, at most (1..1024)
    bool fights=false; // fight channel across this link, default off on both ends
    bool signals=false;     // pings and likes of the players sent each way (README.md, "Pings and likes across a link"); both sides must say yes
};
struct RelayLinkStats {
    uint64_t sent=0,sentBytes=0,received=0,receivedBytes=0;
    uint64_t forged=0;        // a datagram of the envelope without this link's tag
    uint64_t stale=0;         // with the tag, but from another session or address than the link's
    uint64_t replayed=0;      // with the tag, a sequence already taken
    uint64_t malformed=0,rateDropped=0,sessions=0;
    uint64_t entries=0,budgetDropped=0,stripped=0;   // updates sent; left out for the budget; sent without animation for it
    uint64_t joined=0,left=0,unknown=0,otherBuild=0,overCap=0,clockless=0,shares=0,fetches=0;
    uint64_t signalsOut=0;    // pings and likes of this server's players sent to it
    uint64_t signalsIn=0,signalsRefused=0,signalsSent=0;   // its players' taken; refused here (off, rate, reach, target); SIGNALLED sent to players here
};
// What the server holds for one relay id (World::relayViewer): his choice of who he is shown, if he made one there
// (else his HELLO's applies), the relay ids of his friends, and the cap for him (-1: the relay's nearCap).
struct RelayViewer {
    bool chosen=false; ds::broadcast::Show show=ds::broadcast::Show::Everyone;
    std::set<uint64_t> friends; long cap=-1;
};
struct RelayConfig {
    std::string token;                       // the group's secret; every HELLO must carry it
    // Set: it decides instead of `token` whether a HELLO's (or BYE's) token may speak for that player id (the server's
    // identity: World::relayAdmit, a relay token of the player under identity keys).
    std::function<bool(uint64_t id,const std::string& token)> admit;
    // Set: asked at every tick for the relay ids the owner kicked or banned (World::takeEvictions); each is taken off
    // at once, with a LEAVE for everyone near him.
    std::function<std::vector<uint64_t>()> evicted;
    // Set: asked at every tick for presence links to add while running (a region's servers, found through the
    // directory); each goes through Relay::addLink. Needs `serverId`.
    std::function<std::vector<RelayLink>()> regionLinks;
    double enterMetres=150,leaveMetres=200;  // 1..65535, leave >= enter
    uint32_t timeoutMs=10000;
    // Set and true: a player who wants to play a job (a JobJoin that names no convoy yet) is told to everyone on the server, not only to
    // those near him, once every AskEveryMs (the rule open_play: players are spread over the whole map).
    std::function<void(uint64_t id,const std::string& name,uint32_t digest,uint8_t mode)> asked;   // told each such wish (the job list names who is looking for players)
    std::function<void(size_t players)> everyFew;   // every five seconds: how many of this server's players are on
    // running: a member of a run that takes others says it goes on (JobJoin naming its convoy, state running); under the same rule.
    std::function<void(uint64_t player,const std::string& name,uint32_t digest,uint8_t mode,uint32_t team)> running;
    std::function<void(uint64_t player,uint32_t digest,uint32_t team)> ranOut;   // a member's run is over (JobLeave)
    std::function<void(uint64_t player,uint32_t digest)> askedNoMore;
    std::function<bool()> askEveryone;static constexpr uint64_t AskEveryMs=10000;
    size_t maxPlayers=RelayPlayersMax;       // 1..RelayPlayersMax
    uint32_t seed=1;                         // roster stream numbers start here: random in the server, fixed in tests
    double fullMetres=30;                    // every update of a player this near (0..65535)
    uint32_t intervalMs=200;                 // farther: at most one update in this many ms (0..5000; 0: every update)
    double animationMetres=50;               // animation samples only this near (0..65535)
    size_t budget=1200;                      // the most bytes in one FRAME (256..1200)
    uint32_t flushMs=25;                     // the longest an update waits for others to share its datagram (0..200; 0: at once)
    uint32_t broadcastRate=100;              // datagrams a second a broadcast player may send (10..100000)
    bool pinBuild=false;uint32_t game=0;ds::broadcast::BuildId build{};   // set: broadcast players of another build are refused
    size_t nearCap=0;                        // the most players near one player he is shown (0: no cap; at most RelayPlayersMax)
    double nearMargin=10;                    // one shown stays until one not shown is this many metres nearer (0..1000)
    // Set: where each player of this server last was, about once a second (collections, ../docs/COLLECTIONS.md): his
    // relay id, area and position (core/relay.h axes: x, up, y, metres), and his facing from his latest presence
    // (`haveYaw` false until the first), and his name. A player without a position is not reported.
    std::function<void(uint64_t id,uint32_t area,const std::array<double,3>& position,bool haveYaw,double yaw,const std::string& name)> spotted;
    // Set: called from a tick when the names of the players on this server change, and once at the first tick, sorted,
    // one entry a player ("" for no name). Not linked servers' players. For the policy's `online` (World::setOnline).
    std::function<void(uint64_t,uint64_t,uint32_t)> liked; // accepted player-to-player like, giver/receiver/serial
    std::function<void(uint64_t,uint32_t,const std::array<double,3>&,uint16_t,uint64_t)> travelled; // accepted local presence samples only
    std::function<void(std::vector<std::string>)> online;
    // Set: asked for each STEER (MULE positions); false drops it (the server's rule `enemies` is off). Unset: taken.
    std::function<bool()> steer;   // also asked for each ACT (enemy animation)
    // Set: asked for each hostile mode signal (HostileHit, HostileBattery, HostileAck; core/broadcast.h): true while the server's policy
    // `hostile` is on. Unset or false: every one is refused (hostile mode is off by default everywhere).
    std::function<bool()> hostile;
    // Set: asked for each shove or battery drain that passed every other rule: does the job the sender runs (its
    // digest's first four bytes) allow the action, between friends or not (world/jobs.h, hostileAllowed). Unset: yes.
    std::function<bool(uint32_t digest,bool battery,bool friends)> hostileAction;
    // Set: true while the policy `friendly_fire` is on: a shove between friends is passed too. Unset or false: refused.
    std::function<bool()> friendlyFire;
    // Set: what the server holds for a broadcast player (asked at each of his HELLOs): his choice, his friends, his cap.
    std::function<RelayViewer(uint64_t id)> viewer;
    // Fights with visitors.
    size_t fightVisitors=9;                  // the most visitors one fight may have (0: this server takes no fights; at most 32)
    uint32_t fightSilentMs=3000;             // an owner who keeps nothing for this long has left his fight (1000..60000)
    // Linked servers' presence.
    std::vector<RelayLink> links;            // at most LinksMax, each with a name and a key of its own
    std::string serverId;                    // this world's id (world.h), told to the linked servers; required with links
    bool fastTimers=defaultFastTimers();     // TEST-ONLY (--test-fast-timers); refused/ignored in COOP_RELEASE
};
inline void applyFastTimers(RelayConfig& c,bool timeoutGiven=false,bool intervalGiven=false,bool flushGiven=false){
#ifdef COOP_RELEASE
    (void)timeoutGiven;(void)intervalGiven;(void)flushGiven;
    c.fastTimers=false;
#else
    c.fastTimers=true;
    const auto& t=fastTimers();
    if(!timeoutGiven)c.timeoutMs=t.relayTimeoutMs;
    if(!intervalGiven)c.intervalMs=t.relayIntervalMs;
    if(!flushGiven)c.flushMs=t.relayFlushMs;
    c.fightSilentMs=t.relayFightSilentMs;
#endif
}
struct RelayStats {
    uint64_t received=0,malformed=0,badToken=0,unknownSource=0,rateDropped=0,notNear=0,refused=0,timedOut=0;
    uint64_t helloDropped=0;     // a HELLO from an address no player has, over its share or all strangers' (review X6)
    uint64_t wrongMode=0;        // a datagram of version 1 (the retired pairs mode), from anyone: dropped, never answered
    // Version 4 sealed datagrams that reached receiveSealed (the opt-in adapter in sealed.h; no server default selects it).
    uint64_t sealedReceived=0;   // authenticated DATA payloads handed to the relay
    uint64_t sealedSpoofed=0;    // a sealed HELLO, PUBLISH, ... naming another player than the handshake proved
    uint64_t sealedMoved=0;      // a sealed datagram from another address than the session's (no roaming)
    uint64_t sealedUnknown=0;    // sealed DATA before the session's inner HELLO had bound a player slot
    uint64_t sealedPlaintext=0;  // a plaintext datagram for a sealed player's address (downgrade): dropped
    uint64_t sealedDropped=0;    // a response to a sealed slot not sent: no session, another source or seal failure
    uint64_t sealedCrossed=0;    // an authenticated second id tried to take a sealed slot's address (refused)
    uint64_t spoofed=0;          // a PUBLISH, STATE or FETCH naming another player than its address belongs to
    uint64_t published=0,staleUpdates=0,badStamps=0;   // updates taken; refused for their order; for their stamp
    uint64_t entries=0,thinned=0,frames=0,frameBytes=0;   // entries sent; left out by interest; FRAMEs and their bytes
    uint64_t states=0,staleStates=0,shares=0,fetches=0;
    uint64_t unshown=0;          // updates not sent to a player near who is not shown that player (cap or choice)
    // Fights with visitors.
    uint64_t fights=0,offers=0,joined=0,joinsRefused=0,fightPosts=0,delivered=0,released=0;
    uint64_t yields=0,yieldsRefused=0;   // fights handed by their owner to a nearer visitor (JOIN yield); asked but not handed
    uint64_t fightRefused=0;     // a POST from somebody who is neither the fight's owner nor one of its joined visitors, or older
    // Bug marks.
    uint64_t marks=0,marksRefused=0,marksSent=0;   // taken and logged; dropped for the rate; MARKED datagrams sent
    // Pings and likes.
    uint64_t signals=0,signalsRefused=0,signalsSent=0;   // taken; refused (rate, reach, a like's target); SIGNALLED sent
    // MULE positions.
    uint64_t steers=0,steersRefused=0,steersSent=0;      // taken; refused (rule, rate, reach); STEERED sent
    uint64_t steerBytesIn=0,steerBytesOut=0;             // the bytes of the STEERs taken and of the STEEREDs sent
    // Enemy animation.
    uint64_t acts=0,actsRefused=0,actsSent=0;            // taken; refused (rule, rate, no place); ACTED sent
    uint64_t actBytesIn=0,actBytesOut=0;                 // the bytes of the ACTs taken and of the ACTEDs sent
    // Shots.
    uint64_t shots=0,shotsRefused=0,shotsSent=0;         // taken; refused (rate, no place); SHOTTED sent
    uint64_t shotBytesIn=0,shotBytesOut=0;               // the bytes of the SHOTs taken and of the SHOTTEDs sent
    // Sound and voice.
    uint64_t sounds=0,soundsRefused=0,soundsSent=0;      // taken; refused (rate, no place); SOUNDED sent
    uint64_t soundBytesIn=0,soundBytesOut=0;             // the bytes of the SOUNDs taken and of the SOUNDEDs sent
    // Driven vehicles.
    uint64_t drives=0,drivesRefused=0,drivesSent=0;      // taken; refused (rate, no place); DRIVEN sent
    uint64_t driveBytesIn=0,driveBytesOut=0;             // the bytes of the DRIVEs taken and of the DRIVENs sent
    uint64_t races=0;    // starts together taken (RaceStart; each counted in `signals` too and answered as RaceGo SIGNALLED)
    uint64_t jobSignals=0;   // job signals taken (JobJoin, JobEvent, JobLeave; counted in `signals` too)
    uint64_t hostileHits=0,hostileAcks=0,hostileRefused=0;   // hostile mode: shoves passed on, answers passed on, either refused
    uint64_t casePokes=0,casePokesRefused=0,casePokesSent=0; // cases changed (kind 80; counted in `signals`, `signalsRefused`, `signalsSent` too): taken, refused (rate, no place), sent
};
class Relay {
public:
    using Send=std::function<void(const RelayAddress&,const uint8_t*,size_t)>;
    Relay(RelayConfig,Send);   // throws invalid_argument for a configuration outside the ranges above
    void receive(const RelayAddress& from,const uint8_t* data,size_t size,uint64_t nowMs);
    // One version 4 DATA payload that the caller (sealed.h) already authenticated through core/dispatch.h: `playerId` is
    // the id the handshake proved and `from` the source address reported with this delivery. The inner datagram is the
    // same broadcast envelope as receive(). The session's first inner datagram must be HELLO, which binds `playerId` to
    // `from` without an inner token (the handshake's credential validator already spoke); every other message must name
    // `playerId`, and a datagram from another address is refused (this adapter selects no roaming). A player whose slot
    // is sealed refuses plaintext datagrams, so a downgrade to the token path cannot take it. No reply is made here: the
    // dispatcher has already answered the handshake. The caller supplies the keys and the credential policy.
    void receiveSealed(uint64_t playerId,const RelayAddress& from,const uint8_t* data,size_t size,uint64_t nowMs);
    // The opt-in socket/datagram seam: set this to route every version 4 datagram to the sealed adapter (sealed.h)
    // before the version 2/3 paths. Unset: a version 4 datagram follows the old path and is counted malformed. The
    // callback runs on the relay's thread and must call receiveSealed() with an authenticated delivery; this relay
    // selects no key, credential or secure-mode policy.
    void setSealedReceiver(std::function<void(const RelayAddress&,const uint8_t*,size_t,uint64_t)> sealed);
    // The opt-in outbound seam: the sealed adapter sets this to seal every response to a player slot it bound. The
    // callback returns false when it could not seal (no live session, another source address, a failed payload); the
    // response is then dropped and counted (sealedDropped), never sent in plaintext. Unset: a sealed slot gets no
    // responses, because only receiveSealed() marks a slot sealed and an owner that uses it wires this too.
    void setSealedSender(std::function<bool(uint64_t,const RelayAddress&,const uint8_t*,size_t)> sealed);
    void tick(uint64_t nowMs); // drops the players who went silent; call it a few times a second
    size_t players() const {return players_.size()-remotes_;}   // the players of this server
private:
    uint64_t nextFew_=0;                 // RelayConfig::everyFew
public:
    size_t remotePlayers() const {return remotes_;}             // the linked servers' players held now
    bool known(uint64_t id) const {return players_.count(id)!=0;}
    // Adds a presence link while running, with the checks of the configuration. Same key and peer: nothing changes
    // (Same); same key at another address: the link goes down and takes the new address (Moved); a name or key that
    // another link has, a full table or a bad value: Refused.
    enum class Added { Added, Same, Moved, Refused };
    Added addLink(const RelayLink&);
    size_t links() const {return links_.size();}
    // Linked servers' presence, by the link's place in RelayConfig::links.
    bool linkUp(size_t link) const;
    size_t exported(size_t link) const;                          // players of this server sent to that server now
    bool exports(size_t link,uint64_t id) const;
    uint64_t remoteId(size_t link,uint64_t theirs) const;        // this server's id for that server's player (0: none)
    const RelayLinkStats& linkStats(size_t link) const;
    std::optional<VoicePeer> voicePeer(uint64_t id,uint64_t now) const;
    bool voiceAdmit(uint64_t id,const std::string& token) const {return rightToken(token,id);}
    bool areNear(uint64_t a,uint64_t b) const;
    bool shows(uint64_t viewer,uint64_t source) const;          // broadcast: is `viewer` shown `source` (told, sent)
    size_t shown(uint64_t viewer) const;                         // how many players `viewer` is shown
    uint32_t fightOf(uint64_t owner) const;                      // the fight that player owns (0: none)
    size_t visitorsOf(uint64_t owner) const;
    uint64_t visiting(uint64_t player) const;                    // the owner whose fight he visits (0: none)
    void flush(uint64_t nowMs);       // sends every FRAME that has waited flushMs (tick does it too)
    uint64_t flushDue() const;        // when the next FRAME is due (UINT64_MAX: none waiting)
    const RelayStats& stats() const {return stats_;}
    std::function<void(const std::string&)> log;   // one line when a player joins or goes
    std::function<uint64_t()> utc;                 // the UTC time in ms for the log's bug mark lines (unset: the relay's time)
private:
    struct Player {
        uint64_t id=0; RelayAddress address; std::string nickname;
        uint64_t lastSeen=0,bucketAt=0; double tokens=0;
        uint32_t lastHello=0,area=0; bool have=false; std::array<double,3> position{};
        std::set<uint64_t> nearby;
        uint32_t stream=0,acked=0; std::deque<ds::relay::RosterEvent> pending;   // pending.front() has sequence acked+1
        uint32_t game=0; ds::broadcast::BuildId build{};
        bool havePublish=false,haveAt=false; uint32_t publishSequence=0; uint64_t publishStamp=0; std::array<double,3> at{};
        bool haveYaw=false; double yaw=0; uint64_t spottedAt=0;   // his facing from his latest presence; when he was last reported
        bool sealed=false;   // this slot was bound by an authenticated version 4 session; plaintext cannot take it
        // Who he is shown of the players near (a subset of `nearby`), his choice, his friends' ids and his cap.
        std::set<uint64_t> shown; ds::broadcast::Show show=ds::broadcast::Show::Everyone; std::set<uint64_t> friends; size_t cap=0;
        struct Blob {uint32_t version=0; ds::relay::Buffer bytes;};
        std::array<Blob,ds::broadcast::StateKinds> states; uint16_t generation=0;
        // What this player has been sent of each source near him: when, and the pulses of the samples left out since.
        struct Feed {uint64_t lastSent=0,fetchAt=0; bool sent=false; std::array<uint8_t,32> rose{}; uint8_t roseBytes=0;};
        std::map<uint64_t,Feed> feeds;
        ds::relay::Buffer batch; uint64_t batchSince=0;
        // A linked server's player: link is 1 + the link's index (0: a player of this server), theirs his id there.
        size_t link=0; uint64_t theirs=0,placedAt=0,framedAt=0,fetchAt=0; std::string name;
        bool haveTheirGeneration=false; uint16_t theirGeneration=0;
        // Fights: the one he owns, with its visitors, its latest state and the latest report version of each visitor;
        // and the owner whose fight he visits.
        struct Hosted {bool on=false; ds::broadcast::FightInfo info; uint64_t keptAt=0; std::set<uint64_t> visitors;
            uint32_t version=0; ds::relay::Buffer state; std::map<uint64_t,uint32_t> reports; std::map<uint64_t,uint64_t> offeredAt;};
        Hosted fight; uint64_t visits=0;
        bool takeover=false; size_t fightRoute=0; // local participant's coordinating link (0: this relay)
        std::set<uint32_t> retiredFights; ds::relay::Buffer election; uint64_t electionAt=0;
        std::deque<uint64_t> marks;   // when his bug marks were taken (the last hour)
        std::deque<uint64_t> signals; // when his pings and likes were taken (the last minute)
        bool steered=false; uint64_t steerAt=0;   // when his last STEER was taken
        bool acted=false; uint64_t actAt=0;       // when his last ACT was taken
        bool shotted=false; uint64_t shotAt=0;    // when his last SHOT was taken
        bool sounded=false; uint64_t soundAt=0;   // when his last SOUND was taken
        bool drove=false; uint64_t driveAt=0;     // when his last DRIVE was taken
        uint64_t raceAt=0;            // when his last start together was taken (RaceStart; at most one every RaceEveryMs)
        std::deque<uint64_t> jobs;   // when his job signals were taken (the last minute; their own rate)
        // The convoy he is a member of: the convoy and job his last JobJoin naming one (at the countdown) named, and the
        // group (the id of its first member near him) whose events reach him and his reach them; 0 none, JobLeave ends it.
        uint64_t askedAt=0;               // when his wish to play a job was last told to everyone (RelayConfig::askEveryone)
        uint32_t jobTeam=0,jobDigest=0;uint64_t jobGroup=0;
        uint8_t jobMode=0;                // that convoy's mode as his JobJoin said it (3: a hostile race; 0: unknown)
        std::deque<uint64_t> hostile;     // when his hostile mode signals were taken (the last minute; their own rate)
        std::deque<uint64_t> pokes;       // when his cases-changed signals were taken (the last minute; their own rate)
    };
    // How much of a source a receiver at some distance is sent (squared metres).
    struct Reach {double full2=0,animation2=0;uint32_t intervalMs=0;};
    struct Link {
        RelayLink config; world::presence::Key key; bool configured=false; RelayAddress address;
        uint64_t mine=0,peer=0,candidate=0,salt=0; std::vector<uint64_t> retired; world::presence::Window window;
        uint32_t sequence=0; bool up=false; uint64_t lastHeard=0,nextHello=0,nextLists=0,probeAt=0,reportAt=0;
        std::string peerServer; world::presence::Hello reach;    // the other side's distances
        double rateTokens=LinkReceiveRate; uint64_t rateAt=0;
        // Its clock: the offset (theirs minus ours) of the quickest of the last 16 round trips.
        std::deque<uint64_t> sentT0; uint64_t echo=0,echoAt=0; std::deque<std::pair<double,double>> samples; bool clock=false; double offset=0;
        // Out: where its players are, the players of ours sent to it, its byte budget and the FRAME being filled.
        std::vector<world::presence::Cell> cells; world::presence::Assembly<world::presence::Cell> cellsIn; uint32_t lists=0;
        struct Export {Player::Feed feed; double d=0; uint64_t fetchAt=0; bool listed=false;};
        std::map<uint64_t,Export> exported; bool presentDue=false;
        double tokens=0; uint64_t bucketAt=0; ds::relay::Buffer batch; uint64_t batchSince=0;
        // In: its players held here, by their id there.
        std::map<uint64_t,uint64_t> fightRemote;
        std::map<uint64_t,uint64_t> remote; world::presence::Assembly<world::presence::Present> presentIn;
        RelayLinkStats stats,reported;
    };
    bool allow(Player&,uint64_t now);
    bool rightToken(const std::string&,uint64_t id) const;
    void hello(const RelayAddress&,const ds::broadcast::Hello&,uint64_t now,bool authenticated=false,uint64_t authenticatedId=0);
    // A relay refusal. A nonzero `sealedPlayer` (the authenticated id of a version 4 HELLO) has it sealed through
    // the outbound seam; when that fails nothing is sent, never a plaintext fallback.
    void refuse(const RelayAddress&,uint64_t id,uint32_t sequence,ds::broadcast::Refusal reason,uint64_t sealedPlayer=0);
    // Every response to a player goes here: a sealed slot's datagram is handed to the outbound seam, and a failure
    // drops it; anyone else's goes to the plaintext send sink.
    bool sendPlayer(const Player&,const uint8_t*,size_t);
    bool compatible(const Player&,const Player&) const;
    void receiveBroadcast(const RelayAddress&,Player*,const uint8_t*,size_t,uint64_t now,bool authenticated=false,uint64_t authenticatedId=0);
    bool publish(Player&,const ds::broadcast::Update&,uint64_t now);
    bool interest(Player::Feed&,const ds::broadcast::Update&,double d2,const Reach&,bool teleport,uint64_t now,ds::broadcast::Update& out,ds::relay::Buffer& merged,uint64_t& thinned);
    void state(Player&,const ds::broadcast::StatePost&);
    bool takeState(Player&,size_t kind,uint32_t version,const uint8_t* bytes,size_t size);
    void handOut();
    // Linked servers' presence (relay.cpp, the last part).
    void receiveLink(const RelayAddress&,const uint8_t*,size_t,uint64_t now);
    void linkHello(Link&,size_t index,const RelayAddress&,const world::presence::Header&,const uint8_t*,size_t,uint64_t now);
    void linkPresent(Link&,size_t index,const uint8_t*,size_t,uint64_t now);
    void linkFrame(Link&,const uint8_t*,size_t,uint64_t now);
    void linkShare(Link&,const uint8_t*,size_t,uint64_t now);
    void linkFetch(Link&,const uint8_t*,size_t,uint64_t now);
    void linkSignal(Link&,const uint8_t*,size_t,uint64_t now);
    void linkTick(Link&,size_t index,uint64_t now);
    void linkDown(Link&,const char* why);
    void linkExports(Link&,uint64_t now);
    void linkUpdate(Link&,Link::Export&,const Player&,const ds::broadcast::Update&,bool teleport,uint64_t now);
    void linkSendShare(Link&,const Player&,size_t kind);
    void linkSend(Link&,world::presence::Type,const uint8_t*,size_t,uint64_t receiver=0);
    void linkBatch(Link&,uint64_t now);
    void linkFetchFrom(Link&,Player&,uint64_t now);
    uint64_t localId(Link&,uint64_t theirs) const;
    std::string linkName(const Link&,const uint8_t* blob,size_t size,const std::string& nickname) const;
    std::map<uint64_t,std::pair<size_t,uint64_t>> fightNames_; // names of departed election participants
    // Fights (relay.cpp, "Fights with visitors").
    void fight(Player&,const ds::broadcast::Fight&,uint64_t now);
    void join(Player&,const ds::broadcast::Join&);
    void post(Player&,const ds::broadcast::Post&);
    void offer(Player& owner,uint64_t now);
    bool inReach(const Player& owner,const Player&,double extra) const;
    bool sees(const Player& viewer,const Player& owner) const;
    void endFight(Player& owner,ds::broadcast::FightStatus,const char* why);
    void leaveVisit(Player& visitor,ds::broadcast::FightStatus);
    void fightStatus(const Player& to,uint64_t owner,uint32_t fight,ds::broadcast::FightStatus,size_t visitors);
    void deliver(const Player& to,uint64_t source,uint64_t owner,uint32_t fight,uint32_t version,const uint8_t*,size_t);
    void fightTick(uint64_t now);
    // A fight handed to the nearest eligible visitor (`to`: that visitor only); `stays`: its owner stays in it as a visitor.
    bool handoff(Player&,uint64_t to=0,bool stays=false);
    void yield(Player&,const ds::broadcast::Join&);
    bool fightCompatible(const Player&,const Player&) const;
    void fightSend(const Player&,const ds::relay::Buffer&);
    void fightAnnounce(Player&);
    void linkFightSend(Link&,uint64_t target,ds::relay::Buffer);
    void linkFight(Link&,const uint8_t*,size_t,uint64_t now);
    void mark(Player&,const ds::broadcast::Mark&,uint64_t now);
    void signal(Player&,const ds::broadcast::Signal&,uint64_t now);
    void hostile(Player&,const ds::broadcast::Signal&,uint64_t now);
    void casePoke(Player&,const ds::broadcast::Signal&,uint64_t now);
    void steer(Player&,const ds::broadcast::Steer&,size_t bytes,uint64_t now);
    void act(Player&,const ds::broadcast::Act&,size_t bytes,uint64_t now);
    void shot(Player&,const ds::broadcast::Act&,size_t bytes,uint64_t now);
    void sound(Player&,const ds::broadcast::Act&,size_t bytes,uint64_t now);
    void drive(Player&,const ds::broadcast::Act&,size_t bytes,uint64_t now);
    void fetch(Player&,uint64_t source,uint64_t now);
    void share(Player& to,const Player& from,size_t kind);
    void enqueue(Player&,const ds::broadcast::Update&,uint64_t now);
    void sendBatch(Player&,uint64_t now);
    std::array<double,3> where(const Player& p) const {return p.haveAt?p.at:p.position;}
    void remove(uint64_t id,const char* why);
    void restartStream(Player&);
    void event(Player& to,bool enter,const Player& who);
    void flush(Player&);
    void place(Player&);
    void select(Player&);
    void note(const std::string& s) const {if(log)log(s);}
    std::function<void(const RelayAddress&,const uint8_t*,size_t,uint64_t)> sealedReceiver_;
    std::function<bool(uint64_t,const RelayAddress&,const uint8_t*,size_t)> sealedSender_;
    RelayConfig config_;Timers timers_;Send send_;RelayStats stats_;uint32_t streams_=0;
    std::vector<std::pair<uint64_t,uint64_t>> entered_;   // (to, from) pairs that came near in this HELLO: states to hand out
    // HELLOs from addresses no player has: each is checked against the server's tokens (the world's lock), so they are
    // bounded before that, per IPv4 address and in all (a spoofed flood cannot hold the lock the HTTP side needs).
    struct HelloBucket {double tokens=0;uint64_t at=0;};
    static constexpr double HelloRate=4,HelloBurst=8,HellosRate=200,HellosBurst=400;static constexpr size_t HelloAddresses=4096;
    std::map<uint32_t,HelloBucket> helloBuckets_;HelloBucket hellos_{HellosBurst,0};
    bool helloAllowed(uint32_t ip,uint64_t now);
    std::map<uint64_t,Player> players_;std::map<RelayAddress,uint64_t> byAddress_;ds::relay::Buffer out_;
    std::vector<std::string> onlineSaid_;bool onlineTold_=false;
    std::vector<Link> links_;size_t remotes_=0;uint64_t now_=0;   // the latest time given (receive, tick)
};
}
