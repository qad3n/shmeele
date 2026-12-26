#include "loader.h"

#include <mod/stages/loader.h>

extern "C"
{
	StKind loader_base(StKind kind) { return loader::base(kind); }
	StKind loader_preload(StKind kind) { return loader::preload(kind); }
	StKind loader_enter(StKind kind) { return loader::enter(kind); }
	const char* loader_redirect(const char* file) { return loader::redirect(file); }
	char* loader_file(char* file) { return loader::file(file); }
	const char* loader_track(s32 bgm, const char* file) { return loader::track(bgm, file); }
	bool loader_spawns() { return loader::spawns(); }
}
