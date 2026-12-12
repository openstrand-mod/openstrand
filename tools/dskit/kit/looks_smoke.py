#!/usr/bin/env python3
"""E1 acceptance: two copies wearing two equipped, known cap/glasses colours exchange looks and apply distinct
receiver values on each partner's head-item copy without memory mutation.

Two group-play copies on one loopback openstrand-server (friends rules), both with `others_gear` and `others_looks`
on (`others_gearlooks` stays off so this smoke isolates the E1 `0x284aa30` / `0x284abf0` setters). Each copy loads a
validated checkpoint/loadout: copy 0 wears equipped colour A on `cap00` and/or `glasses_a`/`glasses_b`, copy 1 wears
equipped colour B (A != B) on the same colourable head item(s). Usage: looks_smoke.py TAG [--dry|--plan]
(dskit smoke looks TAG).

Loadout and baselines. `LOOKS_SAVE` defaults to `ep3-28h` (`NAME`, `NAME --only SAVE`, `NAME --per-slot` or
`NAME --only SAVE --per-slot`). `LOOKS_SAVE_S0` and `LOOKS_SAVE_S1` override each copy's baseline independently
(`NAME` or `NAME --only SAVE`), so s0 and s1 can load two checkpoints captured from the Private Room wardrobe with
different cap/glasses colours at the same facility. No validated local save pair is assumed to be pre-installed.

Read-only premise and zero-mutation skip. By default this smoke never mutates game memory (never calls
`looks_read.py set` or writes process memory). Before judging the receiver, it reads both porters' outfit bytes and
direct `HLP_Head` children with `looks_read.py snapshot` (read-only; CRC32C computed when the string hash cache is -1).

Opt-in lab sender prep (`LOOKS_PREP=1`, the cheapest same-baseline route). When no save pair carries two distinct
equipped accessory colours, this writes two distinct valid colours into the running senders with the existing lab
`looks_read.py set` (only on a copy that already carries the colourable head item; the game is not told), then
re-reads. `LOOKS_PREP_CAP=A,B` / `LOOKS_PREP_GLASSES_A=L0:F0,L1:F1` / `LOOKS_PREP_GLASSES_B=...` pick the values
(defaults 3/7, 1:2/4:5, 6:7/2:3; `LOOKS_EXPECT_*` are reused when given). It cannot equip a head item: a missing
colourable item is still reported with the exact blocker. The receiver comparison below stays read-only either way.

It verifies:
  1. Both copies log `LOOKS native calls checked` (a `LOOKS unavailable` refusal skips cleanly).
  2. Both porters wear a visible colourable head item (`cap00` with cap byte 1..14, and/or `glasses_a`/`glasses_b`
     with lens and frame bytes in 0..22, never 0xff, 0 for cap, or the special mesh-swap bytes 0x17/0x18).
  3. At least one colourable accessory requested by `LOOKS_ACCESSORY` (`any`, `cap`, `glasses_a`, `glasses_b`, `both`)
     has two distinct equipped colour values across s0 and s1 (A != B), matching any optional `LOOKS_EXPECT_*` bounds.
If the exact accessory setup is unavailable (missing head item, non-colourable `cap01`/`cap02`/`glasses_c`/`glasses_d`,
hidden head item, special mesh value 0x17/0x18, only one copy equipped, or identical colour on both copies), the smoke
makes no write, records a full read-only census of both porters, bodies and `LOOKS` log lines, and ends with
`outcome: skipped`, `live_verified: false` and the exact blocker.

Receiver evidence. When both copies hold two distinct equipped colours (A != B):
  1. Both copies log `LOOKS sending ...` and never log `LOOKS this porter's outfit cannot be read`.
  2. Each partner body address is discovered via read-only `puppet.cargo gear 9` (`GEARBODY player ID body DEC`).
  3. Each receiver logs `LOOKS player ID cap colour N set` and/or `LOOKS player ID glasses A|B lens L frame F set`
     matching the sender's equipped colour.
  4. `looks_read.py snapshot BODY_HEX` on both receivers finds the `HLP_Head` copy with its colourable role and
     reads its live `ArtPartsData -> ArtPartsShaderVariableComponent` entries (ignoring camera dither `0x42a726aa`)
     and applied `ArtPartsVariation` components.
  5. Receiver values for colour A (on s1's copy of s0) and colour B (on s0's copy of s1) are both non-empty and
     DIFFER from each other, match their respective sender's porter on shared keys, and do NOT match the receiver's
     own local porter when the two porters differ (proving `0x284CEB0` did not overwrite the copy with local colours).
  6. Over a dwell window (`LOOKS_HOLD_S`, default 15 s), both receiver copies keep their appearance values unchanged.

Ending. Standard ending: stop both recorded games and this run's server, restore configs, check crash records,
compare real saves, verify both slots and restore `ep1`. Pictures are not taken and never judged.
"""
import json
import math
import os
import re
import subprocess
import sys
import time
import traceback

from feature_smoke import entry

DEFAULT_SAVE = 'ep3-28h'
PORT = 48086
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
ROLES = ('cap', 'glasses_a', 'glasses_b')
ACCESSORY_MODES = ('any', 'cap', 'glasses_a', 'glasses_b', 'both')
NONE_BYTE = 0xff
SPECIAL_MESH_BYTES = (0x17, 0x18)
CAP_MIN, CAP_MAX = 1, 14
GLASSES_MIN, GLASSES_MAX = 0, 0x16   # excludes 0x17/0x18 special mesh swaps and 0xff none
HASH_DITHER = '0x42a726aa'
UNCOLOURABLE_TAGS = frozenset({'cap01', 'cap02', 'glasses_c', 'glasses_d'})
ROLE_TAGS = {'cap': 'cap00', 'glasses_a': 'glasses_a', 'glasses_b': 'glasses_b'}
PLAYER_IDS = (201, 202)   # group_live.Live standard_config: 201 + slot
# Opt-in lab sender prep (LOOKS_PREP=1): distinct valid outfit colours written into each running copy's porter with the
# existing lab reader `looks_read.py set`. The receiver proof stays read-only; this only sources the two distinct senders
# on the same baseline, the cheapest route when no save pair carries distinct equipped accessories. The game is not
# told, so it renders neither porter's own head item from these bytes: only the partner copy matters here.
PREP_CAP_DEFAULT = (3, 7)
PREP_GLASSES_A_DEFAULT = ((1, 2), (4, 5))
PREP_GLASSES_B_DEFAULT = ((6, 7), (2, 3))


