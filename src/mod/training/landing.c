#include "landing.h"

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "hud.h"
#include "launch.h"
#include "shapes.h"
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/pl/player.h>

// the second one is Nana or the other form of Zelda
#define kBodies 2
#define kCorners 4
#define kSame 0.001f
#define kMark 1.6f

typedef struct Body
{
	f32 rise;
	bool falling;
} Body;

static const ShapeStyle kFall = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.8f, 1.0f };
static const ShapeStyle kDead = { { 0 }, { 0xFF, 0x30, 0x30, 0xFF }, 1.8f, 1.0f };

static Body g_bodies[kHudPlayers][kBodies];
static Flight g_launch;
static Flight g_fall;

static bool same(f32 left, f32 right) { return ABS(left - right) < kSame; }

// moves with their own flight path fail this test and get no prediction
static bool dropping(Fighter* fighter, f32 before)
{
	const ftCo_DatAttrs* attrs = &fighter->co_attrs;
	f32 now = fighter->self_vel.y;

	return same(now, before - attrs->gravity) || same(now, -attrs->terminal_velocity) || same(now, -attrs->fast_fall_velocity);
}

static void track(Body* body, Fighter* fighter)
{
	// hitlag holds the speed still
	if (fighter->x2219_b5)
		return;

	body->falling = fighter->ground_or_air == GA_Air && dropping(fighter, body->rise);
	body->rise = fighter->self_vel.y;
}

// the collision diamond as it will stand on the floor
static void drawSpot(const Flight* flight, Fighter* fighter)
{
	const Vec3* spot = &flight->points[flight->count - 1];
	const ftECB* ecb = &fighter->coll_data.ecb;
	const Vec2* corners[kCorners];
	Vec3 points[kCorners];
	s32 i;

	corners[0] = &ecb->top;
	corners[1] = &ecb->right;
	corners[2] = &ecb->bottom;
	corners[3] = &ecb->left;

	for (i = 0; i < kCorners; i++)
	{
		points[i] = *spot;
		points[i].x += corners[i]->x;
		points[i].y += corners[i]->y;
	}

	modShapesLoop(points, kCorners, &kFall);
}

static void drawEnd(const Flight* flight, Fighter* fighter)
{
	Vec3 mark;

	if (flight->landed)
		drawSpot(flight, fighter);

	if (flight->end != FlightEndDead)
		return;

	modFlightMiddle(flight, flight->count - 1, fighter, &mark);
	modShapesCross(&mark, kMark, &kDead);
}

static void draw(const Flight* flight, Fighter* fighter)
{
	modFlightDraw(flight, fighter, flight->end == FlightEndDead ? &kDead : &kFall);
	drawEnd(flight, fighter);
}

static void drawLaunched(Fighter* fighter)
{
	modFlightHeld(fighter, &g_launch);

	// the launch display already draws this part
	if (!modLaunchOn())
		draw(&g_launch, fighter);
	else if (g_launch.landed)
		drawSpot(&g_launch, fighter);

	if (g_launch.end != FlightEndFree)
		return;

	modFlightFall(fighter, &g_launch, &g_fall);
	draw(&g_fall, fighter);
}

bool modLandingOn(void) { return modConfigValue(ModSettingLanding) != ModLandingOff; }

void modLandingUpdate(s32 player)
{
	s32 i;

	for (i = 0; i < kBodies; i++)
	{
		HSD_GObj* gobj = Player_GetEntityAtIndex(player, i);

		if (gobj != NULL)
			track(&g_bodies[player][i], GET_FIGHTER(gobj));
	}
}

void modLandingDraw(void)
{
	s32 i;
	s32 j;

	for (i = 0; i < kHudPlayers; i++)
	{
		for (j = 0; j < kBodies; j++)
		{
			HSD_GObj* gobj = Player_GetEntityAtIndex(i, j);
			Fighter* fighter = gobj != NULL ? GET_FIGHTER(gobj) : NULL;

			if (fighter == NULL || !modFighterTouchable(fighter))
				continue;

			if (modFlightLaunched(fighter))
				drawLaunched(fighter);
			else if (g_bodies[i][j].falling && fighter->ground_or_air == GA_Air)
			{
				modFlightFall(fighter, NULL, &g_fall);
				draw(&g_fall, fighter);
			}
		}
	}
}

void modLandingCreate(void)
{
	s32 i;
	s32 j;

	for (i = 0; i < kHudPlayers; i++)
	{
		for (j = 0; j < kBodies; j++)
		{
			g_bodies[i][j].rise = 0.0f;
			g_bodies[i][j].falling = false;
		}
	}
}
