#include "costumeart.h"

#include "costumeacc.h"
#include "costumelist.h"
#include <dolphin/dvd.h>
#include <dolphin/gx/GXEnum.h>
#include <dolphin/os.h>
#include <dolphin/os/OSCache.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmresult.h>
#include <melee/gm/types.h>
#include <melee/lb/lb_0195.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/pl/player.h>
#include <mod/core/archive.h>
#include <mod/core/heap.h>
#include <mod/core/model.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjuserdata.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define DOOR_COUNT 4
#define CSP_WIDTH 136
#define CSP_HEIGHT 188
#define CSP_COLORS 256
/* a C8 portrait then its RGB5A3 palette, both whole 32 byte blocks, so a
 * record is one disc read straight into texture memory */
#define CSP_PIXELS (CSP_WIDTH * CSP_HEIGHT)
#define CSP_RECORD (CSP_PIXELS + CSP_COLORS * (s32) sizeof(u16))
/* portraits the select screen keeps, more extra colors than this read on
 * demand */
#define PORTRAIT_MAX (DOOR_COUNT * 8)
/* ahead of the fighter preloads the select screen queues at priority 2, so a
 * portrait does not wait behind a whole character file */
#define PORTRAIT_PRIORITY 1
#define STOCK_SIZE 24
/* a stock gobj or the four results icons swap at most this many textures */
#define SWAP_MAX 16
/* results panel joint holding a player's own character icon */
#define RESULTS_ICON 7
/* the links the select screen frees when it hands over to another menu */
#define POOL_GOBJ_CLASS 4
#define POOL_GOBJ_LINK 5
#define POOL_GOBJ_PRIO 0x80

/* stock art written by tools/costumepack.py, one row per list row */
typedef struct modCostumeArt_Row {
    /* +0 */ HSD_ImageDesc* image;
    /* +4 */ HSD_TlutDesc* tlut;
} modCostumeArt_Row;

/* what a texture held before the draw so it is put back right after */
typedef struct modCostumeArt_Swap {
    HSD_TObj* tobj;
    HSD_Tlut* tlut;
    HSD_ImageDesc* image;
    void* lut;
    GXTlutFmt fmt;
    u16 count;
} modCostumeArt_Swap;

/* one portrait record in texture memory and the list rows it holds and
 * reads, the file comes first so a landed read leads back to its portrait */
typedef struct modCostumeArt_Portrait {
    DVDFileInfo file;
    HSD_ImageDesc image;
    HSD_TlutDesc tlut;
    modCostumeArt_Row art;
    volatile s8 row;
    volatile s8 reading;
} modCostumeArt_Portrait;

/* what a door shows, set every time the select screen picks its frame */
typedef struct modCostumeArt_DoorState {
    bool live;
    s8 row;
    u8 ckind;
    u8 joint;
} modCostumeArt_DoorState;

/* how much the doors want a portrait, lower is kept longer */
typedef enum modCostumeArt_Rank {
    Rank_Shown,
    Rank_Color,
    Rank_Stale,
    Rank_Free
} modCostumeArt_Rank;

/* results screen state, not in any header */
extern struct ResultsData lbl_8046DBE8;

static const char modCostumeArt_CspFile[] = "MnSlCoMd.dat";
static const char modCostumeArt_StockFile[] = "IfCoMd.dat";
static const char modCostumeArt_StockSymbol[] = "modCostumeStock";

static HSD_Archive* modCostumeArt_stockArchive;
static modCostumeArt_Row* modCostumeArt_stock;
static modCostumeArt_DoorState modCostumeArt_doors[DOOR_COUNT];
/* the doors share one pool, so two doors on one character share its
 * portraits */
static modCostumeArt_Portrait modCostumeArt_pool[PORTRAIT_MAX];
static s32 modCostumeArt_portraits;
static bool modCostumeArt_wanted;
static DVDFileInfo modCostumeArt_file;
static volatile s32 modCostumeArt_pending;
static volatile bool modCostumeArt_failed;
static bool modCostumeArt_done;
static modCostumeArt_Swap modCostumeArt_swaps[SWAP_MAX];
static s32 modCostumeArt_swapped;

