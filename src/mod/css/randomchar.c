#include "randomchar.h"

#include <dolphin/os.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <melee/sc/types.h>
#include <mod/core/label.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/sislib.h>

#define ICON_LUIGI 2
#define ICON_MARTH 23
#define ICON_ROY 24
#define LOCKED_ART_FRAME 30.0f
#define MENU_GOBJ_CLASS 4
#define MENU_GOBJ_LINK 5
#define MENU_GOBJ_PRIO 0x80
#define MENU_GX_LINK 1
#define MENU_GX_PRIO 0x80
#define LABEL_FONT 0
#define LABEL_CENTERED 1

/* the right slot of the bottom row, vanilla uses it as a hidden random pick */
static const struct {
    f32 left;
    f32 right;
    f32 top;
    f32 bottom;
} Slot = { 24.4f, 30.2f, 6.0f, -1.0f };
/* same rest offset and edge pull the game uses for tokens on icons */
static const struct {
    f32 rest_x;
    f32 rest_y;
    f32 edge;
    f32 pull;
} Token = { 3.4f, -3.0f, 1.5f, 0.02f };
static const struct {
    f32 font_width;
    f32 font_height;
    f32 label_width;
    f32 label_height;
    f32 label_x;
    f32 label_y;
} Layout = { 0.034f, 0.04f, 200.0f, 32.0f, 6.5f, -5.4f };

typedef struct IconNodes {
    HSD_Joint* joint;
    HSD_AnimJoint* anim;
    HSD_MatAnimJoint* mat;
    HSD_ShapeAnimJoint* shape;
} IconNodes;

/* the clone descs outlive the scene because the jobj keeps their address */
static HSD_Joint modRandomChar_joint;
static HSD_AnimJoint modRandomChar_anim;
static HSD_MatAnimJoint modRandomChar_mat;
static HSD_ShapeAnimJoint modRandomChar_shape;
static HSD_Text* modRandomChar_label;

/* doors whose pick is a hidden roll, kept in ram per css mode like ckind */
static struct {
    u8 doors;
    u8 match_type;
} Picks;

static bool modRandomChar_FindNodes(HSD_Joint* joint, HSD_AnimJoint* anim,
                                    HSD_MatAnimJoint* mat,
                                    HSD_ShapeAnimJoint* shape,
                                    const HSD_Joint* target, IconNodes* out)
{
    while (joint != NULL) {
        if (joint == target) {
            out->joint = joint;
            out->anim = anim;
            out->mat = mat;
            out->shape = shape;
            return true;
        }
        if (!(joint->flags & JOBJ_INSTANCE) &&
            modRandomChar_FindNodes(
                joint->child, anim != NULL ? anim->child : NULL,
                mat != NULL ? mat->child : NULL,
                shape != NULL ? shape->child : NULL, target, out))
        {
            return true;
        }
        joint = joint->next;
        anim = anim != NULL ? anim->next : NULL;
        mat = mat != NULL ? mat->next : NULL;
        shape = shape != NULL ? shape->next : NULL;
    }
    return false;
}

static u8 modRandomChar_IconJoint(const CSSIcon* icons, s32 icon,
                                  bool one_player)
{
    return one_player ? icons[icon].joint_id_1p : icons[icon].joint_id_vs;
}

static HSD_JObj* modRandomChar_FindIcon(HSD_JObj* menu, const CSSIcon* icons,
                                        s32 icon, bool one_player)
{
    HSD_JObj* jobj;

    lb_80011E24(menu, &jobj, modRandomChar_IconJoint(icons, icon, one_player),
                -1);
    return jobj;
}

static HSD_JObj* modRandomChar_CloneIcon(const StaticModelDesc* model,
                                         HSD_JObj* source)
{
    IconNodes nodes;
    HSD_JObj* jobj;

    if (!modRandomChar_FindNodes(model->joint, model->animjoint,
                                 model->matanim_joint, model->shapeanim_joint,
                                 (HSD_Joint*) source->id, &nodes))
    {
        OSReport("mod: random card source joint not found\n");
        return NULL;
    }
    modRandomChar_joint = *nodes.joint;
    modRandomChar_joint.next = NULL;
    jobj = HSD_JObjLoadJoint(&modRandomChar_joint);
    if (nodes.anim != NULL) {
        modRandomChar_anim = *nodes.anim;
        modRandomChar_anim.next = NULL;
    }
    if (nodes.mat != NULL) {
        modRandomChar_mat = *nodes.mat;
        modRandomChar_mat.next = NULL;
    }
    if (nodes.shape != NULL) {
        modRandomChar_shape = *nodes.shape;
        modRandomChar_shape.next = NULL;
    }
    HSD_JObjAddAnimAll(jobj, nodes.anim != NULL ? &modRandomChar_anim : NULL,
                       nodes.mat != NULL ? &modRandomChar_mat : NULL,
                       nodes.shape != NULL ? &modRandomChar_shape : NULL);
    return jobj;
}

