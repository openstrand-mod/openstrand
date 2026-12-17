#pragma once
// The supported executables as their PE header names them (TimeDateStamp, SizeOfImage): how the proxy, which reads
// no file hash, tells the Steam ds.exe from the Epic Games Store DeathStranding.exe (docs/design/epic.md) and the Xbox
// app's ds.exe (docs/design/xbox.md). The mod
// itself identifies a build by its SHA-256 (builds.h).
#include <cstdint>
namespace mod::stamps {
struct Stamp {uint32_t stamp,imageSize;};
constexpr Stamp Steam{0x65b642b2,0x81b6000};
constexpr Stamp Epic{0x65b64487,0x81b8000};
constexpr Stamp Xbox{0x698aa5db,0x86e0000};      // the Xbox app's ds.exe, package 1.4.1961.0 (docs/design/xbox.md)
constexpr bool is(const Stamp& s,uint32_t stamp,uint32_t imageSize) {return s.stamp==stamp&&s.imageSize==imageSize;}
}
