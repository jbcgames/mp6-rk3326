#ifndef AURORA_GFX_H
#define AURORA_GFX_H

#ifdef __cplusplus
#include <cstdint>

extern "C" {
#else
#include "stdint.h"
#endif

#if !defined(NDEBUG) && !defined(AURORA_GFX_DEBUG_GROUPS)
#define AURORA_GFX_DEBUG_GROUPS
#endif

void push_debug_group(const char* label);
void pop_debug_group();

typedef struct {
  uint32_t queuedPipelines;
  uint32_t createdPipelines;
  uint32_t drawCallCount;
  uint32_t mergedDrawCallCount;
  uint32_t lastVertSize;
  uint32_t lastUniformSize;
  uint32_t lastIndexSize;
  uint32_t lastStorageSize;
  uint32_t lastTextureUploadSize;
} AuroraStats;

const AuroraStats* aurora_get_stats();
float aurora_get_fps();

void aurora_enable_vsync(bool enabled);
void aurora_reset_geom_cache(void);

typedef struct {
  uint32_t stalls;
  double stallMs;
  double stallMaxMs;
  uint32_t built;
  double buildMs;
  uint32_t prewarmed;
  uint32_t uberDraws;
  uint32_t queued;
  uint32_t resident;
  uint32_t skippedDraws;
} AuroraPipelineStats;
void aurora_pipeline_stats_take(AuroraPipelineStats* out);
void aurora_set_pipeline_scene(uint32_t scene);
int aurora_pipeline_seed_ok(void);
const char* aurora_pipeline_seed_status(void);
void aurora_gx_set_uber_mode(int mode);
int aurora_pipeline_warmup_needed(void);
void aurora_pipeline_warmup_begin(void);
int aurora_pipeline_warmup_poll(uint32_t* done, uint32_t* total);
void aurora_pipeline_warmup_draw(uint32_t done, uint32_t total);

#ifdef __cplusplus
}
#endif

#endif
