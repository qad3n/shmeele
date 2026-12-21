#include "ledgeinfo.h"

#include <stdio.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/types.h>

/* how long a refused grab stays on screen */
#define TAKEN_FRAMES 60

typedef struct LedgeSlot {
    bool was_taken;
    s32 taken_frames;
} LedgeSlot;

static LedgeSlot modLedgeInfo_Slots[HUD_PLAYERS];

bool modLedgeInfo_IsOn(void)
{
    return modDebugCfg_Get(ModSetting_LedgeInfo) != ModLedgeInfo_Off;
}

/* the ledge and respawn give timed protection, rolls and dodges give it
 * through their script with no timer to show */
static s32 modLedgeInfo_Protection(Fighter* fp, char* str)
{
    s32 frames = modFighterState_IntangibleLeft(fp);

    if (frames > 0) {
        return sprintf(str, "INTANG %d", frames);
    }
    frames = modFighterState_InvincibleLeft(fp);
    if (frames > 0) {
        return sprintf(str, "INVINC %d", frames);
    }
    if (modFighterState_ScriptIntangible(fp)) {
        return sprintf(str, "INTANG");
    }
    return 0;
}

/* a refused grab is an event, the game keeps its flag until landing */
static s32 modLedgeInfo_Note(LedgeSlot* slot, Fighter* fp, char* str)
{
    s32 frames;

    if (slot->taken_frames > 0) {
        return sprintf(str, "LEDGE TAKEN");
    }
    frames = modFighterState_HangLeft(fp);
    if (frames != NO_FRAMES) {
        return sprintf(str, "DROP %d", frames);
    }
    frames = modFighterState_RegrabLeft(fp);
    if (frames > 0 && fp->ground_or_air == GA_Air) {
        return sprintf(str, "REGRAB %d", frames);
    }
    return 0;
}

/* the taken flag is an edge, so it is tracked every frame */
void modLedgeInfo_Update(s32 hud_idx)
{
    LedgeSlot* slot = &modLedgeInfo_Slots[hud_idx];
    Fighter* fp = modFighterState_Get(hud_idx);
    bool taken;

    if (fp == NULL) {
        return;
    }
    taken = modFighterState_LedgeTaken(fp);
    if (taken && !slot->was_taken) {
        slot->taken_frames = TAKEN_FRAMES;
    } else if (slot->taken_frames > 0) {
        slot->taken_frames--;
    }
    slot->was_taken = taken;
}

/* protection first then the ledge note, both only when they say something */
bool modLedgeInfo_Status(s32 hud_idx, char* str)
{
    LedgeSlot* slot = &modLedgeInfo_Slots[hud_idx];
    Fighter* fp = modFighterState_Get(hud_idx);
    char note[HUD_LINE_CHARS];
    s32 used;

    if (fp == NULL) {
        return false;
    }
    used = modLedgeInfo_Protection(fp, str);
    if (modLedgeInfo_Note(slot, fp, note) != 0) {
        sprintf(str + used, "%s%s", used != 0 ? " " : "", note);
        return true;
    }
    return used != 0;
}

void modLedgeInfo_Create(void)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modLedgeInfo_Slots); i++) {
        modLedgeInfo_Slots[i].was_taken = false;
        modLedgeInfo_Slots[i].taken_frames = 0;
    }
}