/* the palette a texture uses this frame, a texture anim picks it by index */
static HSD_Tlut* modCostumeArt_Tlut(HSD_TObj* tobj)
{
    if (tobj->tluttbl != NULL && tobj->tlut_no != (u8) -1) {
        return tobj->tluttbl[tobj->tlut_no];
    }
    return tobj->tlut;
}

static void modCostumeArt_Apply(HSD_TObj* tobj, const modCostumeArt_Row* art)
{
    HSD_Tlut* tlut = modCostumeArt_Tlut(tobj);
    modCostumeArt_Swap* swap;

    if (tlut == NULL || modCostumeArt_swapped >= SWAP_MAX) {
        return;
    }
    swap = &modCostumeArt_swaps[modCostumeArt_swapped++];
    swap->tobj = tobj;
    swap->tlut = tlut;
    swap->image = tobj->imagedesc;
    swap->lut = tlut->lut;
    swap->fmt = tlut->fmt;
    swap->count = tlut->n_entries;
    tobj->imagedesc = art->image;
    tlut->lut = art->tlut->lut;
    tlut->fmt = art->tlut->fmt;
    tlut->n_entries = art->tlut->n_entries;
}

/* gx has the texture addresses once the draw returns, so the vanilla
 * pointers go back and no texture anim or free ever sees mod data */
static void modCostumeArt_Restore(void)
{
    while (modCostumeArt_swapped > 0) {
        modCostumeArt_Swap* swap =
            &modCostumeArt_swaps[--modCostumeArt_swapped];

        swap->tobj->imagedesc = swap->image;
        swap->tlut->lut = swap->lut;
        swap->tlut->fmt = swap->fmt;
        swap->tlut->n_entries = swap->count;
    }
}

static void modCostumeArt_Draw(HSD_GObj* gobj, intptr_t code)
{
    HSD_GObj_JObjCallback(gobj, code);
    modCostumeArt_Restore();
}

/* runs off the disc interrupt */
static void modCostumeArt_Landed(s32 result, DVDFileInfo* file)
{
    modCostumeArt_Portrait* portrait = (modCostumeArt_Portrait*) file;

    if (result == CSP_RECORD) {
        portrait->row = portrait->reading;
    } else {
        modCostumeArt_failed = true;
    }
    portrait->reading = -1;
    modCostumeArt_pending--;
}

static s32 modCostumeArt_Cached(s32 row)
{
    s32 i;

    for (i = 0; i < modCostumeArt_portraits; i++) {
        if (modCostumeArt_pool[i].row == row) {
            return i;
        }
    }
    return -1;
}

static modCostumeArt_Rank modCostumeArt_RankOf(s32 row)
{
    modCostumeArt_Rank rank = Rank_Stale;
    s32 door;

    if (row < 0) {
        return Rank_Free;
    }
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];

        if (!state->live) {
            continue;
        }
        if (state->row == row) {
            return Rank_Shown;
        }
        if (modCostumeList_Find(state->ckind, -1,
                                modCostumeList_Get(row)->slot) == row)
        {
            rank = Rank_Color;
        }
    }
    return rank;
}

/* the next row to read: a color a door shows, then the other extra colors
 * of the doors' characters, -1 when all of them are in */
static s32 modCostumeArt_Next(modCostumeArt_Rank* rank)
{
    s32 door;

    *rank = Rank_Shown;
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];

        if (state->live && state->row >= 0 &&
            modCostumeArt_Cached(state->row) < 0)
        {
            return state->row;
        }
    }
    *rank = Rank_Color;
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];
        u8 colors;
        u8 slot;

        if (!state->live) {
            continue;
        }
        colors = modCostumeList_Colors(state->ckind);
        for (slot = gm_GetNumCostumesForCKind(state->ckind); slot < colors;
             slot++)
        {
            s32 row = modCostumeList_Find(state->ckind, -1, slot);

            if (row >= 0 && modCostumeArt_Cached(row) < 0) {
                return row;
            }
        }
    }
    return -1;
}

