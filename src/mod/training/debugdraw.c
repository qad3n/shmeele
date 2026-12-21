#include "debugdraw.h"

#include <melee/mp/forward.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include <dolphin/gx/GXGeometry.h>
#include <dolphin/gx/GXPixel.h>
#include <dolphin/gx/GXVert.h>
#include <melee/ft/ftlib.h>
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/it/inlines.h>
#include <melee/it/types.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lbcollision.h>
#include <melee/lb/types.h>
#include <melee/mp/mplib.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/tev.h>

/* line width is in sixths of a pixel, one pixel keeps the outlines quiet */
#define LINE_WIDTH 6
#define ITEM_HITBOXES 4
/* closed outlines repeat their first corner */
#define LOOP_POINTS 5

typedef enum BodyLook {
    BodyLook_Normal,
    BodyLook_Intangible,
    BodyLook_Invincible,
} BodyLook;

/* one color language across the suite: red hurts, purple grabs, green is a
 * normal body, blue passes through, white takes hits without effect */
static GXColor modDebugDraw_AttackColor = { 0xFF, 0x28, 0x28, 0x90 };
static GXColor modDebugDraw_GrabColor = { 0xB0, 0x50, 0xFF, 0x90 };
static GXColor modDebugDraw_InertColor = { 0xA0, 0xA0, 0xA0, 0x70 };
static GXColor modDebugDraw_BodyColors[] = {
    { 0x40, 0xC8, 0x60, 0x50 },
    { 0x40, 0x90, 0xFF, 0x60 },
    { 0xF0, 0xF0, 0xF0, 0x60 },
};
/* only lights opaque bubbles, every bubble here is translucent */
static GXColor modDebugDraw_Ambient = { 0x80, 0x80, 0x80, 0xFF };
static const GXColor modDebugDraw_EcbColor = { 0xFF, 0xA0, 0x30, 0xA0 };
static const GXColor modDebugDraw_LedgeColor = { 0x60, 0xA0, 0xFF, 0xA0 };

static GXColor* modDebugDraw_HitColor(HitCapsule* hit)
{
    switch (hit->element) {
    case HitElement_Catch:
        return &modDebugDraw_GrabColor;
    case HitElement_Inert:
        return &modDebugDraw_InertColor;
    default:
        return &modDebugDraw_AttackColor;
    }
}

static bool modDebugDraw_HitLive(HitCapsule* hit)
{
    return hit->state != HitCapsule_Disabled && !hit->x43_b2;
}

/* the capsule sweeps from last frame's position like the game tests it */
static void modDebugDraw_Hit(HitCapsule* hit, f32 owner_scale)
{
    f32 radius = hit->x43_b1 ? hit->scale : hit->scale * owner_scale;

    lbColl_80008FC8(hit->x58, hit->x4C, modDebugDraw_HitColor(hit),
                    &modDebugDraw_Ambient, radius);
}

static BodyLook modDebugDraw_BodyLook(Fighter* fp, HurtCapsule* hurt)
{
    if (modFighterState_InvincibleLeft(fp) > 0) {
        return BodyLook_Invincible;
    }
    if (hurt->state == HurtCapsule_Intangible ||
        modFighterState_IntangibleLeft(fp) > 0 ||
        modFighterState_ScriptIntangible(fp))
    {
        return BodyLook_Intangible;
    }
    return BodyLook_Normal;
}

/* bone matrices are already set up by the model render this frame, so this
 * only reads them, the game's own hurtbox position cache is left alone */
static void modDebugDraw_Body(Fighter* fp)
{
    s32 i;

    for (i = 0; i < fp->hurt_capsules_len; i++) {
        HurtCapsule* hurt = &fp->hurt_capsules[i].capsule;
        Vec3 a;
        Vec3 b;

        if (hurt->state == HurtCapsule_Disabled) {
            continue;
        }
        lb_8000B1CC(hurt->bone, &hurt->a_offset, &a);
        lb_8000B1CC(hurt->bone, &hurt->b_offset, &b);
        lbColl_80008FC8(
            a, b, &modDebugDraw_BodyColors[modDebugDraw_BodyLook(fp, hurt)],
            &modDebugDraw_Ambient, hurt->scale * fp->x34_scale.y);
    }
}

static bool modDebugDraw_FighterAttacking(Fighter* fp)
{
    s32 i;

    if (fp->dmg.x195c_hitlag_frames > 0.0f) {
        return true;
    }
    for (i = 0; i < ARRAY_SIZE(fp->x914); i++) {
        if (modDebugDraw_HitLive(&fp->x914[i])) {
            return true;
        }
    }
    return false;
}

static bool modDebugDraw_ItemAttacking(Item* ip)
{
    s32 i;

    for (i = 0; i < ITEM_HITBOXES; i++) {
        if (modDebugDraw_HitLive(&ip->x5D4_hitboxes[i].hit)) {
            return true;
        }
    }
    return false;
}

/* something happens while any attack is out or anyone is in hitlag */
static bool modDebugDraw_SomethingHappens(void)
{
    HSD_GObj* gobj;

    for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL;
         gobj = gobj->next)
    {
        if (modDebugDraw_FighterAttacking(GET_FIGHTER(gobj))) {
            return true;
        }
    }
    for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL;
         gobj = gobj->next)
    {
        if (modDebugDraw_ItemAttacking(GET_ITEM(gobj))) {
            return true;
        }
    }
    return false;
}

