#include "combo.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>
#include <string.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <dolphin/os.h>
#include <melee/ft/types.h>
#include <melee/if/ifall.h>
#include <melee/pl/player.h>
#include <melee/pl/types.h>

#define NO_PLAYER -1
/* the game has no move id for a grab, this one past its ids stands in */
#define MOVE_GRAB 0x100
/* a target out of its hit reaction this long has escaped, enough slack for a
 * follow up that lands just after the flinch ends */
#define COMBO_GRACE 12
#define COMBO_HOLD 90
/* older moves are only counted, the line has no room for them anyway */
#define COMBO_MOVES 16
#define COMBO_CHARS 24
#define TRIM_MARK ".."
#define POP_FRAMES 8
#define SHAKE_FRAMES 14

typedef struct MoveName {
    MotionRange ids;
    const char* name;
} MoveName;

/* the line runs hotter as the combo grows */
typedef struct ComboHeat {
    s32 hits;
    GXColor color;
} ComboHeat;

typedef struct ComboSlot {
    HudLine line;
    s32 stale_index;
    s32 victim;
    bool live;
    s32 hits;
    u16 moves[COMBO_MOVES];
    f32 start_percent;
    s32 damage;
    s32 free_frames;
    s32 hold;
    bool grabbed;
    bool swung;
    u16 swing_instance;
    u16 hit_instance;
    s32 pop;
    f32 pop_scale;
    s32 shake;
    f32 shake_size;
    s32 heat;
} ComboSlot;

/* the damage digits of IfAll.usd DmgNum reach 10.6 under the card origin */
static const f32 modCombo_Under = 10.6f;
static const f32 modCombo_Pad = 0.3f;
/* the glyph cells carry blank space on top so the line can tuck under */
static const f32 modCombo_Gap = -0.3f;

static GXColor modCombo_LiveColor = { 0xFF, 0xE0, 0x60, 0xFF };
static GXColor modCombo_DoneColor = { 0xF0, 0xF0, 0xF0, 0xFF };

static const ComboHeat modCombo_Heats[] = {
    { 1, { 0xFF, 0xE0, 0x60, 0xFF } },
    { 3, { 0xFF, 0xB0, 0x40, 0xFF } },
    { 5, { 0xFF, 0x70, 0x30, 0xFF } },
    { 8, { 0xFF, 0x40, 0x40, 0xFF } },
};

/* a fixed jitter so the shake adds no rng call, x then y per frame */
static const s8 modCombo_Jitter[][2] = {
    { 1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 0, 1 }, { 1, 0 }, { -1, 0 },
};

static const struct {
    f32 hit_pop;
    f32 heavy_pop;
    f32 finish_pop;
    /* one landed hit worth this much percent shakes the line */
    s32 heavy_damage;
    /* the shake reaches its full size at this much percent in one hit */
    s32 shake_damage;
    f32 shake_max;
    /* a finished combo this long or this strong gets the big pop */
    s32 big_hits;
    s32 big_damage;
} Feel = { 0.25f, 0.45f, 0.6f, 13, 30, 0.7f, 4, 40 };

/* the move ids the game tags every landed attack with, kirby's copied
 * neutral specials and cargo throws read as the move they stand for */
