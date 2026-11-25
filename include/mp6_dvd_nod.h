#ifndef MP6_DVD_NOD_H
#define MP6_DVD_NOD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Probes for a GameCube disc image (.rvz/.iso/.gcm via MP6_DISC or beside the
 * executable) and initializes the partition reader. Safe to call repeatedly.
 * Returns 1 if an image is open and ready, 0 if no disc image was found or open
 * failed (caller falls back to extracted GP6E01/ directory). */
int mp6_dvd_nod_init(void);

/* Returns 1 once nod has an open GP6E01 partition handle. */
int mp6_dvd_nod_is_active(void);

/* Copies the raw fst.bin bytes from the open partition into a malloc'd buffer
 * (*outSize bytes). Returns NULL if nod is inactive or allocation fails. */
uint8_t *mp6_dvd_nod_get_fst(size_t *outSize);

/* Copies the raw main.dol bytes from the open partition into a malloc'd buffer
 * (*outSize bytes). Returns NULL if nod is inactive or allocation fails. */
uint8_t *mp6_dvd_nod_get_dol(size_t *outSize);

/* Positional read of `len` bytes at `offset` within FST entry `entrynum` inside
 * the open partition. Thread-safe across callers via internal handle pool.
 * Returns bytes read (short only at EOF), or -1 on error. */
int64_t mp6_dvd_nod_read_file_at(int32_t entrynum, void *dst, size_t len, uint64_t offset);

/* Reads an entire file by disc-relative path (e.g. "dll/bootDll.rel") into a
 * newly malloc'd buffer. Returns NULL on error or if nod is inactive. */
uint8_t *mp6_dvd_nod_read_path(const char *path, size_t *outSize);

#ifdef __cplusplus
}
#endif

#endif /* MP6_DVD_NOD_H */
