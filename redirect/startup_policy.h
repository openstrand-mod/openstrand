#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <cstdint>
#include "redirect.h"
#include "../common/utf8.h"
#include "../mod/build_stamps.h"

// The release proxy is inert without an explicit, short-lived launcher ticket.
// Explicit environment configuration always selects the existing lab path.
namespace release_startup {
enum class Mode { passthrough, environment, ticket };
using Values = std::map<std::string,std::string>;
inline const char* const Keys[] = {
    "COOP_MODULE_INSTANCE", "COOP_REDIRECT_INSTANCE", "COOP_REDIRECT_STEAM",
    "COOP_REAL_LOCAL", "COOP_REAL_ROAMING", "COOP_REAL_DOCUMENTS", "COOP_REAL_SAVEDGAMES",
    "COOP_MODULE_POLICY", "COOP_NETWORK_POLICY", "COOP_NETWORK_PEERS"
};
// Not one of Keys: a co-op ticket holds it only when the player turned the game's own online service on (docs/design/online-coop.md), with the value "1".
inline const char* const GameService = "COOP_GAME_SERVICE";
// Ticket values are UTF-8 (../common/utf8.h): a data or game folder under C:\Users\José or D:\Spiele\Ä is spelled
// exactly. Throws on bytes that are not UTF-8.
inline std::wstring wide(const std::string& s) {
#ifdef MUTANT_TICKET_LATIN1
    return {s.begin(),s.end()};   // the old reading: one byte, one character
#else
    return unicode::wide(s);
#endif
}
inline Values parse(const std::string& text) {
    if(text.size()>16384) throw std::runtime_error("launcher ticket too large");
    Values out;
    size_t at=0;
    while(at<text.size()) {
        auto end=text.find('\n',at);if(end==std::string::npos)end=text.size();
        auto line=text.substr(at,end-at);at=end+1;
        auto eq=line.find('=');
        if(eq==std::string::npos||!eq||eq+1==line.size())throw std::runtime_error("invalid launcher ticket");
        for(unsigned char c:line)if(c<32||c==127)throw std::runtime_error("ticket line holds a control character");
#ifndef MUTANT_TICKET_ANY_BYTES
        std::wstring text;if(!unicode::decode(line,text))throw std::runtime_error("ticket requires UTF-8 text");
#endif
        auto key=line.substr(0,eq);bool known=key=="target"||key=="expires"||key==GameService;
        for(auto k:Keys)known|=key==k;
        if(!known||!out.emplace(key,line.substr(eq+1)).second)throw std::runtime_error("duplicate/unknown ticket field");
    }
    return out;
}
// Not expired, and for this executable.
inline bool fresh(const Values& v,const std::wstring& exe,uint64_t now) {
        auto time=v.at("expires");
        if(time.empty()||time.size()>12||time.find_first_not_of("0123456789")!=std::string::npos)return false;
        auto expires=std::stoull(time);
#ifndef MUTANT_TICKET_EXPIRY
        if(expires<now||expires-now>180)return false;
#else
        (void)expires;(void)now;
#endif
        auto target=redirect::canonical(wide(v.at("target")));
#ifndef MUTANT_TICKET_TARGET
        if(target.empty()||target!=redirect::canonical(exe))return false;
#else
        (void)exe;
#endif
        return true;
}
inline bool valid(const Values& v,const std::wstring& exe,uint64_t now) {
    try {
        const auto service=v.find(GameService);
#ifndef MUTANT_TICKET_SERVICE_ANY
        if(service!=v.end()&&service->second!="1")return false;
#endif
        if(v.size()!=(service==v.end()?12u:13u)||!fresh(v,exe,now))return false;
        for(auto k:Keys)if(v.at(k).empty())return false;
        auto root=redirect::canonical(wide(v.at("COOP_MODULE_INSTANCE")));
        if(root.empty()||redirect::canonical(wide(v.at("COOP_REDIRECT_INSTANCE")))!=root+L"\\redirect-data")return false;
#ifndef MUTANT_TICKET_NETWORK
        if(v.at("COOP_NETWORK_POLICY")!="enforce"||v.at("COOP_MODULE_POLICY")!="allowlist")return false;
#endif
        // Redirect roots must be real absolute folders, never inside our output.
        for(auto k:{"COOP_REAL_LOCAL","COOP_REAL_ROAMING","COOP_REAL_DOCUMENTS","COOP_REAL_SAVEDGAMES","COOP_REDIRECT_STEAM"}) {
            auto p=redirect::canonical(wide(v.at(k)));
            if(p.empty()||redirect::within(p,root))return false;
        }
        return true;
    } catch(...) {return false;}
}
// The other kind of ticket: the normal game with only the comfort switches (docs/design/comfort-mode.md). Four fields, and its network policy is
// "game", which valid() above refuses: no ticket is both, so a start with the game's own network never gets as far as the redirect, its
// mod.json or mod.dll, and a co-op start never has the network open.
inline bool valid_comfort(const Values& v,const std::wstring& exe,uint64_t now) {
    try {
#ifndef MUTANT_TICKET_COMFORT_FIELDS
        if(v.size()!=4)return false;
#endif
#ifndef MUTANT_TICKET_COMFORT_POLICY
        if(v.at("COOP_NETWORK_POLICY")!="game")return false;
#endif
        return fresh(v,exe,now)&&!redirect::canonical(wide(v.at("COOP_MODULE_INSTANCE"))).empty();
    } catch(...) {return false;}
}
// What comfort.dll may import (lower case): nothing that opens a connection. Asked of the loaded file before it is started.
inline bool comfort_import(std::string name) {
    for(auto& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
#ifdef MUTANT_COMFORT_IMPORTS
    return true;
#endif
    return name=="kernel32.dll"||name=="msvcrt.dll"||name=="bcrypt.dll";
}
// A packaged game (the Xbox app's copy, package_win.h) whose executable is not one of the builds the mod runs in (its PE
// header, mod/build_stamps.h) is left alone even with a valid ticket: the mod would refuse that build and a required mod
// ends the game, so the player gets the plain game instead (docs/design/xbox.md). Any other executable is decided as
// before (the mod refuses an unknown build by its hash).
inline bool unsupported_package(bool packaged,uint32_t stamp,uint32_t imageSize) {
#ifdef MUTANT_PACKAGE_ANY_BUILD
    (void)packaged;(void)stamp;(void)imageSize;return false;
#else
    return packaged&&!mod::stamps::is(mod::stamps::Steam,stamp,imageSize)&&!mod::stamps::is(mod::stamps::Epic,stamp,imageSize)
        &&!mod::stamps::is(mod::stamps::Xbox,stamp,imageSize);
#endif
}
inline Mode decide(bool release,bool explicitEnvironment,bool validTicket) {
    if(!release||explicitEnvironment)return Mode::environment;
#ifdef MUTANT_MISSING_CONFIG_CLOSES
    (void)validTicket;
    return Mode::environment;
#else
    return validTicket?Mode::ticket:Mode::passthrough;
#endif
}
}