static const MoveName modCombo_MoveNames[] = {
    { { FtMoveId_Attack11, FtMoveId_Attack13 }, "JAB" },
    { { FtMoveId_Attack100, FtMoveId_Attack100 }, "RAPID JAB" },
    { { FtMoveId_AttackDash, FtMoveId_AttackDash }, "DASH ATK" },
    { { FtMoveId_AttackS3, FtMoveId_AttackS3 }, "FTILT" },
    { { FtMoveId_AttackHi3, FtMoveId_AttackHi3 }, "UTILT" },
    { { FtMoveId_AttackLw3, FtMoveId_AttackLw3 }, "DTILT" },
    { { FtMoveId_AttackS4, FtMoveId_AttackS4 }, "FSMASH" },
    { { FtMoveId_AttackHi4, FtMoveId_AttackHi4 }, "USMASH" },
    { { FtMoveId_AttackLw4, FtMoveId_AttackLw4 }, "DSMASH" },
    { { FtMoveId_AttackAirN, FtMoveId_AttackAirN }, "NAIR" },
    { { FtMoveId_AttackAirF, FtMoveId_AttackAirF }, "FAIR" },
    { { FtMoveId_AttackAirB, FtMoveId_AttackAirB }, "BAIR" },
    { { FtMoveId_AttackAirHi, FtMoveId_AttackAirHi }, "UAIR" },
    { { FtMoveId_AttackAirLw, FtMoveId_AttackAirLw }, "DAIR" },
    { { FtMoveId_SpecialN, FtMoveId_SpecialN }, "NEUTRAL B" },
    { { FtMoveId_SpecialS, FtMoveId_SpecialS }, "SIDE B" },
    { { FtMoveId_SpecialHi, FtMoveId_SpecialHi }, "UP B" },
    { { FtMoveId_SpecialLw, FtMoveId_SpecialLw }, "DOWN B" },
    { { FtMoveId_KbSpecialNMr, FtMoveId_KbSpecialNGk }, "NEUTRAL B" },
    { { FtMoveId_DownAttackU, FtMoveId_DownAttackD }, "GETUP ATK" },
    { { FtMoveId_CatchAttack, FtMoveId_CatchAttack }, "PUMMEL" },
    { { FtMoveId_ThrowF, FtMoveId_ThrowF }, "FTHROW" },
    { { FtMoveId_ThrowB, FtMoveId_ThrowB }, "BTHROW" },
    { { FtMoveId_ThrowHi, FtMoveId_ThrowHi }, "UTHROW" },
    { { FtMoveId_ThrowLw, FtMoveId_ThrowLw }, "DTHROW" },
    { { FtMoveId_CargoThrowF, FtMoveId_CargoThrowF }, "FTHROW" },
    { { FtMoveId_CargoThrowB, FtMoveId_CargoThrowB }, "BTHROW" },
    { { FtMoveId_CargoThrowHi, FtMoveId_CargoThrowHi }, "UTHROW" },
    { { FtMoveId_CargoThrowLw, FtMoveId_CargoThrowLw }, "DTHROW" },
    { { FtMoveId_CliffAttackSlow, FtMoveId_CliffAttackQuick }, "LEDGE ATK" },
    { { FtMoveId_SwordSwing1, FtMoveId_WarpStarFall }, "ITEM" },
    { { MOVE_GRAB, MOVE_GRAB }, "GRAB" },
};

static const MotionRange modCombo_DeadStates = {
    ftCo_MS_DeadDown, ftCo_MS_DeadUpFallHitCameraIce
};

static ComboSlot modCombo_Slots[HUD_PLAYERS];
/* each player's percent as of last frame, where a new combo's damage starts */
static f32 modCombo_Percents[HUD_PLAYERS];

bool modCombo_IsOn(void)
{
    return modDebugCfg_Get(ModSetting_Combo) != ModCombo_Off;
}

static const char* modCombo_Name(u16 move)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modCombo_MoveNames); i++) {
        if (modFighterState_InRange(&modCombo_MoveNames[i].ids, move)) {
            return modCombo_MoveNames[i].name;
        }
    }
    return "HIT";
}

/* n counts back from the newest move */
static const char* modCombo_Newest(ComboSlot* slot, s32 n)
{
    return modCombo_Name(slot->moves[(slot->hits - 1 - n) % COMBO_MOVES]);
}

/* a landed hit raises its target's percent that frame. a clank also reaches
 * the stale queue but deals nothing, so damage is the test. throws carry no
 * source player, which is why that only breaks ties */
static s32 modCombo_FindVictim(ComboSlot* slot, s32 attacker)
{
    s32 found = NO_PLAYER;
    Fighter* fp;
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        fp = i != attacker ? modFighterState_Get(i) : NULL;
        if (fp == NULL || fp->dmg.x1830_percent <= modCombo_Percents[i]) {
            continue;
        }
        if (i == slot->victim || fp->dmg.x18c4_source_ply == attacker) {
            return i;
        }
        if (found == NO_PLAYER) {
            found = i;
        }
    }
    return found;
}

