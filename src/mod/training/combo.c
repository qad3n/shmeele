#include "combo.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include "config.h"
#include "fighter.h"
#include "hud.h"
#include <melee/ft/types.h>
#include <melee/if/ifall.h>
#include <melee/pl/player.h>
#include <melee/pl/types.h>
#include <mod/core/log.h>

// enough slack for a follow up that lands just after the flinch ends
#define kGrace 12
#define kHold 90
#define kPop 8
#define kShake 14
// the digits of DmgNum in IfAll.usd reach this far under the card origin
#define kUnder 10.6f
#define kPad 0.3f
// the glyph cells carry blank space on top so the line can tuck under
#define kGap (-0.3f)

typedef struct Heat
{
	s32 hits;
	GXColor color;
} Heat;

typedef struct Slot
{
	HudLine line;
	s32 stale;
	s32 victim;
	bool live;
	s32 hits;
	f32 percent;
	s32 damage;
	s32 idle;
	s32 hold;
	bool grabbed;
	bool swung;
	u16 swing;
	u16 hit;
	s32 pop;
	f32 scale;
	s32 shake;
	f32 size;
	s32 heat;
} Slot;

static GXColor g_done = { 0xF0, 0xF0, 0xF0, 0xFF };

static Heat g_heats[] = {
	{ 1, { 0xFF, 0xE0, 0x60, 0xFF } },
	{ 3, { 0xFF, 0xB0, 0x40, 0xFF } },
	{ 5, { 0xFF, 0x70, 0x30, 0xFF } },
	{ 8, { 0xFF, 0x40, 0x40, 0xFF } },
};

// a fixed table so the shake adds no rng call
static const s8 kJitter[][2] = {
	{ 1, -1 },
	{ -1, 1 },
	{ 1, 1 },
	{ -1, -1 },
	{ 0, 1 },
	{ 1, 0 },
	{ -1, 0 },
};

static const struct
{
	f32 hitPop;
	f32 heavyPop;
	f32 finishPop;
	s32 heavyDamage;
	s32 shakeDamage;
	f32 shakeMax;
	s32 bigHits;
	s32 bigDamage;
} kFeel = { 0.25f, 0.45f, 0.6f, 13, 30, 0.7f, 4, 40 };

static const MotionRange kDead = { ftCo_MS_DeadDown, ftCo_MS_DeadUpFallHitCameraIce };

static Slot g_slots[kHudPlayers];
static f32 g_percents[kHudPlayers];

// a clank also reaches the stale queue so damage is the test and throws carry no source player
static s32 find(Slot* slot, s32 attacker)
{
	s32 found = kFighterNobody;
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
	{
		Fighter* fighter = i != attacker ? modFighterFind(i) : NULL;

		if (fighter == NULL || fighter->dmg.x1830_percent <= g_percents[i])
			continue;
		if (i == slot->victim || fighter->dmg.x18c4_source_ply == attacker)
			return i;

		if (found == kFighterNobody)
			found = i;
	}

	return found;
}

static void tint(Slot* slot, GXColor* color)
{
	if (slot->line.text != NULL)
		modHudColor(&slot->line, color);
}

static void pop(Slot* slot, f32 scale)
{
	slot->pop = kPop;
	slot->scale = scale;
}

static void impact(Slot* slot, s32 dealt)
{
	if (dealt < kFeel.heavyDamage)
	{
		pop(slot, kFeel.hitPop);
		return;
	}

	pop(slot, kFeel.heavyPop);
	slot->shake = kShake;
	slot->size = kFeel.shakeMax * MIN(dealt, kFeel.shakeDamage) / kFeel.shakeDamage;
}

static void warm(Slot* slot)
{
	s32 heat = slot->heat;

	while (heat + 1 < ARRAY_SIZE(g_heats) && slot->hits >= g_heats[heat + 1].hits)
		heat++;

	if (heat != slot->heat)
	{
		slot->heat = heat;
		tint(slot, &g_heats[heat].color);
	}
}

static void tally(Slot* slot, Fighter* target) { slot->damage = (s32)(target->dmg.x1830_percent - slot->percent); }

static void land(Slot* slot, Fighter* attacker, s32 victim, s32 hits)
{
	s32 before;

	slot->hit = attacker->x206C_attack_instance;

	if (!slot->live || victim != slot->victim)
	{
		slot->live = true;
		slot->victim = victim;
		slot->hits = 0;
		slot->percent = g_percents[victim];
		slot->damage = 0;
		slot->heat = 0;
		tint(slot, &g_heats[0].color);
	}

	before = slot->damage;
	slot->hits += hits;
	tally(slot, modFighterFind(victim));
	slot->idle = 0;
	impact(slot, slot->damage - before);
	warm(slot);
}

// the game pushes a landed attack onto this queue once even for a multi hit move
static void trackHits(Slot* slot, s32 attacker)
{
	StaleMoveTable* table = Player_GetStaleMoveTableIndexPtr(attacker);

	while (slot->stale != table->current_index)
	{
		u16 move = table->StaleMoves[slot->stale].move_id;
		s32 victim;

		slot->stale = (slot->stale + 1) % ARRAY_SIZE(table->StaleMoves);
		victim = move != FtMoveId_None ? find(slot, attacker) : kFighterNobody;
		if (victim != kFighterNobody)
			land(slot, modFighterFind(attacker), victim, 1);
	}
}

// a grab deals no damage so it is read off the held fighter
static void trackGrab(Slot* slot, s32 victim)
{
	Fighter* fighter = modFighterFind(victim);
	Fighter* grabber = fighter != NULL ? modFighterGrabber(fighter) : NULL;
	bool grabbed = grabber != NULL && grabber->player_idx < kHudPlayers;

	if (grabbed && !slot->grabbed)
		land(&g_slots[grabber->player_idx], grabber, victim, 0);

	slot->grabbed = grabbed;
}

