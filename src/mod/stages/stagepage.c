#include "stagepage.h"

#include "stagelist.h"
#include "stageprefs.h"
#include <dolphin/os.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/tobj.h>

/* mirrors StageListInfo in mnstagesel.c */
typedef struct modStagePage_Slot {
    /* +00 */ HSD_JObj* icon;
    /* +04 */ s32 cooldown;
    /* +08 */ u8 state;
    /* +09 */ u8 art;
    /* +0A */ u8 random;
    /* +0B */ u8 stkind;
    /* +0C */ f32 half_width;
    /* +10 */ f32 half_height;
    /* +14 */ f32 hover_x;
    /* +18 */ f32 hover_y;
} modStagePage_Slot;

enum {
    SLOT_STATE_HIDDEN,
    SLOT_STATE_LOCKED,
    SLOT_STATE_OPEN
};

enum {
    SLOTS_PER_PAGE = 22,
    SLOT_STAGES = 29,
    SLOT_RANDOM = 29,
    SLOT_NONE = 30
};

/* which display object carries the swapped art */
enum {
    NAME_DOBJ = 0,
    ICON_DOBJ = 1
};

#define PAGE_VANILLA 0
#define PAGE_BUTTON HSD_PAD_Z

static const char modStagePage_Vanilla[] = "Melee";

/* paired icon slots in reading order, each front row then the row under it */
static const u8 modStagePage_Order[SLOTS_PER_PAGE] = {
    0,  2,  4,  6,  8,  10, 1,  3,  5,  7,  9,
    11, 12, 14, 16, 18, 20, 13, 15, 17, 19, 21,
};

static modStagePage_Slot* modStagePage_slots;
/* vanilla icon art states and hidden bits held while a mod page shows */
static HSD_ImageDesc* modStagePage_icons[SLOTS_PER_PAGE];
static u8 modStagePage_states[SLOT_RANDOM];
static u32 modStagePage_hidden;
static u8 modStagePage_page;
static s32 modStagePage_first;
static s32 modStagePage_shown;
/* a stage drawn before the screen opens because force_stage_id is only s8 */
static s32 modStagePage_forced = MOD_STAGE_NONE;

s32 modStagePage_Pages(void)
{
    u8 mode = gm_GetCurrentGameMode();

    if (!modVsRules_AppliesMatch(mode)) {
        return 0;
    }
    return modStageList_Pages(SLOTS_PER_PAGE);
}

u8 modStagePage_Current(void)
{
    return modStagePage_page;
}

/* the group the page button turns to */
const char* modStagePage_NextName(void)
{
    s32 first;

    if (modStagePage_page == modStagePage_Pages()) {
        return modStagePage_Vanilla;
    }
    modStageList_Page(SLOTS_PER_PAGE, modStagePage_page, &first);
    return modStageList_PageName(first);
}

/* list index of the stage a slot shows on the open page */
static s32 modStagePage_StageAt(s32 slot)
{
    s32 i;

    if (modStagePage_page == PAGE_VANILLA) {
        return MOD_STAGE_NONE;
    }
    for (i = 0; i < modStagePage_shown; i++) {
        if (modStagePage_Order[i] == slot) {
            return modStagePage_first + i;
        }
    }
    return MOD_STAGE_NONE;
}

static HSD_TObj* modStagePage_TObj(HSD_JObj* jobj, s32 index)
{
    HSD_DObj* dobj;

    if (jobj == NULL) {
        return NULL;
    }
    for (dobj = jobj->u.dobj; dobj != NULL && index > 0; index--) {
        dobj = dobj->next;
    }
    if (dobj == NULL || dobj->mobj == NULL) {
        return NULL;
    }
    return dobj->mobj->tobj;
}

static void modStagePage_SetImage(HSD_TObj* tobj, HSD_ImageDesc* image)
{
    if (tobj != NULL && image != NULL) {
        tobj->imagedesc = image;
    }
}

static void modStagePage_SetHidden(HSD_JObj* jobj, bool hidden)
{
    if (hidden) {
        HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
    } else {
        HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);
    }
}

/* the vanilla slots keep their cursor boxes and only swap art and state */
static void modStagePage_Apply(void)
{
    modStagePage_Slot* slot;
    HSD_TObj* tobj;
    s32 i;

    modStagePage_hidden = 0;
    for (i = 0; i < SLOT_RANDOM; i++) {
        slot = &modStagePage_slots[i];
        modStagePage_states[i] = slot->state;
        if (slot->icon->flags & JOBJ_HIDDEN) {
            modStagePage_hidden |= 1U << i;
        }
        slot->state = SLOT_STATE_HIDDEN;
        modStagePage_SetHidden(slot->icon, true);
    }
    for (i = 0; i < SLOTS_PER_PAGE; i++) {
        slot = &modStagePage_slots[modStagePage_Order[i]];
        tobj = modStagePage_TObj(slot->icon, ICON_DOBJ);
        modStagePage_icons[i] = tobj != NULL ? tobj->imagedesc : NULL;
        if (i >= modStagePage_shown) {
            continue;
        }
        modStagePage_SetImage(tobj, modStageList_Icon(modStagePage_first + i));
        slot->state = SLOT_STATE_OPEN;
        modStagePage_SetHidden(slot->icon, false);
    }
}

/* the scene frees its objects on exit so only the slot table goes back then
 */
static void modStagePage_Restore(bool objects)
{
    modStagePage_Slot* slot;
    s32 i;

    for (i = 0; i < SLOT_RANDOM; i++) {
        slot = &modStagePage_slots[i];
        slot->state = modStagePage_states[i];
        if (objects) {
            modStagePage_SetHidden(slot->icon, (modStagePage_hidden >> i) & 1);
        }
    }
    for (i = 0; objects && i < SLOTS_PER_PAGE; i++) {
        slot = &modStagePage_slots[modStagePage_Order[i]];
        modStagePage_SetImage(modStagePage_TObj(slot->icon, ICON_DOBJ),
                              modStagePage_icons[i]);
    }
}

