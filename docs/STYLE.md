# Documentation style

The standard every document in this repository follows, and where documents live. For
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
- What was verified, how, and the result go to [VERIFICATION.md](VERIFICATION.md) (older and per-area records are in
  [verification/](verification/)), in the section of the feature,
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

The layout of stage 2 is in place:

```text
README.md                What OpenStrand is, quick start, feature overview, links
STATUS.md                One row per feature: status, verified-live date, link (generated from docs/status/)
CHANGELOG.md             User-visible changes per release, newest first
AGENTS.md                Rules for contributors and coding agents
docs/
  STYLE.md               This standard
  GLOSSARY.md            Terms
  ROADMAP.md             Direction and plans
  TASKS.md               Open work per feature for contributors and testers (generated from docs/status/)
  VERIFICATION.md        Dated evidence for every status
  status/                The feature, entity and story data and their grids
  verification/          Dated evidence by area
  players/               Players and testers
  hosting/               Server hosts
  contributing/          Contributors
  reference/             Engineering reference; features/ has one document per feature
  design/                Design documents
  releases/              Release notes per version
mod/game_offsets.md      Game research (stays in place: source comments cite it and its section titles)
<folder>/README.md       Short: what the folder holds, build and test commands, links into docs/
```

- The old files in `docs/` that say "moved" stay as pointers for source comments and links.
- Source comments cite documents and section titles. When a section moves, update those comments in the same change,
  or leave a one-line pointer at the old place.
- Program, file and configuration names change in documents only when they change in the code.