static void modRandomChar_ShowLockedArt(HSD_JObj* jobj)
{
    HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, HSD_AObjReqAnim,
                    AOBJ_ARG_AF, LOCKED_ART_FRAME);
    HSD_JObjAnimAll(jobj);
}

static void modRandomChar_CreateLabel(HSD_JObj* card, s32 canvas)
{
    Vec3 pos;

    modRandomChar_label = modLabel_CreateBlank(
        LABEL_FONT, canvas, Layout.font_width, Layout.font_height);
    modRandomChar_label->default_alignment = LABEL_CENTERED;
    modRandomChar_label->box_size_x = Layout.label_width;
    modRandomChar_label->box_size_y = Layout.label_height;
    HSD_SisLib_803A6B98(modRandomChar_label, 0.0f, 0.0f, "RANDOM");
    lb_8000B1CC(card, NULL, &pos);
    pos.x += Layout.label_x;
    pos.y += Layout.label_y;
    modLabel_Place(modRandomChar_label, &pos);
    modRandomChar_label->pos_x -= Layout.label_width * Layout.font_width / 2;
}

void modRandomChar_Create(HSD_JObj* menu, const StaticModelDesc* model,
                          const CSSIcon* icons, bool one_player, s32 canvas,
                          u8 match_type)
{
    HSD_JObj* source =
        modRandomChar_FindIcon(menu, icons, ICON_LUIGI, one_player);
    HSD_JObj* marth =
        modRandomChar_FindIcon(menu, icons, ICON_MARTH, one_player);
    HSD_JObj* roy = modRandomChar_FindIcon(menu, icons, ICON_ROY, one_player);
    HSD_GObj* gobj;
    HSD_JObj* card;
    Vec3 marth_pos;
    Vec3 roy_pos;

    if (Picks.match_type != match_type) {
        Picks.doors = 0;
        Picks.match_type = match_type;
    }
    card = modRandomChar_CloneIcon(model, source);
    if (card == NULL) {
        return;
    }
    lb_8000B1CC(marth, NULL, &marth_pos);
    lb_8000B1CC(roy, NULL, &roy_pos);
    HSD_JObjSetTranslateX(card, roy_pos.x * 2.0f - marth_pos.x);
    HSD_JObjSetTranslateY(card, roy_pos.y);
    HSD_JObjSetTranslateZ(card, roy_pos.z);
    modRandomChar_ShowLockedArt(card);

    gobj = GObj_Create(MENU_GOBJ_CLASS, MENU_GOBJ_LINK, MENU_GOBJ_PRIO);
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, card);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, MENU_GX_LINK, MENU_GX_PRIO);
    modRandomChar_CreateLabel(card, canvas);
}

/* full width sjis because door names come from the game's sjis tables */
const char modRandomChar_Name[] =
    "\x82\x71\x82\x81\x82\x8E\x82\x84\x82\x8F\x82\x8D";

bool modRandomChar_IsOnCard(f32 x, f32 y)
{
    return x > Slot.left && x < Slot.right && y < Slot.top && y > Slot.bottom;
}

void modRandomChar_SetDoor(s32 door, bool random)
{
    if (random) {
        Picks.doors |= 1 << door;
    } else {
        Picks.doors &= ~(1 << door);
    }
}

bool modRandomChar_IsDoor(s32 door)
{
    return (Picks.doors >> door) & 1;
}

void modRandomChar_PlaceToken(f32* x, f32* y)
{
    *x = Slot.left + Token.rest_x;
    *y = Slot.top + Token.rest_y;
}

static void modRandomChar_ClampAxis(f32* value, f32 low, f32 high)
{
    if (*value < low + Token.edge) {
        *value += Token.pull;
        if (*value < low) {
            *value = low;
        }
    }
    if (*value > high - Token.edge) {
        *value -= Token.pull;
        if (*value > high) {
            *value = high;
        }
    }
}

void modRandomChar_ClampToken(f32* x, f32* y)
{
    modRandomChar_ClampAxis(x, Slot.left, Slot.right);
    modRandomChar_ClampAxis(y, Slot.bottom, Slot.top);
}
