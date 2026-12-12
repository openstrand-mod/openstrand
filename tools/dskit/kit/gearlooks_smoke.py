#!/usr/bin/env python3
"""E7 acceptance: two-copy native gear appearance (ArtParts variations/shader variables and BB inside light/stress).

Two group-play copies on one loopback openstrand-server (friends rules), both with `others_gear` and
`others_gearlooks` on (`others_looks` stays off so this smoke isolates `mod/gearlook.*` from E1 `mod/looks.*`).
Usage: gearlooks_smoke.py TAG [--dry|--plan]   (dskit smoke gearlooks TAG).

Apply defaults preserved. `others_gearlooks_apply` defaults to OFF in the mod (`mod/config.cpp`) and in this smoke
(`GEARLOOKS_APPLY=0`, passive mode). In passive mode both copies run with `others_gearlooks_apply=False`: the smoke
performs a bounded read-only inventory/reference comparison of both porters' worn gear, partner body copies, held
ArtPartsVariationResource pools (`resourcesOf`), live shader variables, BB stress and visual-table vs ArtParts light
candidates (`looks_read.py PID gearlooks` and `looks_read.py PID bbwatch`), and proves zero native gear-look writes
while apply is off.

Control staging. The first snapshots after both copies finish loading are transient, so the smoke waits for a stable
identified partner body (the expected address, readable, with helper-named gear children) and a semantically stable
native appearance (the ArtParts variations/variables and partner body pod candidates the mod would compare) before it
takes the passive baseline and each distinct control snapshot. Log reads are cumulative (`Live.log` returns the whole
log), so send/would-apply receipts are matched to the settled sender's exact piece/variation/variable counts; a row
left over from an earlier load cannot stand in for this baseline. Zero native writes and any change between two settled
views remain hard failures; a body/native appearance that never settles is reported `inconclusive` (the game changing
on its own while apply is off), never fabricated into a pass and never blamed on the mod. The BB reference reports the
exact pod guard's verdict (`pod_guard`, `pod_component_count`, `inventory_verified`) and the porter's verified loaded
`gear_pod`, which the inventory's reference at `+0x4d48` (the entity + 0x20) must name too.

Guarded opt-in receiver verification (`GEARLOOKS_APPLY=1`, or `receiver` for s1 only, or `both` for s0 and s1). With
`GEARLOOKS_APPLY=1`, only s1 enables `others_gearlooks_apply=True` while s0 stays apply-off as a live control on the
same wire. After confirming `GEARLOOK native calls checked` (skipping cleanly on `GEARLOOK unavailable`), the smoke
verifies:
  1. ArtParts variations and non-dither/non-suit shader variables on receiver copies when s0 and s1 load checkpoints
     with distinct gear appearance (and distinguishes variations held in `{copy, source, porter}` from unresolved ones
     logged as `is not held by this game; left out`, never stripping existing variations when unresolved).
  2. Actual internal BB pod light (`LightColor` 0x4358c509 / `LightIntensity` 0x381eb25b, part 511) written to the
     receiver's pod copy (`body_pod`) matching the sender's stress tier (`calm` / `uneasy` / `stressed` / `not working`
     through half-float encoding), while keeping the static bottom light (`BottomLightColor` 0x0978e0a1 /
     `BottomLightIntensity` 0x2b11751d) strictly untouched, and holding over `GEARLOOKS_HOLD_S`.
  3. Physical BB stress change verification ONLY through a supported non-mutating live path: either an explicit
     validated `GEARLOOKS_STRESS_PAD` (pipe-separated `pad.script` lines for a known physical stress trigger such as a
     fall, BT encounter or timefall) observed with `looks_read.py bbwatch` moving `visual` `LightColor`/`LightIntensity`
     (not `BottomLight*`) across a tier boundary, or two known baselines at distinct physical BB stress tiers via
     `GEARLOOKS_SAVE_S0`/`GEARLOOKS_SAVE_S1` or `GEARLOOKS_SAVE="NAME --per-slot"`.

Zero stress setters, zero memory mutation. This smoke never writes process memory, never calls `looks_read.py set`,
and never invents a stress setter. Whenever a distinct gear appearance baseline or a physical BB stress change cannot
be verified from the supplied baselines/inputs, it records the full read-only census and states the exact missing input
or known baseline without fabricating a pass.

Ending. Standard checked ending: stop both recorded games and this run's server, restore configs, check crash records,
compare real saves, verify both slots and restore `ep1`. Pictures are not taken and never judged.
"""
import hashlib
import json
import math
import os
import re
import struct
import subprocess
import sys
import time
import traceback

from feature_smoke import entry

DEFAULT_SAVE = 'ep3-28h'
PORT = 48094
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
PLAYER_IDS = (201, 202)   # group_live.Live standard_config: 201 + slot

# mod/gearlook.h constants (build 13300582).
HASH_DITHER = '0x42a726aa'
HASH_SUIT = '0x2967e719'
EXCLUDED_HASHES = frozenset({HASH_DITHER, HASH_SUIT})
HASH_LIGHT_COLOUR = '0x4358c509'
HASH_LIGHT_INTENSITY = '0x381eb25b'
HASH_BOTTOM_COLOUR = '0x978e0a1'
HASH_BOTTOM_COLOUR_PAD = '0x0978e0a1'
HASH_BOTTOM_INTENSITY = '0x2b11751d'
BOTTOM_HASH_INTS = frozenset({0x0978e0a1, 0x2b11751d})
LIGHT_HASH_INTS = frozenset({0x4358c509, 0x381eb25b})
ALL_PARTS = 0x1ff   # 511: wire sentinel; gamePart() passes 0xffffffff to native calls
MAX_VARIATIONS = 3   # mod/gearlook.h MaxVariations: the variations one piece carries on the wire
MAX_VARS = 6         # mod/gearlook.h MaxVars: the shader variables one piece carries on the wire

# mod/gearlook.cpp lightOf(Tier) raw values (encoded through IEEE-754 binary16 on the wire).
TIER_LIGHT_RAW = {
    'calm': dict(rgb=(1.0, 0.55, 0.15), intensity=1.0),
    'uneasy': dict(rgb=(1.0, 0.30, 0.05), intensity=1.5),
    'stressed': dict(rgb=(1.0, 0.04, 0.02), intensity=2.5),
    'not working': dict(rgb=(0.0, 0.0, 0.0), intensity=0.0),
}


MEET = ((1145, 295, 165), (1148, 295, 165))   # s0, s1: open ground in map area 100 (group_play_smoke)


def half_round(value):
    """Round a float through IEEE-754 binary16, matching mod::gearlook::toHalf / fromHalf."""
    f = float(value)
    if not math.isfinite(f) or abs(f) > 65504.0:
        raise ValueError(f'value outside half-float range: {value}')
    return struct.unpack('<e', struct.pack('<e', f))[0]


def bb_tier(pct, has_pod=True, black=False, previous='calm'):
    """Exact mod::gearlook::tierOf rules (hysteresis 35/30 and 70/65 percent)."""
    if not has_pod or black:
        return 'not working'
    if pct is None or int(pct) == 0xff:
        return 'calm'
    p = int(pct)
    if p >= 70 or (previous == 'stressed' and p >= 65):
        return 'stressed'
    if p >= 35 or (previous in ('uneasy', 'stressed') and p >= 30):
        return 'uneasy'
    return 'calm'


def expected_bb_light(tier):
    """Expected LightColor (3 floats) and LightIntensity (1 float) on a pod copy for TIER, after half-float encoding."""
    raw = TIER_LIGHT_RAW[tier]
    return dict(
        tier=tier,
        rgb=[round(half_round(x), 4) for x in raw['rgb']],
        intensity=round(half_round(raw['intensity']), 4),
    )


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
        raise ValueError('GEARLOOKS_SAVE: NAME, or NAME --only SAVE (letters, digits, underscore, dot or dash)')
    if per_slot:
        out.append('--per-slot')
    return out


def parse_apply_slots(text):
    """Guarded opt-in receiver apply setting. Default off (empty tuple) preserves others_gearlooks_apply=False."""
    raw = str(text or '0').strip().lower()
    if raw in ('', '0', 'off', 'false', 'passive', 'none'):
        return ()
    if raw in ('1', 'on', 'true', 'receiver', 's1'):
        return (1,)
    if raw in ('both', '0,1', 'all'):
        return (0, 1)
    raise ValueError('GEARLOOKS_APPLY must be 0/off/passive (default), 1/receiver/s1, or both')


def parse_stress_pad(text):
    """Optional pipe-separated validated pad.script lines for a supported physical stress trigger; empty = none."""
    raw = str(text or '').strip()
    if not raw:
        return []
    lines = [p.strip() for p in raw.split('|')]
    if any(not line for line in lines):
        raise ValueError('GEARLOOKS_STRESS_PAD must not contain empty segments')
    for line in lines:
        if not all(32 <= ord(ch) < 127 for ch in line):
            raise ValueError('GEARLOOKS_STRESS_PAD lines must be printable ASCII')
        low = line.lower()
        for forbidden in ('writeprocessmemory', 'memwrite', 'looks_read', 'setstress', 'bbstress'):
            if forbidden in low:
                raise ValueError(f'GEARLOOKS_STRESS_PAD may only hold pad.script input lines, not {forbidden}')
    return lines


def parse_bool_flag(text, env_name):
    raw = str(text or '0').strip().lower()
    if raw in ('', '0', 'off', 'false'):
        return False
    if raw in ('1', 'on', 'true'):
        return True
    raise ValueError(f'{env_name} must be 0 or 1')


