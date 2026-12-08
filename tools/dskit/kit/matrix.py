"""The live matrix's engine (game-free): rows from JSON files, the expect grammars, the row loop and the reports.
probe_matrix.py runs it on a launched copy (probekit); a warm session can run it the same way through any object with
the Game methods below. Nothing here launches, deploys or reads a game by itself.

A row: {"id", "setup": [lines], "wait_s", "asserts": [{"read", "expect"}], "cleanup": [lines]} (extra keys are kept:
the dream spec's "proposed"; its items' `needs_read` come along as `_needs`). A line is a lab command `VERB ARG..` (sent as `puppet.cargo VERB ARG..`; a first word with
a dot names another command file: `puppet.ride goto X Y Z`, `puppet.job load NAME`), `sleep S`, or `pad LINE|LINE`.
Placeholders {x}, {y}, {z}, {x+30}, {y-12.5} are the matrix's anchor point (MATRIX_AT) plus/minus metres.

Per row: `mreset` (every registry group given back, the cleared spheres at its points taken out) until
`MRESET row=done state=clean` (state=timeout: the row is ERROR, the run goes on); back to the anchor (`puppet.ride goto`
and 3 s, left out when the last row used no puppet.ride and `porterstate` has him within ANCHOR_M); the setup; wait_s; each assert's read
(re-read every 2 s within the grace until it passes); the cleanup. A crash (fault records, the game gone) stops the run.
Verdicts: PASS, FAIL (an assert evaluated and failed), ERROR (the row could not be evaluated: reset timeout, a read
with no answer, a bad row, the row's time limit), SKIP (a read or command that does not exist in this build, a job file
that does not exist, an operator not supported), NOT RUN (after a crash).
Time scale (MATRIX_TIME_SCALE, for a slow PC): every wait is
multiplied by it (wait_s, `sleep S` lines, the reset, read and grace waits, the row limit, the 3 s after the goto), and
an assert marked `"scale": true` has its number scaled too (a load window such as `world.preload_ms<=20000`).

`read`: a lab line whose answer is state (`mstate all`, `spawnmembers tag K`, `porterstate`, `spawned`, `bossstate`,
`groundz X Y`, `puppet.environment read`, ...), or `status:PATH` (mod_status from the process).
`expect`, one of:
  "SCOPE.KEY OP VALUE[%]", "any SCOPE.KEY OP VALUE", "count(SCOPE) OP N"    over the MSTATE rows of the answer
      SCOPE: world, group (= group#1), group#N, groups, member(s) (every member), members#N (group N's), member#N.I
      OP: == != >= <= > < ~ (regex); VALUE a number or a word; `%` reads KEY_pct (life==150% reads life_pct). Every
      selected row must pass (`any`: one); none selected fails. Numbers compare equal within max(0.5, 1 %).
      An unread value (`-`) fails.
  {"line": REGEX, "op": "count>=|count==|count<=", "value": N}       over the answer's lines
  {"json_line": PREFIX, "path": P, "op": OP, "value": V}             over the JSON after PREFIX on the answer's last such line
  {"path": P, "op": OP, "value": V}                                  over mod_status (read status:PATH)
      P: a.b[0].c, x[*].y, actors[kind=titan|whale].position. OP: == != < <= > >= in contains matches count== count>=
      count<= all== all>= all<= near [v, tol] within_m / near_m [x, y, m] all_within_m [x, y, m] visited_m
      [[x, y]..., m] covers N collinear_spacing_m [spacing, tol]. A value "$status.PATH" (or "$PATH") is mod_status's
      field read in the same pass."""
import json, math, os, re, time
from pathlib import Path

ANSWERS = {   # a read's last line: its answer is complete once this is in the log
    'mstate': r'^MSTATE row=end\b', 'spawnmembers': r'^SPAWNMEMBERS ', 'porterstate': r'^PORTER ', 'bossstate': r'^BOSSSTATE ',
    'groundz': r'^GROUNDZ ', 'boardstate': r'^BOARDSTATE ', 'memstate': r'^MEMSTATE ', 'killgroup': r'^KILLGROUP row=end\b', 'mreset': r'^MRESET row=done ', 'structstate': r'^STRUCTSTATE row=end', 'jobdoc': r'^JOBDOC ', 'lastrun': r'^LASTRUN '}
