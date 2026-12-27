"""Native Windows: drive the mod launcher's window (openstrand.exe) by window messages, never by the mouse,
the keyboard or the focus. Usage: launcher_ui.py OP < JSON  (one JSON object out; launcherjobs_smoke.py is the caller).

The launcher's controls are children of its one window (class OpenStrandLauncher) with the dialog ids of the
enum in launcher/main.cpp, so each is found with GetDlgItem and read or driven with the standard control messages, which
Windows carries across processes: WM_GETTEXT/WM_SETTEXT, LB_*/CB_* (list rows, combo rows), a button press as the
WM_COMMAND its click sends (posted, so a handler that opens a message box does not block the caller), a tab change as
TCM_SETCURFOCUS (the tab control then sends its own TCN_SELCHANGE). A press is refused for a control that is not shown.
Message boxes (#32770) and the launcher's own pop-ups of the same process are listed with their texts and buttons.

OPs: start {exe,args,show} -> pid | snapshot {pid,texts,visible,lists,combos} | click {pid,id} | settext {pid,id,text}
| select {pid,id,index} | combo {pid,id,index} | tab {pid,index} | dismiss {pid,button} | clipboard {} |
clipboard_set {text} | close {pid,seconds} | kill {pid,exe} | alive {pid}
| popup {pid} | popup_do {pid,id,kind,index|text} | check {pid,ids} | press {pid,id} (a radio or check box)"""
import ctypes, ctypes.wintypes as w, json, subprocess, sys, time
user32 = ctypes.WinDLL('user32', use_last_error=True); kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
LRESULT = ctypes.c_ssize_t
user32.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, ctypes.c_size_t, ctypes.c_void_p, w.UINT, w.UINT, ctypes.POINTER(ctypes.c_size_t)]
user32.SendMessageTimeoutW.restype = LRESULT
user32.PostMessageW.argtypes = [w.HWND, w.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
user32.GetDlgItem.restype = w.HWND; user32.GetDlgItem.argtypes = [w.HWND, ctypes.c_int]
user32.GetWindowLongW.argtypes = [w.HWND, ctypes.c_int]
user32.GetClipboardData.restype = ctypes.c_void_p; user32.SetClipboardData.argtypes = [w.UINT, ctypes.c_void_p]
kernel32.GlobalLock.restype = ctypes.c_void_p; kernel32.GlobalLock.argtypes = [ctypes.c_void_p]
kernel32.GlobalUnlock.argtypes = [ctypes.c_void_p]
kernel32.GlobalAlloc.restype = ctypes.c_void_p; kernel32.GlobalAlloc.argtypes = [w.UINT, ctypes.c_size_t]
kernel32.OpenProcess.restype = w.HANDLE
WM_SETTEXT, WM_GETTEXT, WM_GETTEXTLENGTH, WM_CLOSE, WM_COMMAND = 0x000C, 0x000D, 0x000E, 0x0010, 0x0111
LB_SETCURSEL, LB_GETCURSEL, LB_GETTEXT, LB_GETTEXTLEN, LB_GETCOUNT = 0x0186, 0x0188, 0x0189, 0x018A, 0x018B
CB_GETCOUNT, CB_GETCURSEL, CB_GETLBTEXT, CB_GETLBTEXTLEN, CB_SETCURSEL = 0x0146, 0x0147, 0x0148, 0x0149, 0x014E
TCM_GETITEMCOUNT, TCM_GETCURSEL, TCM_SETCURFOCUS = 0x1304, 0x130B, 0x1330
BN_CLICKED, LBN_SELCHANGE, CBN_SELCHANGE = 0, 1, 1
WS_VISIBLE, GWL_STYLE, CF_UNICODETEXT = 0x10000000, -16, 13
MAIN, POPUP, DIALOG, FACE = 'OpenStrandLauncher', 'OpenStrandPopup', '#32770', 'OpenStrandFace'


class Refused(Exception):
    pass


def send(h, msg, wp=0, lp=0, timeout=5000):
    """SendMessage with a time limit (SMTO_ABORTIFHUNG): a launcher busy in a server call answers late, never hangs us."""
    out = ctypes.c_size_t()
    if not user32.SendMessageTimeoutW(h, msg, wp, lp, 2, timeout, ctypes.byref(out)):
        raise Refused(f'the window did not answer message 0x{msg:x} in {timeout} ms')
    return ctypes.c_ssize_t(out.value).value


def cls(h):
    b = ctypes.create_unicode_buffer(256); user32.GetClassNameW(h, b, 256); return b.value


def text(h):
    n = send(h, WM_GETTEXTLENGTH)
    b = ctypes.create_unicode_buffer(n + 2); send(h, WM_GETTEXT, n + 1, ctypes.addressof(b)); return b.value


def rows(h, count, length, get):
    out = []
    for i in range(max(0, send(h, count))):
        n = send(h, length, i)
        if n < 0: out.append(None); continue
        b = ctypes.create_unicode_buffer(n + 2); send(h, get, i, ctypes.addressof(b)); out.append(b.value)
    return out


def shown(h):
    return bool(h) and bool(user32.GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE)


def tops(pid):
    """The top-level windows of PID: (handle, class)."""
    found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(h, _):
        p = w.DWORD(); user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid: found.append((h, cls(h)))
        return True
    user32.EnumWindows(each, 0); return found


def children(h):
    found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(c, _):
        found.append(c); return True
    user32.EnumChildWindows(h, each, 0); return found


def main_window(pid):
    for h, c in tops(pid):
        if c == MAIN: return h
    raise Refused('no launcher window for this process')


def control(pid, cid):
    h = user32.GetDlgItem(main_window(pid), int(cid))
    if not h: raise Refused(f'no control {cid}')
    return h


def tab_control(pid):
    for c in children(main_window(pid)):
        if cls(c) == 'SysTabControl32': return c
    raise Refused('no tab control')


def faced(pid):
    """Whether the launcher draws its own picture (class OpenStrandFace): its real windows are then there but never shown."""
    return any(c == FACE for _, c in tops(pid))


def boxes(pid):
    """Message boxes and the launcher's pop-ups that are shown: title, texts, buttons."""
    out = []
    drawn = faced(pid)
    for h, c in tops(pid):
        if c not in (DIALOG, POPUP) or not (user32.IsWindowVisible(h) or drawn and c == POPUP): continue
        box = dict(kind='message' if c == DIALOG else 'popup', title=text(h), texts=[], buttons=[])
        for k in children(h):
            kc, t = cls(k), text(k)
            if kc == 'Button': box['buttons'].append(dict(id=user32.GetDlgCtrlID(k), text=t))
            elif t: box['texts'].append(t)
        out.append(box)
    return out


def alive(pid):
    h = kernel32.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
    if not h: return dict(alive=False)
    code = w.DWORD(); kernel32.GetExitCodeProcess(h, ctypes.byref(code))
    b = ctypes.create_unicode_buffer(32768); n = w.DWORD(32768); kernel32.QueryFullProcessImageNameW(h, 0, b, ctypes.byref(n))
    kernel32.CloseHandle(h)
    return dict(alive=code.value == 259, image=b.value, exit=None if code.value == 259 else code.value)


def clipboard():
    for _ in range(10):
        if user32.OpenClipboard(None): break
        time.sleep(.1)
    else: raise Refused('the clipboard is busy')
    try:
        m = user32.GetClipboardData(CF_UNICODETEXT)
        if not m: return None
        p = kernel32.GlobalLock(m)
        try: return ctypes.wstring_at(p) if p else None
        finally: kernel32.GlobalUnlock(m)
    finally: user32.CloseClipboard()


def clipboard_set(value):
    for _ in range(10):
        if user32.OpenClipboard(None): break
        time.sleep(.1)
    else: raise Refused('the clipboard is busy')
    try:
        user32.EmptyClipboard()
        if value is None: return
        data = ctypes.create_unicode_buffer(value)
        m = kernel32.GlobalAlloc(2, ctypes.sizeof(data)); p = kernel32.GlobalLock(m)
        ctypes.memmove(p, data, ctypes.sizeof(data)); kernel32.GlobalUnlock(m)
        if not user32.SetClipboardData(CF_UNICODETEXT, m): raise Refused('the clipboard refused the text')
    finally: user32.CloseClipboard()


def op_start(a):
    info = subprocess.STARTUPINFO(); info.dwFlags |= subprocess.STARTF_USESHOWWINDOW; info.wShowWindow = int(a.get('show', 7))
    p = subprocess.Popen([a['exe'], *a.get('args', [])], cwd='C:\\', startupinfo=info, stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
    return dict(pid=p.pid)


def op_snapshot(a):
    pid = a['pid']; out = dict(alive=alive(pid)['alive'], window=False, boxes=[], texts={}, visible={}, lists={}, combos={})
    if not out['alive']: return out
    out['boxes'] = boxes(pid)
    try: main_window(pid)
    except Refused: return out
    out['window'] = True
    try: out['tab'] = send(tab_control(pid), TCM_GETCURSEL); out['tabs'] = send(tab_control(pid), TCM_GETITEMCOUNT)
    except Refused as e: out['tab_error'] = str(e)
    for cid in a.get('texts', []): out['texts'][str(cid)] = text(control(pid, cid))
    for cid in a.get('visible', []): out['visible'][str(cid)] = shown(user32.GetDlgItem(main_window(pid), int(cid)))
    for cid in a.get('lists', []):
        h = control(pid, cid); out['lists'][str(cid)] = dict(rows=rows(h, LB_GETCOUNT, LB_GETTEXTLEN, LB_GETTEXT), selected=send(h, LB_GETCURSEL))
    for cid in a.get('combos', []):
        h = control(pid, cid); out['combos'][str(cid)] = dict(rows=rows(h, CB_GETCOUNT, CB_GETLBTEXTLEN, CB_GETLBTEXT), selected=send(h, CB_GETCURSEL))
    return out


def notify(pid, cid, code):
    h = control(pid, cid)
    if not shown(h): raise Refused(f'control {cid} is not shown')
    if not user32.PostMessageW(main_window(pid), WM_COMMAND, (code << 16) | int(cid), h): raise Refused('the message was not posted')


def op_click(a):
    notify(a['pid'], a['id'], BN_CLICKED); return dict(ok=True)


def op_settext(a):
    h = control(a['pid'], a['id'])
    if not shown(h): raise Refused(f"control {a['id']} is not shown")
    b = ctypes.create_unicode_buffer(a['text']); send(h, WM_SETTEXT, 0, ctypes.addressof(b), 15000)
    return dict(ok=True, length=send(h, WM_GETTEXTLENGTH))


def op_select(a):
    h = control(a['pid'], a['id']); send(h, LB_SETCURSEL, int(a['index']))
    notify(a['pid'], a['id'], LBN_SELCHANGE); return dict(ok=True, selected=send(h, LB_GETCURSEL))


def op_combo(a):
    h = control(a['pid'], a['id']); send(h, CB_SETCURSEL, int(a['index']))
    notify(a['pid'], a['id'], CBN_SELCHANGE); return dict(ok=True, selected=send(h, CB_GETCURSEL))


def op_tab(a):
    if not user32.PostMessageW(tab_control(a['pid']), TCM_SETCURFOCUS, int(a['index']), 0): raise Refused('the message was not posted')
    return dict(ok=True)


def op_dismiss(a):
    """Press a button of the newest message box (by its text, else its first button)."""
    for h, c in tops(a['pid']):
        if c != DIALOG or not user32.IsWindowVisible(h): continue
        buttons = [k for k in children(h) if cls(k) == 'Button']
        wanted = [k for k in buttons if text(k).replace('&', '').lower() == str(a.get('button', '')).lower()] or buttons
        if not wanted: raise Refused('the message box has no button')
        user32.PostMessageW(h, WM_COMMAND, (BN_CLICKED << 16) | user32.GetDlgCtrlID(wanted[0]), wanted[0])
        return dict(ok=True, pressed=text(wanted[0]))
    raise Refused('no message box')


def op_close(a):
    pid = a['pid']
    try: user32.PostMessageW(main_window(pid), WM_CLOSE, 0, 0)
    except Refused: pass
    end = time.time() + float(a.get('seconds', 10))
    while time.time() < end and alive(pid)['alive']: time.sleep(.2)
    return dict(exited=not alive(pid)['alive'])


def op_kill(a):
    """Only the process we started: the pid must still run the launcher image we were given."""
    state = alive(a['pid'])
    if not state['alive']: return dict(killed=False, exited=True)
    if state.get('image', '').lower() != a['exe'].lower(): raise Refused('that pid runs another image: ' + state.get('image', ''))
    h = kernel32.OpenProcess(1, False, a['pid'])
    ok = bool(h) and bool(kernel32.TerminateProcess(h, 1))
    if h: kernel32.CloseHandle(h)
    return dict(killed=ok)


def pop_window(pid):
    """The newest shown pop-up of the launcher (a message box over it comes first in the z-order and is not it)."""
    drawn = faced(pid)
    for h, c in tops(pid):
        if c == POPUP and (user32.IsWindowVisible(h) or drawn) and user32.IsWindowEnabled(h): return h
    raise Refused('no enabled pop-up')


def op_popup(a):
    """Every control of the pop-up: id, class, text, shown, enabled, rows of a list or drop-down, check state."""
    h = pop_window(a['pid']); out = dict(title=text(h), controls=[])
    for k in children(h):
        c = cls(k); row = dict(id=user32.GetDlgCtrlID(k), cls=c, text=text(k), shown=shown(k), enabled=bool(user32.IsWindowEnabled(k)))
        if c == 'ListBox': row.update(rows=rows(k, LB_GETCOUNT, LB_GETTEXTLEN, LB_GETTEXT), selected=send(k, LB_GETCURSEL))
        if c == 'ComboBox': row.update(rows=rows(k, CB_GETCOUNT, CB_GETLBTEXTLEN, CB_GETLBTEXT), selected=send(k, CB_GETCURSEL))
        if c == 'Button': row['checked'] = send(k, 0x00F0)
        out['controls'].append(row)
    return out


def op_popup_do(a):
    """In the pop-up: kind click (a press), select (a list row), combo (a drop-down row), settext."""
    h = pop_window(a['pid']); k = user32.GetDlgItem(h, int(a['id']))
    if not k or not shown(k) or not user32.IsWindowEnabled(k): raise Refused(f"control {a['id']} of the pop-up is not shown or not enabled")
    kind = a.get('kind', 'click'); code = BN_CLICKED
    if kind == 'settext':
        b = ctypes.create_unicode_buffer(a['text']); send(k, WM_SETTEXT, 0, ctypes.addressof(b), 15000); return dict(ok=True)
    if kind == 'select': send(k, LB_SETCURSEL, int(a['index'])); code = LBN_SELCHANGE
    if kind == 'combo': send(k, CB_SETCURSEL, int(a['index'])); code = CBN_SELCHANGE
    user32.PostMessageW(h, WM_COMMAND, (code << 16) | int(a['id']), k); return dict(ok=True)


def op_check(a):
    """The check state of buttons (radio, check box) of the main window."""
    return dict(checked={str(i): send(control(a['pid'], i), 0x00F0) for i in a['ids']})


def op_press(a):
    """A radio or check box as a user's click: its new state, then its WM_COMMAND (BM_CLICK does nothing in a window that is
    not active). Auto check boxes toggle, radios become checked; `checked` forces a state."""
    h = control(a['pid'], a['id'])
    if not shown(h): raise Refused(f"control {a['id']} is not shown")
    style = user32.GetWindowLongW(h, GWL_STYLE) & 0xF
    send(h, 0x00F1, a['checked'] if 'checked' in a else 1 if style in (4, 9) else 1 - send(h, 0x00F0))   # BM_SETCHECK
    notify(a['pid'], a['id'], BN_CLICKED); return dict(ok=True, checked=send(h, 0x00F0))


OPS = dict(start=op_start, popup=op_popup, popup_do=op_popup_do, check=op_check, press=op_press, snapshot=op_snapshot, click=op_click, settext=op_settext, select=op_select, combo=op_combo, tab=op_tab,
           dismiss=op_dismiss, clipboard=lambda a: dict(text=clipboard()), clipboard_set=lambda a: (clipboard_set(a.get('text')), dict(ok=True))[1],
           close=op_close, kill=op_kill, alive=lambda a: alive(a['pid']))
if __name__ == '__main__':
    try:
        arguments = json.loads(sys.stdin.buffer.read().decode('utf-8') or '{}')   # on standard input: a job string is long
        result = OPS[sys.argv[1]](arguments)
    except Refused as e:
        result = dict(error=str(e))
    sys.stdout.buffer.write(json.dumps(result).encode('utf-8'))