/* the portrait the doors want least, a free one first */
static s32 modCostumeArt_Victim(modCostumeArt_Rank* rank)
{
    s32 victim = 0;
    s32 i;

    *rank = Rank_Shown;
    for (i = 0; i < modCostumeArt_portraits; i++) {
        modCostumeArt_Rank held =
            modCostumeArt_RankOf(modCostumeArt_pool[i].row);

        if (held > *rank) {
            *rank = held;
            victim = i;
        }
    }
    return victim;
}

/* starts the read of a list row into a portrait, false when refused */
static bool modCostumeArt_Read(modCostumeArt_Portrait* portrait, s32 row)
{
    bool enabled;
    bool started;

    portrait->file = modCostumeArt_file;
    portrait->row = -1;
    portrait->reading = row;
    DCInvalidateRange(portrait->image.image_ptr, CSP_RECORD);
    enabled = OSDisableInterrupts();
    started = DVDReadAsyncPrio(&portrait->file, portrait->image.image_ptr,
                               CSP_RECORD, row * CSP_RECORD,
                               modCostumeArt_Landed, PORTRAIT_PRIORITY);
    if (started) {
        modCostumeArt_pending++;
    }
    OSRestoreInterrupts(enabled);
    if (!started) {
        portrait->reading = -1;
        OSReport("mod: costume portrait %d read refused\n", row);
    }
    return started;
}

/* starts the read of the next portrait the doors want, one at a time */
static void modCostumeArt_Fetch(void)
{
    modCostumeArt_Rank wanted;
    modCostumeArt_Rank held;
    s32 victim;
    s32 row;

    if (modCostumeArt_pending != 0 || modCostumeArt_done) {
        return;
    }
    if (modCostumeArt_failed) {
        OSReport("mod: costume portrait read failed\n");
        modCostumeArt_failed = false;
        modCostumeArt_done = true;
        return;
    }
    row = modCostumeArt_Next(&wanted);
    if (row < 0) {
        modCostumeArt_done = true;
        return;
    }
    victim = modCostumeArt_Victim(&held);
    /* never trade a portrait for one wanted no more than it */
    if (held <= wanted ||
        !modCostumeArt_Read(&modCostumeArt_pool[victim], row))
    {
        modCostumeArt_done = true;
    }
}

static void modCostumeArt_Setup(modCostumeArt_Portrait* portrait, u8* record)
{
    portrait->row = -1;
    portrait->reading = -1;
    portrait->image.image_ptr = (HSD_ImageData*) record;
    portrait->image.width = CSP_WIDTH;
    portrait->image.height = CSP_HEIGHT;
    portrait->image.format = GX_TF_C8;
    portrait->image.mipmap = 0;
    portrait->image.minLOD = 0.0f;
    portrait->image.maxLOD = 0.0f;
    portrait->tlut.lut = (u16*) (record + CSP_PIXELS);
    portrait->tlut.fmt = GX_TL_RGB5A3;
    portrait->tlut.tlut_name = 0;
    portrait->tlut.n_entries = CSP_COLORS;
    portrait->art.image = &portrait->image;
    portrait->art.tlut = &portrait->tlut;
}

/* adds one free portrait to the pool, NULL when the heap has no room */
static modCostumeArt_Portrait* modCostumeArt_Grow(void)
{
    u8* record = modHeap_Alloc(CSP_RECORD);
    modCostumeArt_Portrait* portrait;

    if (record == NULL) {
        return NULL;
    }
    portrait = &modCostumeArt_pool[modCostumeArt_portraits++];
    modCostumeArt_Setup(portrait, record);
    return portrait;
}

/* every extra color of four different characters when the heap has that much
 * to spare and fewer when it does not */
static void modCostumeArt_Fill(void)
{
    s32 count = DOOR_COUNT * modCostumeList_Slots();

    if (count > PORTRAIT_MAX) {
        count = PORTRAIT_MAX;
    }
    while (modCostumeArt_portraits < count && modCostumeArt_Grow() != NULL) {
    }
    OSReport("mod: costume portraits %d of %d\n", modCostumeArt_portraits,
             count);
}