def settings(env=None):
    """Scenario settings from the environment; invalid values are refused before any live action."""
    env = os.environ if env is None else env
    baseline = parse_baseline(env.get('GEARLOOKS_SAVE', DEFAULT_SAVE), allow_per_slot=True)
    raw_s0 = env.get('GEARLOOKS_SAVE_S0', '').strip()
    raw_s1 = env.get('GEARLOOKS_SAVE_S1', '').strip()
    base_plain = [b for b in baseline if b != '--per-slot']
    if raw_s0 or raw_s1:
        b0 = parse_baseline(raw_s0, allow_per_slot=False) if raw_s0 else list(base_plain)
        b1 = parse_baseline(raw_s1, allow_per_slot=False) if raw_s1 else list(base_plain)
        per_slot_explicit = True
    else:
        b0 = list(base_plain)
        b1 = ([f'{base_plain[0]}-s1', *base_plain[1:]] if '--per-slot' in baseline else list(base_plain))
        per_slot_explicit = False
    apply_slots = parse_apply_slots(env.get('GEARLOOKS_APPLY', '0'))
    stress_pad = parse_stress_pad(env.get('GEARLOOKS_STRESS_PAD', ''))
    require_art = parse_bool_flag(env.get('GEARLOOKS_REQUIRE_ART', '0'), 'GEARLOOKS_REQUIRE_ART')
    require_stress = parse_bool_flag(env.get('GEARLOOKS_REQUIRE_STRESS_CHANGE', '0'), 'GEARLOOKS_REQUIRE_STRESS_CHANGE')
    try:
        bbwatch_s = float(env.get('GEARLOOKS_BBWATCH_S', '6'))
        wait_s = float(env.get('GEARLOOKS_WAIT_S', '45'))
        hold_s = float(env.get('GEARLOOKS_HOLD_S', '10'))
        step_s = float(env.get('GEARLOOKS_STEP_S', '3'))
    except (TypeError, ValueError):
        raise ValueError('GEARLOOKS_*_S timings must be numbers')
    if not 2 <= bbwatch_s <= 60:
        raise ValueError('GEARLOOKS_BBWATCH_S must be 2..60')
    if not 10 <= wait_s <= 180:
        raise ValueError('GEARLOOKS_WAIT_S must be 10..180')
    if not 5 <= hold_s <= 90:
        raise ValueError('GEARLOOKS_HOLD_S must be 5..90')
    if not 1 <= step_s <= 15:
        raise ValueError('GEARLOOKS_STEP_S must be 1..15')
    return dict(
        baseline=baseline,
        baseline_s0=b0,
        baseline_s1=b1,
        per_slot_explicit=per_slot_explicit,
        apply_slots=list(apply_slots),
        mode='apply' if apply_slots else 'passive',
        stress_pad=stress_pad,
        require_art=require_art,
        require_stress_change=require_stress,
        bbwatch_s=bbwatch_s,
        wait_s=wait_s,
        hold_s=hold_s,
        step_s=step_s,
    )


def plan_extra():
    s = settings()
    apply_slots = s['apply_slots']
    steps = [
        'both: launch on one loopback server with others_gear and others_gearlooks on; '
        + (f'others_gearlooks_apply on for slots {apply_slots} only' if apply_slots
           else 'others_gearlooks_apply off on both copies (preserving apply defaults)'),
        'both: discover partner body addresses with read-only puppet.cargo gear 9 (GEARBODY player ID body DEC)',
        'both: bounded read-only looks_read.py gearlooks BODY_HEX snapshot (worn gear, ArtParts variations, '
        'resourcesOf held variation pools, live shader vars, BB stress, visual table vs ArtParts light candidates, '
        'and partner body pod copy)',
        f's0: bounded read-only looks_read.py bbwatch {s["bbwatch_s"]:g} observation separating inside LightColor/'
        'LightIntensity (0x4358c509/0x381eb25b) from static BottomLightColor/BottomLightIntensity (0x0978e0a1/0x2b11751d)',
        'passive inventory/reference comparison: match s0/s1 worn pieces by (helper, ordinal), check ArtParts variation '
        'differences and receiver resourcesOf resolvability, check BB stress tiers and apply-off control (zero native writes)',
        'both: wait for a stable identified partner body and semantically stable native appearance, and match send/'
        'would-apply receipts to the settled sender counts, before each distinct control snapshot; report a body or '
        'appearance that never settles as inconclusive (zero writes and a change between settled views stay failures)',
        'both: report the exact pod guard (component count/vtable plus inventory vtable/owner, pod_guard, '
        'pod_component_count, inventory_verified) and the porter\'s verified loaded gear_pod',
    ]
    if apply_slots:
        steps.extend([
            f'opted-in receiver(s) {apply_slots}: require GEARLOOK native calls checked (clean skip on GEARLOOK unavailable)',
            'opted-in receiver(s): verify ArtParts variation and non-dither shader-var transfer when distinct gear baselines '
            'exist, reporting unresolved variations or identical baselines without memory mutation',
            'opted-in receiver(s): verify actual internal LightColor (0x4358c509) and LightIntensity (0x381eb25b) on '
            'partner body_pod match expected half-float tier values while BottomLight* stays untouched',
            (f's0: run explicit GEARLOOKS_STRESS_PAD ({len(s["stress_pad"])} pad lines) during bbwatch and verify receiver '
             'pod LightColor/LightIntensity update if stress crosses a tier threshold'
             if s['stress_pad']
             else 'physical BB stress change: no stress setter invented; verify two-tier baseline if present, else record '
                  'exact missing GEARLOOKS_STRESS_PAD input and/or two-tier save baseline and skip stress-change check'),
            f'dwell {s["hold_s"]:g} s (step {s["step_s"]:g} s): re-read receiver pod and verified gear copies to prove persistence',
        ])
    else:
        steps.append('passive mode (default): skip guarded receiver apply verification; set GEARLOOKS_APPLY=1 to opt in')
    steps.append('ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored')
    return dict(
        settings=s,
        mode=s['mode'],
        apply=dict(others_gearlooks_apply=list(apply_slots)),
        writes_game=bool(apply_slots),
        live_verified=False,
        copies=2,
        baseline=' '.join(s['baseline']),
        baseline_s0=' '.join(s['baseline_s0']),
        baseline_s1=' '.join(s['baseline_s1']),
        stress_staging=dict(
            pad=list(s['stress_pad']),
            supported_path=bool(s['stress_pad']),
            no_stress_setter_invented=True,
            missing_if_unset=(
                'GEARLOOKS_STRESS_PAD (validated pad.script sequence for a physical fall/BT/timefall stress trigger) '
                'or two known checkpoints at distinct BB stress tiers (<35% calm vs >=35% uneasy / >=70% stressed) '
                'via GEARLOOKS_SAVE_S0 / GEARLOOKS_SAVE_S1 or GEARLOOKS_SAVE="NAME --per-slot"'
            ),
        ),
        steps=steps,
        findings=[
            'passive_comparison (s0 vs s1 worn gear, ArtParts variations, receiver resourcesOf resolvability, shader vars, BB tiers)',
            'bb_reference (visual table vs local pod ArtParts vs partner body_pod LightColor/LightIntensity and BottomLight*)',
            'bbwatch (bounded read-only first/last/changed stress and candidate light snapshot)',
            'apply_off_control (zero native gearlook writes and would-apply log proof on apply-off copies)',
            'control_staging (stable identified body + semantic appearance, receipt freshness, natural instability is inconclusive)',
            'pod_guard (exact isPodEntity/readBb guard, pod_guard/pod_component_count/inventory_verified, verified gear_pod)',
            'receiver_art_verification (opt-in GEARLOOKS_APPLY=1: ArtParts variation & shader var match or exact baseline blocker)',
            'receiver_bb_light_verification (opt-in GEARLOOKS_APPLY=1: internal LightColor/LightIntensity match and BottomLight isolation)',
            'physical_stress_change (verified live transition / two-tier baseline, or exact missing input/baseline skip)',
        ],
    )


# ---- Log parsers ----------------------------------------------------------------------------------------------------
def _norm_hex(text):
    return hex(int(str(text), 16))


def readiness(text):
    """Newest GEARLOOK native-call readiness line: kind 'on' or 'unavailable', else None."""
    matches = list(re.finditer(r'^GEARLOOK (native calls checked|unavailable:.*)$', text, re.M))
    if not matches:
        return None
    line = matches[-1].group(0)
    if line.startswith('GEARLOOK native calls checked'):
        return dict(kind='on', detail='', line=line)
    detail = line.split(':', 1)[1].strip() if ':' in line else ''
    return dict(kind='unavailable', detail=detail, line=line)


def sending_lines(text):
    """All `GEARLOOK sending N pieces with something to say[, BB P percent]` lines."""
    out = []
    pat = re.compile(r'^GEARLOOK sending (\d+) pieces with something to say(?:, BB (\d+|\?) percent)?$', re.M)
    for m in pat.finditer(text):
        bb_raw = m.group(2)
        out.append(dict(
            pieces=int(m.group(1)),
            bb_present=bb_raw is not None,
            bb_pct=None if bb_raw in (None, '?') else int(bb_raw),
            line=m.group(0),
        ))
    return out


def would_apply_lines(text, player_id):
    """All apply-off `GEARLOOK player ID shows ... (T copies found; would apply; others_gearlooks_apply is off)` lines."""
    out = []
    pat = re.compile(
        rf'^GEARLOOK player {int(player_id)} shows (\d+) variations and (\d+) variables on (\d+) pieces'
        r'(?:, BB (\d+|\?) percent)? \((\d+) copies found; would apply; others_gearlooks_apply is off\)$',
        re.M,
    )
    for m in pat.finditer(text):
        bb_raw = m.group(4)
        out.append(dict(
            variations=int(m.group(1)),
            variables=int(m.group(2)),
            pieces=int(m.group(3)),
            bb_present=bb_raw is not None,
            bb_pct=None if bb_raw in (None, '?') else int(bb_raw),
            copies=int(m.group(5)),
            line=m.group(0),
        ))
    return out


def bb_tier_events(text, player_id):
    """All `GEARLOOK player ID BB P percent, TIER` lines (logged on apply-on receivers)."""
    out = []
    pat = re.compile(
        rf'^GEARLOOK player {int(player_id)} BB (\d+|\?) percent, (calm|uneasy|stressed|not working)$',
        re.M,
    )
    for m in pat.finditer(text):
        raw = m.group(1)
        out.append(dict(pct=None if raw == '?' else int(raw), tier=m.group(2), line=m.group(0)))
    return out


