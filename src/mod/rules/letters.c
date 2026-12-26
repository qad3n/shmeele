#include "letters.h"

#include <string.h>

#include <dolphin/gx.h>
#include <dolphin/os.h>
#include <melee/lb/lblanguage.h>
#include <melee/mn/mnruleplus.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define kWidth 152
#define kHeight 16
#define kWidest 176
// an I4 tile is 8 by 8 texels in 32 bytes
#define kTile 8
#define kTileBytes 32
#define kBytes (kWidest * kHeight / 2)

#define kZTop 4
#define kZWidth 10
#define kZHeight 11

// I4 levels at the stroke weight and baseline of the vanilla letters
static const u8 kZ[kZHeight][kZWidth] = {
	{ 11, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
	{ 11, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
	{ 0, 0, 0, 0, 1, 12, 15, 15, 15, 4 },
	{ 0, 0, 0, 0, 10, 15, 15, 15, 6, 0 },
	{ 0, 0, 0, 8, 15, 15, 15, 8, 0, 0 },
	{ 0, 0, 6, 15, 15, 15, 10, 0, 0, 0 },
	{ 0, 4, 15, 15, 15, 12, 0, 0, 0, 0 },
	{ 3, 14, 15, 15, 13, 1, 0, 0, 0, 0 },
	{ 13, 15, 15, 15, 10, 8, 8, 8, 8, 5 },
	{ 15, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
	{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 5 },
};

static u8 g_texels[RULEPLUS_MOD_COUNT][kBytes] ATTRIBUTE_ALIGN(32);
static HSD_ImageDesc g_images[RULEPLUS_MOD_COUNT];

static s32 offset(s32 width, s32 x, s32 y)
{
	s32 tile = y / kTile * (width / kTile) + x / kTile;

	return tile * kTileBytes + y % kTile * (kTile / 2) + x % kTile / 2;
}

static u8 read(const HSD_ImageDesc* image, s32 x, s32 y)
{
	const u8* texels = (const u8*)image->image_ptr;
	u8 pair = texels[offset(kWidth, x, y)];

	return x % 2 == 0 ? pair >> 4 : pair & 0xF;
}

static u8 readZ(s32 x, s32 y)
{
	s32 row = y - kZTop;

	return row >= 0 && row < kZHeight ? kZ[row][x] : 0;
}

static void copy(u8* texels, s32 width, s32 left, const LetterPiece* piece, HSD_ImageDesc** sheets)
{
	s32 x;
	s32 y;

	for (y = 0; y < kHeight; y++)
	{
		for (x = 0; x < piece->width; x++)
		{
			u8 level = piece->sheet == LettersDrawn ? readZ(piece->x + x, y) : read(sheets[piece->sheet], piece->x + x, y);
			s32 column = left + x;

			texels[offset(width, column, y)] |= column % 2 == 0 ? level << 4 : level;
		}
	}
}

static bool vanilla(const HSD_ImageDesc* image) { return image != NULL && image->width == kWidth && image->height == kHeight && image->format == GX_TF_I4; }

static bool build(s32 slot, const LetterArt* art, HSD_ImageDesc** sheets)
{
	u8* texels = g_texels[slot];

	HSD_ImageDesc* image = &g_images[slot];

	s32 left = 0;
	s32 i;

	for (i = 0; i < kLetterPieces && art->pieces[i].width != 0; i++)
	{
		u8 sheet = art->pieces[i].sheet;

		if (sheet != LettersDrawn && !vanilla(sheets[sheet]))
		{
			modLogWarn("rule label %d has no vanilla letters", slot);
			return false;
		}
	}

	memset(texels, 0, kBytes);

	for (i = 0; i < kLetterPieces && art->pieces[i].width != 0; i++)
	{
		left += art->pieces[i].gap;
		copy(texels, art->width, left, &art->pieces[i], sheets);
		left += art->pieces[i].width;
	}

	DCStoreRange(texels, kBytes);

	*image = *sheets[art->pieces[0].sheet];

	image->image_ptr = (HSD_ImageData*)texels;
	image->width = art->width;

	return true;
}

// the letters are cut from the english menu art
bool modLettersApply(s32 slot, const LetterArt* art, HSD_JObj* jobj)
{
	HSD_TObj* tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;

	if (!lbLang_IsSavedLanguageUS())
		return false;
	if (g_images[slot].image_ptr == NULL && !build(slot, art, tobj->imagetbl))
		return false;

	tobj->imagedesc = &g_images[slot];
	return true;
}
