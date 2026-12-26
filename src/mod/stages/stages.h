#ifndef MOD_STAGES_STAGES_H
#define MOD_STAGES_STAGES_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <sysdolphin/baselib/forward.h>
}

namespace stages
{
	// mod stage ids sit past stage_id_map
	const s32 kFirst = 286;
	const s32 kName = 24;

	const s32 kHazards = 1 << 0;
	// changes respawns through stage_info.unk8C.b5
	const s32 kRespawn = 1 << 1;
	const s32 kUnset = -1;
	const s32 kNone = -1;
	// mod pages count from 1
	const s32 kVanilla = 0;

	// written by tools/stagepack.py
	struct Pack
	{
		// stage whose code and params it uses
		/* +0 */ s16 base;
		/* +2 */ u8 tracks;
		/* +3 */ u8 flags;

		// set count for the generic init
		/* +4 */ u8 sets;

		// set drawn as the far backdrop
		/* +5 */ s8 sky;

		// set giving generic init lights and fog
		/* +6 */ s8 lights;

		// bit per set a generic init binds
		/* +7 */ u8 collision;
		/* +8 */ char name[kName];

		// rows come sorted by this group
		/* +20 */ u8 page;
		/* +21 */ u8 pad[3];
	};

	s32 count();
	StKind kind(s32 index);
	s32 index(StKind kind);
	const Pack* find(StKind kind);
	const char* name(s32 index);
	s32 pages(s32 size);
	s32 page(s32 size, s32 page, s32* first);
	s32 locate(s32 size, s32 index);
	const char* title(s32 index);
	HSD_ImageDesc* icon(s32 index);
	HSD_ImageDesc* banner(s32 index);
	void load();
	void open(bool wanted);
	void close();
}

#endif
