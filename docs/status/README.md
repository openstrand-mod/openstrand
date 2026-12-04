# Status data

The single source of truth for the state of OpenStrand's features, and the schemas of its files. For contributors
and maintainers. [`tools/status.py`](../../tools/status.py) validates these files and renders
[STATUS.md](../../STATUS.md), [docs/TASKS.md](../TASKS.md), [entities.md](entities.md) and [story.md](story.md) from
them; never edit those four by hand.

- [Files](#files)
- [Commands](#commands)
- [features.toml](#featurestoml)
- [entities.toml](#entitiestoml)
- [story.toml](#storytoml)
- [The TOML subset](#the-toml-subset)

## Files

| File | Renders | Holds |
|---|---|---|
| `features.toml` | STATUS.md, docs/TASKS.md | Every feature: part, area, status, group, last live check, record, next step, task, test |
| `entities.toml` | `entities.md` | The Strandbox entity grid: what Strandbox can do with each kind of thing |
| `story.toml` | `story.md` | The story grid: each piece of the story in the shared and side-by-side variants |
| `STATUS.head.md.in`, `STATUS.tail.md.in` | STATUS.md | The prose before the tables (target, status terms, parts) and after them (known gaps) |
| `TASKS.head.md.in` | docs/TASKS.md | How to take a task; `@CONTRIBUTING@` becomes a link once CONTRIBUTING.md exists |
| `entities.head.md.in`, `story.head.md.in` | the grids | The first paragraphs |

The templates are Markdown written as it appears in the output, so their links are relative to the generated file.
They end in `.in` so that the docs link check of [STYLE.md](../STYLE.md#checklist) skips them; `tools/status.py`
checks every link of the generated files instead.

## Commands

```sh
make status          # validate, then write the generated files (python3 tools/status.py)
make status-check    # validate, and fail if a generated file is out of date (part of make test and CI)
python3 -B tools/test_status.py   # the tool's own tests, with broken data that must fail
```

A change to a feature's state is one edit in `features.toml` and `make status`; commit the data and the generated
files together. A new live check also adds its dated paragraph to [VERIFICATION.md](../VERIFICATION.md) (format
there) and points `record` at it.

The validator refuses, and writes nothing, when:

- an id is not kebab-case or is used twice; a field or table is unknown; a value is not one of the allowed words;
- a date is not ISO (`YYYY-MM-DD`) or not a real date;
- a `record` or `ref` names a file that does not exist, or a Markdown anchor that is not a heading or `<a id>` of
  that file (the link check of [STYLE.md](../STYLE.md#checklist));
- a feature's status, `verified` and `next` contradict each other (below), or `legacy`, `focus` or `priority` are
  misused;
- a generated file would have a broken link or two anchors alike.

## features.toml

Three kinds of table set up the sections, then one `[[feature]]` per feature.

```toml
[[part]]                # the four parts, in the order STATUS.md shows them: story, post-story, both, foundation
id = "story"
title = "Story mode"
intro = "One paragraph under the part's heading."

[[area]]                # topic groups, in the order they appear inside each part
id = "meeting"
title = "Meeting other players"

[[anchor]]              # an anchor of an earlier STATUS.md section, kept so old links still land
id = "orders-races-and-jobs"
part = "post-story"
area = "jobs"           # optional: the area it lands on, else the part

[[feature]]
id = "others"                    # unique kebab-case slug; also the anchor of the feature's STATUS.md row
name = "Other players near you, drawn as Sam with their name"
pillar = "both"                  # story | post-story | both | foundation
variant = ["shared", "side-by-side"]   # story only (both: optional): which story variants it serves
area = "meeting"                 # an [[area]] id
keys = ["others"]                # optional: mod.json configuration keys, shown as (`others`)
rules = ["voice"]                # optional: OpenStrand server rules, shown as (rule `voice`)
status = "Supported"             # Supported | Experimental | In development | Planned
status_note = "next release"     # optional: a few words shown after the status
verified = "2026-11-18"          # optional: "YYYY-MM-DD", "partly YYYY-MM-DD" or "undated"
record = "docs/VERIFICATION.md#other-players-through-the-relay"   # optional: root-relative path[#anchor]
next = "live-test"               # live-test | build | research | design | polish | none
task = "One sentence: what exactly a contributor or tester does next."
test = "Setup: ... Do: ... Expect: ..."   # tester steps in player terms
needs = "two-pcs"                # game | two-pcs | none
legacy = true                    # optional, only ever true: the two-player direct lobby and what only it uses
focus = false                    # optional, only ever false: outside this release's testing focus (story co-op)
priority = 3                     # optional: orders the New - please test group, lowest first
```

| Field | Rule |
|---|---|
| `name` | Without the configuration keys and rules, which the renderer appends from `keys` and `rules`. One line, no `\|`. |
| `status` | The terms of STATUS.md. Supported and Experimental need `verified`; In development may have only `partly ...`; Planned has none. |
| `verified` | The latest check in the real game. `undated`: verified live, date not recorded. |
| `record` | The record of the latest check (VERIFICATION.md) or, before one exists, the reference or roadmap section. Shown as "record", "reference" or "roadmap". |
| `next` | What moves the feature forward: **live-test** (built; run it in the real game), **build** (code to write), **research** (game research first), **design** (a decision or design first), **polish** (works; rough edges), **none**. In development and Planned never have `none`; Planned never has `live-test`. |
| `task` | Required unless `next = "none"`. One sentence; write "unknown" for what is not known. |
| `test` | Required for `live-test`. Steps a tester can follow: launcher settings and keys in bold as shown. |
| `needs` | Required unless `next = "none"`. **game**: one copy of the game; **two-pcs**: two players, each in their own game; **none**: no game. |

| `legacy` | `true` for a kept, not developed feature (the two-player lobby). Any status; `next` is `none` or `live-test`. Not with `focus`. |
| `focus` | `false` for a feature outside the testing focus (Strandbox, jobs, routes, hostile mode, convoys, boss replays, public servers, voice, lab tools). Leave it out for a story co-op feature. |
| `priority` | A positive integer; only for features of the New group. Lowest first; features without one follow. |

**Groups.** STATUS.md and docs/TASKS.md show four groups, in this order; each feature is in exactly one:

| Group | Which features |
|---|---|
| New — please test | not legacy, not `focus = false`, status Experimental or In development, `next = "live-test"` |
| Working | not legacy, status Supported (any `focus`), or Experimental with nothing to test |
| In development — not ready for testing | status Planned, or `focus = false`, or In development without a live test next |
| Legacy (kept, not developed) | `legacy = true` |

Inside a group, features appear by part, then area, then in file order; New appears by `priority` first. Each row
keeps an anchor of its id, and the first row of a part or area carries the anchor of the old section
(`#both-world`, `#story-mode`).

## entities.toml

```toml
[columns]               # the grid's columns, in order: id = header
spawn = "Spawns in the open world"
despawn = "Despawns instantly"

[[entity]]
id = "mule"             # unique kebab-case slug; the anchor of its row
name = "MULE"
category = "enemy"      # bt | enemy | boss | human-boss | creature | vehicle | structure | cargo | prop | other
verified = "2026-11-26" # optional, as in features.toml
record = "docs/VERIFICATION.md#spawn-registry"   # optional
notes = "..."           # optional, listed under the table
task = "..."            # optional: the next step for this entity
[entity.cells]          # one cell per column; a missing cell is shown as unknown
spawn = { state = "works", ref = "docs/VERIFICATION.md#spawn-registry", note = "..." }
despawn = "works"       # a bare state word is a cell without ref or note
```

## story.toml

```toml
[[piece]]
id = "standard-orders"  # unique kebab-case slug; the anchor of its row
episode = 3             # 0 = prologue
kind = "system"         # order | mission | boss | cutscene | area | system
name = "Standard orders"
shared = { state = "works", ref = "docs/VERIFICATION.md#...", note = "..." }   # shared story variant
side_by_side = { state = "built", note = "..." }                                # side-by-side variant
notes = "..."           # optional
record = "..."          # optional
task = "..."            # optional
```

Cell states, in both grids:

| State | Mark | Meaning |
|---|---|---|
| `works` | ✅ | verified in the real game |
| `partly` | 🟡 | part of it verified in the real game |
| `built` | 🔵 | built and tested without the game; not yet verified in the real game |
| `research` | 🔍 | being researched; not built |
| `unknown` | ❔ | not checked |
| `blocked` | ⛔ | found not to work, or refused by the game, until a known problem is solved |
| `n/a` | — | does not apply |

## The TOML subset

Python 3.11 and later read these files with `tomllib`. On older Pythons `tools/status.py` uses its own small parser,
which reads only this subset; keep to it so every build host can run `make test`:

- comments on their own line or after a value; `[table]`, `[[array]]` and `[array.table]` headers;
- one `key = value` per line, bare keys only;
- values: double-quoted strings on one line (escapes `\"`, `\\`, `\n`, `\t`, `\uXXXX`), integers, `true`/`false`,
  arrays on one line, and inline tables `{ key = value, ... }`.

Multi-line strings and arrays, single-quoted strings, dotted or quoted keys, floats and dates are not in the subset.
