// forza3 - testing: where the game's threads are while no frame comes (a stall the GPU only waits through,
// `no_commands_us` in the frame timing log).
//
// With forza3_debug_stall_ms > 0 a host thread watches the game's swaps (NoteSwap, from the swap interrupt
// hook in forza3_frame_pacing.cpp). Once no swap has come for that long it reads every guest thread's link
// register each millisecond: the return address of the last call the thread made, so the function it is in
// (or the caller of a leaf, or the import a kernel wait went through). When the frame comes, the most common
// addresses are logged per thread. Off by default; for test runs only.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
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

void SamplerThread(rex::Runtime* runtime) {
  using rex::system::XThread;
  std::vector<rex::system::object_ref<XThread>> threads;
  int64_t threads_listed_us = 0;
  int64_t stall_from_us = 0;  // the swap the stall followed (0 = no stall)
  std::map<std::pair<uint32_t, uint32_t>, int> samples;  // (thread id, lr) -> count
  std::map<uint32_t, int> per_thread;
  int rounds = 0;
  for (;;) {
    const int32_t limit_ms = REXCVAR_GET(forza3_debug_stall_ms);
    if (limit_ms <= 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      continue;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    const int64_t now = NowUs();
    const int64_t last_swap = g_last_swap_us.load();
    if (stall_from_us && last_swap != stall_from_us) {
      // The frame came: log the stall.
      REXLOG_INFO("[stall] {:.1f} ms without a frame, {} samples", (last_swap - stall_from_us) / 1000.0, rounds);
      for (const auto& [tid, count] : per_thread) {
        std::vector<std::pair<int, uint32_t>> top;
        for (const auto& [key, n] : samples) {
          if (key.first == tid) {
            top.emplace_back(n, key.second);
          }
        }
        std::sort(top.rbegin(), top.rend());
        std::string line;
        for (size_t i = 0; i < top.size() && i < 6; ++i) {
          line += fmt::format(" {:08X}x{}", top[i].second, top[i].first);
        }
        REXLOG_INFO("[stall]   thread {:08X}:{}", tid, line);
      }
      samples.clear();
      per_thread.clear();
      rounds = 0;
      stall_from_us = 0;
    }
    if (!last_swap || now - last_swap < int64_t(limit_ms) * 1000) {
      continue;
    }
    if (now - threads_listed_us > 500000) {
      threads = runtime->kernel_state()->object_table()->GetObjectsByType<XThread>();
      threads_listed_us = now;
    }
    stall_from_us = last_swap;
    ++rounds;
    for (const auto& t : threads) {
      if (!t || !t->is_guest_thread() || !t->thread_state() || !t->thread_state()->context()) {
        continue;
      }
      const uint32_t lr = uint32_t(t->thread_state()->context()->lr);
      ++samples[{t->thread_id(), lr}];
      ++per_thread[t->thread_id()];
    }
  }
}
}  // namespace

void NoteSwap() { g_last_swap_us = NowUs(); }

void StartStallSampler(rex::Runtime* runtime) {
  static bool started = false;
  if (started || !runtime) {
    return;
  }
  started = true;
  std::thread(SamplerThread, runtime).detach();
}
}  // namespace forza3
