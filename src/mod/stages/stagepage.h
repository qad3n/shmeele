#ifndef MOD_STAGEPAGE_H
#define MOD_STAGEPAGE_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

void modStagePage_Create(void* slots);
s32 modStagePage_Pages(void);
u8 modStagePage_Current(void);
const char* modStagePage_NextName(void);
void modStagePage_Think(u32 trigger, bool busy, u8* hover);
void modStagePage_Name(HSD_JObj* jobj, s32 slot);
StKind modStagePage_Kind(s32 slot);
u32 modStagePage_Preview(u32 slot);
bool modStagePage_Random(u8* hover);
s32 modStagePage_ForceRandom(void* slots);
void modStagePage_Close(SSSData* sss, s32 hover);

#endif
