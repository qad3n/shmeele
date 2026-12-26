#include "random.h"

#include <mod/core/label.h>
#include <mod/core/log.h>

extern "C"
{
#include <dolphin/os.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <melee/sc/types.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace random
{
	namespace
	{
		const s32 kLuigi = 2;
		const s32 kMarth = 23;
		const s32 kRoy = 24;
		const f32 kLocked = 30.0f;
		const s32 kClass = 4;
		const s32 kLink = 5;
		const s32 kPrio = 0x80;
		const s32 kLayer = 1;
		const s32 kOrder = 0x80;

		// vanilla hidden random slot
		const struct
		{
			f32 left;
			f32 right;
			f32 top;
			f32 bottom;
		} kSlot = { 24.4f, 30.2f, 6.0f, -1.0f };

		// vanilla token rest offset and edge pull
		const struct
		{
			f32 x;
			f32 y;
			f32 edge;
			f32 pull;
		} kToken = { 3.4f, -3.0f, 1.5f, 0.02f };

		const struct
		{
			f32 width;
			f32 height;
			struct
			{
				f32 width;
				f32 height;
			} box;
			f32 x;
			f32 y;
		} kLayout = { 0.034f, 0.04f, { 200.0f, 32.0f }, 6.5f, -5.4f };

		struct Nodes
		{
			HSD_Joint* joint;
			HSD_AnimJoint* anim;
			HSD_MatAnimJoint* mat;
			HSD_ShapeAnimJoint* shape;
		};

		// the jobj keeps their address
		HSD_Joint g_joint;
		HSD_AnimJoint g_anim;
		HSD_MatAnimJoint g_mat;
		HSD_ShapeAnimJoint g_shape;
		HSD_Text* g_label;

		struct
		{
			u8 doors;
			u8 match;
		} g_picks;
	}

	// full width sjis
	const char* name() { return "\x82\x71\x82\x81\x82\x8E\x82\x84\x82\x8F\x82\x8D"; }

	namespace
	{
		bool find(HSD_Joint* joint, HSD_AnimJoint* anim, HSD_MatAnimJoint* mat, HSD_ShapeAnimJoint* shape, const HSD_Joint* target, Nodes& out)
		{
			while (joint != NULL)
			{
				if (joint == target)
				{
					out.joint = joint;
					out.anim = anim;
					out.mat = mat;
					out.shape = shape;
					return true;
				}

				if ((joint->flags & JOBJ_INSTANCE) == 0 && find(joint->child, anim != NULL ? anim->child : NULL, mat != NULL ? mat->child : NULL, shape != NULL ? shape->child : NULL, target, out))
					return true;

				joint = joint->next;
				anim = anim != NULL ? anim->next : NULL;
				mat = mat != NULL ? mat->next : NULL;
				shape = shape != NULL ? shape->next : NULL;
			}

			return false;
		}

		u8 joint(const CSSIcon* icons, s32 icon, bool solo) { return solo ? icons[icon].joint_id_1p : icons[icon].joint_id_vs; }

		HSD_JObj* locate(HSD_JObj* menu, const CSSIcon* icons, s32 icon, bool solo)
		{
			HSD_JObj* jobj;

			lb_80011E24(menu, &jobj, joint(icons, icon, solo), -1);
			return jobj;
		}

		HSD_JObj* clone(const StaticModelDesc* model, HSD_JObj* source)
		{
			Nodes nodes;

			if (!find(model->joint, model->animjoint, model->matanim_joint, model->shapeanim_joint, reinterpret_cast<HSD_Joint*>(source->id), nodes))
			{
				log::warn("random card source joint not found");
				return NULL;
			}

			g_joint = *nodes.joint;
			g_joint.next = NULL;

			HSD_JObj* jobj = HSD_JObjLoadJoint(&g_joint);

			if (nodes.anim != NULL)
			{
				g_anim = *nodes.anim;
				g_anim.next = NULL;
			}

			if (nodes.mat != NULL)
			{
				g_mat = *nodes.mat;
				g_mat.next = NULL;
			}

			if (nodes.shape != NULL)
			{
				g_shape = *nodes.shape;
				g_shape.next = NULL;
			}

			HSD_JObjAddAnimAll(jobj, nodes.anim != NULL ? &g_anim : NULL, nodes.mat != NULL ? &g_mat : NULL, nodes.shape != NULL ? &g_shape : NULL);
			return jobj;
		}

		void lock(HSD_JObj* jobj)
		{
			HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, reinterpret_cast<void*>(HSD_AObjReqAnim), AOBJ_ARG_AF, kLocked);

			HSD_JObjAnimAll(jobj);
		}

		void caption(HSD_JObj* card, s32 canvas)
		{
			Vec3 pos;

			g_label = label::blank(label::kMenu, canvas, kLayout.width, kLayout.height);
			g_label->default_alignment = label::Center;
			g_label->box_size_x = kLayout.box.width;
			g_label->box_size_y = kLayout.box.height;

			HSD_SisLib_803A6B98(g_label, 0.0f, 0.0f, "RANDOM");

			lb_8000B1CC(card, NULL, &pos);

			pos.x += kLayout.x;
			pos.y += kLayout.y;

			label::place(g_label, pos);

			g_label->pos_x -= kLayout.box.width * kLayout.width / 2;
		}

		void limit(f32* value, f32 low, f32 high)
		{
			if (*value < low + kToken.edge)
			{
				*value += kToken.pull;
				if (*value < low)
					*value = low;
			}

			if (*value > high - kToken.edge)
			{
				*value -= kToken.pull;
				if (*value > high)
					*value = high;
			}
		}
	}

	void create(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match)
	{
		HSD_JObj* source = locate(menu, icons, kLuigi, solo);
		HSD_JObj* marth = locate(menu, icons, kMarth, solo);
		HSD_JObj* roy = locate(menu, icons, kRoy, solo);
		Vec3 left;
		Vec3 right;

		if (g_picks.match != match)
		{
			g_picks.doors = 0;
			g_picks.match = match;
		}

		HSD_JObj* card = clone(model, source);
		if (card == NULL)
			return;

		lb_8000B1CC(marth, NULL, &left);
		lb_8000B1CC(roy, NULL, &right);

		HSD_JObjSetTranslateX(card, right.x * 2.0f - left.x);
		HSD_JObjSetTranslateY(card, right.y);
		HSD_JObjSetTranslateZ(card, right.z);

		lock(card);

		HSD_GObj* gobj = GObj_Create(kClass, kLink, kPrio);
		HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, card);

		GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, kLayer, kOrder);

		caption(card, canvas);

		log::debug("random card created");
	}

	bool inside(f32 x, f32 y) { return x > kSlot.left && x < kSlot.right && y < kSlot.top && y > kSlot.bottom; }

	void set(s32 door, bool random)
	{
		if (random)
		{
			log::info("random pick hidden for door %d", door);

			g_picks.doors |= 1 << door;
		}
		else
			g_picks.doors &= ~(1 << door);
	}

	bool door(s32 door) { return (g_picks.doors >> door) & 1; }

	void place(f32* x, f32* y)
	{
		*x = kSlot.left + kToken.x;
		*y = kSlot.top + kToken.y;
	}

	void clamp(f32* x, f32* y)
	{
		limit(x, kSlot.left, kSlot.right);
		limit(y, kSlot.bottom, kSlot.top);
	}
}
