#include "landing.h"

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "hud.h"
#include "launch.h"
#include "shapes.h"
#include <mod/core/gobj.h>

extern "C"
{
#include <melee/ft/types.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>
}

namespace landing
{
	namespace
	{
		// the second is Nana or Zelda's other form
		const s32 kBodies = 2;
		const s32 kCorners = 4;
		const f32 kSame = 0.001f;
		const f32 kMark = 1.6f;

		struct Body
		{
			void track(Fighter* fighter);

			f32 rise;
			bool falling;
		};

		const shapes::Style kFall = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.8f, 1.0f };
		const shapes::Style kDead = { { 0 }, { 0xFF, 0x30, 0x30, 0xFF }, 1.8f, 1.0f };

		Body g_bodies[hud::kPlayers][kBodies];
		flight::Path g_launch;
		flight::Path g_fall;

		bool same(f32 left, f32 right) { return ABS(left - right) < kSame; }

		// false for moves with their own path
		bool dropping(Fighter* fighter, f32 before)
		{
			const ftCo_DatAttrs* attrs = &fighter->co_attrs;
			f32 now = fighter->self_vel.y;

			return same(now, before - attrs->gravity) || same(now, -attrs->terminal_velocity) || same(now, -attrs->fast_fall_velocity);
		}

		void Body::track(Fighter* fighter)
		{
			// hitlag holds the speed still
			if (fighter->x2219_b5)
				return;

			falling = fighter->ground_or_air == GA_Air && dropping(fighter, rise);
			rise = fighter->self_vel.y;
		}

		// collision diamond as it will land
		void outline(const flight::Path& flight, Fighter* fighter)
		{
			const Vec3* spot = &flight.points[flight.count - 1];
			const ftECB* ecb = &fighter->coll_data.ecb;
			const Vec2* corners[kCorners];
			Vec3 points[kCorners];

			corners[0] = &ecb->top;
			corners[1] = &ecb->right;
			corners[2] = &ecb->bottom;
			corners[3] = &ecb->left;

			for (s32 i = 0; i < kCorners; i++)
			{
				points[i] = *spot;
				points[i].x += corners[i]->x;
				points[i].y += corners[i]->y;
			}

			shapes::loop(points, kCorners, kFall);
		}

		void finish(const flight::Path& flight, Fighter* fighter)
		{
			Vec3 mark;

			if (flight.landed)
				outline(flight, fighter);

			if (flight.end != flight::Dead)
				return;

			flight::middle(flight, flight.count - 1, fighter, mark);

			shapes::cross(mark, kMark, kDead);
		}

		void trace(const flight::Path& flight, Fighter* fighter)
		{
			flight::draw(flight, fighter, flight.end == flight::Dead ? kDead : kFall);

			finish(flight, fighter);
		}

		void follow(Fighter* fighter)
		{
			flight::held(fighter, g_launch);

			// the launch display draws this part
			if (!launch::on())
				trace(g_launch, fighter);
			else if (g_launch.landed)
				outline(g_launch, fighter);

			if (g_launch.end != flight::Free)
				return;

			flight::fall(fighter, &g_launch, g_fall);

			trace(g_fall, fighter);
		}
	}

	bool on() { return config::value(config::Landing) != config::LandingOff; }

	void update(s32 player)
	{
		for (s32 i = 0; i < kBodies; i++)
		{
			HSD_GObj* gobj = Player_GetEntityAtIndex(player, i);

			if (gobj != NULL)
				g_bodies[player][i].track(gobj::data<Fighter>(gobj));
		}
	}

	void draw()
	{
		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			for (s32 j = 0; j < kBodies; j++)
			{
				HSD_GObj* gobj = Player_GetEntityAtIndex(i, j);
				Fighter* fighter = gobj != NULL ? gobj::data<Fighter>(gobj) : NULL;

				if (fighter == NULL || !fighter::touchable(fighter))
					continue;

				if (flight::launched(fighter))
					follow(fighter);
				else if (g_bodies[i][j].falling && fighter->ground_or_air == GA_Air)
				{
					flight::fall(fighter, NULL, g_fall);

					trace(g_fall, fighter);
				}
			}
		}
	}

	void create()
	{
		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			for (s32 j = 0; j < kBodies; j++)
			{
				g_bodies[i][j].rise = 0.0f;
				g_bodies[i][j].falling = false;
			}
		}
	}
}
