#include "flight.h"

#include "fighter.h"

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/mp/forward.h>

#include <math.h>

#include <melee/ft/ft_0DF1.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
#include <melee/ft/kinds/ftCommon/types.h>
#include <melee/ft/types.h>
#include <melee/gr/stage.h>
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>
}

namespace flight
{
	namespace
	{
		// the first frame is tested alone
		const s32 kStride = 3;
		const s32 kFrames = (kPoints - 2) * kStride;
		// a full speed fall needs fewer points
		const s32 kLeap = 6;
		// wall slides in one step
		const s32 kSlides = 3;
		const f32 kTiny = 0.00001f;
		// float error on the floor line
		const f32 kTouch = 0.01f;

		struct Fall
		{
			f32 gravity;
			f32 terminal;
			f32 reach;
			bool drops;
		};

		// states that fall through platforms
		const fighter::Span kDropping = { ftCo_MS_JumpF, ftCo_MS_FallSpecialB };
		const fighter::Span kHelpless = { ftCo_MS_FallSpecial, ftCo_MS_FallSpecialB };

		f32 approach(f32 value, f32 step)
		{
			if (value > step)
				return value - step;
			if (value < -step)
				return value + step;

			return 0.0f;
		}

		// friction past the reach of the stick
		f32 steer(f32 speed, f32 reach, Fighter* fighter)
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

		// each side meets its own diamond corner
		const Vec2* facing(u32 flags, f32 normal, const ftECB& ecb)
		{
			if ((flags & CollLine_Floor) != 0)
				return &ecb.bottom;
			if ((flags & CollLine_Ceiling) != 0)
				return &ecb.top;

			return normal > 0.0f ? &ecb.left : &ecb.right;
		}

		// share of the move or 1 for none
		f32 meet(const Vec3& from, const Vec3& to, const Vec2& start, const Vec2& end, u32 flags, const ftECB& ecb)
		{
			f32 edgeX = end.x - start.x;
			f32 edgeY = end.y - start.y;
			const Vec2* corner = facing(flags, -edgeY, ecb);
			f32 fromX = from.x + corner->x - start.x;
			f32 fromY = from.y + corner->y - start.y;
			f32 moveX = to.x - from.x;
			f32 moveY = to.y - from.y;
			f32 length = edgeX * edgeX + edgeY * edgeY;
			f32 before = fromY * edgeX - fromX * edgeY;
			f32 change = moveY * edgeX - moveX * edgeY;

			// only the solid side counts
			if (change >= 0.0f || before + change >= 0.0f)
				return 1.0f;
			if (before < 0.0f && before * before > kTouch * kTouch * length)
				return 1.0f;

			f32 time = before > 0.0f ? -before / change : 0.0f;
			f32 along = (fromX + moveX * time) * edgeX + (fromY + moveY * time) * edgeY;
			return along >= 0.0f && along <= length ? time : 1.0f;
		}

		// the game's own checks write culling flags
		const CollLine* strike(const Vec3& from, Vec3& to, Fighter* fighter, const CollLine* skip, bool drops)
		{
			const CollLine* lines = mpGetGroundCollLine();
			const CollVtx* verts = mpGetGroundCollVtx();
			s32 count = mpLib_8004D164()->line_count;
			const CollLine* found = NULL;
			f32 nearest = 1.0f;

			for (s32 i = 0; i < count; i++)
			{
				const CollLine* line = &lines[i];

				if ((line->flags & LINE_FLAG_ENABLED) == 0 || (line->flags & (LINE_FLAG_HIDDEN | LINE_FLAG_EMPTY)) != 0)
					continue;
				if (line == skip || i == fighter->coll_data.floor_skip || (drops && (line->inner->lo_flags & LINE_FLAG_PLATFORM) != 0))
					continue;

				f32 time = meet(from, to, verts[line->inner->v0_idx].pos, verts[line->inner->v1_idx].pos, line->flags, fighter->coll_data.ecb);

				if (time < nearest)
				{
					nearest = time;
					found = line;
				}
			}

			if (found != NULL)
			{
				to.x = from.x + (to.x - from.x) * nearest;
				to.y = from.y + (to.y - from.y) * nearest;
			}

			return found;
		}

