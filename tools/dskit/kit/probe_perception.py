#!/usr/bin/env python3
"""Enemy perception, hypotheses H1-H9 (mod research/enemy-perception.md) in one run on s0, judged from the mod's `PERC {json}` state lines.
Usage: probe_perception.py TAG [--only H1,H5] [--dry] [--keep | --warm] | --list. Needs a mod checkout with the lab
`perc` lines and `lpredirect` (H8's id stand-in).

The scene is labcmd's (ep3-28h, open ground by Lake Knot, PLAY + puppet_probe), so it runs warm on a labcmd --keep game:
the porter at PERC_AT (default 1145 295 165), godmode on (PERC_GODMODE=0: off), the stand-in partner's body 35 m east
(PERC_PARTNER, coop-partner arguments), `targetinfo 2` (body 1 = the partner's), then ONE follow-mode MULE spawned
PERC_MULE_AT (default 1145 400, about 105 m north) so its threat records are empty before it sees the porter.

Order (read-only first, then the reversible writes, each put back before the next):
  world  goto, partner, godmode, targetinfo, `perc body 0|1`
  H1     `perc mgr`: every AI's AI+0x3988 is mgr+0xca7e8 and both manager globals are one object
  H9     the same read: the 8 per-player records follow PlayerManager list 0 (read only: never a stand-in Player)
  spawn  the MULE, `spawned` until alive, `perc ai last 0` (its AI, free threat slots, set, channels)
  H4     write watches on the first 4 free threat-slot object qwords, armed before the porter is seen; `perc ai last 0`
         every 3 s until a record holds the porter (PERC_ENGAGE_S, 120); `watchreport`: who wrote it (stack)
  H2     `perc ai last 0` samples before and during the fight: the porter's entity is in AI+0x30 iff a threat record's
         object is his +0x170 object; then a 1-byte write watch on AI+0x20 (who marks the set dirty)
  H5     an execute watch at 0x2e8dd89 (the player channel's single notice) and samples of the MULE's player channel:
         one entry (the porter) near him; the watch's rbx is that channel
  H3     execute counts at the no-perception sites (three rounds of four debug registers, PERC_WATCH_S each)
  H6     `perc filter last 0 block1` for PERC_HOLD_S (20 s): kind-1 calls rejected, other kinds passed on; restored
  H3     (writes) `perc mute last 0 count`, then `noop` for PERC_HOLD_S: does the MULE drop the porter? restored
  H7     `lpredirect last 1` + `lpredirect id on` (id 1 resolves to the body's stand-in actor), `perc stim 1 id 1`:
         nodes of the body's object with GameActorID 1; `perc filter last 0 count`: the player channel holds 2
  H8     `perc filter last 0 swap 1`: the body's entry in [0], a kind-1 knowledge item with GameActorID 1, the MULE
         closer to the body than before
  end    every write put back (filter, mute, stim, lpredirect id/off, watch off, godmode off), `despawn all`
--only H1,H5 runs those hypotheses (world, and spawn when one needs the MULE, always run; end always runs).
Verdicts per hypothesis (SUPPORTED, REFUTED, INCONCLUSIVE, NOT RUN) with the raw numbers: <evidence>/perception-TAG.json
and .md, rewritten after every hypothesis, so a stopped run keeps what it had. Nothing is judged in a dry run."""
import json, os, re, sys
from probekit import Probe, PLAY, OUTDOORS, Stop

