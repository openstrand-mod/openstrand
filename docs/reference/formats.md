# Text and binary formats

Engineering reference for OpenStrand's shareable text-string formats (`DSR1`, `DST1`, `DSK1`). For contributors and
maintainers. Lobby and group invites (`DS-`, `DSG-`) are implemented in
[`launcher/vendor/coop_invite.h`](../../launcher/vendor/coop_invite.h); job strings (`DSJ1`) are in
[Jobs](features/jobs.md).

- [Common encoding rules](#common-encoding-rules)
- [Player text](#player-text)
- [The challenge string (DSR1)](#the-challenge-string-dsr1)
- [The result track string (DST1)](#the-result-track-string-dst1)
- [The DSK string (DSK1)](#the-dsk-string-dsk1)

## Common encoding rules

`DSR1`, `DST1` and `DSK1` encode compact binary payloads as Crockford base32 (`0-9A-Z` excluding `I`, `L`, `O`, `U`),
formatted in groups of 5 characters separated by `-` after the format prefix.

When decoding:

- Prefix matching is case-insensitive.
- Hyphens and whitespace (spaces, tabs; line breaks in `DSK1`) in the body are ignored so pasted strings can wrap.
- Lowercase letters are accepted; `I` and `L` decode as `1`, and `O` decodes as `0`.
- Every payload ends with an IEEE CRC-32 (4 bytes, little-endian) covering all preceding payload bytes.
- Multi-byte integers in fixed fields are little-endian. Variable-length integers use unsigned LEB128, with signed
  values zigzag-encoded.

## Player text

What a player writes for others to read: a player's name, the names and texts of jobs, routes and authors. One rule everywhere
(`common/utf8.h` `playerText`, the same in the dashboard's editor): UTF-8, letters of any language, no space at either end, counted in
characters. Refused are control characters, characters without a width or that turn the direction of a line (U+00AD, U+200B..U+200F,
U+2028..U+202E, U+2060..U+206F, U+FE00..U+FE0F, U+FEFF), letters and spaces that show as nothing (such as U+3164, U+2800, U+00A0) and private
ones (U+E000..U+F8FF, U+E0000 and up). U+3000, the wide space, may stand inside, not at an end. A relay carries a name in 32 bytes, so a player's
name has at most 32 bytes: about 10 characters of Chinese, 16 of Russian. Up to v0.6.1 only printable ASCII was taken.

### A link to a job

`https://openstrand-mod.github.io/openstrand/join/#job=ID/NAME`, or `openstrand://job/ID`: `ID` is the 12 characters the server gave the job, `NAME` its name for
who reads the link: letters and digits (others than English ones as `%XX`), a dash between words, at most 120 bytes (`common/utf8.h` `slug`). Only the `ID` counts; the page
shows no more of `NAME` than letters, digits and spaces. The launcher takes either form (**Join a friend**), with or without the name.

## The challenge string (DSR1)

Defined in [`mod/route.h`](../../mod/route.h) and [`mod/route.cpp`](../../mod/route.cpp). Carries a route challenge
(line, zones, corridor width and rules). Prefix: `DSR1-`.

### Binary layout

| Bytes | Field |
|---|---|
| 1 | Format version: `1`. |
| 1 | Flags: bit 0 = no vehicles; all other bits must be `0`. |
| 1 | Corridor width in metres (`2..100`). |
| 1 | Start zone radius in metres (`2..50`). |
| 1 | Finish zone radius in metres (`2..50`). |
| 1 | Grace period in seconds (`0..60`). |
| 1 | Minimum carried cases (`0..40`; `0` = no carrying rule). |
| 2 | Time limit in seconds (`0` = none; at most `43200`). |
| 1 + n | Name: length in bytes, then 1 to 32 characters of [player text](#player-text). |
| 1 + n | Author: length in bytes, then 0 to 24 characters of [player text](#player-text). |
| 3 × 4 | Start point: `x`, `y` (up), `z` as signed decimetres (presence axes). |
| 2 | Point count (`2..300`, including the start point). |
| var | For each subsequent point: `dx`, `dz` (0.25 m units) and `dy` (0.5 m units) from the previous point, each a zigzag varint (at most 4 bytes). |
| 4 | IEEE CRC-32 of all preceding bytes. |

### Caps and validation

- At most 2048 binary bytes before base32 encoding (about 3300 characters encoded; `mod.json` config parser allows up
  to 4000 characters for `route` and 8192 bytes for the whole config).
- Every point must lie within 100 km of the start point; no two consecutive points may share the same position.
- Any out-of-range value, wrong CRC, trailing byte, unknown flag bit or unknown version is refused with a reason
  (`"This challenge is incomplete. Ask for the whole string again."` for a damaged string).

## The result track string (DST1)

Defined in [`mod/route.h`](../../mod/route.h) and [`mod/route.cpp`](../../mod/route.cpp). Carries the coarse recorded
track of a finished route challenge run for server verification. Prefix: `DST1-`.

### Binary layout

| Bytes | Field |
|---|---|
| 1 | Format version: `1`, or `2` for a run from a game in test mode. |
| 1 | Format 2 only: flags; bit 0 = test mode, all other bits must be `0`. |
| 4 | Claimed run time in milliseconds (`u32`). |
| 2 | Point count (`u16`, `1..1024`). |
| 4 | Route challenge IEEE CRC-32 (`u32`, identifying which `DSR1` challenge the run belongs to). |
| var | Per point: unsigned varint `(dt_100ms << 1) | vehicle_flag`, followed by `dx`, `dz` (0.5 m units) and `dy` (1 m units) as zigzag varints relative to the previous point (the first point is relative to the route's start point). |
| 4 | IEEE CRC-32 of all preceding bytes. |

Format 1 is what every game not in test mode writes. A reader of format 1 only refuses format 2 as "of another
format"; a format 2 reader reads both. The server keeps format 2 runs on a separate board
([test-mode results](features/route-challenges.md#test-mode-results)).

### Caps and sampling

- At most 8192 binary bytes.
- The mod records the last sample in the start zone, the start sample, one sample every 2 s during the run, and the
  finish sample. If a run exceeds 1024 points, every second intermediate point is dropped while keeping the first two
  and the last.

## The DSK string (DSK1)

Defined in [`world/collection.h`](../../world/collection.h). Carries a collection of structures built by one player.
Prefix: `DSK1-`. No deflate compression is used (the repository vendors no compressor); compact varint encoding uses
about 15 to 40 bytes per structure. Maximum encoded length is 16384 characters.

### Header

Every integer is a LEB128 varint (signed fields zigzag-encoded).

| Field | Values |
|---|---|
| `version` | `1` (any other value is refused). |
| `flags` | Bit 0 (`1`): heading present; bit 1 (`2`): name present. Any other bit is refused. |
| `count` | `1..200` structures. |
| `anchor area` | Game area number `q` (`0..1000000`). |
| `anchor x, y, z` | Centimetres in game axes (`x`, `y` ground, `z` up), each within 100 km. |
| `heading` | If flag `1`: porter facing in hundredths of a degree (`-18000..18000`; `0` is game `+y`, `90` is `+x`). |
| `name` | If flag `2`: `1..32` bytes of UTF-8, no control characters, no leading or trailing space. |

### Per-structure record

| Field | Values |
|---|---|
| `kind` | Strand server type letter (`t`: `l` ladder, `e` cairn, `b` bridge, `n` rain shelter, ...), `'a'..'z'`. |
| `fields` | Bitmask of optional fields below; any unknown bit is refused. |
| `dx, dy, dz` | Position offset in centimetres from anchor, each within 2 km. |
| `rz` | Rotation around vertical axis, game's `rz` (degrees × 10^5). |
| Bit `1` (tilt) | `rx`, `ry` (degrees × 10^5), at least one non-zero. |
| Bit `2` (level) | `st`: `1..32` characters from letters, digits, `_`, `.`, `-` (for example ladder `"0"`, bridge `"30"`, sign type). |
| Bit `4` (area) | Structure's own area `q` when different from anchor area. |
| Bit `8` (cell) | Game cell `x`, `y` and map `m`. |
| Bit `16` (`p`) | Present when the game's `p` field is `1`. |
| Bit `32` (materials) | Six summed material counts delivered by the builder (the game's `mt`), each `0..1000000`. |
| Bit `64` (comment) | Sign comment: up to 16 phrase numbers (`0..65535`) and up to 120 bytes of text. |
| Bit `128` (blocks) | Game integer info blocks (`ri` rope, `si` stone, `bi` bridge, `pi`, `vi`, `ei`, `ci`): up to 7 blocks, each with up to 8 fields named by `1..8` lowercase letters. |

Ends with the 4-byte little-endian IEEE CRC-32 of all preceding binary bytes.

### Validation and omissions

`world/collection.h` (`parse`) enforces:

- Every field is within range; blocks and block fields appear in canonical order, once each.
- CRC-32 matches with no trailing bytes.
- Canonical encoding: no overlong varints and no stray non-zero bits in the final base32 character; re-encoding must
  match the decoded data canonically.
- Anything invalid is refused whole with a reason and creates nothing.
- Omitted from the format: builder name and ID, likes, original service IDs and accounts, and the game's `tags`.
