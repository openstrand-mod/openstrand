"""Native Windows: the foreground window. Usage: fg.py get -> "HWND PID"; fg.py set HWND (hand the focus back to a window)."""
import ctypes, ctypes.wintypes as w, sys, time
u = ctypes.WinDLL('user32', use_last_error=True)
u.GetForegroundWindow.restype = w.HWND; u.SetForegroundWindow.argtypes = [w.HWND]; u.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
def get():
    h = u.GetForegroundWindow(); p = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(p)); return (h or 0), p.value
if sys.argv[1] == 'get': print(*get())
else:
    h = int(sys.argv[2])
    class KI(ctypes.Structure): _fields_ = [('vk', w.WORD), ('scan', w.WORD), ('flags', w.DWORD), ('time', w.DWORD), ('extra', ctypes.c_void_p)]
    class U(ctypes.Union): _fields_ = [('ki', KI), ('pad', ctypes.c_byte * 32)]
    class INPUT(ctypes.Structure): _fields_ = [('type', w.DWORD), ('u', U)]
    for _ in range(5):
        if get()[0] == h: break
        i = INPUT(1); i.u.ki = KI(0x12, 0, 0, 0, None); u.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT))   # Alt tap lets a background process change the foreground
        u.SetForegroundWindow(h)
        i.u.ki = KI(0x12, 0, 2, 0, None); u.SendInput(1, ctypes.byref(i), ctypes.sizeof(INPUT)); time.sleep(.4)
    print(*get())
