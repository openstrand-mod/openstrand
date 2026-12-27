#pragma once
// The mod's side of the case ledger (docs/design/case-ledger.md, phase 2): the game-free convergence core.
// The server's ledger is the only truth about a shared case; this core compares the game's cargo records with the
// ledger every tick and says what to ask the server (Request) and what to do in the game (Action). It makes no game
// call and no network call: the game thread feeds it the records and the server's answers, and carries out its output.
//
// What it does: parses the ledger's answers and builds the bodies of every operation (make, fix, reserve, release, take,
// put, give, deliver, lose, gone, life, hello); keeps the map local record (slot handle +18) <-> case id; reserves a
// case when the porter comes within 4 m; reports a pick-up at once (not after a walk) except while the cargo menu stages
// items; takes the loser's copy away on a 409 and says who has the case; shows the ledger's cases in this game (the
// convergence table); never reports back what it made itself; and sends `hello` after the start and after a load, with
// nothing else reported until the answer is applied.
#include "cargo.h"
#include "orders.h"
#include "worldcargo.h"
#include "../common/json.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::caseledger {

// ---- the ledger's answers ------------------------------------------------------------------------------------------
struct Case {
    std::string id, where, holder, holderName, carrier, owner, lease;   // where: ground, porter, vehicle, cart, shelf, delivered, lost, gone; holderName: the server's name for the holder (shown to players)
    std::string custodian;   // mule, post: the account whose game reported the MULE (it alone follows and lands the case; empty: nobody now)
    uint32_t hash=0, item=0; float life[2]{}, amount=0;
    std::array<double,3> at{}; double yaw=0; int64_t area=0; uint64_t mission=0;
    int64_t until=0, changed=0, delivered=0;
    int unit=-1; uint8_t flags=0, type=0; std::string by;   // a story unit (id u<mission>.<unit>): its tag, who delivered it and when
    uint32_t job=0;          // a job's own crate: the run it belongs to (jobs::Runner::team); only the games in that run show it
    uint32_t crate=0;        // which of the job's crates it is, from 1 (0: not said)
};
// The read feed (GET /coop/cases): the cases changed since the last version, and the ids that left it.
struct MuleRound {std::string uuid;uint32_t next=0;uint64_t waitMs=0;uint32_t item=0;float amount=0;};
struct Feed { bool read=false, on=true, full=false, more=false; std::string version, me; uint64_t waitMs=3000;   // me: the caller's own account (the server says it in every read)
              bool worldOn=true, worldSetKnown=false; std::set<std::string> worldSet, retired;
              std::vector<Case> cases; std::vector<std::string> removed; std::vector<MuleRound> mules;
              bool runSaid=false; uint32_t run=0; std::set<uint32_t> made;   // the run of a job the read named, and which of its crates have been made (the lost ones too)
              uint64_t turn=0; };                                            // the courier's: which run of this game's that was (Tick::turn), as the same job started again has the same number
Feed parseFeed(const std::string& body);
// Case-operation POSTs: 200 with the case after the operation, 409 {"code":"moved"} with the case as it is.
// Fix replies carry round metadata in `mule` instead of a case; Core::reply applies them separately.
struct Reply { int status=0; bool ok=false; std::string code; bool hasCase=false; Case c; bool existing=false; };   // existing: a make that found its case already there
Reply parseReply(int status,const std::string& body);
// The answer to hello: per held item (its index in the request) keep, remove or adopt.
struct HelloAnswer { int index=-1; std::string action; bool hasCase=false; Case c; bool become=false; float life[2]{}, amount=0; };   // become: the copy's thing is his own with this wear and amount
// The question a first hello of a joiner is answered with (joiner_cargo `ask`): how many items are the host's copy, how many each choice would
// put aside, and how many seconds the question stays open. `decided`: another game of the account answered already (what was chosen).
struct JoinerQuestion { bool asked=false; unsigned have=0, order=0, merge=0; int64_t seconds=0; };
// What the server did with the player's own things after a start from somebody else's save (world/cases.h ownTake): state done, known (done
// before), undone or full (not possible there); the cases it made again for him, with the place on his body each had.
// `places`: where on his body the cases he has already belong; kept: what stays with him, stored: what stays in his lockers.
struct OwnReply { std::string state; unsigned kept=0, stored=0, waiting=0; std::vector<std::pair<Case,uint8_t>> given; std::map<std::string,uint8_t> places; std::vector<std::string> ended; };   // ended: what an undone take had made
// A case of the ledger that a save holds, with the player or lying in his world: which record it is (the handle survives a save and a load), where it
// was, and the case, in the ledger with the name `book` (docs/design/case-ledger.md, "What a save holds").
struct Saved { std::string book, id; uint64_t slot=0; uint32_t hash=0; std::array<double,3> at{}; int64_t area=0; };
constexpr size_t SavedMax=1000;                         // the most one save's list has (world/groupstory_format.h GearItems)
constexpr size_t EndedMax=1000;                         // cases he ended himself that are remembered: the oldest go beyond this
constexpr double LyingNear=30;                          // a thing on the ground may have rolled since it was seen last; the same record farther off is another thing
struct LyingAnswer { int index=-1; bool remove=false, hasCase=false; Case c; };
json::Value savedDocument(const std::vector<Saved>&);   // the list as it is kept beside the save, and back: what cannot be read is left out
std::vector<Saved> savedFrom(const json::Value& list);
std::string endedDocument(const std::vector<std::string>&);std::vector<std::string> endedFrom(const std::string& text);
struct HelloReply { std::string book; std::vector<LyingAnswer> lying; OwnReply own; bool ok=false, first=false; std::vector<HelloAnswer> answers; std::string batch, decided; unsigned aside=0; JoinerQuestion question; };
HelloReply parseHello(int status,const std::string& body);

