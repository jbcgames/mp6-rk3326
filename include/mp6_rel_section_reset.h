#ifndef MP6_REL_SECTION_RESET_H
#define MP6_REL_SECTION_RESET_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Mp6SectionResetDesc {
    unsigned char *data_start;
    unsigned char *data_end;
    unsigned char *bss_start;
    unsigned char *bss_end;
    unsigned char *snapshot;
    int initialized;
} Mp6SectionResetDesc;

void mp6_rel_section_reset(Mp6SectionResetDesc *desc);

#ifdef __cplusplus
}
#endif

#endif
