#!/usr/bin/env python3
"""A list of lab commands on one copy in the open world, each with the lines the mod logged for it.
Usage: probe_labcmd.py TAG [--dry] | --list.  LABCMD: the commands, `;` between them, each `VERB ARG..` (sent as
`puppet.cargo VERB ARG..`; a first word with a dot names another command file, e.g. `puppet.ride goto 1 2 3`).
LABCMD_CAPTURE: the log prefixes kept per command (regex, default the lab prefixes). LABCMD_SECS: seconds waited per
command (12). LABCMD_AT: `X Y Z` to go to first (default the regressions' open ground; `none` stays at the save's place).
Nothing is judged: every command's lines are recorded, a command without a line is recorded as such, and the run goes
on; a crash stops it (the probe's standard fault check). `shot NAME` takes a picture, `sleep S` waits, `pad LINE|LINE` sends pad lines (e.g. `pad key W 4000|wait 500`),
`ride goto X Y Z` goes there (probekit.lab_line).
LABCMD_CROWD: N more Sams (the mod's lab crowd, `puppet.double crowd N`: bodies in rings 2 m apart around the porter) made
after LABCMD_AT and before the commands, so other Sams' bodies stand beside him (probekit.crowd; it replaced the retired
LABCMD_PARTNER stand-in).
Warm (README "Warm probes"): `--keep` leaves the game up, `--warm` runs on it. The reset before a warm run's commands is
`despawn all` (the spawn registry gives every group back; LABCMD_AT's goto follows); --reset 'LINE;LINE' or
PROBE_RESET replace it (e.g. `mreset`, `despawn all;puppet.double crowd 0`; `none`: no reset)."""
import os
from probekit import Probe, OUTDOORS

CAPTURE = os.environ.get('LABCMD_CAPTURE', r'^(ARENA\w*|SPAWN\w*|WATCH|MSTATE\w*|MRESET|HUMANINV|HIGGSINV|ROOMEXIT|REPLAY\w*|BOSS\w*|MULTIBOSS|STORY|RIDE|CROWD) ')
SECS = int(os.environ.get('LABCMD_SECS', '12'))
AT = os.environ.get('LABCMD_AT', ' '.join(OUTDOORS))
CMDS = [c.split() for c in os.environ.get('LABCMD', '').split(';') if c.strip()]
CROWD = int(os.environ.get('LABCMD_CROWD', '0') or 0)

def run(p):
    if AT != 'none': p.ride('goto', *AT.replace(',', ' ').split())
    if CROWD and not p.crowd(CROWD): return
    if CROWD: p.sleep(3)   # the bodies made and in their rings
    for words in CMDS:
        p.lab_line(words, CAPTURE, secs=SECS, settle=3.0)   # `pad key W 4000|wait 500`: pad lines, `|` between
    p.shot('end')

STEPS = [('run', 'native', 'go to LABCMD_AT, then each command of LABCMD with its lines', run)]
def config(selected): return dict(puppet_probe=True)
PROBE = Probe('labcmd', __doc__, STEPS, 'ep3-28h', config, reset=['despawn all'], warm=True)
if __name__ == '__main__': raise SystemExit(PROBE.main())
