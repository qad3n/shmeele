#ifndef MOD_CORE_RECOVER_H
#define MOD_CORE_RECOVER_H

#include <Runtime/platform.h>

#include <melee/gm/forward.h>

void modRecoverRun(GameScene* scene, GameSceneInfo* info);
void modRecoverArm(void);
void modRecoverPanic(const char* file, u32 line);

#endif
