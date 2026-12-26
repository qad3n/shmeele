#ifndef MOD_TRAINING_FLIGHT_H
#define MOD_TRAINING_FLIGHT_H

#include "shapes.h"

extern "C"
{
#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>
}

namespace flight
{
	const s32 kPoints = 48;

	enum Ending
	{
		Free,
		Surface,
		Dead,
	};

	struct Drift
	{
		void move();
		void advance(Fighter* fighter);
		bool dead(Fighter* fighter) const;
		void nudge(Fighter* fighter);

		Vec3 pos;
		Vec2 self;
		Vec2 dir;
		f32 speed;
	};

	struct Path
	{
		void begin();
		void add();

		Vec3 points[kPoints];
		Drift drift;
		s32 count;
		Ending end;
		bool landed;
	};

	bool launched(Fighter* fighter);
	bool pending(Fighter* fighter);
	f32 di(Fighter* fighter);
	f32 limit();
	void predict(Fighter* fighter, f32 turn, bool held, Path& flight);
	void held(Fighter* fighter, Path& flight);
	void fall(Fighter* fighter, const Path* launch, Path& flight);
	void middle(const Path& flight, s32 i, Fighter* fighter, Vec3& point);
	void draw(const Path& flight, Fighter* fighter, const shapes::Style& style);
}

#endif
