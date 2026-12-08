"""terminal_smoke's gear rule, game-free. The scenario it guards (crashed until 2026-11-13): the gear mirror replaced
a piece on the partner's body while its owner used a terminal. Since then the mod also takes the whole body away while
the game holds its double for an event (the terminal's own), and remakes it with all its pieces when the event is over:
that removal is not a replacement and passes, if the body and its gear are back afterwards."""
import re


def gear_left_alone(log):
    """(ok, reason) for one copy's mod log."""
    lines = log.splitlines()
    if any('gear changed' in l for l in lines): return False, 'a piece was replaced (gear changed)'
    for i, l in enumerate(lines):
        if 'GEAR removed' not in l: continue
        before = lines[max(0, i - 3):i]; after = lines[i + 1:i + 4]
        if not (any('DOUBLE game event: double handed back' in b for b in before) and any('BODY own body removed' in a for a in after)):
            return False, 'gear removed outside a game event body removal: ' + l.strip()
        rest = lines[i + 1:]
        made = next((k for k, r in enumerate(rest) if re.search(r'BODY own body 0x[0-9a-f]+ made', r)), None)
        if made is None or not any(re.search(r'GEAR \d+ pieces on the body', r) for r in rest[made:]):
            return False, 'the body or its gear was not back after the game event'
    return True, ''
