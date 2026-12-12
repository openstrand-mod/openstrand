#!/usr/bin/env python3
"""Offline tracer alignment of replayed shots (D4): pair the shooter's `SHOTCAP` lines with the receiver's `SHOTR` lines by the
wire shot id and measure where the replay was made.

The mod logs, bounded to the first eight of each per session on the game thread:
  SHOTCAP id N attack 0x.. weapon W mag M origin X Y Z dir X Y Z speed S anchor X Y Z yaw YA flags F     (the sender)
  SHOTR from P id N attack 0x.. origin X Y Z dir X Y Z body X Y Z bodyyaw YB anchor X Y Z have_body yes|no  (a receiver)
The replay origin must be the drawn body's root moved by the shot's anchor in the body's yaw frame (shotrules::fromYawFrame, the
same call prepare() makes), so a replay that started at the shooter's real root or at the sender's old place shows up as an
origin error. The direction compared is the one the payload carried; the replay's target is built from it. Nothing here is a
screen or a log-only guess: both values come from the mod's own state at capture and at replay.

Usage: shots_align.py SENDER_LOG RECEIVER_LOG   ->  JSON {"pairs": [...], "ok": bool, "why": ...}
       from Python: align(sender_text, receiver_text) -> dict(pairs=[...], ok, why)
"""
import json
import math
import re
import sys

SHOTCAP_RX = re.compile(
    r'^SHOTCAP id (\d+) attack 0x([0-9a-fA-F]+) weapon (\d+) mag (\d+) origin (\S+) (\S+) (\S+) dir (\S+) (\S+) (\S+) '
    r'speed (\S+) anchor (\S+) (\S+) (\S+) yaw (\S+) flags (\d+)', re.M)
SHOTR_RX = re.compile(
    r'^SHOTR from (\d+) id (\d+) attack 0x([0-9a-fA-F]+) origin (\S+) (\S+) (\S+) dir (\S+) (\S+) (\S+) '
    r'body (\S+) (\S+) (\S+) bodyyaw (\S+) anchor (\S+) (\S+) (\S+) have_body (yes|no)', re.M)
MAX_ORIGIN_ERR_M = 1.5   # the anchored origin stays within this of the sent origin (shotrules::AnchorMaxM); a replay that did not anchor is farther
MAX_DIR_DEG = 2.0


def _f(x):
    try:
        return float(x)
    except (TypeError, ValueError):
        return None


def shotcaps(text):
    """{id: {attack, origin [x,y,z], dir, speed, anchor, yaw, flags}} from a sender's log."""
    out = {}
    for m in SHOTCAP_RX.finditer(text or ''):
        out[int(m.group(1))] = dict(attack=int(m.group(2), 16), origin=[float(m.group(i)) for i in (5, 6, 7)],
                                    dir=[float(m.group(i)) for i in (8, 9, 10)], speed=float(m.group(11)),
                                    anchor=[float(m.group(i)) for i in (12, 13, 14)], yaw=float(m.group(15)), flags=int(m.group(16)))
    return out


def shotreplays(text):
    """The receiver's `SHOTR` lines as dicts (from, id, attack, origin, dir, body, bodyyaw, anchor, have_body)."""
    out = []
    for m in SHOTR_RX.finditer(text or ''):
        out.append(dict(source=int(m.group(1)), id=int(m.group(2)), attack=int(m.group(3), 16),
                        origin=[float(m.group(i)) for i in (4, 5, 6)], dir=[float(m.group(i)) for i in (7, 8, 9)],
                        body=[float(m.group(i)) for i in (10, 11, 12)], bodyyaw=float(m.group(13)),
                        anchor=[float(m.group(i)) for i in (14, 15, 16)], have_body=m.group(17) == 'yes'))
    return out


def from_yaw_frame(anchor, yaw, body):
    """shotrules::fromYawFrame: the anchor (x forward, y left, z up) at BODY in a yaw frame (radians)."""
    c, s = math.cos(yaw), math.sin(yaw)
    return [body[0] + anchor[0] * c - anchor[1] * s, body[1] + anchor[0] * s + anchor[1] * c, body[2] + anchor[2]]


def _dist(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def _angle(a, b):
    na, nb = math.sqrt(sum(x * x for x in a)), math.sqrt(sum(x * x for x in b))
    if na == 0 or nb == 0:
        return None
    dot = max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)) / (na * nb)))
    return math.degrees(math.acos(dot))


def align(sender_text, receiver_text):
    """Every paced replay against its capture: dict(pairs=[{id, origin_err_m, dir_deg, method}], ok, why, unmatched). A pair
    whose replay is not anchored (the body was not shown) is not judged and is counted in `unmatched` with its reason."""
    caps, reps = shotcaps(sender_text), shotreplays(receiver_text)
    pairs, unmatched = [], []
    for r in reps:
        cap = caps.get(r['id'])
        if not cap:
            unmatched.append(dict(id=r['id'], why='no SHOTCAP with this id in the sender log'))
            continue
        if not r['have_body']:
            unmatched.append(dict(id=r['id'], why='the receiver did not show the shooter body: the sent origin was used, not the drawn body'))
            continue
        if not (cap['flags'] & 2):   # shotrules::Anchored
            unmatched.append(dict(id=r['id'], why='the shot was not anchored by the sender'))
            continue
        expected = from_yaw_frame(r['anchor'], r['bodyyaw'], r['body'])
        pairs.append(dict(id=r['id'], source=r['source'], origin_err_m=round(_dist(r['origin'], expected), 3),
                          dir_deg=round(_angle(r['dir'], cap['dir']) or 0.0, 3),
                          sent_origin_m=round(_dist(r['origin'], cap['origin']), 3)))
    ok = bool(pairs) and all(p['origin_err_m'] <= MAX_ORIGIN_ERR_M and p['dir_deg'] <= MAX_DIR_DEG for p in pairs)
    why = None if ok else ('no anchored replay pair' if not pairs else 'the replay origin is not the drawn body + anchor')
    return dict(pairs=pairs, unmatched=unmatched, ok=ok, why=why, max_origin_err_m=MAX_ORIGIN_ERR_M, max_dir_deg=MAX_DIR_DEG)


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    sender = open(argv[0], encoding='utf-8', errors='replace').read()
    receiver = open(argv[1], encoding='utf-8', errors='replace').read()
    print(json.dumps(align(sender, receiver), indent=1))
    return 0 if align(sender, receiver)['ok'] else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
