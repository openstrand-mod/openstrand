#!/usr/bin/env python3
"""E4 acceptance: other players' footsteps/foley mirrored on their drawn body with no echo, plus read-only voice census.

Authored game-free; first live run pending. Usage: soundsync_smoke.py TAG [--dry|--plan]  (dskit smoke soundsync TAG).

Two group-play copies on openstrand-server (127.0.0.1, enforced lab network policy), ep3-28h baseline. Both run with
`others_sound=True`, `others_sound_apply=True`, `others_voice=True`, and `others_voice_apply=False`:
  - Native Wwise capture and replay are on. The scenario checks seeded footstep and foley events, and traces
    any other replay to the sender's captured events. Gear and BB sounds stay off by policy.
  - Native voice hooks and `DSTalkComponent::PlaySentence` stay OFF (`others_voice_apply=False`) because no safe known
    live sentence trigger/ID is approved yet; instead, both copies perform a game-thread read-only voice census of the
    resident `DSSituationSentenceGroupResource` and `DSTalkComponent` presence. Unknown audio and sentence IDs stay
    unapproved.
  - Opt-in native voice replay (`SOUNDSYNC_VOICE_APPLY=1`): both copies install the talk detour and `PlaySentence`
    (`others_voice_apply=true`). After the walk, `voice` has s0 hold the game's shout key (5) while s1 stands still;
    it proves s0 captured and sent a talk, s1 received, planned and played a sentence with zero refusals, s0 played
    none (no echo) and both have zero faults. The shout key and the sentence it queues the game validates; an absent
    talk is a failure of that trigger, never a fabricated pass.

Stages:
  setup     Both copies load ep3-28h on the loopback server, show each other, and are placed 6 m apart on open ground
            (s0 at 1058,410,143.63 heading 0; s1 at 1064,410,143.63 heading 180 — well outside the 1 m footstep ownership
            radius and well inside the 100 m replay range). Game-thread `mod_status` `sound` counters confirm both copies
            installed the sound detours with `voice_apply=False` and zero faults.
  census    Read-only voice census on both copies: `voice_census.reads >= 1`, `why == ""`, `situations > 0`,
            `sentences > 0`, `bad == 0`, `local_talker` true, `remote_talkers >= 1`, and zero `PlaySentence` calls.
  walk      Only s0 receives a `pad.script` back-and-forth walk (`key W 3000`, `wait 500`, `key S 3000`, `wait 500`);
            s1 stands still with no input. Game-thread `mod_status` `sound` counter deltas and process-read poses prove:
              - Observe: s0 walked (`>= 1.5 m`), captured and sent seeded `steps`/`foley` items (`gear`/`bb` == 0).
              - Mirror: s1 heard payloads from s0 (`201`, 0 bad), positioned and posted (`native.posted > 0`,
                `native.positioned > 0`, `post_failed == 0`), with non-empty exact seeded event-ID intersection between
                s0 `sent_events` and s1 `played_events`. Every event played by either copy must be in its peer's sent set.
              - No-echo: neither copy ever heard itself (`heard_self == 0`, own ID absent from `heard_by_source` and
                `played_by_source`); stationary s1 sent zero steps and s0 played zero steps.
                Distinct foley from s1 can still play in s0, even when both copies independently post the same generic
                foley hash (`reflected_events` records the overlap). Replays use the original native call so the
                capture detour must see zero replay calls. Every play is attributed to its requesting peer in
                `receive.played_events_by_source`.
  far       s1 moves to tested open ground more than 100 m away. After the 8 s stop window, s0 walks again.
            s0 still observes and sends its own footsteps. s1 stops prior active plays
            (`playing == 0`, `native.stopped >= 1`) and replays zero items while out of range.
  ending    Both games alive, standard `Runtime.cleanup` (recorded stop, config restore, fault records, saves, verify,
            ep1 restore).
"""
import json
import math
import os
import sys
import time
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from feature_smoke import entry  # noqa: E402

BASELINE = 'ep3-28h'
PORT = 48036
HOST_ID = '201'
VISIT_ID = '202'

# Open ground at Lake Knot (handover_smoke / collide_smoke), placed 6 m apart so both are well outside OwnRootM (1 m)
# The far stage uses the vehicle smoke's tested open ground for the listener.
BASE_S0 = (1058.0, 410.0, 143.63)
BASE_S1 = (1064.0, 410.0, 143.63)
FAR_S1 = (1151.0, 295.0, 165.0)

