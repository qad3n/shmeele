#include "recover.h"

#include <mod/core/recover.h>

extern "C"
{
	void recover_run(GameScene* scene, GameSceneInfo* info) { recover::run(scene, info); }
	void recover_arm() { recover::arm(); }
	void recover_panic(const char* file, u32 line) { recover::panic(file, line); }
}
