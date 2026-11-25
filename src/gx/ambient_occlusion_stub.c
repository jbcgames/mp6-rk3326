/* MP6 native port -- RK3326 OpenGL ES 3.0 no-op stub for XeGTAO
 * (replaces src/gx/ambient_occlusion.cpp when MP6_NO_AO is enabled).
 * Only defines the symbols owned by ambient_occlusion.cpp; game-side
 * boundary helpers in src/hsf/mp6_ambient_occlusion.c stay separate. */
#include "mp6_ambient_occlusion.h"

#include <stddef.h>
#include <stdio.h>

void mp6_ao_register_pipeline_type(void)
{
}

void mp6_ao_begin_frame(void)
{
}

void mp6_ao_camera_begin(int camera)
{
    mp6_ao_camera_snapshot_reset(camera);
}

void mp6_ao_camera_consume(int camera)
{
    (void)camera;
}

void mp6_ao_camera_exclude(int camera)
{
    mp6_ao_camera_snapshot_reset(camera);
}

void mp6_ao_depth_cleared(int camera)
{
    (void)camera;
}

int mp6_ao_camera_has_depth(int camera)
{
    (void)camera;
    return 0;
}

int mp6_ao_foliage_begin(int camera)
{
    (void)camera;
    return 0;
}

int mp6_ao_foliage_uses_msaa_seed(void)
{
    return 0;
}

int mp6_ao_foliage_target_size(unsigned *width, unsigned *height)
{
    if (width) *width = 0;
    if (height) *height = 0;
    return 0;
}

void mp6_ao_foliage_end(int camera)
{
    (void)camera;
}

void mp6_ao_capture_decals(int camera, int after)
{
    (void)camera;
    (void)after;
}

void mp6_ao_apply(const Mp6AoView *view)
{
    (void)view;
}

int mp6_ao_replay_reuses_tick(void)
{
    return 0;
}

void mp6_ao_apply_retained(const Mp6AoView *view)
{
    (void)view;
}

void mp6_ao_ab_stats(char *out, size_t size)
{
    if (out && size > 0) snprintf(out, size, "ao_disabled");
}

void mp6_ao_window_stats(char *out, size_t size)
{
    if (out && size > 0) snprintf(out, size, "ao=off");
}

void mp6_ao_shutdown(void)
{
}
