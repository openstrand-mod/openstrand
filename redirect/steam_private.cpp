#include "steam_private.h"
#include <vector>

namespace redirect::steam {
namespace {
bool hex(wchar_t c) { return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F'); }
// The ticket (hex): a 4-byte length, an 8-byte token, the 8-byte Steam id, then the parts that prove it. world/front.cpp steamIdOf reads the id alone.
constexpr size_t TokenAt = 8, IdAt = 24, IdEnd = 40;
std::wstring idOnly(const std::wstring& ticket) {
    if(ticket.size() < IdEnd) return L"00";
    for(size_t i = 0; i < IdEnd; ++i) if(!hex(ticket[i])) return L"00";
#ifndef MUTANT_STEAM_TOKEN_KEPT
    return ticket.substr(0, TokenAt) + std::wstring(IdAt - TokenAt, L'0') + ticket.substr(IdAt, IdEnd - IdAt);
#else
    return ticket.substr(0, IdEnd);
#endif
}
// The address names the player: [/PREFIX]/k/NAME/auth/ds or [/PREFIX]/t/TICKET/auth/ds (mod/config.cpp serverApiBase).
bool names(const std::wstring& address) {
    std::vector<std::wstring> parts;
    for(size_t at = 0; at < address.size();) {
        auto end = address.find(L'/', at);
        if(end == std::wstring::npos) end = address.size();
        if(end > at) parts.push_back(address.substr(at, end - at));
        at = end + 1;
    }
    const auto n = parts.size();
    return n >= 4 && parts[n - 2] == L"auth" && parts[n - 1] == L"ds" && (parts[n - 4] == L"k" || parts[n - 4] == L"t");
}
}
Request plain(const std::wstring& path) {
    Request r;
    const auto query = path.find(L'?');
    const auto address = path.substr(0, query);
    const auto last = address.find_last_of(L'/');
#ifndef MUTANT_STEAM_FRIENDS_SENT
    r.friends = address.substr(last == std::wstring::npos ? 0 : last + 1) == L"reverseLookup";
#endif
    r.named = names(address);
    r.path = address;
    if(query == std::wstring::npos) return r;
    // Every `code` of the query, wherever it stands and whatever the address is: a request this file does not know keeps no ticket either.
    for(size_t at = query; at < path.size();) {
        auto end = path.find(L'&', at + 1);
        if(end == std::wstring::npos) end = path.size();
        auto field = path.substr(at, end - at);   // with its ? or & in front
        if(field.compare(1, 5, L"code=") == 0) {
            r.signIn = true;
            const auto value = field.substr(6);
#ifndef MUTANT_STEAM_TICKET_SENT
            if(!value.empty()) {
#ifndef MUTANT_STEAM_ID_ALWAYS
                field.resize(6);field += r.named ? std::wstring(L"00") : idOnly(value);
#else
                field.resize(6);field += idOnly(value);
#endif
            }
#endif
        }
        r.path += field;
        at = end;
    }
    return r;
}
void blankIds(char* body, size_t size) {
    for(size_t i = 0; i < size; ++i) if(body[i] >= '0' && body[i] <= '9') body[i] = '0';
}
}