// ---- the requests ---------------------------------------------------------------------------------------------------
enum class Op { Hello, Make, Reserve, Release, Take, Put, Give, Deliver, Lose, Gone, Life, Fix, Confirm, Restore, Aside };   // Confirm: the game deleted the items of a put-aside batch (id); Restore: give the stashed items back (id: one batch, items: some of it); Aside: what he fetched waits again (ids)
struct Held { uint32_t hash=0; float life[2]{}, amount=0; std::string tag, where="porter", carrier; bool gear=false; std::string was, book; bool ended=false; };   // amount: the record's amount (0: the item's default); gear: worn or carried equipment (a weapon, a PCC, a ladder, an anchor); was: the case it was, in the ledger `book`, when this save was written, ended: he ended that one himself since
constexpr size_t HelloMax=200;   // the most items one hello may name (the server's PerPlayer, world/cases.h)
constexpr size_t OwnMax=1000;    // ... and one that names the player's own things as well (its OwnMax)
// A thing of the player's own, carried or stored: what the gear record of a save holds (docs/design/group-story-save.md). where and carrier as in
// Held; slot: the place on his body (EDSBaggage2SlotType), 0 for a stored one.
struct OwnItem { uint32_t hash=0; float life[2]{}, amount=0; std::string where="porter", carrier, id; uint8_t slot=0; };   // id: the case of the ledger it is, "" when it is none
// What this start has to settle with the server: the takes undone, and the take it plays from. `fresh`: the save is still as it was taken.
// `apart`: the ledger's cases were told apart and are not among the items (false: a record of a game without a server).
struct OwnThings { std::vector<std::string> undo; std::string batch, choice="own"; bool fresh=false, apart=true; std::vector<OwnItem> items; bool any() const {return !undo.empty()||!batch.empty();} };
json::Value itemsDocument(const std::vector<OwnItem>&);
std::vector<OwnItem> itemsFrom(const json::Value&);   // what cannot be read is left out
std::vector<OwnItem> thingsOf(const std::vector<cargo::Record>&);   // what is his in a game without a ledger: no story cargo, nothing the world placed; a shared case he had is not told apart
struct LifeOf { std::string id; float life[2]{}, amount=0; };
// One message to the server. `tag` is the core's number for it: the answer comes back with it (Core::reply).
struct Request {
    uint64_t tag=0; Op op=Op::Take; std::string id;
    std::string fromWhere, fromHolder;                  // what the caller believes the case's state is (the `from` check)
    uint64_t ref=0;                                     // make: the caller's number, idempotent
    int unit=-1; uint8_t flags=0, type=0;               // make of a story unit (id u<mission>.<unit>, idempotent by id: no ref)
    uint32_t hash=0, item=0; float life[2]{}, amount=0; uint64_t mission=0;
    std::string where;                                  // make, put: the state it goes to (ground, porter, vehicle, cart, shelf)
    std::array<double,3> at{}; double yaw=0; int64_t area=0; std::string carrier;
    std::string to, dest;                               // give
    std::string toRelay;                                // give: the receiver as the games know him (relay id, 16 hex digits) when his account is not known; the server resolves it
    std::vector<LifeOf> lives; std::vector<Held> held;  // life batch; hello
    std::string prefer, answer;                         // hello: the player's standing joiner_cargo answer; the player's answer to the question (host, order, merge, timeout)
    uint32_t job=0;                                     // make: a job's own crate, of this run; hello: the run he is in (0: none)
    uint32_t crate=0; int64_t start=0;                  // make: which of the job's crates it is; make, hello: when this player began that run (0: somebody else did)
    struct Lies { Saved is; bool ended=false; };
    std::vector<Lies> lying;                            // hello: the copies that lie in this save; ended: he ended that case himself
    std::shared_ptr<const OwnThings> own;               // hello: the player's own things (null: nothing to settle)
    std::vector<int64_t> items; std::vector<std::string> ids;   // restore, aside
    std::string origin, generation;                     // hello: "host-save" and the id of the host save this game was started from (the launcher says it), else empty
};
std::string body(const Request&);                       // the JSON the server takes
const char* opName(Op);
// What a request asks, for the log: where the case was believed to be, where it goes and where, e.g. `ground -> mule 0123.. at 1,2,3`.
std::string describe(const Request&);
// The log line of the server's answer to one request: op, id, what was asked (describe), the porter's place when it was sent, the
// status, the refusal code and, for a refusal, the server's whole body (never cut: the case in it says why).
std::string answerLine(const std::string& op,const std::string& id,const std::string& asked,int status,const std::string& body);
// The ledger id of generated lost cargo: "g" + the generator's UniqueId + "." + its seed (decimal both), "" for a record no generator made.
std::string generatedId(uint32_t generator,uint32_t round);

