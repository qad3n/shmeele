#ifndef MOD_CORE_RECOVER_H
#define MOD_CORE_RECOVER_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/gm/forward.h>
}

namespace recover
{
	void run(GameScene* scene, GameSceneInfo* info);
	void arm();
	void panic(const char* file, u32 line);
}

#endif
