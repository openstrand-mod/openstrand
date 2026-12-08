#!/usr/bin/env python3
"""Offline pose comparison of one enemy between two copies' mod logs (mod feat/enemyanim, puppet_probe on).

    enemypose.py AUTH_LOG PUPPET_LOG [--from MS] [--to MS] [--lag-max MS] [--clock t|wall]

Each copy logs, every 200 ms with puppet_probe, `ENEMYPOSE key 0x.. mine|puppet t T joints J q x y z w x y z w ..` (each
joint's local rotation quaternion) and once per bound entity `ENEMYBIND key 0x.. mine|puppet entity 0x.. joints J: 0=NAME
1=NAME ... | components N: ...`. A puppet's ENEMYPOSE line is paired with the authority's `mine` line of the same member key
(bits 40-47 of the key, the authority epoch, cleared) nearest to T - lag, for lags 0..lag-max in steps of 50 ms (default
600). Joints compared: those whose name (ENEMYBIND) does not start with `MTP_` and whose rotation changes by more than 15
degrees over the authority's lines (a joint that never moves says nothing about animation). Per paired sample: the mean
angle over those joints, angle = 2 acos(|dot|) of the normalised quaternions (a quaternion whose norm is outside 0.5..1.5
is skipped). Per member key it reports the best lag (least mean), mean, median, 90th percentile, the samples, the 8 worst
joints by name (mean angle at the best lag) and the mean per lag.

Time: the `t` field of the line (the mod's millisecond clock; both copies run on one PC, so it is shared). A log whose
lines carry the lab log's `SEQ WALLCLOCK_MS HASH TEXT` prefix is read as well (the prefix is stripped; `--clock wall` takes
field 2 instead of `t`). --from / --to bound the PUPPET's samples (in that clock); the authority's lines are read from
lag-max earlier. Prints the JSON; `compare(auth_text, puppet_text, ..)` returns it as a dict (the smoke's handover stage)."""
import argparse
import bisect
import json
import math
import re
import sys

LAG_STEP = 50
LAG_MAX = 600
MOVE_DEG = 15.0          # a joint is compared when its rotation changes by more than this over the authority's lines
NORM_MIN, NORM_MAX = 0.5, 1.5
PAIR_TOL = 100           # ms: with no line on each side, the nearest authority line to T - lag must be this close
GAP_MAX = 400            # ms: between two authority lines at most this far apart T - lag is interpolated (lines are 200 ms apart)
EPOCH_MASK = 0xff << 40  # bits 40..47 of a member key: the authority epoch
WORST = 8
POSE_RX = re.compile(r'^(?:(\d+) (\d+) [0-9a-fA-F]+ )?ENEMYPOSE key 0x([0-9a-fA-F]+) (mine|puppet) t (\d+) joints (\d+) q((?: \S+)*)\s*$')
BIND_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?ENEMYBIND key 0x([0-9a-fA-F]+) (mine|puppet) entity 0x\w+ joints (\d+):([^|]*)')


def member_key(key):
    """The member's key without its epoch."""
    return key & ~EPOCH_MASK


def unit(q):
    """A quaternion as four floats of norm 1, or None (not four finite numbers, or a norm outside 0.5..1.5)."""
    if len(q) != 4 or not all(math.isfinite(v) for v in q):
        return None
    n = math.sqrt(sum(v * v for v in q))
    return None if not NORM_MIN <= n <= NORM_MAX else [v / n for v in q]


def angle(a, b):
    """The angle in degrees between two unit quaternions: 2 acos(|dot|)."""
    return math.degrees(2 * math.acos(min(1.0, abs(sum(x * y for x, y in zip(a, b))))))


def parse(text, clock='t'):
    """(poses, names): poses[(role, member key)] = [(time ms, [unit quaternion or None per joint])] in log order; names[member
    key] = {joint index: name} (from the ENEMYBIND lines)."""
    poses, names = {}, {}
    for line in text.splitlines():
        m = POSE_RX.match(line)
        if m:
            seq, wall, key, role, t, joints, rest = m.groups()
            vals = rest.split()
            if len(vals) != 4 * int(joints):
                continue
            try:
                floats = [float(v) for v in vals]
            except ValueError:
                continue
            when = int(wall) if clock == 'wall' and wall else int(t)
            poses.setdefault((role, member_key(int(key, 16))), []).append(
                (when, [unit(floats[4 * i:4 * i + 4]) for i in range(int(joints))]))
            continue
        b = BIND_RX.match(line)
        if b:
            joint_names = {int(i): n for i, n in re.findall(r'(\d+)=(\S+)', b.group(4))}
            names.setdefault(member_key(int(b.group(1), 16)), {}).update(joint_names)
    return poses, names


def moving_joints(lines, names):
    """The joints to compare: a name not starting MTP_ (a joint without a bound name is kept as `joint N`) and a rotation
    that changes by more than MOVE_DEG over LINES (the authority's lines)."""
    count = max((len(q) for _, q in lines), default=0)
    out = []
    for j in range(count):
        if names.get(j, '').startswith('MTP_'):
            continue
        qs = [q[j] for _, q in lines if j < len(q) and q[j]]
        if len(qs) < 2:
            continue
        far = max(qs, key=lambda q: angle(qs[0], q))                 # the sample farthest from the first, then from that one
        if max(angle(far, q) for q in qs) > MOVE_DEG:
            out.append(j)
    return out


