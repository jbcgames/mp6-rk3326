#ifndef MP6_DOL_ASSETS_H
#define MP6_DOL_ASSETS_H

#ifdef __cplusplus
extern "C" {
#endif

/* When built with MP6_NO_DISC_ASSETS (zero-filled .inc placeholders so no
 * retail disc bytes live in git or binaries), loads the real binary tables from
 * the user's disc image (nod) or extracted GP6E01 tree before GameMain() runs:
 *   - sys/main.dol: ank8x8_4b, refMapData0..4, toonMapData*, hiliteData*, MgDataTbl[83]
 *   - files/dll/bootDll.rel: nintendoData, warningData, warningPressStartData
 */
void mp6_load_disc_dol_assets(void);

#ifdef __cplusplus
}
#endif

#endif /* MP6_DOL_ASSETS_H */