		// the rest of a move follows the wall
		void slide(const CollLine* line, const Vec3& contact, Vec3& to)
		{
			const CollVtx* verts = mpGetGroundCollVtx();
			const Vec2* start = &verts[line->inner->v0_idx].pos;
			const Vec2* end = &verts[line->inner->v1_idx].pos;
			f32 edgeX = end->x - start->x;
			f32 edgeY = end->y - start->y;
			f32 part = ((to.x - contact.x) * edgeX + (to.y - contact.y) * edgeY) / (edgeX * edgeX + edgeY * edgeY);

			to.x = contact.x + edgeX * part;
			to.y = contact.y + edgeY * part;
		}

		// true once a floor stops the fall
		bool settle(const Vec3& start, Vec3& pos, Fighter* fighter, bool drops)
		{
			const CollLine* line = NULL;
			Vec3 from = start;

			for (s32 i = 0; i < kSlides; i++)
			{
				Vec3 contact = pos;

				line = strike(from, contact, fighter, line, drops);

				if (line == NULL)
					return false;

				if ((line->flags & CollLine_Floor) != 0)
				{
					pos = contact;
					return true;
				}

				slide(line, contact, pos);

				from = contact;
			}

			pos = from;
			return false;
		}

		void read(Fighter* fighter, Fall& fall)
		{
			const ftCo_DatAttrs* attrs = &fighter->co_attrs;
			const Vec2* stick = &fighter->input.lstick[0];

			fall.gravity = attrs->gravity;
			fall.terminal = attrs->terminal_velocity;
			fall.reach = ABS(stick->x) * attrs->air_drift_max;
			fall.drops = kDropping.holds(fighter->motion_id) && stick->y <= p_ftCommonData->x25C;

			if (kHelpless.holds(fighter->motion_id) && fighter->mv.co.fallspecial.xC == 0)
			{
				fall.terminal = attrs->fast_fall_velocity;
				fall.reach = MIN(fall.reach, fighter->mv.co.fallspecial.mobility);
			}

			if (fighter->fall_fast)
			{
				fall.gravity = 0.0f;
				fall.terminal = attrs->fast_fall_velocity;
			}
		}

		void start(Fighter* fighter, f32 turn, Drift& drift)
		{
			const Vec3* launch = &fighter->x8c_kb_vel;
			f32 angle = atan2f(launch->y, launch->x) + turn;

			drift.pos = fighter->cur_pos;
			drift.self.x = fighter->self_vel.x;
			drift.self.y = fighter->self_vel.y;
			drift.dir.x = cosf(angle);
			drift.dir.y = sinf(angle);
			drift.speed = sqrtf(launch->x * launch->x + launch->y * launch->y);
		}
	}

	void Drift::move()
	{
		f32 decay = p_ftCommonData->x204_knockbackFrameDecay;

		speed = speed < decay ? 0.0f : speed - decay;
		pos.x += self.x + speed * dir.x;
		pos.y += self.y + speed * dir.y;
	}

	// same order as the game
	void Drift::advance(Fighter* fighter)
	{
		const ftCo_DatAttrs* attrs = &fighter->co_attrs;

		self.y = MAX(self.y - attrs->gravity, -attrs->terminal_velocity);
		self.x = approach(self.x, attrs->aerial_friction);

		move();
	}

	bool Drift::dead(Fighter* fighter) const
	{
		if (pos.x > Stage_GetBlastZoneRightOffset() || pos.x < Stage_GetBlastZoneLeftOffset() || pos.y < Stage_GetBlastZoneBottomOffset())
			return true;

		// the top only kills during knockback
		return pos.y > Stage_GetBlastZoneTopOffset() && (fighter->x2222_b3 || speed * dir.y > p_ftCommonData->x4F0);
	}

	void Path::begin()
	{
		points[0] = drift.pos;
		count = 1;
		end = Free;
		landed = false;
	}

	void Path::add()
	{
		points[count] = drift.pos;
		count++;
	}