AT = os.environ.get('PERC_AT', ' '.join(OUTDOORS)).split()
MULE_AT = os.environ.get('PERC_MULE_AT', '1145 400').split()
PARTNER = os.environ.get('PERC_PARTNER', '--follow --offset 35 0 0').split()
GODMODE = os.environ.get('PERC_GODMODE', '1') != '0'
ENGAGE_S = float(os.environ.get('PERC_ENGAGE_S', '120'))
WATCH_S = float(os.environ.get('PERC_WATCH_S', '12'))
HOLD_S = float(os.environ.get('PERC_HOLD_S', '20'))
HYPS = ('H1', 'H9', 'H4', 'H2', 'H5', 'H3', 'H6', 'H7', 'H8')
NEEDS_MULE = {'H4', 'H2', 'H5', 'H3', 'H6', 'H7', 'H8'}
# H3's sites: the no-perception component's update and branches, the group functions, the player channel's notice call.
H3_SITES = (('0x2ae7c30', 'no-perception update (vfunc_5 entry)'), ('0x2ae7d92', 'MsgDSSetKnowledge send'), ('0x2ae7ee0', 'no-perception branch'),
            ('0x2ae7fd8', 'no-perception branch'), ('0x2ae810a', 'no-perception branch'), ('0x2b221d4', 'group 0x2b22020'),
            ('0x2b2241e', 'group 0x2b22020'), ('0x2b233e1', 'group 0x2b231c0'), ('0x2b2b6f6', 'group 0x2b2b310'), ('0x2b2ad95', 'group 0x2b2ac20'),
            ('0x2e8dda0', 'player channel notice (visual)'))
NOTICE_SITE = '0x2e8dd89'
PERC = re.compile(r'^PERC (\w+) (\{.*\})\s*$', re.M)
REFUSED = re.compile(r'^PERC refused: (.*)$', re.M)
SLOT_HEAD = re.compile(r'^WATCH slot (\d) (0x[0-9a-f]+) \((.*?)\) len (\d+) (\w+) hits (\d+)', re.M)
SLOT_ROW = re.compile(r'^WATCH slot (\d) #(\d+) rip (\S+) count (\d+) tid \S+(?: value (\S+)->(\S+) last (\S+))? regs (.*?) stack (.*)$', re.M)
ARMED = re.compile(r'^WATCH slot (\d) armed: (\S+)', re.M)
SPAWN_ROW = re.compile(r'^SPAWNREG (\d+) mule x\d+ (queued|placing|alive|releasing|gone|refused)', re.M)


# ---- reading the mod's answers (pure) ----
def last_json(text, verb):
    """The last `PERC VERB {json}` of text as a dict, or None."""
    got = None
    for m in PERC.finditer(text or ''):
        if m.group(1) == verb:
            try: got = json.loads(m.group(2))
            except ValueError: pass
    return got
def watch_report(text):
    """watchreport text -> {slot: dict(address, label, hits, rows=[dict(rip, count, value, regs, stack)])}."""
    out = {}
    for m in SLOT_HEAD.finditer(text or ''):
        out[int(m.group(1))] = dict(address=m.group(2), label=m.group(3), type=m.group(5), hits=int(m.group(6)), rows=[])
    for m in SLOT_ROW.finditer(text or ''):
        regs = dict(re.findall(r'(\w+)=(0x[0-9a-f]+|\S+)', m.group(8)))
        out.setdefault(int(m.group(1)), dict(address=None, label='', type='', hits=0, rows=[]))['rows'].append(
            dict(rip=m.group(3), count=int(m.group(4)), before=m.group(5), value=m.group(6), last=m.group(7), regs=regs, stack=m.group(9).strip()))
    return out
def num(v):
    try: return int(v, 16) if isinstance(v, str) else int(v)
    except (TypeError, ValueError): return None
def channel(ai, cid=1):
    for c in (ai or {}).get('channels') or []:
        if c.get('id') == cid: return c
    return None
def kind_ids(ai, kind=1):
    ids = []
    for g in (ai or {}).get('knowledge') or []:
        if g.get('kind') == kind: ids += [num(i) for i in g.get('ids') or []]
    return ids