def parse_baseline(text, allow_per_slot=True):
    """savebase.py arguments: NAME, NAME --only SAVE, or (when allowed) with trailing --per-slot."""
    parts = str(text or '').split()
    per_slot = False
    if allow_per_slot and '--per-slot' in parts:
        if parts.count('--per-slot') != 1 or parts[-1] != '--per-slot':
            raise ValueError('baseline: --per-slot may appear once at the end')
        per_slot = True
        parts = parts[:-1]
    if len(parts) == 1 and BASELINE_RE.fullmatch(parts[0]):
        out = [parts[0]]
    elif len(parts) == 3 and parts[1] == '--only' and BASELINE_RE.fullmatch(parts[0]) and BASELINE_RE.fullmatch(parts[2]):
        out = [parts[0], parts[1], parts[2]]
    else:
        raise ValueError('LOOKS_SAVE: NAME, or NAME --only SAVE (letters, digits, underscore, dot or dash)')
    if per_slot:
        out.append('--per-slot')
    return out


def parse_expect_cap(text):
    """Optional `A,B` of two distinct valid cap colour indices (1..14)."""
    raw = str(text or '').strip()
    if not raw:
        return None
    parts = [p.strip() for p in raw.split(',')]
    if len(parts) != 2:
        raise ValueError('LOOKS_EXPECT_CAP must be A,B (two distinct integers in 1..14)')
    vals = tuple(int(p, 0) for p in parts)
    for v in vals:
        ok, _, why = valid_cap_value(v)
        if not ok:
            raise ValueError(f'LOOKS_EXPECT_CAP: {why}')
    if vals[0] == vals[1]:
        raise ValueError('LOOKS_EXPECT_CAP requires two distinct colours (A != B)')
    return vals


def parse_expect_glasses(text, env_name):
    """Optional `L0:F0,L1:F1` of two distinct valid (lens, frame) pairs."""
    raw = str(text or '').strip()
    if not raw:
        return None
    parts = [p.strip() for p in raw.split(',')]
    if len(parts) != 2:
        raise ValueError(f'{env_name} must be L0:F0,L1:F1')
    pairs = []
    for p in parts:
        lf = [x.strip() for x in p.split(':')]
        if len(lf) != 2:
            raise ValueError(f'{env_name} entries must be LENS:FRAME')
        pair = (int(lf[0], 0), int(lf[1], 0))
        ok, _, why = valid_glasses_value(pair[0], pair[1], env_name)
        if not ok:
            raise ValueError(f'{env_name}: {why}')
        pairs.append(pair)
    if pairs[0] == pairs[1]:
        raise ValueError(f'{env_name} requires two distinct (lens, frame) pairs')
    return tuple(pairs)


def parse_prep_flag(text):
    """LOOKS_PREP: opt-in lab sender-side set of distinct accessory colours (default off, zero mutation)."""
    raw = str(text or '').strip().lower()
    if raw in ('', '0', 'off', 'false', 'no'):
        return False
    if raw in ('1', 'on', 'true', 'yes'):
        return True
    raise ValueError('LOOKS_PREP must be 0 (default) or 1')


def parse_prep_pair(text, default, parse_one):
    """`A,B` defaults for LOOKS_PREP_*; the entries are parsed and validated by PARSE_ONE."""
    raw = str(text or '').strip()
    if not raw:
        return tuple(default)
    return parse_one(raw)


def prep_values(s):
    """Per role, the (s0, s1) valid values the lab prep writes (explicit LOOKS_PREP_*, else LOOKS_EXPECT_*, else defaults)."""
    return dict(
        cap=s['prep_cap'] or s['expect_cap'] or list(PREP_CAP_DEFAULT),
        glasses_a=s['prep_glasses_a'] or s['expect_glasses_a'] or [list(p) for p in PREP_GLASSES_A_DEFAULT],
        glasses_b=s['prep_glasses_b'] or s['expect_glasses_b'] or [list(p) for p in PREP_GLASSES_B_DEFAULT],
    )


def prep_args(role, value):
    """`looks_read.py set` arguments for one role's colour value."""
    if role == 'cap':
        return [f'cap={int(value)}']
    lens, frame = int(value[0]), int(value[1])
    if role == 'glasses_a':
        return [f'lens0={lens}', f'frame0={frame}']
    return [f'lens1={lens}', f'frame1={frame}']


def valid_cap_value(value):
    """Whether a porter's cap outfit byte is an ordinary cap00 colour (1..14, not 0, 0x17/0x18 or 0xff)."""
    if value is None:
        return False, 'unreadable_outfit', 'cap outfit byte is unreadable'
    v = int(value)
    if v == NONE_BYTE:
        return False, 'no_cap_colour', 'cap outfit byte is 0xff (none)'
    if v == 0:
        return False, 'no_cap_colour', 'cap outfit byte is 0 (no cap / default)'
    if v in SPECIAL_MESH_BYTES:
        return False, 'special_mesh_value', f'cap outfit byte is {v:#x} (special mesh swap, not a colour index)'
    if not (CAP_MIN <= v <= CAP_MAX):
        return False, 'out_of_range_cap_colour', f'cap outfit byte {v} is outside 1..14'
    return True, 'ok', ''


def valid_glasses_value(lens, frame, role='glasses'):
    """Whether a porter's (lens, frame) bytes are ordinary glasses colour indices (not 0xff or 0x17/0x18)."""
    if lens is None or frame is None:
        return False, 'unreadable_outfit', f'{role} outfit bytes are unreadable'
    l, f = int(lens), int(frame)
    if l == NONE_BYTE or f == NONE_BYTE:
        return False, 'no_glasses_colour', f'{role} outfit byte is 0xff (none: lens={l}, frame={f})'
    if l in SPECIAL_MESH_BYTES or f in SPECIAL_MESH_BYTES:
        return False, 'special_mesh_value', f'{role} outfit byte uses special mesh value 0x17/0x18 (lens={l:#x}, frame={f:#x})'
    if not (GLASSES_MIN <= l <= GLASSES_MAX) or not (GLASSES_MIN <= f <= GLASSES_MAX):
        return False, 'out_of_range_glasses_colour', f'{role} outfit bytes outside 0..{GLASSES_MAX} (lens={l}, frame={f})'
    return True, 'ok', ''


