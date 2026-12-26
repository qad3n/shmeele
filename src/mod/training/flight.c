#include "flight.h"

#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/mp/forward.h>

#include <math.h>

#include "fighter.h"
#include <melee/ft/fighter.h>
#include <melee/ft/ft_0DF1.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
#include <melee/ft/kinds/ftCommon/types.h>
#include <melee/ft/types.h>
#include <melee/gr/stage.h>
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>

// the first frame is tested alone since asdi can land before the launch rises
#define kStride 3
#define kFrames ((kFlightPoints - 2) * kStride)
// a fall at full speed is close to straight and needs fewer points
#define kFastStride 6
// a slide can run into the next wall within one step
#define kSlides 3
#define kTiny 0.00001f
// a grounded launch starts on its floor line give or take float error
#define kTouch 0.01f

typedef struct Fall
{
	f32 gravity;
	f32 terminal;
	f32 reach;
	bool drops;
} Fall;

// the states that let a held down stick pass through platforms
static const MotionRange kDropping = { ftCo_MS_JumpF, ftCo_MS_FallSpecialB };
static const MotionRange kHelpless = { ftCo_MS_FallSpecial, ftCo_MS_FallSpecialB };

static f32 approach(f32 value, f32 step)
{
	if (value > step)
		return value - step;
	if (value < -step)
		return value + step;

	return 0.0f;
}

static void move(FlightDrift* drift)
{
	f32 decay = p_ftCommonData->x204_knockbackFrameDecay;

	drift->speed = drift->speed < decay ? 0.0f : drift->speed - decay;
	drift->pos.x += drift->self.x + drift->speed * drift->dir.x;
	drift->pos.y += drift->self.y + drift->speed * drift->dir.y;
}

// same order as the game which moves gravity and then knockback and then the position
static void advance(FlightDrift* drift, Fighter* fighter)
{
	const ftCo_DatAttrs* attrs = &fighter->co_attrs;

	drift->self.y = MAX(drift->self.y - attrs->gravity, -attrs->terminal_velocity);
	drift->self.x = approach(drift->self.x, attrs->aerial_friction);
	move(drift);
}

// speed past the reach of the stick wears off by friction
static f32 steer(f32 speed, f32 reach, Fighter* fighter)
{
	const ftCo_DatAttrs* attrs = &fighter->co_attrs;
	f32 stick = fighter->input.lstick[0].x;
	f32 side = stick > 0.0f ? 1.0f : -1.0f;
	f32 along = speed * side;
	f32 pushed = along + ABS(stick) * attrs->air_drift_stick_mul + attrs->aerial_drift_base;

	if (reach == 0.0f)
		return approach(speed, attrs->aerial_friction);
	if (along < 0.0f || pushed <= reach)
		return side * pushed;

	return side * MIN(MAX(along - attrs->aerial_friction, reach), attrs->air_max_horizontal_velocity);
}

static bool dead(const FlightDrift* drift, Fighter* fighter)
{
	if (drift->pos.x > Stage_GetBlastZoneRightOffset() || drift->pos.x < Stage_GetBlastZoneLeftOffset() || drift->pos.y < Stage_GetBlastZoneBottomOffset())
		return true;

	// the top only kills a fighter that knockback still carries up
	return drift->pos.y > Stage_GetBlastZoneTopOffset() && (fighter->x2222_b3 || drift->speed * drift->dir.y > p_ftCommonData->x4F0);
}

// each side of the stage meets its own corner of the collision diamond
static const Vec2* facing(u32 flags, f32 normal, const ftECB* ecb)
{
	if ((flags & CollLine_Floor) != 0)
		return &ecb->bottom;
	if ((flags & CollLine_Ceiling) != 0)
		return &ecb->top;

	return normal > 0.0f ? &ecb->left : &ecb->right;
}

