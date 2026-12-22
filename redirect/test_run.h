#pragma once
// Quiet, explained test copies (lab only): COOP_MUTE_AUDIO and COOP_EXIT_TRACE.
//
// Both are opt-in environment switches of the lab proxy, like COOP_BACKGROUND_FPS. A player's session ignores them
// (install_redirect says so in the audit log). The dskit sets both for every disposable copy it starts.
//
//  - COOP_MUTE_AUDIO=1: every buffer the game hands to WASAPI is flagged AUDCLNT_BUFFERFLAGS_SILENT in
//    IAudioRenderClient::ReleaseBuffer (Wwise ends there). Process-local; no volume-mixer change. Three live copies
//    otherwise play three copies of the soundtrack.
//  - COOP_EXIT_TRACE=1: ExitProcess and TerminateProcess(self) write the caller's stack to the audit log (kind EXIT_TRACE),
//    module+offset, ds.exe also as the Ghidra address, so a copy that ends without a crash or a dialog is explained.
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/automation.cpp, the audio mute (lines 922-998)
// and the exit tracer (lines 722-770), re-implemented here as a proxy switch with a pure, tested core. Their finding that
// found a silent exit is recorded in mod/game_offsets.md ("d3d12 early-load _exit(0)").
//
// The part above `#ifdef _WIN32` is pure and host-tested (test_run_test.cpp).
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include "crash_record.h"

namespace redirect::test_run {
constexpr uint32_t kBufferFlagsSilent=0x2;      // AUDCLNT_BUFFERFLAGS_SILENT
constexpr unsigned kMaxFrames=28;
constexpr uint64_t kDsImageBase=0x140000000ull; // ds.exe as Ghidra and the RE atlas show it

// COOP_MUTE_AUDIO, COOP_EXIT_TRACE: absent, empty or "0" = off; "1" = on; anything else refuses startup.
inline bool parse(const wchar_t* value,bool& on) noexcept {
    on=false;
    if(!value || !*value || !std::wcscmp(value,L"0")) return true;
    if(!std::wcscmp(value,L"1")) {on=true;return true;}
#ifdef MUTANT_TESTRUN_PARSE_ANY
    on=true;return true;
#endif
    return false;
}

// The flags the hooked ReleaseBuffer passes on: whatever the game set, plus SILENT.
inline uint32_t silent_flags(uint32_t flags) noexcept {
#ifndef MUTANT_TESTRUN_FLAGS_KEPT
    return flags|kBufferFlagsSilent;
#else
    return flags;
#endif
}

// Known exit sites of ds.exe: the return address of a call, as RVA, and what it is. The tracer names them in the line
// so nobody has to look them up again.
struct Site {uint64_t rva; const char* what;};
inline constexpr Site kSites[]={
    // FUN_1419A6980 (D3D12 device set-up) calls vtable slot 0x180 of the platform object at 0x14577D3F0 at 0x1419A6CE9
    // (6-byte call, so the return address is 0x1419A6CEF); that slot is FUN_141A12A20, which ends in _exit(code), here
    // with 0. It runs when d3d12.dll was already loaded before the game's own delay-load and the device's vtable is not
    // inside d3d12.dll's image, and the shader model is above 6.0.
    {0x19A6CEF,"landmine: FUN_1419A6980 _exit(0) (d3d12.dll loaded before the game's own delay-load)"},
    // FUN_1418EA070: the game's normal shutdown path, same slot with the game's exit code.
    {0x18EA0BF,"normal shutdown: FUN_1418EA070 -> platform Exit(code)"},
};
inline const char* site_name(uint64_t dsRva) noexcept {
#ifndef MUTANT_TESTRUN_NO_SITES
    for(const auto& s:kSites) if(s.rva==dsRva) return s.what;
#else
    (void)dsRva;
#endif
    return nullptr;
}
inline bool is_ds(const wchar_t* name) noexcept {
    const wchar_t* want=L"ds.exe";size_t i=0;
    for(;want[i];++i){wchar_t c=name[i];if(c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');if(c!=want[i])return false;}
    return !name[i];
}

// One line: `how(code = 0x...) on thread N, stack: ds.exe+0x19a6cef(0x1419a6cef) [what] kernelbase.dll+0x... ?0x...`
// An address in no listed module prints as ?0xaddress. The line always ends, truncated when the text is full.
template<size_t N>
inline void format_exit(crash::Text<N>& out,const char* how,uint32_t code,uint32_t thread,const crash::ModuleTable& modules,
                        const uint64_t* frames,size_t count) noexcept {
    out.clear();
    out.add(how).add("(").dec(code).add(" = ").hex(code,8).add(") on thread ").dec(thread).add(", stack:");
#ifndef MUTANT_TESTRUN_NO_CAP
    if(count>kMaxFrames) count=kMaxFrames;
#endif
    for(size_t i=0;i<count;++i) {
        out.put(L' ').location(modules,frames[i]);
        const crash::Module* m=modules.find(frames[i]);
        if(m && is_ds(m->name)) {
            const uint64_t rva=frames[i]-m->base;
#ifndef MUTANT_TESTRUN_NO_GHIDRA
            out.add("(").hex(kDsImageBase+rva).add(")");
#endif
            if(const char* what=site_name(rva)) out.add(" [").add(what).add("]");
        }
    }
}
}

#ifdef _WIN32
#include <windows.h>
namespace redirect::test_run {
// Called with a record of the audit log: `kind` is the record kind, `detail` its text.
using Sink=void(*)(const wchar_t* kind,const wchar_t* from,const wchar_t* detail);
void set_sink(Sink sink) noexcept;
// The kernel32 originals the proxy found (needed to run the real exit after the trace).
void set_exit_originals(FARPROC exitProcess,FARPROC terminateProcess) noexcept;
VOID WINAPI hook_ExitProcess(UINT code);
BOOL WINAPI hook_TerminateProcess(HANDLE process,UINT code);
// Starts the thread that finds IAudioRenderClient::ReleaseBuffer and puts the silencing hook in its vtable slot. Never
// waits (the caller may hold the loader lock); logs the outcome as AUDIO_MUTE. With COOP_AUDIO_RECORD=1 what it silences is kept as audio.wav
// next to the audit log.
void start_audio_mute() noexcept;
}
#endif