REFUSED = r'^(MSTATE|SPAWNMEMBERS|PORTER|MRESET|BOSSSTATE|SPAWNREG) refused'
# The reads and commands this build of the mod answers (a row naming a token of the spec's missing_reads that is not
# here is SKIP). MATRIX_READS adds more (comma separated).
KNOWN = {'mstate', 'structstate', 'mreset', 'spawnmembers', 'porterstate', 'spawned', 'spawn', 'despawn', 'bosses', 'bossstate', 'groundz',
         'targetinfo', 'aitarget', 'spawnmode', 'spawnpreload', 'godmode', 'scenefog', 'puppet.environment', 'puppet.job',
         'puppet.ride', 'puppet.menu', 'puppet.double', 'sleep', 'pad'}
OPS = {'==', '!=', '<', '<=', '>', '>=', 'in', 'contains', 'matches', 'count==', 'count>=', 'count<=', 'all==', 'all>=',
       'all<=', 'near', 'within_m', 'near_m', 'all_within_m', 'visited_m', 'covers', 'collinear_spacing_m'}
RESET_S, READ_S, GRACE_S, POLL_S = 90, 15, 20, 2.0
ANCHOR_M, ANCHOR_READ_S = 3.0, 5   # a row starts without a goto when the porter is this close to the anchor (x, y)


class LogTail:
    """A growing log read like Path.read_text(errors='replace') (universal newlines), but only its appended bytes each
    time: a cursor, an incremental decoder (a character or CRLF split across reads is joined). A log that shrank or
    was replaced (another file id) is read again whole."""
    def __init__(self, path, encoding=None):
        import codecs, io, locale
        self.path, self.encoding = Path(path), encoding or locale.getpreferredencoding(False)
        self._codecs, self._io = codecs, io
        self.reset()

    def reset(self):
        self.offset, self.ident, self.text = 0, None, ''
        self.decoder = self._io.IncrementalNewlineDecoder(self._codecs.getincrementaldecoder(self.encoding)('replace'), True)

    def read(self):
        """The whole text so far; raises OSError when the log cannot be read."""
        with open(self.path, 'rb') as f:
            st = os.fstat(f.fileno()); ident = (st.st_dev, st.st_ino)
            if ident != self.ident or st.st_size < self.offset:
                self.reset(); self.ident = ident
            f.seek(self.offset); data = f.read()
        self.offset += len(data)
        if data: self.text += self.decoder.decode(data)
        return self.text


class Crash(Exception):
    """The game crashed or went away: the run stops here."""


# ---- rows ----
def load(path):
    """(rows, missing tokens) of a matrix file: a list of rows, {"rows": [...]}, or the dream spec ({"items": [{"row":
    ..., "matrix": true}], "missing_reads": [{"tokens": [...]}]})."""
    data = json.loads(Path(path).read_text())
    missing = set()
    if isinstance(data, list): rows = data
    elif 'rows' in data: rows = data['rows']
    elif 'items' in data:
        # Every item with a row: the spec's own `needs_read` (reads, verbs or copies its row waits for) kept with it.
        rows = [dict(i['row'], _needs=list(i.get('needs_read') or [])) for i in data['items'] if i.get('row')]
        for m in data.get('missing_reads', []): missing.update(m.get('tokens', []))
    else: raise ValueError(f'{path}: no rows (a list, "rows" or "items")')
    return rows, missing

def check_row(row):
    """'' when the row has the shape, else why not."""
    if not isinstance(row, dict): return 'not an object'
    for k, t in (('id', str), ('setup', list), ('asserts', list), ('cleanup', list)):
        if not isinstance(row.get(k), t): return f'{k} missing or not a {t.__name__}'
    if not isinstance(row.get('wait_s'), (int, float)) or row['wait_s'] < 0: return 'wait_s missing or negative'
    for a in row['asserts']:
        if not isinstance(a, dict) or not isinstance(a.get('read'), str) or not a['read'].strip() or 'expect' not in a: return 'an assert without read or expect'
        if isinstance(a['expect'], dict):
            op = a['expect'].get('op')
            if not op: return 'an expect without op'
        elif not isinstance(a['expect'], str): return 'an expect that is neither text nor an object'
    return ''

