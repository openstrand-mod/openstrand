#!/usr/bin/env python3
"""World cargo, live session 1. Two copies from `TRIO_SLOTS=0,1 dskit trio up TAG --baseline ep1 --only quicksave1`.
Sends the mod's `wcargo` test verbs (mod/worldlab.h) and the existing `rec`, `delete`, `create`,
`puppet.ride` and `puppet.story` lines to either copy, reads the answer from that copy's mod log and, for the checks that compare
the two copies, prints a verdict. Reads the log only; the verbs are the only thing it writes (through ds.py, as every kit tool).

  dskit worldcargo_live1.py TAG send SLOT LINE..              one test line to a copy (`puppet.cargo` unless the first word is FILE.VERB such as
                                                              puppet.ride, puppet.story); the new WCARGO/CARGO/RIDE/STORY lines are printed
  dskit worldcargo_live1.py TAG w0                            order cargo is not map cargo: the in-world records with a mission and no GUID
  dskit worldcargo_live1.py TAG w1                            GUID census of both copies compared
  dskit worldcargo_live1.py TAG g0                            generator census of both copies compared
  dskit worldcargo_live1.py TAG c1 before|after               the mission counter of both copies, kept in the evidence folder, compared
  dskit worldcargo_live1.py TAG find SLOT GUID                records carrying the GUID in that copy (W2 W3 W4: how many)
  dskit worldcargo_live1.py TAG pick SLOT GUID                walk-free pick-up: the porter placed 0.9 m from the item and E tapped (W2)
  dskit worldcargo_live1.py TAG delete SLOT GUID              the game's DeleteBaggage on the record with that GUID (W3, W4); its place is kept
  dskit worldcargo_live1.py TAG away SLOT [KM]                the porter's place kept, then to KM km (3) east by goto 25 m over the ground, 20 s
  dskit worldcargo_live1.py TAG back SLOT                     the kept place restored exactly (`place`), 25 s for the stream-in
  dskit worldcargo_live1.py TAG crate SLOT HASH [DX]          W4: DX m (20) from the item's place a crate of item hash HASH, then `wcargo tag`
                                                              of the GUID given by --guid; `crate ... --untag` clears it
  dskit worldcargo_live1.py TAG save SLOT | load SLOT N      `puppet.story save 1` / `load N` (N = type*100 + slot, `send SLOT story state 0`)

The run tags come from the trio session (`dskit trio status`); --run-tag S0TAG overrides them (both copies, s1 as TAG-s1).
What each verdict means and what to look for in the log: docs/story.md "World cargo live session 1"; the order is below.

Checklist (one warm session, about 1 hour; `dskit trio up` leaves both copies in the world at quicksave1):
  1  w0      units 2 and 3 are order cargo: verdict w0 PASS (cat 1 or 2, mission set, guid none).
  2  w1      GUID census both copies: verdict w1 SAME_SET (digests equal), PASS needs GUID rows with the same hash and place within 1 cm.
  3  g0      generator census: verdict g0 PASS when sorted, uid_seed_digest equal, no slot with more than one node.
  4  c1      `c1 before` now; `c1 after` after step 7: PASS when the counter is unchanged by the load (saved), RESET when it dropped.
  5  w2      pick GUID E in s0 (`pick 0 E`), `away 0`, `back 0`, `find 0 E`: PASS when exactly one record carries E (loc 2, s0).
             Also `find 1 E`: s1's copy gone is the ledger's/our doing: here it only shows whether s1 still has it (no feature runs).
  6  w5      with E still carried: `save 0`, then in s0 the title and Continue by hand (or `load 0 N` in the world),
             `find 0 E`: PASS when handle and guid are unchanged and still one record.   (then `c1 after`)
  7  w3      `delete 1 F` (F another GUID item), `away 1`, `back 1`, `find 1 F`: a record again = RESPAWN (the ledger must keep it out);
             none = the game keeps a used list. Then again after `save 1`, title, Continue.
  8  w4      `delete 1 X`, `crate 1 HASH --guid X`, `away 1`, `back 1`, `find 1 X`: PASS when the crate is the only record with X;
             `crate 1 HASH --untag`, `delete` the crate (`delete 1 X` finds it by GUID, but untag first), `away`, `back`: X is back.
Caution: `goto` snaps to terrain and can put a porter on a roof: `away` asks 25 m over the ground read by `groundz`, `back` uses `place`
(exact). Nothing here walks; a porter left sitting is woken with two `tap C`.
"""
import argparse
import json
import math
import os
import re
import subprocess
import sys
import time
from pathlib import Path

KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT))
import kitenv
LAB = kitenv.LAB
ANSWER = re.compile(r'^(WCARGO|CARGO|RIDE|STORY|GROUNDZ|PAD|CASES|REST)\b')
DONE = {'census': r'^WCARGO row=end mode=', 'gen': r'^WCARGO row=end gen\b', 'counter': r'^WCARGO row=counter\b', 'tag': r'^WCARGO row=(tag|untag) ',
        'rec': r'^CARGO rec \d+ ', 'refused': r'^WCARGO refused'}


# ---- pure parts (tests/test_worldcargo_live1.py) ---------------------------------------------------------------------
def fields(line):
    """{key: value} of the `key=value` words of one log line (the first of a repeated key wins), plus 'text'."""
    out = {'text': line}
    for word in line.split():
        if '=' in word:
            key, _, value = word.partition('=')
            out.setdefault(key, value)
    return out


def rows(lines, kind):
    """The parsed `WCARGO row=KIND` lines."""
    return [fields(l) for l in lines if l.startswith(f'WCARGO row={kind} ')]


def end_of(lines, kind=None):
    for l in reversed(lines):
        if l.startswith('WCARGO row=end') and (kind is None or f' {kind}' in l):
            return fields(l)
    return None


def place(row):
    return tuple(float(v) for v in row['at'].split(','))


def w0_verdict(used_rows):
    """W0: units 2 and 3 are order cargo. The in-world records with a mission and no GUID, category 1 or 2."""
    order = [r for r in used_rows if r.get('loc') == '1' and r.get('guid') == 'none' and int(r.get('mission', '0x0'), 16) and r.get('cat') in ('1', '2')]
    return ('PASS' if len(order) >= 2 else 'FAIL', {'order_records': [(r['i'], r['mission'], r['unit'], r['cat']) for r in order]})


def w1_verdict(rows_a, end_a, rows_b, end_b, tol=0.01):
    """W1: the same GUIDs with the same hash and place (within tol metres) in both copies."""
    a = {r['guid']: r for r in rows_a if r.get('guid') not in (None, 'none')}
    b = {r['guid']: r for r in rows_b if r.get('guid') not in (None, 'none')}
    both, only_a, only_b = sorted(set(a) & set(b)), sorted(set(a) - set(b)), sorted(set(b) - set(a))
    differ_hash = [g for g in both if a[g]['hash'] != b[g]['hash']]
    # a carried record has no world place: only records in the world in both are compared
    moved = [(g, a[g]['at'], b[g]['at']) for g in both if a[g].get('loc') == '1' and b[g].get('loc') == '1' and max(abs(x - y) for x, y in zip(place(a[g]), place(b[g]))) > tol]
    same_set = bool(end_a and end_b and end_a.get('guid_place_digest') == end_b.get('guid_place_digest') and end_a.get('guid_hash_digest') == end_b.get('guid_hash_digest'))
    detail = {'guids_a': len(a), 'guids_b': len(b), 'common': len(both), 'only_a': only_a[:10], 'only_b': only_b[:10], 'hash_differs': differ_hash[:10], 'moved': moved[:10],
              'digests_equal': same_set, 'duplicates_a': int(end_a['dup_guids']) if end_a else None, 'duplicates_b': int(end_b['dup_guids']) if end_b else None,
              'truncated': bool(end_a and end_a.get('truncated') == '1') or bool(end_b and end_b.get('truncated') == '1')}
    if not a and not b:
        return 'NO_GUIDS (map items carry none: the design falls back to hash + place)', detail
    if both and not only_a and not only_b and not differ_hash and not moved:
        return ('PASS' if same_set else 'PASS_ROWS_DIGEST_DIFFERS'), detail
    return ('GUIDS_DIFFER' if not both else 'PARTIAL'), detail