def settings():
    """Scenario settings from the environment; invalid values are refused before any live action."""
    baseline = parse_baseline(os.environ.get('LOOKS_SAVE', DEFAULT_SAVE), allow_per_slot=True)
    raw_s0 = os.environ.get('LOOKS_SAVE_S0', '').strip()
    raw_s1 = os.environ.get('LOOKS_SAVE_S1', '').strip()
    base_plain = [b for b in baseline if b != '--per-slot']
    if raw_s0 or raw_s1:
        b0 = parse_baseline(raw_s0, allow_per_slot=False) if raw_s0 else list(base_plain)
        b1 = parse_baseline(raw_s1, allow_per_slot=False) if raw_s1 else list(base_plain)
        per_slot_explicit = True
    else:
        b0 = list(base_plain)
        b1 = ([f'{base_plain[0]}-s1', *base_plain[1:]] if '--per-slot' in baseline else list(base_plain))
        per_slot_explicit = False
    accessory = os.environ.get('LOOKS_ACCESSORY', 'any').strip() or 'any'
    if accessory not in ACCESSORY_MODES:
        raise ValueError(f'LOOKS_ACCESSORY must be one of {", ".join(ACCESSORY_MODES)}')
    expect_cap = parse_expect_cap(os.environ.get('LOOKS_EXPECT_CAP', ''))
    expect_ga = parse_expect_glasses(os.environ.get('LOOKS_EXPECT_GLASSES_A', ''), 'LOOKS_EXPECT_GLASSES_A')
    expect_gb = parse_expect_glasses(os.environ.get('LOOKS_EXPECT_GLASSES_B', ''), 'LOOKS_EXPECT_GLASSES_B')
    prep = parse_prep_flag(os.environ.get('LOOKS_PREP', '0'))
    prep_cap = parse_prep_pair(os.environ.get('LOOKS_PREP_CAP', ''), (), parse_expect_cap) or None
    prep_ga = parse_prep_pair(os.environ.get('LOOKS_PREP_GLASSES_A', ''), (),
                              lambda raw: parse_expect_glasses(raw, 'LOOKS_PREP_GLASSES_A')) or None
    prep_gb = parse_prep_pair(os.environ.get('LOOKS_PREP_GLASSES_B', ''), (),
                              lambda raw: parse_expect_glasses(raw, 'LOOKS_PREP_GLASSES_B')) or None
    if not prep and (prep_cap or prep_ga or prep_gb):
        raise ValueError('LOOKS_PREP_CAP/GLASSES_* need LOOKS_PREP=1')
    wait_s = float(os.environ.get('LOOKS_WAIT_S', '45'))
    hold_s = float(os.environ.get('LOOKS_HOLD_S', '15'))
    step_s = float(os.environ.get('LOOKS_STEP_S', '3'))
    if not 10 <= wait_s <= 180:
        raise ValueError('LOOKS_WAIT_S must be 10..180')
    if not 5 <= hold_s <= 90:
        raise ValueError('LOOKS_HOLD_S must be 5..90')
    if not 1 <= step_s <= 15:
        raise ValueError('LOOKS_STEP_S must be 1..15')
    return dict(baseline=baseline, baseline_s0=b0, baseline_s1=b1, per_slot_explicit=per_slot_explicit,
                accessory=accessory, expect_cap=list(expect_cap) if expect_cap else None,
                expect_glasses_a=[list(p) for p in expect_ga] if expect_ga else None,
                expect_glasses_b=[list(p) for p in expect_gb] if expect_gb else None,
                prep=prep,
                prep_cap=list(prep_cap) if prep_cap else None,
                prep_glasses_a=[list(p) for p in prep_ga] if prep_ga else None,
                prep_glasses_b=[list(p) for p in prep_gb] if prep_gb else None,
                wait_s=wait_s, hold_s=hold_s, step_s=step_s)


def plan_extra():
    s = settings()
    return dict(
        settings=s,
        writes_game=bool(s['prep']),
        live_verified=False,
        copies=2,
        baseline=' '.join(s['baseline']),
        baseline_s0=' '.join(s['baseline_s0']),
        baseline_s1=' '.join(s['baseline_s1']),
        steps=[
            'both: launch on one loopback server with others_gear and others_looks on (others_gearlooks off)',
            'both: wait for LOOKS native calls checked (or skip cleanly on LOOKS unavailable)',
            'both: read-only snapshot (looks_read.py snapshot) of each porter\'s outfit bytes and HLP_Head children',
            ('prep (LOOKS_PREP=1): when a colourable head item exists on both copies but the colours are equal, missing '
             'or a special 0x17/0x18 value, write two distinct valid colours with lab-only `looks_read.py set` on the '
             'running senders, then re-read; receiver checks stay read-only. Same-baseline route when no save pair '
             'carries distinct equipped accessory colours.'
             if s['prep'] else
             'premise unmet (missing/uncolourable/hidden head item, special 0x17/0x18 value, or same colour on both): '
             'record full read-only census and exact blocker, make no mutation, end as skipped'),
            'both: verify LOOKS sending lines and discover each partner body address with read-only puppet.cargo gear 9',
            'both: wait for LOOKS player ID cap colour / glasses set lines matching the sender\'s equipped colour',
            'both: read-only looks_read.py snapshot BODY_HEX; compare receiver head-item copy shader vars/variations '
            'for colour A (s1 copy of s0) vs colour B (s0 copy of s1)',
            'assert receiver values differ between colour A and colour B, match sender on shared keys, and are not '
            'overwritten with the receiver\'s own local colour',
            f'dwell {s["hold_s"]:g} s (step {s["step_s"]:g} s): re-read both receiver copies and prove values hold',
            'ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored',
        ],
        findings=[
            'census_before (both porters\' outfit bytes, HLP_Head items, tags/roles, shader vars and variations)',
            'prep (LOOKS_PREP=1 only: per copy the written bytes and the re-read outfit; a reversion or missing '
            'colourable head item is reported, never counted as a pass)',
            'body_addresses (from read-only puppet.cargo gear 9)',
            'receiver_comparison (per role: colour A vs colour B receiver shader vars/variations, sender match, local overwrite)',
            'dwell_samples (persistence over LOOKS_HOLD_S without 0x284CEB0 reversion)',
            'skipped (exact blocker when exact equipped two-colour setup is unavailable; zero mutation unless LOOKS_PREP=1)',
        ],
    )


