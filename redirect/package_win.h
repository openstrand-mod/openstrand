#pragma once
// The packaged game's layout (the Xbox app's copy, a GDK package), as Windows lists it for this process. A process without
// a package (the Steam and Epic copies, the lab) gets an empty layout, so nothing changes for them.
//
// Windows starts such a game from its package path, C:\Program Files\WindowsApps\<package full name>, a junction it made
// to the install folder (C:\XboxGames\<game>\Content). Every path the game uses for its own files goes through that
// junction, and the proxy refuses reparse points on any path it checks. Each package path that is a junction becomes an
// alias (redirect.h Policy): the proxy reads it as the folder it points to, so the game folder has one name, which is
// checked like any other. Only the package paths Windows reports for this process are trusted this way; WindowsApps and
// the package folders in it are Windows' own (players cannot create or change them).
#include "redirect.h"
#include <windows.h>
#include <string>
#include <vector>
namespace package_layout {
struct Layout {
    std::vector<redirect::Mapping> aliases;   // package path (a junction) -> the folder it points to
    std::vector<std::wstring> packages;       // the folders of the process's packages: itself and its frameworks
    std::wstring name;                        // the main package's full name, for the log ("" without a package)
};
// No existing component of `path` (the drive root excluded) is a reparse point. Read-only checks.
inline bool plain_tree(const std::wstring& canonical) {
    if(canonical.size()<3) return false;
    for(size_t end=3;;) {
        auto part=canonical.substr(0,end);
        DWORD a=GetFileAttributesW(part.c_str());
        if(a==INVALID_FILE_ATTRIBUTES || (a&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if(end==canonical.size()) return true;
        auto n=canonical.find(L'\\',end+1); end=n==std::wstring::npos?canonical.size():n;
    }
}
// The folder a directory junction points to, canonical ("" when it cannot be read).
inline std::wstring final_folder(const std::wstring& path) {
    HANDLE h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
                         OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(h==INVALID_HANDLE_VALUE) return L"";
    static wchar_t out[32768];DWORD n=GetFinalPathNameByHandleW(h,out,32768,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    CloseHandle(h);
    if(!n||n>=32768) return L"";
    std::wstring f(out,n);
    if(f.compare(0,4,L"\\\\?\\")==0) f.erase(0,4);
    return redirect::canonical(f);
}
// appmodel.h (Windows 8 and later), declared here: PACKAGE_INFO with its PACKAGE_ID.
struct PackageId {UINT32 reserved,architecture;UINT64 version;PWSTR name,publisher,resource,publisher_id;};
struct PackageInfo {UINT32 reserved,flags;PWSTR path,full_name,family_name;PackageId id;};
inline Layout current() {
    Layout out;
    using Info=LONG (WINAPI*)(UINT32,UINT32*,BYTE*,UINT32*);
    auto info=reinterpret_cast<Info>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetCurrentPackageInfo")));
    if(!info) return out;
    const UINT32 flags=0x10|0x20|0x100;   // PACKAGE_FILTER_HEAD | PACKAGE_FILTER_DIRECT | PACKAGE_INFORMATION_FULL
    UINT32 size=0,count=0;
    if(info(flags,&size,nullptr,&count)!=ERROR_INSUFFICIENT_BUFFER || !size || size>(1u<<20)) return out;   // no package
    std::vector<BYTE> buffer(size);
    if(info(flags,&size,buffer.data(),&count)!=ERROR_SUCCESS) return out;
    auto list=reinterpret_cast<const PackageInfo*>(buffer.data());
    for(UINT32 i=0;i<count;++i) {
        if(!list[i].path) continue;
        auto p=redirect::canonical(list[i].path);
        if(p.empty()) continue;
        if(i==0 && list[i].full_name) out.name=list[i].full_name;
        auto slash=p.find_last_of(L'\\');
        if(slash==std::wstring::npos || !plain_tree(p.substr(0,slash))) continue;   // only the package folder itself may be a link
        DWORD a=GetFileAttributesW(p.c_str());
        if(a==INVALID_FILE_ATTRIBUTES || !(a&FILE_ATTRIBUTE_DIRECTORY)) continue;
        if(a&FILE_ATTRIBUTE_REPARSE_POINT) {
            auto target=final_folder(p);
            if(target.empty() || target==p || !plain_tree(target)) continue;
            out.aliases.push_back({p,target});
            out.packages.push_back(target);
        } else out.packages.push_back(p);
    }
    return out;
}
}
