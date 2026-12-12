#pragma once
// The cargo menu's move: the one choke point of every take, store, swap and recycle at a locker, a post or a terminal
// (game_offsets.md, "The cargo menu's move"). The game's 0x2d1a590 takes a list of pieces and a destination slot, returns 0 when
// it moved them and 3 when it refused (nothing moves), so a hook on it is both the veto and the one place to see every move of
// cargo between shelves: the case ledger (docs/design/case-ledger.md) uses it to keep a shelf under its control (a locker or
// post whose contents belong to the ledger's places) from changing behind its back. This module is the pure classification (what
// a move is: take, store, recycle, and which box it touches), the policy a feature installs, and the detour. Nothing is vetoed
// until a policy says so. The ledger keeps observation installed even with the veto off; reports use actual cargo records,
// never the menu's feasibility calls. Lab verb `shelfmove` (puppet_probe).
// Also the MULE post's own add (AddBaggageToDeliveryPoint, a construction point of type 20, slot 0x13, request type 1): the
// encoding of its call, for the ledger to place a piece in a post the menu will not move into.
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace mod::shelfmove {
// ---- where the game does it (build 13300582, RVAs) ----------------------------------------------------------------------
constexpr uint64_t Move=0x2d1a590,SlotLookup=0x2c52010,AddToPost=0x2cd1350,AddToPostBody=0x2cd6270;
// The move: (list*, destination slot*, extra*) -> u32 reason. The list: +0 i32 count, +0x10 the pieces (DSBaggage2*, at most
// ListMax). A slot: +0 its carrier type, +1 its slot type. A piece: +0x90 the slot it lies in, +0x18 its cargo id.
constexpr uint64_t ListCount=0,ListPieces=0x10,SlotCarrier=0,SlotType=1;
constexpr unsigned ListMax=7832;
constexpr uint32_t Refused=3;
// EDSBaggage2CarrierType and EDSBaggage2SlotType, the values the classification reads.
namespace carrier { constexpr uint8_t Sam=1,Post=6,Terminal=7,Mule=8,MulePost=9,Ground=0xc,PrivateRoom=0x11; }
namespace slot { constexpr uint8_t BackPack=1,Private=0x13,Public=0x14,PublicReceived=0x15,ShelfOrder=0x1d,ShelfDonation=0x1e,
                                   ShelfBridgesDonation=0x1f,ShelfCommit=0x22; }
struct Loc { uint8_t carrier=0,slot=0; };
// The boxes a feature may put under its control. Locker: the private locker and the private room. Shared: the shared locker and
// what it received. Post: a postbox. Mule: a MULE post's loot or a MULE's own pack. Recycle and Donation: the terminal's shelves
// the pieces go to when recycled or donated (the terminal turns them into materials when the menu closes).
enum class Box:uint8_t{None=0,Locker,Shared,Post,Mule,Recycle,Donation};
constexpr unsigned BoxCount=7;
Box boxOf(Loc);
const char* boxName(Box);
enum class Kind:uint8_t{None=0,Take,Store,Recycle};
const char* kindName(Kind);
// One move as the menu asked it: where each piece lies now, where they go.
struct Piece { uint64_t bag=0,id=0;Loc at; };
struct Move_ { std::vector<Piece> pieces;Loc dst; };
struct Verdict { Kind kind=Kind::None;Box box=Box::None;int piece=-1;bool touches() const {return kind!=Kind::None;} };
// A move into a box is a store (into the recycle or donation shelf, a recycle); a move out of a box is a take, decided by the
// first piece that lies in one; a piece already on the recycle shelf going back (the menu's undo) is not a take. A move whose
// pieces and destination touch no box is Kind::None.
Verdict classify(const Move_&);
// What a policy answers for a move that touches a box.
enum class Decision:uint8_t{Allow=0,Veto};
using Policy=std::function<Decision(const Move_&,const Verdict&)>;
// Observation and veto have separate lifetimes. Turning the veto off retains a ledger observer.
struct Mode {
    bool observing=false;Policy policy;
    bool needed() const;
    Mode withoutVeto() const;
};
// What the detour does with one move: the reason the game returns (0 handing the move on to the game, Refused) and whether the
// policy ran. A move that does not touch a box never reaches the policy.
struct Outcome { bool veto=false;Verdict verdict; };
Outcome judge(const Move_&,const Policy&);
// Counters of what the detour saw (lab status, tests).
struct Counts { uint64_t moves=0,touched=0,vetoed=0,unread=0,byBox[BoxCount]{}; };
// A policy that vetoes every move touching a box in `mask` (bit = 1<<Box); parseBox reads a box's lab name (locker, shared, post,
// mule, recycle, donation), 0 for none.
Policy vetoMask(uint32_t mask);
uint32_t parseBox(const std::string&);
// ---- the MULE post's add -------------------------------------------------------------------------------------------------
// The game's add of a piece to a construction point: body 0x2cd6270(u32 piece, u8 slot, u64* guid) enqueues a type 1 request
// with the construction manager. The piece: the cargo record's index in the low 13 bits (the manager's slot index).
constexpr uint8_t PostSlot=0x13;
constexpr unsigned PostPointType=20;
constexpr uint32_t IndexMask=0x1fff;
uint32_t pieceCode(uint32_t recordIndex);
// ---- the game ------------------------------------------------------------------------------------------------------------
// Empty when the move's and the post add's bytes are this build's, else the reason.
std::string verify(const discovery::Sampler&);
const std::vector<codepins::Pin>& pinTable();
// Installs the detour with a policy (Windows, game thread). Throws with the reason when the pins differ or off Windows.
void install(discovery::Sampler&,Policy);
// Keeps the hook installed for the ledger, without changing any lab veto policy already installed.
void observe(discovery::Sampler&);
void uninstall();
bool installed();
// Replaces the policy of an installed detour (null: allow everything, the hook stays).
void setPolicy(Policy);
Counts counts();
// The address of the detour (tests, the discovery audit); 0 when not installed.
uint64_t hookAddress();
// Calls the game's add of a piece to a MULE post's construction point: the record at `bag` (an index in the manager) to the post
// whose point GUID is `guid` (16 bytes). Returns false with the reason when the pins differ or the arguments are wrong.
// The lab verb's line after `shelfmove`: status | verify | veto BOX... | off. Returns the reply. `verify` is read-only: it
// checks the pinned bytes of the cargo menu's move and the MULE post's add in this image and installs nothing.
std::string lab(discovery::Sampler&,const std::string& args);
bool addToPost(discovery::Sampler&,uint64_t bag,const uint8_t guid[16],std::string* why);
}