def placeholders(line, at):
    """{x}, {y+30}, {z-2.5}: the anchor's coordinate plus metres."""
    def one(m):
        axis, sign, n = m.group(1), m.group(2), m.group(3)
        v = at['xyz'.index(axis)] + (float(n) if sign == '+' else -float(n) if sign == '-' else 0.0)
        return f'{v:.2f}'.rstrip('0').rstrip('.')
    return re.sub(r'\{([xyz])(?:([+-])(\d+(?:\.\d+)?))?\}', one, line)

def substitute(obj, at):
    """Placeholders in an assert (a read, an expect text, an expect's values): a value that becomes a number is one."""
    if isinstance(obj, str):
        t = placeholders(obj, at)
        if t != obj and re.fullmatch(r'-?\d+(?:\.\d+)?', t): return float(t)
        return t
    if isinstance(obj, list): return [substitute(x, at) for x in obj]
    if isinstance(obj, dict): return {k: (substitute(v, at) if k in ('value', 'read') else v) for k, v in obj.items()}
    return obj

def token(line):
    """The command word of a line: `puppet.job` for `puppet.job load x`, `spawnmembers` for `spawnmembers tag 3`."""
    w = line.split()
    if not w: return ''
    if w[0].startswith('status:'): return 'status'
    return w[0]

def skip_reason(row, missing, job_exists, known=KNOWN):
    """Why the row cannot run in this build ('' when it can): a read or command among the spec's missing tokens and
    unknown here, a job file that does not exist, an operator not supported."""
    for t in row.get('_needs', []):
        if t not in known: return f'no read: {t}'
    for a in row['asserts']:
        t = token(a['read'])
        if t in missing and t not in known: return f'no read: {t}'
        e = a['expect']
        if isinstance(e, dict) and e.get('op') not in OPS: return f'operator not supported: {e.get("op")}'
    for line in row['setup'] + row['cleanup']:
        w = line.split()
        if not w: continue
        t = w[0]
        if t in missing and t not in known: return f'no command: {t}'
        for i, word in enumerate(w):   # puppet.job edit VERB / a missing two-word verb ("edit redo")
            if i + 1 < len(w) and f'{word} {w[i + 1]}' in missing: return f'no command: {word} {w[i + 1]}'
        if t == 'puppet.job' and len(w) > 2 and w[1] == 'load' and ('matrix' in w[2]) and not job_exists(w[2]):
            return f'no job file: {w[2]}.dsjob.json'
    return ''


# ---- reading answers ----
def mstate_rows(text):
    """The MSTATE rows of an answer, as dicts, in order."""
    rows = []
    for line in text.splitlines():
        if not line.startswith('MSTATE '): continue
        d = {}
        for w in line.split()[1:]:
            k, _, v = w.partition('=')
            d[k] = v
        rows.append(d)
    return rows

def json_after(text, prefix):
    """The JSON after PREFIX on the answer's last line that starts with it (None when none parses)."""
    found = None
    for line in text.splitlines():
        if line.startswith(prefix + ' ') or line.startswith(prefix + ':'):
            body = line[len(prefix):].lstrip(' :')
            try: found = json.loads(body)
            except ValueError: continue
    return found

def path_values(doc, path):
    """(values, many): the values a path selects; many when a [*] or a filter could select several."""
    parts = re.findall(r'[^.\[\]]+|\[[^\]]*\]', path)
    cur, many = [doc], False
    for p in parts:
        nxt = []
        if p.startswith('['):
            inner = p[1:-1]
            for c in cur:
                if not isinstance(c, list): continue
                if inner == '*': nxt.extend(c); many = True
                elif re.fullmatch(r'-?\d+', inner):
                    i = int(inner)
                    if -len(c) <= i < len(c): nxt.append(c[i])
                elif '=' in inner:
                    k, v = inner.split('=', 1); alts = v.split('|'); many = True
                    nxt.extend(x for x in c if isinstance(x, dict) and str(x.get(k)) in alts)
        else:
            for c in cur:
                if isinstance(c, dict) and p in c: nxt.append(c[p])
        cur = nxt
    return cur, many

def _num(v):
    if isinstance(v, bool): return None
    if isinstance(v, (int, float)): return float(v)
    if isinstance(v, str):
        try: return float(int(v, 16)) if re.fullmatch(r'0x[0-9a-fA-F]+', v) else float(v)
        except ValueError: return None
    return None

