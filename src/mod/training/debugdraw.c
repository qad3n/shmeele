#include "debugdraw.h"

#include <melee/mp/forward.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "flight.h"
#include "launch.h"
#include "shapes.h"
#include <melee/ft/ftcommon.h>
#include <melee/ft/ftlib.h>
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/it/inlines.h>
#include <melee/it/types.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>

#define kItemHitboxes 4
#define kBoxCorners 4
#define kContactSize 1.5f

// the colors of HAL's own collision view in HurtCapsuleState order
static const ShapeStyle kBodyStyles[] = {
	{ { 0xFF, 0xE8, 0x20, 0x40 }, { 0xFF, 0xF0, 0x50, 0xFF }, 1.4f, 0.8f },
	{ { 0x30, 0xFF, 0x40, 0x58 }, { 0x60, 0xFF, 0x70, 0xFF }, 1.4f, 0.8f },
	{ { 0x30, 0x70, 0xFF, 0x58 }, { 0x70, 0xA8, 0xFF, 0xFF }, 1.4f, 0.8f },
};

static const ShapeStyle kStrongStyle = { { 0xFF, 0x10, 0x10, 0x80 }, { 0xFF, 0x50, 0x50, 0xFF }, 2.0f, 1.0f };
static const ShapeStyle kWeakStyle = { { 0xFF, 0x80, 0x00, 0x78 }, { 0xFF, 0xB0, 0x40, 0xFF }, 2.0f, 1.0f };
static const ShapeStyle kGrabStyle = { { 0xE0, 0x30, 0xFF, 0x80 }, { 0xF0, 0x80, 0xFF, 0xFF }, 2.0f, 1.0f };
static const ShapeStyle kInertStyle = { { 0xFF, 0xFF, 0xFF, 0x40 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.4f, 0.8f };
static const ShapeStyle kShieldStyle = { { 0x00, 0xFF, 0xFF, 0x18 }, { 0x60, 0xFF, 0xFF, 0xFF }, 1.6f, 0.8f };
static const ShapeStyle kReflectStyle = { { 0x00, 0xFF, 0x80, 0x30 }, { 0x60, 0xFF, 0xA8, 0xFF }, 1.6f, 0.8f };
static const ShapeStyle kAbsorbStyle = { { 0x00, 0x80, 0xFF, 0x30 }, { 0x60, 0xB0, 0xFF, 0xFF }, 1.6f, 0.8f };
static const ShapeStyle kContactStyle = { { 0 }, { 0xFF, 0xFF, 0xFF, 0xFF }, 2.0f, 1.2f };
static const ShapeStyle kEcbStyle = { { 0 }, { 0xFF, 0xA0, 0x30, 0xFF }, 1.6f, 0.8f };
static const ShapeStyle kLedgeStyle = { { 0 }, { 0x60, 0xA0, 0xFF, 0xFF }, 1.6f, 0.8f };

static const ShapeStyle* styleOf(const HitCapsule* hit, f32 strongest)
{
	switch (hit->element)
	{
		case HitElement_Catch:
			return &kGrabStyle;

		case HitElement_Inert:
			return &kInertStyle;

		default:
			return hit->damage < strongest ? &kWeakStyle : &kStrongStyle;
	}
}

// sweeps from last frame's position like the game tests it
static void drawHit(const HitCapsule* hit, f32 scale, f32 strongest) { modShapesCapsule(&hit->x58, &hit->x4C, NULL, hit->x43_b1 ? hit->scale : hit->scale * scale, styleOf(hit, strongest)); }

// sour spots show against the strongest hitbox of the same attack
static f32 strongerOf(const HitCapsule* hit, f32 strongest)
{
	if (!modFighterStateHitLive(hit) || hit->element == HitElement_Catch || hit->element == HitElement_Inert)
		return strongest;

	return MAX(hit->damage, strongest);
}

// the first hitbox that connects wins so it draws last and stays on top
static void drawFighterHits(Fighter* fighter)
{
	f32 strongest = 0.0f;
	s32 i;

	for (i = 0; i < ARRAY_SIZE(fighter->x914); i++)
		strongest = strongerOf(&fighter->x914[i], strongest);

	for (i = ARRAY_SIZE(fighter->x914) - 1; i >= 0; i--)
	{
		if (modFighterStateHitLive(&fighter->x914[i]))
			drawHit(&fighter->x914[i], fighter->x34_scale.y, strongest);
	}

	modShapesMerge();
}

static void drawItemHits(Item* item)
{
	f32 strongest = 0.0f;
	s32 i;

	for (i = 0; i < kItemHitboxes; i++)
		strongest = strongerOf(&item->x5D4_hitboxes[i].hit, strongest);

	for (i = kItemHitboxes - 1; i >= 0; i--)
	{
		if (modFighterStateHitLive(&item->x5D4_hitboxes[i].hit))
			drawHit(&item->x5D4_hitboxes[i].hit, item->scl, strongest);
	}

	modShapesMerge();
}

// a flattened fighter is tested through its own matrix and on its own depth
static MtxPtr boneMatrix(HSD_JObj* bone, MtxPtr flat, Mtx out)
{
	if (flat == NULL)
		return HSD_JObjGetMtxPtr(bone);

	PSMTXConcat(flat, HSD_JObjGetMtxPtr(bone), out);
	return out;
}

// the kept position is the one the game tested this frame and it is never written here
static void drawHurt(HurtCapsule* hurt, HurtCapsuleState state, MtxPtr flat, f32 depth)
{
	Vec3 start;
	Vec3 end;
	Mtx mtx;

	if (hurt->skip_update_pos)
	{
		start = hurt->a_pos;
		end = hurt->b_pos;
	}
	else
	{
		lb_8000B1CC(hurt->bone, &hurt->a_offset, &start);
		lb_8000B1CC(hurt->bone, &hurt->b_offset, &end);

		if (flat != NULL)
		{
			start.z = depth;
			end.z = depth;
		}
	}

	modShapesCapsule(&start, &end, boneMatrix(hurt->bone, flat, mtx), hurt->scale, &kBodyStyles[state]);
}

static void drawGuard(HitResult* guard, MtxPtr flat, f32 depth, const ShapeStyle* style)
{
	Vec3 center;
	Mtx mtx;

	if (guard->skip_update_pos)
		center = guard->pos;
	else
	{
		lb_8000B1CC(guard->bone, &guard->offset, &center);

		if (flat != NULL)
			center.z = depth;
	}

	modShapesCapsule(&center, &center, boneMatrix(guard->bone, flat, mtx), guard->size, style);
}

static void drawBody(Fighter* fighter)
{
	HurtCapsuleState protection = modFighterStateProtection(fighter);
	MtxPtr flat = ftCommon_8007F804(fighter);
	f32 depth = fighter->cur_pos.z;
	s32 state;
	s32 i;

	// the parts that can be hit go last so no safe part covers them
	for (state = ARRAY_SIZE(kBodyStyles) - 1; state >= (s32)protection; state--)
	{
		for (i = 0; i < fighter->hurt_capsules_len; i++)
		{
			HurtCapsule* hurt = &fighter->hurt_capsules[i].capsule;

			if (MAX(hurt->state, protection) == state)
				drawHurt(hurt, state, flat, depth);
		}
	}

	modShapesMerge();

	if (fighter->x221B.x221B_b0)
		drawGuard(&fighter->shield_hit, flat, depth, &kShieldStyle);
	if (fighter->reflecting)
		drawGuard(&fighter->reflect_hit, flat, depth, &kReflectStyle);
	if (fighter->x2218_b6)
		drawGuard(&fighter->absorb_hit, flat, depth, &kAbsorbStyle);
}

static void drawItemBody(Item* item)
{
	s32 i;

	if (item->xDC8_word.flags.x13)
		return;

	for (i = 0; i < item->xAC8_hurtboxNum; i++)
		drawHurt(&item->xACC_itemHurtbox[i], MAX(item->xACC_itemHurtbox[i].state, item->xD0C), NULL, 0.0f);

	modShapesMerge();
}

static bool fighterAttacking(Fighter* fighter)
{
	s32 i;

	if (fighter->dmg.x195c_hitlag_frames > 0.0f)
		return true;

	for (i = 0; i < ARRAY_SIZE(fighter->x914); i++)
	{
		if (modFighterStateHitLive(&fighter->x914[i]))
			return true;
	}

	return false;
}

static bool itemAttacking(Item* item)
{
	s32 i;

	for (i = 0; i < kItemHitboxes; i++)
	{
		if (modFighterStateHitLive(&item->x5D4_hitboxes[i].hit))
			return true;
	}

	return false;
}

static bool anyAttacking(void)
{
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		if (fighterAttacking(GET_FIGHTER(gobj)))
			return true;
	}

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
	{
		if (itemAttacking(GET_ITEM(gobj)))
			return true;
	}

	return false;
}

