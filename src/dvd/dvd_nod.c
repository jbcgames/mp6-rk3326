/* MP6 native port -- Direct GameCube disc image (.rvz/.iso/.gcm) streaming via nod.
 *
 * Keeps zero disc bytes in git or compiled binaries: at runtime locates
 * MP6_DISC (or <base>/game.{rvz,iso,gcm}, or ./game.{rvz,iso,gcm}), opens it
 * via nod, verifies GP6E01, caches borrowed fst.bin / main.dol slices, and
 * serves thread-safe positional reads across an LRU pool of open NodHandles.
 */
#include "mp6_dvd_nod.h"
#include "host.h"
#include "mp6_path.h"
#include "be.h"
#include "nod.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define MP6_STRCASECMP _stricmp
#else
#include <strings.h>
#define MP6_STRCASECMP strcasecmp
#endif

/* Savestate carve-out: keep AFTER all headers. */
#include "mp6_host_section.h"

extern const char *mp6_linux_host_base_dir(void);

#define MP6_NOD_POOL_CAP 32

typedef struct {
    int32_t entry;
    NodHandle *handle;
    uint64_t pos;
    uint32_t lastUse;
    int inFlight;
} Mp6NodPoolSlot;

static int g_nodInitDone;
static int g_nodActive;
static NodHandle *g_nodDisc;
static NodHandle *g_nodPart;
static uint8_t *g_nodFst;
static size_t g_nodFstSize;
static uint8_t *g_nodDol;
static size_t g_nodDolSize;
static char g_nodDiscPath[1200];

static Mp6Mutex g_nodLock;
static int g_nodLockInit;
static Mp6NodPoolSlot g_nodPool[MP6_NOD_POOL_CAP];
static uint32_t g_nodClock;

static void mp6_nod_ensure_lock(void)
{
    if (!g_nodLockInit) {
        mp6_host_mutex_init(&g_nodLock);
        g_nodLockInit = 1;
    }
}

static int mp6_nod_file_readable(const char *path)
{
    FILE *f;
    if (!path || !path[0]) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int mp6_nod_find_disc_path(char *out, size_t n)
{
    static const char *const kNames[] = { "game.rvz", "game.iso", "game.gcm" };
    const char *env = getenv("MP6_DISC");
    const char *base = mp6_linux_host_base_dir();
    size_t i;

    if (env && env[0]) {
        if (mp6_nod_file_readable(env) && mp6_path_copy_checked(out, n, env) == 0) {
            return 1;
        }
        fprintf(stderr, "[WARN] dvd_nod: MP6_DISC=\"%s\" could not be opened\n", env);
    }

    if (base && base[0]) {
        for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
            if (mp6_path_join_checked(out, n, base, kNames[i]) == 0 &&
                mp6_nod_file_readable(out)) {
                return 1;
            }
        }
    }

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (mp6_path_copy_checked(out, n, kNames[i]) == 0 &&
            mp6_nod_file_readable(out)) {
            return 1;
        }
    }
    return 0;
}

static uint32_t mp6_nod_fst_find_entry(const uint8_t *fst, size_t fstSize, const char *path)
{
    uint32_t maxEntries, dirIdx = 0;
    const char *strings;
    const char *p = path;

    if (!fst || fstSize < 12 || !path) return UINT32_MAX;
    maxEntries = be32(fst + 8);
    if (maxEntries == 0 || (size_t)maxEntries * 12u > fstSize) return UINT32_MAX;
    strings = (const char *)(fst + (size_t)maxEntries * 12u);

    for (;;) {
        const char *seg;
        size_t segLen = 0;
        int wantDir;
        uint32_t i, end, found = UINT32_MAX;

        while (*p == '/') p++;
        if (*p == '\0') return dirIdx;
        seg = p;
        while (seg[segLen] != '\0' && seg[segLen] != '/') segLen++;
        wantDir = (seg[segLen] == '/');

        end = be32(fst + (size_t)dirIdx * 12u + 8);
        if (end > maxEntries) return UINT32_MAX;
        for (i = dirIdx + 1; i < end;) {
            uint32_t word0 = be32(fst + (size_t)i * 12u);
            int isDir = (word0 & 0xFF000000u) != 0;
            uint32_t strOff = word0 & 0x00FFFFFFu;
            uint32_t nextIdx = isDir ? be32(fst + (size_t)i * 12u + 8) : (i + 1u);
            if ((size_t)maxEntries * 12u + strOff < fstSize) {
                const char *name = strings + strOff;
                if (!(isDir == 0 && wantDir != 0) &&
                    strlen(name) == segLen &&
                    strncasecmp(name, seg, segLen) == 0) {
                    found = i;
                    break;
                }
            }
            i = nextIdx;
        }
        if (found == UINT32_MAX) return UINT32_MAX;
        if (!wantDir) return found;
        dirIdx = found;
        p = seg + segLen + 1;
    }
}