// ---- the game side --------------------------------------------------------------------------------------------------
// Done by the game thread's wrappers (double.cpp's nativeCargo*): the core never touches the game.
struct Action {
    enum Kind { Create,        // CreateBaggage(hash, place) on the ground (atFeet: at the porter's feet instead of the place)
                AddToPorter,   // CreateAndAddBaggageToPlayer(hash); on failure call Core::addFailed(id)
                Delete,        // DeleteBaggage(index)
                Move,          // put the record `index` at `at`
                SetLife,       // write the case's condition into the record `index` (only when Config.setLife)
                SetAmount,     // initialise +100 once a Create/AddToPorter record has been matched
                Veto,          // `on`: make the record `index` not take-able (true) or take-able again (false)
                Tag,          // write a map case origin GUID; retry until readback agrees
                ReplaceMule,  // replace an untouched carried MULE roll through the game-thread interface (native stub)
                Arrive,        // story unit: make this game's arrived copy at the destination `at` (never reported to the ledger)
                IntoPost } kind=Create;   // put the record `index` (slot) into the holder `post` (worldpost::holder: a MULE post, a locker, a place on Sam) with the game's own calls   // story unit: make this game's arrived copy at the destination `at` (never reported to the ledger)
    std::string id; uint32_t hash=0, item=0; std::array<double,3> at{}; double yaw=0; int64_t area=0;
    std::array<double,3> goal{};   // Arrive: the destination itself, for a place on the floor around it (groundz::layPlaces); `at` where the floor is not known
    std::string post;   // Create of a case in a MULE post: its carrier text (post-CONSTRUCTION-SLOT), empty otherwise
    uint32_t index=0,carrierId=0; uint64_t slot=0; float life[2]{}, amount=0; bool on=false, atFeet=false;
    // Create/Arrive of a story unit (unit >= 0): the order's own tag, for the maker that fills the creation record. Delete: the order the record's cargo belongs to (0 when it is no order's), for the order guard (orderstrip.h).
    uint64_t mission=0; int unit=-1; uint8_t type=0, flags=0;
    // Create/AddToPorter: write amount to record +100 after creation; 0 keeps the item's default.
};
// notices are shown to the player; log is for the mod log only (what the core decided and why it did not act: nothing in it changes behaviour).
struct Output { std::vector<Request> requests; std::vector<Action> actions; std::vector<std::string> notices; std::vector<std::string> log; };

enum class Menu { Unknown, Closed, Open };

