// The link's diagnostics rules (netstats.h): rates, the stats line, the refusals in plain words, the file the game writes for the
// launcher and the checklist after 60 s. Mutants: NETSTATS_REST, NETSTATS_WRAP, NETSTATS_STALE, NETSTATS_REFUSAL, NETSTATS_PARSE,
// NETSTATS_SLOW.
#include "../netstats.h"
#include <cstdio>
#define TEST_LABEL "netstats"
#include "../../common/test_support.h"

using namespace ds::netstats;
using ds::broadcast::Refusal;

static bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

int main() {
    // ---- rates ----
    {
        Counters a, b;
        b.txBytes = 30000; b.rxBytes = 50000;
        b.txChannel[1] = 4000; b.txChannel[2] = 2000;
        b.rxChannel[1] = 6000; b.rxChannel[2] = 5000;
        b.refused = 5; b.malformed = 1;
        const Rates r = ratesOf(a, b, 10000);
        check_msg(r.valid && r.txBps == 3000 && r.rxBps == 5000, "the totals are bytes per second over the window");
        check_msg(r.txChannelBps[1] == 400 && r.txChannelBps[2] == 200 && r.rxChannelBps[1] == 600 && r.rxChannelBps[2] == 500, "the mule and enemy channels are counted on their own");
        check_msg(r.txChannelBps[0] == 2400 && r.rxChannelBps[0] == 3900, "the presence channel is what is left of the total");
        check_msg(r.refusedX10 == 5 && r.malformedX10 == 1, "refused entries and unreadable datagrams are per second times 10 (0.5/s and 0.1/s)");
        check_msg(!ratesOf(a, b, 0).valid, "no time passed: no rates");
        // The link restarted: every counter went down, which reads as nothing for that window and not as a huge number.
        Counters high = b;
        const Rates restarted = ratesOf(high, a, 10000);
        check_msg(restarted.valid && restarted.txBps == 0 && restarted.rxBps == 0 && restarted.txChannelBps[0] == 0 && restarted.refusedX10 == 0, "a counter that went down reads as 0");
        // Channels bigger than the total (a snapshot taken between two counters) leave the presence channel at 0, not wrapped.
        Counters c;
        c.txBytes = 100; c.txChannel[1] = 150;
        check_msg(ratesOf(Counters(), c, 1000).txChannelBps[0] == 0, "channels larger than the total leave the presence channel at 0");
        Counters huge;
        huge.txBytes = 0xFFFFFFFFFFull;
        check_msg(ratesOf(Counters(), huge, 1).txBps == 0xFFFFFFFFu, "a rate too large for 32 bits is capped");
    }
    check_msg(kbs(0) == "0.0" && kbs(1024) == "1.0" && kbs(1536) == "1.5" && kbs(1023) == "0.9" && kbs(12345) == "12.0", "KB/s with one decimal, cut");

    // ---- the line ----
    {
        Line l;
        l.state = "online"; l.nearby = 2; l.rttMs = 41; l.offsetMs = -3;
        l.rates.txBps = 3072; l.rates.rxBps = 5120;
        l.rates.txChannelBps[0] = 2048; l.rates.txChannelBps[1] = 512; l.rates.txChannelBps[2] = 512;
        l.rates.rxChannelBps[0] = 4096; l.rates.rxChannelBps[1] = 512; l.rates.rxChannelBps[2] = 512;
        l.rates.refusedX10 = 5; l.rates.malformedX10 = 0;
        check_msg(statsLine(l) == "stats 10s: online, near 2, rtt 41 ms, clock offset -3 ms; sent 3.0 KB/s (presence 2.0, mules 0.5, enemies 0.5), "
                                  "received 5.0 KB/s (presence 4.0, mules 0.5, enemies 0.5); refused 0.5/s, unreadable 0.0/s",
                  "the stats line: window, state, near, round trip, offset, bytes per kind, refusals");
        l.rttMs = -1; l.state = "connecting";
        check_msg(has(statsLine(l), "connecting, near 2, rtt unknown;") && !has(statsLine(l), "clock offset"), "an unknown round trip says so and leaves the offset out");
    }

    // ---- refusals ----
    {
        const std::string full = refusalText(Refusal::Full), used = refusalText(Refusal::IdInUse), build = refusalText(Refusal::Build);
        check_msg(refusalText(Refusal::None).empty(), "no refusal, no text");
        check_msg(has(full, "full") && has(used, "already signed in") && has(used, "Close the other game") && has(build, "different version") && has(build, "Update"),
                  "each reason says what happened and what to do");
        check_msg(full != used && used != build && full != build, "the three reasons read differently");
        const std::string unknown = refusalText(static_cast<Refusal>(9));
        check_msg(has(unknown, "reason 9") && has(unknown, "server's log"), "a reason this build does not know still says something");
    }

    // ---- the link file ----
    {
        LinkState s;
        s.state = "connecting"; s.seconds = 75; s.updated = 1765000000; s.reason = reasonWord(Refusal::None);
        const std::string text = linkStateText(s);
        check_msg(text == "openstrand-link 1\nstate=connecting\nseconds=75\nupdated=1765000000\nreason=none\n", "the file's layout");
        LinkState back;
        check_msg(parseLinkState(text, back) && back.state == "connecting" && back.seconds == 75 && back.updated == 1765000000 && back.reason.empty(), "the file reads back");
        check_msg(parseLinkState("openstrand-link 1\r\nstate=refused\r\nseconds=1\r\nupdated=5\r\nreason=in_use\r\nextra=ignored\r\n", back) && back.reason == "in_use", "line ends of Windows and unknown keys are accepted");
        check_msg(!parseLinkState("", back) && !parseLinkState("openstrand-link 2\nstate=online\nseconds=1\nupdated=5\n", back) && !parseLinkState("state=online\nseconds=1\nupdated=5\n", back),
                  "another version or no header is not this file");
        check_msg(!parseLinkState("openstrand-link 1\nstate=happy\nseconds=1\nupdated=5\n", back) && !parseLinkState("openstrand-link 1\nstate=online\nseconds=x\nupdated=5\n", back) &&
                      !parseLinkState("openstrand-link 1\nstate=online\nseconds=1\n", back) && !parseLinkState("openstrand-link 1\nstate=online\nseconds=99999999999\nupdated=5\n", back) &&
                      !parseLinkState("openstrand-link 1\nstate=online\nseconds=1\nupdated=-5\n", back),
                  "an unknown state, a number that is none, a missing line and a number too big are refused");
    }

    // ---- what the launcher says ----
    {
        check_msg(!connectingTooLong("connecting", 59) && connectingTooLong("connecting", 60) && connectingTooLong("connecting", 600), "the checklist starts at 60 s");
        check_msg(!connectingTooLong("online", 600) && !connectingTooLong("offline", 600) && !connectingTooLong("refused", 600), "only a link that is connecting is too slow");
        const int64_t now = 1765000100;
        LinkState s;
        s.state = "connecting"; s.seconds = 61; s.updated = now - 5;
        const std::string note = launcherNote(s, now);
        check_msg(has(note, "after 61 s") && has(note, "\n1. ") && has(note, "\n5. ") && has(note, "Join a friend") && has(note, "UDP"), "a slow connection gets the numbered checklist");
        s.seconds = 20;
        check_msg(launcherNote(s, now).empty(), "a connection that is not slow yet gets nothing");
        s.seconds = 600; s.updated = now - 41;
        check_msg(launcherNote(s, now).empty(), "a file older than 40 s (the game ended or hung) is not shown");
        s.updated = now + 6;
        check_msg(launcherNote(s, now).empty(), "a file from the future is not shown");
        s.updated = now - 40;
        check_msg(!launcherNote(s, now).empty(), "40 s old is still shown");
        s.state = "refused"; s.seconds = InUseS - 1; s.updated = now; s.reason = "in_use";
        check_msg(launcherNote(s, now).empty(), "a player whose line came back is not told about his own old one");
        check_msg(!worthSaying(Refusal::IdInUse, 0) && worthSaying(Refusal::IdInUse, InUseS) && worthSaying(Refusal::Full, 0) && worthSaying(Refusal::Build, 0) && !worthSaying(Refusal::None, 100), "only that one waits");
        s.seconds = InUseS;
        check_msg(launcherNote(s, now) == refusalText(Refusal::IdInUse), "a refusal is said in its own words");
        s.reason = "full"; s.seconds = 3;
        check_msg(launcherNote(s, now) == refusalText(Refusal::Full), "the server being full");
        s.reason = "build";
        check_msg(launcherNote(s, now) == refusalText(Refusal::Build), "another version");
        s.reason = "from_a_newer_game";
        check_msg(has(launcherNote(s, now), "refused this player"), "a reason this launcher does not know still says the server refused");
        s.state = "online"; s.reason.clear();
        check_msg(launcherNote(s, now).empty(), "an online link has nothing to say");
        check_msg(std::string(reasonWord(Refusal::Full)) == "full" && std::string(reasonWord(Refusal::IdInUse)) == "in_use" && std::string(reasonWord(Refusal::Build)) == "build" &&
                      std::string(reasonWord(Refusal::None)) == "none", "the words the game writes are the ones the launcher reads");
    }
    if (failures) return 1;
    std::puts("netstats tests passed");
    return 0;
}