int mp6_dvd_nod_init(void)
{
    NodDiscOptions discOpts;
    NodPartitionOptions partOpts;
    NodDiscHeader hdr;
    NodPartitionMeta meta;
    NodResult res;

    if (g_nodInitDone) return g_nodActive;
    g_nodInitDone = 1;
    mp6_nod_ensure_lock();

    if (!mp6_nod_find_disc_path(g_nodDiscPath, sizeof(g_nodDiscPath))) {
        return 0;
    }

    memset(&discOpts, 0, sizeof(discOpts));
    discOpts.preloader_threads = 1;
    res = nod_disc_open(g_nodDiscPath, &discOpts, &g_nodDisc);
    if (res != NOD_RESULT_OK || g_nodDisc == NULL) {
        fprintf(stderr, "[WARN] dvd_nod: nod_disc_open(\"%s\") failed (%d): %s\n",
                g_nodDiscPath, (int)res, nod_error_message() ? nod_error_message() : "unknown");
        return 0;
    }

    memset(&hdr, 0, sizeof(hdr));
    if (nod_disc_header(g_nodDisc, &hdr) != NOD_RESULT_OK ||
        memcmp(hdr.game_id, "GP6E01", 6) != 0) {
        fprintf(stderr, "[WARN] dvd_nod: \"%s\" is not GP6E01 (got \"%.6s\")\n",
                g_nodDiscPath, hdr.game_id);
        nod_free(g_nodDisc);
        g_nodDisc = NULL;
        return 0;
    }

    memset(&partOpts, 0, sizeof(partOpts));
    res = nod_disc_open_partition(g_nodDisc, 0, &partOpts, &g_nodPart);
    if (res != NOD_RESULT_OK || g_nodPart == NULL) {
        fprintf(stderr, "[WARN] dvd_nod: nod_disc_open_partition failed (%d): %s\n",
                (int)res, nod_error_message() ? nod_error_message() : "unknown");
        nod_free(g_nodDisc);
        g_nodDisc = NULL;
        return 0;
    }

    memset(&meta, 0, sizeof(meta));
    res = nod_partition_meta(g_nodPart, &meta);
    if (res != NOD_RESULT_OK || meta.raw_fst.data == NULL || meta.raw_fst.size < 12) {
        fprintf(stderr, "[WARN] dvd_nod: invalid partition metadata in \"%s\"\n", g_nodDiscPath);
        nod_free(g_nodPart);
        nod_free(g_nodDisc);
        g_nodPart = NULL;
        g_nodDisc = NULL;
        return 0;
    }

    g_nodFst = (uint8_t *)malloc(meta.raw_fst.size);
    if (!g_nodFst) {
        nod_free(g_nodPart);
        nod_free(g_nodDisc);
        g_nodPart = NULL;
        g_nodDisc = NULL;
        return 0;
    }
    memcpy(g_nodFst, meta.raw_fst.data, meta.raw_fst.size);
    g_nodFstSize = meta.raw_fst.size;

    if (meta.raw_dol.data != NULL && meta.raw_dol.size >= 0x100) {
        g_nodDol = (uint8_t *)malloc(meta.raw_dol.size);
        if (g_nodDol) {
            memcpy(g_nodDol, meta.raw_dol.data, meta.raw_dol.size);
            g_nodDolSize = meta.raw_dol.size;
        }
    }

    g_nodActive = 1;
    printf("[DVD] nod opened disc image \"%s\" (GP6E01, FST %zu bytes, DOL %zu bytes)\n",
           g_nodDiscPath, g_nodFstSize, g_nodDolSize);
    fflush(stdout);
    return 1;
}

int mp6_dvd_nod_is_active(void)
{
    return g_nodActive;
}

uint8_t *mp6_dvd_nod_get_fst(size_t *outSize)
{
    uint8_t *copy;
    if (!g_nodActive || !g_nodFst || g_nodFstSize == 0) return NULL;
    copy = (uint8_t *)malloc(g_nodFstSize);
    if (!copy) return NULL;
    memcpy(copy, g_nodFst, g_nodFstSize);
    if (outSize) *outSize = g_nodFstSize;
    return copy;
}

uint8_t *mp6_dvd_nod_get_dol(size_t *outSize)
{
    uint8_t *copy;
    if (!g_nodActive || !g_nodDol || g_nodDolSize == 0) return NULL;
    copy = (uint8_t *)malloc(g_nodDolSize);
    if (!copy) return NULL;
    memcpy(copy, g_nodDol, g_nodDolSize);
    if (outSize) *outSize = g_nodDolSize;
    return copy;
}

