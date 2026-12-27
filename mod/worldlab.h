#pragma once
// Lab readers for the shared world cargo design's first live session (docs/design/world-cargo.md, "Live checks"): what
// the cargo records, the lost-cargo generators and the mission system hold, read without changing anything, and one
// guarded write for the creation veto's check. Build 13300582, addresses are RVAs. Nothing here is a feature and nothing
// runs unless a lab command asks. The parse, the reads and the log lines are game-free (worldlab_test.cpp, against fake
// memory); mod_runtime_worldlab.cpp supplies the game's memory and the one write.
//
// Lab (puppet.cargo, stamped; needs puppet_probe, refused in a release build as `WCARGO refused: WHY`). Beside the
// extended `rec INDEX STAMP` of recprobe.h (one record, with its GUID and the new fields). Every read validates its
// pointers and answers `?` or a refusal line for memory it cannot read; none crashes or writes.
//   wcargo census guid|used [near R | at R X Y Z] STAMP
//        every record in use of the manager (all 0x1e98 slots, far records included), one `WCARGO row=rec ...` line each:
//        `guid` only records whose +de GUID is not all zero, `used` every record in use. near R: within R metres of the
//        porter; at R X Y Z: within R metres of that place (game axes). Row fields: i (index), guid (32 hex digits in
//        memory order, none), n (records in use with that GUID: more than 1 is a duplicate), handle (+18), kind (+20),
//        loc (+21), cat (+104), hash (+c8), item34 (the list item's own hash), at (3 decimals, game axes), mission (+b0),
//        unit (+dc), unit2 (+dd), carrier (+80), cid (+84), c4, o88, f0, f4, fc, nm (+23c), d (metres, with a filter).
//        Then `WCARGO row=end ...`: mode, scanned, used, guid (records with a GUID), shown, dup_guids (GUIDs seen on more than one
//        record), unreadable, truncated (rows are capped), and two digests of the GUID records (all of them, whatever the
//        filter): guid_hash_digest over (GUID, hash) and guid_place_digest over (GUID, hash, place in cm, for records
//        in the world). Equal digests in two copies: the same set. W1: compare the two copies' digests, then rows by guid.
//   wcargo census find GUID32 STAMP
//        the same rows, only the records with that GUID (W2, W3, W4: how many records carry it now).
//   wcargo gen [all] STAMP
//        the lost-cargo generator slots (manager *(image+0x7c0e468): count +50, slots at the pointer +58, stride 0x20; the
//        resource array *(image+0x7c0dd58)). One `WCARGO row=gen ...` line per slot with a flag, a node or a time (all: every
//        slot): slot, gen (index), uid (slot +c), ruid and period (the resource's +90 and +94; ? unreadable), seed (+8), flags
//        (+16, bit 1 busy, bit 3 generated, bit 7 disabled), nodes (+12), time (+18), then one `WCARGO row=node ...` line per
//        history node (handle, gentime, hash, cand, crc) with rec=INDEX when a cargo record has that handle (none: no
//        record), and a closing `WCARGO row=end ...` with slots, rows, sorted (UniqueIds ascending), uid_seed_digest (UniqueId and
//        seed of every slot), state_digest (adds flags, node count and time), with_nodes, multi_node (more than one node: G2),
//        disabled, rec_found, rec_missing, unreadable. G0.
//   wcargo mule [near R] STAMP
//        MULE locator UUID, actor id (+e58), name (+c), cargo on carrier 8 and nearby category 16 knock-out items.
//   wcargo mulefix UUID HASH STAMP
//        Force the MULE item replacement (mulecargo::replace through the real native bindings) on that MULE's carried category
//        4/5 record, with the item name hash HASH (decimal or 0x hex): the same `MULECARGO fix ...` lines as a ledger fix. Then
//        `WCARGO row=mulefix when=now|later ...` lines, one per category 4/5 record of that MULE (index, handle, hash, loc +21,
//        carrier +80, amount +100): once at once and once about 2 s later (P2.7 checks 1 and 2).
//   wcargo posts [near R] STAMP
//        the records whose carrier is a MULE post (+80 = 9); with near R, within R metres of the porter (all otherwise): local
//        carrier id (+84, per game), the construction id it maps to (construction manager + 0x80 + (id & 0x1fff)*0x710, id at
//        +0x30; ? when unreadable), the slot kind (slot +1: 19 private, 20 public, 22 supply; ? when unreadable), record index,
//        id family (w GUID, g generator, m MULE, u order, - other), item hash, place and distance. Phase 5's P0/P1/P5 check.
//   wcargo lockers [near R] STAMP
//        the facilities whose carrier is a terminal (type 7), one `WCARGO row=terminal ...` line each: construction id, place, the kinds
//        of its slots (shelfmove.h: 19 the private locker, 20 the shared one) and how many records lie on it; then `row=stored ...` for each
//        of those records: index, handle, hash, item kind (+20), construction, slot kind, amount.
//   wcargo body STAMP
//        what Sam carries, one `WCARGO row=worn ...` line each with the kind of the slot it lies in, and the kinds of slots he has.
//   wcargo into INDEX CONSTRUCTION SLOT STAMP
//        CONSTRUCTION `sam`: into that slot on Sam's own body.
//        Game thread only. Moves the record INDEX (on the porter, in the world or on another carrier) into that facility's slot of
//        that kind with the game's own remove and add (worldpost::place): what giving a player their own locker back rests on.
//   wcargo crystals [near R] STAMP
//        the chiral crystals the game's collectible manager holds in the world (crystals.h): one `WCARGO row=crystal ...`
//        line each, nearest first (with near R: within R metres of the porter): i (entry index), at (the crystal entity's
//        place when it exists, else the collectible's; game axes, what `puppet.ride place` takes), d, size S/M/L, kind
//        (placed, fixed, drop), type, amount (the config's range a pick-up rolls in), slot, vtable and entity (crystal: a
//        DSCrystalEntity stands there), estate, spot (the collectible's place when the entity is elsewhere), target (being
//        picked up), id, flags. Then `WCARGO row=end crystals=N shown=M radius=R|all centre=X,Y,Z|? realized=... gone=...
//        entries=... odd=... unreadable=... target=I|none`. Read only.
//   wcargo counter STAMP
//        `WCARGO row=counter ...` the mission system's allocator (*(image+0x7c0aff8)): counter (+a8), timebase (+ac), and the
//        next dynamic order id the counter gives. C1: read before and after a save and load.
//   wcargo gather UUID32 INDEX STAMP
//        C8 only, game thread only. Makes the standing MULE with that locator UUID (the `uuid=` of `wcargo mule`) take the ground
//        record INDEX through the game's own pickup: the MULE actor's take-baggage method (0x2acc050, the call the MULE manager's
//        update 0x2b57f90 makes; it picks the carrier slot, links the record to the MULE's carrier and sets the actor's carrying flag).
//        Refused unless the record is in use and lying in the world (location 1), the MULE is standing and the native's bytes match
//        the pinned image. `WCARGO row=gather ...` logs the record before and after (location, carrier type +80, carrier id +84,
//        carrier +90, handle) and the result.
//   wcargo take INDEX STAMP
//        C10 only, game thread only. Moves the record INDEX (a `row=post i=` of `wcargo posts`) from the MULE post that holds it
//        (+21 = 2, +80 = 9) onto the porter's back with the game's own calls, in the order its queue's kind-1 load makes them
//        (0x2c95540): the fit test 0x2cd22c0 of the porter's BackPack slot (type 1), the removal 0x2c50150(post carrier,
//        record, post slot type, 1, 0), the add 0x2c7dbd0(porter carrier, 1, record, 1, 1). Refused unless the record is in
//        use and on a type 9 carrier with a readable slot, the porter's back slot is found, the case fits and the three
//        natives' bytes match the pinned image. A record that did not end up on the porter is put back on the post slot it
//        came from. Never deletes a record. `WCARGO row=take ...` logs the record before and after (location, carrier type
//        +80, carrier id +84, slot +90, handle) and the result.
//   wcargo postcheck INDEX STAMP
//        The baggage gate's post rule (baggagegate.h), game thread only. Asks the game's can-move check 0x2cd2390 (through the
//        gate's detour when it is in) whether an EMPTY list of pieces may move into the MULE post slot that holds the record INDEX
//        (a `row=post i=` of `wcargo posts`): the game's own check answers 1 for an empty list at once (it reads no piece), so any
//        0 is the gate's refusal with the game's reason 3. Nothing moves either way. Refused unless the record is in use and on a
//        type 9 carrier whose slot reads as a MULE post slot. `WCARGO row=postcheck ...` logs the slot, the answer, the reason
//        and the gate's refused counter before and after.
//   wcargo tag INDEX GUID32 STAMP / wcargo untag INDEX STAMP
//        W4 only. tag writes a GUID into +de of a record in use (16 bytes: +de and +e6), untag puts zeros back. Refused unless
//        the record is an ordinary item (kind 7) lying in the world with no mission and no GUID of its own; untag only for a
//        record this command tagged (same handle). The record is read back and logged. The game's own GUID check then sees the
//        tag (docs/design/world-cargo.md, "Live checks").
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include "mulecargo.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
namespace mod::worldlab {
constexpr unsigned MaxRows=3000,MaxNodes=32,MaxSlots=20000;
constexpr uint64_t GeneratorManagerRva=0x7c0e468,GeneratorArrayRva=0x7c0dd58;
// "" when the lab commands may run, else why not (a release build first).
const char* refusal(bool puppetProbe,bool release);

struct Command {
    enum class Verb { Census, Gen, Mule, Posts, Counter, Tag, Untag, MuleFix, Gather, Take, Crystals, PostCheck, Lockers, Body, Into } verb=Verb::Census;
    enum class Mode { Guid, Used, Find } mode=Mode::Guid;
    std::array<uint8_t,16> guid{};                    // Find, Tag; Gather: the MULE's locator UUID
    std::optional<double> radius;                     // Census, Posts, Crystals: metres
    std::optional<std::array<double,3>> centre;       // Census: `at`; absent with a radius: the porter
    bool all=false;                                   // Gen
    unsigned index=0;                                 // Tag, Untag, Gather, Take, PostCheck
    uint32_t construction=0;unsigned slot=0;          // Into: the facility's construction id and the slot kind
    std::string uuid;uint32_t hash=0;                 // MuleFix: the MULE's locator UUID (32 lowercase hex) and the item name hash
    std::optional<double> amount;                     // MuleFix: the amount for the new record (absent: the old record's)
};
// nullopt: not one of these lines, a wrong stamp, or arguments out of range.
std::optional<Command> parse(const std::string& text,const std::string& stamp);

using Log=std::function<void(const std::string&)>;   // one complete line, with its newline
void census(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::optional<std::array<double,3>>& porter,const Log&);
void generators(const discovery::Sampler&,uint64_t cargoManager,uint64_t cargoVtable,const Command&,const Log&);
void mules(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::optional<std::array<double,3>>& porter,const std::vector<mulecargo::Mule>&,const Log&);
// `entity`: Sam's actor.
void body(const discovery::Sampler&,uint64_t manager,uint64_t vtable,uint64_t entity,const Log&);
void lockers(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::optional<std::array<double,3>>& porter,const Log&);
void posts(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::optional<std::array<double,3>>& porter,const Log&);
void counter(const discovery::Sampler&,const Log&);
// The `WCARGO row=mulefix` lines: the category 4/5 records of that MULE (already annotated with its uuid), `when` now or later.
void muleFixRows(const std::vector<cargo::Record>&,const std::string& uuid,const char* when,const Log&);

// C8: the game's take-baggage method (MULE actor, record) -> its bool; nullopt when the native cannot be used (a signature that
// does not match the pinned image, not the game thread). Called once, with the actor and the record's addresses.
using Take=std::function<std::optional<bool>(uint64_t actor,uint64_t record)>;
constexpr uint64_t MuleTakeRva=0x2acc050;
// "" when the record may be taken by a MULE, else why not. record: the 0x240 bytes.
std::string gatherRefusal(const uint8_t* record);
void gather(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::vector<mulecargo::Mule>&,const Take&,const Log&);

// C10: taking a record off a MULE post onto the porter's back. The porter's BackPack slot (type 1 of the carrier component at
// porter entity +0x54d0, vtable image+0x3dd9750, carrier at +0x50); 0 when not found.
struct Port { uint64_t carrier=0,slot=0; };
constexpr uint64_t RemoveRva=0x2c50150,AddRva=0x2c7dbd0,FitRva=0x2cd22c0;
constexpr uint8_t BackPackSlot=1,MulePostCarrier=9,PlayerCarrier=1;
// The fit test as a code pin: its head (the stack-probe call's displacement aside), the same in both builds.
const codepins::Table& fitCode();
std::optional<Port> porterBack(const discovery::Sampler&,uint64_t porterEntity);
// The game's three calls; each is empty when the pinned image's bytes differ. fits: the fit test under the manager's lock;
// remove: 0x2c50150(carrier, record, slot type, 1, 0); add: 0x2c7dbd0(carrier, slot type, record, 1, 1) -> its bool.
struct Move {
    std::function<bool(uint64_t record,uint64_t slot)> fits;
    std::function<void(uint64_t carrier,uint64_t record,uint8_t slotType)> remove;
    std::function<bool(uint64_t carrier,uint8_t slotType,uint64_t record)> add;
};
// "" when the record may be taken off a post, else why not. record: the 0x240 bytes.
std::string takeRefusal(const uint8_t* record);
void take(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const std::optional<Port>&,const Move&,const Log&);

// The post rule's live check: the game's can-move check for an empty list into the slot (its answer and the reason global),
// and the gate's refused counter (both empty when unavailable).
struct PostCheck {
    std::function<std::optional<std::pair<uint8_t,uint32_t>>(uint64_t slot)> check;
    std::function<uint64_t()> refused;
    bool gated=false,postsHeld=false;   // the gate's detour is in; this game follows MULEs and runs none (the post rule applies)
};
void postCheck(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const PostCheck&,const Log&);

// W4: the records this command tagged (index -> handle), the decision and the write. write(address, bytes, size) is the game's
// memory write; it returns false when it cannot.
using Writer=std::function<bool(uint64_t,const void*,size_t)>;
class Tagger {
public:
    // "" when the record may be tagged (set) or cleared (!set), else why not. record: the 0x240 bytes.
    std::string refusal(const uint8_t* record,unsigned index,bool set) const;
    void tag(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Command&,const Writer&,const Log&);
    size_t tagged() const {return tagged_.size();}
private:
    std::map<unsigned,uint64_t> tagged_;
};
}