def same(a, b):
    na, nb = _num(a), _num(b)
    if na is not None and nb is not None: return abs(na - nb) <= max(0.5, 0.01 * abs(nb))
    if isinstance(a, bool) or isinstance(b, bool): return a is b or str(a).lower() == str(b).lower()
    return str(a) == str(b)

def compare(a, op, b):
    """One value against one expected value (== != < <= > >= ~)."""
    if a is None or a == '-': return False
    if op == '==': return same(a, b)
    if op == '!=': return not same(a, b)
    if op == '~': return re.search(str(b), str(a)) is not None
    na, nb = _num(a), _num(b)
    if na is None or nb is None: return False
    return {'<': na < nb, '<=': na <= nb, '>': na > nb, '>=': na >= nb}[op]

def _xy(v):
    return (float(v[0]), float(v[1])) if isinstance(v, (list, tuple)) and len(v) >= 2 and all(_num(x) is not None for x in v[:2]) else None

def judge_op(values, many, op, want, memory=None):
    """(passed, measured) for a dict expect's op over the selected values. memory: the assert's own state across
    re-reads (visited_m keeps the places seen)."""
    measured = values if many else (values[0] if values else None)
    if op.startswith('count'):
        n = len(values) if many else (len(values[0]) if values and isinstance(values[0], (list, dict, str)) else len(values))
        return compare(n, op[5:], want), n
    if not values: return False, None
    if op in ('all==', 'all>=', 'all<=', 'all!='): return all(compare(v, op[3:], want) for v in values), measured
    if op in ('==', '!=', '<', '<=', '>', '>='): return all(compare(v, op, want) for v in values), measured
    v = values[0]
    if op == 'in': return any(same(v, w) for w in want), v
    if op == 'contains':
        if isinstance(v, list): return any(same(x, want) or (isinstance(x, str) and str(want) in x) for x in v), v
        return str(want) in str(v), v
    if op == 'matches': return re.search(str(want), str(v)) is not None, v
    if op == 'covers': return compare(v, '>=', want), v
    if op == 'near': return (_num(v) is not None and abs(_num(v) - float(want[0])) <= float(want[1])), v
    if op in ('within_m', 'near_m', 'all_within_m'):
        pts = values if (many or op == 'all_within_m') else [v]
        ds = [math.hypot(p[0] - want[0], p[1] - want[1]) if p else None for p in map(_xy, pts)]
        return bool(ds) and all(d is not None and d <= float(want[2]) for d in ds), [round(d, 1) if d is not None else None for d in ds]
    if op == 'visited_m':
        seen = memory.setdefault('seen', []) if memory is not None else []
        seen.extend(p for p in map(_xy, values) if p)
        targets, r = want[:-1], float(want[-1])
        hit = [any(math.hypot(s[0] - t[0], s[1] - t[1]) <= r for s in seen) for t in targets]
        return all(hit), f'{sum(hit)} of {len(targets)} points visited'
    if op == 'collinear_spacing_m':
        pts = [p for p in map(_xy, values) if p]
        if len(pts) < 2: return False, f'{len(pts)} position(s)'
        spacing, tol = float(want[0]), float(want[1])
        (x0, y0), (x1, y1) = pts[0], pts[-1]
        dx, dy = x1 - x0, y1 - y0; l = math.hypot(dx, dy) or 1.0
        order = sorted(pts, key=lambda p: (p[0] - x0) * dx + (p[1] - y0) * dy)
        gaps = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(order, order[1:])]
        off = [abs((p[0] - x0) * dy - (p[1] - y0) * dx) / l for p in pts]
        return all(abs(g - spacing) <= tol for g in gaps) and max(off) <= tol, dict(gaps=[round(g, 2) for g in gaps], off=round(max(off), 2))
    return False, f'operator {op}'

