#ifndef MP6_ANIM_NATIVE_H
#define MP6_ANIM_NATIVE_H

#include <stddef.h>
#include <stdint.h>

#include "game/animdata.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Parse a packed ANM from a verified game-heap allocation. */
ANIMDATA *mp6_anim_read(void *data);

/* Explicit-size seam for immutable packed arrays compiled into the game.
 * This is intentionally separate from mp6_anim_read: an unowned pointer
 * with no size is never parsed speculatively. */
ANIMDATA *mp6_anim_read_sized(void *data, size_t size);

/* Register an ANIMDATA graph that is already native (HuSprAnimMake). This
 * registration is mandatory: a later HuSprAnimRead(native) must never
 * reinterpret host pointers as packed big-endian offsets. */
void mp6_anim_register_native(ANIMDATA *anim);

/* Remove all cache identities for `anim` and return its distinct owned
 * packed backing allocation, if any. The caller frees that backing after
 * it has finished reading native bitmap metadata and before freeing anim. */
void *mp6_anim_unregister_for_free(ANIMDATA *anim);

/* Called by the central HuMemDirectFreeNum seam before a tagged bulk free.
 * It invalidates exactly the records whose key/value allocations carry the
 * reclaimed heap/tag; persistent static-array records remain registered. */
void mp6_anim_before_bulk_free(int heap, uint32_t tag);

/* Guard the ordinary direct-free seam as well. Proper sprite destruction
 * unregisters first; a match here means a caller is about to orphan either
 * the native graph or its packed backing allocation. */
void mp6_anim_before_direct_free(const void *ptr);

/* Query whether `ptr` is currently tracked as a native ANM graph or its
 * packed backing allocation. */
int mp6_anim_is_registered(const void *ptr);

/* Recover gracefully when an unpatched caller passes a registered ANM graph
 * or its packed backing allocation directly to HuMemDirectFree(). Unregisters
 * the ANM record, releases any ANIM_BMP_ALLOC pixel/palette allocations, and
 * returns the paired heap allocation (if any) in *outPaired so the caller can
 * free it alongside `ptr` instead of terminating the session. Returns 1 if
 * `ptr` matched a live ANM record, 0 otherwise. */
int mp6_anim_teardown_for_direct_free(void *ptr, void **outPaired);

/* Test/diagnostic census of live cache records. */
size_t mp6_anim_cache_live_count(void);

#ifdef __cplusplus
}
#endif

#endif /* MP6_ANIM_NATIVE_H */
