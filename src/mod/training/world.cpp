#include "world.h"

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "landing.h"
#include "launch.h"
#include "shapes.h"
#include <mod/core/gobj.h>

extern "C"
{
#include <melee/mp/forward.h>

#include <melee/ft/ftcommon.h>
#include <melee/ft/ftlib.h>
#include <melee/ft/types.h>
#include <melee/it/types.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
}

namespace world
{
	namespace
	{
		const s32 kHitboxes = 4;
		const s32 kCorners = 4;
		const f32 kSize = 1.5f;

		// HAL's collision colors in HurtCapsuleState order
		const shapes::Style kBodies[] =
		{
			{ { 0xFF, 0xE8, 0x20, 0x40 }, { 0xFF, 0xF0, 0x50, 0xFF }, 1.4f, 0.8f },
			{ { 0x30, 0xFF, 0x40, 0x58 }, { 0x60, 0xFF, 0x70, 0xFF }, 1.4f, 0.8f },
			{ { 0x30, 0x70, 0xFF, 0x58 }, { 0x70, 0xA8, 0xFF, 0xFF }, 1.4f, 0.8f },
		};

		const shapes::Style kStrong = { { 0xFF, 0x10, 0x10, 0x80 }, { 0xFF, 0x50, 0x50, 0xFF }, 2.0f, 1.0f };
		const shapes::Style kWeak = { { 0xFF, 0x80, 0x00, 0x78 }, { 0xFF, 0xB0, 0x40, 0xFF }, 2.0f, 1.0f };
		const shapes::Style kGrab = { { 0xE0, 0x30, 0xFF, 0x80 }, { 0xF0, 0x80, 0xFF, 0xFF }, 2.0f, 1.0f };
		const shapes::Style kInert = { { 0xFF, 0xFF, 0xFF, 0x40 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.4f, 0.8f };
		const shapes::Style kShield = { { 0x00, 0xFF, 0xFF, 0x18 }, { 0x60, 0xFF, 0xFF, 0xFF }, 1.6f, 0.8f };
		const shapes::Style kReflect = { { 0x00, 0xFF, 0x80, 0x30 }, { 0x60, 0xFF, 0xA8, 0xFF }, 1.6f, 0.8f };
		const shapes::Style kAbsorb = { { 0x00, 0x80, 0xFF, 0x30 }, { 0x60, 0xB0, 0xFF, 0xFF }, 1.6f, 0.8f };
		const shapes::Style kContact = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 2.0f, 1.2f };
		const shapes::Style kEcb = { { 0 }, { 0xFF, 0xA0, 0x30, 0xFF }, 1.6f, 0.8f };
		const shapes::Style kLedge = { { 0 }, { 0x60, 0xA0, 0xFF, 0xFF }, 1.6f, 0.8f };

		const shapes::Style& pick(const HitCapsule& hit, f32 strongest)
		{
			switch (hit.element)
			{
				case HitElement_Catch:
					return kGrab;

				case HitElement_Inert:
					return kInert;

				default:
					return hit.damage < strongest ? kWeak : kStrong;
			}
		}

		// sweeps from last frame's position
		void hit(const HitCapsule& hit, f32 scale, f32 strongest) { shapes::capsule(hit.x58, hit.x4C, NULL, hit.x43_b1 ? hit.scale : hit.scale * scale, pick(hit, strongest)); }

		f32 stronger(const HitCapsule& hit, f32 strongest)
		{
			if (!fighter::live(hit) || hit.element == HitElement_Catch || hit.element == HitElement_Inert)
				return strongest;

			return MAX(hit.damage, strongest);
		}

		// the first hitbox draws on top
		void attack(Fighter* fighter)
		{
			f32 strongest = 0.0f;

			for (s32 i = 0; i < ARRAY_SIZE(fighter->x914); i++)
				strongest = stronger(fighter->x914[i], strongest);

			for (s32 i = ARRAY_SIZE(fighter->x914) - 1; i >= 0; i--)
			{
				if (fighter::live(fighter->x914[i]))
					hit(fighter->x914[i], fighter->x34_scale.y, strongest);
			}

			shapes::merge();
		}

