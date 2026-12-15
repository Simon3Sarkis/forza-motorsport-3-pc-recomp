"""Search a running forza3.exe's guest memory for big-endian floats near given values (read-only).
memfloat.py PID V1 [V2 V3 ...] [--tol 1e-3] [--base 0x200000000] [--any-order]
Finds V1..Vn as consecutive floats (or, with --any-order, the first value then the rest within the
next 8 floats in any order and sign). Prints guest address and 12 floats around each hit."""
import ctypes, ctypes.wintypes as wt, struct, sys
import numpy as np
a = sys.argv[1:]; tol = 1e-3; base = 0x200000000; anyo = False
if '--tol' in a: i = a.index('--tol'); tol = float(a[i + 1]); del a[i:i + 2]
if '--base' in a: i = a.index('--base'); base = int(a[i + 1], 16); del a[i:i + 2]
if '--any-order' in a: a.remove('--any-order'); anyo = True
pid = int(a[0]); vals = [float(x) for x in a[1:]]
class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_ulonglong), ('AllocationBase', ctypes.c_ulonglong), ('AllocationProtect', wt.DWORD),
                ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_ulonglong), ('State', wt.DWORD), ('Protect', wt.DWORD), ('Type', wt.DWORD)]
k = ctypes.WinDLL('kernel32', use_last_error=True); k.OpenProcess.restype = wt.HANDLE
k.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(MBI), ctypes.c_size_t]
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
h = k.OpenProcess(0x410, False, pid); m = MBI(); addr = base; hits = 0
while addr < base + 0x100000000 and hits < 100:
    if not k.VirtualQueryEx(h, addr, ctypes.byref(m), ctypes.sizeof(m)): break
    rb, size = m.BaseAddress, m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0xff) in (2, 4, 8, 0x20, 0x40, 0x80) and not (m.Protect & 0x100):
        for off in range(0, size, 64 << 20):
            n = min(size - off, 64 << 20); buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
            if not k.ReadProcessMemory(h, rb + off, buf, n, ctypes.byref(got)): continue
            f = np.frombuffer(buf.raw[:got.value - got.value % 4], dtype='>f4').astype(np.float64)
            with np.errstate(invalid='ignore'):
                cand = np.where(np.abs(np.abs(f) - abs(vals[0])) < tol)[0]
            for c in cand:
                if anyo:
                    win = np.abs(f[max(0, c - 8):c + 9])
                    ok = all((np.abs(win - abs(v)) < tol).any() for v in vals[1:])
                else:
                    ok = c + len(vals) <= len(f) and all(abs(f[c + j] - vals[j]) < tol for j in range(len(vals)))
                if ok:
                    g = rb + off + 4 * c - base
                    lo = max(0, c - 4)
                    print('%08X' % g, ' '.join('%.5g' % x for x in f[lo:lo + 12]))
                    hits += 1
                    if hits >= 100: break
    addr = rb + size
print('hits', hits)
