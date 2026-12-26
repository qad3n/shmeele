#ifndef MOD_COSTUMES_COSTUME_H
#define MOD_COSTUMES_COSTUME_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
}

namespace costume
{
	// mirrors FILE_SIZE in tools/costumepack.py
	const s32 kName = 16;

	// written by tools/costumepack.py
	struct Row
	{
		/* +0 */ u8 ckind;
		/* +1 */ u8 kind;

		// vanilla costume whose shape the recolor keeps
		/* +2 */ u8 base;
		/* +3 */ u8 slot;
		/* +4 */ char file[kName];

		// game and watch only
		/* +14 */ GXColor tint;
		/* +18 */ GXColor outline;

		// sound bank of another fighter or zero
		/* +1C */ u8 voice;
		/* +1D */ u8 pad[3];
	};

	void boot();
	void sync(u8 mode);
	s32 entry(const char* file);
	s32 find(u8 ckind, s32 kind, u8 slot);
	s32 partner(s32 index);
	const Row* row(s32 index);
	s32 slots();
	u8 colors(u8 ckind);
	u32 base(FighterKind kind, u32 costume);
	GXColor* tint(FighterKind kind, u32 costume, GXColor* vanilla);
	GXColor* outline(FighterKind kind, u32 costume, GXColor* vanilla);
	u8 voice(FighterKind kind, u32 costume);
	HSD_Joint* hat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache);
	s32 icon(CharacterKind ckind, s32 kind, s32 costume);
}

#endif
