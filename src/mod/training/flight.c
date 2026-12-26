#include "flight.h"

#include <melee/mp/forward.h>

#include <math.h>

#include "fighterstate.h"
#include <melee/ft/fighter.h>
#include <melee/ft/ft_0DF1.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
#include <melee/ft/types.h>
#include <melee/gr/stage.h>
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>

// the first frame is tested alone since asdi can land before the launch rises
#define kStride 3
#define kFrames ((kFlightPoints - 2) * kStride)
#define kNoKnockback 0.00001f
// a grounded launch starts on its floor line give or take float error
#define kTouch 0.01f

typedef struct Drift
{
	Vec3 pos;
	Vec2 self;
	Vec2 dir;
	f32 speed;
} Drift;

static f32 approach(f32 value, f32 step)
{
	if (value > step)
		return value - step;
	if (value < -step)
		return value + step;

	return 0.0f;
}

// same order as the game which moves gravity and then knockback and then the position
static void advance(Drift* drift, Fighter* fighter)
{
	const ftCo_DatAttrs* attrs = &fighter->co_attrs;
	f32 decay = p_ftCommonData->x204_knockbackFrameDecay;

	drift->self.y = MAX(drift->self.y - attrs->gravity, -attrs->terminal_velocity);
	drift->self.x = approach(drift->self.x, attrs->aerial_friction);
	drift->speed = drift->speed < decay ? 0.0f : drift->speed - decay;

	drift->pos.x += drift->self.x + drift->speed * drift->dir.x;
	drift->pos.y += drift->self.y + drift->speed * drift->dir.y;
}

static bool dead(const Drift* drift, Fighter* fighter)
{
	if (drift->pos.x > Stage_GetBlastZoneRightOffset() || drift->pos.x < Stage_GetBlastZoneLeftOffset() || drift->pos.y < Stage_GetBlastZoneBottomOffset())
		return true;

	// the top only kills a fighter that knockback still carries up
	return drift->pos.y > Stage_GetBlastZoneTopOffset() && (fighter->x2222_b3 || drift->speed * drift->dir.y > p_ftCommonData->x4F0);
}

// each side of the stage meets its own corner of the collision diamond
static const Vec2* cornerFor(u32 flags, f32 normalX, const ftECB* ecb)
{
	if ((flags & CollLine_Floor) != 0)
		return &ecb->bottom;
	if ((flags & CollLine_Ceiling) != 0)
		return &ecb->top;

	return normalX > 0.0f ? &ecb->left : &ecb->right;
}

// how far along the move this line is met or 1 when it is not
static f32 meet(const Vec3* from, const Vec3* to, const Vec2* start, const Vec2* end, u32 flags, const ftECB* ecb)
{
	f32 edgeX = end->x - start->x;
	f32 edgeY = end->y - start->y;
	const Vec2* corner = cornerFor(flags, -edgeY, ecb);
	f32 fromX = from->x + corner->x - start->x;
	f32 fromY = from->y + corner->y - start->y;
	f32 moveX = to->x - from->x;
	f32 moveY = to->y - from->y;
	f32 length = edgeX * edgeX + edgeY * edgeY;
	f32 before = fromY * edgeX - fromX * edgeY;
	f32 change = moveY * edgeX - moveX * edgeY;
	f32 time;
	f32 along;

	// only a move against the solid side counts so platforms let a launch rise through
	if (change >= 0.0f || before + change >= 0.0f)
		return 1.0f;
	if (before < 0.0f && before * before > kTouch * kTouch * length)
		return 1.0f;

	time = before > 0.0f ? -before / change : 0.0f;
	along = (fromX + moveX * time) * edgeX + (fromY + moveY * time) * edgeY;
	return along >= 0.0f && along <= length ? time : 1.0f;
}

