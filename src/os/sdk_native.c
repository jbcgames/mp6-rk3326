/*
 * Portable implementations for the handful of Dolphin SDK entry points
 * whose retail names explicitly select the Gekko paired-single variants.
 * The recovered sources implement those PS* names in PPC assembly; the
 * native port needs the same math under the original ABI-visible names.
 */
#include <math.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <game/gamework.h>
#include "mp6_gxarray_registry.h"

#ifdef MP6_HEADLESS_BUILD
#include "mp6_shim_log.h"
#endif

float __fabsf(float value)
{
    return fabsf(value);
}

/* Console preference storage used by the recovered Options overlay. Output
 * mixing remains owned by MSM; this setting must round-trip across overlays. */
static u32 nativeSoundMode = OS_SOUND_MODE_STEREO;

u32 OSGetSoundMode(void)
{
    return nativeSoundMode;
}

void OSSetSoundMode(u32 mode)
{
    if (mode == OS_SOUND_MODE_MONO || mode == OS_SOUND_MODE_STEREO)
        nativeSoundMode = mode;
}

/* MBBoardNoGet used to be defined here, out of line: on the e32fa5e pin the
 * accessor was an inline in include/REL/w01Dll_world01.h only, and src/board/
 * capsule.c -- which calls it -- does not include that REL header, so the
 * native monolith had to supply the equivalent itself.  The 9da5780 pin
 * (decomp 8d947f9, "Centralize the board number accessor") moved the inline
 * into include/game/board/main.h, which capsule.c, world01.c and s01.c all
 * include, so every caller now resolves it in its own translation unit and
 * this definition became unreachable.  Deleted rather than kept: an
 * out-of-line copy that nothing can call is one more thing to keep in sync
 * with GwSystem for no benefit. */

void PSMTXRotTrig(Mtx m, char axis, f32 sinA, f32 cosA)
{
    switch (axis) {
    case 'x':
    case 'X':
        m[0][0] = 1.0f; m[0][1] = 0.0f;  m[0][2] = 0.0f;   m[0][3] = 0.0f;
        m[1][0] = 0.0f; m[1][1] = cosA;  m[1][2] = -sinA;  m[1][3] = 0.0f;
        m[2][0] = 0.0f; m[2][1] = sinA;  m[2][2] = cosA;   m[2][3] = 0.0f;
        break;
    case 'y':
    case 'Y':
        m[0][0] = cosA;  m[0][1] = 0.0f; m[0][2] = sinA; m[0][3] = 0.0f;
        m[1][0] = 0.0f;  m[1][1] = 1.0f; m[1][2] = 0.0f; m[1][3] = 0.0f;
        m[2][0] = -sinA; m[2][1] = 0.0f; m[2][2] = cosA; m[2][3] = 0.0f;
        break;
    case 'z':
    case 'Z':
        m[0][0] = cosA; m[0][1] = -sinA; m[0][2] = 0.0f; m[0][3] = 0.0f;
        m[1][0] = sinA; m[1][1] = cosA;  m[1][2] = 0.0f; m[1][3] = 0.0f;
        m[2][0] = 0.0f; m[2][1] = 0.0f;  m[2][2] = 1.0f; m[2][3] = 0.0f;
        break;
    default:
        /* Match the SDK's release-build behavior: invalid axes do not
         * manufacture a matrix. Callers in MP6 pass only x/y/z. */
        break;
    }
}

void PSQUATMultiply(const Quaternion *p, const Quaternion *q, Quaternion *pq)
{
    Quaternion out;

    /* Use a temporary exactly like C_QUATMultiply so aliasing either input
     * with the destination remains valid. */
    out.w = (p->w * q->w) - (p->x * q->x) - (p->y * q->y) - (p->z * q->z);
    out.x = (p->w * q->x) + (p->x * q->w) + (p->y * q->z) - (p->z * q->y);
    out.y = (p->w * q->y) + (p->y * q->w) + (p->z * q->x) - (p->x * q->z);
    out.z = (p->w * q->z) + (p->z * q->w) + (p->x * q->y) - (p->y * q->x);
    *pq = out;
}

void PSQUATNormalize(const Quaternion *src, Quaternion *unit)
{
    /* Same threshold and zero result as C_QUATNormalize; src may alias unit. */
    f32 mag = (src->x * src->x) + (src->y * src->y) + (src->z * src->z) + (src->w * src->w);

    if (mag >= 0.00001f) {
        mag = 1.0f / sqrtf(mag);
        unit->x = src->x * mag;
        unit->y = src->y * mag;
        unit->z = src->z * mag;
        unit->w = src->w * mag;
    } else {
        unit->x = unit->y = unit->z = unit->w = 0.0f;
    }
}

