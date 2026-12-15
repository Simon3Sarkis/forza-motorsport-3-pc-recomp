"""Search a running forza3.exe's guest memory for a sequence of 32-bit words.

memscan.py PID WORD [WORD ...] [--context N] [--base 0x100000000]
Each WORD is hex (e.g. bd2edf32) or '*' for any value. Guest memory is big-endian, so the
words are searched as big-endian. Prints the guest address of each hit and N words around it.
Read-only: opens the process with PROCESS_VM_READ and never writes. Debug tool for test runs.
"""
import ctypes, ctypes.wintypes as wt, struct, sys

PROCESS_VM_READ = 0x10
PROCESS_QUERY_INFORMATION = 0x400
MEM_COMMIT = 0x1000
READABLE = {0x02, 0x04, 0x08, 0x20, 0x40, 0x80}  # RO, RW, WC, XR, XRW, XWC


class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_ulonglong), ('AllocationBase', ctypes.c_ulonglong),
                ('AllocationProtect', wt.DWORD), ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_ulonglong),
                ('State', wt.DWORD), ('Protect', wt.DWORD), ('Type', wt.DWORD)]


def main():
    args = sys.argv[1:]
    ctx = 8
    base = 0x100000000
    if '--context' in args:
        i = args.index('--context'); ctx = int(args[i + 1]); del args[i:i + 2]
    if '--base' in args:
        i = args.index('--base'); base = int(args[i + 1], 16); del args[i:i + 2]
    pid = int(args[0]); words = args[1:]
    k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    k32.OpenProcess.restype = wt.HANDLE
    k32.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(MBI), ctypes.c_size_t]
    k32.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t,
                                      ctypes.POINTER(ctypes.c_size_t)]
    h = k32.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pid)
    if not h:
        sys.exit('OpenProcess failed %d' % ctypes.get_last_error())
    fixed = [(i, struct.pack('>I', int(w, 16))) for i, w in enumerate(words) if w != '*']
    first_i, first_b = fixed[0]
    addr = base; end = base + 0x100000000
    hits = 0
    scanned = 0; skipped = {}
    mbi = MBI()
    while addr < end:
        if not k32.VirtualQueryEx(h, addr, ctypes.byref(mbi), ctypes.sizeof(mbi)):
            break
        size = mbi.RegionSize; rbase = mbi.BaseAddress
        if mbi.State == MEM_COMMIT and not ((mbi.Protect & 0xff) in READABLE and not (mbi.Protect & 0x100)):
            skipped[hex(mbi.Protect)] = skipped.get(hex(mbi.Protect), 0) + size
        if mbi.State == MEM_COMMIT and (mbi.Protect & 0xff) in READABLE and not (mbi.Protect & 0x100):
            off = 0
            while off < size:
                n = min(size - off, 64 << 20)
                buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
                if k32.ReadProcessMemory(h, rbase + off, buf, n, ctypes.byref(got)) and got.value:
                    data = buf.raw[:got.value]; scanned += got.value
                    p = data.find(first_b)
                    while p >= 0:
                        s = p - 4 * first_i
                        if s >= 0 and s % 4 == 0 and all(data[s + 4 * i:s + 4 * i + 4] == b for i, b in fixed):
                            g = rbase + off + s - base
                            lo = max(0, s - 4 * ctx); hi = min(len(data), s + 4 * (len(words) + ctx))
                            ws = ' '.join('%08x' % struct.unpack_from('>I', data, q)[0] for q in range(lo, hi - 3, 4))
                            print('hit guest %08X  [-%d words] %s' % (g, (s - lo) // 4, ws))
                            hits += 1
                            if hits > 200:
                                return
                        p = data.find(first_b, p + 1)
                off += n
        addr = rbase + size
    print('hits', hits, 'scanned MiB', scanned >> 20, 'skipped (protect: MiB)', {k: v >> 20 for k, v in skipped.items()})


main()