# Proven seeded event IDs from mod/soundrules.cpp (Stranded Together runs on build 13300582). Unknown IDs stay unapproved.
SEED_FOLEY_EVENTS = frozenset({
    '0x0c7cef35', '0x0d308f5c', '0x15dfdf91', '0x15f91db6', '0x194419b8', '0x1b272460',
    '0x22174d4d', '0x24f32df8', '0x296a7387', '0x2975c1ff', '0x38ba98a1', '0x40da79c3',
    '0x4766394c', '0x49e1e759', '0x4b4ad6bb', '0x4c41c292', '0x5bb081b1', '0x64e5ecb2',
    '0x7e17a383', '0x9ca13b94', '0xa232aef1', '0xad954b69', '0xadef2a60', '0xbdb90313',
    '0xc5def120', '0xc62a4a71', '0xcea73187', '0xdfb9648a', '0xebc2378e', '0xfcf94b42',
})
SEED_STEPS_EVENTS = frozenset({
    '0x04a0fa03', '0x0b509ef4', '0x0c053f73', '0x334593ae', '0x3ba60df6', '0x3c13ff22',
    '0x3ca60f68', '0x3ca60f6f', '0x3d40c67b', '0x5be9fb68', '0x822d6d84', '0x8af12b8f',
    '0x8bf12d61', '0xead938ae', '0xebd93a00',
})
SEED_ALLOWED_EVENTS = SEED_FOLEY_EVENTS | SEED_STEPS_EVENTS


def _flag(text, name):
    raw = str(text or '0').strip().lower()
    if raw in ('', '0', 'off', 'false', 'no'):
        return False
    if raw in ('1', 'on', 'true', 'yes'):
        return True
    raise ValueError(f'{name} must be 0 or 1')


def settings(env=None):
    env = os.environ if env is None else env
    walk_ms = int(env.get('SOUNDSYNC_WALK_MS', '3000'))
    far_walk_ms = int(env.get('SOUNDSYNC_FAR_WALK_MS', '2500'))
    min_walk_m = float(env.get('SOUNDSYNC_MIN_WALK_M', '1.5'))
    max_idle_drift_m = float(env.get('SOUNDSYNC_MAX_IDLE_DRIFT_M', '0.5'))
    min_sep_m = float(env.get('SOUNDSYNC_MIN_SEP_M', '3.0'))
    max_sep_m = float(env.get('SOUNDSYNC_MAX_SEP_M', '25.0'))
    far_min_m = float(env.get('SOUNDSYNC_FAR_MIN_M', '105.0'))
    far_wait_s = float(env.get('SOUNDSYNC_FAR_WAIT_S', '9.5'))
    census_wait_s = float(env.get('SOUNDSYNC_CENSUS_WAIT_S', '15.0'))
    settle_s = float(env.get('SOUNDSYNC_SETTLE_S', '2.5'))
    voice_apply = _flag(env.get('SOUNDSYNC_VOICE_APPLY', '0'), 'SOUNDSYNC_VOICE_APPLY')
    shout_ms = int(env.get('SOUNDSYNC_SHOUT_MS', '1500'))
    voice_wait_s = float(env.get('SOUNDSYNC_VOICE_WAIT_S', '15.0'))
    if (walk_ms < 1000 or far_walk_ms < 1000 or min_walk_m <= 0 or max_idle_drift_m < 0
            or min_sep_m < 1.5 or max_sep_m <= min_sep_m or max_sep_m > 95.0
            or far_min_m <= 100.0 or far_wait_s < 8.5 or census_wait_s < 5.0 or settle_s < 0.5
            or shout_ms < 200 or shout_ms > 5000 or voice_wait_s < 3.0 or voice_wait_s > 60.0):
        raise ValueError(
            'SOUNDSYNC_WALK_MS/FAR_WALK_MS>=1000, MIN_WALK_M>0, MAX_IDLE_DRIFT_M>=0, '
            '1.5<=MIN_SEP_M<MAX_SEP_M<=95, FAR_MIN_M>100, FAR_WAIT_S>=8.5, CENSUS_WAIT_S>=5, SETTLE_S>=0.5, '
            'SHOUT_MS 200..5000, VOICE_WAIT_S 3..60'
        )
    return dict(
        walk_ms=walk_ms,
        far_walk_ms=far_walk_ms,
        min_walk_m=min_walk_m,
        max_idle_drift_m=max_idle_drift_m,
        min_sep_m=min_sep_m,
        max_sep_m=max_sep_m,
        far_min_m=far_min_m,
        far_wait_s=far_wait_s,
        census_wait_s=census_wait_s,
        settle_s=settle_s,
        voice_apply=voice_apply,
        shout_ms=shout_ms,
        voice_wait_s=voice_wait_s,
    )