		void shot(Item* item)
		{
			f32 strongest = 0.0f;

			for (s32 i = 0; i < kHitboxes; i++)
				strongest = stronger(item->x5D4_hitboxes[i].hit, strongest);

			for (s32 i = kHitboxes - 1; i >= 0; i--)
			{
				if (fighter::live(item->x5D4_hitboxes[i].hit))
					hit(item->x5D4_hitboxes[i].hit, item->scl, strongest);
			}

			shapes::merge();
		}

		// flat fighters use their own matrix
		MtxPtr matrix(HSD_JObj* bone, MtxPtr flat, Mtx out)
		{
			if (flat == NULL)
				return HSD_JObjGetMtxPtr(bone);

			PSMTXConcat(flat, HSD_JObjGetMtxPtr(bone), out);
			return out;
		}

		// reads the position the game tested
		void bubble(HurtCapsule& hurt, HurtCapsuleState state, MtxPtr flat, f32 depth)
		{
			Vec3 start;
			Vec3 end;
			Mtx mtx;

			if (hurt.skip_update_pos)
			{
				start = hurt.a_pos;
				end = hurt.b_pos;
			}
			else
			{
				lb_8000B1CC(hurt.bone, &hurt.a_offset, &start);
				lb_8000B1CC(hurt.bone, &hurt.b_offset, &end);

				if (flat != NULL)
				{
					start.z = depth;
					end.z = depth;
				}
			}

			shapes::capsule(start, end, matrix(hurt.bone, flat, mtx), hurt.scale, kBodies[state]);
		}

		void guard(HitResult& guard, MtxPtr flat, f32 depth, const shapes::Style& style)
		{
			Vec3 center;
			Mtx mtx;

			if (guard.skip_update_pos)
				center = guard.pos;
			else
			{
				lb_8000B1CC(guard.bone, &guard.offset, &center);

				if (flat != NULL)
					center.z = depth;
			}

			shapes::capsule(center, center, matrix(guard.bone, flat, mtx), guard.size, style);
		}

		void body(Fighter* fighter)
		{
			HurtCapsuleState protection = fighter::protection(fighter);
			MtxPtr flat = ftCommon_8007F804(fighter);
			f32 depth = fighter->cur_pos.z;

			// parts that can be hit draw last
			for (s32 state = ARRAY_SIZE(kBodies) - 1; state >= static_cast<s32>(protection); state--)
			{
				for (s32 i = 0; i < fighter->hurt_capsules_len; i++)
				{
					HurtCapsule* hurt = &fighter->hurt_capsules[i].capsule;

					if (MAX(hurt->state, protection) == state)
						bubble(*hurt, static_cast<HurtCapsuleState>(state), flat, depth);
				}
			}

			shapes::merge();

			if (fighter->x221B.x221B_b0)
				guard(fighter->shield_hit, flat, depth, kShield);
			if (fighter->reflecting)
				guard(fighter->reflect_hit, flat, depth, kReflect);
			if (fighter->x2218_b6)
				guard(fighter->absorb_hit, flat, depth, kAbsorb);
		}

		void item(Item* item)
		{
			if (item->xDC8_word.flags.x13)
				return;

			for (s32 i = 0; i < item->xAC8_hurtboxNum; i++)
				bubble(item->xACC_itemHurtbox[i], static_cast<HurtCapsuleState>(MAX(item->xACC_itemHurtbox[i].state, item->xD0C)), NULL, 0.0f);

			shapes::merge();
		}

		bool swinging(Fighter* fighter)
		{
			if (fighter->dmg.x195c_hitlag_frames > 0.0f)
				return true;

			for (s32 i = 0; i < ARRAY_SIZE(fighter->x914); i++)
			{
				if (fighter::live(fighter->x914[i]))
					return true;
			}

			return false;
		}

