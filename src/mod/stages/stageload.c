#include "stageload.h"

#include <stdio.h>

#include <dolphin/os.h>
#include <melee/gr/granime.h>
#include <melee/gr/grdisplay.h>
#include <melee/gr/grmaterial.h>
#include <melee/gr/groldpupupu.h>
#include <melee/gr/ground.h>
#include <melee/gr/grtseak.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/mobj.h>

#define NO_BGM (-1)
/* ground code reads one callback row per archive set and Dream Land has 9 */
#define GENERIC_SETS 9
#define LIGHTS_AND_FOG 0xC0000000
/* the far background pass, drawn before everything else */
#define SKY_PASS 2
#define SKY_RENDER (RENDER_ZMODE_ALWAYS | RENDER_NO_ZUPDATE)
#define MAP_GX_LINK 3
#define MAP_PROC_PRIO 4

/* a base descriptor the stage in play runs on with some words replaced */
typedef struct modStageLoad_Swap {
    StageData* data;
    StageCallbacks* callbacks;
    Event on_init;
} modStageLoad_Swap;

/* tools/stagepack.py installs every stage under these names */
static const char modStageLoad_FileFormat[] = "/GrMd%02d.dat";
static const char modStageLoad_TrackFormat[] = "md%02d_%d.hps";

/* list indices of the stage being preloaded and of the stage in play */
static s32 modStageLoad_preload = MOD_STAGE_NONE;
static s32 modStageLoad_current = MOD_STAGE_NONE;
static s32 modStageLoad_bgm = NO_BGM;
static u8 modStageLoad_turn;
static char modStageLoad_file[16];
static char modStageLoad_track[16];
static modStageLoad_Swap modStageLoad_swap;
static StageCallbacks modStageLoad_Callbacks[GENERIC_SETS];

/* bases whose descriptor a pack may change, tools/stagepack.py checks it */
static StageData* const modStageLoad_Descriptors[] = {
    &grOp_StageData,
    &grTSk_StageData,
};

static s32 modStageLoad_Pick(StKind kind)
{
    if (modStageList_Find(kind) == NULL) {
        return MOD_STAGE_NONE;
    }
    return modStageList_Index(kind);
}

static char* modStageLoad_Name(s32 index)
{
    sprintf(modStageLoad_file, modStageLoad_FileFormat, index);
    return modStageLoad_file;
}

/* the game reads its id map and each archive's param rows with the base id */
StKind modStageLoad_Base(StKind kind)
{
    const modStageList_Row* row = modStageList_Find(kind);

    if (row != NULL) {
        return row->base;
    }
    if (modStageList_Index(kind) != MOD_STAGE_NONE) {
        OSReport("mod: stage %d is not in the stage list\n", kind);
        return St_Kind_Battle;
    }
    return kind;
}

StKind modStageLoad_Preload(StKind kind)
{
    modStageLoad_preload = modStageLoad_Pick(kind);
    return modStageLoad_Base(kind);
}

static StageData* modStageLoad_Descriptor(StKind base)
{
    GrKind grkind = Stage_8022519C(base);
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modStageLoad_Descriptors); i++) {
        if (modStageLoad_Descriptors[i]->grkind == grkind) {
            return modStageLoad_Descriptors[i];
        }
    }
    return NULL;
}

/* the same draw setup as an in-file copy of grOldPupupu_80211110 */
static void modStageLoad_Sky(Ground_GObj* gobj)
{
    Ground* gp = gobj->user_data;

    gp->x11_flags.b012 = SKY_PASS;
    grMaterial_801C8858(gobj->hsd_obj, SKY_RENDER);
}

static void modStageLoad_InitSky(Ground_GObj* gobj)
{
    Ground* gp = gobj->user_data;

    grAnime_801C8138(gobj, gp->map_id, 0);
    modStageLoad_Sky(gobj);
}

static void modStageLoad_InitAnim(Ground_GObj* gobj)
{
    Ground* gp = gobj->user_data;

    grAnime_801C8138(gobj, gp->map_id, 0);
}

static void modStageLoad_InitColl(Ground_GObj* gobj)
{
    Ground* gp = gobj->user_data;

    Ground_InitMapColl(gobj->hsd_obj, gp->map_id);
    grAnime_801C8138(gobj, gp->map_id, 0);
}

static void modStageLoad_UpdateColl(Ground_GObj* gobj)
{
    Ground_UpdateMapColl(gobj);
}

/* mirrors the map gobj setup every stage file does for its own table */
static void modStageLoad_Create(s32 set)
{
    StageCallbacks* callbacks = &modStageLoad_Callbacks[set];
    Ground_GObj* gobj = Ground_GetStageGObj(set);
    Ground* gp;

    if (gobj == NULL) {
        OSReport("mod: stage init has no gobj for set %d\n", set);
        return;
    }
    gp = gobj->user_data;
    gp->x8_callback = NULL;
    gp->xC_callback = NULL;
    GObj_SetupGXLink(gobj, grDisplay_801C5DB0, MAP_GX_LINK, 0);
    callbacks->on_init(gobj);
    if (callbacks->gobj_proc != NULL) {
        HSD_GObj_SetupProc(gobj, callbacks->gobj_proc, MAP_PROC_PRIO);
    }
}

/* replaces an m-ex in-file init, which only creates the map sets */
static void modStageLoad_InitGeneric(void)
{
    const modStageList_Row* row = modStageLoad_Current();
    s32 set;

    if (row->flags & MOD_STAGE_RESPAWN) {
        stage_info.unk8C.b5 = true;
    }
    for (set = 0; set < row->sets; set++) {
        modStageLoad_Create(set);
    }
    Ground_801C39C0();
    Ground_801C3BB4();
}

