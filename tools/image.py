"""Layout of the decrypted Forza Motorsport 3 image (Ultimate Collection USA, default.xex SHA-1 A0B5A258...),
from `rexgluerd dump-xex` + tools/sections.py, 2026-12-15. Shared by the disassembly and scanner tools."""
BASE = 0x82000000
BIN = 'work/xexdump/default_82000000_00D60000.bin'
PDATA, PDATA_COUNT = 0x8219A400, (0x821D9700 - 0x8219A400) // 8
# Executable sections: .text 821E0000-82B67BCC, _TEXT, .embsec_, PAGELK, BINK (to 82B7E128).
CODE_LO, CODE_HI = 0x821E0000, 0x82B7E128
