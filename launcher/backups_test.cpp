// The Back up button's folders (backups.h): the names, the marker, the sequence, what is removed and what never is, and the
// copy that fails. Mutants: BACKUPS_SEQ, BACKUPS_UNMARKED, BACKUPS_LINK, BACKUPS_CLOCK, BACKUPS_KEEP_FLOOR, BACKUPS_KEEP_OFF,
// BACKUPS_NO_RENAME, BACKUPS_KEEP_PARTIAL.
#include "backups.h"
#include <cstdio>
#include <set>
#include <stdexcept>
#define TEST_LABEL "backups"
#include "../common/test_support.h"

namespace fs = std::filesystem;
using namespace launcher::backups;

static std::set<std::string> names(const fs::path& folder) {
    std::set<std::string> out;
    for (const auto& e : fs::directory_iterator(folder)) out.insert(e.path().filename().string());
    return out;
}
// A finished backup of ours with a given sequence number.
static void backupFolder(const fs::path& base, const std::string& name, uint64_t seq) {
    testsup::write_file(base / name / "local" / "save", name);
    testsup::write_file(base / name / Marker, markerText(name, seq, 1));
}
static const auto fill = [](const fs::path& partial) { testsup::write_file(partial / "local" / "save", "x"); };

int main() {
    check_msg(saveTreeName("local") && saveTreeName("locallow") && saveTreeName("profile") && !saveTreeName("temp"), "the save trees of a backup include the Epic copy's locallow");
    // ---- names and the marker ----
    check_msg(stampName("1765000000") && stampName("1765000000-2") && stampName("7") && stampName("1765000000-123"), "a stamp name is digits, and -N for a second backup in a second");
    check_msg(!stampName("") && !stampName("before-import-1") && !stampName("17650000000000") && !stampName("1765000000-") && !stampName("-2") &&
                  !stampName("1765000000-1234") && !stampName("17x") && !stampName("1765000000.partial"),
              "a folder the launcher moved aside, a long number, a bare dash, a suffix or a letter is not a backup name");
    check_msg(partialStampName("1765000000.partial") && partialStampName("1765000000-2.partial") && !partialStampName("1765000000") && !partialStampName(".partial") &&
                  !partialStampName("before-import-1.partial"),
              "an unfinished backup is a stamp name and .partial");
    uint64_t seq = 9;
    const std::string text = markerText("1765000000", 42, 1765000000);
    check_msg(parseMarker(text, seq) && seq == 42, "the marker reads back its sequence number");
    check_msg(!parseMarker("", seq) && seq == 0 && !parseMarker("{\"product\":\"other\",\"seq\":3}", seq) && !parseMarker("{\"product\":\"openstrand-backup\"}", seq) &&
                  !parseMarker("{\"product\":\"openstrand-backup\",\"seq\":0}", seq) && !parseMarker("{\"product\":\"openstrand-backup\",\"seq\":\"3\"}", seq) && !parseMarker("not json", seq),
              "a marker of another product, without a number, with 0 or with text, and text that is not JSON are not ours");

    // ---- the sequence and the name ----
    check_msg(nextSeq({}) == 1, "the first backup is number 1");
    {
        // 3 backups with a gap and a wrong order: the next is one more than the highest, not the count.
        std::vector<Entry> e = {{"100", true, 7}, {"200", true, 2}, {"300", true, 5}, {"before-import-1", false, 0}, {"400", false, 99}};
        check_msg(nextSeq(e) == 8, "the next number is one more than the highest of the marked folders (an unmarked 99 does not count)");
        e.push_back({"500", true, 50, true});   // a link
        check_msg(nextSeq(e) == 8, "a link does not count");
    }
    check_msg(newName({}, 1765000000) == "1765000000", "a free name is the time");
    check_msg(newName({{"1765000000", true, 1}}, 1765000000) == "1765000000-2" && newName({{"1765000000.partial", false, 0}}, 1765000000) == "1765000000-2" &&
                  newName({{"1765000000"}, {"1765000000-2"}}, 1765000000) == "1765000000-3",
              "a taken name, or its unfinished form, gets -2, -3");

    // ---- what goes ----
    {
        // The clock went back after backup 4: "1000" is newer (seq 4) than the later-named ones. Keep 3: seq 1 and 2 go.
        std::vector<Entry> e = {{"5000", true, 1}, {"6000", true, 2}, {"7000", true, 3}, {"1000", true, 4}};
        auto gone = toDelete(e, 3, "1000");
        check_msg(gone == std::vector<std::string>{"5000"}, "the oldest sequence number goes, not the oldest name or time");
        gone = toDelete(e, 2, "1000");
        check_msg(gone == (std::vector<std::string>{"5000", "6000"}), "keep 2: the two lowest numbers go, in order");
        check_msg(toDelete(e, 4, "1000").empty() && toDelete(e, 9, "").empty(), "nothing goes while there are no more than keep");
        check_msg(toDelete(e, 0, "").size() == 3 && toDelete(e, -3, "").size() == 3, "keep below 1 keeps the newest one");
        check_msg(toDelete(e, 1, "5000") == (std::vector<std::string>{"6000", "7000", "1000"}), "the folder just made is never removed, and counts as the one kept");
    }
    {
        std::vector<Entry> e = {{"100", true, 1}, {"200", true, 2},
                                {"before-import-1700000000", false, 0}, {"before-test-save-1700000000", false, 0}, {"1700000000", false, 0}, {"300", false, 0},
                                {"400", true, 3, true},   // a link
                                {"500.partial", true, 4}, {"600.partial", false, 0}, {"700.partial", false, 0, false, true, true}, {"notes", true, 9}, {"800", true, 5, false, false}};
        e.back().directory = false;   // a file named like a backup
        const auto gone = toDelete(e, 1, "");
        check_msg(gone == (std::vector<std::string>{"500.partial", "700.partial", "100"}),
                  "unfinished folders of ours go, then the oldest marked backups; folders without the marker, links, files and other names stay");
    }

    // ---- on disk ----
    {
        testsup::TempDir tmp("backups");
        const fs::path base = tmp.path / "backups";
        // Earlier folders: a marked backup 1..6, an old launcher's backup (no marker), the folders that hold moved-aside saves.
        for (uint64_t i = 1; i <= 6; ++i) backupFolder(base, std::to_string(1000 + i), i);
        testsup::write_file(base / "1700000000" / "local" / "save", "old launcher");
        testsup::write_file(base / "before-import-1700000001" / "x", "moved aside");
        testsup::write_file(base / "before-test-save-1700000002" / "x", "moved aside");
        testsup::write_file(base / "before-save-repair-1700000003" / "x", "moved aside");
        testsup::write_file(base / "notes.txt", "mine");
        testsup::write_file(base / "1999.partial" / "local" / "save", "died during the copy");
        testsup::write_file(base / "1998.partial" / "mine.txt", "somebody's folder");
        auto made = make(tmp.path, 2000, fill);
        check_msg(made.dir == base / "2000" && made.seq == 7 && fs::exists(made.dir / "local" / "save") && fs::exists(made.dir / Marker), "the backup is made, numbered 7 and marked");
        check_msg(!fs::exists(base / "2000.partial"), "no unfinished folder is left");
        uint64_t n = 0;
        std::string marker;
        {std::ifstream in(made.dir / Marker);marker.assign(std::istreambuf_iterator<char>(in), {});}
        check_msg(parseMarker(marker, n) && n == 7, "the marker on disk says 7");
        const auto left = names(base);
        // 7 marked backups, keep 5: numbers 1 and 2 go. The unmarked, the moved-aside folders and the file stay; the dead partial copy goes; a foreign partial stays.
        check_msg(left == (std::set<std::string>{"1003", "1004", "1005", "1006", "2000", "1700000000", "before-import-1700000001", "before-test-save-1700000002",
                                                    "before-save-repair-1700000003", "notes.txt", "1998.partial"}),
                  "the newest 5 stay; folders without the marker, the moved-aside saves and a foreign partial folder stay; a dead copy of ours goes");
        check_msg(made.removed.size() == 2 && fs::exists(base / "1700000000" / "local" / "save") && fs::exists(base / "before-import-1700000001" / "x"), "what was removed is reported; the old and moved-aside saves are intact");
        // The same second: -2.
        auto again = make(tmp.path, 2000, fill, 5);
        check_msg(again.dir == base / "2000-2" && again.seq == 8 && !fs::exists(base / "1003") && fs::exists(base / "2000"), "a second backup in the same second is -2, number 8, and the next oldest goes");
        // A clock set back: the number still goes up and the older-named folder is the newest.
        auto early = make(tmp.path, 5, fill, 5);
        check_msg(early.seq == 9 && fs::exists(early.dir) && !fs::exists(base / "1004"), "a clock set back does not make the new backup look old");
        // keep 0 keeps one.
        auto last = make(tmp.path, 6, fill, 0);
        check_msg(fs::exists(last.dir) && names(base).count("6") == 1, "keep 0 still leaves the new backup");
    }
    {   // A copy that fails leaves nothing of its own and removes nothing else.
        testsup::TempDir tmp("backups-fail");
        const fs::path base = tmp.path / "backups";
        for (uint64_t i = 1; i <= 6; ++i) backupFolder(base, std::to_string(100 + i), i);
        bool threw = false;
        try {
            make(tmp.path, 300, [](const fs::path& p) { testsup::write_file(p / "local" / "save", "half"); throw std::runtime_error("disk full"); }, 5);
        } catch (const std::runtime_error& e) { threw = std::string(e.what()) == "disk full"; }
        check_msg(threw, "the copy's error comes through");
        check_msg(names(base) == (std::set<std::string>{"101", "102", "103", "104", "105", "106"}), "a failed copy leaves no folder and prunes nothing");
    }
    {   // Links are never followed or removed.
        testsup::TempDir tmp("backups-link");
        const fs::path base = tmp.path / "backups", outside = tmp.path / "outside";
        for (uint64_t i = 1; i <= 5; ++i) backupFolder(base, std::to_string(100 + i), i);
        backupFolder(outside, "target", 1);   // a folder with our marker, outside the backups folder
        std::error_code ec;
        fs::create_directory_symlink(outside / "target", base / "50", ec);
        if (!ec) {
            make(tmp.path, 400, fill, 5);
            check_msg(fs::is_symlink(base / "50") && fs::exists(outside / "target" / "local" / "save"), "a link to a marked folder is neither listed nor removed");
            check_msg(!fs::exists(base / "101") && fs::exists(base / "102"), "the real folders were pruned as usual");
        }
    }
    if (failures) return 1;
    std::puts("backups tests passed");
    return 0;
}