struct Config {
    bool setLife=true;                  // H3: condition can be written in place; the holder's game remains its source
    // Metres and milliseconds.
    // No reservation on approach (reserveNear false): a Sam standing beside a crate must never keep it from another who walks
    // up to take it (live wulw9d), and the game's own E gives no earlier sign than the crate reaching his back (live wulw12b:
    // its pick-up handler's committed record is never seen set). The take is the claim: sent the frame the crate lands on
    // his back, told to the others by the relay's poke, and the server's take decides two in the same moment (the loser's
    // copy leaves his back and he is told). reserveNear brings back the old rule (within reserveRange, released beyond
    // releaseRange): kept for tests of leases.
    bool reserveNear=false;
    double menuPlaceDelta=0.25;   // a menu drop that lies farther than this from the place said for it is said again
    double reserveRange=2, releaseRange=3, lifeRange=4, moveRange=1, matchRange=0.5, createRange=400, vanishRange=15, nearRange=15,
           dropRange=40, awayRange=3, stagedMove=0.5, still=0.05, lifeDelta=0.01,
           arriveRange=60, arriveNear=4,      // story units: the arrived copy is made within 60 m of the destination, and counted within 4 m
           takeStagedRange=8,                  // a staged hand-in lying this close is taken back so it can be delivered
           vetoRange=15;   // the game's veto bit is also its removal mark: kept only near the porter (research H4b)
    uint64_t reserveRenewMs=4000, leaseTrustMs=11000, moveEveryMs=5000, createCooldownMs=10000, expectForMs=10000, unitVanishMs=6000,
             menuDownMs=500,                  // a case the porter put on the cargo menu's ground this long is set down: the menu need not close
             settleMs=1000, carryWaitMs=5000, heldMemoryMs=30000, lifeEveryMs=5000, retryMs=3000, deadResendMs=3000;
    // A stolen case on a MULE (or the MULEs' truck) this long, with no porter within homeClear of the MULE, is taken home by the game that
    // runs the MULE to the MULE post nearest the case's place on the server (where the MULE was last reported) within homeRange: the
    // server takes a home within 250 m of that place (world/cases.h PostReach). The game's own MULE may fight on, drive its truck's
    // round for ever, or never have had it (the camp changed hands). Two minutes after the lab's slowest delivery seen (124 s). A MULE
    // nobody claimed runs in every game near it: a game whose record of it is on that MULE (or its truck) goes first; another waits
    // twice as long (two games sending it to two posts: one is refused).
    // On the MULEs' truck the case is taken off at the truck: no porter within truckClear of it (the server's reach for a vehicle).
    uint64_t homeAfterMs=240000; double homeRange=240, homeClear=40, truckClear=15;
    // A MULE that gathers a ground case runs in every game whose porter is near enough to have it running (a far game may not know
    // the near game's claim): only the game whose porter is nearest the case reports the theft, at once when it runs the MULE, else
    // when the server still says `ground` this long after its own MULE took it (a camp that changed hands). A farther game never
    // does (live mf1, mf4: the far game's MULE took its copy, 205 m away, and the crate vanished in front of the near porter).
    uint64_t theftWaitMs=120000;
    // A job's crate whose MULE is gone from the game that ran it (its group was beaten in another game and taken away here, crate and
    // all) lies down where the server last had it, this long after: the run needs it (Core::strays).
    uint64_t strayAfterMs=5000;
    uint64_t homeRetryMs=60000;     // a refused home (another game took it there, or the server found this game too far) is asked again this late
    uint64_t intoPostWaitMs=5000;   // a record taken home that is not in the post this long after IntoPost goes (the copy at the post follows)
    uint64_t intoBodyWaitMs=1000;   // a thing of his not in its place on his body this long after IntoPost: the game has no room there
    double postSettle=5;            // a copy made where a MULE post stands may fall off its shelf: recognised this far from where it was made
    uint64_t lockerWaitMs=20000;    // a thing of his locker that no record shows this long after the ledger was matched is not in this save: made again
    unsigned makesPerTick=8, lifeWritesMax=3;   // lifeWritesMax: writes of a ground copy's condition that did not stick before it is left alone
    // Shared map-placed and generated lost cargo (docs/design/world-cargo.md): a nonzero Record.origin names w<GUID>; a record that a lost-cargo generator made
    // (Record.generator, Record.round) is the case `g<generator>.<round>`. Untouched it is never sent; the first game whose
    // porter takes it makes the case, and every other game deletes its copy of that round and keeps it deleted while the case
    // stands. Untouched carried MULE rolls are fixed by their authority before a take, separately from the case claim.
    // false (`share_world_cargo`: false) leaves each game its own, as before.
    bool worldCargo=true;
    // The first make ref of this game process. The server keeps (player, ref) for good, so every run needs its own range:
    // a run that started again at 1 had its first new crate answered with that player's old case (live 2026-12-03).
    uint64_t refBase=1;
    // Joiner cargo (docs/design/joiner-cargo.md): the launcher says when this start loads the host's save as taken (`origin`
    // "host-save") and which host save that was (`generation`); the hello carries both. Empty: this game's save is its own.
    std::string origin, generation;
    std::string restoreKey;     // the name of the key that gives back what waits for him ("" when there is none)
    std::string prefer="ask";   // the player's standing answer to the joiner question (joiner_cargo): ask, host, order or merge
};

