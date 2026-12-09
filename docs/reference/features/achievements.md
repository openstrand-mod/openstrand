# Steam achievements and stats

For players and testers. Steam achievements and stats work in co-op as they do in the unmodded game. The mod holds them back only while a test tool is in use. Configuration key: `achievement_guard` (on by default; [configuration.md](../configuration.md)). Status: [STATUS.md](../../../STATUS.md).

## The rule

| Situation | Achievements and stats |
|---|---|
| Ordinary play, including story co-op and servers | Unlock and count as normal. |
| A test copy (lab build or scripted input) | Held back for the whole session. |
| Test mode, the debug panel or menu open, a Strandbox draft shown | Held back while it is in use. |
| After a Strandbox, job or lab-command spawn, a lab command, a debug action, or god mode | Held back for the rest of the session. |

A held-back call is reported to the game as done and never reaches Steam. The mod log has an `ACHIEVEMENTS ...` line for the first call of each name, saying whether it was held back or passed and why, and a periodic count line.

## How it works

`achievements.h` holds the rule (`Guard`, `apply`) and the hook (`Hook`). The hook patches five slots of the game's `ISteamUserStats012` vtable (SetAchievement, SetStat int and float, IndicateAchievementProgress, StoreStats) through the code-patch table, and puts them back on shutdown. Method slots and the pinned bytes are in `achievements.cpp`. The status document has an `achievements` entry (on, blocked, why, held, tainted, hook). Tests: `make -C mod achievements-test` (9 mutants) and `make -C mod pytest-achievements_group`.

## Live

2026-12-10: in a test copy the log says `ACHIEVEMENTS guard ON: ISteamUserStats012 vtable 0x7ff9c30c8ad8, 5 slots (SetAchievement, SetStat int/float,
IndicateAchievementProgress, StoreStats)` in every game. It was not run against the real Steam client.

## Credit

The idea and the vtable hook follow [Stranded Together](https://github.com/TrollTaylor/stranded-together) (TrollTaylor, commit 937adbe).
