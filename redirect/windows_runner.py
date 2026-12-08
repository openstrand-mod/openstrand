"""Windows-only subprocess bridge. A game remains suspended until PID registration.

No shell, process-name kills or child tree kills. Stop checks image AND creation
FILETIME on an opened process handle, avoiding PID reuse between check and kill.

stop and status print one JSON line. An exited process whose object is still held open by
someone (Steam, the peer, an antivirus) still opens and still has its creation time, but
QueryFullProcessImageNameW fails on it with ERROR_GEN_FAILURE (31, "A device attached to
the system is not functioning"): that is "already exited", never a reason to crash. A
refusal (identity mismatch, access denied, did not exit) is {"ok": false, "refused": ...}
with exit code 2; any other failure is a traceback (exit 1) that the caller may retry.
"""
import ctypes as c
from ctypes import wintypes as w
import json
import os
import subprocess
import sys


def kernel():
    k = c.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.argtypes = [w.DWORD, w.BOOL, w.DWORD]; k.OpenProcess.restype = w.HANDLE
    k.CloseHandle.argtypes = [w.HANDLE]
    k.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]; k.WaitForSingleObject.restype = w.DWORD
    k.TerminateProcess.argtypes = [w.HANDLE, w.UINT]
    k.GetProcessTimes.argtypes = [w.HANDLE, c.POINTER(w.FILETIME), c.POINTER(w.FILETIME), c.POINTER(w.FILETIME), c.POINTER(w.FILETIME)]
    k.QueryFullProcessImageNameW.argtypes = [w.HANDLE, w.DWORD, w.LPWSTR, c.POINTER(w.DWORD)]
    k.GetExitCodeProcess.argtypes = [w.HANDLE, c.POINTER(w.DWORD)]
    return k


ERROR_INVALID_PARAMETER = 87   # OpenProcess: no process object with this pid any more
WAIT_OBJECT_0 = 0


def created_time(k, handle):
    created, ended, system, user = (w.FILETIME() for _ in range(4))
    if not k.GetProcessTimes(handle, c.byref(created), c.byref(ended), c.byref(system), c.byref(user)):
        raise c.WinError(c.get_last_error())
    return created.dwHighDateTime << 32 | created.dwLowDateTime


def exited(k, handle): return k.WaitForSingleObject(handle, 0) == WAIT_OBJECT_0


def exit_code(k, handle):
    code = w.DWORD()
    return code.value if k.GetExitCodeProcess(handle, c.byref(code)) else None


def identity(k, handle):
    size = w.DWORD(32768); image = c.create_unicode_buffer(size.value)
    created = created_time(k, handle)
    if not k.QueryFullProcessImageNameW(handle, 0, image, c.byref(size)):
        raise c.WinError(c.get_last_error())
    return {'created': created, 'image': image.value}


class Refused(Exception): pass


def recorded(k, config, access):
    """Open the recorded process. Returns (handle or None, state): state is 'gone' (no such pid), 'reused' (the pid
    belongs to a process created at another time), 'exited' (our process, already exited) or 'running' (our
    process, image checked). The caller closes the handle."""
    h = k.OpenProcess(access, False, config['pid'])
    if not h:
        error = c.get_last_error()
        if error == ERROR_INVALID_PARAMETER: return None, 'gone'
        raise Refused(f'OpenProcess failed: {c.WinError(error)}')
    try:
        if created_time(k, h) != config['created']: return h, 'reused'
        if exited(k, h): return h, 'exited'
        try: image = identity(k, h)['image']
        except OSError:
            if exited(k, h): return h, 'exited'   # it exited between the two checks
            raise
        if image.casefold() != config['image'].casefold(): raise Refused('PID identity mismatch; refusing kill')
        return h, 'running'
    except BaseException:
        k.CloseHandle(h); raise


def stop(k, config):
    h, state = recorded(k, config, 0x1000 | 0x100000 | 1)   # QUERY_LIMITED | SYNCHRONIZE | TERMINATE
    try:
        if state == 'running':
            if not k.TerminateProcess(h, 0):
                error = c.get_last_error()   # access denied when it is already exiting
                if not exited(k, h): raise c.WinError(error)
            if k.WaitForSingleObject(h, 15000) != WAIT_OBJECT_0: raise Refused('process did not exit')
            return {'ok': True, 'stopped': 'terminated'}
        if state == 'exited': return {'ok': True, 'stopped': 'already exited', 'exit_code': exit_code(k, h)}
        return {'ok': True, 'stopped': 'already exited (' + ('pid not found' if state == 'gone' else 'pid reused by another process') + ')'}
    finally:
        if h: k.CloseHandle(h)


