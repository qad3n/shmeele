#ifndef MOD_RULES_LETTERS_H
#define MOD_RULES_LETTERS_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#define kLetterPieces 8

// values index the image table of the rules menus
typedef enum Letters
{
	LettersHandicap = 3,
	LettersSelection = 5,
	LettersFriendly = 9,
	LettersDestructs = 12,
	LettersRandom = 13,
	LettersCount,
	LettersDrawn = LettersCount,
} Letters;

typedef struct LetterPiece
{
	u8 sheet;
	u8 x;

	// zero ends the list
	u8 width;
	u8 gap;
} LetterPiece;

// art wider than the vanilla 152 is squeezed onto the same quad
typedef struct LetterArt
{
	// has to be a multiple of 8
	u16 width;
	LetterPiece pieces[kLetterPieces];
} LetterArt;

bool modLettersApply(s32 slot, const LetterArt* art, HSD_JObj* jobj);

#endif
