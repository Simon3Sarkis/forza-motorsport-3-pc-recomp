"""Find big-endian dwords with (w & MASK) == VALUE in a running forza3.exe's guest memory (read-only).
memmask.py PID VALUE MASK [--base 0x200000000] [--context 8] [--max 50]
Prints the guest address and the dwords around each hit."""
import ctypes, ctypes.wintypes as wt, sys
import numpy as np
a = sys.argv[1:]; base = 0x200000000; ctx = 8; mx = 50
for flag in ('--base', '--context', '--max'):
    if flag in a:
        i = a.index(flag); v = a[i + 1]; del a[i:i + 2]
        if flag == '--base': base = int(v, 16)
        elif flag == '--context': ctx = int(v)
        else: mx = int(v)
pid = int(a[0]); val = int(a[1], 16); mask = int(a[2], 16)
class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_ulonglong), ('AllocationBase', ctypes.c_ulonglong), ('AllocationProtect', wt.DWORD),
                ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_ulonglong), ('State', wt.DWORD), ('Protect', wt.DWORD), ('Type', wt.DWORD)]
k = ctypes.WinDLL('kernel32', use_last_error=True); k.OpenProcess.restype = wt.HANDLE
k.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(MBI), ctypes.c_size_t]
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
h = k.OpenProcess(0x410, False, pid); m = MBI(); addr = base; hits = 0
while addr < base + 0x100000000 and hits < mx:
    if not k.VirtualQueryEx(h, addr, ctypes.byref(m), ctypes.sizeof(m)): break
    rb, size = m.BaseAddress, m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0xff) in (2, 4, 8, 0x20, 0x40, 0x80) and not (m.Protect & 0x100):
        for off in range(0, size, 64 << 20):
            n = min(size - off, 64 << 20); buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
            if not k.ReadProcessMemory(h, rb + off, buf, n, ctypes.byref(got)): continue
            w = np.frombuffer(buf.raw[:got.value - got.value % 4], dtype='>u4')
            for c in np.where((w & np.uint32(mask)) == np.uint32(val))[0]:
                g = rb + off + 4 * c - base
                lo = max(0, c - ctx)
                print('%08X' % g, ' '.join('%08x' % x for x in w[lo:c + ctx + 1]))
                hits += 1
                if hits >= mx: break
    addr = rb + size
print('hits', hits)