static void drawBodies(void)
{
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		if (modFighterStateTouchable(GET_FIGHTER(gobj)))
			drawBody(GET_FIGHTER(gobj));
	}

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
		drawItemBody(GET_ITEM(gobj));
}

// drawn after every body so no hitbox is covered
static void drawHits(void)
{
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
		drawFighterHits(GET_FIGHTER(gobj));

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL; gobj = gobj->next)
		drawItemHits(GET_ITEM(gobj));

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		if (modFlightPending(GET_FIGHTER(gobj)))
			modShapesCross(&GET_FIGHTER(gobj)->dmg.x1854_collpos, kContactSize, &kContactStyle);
	}
}

static void place(Vec3* point, f32 x, f32 y, f32 z)
{
	point->x = x;
	point->y = y;
	point->z = z;
}

static void drawEcb(CollData* coll)
{
	const Vec3* pos = &coll->cur_pos;
	Vec3 points[kBoxCorners];

	place(&points[0], pos->x + coll->ecb.top.x, pos->y + coll->ecb.top.y, pos->z);
	place(&points[1], pos->x + coll->ecb.right.x, pos->y + coll->ecb.right.y, pos->z);
	place(&points[2], pos->x + coll->ecb.bottom.x, pos->y + coll->ecb.bottom.y, pos->z);
	place(&points[3], pos->x + coll->ecb.left.x, pos->y + coll->ecb.left.y, pos->z);
	modShapesLoop(points, kBoxCorners, &kEcbStyle);
}

