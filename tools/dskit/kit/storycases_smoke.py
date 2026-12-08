#!/usr/bin/env python3
"""Two players split the four cases of a main story order (mod config `share_story_cases`, with `group_orders`).
Authored game-free; the live runs are pending. Usage: storycases_smoke.py TAG [--players 2|3] [--baseline autosave1|scattered] [--scenario split|early|idle|always|keep|dupremove|take|ruleoff|rulechange|together|together_leave|ask|ask_timeout|all|allow] [--order 1|5] [--dry|--plan]
[--warm [--from STAGE]] (dskit smoke storycases TAG).

Two group-play copies (group_live.Live: cold, or `--warm` on a session made `dskit warm up TAG --for storycases`) on the
Episode 1 save `ep1 --only autosave1`, where main order id 10 (order 1) is under way and both porters stand at its terminal
carrying all four of its cases (units 0..3; the order's id is 10 in decimal, `a` in missions.py's hex). Judged from process
state only (the native readers, never a log line or a picture): missions.py's order rows (state, result mask), unit rows
(`unit key`: state 2 = delivered) and cargo records (`cargo`: unit, `live` 2 on the porter, 1 in the world) in BOTH games,
the recorded pids' crash records, and the UI state line (terminal layers, cutscenes). Pictures of each terminal before a
confirm are kept for the record, never judged.

Stages (--from STAGE resumes a warm run; each stage's values are in report['values']):
 see       both copies show each other; both are woken (`tap C` twice), stand at the terminal (`puppet.ride place
           -128.13 -330.06 131.2 266`) and carry all four cases of order 10 (rows open, order Progress).
 holds     s0 keeps cases 0,1 and s1 keeps 2,3 (a third copy: s0 0,1, s1 2, s2 3): the copies the other does not hold are
           gone in each game, no row delivered. TOLERANT: the hold is looked for for STORYCASES_HOLD_WAIT s (25); when every
           game still carries all four the feature has no hold (yet): the stage is skipped (report optional.holds) and the
           split is made by hand (`puppet.cargo unitlose 10*10+n` of the other's units in each game), so the hand-in
           stages still test what they can. STORYCASES_HOLD=VERB first sends `puppet.cargo VERB <10*10+n>` to the holder.
 partial   s0 hands in its cases as a PARTIAL delivery at its own terminal (a third copy: s1 too; the terminal takes the friends' cases lying
           beside it too: what it delivered is read from the game): its rows are what it delivered, nothing of it still carried, the order
           still Progress. In every OTHER game (the mod's design of 2026-12-01: a friend's hand-in is a real case at this game's destination,
           no row is written): its rows stay its own (the handed units NOT delivered, checked explicitly), what it carries stays, and while
           its porter is far from the destination there is no record of the handed units (order 5: the others start 1.2 km away: checked,
           then every porter is placed near); within 30 m one case per step of each handed unit it has no record of lies within
           GOAL_TOL of the goal (live 1; up to 25 s per missing case) and its log has 'STORYCASES unit N of order X handed in by another
           player'. An order that completed, or the next order under way, fails the stage.
 complete  the last player (s1) hands in his own cases with Complete Order: before the confirm the porter carries exactly his own and
           every other open row lies at his destination (waits up to 25 s per missing case, judged from the cargo records); the order
           completes through his own terminal (order 1: result mask 4 and order 20 under way; order 5: mask 4 and every row closed).
 last      every other player (who handed in his share and carries nothing, required) goes to his own terminal: his friends' cases lie there;
           he hands them in with Complete Order, nothing is picked up (no E press), and the order completes (as above). (A third copy: s1
           the same.)
 clean     nobody crashed (the crash records of every recorded pid), every game alive, no error line in the feature's
           log lines (GROUPORDER / STORYCASE* / ORDER* with error, exception, assert, fatal, crash or abort).

Scenarios (--scenario split|early|idle, env STORYCASES_SCENARIO; default split = everything above, unchanged). early and idle
need --baseline autosave1 and (with --players 3, below; two players after it) start like the three-player split: s0 carries 0,1, s1 carries 2, s2 carries 3, no row
delivered, every game's order 10 Progress. Rows are the game's unit rows (D = delivered, o = open); C = cases on the porter or in
the world (a delivered unit's stored record at 0,0,0 is no case). The expected rows are worked out from the mod's rules (group-orders.md
'Shared story cases', mod/storycases.cpp): a partner's hand-in marks a unit delivered, except the game's last open row (several
reports together still leave one, the lowest units first); a carried copy of a unit another player handed in is removed, never the
last open row's; a case held by another player is not remade while the row is not the last, and a last row waits for the holder
("waiting for another player to bring unit U", once) until the holder hands that unit in (the case comes at once) or the hold
expires (120 s lease, then a 15 s take-over wait); an order is never completed for another player.
 early    s2 completes the order FIRST with only unit 3 (Complete Order offers itself at any count, min 1).
          early       before the confirm (own explicit decision, not decide_pre_complete): s2 open 0,1,2,3, carries exactly [3], order
                      Progress. After: s2 result 4 and order 20 under way. Then s0: D 3, o 0,1,2, C 0,1 (carries both, nothing else);
                      s1: D 3, o 0,1,2, C 2; order 10 Progress, order 20 not under way in both; the same again STORYCASES_SETTLE s later
                      (8: no later row appears).
          partial     s1 hands in 2 as a partial (before: D 3, carries [2], open 0,1 stay): then s0 D 2,3 o 0,1 C 0,1; s1 D 2,3 o 0,1 C none
                      (the open 0 and 1 are held by s0: not remade); both Progress.
          last        s0 completes with 0,1 (open rows exactly 0,1, carried): result 4, order 20. s1: the share of 0,1 delivers 0 and keeps
                      the LAST open row 1: exactly one open row (judged, not assumed) and a case of it (the hand-in came from s0: the case
                      comes at once); picked up if it lies in the world, then s1 completes: result 4 and order 20. (So s1 meets the last-
                      open-unit rule; s0's own two units end the order, it never has a single open unit left.)
 idle     same split; s0 hands in 0,1 as a partial, s1 hands in 2 as a partial (the `partial` stage: D 0,1 then 0,1,2 in every game, order
          Progress). s2 does nothing and keeps carrying 3.
          idle        for STORYCASES_IDLE_S (40) s: s0 and s1 have exactly one open row (unit 3), D 0,1,2, NO record of unit 3 (cargo live 1
                      or 2), order 10 Progress; s2 still carries [3]; their logs have 'waiting for another player to bring unit 3'.
          leave       s2's game is stopped (the recorded stop of the runtime, only that recorded process; the clean stage and the ending
                      treat it as expected: s2 must be gone, the others alive, no crash record). Within STORYCASES_LEAVE_S (200 = lease 120 +
                      take-over wait 15 + slack) s0 and s1 each have a case of unit 3 (record live 1 or 2) with the rows as before.
          last        each completes the order with it (a case in the world is picked up): result 4 and order 20 under way.
Never in a warm session (s2's game is stopped). A scenario's stage names are in its --plan.
 TWO PLAYERS (--players 2, memory for two games only): the split is the pair's s0 0,1; s1 2,3, and s1 first LOSES its case of 2 (stage
 `release`: puppet.cargo unitlose 10*10+2 in s1, an artefact of the split). By the rules the hold of 2 is released and, nobody carrying 2,
 s0 remakes it after the 15 s take-over wait (s1 may remake one in its own world too: recorded, not judged): s0 has C 0,1 on the porter
 and a case of 2 in the world (live 1), no row delivered, order Progress; s1 carries exactly [3]. From here s1 plays s2's part.
 early    release; s1 completes FIRST with only [3] (open 0,1,2,3, carries exactly [3]): result 4, order 20. s0: D 3, carries 0,1, cases
          0,1,2 (the regained 2 stays, it is an open row), order Progress (and again 8 s later). Then s0 picks up 2 and completes with
          Complete Order: its open rows are exactly 0,1,2, all carried: result 4 and order 20 (stage early_last).
 idle     no release: the split is s0 0,1,2 and s1 [3], made in holds (picking a case up beside the terminal failed live). s0
          hands in 0,1,2 as a partial (D 0,1,2 in both games, s0 open [3] and s1 open [3], order Progress), then idle (40 s: s0 has no
          record of 3, logs the waiting line, s1 still carries 3), leave (s1 is stopped by the recorded stop; within 200 s s0 has a case
          of 3) and last (s0 completes with it).

The proven terminal recipe (2026-11-30, storycargo): `key F 2000`; ENTER, wait 1800, ENTER; a tutorial box (UI state layers
x/1) is dismissed with ENTER until x/0; PARTIAL: ENTER opens the command popup (layers x/5), ENTER moves the order to Partial
Delivery (layers x/0); then `key ENTER 1500` with 3.5 s waits, three times, confirms. COMPLETE: the same without the two
ENTERs. A confirm without the partial choice completes order 1 at any count (Min.1), so before every confirm the state is
read from the processes and the confirm is NEVER pressed when it would not be what the stage means (a partial: the porter
carries exactly its own cases, nothing yet delivered but the earlier hand-ins, the order Progress; a complete: the open rows
are exactly its own and carried). Cutscenes, pause dialogs and Resume Game after a confirm are skipped as storydrive.py does
(its classify/action_for); a UI state that does not change for STORYCASES_STUCK_S (90) s, or no calm gameplay within
STORYCASES_SKIP_S (300) s, fails the stage.

After every confirm the game shows Results screens (flags ...+Result: a partial also returns lost cargo) and the mod does
nothing meanwhile: the scenario reads the rows right after the confirm (report rows_after_confirm_*), presses LMB then ENTER
until gameplay (Esc for a terminal list left up, the cutscene skips as before) and reads them again (rows_in_gameplay_*).
Before each terminal the other porters are placed 4 m off the stance and a failed open is retried up to three times.
--baseline scattered (ep1 --only quicksave1; both carry 0 and 1, cases 2 and 3 lie in the world): `holds` becomes s0 picking up
unit 2 and s1 unit 3 (placed beside each, E); within STORYCASES_SYNC_S the other game's copy must be gone and the carrier's
stay (cargo records only); then both walk to the terminal (goto, 18 s) before the stance. s0 then hands in 0,1,2 and s1 3.

Options: --players 3 (or STORYCASES_PLAYERS=3) runs three copies s0 s1 s2 (README "Three copies: trio"): NOT tried live,
a cold run deploys and restores only s0 s1 (run `dskit trio deploy TAG` first; s2's ending is trio's), and warm sessions
are for pairs. STORYCASES_PICKUP_HEADING (180) the heading the porter is placed with beside a case on the ground.

ORDER 5 (--order 5, env STORYCASES_ORDER, default 1 = everything above, unchanged; ORDER_TABLE holds each order's constants and
use_order() selects them). Main order id 60 (0x3c; next 70 = 0x46, Available from the start), SIX cases (units 0..5, all small),
the save baseline story-11-order5-taken for ALL copies (savebase.py sN story-11-order5-taken: the host's slot 0 save, all six
cases on the porter at the Waystation West of Capital Knot City, the order Progress); the destination is the Distribution Center West
of Capital Knot City terminal at -441.22 264.47 136.53 (`puppet.cargo goal 60`). Differences from order 1:
 stance    a stage after `see`: s0 is placed on stances around the goal (findterm.py's: rings of 1.4, 2.2 and 1.9 m, eight points each, both
           sides, heading towards the goal and the opposite), woken, F pressed, until the UI says TerminalOperation; the first that opens
           is the run's stance (values.stance.found, every try in values.stance.tried; a warm --from run takes it from the kept values).
           Nothing opens: the stage fails, no guess is ever used. Other porters wait 4.5 m off it. `see` places nobody (no stance yet).
 splits    two players 0,1,2 / 3,4,5; three 0,1 / 2,3 / 4,5 (early and idle: 0,1,2 / 3,4 / 5, the last player holds exactly the last
           unit; two players idle 0..4 / 5; two players early 0,1,2 / 3,4,5 with `release` losing 3). Emulated by unitlose of the units a
           slot does not keep (`puppet.cargo unitlose 60*10+u`: the mod reads mission = value / 10, unit = value % 10).
 judging   a finished order is NOT recognised by the next order (it is Available already): order 60's row has result mask 4 and the
           last open unit row is closed (an early Complete Order: the rows of its own hand-in; the others may stay open).
 terminal  the same keys and screens as order 1 (two taps of C, place, F 2000, ENTER twice, 'Confirm Consignment' COMPLETE = ENTER held
           1500; a partial = the command popup's ENTER and ENTER); a placed porter is waited for PLACE_WAIT s (8; 1.5 on order 1).

OPTION SCENARIOS (2026-12-01; order 5, two players, authored game-free, not run live): the options of shared story cargo that no earlier
run tried. Each runs on order 5 (Min 6) with two players, since its porters start 1.2 km from the destination: the 60 m rule decides who
makes cases at the destination (mod/storycases.cpp:397 near(), :401 destination), and on order 1 both porters stand at the terminal, so
`always` would make cases in BOTH games and the premise (only the player at his terminal gets them) would not hold. These scenarios search
the destination stance with the LAST player (s1; the others never leave their start 1.2 km away: the judges of `always` fail otherwise).
The rules are server rules (`--policy-set`, STORYCASES_RULES adds or changes them; a rule that contradicts the scenario's own is refused).
 always     rule story_last_case=always. Both carry all six; each game loses the other's units by hand (stage `always_holds`: s0 keeps 0,1,2,
            s1 3,4,5; nobody hands in). s1 is near the destination: the three missing cases are made there at once although s0 carries them
            (cpp:401, :426-455), one per step; s0 (far) makes none. s1 completes alone at his terminal (stage `complete`). Then (stage `left`)
            s0: rows all open, order Progress, his carried 0,1,2 are removed (s1 handed in all six, so they are delivered duplicates, cpp:365-374),
            no case while he is far; placed near the destination all six lie there one by one, none doubled; then `last` completes his order
            with them (nothing is picked up). Judged not stuck by the finish.
 duplicates (keep, dupremove, ruleoff): both games carry all six (the baseline; a taken order gives every player every case and the hold logic only
            removes world copies, cpp:406-411, so the duplicates stay): this is the carried duplicate of a unit a friend will hand in. s1 completes with
            his six. Then (stage `left`) s0 holds the same six: with the default `remove` (dupremove) they are removed and all six arrive at the
            destination (cpp:365-374, 426-455); with story_delivered_cargo=keep (keep) he keeps all six and NO second copy is made for them (cpp:365,
            :432 exists); with story_cases=off (ruleoff, the players' own setting on) nothing at all happens: nothing held, removed or made, no
            STORYCASES line in either log (sharing off: cpp:50-52). `last` / `kept_last` then completes s0's order (the order is his own).
 take       rule story_take_cases=share on baseline story-10-order4-done (order 4 done, order 5 offered at the Waystation West terminal). s0 takes order 5
            (all six cases on his porter, nobody holds them: he keeps all), then s1 takes it: his six fresh copies are removed (cpp:320-351, within 60 s
            of the order's change to under way, units another player holds under a fresh lease), so s1 carries none and has no case, every unit is
            carried by exactly one game, the order is under way for both. The info text 'Your group already carries N of these cases.' (cpp:490) is
            a HUD notice: the log only says `NOTICE shown: strand` (mod/notice.cpp:189), so the smoke judges that a notice was shown and keeps a
            picture; the words are NOT read from process state. The pad steps that take the order (function take_order_pad, TAKE_ORDER_PAD)
            were played by hand once in each of two games.
 ruleoff    players' own setting on, server rule story_cases=off from the start: the duplicates scenario above with every game as without the feature.
 rulechange story_cases off -> on -> off during play (the owner call POST owner/policy of the running server, as dashboard_smoke makes it; the mod
            reads the policy every 10 s, cpp:359 and storycases.h PolicyReadMs): stage `rule_off` nothing happens (both carry six, no STORYCASES
            line); `rule_on`: the holds start (a `held` line of each unit in a log; nothing removed or made); the existing `holds` stage splits
            the cases by hand; `rule_off_again`: sharing stops, the absent cases are restored (cpp:457-467: not away, not claimable, not present)
            so every game has all six, none twice, and no new STORYCASES line comes afterwards.

TOGETHER SCENARIOS (2026-12-01; order 5, authored game-free, not run live; server rule story_finish=together, set by the scenario; mod/storycases.cpp
:300-335 the meeting, :495-497 the destination; the arrival radius is 60 m, :76). Only s1 (`together`; s0 for `together_leave`) ever stands at his
terminal at first, the others start 1.2 km away (the waystation, WAYSTATION). STORYCASES_RULES=story_last_case=always may be added: the waiting
then also has to hold back the always rule (cpp:495), a build that ignores the waiting fails there.
 together        stages see, stance, holds (as split: s0 0-2, s1 3-5; three 0,1 / 2,3 / 4,5), then
   alone         for STORYCASES_TOGETHER_WAIT_S (40) s every game carries exactly its own cases, has a case of nothing else (nothing made at s1's terminal,
                 none lying anywhere) and the order is Progress; the info 'R of N players are at the destination. Waiting for the others.' is only a
                 NOTICE line (a check, with a picture: `NOTICE shown: strand`, notice.cpp:189), never its words.
   halfway       (three players) s0 is placed within 60 m (2 of 3): the same looks for half the time, nothing made anywhere.
   meet          the far players are placed 4.5 m off the stance: in EVERY game each open unit without a record is made one by one at its own terminal (up to 25 s
                 per missing unit, GOAL_TOL 5 m), also those friends still carry, which stay on their porters (judged apart: `friends_carried_cases_stay`),
                 none twice, no row delivered, the order Progress; the same again 20 s later; each game's NOTICE count grew ('Everyone is here: hand in now.').
   away          s1 is placed at the waystation and looked at for STORYCASES_AWAY_WAIT_S (30) s: nothing is un-made in any game (the meeting is latched);
                 he comes back and nothing changed or doubled.
   together_complete  s0, then each other player, hands in with Complete Order at his own terminal (the first covers his carried cases and the friends'
                 lying ones; for the others the friend's hand-in has removed his carried duplicates and made all six at his terminal: waited for, nothing
                 is picked up): after each, no other game is completed; at the end every game has result 4 and no unit rows.
 together_leave  two players; stages see, stance (s0), holds, alone (s0 at the terminal, s1 far), then
   gone          s1's game is stopped (the recorded stop, expected); within STORYCASES_LEAVE_S (200: the 120 s lease, the 15 s take-over wait, slack) s0 has a
                 case of each of s1's units (made, or back; where it lies is not judged), still carries his own, none twice.
   finish        a regained case that lies away from the terminal is picked up where it lies (the area loads), then s0 completes alone: result 4.
Not known: how the NOTICE lines count (one per info), where a left player's cases come back, whether an arrival is made one per look (only recorded).

EARLY-FINISH SCENARIOS (2026-12-01; order 1 only, authored game-free, not run live; the server rule story_early_finish is set by the scenario,
STORYCASES_RULES may add others; mod/earlyfinish.cpp, mod/mod_runtime_handin.cpp, mod/handin_gate.cpp, docs/reference/features/group-orders.md
"Finishing early"). Order 1 offers Complete Order at any count (Min 1): the split is s0 0,1 and s1 2,3 (three players s0 0,1, s1 2, s2 3; the
LAST player is the one who confirms, `the asker`, and the others are `the voters`); nothing is lost and nobody else's case lies at his terminal,
so his Complete Order with his own cases is early (the mod: missing = open rows that are neither on the page nor handed in by a friend nor stored,
earlyfinish.cpp:15-39). Every game gets `puppet.handin trace on` first: the log then has `HANDIN consume ... verdict=back|pass ... [order=a choice=0
units=2:1,3:1,]` for each confirm (handin_native.cpp:42-46; order in hex, choice 0 complete, 1 partial, flags bit 1 = on the page). The judges
are decide_* functions on the process state (rows, cargo, order, UI line); the log lines are checks beside them.
 ask          rule ask. stages ask_held, ask_vote, ask_finish, ask_last.
   ask_held   the asker confirms Complete Order with his own cases (judged before: decide_pre_early): HELD BACK (earlyfinish.cpp:137-138, :94-143): its
              rows untouched, its cases still carried, the order Progress (no result 4, the next order not under way), the page back at the terminal menu
              (UI TerminalOperation, layers x/0: not trapped, live 2026-12-01 layers=14/0); the log verdict=back, `EARLYFINISH order 10 asked, N cases
              missing` (cpp:92) and a notice.
   ask_vote   every voter reads the question (HUD 'NAME wants to finish ... Hold F10 to agree', never readable from process state: a picture)
              and holds F10 for 1.2 s (pad `key F10 1200`; the mod asks 1 s, cpp:232); the proof that it reached him is his own log line
              `EARLYFINISH order 10 agreed to player P` (cpp:237: the hold only counts while a question is open). With three players one of two votes is
              no agreement. The asker's log then says `agreed by N of N` (cpp:301). The voters' rows, cases and orders stay as they were.
   ask_finish the asker confirms again at the same menu (within the 120 s permission, cpp:128-135): it PASSES (verdict=pass), the order completes
              with its story (result 4, the next order under way) and only his own cases were handed in; every voter: rows open, its cases not taken,
              the asker's cases lie at its terminal (as in `early`, strict).
   ask_last   the voter finishes as in early_last (two players: complete with 0,1 and the arrived 2,3; three players: the middle one's partial, then
              early_last).
 ask_timeout  two players, rule ask. ask_held as above, then ask_unanswered: nobody answers; for STORYCASES_ASK_WAIT_S (65) s after the first confirm
              the asker's order is still under way (rows untouched, cases carried, nobody else completed it), then 'not agreed in time' (cpp:282-284, a
              check). ask_partial: his partial delivery passes with the rule on (the gate holds Complete only, cpp:101: verdict=pass, choice 1).
              ask_left: s0's game is stopped (the recorded stop, expected); within STORYCASES_LEAVE_S (200) s1 has a case of each open unit again.
              ask_alone: s1 picks up what lies away and completes alone: the confirm passes, result 4 and the next order under way.
 all          rule all (two or three players). all_held: the asker's early confirm is held back as above with `EARLYFINISH order 10 held back, N cases
              missing` (cpp:122-124) and NO question (no `asked` line). all_again: the voters hold F10 (nothing to agree to: no `agreed to player`
              line) and the asker confirms again: held back again (the rule `all` knows no permission). all_partial: the asker's partial passes
              (a third player's too). all_last: s0 completes with its cases and the friends' arrived ones (nothing missing: verdict=pass), then each
              other completes from the arrived cases at his own terminal, carrying nothing. (Two players have one partial only: the second player's
              would be a whole hand-in, so the pair's `s0 partial` is its complete hand-in.)
 allow        rule allow (two or three players): the asker's early confirm passes at once (verdict=pass, result 4, no EARLYFINISH line in any log), the
              voters' rows open and their cases not taken, then ask_last. A build that asks under allow fails `allow_early`.
Judged failures (a pure decide_* each; the fake world has the matching mutant): an early finish through without agreement (decide_not_finished),
a hand-in recorded although held back (decide_nothing_handed; the voters' decide_unchanged), a player trapped (decide_menu; the terminal cannot be
reopened, the partial fails), an agreed finish still held back, the other player's cases taken, rule allow behaving as ask, rule all behaving as ask.
Unverified (assumptions, never read as facts): that the proposal arrives at a voter within STORYCASES_ASK_SHOW_S (5) s (the log line of his F10 is
the proof), that the three ENTER holds of CONFIRM make one gesture and so one verdict line, that a held-back confirm leaves the same menu for the
second confirm (live 2026-12-01 had it: layers=14/0), that other players' announcements (caseready) are fresh for every game at this point.

Documented assumptions (none confirmed live): the mod's lines for the feature start GROUPORDER or STORYCASE (only
collected and error-checked); a case the feature remakes for the game's last open unit is a cargo record of that unit
(`live` 1 in the world, 2 on the porter); the partial hand-in leaves the terminal list or the world (the stage presses
Esc until the world); a case on the ground is picked up with E held 0.6 s beside it. Order 5 adds: the minimum count of the
destination terminal ("Completion Possible N/N (Min.M)", M unknown), the completion judgement above, the destination stance being
one of the searched ones, and a porter placed about 1.2 km from where the save has him loading the area in PLACE_WAIT s."""
import json
import math
import os
import re
import sys

