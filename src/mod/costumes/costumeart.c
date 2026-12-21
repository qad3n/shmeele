#include "costumeart.h"

#include "costumelist.h"
#include <dolphin/dvd.h>
#include <dolphin/gx/GXEnum.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSCache.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmresult.h>
#include <melee/gm/types.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/pl/player.h>
#include <mod/core/archive.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/initialize.h>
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
#define STOCK_SIZE 24
/* a stock gobj or the four results icons swap at most this many textures */
#define SWAP_MAX 16
/* results panel joint holding a player's own character icon */
#define RESULTS_ICON 7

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

/* a door keeps one portrait, read off the disc when its color changes */
typedef struct modCostumeArt_DoorState {
    /* first so the read callback gets back to its door */
    DVDFileInfo file;
    HSD_ImageDesc image;
    HSD_TlutDesc tlut;
    modCostumeArt_Row art;
    u8* record;
    volatile bool busy;
    volatile s8 loaded;
    s8 reading;
    s8 row;
    u8 joint;
} modCostumeArt_DoorState;

/* results screen state, not in any header */
extern struct ResultsData lbl_8046DBE8;

static const char modCostumeArt_CspFile[] = "MnSlCoMd.dat";
static const char modCostumeArt_StockFile[] = "IfCoMd.dat";
static const char modCostumeArt_StockSymbol[] = "modCostumeStock";

static HSD_Archive* modCostumeArt_stockArchive;
static modCostumeArt_Row* modCostumeArt_stock;
static modCostumeArt_DoorState modCostumeArt_doors[DOOR_COUNT];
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

static HSD_TObj* modCostumeArt_FindTObj(HSD_JObj* jobj)
{
    HSD_DObj* dobj;
    HSD_JObj* child;
    HSD_TObj* tobj;

    for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next) {
        if (dobj->mobj != NULL && dobj->mobj->tobj != NULL) {
            return dobj->mobj->tobj;
        }
    }
    for (child = jobj->child; child != NULL; child = child->next) {
        tobj = modCostumeArt_FindTObj(child);
        if (tobj != NULL) {
            return tobj;
        }
    }
    return NULL;
}

/* runs off the disc interrupt */
static void modCostumeArt_Landed(s32 result, DVDFileInfo* file)
{
    modCostumeArt_DoorState* state = (modCostumeArt_DoorState*) file;

    state->loaded = result == CSP_RECORD ? state->reading : -1;
    state->busy = false;
}

/* starts the read of the portrait a door wants, the door shows its base
 * costume's vanilla portrait until the record lands */
static void modCostumeArt_Read(modCostumeArt_DoorState* state)
{
    if (state->busy || state->row < 0 || state->row == state->loaded) {
        return;
    }
    state->loaded = -1;
    state->reading = state->row;
    state->busy = true;
    DCInvalidateRange(state->record, CSP_RECORD);
    if (!DVDReadAsync(&state->file, state->record, CSP_RECORD,
                      state->row * CSP_RECORD, modCostumeArt_Landed))
    {
        OSReport("mod: costume portrait %d read refused\n", state->row);
        state->busy = false;
        state->row = -1;
    }
}

/* called once per select screen, the records live on the screen's heap and
 * modCostumeArt_CloseCss has ended every read before that heap goes */
void modCostumeArt_OpenCss(void)
{
    s32 entry;
    u8* records = NULL;
    s32 door;

    modCostumeList_Load();
    entry = modCostumeList_Entry(modCostumeArt_CspFile);
    if (entry != -1) {
        records = OSAllocFromHeap(HSD_GetHeap(), DOOR_COUNT * CSP_RECORD);
        if (records == NULL) {
            OSReport("mod: costume portraits off, no memory\n");
        }
    }
    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];

        state->row = -1;
        state->loaded = -1;
        state->busy = false;
        state->record = NULL;
        if (records == NULL || !DVDFastOpen(entry, &state->file)) {
            continue;
        }
        state->record = records + door * CSP_RECORD;
        state->image.image_ptr = (HSD_ImageData*) state->record;
        state->image.width = CSP_WIDTH;
        state->image.height = CSP_HEIGHT;
        state->image.format = GX_TF_C8;
        state->image.mipmap = 0;
        state->image.minLOD = 0.0f;
        state->image.maxLOD = 0.0f;
        state->tlut.lut = (u16*) (state->record + CSP_PIXELS);
        state->tlut.fmt = GX_TL_RGB5A3;
        state->tlut.tlut_name = 0;
        state->tlut.n_entries = CSP_COLORS;
        state->art.image = &state->image;
        state->art.tlut = &state->tlut;
    }
}

/* called when any scene ends, a soft reset included, so no read is still
 * writing into a record once the scene heap is gone */
void modCostumeArt_CloseCss(void)
{
    s32 door;

    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];

        if (state->busy) {
            DVDCancel(&state->file.cb);
        }
        state->record = NULL;
        state->row = -1;
    }
}

/* the portrait frame of the costume whose shape the door's color keeps */
u8 modCostumeArt_Door(s32 door, u8 joint, u8 ckind, u8 color)
{
    s32 row = -1;

    if (modVsRules_AppliesMatch(gm_GetCurrentGameMode())) {
        row = modCostumeList_Find(ckind, -1, color);
    }
    modCostumeArt_doors[door].row = row;
    modCostumeArt_doors[door].joint = joint;
    if (row < 0) {
        return modCostumeList_Icon(ckind, -1, color);
    }
    return modCostumeList_Get(row)->base;
}

void modCostumeArt_DrawCss(HSD_GObj* gobj, intptr_t code)
{
    HSD_JObj* root = HSD_GObjGetHSDObj(gobj);
    s32 door;

    for (door = 0; door < DOOR_COUNT; door++) {
        modCostumeArt_DoorState* state = &modCostumeArt_doors[door];
        HSD_JObj* jobj;
        HSD_TObj* tobj;

        if (state->record == NULL) {
            continue;
        }
        modCostumeArt_Read(state);
        if (state->row < 0 || state->row != state->loaded) {
            continue;
        }
        lb_80011E24(root, &jobj, state->joint, -1);
        tobj = jobj != NULL ? modCostumeArt_FindTObj(jobj) : NULL;
        if (tobj != NULL) {
            modCostumeArt_Apply(tobj, &state->art);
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