// reads the lines directly because the game's own checks write its culling flags
static bool blocked(const Vec3* from, Vec3* to, const ftECB* ecb)
{
	const CollLine* lines = mpGetGroundCollLine();
	const CollVtx* verts = mpGetGroundCollVtx();
	s32 count = mpLib_8004D164()->line_count;
	f32 nearest = 1.0f;
	s32 i;

	for (i = 0; i < count; i++)
	{
		const CollLine* line = &lines[i];
		f32 time;

		if ((line->flags & LINE_FLAG_ENABLED) == 0 || (line->flags & (LINE_FLAG_HIDDEN | LINE_FLAG_EMPTY)) != 0)
			continue;

		time = meet(from, to, &verts[line->inner->v0_idx].pos, &verts[line->inner->v1_idx].pos, line->flags, ecb);
		nearest = MIN(nearest, time);
	}

	if (nearest >= 1.0f)
		return false;

	to->x = from->x + (to->x - from->x) * nearest;
	to->y = from->y + (to->y - from->y) * nearest;
	return true;
}

// the nudge and the shoulder press the game reads as hitlag ends
static void applyHeld(Drift* drift, Fighter* fighter)
{
	const Vec2* lstick = &fighter->input.lstick[0];
	f32 deadzone = p_ftCommonData->sdi_min_stick_mag;

	if (ftCo_800DF608(fighter))
	{
		drift->pos.x += fighter->input.cstick[0].x * p_ftCommonData->x4BC;
		drift->pos.y += fighter->input.cstick[0].y * p_ftCommonData->x4BC;
	}
	else if (lstick->x * lstick->x + lstick->y * lstick->y >= deadzone * deadzone)
	{
		drift->pos.x += lstick->x * p_ftCommonData->x4BC;
		drift->pos.y += lstick->y * p_ftCommonData->x4BC;
	}

	if ((fighter->input.held_buttons[0] & HSD_PAD_LR) != 0)
		drift->speed *= p_ftCommonData->x1AC;
}

bool modFlightLaunched(Fighter* fighter) { return fighter->ground_or_air == GA_Air && modFighterStateHitstunLeft(fighter) != kFighterNoFrames; }

// the launch waits for hitlag to end and still takes di
bool modFlightPending(Fighter* fighter) { return fighter->x2219_b5 && fighter->post_hitlag_cb == ftCo_Damage_OnExitHitlag; }

// the part of the stick across the launch counts squared
f32 modFlightDi(Fighter* fighter)
{
	const Vec3* launch = &fighter->x8c_kb_vel;
	const Vec2* stick = &fighter->input.lstick[0];
	f32 strength = launch->x * launch->x + launch->y * launch->y;
	f32 across = launch->x * stick->y - launch->y * stick->x;
	f32 turn;

	if (strength < kNoKnockback)
		return 0.0f;

	turn = modFlightDiLimit() * across * across / strength;
	return across < 0.0f ? -turn : turn;
}

f32 modFlightDiLimit(void) { return MTXDegToRad(p_ftCommonData->x1A8); }

void modFlightPredict(Fighter* fighter, f32 turn, bool held, Flight* flight)
{
	const Vec3* launch = &fighter->x8c_kb_vel;
	f32 angle = atan2f(launch->y, launch->x) + turn;
	s32 frames = MIN(modFighterStateHitstunLeft(fighter) - 1, kFrames);
	Drift drift;
	s32 i;

	drift.pos = fighter->cur_pos;
	drift.self.x = fighter->self_vel.x;
	drift.self.y = fighter->self_vel.y;
	drift.dir.x = cosf(angle);
	drift.dir.y = sinf(angle);
	drift.speed = sqrtf(launch->x * launch->x + launch->y * launch->y);

	flight->points[0] = drift.pos;
	flight->count = 1;
	flight->end = FlightEndFree;

	if (held)
		applyHeld(&drift, fighter);

	for (i = 0; i < frames; i++)
	{
		advance(&drift, fighter);

		if (dead(&drift, fighter))
			flight->end = FlightEndDead;
		else if (i % kStride != 0 && i != frames - 1)
			continue;
		else if (blocked(&flight->points[flight->count - 1], &drift.pos, &fighter->coll_data.ecb))
			flight->end = FlightEndSurface;

		flight->points[flight->count] = drift.pos;
		flight->count++;

		if (flight->end != FlightEndFree)
			return;
	}
}
