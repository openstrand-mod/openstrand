"""Native Windows, read-only: print the text of every visible top-level dialog (#32770) owned by PID and its child controls.
Usage: dialog.py PID   (prints nothing when there is none). Used before stopping a copy, to keep crash dialogs' text."""
import ctypes, ctypes.wintypes as w, sys
user32 = ctypes.WinDLL('user32', use_last_error=True); pid = int(sys.argv[1])
def text(h):
    n = user32.GetWindowTextLengthW(h); b = ctypes.create_unicode_buffer(n + 1); user32.GetWindowTextW(h, b, n + 1); return b.value
def cls(h):
    b = ctypes.create_unicode_buffer(256); user32.GetClassNameW(h, b, 256); return b.value
out = []
@ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def child(h, _):
    t = text(h)
    if t: out.append(f'  [{cls(h)}] {t}')
    return True
@ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def top(h, _):
    p = w.DWORD(); user32.GetWindowThreadProcessId(h, ctypes.byref(p))
    if p.value == pid and user32.IsWindowVisible(h) and cls(h) == '#32770':
        out.append(f'DIALOG {text(h)!r}'); user32.EnumChildWindows(h, child, 0)
    return True
user32.EnumWindows(top, 0); print('\n'.join(out))