def g0_verdict(end_a, end_b):
    if not end_a or not end_b or 'slots' not in end_a or 'slots' not in end_b:
        return 'FAIL (a copy did not answer)', {}
    detail = {k: (end_a.get(k), end_b.get(k)) for k in ('slots', 'sorted', 'uid_seed_digest', 'state_digest', 'with_nodes', 'multi_node', 'node_mismatch',
                                                        'disabled', 'rec_found', 'rec_missing', 'unreadable', 'resources')}
    ok = all(e.get('sorted') == 'yes' and e.get('unreadable') == '0' and e.get('multi_node') == '0' for e in (end_a, end_b)) \
        and end_a['uid_seed_digest'] == end_b['uid_seed_digest'] and end_a['slots'] == end_b['slots']
    return ('PASS' if ok else 'CHECK'), detail


def c1_verdict(before, after):
    """C1: the mission counter after the load. before/after: ints."""
    return 'SAVED' if after >= before else 'RESET', {'before': before, 'after': after}


# ---- the copies ------------------------------------------------------------------------------------------------------
def run_tags(tag, override=None):
    if override:
        ev = Path(kitenv.N + '-live')   # the copies that run has: without a session it may be any of the three
        return {s: override for s in (0, 1, 2) if (ev / (f'run-{override}.json' if s == 0 else f'run-{override}-s{s}.json')).exists()}
    import trio
    session = trio.current(trio.Places(trio.state_dir()))
    return {int(k): v for k, v in session['active'].items()}


class Copy:
    def __init__(self, slot, tag, ev):
        self.slot, self.tag = slot, tag
        name = f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json'
        self.run = json.loads((Path(ev) / name).read_text())
        stamp = f"{self.run['pid']}-{self.run['created']:016x}"
        self.log = LAB / f's{slot}/redirect-data/mod/mod-{stamp}.log'

    def size(self):
        return self.log.stat().st_size if self.log.exists() else 0

    def since(self, mark):
        if not self.log.exists():
            return ''
        with self.log.open('rb') as f:
            f.seek(mark)
            return f.read().decode('utf-8', 'replace')

    def send(self, words, until=None, timeout=25):
        """One line to the copy (ds.py cmd), then the new answer lines until `until` (a regex on one line) shows or the time is up."""
        words = [str(w) for w in words]
        file, rest = (words[0], words[1:]) if '.' in words[0] and not words[0].replace('.', '').isdigit() else ('puppet.cargo', words)
        mark = self.size()
        done = subprocess.run([sys.executable, '-B', str(KIT / 'ds.py'), str(self.slot), self.tag, 'cmd', file, *rest], capture_output=True, text=True, timeout=60)
        if done.returncode:
            raise SystemExit(f's{self.slot}: {(done.stdout + done.stderr).strip()[-300:]}')
        end, rx = time.time() + timeout, re.compile(until or DONE['refused'], re.M)
        lines = []
        while time.time() < end:
            time.sleep(0.4)
            lines = [l for l in self.since(mark).splitlines() if ANSWER.match(l)]
            if any(rx.search(l) for l in lines) or any(re.match(DONE['refused'], l) for l in lines):
                break
        return lines


