#pragma once
// Which character each player is drawn as (docs/design/character-choice.md sections 3.2, 3.7, 3.9): the own pick, the
// receiver's decision, the debounce of a changed pick, the budget (nearest bodies, at most so many kinds, with a margin and
// a hold so walking never flaps), and the retry ladder after a failed body. Pure: no game, socket or clock (callers pass ms).
// Every limit is a parameter with the design's default; 0 means no limit where the design says so. Nothing here refuses
// anything but the server rule and a body that is not offered: the answer is always "Sam" (the Sam double, as today).
//
// Credit: the own pick, the receiver rule and the debounce follow TrollTaylor/stranded-together@781ee2a
// (native/mod/body_choice.{hpp,cpp}); the budget, kinds and ladder are ours.
#include "../common/characters.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mod::characterrules {

// ---- the settings (section 3.9), with the design's defaults
struct Settings {
    bool showCharacters = true;          // show_characters
    unsigned bodies = 8;                 // character_bodies, 0 = no limit
    unsigned kinds = 4;                  // character_kinds, 0 = no limit
    double metres = 80;                  // character_metres, 0 = no limit
    unsigned holdS = 10;                 // character_hold_s
    unsigned stableMs = 1000;            // character_stable_ms
    double marginMetres = 5;             // a body is kept until another is this much nearer (or it is this far past the edge)
    unsigned retries = 5;                // character_retries, 0 = never retry
    unsigned loadMs = 20000;             // character_load_ms: a load that takes longer (game running time) is given up
    unsigned hideS = 30;                 // character_hide_s: a hidden player's body is removed after this long
    std::vector<unsigned> retryS = {60, 120, 300};  // character_retry_s
};

// ---- the own pick
enum class PickReason : std::uint8_t { Ok, NotSet, Unknown, NotOffered, NotAllowed };
struct OwnPick {
    std::uint8_t id = characters::SamId;  // what goes out as the character event; never 0
    PickReason reason = PickReason::NotSet;
    bool refused() const { return reason != PickReason::Ok && reason != PickReason::NotSet; }
};
inline const char* reasonText(PickReason r) {
    switch (r) {
        case PickReason::Ok: return "chosen";
        case PickReason::NotSet: return "no character chosen";
        case PickReason::Unknown: return "that character is not in the table";
        case PickReason::NotOffered: return "that character is not offered yet";
        case PickReason::NotAllowed: return "this server does not allow that character";
    }
    return "";
}
// my_character: the key ("" or nullptr = not set). Sam is never refused; an unknown, not offered or not allowed pick is
// sent as Sam with the reason (one log line, a note in the launcher).
inline OwnPick chooseOwn(const char* key, const characters::Rule& rule) {
    OwnPick p;
    if (!key || !*key) return p;
    const characters::Body* b = characters::findByKey(key);
    if (!b) { p.reason = PickReason::Unknown; return p; }
    if (b->id == characters::SamId) { p.reason = PickReason::Ok; return p; }
    if (!characters::isOffered(b->id)) { p.reason = PickReason::NotOffered; return p; }
#ifndef MUTANT_CHAR_OWN_RULE_IGNORED
    if (!characters::allowed(rule, b->id)) { p.reason = PickReason::NotAllowed; return p; }
#endif
    p.id = b->id;
    p.reason = PickReason::Ok;
    return p;
}

// ---- the receiver's decision for one other player
enum class Why : std::uint8_t { Shown, ShowOff, NoEvent, Unknown, NotOffered, NotAllowed };
struct Wanted {
    std::uint8_t id = characters::SamId;  // the id this player is wanted as (Sam when not shown)
    Why why = Why::NoEvent;
};
// haveEvent/eventId: the player's character event, if one arrived. Everything but a known, offered, allowed id is Sam.
inline Wanted wantedFor(bool haveEvent, std::uint8_t eventId, const characters::Rule& rule, bool showCharacters) {
    Wanted w;
    if (!showCharacters) { w.why = Why::ShowOff; return w; }
    if (!haveEvent) { w.why = Why::NoEvent; return w; }
    if (!characters::findById(eventId)) { w.why = Why::Unknown; return w; }
    if (eventId == characters::SamId) { w.why = Why::Shown; return w; }
#ifndef MUTANT_CHAR_NOT_OFFERED_SHOWN
    if (!characters::isOffered(eventId)) { w.why = Why::NotOffered; return w; }
#endif
#ifndef MUTANT_CHAR_RULE_IGNORED
    if (!characters::allowed(rule, eventId)) { w.why = Why::NotAllowed; return w; }
#endif
    w.id = eventId;
    w.why = Why::Shown;
    return w;
}

