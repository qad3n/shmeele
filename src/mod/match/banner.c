#include "banner.h"

#include <melee/pl/forward.h>

#include <dolphin/os.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/pl/player.h>
#include <mod/core/archive.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define NICE_PERCENT 69

/* order mirrors BANNERS in tools/banner.py */
typedef enum modBanner_Kind {
    BANNER_NICE,
    BANNER_COUNT,
} modBanner_Kind;

/* written by tools/banner.py so both sides share this layout */
typedef struct modBanner_Art {
    /* +0 */ HSD_ImageDesc* image;
    /* +4 */ u16* lut; /* replaces the entries of the Game! palette */
} modBanner_Art;

typedef struct modBanner_Row {
    const char* name;
    bool (*earned)(s32 slot);
} modBanner_Row;

static bool modBanner_IsNice(s32 slot);

static const char modBanner_File[] = "IfMod.dat";
static const char modBanner_Symbol[] = "modBannerArt";

static const modBanner_Row modBanner_Rows[BANNER_COUNT] = {
    { "nice", modBanner_IsNice },
};

static HSD_Archive* modBanner_archive;
static modBanner_Art* modBanner_art;

static bool modBanner_IsNice(s32 slot)
{
    return Player_GetDamage(slot) == NICE_PERCENT;
}

/* read at hud create so the end of the match does no disc read */
void modBanner_Load(void)
{
    /* the last match ends without a hud destroy and its heap is gone, so the
     * old archive must not be freed */
    modBanner_archive = NULL;
    modBanner_art = NULL;
    if (!modVsRules_Applies(gm_GetCurrentGameMode())) {
        return;
    }
    modBanner_art =
        modArchive_Open(modBanner_File, modBanner_Symbol, &modBanner_archive);
}

void modBanner_Unload(void)
{
    modArchive_Close(&modBanner_archive);
    modBanner_art = NULL;
}

/* a player still standing with a percent the hud shows */
static bool modBanner_Standing(s32 slot)
{
    return Player_GetPlayerSlotType(slot) != Gm_PKind_NA &&
           Player_GetEntity(slot) != NULL && Player_GetStocks(slot) > 0 &&
           !Player_GetMoreFlagsBit2(slot);
}

/* first row any standing player earned, or -1 */
static s32 modBanner_Pick(void)
{
    s32 kind;
    s32 slot;

    for (kind = 0; kind < BANNER_COUNT; kind++) {
        for (slot = 0; slot < Gm_Player_NumMax; slot++) {
            if (modBanner_Standing(slot) && modBanner_Rows[kind].earned(slot))
            {
                return kind;
            }
        }
    }
    return -1;
}

static HSD_TObj* modBanner_FindTObj(HSD_JObj* jobj)
{
    HSD_DObj* dobj;
    HSD_TObj* tobj;

    for (; jobj != NULL; jobj = jobj->next) {
        for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next) {
            if (dobj->mobj != NULL && dobj->mobj->tobj != NULL) {
                return dobj->mobj->tobj;
            }
        }
        tobj = modBanner_FindTObj(jobj->child);
        if (tobj != NULL) {
            return tobj;
        }
    }
    return NULL;
}

/* the banner keeps the Game! model, animation, timing and voice and only
 * swaps the texture of this one instance */
void modBanner_Apply(HSD_GObj* gobj)
{
    HSD_TObj* tobj;
    s32 kind;

    if (modBanner_art == NULL || gobj == NULL) {
        return;
    }
    kind = modBanner_Pick();
    if (kind < 0) {
        return;
    }
    tobj = modBanner_FindTObj(HSD_GObjGetHSDObj(gobj));
    if (tobj == NULL || tobj->tlut == NULL) {
        OSReport("mod: banner found no game texture\n");
        return;
    }
    tobj->imagedesc = modBanner_art[kind].image;
    tobj->tlut->lut = modBanner_art[kind].lut;
    OSReport("mod: banner shows %s\n", modBanner_Rows[kind].name);
}
