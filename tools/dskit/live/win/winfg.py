"""Native Windows: who holds the foreground, and dismissal of a firewall prompt (Cancel = block).
Usage: winfg.py info
       winfg.py cancel IMAGE...   click Cancel in the foreground window ONLY when its process image is one of IMAGE...
Prints one JSON object. info: {hwnd, pid, image, title, class}. cancel: {cancelled, how, image, title}."""
import ctypes, time, ctypes.wintypes as w, json, os, subprocess, sys
user32 = ctypes.WinDLL('user32', use_last_error=True); k = ctypes.WinDLL('kernel32', use_last_error=True)
user32.GetAncestor.restype = w.HWND
def text(h):
    n = user32.GetWindowTextLengthW(h); b = ctypes.create_unicode_buffer(n + 1); user32.GetWindowTextW(h, b, n + 1); return b.value
def cls(h):
    b = ctypes.create_unicode_buffer(256); user32.GetClassNameW(h, b, 256); return b.value
def image(pid):
    h = k.OpenProcess(0x1000, False, pid)
    if not h: return ''
    try:
        b = ctypes.create_unicode_buffer(520); n = w.DWORD(520)
        return os.path.basename(b.value) if k.QueryFullProcessImageNameW(h, 0, b, ctypes.byref(n)) else ''
    finally: k.CloseHandle(h)
def info():
    h = user32.GetForegroundWindow()
    if not h: return {'hwnd': 0, 'pid': 0, 'image': '', 'title': '', 'class': ''}
    p = w.DWORD(); user32.GetWindowThreadProcessId(h, ctypes.byref(p))
    return {'hwnd': int(h), 'pid': p.value, 'image': image(p.value), 'title': text(h), 'class': cls(h)}
def cancel(allowed):
    i = info(); out = {'cancelled': False, 'how': '', 'image': i['image'], 'title': i['title']}
    if i['image'].casefold() not in {a.casefold() for a in allowed}:
        out['how'] = 'refused: foreground image is not a listed prompt'; return out
    h = w.HWND(i['hwnd']); found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(c, _):
        if cls(c) == 'Button' and text(c).replace('&', '').strip().casefold() == 'cancel': found.append(c)
        return True
    user32.EnumChildWindows(h, each, 0)
    if found:
        user32.SendMessageW(found[0], 0x00F5, 0, 0)   # BM_CLICK
        out.update(cancelled=True, how='win32 button'); return out
    # DirectUI / XAML prompts have no Win32 buttons: invoke the button named Cancel through UI Automation.
    ps = ("Add-Type -AssemblyName UIAutomationClient;$r=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]%d);"
          "$c=New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty,'Cancel');"
          "$e=$r.FindFirst('Descendants',$c);if($e){$e.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke();'invoked'}else{'nobutton'}" % i['hwnd'])
    r = subprocess.run(['powershell.exe', '-NoProfile', '-Command', ps], capture_output=True, text=True, timeout=30)
    out.update(cancelled=r.stdout.strip() == 'invoked', how='ui automation: ' + (r.stdout.strip() or r.stderr.strip()[-120:]))
    if out['cancelled']: return out
    # The Windows Firewall prompt (PickerHost, 'Windows Security', Shell_SystemDialog) exposes no
    # controls to UI Automation, but closing the window (WM_CLOSE) dismisses it like Cancel (no rule is added).
    # Only this exact dialog shape, and only when it is still the foreground window.
    if i['class'] == 'Shell_SystemDialog' and i['title'] == 'Windows Security' and user32.GetForegroundWindow() == h.value:
        ok = bool(user32.PostMessageW(h, 0x0010, 0, 0))
        time.sleep(2)
        out.update(cancelled=ok and info()['hwnd'] != i['hwnd'], how='WM_CLOSE (no controls exposed)')
    return out
if __name__ == '__main__':
    if sys.argv[1:2] == ['info']: print(json.dumps(info()))
    elif sys.argv[1:2] == ['cancel'] and len(sys.argv) > 2: print(json.dumps(cancel(sys.argv[2:])))
    else: raise SystemExit(__doc__)
