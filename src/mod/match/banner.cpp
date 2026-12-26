#include "banner.h"

#include <mod/core/archive.h>
#include <mod/core/gobj.h>
#include <mod/core/log.h>
#include <mod/core/model.h>
#include <mod/core/versus.h>

extern "C"
{
#include <melee/pl/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace banner
{
	namespace
	{
		const s32 kNice = 69;

		// order mirrors BANNERS in tools/banner.py
		enum Kind
		{
			KindNice,
			KindCount,
		};

		// written by tools/banner.py
		struct Art
		{
			/* +0 */ HSD_ImageDesc* image;
			/* +4 */ u16* lut;
		};

		struct Banner
		{
			const char* name;
			bool (*earned)(s32 slot);
		};

		const char kFile[] = "IfMod.dat";
		const char kSymbol[] = "bannerArt";

		bool nice(s32 slot) { return Player_GetDamage(slot) == kNice; }

		const Banner kBanners[KindCount] =
		{
			{ "nice", nice },
		};

		HSD_Archive* g_archive;
		Art* g_art;

		bool standing(s32 slot) { return Player_GetPlayerSlotType(slot) != Gm_PKind_NA && Player_GetEntity(slot) != NULL && Player_GetStocks(slot) > 0 && !Player_GetMoreFlagsBit2(slot); }

		s32 pick()
		{
			for (s32 kind = 0; kind < KindCount; kind++)
			{
				for (s32 slot = 0; slot < Gm_Player_NumMax; slot++)
				{
					if (standing(slot) && kBanners[kind].earned(slot))
						return kind;
				}
			}

			return -1;
		}
	}

	void load()
	{
		// already freed with the last match heap
		g_archive = NULL;
		g_art = NULL;

		if (!versus::applies(gm_GetCurrentGameMode()))
			return;

		g_art = archive::open<Art>(kFile, kSymbol, g_archive);
	}

	void unload()
	{
		archive::close(g_archive);

		g_art = NULL;
	}

	void apply(HSD_GObj* gobj)
	{
		if (g_art == NULL || gobj == NULL)
			return;

		s32 kind = pick();
		if (kind < 0)
			return;

		HSD_JObj* jobj = gobj::model(gobj);
		HSD_TObj* tobj = jobj != NULL ? model::find(jobj) : NULL;
		if (tobj == NULL || tobj->tlut == NULL)
		{
			log::warn("banner found no game texture");
			return;
		}

		tobj->imagedesc = g_art[kind].image;
		tobj->tlut->lut = g_art[kind].lut;

		log::info("banner shows %s", kBanners[kind].name);
	}
}
