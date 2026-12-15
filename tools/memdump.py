"""Print guest memory of a running forza3.exe as big-endian words and floats (read-only).
memdump.py PID GUEST_ADDR_HEX NBYTES [--base 0x200000000]"""
import ctypes, ctypes.wintypes as wt, struct, sys
a = sys.argv[1:]; base = 0x200000000
if '--base' in a:
    i = a.index('--base'); base = int(a[i + 1], 16); del a[i:i + 2]
pid, addr, n = int(a[0]), int(a[1], 16), int(a[2])
k = ctypes.WinDLL('kernel32', use_last_error=True); k.OpenProcess.restype = wt.HANDLE
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
h = k.OpenProcess(0x410, False, pid)
buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
if not k.ReadProcessMemory(h, base + addr, buf, n, ctypes.byref(got)):
    sys.exit('read failed %d' % ctypes.get_last_error())
d = buf.raw[:got.value]
for o in range(0, len(d), 16):
    w = struct.unpack_from('>4I', d, o); f = struct.unpack_from('>4f', d, o)
    print('%08X  %s   %s' % (addr + o, ' '.join('%08x' % x for x in w), ' '.join('%11.5g' % x for x in f)))
