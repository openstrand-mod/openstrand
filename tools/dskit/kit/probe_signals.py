#!/usr/bin/env python3
"""Probe of shout, scan and vitals (mod/signals.h: `partner_shout`, `partner_scan`, `partner_vitals`; `puppet.ride vitals|
voice N|pulse`), one copy and the stand-in partner. Usage: probe_signals.py TAG [--steps a,b] [--dry] | --list
The live checklist of the partner voice. First everything that only reads (no partner needed): the scan
counter and the two status pairs standing, in a sprint and after one scan, and the call-out. Then the stand-in partner
(`coop-partner.exe --follow --vitals 90 60 3 --scan-every 15`) gives the mod a partner body: the name tag's text, what
is sent, and last the two native pieces, each alone with the crash record read after it: `voice 0` .. `voice 5` (the
body's sentence containers; which holds a shout is unknown) and `pulse` (the experiment).
s0 runs the play setup with partner_vitals, partner_tag, partner_shout, partner_scan "notice" (a partner's scan only
writes a notice; the pulse is made by the `pulse` command alone) and notices. The stand-in never shouts, so no voice
plays except the ones the probe asks for.
Which pair is blood and which stamina, the Unbalance_Rate range and what a container says are unknown: recorded as read.
Not automated: the pair read after a fall or damage, listening to the voice, reading the tag's text off the picture."""
import re
from probekit import Probe, PLAY, FLOAT, find

SIG = r'^(SIGNAL |SCAN |SHOUT |CALL |TAG |NOTICE |RIDE command )'
VITALS = rf'SIGNAL test: scan count (\S+), first pair (\S+), second pair (\S+), Unbalance_Rate (\S+)'

def vitals(p, what):
    """`puppet.ride vitals`: the scan counter and the status pairs, logged once. Returns (count, first, second, rate) or None."""
    rec, new = p.command(what, 'puppet.ride', ['vitals'], VITALS, bad=r'RIDE ignored', capture=r'^(SIGNAL test|RIDE command vitals)',
                         judge=lambda t: 'unexpected' if re.search(r'SIGNAL test: .*unknown', t) else 'ok', expected='four values, none unknown')
    got = find(VITALS, new, probe=p, dry=None)
    if got: rec['values'] = dict(zip(('scan_count', 'first_pair', 'second_pair', 'unbalance_rate'), (g.rstrip(',') for g in got))); p.flush()
    return rec.get('values')
def number(v, key):
    try: return float(v[key])
    except (TypeError, KeyError, ValueError): return None

def arming(p):
    p.from_start('what the mod armed at the start', r'^(SCAN counter|SHOUT voice|SCAN pulse|SIGNAL |TAG unavailable)', expect=r'SCAN counter read',
                 bad=r'SCAN counter not readable|SHOUT voice unavailable|TAG unavailable')
def standing(p):
    p.state = {'standing': vitals(p, 'standing still')}
def sprint(p):
    st = getattr(p, 'state', {}); before = st['standing'] if 'standing' in st else vitals(p, 'standing still')
    p.pad('sprint for 6 s', 'key W+SHIFT 6000', 'wait 500', wait=False); start = p.end
    p.sleep(5)
    during = vitals(p, 'five seconds into the sprint')
    p.observe('until the sprint is over', 8, r'^PAD ', until=r'PAD script (finished|FAILED)', offset=start)
    a, b = (number(before, 'second_pair'), number(during, 'second_pair')); c, d = (number(before, 'first_pair'), number(during, 'first_pair'))
    if not p.dry:
        p.record('which pair fell in the sprint (the checklist expects the second: stamina)', None, [], 'ok' if (a is not None and b is not None and b < a) else 'unexpected',
                 stop=False, second_pair=[a, b], first_pair=[c, d])
    p.sleep(6)
def scan(p):
    before = vitals(p, 'scan counter before Q')
    p.pad('one scan (Q)', 'tap Q', 'wait 2500', capture=r'^(PAD |SCAN )', stop=False)
    after = vitals(p, 'scan counter after Q')
    a, b = number(before, 'scan_count'), number(after, 'scan_count')
    if not p.dry:
        p.record('the counter rose by one for one scan', None, [], 'ok' if (a is not None and b is not None and b == a + 1) else 'unexpected', stop=False, counts=[a, b])
def call(p):
    p.pad('the call-out (5 held 800 ms)', 'key 5 800', 'wait 2500', expect=r'CALL the porter calls out', bad=r'PAD script (FAILED|refused)', capture=r'^(PAD |CALL |SHOUT )', stop=False)