def plan_extra():
    s = settings()
    return dict(
        settings=s,
        copies=2,
        writes_game=True,
        live_verified=False,
        baseline=BASELINE,
        operation='s0 pad.script walk (W then S) on open ground 6 m from stationary s1; s1 receives no input',
        allowed_sound_scope=dict(
            categories=['steps', 'foley'],
            held_back_categories=['gear', 'bb'],
            seeded_steps_count=len(SEED_STEPS_EVENTS),
            seeded_foley_count=len(SEED_FOLEY_EVENTS),
            unseeded_approved=False,
        ),
        voice_mode=('native voice replay (others_voice_apply=true: both install the talk detour and PlaySentence; '
                    's0 shouts, s1 plays it, no echo)'
                    if s['voice_apply'] else
                    'read-only census (others_voice=true, others_voice_apply=false; no PlaySentence call)'),
        steps=([
            'both: launch ep3-28h on loopback openstrand-server with others_sound, others_sound_apply, others_voice '
            + ('and others_voice_apply=true (native voice replay)' if s['voice_apply']
               else '(others_voice_apply=false)'),
            f'place s0 at {list(BASE_S0)} heading 0 and s1 at {list(BASE_S1)} heading 180 (6 m apart); read mod_status sound',
            ('voice install: both games report SOUND installed voice=on, zero faults (no census-only assertion)'
             if s['voice_apply'] else
             'voice census (read-only): assert situations>0, sentences>0, bad==0, local_talker, remote_talkers>=1, voices==0 on both'),
            f'walk s0 via pad.script (key W {s["walk_ms"]}, wait 500, key S {s["walk_ms"]}, wait 500) while s1 stays still; read mod_status sound deltas',
            'assert observe (s0 sent seeded steps/foley, gear/bb==0), mirror (seeded event matches and each copy played only events its peer sent), no-echo (no self traffic or footsteps, zero replay calls at capture, every play attributed to its source)',
        ] + ([
            f'voice: re-place both 6 m apart; s0 holds the game shout key (pad.script key 5 {s["shout_ms"]}) while s1 stands still',
            'assert s0 captured a talk (capture voices delta>0), s1 received and planned voice items and played at least one sentence '
            '(native voices_played>0, voice_refused==0), s0 played none (no echo), zero faults both',
        ] if s['voice_apply'] else []) + [
            f'move s1 to {list(FAR_S1)} (>100 m), wait {s["far_wait_s"]} s (>8 s StopAfterMs), walk s0 again; assert s1 stopped prior plays and mirrored 0 far items',
            'ending: alive, stop recorded games, restore configs, fault records, saves, verify both slots, restore ep1',
        ]),
    )


def _num(d, key):
    return int((d or {}).get(key, 0))


def _map_delta(before, after):
    b, a = before or {}, after or {}
    return {k: int(a.get(k, 0)) - int(b.get(k, 0)) for k in sorted(set(b) | set(a))}


def _nested_delta(before, after):
    """source -> event -> count delta, dropping empty/negative deltas and normalising keys to strings."""
    b, a = before or {}, after or {}
    out = {}
    for src in sorted(set(b) | set(a), key=str):
        bs, as_ = b.get(src) or {}, a.get(src) or {}
        d = {str(ev).lower(): int(as_.get(ev, 0)) - int(bs.get(ev, 0)) for ev in set(bs) | set(as_)}
        d = {ev: n for ev, n in d.items() if n > 0}
        if d:
            out[str(src)] = d
    return out


def counter_delta(before, after):
    """Exact game-thread counter delta between two `mod_status['sound']` snapshots."""
    b, a = before or {}, after or {}
    out = {}
    for k in ('sent_datagrams', 'sent_items', 'sent_seeded', 'sent_unseeded',
              'heard_payloads', 'heard_self', 'played', 'played_seeded', 'played_unseeded',
              'voices', 'refused'):
        out[k] = _num(a, k) - _num(b, k)
    for k in ('sent_by_cat', 'sent_by_slot', 'sent_events', 'heard_by_source',
              'played_by_cat', 'played_by_slot', 'played_events', 'played_by_source'):
        out[k] = _map_delta(b.get(k), a.get(k))
    for section, fields in (
        ('capture', ('posts', 'regs', 'rtpcs', 'unowned', 'denied', 'far_off', 'gated',
                     'no_pid', 'repeat', 'rate', 'no_joints', 'sent', 'sent_seeded',
                     'sent_unseeded', 'learned', 'recaptured', 'voices', 'voice_dropped', 'ring_dropped')),
        ('receive', ('payloads', 'bad', 'items', 'voice_items', 'queued', 'queue_full',
                     'rate', 'late', 'planned', 'planned_seeded', 'planned_unseeded',
                     'voice_planned', 'dupes')),
        ('native', ('posted', 'post_failed', 'positioned', 'stopped', 'voices_played',
                    'voice_refused', 'faults', 'pool_ignored', 'ext_ignored', 'global_ignored')),
        ('wire', ('sounds', 'sounded', 'sounds_held', 'sound_refused')),
    ):
        bs, as_ = b.get(section) or {}, a.get(section) or {}
        out[section] = {f: _num(as_, f) - _num(bs, f) for f in fields}
    # Per-event capture provenance (what was re-captured) and per-source play provenance (who asked for each play).
    out['capture']['recaptured_events'] = _map_delta(
        (b.get('capture') or {}).get('recaptured_events'), (a.get('capture') or {}).get('recaptured_events'))
    out['receive']['played_events_by_source'] = _nested_delta(
        (b.get('receive') or {}).get('played_events_by_source'), (a.get('receive') or {}).get('played_events_by_source'))
    return out