def variation_events(text, player_id):
    """All variation add/remove/unresolved lines logged by Dressers for PLAYER_ID."""
    out = []
    pat = re.compile(
        rf'^GEARLOOK player {int(player_id)} variation (0x[0-9a-fA-F]+) '
        r'(?:(added to|removed from) piece (\d+)(?: \(component already gone\))?'
        r'|on piece (\d+) is not held by this game; left out)$',
        re.M,
    )
    for m in pat.finditer(text):
        gid = _norm_hex(m.group(1))
        if m.group(2):
            action = 'added' if m.group(2) == 'added to' else 'removed'
            piece = int(m.group(3))
        else:
            action = 'unresolved'
            piece = int(m.group(4))
        out.append(dict(action=action, guid_id=gid, piece=piece, line=m.group(0)))
    return out


def variable_events(text, player_id):
    """All `GEARLOOK player ID variable 0xHEX part PART set on piece PIECE` lines."""
    out = []
    pat = re.compile(
        rf'^GEARLOOK player {int(player_id)} variable (0x[0-9a-fA-F]+) part (\d+) set on piece (\d+)$',
        re.M,
    )
    for m in pat.finditer(text):
        out.append(dict(hash=_norm_hex(m.group(1)), part=int(m.group(2)), piece=int(m.group(3)), line=m.group(0)))
    return out


def left_to_game(text, player_id):
    """{(piece, 'hash:part')} the mod gave up on: `... does not stay on piece P: left to the game` (gearlook.h MostLost)."""
    return {(int(m.group(3)), f'{_norm_hex(m.group(1))}:{int(m.group(2))}') for m in re.finditer(
        rf'^GEARLOOK player {int(player_id)} variable (0x[0-9a-fA-F]+) part (\d+) does not stay on piece (\d+): left to the game$',
        text, re.M)}


def native_write_lines(text):
    """Any GEARLOOK line indicating native call pinning or a native variation/shader-var write."""
    pat = re.compile(
        r'^GEARLOOK (?:native calls checked|player \d+ (?:variation 0x[0-9a-fA-F]+ (?:added to|removed from) piece \d+|'
        r'variable 0x[0-9a-fA-F]+ part \d+ set on piece \d+)).*$',
        re.M,
    )
    return [m.group(0) for m in pat.finditer(text)]


def gearbody_address(text, player_id):
    """Newest non-zero decimal body address from `GEARBODY player ID body DEC` (read-only `gear 9`), or None."""
    rows = re.findall(rf'^GEARBODY player {int(player_id)} body (\d+)$', text, re.M)
    for raw in reversed(rows):
        addr = int(raw)
        if addr > 0:
            return addr
    return None


CREEP_STEP = 0.06   # gearlook.h CreepStep (0.05): a value that creeps is sent a step at a time, so the copy may be that far behind


# ---- Read-only comparison and verification helpers ------------------------------------------------------------------
def floats_close(a, b, eps=1e-2):
    return len(a) == len(b) and all(abs(float(x) - float(y)) <= eps for x, y in zip(a, b))


def piece_signature(piece_row):
    """Normalized ArtParts appearance of one gear piece (excluding camera dither and suit colour)."""
    variations = sorted({_norm_hex(v['guid_id']) for v in ((piece_row or {}).get('variations') or []) if v.get('guid_id')})
    vars_map = {}
    for entry_row in (piece_row or {}).get('shader_vars') or []:
        raw_h = entry_row.get('hash')
        if not raw_h:
            continue
        h = _norm_hex(raw_h)
        if entry_row.get('excluded') or h in EXCLUDED_HASHES:
            continue
        part = int(entry_row.get('part', ALL_PARTS))
        vals = [round(float(x), 4) for x in (entry_row.get('floats') or [])]
        if vals and all(math.isfinite(x) for x in vals):
            vars_map[f'{h}:{part}'] = vals
    return dict(variations=variations, vars=vars_map, non_empty=bool(variations or vars_map))


def _by_key(gear_rows, only_worn=False):
    out = {}
    for row in gear_rows or []:
        if only_worn and row.get('worn_index') is None:
            continue
        helper = row.get('helper')
        ordinal = row.get('ordinal')
        if helper and ordinal is not None:
            key = (helper, int(ordinal))
            out.setdefault(key, row)
    return out


def piece_key(row):
    """(helper, ordinal) naming one gear piece, or None for a row the readers could not identify."""
    helper, ordinal = (row or {}).get('helper'), (row or {}).get('ordinal')
    if not helper or ordinal is None:
        return None
    return (helper, int(ordinal))


def sent_looks_summary(snap):
    """The counts the sender's own mod logs for one stable snapshot (`GEARLOOK sending P pieces...` and
    `GEARLOOK player N shows V variations and S variables on P pieces`): worn pieces with something to say, and
    per piece the variations and shader variables the wire carries (mod/gearlook.cpp readPiece caps them at
    MaxVariations/MaxVars)."""
    pieces = variations = variables = 0
    for row in (snap or {}).get('porter_gear') or []:
        if row.get('worn_index') is None:
            continue
        sig = piece_signature(row)
        if not sig['non_empty']:
            continue
        pieces += 1
        variations += min(len(sig['variations']), MAX_VARIATIONS)
        # The pod's four light values are not sent (the BB's stress is), so they are not counted.
        sent = [k for k in sig['vars'] if not (row.get('is_pod')
                and int(k.split(':', 1)[0], 16) in (LIGHT_HASH_INTS | BOTTOM_HASH_INTS))]
        variables += min(len(sent), MAX_VARS)
    bb = (snap or {}).get('bb') or {}
    pct = bb.get('percent') if bb.get('pod_is_pod') else None
    return dict(pieces=pieces, variations=variations, variables=variables, bb_pct=pct)


def receipt_matches_snapshot(receipt, summary):
    """A logged send/would-apply row describes SUMMARY (a stabilized sender's looks). Comparing the counts keeps an
    older row left in the cumulative log from being taken as this baseline's receipt. BB presence is not compared:
    the sender's pod readability is a separate check."""
    if not receipt or not summary:
        return False
    if receipt.get('pieces') != summary.get('pieces'):
        return False
    if 'variations' in receipt and receipt.get('variations') != summary.get('variations'):
        return False
    if 'variables' in receipt and receipt.get('variables') != summary.get('variables'):
        return False
    return True


def newest_matching_receipt(receipts, summary):
    """The newest receipt whose counts describe SUMMARY, or None."""
    for receipt in reversed(receipts or []):
        if receipt_matches_snapshot(receipt, summary):
            return receipt
    return None


def semantic_appearance(snap):
    """The native appearance an apply-off control must leave unchanged, normalized so memory the mod never touches
    (camera dither, suit colour, the pod's stress-driven inside light) cannot make a settled view look unstable.
    Body gear is keyed by (helper, ordinal); the partner body pod's ArtParts candidates keep both light pairs."""
    gear = []
    for row in (snap or {}).get('body_gear') or []:
        key = piece_key(row)
        if key is None:
            continue
        sig = piece_signature(row)
        pod_light = bool(row.get('is_pod'))
        vars_rows = []
        for name, vals in sorted(sig['vars'].items()):
            if pod_light and int(name.split(':', 1)[0], 16) in (LIGHT_HASH_INTS | BOTTOM_HASH_INTS):
                continue
            vars_rows.append({'key': name, 'floats': [round(float(x), 4) for x in vals]})
        gear.append({'helper': key[0], 'ordinal': key[1],
                     'variations': list(sig['variations']), 'vars': vars_rows})
    gear.sort(key=lambda row: (row['helper'], row['ordinal']))
    body_pod = (snap or {}).get('body_pod')
    pod = None
    if body_pod:
        cands = body_pod.get('bb_candidates') or {}
        pod = {}
        for name in ('light', 'bottom'):
            pod[name] = {}
            for role, row in (cands.get(name) or {}).items():
                pod[name][role] = {'present': bool(row.get('present')), 'part': row.get('part'),
                                   'count': row.get('count'),
                                   'floats': [round(float(x), 4) for x in (row.get('floats') or [])]}
    return {'address': (snap or {}).get('body'), 'gear': gear, 'body_pod': pod}


def appearance_diff(before, after):
    """The semantic-appearance keys that differ between two snapshots (empty: identical)."""
    out = {}
    if (before or {}).get('address') != (after or {}).get('address'):
        out['body_address'] = {'before': (before or {}).get('address'), 'after': (after or {}).get('address')}
    bg = {(row['helper'], row['ordinal']): row for row in (before or {}).get('gear') or []}
    ag = {(row['helper'], row['ordinal']): row for row in (after or {}).get('gear') or []}
    for key in sorted(set(bg) | set(ag)):
        if bg.get(key) != ag.get(key):
            out[f'gear:{key[0]}#{key[1]}'] = {'before': bg.get(key), 'after': ag.get(key)}
    if (before or {}).get('body_pod') != (after or {}).get('body_pod'):
        out['body_pod'] = {'before': (before or {}).get('body_pod'), 'after': (after or {}).get('body_pod')}
    return out


def _address(value):
    """An entity address as an int: discover_body returns decimal, a snapshot carries hex text."""
    if value is None or value == '':
        return None
    if isinstance(value, int):
        return value
    text = str(value)
    return int(text, 16) if text.lower().startswith('0x') else int(text)


def body_identified(snap, body):
    """One read shows the expected partner body with at least one helper-named gear child. An address alone can
    outlive the streamed body or point at a body that is still being built."""
    if not snap:
        return False
    raw, want = _address(snap.get('body')), _address(body)
    if want is not None and raw is not None and raw != want:
        return False
    return any(piece_key(row) is not None and row.get('entity') for row in (snap.get('body_gear') or []))


def _appearance_digest(appearance):
    if appearance is None:
        return None
    return hashlib.sha256(json.dumps(appearance, sort_keys=True).encode()).hexdigest()[:12]


def observation_summary(observations):
    """A compact record of a stabilization wait: how many reads, how many identified the body, and the distinct
    semantic-appearance digests (more than one means the game was still changing on its own)."""
    observations = list(observations or [])
    digests = [_appearance_digest(o.get('appearance')) for o in observations]
    seen = [d for d in digests if d is not None]
    return dict(count=len(observations),
                identified=sum(1 for o in observations if o.get('identified')),
                distinct_appearances=len(set(seen)),
                digests=digests)


