// forza3 - testing: where the game's threads are while no frame comes (a stall the GPU only waits through,
// `no_commands_us` in the frame timing log).
//
// With forza3_debug_stall_ms > 0 a host thread reads every guest thread's link register each millisecond (the
// return address of the last call the thread made, so the function it is in, or the caller of a leaf, or the
// import a kernel wait went through) into a ring of the last 400 ms, and watches the game's swaps (NoteSwap,
// from the swap interrupt hook in forza3_frame_pacing.cpp). A frame longer than the limit is logged whole, per
// thread, the most common addresses first, then the frame before it to compare. Off by default; tests only.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/xthread.h>

#include "forza3_stall_sampler.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

REXCVAR_DEFINE_INT32(forza3_debug_stall_ms, 0, "Forza 3/Debug",
                     "Testing: when no frame has been swapped for this many ms, sample each game thread's "
                     "last call every ms and log the most common ones when the frame comes (0 = off)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace forza3 {
namespace {
std::atomic<int64_t> g_last_swap_us{0};

int64_t NowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

struct Sample {
  int64_t t_us;
  uint32_t tid, lr;
};

// Logs the samples of one frame [from, to) per thread, the most common return addresses first.
void LogFrame(const std::deque<Sample>& ring, int64_t from, int64_t to, const char* what) {
  std::map<std::pair<uint32_t, uint32_t>, int> samples;
  std::map<uint32_t, int> per_thread;
  int rounds = 0;
  int64_t last_t = -1;
  for (const Sample& s : ring) {
    if (s.t_us < from || s.t_us >= to) continue;
    if (s.t_us != last_t) ++rounds, last_t = s.t_us;
    ++samples[{s.tid, s.lr}];
    ++per_thread[s.tid];
  }
  REXLOG_INFO("[stall] {:.1f} ms without a frame, {} samples{}", (to - from) / 1000.0, rounds, what);
  for (const auto& [tid, count] : per_thread) {
    std::vector<std::pair<int, uint32_t>> top;
    for (const auto& [key, n] : samples) {
      if (key.first == tid) top.emplace_back(n, key.second);
    }
    std::sort(top.rbegin(), top.rend());
    std::string line;
    for (size_t k = 0; k < top.size() && k < 10; ++k) line += fmt::format(" {:08X}x{}", top[k].second, top[k].first);
    REXLOG_INFO("[stall]   thread {:08X}:{}", tid, line);
  }
}

// Every ms, every guest thread's link register into a ring of the last 400 ms. When a frame took longer than
// the limit, the whole frame is logged, then the frame before it ("before") to compare with.
#ifdef _WIN32  // the sampler reads thread priorities, process memory and times through Windows calls
void SamplerThread(rex::Runtime* runtime) {
  using rex::system::XThread;
  std::vector<rex::system::object_ref<XThread>> threads;
  int64_t threads_listed_us = 0;
  std::deque<Sample> ring;
  int64_t seen_swap = 0, prev_swap = 0;
  // This thread runs time-critical: a gap between its wakeups is the process (or the PC) not running it.
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  int64_t last_wake = 0;
  DWORD last_faults = 0;
  uint64_t last_idle = 0, last_total = 0;
  auto faults = [] {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
    return pmc.PageFaultCount;
  };
  auto cpu = [](uint64_t* idle, uint64_t* total) {
    FILETIME i, k, u;
    GetSystemTimes(&i, &k, &u);
    auto v = [](FILETIME f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    *idle = v(i);
    *total = v(k) + v(u);  // kernel time includes idle
  };
  for (;;) {
    const int32_t limit_ms = REXCVAR_GET(forza3_debug_stall_ms);
    if (limit_ms <= 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      continue;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    const int64_t now = NowUs();
    {
      const DWORD f = faults();
      uint64_t idle, total;
      cpu(&idle, &total);
      if (last_wake && now - last_wake > 8000) {
        const double busy = total > last_total ? 100.0 * (1.0 - double(idle - last_idle) / double(total - last_total)) : 0;
        REXLOG_INFO("[stall] sampler gap {:.1f} ms: page faults {}, PC busy {:.0f} %", (now - last_wake) / 1000.0,
                    f - last_faults, busy);
      }
      last_wake = now;
      last_faults = f;
      last_idle = idle;
      last_total = total;
    }
    if (now - threads_listed_us > 500000) {
      threads = runtime->kernel_state()->object_table()->GetObjectsByType<XThread>();
      threads_listed_us = now;
    }
    for (const auto& t : threads) {
      if (!t || !t->is_guest_thread() || !t->thread_state() || !t->thread_state()->context()) continue;
      ring.push_back({now, t->thread_id(), uint32_t(t->thread_state()->context()->lr)});
    }
    while (!ring.empty() && ring.front().t_us < now - 400000) ring.pop_front();
    const int64_t last_swap = g_last_swap_us.load();
    if (last_swap != seen_swap) {
      if (seen_swap && last_swap - seen_swap >= int64_t(limit_ms) * 1000) {
        LogFrame(ring, seen_swap, last_swap, "");
        if (prev_swap) LogFrame(ring, prev_swap, seen_swap, " (before)");
      }
      prev_swap = seen_swap;
      seen_swap = last_swap;
    }
  }
}
#endif  // _WIN32
}  // namespace

void NoteSwap() { g_last_swap_us = NowUs(); }

void StartStallSampler(rex::Runtime* runtime) {
  static bool started = false;
  if (started || !runtime) {
    return;
  }
  started = true;
#ifdef _WIN32
  std::thread(SamplerThread, runtime).detach();
#endif
}
}  // namespace forza3

#ifndef _WIN32
#include <sys/prctl.h>
#include <cstdlib>
namespace {
// Profiling aid for the native Linux build (as FIFA Street 3's FS3_ALLOW_PTRACE): with FORZA3_ALLOW_PTRACE=1
// any process of the same user may attach (SteamOS has kernel.yama.ptrace_scope = 1, which otherwise allows
// only an ancestor, and perf is off for users), so tools/deck/stacksample.sh (eu-stack) can sample a running
// game. Off unless the variable is set.
struct AllowPtraceIfRequested {
  AllowPtraceIfRequested() {
    const char* value = std::getenv("FORZA3_ALLOW_PTRACE");
    if (value && value[0] == '1') prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
  }
} allow_ptrace_if_requested;
}  // namespace
#endif
