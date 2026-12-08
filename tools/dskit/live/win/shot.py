"""Native Windows: screenshot of one process's main window as PNG, by screen copy of its client area.
Read-only towards the game (no messages, no injection). Usage: shot.py PID OUT.png [SCALE] [printwindow]   (printwindow = capture without the window being on top)"""
import ctypes, ctypes.wintypes as w, struct, sys, zlib
user32 = ctypes.WinDLL('user32', use_last_error=True); gdi32 = ctypes.WinDLL('gdi32')
user32.SetProcessDPIAware()
pid, out = int(sys.argv[1]), sys.argv[2]; scale = int(sys.argv[3]) if len(sys.argv) > 3 and out != '-' else 2
found = []
@ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def each(h, _):
    p = w.DWORD(); user32.GetWindowThreadProcessId(h, ctypes.byref(p))
    if p.value == pid and user32.IsWindowVisible(h):
        r = w.RECT(); user32.GetClientRect(h, ctypes.byref(r)); found.append((r.right * r.bottom, h, r.right, r.bottom))
    return True
user32.EnumWindows(each, 0)
if not found: raise SystemExit('no visible window for pid')
_, hwnd, width, height = max(found)
origin = w.POINT(0, 0); user32.ClientToScreen(hwnd, ctypes.byref(origin))
screen = user32.GetDC(None); dc = gdi32.CreateCompatibleDC(screen); bmp = gdi32.CreateCompatibleBitmap(screen, width, height)
gdi32.SelectObject(dc, bmp)
import os
if os.environ.get('SHOT_PRINTWINDOW') == '1' or 'printwindow' in sys.argv[4:]:
    # Background capture: the window draws itself into our DC (PW_CLIENTONLY | PW_RENDERFULLCONTENT).
    user32.PrintWindow(hwnd, dc, 3)
else:
    gdi32.BitBlt(dc, 0, 0, width, height, screen, origin.x, origin.y, 0x00CC0020)
class BIH(ctypes.Structure):
    _fields_ = [('size', w.DWORD), ('w', w.LONG), ('h', w.LONG), ('planes', w.WORD), ('bits', w.WORD), ('comp', w.DWORD),
                ('img', w.DWORD), ('xp', w.LONG), ('yp', w.LONG), ('used', w.DWORD), ('imp', w.DWORD)]
info = BIH(ctypes.sizeof(BIH), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
buf = ctypes.create_string_buffer(width * height * 4)
gdi32.GetDIBits(dc, bmp, 0, height, buf, ctypes.byref(info), 0)
gdi32.DeleteObject(bmp); gdi32.DeleteDC(dc); user32.ReleaseDC(None, screen)
raw = buf.raw
if out == '-':   # region probe only: shot.py PID - x0,y0,x1,y1 (fractions of the client area) -> mean RGB
    x0, y0, x1, y1 = (float(v) for v in sys.argv[3].split(','))
    xs, ys = range(int(x0 * width), int(x1 * width), 4), range(int(y0 * height), int(y1 * height), 4); acc = [0, 0, 0]; n = 0
    for y in ys:
        for x in xs:
            o = (y * width + x) * 4; acc[0] += raw[o + 2]; acc[1] += raw[o + 1]; acc[2] += raw[o]; n += 1
    print(','.join(f'{v / max(1, n):.0f}' for v in acc)); sys.exit(0)
ow, oh = width // scale, height // scale; rows = []; total = 0
for y in range(oh):
    line = raw[(y * scale) * width * 4:(y * scale + 1) * width * 4]
    px = bytearray();
    for x in range(ow):
        b, g, r = line[x * scale * 4], line[x * scale * 4 + 1], line[x * scale * 4 + 2]; px += bytes((r, g, b)); total += r + g + b
    rows.append(b'\0' + bytes(px))
chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', ow, oh, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(b''.join(rows), 6)) + chunk(b'IEND', b'')
open(out, 'wb').write(png)
fg = user32.GetForegroundWindow() == hwnd
print(f'{{"width":{width},"height":{height},"mean":{total / max(1, ow * oh * 3):.1f},"foreground":{str(fg).lower()}}}')