static void modStagePage_Show(u8 page)
{
    if (modStagePage_page != PAGE_VANILLA) {
        modStagePage_Restore(true);
    }
    modStagePage_page = page;
    if (modStagePage_page != PAGE_VANILLA) {
        modStagePage_shown = modStageList_Page(
            SLOTS_PER_PAGE, modStagePage_page - 1, &modStagePage_first);
        modStagePage_Apply();
    }
}

static s32 modStagePage_RandomStages(void)
{
    s32 count = 0;
    s32 i;

    if (modStagePage_Pages() == 0) {
        return 0;
    }
    for (i = 0; i < modStageList_Count(); i++) {
        if (modStagePrefs_InRandom(i)) {
            count++;
        }
    }
    return count;
}

static s32 modStagePage_VanillaStages(modStagePage_Slot* slots)
{
    s32 count = 0;
    s32 i;

    for (i = 0; i < SLOT_STAGES; i++) {
        if (gm_80164330(slots[i].random)) {
            count++;
        }
    }
    return count;
}

/* one draw over vanilla and mod stages alike and none when no mod stage is
 * in random */
static s32 modStagePage_Draw(modStagePage_Slot* slots)
{
    s32 mods = modStagePage_RandomStages();
    s32 vanilla;
    s32 pick;
    s32 i;

    if (mods == 0) {
        return MOD_STAGE_NONE;
    }
    vanilla = modStagePage_VanillaStages(slots);
    pick = HSD_Randi(vanilla + mods) - vanilla;
    for (i = 0; pick >= 0 && i < modStageList_Count(); i++) {
        if (modStagePrefs_InRandom(i) && pick-- == 0) {
            return i;
        }
    }
    return MOD_STAGE_NONE;
}

void modStagePage_Create(void* slots)
{
    modStagePage_slots = slots;
    modStagePage_page = PAGE_VANILLA;
    modStageList_Load();
    /* a mode with no mod pages never shows the art */
    modStageList_LoadArt(modStagePage_Pages() != 0);
}

/* the hover clears so the name tag reloads for the new page */
void modStagePage_Think(u32 trigger, bool busy, u8* hover)
{
    s32 pages = modStagePage_Pages();

    if (busy || pages == 0 || !(trigger & PAGE_BUTTON)) {
        return;
    }
    modStagePage_Show((modStagePage_page + 1) % (pages + 1));
    *hover = SLOT_NONE;
    sfxMove();
    OSReport("mod: stage select page %d of %d\n", modStagePage_page, pages);
}

void modStagePage_Name(HSD_JObj* jobj, s32 slot)
{
    s32 stage = modStagePage_StageAt(slot);

    if (stage == MOD_STAGE_NONE || jobj->child == NULL) {
        return;
    }
    modStagePage_SetImage(modStagePage_TObj(jobj->child->child, NAME_DOBJ),
                          modStageList_Banner(stage));
}

/* the stage a slot shows on the open page, MOD_STAGE_NONE when it cannot be
 * picked
 */
StKind modStagePage_Kind(s32 slot)
{
    s32 stage;

    if (slot >= SLOT_STAGES ||
        modStagePage_slots[slot].state < SLOT_STATE_OPEN)
    {
        return MOD_STAGE_NONE;
    }
    stage = modStagePage_StageAt(slot);
    if (stage != MOD_STAGE_NONE) {
        return modStageList_Kind(stage);
    }
    return modStagePage_slots[slot].stkind;
}

/* mod stages have no preview model */
u32 modStagePage_Preview(u32 slot)
{
    return modStagePage_page != PAGE_VANILLA ? SLOT_NONE : slot;
}

/* the cursor lands on the drawn stage so the page turns to show it */
bool modStagePage_Random(u8* hover)
{
    s32 stage = modStagePage_Draw(modStagePage_slots);

    if (stage == MOD_STAGE_NONE) {
        modStagePage_Show(PAGE_VANILLA);
        return false;
    }
    modStagePage_Show(modStageList_PageOf(SLOTS_PER_PAGE, stage) + 1);
    *hover = modStagePage_Order[stage - modStagePage_first];
    return true;
}

s32 modStagePage_ForceRandom(void* slots)
{
    modStagePage_Slot* table = slots;

    if (!modVsRules_AppliesMatch(gm_GetCurrentGameMode())) {
        return MOD_STAGE_NONE;
    }
    modStageList_Load();
    modStagePage_forced = modStagePage_Draw(table);
    if (modStagePage_forced == MOD_STAGE_NONE) {
        return MOD_STAGE_NONE;
    }
    return table[0].stkind;
}

void modStagePage_Close(SSSData* sss, s32 hover)
{
    s32 stage = modStagePage_StageAt(hover);

    if (sss->start_game && stage != MOD_STAGE_NONE) {
        sss->vs.start.rules.stkind = modStageList_Kind(stage);
        OSReport("mod: stage select picks stage %d\n", stage);
    }
    if (sss->start_game && modStagePage_forced != MOD_STAGE_NONE) {
        sss->vs.start.rules.stkind = modStageList_Kind(modStagePage_forced);
        OSReport("mod: random stage picks stage %d\n", modStagePage_forced);
    }
    modStagePage_forced = MOD_STAGE_NONE;
    if (modStagePage_page != PAGE_VANILLA) {
        modStagePage_Restore(false);
        modStagePage_page = PAGE_VANILLA;
    }
    modStageList_UnloadArt();
}
