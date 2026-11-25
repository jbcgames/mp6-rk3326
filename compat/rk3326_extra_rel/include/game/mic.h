#ifndef GAME_MIC_H
#define GAME_MIC_H

#include "dolphin/types.h"

typedef struct MCResponseEntry_s {
    u16 score;
    s16 count;
    s16 *result;
} MCResponseEntry_s;

typedef struct MCResponse_s {
    s16 status;
    u16 score;
    s16 count;
    s16 *result;
    s32 word;
    MCResponseEntry_s entry[10];
} MCResponse_s;

typedef void (*MCResponseCallback)(u16 *response);

s32 HuMCInit(s16 mountResult);
void HuMCClose(void);
s16 HuMCContextCreate(char *path);
void HuMCListenerCreate(s16 context, MCResponseCallback callback, u8 flags);
void HuMCListenerKill(void);
int HuMCResponseGet(void);
void HuMCSelWinCreate(f32 x, f32 y);
void HuMCSelWinItemSet(s32 messageBase, s16 itemCount, s16 padNo);

/* Recovered definitions in game/mic.c; shared by native mode consumers. */
void *HuMCCurResponseGet(void);
void HuMCThresholdSet(u32 threshold);
s32 HuMCProbe(s32 channel);
s32 HuMCMicGet(void);
void HuMCContextKill(s16 context);
BOOL HuMCSelWinCheck(void);
void HuMCSelWinContextKill(void);
void HuMCSessionClose(void);
s32 HuMCButtonDownGet(void);
void HuMCMicSet(s32 micChoice);
s32 HuMCMount(s32 port);
s32 HuMCButtonGet(void);
void HuMCShiftsSet(u32 shifts);
void HuMCSelWinContextSet(s16 contextId, MCResponseCallback callback, u8 padNo);
int HuMCSelWinChoiceGet(void);
void HuMCSessionSet(short playerIndex);
s32 HuMCUnkResponseCheck(void);
s32 HuMCNewResponseGet(s32 messageBase);
void HuMCVolSampleCreate(void);
s32 HuMCVolGet(s32 minDb, u32 scale);

#endif