static int mp6_nod_read_handle_exact(NodHandle *h, uint8_t *dst, size_t len)
{
    size_t done = 0;
    while (done < len) {
        int64_t got = nod_read(h, dst + done, len - done);
        if (got < 0) return -1;
        if (got == 0) break;
        done += (size_t)got;
    }
    return (int)done;
}

int64_t mp6_dvd_nod_read_file_at(int32_t entrynum, void *dst, size_t len, uint64_t offset)
{
    int slot = -1, oldestSlot = -1;
    uint32_t oldestClock = UINT32_MAX;
    int i;
    int64_t res;

    if (!g_nodActive || entrynum <= 0 || (len > 0 && dst == NULL)) return -1;
    if (len == 0) return 0;

    mp6_host_mutex_lock(&g_nodLock);
    for (i = 0; i < MP6_NOD_POOL_CAP; i++) {
        if (g_nodPool[i].handle != NULL && g_nodPool[i].entry == entrynum && !g_nodPool[i].inFlight) {
            slot = i;
            break;
        }
        if (g_nodPool[i].handle == NULL && oldestSlot < 0) {
            oldestSlot = i;
        } else if (g_nodPool[i].handle != NULL && !g_nodPool[i].inFlight &&
                   g_nodPool[i].lastUse < oldestClock) {
            oldestClock = g_nodPool[i].lastUse;
            oldestSlot = i;
        }
    }

    if (slot < 0) {
        NodHandle *opened = NULL;
        if (oldestSlot < 0) {
            mp6_host_mutex_unlock(&g_nodLock);
            if (nod_partition_open_file(g_nodPart, (uint32_t)entrynum, &opened) != NOD_RESULT_OK ||
                opened == NULL) {
                return -1;
            }
            if (nod_seek(opened, (int64_t)offset, 0) < 0) {
                nod_free(opened);
                return -1;
            }
            res = mp6_nod_read_handle_exact(opened, (uint8_t *)dst, len);
            nod_free(opened);
            return res;
        }
        slot = oldestSlot;
        if (g_nodPool[slot].handle != NULL) {
            nod_free(g_nodPool[slot].handle);
            g_nodPool[slot].handle = NULL;
        }
        if (nod_partition_open_file(g_nodPart, (uint32_t)entrynum, &opened) != NOD_RESULT_OK ||
            opened == NULL) {
            mp6_host_mutex_unlock(&g_nodLock);
            return -1;
        }
        g_nodPool[slot].entry = entrynum;
        g_nodPool[slot].handle = opened;
        g_nodPool[slot].pos = 0;
    }

    g_nodPool[slot].inFlight = 1;
    g_nodPool[slot].lastUse = ++g_nodClock;
    if (g_nodPool[slot].pos != offset) {
        if (nod_seek(g_nodPool[slot].handle, (int64_t)offset, 0) < 0) {
            g_nodPool[slot].inFlight = 0;
            nod_free(g_nodPool[slot].handle);
            g_nodPool[slot].handle = NULL;
            mp6_host_mutex_unlock(&g_nodLock);
            return -1;
        }
        g_nodPool[slot].pos = offset;
    }
    res = mp6_nod_read_handle_exact(g_nodPool[slot].handle, (uint8_t *)dst, len);
    if (res > 0) {
        g_nodPool[slot].pos += (uint64_t)res;
    } else if (res < 0) {
        nod_free(g_nodPool[slot].handle);
        g_nodPool[slot].handle = NULL;
    }
    g_nodPool[slot].inFlight = 0;
    mp6_host_mutex_unlock(&g_nodLock);
    return res;
}

uint8_t *mp6_dvd_nod_read_path(const char *path, size_t *outSize)
{
    uint32_t entry;
    uint32_t length;
    uint8_t *buf;
    int64_t got;

    if (!mp6_dvd_nod_init()) return NULL;
    entry = mp6_nod_fst_find_entry(g_nodFst, g_nodFstSize, path);
    if (entry == UINT32_MAX) return NULL;
    if ((be32(g_nodFst + (size_t)entry * 12u) & 0xFF000000u) != 0) return NULL;
    length = be32(g_nodFst + (size_t)entry * 12u + 8);
    if (length == 0) return NULL;

    buf = (uint8_t *)malloc(length);
    if (!buf) return NULL;
    got = mp6_dvd_nod_read_file_at((int32_t)entry, buf, length, 0);
    if (got != (int64_t)length) {
        free(buf);
        return NULL;
    }
    if (outSize) *outSize = length;
    return buf;
}