/* the base init as it is then its backdrop set drawn like Dream Land's */
static void modStageLoad_InitBase(void)
{
    Ground_GObj* gobj;

    modStageLoad_swap.on_init();
    gobj = Ground_GetMapGObj(modStageLoad_Current()->sky);
    if (gobj == NULL) {
        OSReport("mod: stage init has no sky set\n");
        return;
    }
    ((Ground*) gobj->user_data)->x10_flags.b2 = 0;
    modStageLoad_Sky(gobj);
}

static void modStageLoad_BuildCallbacks(const modStageList_Row* row)
{
    s32 set;

    for (set = 0; set < GENERIC_SETS; set++) {
        StageCallbacks* callbacks = &modStageLoad_Callbacks[set];
        /* a set the pack's own init never binds may carry junk bind counts */
        bool collision = (row->collision >> set) & 1;

        callbacks->on_init = modStageLoad_InitAnim;
        callbacks->gobj_proc = NULL;
        if (collision) {
            callbacks->on_init = modStageLoad_InitColl;
            callbacks->gobj_proc = modStageLoad_UpdateColl;
        } else if (set == row->sky) {
            callbacks->on_init = modStageLoad_InitSky;
        }
        callbacks->callback1 = NULL;
        callbacks->callback3 = NULL;
        callbacks->x10.flags = set == row->lights ? LIGHTS_AND_FOG : 0;
    }
}

static void modStageLoad_Restore(void)
{
    if (modStageLoad_swap.data == NULL) {
        return;
    }
    modStageLoad_swap.data->callbacks = modStageLoad_swap.callbacks;
    modStageLoad_swap.data->on_init = modStageLoad_swap.on_init;
    modStageLoad_swap.data = NULL;
}

/* like m-ex the pack replaces words of its base descriptor until the next
 * stage load so ground code needs no hook and vanilla stages see none */
static void modStageLoad_Replace(const modStageList_Row* row)
{
    StageData* data;

    if (row->sets == 0 && row->sky == MOD_STAGE_NO_SET) {
        return;
    }
    data = modStageLoad_Descriptor(row->base);
    if (data == NULL || row->sets > GENERIC_SETS) {
        OSReport("mod: stage init cannot change base %d\n", row->base);
        return;
    }
    modStageLoad_swap.data = data;
    modStageLoad_swap.callbacks = data->callbacks;
    modStageLoad_swap.on_init = data->on_init;
    if (row->sets != 0) {
        modStageLoad_BuildCallbacks(row);
        data->callbacks = modStageLoad_Callbacks;
        data->on_init = modStageLoad_InitGeneric;
        OSReport("mod: stage init generic %d sets, sky %d, lights %d, "
                 "collision %x\n",
                 row->sets, row->sky, row->lights, row->collision);
    } else {
        data->on_init = modStageLoad_InitBase;
        OSReport("mod: stage init base with sky %d\n", row->sky);
    }
}

StKind modStageLoad_Enter(StKind kind)
{
    modStageLoad_Restore();
    modStageLoad_current = modStageLoad_Pick(kind);
    if (modStageLoad_current != MOD_STAGE_NONE) {
        OSReport("mod: stage load %s on base %d\n",
                 modStageLoad_Name(modStageLoad_current),
                 modStageLoad_Base(kind));
        modStageLoad_Replace(modStageLoad_Current());
    }
    return modStageLoad_Base(kind);
}

/* target tests spawn targets and items from map points, mod stages do not */
bool modStageLoad_Spawns(void)
{
    return modStageLoad_current == MOD_STAGE_NONE;
}

const char* modStageLoad_PreloadFile(const char* file)
{
    if (modStageLoad_preload == MOD_STAGE_NONE) {
        return file;
    }
    return modStageLoad_Name(modStageLoad_preload);
}

char* modStageLoad_File(char* file)
{
    if (modStageLoad_current == MOD_STAGE_NONE) {
        return file;
    }
    return modStageLoad_Name(modStageLoad_current);
}

const modStageList_Row* modStageLoad_Current(void)
{
    return modStageList_Find(modStageList_Kind(modStageLoad_current));
}

/* list index of the stage in play, -1 on a vanilla stage */
s32 modStageLoad_Index(void)
{
    return modStageLoad_current;
}

/* the match scene starts the music last, so a load line with no ready line
 * after it is a load that hung */
void modStageLoad_Ready(void)
{
    modStageLoad_bgm = NO_BGM;
    if (modStageLoad_Current() != NULL) {
        OSReport("mod: stage ready %s\n",
                 modStageLoad_Name(modStageLoad_current));
    }
}

/* the next start of bgm plays track of stage index instead */
void modStageLoad_ArmTrack(s32 bgm, s32 index, s32 track)
{
    sprintf(modStageLoad_track, modStageLoad_TrackFormat, index, track);
    modStageLoad_bgm = bgm;
}

/* tracks take turns so the pick never touches the gameplay rng */
void modStageLoad_ArmMusic(s32 bgm)
{
    const modStageList_Row* row = modStageLoad_Current();

    modStageLoad_Ready();
    if (row == NULL || row->tracks == 0) {
        return;
    }
    modStageLoad_ArmTrack(bgm, modStageLoad_current,
                          modStageLoad_turn++ % row->tracks);
}

/* one shot so the same bgm id plays its own file everywhere else */
const char* modStageLoad_Track(s32 bgm, const char* file)
{
    bool armed = modStageLoad_bgm == bgm;

    modStageLoad_bgm = NO_BGM;
    if (!armed) {
        return file;
    }
    OSReport("mod: stage music %s\n", modStageLoad_track);
    return modStageLoad_track;
}