def flat_distance(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def judge_install(s0, s1, log0, log1, expect_voice=False):
    def one(st, text):
        native = st.get('native') or {}
        common = (
            bool(st.get('on'))
            and bool(st.get('sound_installed'))
            and (st.get('why') or '') == ''
            and 'SOUND installed' in (text or '')
            and _num(native, 'faults') == 0
        )
        if expect_voice:
            return (common
                    and bool(st.get('voice_apply'))
                    and bool(st.get('voice_installed')))
        return (common
                and not bool(st.get('voice_apply'))
                and not bool(st.get('voice_installed'))
                and _num(st, 'voices') == 0
                and _num(native, 'voices_played') == 0)

    return dict(
        sound_installed_s0=one(s0 or {}, log0),
        sound_installed_s1=one(s1 or {}, log1),
    )


def judge_voice_census(s0, s1, expect_voice=False):
    c0, c1 = (s0 or {}).get('voice_census') or {}, (s1 or {}).get('voice_census') or {}
    n0, n1 = (s0 or {}).get('native') or {}, (s1 or {}).get('native') or {}
    cap0, cap1 = (s0 or {}).get('capture') or {}, (s1 or {}).get('capture') or {}
    verdicts = dict(
        voice_apply_state_both=(
            not bool((s0 or {}).get('voice_apply'))
            and not bool((s0 or {}).get('voice_installed'))
            and not bool((s1 or {}).get('voice_apply'))
            and not bool((s1 or {}).get('voice_installed'))
        ) if not expect_voice else (
            bool((s0 or {}).get('voice_apply')) and bool((s0 or {}).get('voice_installed'))
            and bool((s1 or {}).get('voice_apply')) and bool((s1 or {}).get('voice_installed'))
        ),
        voice_census_readable_both=(
            _num(c0, 'reads') >= 1 and (c0.get('why') or '') == ''
            and _num(c0, 'situations') > 0 and _num(c0, 'sentences') > 0
            and _num(c1, 'reads') >= 1 and (c1.get('why') or '') == ''
            and _num(c1, 'situations') > 0 and _num(c1, 'sentences') > 0
        ),
        voice_census_no_bad_entries_both=(_num(c0, 'bad') == 0 and _num(c1, 'bad') == 0),
        voice_census_talkers_present_both=(
            bool(c0.get('local_talker')) and _num(c0, 'remote_talkers') >= 1
            and bool(c1.get('local_talker')) and _num(c1, 'remote_talkers') >= 1
        ),
        voice_nothing_played_both=(
            _num(s0, 'voices') == 0 and _num(s1, 'voices') == 0
            and _num(n0, 'voices_played') == 0 and _num(n1, 'voices_played') == 0
            and _num(n0, 'voice_refused') == 0 and _num(n1, 'voice_refused') == 0
            and _num(cap0, 'voices') == 0 and _num(cap1, 'voices') == 0
        ) if not expect_voice else True,   # native replay is the point of this mode; judge_voice_play proves it
    )
    summary = dict(s0=c0, s1=c1)
    return verdicts, summary


def judge_voice_play(before0, after0, before1, after1, s):
    """Native voice replay proof: s0's talk captured and sent, s1 planned and played it, no echo, zero faults."""
    d0 = counter_delta(before0, after0)
    d1 = counter_delta(before1, after1)
    n0, n1 = (after0 or {}).get('native') or {}, (after1 or {}).get('native') or {}
    verdicts = dict(
        s0_captured_voice=(_num((after0 or {}).get('capture'), 'voices') >= 1 and d0['capture']['voices'] > 0),
        s0_sent_voice=(d0['sent_items'] > 0 and _num((after0 or {}).get('capture'), 'voices') > 0),
        s1_received_voice=(d1['receive']['voice_items'] > 0),
        s1_planned_voice=(d1['receive']['voice_planned'] > 0),
        s1_played_voice=(d1['native']['voices_played'] > 0),
        s1_voice_not_refused=(_num(n1, 'voice_refused') == 0),
        # Counted over the shout only: s1's own Sam also talks by himself earlier, and s0 rightly plays that.
        s0_played_no_voice=(d0['native']['voices_played'] == 0),
        no_self_heard_both=(_num(after0, 'heard_self') == 0 and _num(after1, 'heard_self') == 0),
        no_faults=(_num(n0, 'faults') == 0 and _num(n1, 'faults') == 0),
    )
    summary = dict(
        shout_ms=s['shout_ms'],
        s0_delta=d0,
        s1_delta=d1,
        s0_native=n0,
        s1_native=n1,
    )
    return verdicts, summary


def judge_walk(before0, after0, before1, after1, walk_m, s1_drift_m, min_sep_m, max_sep_m, s,
               host_id=HOST_ID, visit_id=VISIT_ID):
    """Exact observe / mirror / no-echo proof over two-copy game-thread counter snapshots."""
    d0 = counter_delta(before0, after0)
    d1 = counter_delta(before1, after1)
    s0_sent_ids = {ev.lower() for ev, n in d0['sent_events'].items() if n > 0}
    s1_sent_ids = {ev.lower() for ev, n in d1['sent_events'].items() if n > 0}
    s1_played_ids = {ev.lower() for ev, n in d1['played_events'].items() if n > 0}
    s0_played_ids = {ev.lower() for ev, n in d0['played_events'].items() if n > 0}
    matched_seeded = sorted((s0_sent_ids & SEED_ALLOWED_EVENTS) & (s1_played_ids & SEED_ALLOWED_EVENTS))
    # Against everything the sender ever said, not this window: a sound sent just before it plays in it.
    ever = lambda snap: {ev.lower() for ev, n in ((snap or {}).get('sent_events') or {}).items() if n > 0}
    unapproved_played = sorted((s1_played_ids - ever(after0)) | (s0_played_ids - ever(after1)))
    reflected_events = sorted(s0_sent_ids & s0_played_ids)
    # The normal trampoline bypasses capture. If a replay reached the detour, record the attempt.
    # The capture unit test checks the fallback discards it. Window-wide hash overlap cannot trace an occurrence.
    s0_replays = d0['capture']['recaptured']
    s1_replays = d1['capture']['recaptured']
    s0_by_source = d0['receive']['played_events_by_source']
    s1_by_source = d1['receive']['played_events_by_source']
    s0_play_counts = {ev.lower(): n for ev, n in d0['played_events'].items() if n > 0}
    s1_play_counts = {ev.lower(): n for ev, n in d1['played_events'].items() if n > 0}
    s0_allowed_sent = d0['sent_by_cat'].get('steps', 0) + d0['sent_by_cat'].get('foley', 0)
    s1_allowed_played = d1['played_by_cat'].get('steps', 0) + d1['played_by_cat'].get('foley', 0)
    n0, n1 = (after0 or {}).get('native') or {}, (after1 or {}).get('native') or {}
    h0 = (after0 or {}).get('heard_by_source') or {}
    h1 = (after1 or {}).get('heard_by_source') or {}
    p0 = (after0 or {}).get('played_by_source') or {}
    p1 = (after1 or {}).get('played_by_source') or {}

    verdicts = dict(
        s0_walked=(walk_m is not None and walk_m >= s['min_walk_m']),
        s1_stationary=(s1_drift_m is not None and s1_drift_m <= s['max_idle_drift_m']),
        separation_in_range=(
            min_sep_m is not None and max_sep_m is not None
            and min_sep_m >= s['min_sep_m'] and max_sep_m <= s['max_sep_m']
        ),
        s0_observed_allowed_sound=(
            d0['sent_datagrams'] > 0
            and d0['sent_items'] > 0
            and d0['capture']['sent'] > 0
            and d0['sent_seeded'] > 0
            and s0_allowed_sent > 0
        ),
        s0_held_back_categories_silent=(
            d0['sent_by_cat'].get('gear', 0) == 0
            and d0['sent_by_cat'].get('bb', 0) == 0
        ),
        s1_heard_from_s0=(
            d1['heard_payloads'] > 0
            and d1['receive']['bad'] == 0
            and d1['heard_by_source'].get(host_id, 0) > 0
        ),
        s1_mirrored_allowed_sound=(
            d1['played'] > 0
            and d1['played_seeded'] > 0
            and d1['played_by_source'].get(host_id, 0) > 0
            and s1_allowed_played > 0
            and d1['native']['posted'] > 0
            and d1['native']['positioned'] > 0
            and d1['native']['post_failed'] == 0
        ),
        exact_seeded_event_mirrored=(len(matched_seeded) >= 1),
        no_unapproved_events_played=(len(unapproved_played) == 0),
        no_replay_capture_s0=(s0_replays == 0),
        no_replay_capture_s1=(s1_replays == 0),
        plays_attributed_to_sender=(
            s0_by_source.get(visit_id, {}) == s0_play_counts and s1_by_source.get(host_id, {}) == s1_play_counts
            and set(s0_by_source) <= {visit_id} and set(s1_by_source) <= {host_id}
        ),
        no_self_heard_both=(
            _num(after0, 'heard_self') == 0
            and _num(after1, 'heard_self') == 0
            and _num(h0, host_id) == 0
            and _num(h1, visit_id) == 0
            and _num(p0, host_id) == 0
            and _num(p1, visit_id) == 0
        ),
        no_step_echo_from_s1=(
            d1['sent_by_cat'].get('steps', 0) == 0
            and d0['played_by_cat'].get('steps', 0) == 0
        ),
        no_echo_back_to_s0=(
            s0_replays == 0
            and s1_replays == 0
            and d1['sent_by_cat'].get('steps', 0) == 0
            and d0['played_by_cat'].get('steps', 0) == 0
        ),
        no_faults_or_voice_writes=(
            _num(n0, 'faults') == 0 and _num(n1, 'faults') == 0
            and (bool(s.get('voice_apply')) or (
                _num(after0, 'voices') == 0 and _num(after1, 'voices') == 0
                and _num(n0, 'voices_played') == 0 and _num(n1, 'voices_played') == 0))
        ),
    )
    summary = dict(
        walk_m=round(walk_m, 2) if walk_m is not None else None,
        s1_drift_m=round(s1_drift_m, 2) if s1_drift_m is not None else None,
        min_sep_m=round(min_sep_m, 2) if min_sep_m is not None else None,
        max_sep_m=round(max_sep_m, 2) if max_sep_m is not None else None,
        matched_seeded_events=matched_seeded,
        unapproved_played_events=unapproved_played,
        reflected_events=reflected_events,   # informational: generic foley hashes occur on both copies
        replay_capture_counts=dict(s0=s0_replays, s1=s1_replays),
        plays_by_source=dict(s0=sorted(set(s0_by_source)), s1=sorted(set(s1_by_source))),
        s0_delta=d0,
        s1_delta=d1,
    )
    return verdicts, summary


def judge_far(before0, after0, before1, after1, far_sep_m, far_walk_m, s):
    """Distance cull (>100 m) and StopPlayingID expiry proof."""
    d0 = counter_delta(before0, after0)
    d1 = counter_delta(before1, after1)
    n0, n1 = (after0 or {}).get('native') or {}, (after1 or {}).get('native') or {}
    verdicts = dict(
        far_separation_gt_100m=(far_sep_m is not None and far_sep_m >= s['far_min_m']),
        far_s0_walked_and_observed=(
            far_walk_m is not None and far_walk_m >= s['min_walk_m'] and d0['sent_items'] > 0
        ),
        far_s1_stopped_prior_plays=(
            _num(after1, 'playing') == 0 and _num(n1, 'stopped') >= 1
        ),
        far_s1_mirrored_nothing=(
            d1['played'] == 0 and d1['native']['posted'] == 0
        ),
        far_no_faults=(_num(n0, 'faults') == 0 and _num(n1, 'faults') == 0),
    )
    summary = dict(
        far_sep_m=round(far_sep_m, 2) if far_sep_m is not None else None,
        far_walk_m=round(far_walk_m, 2) if far_walk_m is not None else None,
        s0_delta=d0,
        s1_delta=d1,
        s1_playing_after=_num(after1, 'playing'),
        s1_native_stopped=_num(n1, 'stopped'),
    )
    return verdicts, summary


def configure(c, slot, voice_apply=False):
    c.update(
        others_sound=True,
        others_sound_apply=True,
        others_voice=True,
        others_voice_apply=bool(voice_apply),
    )


def run_live(tag):
    from group_live import Live, until

    s = settings()
    live = Live('soundsync', tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report, ds, log = live.check, live.report, live.ds, live.log
    report['settings'] = s

    def status(slot):
        r = runtime.run(slot)
        return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']

    def sound_of(slot):
        return status(slot).get('sound') or {}

    def where(slot):
        return runtime.reader(slot, 'vehicles2_read.py', 'rider')['pos']

    def place(slot, at, heading):
        ds(slot, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in at), f'{heading:g}')
        time.sleep(2)

    def walk_s0_and_measure(walk_ms):
        """Drive ONLY s0 with pad.script (W then S), sampling poses to prove movement and s1 stillness."""
        start0, start1 = where(0), where(1)
        mark = len(log(0))
        ds(0, 'pad', f'key W {walk_ms}', 'wait 500', f'key S {walk_ms}', 'wait 500')
        samples0, samples1 = [start0], [start1]
        deadline = time.monotonic() + (walk_ms * 2) / 1000.0 + 15.0
        while time.monotonic() < deadline and 'PAD script finished' not in log(0)[mark:]:
            samples0.append(where(0))
            samples1.append(where(1))
            time.sleep(0.35)
        pad_ok = 'PAD script finished' in log(0)[mark:]
        time.sleep(s['settle_s'])
        samples0.append(where(0))
        samples1.append(where(1))
        peak_walk = max(flat_distance(start0, p) for p in samples0)
        s1_drift = max(flat_distance(start1, p) for p in samples1)
        seps = [flat_distance(a, b) for a, b in zip(samples0, samples1)]
        return pad_ok, peak_walk, s1_drift, min(seps), max(seps)

    try:
        def stage_setup():
            live.setup(lambda c, slot: configure(c, slot, s['voice_apply']), baseline=(BASELINE,))
            place(0, BASE_S0, 0)
            place(1, BASE_S1, 180)
            time.sleep(3)
            st0, st1 = status(0), status(1)
            report['setup_status'] = dict(
                s0=dict(others=st0.get('others'), sound=st0.get('sound')),
                s1=dict(others=st1.get('others'), sound=st1.get('sound')),
            )
            live.require('both_show_the_other',
                         (st0.get('others') or {}).get('shown') == 1
                         and (st1.get('others') or {}).get('shown') == 1)
            inst = judge_install(st0.get('sound'), st1.get('sound'), log(0), log(1), expect_voice=s['voice_apply'])
            live.require('sound_installed_s0', inst['sound_installed_s0'])
            live.require('sound_installed_s1', inst['sound_installed_s1'])

        def stage_census():
            def ready():
                a, b = sound_of(0), sound_of(1)
                ca, cb = a.get('voice_census') or {}, b.get('voice_census') or {}
                if _num(ca, 'reads') >= 1 and _num(cb, 'reads') >= 1 and _num(ca, 'remote_talkers') >= 1 and _num(cb, 'remote_talkers') >= 1:
                    return (a, b)
                return None

            pair = until(ready, s['census_wait_s'], 0.5)
            a, b = pair if pair else (sound_of(0), sound_of(1))
            verdicts, summary = judge_voice_census(a, b, expect_voice=s['voice_apply'])
            report['voice_census'] = summary
            check('voice_apply_on_both' if s['voice_apply'] else 'voice_apply_off_both',
                  verdicts['voice_apply_state_both'])
            check('voice_census_readable_both', verdicts['voice_census_readable_both'])
            check('voice_census_no_bad_entries_both', verdicts['voice_census_no_bad_entries_both'])
            check('voice_census_talkers_present_both', verdicts['voice_census_talkers_present_both'])
            check('voice_nothing_played_both', verdicts['voice_nothing_played_both'])

        def stage_walk():
            before0, before1 = sound_of(0), sound_of(1)
            pad_ok, walk_m, s1_drift_m, min_sep_m, max_sep_m = walk_s0_and_measure(s['walk_ms'])
            check('walk_pad_finished', pad_ok)
            after0, after1 = sound_of(0), sound_of(1)
            verdicts, summary = judge_walk(before0, after0, before1, after1,
                                           walk_m, s1_drift_m, min_sep_m, max_sep_m, s)
            report['walk'] = summary
            check('s0_walked', verdicts['s0_walked'])
            check('s1_stationary', verdicts['s1_stationary'])
            check('separation_in_range', verdicts['separation_in_range'])
            check('s0_observed_allowed_sound', verdicts['s0_observed_allowed_sound'])
            check('s0_held_back_categories_silent', verdicts['s0_held_back_categories_silent'])
            check('s1_heard_from_s0', verdicts['s1_heard_from_s0'])
            check('s1_mirrored_allowed_sound', verdicts['s1_mirrored_allowed_sound'])
            check('exact_seeded_event_mirrored', verdicts['exact_seeded_event_mirrored'])
            check('no_unapproved_events_played', verdicts['no_unapproved_events_played'])
            check('no_replay_capture_s0', verdicts['no_replay_capture_s0'])
            check('no_replay_capture_s1', verdicts['no_replay_capture_s1'])
            check('plays_attributed_to_sender', verdicts['plays_attributed_to_sender'])
            check('no_self_heard_both', verdicts['no_self_heard_both'])
            check('no_step_echo_from_s1', verdicts['no_step_echo_from_s1'])
            check('no_echo_back_to_s0', verdicts['no_echo_back_to_s0'])
            check('no_faults_or_voice_writes', verdicts['no_faults_or_voice_writes'])

        def stage_voice():
            if not s['voice_apply']:
                live.skip('voice_replay_live',
                          'others_voice_apply stays off until a safe known live sentence trigger/ID is proven; '
                          'read-only voice census verified resident sentence group and talk components instead. '
                          'Set SOUNDSYNC_VOICE_APPLY=1 to run the native voice replay stage.')
                return
            # Back to the tested open ground, 6 m apart, s1 still.
            place(0, BASE_S0, 0)
            place(1, BASE_S1, 180)
            time.sleep(3)
            before0, before1 = sound_of(0), sound_of(1)
            played_before = _num((before1 or {}).get('native'), 'voices_played')
            mark = len(log(0))
            ds(0, 'pad', f'key 5 {s["shout_ms"]}', 'wait 800')
            deadline = time.monotonic() + s['shout_ms'] / 1000.0 + 20.0
            while time.monotonic() < deadline and 'PAD script finished' not in log(0)[mark:]:
                time.sleep(0.5)
            check('shout_pad_finished', 'PAD script finished' in log(0)[mark:])

            def played():
                n = (sound_of(1).get('native') or {})
                return _num(n, 'voices_played') > played_before
            until(played, s['voice_wait_s'], 0.5)
            time.sleep(s['settle_s'])
            after0, after1 = sound_of(0), sound_of(1)
            verdicts, summary = judge_voice_play(before0, after0, before1, after1, s)
            report['voice_play'] = summary
            check('voice_captured_s0', verdicts['s0_captured_voice'])
            check('voice_sent_s0', verdicts['s0_sent_voice'])
            check('voice_received_s1', verdicts['s1_received_voice'])
            check('voice_planned_s1', verdicts['s1_planned_voice'])
            check('voice_played_s1', verdicts['s1_played_voice'])
            check('voice_not_refused_s1', verdicts['s1_voice_not_refused'])
            check('voice_no_echo_s0', verdicts['s0_played_no_voice'])
            check('voice_no_self_heard', verdicts['no_self_heard_both'])
            check('voice_no_faults', verdicts['no_faults'])
            report['voice_lines_s0'] = [l for l in log(0).splitlines() if 'SOUND' in l][-10:]
            report['voice_lines_s1'] = [l for l in log(1).splitlines() if 'SOUND' in l][-10:]

        def stage_far():
            ds(1, 'cmd', 'puppet.ride', 'goto', *(f'{v:.2f}' for v in FAR_S1))
            live.require('far_listener_positioned', until(
                lambda: flat_distance(where(0), where(1)) >= s['far_min_m'], 30, 0.5))
            time.sleep(s['far_wait_s'])
            before0, before1 = sound_of(0), sound_of(1)
            pad_ok, far_walk_m, _, far_min_sep, _ = walk_s0_and_measure(s['far_walk_ms'])
            check('far_walk_pad_finished', pad_ok)
            after0, after1 = sound_of(0), sound_of(1)
            verdicts, summary = judge_far(before0, after0, before1, after1, far_min_sep, far_walk_m, s)
            report['far'] = summary
            check('far_separation_gt_100m', verdicts['far_separation_gt_100m'])
            check('far_s0_walked_and_observed', verdicts['far_s0_walked_and_observed'])
            check('far_s1_stopped_prior_plays', verdicts['far_s1_stopped_prior_plays'])
            check('far_s1_mirrored_nothing', verdicts['far_s1_mirrored_nothing'])
            check('far_no_faults', verdicts['far_no_faults'])
            report['sound_lines_s0'] = [l for l in log(0).splitlines() if l.startswith('SOUND')][-10:]
            report['sound_lines_s1'] = [l for l in log(1).splitlines() if l.startswith('SOUND')][-10:]
            check('alive', live.alive())

        live.run_stages([
            ('setup', stage_setup),
            ('census', stage_census),
            ('walk', stage_walk),
            ('voice', stage_voice),
            ('far', stage_far),
        ])
    except (Exception, SystemExit, KeyboardInterrupt):
        live.ok = False
        report['error'] = traceback.format_exc()[-1200:]
    finally:
        runtime.cleanup(mods, originals, check)
        live.finish()


if __name__ == '__main__':
    entry('soundsync', __doc__, __file__, extra=plan_extra)
    run_live(sys.argv[1])