void PSMTXQuat(Mtx m, const Quaternion *q)
{
    f32 s = 2.0f / ((q->w * q->w) + (q->x * q->x) +
                    (q->y * q->y) + (q->z * q->z));
    f32 xs = q->x * s;
    f32 ys = q->y * s;
    f32 zs = q->z * s;
    f32 wx = q->w * xs;
    f32 wy = q->w * ys;
    f32 wz = q->w * zs;
    f32 xx = q->x * xs;
    f32 xy = q->x * ys;
    f32 xz = q->x * zs;
    f32 yy = q->y * ys;
    f32 yz = q->y * zs;
    f32 zz = q->z * zs;

    m[0][0] = 1.0f - (yy + zz); m[0][1] = xy - wz;          m[0][2] = xz + wy;          m[0][3] = 0.0f;
    m[1][0] = xy + wz;          m[1][1] = 1.0f - (xx + zz); m[1][2] = yz - wx;          m[1][3] = 0.0f;
    m[2][0] = xz - wy;          m[2][1] = yz + wx;          m[2][2] = 1.0f - (xx + yy); m[2][3] = 0.0f;
}

#if defined(MP6_HEADLESS_BUILD) && !defined(MP6_HAS_AURORA_MTX)
/* These SDK vector operations are supplied by Aurora in graphical builds.
 * Keep the CPU-only backend's results real, including aliased destinations.
 * C_VECReflect follows src/dolphin/mtx/vec.c's normalization sequence. */
f32 PSVECSquareDistance(const Vec *a, const Vec *b)
{
    f32 x = a->x - b->x;
    f32 y = a->y - b->y;
    f32 z = a->z - b->z;
    return x * x + y * y + z * z;
}

static void sdk_normalize(const Vec *src, Vec *dst)
{
    f32 scale = 1.0f / sqrtf(src->x * src->x + src->y * src->y + src->z * src->z);
    Vec result = {src->x * scale, src->y * scale, src->z * scale};
    *dst = result;
}

void C_VECReflect(const Vec *src, const Vec *normal, Vec *dst)
{
    Vec a = {-src->x, -src->y, -src->z};
    Vec b;
    sdk_normalize(&a, &a);
    sdk_normalize(normal, &b);
    f32 dot = a.x * b.x + a.y * b.y + a.z * b.z;
    Vec result = {b.x * 2.0f * dot - a.x,
                  b.y * 2.0f * dot - a.y,
                  b.z * 2.0f * dot - a.z};
    sdk_normalize(&result, dst);
}

/* Aurora supplies these three real SDK/FIFO implementations in graphical
 * builds. The null backend has no FIFO, but still needs to consume and
 * report immediate attributes so headless execution can traverse draw code
 * without pretending the calls never happened. */
void C_QUATRotAxisRad(Quaternion *q, const Vec *axis, f32 rad)
{
    f32 len = sqrtf((axis->x * axis->x) + (axis->y * axis->y) +
                    (axis->z * axis->z));
    f32 half = rad * 0.5f;
    f32 scale = sinf(half) / len;

    q->x = axis->x * scale;
    q->y = axis->y * scale;
    q->z = axis->z * scale;
    q->w = cosf(half);
}
#endif

#if defined(MP6_HEADLESS_BUILD) && defined(MP6_HAS_AURORA_MTX)
/* Headless RK3326 links libaurora_mtx.a for real C_MTX* / C_VEC* / C_QUAT* math.
 * Forward the GameCube PS* ABI names to Aurora's C_* implementations, matching
 * src/gx/aurora_bridge.c so weak stubs in src/null/shims_generated.c are overridden. */
#undef PSMTXIdentity
#undef PSMTXCopy
#undef PSMTXConcat
#undef PSMTXInverse
#undef PSMTXInvXpose
#undef PSMTXReorder
#undef PSMTXTrans
#undef PSMTXTransApply
#undef PSMTXScale
#undef PSMTXRotRad
#undef PSMTXRotAxisRad
#undef PSMTXMultVec
#undef PSMTXMultVecArray
#undef PSMTXMultVecSR
#undef PSMTXMultVecArraySR
#undef PSMTXROMultVecArray
#undef PSVECAdd
#undef PSVECSubtract
#undef PSVECScale
#undef PSVECDotProduct
#undef PSVECCrossProduct