static void modDebugDraw_Bubbles(bool bodies)
{
    HSD_GObj* gobj;
    s32 i;

    for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL;
         gobj = gobj->next)
    {
        Fighter* fp = GET_FIGHTER(gobj);

        if (bodies) {
            modDebugDraw_Body(fp);
        }
        for (i = 0; i < ARRAY_SIZE(fp->x914); i++) {
            if (modDebugDraw_HitLive(&fp->x914[i])) {
                modDebugDraw_Hit(&fp->x914[i], fp->x34_scale.y);
            }
        }
    }
    for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM]; gobj != NULL;
         gobj = gobj->next)
    {
        Item* ip = GET_ITEM(gobj);

        for (i = 0; i < ITEM_HITBOXES; i++) {
            if (modDebugDraw_HitLive(&ip->x5D4_hitboxes[i].hit)) {
                modDebugDraw_Hit(&ip->x5D4_hitboxes[i].hit, ip->scl);
            }
        }
    }
}

/* same vertex setup the retail ecb renderer uses, and lines sit inside the
 * fighter so they skip the depth test to stay visible */
static void modDebugDraw_BeginLines(void)
{
    Mtx view;

    HSD_StateSetCullMode(GX_CULL_NONE);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_TEX_ST, GX_RGBA6, 0U);
    HSD_CObjGetViewingMtx(HSD_CObjGetCurrent(), view);
    GXSetCurrentMtx(0U);
    GXLoadPosMtxImm(view, 0);
    GXSetLineWidth(LINE_WIDTH, GX_TO_ONE);
}

static void modDebugDraw_LineColor(GXColor color)
{
    mpLib_SetupDraw(color);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
}

/* the ecb, the diamond the game collides with floors, walls and ledges. only
 * the current one, the retail renderer also draws three past frames */
static void modDebugDraw_Ecb(CollData* cd)
{
    Vec3* pos = &cd->cur_pos;

    modDebugDraw_LineColor(modDebugDraw_EcbColor);
    GXBegin(GX_LINESTRIP, GX_VTXFMT0, LOOP_POINTS);
    GXPosition3f32(pos->x + cd->ecb.top.x, pos->y + cd->ecb.top.y, pos->z);
    GXPosition3f32(pos->x + cd->ecb.right.x, pos->y + cd->ecb.right.y, pos->z);
    GXPosition3f32(pos->x + cd->ecb.bottom.x, pos->y + cd->ecb.bottom.y,
                   pos->z);
    GXPosition3f32(pos->x + cd->ecb.left.x, pos->y + cd->ecb.left.y, pos->z);
    GXPosition3f32(pos->x + cd->ecb.top.x, pos->y + cd->ecb.top.y, pos->z);
    GXEnd();
}

static void modDebugDraw_Box(f32 x0, f32 x1, f32 y_mid, f32 half, f32 z)
{
    GXBegin(GX_LINESTRIP, GX_VTXFMT0, LOOP_POINTS);
    GXPosition3f32(x0, y_mid + half, z);
    GXPosition3f32(x0, y_mid - half, z);
    GXPosition3f32(x1, y_mid - half, z);
    GXPosition3f32(x1, y_mid + half, z);
    GXPosition3f32(x0, y_mid + half, z);
    GXEnd();
}

/* the box a ledge corner must enter for the fighter to grab it. it only shows
 * on the frames the game finds a ledge inside it, on that ledge's side, so a
 * jump never draws anything */
static void modDebugDraw_LedgeBox(CollData* cd)
{
    f32 half = 0.5F * cd->ledge_snap_height;
    f32 y_mid = cd->cur_pos.y + cd->ledge_snap_y;

    modDebugDraw_LineColor(modDebugDraw_LedgeColor);
    if (cd->env_flags & Collide_LeftLedgeGrab) {
        modDebugDraw_Box(cd->cur_pos.x + cd->ecb.right.x + cd->ledge_snap_x,
                         cd->cur_pos.x, y_mid, half, cd->cur_pos.z);
    }
    if (cd->env_flags & Collide_RightLedgeGrab) {
        modDebugDraw_Box(cd->cur_pos.x + cd->ecb.left.x - cd->ledge_snap_x,
                         cd->cur_pos.x, y_mid, half, cd->cur_pos.z);
    }
}

static void modDebugDraw_Collision(void)
{
    HSD_GObj* gobj;

    modDebugDraw_BeginLines();
    for (gobj = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER]; gobj != NULL;
         gobj = gobj->next)
    {
        CollData* cd = ftLib_GetCollData(gobj);

        modDebugDraw_Ecb(cd);
        if (cd->env_flags & Collide_LedgeGrabMask) {
            modDebugDraw_LedgeBox(cd);
        }
    }
}

/* runs where the vanilla debug draws run, with the match camera current. it
 * only reads game data. the draws load vertex descriptors behind the engine's
 * cache, so the cache is dropped like the retail hitbox draws do */
void modDebugDraw_World(void)
{
    u8 hitboxes = modDebugCfg_Get(ModSetting_HitboxDisplay);
    bool ledges = modDebugCfg_Get(ModSetting_LedgeInfo) == ModLedgeInfo_Boxes;

    if ((hitboxes == ModHitbox_Off && !ledges) || !modDebugCfg_Applies()) {
        return;
    }
    if (ledges) {
        modDebugDraw_Collision();
    }
    if (hitboxes == ModHitbox_Always) {
        modDebugDraw_Bubbles(true);
    } else if (hitboxes == ModHitbox_Active) {
        modDebugDraw_Bubbles(modDebugDraw_SomethingHappens());
    }
    HSD_StateInvalidate(-1);
    HSD_StateInitTev();
    HSD_ClearVtxDesc();
}
