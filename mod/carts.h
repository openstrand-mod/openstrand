#pragma once
// Floating carriers (config `partner_cart`, opt-in): the carts a porter tows are drawn behind the partner body in the
// partner's game, as real Floating Carriers the game deploys from records made there, moved there every tick.
//
// Read side (live 2026-11-14, game_offsets.md "Floating carriers"): the cargo manager *(image+0x7bf4968) lists every
// carrier (+0x46d280 count, +0x46d288 array). A cart's carrier has type 2 (u32 at +0), an id whose bits 13..20 are
// the GameActor unit 9 (+0x38), flags at +0x88 (bit 0 set while it is attached to the porter) and its entity at
// +0x20 - 0x20 (DSHoveringCartEntity, vtable image+0x3d5fed0), whose world transform is at +0xc8 (3 f64) and +0xe0
// (9 f32, rows).
//
// Show side: a cart is a Floating Carrier (Lv. 1) cargo record (hash 0x7c9c0525) made with the game's CreateBaggage
// (0x2cd6b20) where the cart goes; the game deploys it as a cart a few frames later itself (live 2026-12-03 wulw5a),
// as it does a carrier set down in the field: its manager makes the actor (0x2669710 with the record at request +0x48)
// and adds the cart to its carrier table (+0x46d360 count, +0x46d368 array of 0x30-byte entries: actor id at +0,
// record at +0x18), which the cargo menu, Carry on Back and the detach read (0x2c565e0). A cart made by 0x2669710
// alone has no entry there: the game's own menu read 0 for it and crashed (access violation read 0x90 at 0x2ca1a70,
// read 0x38 at 0x2cff5ba, live 2026-12-03 wulw4d/wulw4e and a single copy without the ledger). A teleport message
// (vtable image+0x3dd96b8, sent with 0x235c990, as the game's own cart placement 0x2cb2e00 does) moves the cart; the
// record is deleted (DeleteBaggage, by its index) to remove it, and the game takes the cart away with it.
#include "discovery.h"
#include "ui.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <vector>
namespace mod::carts {
// The cart's message send (entity, message, 0): its pinned head, per build.
constexpr uint64_t SendRva=0x235c990;
bool sendOk(const discovery::Sampler& s);
constexpr uint64_t CarrierId=0x38, CarrierFlags=0x88, CarrierEntity=0x20;
constexpr uint32_t CarrierCart=2, CartUnit=9, Attached=1;
constexpr unsigned MaxCarriers=4096;
// The cargo manager's carrier table and its records (cargo.cpp: records inline at +0x20, 0x240 bytes each).
constexpr uint64_t CarrierTableCount=0x46d360, CarrierTable=0x46d368, CarrierEntry=0x30, CarrierEntryRecord=0x18;
constexpr uint32_t FloatingCarrier=0x7c9c0525;   // Floating Carrier (Lv. 1); 0x1d551e51 is Lv. 2 (0x2c85678)
constexpr double ClaimMetres=4;                  // a new cart this near the place asked for is the one asked for
inline bool cartId(uint32_t id){return ((id>>13)&0xff)==CartUnit;}
struct Cart { uint32_t id=0; uint64_t carrier=0,entity=0; bool attached=false; std::array<double,3> position{}; std::array<float,9> rotation{}; };
// Every cart of this world with a sane transform.
std::vector<Cart> read(const discovery::Sampler&,mod::ImageBase base);
// The carts this porter tows (attached, not one of `shown`, the partner's carts drawn here), nearest first, at most
// ds::AnimationCarts, as offsets from his root in mm; a cart further than the wire allows is left out.
std::vector<ds::CartPose> towed(const std::vector<Cart>&,const std::array<double,3>& porter,const std::set<uint32_t>& shown);
// When the world is searched for the carriers this porter tows: the search reads every actor unit, so a porter who tows none is
// looked at four times a second; one who tows is read every tick (the others see his carriers move).
class ScanGate {
public:
    static constexpr uint64_t EveryMs=250;
    bool due(uint64_t now){
#ifndef MUTANT_CARTS_SCAN_ALWAYS
        if(!towing_&&at_&&now-at_<EveryMs)return false;
#endif
        at_=now;return true;}
    void found(bool towing){towing_=towing;}
private:
    uint64_t at_=0;bool towing_=false;
};
struct Place { std::array<double,3> position{}; std::array<float,9> rotation{}; };
// Where one of the partner's carts goes: his body plus the offset.
Place place(const ds::CartPose&,const std::array<double,3>& body);
// One cart of the carrier table: its actor id, its record (index, -1 when the record pointer is not one of the
// manager's records) and where that record is.
struct Entry { uint32_t id=0; int32_t index=-1; uint32_t hash=0; std::array<double,3> position{}; };
std::vector<Entry> table(const discovery::Sampler&,uint64_t manager);
// The cart the game made for a record asked for at `at`: a carrier-table cart of a Floating Carrier record, not in
// `before` (the carts there when it was asked) nor `claimed` (made for another ask), within ClaimMetres of `at`,
// nearest first. 0: none yet.
uint32_t claim(const std::vector<Entry>&,const std::set<uint32_t>& before,const std::set<uint32_t>& claimed,const std::array<double,3>& at);
// While the local game shows a menu (the cargo menu, a terminal...), the pause, or is still closing one (Subspace,
// StaySubspace), and for Hold::SettleMs after, the carts drawn here stay exactly as they are, neither made, moved nor
// removed: an open cargo menu keeps the records of the carts near the porter, and one removed meanwhile crashed the
// game (live 2026-12-03 wulw7a: the other player's body hidden behind the menu, his cart's record deleted, access
// violation read 0x3b at 0x2cdf80f; wulw7c: deleted while the menu closed, Subspace+StaySubspace, heap write fault).
// Plain gameplay deletes them safely (a crate on one drops to the ground).
constexpr uint64_t Subspace=ui::bit(8), StaySubspace=ui::bit(50);
inline bool frozen(uint64_t flags){
#ifndef MUTANT_CARTS_MENU_MOVES
    uint64_t mask=ui::MenuMask|ui::PausedMask;
#else
    uint64_t mask=ui::PausedMask;
#endif
#ifndef MUTANT_CARTS_CLOSE_MOVES
    mask|=Subspace|StaySubspace;
#endif
    return (flags&mask)!=0;
}
class Hold {
public:
    static constexpr uint64_t SettleMs=3000;
    // true: leave the carts alone this tick (flags unknown count as frozen).
    bool held(bool known,uint64_t flags,uint64_t now){
        if(!known||frozen(flags)){last_=now;any_=true;return true;}
#ifndef MUTANT_CARTS_NO_SETTLE
        return any_&&now-last_<SettleMs;
#else
        return false;
#endif
    }
private:
    uint64_t last_=0;bool any_=false;
};
// A player whose body is not drawn here for a moment (hidden behind a menu, a cutscene, culled) keeps his carts as they
// are; only after AbsentMs undrawn do they go. A drawn player who tows none has his removed at once.
struct Absence {
    static constexpr uint64_t AbsentMs=30000;
    uint64_t since=0;bool away=false;
    bool keep(bool drawn,uint64_t now){
#ifndef MUTANT_CARTS_ABSENT_GOES
        if(drawn){away=false;return false;}
        if(!away){away=true;since=now;}
        return now-since<AbsentMs;
#else
        (void)now;return false&&drawn;
#endif
    }
};
// The world a Display's actor ids belong to: the porter, the actor manager and whether a world is loaded (not a load
// or a Game Over). step(): true while a load or a Game Over is up (or the porter/actor manager changed), so every
// display forgets its ids (in the next world a reused id names another cart), never removes them there.
struct World { uint64_t porter=0,manager=0;bool loaded=false;bool step(uint64_t porter,uint64_t manager,bool loaded); };
// The carts made here for the partner. show(): make what is missing (one at a time: the game makes a cart a few
// frames after it is asked), move the rest, remove the extra ones. clear(): remove every one. forget(): the ids were
// another world's: drop them without removing anything there.
struct Api {
    std::function<uint32_t(const Place&)> make;            // a ticket for the new cart, 0 when refused
    std::function<uint32_t(uint32_t)> cart;                // the game's cart id for a ticket (0 while not made); unset: the ticket is the id
    std::function<bool(uint32_t,const Place&)> move;       // by ticket; false while the cart does not exist (yet)
    std::function<void(uint32_t)> remove;                  // by ticket, or by the cart id of one this Api made (nothing else)
};
class Display {
public:
    static constexpr uint64_t MakeWaitMs=5000;   // a cart asked for and not there after this is given up (removed)
    void show(const std::vector<Place>&,Api&,uint64_t now);
    void clear(Api&);
    void forget();
    std::set<uint32_t> ids() const;
    // Where the cart was last put (its entity's own pose lags the teleports by metres while it is moved: live): none
    // until a move of it has been taken.
    std::optional<Place> placed(uint32_t id) const {for(auto& c:carts_)if(c.cart&&c.cart==id&&c.moved)return c.at;return std::nullopt;}
    uint32_t idAt(size_t i) const {return i<carts_.size()&&carts_[i].seen?carts_[i].cart:0;}   // the one shown for the partner's cart i
    size_t count() const {return carts_.size();}
private:
    struct Shown { uint32_t ticket=0,cart=0; uint64_t asked=0; bool seen=false,moved=false; Place at; };   // cart: the game's id, once seen
    std::vector<Shown> carts_;
};
#ifdef _WIN32
// create(hash, place): the game's CreateBaggage there; erase(index): its DeleteBaggage. Throws when the game's
// functions differ from the pinned image.
Api nativeApi(discovery::Sampler&,std::function<void(uint32_t,const Place&)> create,std::function<void(uint32_t)> erase);
#endif
}