	// asdi and shoulder press at hitlag end
	void Drift::nudge(Fighter* fighter)
	{
		const Vec2* lstick = &fighter->input.lstick[0];
		f32 deadzone = p_ftCommonData->sdi_min_stick_mag;

		if (ftCo_800DF608(fighter))
		{
			pos.x += fighter->input.cstick[0].x * p_ftCommonData->x4BC;
			pos.y += fighter->input.cstick[0].y * p_ftCommonData->x4BC;
		}
		else if (lstick->x * lstick->x + lstick->y * lstick->y >= deadzone * deadzone)
		{
			pos.x += lstick->x * p_ftCommonData->x4BC;
			pos.y += lstick->y * p_ftCommonData->x4BC;
		}

		if ((fighter->input.held_buttons[0] & HSD_PAD_LR) != 0)
			speed *= p_ftCommonData->x1AC;
	}

	bool launched(Fighter* fighter) { return fighter->ground_or_air == GA_Air && fighter::hitstun(fighter) != fighter::kNone; }

	// launch waiting for hitlag to end
	bool pending(Fighter* fighter) { return fighter->x2219_b5 && fighter->post_hitlag_cb == ftCo_Damage_OnExitHitlag; }

	// the stick across the launch counts squared
	f32 di(Fighter* fighter)
	{
		const Vec3* launch = &fighter->x8c_kb_vel;
		const Vec2* stick = &fighter->input.lstick[0];
		f32 strength = launch->x * launch->x + launch->y * launch->y;
		f32 across = launch->x * stick->y - launch->y * stick->x;

		if (strength < kTiny)
			return 0.0f;

		f32 turn = limit() * across * across / strength;
		return across < 0.0f ? -turn : turn;
	}

	f32 limit() { return MTXDegToRad(p_ftCommonData->x1A8); }

	void predict(Fighter* fighter, f32 turn, bool held, Path& flight)
	{
		s32 frames = MIN(fighter::hitstun(fighter) - 1, kFrames);
		Drift* drift = &flight.drift;

		start(fighter, turn, *drift);

		flight.begin();

		if (held)
			drift->nudge(fighter);

		for (s32 i = 0; i < frames; i++)
		{
			drift->advance(fighter);

			if (drift->dead(fighter))
				flight.end = Dead;
			else if (i % kStride != 0 && i != frames - 1)
				continue;
			else
			{
				const CollLine* line = strike(flight.points[flight.count - 1], drift->pos, fighter, NULL, false);

				if (line != NULL)
				{
					flight.end = Surface;
					flight.landed = (line->flags & CollLine_Floor) != 0;
				}
			}

			flight.add();

			if (flight.end != Free)
				return;
		}
	}

	void held(Fighter* fighter, Path& flight)
	{
		bool stunned = pending(fighter);

		predict(fighter, stunned ? di(fighter) : 0.0f, stunned, flight);
	}

	// starts at the launch end or the fighter
	void fall(Fighter* fighter, const Path* launch, Path& flight)
	{
		Drift* drift = &flight.drift;
		s32 since = 0;
		Fall fall;

		if (launch != NULL)
			*drift = launch->drift;
		else
			start(fighter, 0.0f, *drift);

		flight.begin();

		read(fighter, fall);

		if (fighter->fall_fast)
			drift->self.y = -fall.terminal;

		while (flight.count < kPoints)
		{
			drift->self.y = MAX(drift->self.y - fall.gravity, -fall.terminal);
			drift->self.x = steer(drift->self.x, fall.reach, fighter);

			drift->move();

			since++;

			if (drift->dead(fighter))
				flight.end = Dead;
			else if (since < (drift->self.y > -fall.terminal ? kStride : kLeap))
				continue;
			else if (settle(flight.points[flight.count - 1], drift->pos, fighter, fall.drops))
			{
				flight.end = Surface;
				flight.landed = true;
			}

			since = 0;

			flight.add();

			if (flight.end != Free)
				return;
		}
	}

	void middle(const Path& flight, s32 i, Fighter* fighter, Vec3& point)
	{
		point = flight.points[i];
		point.y += 0.5f * (fighter->coll_data.ecb.top.y + fighter->coll_data.ecb.bottom.y);
	}

	void draw(const Path& flight, Fighter* fighter, const shapes::Style& style)
	{
		Vec3 points[kPoints];

		for (s32 i = 0; i < flight.count; i++)
			middle(flight, i, fighter, points[i]);

		shapes::strip(points, flight.count, style);
	}
}