def settle_body_appearance(read_once, body, stable_reads=2, timeout=8.0, interval=0.5):
    """Read until the expected partner body is identified and its semantic native appearance is unchanged across
    STABLE_READS consecutive reads (or TIMEOUT elapses). Returns (snapshot, stable, observations). Everything a game
    does while it finishes streaming is recorded only; it is never promoted to a mod mutation."""
    started = time.monotonic()
    previous, run, observations, snap = None, 0, [], None
    while True:
        snap = read_once()
        appearance = semantic_appearance(snap) if body_identified(snap, body) else None
        identified = appearance is not None if snap is not None else False
        observations.append(dict(identified=identified, appearance=appearance))
        if identified and appearance == previous:
            run += 1
        else:
            run = 1 if identified else 0
        previous = appearance
        if run >= stable_reads:
            return snap, True, observations
        if time.monotonic() - started >= timeout:
            return snap, False, observations
        time.sleep(interval)


def _compare_direction(sender_snap, rx_snap):
    """Passive inventory/reference comparison for sender -> receiver worn gear pieces."""
    sender_worn = _by_key((sender_snap or {}).get('porter_gear'), only_worn=True)
    rx_local = _by_key((rx_snap or {}).get('porter_gear'), only_worn=False)
    rx_copies = _by_key((rx_snap or {}).get('body_gear'), only_worn=False)
    rx_porter_held = {_norm_hex(x) for x in ((rx_snap or {}).get('porter_held_variation_ids') or [])}

    pieces = []
    distinct_resolvable = []
    distinct_unresolved = []
    distinct_vars = []
    for (helper, ordinal), s_row in sorted(sender_worn.items(), key=lambda item: item[1]['worn_index']):
        local_row = rx_local.get((helper, ordinal))
        copy_row = rx_copies.get((helper, ordinal))
        if copy_row is not None and bool(copy_row.get('is_pod')) != bool(s_row.get('is_pod')):
            # Two pieces at one helper (the pod and its holder): the body lists its copies in another order.
            copy_row = next((r for (h, _), r in sorted(rx_copies.items()) if h == helper and bool(r.get('is_pod')) == bool(s_row.get('is_pod'))), copy_row)
        sig_s = piece_signature(s_row)
        sig_local = piece_signature(local_row)
        sig_copy = piece_signature(copy_row)
        pool = set(rx_porter_held)
        for src in (local_row, copy_row):
            pool.update(_norm_hex(x) for x in ((src or {}).get('held_variation_ids') or []))
        wanted_vars = sig_s['variations']
        local_vars = sig_local['variations']
        missing_from_local = [gid for gid in wanted_vars if gid not in local_vars]
        resolvable = [gid for gid in missing_from_local if gid in pool]
        unresolved = [gid for gid in missing_from_local if gid not in pool]
        variations_differ = wanted_vars != local_vars
        # Shader-var differences on non-pod pieces (pod inside light is driven by BB stress, checked separately).
        s_nonpod_vars = {k: v for k, v in sig_s['vars'].items()
                         if not (s_row.get('is_pod') and int(k.split(':', 1)[0], 16) in (LIGHT_HASH_INTS | BOTTOM_HASH_INTS))}
        l_nonpod_vars = {k: v for k, v in sig_local['vars'].items()
                         if not (s_row.get('is_pod') and int(k.split(':', 1)[0], 16) in (LIGHT_HASH_INTS | BOTTOM_HASH_INTS))}
        vars_differ = bool(s_nonpod_vars) and (
            set(s_nonpod_vars) != set(l_nonpod_vars)
            or any(not floats_close(s_nonpod_vars[k], l_nonpod_vars[k]) for k in s_nonpod_vars if k in l_nonpod_vars)
        )
        entry_cmp = dict(
            worn_index=s_row['worn_index'],
            helper=helper,
            ordinal=ordinal,
            is_pod=bool(s_row.get('is_pod')),
            receiver_local_found=local_row is not None,
            receiver_copy_found=copy_row is not None,
            sender_signature=sig_s,
            receiver_local_signature=sig_local,
            receiver_copy_signature=sig_copy,
            variations_differ=variations_differ,
            resolvable_missing_variations=resolvable,
            unresolved_missing_variations=unresolved,
            shader_vars_differ=vars_differ,
        )
        pieces.append(entry_cmp)
        if variations_differ and copy_row is not None:
            if unresolved:
                distinct_unresolved.append(entry_cmp)
            else:
                distinct_resolvable.append(entry_cmp)
        if vars_differ and copy_row is not None:
            distinct_vars.append(entry_cmp)
    return dict(
        worn_count=len(pieces),
        pieces=pieces,
        distinct_resolvable_variations=[dict(worn_index=p['worn_index'], helper=p['helper'], ordinal=p['ordinal'])
                                        for p in distinct_resolvable],
        distinct_unresolved_variations=[dict(worn_index=p['worn_index'], helper=p['helper'], ordinal=p['ordinal'],
                                             unresolved=p['unresolved_missing_variations'])
                                        for p in distinct_unresolved],
        distinct_shader_vars=[dict(worn_index=p['worn_index'], helper=p['helper'], ordinal=p['ordinal'])
                              for p in distinct_vars],
    )


def _bb_summary(snap):
    bb = (snap or {}).get('bb') or {}
    vis = (bb.get('visual') or {}).get('candidates') or {}
    art = (bb.get('art') or {}).get('candidates') or {}
    has_pod = bool(bb.get('pod_is_pod'))
    black = bool((snap or {}).get('bb_black_raw_unverified'))
    pct = bb.get('percent')
    tier = bb_tier(pct, has_pod=has_pod, black=black) if has_pod else None
    body_pod = (snap or {}).get('body_pod')
    return dict(
        stress=bb.get('stress'),
        max=bb.get('max'),
        percent=pct,
        pod=bb.get('pod'),
        pod_is_pod=has_pod,
        # The exact pod guard's verdict: a nonzero inventory pointer that fails the component/vtable test is not a
        # pod, while gear_pod is the porter's own loaded child that does carry a DSBBPodComponent.
        pod_guard=bb.get('pod_guard'),
        params_verified=bb.get('params_verified'),
        inventory_verified=bb.get('inventory_verified'),
        pod_component_count=bb.get('pod_component_count'),
        pod_matching_components=bb.get('pod_matching_components'),
        gear_pod=bb.get('gear_pod'),
        gear_pod_is_pod=bool(bb.get('gear_pod_is_pod')),
        black_raw_unverified=(snap or {}).get('bb_black_raw_unverified'),
        expected_tier=tier,
        expected_light=expected_bb_light(tier) if tier else None,
        visual_light_present=bool((vis.get('light') or {}).get('colour', {}).get('present')
                                  and (vis.get('light') or {}).get('intensity', {}).get('present')),
        visual_bottom_present=bool((vis.get('bottom') or {}).get('colour', {}).get('present')
                                   and (vis.get('bottom') or {}).get('intensity', {}).get('present')),
        local_art_light_present=bool((art.get('light') or {}).get('colour', {}).get('present')
                                     and (art.get('light') or {}).get('intensity', {}).get('present')),
        local_art_bottom_present=bool((art.get('bottom') or {}).get('colour', {}).get('present')
                                      and (art.get('bottom') or {}).get('intensity', {}).get('present')),
        body_pod_found=body_pod is not None,
        body_pod_entity=body_pod.get('entity') if body_pod else None,
        body_pod_candidates=body_pod.get('bb_candidates') if body_pod else None,
    )


def inventory_reference_comparison(snap0, snap1):
    """Bounded passive comparison of both copies' worn gear, held variation pools, partner copies and BB light tables."""
    s0_to_s1 = _compare_direction(snap0, snap1)
    s1_to_s0 = _compare_direction(snap1, snap0)
    bb0 = _bb_summary(snap0)
    bb1 = _bb_summary(snap1)
    bb_ready_s0_to_s1 = bool(bb0['pod_is_pod'] and bb0['percent'] is not None and bb1['body_pod_found'])
    bb_ready_s1_to_s0 = bool(bb1['pod_is_pod'] and bb1['percent'] is not None and bb0['body_pod_found'])
    tiers_differ = bool(bb0['expected_tier'] and bb1['expected_tier'] and bb0['expected_tier'] != bb1['expected_tier'])

    has_resolvable_art = bool(s0_to_s1['distinct_resolvable_variations'] or s0_to_s1['distinct_shader_vars'])
    has_unresolved_art = bool(s0_to_s1['distinct_unresolved_variations'])
    missing_art_baseline = None
    if not has_resolvable_art and not has_unresolved_art:
        missing_art_baseline = (
            'both copies hold identical worn-gear ArtParts variations and non-dither shader variables; '
            'capture two checkpoints with different backpack paint, rain cover level, or shield variation and pass '
            'GEARLOOKS_SAVE="NAME --per-slot" or GEARLOOKS_SAVE_S0 / GEARLOOKS_SAVE_S1'
        )
    return dict(
        s0_to_s1=s0_to_s1,
        s1_to_s0=s1_to_s0,
        bb=dict(
            s0=bb0,
            s1=bb1,
            ready_s0_to_s1=bb_ready_s0_to_s1,
            ready_s1_to_s0=bb_ready_s1_to_s0,
            tiers_differ=tiers_differ,
        ),
        staging=dict(
            has_distinct_resolvable_art=has_resolvable_art,
            has_distinct_unresolved_art=has_unresolved_art,
            has_bb_pod_and_stress=bb_ready_s0_to_s1,
            has_distinct_bb_tiers=tiers_differ,
            missing_art_baseline=missing_art_baseline,
        ),
    )


