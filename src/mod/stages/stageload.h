#ifndef MOD_STAGES_STAGELOAD_H
#define MOD_STAGES_STAGELOAD_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

#include <mod/stages/stagelist.h>

#define kStageNoBgm (-1)

StKind modStageLoadBase(StKind kind);
StKind modStageLoadPreload(StKind kind);
StKind modStageLoadEnter(StKind kind);
const char* modStageLoadPreloadFile(const char* file);
char* modStageLoadFile(char* file);
void modStageLoadReady(void);
void modStageLoadArmTrack(s32 bgm, s32 index, s32 track);
void modStageLoadArmMusic(s32 bgm);
const char* modStageLoadTrack(s32 bgm, const char* file);
const StageRow* modStageLoadCurrent(void);
s32 modStageLoadIndex(void);
bool modStageLoadSpawns(void);

#endif