		bool armed(Item* item)
		{
			for (s32 i = 0; i < kHitboxes; i++)
			{
				if (fighter::live(item->x5D4_hitboxes[i].hit))
					return true;
			}

			return false;
		}

		bool attacking()
		{
			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
			{
				if (swinging(gobj::data<Fighter>(gobj)))
					return true;
			}

			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
			{
				if (armed(gobj::data<Item>(gobj)))
					return true;
			}

			return false;
		}

		void bodies()
		{
			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
			{
				if (fighter::touchable(gobj::data<Fighter>(gobj)))
					body(gobj::data<Fighter>(gobj));
			}

			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
				item(gobj::data<Item>(gobj));
		}

		// runs after every body
		void hits()
		{
			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
				attack(gobj::data<Fighter>(gobj));

			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
				shot(gobj::data<Item>(gobj));

			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
			{
				if (flight::pending(gobj::data<Fighter>(gobj)))
					shapes::cross(gobj::data<Fighter>(gobj)->dmg.x1854_collpos, kSize, kContact);
			}
		}

		void place(Vec3& point, f32 x, f32 y, f32 z)
		{
			point.x = x;
			point.y = y;
			point.z = z;
		}

		void diamond(CollData* coll)
		{
			const Vec3* pos = &coll->cur_pos;
			Vec3 points[kCorners];

			place(points[0], pos->x + coll->ecb.top.x, pos->y + coll->ecb.top.y, pos->z);
			place(points[1], pos->x + coll->ecb.right.x, pos->y + coll->ecb.right.y, pos->z);
			place(points[2], pos->x + coll->ecb.bottom.x, pos->y + coll->ecb.bottom.y, pos->z);
			place(points[3], pos->x + coll->ecb.left.x, pos->y + coll->ecb.left.y, pos->z);

			shapes::loop(points, kCorners, kEcb);
		}

		void box(f32 x0, f32 x1, f32 y, f32 half, f32 z)
		{
			Vec3 points[kCorners];

			place(points[0], x0, y + half, z);
			place(points[1], x0, y - half, z);
			place(points[2], x1, y - half, z);
			place(points[3], x1, y + half, z);

			shapes::loop(points, kCorners, kLedge);
		}

		// only on frames with a ledge inside
		void ledge(CollData* coll)
		{
			f32 half = 0.5f * coll->ledge_snap_height;
			f32 y = coll->cur_pos.y + coll->ledge_snap_y;

			if ((coll->env_flags & Collide_LeftLedgeGrab) != 0)
				box(coll->cur_pos.x + coll->ecb.right.x + coll->ledge_snap_x, coll->cur_pos.x, y, half, coll->cur_pos.z);

			if ((coll->env_flags & Collide_RightLedgeGrab) != 0)
				box(coll->cur_pos.x + coll->ecb.left.x - coll->ledge_snap_x, coll->cur_pos.x, y, half, coll->cur_pos.z);
		}

		void collision()
		{
			for (HSD_GObj* gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
			{
				CollData* coll = ftLib_GetCollData(gobj);

				diamond(coll);

				if ((coll->env_flags & Collide_LedgeGrabMask) != 0)
					ledge(coll);
			}
		}
	}

	void draw()
	{
		u8 hitboxes = config::value(config::Hitbox);
		bool ledges = config::value(config::Ledge) == config::LedgeBoxes;
		bool any = hitboxes != config::HitboxOff || ledges || launch::on() || landing::on();

		if (!any || !config::applies())
			return;

		shapes::begin();

		if (ledges)
			collision();

		if (hitboxes == config::HitboxAlways || (hitboxes == config::HitboxActive && attacking()))
			bodies();

		if (hitboxes != config::HitboxOff)
			hits();

		if (launch::on())
			launch::draw();

		if (landing::on())
			landing::draw();

		shapes::end();
	}
}
