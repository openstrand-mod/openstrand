"""Failure detectors for a running game copy. Pure functions over text and tables, so fixtures can drive them.
Four detectors run throughout a live scenario: the game's ERROR dialog, a Not Responding window, the mod's STALL
line, and process exit. A finding ends the run (runner.py captures evidence first)."""
import re

ERROR_DIALOG = re.compile(r'\b(error|exception|access violation|crash|fatal)\b', re.I)
STALL_LINE = re.compile(r'^\s*STALL\b.*$', re.M)
HEX_ADDR = re.compile(r'instruction location ([0-9A-Fa-f]{8,16})h', re.I)
FRAME = re.compile(r'^\s*(\d+)\.\s+0x[0-9A-Fa-f]+\s+(\S+),\s+0x([0-9A-Fa-f]+)\s*$', re.M)
GAME_IMAGE = 'ds.exe'


def parse_dialogs(text):
    """Output of win/dialog.py -> [{title, lines}]. One entry per `DIALOG 'title'` header."""
    dialogs = []
    for line in (text or '').splitlines():
        if line.startswith('DIALOG '):
            m = re.match(r"DIALOG (['\"])(.*)\1\s*$", line)
            dialogs.append({'title': m.group(2) if m else line[7:], 'lines': []})
        elif dialogs and line.strip():
            dialogs[-1]['lines'].append(re.sub(r'^\s*\[[^\]]*\]\s*', '', line).rstrip())
    return dialogs


def is_error_dialog(dialog):
    return bool(ERROR_DIALOG.search(dialog['title'] + '\n' + '\n'.join(dialog['lines'])))


def crash_info(text):
    """The error dialogs in a dialog.py dump, with the faulting address and call-stack frames."""
    found = []
    for d in parse_dialogs(text):
        if not is_error_dialog(d): continue
        body = '\n'.join(d['lines'])
        a = HEX_ADDR.search(body)
        found.append({'title': d['title'], 'text': body[:4000],
                      'summary': next((l for l in d['lines'] if re.search(r'violation|exception|\bhas occurred\b', l, re.I)), d['lines'][0] if d['lines'] else ''),
                      'address': int(a.group(1), 16) if a else None,
                      'frames': [{'index': int(i), 'module': mod, 'offset': int(off, 16)} for i, mod, off in FRAME.findall(body)]})
    return found


def other_dialogs(text):
    return [d for d in parse_dialogs(text) if not is_error_dialog(d)]


def parse_tasklist(text, pid):
    """`tasklist /FI "PID eq N" /V /FO LIST` -> {present, image, status}. A reused PID with another image is absent."""
    fields = dict(re.findall(r'^\s*([A-Za-z ]+?):\s*(.*?)\s*$', text or '', re.M))
    image, status = fields.get('Image Name', ''), fields.get('Status', '')
    present = bool(image) and fields.get('PID', str(pid)).strip() == str(pid) and image.casefold() == GAME_IMAGE
    return {'present': present, 'image': image, 'status': status if present else ''}


def stall_lines(log):
    return [m.group(0).strip() for m in STALL_LINE.finditer(log or '')]


def resolve_address(address, modules):
    """modules: [(name, base, size)] -> 'name+0xoff' for the module containing address, else None."""
    for name, base, size in modules:
        if base <= address < base + size: return f'{name}+{address - base:#x}'
    return None


def parse_modmap(text):
    mods = []
    for line in (text or '').splitlines():
        p = line.split()
        if len(p) >= 3:
            try: mods.append((' '.join(p[:-2]), int(p[-2], 16), int(p[-1], 16)))
            except ValueError: pass
    return mods


class Detector:
    """Per-copy watcher. poll() takes the three observations and returns a finding dict or None.
    A hang needs `hang_polls` consecutive Not Responding observations (loading can flash it once)."""

    def __init__(self, slot, hang_polls=2):
        self.slot, self.hang_polls, self.hung_seen, self.expected_exit = slot, hang_polls, 0, False

    def poll(self, tasklist_text, pid, dialog_text, log_text):
        crashes = crash_info(dialog_text)
        if crashes:
            return {'kind': 'crash', 'slot': self.slot, 'detail': crashes[0]}
        proc = parse_tasklist(tasklist_text, pid)
        if tasklist_text is None:
            pass   # Windows could not be asked this time: no exit or hang finding from a failed tasklist
        elif not proc['present']:
            return None if self.expected_exit else {'kind': 'exit', 'slot': self.slot, 'detail': 'process is gone'}
        elif proc['status'].casefold() == 'not responding':
            self.hung_seen += 1
            if self.hung_seen >= self.hang_polls:
                return {'kind': 'hang', 'slot': self.slot, 'detail': f'Not Responding for {self.hung_seen} polls'}
        else:
            self.hung_seen = 0
        stalls = stall_lines(log_text)
        if stalls:
            return {'kind': 'stall', 'slot': self.slot, 'detail': stalls[0]}
        return None
