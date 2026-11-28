# Documentation style

The standard every document in this repository follows, and the plan for reorganising the existing documents. For
contributors and for anyone writing or reviewing documentation. [README.md](../README.md),
[STATUS.md](../STATUS.md), [ROADMAP.md](ROADMAP.md), [GLOSSARY.md](GLOSSARY.md) and
[players/testers.md](players/testers.md) are written to it and serve as examples.

- [Core rule: no filler](#core-rule-no-filler)
- [Audiences](#audiences)
- [Structure](#structure)
- [Language](#language)
- [Status and dates](#status-and-dates)
- [Evidence](#evidence)
- [Tables](#tables)
- [Names and terms](#names-and-terms)
- [Formatting](#formatting)
- [Checklist](#checklist)
- [Information architecture (stage 2)](#information-architecture-stage-2)

## Core rule: no filler

Documents for players, testers and server hosts state facts and instructions, and nothing else.

- No marketing tone, no welcome or thank-you paragraphs, no closing summaries.
- No repetition across sections or documents: state a fact once and link to it.
- No chains of caveats. State the limit once, in the place it applies.
- Short sentences. The shortest form that is complete and accurate.
- Use a table or a list where it is clearer than prose.

Engineering reference documents keep their full detail, because precision matters more than brevity there, but
follow the same rule: no filler, no narrative of how a result was reached.

## Audiences

Every document is written for one of four audiences, and says which in its first paragraph.

| Audience | Needs | Examples |
|---|---|---|
| Players | What it does, how to install and use it, what to do when it fails | README, players guides |
| Server hosts | How to run, configure and administer a server | hosting guides, deploy/vps |
| Contributors | How to build, test and change the code; project rules | AGENTS.md, building and testing guides |
| Engineering reference | Exact formats, protocols, configuration keys, game research | core/CORE.md, mod/game_offsets.md, reference docs |

A document that serves two audiences is split, or puts the player-facing part first and links to the rest.

## Structure

- The title names the subject. The first paragraph says what the document is and who it is for, in one or two
  sentences.
- A document longer than about three screens has a contents list after the first paragraph.
- Order sections by what the reader needs first: what it is, how to use it, limits, then details.
- One subject per section. A section heading is a noun phrase ("Hosting a server"), not a question or a status.
- Status and run history do not go in headings. Not: "## Gestures (built 2026-11-20, not run in a game)". Put status
  in [STATUS.md](../STATUS.md) and history in [VERIFICATION.md](VERIFICATION.md).

## Language

- Plain, precise English in the present tense: "The server keeps the objects 20 m apart."
- Describe what the software does now. Describe plans only in [ROADMAP.md](ROADMAP.md) or a section headed as a plan.
- Active voice; name the actor (the mod, the server, the launcher, the player).
- State uncertainty once and exactly: "Unknown: whether the game shows the label." Do not hedge every sentence.
- Numbers with units: 20 m, 5 s, 49100/UDP.
- No internal or lab vocabulary: no run labels (such as `gn123` or `b177`), session or worker names, lab paths, slot
  numbers, or names of private tools. Write "a live run with two copies on one PC", not the label of the run.
- No personal or workstation details: no user names, home paths, account ids or private addresses.
- UI labels in bold, exactly as shown (**Join group**). Keys in bold (**F2**). Code, files, keys of configuration and
  commands in backticks (`mod.json`, `group_cargo`, `make test`).

## Status and dates

Use only these status terms, with these meanings:

| Status | Meaning |
|---|---|
| Supported | Verified in the real game and part of the normal setup (on in the launcher or set by the server's rules). |
| Experimental | Verified in the real game at least once, but opt-in, off by default or only partly verified. |
| In development | Built and tested without the game; not yet verified in the real game. |
| Planned | Designed or researched; not built. |

- Dates are ISO 8601: 2026-11-23. Never "tonight", "yesterday" or "the same day" without a date nearby.
- A status claim names its date in STATUS.md (**Verified live**), not in the prose of feature documents.
- Write "unknown" for anything not checked. Never infer a result.

## Evidence

Evidence is kept, but not in the reader's way.

- Feature documents describe what the feature does, how to use it, its limits and its design.
- What was verified, how, and the result go to [VERIFICATION.md](VERIFICATION.md), in the section of the feature,
  as a dated paragraph (format in that file).
- STATUS.md has one row per feature: status, date of the latest live check, a link to the record. It is generated:
  change the feature's entry in [status/features.toml](status/README.md) and run `make status`.
- Release notes say what changed for players in that release, not how it was tested.

## Tables

- Keep tables narrow: at most four or five short columns, one line per cell.
- A table summarises; detail goes in a linked section. A cell longer than one sentence belongs in prose.
- First column: the thing (feature, key, file). Last column, where useful: a link.

## Names and terms

Use the terms in [GLOSSARY.md](GLOSSARY.md). Add a term there before using a new one in more than one document.

| Use | For |
|---|---|
| OpenStrand | the project, the mod and its programs |
| OpenStrand server | the server program (`openstrand-server`) |
| OpenStrand link | linked servers |
| convoy | players playing together; the co-op mode of a job |
| job, story job, community job, job board, dry run | pieces of play started at will |
| Strandbox | the in-game job editor |
| race, hostile mode | the competitive job mode; the PvP mode |
| line, trap | a recorded route; enemies a job spawns |

- Where a document names a program, file or configuration key, use its real name (`openstrand-server`,
  `OpenStrand-Setup.exe`, `openstrand.exe`), with the product name the first time it appears. The earlier names
  (Death Stranding Co-op, `coop-world`, `DeathStrandingCoop`) appear only in historical records and where the software
  still reads them; internal names kept for compatibility are listed in
  [reference/configuration.md](reference/configuration.md#names-kept-from-the-earlier-project-name).
- The game is "DEATH STRANDING DIRECTOR'S CUT" (PC). Never imply affiliation with its developer or publisher. Every
  document that introduces the project keeps the statement that the repository contains no game files.

## Formatting

- GitHub Markdown. Wrap prose at about 120 characters.
- No emoji in headings, tables or reference documents. Player documents use none either. Exception: the generated
  grids under [status/](status/README.md) mark each cell's state with the symbols of their legend.
- Relative links between documents. Every link must resolve; check with the link check in [Checklist](#checklist).
- Code blocks have a language (`sh`, `json`, `powershell`).
- Configuration keys are introduced with their default: "`group_cargo` (off by default; the launcher turns it on)".

## Checklist

Before committing a document:

- [ ] The first paragraph says what it is and who it is for.
- [ ] No filler, no repetition, no run labels or private details.
- [ ] Status terms and ISO dates as above; evidence in VERIFICATION.md, not in the text.
- [ ] Terms from the glossary.
- [ ] Links resolve:

```sh
python3 - <<'EOF'
import os, re, sys, subprocess
bad = 0
files = subprocess.run(['git', 'ls-files', '*.md'], capture_output=True, text=True).stdout.split()
def anchors(path):
    text = open(path, encoding='utf-8').read()
    ids = set(re.findall(r'<a id="([^"]+)"', text))
    for h in re.findall(r'(?m)^#{1,6} (.+)$', text):
        ids.add(re.sub(r'[^\w\- ]', '', h.strip().lower()).replace(' ', '-'))
    return ids
for f in files:
    text = re.sub(r'(?s)```.*?```|`[^`\n]*`', '', open(f, encoding='utf-8').read())  # code is not a link
    for target in re.findall(r'\]\(([^)\s]+)\)', text):
        if re.match(r'[a-z]+:', target):
            continue
        path, _, frag = target.partition('#')
        dest = os.path.normpath(os.path.join(os.path.dirname(f), path)) if path else f
        if not os.path.exists(dest) or (frag and dest.endswith('.md') and frag not in anchors(dest)):
            print(f'{f}: {target}'); bad += 1
sys.exit(1 if bad else 0)
EOF
```

## Information architecture (stage 2)

Stage 1 (2026-11-23) set this standard and rewrote README.md, STATUS.md, ROADMAP.md, GLOSSARY.md and TESTERS.md, and
moved the run history from STATUS.md to VERIFICATION.md. Stage 2 moves the remaining documents into the layout below.

### Target layout

```text
README.md                What OpenStrand is, quick start, feature overview, links
STATUS.md                One row per feature: status, verified-live date, link (generated from docs/status/)
CHANGELOG.md             User-visible changes per release, newest first
AGENTS.md                Rules for contributors and coding agents
docs/
  STYLE.md               This standard
  GLOSSARY.md            Terms
  ROADMAP.md             Direction and plans, including jobs, Strandbox, traps, hostile mode, OpenStrand link
  TASKS.md               Open work per feature for contributors and testers (generated from docs/status/)
  status/                The feature, entity and story data; the Strandbox entity grid and the story grid
  VERIFICATION.md        Dated evidence for every status
  players/               Players and testers
    install.md           Install, update, uninstall, Setup verbs
    playing-together.md  What you can do with other players, key by key
    test-saves.md
    test-mode.md
    route-challenges.md
    collections.md
    jobs.md              When jobs are built: the job board, convoys, races
    troubleshooting.md   Known issues, bug reports, diagnostics, other programs in the game
    privacy.md
    testers.md           Testing OpenStrand
  hosting/               Server hosts
    group-server.md      Hosting from the launcher
    rented-server.md     A Linux server
    server-rules.md      Presets, settings, review, limits, player keys
    openstrand-link.md   Linking servers
    administration.md    Owner window, dashboard, statistics, logs
  contributing/          Contributors
    building.md
    testing.md           Game-free suites, mutants, live testing rules
    architecture.md      How core, mod, proxy, launcher and server fit together
  reference/             Engineering reference
    configuration.md     Every mod.json key, its default and its feature
    proxy.md             The player and lab proxy
    wire-protocol.md     Core protocol and relay envelope
    server-api.md        The server's HTTP calls and relay messages
    launcher.md
    installer.md
    release.md
    formats.md           DSR1, DST1, DSK1, DSJ1 and invite formats
    debug-menu.md
    fast-timers.md
    voice.md
    features/            One design document per feature: mod side and server side together
  releases/              Release notes per version
mod/game_offsets.md      Game research (stays in place; see below)
<folder>/README.md       Short: what the folder holds, build and test commands, links into docs/reference
```

### Per-file mapping

Each item: the existing document, then where it goes.

- README.md "Keys in the game", "Install, update and uninstall", "Test saves", "Known issues", "Reporting a bug",
  "Privacy" -> `docs/players/*` (README keeps a short quick start and links)
- README.md "Hosting a server", "Building from source" -> `docs/hosting/group-server.md`,
  `docs/contributing/building.md`
- docs/TESTERS.md -> `docs/players/testers.md`
- docs/RELEASE-NOTES-v*.md -> `docs/releases/v*.md`; a summary line per release in CHANGELOG.md
- docs/ROUTES.md -> player part to `docs/players/route-challenges.md`; DSR1/DST1 to `docs/reference/formats.md`; server
  part to `docs/reference/features/route-challenges.md`
- docs/COLLECTIONS.md -> player part to `docs/players/collections.md`; DSK1 to `docs/reference/formats.md`; "Live"
  section to VERIFICATION.md
- docs/debug-menu.md -> `docs/reference/debug-menu.md`; its "Tests" results to VERIFICATION.md
- docs/FAST-TIMERS.md -> `docs/reference/fast-timers.md`
- Jobs design (on the jobs branch) -> `docs/reference/features/jobs.md`; player part to `docs/players/jobs.md`
- mod/README.md: opening (Design A skeleton), "Config, paths and identity" -> `docs/contributing/architecture.md`;
  `docs/reference/configuration.md`
- mod/README.md: "Hot reload", "Reproduce in the sandbox", "Ordered Windows verifier commands", "Live test commands",
  `coop-swarm`, `coop-partner`, "Many bodies" -> `docs/contributing/testing.md`
- mod/README.md: "Pose exchange", "Timing design", "Read-only live discovery", "Puppet call-point research",
  "Experimental game-thread dispatch", "Read-only actor resource discovery", "Still unknown" ->
  `docs/reference/features/presence.md`; dated results to VERIFICATION.md
- mod/README.md: each group-play feature section ("Test mode" to "Photo mode with others") -> one file each in
  `docs/reference/features/`, merged with the matching world/README.md section; player use to
  `docs/players/playing-together.md`; status words in headings dropped, live results to VERIFICATION.md
- mod/README.md: two-player sections ("Shared MULEs, BTs, orders and roads", "Delivery rewards", "Story within a
  session", `partner_*` sections, "Session progress and join-at-host", "Shared time, rain and environment") ->
  `docs/reference/features/two-player-link.md` (legacy)
- mod/README.md: "A private online server" -> `docs/reference/features/strand-server-client.md`
- world/README.md: "Run" -> `docs/hosting/group-server.md` and `docs/hosting/rented-server.md`
- world/README.md: "What it speaks", "The relay" -> `docs/reference/server-api.md`
- world/README.md: "Server policy", "Identity", "Which objects a game is handed" -> `docs/hosting/server-rules.md` (what
  a host sets); exact behaviour to `docs/reference/server-api.md`
- world/README.md: "Linked servers" -> `docs/hosting/openstrand-link.md`; protocol to `docs/reference/server-api.md`
- world/README.md: "Session diagnostics", "Player statistics", "Rankings", "Live web dashboard" ->
  `docs/hosting/administration.md`
- world/README.md: feature sections (roads, lost and wasted cargo, footpaths, contracts, ziplines, voice, travel,
  colours) -> the matching `docs/reference/features/*.md`
- world/README.md: "Tests", "Not done" -> `docs/contributing/testing.md`; open items to ROADMAP.md or VERIFICATION.md
  "Open checks"
- mod/game_offsets.md -> stays in place (about 240 source comments cite it and its section titles). Add a contents list
  and a one-line summary per section; move dated live-run narratives to VERIFICATION.md; keep addresses, layouts and
  method
- core/CORE.md -> `docs/reference/wire-protocol.md`; "Tests, mutants and next live steps" to
  `docs/contributing/testing.md`
- launcher/README.md: "Play", "A group on one server", "Challenges", "Diagnostics for a bug report", "Setup", "Steam and
  data" -> player steps to `docs/players/*`; implementation to `docs/reference/launcher.md`
- launcher/README.md: "Shared world", "Game-free checks", "LIVE CHECK", "Remaining standard work", "Session diagnostics"
  -> `docs/reference/launcher.md`; live results to VERIFICATION.md; open work to ROADMAP.md
- launcher/VOICE.md -> `docs/reference/voice.md`; "Verification and live acceptance" to VERIFICATION.md
- redirect/README.md -> `docs/reference/proxy.md`; "Live evidence (Steam build 13300582)" to VERIFICATION.md; "Known
  gaps" to STATUS.md known gaps
- install/README.md -> `docs/reference/installer.md`; "Release" to `docs/reference/release.md`; player steps to
  `docs/players/install.md`
- dist/README.md -> `docs/reference/installer.md` (diagnostics exporter section)
- tools/README.md -> `docs/reference/release.md` and `docs/players/troubleshooting.md` (reading diagnostics)
- common/README.md -> `docs/reference/proxy.md` ("Logs")
- deploy/vps/README.md -> `docs/hosting/rented-server.md`; "Safety review" stays with it; "Not verified" to
  VERIFICATION.md
- vendor/*/README.md, launcher/vendor/README.md -> stay (third-party notices)
- AGENTS.md -> stays; contributor rules in `docs/contributing/` link to it

### Rules for stage 2

- Move, do not rewrite facts. Every statement keeps its meaning; run history goes to VERIFICATION.md.
- Source comments cite documents and section titles. When a section moves, update those comments in the same change,
  or leave a one-line pointer at the old place.
- Folder READMEs stay, reduced to what the folder holds, how to build and test it, and links.
- Program, file and configuration names change in documents only when they change in the code.
