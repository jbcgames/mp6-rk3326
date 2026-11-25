#include "mp6_rel_section_reset.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mp6_rel_section_reset(Mp6SectionResetDesc *desc)
{
    size_t data_len;
    size_t bss_len;

    if (desc == NULL) {
        return;
    }

    data_len = (desc->data_end > desc->data_start)
                   ? (size_t)(desc->data_end - desc->data_start)
                   : 0;
    bss_len = (desc->bss_end > desc->bss_start)
                  ? (size_t)(desc->bss_end - desc->bss_start)
                  : 0;
    size_t total_len = data_len + bss_len;

    if (!desc->initialized) {
        if (total_len > 0) {
            desc->snapshot = (unsigned char *)malloc(total_len);
            if (desc->snapshot == NULL) {
                fprintf(stderr, "[FATAL] mp6_rel_section_reset: out of memory snapshotting %zu bytes\n", total_len);
                abort();
            }
            if (data_len > 0) {
                memcpy(desc->snapshot, desc->data_start, data_len);
            }
            if (bss_len > 0) {
                memcpy(desc->snapshot + data_len, desc->bss_start, bss_len);
            }
        }
        desc->initialized = 1;
        /* Preserve post-.init_array data + bss (e.g. C++ global Node sentinels). */
        return;
    }

    if (desc->snapshot != NULL) {
        if (data_len > 0) {
            memcpy(desc->data_start, desc->snapshot, data_len);
        }
        if (bss_len > 0) {
            memcpy(desc->bss_start, desc->snapshot + data_len, bss_len);
        }
    }
}

void PSMTXScaleApply(const float src[3][4], float dst[3][4], float xS, float yS, float zS)
{
    for (int col = 0; col < 4; ++col) {
        dst[0][col] = src[0][col] * xS;
        dst[1][col] = src[1][col] * yS;
        dst[2][col] = src[2][col] * zS;
    }
}

void PSMTXTranspose(const float src[3][4], float dst[3][4])
{
    float tmp[3][4];
    for (int r = 0; r < 3; ++r) {
        tmp[r][0] = src[0][r];
        tmp[r][1] = src[1][r];
        tmp[r][2] = src[2][r];
        tmp[r][3] = 0.0f;
    }
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) {
            dst[r][c] = tmp[r][c];
        }
    }
}

void OSInitSemaphore(void *sem, int count)
{
    (void)sem;
    (void)count;
}

void __msl_assertion_failed(const char *expression, const char *file, int line)
{
    fprintf(stderr, "[MP6-ASSERT] %s:%d: assertion failed: %s\n",
            file ? file : "?", line, expression ? expression : "?");
    fflush(stderr);
    abort();
}

#ifdef MP6_HEADLESS_BUILD
void GXSetDstAlpha(unsigned char enabled, unsigned char value)
{
    (void)enabled;
    (void)value;
}

void GXSetZTexture(int op, int fmt, unsigned int bias)
{
    (void)op;
    (void)fmt;
    (void)bias;
}

void GXDrawSphere(unsigned char numMajor, unsigned char numMinor)
{
    (void)numMajor;
    (void)numMinor;
}

void GXDrawCylinder(unsigned char numEdges)
{
    (void)numEdges;
}

#ifndef MP6_HAS_AURORA_MTX
void C_QUATMtx(void *r, const float m[3][4])
{
    float *q = (float *)r;
    (void)m;
    q[0] = 0.0f;
    q[1] = 0.0f;
    q[2] = 0.0f;
    q[3] = 1.0f;
}

void C_QUATSlerp(const void *p, const void *q, void *r, float t)
{
    const float *a = (const float *)p;
    float *out = (float *)r;
    (void)q;
    (void)t;
    out[0] = a[0];
    out[1] = a[1];
    out[2] = a[2];
    out[3] = a[3];
}
#endif
#endif