/* gold while the combo runs, white once it is over */
static void modCombo_Tint(ComboSlot* slot, GXColor* color)
{
    if (slot->line.text != NULL) {
        modHud_LineColor(&slot->line, color);
    }
}

static void modCombo_Pop(ComboSlot* slot, f32 scale)
{
    slot->pop = POP_FRAMES;
    slot->pop_scale = scale;
}

/* heavy hits shake the line harder the more they dealt */
static void modCombo_Impact(ComboSlot* slot, s32 dealt)
{
    if (dealt < Feel.heavy_damage) {
        modCombo_Pop(slot, Feel.hit_pop);
        return;
    }
    modCombo_Pop(slot, Feel.heavy_pop);
    slot->shake = SHAKE_FRAMES;
    slot->shake_size =
        Feel.shake_max * MIN(dealt, Feel.shake_damage) / Feel.shake_damage;
}

static void modCombo_Heat(ComboSlot* slot)
{
    s32 heat = slot->heat;

    while (heat + 1 < ARRAY_SIZE(modCombo_Heats) &&
           slot->hits >= modCombo_Heats[heat + 1].hits)
    {
        heat++;
    }
    if (heat != slot->heat) {
        slot->heat = heat;
        modCombo_Tint(slot, (GXColor*) &modCombo_Heats[heat].color);
    }
}

static void modCombo_Land(ComboSlot* slot, Fighter* attacker, s32 victim,
                          u16 move)
{
    s32 before;

    slot->hit_instance = attacker->x206C_attack_instance;
    if (!slot->live || victim != slot->victim) {
        slot->live = true;
        slot->victim = victim;
        slot->hits = 0;
        slot->start_percent = modCombo_Percents[victim];
        slot->damage = 0;
        slot->heat = 0;
        modCombo_Tint(slot, &modCombo_LiveColor);
    }
    before = slot->damage;
    slot->moves[slot->hits % COMBO_MOVES] = move;
    slot->hits++;
    slot->damage = (s32) (modFighterState_Get(victim)->dmg.x1830_percent -
                          slot->start_percent);
    slot->free_frames = 0;
    modCombo_Impact(slot, slot->damage - before);
    modCombo_Heat(slot);
}

/* the game pushes a landed attack onto its owner's stale queue once, so a
 * multi hit move or a projectile reads as one move */
static void modCombo_TrackHits(ComboSlot* slot, s32 attacker)
{
    StaleMoveTable* table = Player_GetStaleMoveTableIndexPtr(attacker);
    s32 victim;
    u16 move;

    while (slot->stale_index != table->current_index) {
        move = table->StaleMoves[slot->stale_index].move_id;
        slot->stale_index =
            (slot->stale_index + 1) % ARRAY_SIZE(table->StaleMoves);
        victim = move != FtMoveId_None ? modCombo_FindVictim(slot, attacker)
                                       : NO_PLAYER;
        if (victim != NO_PLAYER) {
            modCombo_Land(slot, modFighterState_Get(attacker), victim, move);
        }
    }
}

/* a grab deals no damage, so it is read off the held fighter and lands on
 * the holder's combo */
static void modCombo_TrackGrab(ComboSlot* slot, s32 victim)
{
    Fighter* fp = modFighterState_Get(victim);
    Fighter* grabber = fp != NULL ? modFighterState_Grabber(fp) : NULL;
    bool grabbed = grabber != NULL && grabber->player_idx < HUD_PLAYERS;

    if (grabbed && !slot->grabbed) {
        modCombo_Land(&modCombo_Slots[grabber->player_idx], grabber, victim,
                      MOVE_GRAB);
    }
    slot->grabbed = grabbed;
}

