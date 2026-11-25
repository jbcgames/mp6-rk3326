/* MP6 native port -- Runtime loader for disc-derived static tables when built
 * with zero-filled .inc placeholders (MP6_NO_DISC_ASSETS=1).
 *
 * Keeps zero copyrighted disc bytes in git or compiled binaries: at startup
 * before GameMain(), populates:
 *   - sys/main.dol -> ank8x8_4b, refMapData0..4, toonMapData*, hiliteData*, MgDataTbl[83]
 *   - files/dll/bootDll.rel -> nintendoData, warningData, warningPressStartData
 */
#include "mp6_dol_assets.h"
#include "mp6_dvd_nod.h"
#include "host.h"
#include "mp6_path.h"
#include "be.h"
#include "game/mgdata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Savestate carve-out for loader bookkeeping. */
#include "mp6_host_section.h"

/* Placeholder symbols live in normal game/REL .data (already saved in state). */
extern u8 ank8x8_4b[0x2000];
extern u8 refMapData0[0x1240];
extern u8 refMapData1[0x1100];
extern u8 refMapData2[0x2080];
extern u8 refMapData3[0x2080];
extern u8 refMapData4[0x2080];
extern u8 toonMapData[0x880];
extern u8 toonMapData2[0x1080];
extern u8 hiliteData[0x480];
extern u8 hiliteData2[0x480];
extern u8 hiliteData3[0x480];
extern u8 hiliteData4[0x480];
extern MGDATA MgDataTbl[83];

extern u8 nintendoData[0x3080];
extern u32 warningData[0x4C80 / 4];
extern u32 warningPressStartData[0x910 / 4];

/* Movie filename strings decoded from main.dol .rodata live in executable BSS
 * so every u32/pointer check stays < 4 GB. */
static char s_mgMovieStringPool[8192];
static size_t s_mgMovieStringUsed;
static int g_dolAssetsLoaded;

static uint8_t *mp6_read_host_file_all(const char *path, size_t *outSize)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *outSize = (size_t)sz;
    return buf;
}

static const uint8_t *mp6_dol_va_slice(const uint8_t *dol, size_t dolSize,
                                       uint32_t va, size_t needBytes,
                                       size_t *maxAvailOut)
{
    int i;
    if (!dol || dolSize < 0x100) return NULL;
    for (i = 0; i < 18; i++) {
        uint32_t secOff = be32(dol + (size_t)i * 4u);
        uint32_t secAddr = be32(dol + 0x48u + (size_t)i * 4u);
        uint32_t secSize = be32(dol + 0x90u + (size_t)i * 4u);
        uint32_t delta;
        if (secOff == 0 || secSize == 0) continue;
        if (va < secAddr) continue;
        delta = va - secAddr;
        if (delta >= secSize) continue;
        if (needBytes > secSize - delta) continue;
        if ((size_t)secOff > dolSize || (size_t)(delta + needBytes) > dolSize - secOff) continue;
        if (maxAvailOut) *maxAvailOut = (size_t)(secSize - delta);
        return dol + secOff + delta;
    }
    return NULL;
}

static char *mp6_dol_copy_string(const uint8_t *dol, size_t dolSize, uint32_t va)
{
    size_t avail = 0;
    const uint8_t *src;
    size_t len = 0;
    char *dst;

    if (va == 0) return NULL;
    src = mp6_dol_va_slice(dol, dolSize, va, 1, &avail);
    if (!src) return NULL;
    while (len < avail && len < 255 && src[len] != '\0') len++;
    if (len == avail || src[len] != '\0') return NULL;
    if (s_mgMovieStringUsed + len + 1 > sizeof(s_mgMovieStringPool)) return NULL;
    dst = &s_mgMovieStringPool[s_mgMovieStringUsed];
    memcpy(dst, src, len + 1);
    s_mgMovieStringUsed += len + 1;
    return dst;
}

static void mp6_decode_mg_data_tbl(const uint8_t *dol, size_t dolSize)
{
    const uint8_t *raw = mp6_dol_va_slice(dol, dolSize, 0x8022FF38u, 83u * 124u, NULL);
    int i, t, k, p;
    if (!raw) {
        fprintf(stderr, "[WARN] dol_assets: MgDataTbl slice missing in main.dol\n");
        return;
    }
    for (i = 0; i < 83; i++) {
        const uint8_t *r = raw + (size_t)i * 124u;
        MGDATA *m = &MgDataTbl[i];
        m->ovl = be16(r + 0x00);
        m->type = r[0x02];
        m->flag = be16(r + 0x04);
        m->recordNo = (s8)r[0x06];
        m->nameMes = be32(r + 0x08);
        m->dataDir = be32(r + 0x0C);
        for (t = 0; t < MG_TIME_MAX; t++) {
            for (k = 0; k < MG_SUBGAME_MAX; k++) {
                size_t slot = (size_t)(t * MG_SUBGAME_MAX + k);
                m->instPic[t][k] = be32(r + 0x10 + slot * 4u);
                m->movie[t][k] = mp6_dol_copy_string(dol, dolSize, be32(r + 0x28 + slot * 4u));
            }
        }
        for (t = 0; t < MG_INST_TYPE_MAX; t++) {
            for (p = 0; p < MG_INST_PAGE_MAX; p++) {
                size_t slot = (size_t)(t * MG_INST_PAGE_MAX + p);
                m->instMes[t][p] = be32(r + 0x40 + slot * 4u);
            }
        }
    }
}