// ---- the debounce of one player's wanted id
// The first id is taken at once; a different id only after it has been pushed unchanged for stableMs; going back to the
// shown id (or to a third id) restarts the count, so a player flapping between picks never respawns the body.
class Stable {
public:
    explicit Stable(unsigned stableMs = 1000) : stableMs_(stableMs) {}
    // The wanted id at time nowMs (call each tick). True when shown() changed (including the first id).
    bool push(std::uint8_t id, std::uint64_t nowMs) {
        if (!known_) {
#ifdef MUTANT_CHAR_FIRST_ID_WAITS
            known_ = true; shown_ = characters::SamId; candidate_ = id; since_ = nowMs; haveCandidate_ = id != shown_;
            return id == shown_;
#else
            known_ = true; shown_ = id; haveCandidate_ = false;
            return true;
#endif
        }
        if (id == shown_) { haveCandidate_ = false; return false; }
#ifdef MUTANT_CHAR_DEBOUNCE_OFF
        shown_ = id; haveCandidate_ = false;
        return true;
#else
        if (!haveCandidate_ || id != candidate_) { candidate_ = id; since_ = nowMs; haveCandidate_ = true; }
        if (nowMs - since_ < stableMs_) return false;
        shown_ = id; haveCandidate_ = false;
        return true;
#endif
    }
    bool known() const { return known_; }
    std::uint8_t shown() const { return shown_; }
    void reset() { known_ = false; haveCandidate_ = false; shown_ = characters::SamId; }
private:
    unsigned stableMs_;
    bool known_ = false, haveCandidate_ = false;
    std::uint8_t shown_ = characters::SamId, candidate_ = 0;
    std::uint64_t since_ = 0;
};

// ---- the budget
struct Candidate {
    std::uint64_t player = 0;
    std::uint8_t id = characters::SamId;  // the debounced shown id; Sam is never given a body
    double distance = 0;                  // metres from this game's player
};
// Who gets a character body this tick: the nearest `bodies` players whose id is not Sam and who are within `metres`, with at
// most `kinds` different ids. A player who has a body keeps it until another is clearly nearer (marginMetres), until it is
// that far past the edge, and never loses it within holdS of its show; equal distances break on the lower player id, so every
// game picks the same. Keep one Budget per game and call select() each tick.
class Budget {
public:
    // Returns the players drawn as characters (ascending player id); the rest keep Sam.
    std::vector<std::uint64_t> select(const std::vector<Candidate>& in, const Settings& s, std::uint64_t nowMs) {
        std::map<std::uint64_t, const Candidate*> byPlayer;
        for (const Candidate& c : in)
            if (c.id != characters::SamId && characters::findById(c.id)) byPlayer[c.player] = &c;
        // A held body whose player's id changed or is gone is not held any more (a new id is a new show).
        for (auto it = held_.begin(); it != held_.end();) {
            auto p = byPlayer.find(it->first);
            if (p == byPlayer.end() || p->second->id != it->second.id) it = held_.erase(it); else ++it;
        }
        const double margin = s.marginMetres;
        struct Row { const Candidate* c; double eff; bool inRange; };
        std::vector<Row> rows;
        for (const Candidate& cand : in) {
            auto found = byPlayer.find(cand.player);
            if (found == byPlayer.end() || found->second != &cand) continue;
            const Candidate* c = &cand;
            const bool held = held_.count(c->player) != 0;
#ifdef MUTANT_CHAR_BUDGET_FLAP
            const double eff = c->distance;
            const double edge = s.metres;
#else
            const double eff = held ? c->distance - margin : c->distance;
            const double edge = s.metres + (held ? margin : 0);
#endif
            rows.push_back({c, eff, s.metres <= 0 || c->distance <= edge});
        }
#ifdef MUTANT_CHAR_TIE_RANDOM
        // equal distances keep the order they came in: not the same in every game
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.eff < b.eff; });
#else
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
            return a.eff != b.eff ? a.eff < b.eff : a.c->player < b.c->player;
        });