# ---- Log parsers ----------------------------------------------------------------------------------------------------
def readiness(text):
    """Newest LOOKS native-call readiness line: kind 'on' or 'unavailable', else None."""
    matches = list(re.finditer(r'^LOOKS (native calls checked|unavailable:.*)$', text, re.M))
    if not matches:
        return None
    line = matches[-1].group(0)
    if line.startswith('LOOKS native calls checked'):
        return dict(kind='on', detail='', line=line)
    detail = line.split(':', 1)[1].strip() if ':' in line else ''
    return dict(kind='unavailable', detail=detail, line=line)


def outfit_unread(text):
    """True when the mod logged that the local porter's outfit could not be read."""
    return bool(re.search(r"^LOOKS this porter's outfit cannot be read\b", text, re.M))


def sending_lines(text):
    """All `LOOKS sending suit N cap N exos N (porter suit|other suit)` rows in order."""
    out = []
    for m in re.finditer(r'^LOOKS sending suit (\d+) cap (\d+) exos (\d+) \((porter suit|other suit)\)$', text, re.M):
        out.append(dict(suit=int(m.group(1)), cap=int(m.group(2)), exos=int(m.group(3)),
                        porter_suit=m.group(4) == 'porter suit', line=m.group(0)))
    return out


def gearbody_address(text, player_id):
    """Newest non-zero decimal body address from `GEARBODY player ID body DEC` (read-only `gear 9`), or None."""
    rows = re.findall(rf'^GEARBODY player {int(player_id)} body (\d+)$', text, re.M)
    for raw in reversed(rows):
        addr = int(raw)
        if addr > 0:
            return addr
    return None


def cap_set_events(text, player_id):
    """All cap colour indices logged as applied to PLAYER_ID (`LOOKS player ID cap colour N set`)."""
    return [int(m) for m in re.findall(rf'^LOOKS player {int(player_id)} cap colour (\d+) set$', text, re.M)]


def glasses_set_events(text, player_id, side_label):
    """All (lens, frame) pairs logged as applied to PLAYER_ID for glasses side A or B."""
    rows = re.findall(rf'^LOOKS player {int(player_id)} glasses {re.escape(side_label)} lens (\d+) frame (\d+) set$',
                      text, re.M)
    return [(int(l), int(f)) for l, f in rows]


def suit_set_events(text, player_id):
    """All suit colour indices logged as applied to PLAYER_ID."""
    return [int(m) for m in re.findall(rf'^LOOKS player {int(player_id)} suit colour (\d+) set$', text, re.M)]


# ---- Read-only accessory inspection and comparison ------------------------------------------------------------------
def appearance_signature(head_row, ignore_hashes=(HASH_DITHER,)):
    """Normalized receiver/porter appearance state from a `looks_read.py heads` child row.

    Returns {'vars': {'hash:part': [floats]}, 'variations': [guid_ids], 'non_empty': bool}."""
    ignored = {h.lower() for h in ignore_hashes}
    vars_map = {}
    for entry_row in (head_row or {}).get('shader_vars') or []:
        h = str(entry_row.get('hash') or '').lower()
        if not h or h in ignored:
            continue
        part = int(entry_row.get('part', 0x1ff))
        vals = [round(float(x), 4) for x in (entry_row.get('floats') or [])]
        if vals and all(math.isfinite(x) for x in vals):
            vars_map[f'{h}:{part}'] = vals
    variations = sorted({str(v.get('guid_id') or '').lower()
                         for v in ((head_row or {}).get('variations') or []) if v.get('guid_id')})
    return dict(vars=vars_map, variations=variations, non_empty=bool(vars_map or variations))


def floats_close(a, b, eps=1e-3):
    return len(a) == len(b) and all(abs(x - y) <= eps for x, y in zip(a, b))


def signatures_differ(sig_a, sig_b, eps=1e-3):
    """True when two normalized head-item appearance signatures differ in variations or live shader variables."""
    if sig_a['variations'] != sig_b['variations']:
        return True
    keys_a, keys_b = set(sig_a['vars']), set(sig_b['vars'])
    if keys_a != keys_b:
        return True
    for k in keys_a:
        if not floats_close(sig_a['vars'][k], sig_b['vars'][k], eps):
            return True
    return False


def diff_keys(sig_a, sig_b, eps=1e-3):
    """Sorted shader-variable keys and variation mismatch flag separating two signatures."""
    changed = []
    for k in sorted(set(sig_a['vars']) | set(sig_b['vars'])):
        va, vb = sig_a['vars'].get(k), sig_b['vars'].get(k)
        if va is None or vb is None or not floats_close(va, vb, eps):
            changed.append(k)
    return dict(shader_var_keys=changed, variations_differ=sig_a['variations'] != sig_b['variations'])


def find_head_for_role(heads, role):
    """The best child row for ROLE: visible HLP_Head first, then any HLP_Head, then any matching child."""
    matches = [r for r in (heads or []) if role in (r.get('roles') or [])]
    if not matches:
        return None
    matches.sort(key=lambda r: (r.get('helper') != 'HLP_Head', not bool(r.get('visible'))))
    return matches[0]


def uncolourable_head_tags(heads):
    """Known non-colourable head-item tags (cap01/cap02/glasses_c/glasses_d) present on HLP_Head children."""
    found = []
    for row in heads or []:
        if row.get('helper') and row.get('helper') != 'HLP_Head':
            continue
        for c in row.get('component_rows') or []:
            tag = c.get('tag')
            if tag in UNCOLOURABLE_TAGS and tag not in found:
                found.append(tag)
    return found