static void modCombo_Finish(ComboSlot* slot, s32 attacker)
{
    slot->live = false;
    slot->hold = COMBO_HOLD;
    modCombo_Tint(slot, &modCombo_DoneColor);
    if (slot->hits >= Feel.big_hits || slot->damage >= Feel.big_damage) {
        modCombo_Pop(slot, Feel.finish_pop);
    }
    if (slot->hits > 1) {
        OSReport("mod: combo P%d %d hits %d%%\n", attacker + 1, slot->hits,
                 slot->damage);
    }
}

/* the game gives every action a fresh attack instance and keeps it across
 * the states of one move, so a swing is an instance that had hitboxes out.
 * one that ends with nothing landed is a miss and ends the combo, a shielded
 * or clanked hit included. a grab lands as the grabber's next action starts,
 * so holding someone counts as landed. projectiles are items and never swing
 */
static void modCombo_TrackMiss(ComboSlot* slot, s32 attacker)
{
    Fighter* fp = modFighterState_Get(attacker);
    bool missed;

    if (fp == NULL) {
        slot->swung = false;
        return;
    }
    if (fp->x206C_attack_instance != slot->swing_instance) {
        missed = slot->swung && slot->hit_instance != slot->swing_instance &&
                 fp->victim_gobj == NULL;
        slot->swing_instance = fp->x206C_attack_instance;
        slot->swung = false;
        if (missed && slot->live) {
            modCombo_Finish(slot, attacker);
        }
    }
    if (modFighterState_HitActive(fp)) {
        slot->swung = true;
    }
}

/* a combo is over at once when the target is gone or dead or the attacker is
 * hit back */
static bool modCombo_Cut(ComboSlot* slot, s32 attacker, Fighter* target)
{
    Fighter* fp = modFighterState_Get(attacker);

    return target == NULL ||
           modFighterState_InRange(&modCombo_DeadStates, target->motion_id) ||
           (fp != NULL && modFighterState_InHitstun(fp));
}

/* otherwise it lasts while the target is in what the hits left it in. low
 * percent hitstun ends before most follow ups come out, so the reaction
 * state is what counts and not the hitstun timer */
static void modCombo_TrackEnd(ComboSlot* slot, s32 attacker)
{
    Fighter* target;

    if (!slot->live) {
        if (slot->hold > 0) {
            slot->hold--;
        }
        return;
    }
    target = modFighterState_Get(slot->victim);
    if (modCombo_Cut(slot, attacker, target)) {
        modCombo_Finish(slot, attacker);
    } else if (modFighterState_Reeling(target)) {
        slot->free_frames = 0;
    } else if (++slot->free_frames >= COMBO_GRACE) {
        modCombo_Finish(slot, attacker);
    }
}

/* how many of the newest moves fit, leaving room for the trim mark while
 * older ones stay hidden */
static s32 modCombo_Fit(ComboSlot* slot, s32 budget)
{
    s32 stored = MIN(slot->hits, COMBO_MOVES);
    s32 used = 0;
    s32 len;
    s32 n;

    for (n = 0; n < stored; n++) {
        len = strlen(modCombo_Newest(slot, n)) + (n != 0 ? 1 : 0);
        if (used + len + (n + 1 < slot->hits ? (s32) strlen(TRIM_MARK) : 0) >
            budget)
        {
            break;
        }
        used += len;
    }
    return n;
}

/* the newest moves that fit, oldest first, with the damage once finished */
static void modCombo_Build(ComboSlot* slot, char* str)
{
    char damage[HUD_LINE_CHARS];
    s32 shown;
    s32 used;
    s32 n;

    damage[0] = '\0';
    if (!slot->live) {
        sprintf(damage, " %d%s", slot->damage, HUD_PERCENT);
    }
    shown = modCombo_Fit(slot, COMBO_CHARS - strlen(damage));
    used = sprintf(str, "%s", shown < slot->hits ? TRIM_MARK : "");
    for (n = shown - 1; n >= 0; n--) {
        used += sprintf(str + used, "%s%s", n != shown - 1 ? " " : "",
                        modCombo_Newest(slot, n));
    }
    strcpy(str + used, damage);
}