import storydrive

# The main orders this smoke can run on (--order N, env STORYCASES_ORDER; default 1): mission id (decimal; missions.py prints hex),
# the next order's id, the unit count, the save baseline's arguments (savebase.py sN ...), the terminal stance (puppet.ride place X Y Z
# HEADING; None = searched in stage `stance` around `goal`), how a finished order is recognised, how long a placed porter is waited for.
# splits: (scenario, players) -> {slot: units}; a missing (scenario, players) falls back to ('split', players); `lost` is the unit
# a two-player holder loses in `release`.
ORDER_TABLE = {
    1: dict(mission=10, next=20, units=(0, 1, 2, 3), baseline=('ep1', '--only', 'autosave1'), stance=('-128.13', '-330.06', '131.2', '266'),
            goal=None, completion='next', place_wait=1.5, lost=2, goal_at=('-128.13', '-330.06', '131.2'), goal_tol=8.0, far_others=False, min_all=False,
            splits={('split', 2): {0: (0, 1), 1: (2, 3)}, ('split', 3): {0: (0, 1), 1: (2,), 2: (3,)}, ('idle', 2): {0: (0, 1, 2), 1: (3,)}}),
    # Order 5 (live 2026-12-01): mission 0x3c, six small cases taken at the Waystation West of Capital Knot City, delivered to the
    # Distribution Center West of Capital Knot City (goal from `puppet.cargo goal 60`). The next order 0x46 is Available already, so
    # a finished order is judged by its own row (result mask 4) and its last open unit row closed, never by the next order.
    5: dict(mission=60, next=70, units=(0, 1, 2, 3, 4, 5), baseline=('story-11-order5-taken',), stance=None,
            goal=('-441.22', '264.47', '136.53'), completion='mask', place_wait=8.0, lost=3,
            goal_at=('-441.22', '264.47', '136.53'), goal_tol=5.0, far_others=True, min_all=True,   # the terminal: 'Completion Impossible 3/6 (Min 6)'
            splits={('split', 2): {0: (0, 1, 2), 1: (3, 4, 5)}, ('split', 3): {0: (0, 1), 1: (2, 3), 2: (4, 5)},
                    # the option scenarios (two players): always splits by hand; the duplicates scenarios leave every game all six; the
                    # take scenario: s0 takes first and keeps all six, s1 takes second and must end with none
                    ('always', 2): {0: (0, 1, 2), 1: (3, 4, 5)}, ('rulechange', 2): {0: (0, 1, 2), 1: (3, 4, 5)},
                    **{(name, 2): {0: (0, 1, 2, 3, 4, 5), 1: (0, 1, 2, 3, 4, 5)} for name in ('keep', 'dupremove', 'ruleoff')},
                    ('take', 2): {0: (0, 1, 2, 3, 4, 5), 1: ()}}),
}
ORDER_NO = 1
ORDER = NEXT = UNITS = STANCE = COMPLETION = PLACE_WAIT = LOST_UNIT = RAW_ROW = GOAL = GOAL_TOL = FAR_OTHERS = None   # set by use_order()
DELIVERED = 2                              # a unit row's state once handed in
WAKE = ['tap C', 'wait 1500', 'tap C', 'wait 2000']
OPEN_MORE = ['tap ENTER', 'wait 1800', 'tap ENTER']
CONFIRM = ['key ENTER 1500', 'wait 3500'] * 3
HELD_CONFIRM = ['key ENTER 1500', 'wait 4500']   # one press: a held-back confirm leaves the menu, where the next press opens the page again
OFF_STANCE = ('-128.1', '-325.5', '131.2', '0')   # about 4 m from the stance: where a porter waits while another uses the terminal
# Where order 5 is taken (ASSUMPTION: the Waystation West terminal where order 4 was handed in, which offers order 5) and the keys
# that take it, as played by hand in two games (see Scenario.take_order_pad).
TAKE_STANCE = ('305.85', '1157.09', '162.2', '270')
TAKE_ASIDE = ('303.0', '1152.0', '162.3', '0')   # where the other porter waits (played by hand)
# Played by hand on story-10-order4-done (both games): the first opening shows a tutorial box with speech, so it is dismissed and the
# terminal opened again (Take on Orders is then the choice). Orders 5 and 6 are both selected, Accept, a briefing of about 30 s over the
# Fabricate page, DOWN to Confirm, six Carry on Back, then hold ENTER for Confirm and Head out.
TAKE_ORDER_PAD = ['wait 16000', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 2000', 'tap ESC', 'wait 3500', 'key F 2000', 'wait 5000',
                  'tap ENTER', 'wait 2000', 'tap ENTER', 'wait 2500'] + ['tap ENTER', 'wait 2800'] * 4 + ['tap ENTER', 'wait 40000',
                  'tap DOWN', 'wait 1500', 'tap ENTER', 'wait 4000'] + ['tap ENTER', 'wait 1500'] * 6 + ['key ENTER 1500', 'wait 4000',
                  'key ENTER 1500', 'wait 5000']
RESULTS = ['key LMB 300', 'wait 1500', 'key ENTER 1500', 'wait 1500']   # the Results screens after a hand-in (lost cargo returned too)
VOTE = ['key F10 1200', 'wait 500']   # F10 held 1.2 s: the mod's agreement needs 1 s (earlyfinish.h HoldMs)
RESULT_FLAG = re.compile(r'flags=\S*\bResult\b')
TO_TERMINAL = ('-128', '-300', '132')   # the scattered start: walk here, wait, then the stance
WALK_S = 18
SCATTER_AT = {2: (81.7, 100.3, 139.5), 3: (-74.7, -159.2, 128.2)}   # where the scattered save's units 2 and 3 lie
PICKUP_OFFSETS = ((0.8, 0.0), (-0.8, 0.0), (0.0, 0.8), (0.0, -0.8))
FEATURE_LINE = re.compile(r'^(?:GROUPORDER|STORYCASE\w*)\b')
ERROR_LINE = re.compile(r'^(?:GROUPORDER|STORYCASE\w*|ORDER\w*|ERROR|FATAL)\b.*\b(?:error|exception|assert(?:ion)?|fatal|crash(?:ed)?|abort(?:ed)?)\b'
                        r'|^(?:ERROR|FATAL)\b', re.I)
STAGES = ('see', 'holds', 'partial', 'complete', 'last', 'clean')
SCENARIO_STAGES = {'split': STAGES,
                   'early': ('see', 'holds', 'early', 'early_partial', 'early_last', 'clean'),
                   'idle': ('see', 'holds', 'partial', 'idle', 'leave', 'last', 'clean')}
# The option scenarios (order 5, two players; see the docstring): the stages of each, the server rules it needs and what a friend's hand-in
# does to a carried duplicate in it (remove: the default rule; keep: story_delivered_cargo=keep; off: story_cases=off, nothing happens).
OPTION_STAGES = {'always': ('see', 'stance', 'always_holds', 'complete', 'left', 'last', 'clean'),
                 'dupremove': ('see', 'stance', 'duplicates', 'complete', 'left', 'last', 'clean'),
                 'keep': ('see', 'stance', 'duplicates', 'complete', 'left', 'kept_last', 'clean'),
                 'ruleoff': ('see', 'stance', 'duplicates', 'complete', 'left', 'kept_last', 'clean'),
                 'rulechange': ('see', 'stance', 'rule_off', 'rule_on', 'holds', 'rule_off_again', 'clean'),
                 'take': ('take_see', 'take_first', 'take_second', 'clean')}
OPTION_RULES = {'always': 'story_last_case=always', 'keep': 'story_delivered_cargo=keep', 'take': 'story_take_cases=share',
                'ruleoff': 'story_cases=off', 'rulechange': 'story_cases=off'}
DUPLICATE_RULE = {'always': 'remove', 'dupremove': 'remove', 'keep': 'keep', 'ruleoff': 'off'}
# story_finish=together (order 5; 2 or 3 players, together_leave 2): see the docstring. The stages of each, `halfway` only with three players.
TOGETHER_STAGES = {'together': ('see', 'stance', 'holds', 'alone', 'meet', 'away', 'together_complete', 'clean'),
                   'together_leave': ('see', 'stance', 'holds', 'alone', 'gone', 'finish', 'clean')}
TOGETHER_RULE = 'story_finish=together'
OPTION_RULES.update({name: TOGETHER_RULE for name in TOGETHER_STAGES})
# story_early_finish (order 1; 2 or 3 players, ask_timeout 2): see the docstring. The same stages for two and three players.
EARLY_STAGES = {'ask': ('see', 'holds', 'ask_held', 'ask_vote', 'ask_finish', 'ask_last', 'clean'),
                'ask_timeout': ('see', 'holds', 'ask_held', 'ask_unanswered', 'ask_partial', 'ask_left', 'ask_alone', 'clean'),
                'all': ('see', 'holds', 'all_held', 'all_again', 'all_partial', 'all_last', 'clean'),
                'allow': ('see', 'holds', 'allow_early', 'ask_last', 'clean')}
EARLY_RULE = {'ask': 'ask', 'ask_timeout': 'ask', 'all': 'all', 'allow': 'allow'}   # the server rule story_early_finish of each
OPTION_RULES.update({name: 'story_early_finish=' + rule for name, rule in EARLY_RULE.items()})
SCENARIO_STAGES = dict(SCENARIO_STAGES, **OPTION_STAGES, **TOGETHER_STAGES, **EARLY_STAGES)
SCENARIOS = tuple(SCENARIO_STAGES)
WAYSTATION = TAKE_ASIDE                    # where the porters of order 5 start (Waystation West): far outside the destination's 60 m
# two players (s0 0,1; s1 2,3): s1 first loses its case of 2 (`release`), so that s0 gets it; early then has s1 complete with only [3]
SCENARIO_STAGES_2 = {'early': ('see', 'holds', 'release', 'early', 'early_last', 'clean'),
                     'idle': ('see', 'holds', 'partial', 'idle', 'leave', 'last', 'clean')}
RELEASE_WAIT_S = 60                        # past the mod's 15 s take-over wait, with room for the settle and a look every 3 s


def scenario_stages(scenario, players, order=None):
    if scenario in EARLY_STAGES:   # order 1 only (settings): the same list for every player count
        return EARLY_STAGES[scenario]
    if scenario in TOGETHER_STAGES:   # order 5 only; with three players the second arrival is looked at on its own (`halfway`)
        stages = TOGETHER_STAGES[scenario]
        return stages[:4] + ('halfway',) + stages[4:] if scenario == 'together' and players == 3 else stages
    if scenario in OPTION_STAGES:   # order 5 only: their own lists (the stance search is in them where they need it)
        return OPTION_STAGES[scenario]
    stages = (SCENARIO_STAGES_2 if players == 2 and scenario in SCENARIO_STAGES_2 else SCENARIO_STAGES)[scenario]
    if (ORDER_NO if order is None else order) != 1:   # an order whose terminal stance is not known is searched right after `see`
        stages = stages[:1] + ('stance',) + stages[1:]
    return stages
def use_order(number):
    """Selects the order's constants (the module globals every decision and stage reads); order 1 is the default and the old behaviour."""
    global ORDER_NO, ORDER, NEXT, UNITS, STANCE, COMPLETION, PLACE_WAIT, LOST_UNIT, RAW_ROW, GOAL, GOAL_TOL, FAR_OTHERS
    if number not in ORDER_TABLE:
        raise ValueError(f'--order: {" or ".join(map(str, ORDER_TABLE))}, not {number!r}')
    o = ORDER_TABLE[number]
    ORDER_NO, ORDER, NEXT, UNITS, STANCE = number, o['mission'], o['next'], tuple(o['units']), o['stance']
    COMPLETION, PLACE_WAIT, LOST_UNIT = o['completion'], o['place_wait'], o['lost']
    GOAL, GOAL_TOL, FAR_OTHERS = tuple(float(c) for c in o['goal_at']), o['goal_tol'], o['far_others']
    RAW_ROW = re.compile(r'^ (?:unit key [0-9a-f]+ \(mission (?:%x|%x) unit \d+\) state \d+|cargo \d+ mission %x .*|\+[0-9a-f]+ id (?:%x|%x) state .*)'
                         % (ORDER, NEXT, ORDER, ORDER, NEXT), re.M)


use_order(1)
SETTLE_S = 8                               # early: the rows are read again this long after they first looked right (nothing more may arrive)
IDLE_STEP_S = 4


