#include "launch.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <math.h>
#include <stdio.h>

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "hud.h"
#include "shapes.h"
#include <melee/ft/fighter.h>
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/lb/types.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/gobj.h>

#define kHold 90
#define kNone (-1)
// these two angles are rules the game resolves on contact and not directions
#define kSakurai 361
#define kOutward 362
#define kLength 7.0f
#define kMark 1.6f

typedef struct Slot
{
	Flight plain;
	bool compared;
	bool stunned;
	bool crouched;
	s32 motion;
	s32 knockback;
	s32 angle;
	s32 di;
	s32 hold;
	f32 hitlag;
} Slot;

static const MotionRange kCrouch = { ftCo_MS_Squat, ftCo_MS_SquatWait };

static const ShapeStyle kPlain = { { 0 }, { 0xB0, 0xB0, 0xB0, 0xFF }, 1.4f, 0.7f };
static const ShapeStyle kLimit = { { 0 }, { 0x60, 0xB0, 0xFF, 0xFF }, 1.4f, 0.7f };
static const ShapeStyle kArrow = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.8f, 1.0f };

// rows in FlightEnd order
static const ShapeStyle kPaths[] = {
	{ { 0x40, 0xFF, 0x60, 0xE0 }, { 0x40, 0xFF, 0x60, 0xFF }, 2.4f, 1.0f },
	{ { 0xFF, 0xD8, 0x30, 0xE0 }, { 0xFF, 0xD8, 0x30, 0xFF }, 2.4f, 1.0f },
	{ { 0xFF, 0x30, 0x30, 0xE0 }, { 0xFF, 0x30, 0x30, 0xFF }, 2.4f, 1.0f },
};

static Slot g_slots[kHudPlayers];
static Flight g_flight;

static bool full(void) { return modConfigValue(ModSettingLaunch) == ModLaunchFull; }

static void begin(Slot* slot, Fighter* fighter)
{
	const Vec3* launch = &fighter->x8c_kb_vel;

	slot->crouched = modFighterWithin(&kCrouch, slot->motion);
	// the other knockback fields are already cleared by the hit's motion change
	slot->knockback = (s32)fighter->dmg.x18d8.kb_applied1;
	slot->angle = (s32)MTXRadToDeg(atan2f(launch->y, ABS(launch->x)));
	slot->di = 0;
	slot->compared = false;
	modLogDebug("launch P%d knockback %d angle %d", fighter->player_idx + 1, slot->knockback, slot->angle);
}

static void drawEnd(Flight* flight, Fighter* fighter)
{
	const ShapeStyle* style = &kPaths[flight->end];
	Vec3 mark;

	modFlightMiddle(flight, flight->count - 1, fighter, &mark);

	if (flight->end == FlightEndDead)
		modShapesCross(&mark, kMark, style);
	else
		modShapesCapsule(&mark, &mark, NULL, 0.5f * kMark, style);
}

static void draw(Fighter* fighter)
{
	bool pending = modFlightPending(fighter);
	Slot* slot = !fighter->is_sub_fighter && fighter->player_idx < kHudPlayers ? &g_slots[fighter->player_idx] : NULL;

	if (pending && full())
	{
		modFlightPredict(fighter, modFlightLimit(), false, &g_flight);
		modFlightDraw(&g_flight, fighter, &kLimit);
		modFlightPredict(fighter, -modFlightLimit(), false, &g_flight);
		modFlightDraw(&g_flight, fighter, &kLimit);
	}

	if (slot != NULL && slot->compared)
		modFlightDraw(&slot->plain, fighter, &kPlain);

	modFlightHeld(fighter, &g_flight);
	modFlightDraw(&g_flight, fighter, &kPaths[g_flight.end]);
	drawEnd(&g_flight, fighter);
}

static Fighter* aim(Fighter* attacker)
{
	Fighter* found = NULL;
	f32 nearest = 0.0f;
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		Fighter* fighter = GET_FIGHTER(gobj);
		f32 gap = ABS(fighter->cur_pos.x - attacker->cur_pos.x);

		if (fighter->player_idx == attacker->player_idx || !modFighterTouchable(fighter))
			continue;

		if (found == NULL || gap < nearest)
		{
			found = fighter;
			nearest = gap;
		}
	}

	return found;
}

static void drawArrow(HitCapsule* hit, f32 angle, bool right) { modShapesArrow(&hit->x4C, right ? angle : M_PI_F - angle, kLength, &kArrow); }

// the game sends a target away from the attacker's position whichever way it faces
static void drawAngles(Fighter* fighter)
{
	Fighter* target = aim(fighter);
	bool right = target != NULL ? target->cur_pos.x > fighter->cur_pos.x : fighter->facing_dir > 0.0f;
	s32 i;

	for (i = 0; i < ARRAY_SIZE(fighter->x914); i++)
	{
		HitCapsule* hit = &fighter->x914[i];
		bool sends = hit->element != HitElement_Catch && hit->element != HitElement_Inert && hit->kb_angle != kOutward;

		if (!modFighterLive(hit) || !sends)
			continue;

		if (hit->kb_angle != kSakurai)
		{
			drawArrow(hit, MTXDegToRad(hit->kb_angle), right);
			continue;
		}

		// a grounded target slides flat until the knockback is strong enough
		if (target != NULL && target->ground_or_air == GA_Ground)
		{
			drawArrow(hit, 0.0f, right);
			drawArrow(hit, MTXDegToRad(p_ftCommonData->x148), right);
		}
		else
			drawArrow(hit, p_ftCommonData->x144_radians, right);
	}
}

bool modLaunchOn(void) { return modConfigValue(ModSettingLaunch) != ModLaunchOff; }

void modLaunchUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterFind(player);
	bool stunned;
	f32 hitlag;

	if (fighter == NULL)
	{
		slot->stunned = false;
		slot->hold = 0;
		return;
	}

	stunned = modFighterHitstun(fighter) != kFighterNone;
	hitlag = fighter->dmg.x195c_hitlag_frames;

	// fresh hitlag marks every hit of a combo and a throw has none
	if (stunned && (!slot->stunned || hitlag > slot->hitlag))
		begin(slot, fighter);

	if (stunned && modFlightPending(fighter))
	{
		slot->di = (s32)MTXRadToDeg(ABS(modFlightDi(fighter)));

		if (modFlightLaunched(fighter))
		{
			modFlightPredict(fighter, 0.0f, false, &slot->plain);
			slot->compared = true;
		}
	}

	if (stunned)
		slot->hold = kHold;
	else if (slot->hold > 0)
		slot->hold--;

	slot->stunned = stunned;
	slot->hitlag = hitlag;
	slot->motion = fighter->motion_id;
}

bool modLaunchStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	s32 used;

	if (slot->hold == 0)
		return false;

	used = sprintf(str, "KB %d ANG %d", slot->knockback, slot->angle);

	if (slot->di != 0)
		used += sprintf(str + used, " DI %d", slot->di);

	if (slot->crouched)
		sprintf(str + used, " CC");

	return true;
}

void modLaunchDraw(void)
{
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		Fighter* fighter = GET_FIGHTER(gobj);

		if (!modFighterTouchable(fighter))
			continue;

		if (full())
			drawAngles(fighter);

		if (modFlightLaunched(fighter))
			draw(fighter);
	}
}

void modLaunchCreate(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		Slot* slot = &g_slots[i];

		slot->compared = false;
		slot->stunned = false;
		slot->motion = kNone;
		slot->hold = 0;
		slot->hitlag = 0.0f;
	}
}