def outfit_value_for_role(porter, role):
    if not porter:
        return None
    if role == 'cap':
        return porter.get('cap')
    if role == 'glasses_a':
        l, f = porter.get('lens0'), porter.get('frame0')
        return [l, f] if l is not None and f is not None else None
    if role == 'glasses_b':
        l, f = porter.get('lens1'), porter.get('frame1')
        return [l, f] if l is not None and f is not None else None
    return None


def inspect_porter_accessory(snapshot, role):
    """Read-only check of whether a porter equips a valid, visible, colourable head item for ROLE."""
    porter = (snapshot or {}).get('porter')
    heads = (snapshot or {}).get('porter_heads') or []
    uncolourable = uncolourable_head_tags(heads)
    if not porter:
        return dict(role=role, ready=False, kind='unreadable_porter', value=None, head=None,
                    uncolourable_tags=uncolourable, why='porter entity/inventory is unreadable')
    value = outfit_value_for_role(porter, role)
    if role == 'cap':
        ok_val, val_kind, val_why = valid_cap_value(value)
    else:
        lens, frame = (value[0], value[1]) if isinstance(value, list) and len(value) == 2 else (None, None)
        ok_val, val_kind, val_why = valid_glasses_value(lens, frame, role)
    head = find_head_for_role(heads, role)
    if not ok_val:
        # Still note uncolourable head items if present so the blocker is maximally informative.
        kind = val_kind
        why = val_why
        if uncolourable and kind in ('no_cap_colour', 'no_glasses_colour'):
            why += f'; porter wears uncolourable head item(s): {", ".join(uncolourable)}'
        return dict(role=role, ready=False, kind=kind, value=value, head=head,
                    uncolourable_tags=uncolourable, why=why)
    if head is None:
        if uncolourable:
            return dict(role=role, ready=False, kind='uncolourable_head_item', value=value, head=None,
                        uncolourable_tags=uncolourable,
                        why=(f'porter has no {ROLE_TAGS[role]} child on HLP_Head; found non-colourable '
                             f'{", ".join(uncolourable)} (0x284CEB0 colours only cap00, glasses_a, glasses_b)'))
        return dict(role=role, ready=False, kind='no_colourable_head_item', value=value, head=None,
                    uncolourable_tags=uncolourable,
                    why=f'porter has no {ROLE_TAGS[role]} child on HLP_Head (equip it in the Private Room wardrobe)')
    if not head.get('visible'):
        return dict(role=role, ready=False, kind='head_item_hidden', value=value, head=head,
                    uncolourable_tags=uncolourable,
                    why=f'porter\'s {ROLE_TAGS[role]} child {head.get("child")} is hidden (others_gear copies only visible pieces)')
    return dict(role=role, ready=True, kind='ready', value=value, head=head,
                appearance=appearance_signature(head), uncolourable_tags=uncolourable, why='')


def _expect_for_role(s, role):
    if role == 'cap':
        return s.get('expect_cap')
    if role == 'glasses_a':
        return s.get('expect_glasses_a')
    if role == 'glasses_b':
        return s.get('expect_glasses_b')
    return None


def premise_decision(snap0, snap1, s):
    """Decide whether the two loaded copies hold two distinct equipped colours, or return the exact read-only blocker."""
    mode = s['accessory']
    candidate_roles = ROLES if mode in ('any', 'both') else (mode,)
    per_role = {}
    comparable = []
    same_colour = []
    for role in candidate_roles:
        r0 = inspect_porter_accessory(snap0, role)
        r1 = inspect_porter_accessory(snap1, role)
        exp = _expect_for_role(s, role)
        if r0['ready'] and r1['ready']:
            if exp is not None and [r0['value'], r1['value']] != exp:
                status = dict(status='skip', kind='unexpected_loadout_colour',
                              why=f'{role}: loaded colours s0={r0["value"]} s1={r1["value"]}, expected {exp}')
            elif r0['value'] == r1['value']:
                status = dict(status='skip', kind='same_accessory_colour',
                              why=(f'{role}: both copies equip the same colour ({r0["value"]}); capture a second '
                                   f'checkpoint with a different colour and pass LOOKS_SAVE_S0 / LOOKS_SAVE_S1 or --per-slot'))
                same_colour.append(role)
            else:
                status = dict(status='compare', kind='ready', why='')
                comparable.append(role)
        elif r0['ready'] != r1['ready']:
            bad = r1 if r0['ready'] else r0
            who = 's1' if r0['ready'] else 's0'
            status = dict(status='skip', kind='only_one_copy_equipped',
                          why=f'{role}: {who} is not ready ({bad["kind"]}: {bad["why"]})')
        else:
            # Prefer the most specific blocker across the two copies.
            priority = ('unreadable_porter', 'special_mesh_value', 'uncolourable_head_item', 'head_item_hidden',
                        'no_colourable_head_item', 'out_of_range_cap_colour', 'out_of_range_glasses_colour',
                        'no_cap_colour', 'no_glasses_colour', 'unreadable_outfit')
            rank = lambda k: priority.index(k) if k in priority else len(priority)
            pick = r0 if rank(r0['kind']) <= rank(r1['kind']) else r1
            status = dict(status='skip', kind=pick['kind'],
                          why=f'{role}: s0={r0["kind"]} ({r0["why"]}); s1={r1["kind"]} ({r1["why"]})')
        per_role[role] = dict(status, s0=r0, s1=r1)

    # Any explicitly expected role must pass.
    for role in candidate_roles:
        if _expect_for_role(s, role) is not None and role not in comparable:
            row = per_role[role]
            return dict(action='skip', kind=row['kind'], why=row['why'], comparable_roles=comparable,
                        same_colour_roles=same_colour, roles=per_role)

    if mode == 'both':
        ok = 'cap' in comparable and any(r in comparable for r in ('glasses_a', 'glasses_b'))
    else:
        ok = bool(comparable)

    if ok:
        return dict(action='compare', kind='ready', why='', comparable_roles=comparable,
                    same_colour_roles=same_colour, roles=per_role)

    # Choose the clearest blocker when skipping.
    if mode == 'both' and 'cap' in comparable:
        pick_roles = ('glasses_a', 'glasses_b')
    elif mode == 'both' and any(r in comparable for r in ('glasses_a', 'glasses_b')):
        pick_roles = ('cap',)
    else:
        pick_roles = candidate_roles
    priority = ('unexpected_loadout_colour', 'same_accessory_colour', 'only_one_copy_equipped',
                'special_mesh_value', 'uncolourable_head_item', 'head_item_hidden',
                'no_colourable_head_item', 'unreadable_porter', 'no_cap_colour', 'no_glasses_colour')
    rank = lambda k: priority.index(k) if k in priority else len(priority)
    chosen = min((per_role[r] for r in pick_roles), key=lambda row: rank(row['kind']))
    return dict(action='skip', kind=chosen['kind'], why=chosen['why'], comparable_roles=comparable,
                same_colour_roles=same_colour, roles=per_role)