def partner(p):
    start = p.end
    if not p.partner('signals', '--follow', '--offset', '2.5', '0', '0', '--vitals', '90', '60', '3', '--scan-every', '15'):
        p.state = dict(getattr(p, 'state', {}), partner=False); return
    p.state = dict(getattr(p, 'state', {}), partner=True)
    p.observe('the tag over the partner body (expect TAG shown, text "<name>  B90 S60 heavy unsteady")', 60, r'^(TAG |SIGNAL |NOTICE shown)', until=r'TAG shown', bad=r'TAG refused|TAG unavailable|SIGNAL vitals refused', offset=start)
    p.sleep(3); p.shot('tag')
    p.observe("the partner's scan told here (every 15 s)", 25, r'^(SCAN |NOTICE shown: scan|SIGNAL )', until=r'SCAN the partner scanned', bad=r'SIGNAL (dropped|refused)', offset=start)
    p.pad('this porter scans (Q): sent once', 'tap Q', 'wait 2500', expect=r'SCAN sent to the partner', bad=r'PAD script (FAILED|refused)', capture=r'^(PAD |SCAN )', stop=False)
    p.pad('this porter calls out (5): sent once', 'key 5 800', 'wait 2500', expect=r'SHOUT sent to the partner', bad=r'PAD script (FAILED|refused)', capture=r'^(PAD |CALL |SHOUT )', stop=False)
    p.observe('this porter\'s vitals as sent', 6, r'^SIGNAL vitals sent', offset=0, stop=False)
def needs_partner(p, what):
    if p.dry or getattr(p, 'state', {}).get('partner'): return True
    if 'partner' not in getattr(p, 'state', {}):   # the step was selected alone: start the stand-in for it
        ok = p.partner('signals', '--follow', '--offset', '2.5', '0', '0'); p.state = dict(getattr(p, 'state', {}), partner=ok)
        if ok: p.sleep(15); return True
    p.skip(what, 'no stand-in partner: there is no partner body to try it on'); return False
def voice(n):
    def step(p):
        if not needs_partner(p, f'voice {n}'): return
        p.command(f'sentence container {n} on the partner body', 'puppet.ride', ['voice', n], rf'SHOUT voice asked on the partner body, container {n} \(test\)',
                  bad=r'SHOUT refused|SHOUT not played|SHOUT voice unavailable|RIDE ignored', capture=SIG, kind='native', secs=30, settle=4,
                  expected=f'SHOUT voice on (the first time), SHOUT voice asked on the partner body, container {n}')
        p.sleep(3)
    return step
def pulse(p):
    if not needs_partner(p, 'pulse'): return
    p.command('the scanner pulse variables at the partner body', 'puppet.ride', ['pulse'], r'SCAN pulse variables written, slot \d', bad=r'SCAN pulse (refused|not shown|unavailable)|RIDE ignored', capture=SIG, kind='native', secs=30, settle=1,
              expected='SCAN pulse on, SCAN pulse variables written, slot N')
    for i in range(3): p.shot(f'pulse{i}'); p.sleep(1)

STEPS = [
    ('arming', 'read-only', 'expect `SCAN counter read`; `SHOUT voice on` or `unavailable` as logged', arming),
    ('standing', 'read-only', '`vitals` standing: scan count, first pair, second pair, Unbalance_Rate (checklist 1)', standing),
    ('sprint', 'input', '`key W+SHIFT 6000`, `vitals` in it: which pair falls (checklist 1)', sprint),
    ('scan', 'input', '`vitals`, `tap Q`, `vitals`: the counter rises by one (checklist 2)', scan),
    ('call', 'input', '`key 5 800`: expect `CALL the porter calls out` (checklist 3, this side)', call),
    ('partner', 'input', 'stand-in with --vitals 90 60 3 --scan-every 15: `TAG shown` and a picture, his scan told, `SCAN sent`, `SHOUT sent` (checklist 2, 3, 4)', partner),
] + [(f'voice{n}', 'native', f'`voice {n}` alone: the voice call on the partner body, container {n} (checklist 3)', voice(n)) for n in range(6)] + [
    ('pulse', 'native', '`pulse` alone, three pictures (checklist 5, the experiment, last)', pulse),
]
PROBE = Probe('signals', __doc__, STEPS, 'ep1', dict(PLAY, notices=True, partner_tag=True, partner_vitals=True, partner_shout=True, partner_scan='notice'))
if __name__ == '__main__': raise SystemExit(PROBE.main())
