"""Native Windows: pause OUR game process for SECONDS (NtSuspendProcess), then resume it. Usage: pausepid.py PID SECONDS"""
import ctypes, sys, time
k = ctypes.WinDLL('kernel32'); nt = ctypes.WinDLL('ntdll')
h = k.OpenProcess(0x0800, False, int(sys.argv[1]))
nt.NtSuspendProcess(h)
try: time.sleep(float(sys.argv[2]))
finally: print('resume', nt.NtResumeProcess(h))
