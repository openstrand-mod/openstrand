"""Native Windows, read-only: the porter's like counters (*(base+7bf83b0): +18 local, +20 online, +28/+60 cumulative,
reason 17 counters). Usage: likes.py PID BASE"""
import ctypes,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');h=k.OpenProcess(0x0410,False,int(sys.argv[1]));B=imagemap.loaded(int(sys.argv[1]), int(sys.argv[2], 16))
def q(a):
    b=ctypes.create_string_buffer(8);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,8,ctypes.byref(g));return struct.unpack('<q',b.raw)[0]
st=q(B+0x7bf83b0);print('state',hex(st),'+18',q(st+0x18),'+20',q(st+0x20),'+28',q(st+0x28),'+60',q(st+0x60),'other',q(st+0x10d0+8*17),q(st+0x1160+8*17))
