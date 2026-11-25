#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include "window.hpp"

#ifdef AURORA_ENABLE_GX
#include "gfx/pipeline_cache.hpp"
#include "gx/gx.hpp"
#include "gx/fifo.hpp"
#include "gx/command_processor.hpp"
#include "dolphin/gx/__gx.h"
#endif

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

namespace aurora {
extern const char* g_mp6BeginFrameFailReason;
extern std::atomic<uint64_t> g_mp6EndFrameSeq;
extern std::atomic<bool> g_mp6HideNextFrame;
extern std::atomic<bool> g_mp6FrameHidden;
} // namespace aurora

namespace {
struct MemRange {
  const void* lo;
  const void* hi;
  bool released;
};
std::mutex g_memInvalMutex;
std::vector<MemRange> g_memInvalQueue;
} // namespace

namespace aurora {
void mp6_drain_pending_memory_invalidations() noexcept {
#ifdef AURORA_ENABLE_GX
  std::vector<MemRange> pending;
  {
    std::lock_guard lock(g_memInvalMutex);
    if (g_memInvalQueue.empty()) {
      return;
    }
    pending.swap(g_memInvalQueue);
  }
  std::vector<std::pair<uintptr_t, uintptr_t>> allRanges;
  std::vector<std::pair<uintptr_t, uintptr_t>> releasedRanges;
  allRanges.reserve(pending.size());
  for (const auto& r : pending) {
    const uintptr_t lo = reinterpret_cast<uintptr_t>(r.lo);
    const uintptr_t hi = reinterpret_cast<uintptr_t>(r.hi);
    if (hi <= lo) {
      continue;
    }
    allRanges.emplace_back(lo, hi);
    if (r.released) {
      releasedRanges.emplace_back(lo, hi);
    }
  }
  auto sortAndMerge = [](std::vector<std::pair<uintptr_t, uintptr_t>>& v) {
    if (v.empty()) {
      return;
    }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
      return a.first < b.first || (a.first == b.first && a.second < b.second);
    });
    size_t write = 0;
    for (size_t i = 1; i < v.size(); ++i) {
      if (v[i].first <= v[write].second) {
        if (v[i].second > v[write].second) {
          v[write].second = v[i].second;
        }
      } else {
        v[++write] = v[i];
      }
    }
    v.resize(write + 1);
  };
  sortAndMerge(allRanges);
  if (!allRanges.empty()) {
    aurora::gx::forget_memory_ranges(allRanges.data(), allRanges.size());
  }
  if (!releasedRanges.empty()) {
    sortAndMerge(releasedRanges);
    aurora::gx::fifo::invalidate_dl_memory_ranges(releasedRanges.data(), releasedRanges.size());
    __gx_dl_forget_memory_ranges(releasedRanges.data(), releasedRanges.size());
  }
#endif
}
} // namespace aurora

extern "C" {

const char* aurora_begin_frame_fail_reason(void) {
  return aurora::g_mp6BeginFrameFailReason ? aurora::g_mp6BeginFrameFailReason : "unknown";
}

bool aurora_try_begin_frame(void) {
  return aurora_begin_frame();
}

int aurora_wait_replay_ready(uint64_t maxWaitNs) {
  (void)maxWaitNs;
  return 1;
}

void aurora_gpu_stats_set_enabled(bool enabled) {
  (void)enabled;
}

void aurora_gpu_stats_read(AuroraGpuStats* out) {
  if (out) {
    std::memset(out, 0, sizeof(*out));
  }
}

void aurora_set_render_scale(float scale) {
  if (scale < 0.25f) scale = 0.25f;
  if (scale > 1.0f) scale = 1.0f;
  aurora::window::set_frame_buffer_scale(scale);
}

void aurora_hide_next_frame(void) {
  aurora::g_mp6HideNextFrame.store(true, std::memory_order_release);
}

int aurora_frame_hidden(void) {
  return aurora::g_mp6FrameHidden.load(std::memory_order_acquire) ? 1 : 0;
}

uint64_t aurora_end_frame_seq(void) {
  return aurora::g_mp6EndFrameSeq.load(std::memory_order_acquire);
}

int aurora_present_log_drain(uint64_t* seqs, int64_t* presentNs, int max) {
  (void)seqs;
  (void)presentNs;
  (void)max;
  return 0;
}

void aurora_set_post_aa(AuroraPostAA mode) {
  (void)mode;
}

void aurora_texture_sources_released(const void* begin, const void* end) {
  if (begin == nullptr || end <= begin) {
    return;
  }
  std::lock_guard lock(g_memInvalMutex);
  g_memInvalQueue.push_back(MemRange{begin, end, true});
}

void aurora_texture_sources_written(const void* begin, const void* end) {
  if (begin == nullptr || end <= begin) {
    return;
  }
  std::lock_guard lock(g_memInvalMutex);
  g_memInvalQueue.push_back(MemRange{begin, end, false});
}

void aurora_pipeline_stats_take(AuroraPipelineStats* out) {
  if (out) {
    std::memset(out, 0, sizeof(*out));
  }
}

void aurora_set_pipeline_scene(uint32_t scene) {
  (void)scene;
}

int aurora_pipeline_seed_ok(void) {
  return 1;
}

const char* aurora_pipeline_seed_status(void) {
  return "gles-binary-cache";
}

void aurora_gx_set_uber_mode(int mode) {
  (void)mode;
}

int aurora_pipeline_warmup_needed(void) {
  return 0;
}

void aurora_pipeline_warmup_begin(void) {}

int aurora_pipeline_warmup_poll(uint32_t* done, uint32_t* total) {
  if (done) *done = 0;
  if (total) *total = 0;
  return 0;
}

void aurora_pipeline_warmup_draw(uint32_t done, uint32_t total) {
  (void)done;
  (void)total;
}

void aurora_gx_set_drain_capture(void (*fn)(const void* data, uint32_t size, void* user), void* user) {
  (void)fn;
  (void)user;
}

void aurora_gx_submit_raw(const void* data, uint32_t size) {
  (void)data;
  (void)size;
}

void aurora_gx_export_vtx_layout(uint8_t* vtxDescOut, uint8_t* vatCntOut, uint8_t* vatTypeOut) {
  if (vtxDescOut) std::memset(vtxDescOut, 0, 21);
  if (vatCntOut) std::memset(vatCntOut, 0, 8 * 21);
  if (vatTypeOut) std::memset(vatTypeOut, 0, 8 * 21);
}

unsigned int aurora_gx_debug_capture_present_frame(void* out, unsigned int outCapacity,
                                                   unsigned int* widthOut, unsigned int* heightOut) {
  (void)out;
  (void)outCapacity;
  if (widthOut) *widthOut = 0;
  if (heightOut) *heightOut = 0;
  return 0;
}

int aurora_gx_debug_dump_copy_png(const void* dest, const char* path) {
  (void)dest;
  (void)path;
  return 0;
}

void* aurora_render_worker_thread_handle(void) {
  return nullptr;
}

int aurora_render_worker_tid(void) {
  return 0;
}

} // extern "C"
