#ifndef MOD_RECOVER_H
#define MOD_RECOVER_H

#include <Runtime/platform.h>

#include <melee/gm/forward.h>

void modRecover_Run(GameScene* scene, GameSceneInfo* info);
void modRecover_Arm(void);
void modRecover_Panic(const char* file, u32 line);

#endif