// An order of this game's own story that has a row under way here (the runtime reads it from the mission system): the units
// whose rows are delivered here, and where the order is handed in (game axes as the records, none when unknown).
// own: units that are no case of the order (orders::Unit::extra), but a thing of this game's own story: the hidden bomb of
// order 38, which every player finds in the locker and gets rid of. Shared like a case, the first one to pick up theirs
// would take everybody else's away.
struct Mission { std::set<uint8_t> delivered,own; bool hasDestination=false; std::array<double,3> destination{}; };
// Recheck from a fresh game snapshot immediately before materializing an arrived story case.
bool arrivalOrderUnderWay(const std::vector<orders::Order>& current,uint64_t mission);

struct Tick {
    std::vector<cargo::Record> records;
    std::map<uint64_t,Mission> missions;   // a game without the order neither makes nor removes copies of its units
    std::set<uint64_t> completed;          // orders this game completed: a unit still on this porter was handed in with it
    std::array<double,3> porter{}; bool porterKnown=true; int64_t area=0;
    Menu menu=Menu::Unknown;            // the cargo menu: open, closed, or not known (then the 0.5 m walk rule)
    std::string account;                // me
    uint64_t world=0;                   // the porter entity: a new one is another world (a load, a Game Over); 0 not known
    uint64_t loads=0;                   // loading screens the game has shown (ui flags): a change is a load, even of the same save
    uint64_t now=0;                     // ms
    // A stolen case its MULE keeps too long is taken home to the camp's post by the game that runs that MULE (Core::home):
    struct MuleAt { std::string uuid; std::array<double,3> at{}; bool claimed=false; };   // claimed: one game runs it for the group (else every game near runs its own)
    struct PostAt { std::string carrier; std::array<double,3> at{}; };   // carrier: post-CONSTRUCTION-SLOT, the slot a MULE delivers into
    std::vector<MuleAt> mules;          // the MULEs this game runs (world MULE authority), where they are
    std::vector<PostAt> posts;          // the MULE posts standing in this game
    std::vector<PostAt> lockers;        // the facilities' private lockers (term-CONSTRUCTION-19), asked for by needsLockers()
    std::vector<std::array<double,3>> others;   // the other players' porters in this game, where known
    uint32_t run=0;                     // the run of a job he is in now (0: none): its crates are shown here, no other run's
    int64_t start=0; uint64_t turn=0;   // when he began it (unix ms; 0: somebody else did); which run of this game's it is
    std::map<uint64_t,uint32_t> crates; // the records that are that run's own crates, made by this game for everyone in it, and the number of each
    std::set<uint32_t> coming;          // the crates this game has asked its game for, which no record shows yet
};

