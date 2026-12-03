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
constexpr uint64_t PorterController=0x5460,ControllerState=0x54a0,StateHandler=0x8d8,HandlerCandidate=0x220;
constexpr uint64_t ControllerVtable=0x3d6f488,StateVtable=0x3d82348,HandlerVtable=0x3d81e58;
constexpr uint64_t Records=0x20,RecordStride=0x240;constexpr unsigned MaxRecords=0x1e98;
// The chosen record's index, -1 when the handler holds none (null, or a pointer that is not a record of this manager);
// nullopt when the chain cannot be read (why says where).
std::optional<int32_t> read(const discovery::Sampler&,uint64_t base,uint64_t porter,uint64_t manager,std::string& why);
}