def bracket(times, want):
    """(i, j, f): the authority lines i, j (a sorted list of times) that T - lag = WANT falls between, f the share from i to j
    (the pose is interpolated, so a lag finer than the 200 ms line spacing is meaningful); a line on the spot or the nearest
    within PAIR_TOL gives i == j; None when there is none."""
    k = bisect.bisect_left(times, want)
    if k < len(times) and times[k] == want:
        return k, k, 0.0
    if 0 < k < len(times) and times[k] - times[k - 1] <= GAP_MAX:
        return k - 1, k, (want - times[k - 1]) / (times[k] - times[k - 1])
    best = min((i for i in (k - 1, k) if 0 <= i < len(times)), key=lambda i: abs(times[i] - want), default=None)
    return (best, best, 0.0) if best is not None and abs(times[best] - want) <= PAIR_TOL else None


def blend(a, b, f):
    """The unit quaternion F of the way from A to B (normalised lerp on the shorter arc), or None when either is missing."""
    if a is None or b is None:
        return None
    if f == 0.0:
        return a
    sign = -1.0 if sum(x * y for x, y in zip(a, b)) < 0 else 1.0
    return unit([x * (1 - f) + sign * y * f for x, y in zip(a, b)])


def percentile(values, share):
    s = sorted(values)
    if not s:
        return None
    k = (len(s) - 1) * share
    lo, hi = math.floor(k), math.ceil(k)
    return s[lo] + (s[hi] - s[lo]) * (k - lo)


def compare(auth_text, puppet_text, t_from=None, t_to=None, lag_max=LAG_MAX, clock='t'):
    """The comparison as a dict: {window, lag_max_ms, members: {key: {...}}}; a member with no pair at any lag is
    listed under `unpaired`."""
    apos, anames = parse(auth_text, clock)
    ppos, pnames = parse(puppet_text, clock)
    lags = list(range(0, int(lag_max) + 1, LAG_STEP))
    out = dict(window=[t_from, t_to], lag_max_ms=lags[-1], members={}, unpaired=[])
    for (role, key), plines in sorted(ppos.items()):
        if role != 'puppet':
            continue
        alines = [(t, q) for t, q in apos.get(('mine', key), [])]
        names = {**pnames.get(key, {}), **anames.get(key, {})}
        samples = [(t, q) for t, q in plines if (t_from is None or t >= t_from) and (t_to is None or t <= t_to)]
        pool = [(t, q) for t, q in alines if t_from is None or t >= t_from - lags[-1]]
        pool = [(t, q) for t, q in pool if t_to is None or t <= t_to]
        joints = moving_joints(pool, names)
        times = [t for t, _ in pool]
        per_lag = {}
        for lag in lags:
            rows = []
            for t, q in samples:
                at = bracket(times, t - lag) if joints else None
                if at is None:
                    continue
                i, k, f = at
                qa, qb = pool[i][1], pool[k][1]
                per = {}
                for j in joints:
                    if j < len(qa) and j < len(qb) and j < len(q) and q[j]:
                        want = blend(qa[j], qb[j], f)
                        if want:
                            per[j] = angle(want, q[j])
                if per:
                    rows.append((sum(per.values()) / len(per), per))
            per_lag[lag] = rows
        usable = {lag: rows for lag, rows in per_lag.items() if rows}
        if not usable:
            out['unpaired'].append(dict(key=hex(key), puppet_lines=len(samples), authority_lines=len(pool), joints=len(joints)))
            continue
        most = max(len(r) for r in usable.values())
        best = min((lag for lag, rows in usable.items() if len(rows) >= max(1, most // 2)),
                   key=lambda lag: (sum(m for m, _ in usable[lag]) / len(usable[lag]), lag))
        rows = usable[best]
        means = [m for m, _ in rows]
        by_joint = {}
        for _, per in rows:
            for j, a in per.items():
                by_joint.setdefault(j, []).append(a)
        worst = sorted(((sum(v) / len(v), j) for j, v in by_joint.items()), reverse=True)[:WORST]
        out['members'][hex(key)] = dict(
            best_lag_ms=best, mean=round(sum(means) / len(means), 3), median=round(percentile(means, .5), 3),
            p90=round(percentile(means, .9), 3), samples=len(rows), joints_compared=len(joints),
            worst_joints=[dict(joint=names.get(j, f'joint {j}'), index=j, mean=round(a, 3)) for a, j in worst],
            mean_by_lag={str(lag): round(sum(m for m, _ in r) / len(r), 3) for lag, r in usable.items()})
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('auth_log'); ap.add_argument('puppet_log')
    ap.add_argument('--from', dest='t_from', type=int); ap.add_argument('--to', dest='t_to', type=int)
    ap.add_argument('--lag-max', type=int, default=LAG_MAX); ap.add_argument('--clock', choices=('t', 'wall'), default='t')
    a = ap.parse_args(argv)
    read = lambda p: open(p, errors='replace').read()
    json.dump(compare(read(a.auth_log), read(a.puppet_log), a.t_from, a.t_to, a.lag_max, a.clock), sys.stdout, indent=1)
    print()
    return 0


if __name__ == '__main__':
    sys.exit(main())
