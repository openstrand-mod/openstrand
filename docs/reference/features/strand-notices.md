# Strand notices

What the game is told about a player's builds on the server. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. The server side: [What the game is
told](../server-api.md#notice-token-and-mod-endpoints). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `strand_notices` (off by default).

The rule behind it: no surprises. A game builds in its own world whatever the server does, uploads the structure and
is answered as always; whether the server shares it is the server's policy and the player's choices
([Server policy](../../hosting/server-rules.md)). With `"strand_notices": true`, `"strand_token": "..."` and `online_server`,
the game's info log says so, naming the server by its display name ("this server" without one):

| What became of an upload | The line |
|---|---|
| held: members only | "Your ladder is not shared on North: only members' builds are shared here." |
| held: nobody's are shared | "Your ladder is not shared on North: no builds are shared here." |
| held: his limit | "Your ladder is not shared on North: you have reached the limit of shared builds here." |
| kept: his choice (`offer_builds` no) | "Your ladder is kept for you on North (your choice)." |
| kept: the owner's review said no | "Your ladder is kept for you on North: the owner did not accept it." |
| kept: the server takes no offers | "Your ladder is kept for you on North: builds are not shared here." |
| waits for the owner | "Your ladder is waiting for the owner's review on North." |
| waits for his answer (`ask`) | "Your ladder is waiting for your answer on North: offer it in the launcher." |
| later shared (made a member, accepted, offered) | "Your ladder is now shared on North." |

Once per object and state; nothing for what is shared at once, for a withdrawal (a remnant), for his own no in the
launcher, or for what he had on the server before the game started. Several of one kind of news in one read are one
line ("3 of your builds are not shared on North: ..."). The lines go through the notices' queue: shown only in the
world, 2.5 s apart, at most four waiting (`notice.h`). They need no partner and turn on no partner notice.

How the mod learns it: it cannot see the game's own upload, so a thread of its own (never the game's) asks the server
every 5 s, `GET [/PREFIX]/coop/notices?since=VERSION` with the header `X-Coop-Token: TOKEN`, at the address and
prefix of `online_server` ([What the game is told](../server-api.md#notice-token-and-mod-endpoints)). The first answer lists all of the player's
objects there and is taken as what was there before; after that the server lists only what changed since the version
of the last answer, or everything again after it started again, and the mod compares with what it knows
(`strand_notices.h`, `Tracker`). A read that fails is tried again after 10, 20, then every 30 s; a token the server
refuses (403) ends the reads until the game is started again from the launcher. Log lines start with `STRAND`;
`mod_status` has `"strand": {on, reads, answers, failures, told, known, refused, pending, offer_old}`. Each answer also
says what applies to the player's older strand (`offer_old`, yes or no); `offer_strand` acts on it ("Offering your
existing strand"). With `offer_strand` and without `strand_notices` the same reads are made for that word only, and
none of their lines is told.

Why a token: the game signs in with its own HTTP calls and the mod holds no key (under identity keys only the
launcher has one). The launcher takes a notice token for the player just before the game starts (any identity: on a
server that takes keys by a signed call) and writes it into `mod.json` (`launcher/README.md`); the token reads
that player's own objects built on that server and nothing else (no sign-in, no session, no API call, no relay). It
travels in a header, never in the address (which the server's `--trace` writes), and plain HTTP like the rest: use a
LAN or a VPN. Why opt-in in the mod and on in the launcher: a hand-written config does only what it says, as for
every feature; the launcher's player has just seen the server's rules, and a build of his that is not shared should
not be a surprise later.

Config: `strand_notices` needs `online_server` of the form `http://ADDRESS:PORT[/PREFIX][/k/NAME|/t/TICKET]/auth/ds`
and `strand_token` (1 to 32 letters and digits); `strand_token` without `strand_notices` or `offer_strand` is refused
(mutant CONFIG_STRAND).

Tests: `strand_notices_test.cpp` (the answer read strictly; every line above and their length; what is told from a
run of answers: nothing first, once per object and state, nothing for shared, remnant or his own no, one line per
kind of news, "now shared"; when to read again; the reads on their thread against a scripted server, from each
version, stopping on a refusal; the server's word on the older strand, read strictly, kept while the server is away and
gone with a refused token or an answer that does not say it; one HTTP read over loopback), mutants PARSE, FIRST, ONCE,
SHARED, CHOICE, GROUP, SINCE, STOP, BACKOFF, OLD_PARSE, OLD_REFUSED (`test_game_thread_mutants.py strand`). `test_strand_notices.py` runs the real mod in the fake
world (`build/fake.so`, its info log recorded and shown in `mod_status` as `notices_shown`) in a group config
against the built `openstrand-server` named North with members' builds only, the test uploading as the player's game: nothing
for what was there before; a held ladder and a held cairn told once each in the words above; nothing for another
player's upload; after the owner made him a member and accepted the ladder with the server stopped and started again,
"Your ladder is now shared on North." and nothing again for the cairn; nothing for an upload shared at once; and
without `strand_notices` no line and no read of the server; with `offer_strand` alone, the server's yes and then the
player's no (changed through the launcher's API) read, and no line about a held ladder. Four mutant builds must fail
it: `fake-strand-once.so` (told again whenever listed), `fake-strand-partner.so` (lines only beside the partner's
notices), `fake-strand-off.so` (a game reads the server without `strand_notices`), `fake-offer-lines.so` (the lines of
`offer_strand`'s reads told). Not run with a game: the info log is the one
the partner notices use live; whether the game's upload and the server's answer come before the next read (5 s) is
as designed, not measured.
