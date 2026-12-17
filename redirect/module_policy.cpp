#include "module_policy.h"
namespace redirect {
namespace {
bool digits_or_dots(const std::wstring& s,bool dots) {
    if(s.empty()) return false;
    for(auto ch:s) if(!((ch>=L'0'&&ch<=L'9')||(dots&&ch==L'.'))) return false;
    return true;
}
// <local>\Discord[PTB|Canary|Development]\app-<version>\modules\discord_hook-<n>\discord_hook\<hex>\<the 64-bit hook or its SDK>
bool discord_hook(const std::wstring& p,const std::wstring& local) {
    if(local.empty()||p.size()<=local.size()+1||p.compare(0,local.size(),local)||p[local.size()]!=L'\\') return false;
    std::vector<std::wstring> part;size_t at=local.size()+1;
    while(true){auto end=p.find(L'\\',at);part.push_back(p.substr(at,end==std::wstring::npos?end:end-at));if(end==std::wstring::npos)break;at=end+1;}
    if(part.size()!=7) return false;
    if(part[0]!=L"discord"&&part[0]!=L"discordptb"&&part[0]!=L"discordcanary"&&part[0]!=L"discorddevelopment") return false;
    if(part[1].compare(0,4,L"app-")||!digits_or_dots(part[1].substr(4),true)||part[2]!=L"modules") return false;
    if(part[3].compare(0,13,L"discord_hook-")||!digits_or_dots(part[3].substr(13),false)||part[4]!=L"discord_hook"||part[5].empty()) return false;
    for(auto ch:part[5]) if(!((ch>=L'0'&&ch<=L'9')||(ch>=L'a'&&ch<=L'f'))) return false;
    return part[6]==L"discordhook64.dll"||part[6]==L"discord_overlay_sdk_x64.dll";
}
// Known overlay and capture hooks, injected into a running game by the program the player runs, by exact file name (the path is
// canonical, so the case is lower):
//   OBS Studio and Streamlabs game capture: graphics-hook64.dll (OBS copies it to ProgramData\obs-studio-hook; older installs
//     load it from <Program Files>\obs-studio\data\obs-plugins\win-capture);
//   RivaTuner Statistics Server (MSI Afterburner's overlay): rtsshooks64.dll;
//   Medal.tv clips: medal-hook64.dll, or any medal*.dll in a folder named medal at the top of LocalAppData or ProgramData.
// Only under ProgramData, Program Files, Program Files (x86) or the player's LocalAppData, and never in a Steam library (Steam is
// usually under Program Files (x86)): a game folder is somewhere a download can put a file, and the name alone would then be enough.
// (The game's own folder and the data folder are admitted before this, wholly, as they always were.)
bool overlay_hook(const ModulePolicy& c,const std::wstring& p,const std::wstring& base) {
    std::vector<std::wstring> roots;
    for(auto* r:{&c.program_data,&c.program_files,&c.program_files_x86,&c.local_app_data}) {auto k=canonical(*r);if(!k.empty())roots.push_back(k);}
    bool under=false;for(auto& r:roots) if(within(p,r)) under=true;
    if(!under) return false;
    auto steam=canonical(c.steam);
    if(!steam.empty()&&within(p,steam+L"\\steamapps")) return false;
    if(base==L"graphics-hook64.dll" || base==L"rtsshooks64.dll" || base==L"medal-hook64.dll") return true;
    if(base.size()>9 && base.compare(0,5,L"medal")==0 && base.compare(base.size()-4,4,L".dll")==0) {
        for(auto* r:{&c.local_app_data,&c.program_data}) {auto k=canonical(*r);if(!k.empty()&&within(p,k+L"\\medal")) return true;}
    }
    return false;
}
}
bool module_allowed(const ModulePolicy& c,const std::wstring& raw,bool evidence) {
#ifdef MUTANT_MODULE_ALL
    (void)c;(void)raw;(void)evidence;return true;
#else
    if(c.mode==ModuleMode::log_only) return true;
    if(c.mode==ModuleMode::strict) return false;
    auto p=unalias(c.aliases,canonical(raw)), i=canonical(c.instance), w=canonical(c.windows), s=canonical(c.steam);
    if(!evidence || p.empty() || i.empty() || w.empty() || s.empty()) return false;
#ifdef MUTANT_MODULE_ROOT
    i=s;
#endif
    if(within(p,i)) return true;
#ifndef MUTANT_MODULE_RELEASE_ROOT
    auto game=canonical(c.release_game);
    if(!game.empty()) {
#ifdef MUTANT_MODULE_RELEASE_WIDE
        game=game.substr(0,game.find_last_of(L'\\'));
#endif
        if(within(p,game))return true;
    }
#endif
#ifndef MUTANT_MODULE_STEAM_APPS_NONE
    // Another Steam app's own files (the owner's call, 2026-12-16): <library>\steamapps\common\<app>\..., in the game's
    // own library (the game folder is <library>\steamapps\common\<game>) or Steam's. A tester's frame limiter, installed as a
    // Steam app, put a dxgi.dll in the game folder that loads its framepacer.dll from that app's folder; refused, it crashed
    // the game. Inside an app's folder only: not steamapps\common itself, not another steamapps folder.
    {
        std::vector<std::wstring> commons{s+L"\\steamapps\\common"};
        auto game=canonical(c.release_game);const std::wstring tail=L"\\steamapps\\common";
        if(auto cut=game.find_last_of(L'\\');!game.empty()&&cut!=std::wstring::npos) {
            auto parent=game.substr(0,cut);
            if(parent.size()>tail.size()&&parent.compare(parent.size()-tail.size(),tail.size(),tail)==0)commons.push_back(parent);
        }
        for(auto& k:commons)if(within(p,k)&&p.find(L'\\',k.size()+1)!=std::wstring::npos)return true;
    }
#endif
    if(within(p,w+L"\\system32") || within(p,w+L"\\syswow64")) return true;
#ifndef MUTANT_MODULE_PACKAGE_NONE
    for(auto& k:c.packages) {
        auto root=unalias(c.aliases,canonical(k));
#ifdef MUTANT_MODULE_PACKAGE_WIDE
        root=root.substr(0,root.find_last_of(L'\\'));
#endif
        if(!root.empty() && within(p,root)) return true;
    }
#endif
    // DriverStore/FileRepository is inside System32 (not an arbitrary DriverStore).
    // Steam client code only: never steamapps, userdata, caches or arbitrary bin DLLs.
    auto at=p.find_last_of(L'\\'); auto dir=p.substr(0,at), base=p.substr(at+1);
#ifndef MUTANT_MODULE_DEFENDER
    // Defender's platform folder: ProgramData\Microsoft\Windows Defender\Platform\<version>\MpOav.dll
    // exactly. Not any ProgramData DLL, not another Defender file, not a deeper folder.
    {
        auto pd=canonical(c.program_data);
        const std::wstring platform=pd+L"\\microsoft\\windows defender\\platform\\";
        if(!pd.empty() && base==L"mpoav.dll" && dir.size()>platform.size() && dir.compare(0,platform.size(),platform)==0) {
            auto version=dir.substr(platform.size());
            bool ok=!version.empty() && version.find(L'\\')==std::wstring::npos;
            for(auto ch:version) if(!((ch>=L'0'&&ch<=L'9')||ch==L'.'||ch==L'-'||ch==L'_')) ok=false;
            if(ok) return true;
        }
    }
#else
    {auto pd=canonical(c.program_data); if(!pd.empty() && within(p,pd)) return true;}
#endif
    if((dir==s || dir==s+L"\\bin" || dir==s+L"\\bin\\win64") &&
        (base==L"steamclient64.dll" || base==L"tier0_s64.dll" || base==L"vstdlib_s64.dll" ||
         base==L"gameoverlayrenderer64.dll")) return true;
#ifndef MUTANT_MODULE_DISCORD
    if(discord_hook(p,canonical(c.local_app_data))) return true;
#else
    {auto local=canonical(c.local_app_data);if(!local.empty()&&within(p,local)) return true;}
#endif
#ifndef MUTANT_MODULE_OVERLAY
    if(overlay_hook(c,p,base)) return true;
#else
    if(base==L"graphics-hook64.dll"||base==L"rtsshooks64.dll"||base==L"medal-hook64.dll") return true;
#endif
    // The player's own additions for this copy: the exact file, with the same evidence as every other module.
#ifdef MUTANT_MODULE_EXTRA_ANY
    if(!c.extra.empty()) return true;
#endif
    for(auto& e:c.extra) {
#ifdef MUTANT_MODULE_EXTRA_FOLDER
        if(within(p,e.substr(0,e.find_last_of(L'\\')))) return true;
#endif
        if(p==e) return true;
    }
    return false;
#endif
}
bool parse_module_extra(const std::string& text,std::vector<std::wstring>& out) {
    out.clear();size_t at=0;
    while(at<=text.size()) {
        auto end=text.find('\n',at);if(end==std::string::npos)end=text.size();
        std::string line=text.substr(at,end-at);at=end+1;
        while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.pop_back();
        size_t lead=0;while(lead<line.size()&&(line[lead]==' '||line[lead]=='\t'))++lead;
        line.erase(0,lead);
        if(line.empty()||line[0]=='#')continue;
        std::wstring wide;for(unsigned char ch:line){if(ch<32||ch>126)return false;wide+=wchar_t(ch);}
        if(wide.find_first_of(L"*?\"<>|")!=std::wstring::npos)return false;
        auto p=canonical(wide);
#ifndef MUTANT_MODULE_EXTRA_NOT_DLL
        if(p.size()<8||p.compare(p.size()-4,4,L".dll"))return false;
#else
        if(p.empty())return false;
#endif
        auto slash=p.find_last_of(L'\\');if(slash==std::wstring::npos||slash<3)return false;   // a file in a drive's root is not a module anyone installs
        out.push_back(p);
    }
    return true;
}
bool loader_flags_allowed(const ModulePolicy& c,unsigned long flags) {
    if(c.mode==ModuleMode::log_only) return true;
#ifdef MUTANT_MODULE_FLAGS
    return true;
#else
    if(c.mode==ModuleMode::strict) return false;
    // allowlist: data-file (0x2), exclusive data-file (0x40), image-resource (0x20) and DONT_RESOLVE_DLL_REFERENCES (0x1)
    // all map the file without running its initializer or resolving its imports. The path itself must still pass
    // module_allowed. Code in a no-resolve image cannot reach an unhooked file API: its import slots hold names, not
    // addresses, so a call crashes first. Live 2026-11-01: the crypto stack loads System32\cryptnet.dll with 0x11
    // (no-resolve | LOAD_IGNORE_CODE_AUTHZ_LEVEL); refusing it ended the game after ~10 s twice.
    (void)flags; return true;
#endif
}
std::wstring module_request_path(const std::wstring& requested) {
#ifdef MUTANT_MODULE_NO_PREFIX
    return requested;   // the old behaviour: a prefixed driver request is refused and the game ends
#else
    auto sep=[](wchar_t ch){return ch==L'\\'||ch==L'/';};
#ifndef MUTANT_MODULE_DOUBLED
    // Only a drive path: the two leading separators of a UNC or prefixed name mean something.
    if(requested.size()>=3 && requested[1]==L':' && sep(requested[2])) {
        std::wstring plain;
        for(auto ch:requested) if(plain.empty() || !sep(ch) || !sep(plain.back())) plain+=ch;
        return plain;
    }
#endif
#ifdef MUTANT_MODULE_DOUBLED_ANY
    {   // separators collapsed in every path: a UNC or prefixed name loses what marks it
        std::wstring plain;
        for(auto ch:requested) if(plain.empty() || !sep(ch) || !sep(plain.back())) plain+=ch;
        return plain;
    }
#endif
    (void)sep;
#ifndef MUTANT_MODULE_ANY_PREFIX
    if(requested.size()<4 || requested.compare(0,4,L"\\\\?\\")!=0) return requested;
#endif
    auto split=split_namespace(requested);
    return split.kind==PathKind::drive?split.path:requested;
#endif
}
bool bound_system_module(const ModulePolicy& c,const std::wstring& path,const std::wstring& final) {
#ifdef MUTANT_MODULE_BOUND_OFF
    (void)c;(void)path;(void)final;return false;
#else
    auto p=canonical(path),f=canonical(final),w=canonical(c.windows),pf=canonical(c.program_files);
#ifndef MUTANT_MODULE_BOUND_UNPACKAGED
    if(c.packages.empty()) return false;
#endif
    if(p.empty()||f.empty()||w.empty()||pf.empty()) return false;
    auto at=p.find_last_of(L'\\');
    if(p.substr(0,at)!=w+L"\\system32") return false;
    const auto name=p.substr(at);   // with its separator
    const std::wstring apps=pf+L"\\windowsapps\\", publisher=L"_x64__8wekyb3d8bbwe";
#ifndef MUTANT_MODULE_BOUND_ANY_PACKAGE
    const std::wstring family=L"microsoft.gamingservices_";
#else
    const std::wstring family=L"";
#endif
    if(f.size()<=apps.size()+family.size()+name.size()||f.compare(0,apps.size()+family.size(),apps+family)!=0) return false;
    if(f.compare(f.size()-name.size(),name.size(),name)!=0) return false;
    auto folder=f.substr(apps.size(),f.size()-name.size()-apps.size());
#ifndef MUTANT_MODULE_BOUND_DEEP
    if(folder.find(L'\\')!=std::wstring::npos) return false;
#endif
    return folder.size()>family.size()+publisher.size()&&folder.compare(folder.size()-publisher.size(),publisher.size(),publisher)==0;
#endif
}
const wchar_t* module_refusal_reason(const ModulePolicy& c,const std::wstring& path,bool request_valid,bool evidence) {
    if(c.mode==ModuleMode::strict) return L"strict mode";
#ifndef MUTANT_MODULE_REASON
    if(!request_valid || canonical(path).empty()) return L"path form not accepted";
    if(!evidence) return L"file not confirmed (link, alias or unreadable)";
#else
    (void)path;(void)request_valid;(void)evidence;
#endif
    return L"not on the list";
}
bool is_api_set_name(const std::wstring& r) {
    if(r.find_first_of(L"\\/:")!=std::wstring::npos) return false;
    std::wstring l; for(auto ch:r) l+=(ch>=L'A'&&ch<=L'Z')?wchar_t(ch+32):ch;
    return l.size()>11 && (l.compare(0,11,L"api-ms-win-")==0 || l.compare(0,11,L"ext-ms-win-")==0);
}
RequestAction classify_request(const ModulePolicy& c,const std::wstring& requested,bool already_loaded,bool file_exists) {
    if(c.mode==ModuleMode::log_only || already_loaded) return RequestAction::policy;
#ifdef MUTANT_MODULE_REQUEST
    return RequestAction::policy; // api-set names and absent files reach the policy and end the process
#else
    if((c.mode==ModuleMode::allowlist||c.mode==ModuleMode::allowlist_closed) && is_api_set_name(requested)) return RequestAction::api_set_forward;
    if(!file_exists) return RequestAction::not_found;
    return RequestAction::policy;
#endif
}
Refusal refusal(ModuleMode mode,ModulePhase phase) {
#ifdef MUTANT_MODULE_REFUSED_STAYS
    (void)mode;(void)phase;return Refusal::fail_load;
#elif defined(MUTANT_MODULE_STRICT_GOES_ON)
    (void)mode;return phase==ModulePhase::request?Refusal::fail_load:phase==ModulePhase::noticed?Refusal::tolerate:Refusal::end_process;
#else
    if(mode==ModuleMode::strict||mode==ModuleMode::log_only) return Refusal::end_process;
    if(phase==ModulePhase::request) return Refusal::fail_load;
#ifndef MUTANT_MODULE_NOTICED_ENDS
    if(phase==ModulePhase::noticed&&mode==ModuleMode::allowlist) return Refusal::tolerate;
#endif
#ifdef MUTANT_MODULE_CLOSED_OPEN
    if(phase==ModulePhase::noticed) return Refusal::tolerate;
#endif
#ifdef MUTANT_MODULE_LOADED_GOES_ON
    if(phase==ModulePhase::loaded) return Refusal::tolerate;
#endif
    return Refusal::end_process;
#endif
}
bool module_event(const ModulePolicy& c,const std::wstring& p,bool evidence,bool existing,
                  ModulePhase phase,const std::function<void(bool)>& audit,
                  const std::function<void()>& patch) {
    bool allowed=existing || module_allowed(c,p,evidence);
    audit(allowed);
    if(!allowed) {
        if(refusal(c.mode,phase)!=Refusal::tolerate) return false;
#ifndef MUTANT_MODULE_FOREIGN_UNPATCHED
        patch();
#endif
        return true;
    }
#ifndef MUTANT_MODULE_PATCH
    if(phase==ModulePhase::loaded||phase==ModulePhase::noticed) patch();
#else
    (void)phase;(void)patch;
#endif
    return true;
}
}
