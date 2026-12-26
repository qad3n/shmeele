#include "letters.h"

#include <mod/core/log.h>

extern "C"
{
#include <string.h>

#include <dolphin/gx.h>
#include <dolphin/os.h>
#include <melee/lb/lblanguage.h>
#include <melee/mn/mnruleplus.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace letters
{
	namespace
	{
		const s32 kWidth = 152;
		const s32 kHeight = 16;
		const s32 kWidest = 176;
		// I4 tile of 8 by 8 texels
		const s32 kTile = 8;
		const s32 kBlock = 32;
		const s32 kBytes = kWidest * kHeight / 2;

		const s32 kTop = 4;
		const s32 kColumns = 10;
		const s32 kRows = 11;

		// I4 levels
		const u8 kZ[kRows][kColumns] =
		{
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

		u8 g_texels[RULEPLUS_MODS][kBytes] ATTRIBUTE_ALIGN(32);
		HSD_ImageDesc g_images[RULEPLUS_MODS];

		s32 offset(s32 width, s32 x, s32 y)
		{
			s32 tile = y / kTile * (width / kTile) + x / kTile;

			return tile * kBlock + y % kTile * (kTile / 2) + x % kTile / 2;
		}

		u8 read(const HSD_ImageDesc* image, s32 x, s32 y)
		{
			const u8* texels = image->image_ptr;
			u8 pair = texels[offset(kWidth, x, y)];

			return x % 2 == 0 ? pair >> 4 : pair & 0xF;
		}

		u8 zed(s32 x, s32 y)
		{
			s32 row = y - kTop;

			return row >= 0 && row < kRows ? kZ[row][x] : 0;
		}

		void copy(u8* texels, s32 width, s32 left, const Piece& piece, HSD_ImageDesc** sheets)
		{
			for (s32 y = 0; y < kHeight; y++)
			{
				for (s32 x = 0; x < piece.width; x++)
				{
					u8 level = piece.sheet == Drawn ? zed(piece.x + x, y) : read(sheets[piece.sheet], piece.x + x, y);
					s32 column = left + x;

					texels[offset(width, column, y)] |= column % 2 == 0 ? level << 4 : level;
				}
			}
		}

		bool vanilla(const HSD_ImageDesc* image) { return image != NULL && image->width == kWidth && image->height == kHeight && image->format == GX_TF_I4; }

		bool build(s32 slot, const Word& art, HSD_ImageDesc** sheets)
		{
			u8* texels = g_texels[slot];

			HSD_ImageDesc* image = &g_images[slot];

			s32 left = 0;

			for (s32 i = 0; i < kPieces && art.pieces[i].width != 0; i++)
			{
				u8 sheet = art.pieces[i].sheet;

				if (sheet != Drawn && !vanilla(sheets[sheet]))
				{
					log::warn("rule label %d has no vanilla letters", slot);
					return false;
				}
			}

			memset(texels, 0, kBytes);

			for (s32 i = 0; i < kPieces && art.pieces[i].width != 0; i++)
			{
				left += art.pieces[i].gap;

				copy(texels, art.width, left, art.pieces[i], sheets);

				left += art.pieces[i].width;
			}

			DCStoreRange(texels, kBytes);

			*image = *sheets[art.pieces[0].sheet];

			image->image_ptr = texels;
			image->width = art.width;

			return true;
		}
	}

	// english menu art only
	bool apply(s32 slot, const Word& art, HSD_JObj* jobj)
	{
		HSD_TObj* tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;

		if (!lbLang_IsSavedLanguageUS())
			return false;

		if (g_images[slot].image_ptr == NULL && !build(slot, art, tobj->imagetbl))
			return false;

		tobj->imagedesc = &g_images[slot];
		return true;
	}
}
