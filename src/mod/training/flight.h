#ifndef MOD_TRAINING_FLIGHT_H
#define MOD_TRAINING_FLIGHT_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include "shapes.h"
#include <dolphin/mtx.h>

#define kFlightPoints 48

typedef enum FlightEnd
{
	FlightEndFree,
	FlightEndSurface,
	FlightEndDead,
} FlightEnd;

typedef struct FlightDrift
{
	Vec3 pos;
	Vec2 self;
	Vec2 dir;
	f32 speed;
} FlightDrift;

typedef struct Flight
{
	Vec3 points[kFlightPoints];
	FlightDrift drift;
	s32 count;
	FlightEnd end;
	bool landed;
} Flight;

bool modFlightLaunched(Fighter* fighter);
bool modFlightPending(Fighter* fighter);
f32 modFlightDi(Fighter* fighter);
f32 modFlightLimit(void);
void modFlightPredict(Fighter* fighter, f32 turn, bool held, Flight* flight);
void modFlightHeld(Fighter* fighter, Flight* flight);
void modFlightFall(Fighter* fighter, const Flight* launch, Flight* flight);
void modFlightMiddle(const Flight* flight, s32 i, Fighter* fighter, Vec3* point);
void modFlightDraw(const Flight* flight, Fighter* fighter, const ShapeStyle* style);

#endif