class Core {
public:
#ifndef MUTANT_CASELEDGER_REF_PER_PROCESS
    explicit Core(Config c=Config{}):cfg_(c),nextRef_(c.refBase?c.refBase:1){}
#else
    explicit Core(Config c=Config{}):cfg_(c){}
#endif
    // One call per game tick; returns everything that is due, including what the answers and feeds since the last tick
    // asked for.
    Output tick(const Tick&);
    // Instead of tick() while the game's cargo menu is up (a game event: nothing is done to the game then): only what the porter set
    // down in the menu is said. The answer holds requests, never an action.
    Output menuTick(const std::vector<cargo::Record>&,uint64_t now);
    // Instead of tick() while a game event runs that is not a menu: a hand-in's scenes, up to ten minutes with the private room after them.
    // Only that this porter's cases of an order completed here are delivered is said, so the friends beside him can hand in too. No action.
    Output sceneTick(const std::set<uint64_t>& completed,uint64_t now);
    // The server answered request `tag` (status 0: no answer).
    void reply(uint64_t tag,int status,const std::string& body,uint64_t now);
    void feed(const Feed&,uint64_t now);
    void feed(int status,const std::string& body,uint64_t now);
    // AddToPorter could not be done (full load): the case is made on the ground at the porter's feet and put there.
    void addFailed(const std::string& caseId,uint64_t now);
    // A carried record that vanishes is reported as `gone` (used up: materials spent on a build, a case broken). The
    // wrapper says first (before the tick that sees it vanish) when the game delivered it (`deliver`) or made it its own
    // lost cargo (`lose`: death, voidout; research H6), so the others are shown lost cargo only when the game made some.
    void delivered(uint64_t slot);
    void lost(uint64_t slot);
    // The giver's game, after the taker's game asked for the case: the `give` request for the case this record is.
    std::optional<Request> give(uint64_t slot,const std::string& to,const std::string& dest,uint64_t now);
    // What the core knows.
    std::string caseOf(uint64_t slot) const;                  // "" when the record is not a case
    std::optional<Case> find(const std::string& id) const;
    // The story units (mission, unit) the ledger says another porter delivered, for the
    // early finish (earlyfinish.h), which counts such a unit as not missing.
    std::set<std::pair<uint64_t,int>> deliveredByOthers() const;
    std::vector<Case> units() const {std::vector<Case> out;for(auto& [id,e]:cases_)if(e.c.unit>=0&&e.c.mission)out.push_back(e.c);return out;}   // the story units known here
    // The units of an order this player has with him, on his back or in his vehicle: his copies of what a friend handed in, too.
    std::set<int> withPorter(uint64_t mission) const {std::set<int> out;for(auto& [slot,l]:locals_)if(!l.dead&&l.story&&l.mission==mission&&l.unit>=0&&l.where!=cargo::InWorld)out.insert(l.unit);return out;}
    bool helloPending() const {return helloPending_;}
    // Asks the server to give the player's stashed items back (joiner cargo): sent at the next tick; the items come as cases on their back.
    void restore(){restoreWanted_=true;}
    // The same from the group's menu (groupmenu.h), and putting back: one batch or some of its things, or the cases that wait again. What became of
    // it is told once by takeTold(), not by a notice: the menu says it.
    struct Asked { uint64_t id=0; bool aside=false; std::string batch; std::vector<int64_t> items; std::vector<std::string> ids; };
    struct Told { uint64_t id=0; int status=0; std::string code; uint64_t moved=0; };   // status 0: no answer
    void ask(Asked a){asked_.push_back(std::move(a));}
    std::vector<Told> takeTold(){return std::exchange(answered_,{});}
    // What he has with him, in his vehicle and in his private lockers, order cargo too. Ground: a case of one of `orders` (those under way in
    // this game) that lies in this world and that the ledger does not know: an order with a single case, or a case nobody has carried. Only this game
    // can say where it is; `id` is the one the ledger has or would have for it.
    struct Mine { enum Is : uint8_t { With, Vehicle, Locker, Ground } is=With; uint32_t hash=0; float amount=0; std::string id, carrier; uint64_t mission=0; std::array<double,3> at{}; };
    std::vector<Mine> mine(const std::set<uint64_t>& orders={}) const;
    // The cases this world holds now, to be kept beside a save as the game writes it, and the ones the save held that is loaded next.
    std::vector<Saved> holds() const;
    void saved(std::vector<Saved> list){saves({std::move(list)});}
    // What each save he could load holds, the newest first. The game does not say which one it loaded: at each hello that is the one whose cases are
    // in the world he plays in now, the newest of those that fit as well.
    void saves(std::vector<std::vector<Saved>> newestFirst){saves_=std::move(newestFirst);}
    // The cases he ended himself (used up, handed in, lost), as `book:id`: a save of before has them again, and they are his in it as after any load.
    void ended(std::vector<std::string> before){ended_=std::move(before);}
    const std::vector<std::string>& ended() const {return ended_;}
    uint64_t endedVersion() const {return endedVersion_;}
    // The question of a joiner's first hello (joiner_cargo `ask`): open from the server's question to the answer or the end of its time. The
    // copy's items are reported to the ledger by nothing while it is open. `deadline` is in the tick's clock (ms).
    struct Question { bool active=false; unsigned have=0, order=0, merge=0; uint64_t deadline=0, id=0; };
    const Question& question() const {return question_;}
    // The player's own things: what this start has to settle (before the first hello), what the server has settled of it (empty until then), and
    // what is his now, for the record of a save. Things the ledger has as cases are not among them: it keeps those itself.
    void own(OwnThings);
    void ownPlayedOn();                                        // this game saved: the save is no longer as it was taken
    const std::string& ownState() const {return ownState_;}
    std::vector<OwnItem> things() const;
    bool needsLockers() const;
    // The player's answer: host (keep the copy), order, merge, or timeout (nobody could be asked). Sent at the next tick; the hello it rides
    // on is answered by the server's action. A repeated answer is ignored once one is on its way.
    void answer(const std::string& choice){if(question_.active&&answerWanted_.empty())answerWanted_=choice;}
    bool mirror(uint64_t slot) const;
    size_t mapped() const;
    // The crates of the run he is in, by their number, as the ledger has them: lying somewhere, with him (on his back, his vehicle, his
    // cart, in his locker), with somebody else, with a MULE, or gone for good. One not listed has not been made yet; `slot`: its record here.
    struct CrateNow { enum Is : uint8_t { Lies, Mine, Others, Mule, Gone } is=Lies; std::array<double,3> at{}; uint64_t slot=0; std::string id; float contents=0; };   // contents: the condition of what is in it (Case::life[1])
    std::map<uint32_t,CrateNow> crates() const;
    bool sharing() const {return on_;}   // false: the server says cargo is not shared there
    bool runKnown() const {return run_&&madeRun_==run_&&madeTurn_==turn_&&!caseSnapshotPending_;}   // the server has said which crates of this run have been made
    const Config& config() const {return cfg_;}
private:
    struct Local {
        uint32_t index=0, hash=0, item=0; uint8_t where=0, kind=0; std::array<double,3> position{}, carriedAt{}, stagedPorter{};
        uint64_t mission=0; float life[2]{}, amount=0; uint8_t carrier=0, body=0; std::string storage;   // body: the place on Sam (EDSBaggage2SlotType)
        int unit=-1; bool story=false, arrived=false; uint8_t type=0, flags=0;   // story: a unit of an order under way in this game
        std::string mule;bool muleAuthority=false,fixPending=false;uint32_t carrierId=0;uint64_t fixRetryAt=0,fixReplaceAt=0;
        std::string genId;                               // w<GUID>, g<generator>.<round> or m<MULE>.<round>: the record is world cargo (named at first sight, kept when the game unlinks it on pick-up)
        bool world=false;                                // the game placed it in the world (a map item's GUID or a generator's history), whatever share_world_cargo says: never a porter's make
        std::string id;                                  // the case it is ("" when none)
        bool mirror=false, fresh=false, announced=false, putDown=false, dead=false, vetoed=false, delivered=false, lost=false;
        unsigned lifeWrites=0;                           // writes of the ledger's condition into this ground copy since it last equalled it
        bool lifeSynced=false;                           // this copy's condition was the ledger's once (or it was carried): a lower value is wear, not a stale default
        uint64_t menuDownAt=0;                           // when the cargo menu took it off the porter (or his storage) onto its Ground carrier: set down, though the menu is open (0: not)
        bool menuPut=false;                              // said set down at the porter's place while the menu had it: the true place follows once it lies
        uint64_t since=0;                                // when this game first saw the record
        double stagedPath=0; uint64_t stillSince=0, heldAt=0, downAt=0, deadAt=0, retryAt=0, makeRef=0;
        uint32_t vetoIndex=0;
        bool homed=false;                                // its case was taken home to a post: this record on the MULE goes in the post (or goes) once the server says so
        uint64_t intoPostAt=0;                           // when IntoPost was asked for this record (0: not yet)
        bool forLocker=false;                            // made to lie in his locker: goes in with IntoPost
        uint8_t forBody=0;                               // made at his feet for this place on his body (EDSBaggage2SlotType): goes there with IntoPost
        bool posted=false;                               // this game has had it in a MULE post (a MULE that takes it out again is reported)
        bool muleTruck=false;                            // on a vehicle it went onto straight from a MULE (the MULEs' truck, rob_truck_baggage): still the MULE's
        uint64_t muleAt=0;                               // when it went onto a MULE (0 while it is on neither a MULE nor its truck)
    };
    struct Entry {
        Case c; uint64_t slot=0, leaseSeen=0, opTag=0, reserveTag=0, createdAt=0, movedAt=0, retryAt=0, lifeAt=0, reservedAt=0, vanishedAt=0, arriveAt=0;
        bool seen=false;                                 // this world has had a record of it since the last load
        bool again=false;                                // the server has just made it again for him: no wait to see whether this save has it
        uint64_t givenAt=0;                              // when the server gave it to him (fetched, made again): nothing he had before is it
        uint8_t body=0;                                  // the place on his body it goes to when its record is made (0: given to him as cargo, or left where it is made)
        unsigned takeRefused=0;                          // takes of this case the server refused in a row (spaced out the more there are; see reply)
        uint64_t muleSince=0;                            // when this game first read it `mule` (0 when it is not)
        uint64_t homeAt=0;                               // home not asked again before this
        uint64_t strayAt=0;                              // a job's crate whose MULE is no longer in this game: since when (0: it is there)
        bool reserved=false;
    };
    struct Expect { std::string id; uint32_t hash=0; bool carried=false; std::array<double,3> at{}; uint64_t issued=0; float amount=0; bool post=false; };
    struct Pending { Op op=Op::Take; std::string id; uint64_t slot=0; std::vector<uint64_t> held, lying; std::set<uint64_t> copy; std::string answer; Asked asked={}; };   // copy: the hello's untagged items (the host's cargo copy); answer: the joiner answer this hello carries
    struct Round {uint32_t next=0;uint64_t opens=0;uint32_t item=0;float amount=0;};
    std::map<std::string,Round> muleRounds_;std::map<std::string,uint64_t> fixDone_;std::set<std::string> fixSkipped_,fixAgain_;   // fix replacement: round -> the record replaced; MULEs and rounds already noted
    bool muleFeedKnown_=false;
    Question question_;std::set<uint64_t> askSlots_;std::string answerWanted_,answerSent_;bool answerInFlight_=false;uint64_t answerAt_=0,askCount_=0;
    std::string confirmBatch_;std::vector<Asked> asked_;std::vector<Told> answered_;bool confirmSent_=false,restoreWanted_=false;uint64_t confirmAt_=0;   // joiner cargo: the put-aside batch whose deletion the server is told of (resent until it answers)
    std::vector<std::vector<Saved>> saves_;std::vector<Saved> saved_;std::string book_;std::vector<std::string> ended_;uint64_t endedVersion_=0;
    void pickSaved(const std::vector<cargo::Record>&);  // saves_ -> saved_: the save that was loaded
    const Saved* savedAs(const cargo::Record&) const;   // the case this record was when the save was written (nullptr: none, or not known)
    bool endedHere(const Saved&) const;
    void end(const std::string& id);
    std::string worldId(const cargo::Record&) const;
    Config cfg_;
    std::set<std::string> blocked_,worldSnapshot_,caseSnapshot_;bool worldOn_=true,worldSnapshotPending_=false,caseSnapshotPending_=false;
    std::map<uint64_t,Local> locals_; std::map<std::string,Entry> cases_; std::vector<Expect> expects_;
    std::map<uint64_t,Pending> pending_; uint64_t nextTag_=1, nextRef_=1;
    Output out_; uint64_t now_=0; std::string me_; std::array<double,3> porter_{}; bool porterKnown_=false; int64_t area_=0;
    std::shared_ptr<const OwnThings> own_; std::string ownState_; std::map<std::string,uint8_t> places_; std::set<std::string> undone_; uint64_t helloDoneAt_=0;   // undone_: cases of undone takes, never looked at again
    std::vector<Tick::PostAt> lockers_;
    bool intoLocker(uint64_t slot,Local&,const Case&);
    bool intoBody(uint64_t slot,Local&,const Case&);
    const Tick::PostAt* lockerFor(const Case&) const;
    std::vector<Tick::MuleAt> mulesRun_; std::vector<Tick::PostAt> posts_; std::vector<std::array<double,3>> others_;
    uint32_t run_=0,madeRun_=0; int64_t start_=0; uint64_t turn_=0,madeTurn_=0; std::map<uint64_t,uint32_t> crates_; std::set<uint32_t> coming_,made_;
    uint32_t crateOf(uint64_t slot) const {const auto i=crates_.find(slot);return i==crates_.end()?0:i->second;}
    const Entry* crateCase(uint32_t number) const;
    bool isThat(const Local&,const Case&) const;
    void crateMake(Request&,uint64_t slot) const;
#ifndef MUTANT_CASELEDGER_RUN_ANYONES
    bool otherRun(const Case& c) const {return c.job&&c.job!=run_;}   // of a run he is not in, or not any more
#else
    bool otherRun(const Case&) const {return false;}
#endif
    void home(); void strays();
    bool menuDown(const Local&) const;
    bool sayMenuDown(uint64_t slot,Local&);
    Menu menu_=Menu::Unknown; bool primed_=false, helloPending_=false, helloSent_=false, on_=true; uint64_t helloAt_=0;
    std::vector<uint64_t> prevSlots_; uint64_t world_=0,loads_=0;
    std::map<uint64_t,Mission> missions_; std::set<uint64_t> told_, completed_; std::set<std::string> logTold_;   // logTold_: a log line said once (a reason for a skipped arrival)
    // helpers
    uint64_t send(Request,Pending);
    void applyCase(const Case&);
    void unmap(Local&);
    void vanished(uint64_t slot,Local&);
    void deleteLocal(uint64_t slot,Local&);
    void map(uint64_t slot,Local&,const std::string& id,bool mirror);
    void loaded(const std::vector<cargo::Record>&);
    void sendHello(const std::vector<cargo::Record>&,const std::string& answer=std::string());
    void applyHello(const Pending&,const HelloReply&);
    void giveRefused(int status,const std::string& text);
    bool claimExpect(uint64_t slot,Local&,const cargo::Record&);
    void matchLedger(uint64_t slot,Local&);
    void matchUnit(uint64_t slot,Local&);
    bool storyCase(const cargo::Record&) const;   // a case of an order under way here
    void matchGenerated(uint64_t slot,Local&);
    static std::string generatedId(const cargo::Record&);
    void storyUnits();
    bool rowDelivered(uint64_t mission,int unit) const;
    bool rowDelivered(const Local& l) const {return l.story&&rowDelivered(l.mission,l.unit);}
    static std::string unitId(uint64_t mission,int unit);
    void convergeLocal(uint64_t slot,Local&);
    void convergeCases();
    void lifeBatch();
    bool leaseOther(const Entry&) const;
    Request base(Op,const Entry&) const;
};
}