// how far along the move this line is met or 1 when it is not
static f32 meet(const Vec3* from, const Vec3* to, const Vec2* start, const Vec2* end, u32 flags, const ftECB* ecb)
{
	f32 edgeX = end->x - start->x;
	f32 edgeY = end->y - start->y;
	const Vec2* corner = facing(flags, -edgeY, ecb);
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
static const CollLine* strike(const Vec3* from, Vec3* to, Fighter* fighter, const CollLine* skip, bool drops)
{
	const CollLine* lines = mpGetGroundCollLine();
	const CollVtx* verts = mpGetGroundCollVtx();
	s32 count = mpLib_8004D164()->line_count;
	const CollLine* found = NULL;
	f32 nearest = 1.0f;
	s32 i;

	for (i = 0; i < count; i++)
	{
		const CollLine* line = &lines[i];
		f32 time;

		if ((line->flags & LINE_FLAG_ENABLED) == 0 || (line->flags & (LINE_FLAG_HIDDEN | LINE_FLAG_EMPTY)) != 0)
			continue;
		if (line == skip || i == fighter->coll_data.floor_skip || (drops && (line->inner->lo_flags & LINE_FLAG_PLATFORM) != 0))
			continue;

		time = meet(from, to, &verts[line->inner->v0_idx].pos, &verts[line->inner->v1_idx].pos, line->flags, &fighter->coll_data.ecb);

		if (time < nearest)
		{
			nearest = time;
			found = line;
		}
	}

	if (found != NULL)
	{
		to->x = from->x + (to->x - from->x) * nearest;
		to->y = from->y + (to->y - from->y) * nearest;
	}

	return found;
}

// what is left of a move goes on along the wall
static void slide(const CollLine* line, const Vec3* contact, Vec3* to)
{
	const CollVtx* verts = mpGetGroundCollVtx();
	const Vec2* start = &verts[line->inner->v0_idx].pos;
	const Vec2* end = &verts[line->inner->v1_idx].pos;
	f32 edgeX = end->x - start->x;
	f32 edgeY = end->y - start->y;
	f32 part = ((to->x - contact->x) * edgeX + (to->y - contact->y) * edgeY) / (edgeX * edgeX + edgeY * edgeY);

	to->x = contact->x + edgeX * part;
	to->y = contact->y + edgeY * part;
}

// true once a floor stops the fall while walls and ceilings only turn it
static bool settle(const Vec3* start, Vec3* pos, Fighter* fighter, bool drops)
{
	const CollLine* line = NULL;
	Vec3 from = *start;
	s32 i;

	for (i = 0; i < kSlides; i++)
	{
		Vec3 contact = *pos;

		line = strike(&from, &contact, fighter, line, drops);

		if (line == NULL)
			return false;

		if ((line->flags & CollLine_Floor) != 0)
		{
			*pos = contact;
			return true;
		}

		slide(line, &contact, pos);
		from = contact;
	}

	*pos = from;
	return false;
}

static void read(Fighter* fighter, Fall* fall)
{
	const ftCo_DatAttrs* attrs = &fighter->co_attrs;
	const Vec2* stick = &fighter->input.lstick[0];

	fall->gravity = attrs->gravity;
	fall->terminal = attrs->terminal_velocity;
	fall->reach = ABS(stick->x) * attrs->air_drift_max;
	fall->drops = modFighterWithin(&kDropping, fighter->motion_id) && stick->y <= p_ftCommonData->x25C;

	if (modFighterWithin(&kHelpless, fighter->motion_id) && fighter->mv.co.fallspecial.xC == 0)
	{
		fall->terminal = attrs->fast_fall_velocity;
		fall->reach = MIN(fall->reach, fighter->mv.co.fallspecial.mobility);
	}

	if (fighter->fall_fast)
	{
		fall->gravity = 0.0f;
		fall->terminal = attrs->fast_fall_velocity;
	}
}

static void start(Fighter* fighter, f32 turn, FlightDrift* drift)
{
	const Vec3* launch = &fighter->x8c_kb_vel;
	f32 angle = atan2f(launch->y, launch->x) + turn;

	drift->pos = fighter->cur_pos;
	drift->self.x = fighter->self_vel.x;
	drift->self.y = fighter->self_vel.y;
	drift->dir.x = cosf(angle);
	drift->dir.y = sinf(angle);
	drift->speed = sqrtf(launch->x * launch->x + launch->y * launch->y);
}

static void begin(Flight* flight)
{
	flight->points[0] = flight->drift.pos;
	flight->count = 1;
	flight->end = FlightEndFree;
	flight->landed = false;
}

static void add(Flight* flight)
{
	flight->points[flight->count] = flight->drift.pos;
	flight->count++;
}

// the nudge and the shoulder press the game reads as hitlag ends
static void nudge(FlightDrift* drift, Fighter* fighter)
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

bool modFlightLaunched(Fighter* fighter) { return fighter->ground_or_air == GA_Air && modFighterHitstun(fighter) != kFighterNone; }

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

	if (strength < kTiny)
		return 0.0f;

	turn = modFlightLimit() * across * across / strength;
	return across < 0.0f ? -turn : turn;
}