def status(k, config):
    h, state = recorded(k, config, 0x1000 | 0x100000)
    try:
        return {'ok': True, 'alive': state == 'running', 'state': state, **({'exit_code': exit_code(k, h)} if state == 'exited' else {})}
    finally:
        if h: k.CloseHandle(h)


def main():
    mode = sys.argv[1]
    config = json.loads(open(sys.argv[2], encoding='utf-8').read())
    if mode == 'probe':
        os.environ.update(config['env'])
        r = subprocess.run([config['exe'], config['dll']], capture_output=True, text=True, timeout=30)
        if r.returncode or 'module_probe' not in config:
            print(r.stdout, end=''); sys.stderr.write(r.stderr); return r.returncode
        report = json.loads(r.stdout)
        reports = []
        system = os.path.join(os.environ['SystemRoot'], 'System32', 'version.dll')
        for policy in ('strict', 'allowlist', 'log-only'):
            for kind, path in (('system', system), ('instance', config['module_probe'])):
                environment = dict(os.environ, COOP_MODULE_POLICY=policy)
                late = subprocess.run([config['exe'], config['dll'], '--late', path], env=environment,
                                      capture_output=True, text=True, timeout=20)
                reports.append({'policy': policy, 'kind': kind, 'returncode': late.returncode,
                                'report': json.loads(late.stdout) if late.returncode == 0 else None,
                                'stderr': late.stderr})
        report['module_tests'] = reports
        print(json.dumps(report)); return 0
    k = kernel()
    if mode in ('stop', 'status'):
        try: print(json.dumps((stop if mode == 'stop' else status)(k, config)), flush=True); return 0
        except Refused as refusal: print(json.dumps({'ok': False, 'refused': str(refusal)}), flush=True); return 2
    if mode != 'start': raise ValueError('unknown mode')
    # subprocess retains the process handle, but not the suspended primary thread
    # handle, so use CreateProcessW directly.
    class SI(c.Structure):
        _fields_ = [('cb', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR), ('title', w.LPWSTR),
                    ('x', w.DWORD), ('y', w.DWORD), ('xs', w.DWORD), ('ys', w.DWORD), ('xc', w.DWORD), ('yc', w.DWORD),
                    ('fill', w.DWORD), ('flags', w.DWORD), ('show', w.WORD), ('n', w.WORD), ('bytes', c.c_void_p),
                    ('stdin', w.HANDLE), ('stdout', w.HANDLE), ('stderr', w.HANDLE)]
    class PI(c.Structure):
        _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]
    k.CreateProcessW.argtypes = [w.LPCWSTR, w.LPWSTR, c.c_void_p, c.c_void_p, w.BOOL, w.DWORD, c.c_void_p, w.LPCWSTR, c.POINTER(SI), c.POINTER(PI)]
    k.ResumeThread.argtypes = [w.HANDLE]; k.ResumeThread.restype = w.DWORD
    si, pi = SI(), PI(); si.cb = c.sizeof(si); si.flags = 1; si.show = 4  # SW_SHOWNOACTIVATE
    os.environ.update(config['env'])
    command = c.create_unicode_buffer(subprocess.list2cmdline([config['exe']]))
    if not k.CreateProcessW(config['exe'], command, None, None, False, 4, None, config['cwd'], c.byref(si), c.byref(pi)):
        raise c.WinError(c.get_last_error())
    resumed = False
    try:
        record = {'pid': pi.pid, **identity(k, pi.process)}
        print(json.dumps(record), flush=True)
        if sys.stdin.readline().strip() != 'resume': raise ValueError('registration aborted')
        if k.ResumeThread(pi.thread) == 0xffffffff: raise c.WinError(c.get_last_error())
        resumed = True; print('{"resumed":true}', flush=True)
    finally:
        if not resumed: k.TerminateProcess(pi.process, 125)
        k.CloseHandle(pi.thread); k.CloseHandle(pi.process)
    return 0


if __name__ == '__main__':
    sys.exit(main())
