#pragma once
// The cargo record the porter's pick-up (E) would take now (research/cargo-identity-re.md, "Pick-up target", static,
// build 13300582): porter entity E -> controller C = *(E+0x5460) -> player state P = *(C+0x54a0) -> pick-up handler
// H = *(P+0x8d8) (vtable 0x3d81e58, made by 0x27849a0) -> *(H+0x220), a pointer to the Baggage2Manager record its
// search (0x28b4180) chose: the first record in reach, sorted by distance, that passes the game's own tests (veto bit,
// facing cone, fit). The game does not clear it when nothing is in reach, so a caller also asks for the record to be
// within reach. Read only; game-free here (a Sampler in tests).
#include "discovery.h"
#include <cstdint>
#include <optional>
#include <string>
namespace mod::pickuptarget {
constexpr uint64_t PorterController=0x5460,ControllerState=0x54a0,StateHandler=0x8d8,HandlerCandidate=0x220,HandlerCommitted=0x228;
constexpr uint64_t ControllerVtable=0x3d6f488,StateVtable=0x3d82348,HandlerVtable=0x3d81e58;
constexpr uint64_t Records=0x20,RecordStride=0x240;constexpr unsigned MaxRecords=0x1e98;
// +0x228 is the record a pick-up the porter has started (E pressed) works on: the commit step (0x28c3386..) copies the
// candidate there when the action begins, before the record reaches his back; 0x28be3d0 clears it.
// Each is a record index, -1 when the handler holds none (null, or a pointer that is not a record of this manager).
struct Target { int32_t candidate=-1, committed=-1; };
// nullopt when the chain cannot be read (why says where).
std::optional<Target> read(const discovery::Sampler&,uint64_t base,uint64_t porter,uint64_t manager,std::string& why);
// A record pointer as an index of this manager's table, -1 when it is none.
int32_t indexOf(uint64_t record,uint64_t manager);
}
