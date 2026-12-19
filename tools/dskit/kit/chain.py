"""Native Windows, read-only: follow qword chains. Usage: chain.py PID BASE EXPR...  EXPR like 'b+7bfecc0 *,38 *,80 *,38' (b = image base; ',N' adds hex N; '*' derefs)."""
import ctypes,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);B=imagemap.loaded(pid, int(sys.argv[2], 16));h=k.OpenProcess(0x0410,False,pid)
def q(a):
    b=ctypes.create_string_buffer(8);g=ctypes.c_size_t()
    return struct.unpack('<Q',b.raw)[0] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,8,ctypes.byref(g)) else None
for expr in sys.argv[3:]:
    a=None;out=[]
    for t in expr.split():
        if t.startswith('b+'): a=B+int(t[2:],16)
        elif t=='*': a=q(a)
        elif t.startswith(','): a=a+int(t[1:],16)
        out.append(hex(a) if a is not None else 'None')
        if a is None: break
    vt=q(a) if a else None
    print(expr,'->',' '.join(out),'| first qword',hex(vt) if vt else vt, '| rva', hex(vt-B) if vt and B<=vt<B+0x10000000 else '')
