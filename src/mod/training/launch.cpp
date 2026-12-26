#include "launch.h"

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "hud.h"
#include "shapes.h"
#include <mod/core/gobj.h>
#include <mod/core/log.h>

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>

#include <math.h>
#include <stdio.h>

#include <melee/ft/types.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/gobj.h>
}

namespace launch
{
	namespace
	{
		const s32 kHold = 90;
		const s32 kNone = -1;
		// angle rules and not directions
		const s32 kSakurai = 361;
		const s32 kOutward = 362;
		const f32 kLength = 7.0f;
		const f32 kMark = 1.6f;

		struct Slot
		{
			void begin(Fighter* fighter);

			flight::Path plain;
			bool compared;
			bool stunned;
			bool crouched;
			s32 motion;
			s32 knockback;
			s32 angle;
			s32 di;
			s32 hold;
			f32 hitlag;
		};

		const fighter::Span kCrouch = { ftCo_MS_Squat, ftCo_MS_SquatWait };

		const shapes::Style kPlain = { { 0 }, { 0xB0, 0xB0, 0xB0, 0xFF }, 1.4f, 0.7f };
		const shapes::Style kLimit = { { 0 }, { 0x60, 0xB0, 0xFF, 0xFF }, 1.4f, 0.7f };
		const shapes::Style kArrow = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.8f, 1.0f };

		// rows in Ending order
		const shapes::Style kPaths[] =
		{
			{ { 0x40, 0xFF, 0x60, 0xE0 }, { 0x40, 0xFF, 0x60, 0xFF }, 2.4f, 1.0f },
			{ { 0xFF, 0xD8, 0x30, 0xE0 }, { 0xFF, 0xD8, 0x30, 0xFF }, 2.4f, 1.0f },
			{ { 0xFF, 0x30, 0x30, 0xE0 }, { 0xFF, 0x30, 0x30, 0xFF }, 2.4f, 1.0f },
		};

		Slot g_slots[hud::kPlayers];
		flight::Path g_flight;

		bool full() { return config::value(config::Launch) == config::LaunchFull; }

		void Slot::begin(Fighter* fighter)
		{
			const Vec3* launch = &fighter->x8c_kb_vel;

			crouched = kCrouch.holds(motion);
			// other knockback fields are already cleared
			knockback = static_cast<s32>(fighter->dmg.x18d8.kb_applied1);
			angle = static_cast<s32>(MTXRadToDeg(atan2f(launch->y, ABS(launch->x))));
			di = 0;
			compared = false;

			log::debug("launch P%d knockback %d angle %d", fighter->player_idx + 1, knockback, angle);
		}

		void finish(const flight::Path& flight, Fighter* fighter)
		{
			const shapes::Style& style = kPaths[flight.end];
			Vec3 mark;

			flight::middle(flight, flight.count - 1, fighter, mark);

			if (flight.end == flight::Dead)
				shapes::cross(mark, kMark, style);
			else
				shapes::capsule(mark, mark, NULL, 0.5f * kMark, style);
		}

		void trace(Fighter* fighter)
		{
			bool pending = flight::pending(fighter);
			Slot* slot = !fighter->is_sub_fighter && fighter->player_idx < hud::kPlayers ? &g_slots[fighter->player_idx] : NULL;

			if (pending && full())
			{
				flight::predict(fighter, flight::limit(), false, g_flight);
				flight::draw(g_flight, fighter, kLimit);
				flight::predict(fighter, -flight::limit(), false, g_flight);
				flight::draw(g_flight, fighter, kLimit);
			}

			if (slot != NULL && slot->compared)
				flight::draw(slot->plain, fighter, kPlain);

			flight::held(fighter, g_flight);
			flight::draw(g_flight, fighter, kPaths[g_flight.end]);

			finish(g_flight, fighter);
		}

		Fighter* aim(Fighter* attacker)
		{
			Fighter* found = NULL;
			f32 nearest = 0.0f;

			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
			{
				Fighter* fighter = gobj::data<Fighter>(gobj);
				f32 gap = ABS(fighter->cur_pos.x - attacker->cur_pos.x);

				if (fighter->player_idx == attacker->player_idx || !fighter::touchable(fighter))
					continue;

				if (found == NULL || gap < nearest)
				{
					found = fighter;
					nearest = gap;
				}
			}

			return found;
		}

		void arrow(const HitCapsule& hit, f32 angle, bool right) { shapes::arrow(hit.x4C, right ? angle : M_PI_F - angle, kLength, kArrow); }

		// always away from the attacker's position
		void angles(Fighter* fighter)
		{
			Fighter* target = aim(fighter);
			bool right = target != NULL ? target->cur_pos.x > fighter->cur_pos.x : fighter->facing_dir > 0.0f;

			for (s32 i = 0; i < ARRAY_SIZE(fighter->x914); i++)
			{
				const HitCapsule& hit = fighter->x914[i];
				bool sends = hit.element != HitElement_Catch && hit.element != HitElement_Inert && hit.kb_angle != kOutward;

				if (!fighter::live(hit) || !sends)
					continue;

				if (hit.kb_angle != kSakurai)
				{
					arrow(hit, MTXDegToRad(hit.kb_angle), right);
					continue;
				}

				// weak knockback slides a grounded target flat
				if (target != NULL && target->ground_or_air == GA_Ground)
				{
					arrow(hit, 0.0f, right);
					arrow(hit, MTXDegToRad(p_ftCommonData->x148), right);
				}
				else
					arrow(hit, p_ftCommonData->x144_radians, right);
			}
		}
	}

	bool on() { return config::value(config::Launch) != config::LaunchOff; }

	void update(s32 player)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (fighter == NULL)
		{
			slot->stunned = false;
			slot->hold = 0;
			return;
		}

		bool stunned = fighter::hitstun(fighter) != fighter::kNone;
		f32 hitlag = fighter->dmg.x195c_hitlag_frames;

		// fresh hitlag marks every combo hit
		if (stunned && (!slot->stunned || hitlag > slot->hitlag))
			slot->begin(fighter);

		if (stunned && flight::pending(fighter))
		{
			slot->di = static_cast<s32>(MTXRadToDeg(ABS(flight::di(fighter))));

			if (flight::launched(fighter))
			{
				flight::predict(fighter, 0.0f, false, slot->plain);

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

	bool status(s32 player, char* str)
	{
		Slot* slot = &g_slots[player];

		if (slot->hold == 0)
			return false;

		s32 used = sprintf(str, "KB %d ANG %d", slot->knockback, slot->angle);

		if (slot->di != 0)
			used += sprintf(str + used, " DI %d", slot->di);

		if (slot->crouched)
			sprintf(str + used, " CC");

		return true;
	}

	void draw()
	{
		for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
		{
			Fighter* fighter = gobj::data<Fighter>(gobj);

			if (!fighter::touchable(fighter))
				continue;

			if (full())
				angles(fighter);

			if (flight::launched(fighter))
				trace(fighter);
		}
	}

	void create()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
		{
			Slot* slot = &g_slots[i];

			slot->compared = false;
			slot->stunned = false;
			slot->motion = kNone;
			slot->hold = 0;
			slot->hitlag = 0.0f;
		}
	}
}