def dist(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** .5 if a and b else None
def V(verdict, why, **numbers): return dict(verdict=verdict, why=why, numbers=numbers)


# ---- the verdicts (pure: each from the parsed state) ----
def judge_h1(mgr):
    if not mgr: return V('INCONCLUSIVE', 'no perc mgr answer')
    n, read, equal = mgr.get('ais'), mgr.get('ai_ctx_read', 0), mgr.get('ai_ctx_equal', 0)
    nums = dict(ais=n, read=read, equal=equal, zero=mgr.get('ai_ctx_zero'), other=mgr.get('ai_ctx_other'), same_globals=mgr.get('same'),
                ctx=mgr.get('ctx'), ctx70_is_record0=mgr.get('first_ctx_plus70_is_record0'))
    if not read: return V('INCONCLUSIVE', 'no AI context read (no AIs)', **nums)
    if equal == read and mgr.get('same'): return V('SUPPORTED', f'all {read} AIs hold mgr+0xca7e8; both globals one object', **nums)
    if not mgr.get('same') and equal == read: return V('INCONCLUSIVE', 'every AI holds mgr+0xca7e8 but the two globals differ', **nums)
    return V('REFUTED', f'{read - equal} of {read} AIs hold another context', **nums)
def judge_h9(mgr):
    if not mgr: return V('INCONCLUSIVE', 'no perc mgr answer')
    l0 = (mgr.get('list0') or {}).get('players') or []; recs = mgr.get('records') or []
    nums = dict(list0=[p.get('p') for p in l0], records=[r.get('player') for r in recs], list3=[p.get('p') for p in (mgr.get('list3') or {}).get('players') or []])
    if not l0: return V('INCONCLUSIVE', 'PlayerManager list 0 is empty or unreadable', **nums)
    if mgr.get('records_follow_list0'): return V('SUPPORTED', f'record i holds list 0 player i for all {len(l0)}, the rest empty', **nums)
    return V('REFUTED', 'a record is off its list-0 slot', **nums)
def judge_h4(report, porter_object, engaged):
    """report: watch_report of the free-slot watches. The porter's record write: a row whose new value is his object."""
    nums = dict(engaged=engaged, porter_object=porter_object, slots={s: dict(label=v['label'], hits=v['hits']) for s, v in report.items()})
    hits = [dict(slot=s, **r) for s, v in report.items() for r in v['rows'] if porter_object and num(r.get('value')) == num(porter_object)]
    if hits:
        h = hits[0]; nums.update(writer_rip=h['rip'], writer_stack=h['stack'], writes=len(hits))
        known = {'0x2518030': 'AlertForEntity path (0x24ffa90 -> 0x2518030)', '0x2e905b8': 'AISetKnowledge', '0x2e4f': 'visual sensor'}
        path = next((name for k, name in known.items() if k[2:] in (h['rip'] + ' ' + h['stack'])), 'another writer')
        return V('SUPPORTED', f"the porter's record written at {h['rip']} ({path})", path=path, **nums)
    if not engaged: return V('INCONCLUSIVE', 'the MULE never held a porter record within the wait', **nums)
    if any(v['rows'] for v in report.values()): return V('INCONCLUSIVE', 'the watched slots were written, but not with the porter object (another slot took him)', **nums)
    return V('INCONCLUSIVE', 'no write to the watched slots (the record went to another slot)', **nums)
def judge_h2(samples):
    """samples: perc ai answers. porter in AI+0x30 (deps.porter >= 0) iff a threat record holds his object."""
    rows = [dict(t=i, in_set=(s.get('deps') or {}).get('porter', -1) >= 0, record=bool((s.get('threats') or {}).get('porter')),
                 set_count=(s.get('deps') or {}).get('count'), threats=(s.get('threats') or {}).get('count')) for i, s in enumerate(samples) if s]
    if len(rows) < 2: return V('INCONCLUSIVE', 'fewer than two reads of the AI', samples=rows)
    agree = [r for r in rows if r['in_set'] == r['record']]
    both = {(r['in_set'], r['record']) for r in rows}
    if len(agree) == len(rows) and (True, True) in both: return V('SUPPORTED', f'{len(rows)} reads: the porter in the set exactly when a record holds him', samples=rows)
    if len(agree) == len(rows): return V('INCONCLUSIVE', 'the reads agree but the MULE never held the porter', samples=rows)
    return V('REFUTED', f'{len(rows) - len(agree)} of {len(rows)} reads disagree', samples=rows)
def judge_h5(samples, report, chan_at):
    counts = [(channel(s) or {}).get('count') for s in samples if s]
    firsts = [(((channel(s) or {}).get('entries') or [{}])[0]).get('porter') for s in samples if s and (channel(s) or {}).get('count')]
    row = [r for v in report.values() for r in v['rows']]
    rbx = sorted({r['regs'].get('rbx') for r in row if r['regs'].get('rbx')})
    nums = dict(channel_counts=counts, first_is_porter=firsts, notice_hits=sum(v['hits'] for v in report.values()), notice_rbx=rbx, mule_channel=chan_at)
    seen = [c for c in counts if c]
    if not seen: return V('INCONCLUSIVE', 'the player channel was empty in every read (the porter not in view?)', **nums)
    if max(seen) == 1 and all(firsts): return V('SUPPORTED', 'one entry, the porter, whenever the channel held any; one notice call per frame at most',
                                              ours=bool(chan_at and chan_at in rbx), **nums)
    return V('INCONCLUSIVE', f'the channel held up to {max(seen)} entries (H7 decides the two-Sam case)', **nums)
def judge_h3(counts, muted, before, after, calls):
    """counts {rva: hits} of the execute rounds; muted: mute answer; before/after: perc ai around the noop hold."""
    noperc = {k: v for k, v in counts.items() if k != '0x2e8dda0'}
    nums = dict(counts=counts, mute=muted, calls_counted=calls,
                before=dict(porter=(before or {}).get('threats', {}).get('porter'), target_porter=(before or {}).get('target_porter'), alert=(before or {}).get('alert')),
                after=dict(porter=(after or {}).get('threats', {}).get('porter'), target_porter=(after or {}).get('target_porter'), alert=(after or {}).get('alert')))
    ran = any(v for v in noperc.values())
    if muted is None and not counts: return V('NOT RUN', 'no rounds and no mute', **nums)
    if not muted: return V('SUPPORTED' if ran else 'INCONCLUSIVE', ('the no-perception sites ran during the fight' if ran else 'no no-perception site ran')
                           + '; the mute did not install, so whether it HOLDS the fight is open', **nums)
    held_before = bool((before or {}).get('threats', {}).get('porter'))
    held_after = bool((after or {}).get('threats', {}).get('porter')) or bool((after or {}).get('target_porter'))
    if not held_before: return V('INCONCLUSIVE', 'the MULE did not hold the porter before the mute', **nums)
    if not held_after: return V('SUPPORTED', 'muted, the MULE dropped the porter: the no-perception path holds the fight', **nums)
    return V('REFUTED', 'muted, the MULE still holds the porter: something else holds the fight (H4 decides what)', **nums)
def judge_h6(stats, restored, before, after):
    s = (stats or {}).get('slots') or [{}]; s = s[0] if s else {}
    calls = s.get('calls') or {}
    other = sum(v for k, v in calls.items() if k != '1')
    nums = dict(rejected=s.get('rejected'), calls=calls, restored=restored, kind1_before=kind_ids(before), kind1_after=kind_ids(after),
                alert_before=(before or {}).get('alert'), alert_after=(after or {}).get('alert'))
    if not stats: return V('INCONCLUSIVE', 'the filter did not install', **nums)
    if (s.get('rejected') or 0) > 0 and other > 0 and restored == 1:
        return V('SUPPORTED', f"{s['rejected']} kind-1 entries rejected, {other} other-kind calls passed on, put back; a noise reaction was not tested", **nums)
    if (s.get('rejected') or 0) == 0: return V('INCONCLUSIVE', 'no kind-1 call reached the filter (the porter not in view?)', **nums)
    return V('INCONCLUSIVE', 'rejected, but no other kind passed or the put-back failed', **nums)
def judge_h7(stims, stats, stim):
    body = [n for n in (stims or {}).get('nodes') or [] if n.get('body')]
    s = ((stats or {}).get('slots') or [{}]); s = s[0] if s else {}
    ids = [num(i) for i in s.get('ids_seen') or []]
    nums = dict(body_nodes=(stims or {}).get('body_nodes'), body_ids=[n.get('id') for n in body], made=(stim or {}).get('made'), refused=(stim or {}).get('refused'),
                written=(stim or {}).get('written'), max_count=s.get('max_count'), ids_seen=s.get('ids_seen'), count_hist=s.get('count_hist'))
    if not body: return V('REFUTED' if (stim or {}).get('made') else 'INCONCLUSIVE', 'no node of the body in the global list', **nums)
    if not any(num(n.get('id')) == 1 for n in body): return V('INCONCLUSIVE', 'body nodes, but none with GameActorID 1', **nums)
    if (s.get('max_count') or 0) >= 2 and 1 in ids: return V('SUPPORTED', 'the body is a type-0 stimulus and the player channel held both Sams', **nums)
    return V('INCONCLUSIVE', 'the body node exists with id 1 but never reached the MULE\'s player channel (cone, light or ray?)', **nums)
def judge_h8(stats, before, after, body_at):
    s = ((stats or {}).get('slots') or [{}]); s = s[0] if s else {}
    d0, d1 = dist((before or {}).get('at'), body_at), dist((after or {}).get('at'), body_at)
    nums = dict(swapped=s.get('swapped'), swap_missing=s.get('swap_missing'), kind1_ids_after=kind_ids(after), to_body_before=d0, to_body_after=d1,
                target_body=(after or {}).get('target_body'), body_record=(after or {}).get('threats', {}).get('body'))
    if not stats: return V('INCONCLUSIVE', 'the swap filter did not install', **nums)
    if not s.get('swapped'): return V('INCONCLUSIVE', 'no swap happened (the body was never in the channel behind the porter)', **nums)
    knows = 1 in kind_ids(after) or (after or {}).get('threats', {}).get('body')
    closer = d0 is not None and d1 is not None and d1 < d0 - 3
    if knows and (closer or (after or {}).get('target_body')): return V('SUPPORTED', 'swapped; the MULE knows the body and turns to it', **nums)
    if knows: return V('INCONCLUSIVE', 'swapped and the MULE knows the body, but it did not close on it', **nums)
    return V('REFUTED', 'swapped, but no knowledge or record of the body followed', **nums)


# ---- the run ----
class Run:
    """The hypotheses' shared state for one probe run, and the verdict files."""
    def __init__(self, p):
        self.p, self.verdicts, self.ai0, self.mule_ai, self.porter_obj, self.body_at, self.samples = p, {}, None, None, None, None, []
        self.only = set(os.environ.get('PERC_ONLY', ','.join(HYPS)).split(','))
    def put(self, h, v):
        self.verdicts[h] = v; print(f"[{h}] {v['verdict']}: {v['why']}", flush=True)
        if self.p.dry: return
        out = dict(tag=self.p.tag, hypotheses={k: self.verdicts.get(k, V('NOT RUN', 'not selected or not reached')) for k in HYPS})
        (self.p.EV / f'perception-{self.p.tag}.json').write_text(json.dumps(out, indent=1))
        lines = [f'# Perception hypotheses, run {self.p.tag}', '', '| | Verdict | Why |', '|---|---|---|']
        for k in HYPS:
            x = out['hypotheses'][k]; lines.append(f"| {k} | {x['verdict']} | {x['why']} |")
        lines += ['', 'Raw numbers: perception-' + self.p.tag + '.json']
        (self.p.EV / f'perception-{self.p.tag}.md').write_text('\n'.join(lines) + '\n')
    def perc(self, what, *words, secs=12):
        """One perc line; its answer as a dict (None: refused, no answer, or a dry run)."""
        verb = words[0]
        rec, text = self.p.command(what, 'puppet.cargo', ['perc', *words], rf'^PERC ({verb} |refused: )', capture=r'^PERC ', secs=secs, kind='native', stop=False, settle=0.3)
        return None if self.p.dry else last_json(text, verb)
    def line(self, what, words, expect, secs=12, capture=None):
        rec, text = self.p.command(what, 'puppet.cargo', [str(w) for w in words], expect, capture=capture or expect, secs=secs, kind='native', stop=False, settle=0.5)
        return text
    def ai(self, what='perc ai last 0'):
        a = self.perc(what, 'ai', 'last', '0')
        if a: self.samples.append(a)
        return a
    def watches(self, what, targets, secs):
        """Arm watches (address, len, type), wait `secs`, report and clear; the parsed report and the armed slots."""
        armed = {}
        for addr, ln, typ in targets:
            t = self.line(f'watch {addr}', ['watch', addr, ln, typ, int(secs + 30), 1000000], r'^WATCH (slot \d armed|refused)', capture=r'^WATCH ')
            for m in ARMED.finditer(t or ''): armed[int(m.group(1))] = addr
        self.p.sleep(secs)
        rep = self.line(f'{what}: watchreport', ['watchreport'], r'^WATCH (slot|report)', secs=8, capture=r'^WATCH ')
        self.line('watch off', ['watch', 'off'], r'^WATCH ', secs=8)
        return watch_report(rep), armed


def run_probe(p):
    R = p._perc = Run(p)
    want = R.only
    # world
    p.step = 'world'
    p.ride('goto', *AT)
    if PARTNER: p.partner('perception', *PARTNER); p.sleep(10)
    if GODMODE: R.line('godmode on', ['godmode', 'on'], r'^GODMODE ')
    R.line('targetinfo 2', ['targetinfo', '2'], r'^TARGETINFO ', capture=r'^TARGETINFO ')
    R.perc('perc body 0', 'body', '0'); b1 = R.perc('perc body 1', 'body', '1')
    R.body_at = (b1 or {}).get('at')
    if 'H1' in want or 'H9' in want:
        p.step = 'H1'; mgr = R.perc('perc mgr', 'mgr')
        if not p.dry:
            if 'H1' in want: R.put('H1', judge_h1(mgr))
            if 'H9' in want: R.put('H9', judge_h9(mgr))
    if not (want & NEEDS_MULE): return
    # the MULE, far off: empty threat records before it sees the porter
    p.step = 'spawn'
    R.line('spawn a follow MULE', ['spawn', 'mule', '1', *MULE_AT, 'move.mode=follow'], r'^SPAWNREG ', capture=r'^SPAWNREG ')
    for _ in range(1 if p.dry else 30):
        t = R.line('spawned', ['spawned'], r'^SPAWNREG ', secs=6, capture=r'^SPAWNREG ')
        if p.dry or any(m.group(2) == 'alive' for m in SPAWN_ROW.finditer(t or '')): break
        p.sleep(2)
    R.ai0 = R.ai('perc ai last 0 (spawned)')
    R.porter_obj = (R.ai0 or {}).get('porter_object')
    if not p.dry and not R.ai0:
        for h in sorted(want & NEEDS_MULE): R.put(h, V('INCONCLUSIVE', 'the MULE spawned no readable AI (perc ai last 0)'))
        return
    # H4: the free slots watched before the porter is seen; then wait for the fight
    p.step = 'H4'; engaged = False
    free = [int(i) for i in ((R.ai0 or {}).get('threats') or {}).get('free', [])][:4] if not p.dry else [0, 1, 2, 3]
    base = num(((R.ai0 or {}).get('threats') or {}).get('slots_at')) or 0
    targets = [(hex(base + i * 0xf0) if not p.dry else f'AI+0xe50+{i * 0xf0:#x}', 8, 'w') for i in free] if 'H4' in want else []
    armed = {}
    for addr, ln, typ in targets:
        t = R.line(f'watch {addr}', ['watch', addr, ln, typ, int(ENGAGE_S + 30), 1000000], r'^WATCH (slot \d armed|refused)', capture=r'^WATCH ')
        for m in ARMED.finditer(t or ''): armed[int(m.group(1))] = addr
    waited = 0.0
    while True:
        a = R.ai('perc ai last 0 (engaging)')
        if p.dry or (a and (a.get('threats') or {}).get('porter')): engaged = bool(a and (a.get('threats') or {}).get('porter')); break
        if waited >= ENGAGE_S: break
        p.sleep(3); waited += 3
    if targets:
        rep = R.line('H4: watchreport', ['watchreport'], r'^WATCH (slot|report)', secs=8, capture=r'^WATCH ')
        R.line('watch off', ['watch', 'off'], r'^WATCH ', secs=8)
        if not p.dry: R.put('H4', judge_h4(watch_report(rep), R.porter_obj, engaged))
    # H2: reads during the fight; the dirty byte's writers
    if 'H2' in want:
        p.step = 'H2'
        for _ in range(3): R.ai('perc ai last 0 (fight)'); p.sleep(2)
        ai_at = num((R.ai0 or {}).get('ai')) or 0
        rep, _ = R.watches('H2 dirty byte', [(hex(ai_at + 0x20) if not p.dry else 'AI+0x20', 1, 'w')], 8)
        if not p.dry:
            v = judge_h2(R.samples); v['numbers']['dirty_writers'] = [dict(rip=r['rip'], count=r['count'], stack=r['stack']) for s in rep.values() for r in s['rows']][:6]
            R.put('H2', v)
    # H5: the player channel, read and watched (read only)
    if 'H5' in want:
        p.step = 'H5'
        rep, _ = R.watches('H5 notice site', [(f'image+{NOTICE_SITE}', 1, 'x')], WATCH_S)
        reads = [R.ai('perc ai last 0 (channel)') for _ in range(1 if p.dry else 5)]
        if not p.dry: R.put('H5', judge_h5(reads, rep, (channel(reads[-1] if reads else None) or {}).get('channel')))
    # H3 counts (read only)
    counts = {}
    if 'H3' in want:
        p.step = 'H3'
        for i in range(0, len(H3_SITES), 4):
            rep, armed = R.watches(f'H3 round {i // 4 + 1}', [(f'image+{rva}', 1, 'x') for rva, _ in H3_SITES[i:i + 4]], WATCH_S)
            for slot, addr in armed.items(): counts[addr.replace('image+', '')] = (rep.get(slot) or {}).get('hits', 0)
    # ---- the reversible writes ----
    if 'H6' in want:
        p.step = 'H6'; before = R.ai('perc ai last 0 (before block1)')
        on = R.perc('perc filter last 0 block1', 'filter', 'last', '0', 'block1')
        p.sleep(HOLD_S); stats = R.perc('perc filter (block1 counters)', 'filter'); after = R.ai('perc ai last 0 (blocked)')
        off = R.perc('perc filter off', 'filter', 'off')
        if not p.dry: R.put('H6', judge_h6(stats if on else None, (off or {}).get('restored'), before, after))
    if 'H3' in want:
        p.step = 'H3'; before = R.ai('perc ai last 0 (before mute)')
        c = R.perc('perc mute last 0 count', 'mute', 'last', '0', 'count'); p.sleep(8)
        cs = R.perc('perc mute (count)', 'mute'); R.perc('perc mute off', 'mute', 'off')
        calls = (((cs or {}).get('slots') or [{}])[0]).get('calls') if c else None
        muted = R.perc('perc mute last 0 noop', 'mute', 'last', '0', 'noop'); p.sleep(HOLD_S)
        after = R.ai('perc ai last 0 (muted)'); R.perc('perc mute off', 'mute', 'off')
        if not p.dry: R.put('H3', judge_h3(counts, muted, before, after, calls))
    if 'H7' in want or 'H8' in want:
        p.step = 'H7'
        R.line('lpredirect last 1', ['lpredirect', 'last', '1'], r'^LPREDIRECT ', capture=r'^LPREDIRECT ')
        idon = False
        for _ in range(1 if p.dry else 4):
            t = R.line('lpredirect id on', ['lpredirect', 'id', 'on'], r'^LPREDIRECT id on', capture=r'^LPREDIRECT ')
            idon = p.dry or bool(re.search(r'^LPREDIRECT id on:', t or '', re.M))
            if idon: break
            p.sleep(3)
        if not idon:   # GameActorID 1 with no actor behind it: knowledge of it is never made (a crash risk), so no stim, no swap
            for h in ('H7', 'H8'):
                if h in want: R.put(h, V('INCONCLUSIVE', 'lpredirect id on was refused (no actor for GameActorID 1): the body stimulus was not made'))
            return
        stim = R.perc('perc stim 1 id 1 secs 120', 'stim', '1', 'id', '1', 'secs', '120')
        p.sleep(3); stims = R.perc('perc stims', 'stims', '64')
        R.perc('perc filter last 0 count', 'filter', 'last', '0', 'count'); p.sleep(10)
        stats = R.perc('perc filter (count)', 'filter'); stim = R.perc('perc stim', 'stim') or stim
        if not p.dry and 'H7' in want: R.put('H7', judge_h7(stims, stats, stim))
        if 'H8' in want:
            p.step = 'H8'; before = R.ai('perc ai last 0 (before swap)')
            b = R.perc('perc body 1', 'body', '1'); body_at = (b or {}).get('at') or R.body_at
            on = R.perc('perc filter last 0 swap 1', 'filter', 'last', '0', 'swap', '1'); p.sleep(HOLD_S)
            stats = R.perc('perc filter (swap counters)', 'filter'); after = R.ai('perc ai last 0 (swapped)')
            if not p.dry: R.put('H8', judge_h8(stats if on else None, before, after, body_at))


def run_end(p):
    """Every write put back, whatever ran before (each line is harmless when there is nothing to put back)."""
    R = getattr(p, '_perc', None) or Run(p)
    for what, words, expect in (('perc filter off', ['perc', 'filter', 'off'], r'^PERC '), ('perc mute off', ['perc', 'mute', 'off'], r'^PERC '),
                                ('perc stim off', ['perc', 'stim', 'off'], r'^PERC '), ('lpredirect id off', ['lpredirect', 'id', 'off'], r'^LPREDIRECT '),
                                ('lpredirect off', ['lpredirect', 'off'], r'^LPREDIRECT '), ('watch off', ['watch', 'off'], r'^WATCH '),
                                ('godmode off', ['godmode', 'off'], r'^GODMODE '), ('despawn all', ['despawn', 'all'], r'^SPAWNREG ')):
        if words[0] == 'godmode' and not GODMODE: continue
        try: R.line(what, words, expect, secs=8)
        except Stop: break   # the game is gone: nothing left to put back
    if not p.dry:
        for h in HYPS:
            if h in R.only and h not in R.verdicts: R.put(h, V('NOT RUN', 'the run stopped before it'))


def run_all(p):
    try: run_probe(p)
    finally:
        p.step = 'end'; run_end(p)


def only_steps(argv, environ=os.environ):
    """--only H1,H5 -> PERC_ONLY (validated); the argv without it."""
    argv = list(argv)
    if '--only' in argv:
        i = argv.index('--only')
        if i + 1 >= len(argv): sys.exit('probe perception: --only takes H1,H5,..')
        hs = [h.strip().upper() for h in argv[i + 1].split(',') if h.strip()]
        bad = [h for h in hs if h not in HYPS]
        if bad or not hs: sys.exit(f'probe perception: unknown hypothesis {bad}; known: {",".join(HYPS)}')
        environ['PERC_ONLY'] = ','.join(hs); del argv[i:i + 2]
    return argv


STEPS = [('run', 'native', 'world, H1 H9 (reads), the MULE, H4 H2 H5 H3 (watches, reads), H6 H3 H7 H8 (reversible writes), the put-back', run_all)]
def config(selected): return dict(PLAY, puppet_probe=True)
PROBE = Probe('perception', __doc__, STEPS, 'ep3-28h', config, reset=['despawn all'], warm=True)
if __name__ == '__main__':
    argv = only_steps(sys.argv[1:])
    if '--dry' in argv:
        print('perception plan: ' + ', '.join(h for h in HYPS if h in os.environ.get('PERC_ONLY', ','.join(HYPS)).split(',')))
    raise SystemExit(PROBE.main(argv))
