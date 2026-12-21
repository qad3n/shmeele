#ifndef MOD_STAGELOAD_H
#define MOD_STAGELOAD_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

#include <mod/stages/stagelist.h>

StKind modStageLoad_Base(StKind kind);
StKind modStageLoad_Preload(StKind kind);
StKind modStageLoad_Enter(StKind kind);
const char* modStageLoad_PreloadFile(const char* file);
char* modStageLoad_File(char* file);
void modStageLoad_Ready(void);
void modStageLoad_ArmTrack(s32 bgm, s32 index, s32 track);
void modStageLoad_ArmMusic(s32 bgm);
const char* modStageLoad_Track(s32 bgm, const char* file);
const modStageList_Row* modStageLoad_Current(void);
s32 modStageLoad_Index(void);
bool modStageLoad_Spawns(void);

#endif
