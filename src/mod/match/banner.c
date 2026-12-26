#include "banner.h"

#include <melee/pl/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/pl/player.h>
#include <mod/core/archive.h>
#include <mod/core/log.h>
#include <mod/core/model.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define kNicePercent 69

// order mirrors BANNERS in tools/banner.py
typedef enum Kind
{
	KindNice,
	KindCount,
} Kind;

// written by tools/banner.py so both sides share this layout
typedef struct Art
{
	/* +0 */ HSD_ImageDesc* image;
	/* +4 */ u16* lut;
} Art;

typedef struct Banner
{
	const char* name;
	bool (*earned)(s32 slot);
} Banner;

static const char kFile[] = "IfMod.dat";
static const char kSymbol[] = "modBannerArt";

static bool nice(s32 slot) { return Player_GetDamage(slot) == kNicePercent; }

static const Banner kBanners[KindCount] = {
	{ "nice", nice },
};

static HSD_Archive* g_archive;
static Art* g_art;

static bool standing(s32 slot) { return Player_GetPlayerSlotType(slot) != Gm_PKind_NA && Player_GetEntity(slot) != NULL && Player_GetStocks(slot) > 0 && !Player_GetMoreFlagsBit2(slot); }

static s32 pick(void)
{
	s32 kind;
	s32 slot;

	for (kind = 0; kind < KindCount; kind++)
	{
		for (slot = 0; slot < Gm_Player_NumMax; slot++)
		{
			if (standing(slot) && kBanners[kind].earned(slot))
				return kind;
		}
	}

	return -1;
}

void modBannerLoad(void)
{
	// the heap of the last match is already gone so its archive must not be freed
	g_archive = NULL;
	g_art = NULL;

	if (!modVsRulesApplies(gm_GetCurrentGameMode()))
		return;

	g_art = modArchiveOpen(kFile, kSymbol, &g_archive);
}

void modBannerUnload(void)
{
	modArchiveClose(&g_archive);
	g_art = NULL;
}

void modBannerApply(HSD_GObj* gobj)
{
	HSD_JObj* jobj;
	HSD_TObj* tobj;
	s32 kind;

	if (g_art == NULL || gobj == NULL)
		return;

	kind = pick();
	if (kind < 0)
		return;

	jobj = HSD_GObjGetHSDObj(gobj);
	tobj = jobj != NULL ? modModelFind(jobj) : NULL;
	if (tobj == NULL || tobj->tlut == NULL)
	{
		modLogWarn("banner found no game texture");
		return;
	}

	tobj->imagedesc = g_art[kind].image;
	tobj->tlut->lut = g_art[kind].lut;
	modLogInfo("banner shows %s", kBanners[kind].name);
}