static void drawBox(f32 x0, f32 x1, f32 y, f32 half, f32 z)
{
	Vec3 points[kBoxCorners];

	place(&points[0], x0, y + half, z);
	place(&points[1], x0, y - half, z);
	place(&points[2], x1, y - half, z);
	place(&points[3], x1, y + half, z);
	modShapesLoop(points, kBoxCorners, &kLedgeStyle);
}

// only drawn on the frames the game finds a ledge inside the box
static void drawLedge(CollData* coll)
{
	f32 half = 0.5f * coll->ledge_snap_height;
	f32 y = coll->cur_pos.y + coll->ledge_snap_y;

	if ((coll->env_flags & Collide_LeftLedgeGrab) != 0)
		drawBox(coll->cur_pos.x + coll->ecb.right.x + coll->ledge_snap_x, coll->cur_pos.x, y, half, coll->cur_pos.z);

	if ((coll->env_flags & Collide_RightLedgeGrab) != 0)
		drawBox(coll->cur_pos.x + coll->ecb.left.x - coll->ledge_snap_x, coll->cur_pos.x, y, half, coll->cur_pos.z);
}

static void drawCollision(void)
{
	HSD_GObj* gobj;

	for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL; gobj = gobj->next)
	{
		CollData* coll = ftLib_GetCollData(gobj);

		drawEcb(coll);

		if ((coll->env_flags & Collide_LedgeGrabMask) != 0)
			drawLedge(coll);
	}
}

void modDebugDrawWorld(void)
{
	u8 hitboxes = modDebugCfgValue(ModSettingHitboxDisplay);
	bool ledges = modDebugCfgValue(ModSettingLedgeInfo) == ModLedgeInfoBoxes;
	bool any = hitboxes != ModHitboxOff || ledges || modLaunchOn();

	if (!any || !modDebugCfgApplies())
		return;

	modShapesBegin();

	if (ledges)
		drawCollision();

	if (hitboxes == ModHitboxAlways || (hitboxes == ModHitboxActive && anyAttacking()))
		drawBodies();

	if (hitboxes != ModHitboxOff)
		drawHits();

	if (modLaunchOn())
		modLaunchDraw();

	modShapesEnd();
}
