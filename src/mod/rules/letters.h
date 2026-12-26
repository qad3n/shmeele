#ifndef MOD_RULES_LETTERS_H
#define MOD_RULES_LETTERS_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>
}

namespace letters
{
	const s32 kPieces = 8;

	// indexes the rules menu image table
	enum Sheet
	{
		Handicap = 3,
		Selection = 5,
		Friendly = 9,
		Destructs = 12,
		Random = 13,
		Count,
		Drawn = Count,
	};

	struct Piece
	{
		u8 sheet;
		u8 x;

		// zero ends the list
		u8 width;
		u8 gap;
	};

	// art wider than 152 is squeezed
	struct Word
	{
		// multiple of 8
		u16 width;
		Piece pieces[kPieces];
	};

	bool apply(s32 slot, const Word& art, HSD_JObj* jobj);
}

#endif
