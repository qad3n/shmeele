#include "stageload.h"

#include <stdio.h>

#include <melee/gr/granime.h>
#include <melee/gr/grdisplay.h>
#include <melee/gr/grmaterial.h>
#include <melee/gr/groldpupupu.h>
#include <melee/gr/ground.h>
#include <melee/gr/grtseak.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <mod/core/log.h>
#include <mod/rules/hazards.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/mobj.h>

// ground code reads one callback row per archive set and Dream Land has 9
#define kSets 9
#define kLights 0xC0000000
// the far pass draws before everything else
#define kSkyPass 2
#define kSkyRender (RENDER_ZMODE_ALWAYS | RENDER_NO_ZUPDATE)
#define kMapLink 3
#define kMapPrio 4

typedef struct Swap
{
	StageData* data;
	StageCallbacks* callbacks;
	Event on_init;
} Swap;

// tools/stagepack.py installs every stage under these names
static const char kFileFormat[] = "/GrMd%02d.dat";
static const char kTrackFormat[] = "md%02d_%d.hps";

static s32 g_preload = kStageNone;
static s32 g_current = kStageNone;
static s32 g_bgm = kStageNoBgm;
static u8 g_turn;
static char g_file[16];
static char g_track[16];
static Swap g_swap;
static StageCallbacks g_callbacks[kSets];

// tools/stagepack.py refuses a pack that changes any other base
static StageData* const kDescriptors[] = {
	&grOp_StageData,
	&grTSk_StageData,
};

static s32 pick(StKind kind)
{
	if (modStageListFind(kind) == NULL)
		return kStageNone;

	return modStageListIndex(kind);
}

static char* nameFile(s32 index)
{
	sprintf(g_file, kFileFormat, index);
	return g_file;
}

static StageData* findDescriptor(StKind base)
{
	GrKind grkind = Stage_8022519C(base);
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kDescriptors); i++)
	{
		if (kDescriptors[i]->grkind == grkind)
			return kDescriptors[i];
	}

	return NULL;
}

// the same draw setup as grOldPupupu_80211110
static void setupSky(Ground_GObj* gobj)
{
	Ground* ground = gobj->user_data;

	ground->x11_flags.b012 = kSkyPass;
	grMaterial_801C8858(gobj->hsd_obj, kSkyRender);
}

static void initAnim(Ground_GObj* gobj)
{
	Ground* ground = gobj->user_data;

	grAnime_801C8138(gobj, ground->map_id, 0);
}

static void initSky(Ground_GObj* gobj)
{
	initAnim(gobj);
	setupSky(gobj);
}

static void initColl(Ground_GObj* gobj)
{
	Ground* ground = gobj->user_data;

	Ground_InitMapColl(gobj->hsd_obj, ground->map_id);
	initAnim(gobj);
}

static void updateColl(Ground_GObj* gobj) { Ground_UpdateMapColl(gobj); }

// mirrors the map gobj setup every stage file does for its own table
static void create(s32 set)
{
	StageCallbacks* callbacks = &g_callbacks[set];
	Ground_GObj* gobj = Ground_GetStageGObj(set);
	Ground* ground;

	if (gobj == NULL)
	{
		modLogError("stage init has no gobj for set %d", set);
		return;
	}

	ground = gobj->user_data;
	ground->x8_callback = NULL;
	ground->xC_callback = NULL;
	GObj_SetupGXLink(gobj, grDisplay_801C5DB0, kMapLink, 0);
	callbacks->on_init(gobj);

	if (callbacks->gobj_proc != NULL)
		HSD_GObj_SetupProc(gobj, callbacks->gobj_proc, kMapPrio);
}

// replaces an in file init that only creates the map sets
static void initGeneric(void)
{
	const StageRow* row = modStageLoadCurrent();
	s32 set;

	if ((row->flags & kStageRespawn) != 0)
		stage_info.unk8C.b5 = true;

	for (set = 0; set < row->sets; set++)
		create(set);

	Ground_801C39C0();
	Ground_801C3BB4();
}

static void initBase(void)
{
	Ground_GObj* gobj;

	g_swap.on_init();
	gobj = Ground_GetMapGObj(modStageLoadCurrent()->sky);
	if (gobj == NULL)
	{
		modLogError("stage init has no sky set");
		return;
	}

	((Ground*)gobj->user_data)->x10_flags.b2 = 0;
	setupSky(gobj);
}