/* ends the reads still in flight and forgets the pool */
static void modCostumeArt_Drop(void)
{
    s32 door;
    s32 i;

    for (i = 0; i < modCostumeArt_portraits; i++) {
        if (modCostumeArt_pool[i].reading >= 0) {
            DVDCancel(&modCostumeArt_pool[i].file.cb);
        }
    }
    modCostumeArt_pending = 0;
    modCostumeArt_failed = false;
    modCostumeArt_done = false;
    modCostumeArt_wanted = false;
    modCostumeArt_portraits = 0;
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_doors[door].live = false;
        modCostumeArt_doors[door].row = -1;
    }
}

/* runs with the select screen's own objects so the rules and name entry
 * menus that replace it inside the scene get the whole heap back */
static void modCostumeArt_Release(void* pool)
{
    s32 count = modCostumeArt_portraits;
    s32 i;

    modCostumeArt_Drop();
    for (i = 0; i < count; i++) {
        modHeap_Free(modCostumeArt_pool[i].image.image_ptr);
    }
}

/* called every time the select screen is built, the pool waits until the
 * screen's own objects took their memory */
void modCostumeArt_OpenCss(void)
{
    HSD_GObj* gobj;
    s32 entry;

    modCostumeList_Load();
    modCostumeArt_Drop();
    entry = modCostumeList_Entry(modCostumeArt_CspFile);
    if (entry == -1 || !DVDFastOpen(entry, &modCostumeArt_file)) {
        return;
    }
    gobj = GObj_Create(POOL_GOBJ_CLASS, POOL_GOBJ_LINK, POOL_GOBJ_PRIO);
    GObj_InitUserData(gobj, POOL_GOBJ_CLASS, modCostumeArt_Release,
                      modCostumeArt_pool);
    modCostumeArt_wanted = true;
}

/* a list row the pool holds or is reading */
static bool modCostumeArt_Claimed(s32 row)
{
    s32 i;

    for (i = 0; i < modCostumeArt_portraits; i++) {
        if (modCostumeArt_pool[i].row == row ||
            modCostumeArt_pool[i].reading == row)
        {
            return true;
        }
    }
    return false;
}

/* called once the select screen is built and its doors picked their colors,
 * waits for the portraits they show so the first frame never draws the
 * vanilla ones, all queued at once so no fighter preload gets in between,
 * the other colors follow after the first draw */
void modCostumeArt_ReadyCss(void)
{
    s32 door;

    if (!modCostumeArt_wanted) {
        return;
    }
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];
        modCostumeArt_Portrait* portrait;

        if (!state->live || state->row < 0 ||
            modCostumeArt_Claimed(state->row))
        {
            continue;
        }
        portrait = modCostumeArt_Grow();
        if (portrait == NULL || !modCostumeArt_Read(portrait, state->row)) {
            break;
        }
    }
    while (modCostumeArt_pending != 0) {
        lb_800195D0();
    }
}

/* called when any scene ends, a soft reset included, so no read is still
 * writing into a record once the scene heap is gone */
void modCostumeArt_CloseCss(void)
{
    modCostumeArt_Drop();
    modCostumeAcc_Forget();
}

/* the portrait frame of the costume whose shape the door's color keeps */
u8 modCostumeArt_Door(s32 door, u8 joint, u8 ckind, u8 color)
{
    modCostumeArt_DoorState* state = &modCostumeArt_doors[door];
    s32 row = -1;

    if (modVsRules_AppliesMatch(gm_GetCurrentGameMode())) {
        row = modCostumeList_Find(ckind, -1, color);
    }
    if (!state->live || row != state->row || ckind != state->ckind) {
        modCostumeArt_done = false;
    }
    state->live = true;
    state->row = row;
    state->ckind = ckind;
    state->joint = joint;
    if (row < 0) {
        return modCostumeList_Icon(ckind, -1, color);
    }
    return modCostumeList_Get(row)->base;
}

