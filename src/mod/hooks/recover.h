#ifndef MOD_HOOKS_RECOVER_H
#define MOD_HOOKS_RECOVER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/gm/forward.h>

	void recover_run(GameScene* scene, GameSceneInfo* info);
	void recover_arm(void);
	void recover_panic(const char* file, u32 line);

#ifdef __cplusplus
}
#endif

#endif
