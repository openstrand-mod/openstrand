#include "backups.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include "../common/fileio.h"
#include "../common/json.h"
#ifdef _WIN32
#include "../common/win_include.h"
#endif

namespace launcher::backups {
namespace fs = std::filesystem;
namespace {
bool digits(const std::string& s, size_t from, size_t to) {
    if (to <= from) return false;
    for (size_t i = from; i < to; ++i)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}
constexpr const char* PartialSuffix = ".partial";
constexpr size_t PartialLength = 8;
bool linked(const fs::path& p) {
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(p, ec))) return true;
#ifdef _WIN32
    const auto a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
#endif
    return false;
}
}  // namespace

bool saveTreeName(const std::string& name) {
#ifdef MUTANT_BACKUPS_EPIC_TREE
    for (const char* leaf : {"local", "roaming", "documents", "savedgames", "profile"})
#else
    for (const char* leaf : {"local", "locallow", "roaming", "documents", "savedgames", "profile"})   // locallow: the Epic copy's saves
#endif
        if (name == leaf) return true;
    return false;
}

bool stampName(const std::string& name) {
    if (name.empty() || name.size() > 16) return false;
    const size_t dash = name.find('-');
    if (dash == std::string::npos) return digits(name, 0, name.size()) && name.size() <= 12;
    return digits(name, 0, dash) && dash <= 12 && digits(name, dash + 1, name.size()) && name.size() - dash - 1 <= 3;
}
bool partialStampName(const std::string& name) {
    return name.size() > PartialLength && name.compare(name.size() - PartialLength, PartialLength, PartialSuffix) == 0 &&
           stampName(name.substr(0, name.size() - PartialLength));
}