void modCostumeArt_DrawCss(HSD_GObj* gobj, intptr_t code)
{
    HSD_JObj* root = HSD_GObjGetHSDObj(gobj);
    s32 door;

    if (modCostumeArt_wanted) {
        modCostumeArt_wanted = false;
        modCostumeArt_Fill();
    }
    if (modCostumeArt_portraits != 0) {
        modCostumeArt_Fetch();
    }
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];
        HSD_JObj* jobj;
        HSD_TObj* tobj;
        s32 portrait;

        if (!state->live || state->row < 0) {
            continue;
        }
        portrait = modCostumeArt_Cached(state->row);
        if (portrait < 0) {
            continue;
        }
        lb_80011E24(root, &jobj, state->joint, -1);
        tobj = jobj != NULL ? modModel_FindTObj(jobj) : NULL;
        if (tobj != NULL) {
            modCostumeArt_Apply(tobj, &modCostumeArt_pool[portrait].art);
        }
    }
    modCostumeArt_Draw(gobj, code);
}

/* read at hud create so a match does no disc read and again for the results
 * screen, the last match ends without a hud destroy and its heap is gone so
 * the old archive is dropped */
void modCostumeArt_LoadStocks(void)
{
    modCostumeArt_stockArchive = NULL;
    modCostumeArt_stock = NULL;
    if (!modVsRules_AppliesMatch(gm_GetCurrentGameMode())) {
        return;
    }
    if (modCostumeList_Entry(modCostumeArt_StockFile) == -1) {
        return;
    }
    modCostumeArt_stock =
        modArchive_Open(modCostumeArt_StockFile, modCostumeArt_StockSymbol,
                        &modCostumeArt_stockArchive);
}

void modCostumeArt_UnloadStocks(void)
{
    modArchive_Close(&modCostumeArt_stockArchive);
    modCostumeArt_stock = NULL;
}

static bool modCostumeArt_IsStock(HSD_TObj* tobj)
{
    HSD_ImageDesc* image = tobj->imagedesc;

    return image != NULL && image->width == STOCK_SIZE &&
           image->height == STOCK_SIZE && image->format == GX_TF_C4;
}

static void modCostumeArt_SwapStocks(HSD_JObj* jobj,
                                     const modCostumeArt_Row* art)
{
    HSD_DObj* dobj;
    HSD_JObj* child;

    for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next) {
        HSD_TObj* tobj = dobj->mobj != NULL ? dobj->mobj->tobj : NULL;

        if (tobj != NULL && modCostumeArt_IsStock(tobj)) {
            modCostumeArt_Apply(tobj, art);
        }
    }
    for (child = jobj->child; child != NULL; child = child->next) {
        modCostumeArt_SwapStocks(child, art);
    }
}

void modCostumeArt_DrawStock(HSD_GObj* gobj, intptr_t code, s32 player)
{
    s32 row;

    if (modCostumeArt_stock != NULL) {
        row = modCostumeList_Find(Player_GetPlayerCharacter(player),
                                  Player_80036394(player),
                                  Player_GetCostumeId(player));
        if (row >= 0) {
            modCostumeArt_SwapStocks(HSD_GObjGetHSDObj(gobj),
                                     &modCostumeArt_stock[row]);
        }
    }
    modCostumeArt_Draw(gobj, code);
}

void modCostumeArt_DrawResults(HSD_GObj* gobj, intptr_t code)
{
    struct ResultsData* data = &lbl_8046DBE8;
    s32 slot;

    for (slot = 0; modCostumeArt_stock != NULL && slot < 4; slot++) {
        struct MatchPlayerData* player = &data->x94->player_standings[slot];
        HSD_JObj* icon = data->player_data[slot].jobjs[RESULTS_ICON];
        s32 row;

        if (player->pkind == Gm_PKind_NA || icon == NULL) {
            continue;
        }
        row = modCostumeList_Find(player->ckind, player->ftkind,
                                  player->x3_u.x0.x3_b0);
        if (row >= 0) {
            modCostumeArt_SwapStocks(icon, &modCostumeArt_stock[row]);
        }
    }
    fn_80175038(gobj, code);
    modCostumeArt_Restore();
}
