#pragma once
// The supported executables as their PE header names them (TimeDateStamp, SizeOfImage): how the proxy, which reads
// no file hash, tells the Steam ds.exe from the Epic Games Store DeathStranding.exe (docs/design/epic.md). The mod
// itself identifies a build by its SHA-256 (builds.h).
#include <cstdint>
namespace mod::stamps {
struct Stamp {uint32_t stamp,imageSize;};
constexpr Stamp Steam{0x65b642b2,0x81b6000};
constexpr Stamp Epic{0x65b64487,0x81b8000};
constexpr bool is(const Stamp& s,uint32_t stamp,uint32_t imageSize) {return s.stamp==stamp&&s.imageSize==imageSize;}
}