def verify_apply_off_control(rx_text, before_snap, after_snap, peer_id, expect_would_apply=True,
                             before_stable=True, after_stable=True, receipt_fresh=None,
                             before_observations=None, after_observations=None):
    """Prove an apply-off copy made zero native gear-look writes, logged would-apply, and kept its copies unchanged.

    Zero-write and mutation detection stay strict: any native gear-look write or any change between two *stable*
    semantic appearances fails. A game that was still streaming while the controls were sampled, or a receipt that does
    not describe the settled sender, cannot be attributed to the mod (apply is off), so it is reported as inconclusive
    instead of failing."""
    writes = native_write_lines(rx_text)
    would = would_apply_lines(rx_text, peer_id)
    before_app = semantic_appearance(before_snap)
    after_app = semantic_appearance(after_snap)
    changes = appearance_diff(before_app, after_app)
    before_pod = ((before_snap or {}).get('body_pod') or {}).get('bb_candidates')
    after_pod = ((after_snap or {}).get('body_pod') or {}).get('bb_candidates')
    before_vars = {piece_key(r): tuple(piece_signature(r)['variations'])
                   for r in ((before_snap or {}).get('body_gear') or []) if piece_key(r)}
    after_vars = {piece_key(r): tuple(piece_signature(r)['variations'])
                  for r in ((after_snap or {}).get('body_gear') or []) if piece_key(r)}
    pod_unchanged = (before_pod == after_pod)
    vars_unchanged = (before_vars == after_vars)
    zero = len(writes) == 0
    would_ok = (not expect_would_apply) or bool(would)
    stable = bool(before_stable and after_stable)

    why = []
    if not zero:
        status = 'failed'
        why.append(f'unexpected native gearlook write(s) while apply is off: {writes[:3]}')
    elif not would_ok:
        status = 'failed'
        why.append(f'no `GEARLOOK player {peer_id} shows ... would apply; others_gearlooks_apply is off` line logged')
    elif expect_would_apply and receipt_fresh is False:
        status = 'inconclusive'
        why.append('no send/would-apply receipt describes the settled sender looks (stale or missing receipt); '
                   'the control was not shown to cover this baseline')
    elif not stable:
        status = 'inconclusive'
        why.append('the partner body or its native appearance did not settle before both control snapshots; '
                   'the game was still changing on its own and no mod write can be attributed')
    elif changes:
        status = 'failed'
        why.append('the settled partner native appearance changed while apply is off: ' + ', '.join(sorted(changes)))
    else:
        status = 'passed'

    return dict(
        ok=status == 'passed',
        status=status,
        inconclusive=status == 'inconclusive',
        zero_native_writes=zero,
        native_writes=writes,
        would_apply_logged=bool(would),
        would_apply_count=len(would),
        body_pod_unchanged=pod_unchanged,
        body_variations_unchanged=vars_unchanged,
        appearance_unchanged=not changes,
        appearance_changes=sorted(changes),
        before_stable=bool(before_stable),
        after_stable=bool(after_stable),
        receipt_fresh=receipt_fresh,
        before_observations=observation_summary(before_observations),
        after_observations=observation_summary(after_observations),
        why='; '.join(why),
    )


def verify_receiver_art_variations(comparison_after, rx_text, sender_id, direction='s0_to_s1'):
    """Verify opted-in receiver ArtParts variations and non-dither shader vars against sender's worn pieces."""
    side = comparison_after[direction]
    pieces = side['pieces']
    var_logs = variation_events(rx_text, sender_id)
    sv_logs = variable_events(rx_text, sender_id)
    given_up = left_to_game(rx_text, sender_id)

    checked_variations = []
    unresolved_reports = []
    checked_vars = []
    failures = []

    for p in pieces:
        if not p['receiver_copy_found']:
            continue
        idx = p['worn_index']
        sig_s = p['sender_signature']
        sig_local = p['receiver_local_signature']
        sig_copy = p['receiver_copy_signature']

        if p['variations_differ']:
            if p['unresolved_missing_variations']:
                # Mod must log unresolved and MUST NOT strip existing variations from the receiver copy.
                logged_unres = {e['guid_id'] for e in var_logs if e['action'] == 'unresolved' and e['piece'] == idx}
                missing_logs = [g for g in p['unresolved_missing_variations'] if g not in logged_unres]
                kept_existing = set(sig_local['variations']).issubset(set(sig_copy['variations']))
                row = dict(
                    worn_index=idx, helper=p['helper'], ordinal=p['ordinal'],
                    unresolved=p['unresolved_missing_variations'],
                    logged_unresolved=sorted(logged_unres),
                    kept_existing_variations=kept_existing,
                    ok=(not missing_logs and kept_existing),
                )
                unresolved_reports.append(row)
                if missing_logs:
                    failures.append(f'piece {idx} ({p["helper"]}): unresolved variation(s) {missing_logs} not logged')
                if not kept_existing:
                    failures.append(f'piece {idx} ({p["helper"]}): existing variations stripped despite unresolved variation')
            else:
                matches_sender = (sig_copy['variations'] == sig_s['variations'])
                differs_from_local = (sig_copy['variations'] != sig_local['variations'])
                row = dict(
                    worn_index=idx, helper=p['helper'], ordinal=p['ordinal'],
                    sender_variations=sig_s['variations'],
                    receiver_local_variations=sig_local['variations'],
                    receiver_copy_variations=sig_copy['variations'],
                    matches_sender=matches_sender,
                    differs_from_local=differs_from_local,
                    ok=(matches_sender and differs_from_local),
                )
                checked_variations.append(row)
                if not matches_sender:
                    failures.append(
                        f'piece {idx} ({p["helper"]}): receiver copy variations {sig_copy["variations"]} '
                        f'!= sender {sig_s["variations"]}'
                    )
                elif not differs_from_local:
                    failures.append(f'piece {idx} ({p["helper"]}): receiver copy still matches local porter')

        if p['shader_vars_differ']:
            # Compare every non-excluded, non-pod-light shader variable from sender (through half-float rounding).
            s_vars = {k: [round(half_round(x), 4) for x in v] for k, v in sig_s['vars'].items()
                      if not (p['is_pod'] and int(k.split(':', 1)[0], 16) in (LIGHT_HASH_INTS | BOTTOM_HASH_INTS))}
            c_vars = sig_copy['vars']
            l_vars = sig_local['vars']
            mismatched = [k for k, v in s_vars.items() if k not in c_vars or not floats_close(c_vars[k], v, eps=CREEP_STEP)]
            # The game itself keeps setting these on the copy, and the mod leaves them to it: named, not a mismatch.
            left = [k for k in mismatched if (idx, k) in given_up]
            mismatched = [k for k in mismatched if k not in left]
            differs_from_local = any(
                k not in l_vars or not floats_close(c_vars.get(k, []), l_vars[k]) for k in s_vars
            )
            row = dict(
                worn_index=idx, helper=p['helper'], ordinal=p['ordinal'],
                sender_vars=s_vars,
                receiver_copy_vars={k: c_vars.get(k) for k in s_vars},
                mismatched_keys=mismatched,
                left_to_game=left,
                differs_from_local=differs_from_local,
                logged_var_sets=[e for e in sv_logs if e['piece'] == idx],
                ok=(not mismatched and differs_from_local),
            )
            checked_vars.append(row)
            if mismatched:
                failures.append(f'piece {idx} ({p["helper"]}): receiver shader vars mismatch on {mismatched}')
            elif not differs_from_local:
                failures.append(f'piece {idx} ({p["helper"]}): receiver shader vars still match local porter')

    if not checked_variations and not checked_vars:
        if unresolved_reports:
            return dict(
                status='failed' if failures else 'skipped',
                verified=False,
                ok=not failures,
                kind='variation_not_held_by_receiver',
                why=('; '.join(failures) if failures else
                     'every differing sender ArtPartsVariation is outside the receiver\'s current resourcesOf({copy, source, porter}) pool'),
                checked_variations=checked_variations,
                unresolved_variations=unresolved_reports,
                checked_shader_vars=checked_vars,
            )
        return dict(
            status='skipped',
            verified=False,
            ok=True,
            kind='same_gear_appearance_baseline',
            why=(
                'both copies hold identical worn-gear ArtParts variations and non-dither shader variables; '
                'provide two checkpoints with differing backpack paint, rain cover level, or gear variation via '
                'GEARLOOKS_SAVE="NAME --per-slot" or GEARLOOKS_SAVE_S0 / GEARLOOKS_SAVE_S1'
            ),
            checked_variations=[],
            unresolved_variations=[],
            checked_shader_vars=[],
        )

    ok = not failures
    return dict(
        status='passed' if ok else 'failed',
        verified=ok,
        ok=ok,
        kind='ok' if ok else 'receiver_art_mismatch',
        why='; '.join(failures),
        checked_variations=checked_variations,
        unresolved_variations=unresolved_reports,
        checked_shader_vars=checked_vars,
    )


