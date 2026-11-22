# Session notices

Lines the mod adds to the game's info log about the session. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `notices` (off by default).

With `"notices": true` (game provider and `game_thread`) the game's own info log, the message feed at the side of the
screen, tells the player what happens to the session (`notice.h`): "<name> joined your session." when the partner
connects and is in the world (a partner whose game is still loading is announced when it has loaded; it waits up
to 3 s for his name, else "Your partner"), "<name> left the session." when the link ends, and
once, after a minute in the world with nobody there since the mod started, "No partner yet. If this lasts, check the
firewall on both PCs." When the partner has been in a cutscene or private room for 2 s
(where his body is hidden) it says "<name> is away (cutscene or private room)." and "<name> is back." when he returns.
With `partner_likes`, a like he sends shows "<name> sent you a like." with the game's like icon. Nothing is shown outside the world (title, loading, game events);
what happened meanwhile is told afterwards, in order, 2.5 s apart; at most four notices wait, and one the HUD does
not take for 30 s is dropped. The name is cleaned like the name tag's.

The mod adds a finished text to the info-log queue with the game's own add function (0x3084d10), under the lock
the game takes, stamped with the UI clock, looking like the game's plain messages; it uses no table item and saves
nothing. The HUD object is found through the UI owner global and checked by its vtable on every call
(`game_offsets.md`, "Info log"). Log lines start with `NOTICE`. `puppet.ride` "notice" shows one test line without
the config. In group play (no `peer`) nobody is expected, so "No partner yet" is never said. Tests: `notice_test.cpp` (mutants BOUND, GROUP_ALONE, LEFT, ALONE_ONCE, NAME_WAIT, WORLD, GAP, AWAY_SETTLE, BACK_PAIRED, LIKE_ICON, JOIN_HOLD). The launcher's play
setup turns it on.