def judge_text(expect, rows):
    """(passed, measured) of a text expect over MSTATE rows."""
    m = re.fullmatch(r'\s*count\(\s*([\w#.]+)\s*\)\s*(==|!=|>=|<=|>|<)\s*(\S+)\s*', expect)
    if m:
        sel = select(rows, m.group(1))
        if sel is None: return False, f'bad scope {m.group(1)}'
        return compare(len(sel), m.group(2), m.group(3)), len(sel)
    m = re.fullmatch(r'\s*(?:(any|all)\s+)?([\w#]+(?:\.\d+)?)\.(\w+)\s*(==|!=|>=|<=|>|<|~)\s*(\S+?)(%?)\s*', expect)
    if not m: return False, f'bad expect: {expect}'
    quant, scope, key, op, value, pct = m.groups()
    if pct and not key.endswith('_pct'): key += '_pct'
    sel = select(rows, scope)
    if sel is None: return False, f'bad scope {scope}'
    if not sel: return False, f'no {scope} row'
    got = [r.get(key) for r in sel]
    if any(g is None for g in got): return False, f'no key {key}'
    ok = [compare(g, op, value) for g in got]
    return (any(ok) if quant == 'any' else all(ok)), (got[0] if len(got) == 1 else got)

def select(rows, scope):
    """The MSTATE rows a scope names (None: not a scope)."""
    groups = [r for r in rows if r.get('row') == 'group']
    members = [r for r in rows if r.get('row') == 'member']
    keys = [g.get('group') for g in groups]
    def nth(n): return keys[n - 1] if 1 <= n <= len(keys) else None
    if scope == 'world': return [r for r in rows if r.get('row') == 'world']
    if scope == 'groups': return groups
    if scope in ('members', 'member'): return members
    m = re.fullmatch(r'group(?:#(\d+))?', scope)
    if m: k = nth(int(m.group(1) or 1)); return [g for g in groups if g.get('group') == k] if k else []
    m = re.fullmatch(r'members?#(\d+)(?:\.(\d+))?', scope)
    if m:
        k = nth(int(m.group(1)))
        if not k: return []
        return [r for r in members if r.get('group') == k and (m.group(2) is None or r.get('member') == m.group(2))]
    return None

def resolve(value, status):
    """A value "$status.PATH" (or "$PATH") is mod_status's field."""
    if isinstance(value, str) and value.startswith('$'):
        p = value[1:]
        if p.startswith('status.'): p = p[7:]
        vals, _ = path_values(status or {}, p)
        return vals[0] if vals else None
    return value


def scaled_expect(expect, k):
    """An expect with its number times k (an assert marked "scale": true on a slow PC): the VALUE of "SCOPE.KEY OP
    VALUE" / "count(SCOPE) OP N", a dict's numeric "value". Anything else is kept as it is."""
    if k == 1.0: return expect
    def times(v): return round(v * k, 3) if isinstance(v, (int, float)) and not isinstance(v, bool) else v
    if isinstance(expect, dict): return dict(expect, value=times(expect.get('value'))) if 'value' in expect else expect
    if isinstance(expect, str):
        m = re.fullmatch(r'(.*?(?:==|!=|>=|<=|>|<)\s*)(-?\d+(?:\.\d+)?)(%?)\s*', expect)
        if m: return f'{m.group(1)}{float(m.group(2)) * k:g}{m.group(3)}'
    return expect