def verify_receiver_bb_light(sender_bb, rx_body_pod, rx_text, sender_id, before_body_pod=None,
                             previous_tier='calm', black=False):
    """Verify actual internal LightColor (0x4358c509) / LightIntensity (0x381eb25b) on the receiver's pod copy
    without touching BottomLightColor / BottomLightIntensity."""
    if not sender_bb or not sender_bb.get('pod_is_pod') or sender_bb.get('percent') is None:
        return dict(
            status='skipped',
            verified=False,
            ok=True,
            kind='sender_bb_unreadable',
            why='sender has no readable BB pod entity or stress percent; load a save where Sam carries BB',
        )
    if not rx_body_pod:
        return dict(
            status='failed',
            verified=False,
            ok=False,
            kind='receiver_pod_copy_missing',
            why='receiver partner body has no DSBBPodComponent gear copy (body_pod is None)',
        )
    tier = bb_tier(sender_bb['percent'], has_pod=True, black=bool(black), previous=previous_tier)
    want = expected_bb_light(tier)
    cands = rx_body_pod.get('bb_candidates') or {}
    light = cands.get('light') or {}
    bottom = cands.get('bottom') or {}
    colour_row = light.get('colour') or {}
    inten_row = light.get('intensity') or {}

    colour_ok = (
        bool(colour_row.get('present'))
        and colour_row.get('part') == ALL_PARTS
        and colour_row.get('count') == 3
        and floats_close(colour_row.get('floats') or [], want['rgb'], eps=1e-2)
    )
    intensity_ok = (
        bool(inten_row.get('present'))
        and inten_row.get('part') == ALL_PARTS
        and inten_row.get('count') == 1
        and floats_close(inten_row.get('floats') or [], [want['intensity']], eps=1e-2)
    )

    bb_logs = bb_tier_events(rx_text, sender_id)
    sv_logs = variable_events(rx_text, sender_id)
    logged_bb = any(e['tier'] == tier for e in bb_logs)
    logged_colour = any(int(e['hash'], 16) == 0x4358c509 and e['part'] == ALL_PARTS for e in sv_logs)
    logged_intensity = any(int(e['hash'], 16) == 0x381eb25b and e['part'] == ALL_PARTS for e in sv_logs)
    # Only the pod's own bottom light: other worn pieces (piece 3 live) have variables of the same names that are
    # part of their look. The pod is the piece the inside light went to.
    pod_pieces = {e['piece'] for e in sv_logs if int(e['hash'], 16) in LIGHT_HASH_INTS}
    bottom_writes = [e for e in sv_logs if int(e['hash'], 16) in BOTTOM_HASH_INTS
                     and (not pod_pieces or e['piece'] in pod_pieces)]
    before_bottom = ((before_body_pod or {}).get('bb_candidates') or {}).get('bottom') if before_body_pod else None
    bottom_unchanged = (before_bottom is None) or (bottom == before_bottom)
    bottom_untouched = (len(bottom_writes) == 0) and bottom_unchanged

    failures = []
    if not colour_ok:
        failures.append(
            f'receiver pod LightColor (0x4358c509, part {ALL_PARTS})={colour_row.get("floats")} '
            f'(part={colour_row.get("part")}) != expected {want["rgb"]} for tier {tier}'
        )
    if not intensity_ok:
        failures.append(
            f'receiver pod LightIntensity (0x381eb25b, part {ALL_PARTS})={inten_row.get("floats")} '
            f'(part={inten_row.get("part")}) != expected [{want["intensity"]}] for tier {tier}'
        )
    if not logged_bb:
        failures.append(f'receiver did not log `GEARLOOK player {sender_id} BB ..., {tier}`')
    if not bottom_untouched:
        failures.append(
            f'static bottom light (BottomLightColor/BottomLightIntensity) was modified: writes={bottom_writes}'
        )

    ok = colour_ok and intensity_ok and logged_bb and bottom_untouched
    return dict(
        status='passed' if ok else 'failed',
        verified=ok,
        ok=ok,
        kind='ok' if ok else 'receiver_bb_light_mismatch',
        why='; '.join(failures),
        sender_percent=sender_bb['percent'],
        expected_tier=tier,
        expected_light=want,
        actual_light=dict(colour=colour_row, intensity=inten_row),
        actual_bottom=bottom,
        logged_bb=logged_bb,
        logged_light_colour=logged_colour,
        logged_light_intensity=logged_intensity,
        bottom_writes=bottom_writes,
        bottom_untouched=bottom_untouched,
    )


def bb_candidates_diff(before_bb, after_bb):
    """Same diff semantics as looks_read.bb_diff across visual/art light/bottom candidates."""
    out = {}
    for table in ('visual', 'art'):
        for name in ('light', 'bottom'):
            for role in ('colour', 'intensity'):
                a = (before_bb or {}).get(table, {}).get('candidates', {}).get(name, {}).get(role, {})
                b = (after_bb or {}).get(table, {}).get('candidates', {}).get(name, {}).get(role, {})
                if a != b:
                    out[f'{table}_{name}_{role}'] = {'before': a, 'after': b}
    return out


