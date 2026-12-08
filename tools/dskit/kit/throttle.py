"""Native Windows: give the copy the user is looking at the whole GPU. Every copy in PIDS that is NOT in the foreground
runs RUN_MS out of every PERIOD_MS (NtSuspendProcess/NtResumeProcess duty cycle); the focused copy runs freely.
Always resumes everything on exit. Stops on STOPFILE, after MAX_S seconds, or when every pid has exited.
Usage: throttle.py STOPFILE MAX_S PID [PID...]   (env RUN_MS=25 PERIOD_MS=100)"""
import ctypes, ctypes.wintypes as w, os, sys, time
k = ctypes.WinDLL('kernel32'); nt = ctypes.WinDLL('ntdll'); u = ctypes.WinDLL('user32')
stop, limit, pids = sys.argv[1], float(sys.argv[2]), [int(p) for p in sys.argv[3:]]
run, period = int(os.environ.get('RUN_MS', 25)) / 1000, int(os.environ.get('PERIOD_MS', 100)) / 1000
h = {p: k.OpenProcess(0x0800 | 0x1000, False, p) for p in pids}
def alive(p): c = w.DWORD(); return k.GetExitCodeProcess(h[p], ctypes.byref(c)) and c.value == 259
def fg():
    p = w.DWORD(); u.GetWindowThreadProcessId(u.GetForegroundWindow(), ctypes.byref(p)); return p.value
start = time.time(); paused = set(); cycles = 0
try:
    while time.time() - start < limit and not os.path.exists(stop) and any(alive(p) for p in pids):
        f = fg(); slow = [p for p in pids if p != f and alive(p)]
        for p in slow: nt.NtSuspendProcess(h[p]); paused.add(p)
        time.sleep(period - run)
        for p in list(paused): nt.NtResumeProcess(h[p]); paused.discard(p)
        time.sleep(run); cycles += 1
finally:
    for p in list(paused): nt.NtResumeProcess(h[p])
    print('throttle stopped after', cycles, 'cycles', flush=True)