# ---- the run ----
class Matrix:
    """The row loop on a game: game.send(file, words) -> text ('' or why not sent), game.text() -> the mod log,
    game.alive(), game.faults() -> fault records since the launch, game.status() -> mod_status dict or None,
    game.job_exists(name), game.sleep(s), game.now(). Results in self.results, in row order."""
    def __init__(self, game, rows, missing=(), at=(1145.0, 295.0, 165.0), known=KNOWN, reset_s=RESET_S, read_s=READ_S,
                 grace_s=GRACE_S, poll_s=POLL_S, row_limit_s=None, godmode=True, log=print, time_scale=1.0):
        self.g, self.rows, self.missing, self.at, self.known = game, rows, set(missing), at, set(known)
        k = self.scale = float(time_scale or 1.0)
        self.reset_s, self.read_s, self.grace_s, self.poll_s = reset_s * k, read_s * k, grace_s * k, poll_s
        self.row_limit_s = row_limit_s * k if row_limit_s else row_limit_s
        self.godmode, self.log, self.results, self.stopped = godmode, log, [], None
        self.faults0 = 0; self.moved = False; self.god_touched = False; self.porter_read = True

    # -- commands --
    def line(self, text):
        """One setup or cleanup line: (sent text, why not) ."""
        text = placeholders(text, self.at); w = text.split()
        if not w: return text, ''
        if w[0] == 'sleep': self.g.sleep((float(w[1]) if len(w) > 1 else 1.0) * self.scale); return text, ''
        if w[0] == 'pad': return text, self.g.send('pad.script', ' '.join(w[1:]).split('|'))
        file, verb = (w[0], w[1:]) if '.' in w[0] else ('puppet.cargo', w)
        return text, self.g.send(file, verb)

    def check_alive(self):
        if not self.g.alive(): raise Crash('the game is not running')
        f = self.g.faults()
        if f > self.faults0: raise Crash(f'{f - self.faults0} fault record(s)')

    def answer(self, read, until=None):
        """Send a read, wait for its answer (its last line, or until(text) is true), return the text after it."""
        text = placeholders(read, self.at); w = text.split()
        mark = len(self.g.text())
        file, verb = (w[0], w[1:]) if '.' in w[0] else ('puppet.cargo', w)
        why = self.g.send(file, verb)
        if why: return None, f'not sent: {why}'
        end_rx = ANSWERS.get(w[0]); end = self.g.now() + self.read_s
        while True:
            new = self.g.text()[mark:]
            if re.search(REFUSED, new, re.M):   # judged as it stands (a row may expect the refusal); said when nothing else is
                return new, 'refused: ' + next(l for l in new.splitlines() if re.match(REFUSED, l))[:200]
            if end_rx and re.search(end_rx, new, re.M): return new, ''
            if not end_rx and until and until(new): return new, ''
            if self.g.now() >= end: return new, '' if not end_rx else f'no answer to {w[0]} in {self.read_s:g} s'
            self.check_alive(); self.g.sleep(0.5)

    def reset(self):
        """mreset until the world is clean: '' or why not."""
        mark = len(self.g.text())
        why = self.g.send('puppet.cargo', ['mreset', str(int(self.reset_s))])
        if why: return f'mreset not sent: {why}'
        end = self.g.now() + self.reset_s + 15
        while self.g.now() < end:
            new = self.g.text()[mark:]
            m = re.search(r'^MRESET row=done state=(\w+).*$', new, re.M)
            if m: return '' if m.group(1) == 'clean' else f'the world did not come clean: {m.group(0)[:300]}'
            if re.search(r'^MRESET refused', new, re.M): return 'mreset refused (puppet_probe off?)'
            self.check_alive(); self.g.sleep(0.5)
        return f'no MRESET answer in {self.reset_s + 15:g} s'

    def near_anchor(self):
        """The porter's distance from the anchor (x, y) when a goto can be left out, else None: the last row moved him
        with puppet.ride, or `porterstate` puts him further than ANCHOR_M (rows that only spawn can move him too: tar,
        catches, MULEs; one left him 38 m off), or cannot be read (then it is not asked again: every row goes)."""
        if self.moved or not self.porter_read or 'porterstate' not in self.known: return None
        read_s = self.read_s; self.read_s = min(read_s, ANCHOR_READ_S)
        try: text, why = self.answer('porterstate')
        finally: self.read_s = read_s
        doc = json_after(text or '', 'PORTER') if not why else None
        pos = doc.get('position') if isinstance(doc, dict) else None
        try: d = math.hypot(float(pos[0]) - self.at[0], float(pos[1]) - self.at[1])
        except (TypeError, ValueError, IndexError): self.porter_read = False; return None
        return d if d <= ANCHOR_M else None

    # -- one assert --
    def evaluate(self, a, memory):
        """(passed, measured, why) of one assert, read now."""
        read, e = a['read'], a['expect']
        status = None
        needs_status = read.startswith('status:') or (isinstance(e, dict) and isinstance(e.get('value'), str) and e['value'].startswith('$'))
        if needs_status:
            status = self.g.status()
            if status is None: return False, None, 'mod_status unreadable'
        if read.startswith('status:'):
            if not isinstance(e, dict) or 'path' not in e: return False, None, 'a status read needs {"path", "op", "value"}'
            vals, many = path_values(status, e['path'])
            ok, got = judge_op(vals, many, e['op'], resolve(e.get('value'), status), memory)
            return ok, got, ''
        until = None
        if isinstance(e, dict) and 'line' in e:
            until = lambda t: judge_op([l for l in t.splitlines() if re.search(e['line'], l)], True, e['op'], e.get('value'))[0]
        elif isinstance(e, dict) and 'json_line' in e:
            until = lambda t: json_after(t, e['json_line']) is not None
        text, why = self.answer(read, until)
        if text is None: return False, None, why
        if isinstance(e, str):
            rows = mstate_rows(text)
            if not rows: return False, None, why or 'no MSTATE rows in the answer'
            ok, got = judge_text(e, rows)
            return ok, got, ''
        if 'line' in e:
            lines = [l for l in text.splitlines() if re.search(e['line'], l)]
            ok, got = judge_op(lines, True, e['op'], e.get('value'))
            return ok, got, ''
        if 'json_line' in e:
            doc = json_after(text, e['json_line'])
            if doc is None: return False, None, why or f'no {e["json_line"]} JSON in the answer'
            vals, many = path_values(doc, e.get('path', ''))
            ok, got = judge_op(vals, many, e['op'], resolve(e.get('value'), status), memory)
            return ok, got, ''
        return False, None, 'expect has neither line, json_line nor path'

    # -- one row --
    def run_row(self, row):
        t0 = self.g.now(); res = dict(id=row.get('id', '?'), verdict='ERROR', why='', asserts=[], setup=[], seconds=0.0)
        bad = check_row(row)
        if bad: res['why'] = f'bad row: {bad}'; return self.done(res, t0)
        skip = skip_reason(row, self.missing, self.g.job_exists, self.known)
        if skip: res.update(verdict='SKIP', why=skip); return self.done(res, t0)
        wait_s = row['wait_s'] * self.scale
        limit = t0 + (self.row_limit_s or (wait_s + self.reset_s + 2 * self.grace_s + 120 * self.scale))
        if hasattr(self.g, 'between'): self.g.between()
        why = self.reset()
        if why: res['why'] = why; return self.done(res, t0)
        if not (row['setup'] and row['setup'][0].startswith('puppet.ride goto')):   # every row starts at the anchor: tar, catches and MULEs move the porter too (once 38 m)
            near = self.near_anchor()
            if near is None:
                self.line('puppet.ride goto {x} {y} {z}'); self.g.sleep(3 * self.scale); res['anchor'] = 'goto'
            else: res['anchor'] = f'kept ({near:.1f} m)'
            self.moved = False
        else: res['anchor'] = 'the row goes'
        if self.god_touched and self.godmode: self.line('godmode on'); self.god_touched = False
        mark = len(self.g.text())
        for line in row['setup']:
            sent, why = self.line(line); res['setup'].append(sent)
            if why: res['why'] = f'setup line not taken: {sent}: {why}'; self.cleanup(row); return self.done(res, t0)
            self.check_alive()
        self.moved = any(l.startswith('puppet.ride') for l in row['setup'] + row['cleanup'])
        self.god_touched = any(l.split()[:1] == ['godmode'] for l in row['setup'] + row['cleanup'])
        self.g.sleep(wait_s)
        res['refusals'] = [l[:240] for l in self.g.text()[mark:].splitlines() if re.search(r'refused|not built yet|unavailable', l)][:12]
        asserts = [dict(read=placeholders(a['read'], self.at), expect=scaled_expect(substitute(a['expect'], self.at), self.scale if a.get('scale') else 1.0))
                   for a in row['asserts']]
        memory = [dict() for _ in asserts]
        deadline = self.g.now() + self.grace_s
        while True:
            results = []
            for a, mem in zip(asserts, memory):
                ok, got, why = self.evaluate(a, mem)
                results.append(dict(read=a['read'], expect=a['expect'], passed=ok, measured=got, why=why))
            res['asserts'] = results
            if all(r['passed'] for r in results) or self.g.now() >= deadline or self.g.now() >= limit: break
            self.check_alive(); self.g.sleep(self.poll_s)
        errors = [r for r in results if not r['passed'] and r['why']]
        if all(r['passed'] for r in results): res['verdict'] = 'PASS'
        elif errors and all(not r['passed'] for r in results) and len(errors) == len(results): res.update(verdict='ERROR', why=errors[0]['why'])
        else: res['verdict'] = 'FAIL'
        if self.g.now() >= limit and res['verdict'] != 'PASS': res.update(verdict='ERROR', why=f'the row took longer than its limit ({limit - t0:.0f} s)')
        self.cleanup(row)
        return self.done(res, t0)

    def cleanup(self, row):
        for line in row.get('cleanup', []):
            if isinstance(line, str): self.line(line)

    def done(self, res, t0):
        res['seconds'] = round(self.g.now() - t0, 1)
        self.results.append(res); self.log(summary_line(res)); return res

    def run(self):
        """Every row in order; a crash stops the run (the rest NOT RUN). Returns the results."""
        self.faults0 = self.g.faults()
        if self.godmode: self.line('godmode on'); self.g.sleep(1)
        for i, row in enumerate(self.rows):
            try: self.run_row(row)
            except Crash as e:
                self.stopped = f'{e} (row {row.get("id")})'
                self.results.append(dict(id=row.get('id', '?'), verdict='ERROR', why=f'crash: {e}', asserts=[], seconds=0.0))
                self.log(summary_line(self.results[-1]))
                for rest in self.rows[i + 1:]: self.results.append(dict(id=rest.get('id', '?'), verdict='NOT RUN', why='after the crash', asserts=[], seconds=0.0))
                break
        return self.results


