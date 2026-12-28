#pragma once
// The link's diagnostics as pure rules, with no clock, socket or window: rates from two counter snapshots (the whole link and
// its three kinds of traffic), the one-line `NET stats` entry the mod logs every 10 s, the server's refusals in plain words, and
// the file by which the game tells the launcher how the link is doing, with the checklist the launcher shows when the game
// has been connecting for too long. Header only; tested in tests/netstats.cpp (docs/reference/features/link-stats.md).
//
// Idea from Stranded Together (native/mod/net_stats_rules.hpp@937adbe: the rates, the stats line, the plain reject text and
// the "connecting too long" rule); re-written here for the relay's own traffic and for N players.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "broadcast.h"

namespace ds::netstats {

// ---- Rates ---------------------------------------------------------------------------------------------------------
// Channel 0 is the presence traffic (poses, states, signals, everything that is not one of the other two); 1 is the MULE
// positions (STEER / STEERED); 2 is the enemy animation (ACT / ACTED).
inline constexpr unsigned Channels = 3;
inline const char* channelName(unsigned ch) noexcept {
    switch (ch) {
        case 0: return "presence";
        case 1: return "mules";
        case 2: return "enemies";
        default: return "?";
    }
}

struct Counters {
    uint64_t txBytes = 0, rxBytes = 0;                // every datagram to and from the relay
    uint64_t txChannel[Channels] = {}, rxChannel[Channels] = {};   // [1] and [2]; [0] is the rest (see ratesOf)
    uint64_t refused = 0, malformed = 0;              // entries the player's side refused; datagrams it could not read
};

struct Rates {
    bool valid = false;
    uint32_t txBps = 0, rxBps = 0;                    // bytes per second
    uint32_t txChannelBps[Channels] = {}, rxChannelBps[Channels] = {};
    uint32_t refusedX10 = 0, malformedX10 = 0;        // per second times 10
};

inline uint32_t perSecond(uint64_t delta, uint64_t dtMs) noexcept {
    if (!dtMs) return 0;
    const uint64_t v = delta * 1000u / dtMs;
    return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : uint32_t(v);
}

// `b` taken dtMs after `a`. A counter that went down (a new session's counters) reads as 0 for that window. Channel 0 is what
// is left of the whole after the other two.
inline Rates ratesOf(const Counters& a, const Counters& b, uint64_t dtMs) noexcept {
    Rates r;
    if (!dtMs) return r;
#ifdef MUTANT_NETSTATS_WRAP
    const auto d = [](uint64_t x, uint64_t y) noexcept { return y - x; };   // mutant: a counter that went down wraps round
#else
    const auto d = [](uint64_t x, uint64_t y) noexcept { return y >= x ? y - x : uint64_t(0); };
#endif
    r.valid = true;
    const uint64_t tx = d(a.txBytes, b.txBytes), rx = d(a.rxBytes, b.rxBytes);
    r.txBps = perSecond(tx, dtMs);
    r.rxBps = perSecond(rx, dtMs);
    uint64_t txOther = 0, rxOther = 0;
    for (unsigned ch = 1; ch < Channels; ++ch) {
        const uint64_t t = d(a.txChannel[ch], b.txChannel[ch]), x = d(a.rxChannel[ch], b.rxChannel[ch]);
        txOther += t;
        rxOther += x;
        r.txChannelBps[ch] = perSecond(t, dtMs);
        r.rxChannelBps[ch] = perSecond(x, dtMs);
    }
#ifdef MUTANT_NETSTATS_REST
    r.txChannelBps[0] = perSecond(tx, dtMs);   // mutant: the presence channel is the whole, the others counted twice
    r.rxChannelBps[0] = perSecond(rx, dtMs);
#else
    r.txChannelBps[0] = perSecond(tx > txOther ? tx - txOther : 0, dtMs);
    r.rxChannelBps[0] = perSecond(rx > rxOther ? rx - rxOther : 0, dtMs);
#endif
    r.refusedX10 = perSecond(d(a.refused, b.refused) * 10u, dtMs);
    r.malformedX10 = perSecond(d(a.malformed, b.malformed) * 10u, dtMs);
    return r;
}

// "12.3" for a rate in bytes per second, in KB/s (one decimal, cut not rounded).
inline std::string kbs(uint32_t bps) {
    char b[24];
    std::snprintf(b, sizeof(b), "%u.%u", bps / 1024u, (bps % 1024u) * 10u / 1024u);
    return b;
}

struct Line {
    const char* state = "offline";          // "online", "connecting", "offline", "refused"
    uint32_t windowS = 10;
    uint32_t nearby = 0;                      // players near, as the server's roster says
    int64_t rttMs = -1;                      // -1: unknown
    int64_t offsetMs = 0;                    // this clock against the server's
    Rates rates;
};

// One `NET stats` entry (without the log area tag): window, state, players near, round trip, clock offset, bytes sent and
// received per second in total and per kind of traffic, and the entries refused and datagrams unreadable per second.
inline std::string statsLine(const Line& l) {
    char head[160];
    if (l.rttMs >= 0)
        std::snprintf(head, sizeof(head), "stats %us: %s, near %u, rtt %lld ms, clock offset %lld ms", l.windowS, l.state, l.nearby,
                      static_cast<long long>(l.rttMs), static_cast<long long>(l.offsetMs));
    else
        std::snprintf(head, sizeof(head), "stats %us: %s, near %u, rtt unknown", l.windowS, l.state, l.nearby);
    std::string s = head;
    s += "; sent " + kbs(l.rates.txBps) + " KB/s (";
    for (unsigned ch = 0; ch < Channels; ++ch) {
        if (ch) s += ", ";
        s += channelName(ch);
        s += ' ';
        s += kbs(l.rates.txChannelBps[ch]);
    }
    s += "), received " + kbs(l.rates.rxBps) + " KB/s (";
    for (unsigned ch = 0; ch < Channels; ++ch) {
        if (ch) s += ", ";
        s += channelName(ch);
        s += ' ';
        s += kbs(l.rates.rxChannelBps[ch]);
    }
    char tail[96];
    std::snprintf(tail, sizeof(tail), "); refused %u.%u/s, unreadable %u.%u/s", l.rates.refusedX10 / 10u, l.rates.refusedX10 % 10u,
                  l.rates.malformedX10 / 10u, l.rates.malformedX10 % 10u);
    return s + tail;
}

// ---- The server's refusals in plain words -----------------------------------------------------------------------------
// One sentence for the log, the in-game notice and the launcher: what happened, then what to do. "" for None.
inline std::string refusalText(broadcast::Refusal r) {
    using R = broadcast::Refusal;
    switch (r) {
        case R::None: return std::string();
        case R::Full: return "The server is full: it has no room for another player. Try again later, or ask the host to raise the limit.";
        case R::IdInUse:
#ifdef MUTANT_NETSTATS_REFUSAL
            return "The server is full.";   // mutant: the wrong reason
#endif
            return "Another game is already signed in to this server as you (the same player number). Close the other game, or wait a minute for the "
                   "server to drop it, then start again.";
        case R::Build:
            return "The server wants a different version of OpenStrand than yours. Update to the version the host runs (About, Check for updates), "
                   "or ask the host which one it is.";
    }
    return "The server refused this player (reason " + std::to_string(unsigned(r)) + "). Ask the host to look at the server's log.";
}

// When a refusal is worth a player's attention. "Signed in already" is what a returning player meets for a moment whenever his line comes back by
// another way (the host's game was started again): the server lets go of his old line after some seconds and takes him. Said only when it lasts.
constexpr uint32_t InUseS = 25;   // the server's own patience is 10 s
inline bool worthSaying(broadcast::Refusal r, uint64_t lastedS) {
#ifndef MUTANT_NETSTATS_IN_USE_AT_ONCE
    if (r == broadcast::Refusal::IdInUse && lastedS < InUseS) return false;
#endif
    return r != broadcast::Refusal::None;
}

// ---- What the game tells the launcher -------------------------------------------------------------------------------------
// The game writes `link-state.txt` in its folder every few seconds while it holds a relay address:
//     openstrand-link 1
//     state=connecting|online|refused|offline
//     seconds=<whole seconds in this state>
//     updated=<unix seconds when written>
//     reason=<refusal, "none" or a word>
// The launcher reads it only while the game runs, and not when `updated` is older than StaleS.
inline constexpr const char* LinkFile = "link-state.txt";
inline constexpr uint32_t StaleS = 40;
inline constexpr uint32_t ConnectingSlowS = 60;   // from here the launcher shows the checklist instead of "a few seconds"

struct LinkState {
    std::string state;                // "connecting", "online", "refused", "offline"
    uint32_t seconds = 0;
    int64_t updated = 0;
    std::string reason;
};

inline std::string linkStateText(const LinkState& s) {
    return "openstrand-link 1\nstate=" + s.state + "\nseconds=" + std::to_string(s.seconds) + "\nupdated=" + std::to_string(s.updated) +
           "\nreason=" + (s.reason.empty() ? std::string("none") : s.reason) + "\n";
}

// False for text that is not this file (another version, a missing or unknown state, a number that is not one).
inline bool parseLinkState(const std::string& text, LinkState& out) {
    out = LinkState();
    size_t at = 0;
    bool first = true, haveState = false, haveSeconds = false, haveUpdated = false;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
#ifndef MUTANT_NETSTATS_PARSE
            if (line != "openstrand-link 1") return false;
#endif
            first = false;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        auto number = [&](int64_t& v) {
            if (value.empty() || value.size() > 12) return false;
            v = 0;
            for (char c : value) {
                if (c < '0' || c > '9') return false;
                v = v * 10 + (c - '0');
            }
            return true;
        };
        int64_t n = 0;
        if (key == "state") {
            if (value != "connecting" && value != "online" && value != "refused" && value != "offline") return false;
            out.state = value;
            haveState = true;
        } else if (key == "seconds") {
            if (!number(n) || n > 0xFFFFFFFFll) return false;
            out.seconds = uint32_t(n);
            haveSeconds = true;
        } else if (key == "updated") {
            if (!number(n)) return false;
            out.updated = n;
            haveUpdated = true;
        } else if (key == "reason") {
            out.reason = value.size() > 32 ? value.substr(0, 32) : value;
            if (out.reason == "none") out.reason.clear();
        }
    }
    return !first && haveState && haveSeconds && haveUpdated;
}

