"""Native Windows: synthetic keyboard/mouse input for ONE game process, only while its window is foreground.
Every event is preceded by a foreground check; if anything else has focus the script stops without sending.
Usage: keys.py PID STEP...   STEP = tap:KEY[:ms] | hold:KEY:ms | down:KEY | up:KEY | wait:ms | look:dx:dy | click:L|R[:ms]  (KEY = name below or vk hex)"""
import ctypes, ctypes.wintypes as w, sys, time
user32 = ctypes.WinDLL('user32', use_last_error=True)
VK = dict(ENTER=0x0D, ESC=0x1B, SPACE=0x20, W=0x57, A=0x41, S=0x53, D=0x44, E=0x45, F=0x46, Q=0x51, R=0x52, TAB=0x09,
          SHIFT=0x10, CTRL=0x11, UP=0x26, DOWN=0x28, LEFT=0x25, RIGHT=0x27, BACK=0x08)
EXT = {0x26, 0x28, 0x25, 0x27}
class KI(ctypes.Structure): _fields_ = [('vk', w.WORD), ('scan', w.WORD), ('flags', w.DWORD), ('time', w.DWORD), ('extra', ctypes.c_void_p)]
class MI(ctypes.Structure): _fields_ = [('dx', w.LONG), ('dy', w.LONG), ('data', w.DWORD), ('flags', w.DWORD), ('time', w.DWORD), ('extra', ctypes.c_void_p)]
class U(ctypes.Union): _fields_ = [('ki', KI), ('mi', MI), ('pad', ctypes.c_byte * 32)]
class INPUT(ctypes.Structure): _fields_ = [('type', w.DWORD), ('u', U)]
pid = int(sys.argv[1])
def foreground():
    p = w.DWORD(); user32.GetWindowThreadProcessId(user32.GetForegroundWindow(), ctypes.byref(p)); return p.value == pid
def guard():
    if not foreground():
        t = ctypes.create_unicode_buffer(120); user32.GetWindowTextW(user32.GetForegroundWindow(), t, 120)   # a question of Windows' firewall lies over the whole desktop until somebody answers it (live 2026-12-25)
        print('ABORT: game not foreground, but ' + ascii(t.value)); sys.exit(3)
# Every key and button this script presses is released when it ends, however it ends (an exit, an exception, a
# timeout's kill signal): a press left without its release held Left Alt for the whole desktop once (2026-11-14).
down_keys, down_buttons = set(), set()
def release_all():
    for vk in list(down_keys):
        i = INPUT(1); i.u.ki = KI(vk, user32.MapVirtualKeyW(vk, 0), 0x0008 | 0x0002 | (0x0001 if vk in EXT else 0), 0, None)
        user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))
    for f in list(down_buttons):
        i = INPUT(0); i.u.mi = MI(0, 0, 0, f, 0, None); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))
    down_keys.clear(); down_buttons.clear()
import atexit, signal
atexit.register(release_all)
for sig in (signal.SIGINT, signal.SIGTERM, getattr(signal, 'SIGBREAK', signal.SIGINT)):
    signal.signal(sig, lambda *_: sys.exit(5))
def key(vk, up):
    guard(); scan = user32.MapVirtualKeyW(vk, 0)
    (down_keys.discard if up else down_keys.add)(vk)
    flags = 0x0008 | (0x0002 if up else 0) | (0x0001 if vk in EXT else 0)   # SCANCODE | KEYUP | EXTENDED
    i = INPUT(1); i.u.ki = KI(vk, scan, flags, 0, None)
    if user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT)) != 1: print('SendInput failed', ctypes.get_last_error()); sys.exit(4)
def window():
    found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(h, _):
        p = w.DWORD(); user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and user32.IsWindowVisible(h):
            r = w.RECT(); user32.GetClientRect(h, ctypes.byref(r)); found.append((r.right * r.bottom, h))
        return True
    user32.EnumWindows(each, 0); return max(found)[1] if found else None
def focus():
    # Bring THIS game's window forward (Alt tap lets a background process take the foreground). Only our own game.
    h = window()
    if not h: print('ABORT: no game window'); sys.exit(3)
    for _ in range(5):
        if foreground(): return
        i = INPUT(1); i.u.ki = KI(0x12, 0, 0, 0, None); down_keys.add(0x12); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))
        try: user32.SetForegroundWindow(h)
        finally:
            i.u.ki = KI(0x12, 0, 0x0002, 0, None); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT)); down_keys.discard(0x12)
        time.sleep(.4)
    guard()
def vk(name): return VK[name] if name in VK else int(name, 16)
for step in sys.argv[2:]:
    part = step.split(':')
    if part[0] == 'tap': key(vk(part[1]), False); time.sleep(int(part[2]) / 1000 if len(part) > 2 else .12); key(vk(part[1]), True); time.sleep(.25)
    elif part[0] == 'hold': key(vk(part[1]), False); time.sleep(int(part[2]) / 1000); key(vk(part[1]), True)
    elif part[0] in ('down', 'up'): key(vk(part[1]), part[0] == 'up'); time.sleep(.05)   # held while the next steps are done
    elif part[0] == 'focus': focus(); time.sleep(.3)
    elif part[0] == 'wait': time.sleep(int(part[1]) / 1000)
    elif part[0] in ('click', 'mhold'):   # click:L|R[:ms]  mhold:L|R:ms (button down for ms, then up)
        down, up = {'L': (0x2, 0x4), 'R': (0x8, 0x10), 'M': (0x20, 0x40)}[part[1]]; ms = int(part[2]) if len(part) > 2 else 120
        for f in (down, up):
            guard(); i = INPUT(0); i.u.mi = MI(0, 0, 0, f, 0, None); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))
            if f == down: down_buttons.add(up); time.sleep(ms / 1000)
            else: down_buttons.discard(up)
        time.sleep(.25)
    elif part[0] in ('mdown', 'mup'):   # mdown:L|R / mup:L|R
        pair = {'L': (0x2, 0x4), 'R': (0x8, 0x10), 'M': (0x20, 0x40)}[part[1]]; f = pair[part[0] == 'mup']
        (down_buttons.discard if part[0] == 'mup' else down_buttons.add)(pair[1])
        guard(); i = INPUT(0); i.u.mi = MI(0, 0, 0, f, 0, None); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT)); time.sleep(.15)
    elif part[0] == 'at':   # at:fx:fy  move the pointer to a fraction of the game window's client area
        h = window(); r = w.RECT(); user32.GetClientRect(h, ctypes.byref(r)); pt = w.POINT(int(float(part[1]) * r.right), int(float(part[2]) * r.bottom))
        user32.ClientToScreen(h, ctypes.byref(pt)); sw, sh = user32.GetSystemMetrics(0), user32.GetSystemMetrics(1)
        guard(); i = INPUT(0); i.u.mi = MI(pt.x * 65535 // max(sw - 1, 1), pt.y * 65535 // max(sh - 1, 1), 0, 0x8001, 0, None)
        user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT)); time.sleep(.2)
    elif part[0] == 'look':
        guard(); i = INPUT(0); i.u.mi = MI(int(part[1]), int(part[2]), 0, 0x0001, 0, None); user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))
    else: print('bad step', step); sys.exit(2)
print('ok')