# ---- reports ----
def measured_text(res):
    parts = []
    for a in res.get('asserts', []):
        e = a['expect'] if isinstance(a['expect'], str) else f"{a['expect'].get('path') or a['expect'].get('line', '')} {a['expect'].get('op')} {json.dumps(a['expect'].get('value'))}"
        got = json.dumps(a['measured']) if not isinstance(a['measured'], str) else a['measured']
        if len(got) > 60: got = got[:57] + '...'
        parts.append(f"{'ok' if a['passed'] else 'NO'} {e} [{got}]" + (f" ({a['why']})" if a['why'] else ''))
    return '; '.join(parts)

def summary_line(res):
    detail = measured_text(res) if res.get('asserts') else res.get('why', '')
    if res.get('asserts') and res.get('why'): detail = res['why'] + ': ' + detail
    return f"{res['verdict']:<7} {res['id']:<32} {res['seconds']:>6.1f}s  {detail}"[:400]

def counts(results):
    c = {}
    for r in results: c[r['verdict']] = c.get(r['verdict'], 0) + 1
    return c

def build_note(build):
    """The deploy guard's record (deployguard.py, the probe's report `build`) in a few words: which mod ran."""
    if not isinstance(build, dict): return ''
    ran = (build.get('deployed_after') or build.get('deployed') or {}).get('mod') or '?'
    words = {'same': 'the checkout\'s build', 'deployed': 'the checkout\'s build, deployed first', 'asis': 'NOT the checkout\'s build (asis)',
             'warm-same': 'the checkout\'s build (warm)', 'warm-differs': 'NOT the checkout\'s build (warm game)'}.get(build.get('action'), build.get('action') or '?')
    dirty = f", {build['changed']} uncommitted" if build.get('changed') else ''
    return f"mod {ran} = {words} ({build.get('commit') or '?'}{dirty})"

