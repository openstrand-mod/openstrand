#pragma once
// The payload of a DRIVE / DRIVEN datagram (core/broadcast.h types 122, 123): what the owner of a driven truck or bike feeds it, so
// another game can drive a real vehicle the same way (drivefollow.h). The relay never reads it. 84 bytes:
//   0 u8 version (2) | 1 u8 kind (1 bike, 2 truck) | 2 u8 flags (bit 0 the 48 input bytes are valid, bit 1 the body velocities are
//   valid) | 3 u8 reserved (0) | 4 u32 the sender's clock (ms, wraps) | 8 u8 inputs[48] (the game's input object +0x08..+0x37)
//   | 56 f32 x3 chassis linear velocity (world, m/s) | 68 f32 x3 chassis angular velocity (world, rad/s) | 80 what it has besides its
//   engine (Extra, docs/design/wild.md): u8 parts (machine.h) | u8 wheels (tenths of their own size) | u8 wagons | u8 wings out (high
//   nibble) and jets burning (low nibble), in fifteenths
// An unknown version, another size, a kind outside 1..2, a reserved byte or an unknown part set, a non-finite or implausible number (a
// speed over 1500 m/s: jets have no top speed; a turn over 100 rad/s) or inputs that fail drivefollow::inputsOk are refused whole: a
// player's game never feeds a vehicle a guess.
#include "drivefollow.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
namespace mod::drivewire {
constexpr uint8_t Version=2;
constexpr size_t Size=84;
constexpr double MaxSpeed=1500,PlainSpeed=150,MaxTurn=100;   // PlainSpeed: of one without jets, wings or a cushion, whose copy is driven here (drivefollow.h)
constexpr uint8_t PartsMask=7,WheelsOwn=10,WheelsLeast=5,WheelsMost=80,WagonsMost=20;
struct Extra {
    uint8_t parts=0,wheels=WheelsOwn,wagons=0;double wings=0,flame=0;   // wings, flame: 0..1
    bool plain() const {return !parts&&wheels==WheelsOwn&&!wagons;}
    bool operator==(const Extra& o) const {return parts==o.parts&&wheels==o.wheels&&wagons==o.wagons&&wings==o.wings&&flame==o.flame;}
};
struct Frame {
    uint8_t kind=0;uint32_t clock=0;
    drivefollow::Inputs inputs;                       // valid: flag bit 0
    bool haveBody=false;std::array<float,3> vel{},ang{};   // flag bit 1
    Extra extra;
};
std::vector<uint8_t> encode(const Frame&);            // throws std::invalid_argument for a kind outside 1..2 or a non-finite number
std::optional<Frame> decode(const uint8_t*,size_t);
}
