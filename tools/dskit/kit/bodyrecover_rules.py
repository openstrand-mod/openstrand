"""Game-free judging for the body-recovery smoke (bodyrecover_smoke.py): what the mod's log and status say about another player's
body that failed to be placed or made, and came back (mod/retry.h, mod/double.h, mod/others.h). Nothing here touches a game."""
import re

PLACE_FAILED = re.compile(r'^(?:OTHERS )?BODY placement failed \((?P<why>[^)]*)\); trying again in (?P<s>\d+) s$', re.M)
PLACE_AGAIN = re.compile(r'^(?:OTHERS )?BODY placement works again\b', re.M)
PLACE_WORLD = re.compile(r'^(?:OTHERS )?BODY placement: a new world, trying again at once$', re.M)
CREATE_REFUSED = re.compile(r'^(?:OTHERS )?BODY creation refused(?:; giving up for now, the resident double is used; trying again in (?P<s>\d+) s)?$', re.M)
CREATE_AGAIN = re.compile(r'^(?:OTHERS )?BODY creation works again$', re.M)
CREATE_RETRY = re.compile(r'^(?:OTHERS )?BODY trying to make the body again$', re.M)
BODY_REMOVED = re.compile(r'^(?:OTHERS )?BODY own body removed$', re.M)
LAB_PLACE = re.compile(r'^(?:OTHERS )?BODY lab: the next (?P<n>\d+) placements of other players\' bodies fail$', re.M)
LAB_CREATE = re.compile(r'^(?:OTHERS )?BODY lab: the next (?P<n>\d+) creations of other players\' bodies fail$', re.M)
# The wait before each retry, in seconds, by failure count (mod/retry.h retryWaitTicks: 5 s, 30 s, 60 s, 120 s, then 300 s).
WAITS = (5, 30, 60, 120, 300)


def wait_for(failures):
    """The seconds the mod waits after its FAILURES-th failure in a row (1-based)."""
    return WAITS[min(max(failures, 1), len(WAITS)) - 1]


def lines(text):
    return [l.rstrip('\r') for l in (text or '').splitlines()]


def clean(text):
    return '\n'.join(lines(text))


def placement_failures(text):
    """[(why, seconds)] for every `BODY placement failed` line."""
    return [(m['why'], int(m['s'])) for m in PLACE_FAILED.finditer(clean(text))]


def placement_recovered(text):
    return bool(PLACE_AGAIN.search(clean(text)))


def creation_refusals(text):
    """[seconds or None]: None for a refusal that is not yet the giving-up one."""
    return [int(m['s']) if m['s'] else None for m in CREATE_REFUSED.finditer(clean(text))]


def creation_recovered(text):
    return bool(CREATE_AGAIN.search(clean(text)))


def bodies(status):
    """(shown, made, troubled) from the mod status's `others` block; None when it has none."""
    o = (status or {}).get('others')
    if not isinstance(o, dict):
        return None
    return int(o.get('shown', 0)), int(o.get('bodies', 0)), int(o.get('troubled', 0))


def is_gone(status, players=1):
    """The body is not shown and the mod says it is missing for now (troubled), not just never made."""
    b = bodies(status)
    return b is not None and b[0] < players and b[2] >= 1


def is_back(status, players=1):
    b = bodies(status)
    return b is not None and b[0] >= players and b[2] == 0


def paused(ui_line):
    """Whether a `UI state:` line is the pause menu."""
    return bool(ui_line) and 'PauseMenu' in ui_line


def last_ui(text):
    found = [l for l in lines(text) if l.startswith('UI state')]
    return found[-1] if found else None


def pause_verdict(text_during, status_during, status_after_wait):
    """Judged over a pause longer than the first wait: no recovery in the log while paused, and the mod still says the body is missing
    (None: a status was not read). Returns (ok, why)."""
    if placement_recovered(text_during) or creation_recovered(text_during):
        return False, 'the body came back while the game was paused: the wait ran in the pause'
    for s in (status_during, status_after_wait):
        if s is not None and not is_gone(s):
            return False, 'the body is shown again while the game was paused'
    return True, 'nothing recovered during the pause'