def verify_physical_stress_change(bbwatch_doc, before_rx_pod, after_rx_pod, rx_text, sender_id,
                                  s0_bb_before, s1_bb_before, stress_pad, apply_on=True,
                                  s0_black=False, s1_black=False):
    """Judge physical BB stress change verification without inventing stress setters.

    Passes ONLY when either:
      1. Live physical stress change moved s0's stress across a tier boundary AND moved visual
         LightColor/LightIntensity (without moving visual BottomLight*) AND (when apply_on) updated the receiver's
         body_pod LightColor/LightIntensity to the new tier, OR
      2. s0 and s1 loaded two known checkpoints at distinct physical BB stress tiers AND (when apply_on) the
         receiver's body_pod LightColor/LightIntensity matches s0's tier and differs from s1's own local tier light.
    Otherwise returns a clean skip naming the exact missing input (GEARLOOKS_STRESS_PAD) and/or known two-tier baseline.
    """
    watch_first = (bbwatch_doc or {}).get('first') or {}
    first = s0_bb_before if (s0_bb_before and s0_bb_before.get('pod_is_pod')) else watch_first
    last = (bbwatch_doc or {}).get('last') or watch_first or first
    changed = dict((bbwatch_doc or {}).get('changed') or {})
    if first and last:
        for k, v in bb_candidates_diff(first, last).items():
            changed.setdefault(k, v)

    s0_stress_first, s0_stress_last = first.get('stress'), last.get('stress')
    s0_pct_first, s0_pct_last = first.get('percent'), last.get('percent')
    tier_first = bb_tier(s0_pct_first, has_pod=bool(first.get('pod_is_pod')), black=s0_black) if first.get('pod_is_pod') else None
    tier_last = bb_tier(s0_pct_last, has_pod=bool(last.get('pod_is_pod')), black=s0_black, previous=tier_first or 'calm') if last.get('pod_is_pod') else None
    s1_tier = bb_tier((s1_bb_before or {}).get('percent'), has_pod=bool((s1_bb_before or {}).get('pod_is_pod')),
                      black=s1_black) if (s1_bb_before or {}).get('pod_is_pod') else None

    stress_moved = (
        s0_stress_first is not None and s0_stress_last is not None
        and abs(float(s0_stress_last) - float(s0_stress_first)) > 1e-3
    )
    visual_light_moved = bool({'visual_light_colour', 'visual_light_intensity'} & set(changed))
    visual_bottom_moved = bool({'visual_bottom_colour', 'visual_bottom_intensity'} & set(changed))
    tier_crossed = bool(tier_first and tier_last and tier_first != tier_last)
    two_tier_baselines = bool(tier_first and s1_tier and tier_first != s1_tier)

    observed = dict(
        s0_first=dict(stress=s0_stress_first, percent=s0_pct_first, tier=tier_first),
        s0_last=dict(stress=s0_stress_last, percent=s0_pct_last, tier=tier_last),
        s1=dict(stress=(s1_bb_before or {}).get('stress'), percent=(s1_bb_before or {}).get('percent'), tier=s1_tier),
        stress_moved=stress_moved,
        tier_crossed=tier_crossed,
        two_tier_baselines=two_tier_baselines,
        bbwatch_changed_keys=sorted(changed),
        visual_light_moved=visual_light_moved,
        visual_bottom_moved=visual_bottom_moved,
        stress_pad_supplied=bool(stress_pad),
        no_stress_setter_invented=True,
    )

    # Path 1: live physical stress change crossed a tier boundary on s0.
    if stress_moved and tier_crossed:
        if visual_bottom_moved:
            return dict(
                status='failed', verified=False, ok=False, kind='visual_bottom_light_moved_with_stress',
                why='visual BottomLightColor/BottomLightIntensity changed during stress delta (expected only LightColor/LightIntensity)',
                observed=observed,
            )
        if not apply_on:
            return dict(
                status='skipped', verified=False, ok=True, kind='apply_off_live_stress_observed',
                why='physical BB stress crossed a tier boundary in passive mode; rerun with GEARLOOKS_APPLY=1 to verify receiver pod light update',
                observed=observed,
            )
        after_check = verify_receiver_bb_light(last, after_rx_pod, rx_text, sender_id,
                                               before_body_pod=before_rx_pod, previous_tier=tier_first, black=s0_black)
        before_light = ((before_rx_pod or {}).get('bb_candidates') or {}).get('light')
        after_light = ((after_rx_pod or {}).get('bb_candidates') or {}).get('light')
        pod_light_changed = (before_light != after_light)
        ok = bool(after_check['ok'] and pod_light_changed)
        return dict(
            status='passed' if ok else 'failed',
            verified=ok,
            ok=ok,
            kind='live_stress_transition' if ok else 'receiver_pod_did_not_follow_stress',
            why='' if ok else (after_check['why'] or 'receiver body_pod LightColor/LightIntensity did not change across sender tier transition'),
            observed=observed,
            receiver_after=after_check,
            pod_light_changed=pod_light_changed,
        )

    # Path 2: two known checkpoints loaded at distinct physical BB stress tiers (e.g. s0 uneasy/stressed vs s1 calm).
    if two_tier_baselines and apply_on:
        rx_check = verify_receiver_bb_light(last, after_rx_pod, rx_text, sender_id,
                                            before_body_pod=before_rx_pod, previous_tier=tier_first, black=s0_black)
        local_want = expected_bb_light(s1_tier)
        sender_want = expected_bb_light(tier_last or tier_first)
        distinct_from_local = (local_want['rgb'] != sender_want['rgb'] or local_want['intensity'] != sender_want['intensity'])
        ok = bool(rx_check['ok'] and distinct_from_local)
        return dict(
            status='passed' if ok else 'failed',
            verified=ok,
            ok=ok,
            kind='two_tier_baseline' if ok else 'two_tier_receiver_mismatch',
            why='' if ok else (rx_check['why'] or 'receiver body_pod light did not reflect sender\'s distinct stress tier'),
            observed=observed,
            receiver_check=rx_check,
        )

    # Otherwise: cannot verify physical stress change without inventing a stress setter -> exact missing input/baseline.
    missing = {
        'no_stress_setter_invented': True,
        'missing_input': (
            'GEARLOOKS_STRESS_PAD: supply a validated pipe-separated pad.script sequence for this baseline that '
            'physically raises s0\'s BB stress across a tier boundary (35% uneasy or 70% stressed: e.g. fall, BT '
            'encounter, or sustained timefall) so bbwatch observes LightColor/LightIntensity change without BottomLight* moving'
            if not stress_pad else
            f'GEARLOOKS_STRESS_PAD ran ({len(stress_pad)} line(s)) but s0 BB stress stayed in tier {tier_first!r} '
            f'({s0_stress_first} -> {s0_stress_last}, {s0_pct_first}% -> {s0_pct_last}%); supply a baseline/pad sequence '
            'that crosses the 35% (uneasy) or 70% (stressed) tier boundary'
        ),
        'missing_baseline': (
            'two known checkpoints at different physical BB stress tiers (one calm <35%, one uneasy >=35% or stressed >=70% '
            'at the same facility) passed via GEARLOOKS_SAVE_S0 / GEARLOOKS_SAVE_S1 or GEARLOOKS_SAVE="NAME --per-slot"'
            if not two_tier_baselines else
            'rerun with GEARLOOKS_APPLY=1 so the opted-in receiver applies the distinct tier to body_pod'
        ),
    }
    return dict(
        status='skipped',
        verified=False,
        ok=True,
        kind='missing_stress_staging_or_baseline',
        why=(
            f'physical BB stress change cannot be verified (no stress setter invented; s0={s0_pct_first}%->{s0_pct_last}% '
            f'[{tier_first}->{tier_last}], s1={ (s1_bb_before or {}).get("percent") }% [{s1_tier}]): '
            f'{missing["missing_input"]}; OR provide {missing["missing_baseline"]}'
        ),
        missing=missing,
        observed=observed,
    )


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until, shown_pattern
    live = Live('gearlooks', tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report['settings'] = s
    report['mode'] = s['mode']
    apply_slots = tuple(s['apply_slots'])
    control_slots = tuple(slot for slot in (0, 1) if slot not in apply_slots)
    texts = {0: '', 1: ''}
    skipped = None
    art_result = None
    bb_light_result = None
    stress_result = None

    class SkipPremise(Exception):
        def __init__(self, kind, why, evidence=None):
            self.kind, self.evidence = kind, evidence or {}
            super().__init__(why)

    def configure(c, slot):
        # Preserve apply defaults: others_gearlooks_apply is True ONLY for explicitly opted-in slot(s).
        c.update(others_gear=True, others_gearlooks=True, others_gearlooks_apply=(slot in apply_slots))

    def pump(slot):
        # live.log() is the whole log so far (smokelib.LogTail.read), not a delta: assign, never append.
        texts[slot] = live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5, since=0):
        """PREDICATE over log text that arrived after byte offset SINCE (0: every line read so far)."""
        def ask():
            pump(slot)
            return predicate(texts[slot][since:])
        return until(ask, seconds, step)

    def read_gearlooks(slot, body_addr=0):
        args = ['gearlooks', hex(body_addr)] if body_addr else ['gearlooks']
        return runtime.reader(slot, 'looks_read.py', *args)

    def read_bbwatch(slot, seconds):
        return runtime.reader(slot, 'looks_read.py', 'bbwatch', f'{seconds:g}')

    def discover_body(slot, other_player_id):
        """Read-only `puppet.cargo gear 9` to get the partner body's entity address (decimal in log)."""
        pump(slot)
        since = len(texts[slot])
        live.ds(slot, 'cmd', 'puppet.cargo', 'gear', '9')
        fresh = wait_log(slot, lambda text: gearbody_address(text, other_player_id), 15, .5, since=since)
        report.setdefault('receipts', {}).setdefault(f's{slot}', {})['gearbody_line_fresh'] = bool(fresh)
        return fresh or gearbody_address(texts[slot], other_player_id)

    def settle_slot(slot):
        """Wait for a stable identified partner body and semantic appearance, then return that snapshot."""
        return settle_body_appearance(lambda: read_gearlooks(slot, bodies[slot]), bodies[slot])

    def gearlook_log_tail(slot):
        pump(slot)
        return [line for line in texts[slot].splitlines() if line.startswith('GEARLOOK')][-15:]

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

        if s['per_slot_explicit']:
            # Two checkpoints start in two places: bring both to the same open ground of map area 100, as
            # group_play_smoke does. The game refuses the move during a game event, so it is asked again.
            def goto(slot, at):
                for _ in range(12):
                    mark = len(pump(slot))
                    live.ds(slot, 'cmd', 'puppet.ride', 'goto', *map(str, at))
                    answer = until(lambda: re.search(r'^RIDE goto (done|refused)', pump(slot)[mark:], re.M), 10)
                    if answer and answer.group(1) == 'done':
                        return True
                    time.sleep(5)
                return False
            for slot, at in enumerate(MEET):
                live.require(f'goto_done_s{slot}', goto(slot, at))

        def both_shown_now():
            for slot in (0, 1):
                pump(slot)
            return all(re.search(shown_pattern(2), texts[slot]) for slot in (0, 1))
        live.require('both_shown', bool(until(both_shown_now, 90)))
        send_since = {slot: len(texts[slot]) for slot in (0, 1)}   # rows after this point are fresh receipts

        # 1. Discover partner bodies via read-only `puppet.cargo gear 9`.
        bodies = {}
        for slot, other_id in ((0, PLAYER_IDS[1]), (1, PLAYER_IDS[0])):
            addr = discover_body(slot, other_id)
            live.require(f'partner_body_found_s{slot}', addr is not None)
            bodies[slot] = addr
        report['partner_bodies'] = {f's{slot}': hex(addr) for slot, addr in bodies.items()}

        # 2. Wait for sender transport readback (`GEARLOOK sending ...`). A send can precede both_shown (the sender's
        #    own looks settle first), so existence is enough here; `sending_receipts` below proves the row describes the
        #    *settled* looks rather than an older one.
        sent = {}
        for slot in (0, 1):
            got = wait_log(slot, lambda text: bool(sending_lines(text)), s['wait_s'], .5)
            sent[slot] = sending_lines(texts[slot])
            live.check(f'gearlooks_sent_s{slot}', bool(got) or bool(sent[slot]))
        report['sending'] = {f's{slot}': sent[slot][-3:] for slot in (0, 1)}

        # 3. Wait for a stable identified partner body and semantically stable native appearance before the passive
        #    baseline. The first snapshots after both copies finish loading are transient; nothing is compared until
        #    the body is identified and the native appearance is unchanged across consecutive reads.
        stability, snaps_before = {}, {}
        for slot in (0, 1):
            snap, stable, obs = settle_slot(slot)
            if not stable:
                fresh = discover_body(slot, PLAYER_IDS[1 - slot])
                if fresh and int(fresh) != int(bodies[slot]):
                    bodies[slot] = int(fresh)       # a re-stream can hand the partner a new body entity
                    report['partner_bodies'][f's{slot}'] = hex(bodies[slot])
                    snap, stable, obs = settle_slot(slot)
            snaps_before[slot] = snap
            stability[f's{slot}'] = dict(stable=stable, observations=observation_summary(obs))
        report['staging'] = stability

        # Receipt freshness around the stabilized baselines: a send/would-apply row must describe the sender's settled
        # looks, not a row left in the cumulative log from an earlier load. The counts are exact (mod/gearlook caps).
        summaries = {slot: sent_looks_summary(snaps_before[slot]) for slot in (0, 1)}
        sending_receipts = {}
        for slot in (0, 1):
            fresh = [r for r in sending_lines(texts[slot][send_since[slot]:])
                     if receipt_matches_snapshot(r, summaries[slot])]
            match = fresh[-1] if fresh else newest_matching_receipt(sent[slot], summaries[slot])
            sending_receipts[f's{slot}'] = dict(
                summary=summaries[slot], line_fresh=bool(fresh), matches_stable=bool(match), line=(match or {}).get('line'))
        report['sending_receipts'] = sending_receipts

        comparison_before = inventory_reference_comparison(snaps_before[0], snaps_before[1])
        report['passive_comparison'] = comparison_before
        live.check('passive_inventory_compared', bool(snaps_before[0].get('porter') and snaps_before[1].get('porter')))
        live.check('bb_reference_read', bool(comparison_before['bb']['s0']['pod_is_pod']
                                             or comparison_before['bb']['s0']['visual_light_present']))

        # 4. Apply-off control: wait for the would-apply receipt, then take two distinct snapshots only from stable,
        #    identified views. A settled view that changes between them is a real mutation; a view that never settles
        #    is reported inconclusive (a game-side re-stream cannot be attributed to the apply-off mod).
        controls, snaps_control = {}, {}
        for slot in control_slots:
            peer_id = PLAYER_IDS[1 - slot]
            peer_sent = bool(sent[1 - slot])
            wait_log(slot, lambda text, pid=peer_id: bool(would_apply_lines(text, pid)), s['wait_s'], .5)
            peer_summary = summaries[1 - slot]
            fresh_rows = [r for r in would_apply_lines(texts[slot][send_since[slot]:], peer_id)
                          if receipt_matches_snapshot(r, peer_summary)]
            matched = fresh_rows[-1] if fresh_rows else newest_matching_receipt(
                would_apply_lines(texts[slot], peer_id), peer_summary)
            control_before, before_stable, before_obs = settle_slot(slot)
            if before_stable:
                time.sleep(s['step_s'])            # a bounded, distinct observation window
            control_after, after_stable, after_obs = settle_slot(slot)
            snaps_control[slot] = control_after
            controls[f's{slot}'] = verify_apply_off_control(
                texts[slot], control_before, control_after, peer_id, expect_would_apply=peer_sent,
                before_stable=before_stable, after_stable=after_stable,
                receipt_fresh=bool(fresh_rows) or matched is not None,
                before_observations=before_obs, after_observations=after_obs,
            )
            result = controls[f's{slot}']
            if result['status'] == 'inconclusive':
                report.setdefault('optional', {})[f'apply_off_control_s{slot}'] = {
                    'result': 'inconclusive', 'reason': result['why'],
                    'staging': dict(before=result['before_observations'], after=result['after_observations'])}
                report.setdefault('inconclusive', []).append(f'apply_off_control_s{slot}')
            else:
                live.check(f'apply_off_control_s{slot}', result['ok'])
        report['apply_off_controls'] = controls
        if control_slots:
            live.check('zero_native_writes_while_apply_off',
                       all(c['zero_native_writes'] for c in controls.values()))

        # 5. Bounded read-only bbwatch observation on s0 (plus explicit stress pad ONLY if caller supplied one).
        if s['stress_pad']:
            report['stress_pad_result'] = live.pad_done(0, s['stress_pad'], timeout=60)
        bbwatch_doc = read_bbwatch(0, s['bbwatch_s'])
        report['bbwatch'] = bbwatch_doc
        live.check('bbwatch_sampled', bool(bbwatch_doc and bbwatch_doc.get('first') and bbwatch_doc.get('last')))

        # 6. Passive mode stops here: preserve apply defaults and report exact missing opt-in/staging inputs.
        if not apply_slots:
            stress_result = verify_physical_stress_change(
                bbwatch_doc, snaps_before[1].get('body_pod'), snaps_control[1].get('body_pod'),
                texts[1], PLAYER_IDS[0], snaps_before[0].get('bb'), snaps_before[1].get('bb'),
                s['stress_pad'], apply_on=False,
                s0_black=bool(snaps_before[0].get('bb_black_raw_unverified')),
                s1_black=bool(snaps_before[1].get('bb_black_raw_unverified')),
            )
            report['physical_stress_change'] = stress_result
            live.skip('receiver_apply_opt_in',
                      'others_gearlooks_apply is off by default; pass GEARLOOKS_APPLY=1 for guarded opt-in receiver verification')
            if stress_result['status'] == 'skipped':
                live.skip('physical_stress_change', stress_result['why'])
            if comparison_before['staging']['missing_art_baseline']:
                live.skip('art_variation_baseline', comparison_before['staging']['missing_art_baseline'])
            report['gearlook_logs'] = {f's{slot}': gearlook_log_tail(slot) for slot in (0, 1)}
            live.check('alive', live.alive())
        else:
            # 7. Guarded opt-in receiver verification (`GEARLOOKS_APPLY=1` or `both`).
            ready = {}
            for slot in apply_slots:
                found = wait_log(slot, lambda text: readiness(text) is not None, s['wait_s'], .5)
                ready[slot] = readiness(texts[slot]) if found else None
                live.require(f'gearlooks_readiness_s{slot}', ready[slot] is not None)
            refused = [slot for slot in apply_slots if ready[slot]['kind'] != 'on']
            if refused:
                why = '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in refused)
                raise SkipPremise('gearlooks_gate_refused', why,
                                  dict(readiness=ready, logs={f's{slot}': gearlook_log_tail(slot) for slot in (0, 1)}))
            live.check('gearlooks_gate_on', all(ready[slot]['kind'] == 'on' for slot in apply_slots))

            # Wait for receiver s1 (the primary opted-in receiver) to log BB tier / light vars.
            rx_slot = 1 if 1 in apply_slots else apply_slots[0]
            tx_slot = 1 - rx_slot
            tx_id = PLAYER_IDS[tx_slot]
            tx_bb_now = (bbwatch_doc.get('last') if tx_slot == 0 else None) or snaps_before[tx_slot].get('bb') or {}
            want_tier = (
                bb_tier(tx_bb_now.get('percent'), has_pod=bool(tx_bb_now.get('pod_is_pod')),
                        black=bool(snaps_before[tx_slot].get('bb_black_raw_unverified')))
                if tx_bb_now.get('pod_is_pod') else None
            )
            if (comparison_before['bb']['ready_s0_to_s1'] if rx_slot == 1 else comparison_before['bb']['ready_s1_to_s0']):
                wait_log(rx_slot, lambda text: (
                    any(want_tier is None or e['tier'] == want_tier for e in bb_tier_events(text, tx_id))
                    and any(int(e['hash'], 16) == 0x4358c509 for e in variable_events(text, tx_id))
                    and any(int(e['hash'], 16) == 0x381eb25b for e in variable_events(text, tx_id))
                ), s['wait_s'], .5)

            snaps_after = {slot: read_gearlooks(slot, bodies[slot]) for slot in (0, 1)}
            comparison_after = inventory_reference_comparison(snaps_after[0], snaps_after[1])
            report['comparison_after_apply'] = comparison_after

            # 7a. ArtParts variation & non-dither shader var verification on receiver.
            direction = 's0_to_s1' if rx_slot == 1 else 's1_to_s0'
            art_result = verify_receiver_art_variations(comparison_after, texts[rx_slot], tx_id, direction=direction)
            report['receiver_art_verification'] = art_result
            if art_result['status'] == 'skipped':
                live.skip('receiver_art_verification', f'{art_result["kind"]}: {art_result["why"]}')
                if s['require_art']:
                    raise SkipPremise(art_result['kind'], art_result['why'], art_result)
            else:
                live.check('receiver_art_variations_verified', art_result['ok'])

            # 7b. Actual internal LightColor (0x4358c509) / LightIntensity (0x381eb25b) on receiver pod copy.
            bb_light_result = verify_receiver_bb_light(
                snaps_after[tx_slot].get('bb'), snaps_after[rx_slot].get('body_pod'),
                texts[rx_slot], tx_id, before_body_pod=snaps_before[rx_slot].get('body_pod'),
                black=bool(snaps_after[tx_slot].get('bb_black_raw_unverified')),
            )
            report['receiver_bb_light_verification'] = bb_light_result
            if bb_light_result['status'] == 'skipped':
                live.skip('receiver_bb_light_verification', f'{bb_light_result["kind"]}: {bb_light_result["why"]}')
            else:
                live.check('receiver_bb_inside_light_verified', bb_light_result['ok'])
                live.check('receiver_bb_bottom_light_untouched', bb_light_result['bottom_untouched'])

            # 7c. Physical BB stress change verification (or exact missing input/baseline skip).
            stress_result = verify_physical_stress_change(
                bbwatch_doc, snaps_before[rx_slot].get('body_pod'), snaps_after[rx_slot].get('body_pod'),
                texts[rx_slot], tx_id, snaps_before[tx_slot].get('bb'), snaps_before[rx_slot].get('bb'),
                s['stress_pad'], apply_on=True,
                s0_black=bool(snaps_after[tx_slot].get('bb_black_raw_unverified')),
                s1_black=bool(snaps_after[rx_slot].get('bb_black_raw_unverified')),
            )
            report['physical_stress_change'] = stress_result
            if stress_result['status'] == 'skipped':
                live.skip('physical_stress_change', f'{stress_result["kind"]}: {stress_result["why"]}')
                if s['require_stress_change']:
                    raise SkipPremise(stress_result['kind'], stress_result['why'], stress_result)
            else:
                live.check('physical_stress_change_verified', stress_result['ok'])

            # 8. Dwell window: verify receiver pod light and verified ArtParts variations hold.
            dwell_samples = []
            end = time.monotonic() + s['hold_s']
            started_dwell = time.monotonic()
            while time.monotonic() < end:
                time.sleep(min(s['step_s'], max(0.1, end - time.monotonic())))
                cur_rx = read_gearlooks(rx_slot, bodies[rx_slot])
                cur_tx = read_gearlooks(tx_slot, bodies[tx_slot])
                pump(rx_slot)
                cur_bb = verify_receiver_bb_light(
                    cur_tx.get('bb'), cur_rx.get('body_pod'), texts[rx_slot], tx_id,
                    before_body_pod=snaps_before[rx_slot].get('body_pod'),
                    black=bool(cur_tx.get('bb_black_raw_unverified')),
                )
                cur_cmp = (inventory_reference_comparison(cur_tx, cur_rx) if rx_slot == 1
                           else inventory_reference_comparison(cur_rx, cur_tx))
                cur_art = verify_receiver_art_variations(cur_cmp, texts[rx_slot], tx_id, direction=direction)
                bb_ok = (cur_bb['status'] == 'skipped') or cur_bb['ok']
                art_ok = (cur_art['status'] == 'skipped') or cur_art['ok']
                dwell_samples.append(dict(
                    t=round(time.monotonic() - started_dwell, 2),
                    bb_ok=bb_ok,
                    art_ok=art_ok,
                    bottom_untouched=cur_bb.get('bottom_untouched', True),
                ))
            report['dwell_samples'] = dwell_samples
            live.check('receiver_values_held', bool(dwell_samples) and all(
                d['bb_ok'] and d['art_ok'] and d['bottom_untouched'] for d in dwell_samples
            ))
            report['gearlook_logs'] = {f's{slot}': gearlook_log_tail(slot) for slot in (0, 1)}
            live.check('alive', live.alive())

    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.skip('gearlooks_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        live.report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        live.report['ending'] = runtime.ending
        inconclusive = list(report.get('inconclusive') or [])
        # An inconclusive control is neither a pass (it proved nothing this run, and must not be reused as green)
        # nor a failure (nothing showed a mod write). The report carries the distinct outcome.
        live.report['pass'] = bool(live.ok and not inconclusive)
        live.report['apply_off_conclusive'] = bool(
            live.ok and not inconclusive
            and all(c.get('status') == 'passed' for c in (report.get('apply_off_controls') or {}).values()))
        live.report['passive_verified'] = bool(
            live.ok and report.get('passive_inventory_compared') and live.report['apply_off_conclusive'])
        live.report['receiver_light_verified'] = bool(bb_light_result and bb_light_result.get('verified'))
        live.report['art_variation_verified'] = bool(art_result and art_result.get('verified'))
        live.report['stress_change_verified'] = bool(stress_result and stress_result.get('verified'))
        # Full E7 live_verified is true only when apply was opted in, no premise skipped, and internal light,
        # art variation, and physical stress change were all actually verified live.
        live.report['live_verified'] = bool(
            live.ok and skipped is None and apply_slots
            and live.report['receiver_light_verified']
            and live.report['art_variation_verified']
            and live.report['stress_change_verified']
        )
        if not live.ok:
            live.report['outcome'] = 'failed'
        elif inconclusive:
            live.report['outcome'] = 'inconclusive'
        else:
            live.report['outcome'] = 'skipped' if skipped is not None else 'passed'
        live.report['seconds'] = round(time.monotonic() - live.started, 1)
        print(json.dumps(live.report, indent=2))
        return 0 if live.report['pass'] else 1


if __name__ == '__main__':
    entry('gearlooks', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