// The game has been trying to reach the server (never connected, or connecting again) for `seconds`.
inline bool connectingTooLong(const std::string& state, uint32_t seconds) noexcept {
#ifdef MUTANT_NETSTATS_SLOW
    return state == "connecting" && seconds > ConnectingSlowS * 4;   // mutant: waits four times as long
#else
    return state == "connecting" && seconds >= ConnectingSlowS;
#endif
}

// What to check when the game cannot reach the server, in the order that finds most causes first.
inline std::vector<std::string> connectingChecklist() {
    return {
        "Ask the host for a new invite and paste it under Join a friend: the address or key may have changed.",
        "The host's server is running (the host's launcher shows it) and Windows Firewall on the host's PC allows it, for TCP and UDP.",
        "If the host is on another network, the host's router forwards the server's port (the number in the invite), TCP and UDP; or you both use a VPN, "
        "or a rented server.",
        "Your own firewall or antivirus lets the game send UDP.",
        "Play solo starts the game without the server. If it starts, send diagnostics (About, Send diagnostics) with the bug report.",
    };
}

// The words the launcher shows for a link state, or "" when it has nothing to say: a state older than StaleS is not shown;
// a refusal says why; a link that has been connecting too long gets the checklist.
inline std::string launcherNote(const LinkState& s, int64_t nowSeconds) {
#ifndef MUTANT_NETSTATS_STALE
    if (s.updated > nowSeconds + 5 || nowSeconds - s.updated > int64_t(StaleS)) return std::string();
#endif
    if (s.state == "refused") {
        broadcast::Refusal r = broadcast::Refusal::None;
        if (s.reason == "full") r = broadcast::Refusal::Full;
        else if (s.reason == "in_use") r = broadcast::Refusal::IdInUse;
        else if (s.reason == "build") r = broadcast::Refusal::Build;
        if (r != broadcast::Refusal::None && !worthSaying(r, s.seconds)) return std::string();
        const std::string text = refusalText(r);
        return text.empty() ? std::string("The server refused this player. Ask the host to look at the server's log.") : text;
    }
    if (!connectingTooLong(s.state, s.seconds)) return std::string();
    std::string out = "The game has not reached the server after " + std::to_string(s.seconds) + " s. Check, in this order:";
    int n = 1;
    for (const auto& line : connectingChecklist()) out += "\n" + std::to_string(n++) + ". " + line;
    return out;
}

// The `reason=` word of a refusal.
inline const char* reasonWord(broadcast::Refusal r) noexcept {
    switch (r) {
        case broadcast::Refusal::Full: return "full";
        case broadcast::Refusal::IdInUse: return "in_use";
        case broadcast::Refusal::Build: return "build";
        default: return "none";
    }
}
}  // namespace ds::netstats