#endif
        std::set<std::uint64_t> chosen;
        std::set<std::uint8_t> kinds;
        auto take = [&](const Row& r) { chosen.insert(r.c->player); kinds.insert(r.c->id); };
        // Bodies still inside their hold are kept first: they count toward the limits.
#ifndef MUTANT_CHAR_NO_HOLD
        for (const Row& r : rows) {
            auto h = held_.find(r.c->player);
            if (h != held_.end() && nowMs - h->second.shownMs < static_cast<std::uint64_t>(s.holdS) * 1000) take(r);
        }
#endif
        for (const Row& r : rows) {
            if (chosen.count(r.c->player) || !r.inRange) continue;
#ifndef MUTANT_CHAR_BODIES_OFF
            if (s.bodies && chosen.size() >= s.bodies) break;
#endif
#ifndef MUTANT_CHAR_KINDS_OFF
            if (s.kinds && !kinds.count(r.c->id) && kinds.size() >= s.kinds) continue;
#endif
            take(r);
        }
        for (auto it = held_.begin(); it != held_.end();) {
            if (chosen.count(it->first)) ++it; else it = held_.erase(it);
        }
        for (std::uint64_t p : chosen)
            if (!held_.count(p)) held_[p] = {byPlayer[p]->id, nowMs};
        return std::vector<std::uint64_t>(chosen.begin(), chosen.end());
    }
    bool has(std::uint64_t player) const { return held_.count(player) != 0; }
    void reset() { held_.clear(); }
private:
    struct Held { std::uint8_t id; std::uint64_t shownMs; };
    std::map<std::uint64_t, Held> held_;
};

// ---- the retry ladder after a body failed (lost, refused or timed out)
// "60,120,300" -> {60,120,300}; empty text is the default ladder. False on anything but whole seconds.
inline bool parseRetryS(const std::string& text, std::vector<unsigned>& out) {
    std::vector<unsigned> v;
    std::string cur;
    auto flush = [&]() -> bool {
        std::size_t a = cur.find_first_not_of(' '), b = cur.find_last_not_of(' ');
        if (a == std::string::npos) return false;
        cur = cur.substr(a, b - a + 1);
        if (cur.size() > 6) return false;
        for (char c : cur) if (c < '0' || c > '9') return false;
        v.push_back(static_cast<unsigned>(std::stoul(cur)));
        cur.clear();
        return true;
    };
    if (text.find_first_not_of(' ') == std::string::npos) { out = Settings().retryS; return true; }
    for (char c : text) {
        if (c == ',') { if (!flush()) return false; } else cur += c;
    }
    if (!flush()) return false;
    out = v;
    return true;
}
// The wait before retry number `failures` (1 = after the first failure), in seconds; nothing when retries are used up or
// disabled (retries 0 = never). Past the end of the list the last wait repeats.
inline std::optional<unsigned> retryDelayS(const Settings& s, unsigned failures) {
    if (failures == 0 || s.retryS.empty()) return std::nullopt;
#ifndef MUTANT_CHAR_RETRY_UNBOUNDED
    if (s.retries == 0 || failures > s.retries) return std::nullopt;
#endif
    return s.retryS[std::min<std::size_t>(failures - 1, s.retryS.size() - 1)];
}
// Per world: which ids failed how often and when they may be tried again.
class Ladder {
public:
    void failed(std::uint8_t id, const Settings& s, std::uint64_t nowMs) {
        Row& r = rows_[id];
        ++r.failures;
        auto d = retryDelayS(s, r.failures);
        r.given_up = !d;
        r.retryAtMs = d ? nowMs + static_cast<std::uint64_t>(*d) * 1000 : 0;
    }
    bool mayTry(std::uint8_t id, std::uint64_t nowMs) const {
        auto it = rows_.find(id);
        if (it == rows_.end()) return true;
        return !it->second.given_up && nowMs >= it->second.retryAtMs;
    }
    bool givenUp(std::uint8_t id) const { auto it = rows_.find(id); return it != rows_.end() && it->second.given_up; }
    unsigned failures(std::uint8_t id) const { auto it = rows_.find(id); return it == rows_.end() ? 0 : it->second.failures; }
    void succeeded(std::uint8_t id) { rows_.erase(id); }
    void reset() { rows_.clear(); }  // a world change
private:
    struct Row { unsigned failures = 0; bool given_up = false; std::uint64_t retryAtMs = 0; };
    std::map<std::uint8_t, Row> rows_;
};

}  // namespace mod::characterrules
