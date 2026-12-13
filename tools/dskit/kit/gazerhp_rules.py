"""Game-free judging for the gazer health smoke (gazerhp_smoke.py): the lab verb `gazerhp read` rows of each game, the hurt answer, and
the verdicts (the same gazer key drops by the share the other game took, never rises, is not counted twice, stays when the option is off).
Nothing here touches a game. Row format (mod/mod_runtime_bts.cpp runGazerHp):
`GAZERHP row key 0x... life L full F permille P lod D m M` per living gazer within 150 m, nearest first, then `GAZERHP row=end`."""
import re

ROW = re.compile(r'^GAZERHP row key (?P<key>0x[0-9a-fA-F]+) life (?P<life>-?[\d.]+) full (?P<full>-?[\d.]+) permille (?P<permille>-?\d+) '
                 r'lod (?P<lod>-?\d+) m (?P<m>[\d.]+)', re.M)
END = re.compile(r'^GAZERHP row=end', re.M)
HURT = re.compile(r'^GAZERHP hurt key (?P<key>0x[0-9a-fA-F]+) life (?P<a>[\d.]+) -> (?P<b>[\d.]+) (?P<m>\d+) m', re.M)
HURT_NONE = re.compile(r'^GAZERHP hurt none', re.M)
SAID = re.compile(r'^GAZERHP said (?P<said>\d+) heard (?P<heard>\d+) written (?P<written>\d+) pending (?P<pending>\d+) held (?P<held>\d+)(?: seen (?P<seen>\d+) seen_gazer (?P<seen_gazer>\d+))?(?P<off> \(option off\))?', re.M)
HEARD = re.compile(r'^BTHP another player hurt a gazer: key (?P<key>0x[0-9a-fA-F]+) life (?P<was>\d+) -> (?P<now>\d+)', re.M)

DROP_NEAR = 0.05     # the other game's value is within this share of full (permille 50) of the drop the hurt game took
FIRST_HURT = 30      # percent of its life the hurt takes
KEPT_NEAR = 0.02     # a value that must stay (control, never raised) moves by no more than this share of full


def rows(text):
    """The rows of the last `gazerhp read` answer in TEXT (one reading, the latest `row=end` closing it): {key: dict}; {} when none."""
    ends = [m.end() for m in END.finditer(text or '')]
    if not ends:
        return {}
    start = ends[-2] if len(ends) > 1 else 0
    out = {}
    for m in ROW.finditer(text[start:ends[-1]]):
        out[m['key'].lower()] = dict(life=float(m['life']), full=float(m['full']), permille=int(m['permille']), lod=int(m['lod']), m=float(m['m']))
    return out


def hurt(text):
    """The answer of `gazerhp hurt`: (key, life before, life after) or None (`hurt none`, no answer)."""
    m = list(HURT.finditer(text or ''))
    return (m[-1]['key'].lower(), float(m[-1]['a']), float(m[-1]['b'])) if m else None


def counters(text):
    """The last `GAZERHP said N heard N written N pending N held N` line of a `worldbts` answer: dict with `off` True when the option is off."""
    m = list(SAID.finditer(text or ''))
    return None if not m else dict({k: int(v) for k, v in m[-1].groupdict().items() if k != 'off' and v is not None}, off=bool(m[-1]['off']))


def permille_of(table, key):
    r = (table or {}).get(key)
    return r['permille'] if r and r['permille'] >= 0 else None


def dropped(before, after):
    """Permille lost between two readings of one gazer; None when either is unknown."""
    return None if before is None or after is None else before - after


def share_ok(hurt_drop, other_drop, near=DROP_NEAR):
    """The other game lost about what the hurt game lost: both positive and within `near` of full (50 permille)."""
    if hurt_drop is None or other_drop is None or hurt_drop <= 0 or other_drop <= 0:
        return False
    return abs(hurt_drop - other_drop) <= near * 1000


def not_twice(hurt_drop, other_drop, near=DROP_NEAR):
    """The other game did not lose more than the hurt game by a second share: a double count would lose about twice."""
    return hurt_drop is not None and other_drop is not None and other_drop <= hurt_drop + near * 1000


def never_raised(series, slack=KEPT_NEAR):
    """A series of permille readings of one gazer in one game: it never rises by more than `slack` of full over its lowest earlier value."""
    low = None
    for v in series:
        if v is None:
            continue
        if low is not None and v > low + slack * 1000:
            return False
        low = v if low is None else min(low, v)
    return True


def stayed(before, later, slack=KEPT_NEAR):
    """The control: the value is where it was, within `slack` of full."""
    return before is not None and later is not None and abs(later - before) <= slack * 1000


def pick(table_hurt, table_other):
    """A gazer both games list that is whole in the hurt game's table and has a body (lod 2) there, nearest first; its key or None.
    The lab's `hurt` takes the nearest lod-2 gazer of the hurt game, so this is the one it will name."""
    for key, r in sorted((table_hurt or {}).items(), key=lambda kv: kv[1]['m']):
        if r['lod'] == 2 and key in (table_other or {}):
            return key
    return None
