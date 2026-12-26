#include "random.h"

#include <dolphin/os.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <melee/sc/types.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/sislib.h>

#define kLuigi 2
#define kMarth 23
#define kRoy 24
#define kLocked 30.0f
#define kClass 4
#define kLink 5
#define kPrio 0x80
#define kGxLink 1
#define kGxPrio 0x80

// vanilla uses this slot of the bottom row as a hidden random pick
static const struct
{
	f32 left;
	f32 right;
	f32 top;
	f32 bottom;
} kSlot = { 24.4f, 30.2f, 6.0f, -1.0f };

// the same rest offset and edge pull the game uses for tokens on icons
static const struct
{
	f32 x;
	f32 y;
	f32 edge;
	f32 pull;
} kToken = { 3.4f, -3.0f, 1.5f, 0.02f };

static const struct
{
	f32 width;
	f32 height;
	f32 boxWidth;
	f32 boxHeight;
	f32 x;
	f32 y;
} kLayout = { 0.034f, 0.04f, 200.0f, 32.0f, 6.5f, -5.4f };

typedef struct Nodes
{
	HSD_Joint* joint;
	HSD_AnimJoint* anim;
	HSD_MatAnimJoint* mat;
	HSD_ShapeAnimJoint* shape;
} Nodes;

// the jobj keeps the address of these so they outlive the scene
static HSD_Joint g_joint;
static HSD_AnimJoint g_anim;
static HSD_MatAnimJoint g_mat;
static HSD_ShapeAnimJoint g_shape;
static HSD_Text* g_label;

static struct
{
	u8 doors;
	u8 match;
} g_picks;

// full width sjis because door names come from the game's sjis tables
const char modRandomName[] = "\x82\x71\x82\x81\x82\x8E\x82\x84\x82\x8F\x82\x8D";

static bool find(HSD_Joint* joint, HSD_AnimJoint* anim, HSD_MatAnimJoint* mat, HSD_ShapeAnimJoint* shape, const HSD_Joint* target, Nodes* out)
{
	while (joint != NULL)
	{
		if (joint == target)
		{
			out->joint = joint;
			out->anim = anim;
			out->mat = mat;
			out->shape = shape;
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

static u8 joint(const CSSIcon* icons, s32 icon, bool solo) { return solo ? icons[icon].joint_id_1p : icons[icon].joint_id_vs; }

static HSD_JObj* locate(HSD_JObj* menu, const CSSIcon* icons, s32 icon, bool solo)
{
	HSD_JObj* jobj;

	lb_80011E24(menu, &jobj, joint(icons, icon, solo), -1);
	return jobj;
}

static HSD_JObj* clone(const StaticModelDesc* model, HSD_JObj* source)
{
	Nodes nodes;
	HSD_JObj* jobj;

	if (!find(model->joint, model->animjoint, model->matanim_joint, model->shapeanim_joint, (HSD_Joint*)source->id, &nodes))
	{
		modLogWarn("random card source joint not found");
		return NULL;
	}

	g_joint = *nodes.joint;
	g_joint.next = NULL;
	jobj = HSD_JObjLoadJoint(&g_joint);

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

static void lock(HSD_JObj* jobj)
{
	HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, HSD_AObjReqAnim, AOBJ_ARG_AF, kLocked);
	HSD_JObjAnimAll(jobj);
}

static void caption(HSD_JObj* card, s32 canvas)
{
	Vec3 pos;

	g_label = modLabelBlank(kLabelMenu, canvas, kLayout.width, kLayout.height);
	g_label->default_alignment = LabelAlignCenter;
	g_label->box_size_x = kLayout.boxWidth;
	g_label->box_size_y = kLayout.boxHeight;
	HSD_SisLib_803A6B98(g_label, 0.0f, 0.0f, "RANDOM");
	lb_8000B1CC(card, NULL, &pos);
	pos.x += kLayout.x;
	pos.y += kLayout.y;
	modLabelPlace(g_label, &pos);
	g_label->pos_x -= kLayout.boxWidth * kLayout.width / 2;
}

static void clamp(f32* value, f32 low, f32 high)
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

void modRandomCreate(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match)
{
	HSD_JObj* source = locate(menu, icons, kLuigi, solo);
	HSD_JObj* marth = locate(menu, icons, kMarth, solo);
	HSD_JObj* roy = locate(menu, icons, kRoy, solo);
	HSD_GObj* gobj;
	HSD_JObj* card;
	Vec3 marthPos;
	Vec3 royPos;

	if (g_picks.match != match)
	{
		g_picks.doors = 0;
		g_picks.match = match;
	}

	card = clone(model, source);
	if (card == NULL)
		return;

	lb_8000B1CC(marth, NULL, &marthPos);
	lb_8000B1CC(roy, NULL, &royPos);
	HSD_JObjSetTranslateX(card, royPos.x * 2.0f - marthPos.x);
	HSD_JObjSetTranslateY(card, royPos.y);
	HSD_JObjSetTranslateZ(card, royPos.z);
	lock(card);

	gobj = GObj_Create(kClass, kLink, kPrio);
	HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, card);
	GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, kGxLink, kGxPrio);
	caption(card, canvas);
	modLogDebug("random card created");
}

bool modRandomInside(f32 x, f32 y) { return x > kSlot.left && x < kSlot.right && y < kSlot.top && y > kSlot.bottom; }

void modRandomSet(s32 door, bool random)
{
	if (random)
	{
		modLogInfo("random pick hidden for door %d", door);
		g_picks.doors |= 1 << door;
	}
	else
		g_picks.doors &= ~(1 << door);
}

bool modRandomDoor(s32 door) { return (g_picks.doors >> door) & 1; }

void modRandomPlace(f32* x, f32* y)
{
	*x = kSlot.left + kToken.x;
	*y = kSlot.top + kToken.y;
}

void modRandomClamp(f32* x, f32* y)
{
	clamp(x, kSlot.left, kSlot.right);
	clamp(y, kSlot.bottom, kSlot.top);
}