def prep_accessories(snaps, s, write_bytes, read_snapshot, settle_s=1.2):
    """Opt-in lab sender prep: write distinct valid accessory colours into the running copies.

    Only a copy that already carries the colourable head item (cap00/glasses_a/glasses_b on HLP_Head) can be made
    distinct here; a missing or uncolourable item is reported and never written. Returns the writes and, when anything
    was written, freshly read snapshots. The receiver proof that follows stays read-only."""
    values = prep_values(s)
    mode = s['accessory']
    roles = ROLES if mode in ('any', 'both') else (mode,)
    wrote, roles_out = [], {}
    for role in roles:
        r0 = inspect_porter_accessory(snaps.get(0), role)
        r1 = inspect_porter_accessory(snaps.get(1), role)
        if r0['head'] is None or r1['head'] is None:
            missing = [name for name, row in (('s0', r0), ('s1', r1)) if row['head'] is None]
            roles_out[role] = dict(wrote=False, why=f'no colourable {ROLE_TAGS[role]} head item on {", ".join(missing)} '
                                                    f'(the prep cannot equip one; use a save whose Private Room wardrobe '
                                                    f'has it equipped)')
            continue
        want0, want1 = values[role]
        did = []
        for slot, want, current in ((0, want0, r0['value']), (1, want1, r1['value'])):
            if current == want:
                continue
            args = prep_args(role, want)
            try:
                result = write_bytes(slot, *args)
            except Exception as exc:   # the reader failed: report it, the premise decision still decides the run
                result = dict(error=str(exc))
            did.append(dict(slot=slot, args=args, result=result))
        wrote.extend(did)
        roles_out[role] = dict(wrote=bool(did), s0=want0, s1=want1,
                               head0=r0['head'].get('child') if r0['head'] else None,
                               head1=r1['head'].get('child') if r1['head'] else None)
    fresh = dict(snaps)
    if wrote:
        time.sleep(settle_s)
        for slot in (0, 1):
            fresh[slot] = read_snapshot(slot)
    return dict(wrote=wrote, roles=roles_out, snapshots=fresh)


def _shared_keys_match(copy_sig, target_sig, eps=1e-3):
    """Compare every key present on COPY_SIG that also exists on TARGET_SIG. None when no keys overlap."""
    shared = sorted(set(copy_sig['vars']) & set(target_sig['vars']))
    has_vars = bool(copy_sig['variations'] and target_sig['variations'])
    if not shared and not has_vars:
        return None
    vars_ok = all(floats_close(copy_sig['vars'][k], target_sig['vars'][k], eps) for k in shared)
    var_ok = (copy_sig['variations'] == target_sig['variations']) if has_vars else True
    return vars_ok and var_ok


def compare_receivers(role, sender0_val, sender1_val, p0_head, p1_head, rx1_of_s0_head, rx0_of_s1_head, eps=1e-3):
    """Compare the two receiver head-item copies for ROLE (s1's copy of s0 vs s0's copy of s1).

    Proves:
      - both receiver copies exist with ROLE,
      - both carry non-empty live appearance values (shader vars and/or applied variations),
      - the two receiver copies' values DIFFER (colour A != colour B),
      - shared keys match each copy's own sender (when readable on the sender's porter),
      - neither copy was overwritten with its receiver's own local porter colour when the two porters differ."""
    sig_p0 = appearance_signature(p0_head)
    sig_p1 = appearance_signature(p1_head)
    sig_rx1 = appearance_signature(rx1_of_s0_head)
    sig_rx0 = appearance_signature(rx0_of_s1_head)
    both_found = rx1_of_s0_head is not None and rx0_of_s1_head is not None
    both_non_empty = sig_rx1['non_empty'] and sig_rx0['non_empty']
    changed = both_found and both_non_empty and signatures_differ(sig_rx1, sig_rx0, eps)
    porters_differ = sig_p0['non_empty'] and sig_p1['non_empty'] and signatures_differ(sig_p0, sig_p1, eps)

    rx1_matches_sender = _shared_keys_match(sig_rx1, sig_p0, eps) if both_found and sig_rx1['non_empty'] else None
    rx0_matches_sender = _shared_keys_match(sig_rx0, sig_p1, eps) if both_found and sig_rx0['non_empty'] else None
    rx1_matches_local = _shared_keys_match(sig_rx1, sig_p1, eps) if both_found and sig_rx1['non_empty'] else None
    rx0_matches_local = _shared_keys_match(sig_rx0, sig_p0, eps) if both_found and sig_rx0['non_empty'] else None

    # Local overwrite: the two porters differ, and a receiver copy matches its own local porter rather than its sender.
    local_overwrite = bool(porters_differ and (
        (rx1_matches_local is True and rx1_matches_sender is False) or
        (rx0_matches_local is True and rx0_matches_sender is False)
    ))
    sender_mismatch = (rx1_matches_sender is False) or (rx0_matches_sender is False)
    why = []
    if not both_found:
        missing = [name for name, h in (('s1_copy_of_s0', rx1_of_s0_head), ('s0_copy_of_s1', rx0_of_s1_head)) if h is None]
        why.append(f'missing receiver head copy: {", ".join(missing)}')
    elif not both_non_empty:
        empty = [name for name, sig in (('s1_copy_of_s0', sig_rx1), ('s0_copy_of_s1', sig_rx0)) if not sig['non_empty']]
        why.append(f'empty receiver appearance values (no live shader vars or applied variations): {", ".join(empty)}')
    elif not changed:
        why.append('receiver appearance values for colour A and colour B are identical')
    if local_overwrite:
        why.append('receiver copy matches its own local porter instead of its sender (0x284CEB0 overwrite)')
    elif sender_mismatch:
        why.append('receiver copy disagrees with its sender porter on shared appearance keys')

    ok = both_found and both_non_empty and changed and not local_overwrite and not sender_mismatch
    return dict(
        role=role,
        ok=ok,
        why='; '.join(why),
        sender0_value=sender0_val,
        sender1_value=sender1_val,
        both_copies_found=both_found,
        both_have_values=both_non_empty,
        receiver_values_changed=changed,
        porters_differ=porters_differ,
        rx1_matches_sender=rx1_matches_sender,
        rx0_matches_sender=rx0_matches_sender,
        rx1_matches_local=rx1_matches_local,
        rx0_matches_local=rx0_matches_local,
        local_overwrite_detected=local_overwrite,
        diff=diff_keys(sig_rx1, sig_rx0, eps) if both_found else None,
        rx1_of_s0=sig_rx1,
        rx0_of_s1=sig_rx0,
        porter0=sig_p0,
        porter1=sig_p1,
    )


