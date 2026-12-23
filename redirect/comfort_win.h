#pragma once
// The normal game with only the comfort switches (docs/design/comfort-mode.md), the proxy's part. Nothing of the redirect is installed on such
// a start: no import of the game is changed by the proxy, no file is moved, the network is the game's own. One library is loaded,
// <data folder>\comfort\comfort.dll, after its file (comfort.json) was read here with the same strict parser it has, and only if it
// imports nothing that opens a connection. mod.dll is never looked at.
//
// Anything that is not as it should be: the game runs as it is, with nothing of the mod, and comfort-status.txt beside the file says why (the
// launcher shows it).
#include "release_startup_win.h"
#include "../mod/comfort.h"
#include <windows.h>
#include <string>
inline volatile bool comfort_ready=false;   // set once DllMain is done with a comfort ticket
namespace comfort_start_detail {
inline void status(const std::wstring& folder,const std::string& text) {
    OutputDebugStringA(("OpenStrand comfort: "+text+"\n").c_str());
    HANDLE f=CreateFileW((folder+L"\\comfort-status.txt").c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return;
    DWORD n=0;WriteFile(f,text.data(),DWORD(text.size()),&n,nullptr);CloseHandle(f);
}
// A plain file or folder, and no link anywhere above it.
inline bool plain(std::wstring path) {
    while(path.size()>3){const auto a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        const auto cut=path.find_last_of(L'\\');if(cut==std::wstring::npos)return false;path.resize(cut);}
    return true;
}
inline std::string imports_nothing_else(HMODULE module) {
    auto* base=reinterpret_cast<const BYTE*>(module);auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if(nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].VirtualAddress)return "a delayed import";
    const auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!dir.VirtualAddress)return "no imports";
    for(auto* d=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+dir.VirtualAddress);d->Name;++d){
        const std::string name=reinterpret_cast<const char*>(base+d->Name);if(!release_startup::comfort_import(name))return name;}
    return "";
}
inline BOOL CALLBACK run(PINIT_ONCE,PVOID,PVOID*) {
    const std::wstring folder=std::wstring(release_comfort_root)+L"\\comfort",file=folder+L"\\comfort.json",dll=folder+L"\\comfort.dll";
    try {
        if(!plain(file)||!plain(dll)){status(folder,"off: comfort.json or comfort.dll is missing or is a link");return TRUE;}
        HANDLE f=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        char bytes[mod::comfort::FileMax+1];DWORD n=0;const bool ok=f!=INVALID_HANDLE_VALUE&&ReadFile(f,bytes,sizeof bytes,&n,nullptr);if(f!=INVALID_HANDLE_VALUE)CloseHandle(f);
        if(!ok||n>mod::comfort::FileMax){status(folder,"off: comfort.json cannot be read");return TRUE;}
        const auto wanted=mod::comfort::parse(std::string(bytes,n));   // throws at any key that is no comfort switch
        if(!wanted.any()){status(folder,"off: no comfort switch is on");return TRUE;}
        const HMODULE module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module){status(folder,"off: comfort.dll cannot be loaded (error "+std::to_string(GetLastError())+")");return TRUE;}
        if(const auto other=imports_nothing_else(module);!other.empty()){status(folder,"off: comfort.dll is not the one it should be ("+other+")");return TRUE;}
        const auto start=reinterpret_cast<int(*)(const wchar_t*,int)>(reinterpret_cast<void*>(GetProcAddress(module,"comfort_start")));
        const auto error=reinterpret_cast<const char*(*)()>(reinterpret_cast<void*>(GetProcAddress(module,"comfort_error")));
        if(!start||!error){status(folder,"off: comfort.dll is not the one it should be");return TRUE;}
        if(!start(file.c_str(),1)){status(folder,std::string("off: ")+error());return TRUE;}
        status(folder,"on: "+mod::comfort::words(wanted));
    } catch(const std::exception& e) {status(folder,std::string("off: ")+e.what());}
    catch(...) {status(folder,"off: unknown reason");}
    return TRUE;
}
}
inline void start_comfort() {
    static INIT_ONCE once=INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once,comfort_start_detail::run,nullptr,nullptr);
}
