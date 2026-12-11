"""Parse native save-state lines shared by the delivery and passenger smokes."""
import re

# The mod's own save state (mod_runtime_events.cpp storyState): `... readable=1 in_game=1 requests=0 pending_type=255
# module_state=3 newest=<folder> size=<bytes> time=<stamp>` (the newest part is absent while no save folder is readable).
STORY_STATE = re.compile(r'\breadable=(?P<readable>[01]) in_game=(?P<in_game>[01]) requests=(?P<requests>[01]) '
                         r'pending_type=(?P<pending>\d+)')
STORY_NEWEST = re.compile(r'\bnewest=(?P<folder>\S+) size=(?P<size>\d+) time=(?P<time>-?\d+)')



def story_newest(line):
    """The newest save a mod STORY state/watch line printed: (folder, size, time), or None."""
    m = STORY_NEWEST.search(line or '')
    return (m['folder'], int(m['size']), int(m['time'])) if m else None


def story_activity(line):
    """A mod STORY state/watch line's save state, or None for another line.

    readable/in_game/requests are the mod's SaveState; pending says the DS save manager holds a save type other
    than 0xff (the game is still writing)."""
    m = STORY_STATE.search(line or '')
    if not m:
        return None
    return dict(readable=m['readable'] == '1', in_game=m['in_game'] == '1',
                requests=m['requests'] == '1', pending=int(m['pending']) != 255)


def save_job_observed(lines, before):
    """Report a native pending/request edge or a new save file from readable gameplay."""
    for line in lines:
        activity = story_activity(line)
        if not activity or not activity['readable'] or not activity['in_game']:
            continue
        newest = story_newest(line)
        if activity['requests'] or activity['pending'] or (newest and newest != before):
            return True
    return False
