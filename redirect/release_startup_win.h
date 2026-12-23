#pragma once
#include "startup_policy.h"
#include "package_win.h"
inline bool release_ticket_selected=false;
// The co-op data folder of a start with only the comfort switches (comfort_win.h); empty: no such start.
inline wchar_t release_comfort_root[32768]={};

inline bool release_passthrough() {
    const char* line="OpenStrand: off (no valid launcher session); system DLL pass-through.\n";
    OutputDebugStringA(line);
    DWORD written;auto err=GetStdHandle(STD_ERROR_HANDLE);
    if(err&&err!=INVALID_HANDLE_VALUE)WriteFile(err,line,DWORD(strlen(line)),&written,nullptr);
    return false;
}

// Called before installing any hooks. No file is created on the pass-through path.
inline bool release_redirect_enabled() {
#ifndef COOP_PROXY_AVRT
    return true; // Keep the environment-driven lab proxy fail-closed.
#else
    bool explicitEnvironment=false;
    for(auto key:release_startup::Keys) {
        auto k=release_startup::wide(key);
        SetLastError(ERROR_SUCCESS);
        if(GetEnvironmentVariableW(k.c_str(),nullptr,0)||GetLastError()!=ERROR_ENVVAR_NOT_FOUND)explicitEnvironment=true;
    }
    if(explicitEnvironment)return true;
    release_startup::Values ticket;
    std::wstring file;
    bool valid=false,comfort=false;
    try {
        wchar_t local[32768],exe[32768];
        auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
        auto e=GetModuleFileNameW(nullptr,exe,32768);
        if(n&&n<32768&&e&&e<32768) {
            file=std::wstring(local)+L"\\OpenStrand\\launcher-session.ini";
            HANDLE f=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(f!=INVALID_HANDLE_VALUE) {
                char bytes[16385];DWORD count=0;bool ok=ReadFile(f,bytes,sizeof(bytes),&count,nullptr)!=FALSE;CloseHandle(f);
                if(ok&&count<sizeof(bytes)) {
                    ticket=release_startup::parse(std::string(bytes,count));
                    FILETIME ft;GetSystemTimeAsFileTime(&ft);
                    uint64_t seconds=((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/10000000-11644473600ULL;
                    // A packaged game (the Xbox app's copy) runs from its package path, a junction to its install folder,
                    // which is what the launcher names (package_win.h).
                    const auto self=redirect::unalias(package_layout::current().aliases,redirect::canonical(exe));
                    valid=release_startup::valid(ticket,self,seconds);comfort=!valid&&release_startup::valid_comfort(ticket,self,seconds);
                }
            }
        }
    } catch(...) {valid=comfort=false;}
    if(comfort) {   // no hook of the proxy, no redirect, no mod.dll: the game runs as it is, and comfort_win.h loads the one library for it
        try {
            const auto root=redirect::canonical(release_startup::wide(ticket.at("COOP_MODULE_INSTANCE")));
            if(root.size()<32000&&DeleteFileW(file.c_str()))wcscpy(release_comfort_root,root.c_str());   // single use, as every ticket
        } catch(...) {}
        return release_passthrough();
    }
    if(release_startup::decide(true,false,valid)==release_startup::Mode::passthrough) {
        return release_passthrough();
    }
    {   // The executable's PE header: a packaged build the mod does not run in plays as the plain game.
        auto base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));uint32_t stamp=0,size=0;
        if(base){auto pe=base+*reinterpret_cast<const int32_t*>(base+0x3c);stamp=*reinterpret_cast<const uint32_t*>(pe+8);size=*reinterpret_cast<const uint32_t*>(pe+24+56);}
        if(release_startup::unsupported_package(!package_layout::current().name.empty(),stamp,size)) {
            DeleteFileW(file.c_str());   // single use, as for a ticket taken
            const char* line="OpenStrand: off (this game build is not supported: the Xbox app's copy); the plain game runs.\n";
            OutputDebugStringA(line);return release_passthrough();
        }
    }
    // A ticket is single-use. If consumption fails, remain inert rather than apply a partial setup.
    if(!valid||!DeleteFileW(file.c_str())) {
#ifdef MUTANT_MISSING_CONFIG_CLOSES
        return true;
#else
        return release_passthrough();
#endif
    }
    // The values are UTF-8 (parse checked every line): set as the wide text they spell.
    try {
        for(auto key:release_startup::Keys) {
            auto k=release_startup::wide(key),v=release_startup::wide(ticket.at(key));
            if(!SetEnvironmentVariableW(k.c_str(),v.c_str()))return release_passthrough();
        }
        // The ticket alone says whether the game's own online service is on: a variable left in the player's environment never opens it.
        if(!SetEnvironmentVariableW(release_startup::wide(release_startup::GameService).c_str(),ticket.count(release_startup::GameService)?L"1":L"0"))return release_passthrough();
    } catch(...) {return release_passthrough();}
    // The launcher's mod config always runs the mod on the game thread (game_thread), which needs the thread observer;
    // a valid ticket already guarantees enforced networking. Without this an ordinary player's game refused to start
    // ("game_thread requires observer hooks", first live run of the Steam path, 2026-11-17).
#ifndef MUTANT_TICKET_NO_OBSERVER
    if(!SetEnvironmentVariableW(L"COOP_THREAD_TRACE",L"1"))return release_passthrough();
#endif
#ifdef COOP_TEST_PAD
    // build/testpad-avrt.dll only, never released: a test copy that a ticket starts (the Xbox app's) with the scripted
    // gamepad, keyboard and mouse the kit's copies get through their environment (virtual_pad.h).
    if(!SetEnvironmentVariableW(L"COOP_VIRTUAL_PAD",L"1"))return release_passthrough();
#endif
    release_ticket_selected=true;
    return true;
#endif
}