void PSMTXIdentity(Mtx m) { C_MTXIdentity(m); }
void PSMTXCopy(const Mtx src, Mtx dst) { C_MTXCopy(src, dst); }
void PSMTXConcat(const Mtx a, const Mtx b, Mtx ab) { C_MTXConcat(a, b, ab); }
u32 PSMTXInverse(const Mtx src, Mtx inv) { return C_MTXInverse(src, inv); }
u32 PSMTXInvXpose(const Mtx src, Mtx invX) { return C_MTXInvXpose(src, invX); }
void PSMTXReorder(const Mtx src, ROMtx dest) { C_MTXReorder(src, dest); }
void PSMTXTrans(Mtx m, f32 xT, f32 yT, f32 zT) { C_MTXTrans(m, xT, yT, zT); }
void PSMTXTransApply(const Mtx src, Mtx dst, f32 xT, f32 yT, f32 zT) {
    C_MTXTransApply(src, dst, xT, yT, zT);
}
void PSMTXScale(Mtx m, f32 xS, f32 yS, f32 zS) { C_MTXScale(m, xS, yS, zS); }
void PSMTXRotRad(Mtx m, char axis, f32 rad) { C_MTXRotRad(m, axis, rad); }
void PSMTXRotAxisRad(Mtx m, const Vec *axis, f32 rad) { C_MTXRotAxisRad(m, axis, rad); }
void PSMTXMultVec(const Mtx m, const Vec *src, Vec *dst) { C_MTXMultVec(m, src, dst); }
void PSMTXMultVecArray(const Mtx m, const Vec *srcBase, Vec *dstBase, u32 count) {
    C_MTXMultVecArray(m, srcBase, dstBase, count);
}
void PSMTXMultVecSR(const Mtx m, const Vec *src, Vec *dst) { C_MTXMultVecSR(m, src, dst); }
void PSMTXMultVecArraySR(const Mtx m, const Vec *srcBase, Vec *dstBase, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        C_MTXMultVecSR(m, &srcBase[i], &dstBase[i]);
    }
}
void PSMTXROMultVecArray(const ROMtx m, const Vec *srcBase, Vec *dstBase, u32 count) {
    C_MTXROMultVecArray(m, srcBase, dstBase, count);
}
void PSVECAdd(const Vec *a, const Vec *b, Vec *ab) { C_VECAdd(a, b, ab); }
void PSVECSubtract(const Vec *a, const Vec *b, Vec *a_b) { C_VECSubtract(a, b, a_b); }
void PSVECScale(const Vec *src, Vec *dst, f32 scale) { C_VECScale(src, dst, scale); }
f32 PSVECDotProduct(const Vec *a, const Vec *b) { return C_VECDotProduct(a, b); }
void PSVECCrossProduct(const Vec *a, const Vec *b, Vec *axb) { C_VECCrossProduct(a, b, axb); }
#endif

#ifdef MP6_HEADLESS_BUILD
void GXNormal3f32(f32 x, f32 y, f32 z)
{
    (void)x; (void)y; (void)z;
    mp6_shim_log("GX", "GXNormal3f32 (headless attribute sink)");
}

void GXColor1u32(u32 color)
{
    (void)color;
    mp6_shim_log("GX", "GXColor1u32 (headless attribute sink)");
}
#endif

#ifndef MP6_HEADLESS_BUILD
/* aurora/aurora.h; game files do not see Aurora's headers. */
void aurora_texture_sources_written(const void *begin, const void *end);

/* There is no CPU data cache to write back, but a flush is how the game says
 * it wrote memory the GPU will read: a texture drawn into in place (Mowtown's
 * mowed lawn) is converted again from the new bytes at its next draw. */
void DCFlushRange(void *addr, u32 nBytes)
{
    mp6_gxarray_mark_mutable(addr, nBytes);
    aurora_texture_sources_written(addr, (const char *)addr + nBytes);
}

void DCFlushRangeNoSync(void *addr, u32 nBytes)
{
    mp6_gxarray_mark_mutable(addr, nBytes);
    aurora_texture_sources_written(addr, (const char *)addr + nBytes);
}

void DCStoreRange(void *addr, u32 nBytes)
{
    mp6_gxarray_mark_mutable(addr, nBytes);
    aurora_texture_sources_written(addr, (const char *)addr + nBytes);
}

void DCStoreRangeNoSync(void *addr, u32 nBytes)
{
    mp6_gxarray_mark_mutable(addr, nBytes);
    aurora_texture_sources_written(addr, (const char *)addr + nBytes);
}
#endif
