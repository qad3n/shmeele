#ifndef MOD_STAGES_STAGEPAGE_H
#define MOD_STAGES_STAGEPAGE_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

void modStagePageCreate(void* slots);
s32 modStagePagePages(void);
u8 modStagePageCurrent(void);
const char* modStagePageNextName(void);
void modStagePageThink(u32 trigger, bool busy, u8* hover);
void modStagePageName(HSD_JObj* jobj, s32 slot);
StKind modStagePageKind(s32 slot);
u32 modStagePagePreview(u32 slot);
bool modStagePageRandom(u8* hover);
s32 modStagePageForceRandom(void* slots);
void modStagePageHoldLast(void* slots);
void modStagePageDrawn(StKind kind);
void modStagePageClose(SSSData* sss, s32 hover);

#endif