static void mp6_load_from_dol(const uint8_t *dol, size_t dolSize)
{
    static const struct {
        const char *name;
        uint32_t va;
        void *dst;
        size_t size;
    } kDolBlobs[] = {
        { "ank8x8_4b",    0x8021CC00u, ank8x8_4b,    sizeof(ank8x8_4b) },
        { "refMapData0",  0x8021F4E0u, refMapData0,  sizeof(refMapData0) },
        { "refMapData1",  0x80220720u, refMapData1,  sizeof(refMapData1) },
        { "refMapData2",  0x80221820u, refMapData2,  sizeof(refMapData2) },
        { "refMapData3",  0x802238A0u, refMapData3,  sizeof(refMapData3) },
        { "refMapData4",  0x80225920u, refMapData4,  sizeof(refMapData4) },
        { "toonMapData",  0x802279A0u, toonMapData,  sizeof(toonMapData) },
        { "toonMapData2", 0x80228220u, toonMapData2, sizeof(toonMapData2) },
        { "hiliteData",   0x802292A0u, hiliteData,   sizeof(hiliteData) },
        { "hiliteData2",  0x80229720u, hiliteData2,  sizeof(hiliteData2) },
        { "hiliteData3",  0x80229BA0u, hiliteData3,  sizeof(hiliteData3) },
        { "hiliteData4",  0x8022A020u, hiliteData4,  sizeof(hiliteData4) },
    };
    size_t i;

    for (i = 0; i < sizeof(kDolBlobs) / sizeof(kDolBlobs[0]); i++) {
        const uint8_t *src = mp6_dol_va_slice(dol, dolSize, kDolBlobs[i].va, kDolBlobs[i].size, NULL);
        if (src) {
            memcpy(kDolBlobs[i].dst, src, kDolBlobs[i].size);
        } else {
            fprintf(stderr, "[WARN] dol_assets: missing %s (VA 0x%08X, %zu B)\n",
                    kDolBlobs[i].name, kDolBlobs[i].va, kDolBlobs[i].size);
        }
    }
    mp6_decode_mg_data_tbl(dol, dolSize);
}

static void mp6_load_from_boot_rel(const uint8_t *rel, size_t relSize)
{
    uint32_t numSections, secInfoOff, i;
    uint32_t dataOff = 0, dataLen = 0;

    if (!rel || relSize < 0x40) return;
    numSections = be32(rel + 0x0C);
    secInfoOff = be32(rel + 0x10);
    if ((size_t)secInfoOff >= relSize || (size_t)numSections * 8u > relSize - secInfoOff) return;

    /* bootDll.rel .data section is the non-exec initialized section of size >= 0x8650 */
    for (i = 0; i < numSections; i++) {
        uint32_t offAndFlag = be32(rel + secInfoOff + (size_t)i * 8u);
        uint32_t len = be32(rel + secInfoOff + (size_t)i * 8u + 4u);
        uint32_t off = offAndFlag & ~3u;
        int isExec = (offAndFlag & 1u) != 0;
        if (!isExec && off != 0 && len >= 0x8650u) {
            dataOff = off;
            dataLen = len;
            break;
        }
    }
    if (dataOff == 0 || (size_t)dataOff + 0x8650u > relSize || dataLen < 0x8650u) {
        fprintf(stderr, "[WARN] dol_assets: could not locate .data in bootDll.rel\n");
        return;
    }

    memcpy(nintendoData,          rel + dataOff + 0x0040u, sizeof(nintendoData));
    memcpy(warningData,           rel + dataOff + 0x30C0u, sizeof(warningData));
    memcpy(warningPressStartData, rel + dataOff + 0x7D40u, sizeof(warningPressStartData));
}

void mp6_load_disc_dol_assets(void)
{
    uint8_t *dol = NULL, *rel = NULL;
    size_t dolSize = 0, relSize = 0;
    char discRoot[1200];

    if (g_dolAssetsLoaded) return;
    g_dolAssetsLoaded = 1;

    if (mp6_dvd_nod_init()) {
        dol = mp6_dvd_nod_get_dol(&dolSize);
        rel = mp6_dvd_nod_read_path("dll/bootDll.rel", &relSize);
    }

    if ((dol == NULL || rel == NULL) && mp6_host_disc_root(discRoot, sizeof(discRoot)) == 0) {
        char path[1200];
        if (dol == NULL && mp6_path_join_checked(path, sizeof(path), discRoot, "sys/main.dol") == 0) {
            dol = mp6_read_host_file_all(path, &dolSize);
        }
        if (rel == NULL && mp6_path_join_checked(path, sizeof(path), discRoot, "files/dll/bootDll.rel") == 0) {
            rel = mp6_read_host_file_all(path, &relSize);
        }
    }

    if (dol) {
        mp6_load_from_dol(dol, dolSize);
        free(dol);
    } else {
        fprintf(stderr, "[WARN] dol_assets: sys/main.dol not found -- placeholders stay zeroed\n");
    }

    if (rel) {
        mp6_load_from_boot_rel(rel, relSize);
        free(rel);
    } else {
        fprintf(stderr, "[WARN] dol_assets: files/dll/bootDll.rel not found -- boot art stays zeroed\n");
    }

    printf("[DVD] runtime DOL/bootDll tables %s (dol=%zu B, bootDll=%zu B)\n",
           (dol && rel) ? "loaded" : "partial", dolSize, relSize);
    fflush(stdout);
}