f32 modFlightLimit(void) { return MTXDegToRad(p_ftCommonData->x1A8); }

void modFlightPredict(Fighter* fighter, f32 turn, bool held, Flight* flight)
{
	s32 frames = MIN(modFighterHitstun(fighter) - 1, kFrames);
	FlightDrift* drift = &flight->drift;
	s32 i;

	start(fighter, turn, drift);
	begin(flight);

	if (held)
		nudge(drift, fighter);

	for (i = 0; i < frames; i++)
	{
		advance(drift, fighter);

		if (dead(drift, fighter))
			flight->end = FlightEndDead;
		else if (i % kStride != 0 && i != frames - 1)
			continue;
		else
		{
			const CollLine* line = strike(&flight->points[flight->count - 1], &drift->pos, fighter, NULL, false);

			if (line != NULL)
			{
				flight->end = FlightEndSurface;
				flight->landed = (line->flags & CollLine_Floor) != 0;
			}
		}

		add(flight);

		if (flight->end != FlightEndFree)
			return;
	}
}

// the launch with the stick as it is held now
void modFlightHeld(Fighter* fighter, Flight* flight)
{
	bool pending = modFlightPending(fighter);

	modFlightPredict(fighter, pending ? modFlightDi(fighter) : 0.0f, pending, flight);
}

// goes on where the launch ends or starts from the fighter without one
void modFlightFall(Fighter* fighter, const Flight* launch, Flight* flight)
{
	FlightDrift* drift = &flight->drift;
	s32 since = 0;
	Fall fall;

	if (launch != NULL)
		*drift = launch->drift;
	else
		start(fighter, 0.0f, drift);

	begin(flight);
	read(fighter, &fall);

	if (fighter->fall_fast)
		drift->self.y = -fall.terminal;

	while (flight->count < kFlightPoints)
	{
		drift->self.y = MAX(drift->self.y - fall.gravity, -fall.terminal);
		drift->self.x = steer(drift->self.x, fall.reach, fighter);
		move(drift);
		since++;

		if (dead(drift, fighter))
			flight->end = FlightEndDead;
		else if (since < (drift->self.y > -fall.terminal ? kStride : kFastStride))
			continue;
		else if (settle(&flight->points[flight->count - 1], &drift->pos, fighter, fall.drops))
		{
			flight->end = FlightEndSurface;
			flight->landed = true;
		}

		since = 0;
		add(flight);

		if (flight->end != FlightEndFree)
			return;
	}
}

// the path follows the middle of the body instead of the feet
void modFlightMiddle(const Flight* flight, s32 i, Fighter* fighter, Vec3* point)
{
	*point = flight->points[i];
	point->y += 0.5f * (fighter->coll_data.ecb.top.y + fighter->coll_data.ecb.bottom.y);
}

void modFlightDraw(const Flight* flight, Fighter* fighter, const ShapeStyle* style)
{
	Vec3 points[kFlightPoints];
	s32 i;

	for (i = 0; i < flight->count; i++)
		modFlightMiddle(flight, i, fighter, &points[i]);

	modShapesStrip(points, flight->count, style);
}