def census(copy, *words):
    lines = copy.send(['wcargo', 'census', *words], until=DONE['census'], timeout=40)
    return rows(lines, 'rec'), end_of(lines), lines


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[1], formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('tag'), p.add_argument('step'), p.add_argument('args', nargs='*')
    p.add_argument('--run-tag'), p.add_argument('--guid'), p.add_argument('--untag', action='store_true')
    a = p.parse_args(argv)
    ev = Path(kitenv.N + '-live')
    tags = run_tags(a.tag, a.run_tag)
    copies = {s: Copy(s, t, ev) for s, t in tags.items()}
    state = ev / f'worldcargo-{a.tag}-state.json'
    mem = json.loads(state.read_text()) if state.exists() else {}
    save = lambda: state.write_text(json.dumps(mem, indent=1))
    out = lambda title, verdict, detail: print(json.dumps({'step': title, 'verdict': verdict, **detail}, indent=1))
    s = a.step
    if s == 'send':
        for l in copies[int(a.args[0])].send(a.args[1:], until='|'.join(list(DONE.values()) + [r'^RIDE \w+ (done|refused|unavailable)', r'^STORY test:']), timeout=40):
            print(l)
    elif s == 'w0':
        r, e, _ = census(copies[0], 'used')
        v, d = w0_verdict(r); out('W0', v, {**d, 'used': e and e.get('used')})
    elif s == 'w1':
        (ra, ea, _), (rb, eb, _) = census(copies[0], 'guid'), census(copies[1], 'guid')
        v, d = w1_verdict(ra, ea, rb, eb); out('W1', v, d)
        mem['w1_rows'] = {'s0': [x['text'] for x in ra], 's1': [x['text'] for x in rb]}; save()
    elif s == 'g0':
        ends = []
        for slot in (0, 1):
            lines = copies[slot].send(['wcargo', 'gen', 'all'], until=DONE['gen'], timeout=60); ends.append(end_of(lines, 'gen'))
            mem[f'g0_s{slot}'] = lines[:400]
        save(); v, d = g0_verdict(*ends); out('G0', v, d)
    elif s == 'c1':
        vals = {}
        for slot in (0, 1):
            m = re.search(r'counter=(\d+)', ' '.join(copies[slot].send(['wcargo', 'counter'], until=DONE['counter'], timeout=15)))
            vals[slot] = int(m.group(1)) if m else None
        if a.args[0] == 'before':
            mem['c1_before'] = vals; save(); out('C1', 'RECORDED', {'counters': vals})
        else:
            before = {int(k): v for k, v in mem.get('c1_before', {}).items()}
            res = {slot: c1_verdict(before[slot], vals[slot]) for slot in vals if vals[slot] is not None and before.get(slot) is not None}
            out('C1', 'SAVED' if res and all(v[0] == 'SAVED' for v in res.values()) else 'RESET_OR_UNREAD', {'per_slot': {k: v[1] for k, v in res.items()}})
    elif s == 'find':
        r, e, lines = census(copies[int(a.args[0])], 'find', a.args[1])
        out('find', f"{len(r)} record(s)", {'rows': [x['text'] for x in r], 'end': e and e['text']})
    elif s == 'delete':
        slot, guid = int(a.args[0]), a.args[1]
        r, e, _ = census(copies[slot], 'used') if guid.startswith('rec:') else census(copies[slot], 'find', guid)
        if guid.startswith('rec:'): r = [q for q in r if q['text'].split(' i=')[1].split()[0] == guid[4:]]
        if len(r) != 1:
            raise SystemExit(f'{len(r)} records carry {guid} in s{slot}: nothing deleted')
        mem[f'deleted_{guid}'] = {'slot': slot, 'at': r[0]['at'], 'hash': r[0]['hash'], 'index': r[0]['i']}; save()
        print('\n'.join(copies[slot].send(['delete', r[0]['i']], until=r'^CARGO delete id=', timeout=15)))
        r, e, _ = census(copies[slot], 'find', guid); out('delete', f"{len(r)} record(s) left", {'kept': mem[f'deleted_{guid}']})
    elif s == 'pick':
        slot, guid = int(a.args[0]), a.args[1]
        r, e, _ = census(copies[slot], 'used') if guid.startswith('rec:') else census(copies[slot], 'find', guid)
        if guid.startswith('rec:'): r = [q for q in r if q['text'].split(' i=')[1].split()[0] == guid[4:]]
        if len(r) != 1:
            raise SystemExit(f'{len(r)} records carry {guid} in s{slot}')
        x, y, z = place(r[0])
        c = copies[slot]
        c.send(['puppet.ride', 'on'], until=r'RIDE command on', timeout=10); time.sleep(3)
        c.send(['puppet.ride', 'place', x, y + 0.9, z, 270], until=r'RIDE place done', timeout=20); time.sleep(4)
        subprocess.run([sys.executable, '-B', str(KIT / 'ds.py'), str(slot), c.tag, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000'], capture_output=True, text=True, timeout=90); time.sleep(4)   # the crate recipe (caseledger_smoke PICKUP)
        r, e, _ = census(c, 'used') if guid.startswith('rec:') else census(c, 'find', guid); out('pick', f"{len(r)} record(s)", {'rows': [q['text'] for q in r]})
    elif s in ('away', 'back'):
        slot = int(a.args[0]); c = copies[slot]
        if s == 'away':
            km = float(a.args[1]) if len(a.args) > 1 else 3.0
            pres = LAB / f's{slot}/redirect-data/mod' / f"presence-{c.run['pid']}-{c.run['created']:016x}.jsonl"
            local = None
            for line in reversed(pres.read_text(errors='replace').splitlines()[-400:]):
                try:
                    l = json.loads(line)['local']
                except Exception:
                    continue
                if l.get('available'):
                    local = l; break
            if not local:
                raise SystemExit('the porter place is not in the presence log')
            here = {'x': local['x'], 'y': local['z'], 'z': local['y'], 'yaw': local['yaw_deg']}   # presence axes (x, height, z) to game axes
            mem[f's{slot}_home'] = here; save()
            tx, ty = here['x'] + km * 1000, here['y']
            gz = [l for l in c.send(['groundz', f'{tx:.0f}', f'{ty:.0f}'], until=r'^GROUNDZ ', timeout=15) if l.startswith('GROUNDZ')]
            m = re.match(r'GROUNDZ (\S+) (\S+) (\S+)', gz[-1]) if gz else None
            if not m or m.group(3) in ('none', '?', 'null'):
                raise SystemExit(f'no ground height at {tx:.0f} {ty:.0f}: pick another KM ({gz})')
            c.send(['puppet.ride', 'on'], until=r'RIDE command on', timeout=10); time.sleep(3)
            ans = c.send(['puppet.ride', 'goto', f'{tx:.1f}', f'{ty:.1f}', f'{float(m.group(3)) + 25:.1f}'], until=r'RIDE goto (done|refused|unavailable)', timeout=45)
            time.sleep(20); out('away', 'WENT', {'home': here, 'to': [tx, ty], 'answers': ans[-3:]})
        else:
            h = mem.get(f's{slot}_home')
            if not h:
                raise SystemExit('no kept place: run away first')
            ans = c.send(['puppet.ride', 'place', h['x'], h['y'], h['z'], h['yaw']], until=r'RIDE place (done|refused|unavailable)', timeout=45)
            time.sleep(25); out('back', 'RETURNED', {'home': h, 'answers': ans[-3:]})
    elif s == 'crate':
        slot, hash_ = int(a.args[0]), a.args[1]; c = copies[slot]
        if a.untag:
            r, e, _ = census(c, 'used'); tagged = [x for x in r if x.get('guid') == (a.guid or '')]
            for x in tagged:
                print('\n'.join(c.send(['wcargo', 'untag', x['i']], until=DONE['tag'], timeout=15)))
            return
        guid = a.guid or sys.exit('--guid X needed')
        dx = float(a.args[2]) if len(a.args) > 2 else 20.0
        d = mem.get(f'deleted_{guid}') or sys.exit('delete that GUID first (its place is kept)')
        x, y, z = (float(v) for v in d['at'].split(','))
        c.send(['puppet.ride', 'on'], until=r'RIDE command on', timeout=10); time.sleep(3)
        c.send(['puppet.ride', 'place', x + dx, y, z, 90], until=r'RIDE place done', timeout=20); time.sleep(4)
        before = {r_['i'] for r_ in census(c, 'used')[0]}
        c.send(['create', hash_], until=r'^CARGO create id=', timeout=15); time.sleep(3)
        new = [r_ for r_ in census(c, 'used')[0] if r_['i'] not in before]
        if len(new) != 1:
            raise SystemExit(f'{len(new)} new records after create: not tagging ({[n["text"] for n in new]})')
        out('crate', 'TAGGING', {'record': new[0]['text']})
        print('\n'.join(c.send(['wcargo', 'tag', new[0]['i'], guid], until=DONE['tag'], timeout=15)))
        r, e, _ = census(c, 'find', guid); out('crate', f"{len(r)} record(s) with the GUID", {'rows': [q['text'] for q in r]})
    elif s == 'save':
        print('\n'.join(copies[int(a.args[0])].send(['puppet.story', 'save', '1'], until=r'STORY test: (asked|save not asked)', timeout=20)))
    elif s == 'load':
        print('\n'.join(copies[int(a.args[0])].send(['puppet.story', 'load', a.args[1]], until=r'STORY test: load', timeout=20)))
    else:
        p.error('unknown step')


if __name__ == '__main__':
    main()