# -- settings ----------------------------------------------------------------------------------------------------------
def take_players(argv, env=os.environ):
    """(players, argv without --players N / --players=N): the option is this smoke's own, feature_smoke.entry() never sees it."""
    players, rest, i = env.get('STORYCASES_PLAYERS', '2'), [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--players':
            if i + 1 >= len(argv):
                raise ValueError('--players needs 2 or 3')
            players = argv[i + 1]; i += 2
        elif a.startswith('--players='):
            players = a.split('=', 1)[1]; i += 1
        else:
            rest.append(a); i += 1
    if players not in ('2', '3'):
        raise ValueError(f'--players: 2 or 3, not {players!r}')
    return int(players), rest


def take_baseline(argv, env=os.environ):
    """(baseline name, argv without --baseline NAME): autosave1 (default: all four cases carried at the terminal) or scattered."""
    name, rest, i = env.get('STORYCASES_BASELINE', 'autosave1'), [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--baseline':
            if i + 1 >= len(argv):
                raise ValueError('--baseline needs autosave1 or scattered')
            name = argv[i + 1]; i += 2
        elif a.startswith('--baseline='):
            name = a.split('=', 1)[1]; i += 1
        else:
            rest.append(a); i += 1
    if name not in ('autosave1', 'scattered'):
        raise ValueError(f'--baseline: autosave1 or scattered, not {name!r}')
    return name, rest


def take_scenario(argv, env=os.environ):
    """(scenario name, argv without --scenario NAME): split (default), early, idle or an option scenario (order 5, two players)."""
    name, rest, i = env.get('STORYCASES_SCENARIO', 'split'), [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--scenario':
            if i + 1 >= len(argv):
                raise ValueError('--scenario needs ' + ', '.join(SCENARIOS))
            name = argv[i + 1]; i += 2
        elif a.startswith('--scenario='):
            name = a.split('=', 1)[1]; i += 1
        else:
            rest.append(a); i += 1
    if name not in SCENARIOS:
        raise ValueError(f'--scenario: {", ".join(SCENARIOS)}, not {name!r}')
    return name, rest


def take_order(argv, env=os.environ):
    """(order number, argv without --order N / --order=N): 1 (default; main order id 10) or 5 (id 60, six cases)."""
    value, rest, i = env.get('STORYCASES_ORDER', '1'), [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--order':
            if i + 1 >= len(argv):
                raise ValueError('--order needs ' + ' or '.join(map(str, ORDER_TABLE)))
            value = argv[i + 1]; i += 2
        elif a.startswith('--order='):
            value = a.split('=', 1)[1]; i += 1
        else:
            rest.append(a); i += 1
    if not value.isdigit() or int(value) not in ORDER_TABLE:
        raise ValueError(f'--order: {" or ".join(map(str, ORDER_TABLE))}, not {value!r}')
    return int(value), rest


TAKE_BASELINE = ('story-10-order4-done',)   # order 4 delivered, order 5 offered at the Waystation West terminal (not yet taken)


def baseline_args(name, order=None, scenario='split'):
    if scenario == 'take':
        return TAKE_BASELINE
    if (ORDER_NO if order is None else order) != 1:
        return tuple(ORDER_TABLE[ORDER_NO if order is None else order]['baseline'])   # the same save for every copy: savebase.py sN NAME
    return ('ep1', '--only', 'quicksave1') if name == 'scattered' else ('ep1', '--only', 'autosave1')


def rule_args(text):
    """STORYCASES_RULES 'story_cases=on,story_last_case=always' -> the server's --policy-set arguments."""
    out = []
    for rule in filter(None, (x.strip() for x in text.split(','))):
        if not re.fullmatch(r'story_(cases|last_case|delivered_cargo|take_cases|finish|early_finish)=[a-z]+', rule):
            raise ValueError(f'STORYCASES_RULES: {rule!r}')
        out += ['--policy-set', rule]
    return tuple(out)


def scenario_rules(scenario, text=''):
    """The server rules of a run as STORYCASES_RULES text: the scenario's own (OPTION_RULES), then the ones in TEXT. A rule of the scenario
    cannot be changed by TEXT (a run of `always` with story_last_case=delivered would test nothing): that is refused."""
    own = dict(r.split('=', 1) for r in filter(None, OPTION_RULES.get(scenario, '').split(',')))
    rules = dict(own)
    for rule in filter(None, (x.strip() for x in (text or '').split(','))):
        key, _, value = rule.partition('=')
        if key in own and own[key] != value:
            raise ValueError(f'STORYCASES_RULES: {rule!r} contradicts the rule {key}={own[key]} of --scenario {scenario}')
        rules[key] = value
    return ','.join(f'{k}={v}' for k, v in rules.items())


def settings(env=os.environ, players=2, baseline='autosave1', scenario='split', order=None):
    order = ORDER_NO if order is None else order
    if order not in ORDER_TABLE:
        raise ValueError(f'order: {" or ".join(map(str, ORDER_TABLE))}')
    if scenario in OPTION_STAGES:
        if order != 5:
            raise ValueError(f'--scenario {scenario}: --order 5 (its porters start 1.2 km from the destination: only the porter at the terminal makes cases there; on order 1 both stand at it)')
        if players != 2 or baseline != 'autosave1':
            raise ValueError(f'--scenario {scenario}: two players, no --baseline scattered')
    elif scenario in TOGETHER_STAGES:
        if order != 5:
            raise ValueError(f'--scenario {scenario}: --order 5 (its porters start 1.2 km from the destination; the 60 m rule decides who is there)')
        if players not in ((2, 3) if scenario == 'together' else (2,)) or baseline != 'autosave1':
            raise ValueError(f'--scenario {scenario}: ' + ('two or three players' if scenario == 'together' else 'two players (one stays, one leaves)') + ', no --baseline scattered')
    elif scenario in EARLY_STAGES:
        if order != 1:
            raise ValueError(f'--scenario {scenario}: --order 1 only (its terminal offers Complete Order with cases missing, Min 1; order 5 needs all six)')
        if players not in ((2,) if scenario == 'ask_timeout' else (2, 3)) or baseline != 'autosave1':
            raise ValueError(f'--scenario {scenario}: ' + ('two players (one stays, one leaves)' if scenario == 'ask_timeout' else 'two or three players') + ', no --baseline scattered')
    elif order != 1 and scenario != 'split':
        raise ValueError(f'--order {order}: --scenario split only (the terminal needs all {len(ORDER_TABLE[order]["units"])} cases at once, so an early or idle hand-in is not possible)')
    if order != 1 and baseline != 'autosave1':
        raise ValueError(f'--order {order}: only the baseline {ORDER_TABLE[order]["baseline"][0]} (no --baseline scattered)')
    hold = env.get('STORYCASES_HOLD', '').strip()
    if hold and not re.fullmatch(r'[a-z][a-z0-9_]{0,31}', hold):
        raise ValueError('STORYCASES_HOLD: a puppet.cargo verb (lower-case letters, digits, underscore)')
    if baseline == 'scattered' and players != 2:
        raise ValueError('--baseline scattered: two players (one unit on the ground for each)')
    if scenario not in SCENARIOS:
        raise ValueError(f'scenario: {" ".join(SCENARIOS)}')
    if scenario == 'early' and ORDER_TABLE[order]['min_all']:
        raise ValueError(f'--order {order}: its terminal takes the order only whole (Min {len(ORDER_TABLE[order]["units"])}): nobody can finish early alone')
    if scenario != 'split' and baseline != 'autosave1':
        raise ValueError(f'--scenario {scenario}: --baseline autosave1 (players 2: s0 0,1 s1 2,3; players 3: s0 0,1 s1 2 s2 3)')
    S = dict(players=players, baseline=baseline, scenario=scenario,
             idle_s=float(env.get('STORYCASES_IDLE_S', '40')), leave_s=float(env.get('STORYCASES_LEAVE_S', '200')), hold_cmd=hold, hold_wait=float(env.get('STORYCASES_HOLD_WAIT', '25')),
             sync_s=float(env.get('STORYCASES_SYNC_S', '40')), skip_s=float(env.get('STORYCASES_SKIP_S', '300')),
             stuck_s=float(env.get('STORYCASES_STUCK_S', '90')), calm_s=5.0,
             pickup_heading=float(env.get('STORYCASES_PICKUP_HEADING', '180')),
             rule_idle_s=float(env.get('STORYCASES_RULE_IDLE_S', '40')), rule_wait_s=float(env.get('STORYCASES_RULE_WAIT_S', '45')),
             together_wait_s=float(env.get('STORYCASES_TOGETHER_WAIT_S', '40')), away_wait_s=float(env.get('STORYCASES_AWAY_WAIT_S', '30')),
             ask_wait_s=float(env.get('STORYCASES_ASK_WAIT_S', '65')), ask_show_s=float(env.get('STORYCASES_ASK_SHOW_S', '5')),
             verdict_s=float(env.get('STORYCASES_VERDICT_S', '12')))
    if order != 1:
        S['order'] = order
    if scenario in OPTION_STAGES or scenario in TOGETHER_STAGES or scenario in EARLY_STAGES:
        S['rules'] = scenario_rules(scenario, env.get('STORYCASES_RULES', ''))
    for key, low, high in (('hold_wait', 0, 300), ('sync_s', 5, 300), ('skip_s', 30, 1200), ('stuck_s', 15, 600), ('pickup_heading', 0, 360), ('idle_s', 5, 600), ('leave_s', 20, 900), ('rule_idle_s', 10, 300), ('rule_wait_s', 20, 300), ('together_wait_s', 10, 300), ('away_wait_s', 10, 300), ('ask_wait_s', 62, 300), ('ask_show_s', 0, 30), ('verdict_s', 3, 60)):
        if not low <= S[key] <= high:
            raise ValueError(f'STORYCASES_{key.upper()}: {low}..{high}')
    return S


def split_units(players, baseline='autosave1', scenario='split', order=None):
    """The units each copy keeps (slot -> units): the four cases split between the players. Scattered: s0 picks up unit 2 and
    s1 unit 3 (both carry 0 and 1 from the start; the first hand-in takes those from the other)."""
    splits = ORDER_TABLE[ORDER_NO if order is None else order]['splits']
    if baseline == 'scattered':
        return {0: (0, 1, 2), 1: (3,)}
    # idle with two players: s1 holds exactly the last open unit from the start (picking one up beside the terminal failed live)
    return dict(splits.get((scenario, players)) or splits[('split', players)])


# -- readers: missions.py's text ---------------------------------------------------------------------------------------
UNIT_ROW = re.compile(r'^ unit key (?P<key>[0-9a-f]+) \(mission (?P<mission>[0-9a-f]+) unit (?P<unit>\d+)\) state (?P<state>\d+)', re.M)
CARGO_ROW = re.compile(r'^ cargo (?P<index>\d+) mission (?P<mission>[0-9a-f]+) flags204 (?P<flags>[0-9a-f]+) point (?P<point>-?\d+) '
                       r'live (?P<live>\d+) kind (?P<kind>\d+) unit (?P<unit>\d+) at (?P<x>[-\w.]+),(?P<y>[-\w.]+),(?P<z>[-\w.]+)', re.M)


def number(text):
    try:
        return float(text)
    except ValueError:
        return float('nan')


def parse_snapshot(text):
    """One game's missions.py text: ok (all three parts printed: orders, cargo records, unit rows), orders {id: [rows]},
    units {mission: {unit: state}}, cargo {mission: [records]}. Ids are decimal here."""
    text = (text or '').replace('\r', '')
    orders = {}
    for row in storydrive.parse_orders(text):
        orders.setdefault(row['id_dec'], []).append(row)
    units = {}
    for m in UNIT_ROW.finditer(text):
        units.setdefault(int(m['mission'], 16), {})[int(m['unit'])] = int(m['state'])
    cargo = {}
    for m in CARGO_ROW.finditer(text):
        cargo.setdefault(int(m['mission'], 16), []).append(dict(
            index=int(m['index']), unit=int(m['unit']), live=int(m['live']), kind=int(m['kind']), point=int(m['point']),
            at=(number(m['x']), number(m['y']), number(m['z']))))
    ok = all(part in text for part in ('mission system', 'cargo manager', 'unit table'))
    return dict(ok=ok, orders=orders, units=units, cargo=cargo)


def unit_rows(snap, mission=None):
    mission = ORDER if mission is None else mission
    return dict(snap['units'].get(mission, {}))


def delivered_units(snap, mission=None):
    mission = ORDER if mission is None else mission
    return sorted(u for u, s in unit_rows(snap, mission).items() if s == DELIVERED)


def open_units(snap, mission=None):
    mission = ORDER if mission is None else mission
    return sorted(u for u, s in unit_rows(snap, mission).items() if s != DELIVERED)


def cargo_units(snap, mission=None):
    """Every unit with a case in this game (on the porter or in the world)."""
    mission = ORDER if mission is None else mission
    return sorted({r['unit'] for r in snap['cargo'].get(mission, [])})


def carried_units(snap, mission=None):
    mission = ORDER if mission is None else mission
    # A handed-in case keeps a record of state 2 in the terminal's storage, at 0,0,0 (live 2026-11-30): not on the porter.
    done = {u for u, state in snap['units'].get(mission, {}).items() if state == 2}
    stored = lambda r: r['unit'] in done and tuple(r['at']) == (0.0, 0.0, 0.0)
    return sorted({r['unit'] for r in snap['cargo'].get(mission, []) if r['live'] == 2 and not stored(r)})


def case_units(snap, mission=None):
    """Every unit with a case on the porter or in the world; a delivered unit's stored record (state 2, at 0,0,0) is no case."""
    mission = ORDER if mission is None else mission
    done = {u for u, state in snap['units'].get(mission, {}).items() if state == DELIVERED}
    return sorted({r['unit'] for r in snap['cargo'].get(mission, []) if not (r['unit'] in done and tuple(r['at']) == (0.0, 0.0, 0.0))})


def order_view(snap, oid):
    rows = snap['orders'].get(oid, [])
    return dict(known=bool(rows), progress=any(r['state'] == 'Progress' for r in rows), result4=any(r['mask'] == 4 for r in rows),
                under_way=any(r['under_way'] for r in rows), states=sorted({r['state'] for r in rows}), masks=sorted({r['mask'] for r in rows}))


def still_progress(snap):
    """Order 10 under way and not finished in any way: no result 4, and order 20 not under way."""
    a, b = order_view(snap, ORDER), order_view(snap, NEXT)
    return a['known'] and a['progress'] and not a['result4'] and not b['under_way']


def summary(snap):
    """A game's state in a few words for the report."""
    a, b = order_view(snap, ORDER), order_view(snap, NEXT)
    return dict(readable=snap['ok'], **{f'order{ORDER}': dict(states=a['states'], masks=a['masks']), f'order{NEXT}_under_way': b['under_way']},
                units=unit_rows(snap), cargo=[(r['unit'], r['live']) for r in sorted(snap['cargo'].get(ORDER, []), key=lambda r: r['unit'])])


# -- decisions (pure): each says whether the stage's claim holds, from process state only -------------------------------
def yes(why='ok', **more):
    return dict(ok=True, why=why, **more)


def no(why, **more):
    return dict(ok=False, why=why, **more)


def decide_ready(snap):
    """The start: four open rows, all four cases on the porter, the order Progress."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if sorted(unit_rows(snap)) != list(UNITS):
        return no(f'unit rows {sorted(unit_rows(snap))}, expected {list(UNITS)}')
    if delivered_units(snap):
        return no(f'units {delivered_units(snap)} already delivered')
    if carried_units(snap) != list(UNITS):
        return no(f'the porter carries {carried_units(snap)}, expected all of {list(UNITS)}')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way: {order_view(snap, ORDER)} next {order_view(snap, NEXT)}')
    return yes()


def decide_ready_scattered(snap):
    """The scattered start: four open rows, the porter carries 0 and 1, cases 2 and 3 lie in the world, the order Progress."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if sorted(unit_rows(snap)) != list(UNITS) or delivered_units(snap):
        return no(f'unit rows {unit_rows(snap)}')
    if carried_units(snap) != [0, 1]:
        return no(f'the porter carries {carried_units(snap)}, expected [0, 1]')
    world = sorted(r['unit'] for r in snap['cargo'].get(ORDER, []) if r['live'] == 1)
    if world != [2, 3]:
        return no(f'cases in the world: {world}, expected [2, 3]')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes()


def decide_scattered(snaps):
    """After s0 took unit 2 and s1 unit 3: each carries its own, the other's copy of it is gone from the other game."""
    s0, s1 = snaps[0], snaps[1]
    if not (s0['ok'] and s1['ok']):
        return no('missions.py did not print all of its parts')
    problems = []
    if 2 not in carried_units(s0): problems.append('s0 does not carry unit 2')
    if 3 not in carried_units(s1): problems.append('s1 does not carry unit 3')
    if 2 in cargo_units(s1): problems.append("s1 still has a case of unit 2 (s0's)")
    if 3 in cargo_units(s0): problems.append("s0 still has a case of unit 3 (s1's)")
    return no('; '.join(problems)) if problems else yes('each carrier keeps his case, the other copy is gone')


def decide_holds(snaps, split):
    """snaps {slot: snapshot}; split {slot: units}. verdict pass (each game holds exactly its own cases), skip (every game
    still carries all four: the feature has no hold), or fail (anything between, or a row delivered)."""
    held = {s: cargo_units(snap) for s, snap in snaps.items()}
    out = dict(held={f's{s}': h for s, h in held.items()})
    if not all(snap['ok'] for snap in snaps.values()):
        return dict(out, verdict='fail', why='missions.py did not print all of its parts')
    if any(delivered_units(snap) for snap in snaps.values()):
        return dict(out, verdict='fail', why='a row was delivered during the hold')
    if all(h == list(UNITS) for h in held.values()):
        return dict(out, verdict='skip', why='every game still has all four cases')
    if all(held[s] == sorted(split[s]) for s in snaps):
        return dict(out, verdict='pass', why='each game holds exactly its own cases')
    return dict(out, verdict='fail', why='the games hold ' + ', '.join(f's{s} {h} (wanted {sorted(split[s])})' for s, h in held.items()))


def lying_units(snap, mission=None):
    """The units whose case lies in the world within GOAL_TOL of the order's destination: the arrived cases of a friend's hand-in (a
    delivered unit's stored record at 0,0,0 is no case)."""
    mission = ORDER if mission is None else mission
    done = {u for u, state in snap['units'].get(mission, {}).items() if state == DELIVERED}
    return sorted({r['unit'] for r in snap['cargo'].get(mission, []) if r['live'] == 1 and near_goal(r['at'])
                   and not (r['unit'] in done and tuple(r['at']) == (0.0, 0.0, 0.0))})


def near_goal(at, tol=None):
    tol = GOAL_TOL if tol is None else tol
    return all(c == c for c in at) and sum((a - b) ** 2 for a, b in zip(at, GOAL)) <= tol * tol


def copies(snap, mission=None):
    """Units with more than one record (two copies of a case): a build that makes a case twice."""
    mission = ORDER if mission is None else mission
    seen = {}
    for r in snap['cargo'].get(mission, []):
        seen[r['unit']] = seen.get(r['unit'], 0) + 1
    return sorted(u for u, n in seen.items() if n > 1)


def decide_pre_partial(snap, mine, delivered):
    """Before a partial hand-in's confirm: the porter carries exactly MINE (and the rows say DELIVERED so far), something is
    left that neither MINE nor a case lying at the terminal covers (the terminal takes those too), and the order is Progress.
    Else the confirm would not be a partial."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    mine, delivered = sorted(mine), sorted(delivered)
    if sorted(unit_rows(snap)) != list(UNITS):
        return no(f'unit rows {sorted(unit_rows(snap))}')
    if delivered_units(snap) != delivered:
        return no(f'delivered rows {delivered_units(snap)}, expected {delivered}')
    if carried_units(snap) != mine:
        return no(f'the porter carries {carried_units(snap)}, expected exactly {mine}')
    if not set(open_units(snap)) - set(mine) - set(lying_units(snap)):
        return no('nothing would stay open: this hand-in completes the order, it is not a partial')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes(f'carries {mine}, lying at the terminal {lying_units(snap)}')


def decide_pre_complete(snap, mine):
    """Before Complete Order's confirm: the porter carries exactly MINE (his own cases; none in `last`) and every open row is carried
    or lies at the destination (a friend's arrived case). Nothing is picked up for it."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    mine = sorted(mine)
    if carried_units(snap) != mine:
        return no(f'the porter carries {carried_units(snap)}, expected exactly {mine}')
    left, there = open_units(snap), set(carried_units(snap)) | set(lying_units(snap))
    if not left:
        return no('no row open')
    if not set(left) <= there:
        return no(f'open rows {left}: {sorted(set(left) - there)} are neither carried nor lying at the destination ({lying_units(snap)})')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes(f'open {left}, carried {mine}, lying {lying_units(snap)}')


def decide_pre_early(snap, mine):
    """Before Complete Order's confirm when the player hands in ONLY his own cases while other rows are still open (the terminal
    offers it at any count, min 1; order 1 only): MINE are open rows, the porter carries exactly MINE, at least one row is open
    that is neither MINE nor lying here, the order is Progress."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    mine, left = sorted(mine), open_units(snap)
    if not set(mine) <= set(left):
        return no(f'open rows {left}: not all of {mine} are open')
    if not set(left) - set(mine) - set(lying_units(snap)):
        return no(f'open rows {left}: nothing else stays open, this is the plain complete')
    if carried_units(snap) != mine:
        return no(f'the porter carries {carried_units(snap)}, expected exactly {mine}')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes(f'open {left}, carries exactly {mine}, others stay open')


def decide_rows(snap, delivered, carried, cases=None, arrived=(), may_lie=()):
    """A game whose rows only its OWN hand-ins write: delivered rows are exactly DELIVERED (a friend's hand-in never writes one), the
    porter carries exactly CARRIED (nothing taken away), the units ARRIVED lie at the destination (live 1 within GOAL_TOL, exactly
    those), no unit has two records, the order is still under way. CASES (default CARRIED + ARRIVED): every unit it has a case of
    (a released case that came back lies in the world: MAY_LIE, at the destination or elsewhere). Returns rows / cases / progress / why."""
    delivered, carried, arrived = sorted(delivered), sorted(carried), sorted(arrived)
    cases = sorted(set(carried) | set(arrived)) if cases is None else sorted(cases)
    if not snap['ok']:
        return dict(rows=False, cases=False, progress=False, why='missions.py did not print all of its parts')
    rows = delivered_units(snap) == delivered
    lying = [u for u in lying_units(snap) if u in arrived or u not in may_lie]
    ok = (carried_units(snap) == carried and lying == arrived and case_units(snap) == cases and not copies(snap))
    progress = still_progress(snap)
    why = (f'delivered {delivered_units(snap)} (expected {delivered}), carried {carried_units(snap)} (expected {carried}), lying at the goal '
           f'{lying_units(snap)} (expected {arrived}), cases {case_units(snap)} (expected {cases})' + (f', two records of {copies(snap)}' if copies(snap) else ''))
    if not progress:
        why += f'; order {ORDER} {order_view(snap, ORDER)}, order {NEXT} {order_view(snap, NEXT)}'
    return dict(rows=rows, cases=ok, progress=progress, why=why)


def decide_far(snap, delivered, carried, handed):
    """A game whose porter is still far from the destination when a friend handed in HANDED: nothing arrives yet (no record of those
    units that it did not carry itself, nothing carried away), its rows are its own, the order is under way."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if delivered_units(snap) != sorted(delivered):
        return no(f'delivered rows {delivered_units(snap)}, expected {sorted(delivered)}')
    if carried_units(snap) != sorted(carried):
        return no(f'carried {carried_units(snap)}, expected {sorted(carried)}')
    early = sorted(u for u in cargo_units(snap) if u in handed and u not in carried)
    if early:
        return no(f'cases of {early} already exist although the porter is far from the destination')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes('nothing arrived yet')


def decide_waiting(snap, unit, delivered, arrived=()):
    """A game waiting for another player to bring UNIT: DELIVERED are its own rows, UNIT is open with NO record of it (cargo live 1 or
    2), the units ARRIVED lie at the destination, order under way."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if delivered_units(snap) != sorted(delivered) or unit not in open_units(snap):
        return no(f'open rows {open_units(snap)} delivered {delivered_units(snap)}, expected unit {unit} open, delivered {sorted(delivered)}')
    if lying_units(snap) != sorted(arrived):
        return no(f'lying at the goal {lying_units(snap)}, expected {sorted(arrived)}')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way: {order_view(snap, ORDER)}, order {NEXT} {order_view(snap, NEXT)}')
    records = [(r['unit'], r['live']) for r in snap['cargo'].get(ORDER, []) if r['unit'] == unit]
    if records:
        return no(f'a case of unit {unit} exists while another player holds it: {records}')
    return yes(f'unit {unit} open, no case of it')


def decide_case_back(snap, unit, delivered, arrived=()):
    """After the holder left: the same rows as waiting, and a case of UNIT exists now (live 1 in the world or 2 on the porter)."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if delivered_units(snap) != sorted(delivered) or unit not in open_units(snap):
        return no(f'open rows {open_units(snap)} delivered {delivered_units(snap)}, expected unit {unit} open, delivered {sorted(delivered)}')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way: {order_view(snap, ORDER)}, order {NEXT} {order_view(snap, NEXT)}')
    records = sorted((r['live'] for r in snap['cargo'].get(ORDER, []) if r['unit'] == unit and r['live'] in (1, 2)), reverse=True)
    if not records:
        return no(f'no case of unit {unit} yet')
    return yes(f'a case of unit {unit} (live {records[0]})')


def decide_completed(snap, handed=None):
    """The order is done in this game: result mask 4, and the next main order under way. Orders whose next order is available before
    this one is finished (COMPLETION 'mask', order 5): result mask 4 on the order's own row and its last open unit row closed; the
    next order is not looked at (it was never a sign: it is Available from the start). HANDED: the units this hand-in gave when it
    left other rows open on purpose (an early Complete Order): those rows are closed, the others are not looked at."""
    a, b = order_view(snap, ORDER), order_view(snap, NEXT)
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if COMPLETION == 'mask':
        left = open_units(snap) if handed is None else sorted(set(handed) - set(delivered_units(snap)))
        if a['result4'] and not left:
            return yes(f'result 4 on order {ORDER} and ' + ('every unit row' if handed is None else f'the rows of {sorted(handed)}') + ' closed')
        return no(f'order {ORDER} {a}, open unit rows {left}')
    if a['result4'] and b['under_way']:
        return yes(f'result 4 and order {NEXT} under way')
    return no(f'order {ORDER} {a}, order {NEXT} {b}')


# -- the option scenarios: decisions (pure) ----------------------------------------------------------------------------
STORY_LINE = re.compile(r'^STORYCASES\b.*$', re.M)
HELD_LINE = re.compile(r'^STORYCASES unit (\d+) of order (\d+) held\b', re.M)
NOTICE_LINE = re.compile(r'^NOTICE shown: strand\b', re.M)


def story_lines(log):
    """The feature's own lines of a game's log (STORYCASES ...): none at all when sharing is off."""
    return [l.strip()[:200] for l in STORY_LINE.findall((log or '').replace('\r', ''))]


def held_units(log, mission=None):
    """The units a game's log says another player holds (`STORYCASES unit U of order M held`)."""
    mission = ORDER if mission is None else mission
    return sorted({int(m[1]) for m in HELD_LINE.finditer((log or '').replace('\r', '')) if int(m[2]) == mission})


def notice_count(log):
    """How many strand notices (the HUD feed the mod's info lines go through: only the fact is logged, never the words) a log shows."""
    return len(NOTICE_LINE.findall((log or '').replace('\r', '')))


def decide_duplicates(snap, units=None):
    """The setup of the duplicate scenarios: this game carries exactly UNITS (default all), every row is open, no unit has two records, the
    order is under way, nothing lies at the destination."""
    units = sorted(UNITS if units is None else units)
    d = decide_rows(snap, (), units, units, ())
    return yes(d['why']) if d['rows'] and d['cases'] and d['progress'] else no(d['why'])


def decide_after_friend(snap, handed, before, rule, near):
    """A game that carried BEFORE (and delivered nothing) when a friend handed in HANDED at his own terminal. By RULE:
    remove (default): the carried copies of handed units are removed (they are delivered duplicates) and every handed unit arrives as a case
    at this game's destination once the porter is NEAR it; keep (story_delivered_cargo=keep): every carried copy stays and only the handed
    units without a copy arrive: no second copy of a carried one; off (story_cases=off): nothing changes, nothing arrives.
    Always: its rows are its own (none delivered), no unit has two records, the order is under way. Far from the destination nothing arrives."""
    handed, before = sorted(handed), sorted(before)
    carried = sorted(set(before) - set(handed)) if rule == 'remove' else before
    arrived = [] if (rule == 'off' or not near) else sorted(set(handed) if rule == 'remove' else set(handed) - set(before))
    d = decide_rows(snap, (), carried, sorted(set(carried) | set(arrived)), arrived)
    return yes(d['why']) if d['rows'] and d['cases'] and d['progress'] else no(d['why'])


def decide_restored(snap, own, units=None):
    """After sharing stopped: this game carries exactly OWN, has a case of every unit (the absent ones restored, in the world), no unit twice,
    nothing delivered, the order under way."""
    units = sorted(UNITS if units is None else units)
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if delivered_units(snap):
        return no(f'rows {delivered_units(snap)} delivered')
    if copies(snap):
        return no(f'two records of {copies(snap)}')
    if carried_units(snap) != sorted(own):
        return no(f'carries {carried_units(snap)}, expected {sorted(own)}')
    if case_units(snap) != units:
        return no(f'cases of {case_units(snap)}, expected {units}: {sorted(set(units) - set(case_units(snap)))} lost')
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way')
    return yes(f'carries {sorted(own)}, cases {units}')


def decide_apart(snap, own):
    """story_finish=together while the group is NOT all at its destinations: this game carries exactly OWN (nothing taken away), has a case of
    nothing else (none lying at the destination: nothing is made for the friends' cases, whoever stands at his terminal), no unit twice, no row
    delivered, the order under way."""
    d = decide_rows(snap, (), own, own, ())
    return yes(d['why']) if d['rows'] and d['cases'] and d['progress'] else no(d['why'])


def decide_met(snap, own):
    """After everyone stood at his destination (the meeting latched): this game still carries exactly OWN (`kept`: a friend's carried case is never taken
    away), and has a case of every other unit lying at the destination, exactly those, none twice, no row delivered, the order under way. `kept` and
    `made` say which of the two is wrong."""
    others = [u for u in UNITS if u not in own]
    d = decide_rows(snap, (), own, UNITS, others)
    kept = snap['ok'] and carried_units(snap) == sorted(own)
    made = d['rows'] and d['cases'] and d['progress']
    return dict(ok=bool(kept and made), kept=bool(kept), made=bool(made), why=d['why'])


def decide_untaken(snap):
    """Before anyone took order 5: no case of it exists in this game, no unit row is delivered, the order is not under way."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    a = order_view(snap, ORDER)
    if a['progress'] or a['result4']:
        return no(f'order {ORDER} is already {a}')
    if case_units(snap) or delivered_units(snap):
        return no(f'cases {case_units(snap)} / delivered {delivered_units(snap)} before the order was taken')
    return yes('not taken, no case')


def decide_taken_all(snap):
    """The first taker: order under way, every unit open, the porter carries all of them, none twice."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if sorted(unit_rows(snap)) != list(UNITS) or delivered_units(snap):
        return no(f'unit rows {unit_rows(snap)}')
    if carried_units(snap) != list(UNITS) or copies(snap):
        return no(f'carries {carried_units(snap)}' + (f', two records of {copies(snap)}' if copies(snap) else ''))
    if not still_progress(snap):
        return no(f'order {ORDER} is not plainly under way: {order_view(snap, ORDER)}')
    return yes(f'carries all of {list(UNITS)}')


def decide_taken_after(first, second):
    """story_take_cases=share, the second taker: the order is under way for him (every unit row open), he carries none of the cases the first
    taker holds and has no case of them at all, none twice; the first taker still carries all of them. Every unit is carried by exactly one
    game (none lost, none doubled)."""
    for name, snap in (('first', first), ('second', second)):
        if not snap['ok']:
            return no(f'missions.py did not print all of its parts ({name})')
    if sorted(unit_rows(second)) != list(UNITS) or delivered_units(second):
        return no(f'second taker: unit rows {unit_rows(second)}')
    if not still_progress(second):
        return no(f'order {ORDER} is not under way for the second taker: {order_view(second, ORDER)}')
    if carried_units(first) != list(UNITS) or copies(first):
        return no(f'first taker carries {carried_units(first)}')
    held = sorted(set(carried_units(second)) | set(case_units(second)))
    if held:
        return no(f'second taker still has cases of {held} that the first taker holds')
    if copies(second):
        return no(f'second taker: two records of {copies(second)}')
    return yes('the second taker has none of the first taker\'s cases; every unit is carried once')


# -- story_early_finish: what the hand-in gate did (pure) --------------------------------------------------------------
CONSUME_LINE = re.compile(r'^HANDIN consume state=(\d+) input=\S+ commands=([0-9a-f,]*) verdict=(back|pass) (.*)$', re.M)
GROUP_TEXT = re.compile(r'\[order=([0-9a-f]+) choice=(\d) units=([^\]]*)\]')
EARLY_LINE = re.compile(r'^EARLYFINISH order (\d+) (.*)$', re.M)
AGREED_BY = re.compile(r'^EARLYFINISH order (\d+) agreed by (\d+) of (\d+)\b', re.M)
AGREED_TO = re.compile(r'^EARLYFINISH order (\d+) agreed to player (\d+)\b', re.M)
COUNTED = re.compile(r'\b(\d+) cases?\b')


def handin_confirms(log):
    """The confirms the hand-in gate traced (`puppet.handin trace on`, handin_native.cpp:42-46), oldest first: dict(state, verdict, groups) with
    groups = dict(order, choice, units: index -> flags); order is the number (the log has it in hex), choice 0 complete, 1 partial, 2 omitted.
    Only a confirm counts (state 1 with command 1, state 2 with command 2, handin_gate.cpp:102): a menu key or the Back the gate itself writes is not one."""
    out = []
    for m in CONSUME_LINE.finditer((log or '').replace('\r', '')):
        state, commands = int(m[1]), [c for c in m[2].split(',') if c]
        if not ((state == 1 and '1' in commands) or (state == 2 and '2' in commands)):
            continue
        groups = [dict(order=int(g[0], 16), choice=int(g[1]), units={int(i): int(f) for i, f in (u.split(':') for u in g[2].split(',') if ':' in u)})
                  for g in GROUP_TEXT.findall(m[4])]
        out.append(dict(state=state, verdict=m[3], groups=groups))
    return out


def decide_gate_log(lines, verdict, choice=0, order=None):
    """LINES (the traced confirms since a mark) of one hand-in: at least one names the order with CHOICE, and every such one says VERDICT."""
    order = ORDER if order is None else order
    mine = [l for l in lines if any(g['order'] == order and g['choice'] == choice for g in l['groups'])]
    if not mine:
        return no(f'no traced confirm of order {order:x} with choice {choice} ({len(lines)} confirm lines)')
    other = sorted({l['verdict'] for l in mine if l['verdict'] != verdict})
    if other:
        return no(f'the gate said {other} where {verdict} was expected')
    return yes(f'{len(mine)} confirm line(s) of order {order:x}, choice {choice}, verdict {verdict}')


def early_texts(log, order=None):
    """The EARLYFINISH lines of the order (earlyfinish.cpp's log), their text after `order N `."""
    order = ORDER if order is None else order
    return [m[2] for m in EARLY_LINE.finditer((log or '').replace('\r', '')) if int(m[1]) == order]


def decide_early_text(log, kind, missing=None):
    """A line `EARLYFINISH order N <kind>...` ('asked', 'held back', 'not agreed in time', ...); MISSING: the count it names ('asked, 2 cases missing')."""
    lines = [t for t in early_texts(log) if t.startswith(kind)]
    if not lines:
        return no(f'no EARLYFINISH line {kind!r}: {early_texts(log)[-4:]}')
    if missing is not None and not any((COUNTED.search(t) and int(COUNTED.search(t)[1]) == missing) for t in lines):
        return no(f'{kind!r} lines {lines} do not name {missing} cases')
    return yes(lines[-1])


def decide_voted(log):
    """The player's own F10 counted: `EARLYFINISH order N agreed to player P` (cpp:237; the hold only counts while a question is open)."""
    lines = [m[0] for m in AGREED_TO.finditer((log or '').replace('\r', '')) if int(m[1]) == ORDER]
    return yes(lines[-1]) if lines else no('no "agreed to player" line: no question was open for his F10')


def decide_agreement(log, total):
    """The asker's game counted everybody: `EARLYFINISH order N agreed by T of T` (cpp:301)."""
    rows = [(int(m[2]), int(m[3])) for m in AGREED_BY.finditer((log or '').replace('\r', '')) if int(m[1]) == ORDER]
    if (total, total) in rows:
        return yes(f'agreed by {total} of {total}')
    return no(f'agreed-by lines {rows}, expected {total} of {total}')


def decide_not_finished(snap):
    """The early finish did NOT go through: order 10 plainly under way, no result 4, the next order not under way."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if still_progress(snap):
        return yes('order under way, no result')
    return no(f'order {ORDER} {order_view(snap, ORDER)}, order {NEXT} {order_view(snap, NEXT)}: it finished without the group\'s agreement')


def decide_nothing_handed(snap, mine, delivered):
    """A confirm that was held back handed nothing in: every unit row still there, the delivered rows are DELIVERED (his earlier partials) and no
    more, and the porter still carries exactly MINE."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if sorted(unit_rows(snap)) != list(UNITS):
        return no(f'unit rows {sorted(unit_rows(snap))}, expected {list(UNITS)}')
    if delivered_units(snap) != sorted(delivered):
        return no(f'a hand-in was recorded although held back: delivered rows {delivered_units(snap)}, expected {sorted(delivered)}')
    if carried_units(snap) != sorted(mine):
        return no(f'the porter carries {carried_units(snap)}, expected exactly {sorted(mine)}')
    return yes(f'rows untouched, still carrying {sorted(mine)}')


def decide_menu(ui):
    """The terminal's menu is up and nothing else (live 2026-12-01 after a held-back confirm: TerminalOperation, layers=14/0): no Results
    screen, no cutscene, no dialog or box on top (layers x/0). Else the player is trapped or the confirm went on."""
    if not ui:
        return no('no UI state line')
    if 'TerminalOperation' not in ui:
        return no(f'the terminal is not up: {ui[:120]}')
    # The terminal's own screens carry the Cutscene flag (live); its hand-in page also HandcuffDevice.
    if 'Result' in ui or not ui.startswith('UI state: menu'):
        return no(f'the confirm went on (results or cutscene): {ui[:120]}')
    if 'HandcuffDevice' in ui:
        return no(f'the hand-in page is still up: {ui[:120]}')
    if layer_count(ui) != 0:
        return no(f'a box or dialog stays on top ({layer_count(ui)} layers): {ui[:120]}')
    return yes(ui[:120])


def decide_unchanged(snap, delivered, carried):
    """A game that was only told about a question: its rows, its carried cases and its order exactly as before, no case of anybody else at its
    destination (a friend's hand-in would put one there)."""
    d = decide_rows(snap, delivered, carried, arrived=())
    return dict(ok=d['rows'] and d['cases'] and d['progress'], why=d['why'])


# -- readers and drivers of the UI -------------------------------------------------------------------------------------
def layer_count(line):
    """The number after the slash of `layers=x/y` in a UI state line (0 plain list, 1 a tutorial box, 5 the command popup)."""
    m = re.search(r'\blayers=(\d+)/(\d+)', line or '')
    return int(m[2]) if m else None


def raw_rows(text):
    """The lines of missions.py's text about orders 10 and 20 (their rows, unit rows and cargo records), as printed."""
    return [m.group(0).strip()[:200] for m in RAW_ROW.finditer((text or '').replace('\r', ''))]


def error_lines(text):
    return [l.strip()[:200] for l in (text or '').splitlines() if ERROR_LINE.search(l)]


def feature_lines(text, n=40):
    return [l.strip()[:200] for l in (text or '').splitlines() if FEATURE_LINE.match(l)][-n:]


def drive_to_calm(io, slot, timeout, stuck, calm, esc_terminal=False):
    """Skips what follows a confirm (cutscenes, pause dialogs, dialogue boxes, loads, Resume Game) as storydrive's skip does,
    until the game is in calm gameplay (or the private room) for CALM s. A state that is not recognised is never clicked.
    Fails when one state stays the same for STUCK s (a cutscene the clicks do not end) or nothing calm comes in TIMEOUT s."""
    t0 = io.clock(); calm_since = last = same_since = None; tries = {}; kinds = []
    while io.clock() - t0 < timeout:
        line = io.ui(slot); now = io.clock()
        kind, info = storydrive.classify(line)
        if RESULT_FLAG.search(line or ''):
            kind = 'results'   # the Results screens (a hand-in that also returns lost cargo): LMB then ENTER, as a player would
        if not kinds or kinds[-1] != kind:
            kinds.append(kind)
        if kind in storydrive.CALM:
            calm_since = calm_since or now
            if now - calm_since >= calm:
                return dict(ok=True, seconds=round(now - t0, 1), kinds=kinds[-12:], ui=line)
            io.sleep(1.0); continue
        calm_since = None
        if (kind, line) != last:
            last, same_since = (kind, line), now
        if now - same_since > stuck:
            return dict(ok=False, kind='stuck', why=f'{kind}: the same UI state for {stuck:.0f} s after {tries.get(kind, 0)} tries', ui=line,
                        seconds=round(now - t0, 1), kinds=kinds[-12:])
        if kind == 'results':
            lines = list(RESULTS)
        elif esc_terminal and kind == 'unrecognised' and 'TerminalOperation' in (line or '') and now - same_since > 8:
            lines = ['tap ESC', 'wait 1200']   # a partial hand-in leaves the terminal list up
        else:
            lines = storydrive.action_for(kind, info, tries.get(kind, 0)) if kind not in storydrive.PASSIVE else []
        if lines:
            tries[kind] = tries.get(kind, 0) + 1
            io.pad(slot, lines)
        io.sleep(1.0)
    return dict(ok=False, kind='timeout', why=f'no calm gameplay in {timeout:.0f} s', ui=io.ui(slot), seconds=round(io.clock() - t0, 1), kinds=kinds[-12:])


def unit_tag(units):
    return '_'.join(str(u) for u in sorted(units))


def off_stance(stance):
    """Where a porter waits while another uses the terminal: 4.5 m from the stance (order 1's constant OFF_STANCE is the same idea)."""
    x, y, z = float(stance[0]), float(stance[1]), float(stance[2])
    return (f'{x:.2f}', f'{y + 4.5:.2f}', f'{z:.2f}', '0')


def stance_candidates(goal):
    """The stances tried around a terminal at GOAL (X, Y, Z), as findterm.py tried them: rings of 1.4, 2.2 and 1.9 m, eight points each,
    on both sides of the goal; each point with the heading towards the goal and with the opposite heading. (x, y, z, heading) as text."""
    X, Y, Z = (float(c) for c in goal)
    out = []
    for r in (1.4, 2.2, 1.9):
        for k in range(8):
            a = 2 * math.pi * k / 8
            x, y = X + r * math.cos(a), Y + r * math.sin(a)
            for turn in (0, 180):
                out.append((f'{x:.2f}', f'{y:.2f}', f'{Z:.2f}', f'{(math.degrees(math.atan2(X - x, Y - y)) + turn) % 360:.0f}'))
    return out


# -- the scenario: stages over an `io` (the live adapter below, or a fake world in the tests) ---------------------------
class Scenario:
    """io: shown() pad(slot, lines) cmd(slot, *words) ui(slot) wait_state(slot, pred, s) wait_layers(slot, n, s)
    snapshot(slot) settle_world(slot) alive(slots=None) stop(slot) faults() log(slot) picture(slot, name) skip(name, why) clock() sleep(s).
    check(name, value) records, require(name, value) records and stops the run (raises) when false."""
    def __init__(self, io, check, require, report, S):
        self.io, self.check, self.require, self.report, self.S = io, check, require, report, S
        self.slots = tuple(range(S['players']))
        self.split = split_units(S['players'], S['baseline'], S['scenario'])
        self.done = {s: set() for s in self.slots}      # slot -> the units THIS game's own hand-ins delivered (a friend's never writes a row)
        self.arrived = {s: set() for s in self.slots}   # slot -> units whose friend's case should lie at this game's destination
        self.completed = set()   # games whose order is finished (an early Complete Order): their rows are no longer judged
        self.far = FAR_OTHERS    # the other porters are far from the destination until bring_near (order 5: 1.2 km)
        self.held = False        # a confirm the gate is to hold back: one press
        self.cases_more = {}     # slot -> units it must have a case of beyond the carried ones (two players: s0's regained 2)
        self.brought = set()     # together: the far players placed within the destination's 60 m so far
        self.stopped = set()     # copies this scenario ended on purpose (idle: s2): expected gone, never a crash
        self.asked_at = None   # the clock when the asker's first early confirm was held back (the question's age)
        self.before = {}       # the games' snapshots from before the asker's first confirm
        self.term = STANCE     # the terminal stance; None until stage `stance` has found it (orders without a known one)
        # The option scenarios search the destination stance with the LAST player (he completes there; the first one stays 1.2 km away, so
        # that only the player at his terminal makes cases at the destination).
        self.stance_slot = self.slots[-1] if S.get('scenario') in OPTION_STAGES else self.slots[0]
        # `together` stands s1 (never the first or, with three, the last player) at the terminal; `together_leave` stands s0 there and s1 leaves.
        if S.get('scenario') == 'together':
            self.stance_slot = self.slots[1]
        self.rule = DUPLICATE_RULE.get(S.get('scenario'), 'remove')   # what a friend's hand-in does to a carried duplicate here

    def values(self, stage):
        return self.report.setdefault('values', {}).setdefault(stage, {})

    def read(self, slot):
        return parse_snapshot(self.io.snapshot(slot))

    def read_all(self):
        return {s: self.read(s) for s in self.slots}

    def until(self, pred, seconds, step=2.0):
        end = self.io.clock() + seconds
        while True:
            value = pred()
            if value or self.io.clock() >= end:
                return value
            self.io.sleep(step)

    # -- stage see
    def see(self):
        io, v = self.io, self.values('see')
        self.require('both_see_each_other', io.shown())
        for slot in self.slots:
            io.pad(slot, WAKE)
        io.sleep(6)
        for slot in self.slots:   # nobody stands on the stance: each stage places its porter there alone
            if self.S['baseline'] != 'scattered' and self.term:   # (an order whose stance is still to be found: the porters stay where the save has them)
                io.cmd(slot, 'puppet.ride', 'place', *self.off_stance())
        io.sleep(2)
        snaps = self.read_all()
        for slot, snap in snaps.items():
            d = (decide_ready_scattered if self.S['baseline'] == 'scattered' else decide_ready)(snap)
            v[f's{slot}'] = dict(summary(snap), ready=d['why'])
            self.require(f'start_ready_s{slot}', d['ok'])

    # -- stage stance (orders whose terminal stance is not known)
    def known_stance(self):
        """The stance found by this run's stage `stance`, or by an earlier warm run (the report's kept values)."""
        if self.term is None:
            kept = ((self.report.get('values') or {}).get('stance') or {}).get('found')
            self.term = tuple(kept) if kept else None
        return self.term

    def off_stance(self):
        return OFF_STANCE if self.term == STANCE else off_stance(self.term)

    def stance(self):
        """s0 tries the stances around the destination terminal (findterm.py's, both sides, heading towards it and away), a porter
        placed on each, until F opens the terminal (UI state TerminalOperation); the first that does is THE stance of the run, kept in
        values.stance.found. The placed porter is far from where the save has him (order 5: about 1.2 km): each try waits for the area
        (PLACE_WAIT s). Nothing found: the stage fails (no guess is ever used)."""
        io, v = self.io, self.values('stance')
        slot, goal = self.stance_slot, ORDER_TABLE[ORDER_NO]['goal']
        v['goal'], v['tried'], v['found'] = list(goal), [], None
        io.settle_world(slot)
        for i, cand in enumerate(stance_candidates(goal)):
            io.pad(slot, WAKE, timeout=30)
            io.cmd(slot, 'puppet.ride', 'place', *cand); io.sleep(PLACE_WAIT if i == 0 else 1.6)
            io.pad(slot, ['key F 2000', 'wait 800'])
            opened = io.wait_state(slot, lambda s: 'TerminalOperation' in s, 6)
            v['tried'].append(dict(stance=list(cand), opened=bool(opened), ui=(opened or io.ui(slot) or '')[:120]))
            if opened:
                v['found'] = list(cand); self.term = tuple(cand)
                io.picture(slot, 'storycases-stance')
                for _ in range(5):   # out of the list again (a first visit's talk ignores Esc for a while): the stages open it themselves
                    io.settle_world(slot)
                    if 'TerminalOperation' not in io.ui(slot):
                        break
                v['closed'] = 'TerminalOperation' not in io.ui(slot)
                break
        self.require('stance_found', v['found'])
        self.require('terminal_closed_after_the_search', v.get('closed', True))   # left open the mod is gated and claims nothing

    # -- stage holds
    def holds(self):
        if self.S['baseline'] == 'scattered':
            return self.scattered()
        io, S, v = self.io, self.S, self.values('holds')
        if S['hold_cmd']:
            for slot in self.slots:
                for u in self.split[slot]:
                    io.cmd(slot, 'puppet.cargo', S['hold_cmd'], ORDER * 10 + u)
        seen = {}

        def look():
            snaps = self.read_all()
            seen.update(verdict=decide_holds(snaps, self.split), snaps=snaps)
            return seen['verdict']['verdict'] == 'pass'
        self.until(look, S['hold_wait'], 3.0)
        verdict = seen['verdict']
        v['verdict'] = verdict
        if verdict['verdict'] == 'pass':
            v['mode'] = 'feature'
            self.check('holds_split', True)
            return
        if verdict['verdict'] == 'fail':
            self.require('holds_split', False)
        io.skip('holds', 'the feature made no hold in %s s (%s): the split is made by hand with unitlose' % (S['hold_wait'], verdict['why']))
        v['mode'] = 'emulated'
        for slot in self.slots:
            for u in UNITS:
                if u not in self.split[slot]:
                    io.cmd(slot, 'puppet.cargo', 'unitlose', ORDER * 10 + u)
        ok = self.until(lambda: all(carried_units(snap) == sorted(self.split[s]) and cargo_units(snap) == sorted(self.split[s])
                                    for s, snap in self.read_all().items()), 30, 3.0)
        self.require('emulated_split', ok)
        io.sleep(S['hold_wait'] + 10)   # past the mod's 15 s take-over wait: the players who carry on claim the holds, nothing is remade
        kept = self.read_all()
        v['emulated_after_wait'] = {f's{s}': cargo_units(snap) for s, snap in kept.items()}
        self.check('emulated_split_kept', all(cargo_units(snap) == sorted(self.split[s]) for s, snap in kept.items()))

    def scattered(self):
        """The scattered start: s0 picks up unit 2 and s1 unit 3 where they lie; within sync_s the other game's copy goes and the
        carrier's stays (cargo records only); then both walk to the terminal and wait before the stance."""
        io, v = self.io, self.values('holds')
        snaps = self.read_all()
        for slot, unit in ((0, 2), (1, 3)):
            records = [r for r in snaps[slot]['cargo'].get(ORDER, []) if r['unit'] == unit and r['live'] == 1]
            v[f'case_{unit}_s{slot}'] = records[0]['at'] if records else None
            self.require(f'case_{unit}_on_the_ground_s{slot}', records)
            self.require(f'case_{unit}_picked_up_s{slot}', self.pick_up(slot, unit, records[0], v))
        seen = {}

        def look():
            seen['snaps'] = self.read_all(); seen['d'] = decide_scattered(seen['snaps'])
            return seen['d']['ok']
        self.until(look, self.S['sync_s'], 3.0)
        v['scattered'] = dict(judged=seen['d']['why'], s0=summary(seen['snaps'][0]), s1=summary(seen['snaps'][1]))
        self.require('scattered_holds', seen['d']['ok'])
        for slot in self.slots:
            io.cmd(slot, 'puppet.ride', 'goto', *TO_TERMINAL)
        io.sleep(WALK_S)

    # -- the terminal
    def dismiss_boxes(self, slot):
        """Tutorial boxes (layers x/1): ENTER until x/0. None may come (then five looks are enough)."""
        io, seen, boxes = self.io, [], 0
        for i in range(14):
            n = layer_count(io.ui(slot)); seen.append(n)
            if n == 1:
                io.pad(slot, ['tap ENTER', 'wait 600']); boxes += 1
                continue
            if boxes or i >= 4:
                break
            io.sleep(1.5)
        return dict(layers=seen, boxes=boxes)

    def judge(self, mode, snap, mine):
        """The state a confirm of this kind needs. early: only his own cases while other rows stay open (a complete without the
        partial choice); complete: the open rows are his own."""
        if mode == 'partial':
            return decide_pre_partial(snap, mine, self.done[self.cur])
        return decide_pre_early(snap, mine) if mode == 'early' else decide_pre_complete(snap, mine)

    def terminal(self, slot, mode, mine, v):
        """Opens the terminal list, makes the choice (partial: the command popup and Partial Delivery), judges the state
        and only then confirms. Raises (never confirms) when the state is not what the stage means."""
        io, key = self.io, f'{mode}_s{slot}'
        self.cur = slot   # the game whose terminal this is (the judgements read its own delivered rows)
        self.require('terminal_stance_known', self.known_stance())   # an order's stance comes from stage `stance`
        opened, tries = None, []
        for attempt in range(3):   # another porter's body on the stance keeps F from opening it: he waits off it, and the open is retried
            io.settle_world(slot)
            io.pad(slot, WAKE, timeout=30)   # a porter left alone for two minutes sits down and sleeps: F does nothing then
            for other in self.slots:
                if other != slot and other not in self.stopped and not self.far:
                    io.cmd(other, 'puppet.ride', 'place', *self.off_stance())
            io.cmd(slot, 'puppet.ride', 'place', *self.term); io.sleep(PLACE_WAIT)
            io.pad(slot, ['key F 2000', 'wait 800'])
            opened = io.wait_state(slot, lambda s: 'TerminalOperation' in s, 10)
            tries.append((opened or io.ui(slot))[:200])
            if opened:
                break
        v[f'terminal_ui_{key}'] = tries
        self.require(f'terminal_open_{key}', opened)
        io.pad(slot, OPEN_MORE)
        v[f'boxes_{key}'] = self.dismiss_boxes(slot)
        if mode == 'partial' and not ORDER_TABLE[ORDER_NO]['min_all']:   # an order that must be whole shows fewer cases under Partial Delivery by itself
            popup = False
            for attempt in range(3):   # the tutorial box may come after dismiss_boxes looked (three games, slow machine)
                io.pad(slot, ['tap ENTER', 'wait 600'])
                popup = io.wait_layers(slot, 5, 8)
                if popup:
                    break
                v[f'boxes_late_{key}_{attempt}'] = self.dismiss_boxes(slot)
            if not popup:
                io.picture(slot, f'storycases-popup-missing-{key}')
            self.require(f'command_popup_{key}', popup)
            io.pad(slot, ['tap ENTER', 'wait 600'])
            self.require(f'partial_chosen_{key}', io.wait_layers(slot, 0, 8))
        snap = self.read(slot)
        d = self.judge(mode, snap, mine)
        v[f'before_confirm_{key}'] = dict(summary(snap), judged=d['why'])
        io.picture(slot, f'storycases-{key}')
        self.require(f'ready_to_confirm_{key}', d['ok'])
        io.pad(slot, HELD_CONFIRM if self.held else CONFIRM, timeout=90)
        # A late tutorial box can swallow the confirm (the rows unchanged, layers x/1 for good). Never for a partial:
        # its choice may be gone and the same keys would complete the order.
        for attempt in range(2 if mode in ('complete', 'early') else 0):
            ui = io.ui(slot)
            if 'TerminalOperation' not in ui or 'Result' in ui or layer_count(ui) != 1:
                break
            v[f'boxes_confirm_{key}_{attempt}'] = self.dismiss_boxes(slot)
            again = self.judge(mode, self.read(slot), mine)
            v[f'again_{key}_{attempt}'] = again['why']
            if not again['ok']:
                break
            io.pad(slot, HELD_CONFIRM if self.held else CONFIRM, timeout=90)

    def hand_in(self, slot, mode, mine, v):
        self.terminal(slot, mode, mine, v)
        self.after_confirm(slot, mode, v)

    def after_confirm(self, slot, mode, v):
        """What follows a confirm that went through: the rows read at once, the screens and cutscenes skipped, the rows read again."""
        io = self.io
        # The game's own rows right after the confirm (the mod does nothing while a screen is up), then in gameplay.
        at_confirm = self.read(slot)
        v[f'rows_after_confirm_{mode}_s{slot}'] = raw_rows(io.snapshot(slot))
        skipped = drive_to_calm(io, slot, self.S['skip_s'], self.S['stuck_s'], self.S['calm_s'], esc_terminal=mode == 'partial')
        story = mode in ('complete', 'early')
        v[f'cutscenes_s{slot}' if story else f'screens_s{slot}'] = skipped
        self.require(f'cutscenes_skipped_s{slot}' if story else f'screens_cleared_s{slot}', skipped['ok'])
        snap = self.read(slot)
        v[f'rows_in_gameplay_{mode}_s{slot}'] = raw_rows(io.snapshot(slot))
        # What this hand-in (and the earlier ones) delivered, read from the game; a finished order drops its unit rows (optra), so
        # then from the look right after the confirm.
        self.done[slot] = set(delivered_units(snap) or (delivered_units(at_confirm) if not unit_rows(snap) else ()))
        self.arrived[slot] -= self.done[slot]          # an arrived case at this terminal was taken with it

    def bring_near(self, slots, v):
        """The other porters stand off the stance (4.5 m): within the 30 m of the destination in which arrived cases are made."""
        for slot in slots:
            if slot not in self.stopped:
                self.io.cmd(slot, 'puppet.ride', 'place', *self.off_stance())
        self.io.sleep(PLACE_WAIT)
        self.far = False

    def arrivals(self, slot, handed, before, v, key, strict=False, settle=False):
        """After a friend's hand-in of HANDED (BEFORE: this game's snapshot from before it): this game's rows stay its own, nothing it
        carries is taken away, and (porter within 30 m) one case per step of each handed unit it has no record of arrives lying within
        GOAL_TOL of the destination, with the log line 'STORYCASES unit N of order X handed in by another player'. A porter still far
        away has no record yet (checked first, then every porter is placed near). Waits up to 25 s per missing case; SETTLE: read
        again SETTLE_S later (nothing more arrives). STRICT: rows and cases are required, else checked."""
        io, S = self.io, self.S
        carried = carried_units(before)
        new = set(handed) - self.done[slot] - set(cargo_units(before)) - self.arrived[slot]
        self.arrived[slot] |= new
        cases = set(carried) | self.arrived[slot] | set(self.cases_more.get(slot, ()))
        seen = {}

        def look():
            seen['d'] = decide_rows(self.read(slot), self.done[slot], carried, cases, self.arrived[slot], may_lie=tuple(self.cases_more.get(slot, ())))
            return seen['d']['rows'] and seen['d']['cases'] and seen['d']['progress']
        first = self.until(look, max(S['sync_s'], 25.0 * len(new)), 3.0)
        if first and settle:
            io.sleep(SETTLE_S); look()
        d = seen['d']; v[f'arrival_s{slot}_{key}'] = d
        now = self.read(slot)
        self.check(f'handed_units_not_delivered_s{slot}_{key}', not (set(handed) - self.done[slot]) & set(delivered_units(now)))
        (self.require if strict else self.check)(f'arrival_rows_s{slot}_{key}', d['rows'])
        (self.require if strict else self.check)(f'arrival_cases_s{slot}_{key}', d['cases'])
        self.require(f'order_still_progress_s{slot}_{key}', d['progress'])
        log = io.log(slot)
        for u in sorted(new):
            self.check(f'handed_in_line_s{slot}_unit{u}_{key}', re.search(rf'STORYCASES unit {u} of order {ORDER} handed in by another player', log))
        return d

    def finished(self, slot, v, handed=None):
        """The order completed through this game's own terminal: result 4 and order 20 under way (order 5: result 4 and the last open
        row closed; HANDED = the units of an early Complete Order, whose other rows stay open)."""
        last = {}

        def look():
            last['snap'] = self.read(slot)
            return decide_completed(last['snap'], handed)['ok']
        done = self.until(look, 60, 3.0)
        v[f'completed_s{slot}'] = dict(summary(last['snap']), judged=decide_completed(last['snap'], handed)['why'])
        self.require(f'order_completed_s{slot}', done)
        self.completed.add(slot)
        self.check(f'no_fault_after_hand_in_s{slot}', self.io.faults())

    # -- stage partial
    def partial(self):
        v = self.values('partial')
        for slot in self.slots[:-1]:
            self.partial_one(slot, set(self.split[slot]), v, f'after_s{slot}')

    def partial_one(self, slot, mine, v, key):
        """One player's partial hand-in (the terminal takes the cases lying beside it too: what it delivered is read from the game):
        his rows are exactly what he delivered and nothing of it is still carried; in every other game the rows stay as they were, what
        that game carries stays, and the units delivered arrive as cases at its destination."""
        before = {s: self.read(s) for s in self.slots}
        done_before = set(self.done[slot])
        self.hand_in(slot, 'partial', mine, v)
        handed = self.done[slot] - done_before
        v[f'handed_s{slot}'] = sorted(handed)
        self.require(f'partial_delivered_his_own_s{slot}', set(mine) <= handed)
        snap = self.read(slot)
        d = decide_rows(snap, self.done[slot], [], arrived=self.arrived[slot])
        v[f'own_{key}'] = d
        self.check(f'partial_rows_s{slot}', d['rows'] and d['cases'])
        self.require(f'order_still_progress_s{slot}_{key}', d['progress'])
        others = [s for s in self.slots if s != slot and s not in self.stopped and s not in self.completed]
        if self.far:   # their porters are still where the save has them: nothing arrives yet; then every porter is placed near the destination
            self.io.sleep(SETTLE_S)
            for s in others:
                d = decide_far(self.read(s), self.done[s], carried_units(before[s]), handed)
                v[f'far_s{s}_{key}'] = d['why']
                self.require(f'nothing_arrives_far_s{s}_{key}', d['ok'])
            self.bring_near(self.slots, v)
        for s in others:
            self.arrivals(s, handed, before[s], v, key)
        v[f'rows_final_s{slot}'] = {f's{s}': raw_rows(self.io.snapshot(s)) for s in self.slots}
        self.check(f'no_fault_after_partial_s{slot}', self.io.faults())

    # -- stage complete
    def await_arrivals(self, slot, carry, v, key):
        """Before the last confirm: every open row is carried, lying at this destination, or (CARRY) the one case the player picks up
        himself; waits up to 25 s per missing case. Nothing is picked up for the arrived ones."""
        seen = {}

        def look():
            snap = self.read(slot); seen['snap'] = snap
            there = set(carried_units(snap)) | set(lying_units(snap)) | set(carry)
            seen['missing'] = sorted(set(open_units(snap)) - there)
            return snap['ok'] and not seen['missing']
        n = max(1, len(set(open_units(self.read(slot))) - set(carried_units(self.read(slot))) - set(carry)))
        self.until(look, 25.0 * n, 3.0)
        v[f'arrivals_{key}'] = dict(missing=seen['missing'], lying=lying_units(seen['snap']), carried=carried_units(seen['snap']))
        self.require(f'all_cases_at_the_terminal_{key}', not seen['missing'])

    def complete(self):
        slot, v = self.slots[-1], self.values('complete')
        mine = set(self.split[slot]) if self.S['baseline'] != 'scattered' else set(carried_units(self.read(slot)))
        self.await_arrivals(slot, (), v, f's{slot}')
        self.hand_in(slot, 'complete', mine, v)
        self.finished(slot, v)
        for s in self.slots[:-1]:   # nobody else is completed by request: the story is each game's own
            v[f'other_s{s}'] = summary(self.read(s))

    # -- stage last
    def pick_up(self, slot, unit, record, v, load=0.0):
        """A case on the ground: the porter placed beside it, E held; tried from each side. True when it is on the porter. LOAD: extra seconds
        after the first placement (the case lies far from where the porter stands: the area loads)."""
        io = self.io
        for i, (dx, dy) in enumerate(PICKUP_OFFSETS):
            x, y, z = record['at']
            io.cmd(slot, 'puppet.ride', 'place', f'{x + dx:.2f}', f'{y + dy:.2f}', f'{z + 0.3:.2f}', f"{self.S['pickup_heading']:g}")
            io.sleep(1.0 + (load if i == 0 else 0.0))
            if i == 0:
                io.pad(slot, WAKE, timeout=30)   # he may have sat down to rest while the others finished (live s5)
            io.pad(slot, ['key E 600', 'wait 1000'])
            io.sleep(1.0)
            snap = self.read(slot)
            v[f'pickup_try_{i}_s{slot}'] = dict(place=[x + dx, y + dy], carried=carried_units(snap))
            if unit in carried_units(snap):
                return True
            record = next((r for r in snap['cargo'].get(ORDER, []) if r['unit'] == unit), record)
        return False

    def last_player(self, slot, v, carry=None):
        """One game's final hand-in at its own terminal. Without CARRY (everyone else handed in): the porter carries nothing, his
        friends' cases lie at the destination, and he completes without picking anything up. With CARRY (a unit whose holder left):
        its case, back in the world, is picked up first. Returns the units the final hand-in covered."""
        key = f's{slot}'
        snap = self.read(slot)
        if carry is None:
            self.require(f'nothing_carried_before_last_s{slot}', snap['ok'] and not carried_units(snap))
            self.await_arrivals(slot, (), v, key)
            mine = set()
        else:
            self.await_arrivals(slot, (carry,), v, key)
            snap = self.read(slot)
            records = sorted((r for r in snap['cargo'].get(ORDER, []) if r['unit'] == carry), key=lambda r: -r['live'])
            self.require(f'last_unit_has_a_case_s{slot}', records)
            if records[0]['live'] != 2 and carry not in lying_units(snap):   # lying at the terminal it counts there (E picked nothing up: live id3)
                self.require(f'last_case_picked_up_s{slot}', self.pick_up(slot, carry, records[0], v))
            mine = {carry} if carry in carried_units(self.read(slot)) else set()
        v[key] = dict(summary(self.read(slot)), judged=f'unit {carry} picked up' if mine else decide_pre_complete(self.read(slot), mine)['why'])
        self.hand_in(slot, 'complete', mine, v)
        self.finished(slot, v)
        return mine

    def last(self):
        v = self.values('last')
        carry = self.split[self.slots[-1]][0] if self.S['scenario'] == 'idle' else None   # idle: the holder left, its unit's case came back
        for slot in self.slots[:-1]:
            self.last_player(slot, v, carry)

    # -- scenario early: the last player completes first with only his own case
    def early(self):
        """s2 completes with only unit 3 while 0,1,2 are open: s0 and s1 keep every row open and their cases, and get a case of 3 at their
        destination (the friend's hand-in arrives; no row is written)."""
        slot, v = self.slots[-1], self.values('early')
        mine = set(self.split[slot])
        before = {s: self.read(s) for s in self.slots}
        self.hand_in(slot, 'early', mine, v)
        self.finished(slot, v, mine)
        handed = set(self.done[slot])
        if self.S['players'] == 2:
            # s1's own remade case of 2 may lie beside the terminal, which takes order cases within about 2 m: then s1 handed
            # in both. Nothing else is accepted.
            v['handed_by_s1'] = sorted(handed)
            self.require(f'early_handed_{unit_tag(mine)}_or_{LOST_UNIT}_and_{unit_tag(mine)}', handed in (set(mine), set(mine) | {LOST_UNIT}))
        for s in self.slots[:-1]:
            self.arrivals(s, handed, before[s], v, 'early_rows', strict=True, settle=True)
        self.check('no_fault_early_rows', self.io.faults())

    def early_partial(self):
        """s1 hands in 2 as a partial (the terminal takes the arrived 3 too): s0 has 2 (and 3) lying, still carries 0,1; s1 has no case (0,1 are held by s0)."""
        v = self.values('early_partial')
        b = self.slots[1]
        self.partial_one(b, set(self.split[b]), v, 'early_partial_rows')

    def early_last(self):
        """s0 completes with 0,1 and the arrived cases lying at its terminal; s1 then finds the rest lying at its own and completes without picking up."""
        v = self.values('early_last')
        a, b = self.slots[0], self.slots[1]
        if self.S['players'] == 2:
            return self.early_last_pair(a, v)
        mine = set(self.split[a])
        self.await_arrivals(a, (), v, f's{a}')
        self.hand_in(a, 'complete', mine, v)
        self.finished(a, v)
        v['unit_left_s%d' % b] = sorted(self.last_player(b, v))

    def early_last_pair(self, a, v):
        """Two players: s0 has its own two and the regained case of 2; it picks that up and completes with its three and the arrived 3."""
        mine = set(self.split[a])
        if LOST_UNIT not in lying_units(self.read(a)):   # lying at the terminal it counts there (and E there picked nothing up)
            self.take_case(a, LOST_UNIT, v); mine |= {LOST_UNIT}
        self.await_arrivals(a, (), v, f's{a}')
        self.hand_in(a, 'complete', mine, v)
        self.finished(a, v)

    # -- two players: the holder of 2,3 loses its case of 2 so that the other player gets it
    def release(self):
        """s1 (holds 2,3) loses its case of 2 (puppet.cargo unitlose, an artefact of the two-player split). By the rules the hold is released
        and, nobody carrying 2, the other game remakes it after the 15 s take-over wait: s0 then has C 0,1 on the porter and a case
        of 2 in the world (live 1), no row delivered, order Progress. s1 carries exactly [3] now (its own world copy of 2, if the mod
        remakes one for it, is only recorded). The split becomes s0 0,1 (+ the regained 2), s1 3."""
        v = self.values('release')
        a, b = self.slots[0], self.slots[1]
        kept = sorted(set(self.split[b]) - {LOST_UNIT})   # s1 keeps these (order 1: [3])
        self.io.cmd(b, 'puppet.cargo', 'unitlose', ORDER * 10 + LOST_UNIT)
        self.io.sleep(2)
        snap_b = self.read(b)   # the lost case is gone from the porter before anything else is looked at (else s1 would not carry only [3])
        self.require(f'holder_carries_only_{unit_tag(kept)}_s1', carried_units(snap_b) == kept and not delivered_units(snap_b))
        seen = {}

        def look():
            snap = self.read(a)
            # The regained case lies where its holder lost it: at order 1's terminal that is within the goal's tolerance.
            seen['a'] = decide_rows(snap, (), self.split[a], tuple(self.split[a]) + (LOST_UNIT,), may_lie=(LOST_UNIT,))
            records = [r for r in snap['cargo'].get(ORDER, []) if r['unit'] == LOST_UNIT and r['live'] in (1, 2)]
            seen['has'] = bool(records)
            return seen['a']['rows'] and seen['a']['cases'] and seen['a']['progress'] and records
        self.until(look, RELEASE_WAIT_S, 3.0)
        self.io.sleep(SETTLE_S)   # nothing more happens: look again
        look()
        v['s0'] = seen['a']
        snap_b = self.read(b)
        v['s1'] = dict(summary(snap_b), carried=carried_units(snap_b))
        self.require('released_case_regained_s0', seen['a']['cases'] and seen['has'])
        self.require('released_rows_s0', seen['a']['rows'])
        self.require('order_still_progress_s0_release', seen['a']['progress'])
        self.require(f'holder_still_carries_{unit_tag(kept)}_s1', carried_units(snap_b) == kept)
        self.cases_more = {a: tuple(self.split[a]) + (LOST_UNIT,)}
        self.split = dict(self.split); self.split[b] = tuple(kept)

    def take_case(self, slot, unit, v):
        """The case of UNIT lies in this game's world (or is carried already): pick it up."""
        snap = self.read(slot)
        records = sorted((r for r in snap['cargo'].get(ORDER, []) if r['unit'] == unit), key=lambda r: -r['live'])
        self.require(f'case_{unit}_exists_s{slot}', records)
        if records[0]['live'] != 2:
            self.require(f'case_{unit}_picked_up_s{slot}', self.pick_up(slot, unit, records[0], v))

    # -- scenario idle: the holder never hands in and then leaves
    def idle(self):
        """s2 does nothing: for idle_s seconds s0 and s1 have one open row (the last unit) and no record of it, and say they wait."""
        v = self.values('idle')
        waiting, holder = self.slots[:-1], self.slots[-1]
        unit = self.split[holder][0]
        t0 = self.io.clock(); end, looks = t0 + self.S['idle_s'], 0
        while True:
            for s in waiting:
                d = decide_waiting(self.read(s), unit, self.done[s], self.arrived[s])
                v[f'look_s{s}'] = d['why']
                self.require(f'waiting_no_case_s{s}', d['ok'])
            looks += 1
            if self.io.clock() >= end:
                break
            self.io.sleep(IDLE_STEP_S)
        v['looks'], v['seconds'] = looks, round(self.io.clock() - t0, 1)
        held = carried_units(self.read(holder))
        v[f'holder_s{holder}_carries'] = held
        self.check(f'holder_still_carries_s{holder}', held == [unit])
        for s in waiting:
            self.check(f'waiting_logged_s{s}', re.search(rf'waiting for another player to bring unit {unit}\b', self.io.log(s)))

    def leave(self):
        """s2's game is ended (the recorded stop, expected): within leave_s s0 and s1 each have a case of the unit."""
        v = self.values('leave')
        waiting, holder = self.slots[:-1], self.slots[-1]
        unit = self.split[holder][0]
        stopped = self.io.stop(holder)
        v[f'stopped_s{holder}'] = stopped
        self.require(f'stopped_s{holder}', stopped)
        self.stopped.add(holder)
        t0, seen = self.io.clock(), {}

        def look():
            seen.update({s: decide_case_back(self.read(s), unit, self.done[s]) for s in waiting})
            return all(d['ok'] for d in seen.values())
        back = self.until(look, self.S['leave_s'], 5.0)
        v['seconds_to_cases'] = round(self.io.clock() - t0, 1)
        v['judged'] = {f's{s}': d['why'] for s, d in seen.items()}
        for s, d in seen.items():
            self.require(f'case_back_s{s}', d['ok'])
        self.check('no_fault_after_leave', self.io.faults())

    # -- the option scenarios (order 5, two players)
    def lines_of(self, slot):
        return story_lines(self.io.log(slot))

    def always_holds(self):
        """story_last_case=always. Each game loses the cases the other keeps (s0 keeps 0,1,2 and s1 3,4,5; nobody hands in). s1 stands at the
        destination: the three missing cases are made there although s0 carries them (cpp:401, :426-455, one per step), exactly one each; s0
        is far away (1.2 km): he makes none, so he carries exactly his own three and has no other case. Looked at again after the hold wait:
        nothing doubled, nothing more made."""
        io, S, v = self.io, self.S, self.values('always_holds')
        a, b = self.slots[0], self.slots[-1]
        for slot in self.slots:
            for u in UNITS:
                if u not in self.split[slot]:
                    io.cmd(slot, 'puppet.cargo', 'unitlose', ORDER * 10 + u)
        seen = {}

        def look():
            snaps = self.read_all()
            seen['a'] = decide_rows(snaps[a], (), self.split[a], self.split[a], ())
            seen['b'] = decide_rows(snaps[b], (), self.split[b], UNITS, self.split[a])
            return all(seen[k]['rows'] and seen[k]['cases'] and seen[k]['progress'] for k in 'ab')
        self.until(look, max(S['sync_s'], 25.0 * len(self.split[a])), 3.0)
        v['after_loss'] = dict(s0=seen['a']['why'], s1=seen['b']['why'])
        self.require('far_player_has_only_his_own_cases_s0', seen['a']['rows'] and seen['a']['cases'] and seen['a']['progress'])
        self.require('missing_cases_made_at_the_destination_s1', seen['b']['rows'] and seen['b']['cases'] and seen['b']['progress'])
        io.sleep(S['hold_wait'] + 10)   # past the take-over wait and a heartbeat: nothing more arrives, nothing is doubled
        look()
        v['kept'] = dict(s0=seen['a']['why'], s1=seen['b']['why'])
        self.check('always_kept_s0', seen['a']['rows'] and seen['a']['cases'] and seen['a']['progress'])
        self.check('always_kept_s1', seen['b']['rows'] and seen['b']['cases'] and seen['b']['progress'])

    def duplicates(self):
        """Both games carry all six (every taker of the order gets every case; only copies lying in the world are removed by the hold logic,
        cpp:406-411): the carried duplicate of a unit a friend will hand in. Looked at for rule_idle_s s, three times, nothing changes: every
        game carries the six, no row delivered, nothing at the destination, no unit twice. With story_cases=off the logs have no STORYCASES line."""
        io, S, v = self.io, self.S, self.values('duplicates')
        t0 = io.clock(); looks = 0
        while True:
            for slot in self.slots:
                d = decide_duplicates(self.read(slot))
                v[f'look_s{slot}'] = d['why']
                self.require(f'both_carry_all_six_s{slot}', d['ok'])
            looks += 1
            if io.clock() - t0 >= S['rule_idle_s']:
                break
            io.sleep(max(3.0, S['rule_idle_s'] / 3))
        v['looks'] = looks
        if self.rule == 'off':
            lines = {f's{s}': self.lines_of(s) for s in self.slots}
            v['story_lines'] = lines
            self.require('no_feature_line_with_the_rule_off', not any(lines.values()))

    def left(self):
        """The first player's game after s1 handed in all of HANDED at his own terminal (stage `complete`): by the rule (see decide_after_friend)
        - far from the destination: his rows are his own, the carried duplicates are gone (remove) or kept, nothing arrives; the finish is
        then judged possible: the open rows are all his;
        - after he is placed near the destination: the handed units lie there one by one (remove), none doubled, nothing made for a
        carried duplicate (keep), nothing at all (off); the same again SETTLE_S + 12 s later."""
        io, S, v = self.io, self.S, self.values('left')
        a, b = self.slots[0], self.slots[-1]
        # A completed order has no unit rows any more (live optra/optdr: units {} and DONE was empty): `finished` required result 4 of an order
        # that must be whole, so all of its units were handed in.
        handed, before = set(UNITS), set(self.split[a])
        v.update(handed=sorted(handed), before=sorted(before), rule=self.rule)
        seen = {}

        def look(near):
            snap = self.read(a); seen['snap'] = snap
            seen['d'] = decide_after_friend(snap, handed, before, self.rule, near)
            return seen['d']['ok']
        self.until(lambda: look(False), S['sync_s'], 3.0)
        v['far'] = seen['d']['why']
        self.require('left_far_s0', seen['d']['ok'])
        log = io.log(a)
        if self.rule == 'off':
            v['story_lines'] = {f's{s}': self.lines_of(s) for s in self.slots}
            self.require('no_feature_line_with_the_rule_off_after_the_hand_in', not any(v['story_lines'].values()))
        else:
            for u in sorted(handed):
                self.check(f'handed_in_line_s0_unit{u}', re.search(rf'STORYCASES unit {u} of order {ORDER} handed in by another player', log))
        self.bring_near(self.slots, v)
        self.until(lambda: look(True), max(S['sync_s'], 25.0 * len(handed)), 3.0)
        v['near'] = seen['d']['why']
        self.require('left_near_s0', seen['d']['ok'])
        io.sleep(SETTLE_S + 12)   # nothing more is made, nothing is doubled
        look(True)
        v['near_later'] = seen['d']['why']
        self.require('left_near_later_s0', seen['d']['ok'])
        if self.rule == 'remove':   # not stuck: the open rows are all lying at his destination, he carries nothing: `last` completes the order
            d = decide_pre_complete(seen['snap'], [])
            v['can_finish'] = d['why']
            self.require('not_stuck_s0', d['ok'])
        else:   # not stuck: he carries every open row himself
            d = decide_pre_complete(seen['snap'], sorted(before))
            v['can_finish'] = d['why']
            self.require('not_stuck_s0', d['ok'])

    def kept_last(self):
        """The first player completes his own order with the six cases he kept (carried duplicates: nothing is picked up, nothing arrived)."""
        slot, v = self.slots[0], self.values('kept_last')
        mine = set(carried_units(self.read(slot)))
        self.require('carries_every_unit_s0', mine == set(UNITS))
        self.hand_in(slot, 'complete', mine, v)
        self.finished(slot, v)

    # -- scenario rulechange: the server rule story_cases changes while the games play
    def set_rule(self, value, v):
        self.io.set_rule('story_cases', value)
        v.setdefault('rule_set', []).append(dict(story_cases=value, at=round(self.io.clock(), 1)))

    def rule_off(self):
        """Rule off from the start: both carry six, nothing is held, removed or made; no STORYCASES line in either log."""
        io, S, v = self.io, self.S, self.values('rule_off')
        t0 = io.clock()
        while True:
            for slot in self.slots:
                d = decide_duplicates(self.read(slot))
                v[f'look_s{slot}'] = d['why']
                self.require(f'rule_off_nothing_happens_s{slot}', d['ok'])
            if io.clock() - t0 >= S['rule_idle_s']:
                break
            io.sleep(max(3.0, S['rule_idle_s'] / 3))
        lines = {f's{s}': self.lines_of(s) for s in self.slots}
        v['story_lines'] = lines
        self.require('rule_off_no_feature_line', not any(lines.values()))

    def rule_on(self):
        """Rule on: the holds start (the mod reads the policy every 10 s): each unit is `held` in some log, nothing is removed or made."""
        io, S, v = self.io, self.S, self.values('rule_on')
        self.set_rule('on', v)
        held = {}

        def look():
            held.update({s: held_units(io.log(s)) for s in self.slots})
            return any(held.values())
        self.until(look, S['rule_wait_s'], 3.0)
        io.sleep(SETTLE_S + 4)
        look()
        v['held'] = {f's{s}': u for s, u in held.items()}
        self.require('holds_start_after_on', any(held.values()))
        self.check('every_unit_held_in_some_log', set().union(*map(set, held.values())) == set(UNITS))
        for slot in self.slots:
            d = decide_duplicates(self.read(slot))
            v[f'look_s{slot}'] = d['why']
            self.require(f'rule_on_nothing_removed_or_made_s{slot}', d['ok'])

    def rule_off_again(self):
        """Rule off again after `holds` split the cases by hand: sharing stops, the absent cases are restored (every game has all six, its own
        carried, none twice, none lost) and, once that settled, no new STORYCASES line comes."""
        io, S, v = self.io, self.S, self.values('rule_off_again')
        self.set_rule('off', v)
        seen = {}

        def look():
            snaps = self.read_all()
            seen.update({s: decide_restored(snap, self.split[s]) for s, snap in snaps.items()})
            return all(d['ok'] for d in seen.values())
        self.until(look, S['rule_wait_s'] + 30.0, 3.0)   # the 10 s policy read, then the 15 s take-over wait
        v['restored'] = {f's{s}': d['why'] for s, d in seen.items()}
        for s, d in seen.items():
            self.require(f'absent_cases_restored_s{s}', d['ok'])
        io.sleep(SETTLE_S + 12)
        look()
        before = {s: len(self.lines_of(s)) for s in self.slots}
        io.sleep(30)
        look()
        v['restored_later'] = {f's{s}': d['why'] for s, d in seen.items()}
        for s, d in seen.items():
            self.require(f'restored_and_kept_s{s}', d['ok'])
        v['lines'] = dict(before=before, after={s: len(self.lines_of(s)) for s in self.slots})
        self.require('no_new_feature_line_after_off', all(len(self.lines_of(s)) == before[s] for s in self.slots))

    # -- scenario take: story_take_cases=share on the baseline where order 5 is offered
    def take_order_pad(self, slot):
        """The one place that knows how a player takes order 5 at the terminal (TAKE_ORDER_PAD, played by hand). Run after the porter
        stands at TAKE_STANCE and F opened the terminal."""
        return self.io.pad(slot, list(TAKE_ORDER_PAD), timeout=240)

    def take_at(self, slot, v, key):
        """Places the porter at the terminal, opens it, takes the order (take_order_pad) and skips what follows."""
        io = self.io
        for other in self.slots:
            if other != slot:
                io.cmd(other, 'puppet.ride', 'place', *TAKE_ASIDE)
        io.settle_world(slot)
        io.sleep(PLACE_WAIT)
        for attempt in range(4):   # an idle porter sits; the first opening of a game may miss (one press opened nothing)
            io.pad(slot, WAKE, timeout=30); io.sleep(3)
            io.cmd(slot, 'puppet.ride', 'place', *TAKE_STANCE); io.sleep(3 if attempt else PLACE_WAIT)
            io.pad(slot, ['key F 2000', 'wait 800'])
            opened = io.wait_state(slot, lambda s: 'TerminalOperation' in s, 10)
            if opened:
                break
        v[f'open_attempts_{key}'] = attempt + 1
        v[f'terminal_ui_{key}'] = (opened or io.ui(slot))[:200]
        self.require(f'take_terminal_open_{key}', opened)
        io.picture(slot, f'storycases-take-{key}')
        self.take_order_pad(slot)
        skipped = drive_to_calm(io, slot, self.S['skip_s'], self.S['stuck_s'], self.S['calm_s'])
        v[f'after_take_{key}'] = skipped
        self.require(f'take_screens_cleared_{key}', skipped['ok'])

    def take_see(self):
        io, v = self.io, self.values('take_see')
        self.require('both_see_each_other', io.shown())
        for slot in self.slots:
            io.pad(slot, WAKE)
        io.sleep(6)
        for slot in self.slots:
            d = decide_untaken(self.read(slot))
            v[f's{slot}'] = d['why']
            self.require(f'order_not_taken_yet_s{slot}', d['ok'])

    def take_first(self):
        """s0 takes order 5 while nobody holds a case: he keeps all six."""
        io, S, v = self.io, self.S, self.values('take_first')
        slot = self.slots[0]
        self.take_at(slot, v, f's{slot}')
        seen = {}

        def look():
            seen['d'] = decide_taken_all(self.read(slot))
            return seen['d']['ok']
        self.until(look, 30, 3.0)
        v['judged'] = seen['d']['why']
        self.require(f'order_under_way_with_all_six_s{slot}', seen['d']['ok'])
        io.sleep(SETTLE_S + 12)   # his holds are on the server by now (a heartbeat every 10 s)
        look()
        self.require(f'first_taker_keeps_all_six_s{slot}', seen['d']['ok'])

    def take_second(self):
        """s1 takes the order while s0 holds all six: his fresh copies are removed, he ends with none (and the info notice is shown)."""
        io, S, v = self.io, self.S, self.values('take_second')
        a, b = self.slots[0], self.slots[-1]
        notices = notice_count(io.log(b)); v['notices_before'] = notices
        self.take_at(b, v, f's{b}')
        seen = {}

        def look():
            seen['d'] = decide_taken_after(self.read(a), self.read(b))
            return seen['d']['ok']
        self.until(look, S['sync_s'], 3.0)
        v['judged'] = seen['d']['why']
        self.require('second_taker_has_none_of_the_held_cases', seen['d']['ok'])
        io.sleep(S['hold_wait'] + 10)   # past the take-over wait: nothing is remade for him while s0 holds them
        look()
        v['judged_later'] = seen['d']['why']
        self.require('second_taker_still_has_none', seen['d']['ok'])
        v['notices_after'] = notice_count(io.log(b))
        self.check('info_notice_shown_s1', v['notices_after'] > notices)   # the words are a HUD text, not in the log: the picture is for the record
        io.picture(b, 'storycases-take-notice')
        v['story_lines_s1'] = self.lines_of(b)[-20:]

    # -- the scenarios of story_finish=together (order 5): the terminal player stands at his terminal, the others start 1.2 km away
    def others(self):
        return [s for s in self.slots if s != self.stance_slot and s not in self.stopped]

    def look_all(self, decide, key, v, label, slots=None):
        """Every game (or SLOTS) is judged by DECIDE(snapshot, own units); the stage stops at the first game that fails."""
        for s in (self.slots if slots is None else slots):
            if s in self.stopped:
                continue
            d = decide(self.read(s), tuple(self.split[s]))
            v[f'{key}_s{s}'] = d['why']
            self.require(f'{label}_s{s}', d['ok'])

    def hold_looks(self, decide, key, v, label, seconds, slots=None):
        """Looks at every game every IDLE_STEP_S seconds for SECONDS seconds: the claim has to hold at every look (a case made late is caught)."""
        t0, looks = self.io.clock(), 0
        while True:
            self.look_all(decide, key, v, label, slots)
            looks += 1
            if self.io.clock() - t0 >= seconds:
                break
            self.io.sleep(IDLE_STEP_S)
        v[f'{key}_looks'] = looks

    def bring(self, slots, v):
        """The porters are placed 4.5 m off the stance (within the destination's 60 m); the terminal player never moves in the same step."""
        for slot in slots:
            self.io.cmd(slot, 'puppet.ride', 'place', *self.off_stance())
        self.io.sleep(PLACE_WAIT)
        self.brought |= set(slots)
        if set(self.others()) <= self.brought:
            self.far = False

    def alone(self):
        """Only the terminal player stands at his destination. For together_wait_s seconds every game carries exactly its own cases and has no
        case of any other unit (nothing is made for a friend's case, at the terminal either), the order stays Progress. The info 'R of N players are
        at the destination. Waiting for the others.' is only readable as a NOTICE line (mod/notice.cpp:189): it is checked, with the picture."""
        io, v, t = self.io, self.values('alone'), self.stance_slot
        io.settle_world(t)
        io.pad(t, WAKE, timeout=30)
        io.cmd(t, 'puppet.ride', 'place', *self.term); io.sleep(PLACE_WAIT)
        self.hold_looks(decide_apart, 'look', v, 'nothing_made_while_waiting', self.S['together_wait_s'])
        v['notices'] = {f's{s}': notice_count(io.log(s)) for s in self.slots}
        io.picture(t, 'storycases-together-waiting')
        self.check(f'waiting_info_shown_s{t}', notice_count(io.log(t)) >= 1)

    def halfway(self):
        """Three players: the first of the two far players arrives (2 of 3 stand at their destinations): still nothing is made anywhere."""
        v, first = self.values('halfway'), self.others()[0]
        self.bring([first], v)
        self.hold_looks(decide_apart, 'look', v, 'nothing_made_with_two_of_three', self.S['together_wait_s'] / 2)
        v['notices'] = {f's{s}': notice_count(self.io.log(s)) for s in self.slots}

    def meet(self):
        """Everyone is within 60 m of his own terminal: in every game every open unit without a record is made, one by one, at its own terminal
        (up to 25 s per missing unit), including those friends still carry; what a friend carries stays on his porter; nothing is doubled; each game
        shows an info (NOTICE) after the arrival ('Everyone is here: hand in now.'). Read again SETTLE_S + 12 s later."""
        io, S, v = self.io, self.S, self.values('meet')
        before = {s: notice_count(io.log(s)) for s in self.slots}
        self.bring([s for s in self.others() if s not in self.brought], v)
        most = max(len(UNITS) - len(self.split[s]) for s in self.slots)
        seen, progress = {}, []

        def look():
            snaps = self.read_all()
            for s in self.slots:
                seen[s] = decide_met(snaps[s], tuple(self.split[s]))
            progress.append({f's{s}': len(lying_units(snaps[s])) for s in self.slots})
            return all(d['ok'] for d in seen.values())
        self.until(look, max(S['sync_s'], 25.0 * most) + 10.0, 3.0)
        v['made'] = {f's{s}': d['why'] for s, d in seen.items()}
        v['lying_over_time'] = progress[-12:]
        for s, d in seen.items():
            self.require(f'friends_carried_cases_stay_s{s}', d['kept'])
        for s, d in seen.items():
            self.require(f'every_missing_case_made_at_his_terminal_s{s}', d['made'])
        io.sleep(SETTLE_S + 12)
        self.look_all(decide_met, 'later', v, 'made_and_not_doubled')
        v['notices_before'], v['notices_after'] = before, {s: notice_count(io.log(s)) for s in self.slots}
        for s in self.slots:
            self.check(f'everyone_here_info_s{s}', v['notices_after'][s] > before[s])
        io.picture(self.stance_slot, 'storycases-together-met')

    def away(self):
        """The terminal player walks away again (back to the waystation, 1.2 km): the meeting is latched, nothing is un-made in any game (his cases at
        the others' terminals stay, the others' cases at his), for away_wait_s seconds; then he comes back and nothing is doubled."""
        io, v, t = self.io, self.values('away'), self.stance_slot
        io.cmd(t, 'puppet.ride', 'place', *WAYSTATION); io.sleep(PLACE_WAIT)
        self.hold_looks(decide_met, 'away', v, 'nothing_unmade_after_walking_away', self.S['away_wait_s'])
        self.bring([t], v)
        self.hold_looks(decide_met, 'back', v, 'nothing_changed_when_back', SETTLE_S + 4)

    def not_by_another(self, slot, v):
        """Nobody is completed for another player: every game that has not finished yet has its order under way, no result."""
        for s in self.slots:
            if s in self.completed or s in self.stopped:
                continue
            snap = self.read(s)
            ok = snap['ok'] and still_progress(snap) and not order_view(snap, ORDER)['result4']
            v[f'not_completed_s{s}_after_s{slot}'] = order_view(snap, ORDER)['states']
            self.require(f'not_completed_by_another_s{s}_after_s{slot}', ok)

    def together_complete(self):
        """Each player hands in and completes at his own terminal: the first with the six cases (his own carried and the friends' lying at the
        terminal), then every other with what lies there (the friend's hand-in removed his carried duplicates and arrived as cases; nothing is
        picked up). Every game ends with result 4 and its unit rows gone."""
        v = self.values('complete')
        first = self.slots[0]
        snap = self.read(first)
        self.require(f'cases_at_the_terminal_s{first}', decide_met(snap, tuple(self.split[first]))['ok'])
        self.hand_in(first, 'complete', set(self.split[first]), v)
        self.finished(first, v)
        self.not_by_another(first, v)
        for slot in self.slots[1:]:
            seen = {}

            def look():
                seen['d'] = decide_after_friend(self.read(slot), set(UNITS), set(self.split[slot]), 'remove', True)
                return seen['d']['ok']
            self.until(look, max(self.S['sync_s'], 25.0 * len(UNITS)), 3.0)
            v[f'after_friend_s{slot}'] = seen['d']['why']
            self.require(f'friend_hand_in_arrived_s{slot}', seen['d']['ok'])
            self.last_player(slot, v)
            self.not_by_another(slot, v)
        final = {s: self.read(s) for s in self.slots}
        v['final'] = {f's{s}': decide_completed(snap)['why'] for s, snap in final.items()}
        for s, snap in final.items():
            self.require(f'result_4_and_rows_gone_s{s}', decide_completed(snap)['ok'] and not unit_rows(snap))

    # -- together_leave: the other player's game is stopped; after the lease the stayer finishes alone
    def gone(self):
        """s1's game is stopped (the recorded stop, expected). Within leave_s seconds (the 120 s lease, the 15 s take-over wait, slack) the stayer has a
        case of every unit he lacks (live 1 or 2: made, or back at his terminal), still carries his own, none twice, the order under way."""
        io, S, v = self.io, self.S, self.values('gone')
        stay, leaver = self.stance_slot, self.slots[1]
        missing = [u for u in UNITS if u not in self.split[stay]]
        stopped = io.stop(leaver)
        v[f'stopped_s{leaver}'] = stopped
        self.require(f'stopped_s{leaver}', stopped)
        self.stopped.add(leaver)
        t0, seen = io.clock(), {}

        def look():
            snap = self.read(stay)
            seen['snap'] = snap
            seen['d'] = {u: decide_case_back(snap, u, ()) for u in missing}
            return all(d['ok'] for d in seen['d'].values())
        back = self.until(look, S['leave_s'], 5.0)
        v['seconds_to_cases'] = round(io.clock() - t0, 1)
        v['judged'] = {f'unit{u}': d['why'] for u, d in seen['d'].items()}
        self.require('missing_cases_back_after_the_lease', back)
        snap = seen['snap']
        v['own_after'] = carried_units(snap)
        self.require(f'own_cases_still_carried_s{stay}', set(self.split[stay]) <= set(carried_units(snap)))
        self.require(f'no_double_s{stay}', not copies(snap))
        self.check('no_fault_after_leave', io.faults())

    def finish(self):
        """The stayer completes the order alone: a regained case that lies away from the terminal is picked up (where it lies; the area loads), the
        others lie at the terminal or are carried; then Complete Order and result 4."""
        self.finish_alone(self.stance_slot, self.values('finish'))

    def finish_alone(self, slot, v, units=None):
        """The same for any player; UNITS: the open units he is to have a case of (default every unit of the order)."""
        io = self.io
        snap = self.read(slot)
        for u in [u for u in (UNITS if units is None else units) if u not in carried_units(snap) and u not in lying_units(snap)]:
            records = sorted((r for r in snap['cargo'].get(ORDER, []) if r['unit'] == u), key=lambda r: -r['live'])
            self.require(f'case_{u}_exists_s{slot}', records)
            if records[0]['live'] != 2:
                self.require(f'case_{u}_picked_up_s{slot}', self.pick_up(slot, u, records[0], v, load=PLACE_WAIT))
            snap = self.read(slot)
        self.await_arrivals(slot, (), v, f's{slot}')
        mine = set(carried_units(self.read(slot)))
        self.hand_in(slot, 'complete', mine, v)
        self.finished(slot, v)
        final = self.read(slot)
        self.require(f'result_4_and_rows_gone_s{slot}', decide_completed(final)['ok'] and not unit_rows(final))

    # -- story_early_finish (order 1; the rule is the server's, set by the scenario): the asker is the last player, the voters the others
    def asker(self):
        return self.slots[-1]

    def voters(self):
        return [s for s in self.slots[:-1] if s not in self.stopped]

    def trace_on(self, v):
        """`puppet.handin trace on` in every game: the log then names each confirm and the gate's verdict on it (the rule decides what passes)."""
        for slot in self.slots:
            self.io.cmd(slot, 'puppet.handin', 'trace', 'on')
        self.io.sleep(2)
        v['trace'] = 'on'

    def confirm_mark(self, slot):
        return len(handin_confirms(self.io.log(slot)))

    def new_confirms(self, slot, mark, wait=True):
        """The traced confirms of this game since MARK; with WAIT up to verdict_s for the first."""
        seen = {}

        def look():
            seen['lines'] = handin_confirms(self.io.log(slot))[mark:]
            return seen['lines']
        if wait:
            self.until(look, self.S['verdict_s'], 1.0)
        else:
            look()
        return seen.get('lines') or []

    def traced(self, slot, key, choice, action, v):
        """Runs ACTION (a hand-in), then checks that the gate let its confirm pass (CHOICE 0 complete, 1 partial)."""
        mark = self.confirm_mark(slot)
        out = action()
        d = decide_gate_log(self.new_confirms(slot, mark, wait=False), 'pass', choice)
        v[f'gate_{key}_s{slot}'] = d['why']
        self.check(f'gate_said_pass_s{slot}_{key}', d['ok'])
        return out

    def confirm_again(self, slot, mode, mine, v, key):
        """The same hand-in's confirm once more: at the menu the held-back confirm left (the state is judged first, as for any confirm), else (he
        left it) through the whole terminal recipe."""
        io = self.io
        self.cur = slot
        ui = io.ui(slot)
        if decide_menu(ui)['ok']:
            snap = self.read(slot)
            d = self.judge(mode, snap, mine)
            v[f'before_confirm_{key}_s{slot}'] = dict(summary(snap), judged=d['why'])
            self.require(f'ready_to_confirm_{key}_s{slot}', d['ok'])
            io.pad(slot, HELD_CONFIRM * 2 if self.held else CONFIRM, timeout=90)   # opens the page, then confirms
        else:
            v[f'reopened_{key}_s{slot}'] = (ui or '')[:120]
            self.terminal(slot, mode, mine, v)

    def judge_held(self, slot, mine, mark, v, key):
        """After a confirm the gate was to hold back: the order is not finished, nothing was handed in (rows, cases), the page is back at the terminal
        menu (not trapped); the log says verdict=back (a check beside the state)."""
        io = self.io
        lines = self.new_confirms(slot, mark)
        snap, ui = self.read(slot), io.ui(slot)
        d = dict(finished=decide_not_finished(snap), handed=decide_nothing_handed(snap, mine, self.done[slot]), menu=decide_menu(ui), log=decide_gate_log(lines, 'back'))
        v[f'held_{key}_s{slot}'] = dict({k: x['why'] for k, x in d.items()}, ui=(ui or '')[:120])
        io.picture(slot, f'storycases-held-{key}-s{slot}')
        self.require(f'no_early_finish_without_agreement_s{slot}_{key}', d['finished']['ok'])
        self.require(f'held_back_nothing_handed_in_s{slot}_{key}', d['handed']['ok'])
        self.require(f'back_at_the_terminal_menu_s{slot}_{key}', d['menu']['ok'])
        self.check(f'gate_said_back_s{slot}_{key}', d['log']['ok'])

    def others_unchanged(self, v, key):
        """The voters: rows, carried cases and orders exactly as before (nothing taken, nothing handed in for them)."""
        for s in self.voters():
            d = decide_unchanged(self.read(s), self.done[s], self.split[s])
            v[f'unchanged_s{s}_{key}'] = d['why']
            self.require(f'other_cases_untouched_s{s}_{key}', d['ok'])

    def early_held(self, v, key):
        """The asker confirms Complete Order with his own cases only (judged before: decide_pre_early): the first confirm is held back."""
        slot = self.asker()
        mine = set(self.split[slot])
        self.before = self.read_all()
        self.trace_on(v)
        mark, notices = self.confirm_mark(slot), notice_count(self.io.log(slot))
        self.held = True   # one press
        try:
            self.terminal(slot, 'early', mine, v)
        finally:
            self.held = False
        self.asked_at = self.io.clock()
        self.judge_held(slot, mine, mark, v, key)
        v['notices_before'], v['notices_after'] = notices, notice_count(self.io.log(slot))
        return slot, mine, len(UNITS) - len(mine)

    # stage ask_held
    def ask_held(self):
        v = self.values('ask_held')
        slot, mine, missing = self.early_held(v, 'ask')
        d = decide_early_text(self.io.log(slot), 'asked', missing)
        v['asked'] = d['why']
        self.check(f'question_logged_s{slot}', d['ok'])
        v[f'notice_shown_s{slot}'] = v['notices_after'] > v['notices_before']   # recorded: a terminal shows no notices, the caption line carries the text (pictures)

    # stage ask_vote
    def ask_vote(self):
        v, io, S = self.values('ask_vote'), self.io, self.S
        asker, voters = self.asker(), self.voters()
        io.sleep(S['ask_show_s'])   # the question is sent at once, again after 2 s and then every 5 s
        for i, s in enumerate(voters):
            io.picture(s, f'storycases-ask-proposal-s{s}')   # the HUD line is not readable from process state: for the record
            io.pad(s, VOTE)
            voted = self.until(lambda: decide_voted(io.log(s))['ok'], S['verdict_s'], 1.0)
            v[f'voted_s{s}'] = decide_voted(io.log(s))['why']
            self.require(f'proposal_reached_and_agreed_s{s}', voted)
            if i < len(voters) - 1:
                io.sleep(SETTLE_S - 2)   # one of two is no agreement
                self.require(f'part_of_the_group_is_no_agreement_s{asker}', not AGREED_BY.search(io.log(asker)))
        agreed = self.until(lambda: decide_agreement(io.log(asker), len(voters))['ok'], S['verdict_s'] + 8, 1.0)
        v['agreement'] = decide_agreement(io.log(asker), len(voters))['why']
        v['seconds_since_the_question'] = round(io.clock() - self.asked_at, 1)
        self.require(f'group_agreement_seen_s{asker}', agreed)
        v[f'notice_agreed_s{asker}'] = notice_count(io.log(asker)) > self.values('ask_held').get('notices_after', 0)   # recorded (see notice_shown)
        io.picture(asker, f'storycases-notice_agreed-s{asker}')
        self.others_unchanged(v, 'agreed')

    # stage ask_finish
    def ask_finish(self):
        v, io, slot = self.values('ask_finish'), self.io, self.asker()
        mine = set(self.split[slot])
        mark = self.confirm_mark(slot)
        self.confirm_again(slot, 'early', mine, v, 'agreed')
        snap, ui = self.read(slot), io.ui(slot)
        held = decide_menu(ui)['ok'] and decide_not_finished(snap)['ok']
        v['after_confirm'] = dict(summary(snap), ui=(ui or '')[:120])
        self.require(f'agreed_finish_not_held_back_s{slot}', not held)
        self.after_confirm(slot, 'early', v)
        self.finished(slot, v, mine)
        d = decide_gate_log(self.new_confirms(slot, mark, wait=False), 'pass')
        v[f'gate_agreed_s{slot}'] = d['why']
        self.check(f'gate_said_pass_s{slot}', d['ok'])
        self.check(f'finished_with_agreement_logged_s{slot}', any(t.startswith('finished with the group') for t in early_texts(io.log(slot))))
        self.require(f'handed_exactly_his_own_s{slot}', self.done[slot] == mine)
        for s in self.voters():
            self.arrivals(s, set(self.done[slot]), self.before[s], v, 'ask_rows', strict=True, settle=True)
        self.check('no_fault_ask_finish', io.faults())

    # stage ask_last (and allow's last): the voters finish as in early_last
    def ask_last(self):
        v = self.values('ask_last')
        if self.S['players'] == 3:
            self.early_partial()
            return self.early_last()
        a = self.slots[0]
        mine = set(self.split[a])
        self.await_arrivals(a, (), v, f's{a}')
        self.traced(a, 'last', 0, lambda: self.hand_in(a, 'complete', mine, v), v)
        self.finished(a, v)

    # stage ask_unanswered
    def ask_unanswered(self):
        """Nobody answers: for ask_wait_s after the first confirm his order is still under way, his rows and cases untouched, the voters' too, and
        nobody completed it for him."""
        v, io, asker = self.values('ask_unanswered'), self.io, self.asker()
        mine, looks = set(self.split[asker]), 0
        end = self.asked_at + self.S['ask_wait_s']
        while True:
            snap = self.read(asker)
            d = dict(finished=decide_not_finished(snap), handed=decide_nothing_handed(snap, mine, self.done[asker]))
            v['look'] = {k: x['why'] for k, x in d.items()}
            self.require(f'no_early_finish_without_agreement_s{asker}_unanswered', d['finished']['ok'])
            self.require(f'nothing_handed_in_s{asker}_unanswered', d['handed']['ok'])
            looks += 1
            if io.clock() >= end:
                break
            io.sleep(5)
        v['looks'], v['seconds_since_the_question'] = looks, round(io.clock() - self.asked_at, 1)
        self.others_unchanged(v, 'unanswered')
        self.not_by_another(asker, v)
        d = decide_early_text(io.log(asker), 'not agreed in time')
        v['timeout_logged'] = d['why']
        self.check(f'timeout_logged_s{asker}', d['ok'])
        v[f'notice_timeout_s{asker}'] = notice_count(io.log(asker)) > self.values('ask_held')['notices_after']   # recorded (see notice_shown)
        io.picture(asker, f'storycases-notice_timeout-s{asker}')

    # stage ask_partial
    def ask_partial(self):
        """His partial delivery passes with the rule on (the gate holds only Complete Order): the existing partial steps; the terminal is reopened
        (he can leave the menu the held-back confirm left)."""
        v, asker = self.values('ask_partial'), self.asker()
        self.traced(asker, 'partial', 1, lambda: self.partial_one(asker, set(self.split[asker]), v, 'ask_partial_rows'), v)
        self.not_by_another(asker, v)

    # stage ask_left
    def ask_left(self):
        """The only voter's game is stopped (the recorded stop, expected): within leave_s the asker has a case of every open unit again."""
        v, io, S, asker = self.values('ask_left'), self.io, self.S, self.asker()
        leaver = self.voters()[0]
        stopped = io.stop(leaver)
        v[f'stopped_s{leaver}'] = stopped
        self.require(f'stopped_s{leaver}', stopped)
        self.stopped.add(leaver)
        open_now = open_units(self.read(asker))
        v['open_units'] = open_now
        self.require('units_left_open', open_now)
        t0, seen = io.clock(), {}

        def look():
            seen.update({u: decide_case_back(self.read(asker), u, self.done[asker]) for u in open_now})
            return all(d['ok'] for d in seen.values())
        back = self.until(look, S['leave_s'], 5.0)
        v['seconds_to_cases'] = round(io.clock() - t0, 1)
        v['judged'] = {f'unit{u}': d['why'] for u, d in seen.items()}
        self.require('cases_back_after_the_lease', back)
        self.check('no_fault_after_leave', io.faults())

    # stage ask_alone
    def ask_alone(self):
        """Alone: the asker picks up what lies away from his terminal and completes; nobody is left to ask, the confirm passes."""
        v, asker = self.values('ask_alone'), self.asker()
        mark = self.confirm_mark(asker)
        self.finish_alone(asker, v, units=open_units(self.read(asker)))
        d = decide_gate_log(self.new_confirms(asker, mark, wait=False), 'pass')
        v[f'gate_alone_s{asker}'] = d['why']
        self.check(f'gate_said_pass_s{asker}', d['ok'])

    # stage all_held
    def all_held(self):
        """Rule all: the asker's early confirm is held back with 'Every case is needed' (logged as held back) and nobody is asked."""
        v, io = self.values('all_held'), self.io
        slot, mine, missing = self.early_held(v, 'all')
        d = decide_early_text(io.log(slot), 'held back', missing)
        v['held_logged'] = d['why']
        self.check(f'held_back_logged_s{slot}', d['ok'])
        self.require(f'no_question_under_all_s{slot}', not any(t.startswith('asked') for t in early_texts(io.log(slot))))
        v[f'notice_shown_s{slot}'] = v['notices_after'] > v['notices_before']   # recorded: a terminal shows no notices, the caption line carries the text (pictures)
        self.others_unchanged(v, 'held')

    # stage all_again
    def all_again(self):
        """Rule all knows no permission: F10 in the other games agrees to nothing, and the asker's next early confirm is held back again."""
        v, io, slot = self.values('all_again'), self.io, self.asker()
        mine = set(self.split[slot])
        for s in self.voters():
            io.pad(s, VOTE)
        io.sleep(SETTLE_S - 4)
        for s in self.voters():
            self.require(f'nothing_to_agree_to_s{s}', not decide_voted(io.log(s))['ok'])
        mark = self.confirm_mark(slot)
        self.held = True
        try:
            self.confirm_again(slot, 'early', mine, v, 'again')
        finally:
            self.held = False
        self.judge_held(slot, mine, mark, v, 'all_again')
        self.others_unchanged(v, 'again')

    # stage all_partial
    def all_partial(self):
        """The partial deliveries pass under rule all: the asker's, and (three players) the middle one's."""
        v, asker = self.values('all_partial'), self.asker()
        self.traced(asker, 'partial', 1, lambda: self.partial_one(asker, set(self.split[asker]), v, f'after_s{asker}'), v)
        for s in self.slots[1:-1]:
            self.traced(s, 'partial', 1, lambda s=s: self.partial_one(s, set(self.split[s]), v, f'after_s{s}'), v)

    # stage all_last
    def all_last(self):
        """Nothing is missing any more: s0 completes with its cases and the arrived ones, then each other from the arrived cases at his terminal."""
        v, a = self.values('all_last'), self.slots[0]
        mine = set(self.split[a])
        self.await_arrivals(a, (), v, f's{a}')
        self.traced(a, 'last', 0, lambda: self.hand_in(a, 'complete', mine, v), v)
        self.finished(a, v)
        for s in self.slots[1:]:
            self.traced(s, 'last', 0, lambda s=s: self.last_player(s, v), v)

    # stage allow_early
    def allow_early(self):
        """Rule allow: the asker's early confirm passes at once, nobody is asked (no EARLYFINISH line anywhere), the voters' rows stay open."""
        v, io = self.values('allow_early'), self.io
        slot, mine = self.asker(), set(self.split[self.asker()])
        self.before = self.read_all()
        self.trace_on(v)
        mark = self.confirm_mark(slot)
        self.terminal(slot, 'early', mine, v)
        snap, ui = self.read(slot), io.ui(slot)
        held = decide_menu(ui)['ok'] and decide_not_finished(snap)['ok']
        v['after_confirm'] = dict(summary(snap), ui=(ui or '')[:120])
        self.require(f'allow_is_never_held_back_s{slot}', not held)
        d = decide_gate_log(self.new_confirms(slot, mark, wait=False), 'pass')
        v[f'gate_allow_s{slot}'] = d['why']
        self.check(f'gate_said_pass_s{slot}', d['ok'])
        self.after_confirm(slot, 'early', v)
        self.finished(slot, v, mine)
        self.require(f'handed_exactly_his_own_s{slot}', self.done[slot] == mine)
        v['early_lines'] = {f's{s}': early_texts(io.log(s)) for s in self.slots}
        self.require('nobody_asked_under_allow', not any(v['early_lines'].values()))
        for s in self.voters():
            self.arrivals(s, set(self.done[slot]), self.before[s], v, 'allow_rows', strict=True, settle=True)

    # -- stage clean
    def clean(self):
        io, v = self.io, self.values('clean')
        if self.stopped:   # a game this scenario ended on purpose is expected gone; the others must run
            self.check('alive', io.alive([s for s in self.slots if s not in self.stopped]))
            self.check('stopped_games_gone', not any(io.alive([s]) for s in self.stopped))
            v['expected_stops'] = sorted(f's{s}' for s in self.stopped)
        else:
            self.check('alive', io.alive())
        self.check('no_crash_records', io.faults())
        errors = {f's{s}': error_lines(io.log(s)) for s in self.slots}
        v['error_lines'] = errors
        v['feature_lines'] = {f's{s}': feature_lines(io.log(s)) for s in self.slots}
        self.check('no_error_lines', not any(errors.values()))

    def stages(self):
        return [(name, getattr(self, name)) for name in scenario_stages(self.S.get('scenario', 'split'), self.S['players'])]


def option_plan():
    """What an option scenario adds to its plan: the server rules (the scenario's own and STORYCASES_RULES), whether the players' own setting is
    on (STORYCASES_OWN), how a friend's hand-in meets a carried duplicate, and what is not known."""
    plan = dict(server_rules=[r for r in scenario_rules(SCENARIO, os.environ.get('STORYCASES_RULES', '')).split(',') if r],
                own_setting=os.environ.get('STORYCASES_OWN', 'on'))
    if SCENARIO in DUPLICATE_RULE:
        plan['duplicate_rule'] = DUPLICATE_RULE[SCENARIO]
    if SCENARIO in TOGETHER_STAGES:
        plan['unverified'] = ('the info texts are read as NOTICE lines only; where the cases of a left player come back (the stage picks them up where they lie); the porters start 1.2 km '
                              'away (the waystation %s), the terminal player is s%d' % (' '.join(WAYSTATION), 0 if SCENARIO == 'together_leave' else 1))
    if SCENARIO in EARLY_STAGES:
        plan['unverified'] = ('the proposal reaches a voter within STORYCASES_ASK_SHOW_S (the log line of his F10 is the proof; the HUD line is only a picture); the three ENTER holds of CONFIRM '
                              'are one gesture with one verdict line; a held-back confirm leaves the terminal menu (layers x/0) for the next confirm; every game logs the gate with '
                              '`puppet.handin trace on`. Server rule: story_early_finish=%s. Command: dskit smoke storycases TAG --scenario %s%s'
                              % (EARLY_RULE[SCENARIO], SCENARIO, '' if SCENARIO == 'ask_timeout' else ' [--players 3]'))
        waits = settings(os.environ, PLAYERS, BASELINE, SCENARIO)
        plan['waits'] = {k: waits[k] for k in ('ask_wait_s', 'ask_show_s', 'verdict_s', 'leave_s')}
    if SCENARIO == 'rulechange':
        plan['rule_changes'] = 'story_cases off -> on -> off by the owner call POST owner/policy (server --owner)'
    if SCENARIO == 'take':
        plan['unverified'] = 'the pad steps that take order 5 (TAKE_ORDER_PAD) and the terminal stance %s' % ' '.join(TAKE_STANCE)
    return plan


def read_options():
    """--players, --baseline and --scenario are taken out of the command line before feature_smoke.entry() parses it (it knows nothing of them)."""
    try:
        players, rest = take_players(sys.argv[1:])
        baseline, rest = take_baseline(rest)
        scenario, rest = take_scenario(rest)
        order, rest = take_order(rest)
        use_order(order)
        settings(os.environ, players, baseline, scenario)   # (the rules in STORYCASES_RULES are checked too)
        sys.argv[1:] = rest
    except ValueError as error:
        raise SystemExit(f'storycases: {error}')
    return players, baseline, scenario


PLAYERS, BASELINE, SCENARIO = read_options()
from feature_smoke import entry
entry('storycases', __doc__, __file__, lambda: dict(players=PLAYERS, split={f's{s}': list(u) for s, u in split_units(PLAYERS, BASELINE, SCENARIO).items()},
                                                    stages=list(scenario_stages(SCENARIO, PLAYERS)), baseline=' '.join(baseline_args(BASELINE, scenario=SCENARIO)), scenario=BASELINE,
                                                    **({} if SCENARIO == 'split' else dict(story_scenario=SCENARIO)),
                                                    **({} if SCENARIO not in OPTION_STAGES and SCENARIO not in TOGETHER_STAGES and SCENARIO not in EARLY_STAGES else option_plan()),
                                                    **({} if ORDER_NO == 1 else dict(story_order=ORDER_NO, mission=ORDER, units=len(UNITS),
                                                                                    stance=ORDER_TABLE[ORDER_NO]['stance'] or 'searched around %s' % ' '.join(ORDER_TABLE[ORDER_NO]['goal'])))))
import atexit
import shutil
import subprocess
import time
import traceback
from pathlib import Path
from group_live import Live, PY, in_world, shown_pattern, until
S = settings(os.environ, PLAYERS, BASELINE, SCENARIO)   # (the order was selected by read_options)
live = Live('storycases', sys.argv[1], 48020, slots=tuple(range(PLAYERS)))
if SCENARIO in OPTION_STAGES and live.warm:
    raise SystemExit(f'storycases: --scenario {SCENARIO} sets its own server rules: run it cold, not on a warm session')
if SCENARIO in TOGETHER_STAGES and live.warm:
    raise SystemExit(f'storycases: --scenario {SCENARIO} sets its own server rule and ends a copy: run it cold, not on a warm session')
if SCENARIO in EARLY_STAGES and live.warm:
    raise SystemExit(f'storycases: --scenario {SCENARIO} sets its own server rule' + (' and ends a copy' if SCENARIO == 'ask_timeout' else '') + ': run it cold, not on a warm session')
if SCENARIO == 'idle' and live.warm:
    raise SystemExit('storycases: --scenario idle ends s2\'s game, which a smoke never does to a warm session: run it cold (dskit trio deploy TAG first)')
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
report['mode'] = f'players{PLAYERS}-{BASELINE}' + ('' if SCENARIO == 'split' else f'-{SCENARIO}') + ('' if ORDER_NO == 1 else f'-order{ORDER_NO}')
report['settings'] = dict(S)


def configure(c, slot):
    c.update(group_orders=True)
    if os.environ.get('STORYCASES_OWN', 'on') == 'on':   # off: the host's rule alone switches it on (STORYCASES_RULES=story_cases=on)
        c.update(share_story_cases=True)


class LiveIO:
    """The scenario's io on the real pair: the mod's pad and command files through ds.py, missions.py natively."""
    clock, sleep = staticmethod(time.monotonic), staticmethod(time.sleep)

    def shown(self):
        return all(re.search(shown_pattern(len(live.slots)), live.log(s)) for s in live.slots)

    def pad(self, slot, lines, timeout=60):
        return live.pad_done(slot, lines, timeout)

    def cmd(self, slot, *words):
        ds(slot, 'cmd', *map(str, words))

    def ui(self, slot):
        return live.ui(slot)

    def wait_state(self, slot, predicate, timeout):
        return live.wait_ui(slot, predicate, timeout)

    def wait_layers(self, slot, want, timeout):
        return live.wait_ui(slot, lambda s: layer_count(s) == want, timeout)

    def snapshot(self, slot):
        """missions.py on the game's pid (all orders; the unit rows of orders 10 and 20 always)."""
        win = subprocess.run(['wslpath', '-w', str(live.tools / 'missions.py')], capture_output=True, text=True).stdout.strip()
        done = subprocess.run(PY + [win, str(runtime.run(slot)['pid']), 'all', 'units=%x,%x' % (ORDER, NEXT)], capture_output=True, text=True,
                              errors='replace', timeout=90, cwd='/mnt/c')
        return done.stdout

    def settle_world(self, slot, tries=6):
        """Out of whatever is open (a terminal list, a menu) and back to play: Esc for a menu, a wait for a cutscene or load."""
        for _ in range(tries):
            state = live.ui(slot)
            if not state or state.startswith('UI state: unknown') or in_world(state):
                break
            if ('Cutscene' in state and 'TerminalOperation' not in state) or 'Loading' in state or state.startswith(('UI state: cutscene', 'UI state: loading')):
                time.sleep(2)
            else:
                live.pad_done(slot, ['tap ESC', 'wait 1200'], timeout=15)
        time.sleep(1.5)

    def alive(self, slots=None):
        return live.alive(slots)

    def stop(self, slot):
        """An expected end of one copy: the runtime's recorded stop (ds.py stop on this launch's run file, never a name-based kill).
        The standard ending stops it again ('already exited') and reads its crash record like any other copy's."""
        ok = runtime.stop(slot, runtime.active[slot])
        report.setdefault('expected_stops', []).append(f's{slot}')
        runtime.ending[f'expected_stop_s{slot}'] = 'stopped on purpose by the idle scenario' if ok else 'the recorded stop failed: ' + runtime.ending.get(f'stop_s{slot}_{runtime.active[slot]}', '')
        return ok

    def set_rule(self, key, value):
        """The owner's call to the running server (as dashboard_smoke makes it): the mod reads the policy every 10 s."""
        owner('POST', 'owner/policy', {'set': [f'{key}={value}']})

    def faults(self):
        launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
        return all(runtime.no_faults(s, launches) for s in live.slots)

    def log(self, slot):
        return live.since(slot)

    def picture(self, slot, name):
        try:
            ds(slot, 'shot', name)   # for the record: never judged
        except RuntimeError:
            pass

    def skip(self, name, why):
        live.skip(name, why)


OWNER_DIR = Path(live.run.with_name(live.run.name + '-owner'))   # the owner's secret key of a rulechange run, removed at the end


def owner(method, call, body=None):
    args = [str(live.mod / 'world/build/openstrand-server.exe'), 'call', '--key', 'owner.key', '--port', str(live.port), '--prefix', live.key, method, call]
    if body is not None:
        args.append(json.dumps(body))
    done = subprocess.run(args, cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if done.returncode:
        raise RuntimeError(f'owner {call}: exit {done.returncode}: ' + (done.stdout + done.stderr)[-300:])
    return json.loads(done.stdout)


def owner_args():
    """rulechange: a key pair for this run; the server is started with the public key as its owner (`--owner`)."""
    OWNER_DIR.mkdir(parents=True, exist_ok=True)
    atexit.register(shutil.rmtree, OWNER_DIR, True)   # removed at exit, interrupted or not
    made = subprocess.run([str(live.mod / 'world/build/openstrand-server.exe'), 'keygen', '--out', 'owner.key'], cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if made.returncode or not re.fullmatch(r'[0-9a-f]{64}', made.stdout.strip()):
        raise RuntimeError('keygen: ' + (made.stderr or made.stdout)[-200:])
    return ('--owner', made.stdout.strip())


scenario = Scenario(LiveIO(), check, live.require, report, S)
try:
    live.setup(configure, rule_args(S['rules'] if SCENARIO in OPTION_STAGES or SCENARIO in TOGETHER_STAGES or SCENARIO in EARLY_STAGES else os.environ.get('STORYCASES_RULES', '')) + (owner_args() if SCENARIO == 'rulechange' else ()),
               baseline=baseline_args(BASELINE, scenario=SCENARIO))
    live.run_stages(scenario.stages())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['feature_lines'] = {f's{s}': feature_lines(live.since(s)) for s in live.slots}
    except Exception:
        pass
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
