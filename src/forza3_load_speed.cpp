// forza3 - the game's own CPU work at load time, done natively (same results, less time).
//
// sub_82532AA0 is the C library's strstr (r3 = text, r4 = what to find; returns r3 at the first match, the
// text itself for an empty r4, else 0), a byte-at-a-time loop. sub_8280A210 calls it for each of the 59
// names in a table (0x82BFA858, 12 bytes each: name, two values) against one string, and the game calls that
// for every name it parses while loading. The frames it stalled most (stall1, forza3_debug_stall_ms: 714 ms
// at the end of the track's loading screen, 352 ms in the pre-race shots) had the game's main thread in it
// 72% / 61% of the time. Native strstr gives the same pointers.
//
// sub_822AD570 (r3 = an effect, r4 = a name; 3 calls from sub_82592670 for every material made at load)
// finds a parameter by name: two passes (r5 = 0, 1) over a packed list of NUL-terminated names (pass 0:
// count +272, names [+648], entries [+264]; pass 1: count +276, names [[+656]], entries [[+268]]) compared
// byte by byte; for the name at index i it walks the entries after the list's first (8-byte units; a unit
// whose word has its low two bits set heads an entry of u16 [+6] units, else it is one unit) past i entries,
// to n units, counts the plain units among the n - 1 after the first, and returns ((n << 17 | plain) << 1)
// | pass, or 0 if neither list has the name. With strstr native: stall2 had the main thread in it 43% of the
// 514 ms stall. Done natively the same way (same handles).
//
// sub_8280A210 itself (r3 = an object holding a string at +4: text at [+8] when its capacity [+28] is 16 or
// more, else inline at +8; r4, r5 = where the two values go): the first table name found in the text gives
// its two values and 1, else 0. Still 50 of 246 samples (stall3) with native strstr: native as a whole.
//
// forza3_native_lookups off = all three as the game's own loops.

#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_native_lookups, true, "Forza 3",
                    "The game's text search (strstr) and effect parameter lookup by name, used a lot while "
                    "loading, done natively: the same results in less time, so shorter stalls at the end of "
                    "loading (off = the game's own loops)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_82532AA0) {
  if (!REXCVAR_GET(forza3_native_lookups)) {
    __imp__sub_82532AA0(ctx, base);
    return;
  }
  const char* text = reinterpret_cast<const char*>(base + ctx.r3.u32);
  const char* find = reinterpret_cast<const char*>(base + ctx.r4.u32);
  if (!*find) {
    return;  // r3 unchanged
  }
  const char* found = std::strstr(text, find);
  ctx.r3.u64 = found ? uint32_t(found - reinterpret_cast<const char*>(base)) : 0;
}

namespace {
uint32_t Load32(const uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<const uint32_t*>(base + address));
}
uint16_t Load16(const uint8_t* base, uint32_t address) {
  return __builtin_bswap16(*reinterpret_cast<const uint16_t*>(base + address));
}
}  // namespace

REX_HOOK_RAW(sub_822AD570) {
  if (!REXCVAR_GET(forza3_native_lookups)) {
    __imp__sub_822AD570(ctx, base);
    return;
  }
  const uint32_t effect = ctx.r3.u32;
  const char* name = reinterpret_cast<const char*>(base + ctx.r4.u32);
  for (uint32_t pass = 0; pass < 2; ++pass) {
    const uint32_t count = Load32(base, effect + (pass ? 276 : 272));
    const uint32_t entries = pass ? Load32(base, Load32(base, effect + 268)) : Load32(base, effect + 264);
    uint32_t names = pass ? Load32(base, Load32(base, effect + 656)) : Load32(base, effect + 648);
    for (uint32_t i = 0; i < count; ++i) {
      const char* candidate = reinterpret_cast<const char*>(base + names);
      const size_t length = std::strlen(candidate);
      if (std::strcmp(candidate, name) != 0) {
        names += uint32_t(length) + 1;
        continue;
      }
      uint32_t unit = entries + 8;
      for (uint32_t skipped = 0; skipped < i; ++skipped) {
        unit += 8 * ((Load32(base, unit) & 3) ? uint32_t(Load16(base, unit + 6)) : 1u);
      }
      const uint32_t n = (unit - entries) >> 3;
      uint32_t plain = 0;
      for (uint32_t k = 1; k < n; ++k) {
        plain += (Load32(base, entries + 8 * k) & 3) == 0;
      }
      ctx.r3.u64 = uint32_t((((n << 17) & 0xFFFE0000u) | plain) << 1) | pass;
      return;
    }
  }
  ctx.r3.u64 = 0;
}

REX_HOOK_RAW(sub_8280A210) {
  if (!REXCVAR_GET(forza3_native_lookups)) {
    __imp__sub_8280A210(ctx, base);
    return;
  }
  constexpr uint32_t kTable = 0x82BFA858;
  constexpr uint32_t kEntries = 708 / 12;
  const uint32_t object = ctx.r3.u32;
  const uint32_t text_address = Load32(base, object + 28) >= 16 ? Load32(base, object + 8) : object + 8;
  const char* text = reinterpret_cast<const char*>(base + text_address);
  for (uint32_t i = 0; i < kEntries; ++i) {
    const uint32_t entry = kTable + 12 * i;
    const char* find = reinterpret_cast<const char*>(base + Load32(base, entry));
    if (*find && !std::strstr(text, find)) {
      continue;
    }
    *reinterpret_cast<uint32_t*>(base + ctx.r4.u32) = __builtin_bswap32(Load32(base, entry + 4));
    *reinterpret_cast<uint32_t*>(base + ctx.r5.u32) = __builtin_bswap32(Load32(base, entry + 8));
    ctx.r3.u64 = 1;
    return;
  }
  ctx.r3.u64 = 0;
}