/* the pop eases back to normal size and the shake dies down with it */
static void modCombo_Animate(ComboSlot* slot, f32 x, f32 y)
{
    f32 pop =
        slot->pop_scale * slot->pop * slot->pop / (POP_FRAMES * POP_FRAMES);
    f32 size;
    const s8* jitter;

    if (slot->shake > 0) {
        size = slot->shake_size * slot->shake / SHAKE_FRAMES;
        jitter = modCombo_Jitter[slot->shake % ARRAY_SIZE(modCombo_Jitter)];
        x += jitter[0] * size;
        y += jitter[1] * size;
        slot->shake--;
    }
    if (slot->pop > 0) {
        slot->pop--;
    }
    modHud_LineScale(&slot->line, 1.0f + pop);
    modHud_LinePlace(&slot->line, x, y);
}

/* right under the damage percent, lifted back onto the screen when the card
 * sits too low for that */
static f32 modCombo_Y(f32 card_y)
{
    f32 half = modHud_LineHeight() / 2;
    f32 under = card_y - modCombo_Under - modCombo_Gap - half;

    return MAX(under, modHud_Bottom() + modCombo_Pad + half);
}

static void modCombo_Show(ComboSlot* slot, s32 hud_idx)
{
    char str[HUD_LINE_CHARS];
    Vec3* card = ifAll_GetPlayerHUDPosition(hud_idx);
    bool shown;

    if (slot->line.text == NULL) {
        return;
    }
    shown = modHud_PlayerVisible(hud_idx) && (slot->live || slot->hold > 0);
    modHud_LineShow(&slot->line, shown);
    if (!shown) {
        return;
    }
    modCombo_Build(slot, str);
    modCombo_Animate(slot, card->x, modCombo_Y(card->y));
    modHud_LineSet(&slot->line, str);
}

/* runs once per frame after the last slot so every hit reads the percents
 * from before it landed */
void modCombo_Update(s32 hud_idx)
{
    Fighter* fp;
    s32 i;

    if (hud_idx != HUD_PLAYERS - 1) {
        return;
    }
    for (i = 0; i < HUD_PLAYERS; i++) {
        if (modHud_PlayerInMatch(i) && modFighterState_Get(i) != NULL) {
            modCombo_TrackHits(&modCombo_Slots[i], i);
        }
        modCombo_TrackGrab(&modCombo_Slots[i], i);
    }
    for (i = 0; i < HUD_PLAYERS; i++) {
        modCombo_TrackMiss(&modCombo_Slots[i], i);
        modCombo_TrackEnd(&modCombo_Slots[i], i);
        fp = modFighterState_Get(i);
        if (fp != NULL) {
            modCombo_Percents[i] = fp->dmg.x1830_percent;
        }
    }
    for (i = 0; i < HUD_PLAYERS; i++) {
        modCombo_Show(&modCombo_Slots[i], i);
    }
}

void modCombo_Hide(void)
{
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        if (modCombo_Slots[i].line.text != NULL) {
            modHud_LineShow(&modCombo_Slots[i].line, false);
        }
    }
}

void modCombo_Create(void)
{
    ComboSlot* slot;
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        slot = &modCombo_Slots[i];
        slot->line.text = NULL;
        slot->line.shadow = NULL;
        slot->victim = NO_PLAYER;
        slot->live = false;
        slot->hits = 0;
        slot->hold = 0;
        slot->grabbed = false;
        slot->swung = false;
        slot->swing_instance = 0;
        slot->hit_instance = 0;
        slot->pop = 0;
        slot->shake = 0;
        slot->heat = 0;
        modCombo_Percents[i] = 0.0f;
        if (!modHud_PlayerInMatch(i)) {
            continue;
        }
        slot->stale_index = Player_GetStaleMoveTableIndexPtr(i)->current_index;
        modHud_LineCreateAligned(&slot->line, &modCombo_LiveColor,
                                 HudAlign_Center);
    }
}

void modCombo_Destroy(void)
{
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        modHud_LineFree(&modCombo_Slots[i].line);
    }
}