static void build(const StageRow* row)
{
	s32 set;

	for (set = 0; set < kSets; set++)
	{
		StageCallbacks* callbacks = &g_callbacks[set];

		// a set the pack's own init never binds may carry junk bind counts
		bool collision = (row->collision >> set) & 1;

		callbacks->on_init = initAnim;
		callbacks->gobj_proc = NULL;

		if (collision)
		{
			callbacks->on_init = initColl;
			callbacks->gobj_proc = updateColl;
		}
		else if (set == row->sky)
			callbacks->on_init = initSky;

		callbacks->callback1 = NULL;
		callbacks->callback3 = NULL;
		callbacks->x10.flags = set == row->lights ? kLights : 0;
	}
}

static void restore(void)
{
	if (g_swap.data == NULL)
		return;

	g_swap.data->callbacks = g_swap.callbacks;
	g_swap.data->on_init = g_swap.on_init;
	g_swap.data = NULL;
}

// ground code reads its descriptor so swapping words there needs no hook
static void replace(const StageRow* row)
{
	StageData* data;

	if (row->sets == 0 && row->sky == kStageNoSet)
		return;

	data = findDescriptor(row->base);
	if (data == NULL || row->sets > kSets)
	{
		modLogError("stage init cannot change base %d", row->base);
		return;
	}

	g_swap.data = data;
	g_swap.callbacks = data->callbacks;
	g_swap.on_init = data->on_init;

	if (row->sets != 0)
	{
		build(row);
		data->callbacks = g_callbacks;
		data->on_init = initGeneric;
		modLogDebug("stage init generic %d sets, sky %d, lights %d, collision %x", row->sets, row->sky, row->lights, row->collision);
	}
	else
	{
		data->on_init = initBase;
		modLogDebug("stage init base with sky %d", row->sky);
	}
}

// the game reads its id map and param rows with the base id
StKind modStageLoadBase(StKind kind)
{
	const StageRow* row = modStageListFind(kind);

	if (row != NULL)
		return row->base;

	if (modStageListIndex(kind) != kStageNone)
	{
		modLogError("stage %d is not in the stage list", kind);
		return St_Kind_Battle;
	}

	return kind;
}

StKind modStageLoadPreload(StKind kind)
{
	g_preload = pick(kind);
	return modStageLoadBase(kind);
}

StKind modStageLoadEnter(StKind kind)
{
	restore();
	g_current = pick(kind);
	if (g_current != kStageNone)
	{
		modLogInfo("stage load %s on base %d", nameFile(g_current), modStageLoadBase(kind));
		replace(modStageLoadCurrent());
	}

	modHazardsReport(modStageLoadBase(kind));
	return modStageLoadBase(kind);
}

// target tests spawn targets and items from map points
bool modStageLoadSpawns(void) { return g_current == kStageNone; }

const char* modStageLoadPreloadFile(const char* file)
{
	if (g_preload == kStageNone)
		return file;

	return nameFile(g_preload);
}

char* modStageLoadFile(char* file)
{
	if (g_current == kStageNone)
		return file;

	return nameFile(g_current);
}

const StageRow* modStageLoadCurrent(void) { return modStageListFind(modStageListKind(g_current)); }

s32 modStageLoadIndex(void) { return g_current; }

// the match scene starts the music last so a load line with no ready line is a load that hung
void modStageLoadReady(void)
{
	g_bgm = kStageNoBgm;

	if (modStageLoadCurrent() != NULL)
		modLogInfo("stage ready %s", nameFile(g_current));
}

void modStageLoadArmTrack(s32 bgm, s32 index, s32 track)
{
	sprintf(g_track, kTrackFormat, index, track);
	g_bgm = bgm;
}

// tracks take turns so the pick never touches the gameplay rng
void modStageLoadArmMusic(s32 bgm)
{
	const StageRow* row = modStageLoadCurrent();

	modStageLoadReady();

	if (row == NULL || row->tracks == 0)
		return;

	modStageLoadArmTrack(bgm, g_current, g_turn++ % row->tracks);
}

// one shot so the same bgm id plays its own file everywhere else
const char* modStageLoadTrack(s32 bgm, const char* file)
{
	bool armed = g_bgm == bgm;

	g_bgm = kStageNoBgm;

	if (!armed)
		return file;

	modLogInfo("stage music %s", g_track);
	return g_track;
}
