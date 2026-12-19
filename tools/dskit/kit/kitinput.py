"""The kit's older key-step syntax as pad.script lines for the mod's scripted keyboard and mouse (no window focus, no
desktop input). Steps: tap:KEY[:ms] hold:KEY:ms wait:ms look:dx:dy click:L|R|M[:ms] mhold:L|R|M:ms focus (ignored).
KEY is a pad.script key name (W, SHIFT, ENTER ...) or two hex digits of a virtual key (7C). Two hex digits always mean
a virtual key, as they did for SendInput: F5 here is key 0xF5; for a function key write a pad line (`key F5 100`)."""
import re

MAX_MOUSE_SPEED = 20000   # counts per second (mod/pad.h MaxMouseSpeed)


def key(name):
    return name if (len(name) == 1 or not re.fullmatch(r'[0-9A-Fa-f]{2}', name)) else 'x' + name.upper()


def scripted(steps):
    """pad.script lines for the steps, or None when a step has no scripted form (pointer positioning, split presses)."""
    lines = []
    for step in steps:
        part = step.split(':')
        if part[0] == 'focus': continue
        elif part[0] == 'wait': lines.append(f'wait {max(1, int(part[1]))}')
        elif part[0] == 'tap': lines += [f'key {key(part[1])} {part[2] if len(part) > 2 else 120}', 'wait 250']
        elif part[0] == 'hold': lines.append(f'key {key(part[1])} {part[2]}')
        elif part[0] in ('click', 'mhold'): lines.append(f'click {part[1]} {part[2] if len(part) > 2 else 120}')
        elif part[0] == 'look':
            dx, dy = int(part[1]), int(part[2]); ms = max(60, -(-max(abs(dx), abs(dy)) * 1000 // MAX_MOUSE_SPEED))
            if dx or dy: lines.append(f'mouse {round(dx * 1000 / ms)} {round(dy * 1000 / ms)} {ms}')
        else: return None
    return lines


def duration_ms(lines):
    """How long a script of these lines runs (the release gap after a click included)."""
    total = 0
    for line in lines:
        w = line.split(' until ')[0].split()
        total += int(w[3]) if w[0] == 'mouse' else int(w[-1]) if w[0] in ('wait', 'key') else int(w[2]) + 200 if w[0] == 'click' else 0
    return total
