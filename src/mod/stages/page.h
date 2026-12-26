#ifndef MOD_STAGES_PAGE_H
#define MOD_STAGES_PAGE_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

void modPageCreate(void* slots);
s32 modPageCount(void);
u8 modPageCurrent(void);
const char* modPageNext(void);
void modPageThink(u32 trigger, bool busy, u8* hover);
void modPageName(HSD_JObj* jobj, s32 slot);
StKind modPageKind(s32 slot);
u32 modPagePreview(u32 slot);
bool modPageRandom(u8* hover);
s32 modPageForce(void* slots);
void modPageHold(void* slots);
void modPageDrawn(StKind kind);
void modPageClose(SSSData* sss, s32 hover);

#endif