def write_reports(results, ev, tag, meta):
    """<ev>/matrix-TAG.json, .md and .txt (the one-line-per-row summary). Returns the three paths."""
    ev = Path(ev); ev.mkdir(parents=True, exist_ok=True)
    c = counts(results); head = f"matrix {tag}: " + ', '.join(f'{v} {k}' for k, v in sorted(c.items())) + (f"; stopped: {meta['stopped']}" if meta.get('stopped') else '')
    if build_note(meta.get('build')): head += '; ' + build_note(meta.get('build'))
    js = ev / f'matrix-{tag}.json'; md = ev / f'matrix-{tag}.md'; txt = ev / f'matrix-{tag}.txt'
    js.write_text(json.dumps(dict(meta, counts=c, rows=results), indent=1, default=str))
    out = [f'# Matrix {tag}', '', head, '', '| Row | Verdict | Measured | s |', '|---|---|---|---|']
    for r in results:
        cell = (measured_text(r) or r.get('why', '')).replace('|', '\\|')
        if r.get('why') and r.get('asserts'): cell = r['why'].replace('|', '\\|') + ': ' + cell
        mark = {'PASS': 'PASS', 'FAIL': '**FAIL**', 'ERROR': '**ERROR**'}.get(r['verdict'], r['verdict'])
        out.append(f"| {r['id']} | {mark} | {cell} | {r['seconds']} |")
    md.write_text('\n'.join(out) + '\n')
    txt.write_text(head + '\n' + '\n'.join(summary_line(r) for r in results) + '\n')
    return js, md, txt