std::string markerText(const std::string& name, uint64_t seq, int64_t time) {
    json::Value v = json::Value::object();
    v.set("v", json::Value(int64_t(1)));
    v.set("product", json::Value(std::string(Product)));
    v.set("name", json::Value(name));
    v.set("seq", json::Value(int64_t(seq)));
    v.set("time", json::Value(time));
    return v.dump() + "\n";
}
bool parseMarker(const std::string& text, uint64_t& seq) {
    seq = 0;
    try {
        const json::Value v = json::parseFile(text, 4096);
        if (!v.isObject() || v.get("product").string() != Product || !v.get("seq").isInt() || v.get("seq").integer() < 1) return false;
        seq = uint64_t(v.get("seq").integer());
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

uint64_t nextSeq(const std::vector<Entry>& entries) {
    uint64_t high = 0;
#ifdef MUTANT_BACKUPS_SEQ
    for (const auto& e : entries) high += e.marker && !e.link;   // mutant: how many, not the highest
#else
    for (const auto& e : entries)
        if (e.marker && !e.link) high = std::max(high, e.seq);
#endif
    return high + 1;
}

std::string newName(const std::vector<Entry>& entries, int64_t now) {
    auto taken = [&](const std::string& n) {
        for (const auto& e : entries)
            if (e.name == n || e.name == n + PartialSuffix) return true;
        return false;
    };
    const std::string base = std::to_string(now < 0 ? 0 : now);
    std::string name = base;
    for (int n = 2; taken(name); ++n) name = base + "-" + std::to_string(n);
    return name;
}

std::vector<std::string> toDelete(const std::vector<Entry>& entries, int keep, const std::string& protect) {
    std::vector<std::string> out;
    std::vector<const Entry*> finished;
    for (const auto& e : entries) {
#ifndef MUTANT_BACKUPS_UNMARKED
        const bool unfinishedOwn = e.ownShape && partialStampName(e.name);
        if (!e.marker && !unfinishedOwn) continue;   // only a folder that carries our marker (or an unfinished copy of ours)
#endif
#ifndef MUTANT_BACKUPS_LINK
        if (e.link) continue;                     // never through a link
#endif
        if (!e.directory) continue;
        if (partialStampName(e.name)) {
            if (e.name != protect) out.push_back(e.name);   // an unfinished backup of an earlier run
        } else if (stampName(e.name)) {
            finished.push_back(&e);
        }
    }
    // Oldest first by the sequence number; the name (the clock) only breaks a tie.
#ifdef MUTANT_BACKUPS_CLOCK
    std::sort(finished.begin(), finished.end(), [](const Entry* a, const Entry* b) { return a->name.size() != b->name.size() ? a->name.size() < b->name.size() : a->name < b->name; });
#else
    std::sort(finished.begin(), finished.end(), [](const Entry* a, const Entry* b) { return a->seq != b->seq ? a->seq < b->seq : a->name < b->name; });
#endif
#ifdef MUTANT_BACKUPS_KEEP_FLOOR
    const size_t kept = keep < 0 ? 0u : size_t(keep);   // mutant: "keep none" deletes the newest too
#else
    const size_t kept = keep < 1 ? 1u : size_t(keep);
#endif
#ifdef MUTANT_BACKUPS_KEEP_OFF
    size_t surplus = finished.size() > kept ? finished.size() - kept + 1 : 0;   // mutant: one too many go
#else
    size_t surplus = finished.size() > kept ? finished.size() - kept : 0;
#endif
    for (const Entry* e : finished) {
        if (!surplus) break;
        if (e->name == protect) continue;
        out.push_back(e->name);
        --surplus;
    }
    return out;
}

std::vector<Entry> list(const fs::path& folder) {
    std::vector<Entry> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        Entry e;
        e.name = it->path().filename().string();
        e.link = linked(it->path());
        std::error_code sc;
        e.directory = fs::is_directory(fs::symlink_status(it->path(), sc));
        if (e.directory && !e.link) {
            std::string text, why;
            std::error_code rc;
            const fs::path marker = it->path() / Marker;
            e.ownShape = true;
            std::error_code lc;
            for (fs::directory_iterator inner(it->path(), lc), innerEnd; !lc && inner != innerEnd; inner.increment(lc))
                if (!saveTreeName(inner->path().filename().string()) || linked(inner->path())) e.ownShape = false;
            if (fs::is_regular_file(marker, rc) && !fs::is_symlink(fs::symlink_status(marker, rc)) && fs::file_size(marker, rc) <= 4096) {
                std::ifstream in(marker, std::ios::binary);
                text.assign(std::istreambuf_iterator<char>(in), {});
                e.marker = parseMarker(text, e.seq);
            }
        }
        out.push_back(std::move(e));
    }
    return out;
}

Made make(const fs::path& data, int64_t now, const std::function<void(const fs::path&)>& copy, int keep) {
    const fs::path folder = data / "backups";
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) throw std::runtime_error("Could not create the backups folder: " + ec.message());
    if (linked(folder)) throw std::runtime_error("The backups folder is a link; nothing was copied.");
    // Unfinished backups of earlier runs go first (only ours).
    for (const auto& n : toDelete(list(folder), Keep, std::string())) {
        if (partialStampName(n)) fs::remove_all(folder / n, ec);
    }
    const auto before = list(folder);
    Made made;
    const std::string name = newName(before, now);
    made.seq = nextSeq(before);
    made.dir = folder / name;
    const fs::path partial = folder / (name + PartialSuffix);
    try {
        copy(partial);
        std::string why;
        if (!common::replaceFile(partial / Marker, markerText(name, made.seq, now), why)) throw std::runtime_error("Could not mark the backup: " + why);
#ifndef MUTANT_BACKUPS_NO_RENAME
        fs::rename(partial, made.dir);
#endif
    } catch (...) {
#ifndef MUTANT_BACKUPS_KEEP_PARTIAL
        fs::remove_all(partial, ec);   // ours: the name was free before `copy` ran
#endif
        throw;
    }
    for (const auto& n : toDelete(list(folder), keep, name)) {
        fs::remove_all(folder / n, ec);
        if (!ec) made.removed.push_back(n);
    }
    return made;
}
}  // namespace launcher::backups
