"""Native Windows, read-only: the game's online missions, for the shared-locker and lost-cargo smokes.
Usage: lockers_read.py PID [QID]   -> JSON on stdout
  manager: M = **(S+0x58), S = *(image+0x7c0aff8) (mod/game_offsets.md, "Shared lockers through the server")
  queue:   M+0 count, M+8 entry pointers (missions still to send with addMissions)
  handed:  M+0x50 count, M+0x58 entry pointers (missions the server handed this game)
  entry:   +0 mid, +8 mt u16, +0xa omt u8, +0xc state u16, +0xe area u16, +0x10 qid i32, +0x18 sid i32, +0x1c eid i32,
           +0x20 did i32, +0x38 id (engine string: pointer to the characters)
  signed_in: the login task's step is 7 (task *(image+0x7c16740), step byte +0x38, state +8: what the mod's online.cpp
           reads and logs as "ONLINE login task state N step 7"); the manager's byte M+0x46c is kept as m46c: the
           manager's own copy of that test (0x346f680) at its last update, which gates every mission call. a run read
           step 3 and m46c 0 in the copy launched first: the second copy's Steam ticket answer reached it and knocked its
           done login task to step 3 (0x34714a0), signed out for good until the mod puts step 7 back (mod online.h)
  find timer M+0x448 against the clock M+0x450 (ms)
With QID: the construction records (manager *(image+0x7bf4960), records 0x710 apart from a vtable pointer) whose place
+0x370 is QID: their construction id +0x30 (what a mission's sid names) and position.
Run with the Windows Python and -I (isolated): the script's own folder is put on sys.path here, because isolated mode
leaves it out and groupstate (the reader's Process) lives beside it (gi9: every field None, the import failed)."""
import json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process

MANAGER, LOGIN_TASK, CONSTRUCTIONS = 0x7c0aff8, 0x7c16740, 0x7bf4960
MT = {0: 'Delivery', 1: 'Collect', 2: 'LostObject', 3: 'Supply', 4: 'Special', 5: 'Free'}
OMT = {0: 'Unknown_Online_Type', 1: 'Online_Supply', 2: 'Private', 3: 'Dynamic', 4: 'Static', 5: 'Shared_Last_Stranding'}


def missions(rd, base, qid=None):
    def q(a): return struct.unpack('<Q', rd(a, 8))[0]
    def u(a): return struct.unpack('<I', rd(a, 4))[0]
    def text(p):
        if not p: return ''
        for size in (96, 32, 8):   # a string near the end of a mapped page: read less
            try: return rd(p, size).split(b'\0')[0].decode('utf-8', 'replace')
            except (OSError, ValueError): continue
        return '?'
    def entry(p):
        e = rd(p, 0x98)
        if len(e) < 0x98: return None
        mid, = struct.unpack_from('<Q', e, 0); mt, = struct.unpack_from('<H', e, 8); st, area = struct.unpack_from('<HH', e, 0xc)
        qid_, sid, eid, did = struct.unpack_from('<iiii', e, 0x10)[0], *struct.unpack_from('<iii', e, 0x18)
        return dict(id=text(struct.unpack_from('<Q', e, 0x38)[0]), mid=mid, mt=MT.get(mt, mt), omt=OMT.get(e[0xa], e[0xa]), state=st, area=area,
                    qid=qid_, sid=sid, eid=eid, did=did, flags=e[0x14])
    def listed(count_at, ptrs_at, most=400):
        n = struct.unpack('<i', rd(count_at, 4))[0]
        if not 0 <= n <= most: raise ValueError('invalid mission count')
        arr = q(ptrs_at) if n else 0; out = []
        for i in range(n):
            e = entry(q(arr + 8 * i))
            if e: out.append(e)
        return n, out
    out = {}
    task = q(base + LOGIN_TASK)
    if task:
        out['login_state'] = u(task + 8); out['login_step'] = rd(task + 0x38, 1)[0]
    out['signed_in'] = bool(task) and out['login_step'] == 7
    S = q(base + MANAGER); holder = q(S + 0x58) if S else 0; M = q(holder) if holder else 0
    out['manager'] = hex(M)
    if M:
        out['m46c'] = rd(M + 0x46c, 1)[0]
        flags = rd(M + 0x448, 0x30)
        timer, = struct.unpack_from('<i', flags, 0); clock, = struct.unpack_from('<i', flags, 8); out['find_in_ms'] = timer - clock
        out['queued_count'], out['queued'] = listed(M, M + 8)
        out['handed_count'], out['handed'] = listed(M + 0x50, M + 0x58)
    if qid is not None:
        mgr = q(base + CONSTRUCTIONS); found = []
        n = u(mgr + 0x56a258); array = q(mgr + 0x56a260)
        if n > 3140: raise ValueError('invalid construction count')
        for i in range(n):
            obj = q(array + 8 * i)
            if not obj: continue
            if struct.unpack('<i', rd(obj + 0x370, 4))[0] == qid:
                found.append(dict(construction=u(obj + 0x30), type=rd(obj + 0x34, 1)[0],
                                  at=list(struct.unpack('<3d', rd(obj + 0x40, 24)))))
        out['facilities'] = found
    return out


def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    process = Process(int(sys.argv[1]))
    try:
        out = dict(pid=int(sys.argv[1]), **missions(process.read, process.base, int(sys.argv[2]) if len(sys.argv) > 2 else None))
    finally:
        process.close()
    print(json.dumps(out, indent=1))


if __name__ == '__main__':
    main()