static void finish(Slot* slot, s32 attacker)
{
	slot->live = false;
	slot->hold = kHold;
	tint(slot, &g_done);

	if (slot->hits >= kFeel.bigHits || slot->damage >= kFeel.bigDamage)
		pop(slot, kFeel.finishPop);

	if (slot->hits > 1)
		modLogDebug("combo P%d %d hits %d%%", attacker + 1, slot->hits, slot->damage);
}

// a swing is an attack instance that had hitboxes out and the game keeps one across a whole move
static void trackMiss(Slot* slot, s32 attacker)
{
	Fighter* fighter = modFighterFind(attacker);

	if (fighter == NULL)
	{
		slot->swung = false;
		return;
	}

	if (fighter->x206C_attack_instance != slot->swing)
	{
		bool missed = slot->swung && slot->hit != slot->swing && fighter->victim_gobj == NULL;

		slot->swing = fighter->x206C_attack_instance;
		slot->swung = false;

		if (missed && slot->live)
			finish(slot, attacker);
	}

	if (modFighterAttacking(fighter))
		slot->swung = true;
}

static bool cut(Slot* slot, s32 attacker, Fighter* target)
{
	Fighter* fighter = modFighterFind(attacker);

	return target == NULL || modFighterWithin(&kDead, target->motion_id) || (fighter != NULL && modFighterFlinching(fighter));
}

// low percent hitstun ends before most follow ups so the reaction state is what counts
static void trackEnd(Slot* slot, s32 attacker)
{
	Fighter* target;

	if (!slot->live)
	{
		if (slot->hold > 0)
			slot->hold--;

		return;
	}

	target = modFighterFind(slot->victim);
	if (cut(slot, attacker, target))
	{
		finish(slot, attacker);
		return;
	}

	// later hits of a multi hit move never reach the stale queue
	tally(slot, target);

	if (modFighterReeling(target))
		slot->idle = 0;
	else if (++slot->idle >= kGrace)
		finish(slot, attacker);
}

static void build(Slot* slot, char* str)
{
	switch (slot->hits)
	{
		case 0:
			sprintf(str, "GRAB");
			break;

		case 1:
			sprintf(str, "1 HIT %d%s", slot->damage, kHudPercent);
			break;

		default:
			sprintf(str, "%d HIT COMBO %d%s", slot->hits, slot->damage, kHudPercent);
			break;
	}
}

static void animate(Slot* slot, f32 x, f32 y)
{
	f32 swell = slot->scale * slot->pop * slot->pop / (kPop * kPop);

	if (slot->shake > 0)
	{
		f32 size = slot->size * slot->shake / kShake;
		const s8* jitter = kJitter[slot->shake % ARRAY_SIZE(kJitter)];

		x += jitter[0] * size;
		y += jitter[1] * size;
		slot->shake--;
	}

	if (slot->pop > 0)
		slot->pop--;

	modHudScale(&slot->line, 1.0f + swell);
	modHudPlace(&slot->line, x, y);
}

static f32 lift(f32 card)
{
	f32 half = modHudHeight() / 2;
	f32 under = card - kUnder - kGap - half;

	return MAX(under, modHudBottom() + kPad + half);
}

static void show(Slot* slot, s32 player)
{
	char str[kHudChars];
	Vec3* card = ifAll_GetPlayerHUDPosition(player);
	bool shown;

	if (slot->line.text == NULL)
		return;

	shown = modHudVisible(player) && (slot->live || slot->hold > 0);
	modHudShow(&slot->line, shown);

	if (!shown)
		return;

	build(slot, str);
	animate(slot, card->x, lift(card->y));
	modHudWrite(&slot->line, str);
}

bool modComboOn(void) { return modConfigValue(ModSettingCombo) != ModComboOff; }

// waits for the last slot so every hit reads the percents from before it landed
void modComboUpdate(s32 player)
{
	s32 i;

	if (player != kHudPlayers - 1)
		return;

	for (i = 0; i < kHudPlayers; i++)
	{
		if (modHudPlaying(i) && modFighterFind(i) != NULL)
			trackHits(&g_slots[i], i);

		trackGrab(&g_slots[i], i);
	}

	for (i = 0; i < kHudPlayers; i++)
	{
		Fighter* fighter;

		trackMiss(&g_slots[i], i);
		trackEnd(&g_slots[i], i);
		fighter = modFighterFind(i);
		if (fighter != NULL)
			g_percents[i] = fighter->dmg.x1830_percent;
	}

	for (i = 0; i < kHudPlayers; i++)
		show(&g_slots[i], i);
}

void modComboHide(void)
{
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
	{
		if (g_slots[i].line.text != NULL)
			modHudShow(&g_slots[i].line, false);
	}
}

void modComboCreate(void)
{
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
	{
		Slot* slot = &g_slots[i];

		slot->line.text = NULL;
		slot->line.shadow = NULL;
		slot->victim = kFighterNobody;
		slot->live = false;
		slot->hits = 0;
		slot->hold = 0;
		slot->grabbed = false;
		slot->swung = false;
		slot->swing = 0;
		slot->hit = 0;
		slot->pop = 0;
		slot->shake = 0;
		slot->heat = 0;
		g_percents[i] = 0.0f;

		if (!modHudPlaying(i))
			continue;

		slot->stale = Player_GetStaleMoveTableIndexPtr(i)->current_index;
		modHudAdd(&slot->line, &g_heats[0].color, LabelAlignCenter);
	}
}

void modComboDestroy(void)
{
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
		modHudFree(&g_slots[i].line);
}
