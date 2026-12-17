#include "module_policy.h"
#include <fstream>
#include <iostream>
#include <vector>
#include "../common/test_support.h"
using namespace redirect;
int main(int argc,char** argv) {
    ModulePolicy c{ModuleMode::allowlist,L"c:\\lab\\s0",L"c:\\windows",L"c:\\steam",L"c:\\programdata"};
    for(auto p:{L"C:/WINDOWS/System32/d3d12.dll",L"c:\\windows\\syswow64\\x.dll",
                L"c:\\windows\\system32\\driverstore\\filerepository\\gpu\\driver.dll",
                L"c:\\lab\\s0\\steam_api64.dll",L"c:\\steam\\steamclient64.dll",
                L"c:\\steam\\bin\\win64\\tier0_s64.dll"}) CHECK(module_allowed(c,p,true));
    for(auto p:{L"c:\\windows2\\system32\\x.dll",L"c:\\lab\\s01\\x.dll",
                L"c:\\steam\\steamapps\\x.dll",L"c:\\steam\\userdata\\steamclient64.dll",
                L"c:\\steam\\bin\\evil.dll",L"c:\\windows\\driverstore\\x.dll",
                L"c:\\lab\\s0\\..\\evil.dll",L"c:\\lab\\S0~1\\x.dll",L"\\\\server\\s0\\x.dll",
                L"x.dll",L"c:x.dll",L"\\\\?\\c:\\windows\\system32\\x.dll"}) CHECK(!module_allowed(c,p,true));
    CHECK(!module_allowed(c,L"c:\\windows\\system32\\junction\\x.dll",false));
    {
        auto release=c;
        release.instance=L"c:\\users\\p\\local\\openstrand";
        release.release_game=L"c:\\steam\\steamapps\\common\\ds";
        CHECK(module_allowed(release,L"c:\\steam\\steamapps\\common\\ds\\bink2w64.dll",true));
        CHECK(!module_allowed(release,L"c:\\steam\\steamapps\\common\\ds\\bink2w64.dll",false));
        // Other Steam apps' own folders are admitted (the owner's call, 2026-12-16), with evidence, inside an app's folder only.
        CHECK(module_allowed(release,L"c:\\steam\\steamapps\\common\\other\\bink2w64.dll",true));
        CHECK(module_allowed(release,L"c:\\steam\\steamapps\\common\\ds2\\bink2w64.dll",true));
        CHECK(!module_allowed(release,L"c:\\steam\\steamapps\\common\\ds2\\bink2w64.dll",false));
        CHECK(!module_allowed(release,L"c:\\steam\\steamapps\\common\\loose.dll",true));
        CHECK(!module_allowed(release,L"c:\\steam\\steamapps\\workshop\\content\\x.dll",true));
        // A game copy outside any Steam library: its folder is admitted wholly, its siblings are not.
        auto copy=c;copy.release_game=L"d:\\games\\ds";copy.steam=L"c:\\steam";
        CHECK(module_allowed(copy,L"d:\\games\\ds\\bink2w64.dll",true));
        CHECK(!module_allowed(copy,L"d:\\games\\other\\x.dll",true)&&!module_allowed(copy,L"d:\\games\\x.dll",true));
        // The game in another library (a tester's W:\SteamLibrary, 2026-12-16): that library's apps too; a third library is not known.
        auto lib=c;lib.release_game=L"W:\\SteamLibrary\\steamapps\\common\\DEATH STRANDING DIRECTORS CUT";
        CHECK(module_allowed(lib,L"W:\\SteamLibrary\\steamapps\\common\\framepacer\\framepacer.dll",true));
        CHECK(module_allowed(lib,L"c:\\steam\\steamapps\\common\\tool\\x.dll",true));
        CHECK(!module_allowed(lib,L"X:\\Lib\\steamapps\\common\\tool\\x.dll",true)&&!module_allowed(lib,L"W:\\SteamLibrary\\x.dll",true));
        // The Xbox app's copy: the game's package path is a junction to its install folder, and its C++ runtime is a framework
        // package beside it. Both admitted (with evidence), the rest of WindowsApps and the junction's neighbours are not.
        auto xbox=c;xbox.release_game=L"c:\\xboxgames\\dsdc\\content";
        xbox.aliases={{L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj",L"C:\\XboxGames\\DSDC\\Content"}};
        xbox.packages={L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj",
                       L"C:\\Program Files\\WindowsApps\\Microsoft.VCLibs.140.00.UWPDesktop_14.0.33728.0_x64__8wekyb3d8bbwe"};
        CHECK(module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\\XCurl.dll",true));
        CHECK(module_allowed(xbox,L"C:\\XboxGames\\DSDC\\Content\\nvngx_dlss.dll",true));
        CHECK(module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\Microsoft.VCLibs.140.00.UWPDesktop_14.0.33728.0_x64__8wekyb3d8bbwe\\VCRUNTIME140.dll",true));
        CHECK(!module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\Microsoft.VCLibs.140.00.UWPDesktop_14.0.33728.0_x64__8wekyb3d8bbwe\\VCRUNTIME140.dll",false));
        CHECK(!module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\Other.App_1.0.0.0_x64__abc\\x.dll",true));
        CHECK(!module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\x.dll",true)&&!module_allowed(xbox,L"C:\\XboxGames\\DSDC\\x.dll",true));
        CHECK(!module_allowed(xbox,L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyjX\\x.dll",true));
        // The Gaming Runtime, bound into System32 for a packaged game: its final path in Gaming Services' package is the
        // evidence for the System32 path (live 2026-12-17: refused, the game ended). Nothing wider.
        {auto gs=xbox;gs.windows=L"C:\\Windows";gs.program_files=L"C:\\Program Files";
         const std::wstring sys=L"C:\\Windows\\System32\\xgameruntime.dll",
             bound=L"C:\\Program Files\\WindowsApps\\Microsoft.GamingServices_39.120.8001.0_x64__8wekyb3d8bbwe\\xgameruntime.dll";
         CHECK(bound_system_module(gs,sys,bound));
         CHECK(bound_system_module(gs,L"c:\\windows\\system32\\XGameRuntime.dll",L"c:\\program files\\windowsapps\\microsoft.gamingservices_39.120.8001.0_x64__8wekyb3d8bbwe\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Program Files\\WindowsApps\\Microsoft.GamingServices_39.120.8001.0_x64__8wekyb3d8bbwe\\other.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Program Files\\WindowsApps\\Other.App_1.0.0.0_x64__8wekyb3d8bbwe\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Program Files\\WindowsApps\\Microsoft.GamingServices_39.120.8001.0_x64__abcdefgh\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Program Files\\WindowsApps\\Microsoft.GamingServices_39.120.8001.0_x64__8wekyb3d8bbwe\\sub\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Program Files\\WindowsApps\\Microsoft.GamingServices_1_x64__8wekyb3d8bbwe\\Other_x64__8wekyb3d8bbwe\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,sys,L"C:\\Users\\x\\Microsoft.GamingServices_1_x64__8wekyb3d8bbwe\\xgameruntime.dll"));
         CHECK(!bound_system_module(gs,L"C:\\Windows\\System32\\sub\\xgameruntime.dll",bound));
         CHECK(!bound_system_module(gs,L"C:\\Other\\xgameruntime.dll",bound));
         auto plain=gs;plain.packages.clear();CHECK(!bound_system_module(plain,sys,bound));   // a game without a package
        }
        {auto game=xbox;game.packages.clear();   // the game's own folder by its package path: admitted as the install folder
         CHECK(module_allowed(game,L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\\XCurl.dll",true));}
        {auto none=xbox;none.packages.clear();none.aliases.clear();none.release_game=L"";
         CHECK(!module_allowed(none,L"C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\\XCurl.dll",true));}
        auto strict=lib;strict.mode=ModuleMode::strict;CHECK(!module_allowed(strict,L"W:\\SteamLibrary\\steamapps\\common\\framepacer\\framepacer.dll",true));
    }
    // Prefixed requests (live 2026-11-07: the new NVIDIA driver loads nvwgf2um.dll as \\?\C:\...): checked in plain form.
    {
        auto nv=module_request_path(L"\\\\?\\C:\\WINDOWS\\System32\\DriverStore\\FileRepository\\nvmdi.inf_amd64_c8fe3aa22cae8673\\nvwgf2um.dll");
        CHECK(nv==L"C:\\WINDOWS\\System32\\DriverStore\\FileRepository\\nvmdi.inf_amd64_c8fe3aa22cae8673\\nvwgf2um.dll");
        CHECK(module_allowed(c,nv,true));
        CHECK(!module_allowed(c,module_request_path(L"\\\\?\\c:\\steam\\bin\\evil.dll"),true));     // stripped, still refused
        CHECK(!module_allowed(c,module_request_path(L"\\\\?\\c:\\lab\\s0\\..\\evil.dll"),true));  // traversal after the prefix
        for(auto p:{L"\\\\.\\c:\\windows\\system32\\x.dll",L"\\\\?\\UNC\\server\\share\\x.dll",
                    L"\\\\?\\GLOBALROOT\\Device\\HarddiskVolume1\\windows\\system32\\x.dll",L"\\\\?\\c:"}) {
            CHECK(module_request_path(p)==p);CHECK(!module_allowed(c,module_request_path(p),true));
        }
        CHECK(module_request_path(L"c:\\windows\\system32\\x.dll")==L"c:\\windows\\system32\\x.dll");
    }
    // Repeated separators in a drive path (a tester's log, 2026-12-01: the Intel driver's igxess2.dll).
    {
        const std::wstring driver=L"C:\\Windows\\System32\\DriverStore\\FileRepository\\iigd_dch_d.inf_amd64_c97642900856f9fd\\";
        CHECK(!module_allowed(c,driver+L"\\igxess2.dll",true));   // the raw form: why it was refused
        CHECK(module_request_path(driver+L"\\igxess2.dll")==driver+L"igxess2.dll");
        CHECK(module_allowed(c,module_request_path(driver+L"\\igxess2.dll"),true));
        CHECK(module_allowed(c,module_request_path(L"C:\\\\Windows//System32\\/\\x.dll"),true));
        CHECK(!module_allowed(c,module_request_path(driver+L"\\igxess2.dll"),false));   // the file still has to be confirmed
        for(auto p:{L"C:\\Windows\\System32\\\\..\\x.dll",L"C:\\Windows\\System32\\.\\\\x.dll",L"C:\\\\Windows\\Temp\\\\x.dll",
                    L"C:\\lab\\S0~1\\\\x.dll",L"C:\\Windows\\System32\\\\x.dll:stream"}) CHECK(!module_allowed(c,module_request_path(p),true));
        for(auto p:{L"\\\\server\\share\\\\x.dll",L"\\\\.\\c:\\windows\\system32\\\\x.dll",L"c:x\\\\y.dll",L"x\\\\y.dll",L"\\\\c:\\windows\\system32\\x.dll"}) {
            CHECK(module_request_path(p)==p);CHECK(!module_allowed(c,module_request_path(p),true));
        }
        // After \\?\ Windows takes the path literally, so a doubled separator there names no file.
        CHECK(!module_allowed(c,module_request_path(L"\\\\?\\C:\\Windows\\System32\\\\x.dll"),true));
    }
    // The reason in the log.
    {
        auto why=[&](const std::wstring& p,bool valid,bool evidence){return std::wstring(module_refusal_reason(c,p,valid,evidence));};
        CHECK(why(L"c:\\windows\\system32\\\\x.dll",true,true)==L"path form not accepted");
        CHECK(why(L"c:\\windows\\system32\\x.dll",false,false)==L"path form not accepted");
        CHECK(why(L"c:\\windows\\system32\\x.dll",true,false)==L"file not confirmed (link, alias or unreadable)");
        CHECK(why(L"c:\\other\\x.dll",true,true)==L"not on the list");
        auto strict=c;strict.mode=ModuleMode::strict;
        CHECK(std::wstring(module_refusal_reason(strict,L"c:\\x.dll",true,true))==L"strict mode");
    }
    // Defender platform module: exactly <ProgramData>\Microsoft\Windows Defender\Platform\<version>\MpOav.dll.
    CHECK(module_allowed(c,L"C:\\ProgramData\\Microsoft\\Windows Defender\\Platform\\4.18.26100.4-0\\MpOav.dll",true));
    for(auto p:{L"c:\\programdata\\evil\\mpoav.dll",L"c:\\programdata\\x.dll",
                L"c:\\programdata\\microsoft\\windows defender\\platform\\4.18\\other.dll",
                L"c:\\programdata\\microsoft\\windows defender\\platform\\mpoav.dll",
                L"c:\\programdata\\microsoft\\windows defender\\platform\\4.18\\sub\\mpoav.dll",
                L"c:\\programdata\\microsoft\\windows defender\\platform\\evil\\mpoav.dll",
                L"c:\\programdata\\microsoft\\windows defender\\platform\\4.18.1\\mpoav.dll.exe"}) CHECK(!module_allowed(c,p,true));
    CHECK(!module_allowed(c,L"c:\\programdata\\microsoft\\windows defender\\platform\\4.18\\mpoav.dll",false));
    // Negatives that a wrong-root or allow-everything build would admit.
    for(auto p:{L"c:\\users\\someone\\downloads\\evil.dll",L"c:\\users\\someone\\appdata\\local\\temp\\x.dll",
                L"c:\\steam\\steamapps\\downloading\\1850570\\bink2w64.dll",L"c:\\steam\\config\\x.dll",   // in Steam, not an app's folder
                L"c:\\program files\\x\\y.dll",L"c:\\windows\\temp\\x.dll",L"c:\\windows\\x.dll"}) CHECK(!module_allowed(c,p,true));
    // Every module of the live log-only run (136 paths) passes with the instance, Windows, Steam and ProgramData
    // roots of that machine. Observed system paths may differ from the lexical form only in case.
    {
        ModulePolicy live{ModuleMode::allowlist,L"C:\\Games\\DSCoop\\s0",L"C:\\WINDOWS",L"C:\\Program Files (x86)\\Steam",L"C:\\ProgramData"};
        std::ifstream in(argc>1?argv[1]:"module_fixture.txt"); std::string line; size_t count=0;
        while(std::getline(in,line)) {
            if(line.empty()) continue;
            std::wstring w(line.begin(),line.end()); ++count;
            if(!module_allowed(live,w,true)) {++failures;std::wcerr<<L"fixture path refused: "<<w<<L"\n";}
            if(module_allowed(live,w,false)) {++failures;std::wcerr<<L"fixture path admitted without evidence: "<<w<<L"\n";}
        }
        if(count!=136) {++failures;std::cerr<<"fixture has "<<count<<" paths, expected 136\n";}
    }
    // Request classification before the policy: API-set names and files that do not exist cannot execute code.
    CHECK(is_api_set_name(L"api-ms-win-core-winrt-l1-1-0.dll") && is_api_set_name(L"EXT-MS-WIN-core-resourcepolicy-l1-1-0.dll"));
    CHECK(!is_api_set_name(L"c:\\x\\api-ms-win-evil.dll") && !is_api_set_name(L"api-ms-win-x/..\\y.dll") && !is_api_set_name(L"apix.dll"));
    CHECK(classify_request(c,L"ext-ms-win-core-resourcepolicy-l1-1-0.dll",false,false)==RequestAction::api_set_forward);
    CHECK(classify_request(c,L"hkCompatFormats.dll",false,false)==RequestAction::not_found);
    {   // Discord's overlay and clips hook, injected into the running game: its own files in its own folders, nothing else there.
        auto d=c;d.local_app_data=L"C:\\Users\\Ann\\AppData\\Local";const std::wstring hook=L"C:\\Users\\Ann\\AppData\\Local\\Discord\\app-1.0.9268\\modules\\discord_hook-1\\discord_hook\\2fa3c2c144e226\\";
        CHECK(module_allowed(d,hook+L"DiscordHook64.dll",true)&&module_allowed(d,hook+L"discord_overlay_sdk_x64.dll",true));
        CHECK(!module_allowed(d,hook+L"DiscordHook64.dll",false)&&!module_allowed(c,hook+L"DiscordHook64.dll",true));
        CHECK(module_allowed(d,L"c:\\users\\ann\\appdata\\local\\discordptb\\app-1.0.1\\modules\\discord_hook-2\\discord_hook\\ab\\discordhook64.dll",true));
        CHECK(module_allowed(d,L"c:\\users\\ann\\appdata\\local\\discordcanary\\app-1\\modules\\discord_hook-1\\discord_hook\\ab\\discordhook64.dll",true));
        for(auto bad:{L"DiscordHook.dll",L"other.dll",L"DiscordHookHelper64.exe",L"x\\DiscordHook64.dll"})CHECK(!module_allowed(d,hook+bad,true));
        for(auto bad:{L"C:\\Users\\Ann\\AppData\\Local\\Evil\\app-1\\modules\\discord_hook-1\\discord_hook\\ab\\DiscordHook64.dll",
                      L"C:\\Users\\Ann\\AppData\\Local\\Discord\\app-x\\modules\\discord_hook-1\\discord_hook\\ab\\DiscordHook64.dll",
                      L"C:\\Users\\Ann\\AppData\\Local\\Discord\\app-1\\modules\\discord_voice-1\\discord_hook\\ab\\DiscordHook64.dll",
                      L"C:\\Users\\Ann\\AppData\\Local\\Discord\\app-1\\modules\\discord_hook-1\\discord_hook\\zz\\DiscordHook64.dll",
                      L"C:\\Users\\Bob\\AppData\\Local\\Discord\\app-1\\modules\\discord_hook-1\\discord_hook\\ab\\DiscordHook64.dll",
                      L"C:\\Users\\Ann\\AppData\\Local\\evil.dll"})CHECK(!module_allowed(d,bad,true));
        auto strict=d;strict.mode=ModuleMode::strict;CHECK(!module_allowed(strict,hook+L"DiscordHook64.dll",true));}
    {   // Overlay and capture hooks (OBS, RivaTuner, Medal): their own file names under the four install roots, nowhere else.
        auto d=c;d.windows=L"c:\\windows";d.local_app_data=L"C:\\Users\\Ann\\AppData\\Local";d.program_files=L"C:\\Program Files";d.program_files_x86=L"C:\\Program Files (x86)";
        d.program_data=L"C:\\ProgramData";d.steam=L"C:\\Program Files (x86)\\Steam";d.release_game=L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\DEATH STRANDING DIRECTORS CUT";d.instance=L"C:\\Users\\Ann\\AppData\\Local\\OpenStrand";
        auto bare=d;bare.program_data.clear();bare.program_files.clear();bare.program_files_x86.clear();bare.local_app_data.clear();   // no roots
        for(auto good:{L"C:\\ProgramData\\obs-studio-hook\\graphics-hook64.dll",L"c:\\programdata\\OBS-Studio-Hook\\Graphics-Hook64.DLL",
                       L"C:\\Program Files\\obs-studio\\data\\obs-plugins\\win-capture\\graphics-hook64.dll",L"C:\\Program Files (x86)\\obs-studio\\data\\obs-plugins\\win-capture\\graphics-hook64.dll",
                       L"C:\\Users\\Ann\\AppData\\Local\\Programs\\streamlabs-desktop\\resources\\data\\obs-plugins\\win-capture\\graphics-hook64.dll",
                       L"C:\\Program Files (x86)\\RivaTuner Statistics Server\\Hooks\\RTSSHooks64.dll",L"C:\\Program Files\\RivaTuner Statistics Server\\Hooks\\rtsshooks64.dll",
                       L"C:\\Users\\Ann\\AppData\\Local\\Medal\\app-4.2\\medal-hook64.dll",L"C:\\Users\\Ann\\AppData\\Local\\Medal\\app-4.2\\MedalOverlay.dll",L"C:\\ProgramData\\Medal\\medalcapture.dll"}) {
            CHECK(module_allowed(d,good,true));CHECK(!module_allowed(d,good,false));CHECK(!module_allowed(bare,good,true));   // evidence; and not without the roots
            auto strict=d;strict.mode=ModuleMode::strict;CHECK(!module_allowed(strict,good,true));}
        for(auto bad:{L"C:\\ProgramData\\obs-studio-hook\\evil.dll",L"C:\\ProgramData\\obs-studio-hook\\graphics-hook32.dll",L"C:\\ProgramData\\obs-studio-hook\\graphics-hook64.dll.dll",
                      L"C:\\Users\\Ann\\AppData\\Roaming\\obs\\graphics-hook64.dll",
                      L"C:\\Users\\Bob\\AppData\\Local\\Medal\\medal-hook64.dll.exe",L"C:\\Users\\Ann\\Downloads\\graphics-hook64.dll",L"C:\\Games\\graphics-hook64.dll",L"D:\\ProgramData\\obs-studio-hook\\graphics-hook64.dll",
                      L"C:\\Users\\Ann\\AppData\\Local\\Other\\medalx.dll",L"C:\\Users\\Ann\\AppData\\Local\\Medalist\\medal-x.dll",L"C:\\Users\\Ann\\AppData\\Local\\Medal\\notmedal.dll",L"C:\\Users\\Ann\\AppData\\Local\\Medal\\medal.dll",
                      L"C:\\Program Files\\Medal\\medalx.dll",L"C:\\Windows\\Temp\\rtsshooks64.dll",L"C:\\lab\\s1\\graphics-hook64.dll"})CHECK(!module_allowed(d,bad,true));
        for(auto app:{L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Other\\graphics-hook64.dll",L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Other\\rtsshooks64.dll"})
            CHECK(module_allowed(d,app,true));   // not as overlay hooks: as another Steam app's files
        {auto lab=d;lab.instance=L"c:\\lab\\s0";CHECK(!module_allowed(lab,L"c:\\lab\\s1\\graphics-hook64.dll",true));}   // the instance's sibling, outside the roots
        auto none=d;none.program_files.clear();none.program_files_x86.clear();CHECK(!module_allowed(none,L"C:\\Program Files\\obs-studio\\data\\obs-plugins\\win-capture\\graphics-hook64.dll",true));
    }
    {   // The player's extra modules for this copy: the exact file only, with evidence like any other module.
        std::vector<std::wstring> extra;
        CHECK(parse_module_extra("# my input method\r\n\r\n  C:\\Program Files\\Vendor\\IME\\x64\\Ime.DLL  \r\nD:/tools/overlay/hook64.dll\n",extra));
        CHECK(extra.size()==2&&extra[0]==L"c:\\program files\\vendor\\ime\\x64\\ime.dll"&&extra[1]==L"d:\\tools\\overlay\\hook64.dll");
        auto with=c;with.extra=extra;
        const wchar_t* ime=L"C:\\Program Files\\Vendor\\IME\\x64\\ime.dll";
        CHECK(!module_allowed(c,ime,true));CHECK(module_allowed(with,ime,true));CHECK(!module_allowed(with,ime,false));
        CHECK(!module_allowed(with,L"c:\\program files\\vendor\\ime\\x64\\other.dll",true));
        CHECK(!module_allowed(with,L"c:\\program files\\vendor\\ime\\x64\\ime.dll.dll",true));
        CHECK(!module_allowed(with,L"c:\\program files\\vendor\\ime\\ime.dll",true));
        CHECK(!module_allowed(with,L"c:\\tools\\overlay\\hook64.dll",true));
        auto strict=with;strict.mode=ModuleMode::strict;CHECK(!module_allowed(strict,ime,true));
        CHECK(parse_module_extra("",extra)&&extra.empty());CHECK(parse_module_extra("# nothing\n\n",extra)&&extra.empty());
        for(auto bad:{"ime.dll","..\\ime.dll","C:\\Program Files\\Vendor","C:\\Program Files\\Vendor\\","C:\\Program Files\\Vendor\\*.dll","C:\\x\\ime.exe",
                      "C:\\ime.dll","\\\\server\\share\\ime.dll","C:\\x\\..\\y\\ime.dll","C:\\x\\im\xc3\xa9.dll","C:\\x\\a.dll\nnot a path"})
            CHECK(!parse_module_extra(bad,extra));
        // No cap on the number of entries.
        std::string many;for(size_t i=0;i<200;++i)many+="C:\\x\\m"+std::to_string(i)+".dll\n";CHECK(parse_module_extra(many,extra)&&extra.size()==200);
    }
    // A refused request fails the load and the game goes on; what the game's own request brought from elsewhere ends it;
    // a module only noticed (injected from outside) is tolerated for a player and ends a closed test copy.
    for(auto m:{ModuleMode::allowlist,ModuleMode::allowlist_closed}){CHECK(refusal(m,ModulePhase::request)==Refusal::fail_load);CHECK(refusal(m,ModulePhase::loaded)==Refusal::end_process&&refusal(m,ModulePhase::mapped)==Refusal::end_process);}
    CHECK(refusal(ModuleMode::allowlist,ModulePhase::noticed)==Refusal::tolerate&&refusal(ModuleMode::allowlist_closed,ModulePhase::noticed)==Refusal::end_process);
    // strict stays as closed as it was: any refusal ends the process.
    for(auto phase:{ModulePhase::request,ModulePhase::mapped,ModulePhase::loaded,ModulePhase::noticed})CHECK(refusal(ModuleMode::strict,phase)==Refusal::end_process);
    {   // The closed list admits what the open one does.
        auto closed=c;closed.mode=ModuleMode::allowlist_closed;CHECK(module_allowed(closed,L"c:\\windows\\system32\\x.dll",true)&&!module_allowed(closed,L"c:\\evil.dll",true));
        CHECK(classify_request(closed,L"api-ms-win-core-x-l1-1-0.dll",false,false)==RequestAction::api_set_forward);}
    CHECK(classify_request(c,L"c:\\lab\\s0\\x.dll",false,true)==RequestAction::policy);
    CHECK(classify_request(c,L"x.dll",true,false)==RequestAction::policy);
    {auto s=c;s.mode=ModuleMode::strict; CHECK(classify_request(s,L"api-ms-win-core-x-l1-1-0.dll",false,false)==RequestAction::not_found);}
    CHECK(loader_flags_allowed(c,0x2) && loader_flags_allowed(c,0x40) && loader_flags_allowed(c,0x20) && loader_flags_allowed(c,0x1) && loader_flags_allowed(c,0x3) && loader_flags_allowed(c,0x11));
    {auto s=c;s.mode=ModuleMode::strict; CHECK(!loader_flags_allowed(s,0x2));}
    {auto s=c;s.mode=ModuleMode::log_only; CHECK(loader_flags_allowed(s,0x1));}
    {auto s=c;s.mode=ModuleMode::log_only; CHECK(classify_request(s,L"hkCompatFormats.dll",false,false)==RequestAction::policy);}
    // Fake loader: request, mapped dependency, successful return. The patch callback
    // is the observable effect, not a log assertion.
    std::vector<int> events; bool patched=false;
    auto audit=[&](bool allowed){events.push_back(allowed?1:0);};
    auto patch=[&](){patched=true;events.push_back(2);};
    CHECK(module_event(c,L"c:\\lab\\s0\\x.dll",true,false,ModulePhase::request,audit,patch));
    CHECK(!patched);
    CHECK(module_event(c,L"c:\\lab\\s0\\x.dll",true,false,ModulePhase::loaded,audit,patch));
    CHECK(patched && events==std::vector<int>({1,1,2}));
    patched=false;events.clear();
    CHECK(!module_event(c,L"c:\\evil.dll",true,false,ModulePhase::mapped,audit,patch));
    CHECK(!patched && events==std::vector<int>({0}));
    {   // Injected and not on the list: recorded as refused by the list, the proxy's rules put on it, the game goes on.
        patched=false;events.clear();CHECK(module_event(c,L"c:\\tools\\overlay.dll",true,false,ModulePhase::noticed,audit,patch));CHECK(patched&&events==std::vector<int>({0,2}));
        patched=false;events.clear();CHECK(module_event(c,L"c:\\lab\\s0\\x.dll",true,false,ModulePhase::noticed,audit,patch));CHECK(patched&&events==std::vector<int>({1,2}));
        auto closed=c;closed.mode=ModuleMode::allowlist_closed;patched=false;events.clear();CHECK(!module_event(closed,L"c:\\tools\\overlay.dll",true,false,ModulePhase::noticed,audit,patch));CHECK(!patched);
        patched=false;CHECK(!module_event(c,L"c:\\tools\\overlay.dll",true,false,ModulePhase::loaded,audit,patch));CHECK(!patched);}
    c.mode=ModuleMode::strict;
    CHECK(!module_allowed(c,L"c:\\windows\\system32\\x.dll",true));
    CHECK(module_event(c,L"c:\\windows\\system32\\x.dll",true,true,ModulePhase::loaded,audit,patch));
    c.mode=ModuleMode::log_only;patched=false;
    CHECK(module_event(c,L"relative.dll",false,false,ModulePhase::loaded,audit,patch));CHECK(patched);
    if(failures) std::cerr<<failures<<" module policy/event failures\n";
    return failures?1:0;
}