def _expected_set_seen(text, player_id, role, expected_value):
    if role == 'cap':
        return expected_value in cap_set_events(text, player_id)
    side = 'A' if role == 'glasses_a' else 'B'
    return tuple(expected_value) in glasses_set_events(text, player_id, side)


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until, shown_pattern
    live = Live('looks', tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report['settings'] = s
    texts = {0: '', 1: ''}
    skipped = None

    class SkipPremise(Exception):
        def __init__(self, kind, why, evidence=None):
            self.kind, self.evidence = kind, evidence or {}
            super().__init__(why)

    def configure(c, slot):
        # Isolate E1 (`others_looks`) from `others_gearlooks_apply`.
        c.update(others_gear=True, others_looks=True)

    def pump(slot):
        texts[slot] = live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5):
        def ask():
            pump(slot)
            return predicate(texts[slot])
        return until(ask, seconds, step)

    def read_snapshot(slot, body_addr=0):
        args = ['snapshot', hex(body_addr)] if body_addr else ['snapshot']
        return runtime.reader(slot, 'looks_read.py', *args)

    def discover_body(slot, other_player_id):
        """Read-only `puppet.cargo gear 9` to get the partner body's entity address (decimal in log)."""
        live.ds(slot, 'cmd', 'puppet.cargo', 'gear', '9')
        return wait_log(slot, lambda text: gearbody_address(text, other_player_id), 15, .5)

    def census_evidence(snaps=None, bodies=None):
        snaps = snaps or {}
        bodies = bodies or {}
        out = {}
        for slot in (0, 1):
            snap = snaps.get(slot) or {}
            out[f's{slot}'] = dict(
                porter=snap.get('porter'),
                porter_heads=snap.get('porter_heads'),
                partner_body=hex(bodies[slot]) if bodies.get(slot) else None,
                body=snap.get('body'),
                body_heads=snap.get('body_heads'),
                readiness=readiness(texts[slot]),
                outfit_unread=outfit_unread(texts[slot]),
                sending=sending_lines(texts[slot])[-3:],
                looks_lines=[l for l in texts[slot].splitlines() if l.startswith('LOOKS')][-10:],
            )
        return out

    try:
        if s['per_slot_explicit']:
            def custom_savebase(_baseline):
                for slot, spec in ((0, s['baseline_s0']), (1, s['baseline_s1'])):
                    subprocess.run(['python3', str(live.tools / 'savebase.py'), f's{slot}', *spec],
                                   check=True, capture_output=True)
            live.savebase = custom_savebase
        live.setup(configure, baseline=tuple(s['baseline']), launch=False)
        for slot in (1, 0):
            live.ds(slot, 'launch')
            pump(slot)
            live.require(f'in_world_s{slot}', 'AUTO in game' in live.ds(slot, 'wait', 'AUTO in game', '240'))

        def both_shown_now():
            for slot in (0, 1):
                pump(slot)
            return all(re.search(shown_pattern(2), texts[slot]) for slot in (0, 1))
        live.require('both_shown', bool(until(both_shown_now, 90)))

        # 1. Readiness: both games pinned the native looks calls.
        ready = {}
        for slot in (0, 1):
            found = wait_log(slot, lambda text: readiness(text) is not None, s['wait_s'])
            ready[slot] = readiness(texts[slot]) if found else None
            live.require(f'looks_readiness_s{slot}', ready[slot] is not None)
        refused = [slot for slot in (0, 1) if ready[slot]['kind'] != 'on']
        if refused:
            why = '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in refused)
            raise SkipPremise('looks_gate_refused', why, census_evidence())
        live.check('looks_gate_on', all(ready[slot]['kind'] == 'on' for slot in (0, 1)))

        # 2. Read-only porter + head-item census before any further check (zero mutation).
        first = {}
        for slot in (0, 1):
            snap = until(lambda slot=slot: (lambda d: d if d and d.get('porter') else None)(read_snapshot(slot)),
                         s['wait_s'], 1)
            live.require(f'porter_readable_s{slot}', snap is not None)
            first[slot] = snap

        decision = premise_decision(first[0], first[1], s)
        if s['prep'] and decision['action'] == 'skip':
            # Cheapest route to two distinct senders on one baseline: lab-only sender-side outfit bytes.
            def write_bytes(slot, *args):
                return runtime.reader(slot, 'looks_read.py', 'set', *args)
            prep = prep_accessories(first, s, write_bytes, read_snapshot)
            report['prep'] = prep
            if prep['wrote']:
                first = prep['snapshots']
                decision = premise_decision(first[0], first[1], s)
                report['premise_after_prep'] = decision
        report['premise'] = decision
        if decision['action'] == 'skip':
            # Best-effort read-only partner body census so the report captures full diagnostic evidence.
            bodies = {}
            full_snaps = dict(first)
            for slot, other_id in ((0, PLAYER_IDS[1]), (1, PLAYER_IDS[0])):
                addr = discover_body(slot, other_id)
                if addr:
                    bodies[slot] = addr
                    full_snaps[slot] = read_snapshot(slot, addr)
            report['census_before'] = census_evidence(full_snaps, bodies)
            raise SkipPremise(decision['kind'], decision['why'], report['census_before'])

        comparable = decision['comparable_roles']
        report['comparable_roles'] = comparable

        # 3. Sender transport lines and read-only partner body discovery (`gear 9`).
        for slot in (0, 1):
            want_cap = decision['roles']['cap'][f's{slot}']['value'] if 'cap' in comparable else None
            def sent_ok(text, cap=want_cap):
                rows = sending_lines(text)
                return bool(rows) and (cap is None or any(r['cap'] == cap for r in rows))
            sent = wait_log(slot, sent_ok, s['wait_s'], .5)
            live.check(f'looks_sent_s{slot}', bool(sent) and not outfit_unread(texts[slot]))
        bodies = {}
        for slot, other_id in ((0, PLAYER_IDS[1]), (1, PLAYER_IDS[0])):
            addr = discover_body(slot, other_id)
            live.require(f'partner_body_found_s{slot}', addr is not None)
            bodies[slot] = addr
        report['partner_bodies'] = {f's{slot}': hex(addr) for slot, addr in bodies.items()}

        # 4. Wait for receiver native set lines for every comparable role.
        for role in comparable:
            v0 = decision['roles'][role]['s0']['value']
            v1 = decision['roles'][role]['s1']['value']
            # s1 dresses player 201 (s0) with v0; s0 dresses player 202 (s1) with v1.
            s1_set = wait_log(1, lambda text, r=role, v=v0: _expected_set_seen(text, PLAYER_IDS[0], r, v), s['wait_s'], .5)
            s0_set = wait_log(0, lambda text, r=role, v=v1: _expected_set_seen(text, PLAYER_IDS[1], r, v), s['wait_s'], .5)
            live.check(f'{role}_set_logged_s1', bool(s1_set))
            live.check(f'{role}_set_logged_s0', bool(s0_set))

        # 5. Read receiver head-item copies and compare Colour A vs Colour B.
        snaps = {slot: read_snapshot(slot, bodies[slot]) for slot in (0, 1)}
        report['census_after_set'] = census_evidence(snaps, bodies)
        comparisons = {}
        initial_rx = {}
        for role in comparable:
            v0 = decision['roles'][role]['s0']['value']
            v1 = decision['roles'][role]['s1']['value']
            p0_head = find_head_for_role(snaps[0].get('porter_heads'), role)
            p1_head = find_head_for_role(snaps[1].get('porter_heads'), role)
            rx1_head = find_head_for_role(snaps[1].get('body_heads'), role)
            rx0_head = find_head_for_role(snaps[0].get('body_heads'), role)
            cmp_row = compare_receivers(role, v0, v1, p0_head, p1_head, rx1_head, rx0_head)
            comparisons[role] = cmp_row
            initial_rx[role] = (cmp_row['rx1_of_s0'], cmp_row['rx0_of_s1'])
        report['comparisons'] = comparisons
        live.check('receiver_head_copies_found', all(c['both_copies_found'] for c in comparisons.values()))
        live.check('receiver_values_present', all(c['both_have_values'] for c in comparisons.values()))
        live.check('receiver_values_changed', all(c['receiver_values_changed'] for c in comparisons.values()))
        live.check('no_local_colour_overwrite', all(not c['local_overwrite_detected'] for c in comparisons.values()))
        live.check('receiver_matches_sender', all(c['ok'] for c in comparisons.values()))

        # 6. Dwell window: prove 0x284CEB0 does not revert receiver copies back to local colours.
        dwell_samples = []
        end = time.monotonic() + s['hold_s']
        started_dwell = time.monotonic()
        while time.monotonic() < end:
            time.sleep(min(s['step_s'], max(0.1, end - time.monotonic())))
            cur = {slot: read_snapshot(slot, bodies[slot]) for slot in (0, 1)}
            sample = dict(t=round(time.monotonic() - started_dwell, 2), roles={})
            for role in comparable:
                v0 = decision['roles'][role]['s0']['value']
                v1 = decision['roles'][role]['s1']['value']
                p0_head = find_head_for_role(cur[0].get('porter_heads'), role)
                p1_head = find_head_for_role(cur[1].get('porter_heads'), role)
                rx1_head = find_head_for_role(cur[1].get('body_heads'), role)
                rx0_head = find_head_for_role(cur[0].get('body_heads'), role)
                row = compare_receivers(role, v0, v1, p0_head, p1_head, rx1_head, rx0_head)
                init_rx1, init_rx0 = initial_rx[role]
                stable = (not signatures_differ(row['rx1_of_s0'], init_rx1)
                          and not signatures_differ(row['rx0_of_s1'], init_rx0))
                sample['roles'][role] = dict(ok=row['ok'], stable=stable, why=row['why'],
                                             local_overwrite=row['local_overwrite_detected'])
            dwell_samples.append(sample)
        report['dwell_samples'] = dwell_samples
        live.check('receiver_values_held', bool(dwell_samples) and all(
            r['ok'] and r['stable'] for sample in dwell_samples for r in sample['roles'].values()))
        live.check('alive', live.alive())

    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.skip('accessory_setup_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        live.report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        live.report['ending'] = runtime.ending
        live.report['pass'] = bool(live.ok)
        live.report['live_verified'] = bool(live.ok and skipped is None)
        live.report['outcome'] = ('skipped' if skipped is not None else 'passed') if live.ok else 'failed'
        live.report['seconds'] = round(time.monotonic() - live.started, 1)
        print(json.dumps(live.report, indent=2))
        return 0 if live.ok else 1


if __name__ == '__main__':
    entry('looks', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
