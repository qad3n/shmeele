#ifndef MOD_STAGES_LOADER_H
#define MOD_STAGES_LOADER_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

#include <mod/stages/stages.h>

#define kStageSilent (-1)

StKind modLoaderBase(StKind kind);
StKind modLoaderPreload(StKind kind);
StKind modLoaderEnter(StKind kind);
const char* modLoaderPreloadFile(const char* file);
char* modLoaderFile(char* file);
void modLoaderReady(void);
void modLoaderArmTrack(s32 bgm, s32 index, s32 track);
void modLoaderArm(s32 bgm);
const char* modLoaderTrack(s32 bgm, const char* file);
const StageRow* modLoaderCurrent(void);
s32 modLoaderIndex(void);
bool modLoaderSpawns(void);

#endif
