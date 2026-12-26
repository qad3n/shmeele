#ifndef MOD_TRAINING_FLIGHT_H
#define MOD_TRAINING_FLIGHT_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>

#define kFlightPoints 48

typedef enum FlightEnd
{
	FlightEndFree,
	FlightEndSurface,
	FlightEndDead,
} FlightEnd;

typedef struct Flight
{
	Vec3 points[kFlightPoints];
	s32 count;
	FlightEnd end;
} Flight;

bool modFlightLaunched(Fighter* fighter);
bool modFlightPending(Fighter* fighter);
f32 modFlightDi(Fighter* fighter);
f32 modFlightDiLimit(void);
void modFlightPredict(Fighter* fighter, f32 turn, bool held, Flight* flight);

#endif
