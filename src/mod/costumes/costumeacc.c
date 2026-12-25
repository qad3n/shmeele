#include "costumeacc.h"

#include "costumedrift.h"
#include "costumelist.h"
#include <dolphin/os.h>
#include <melee/ft/dobjlist.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/lb/lb_00F9.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>

/* a dressed fighter at a time, four players plus nana and the zelda or sheik
 * twin */
#define MOD_ACCESSORY_FIGHTERS 8
/* ftParts_80075650 asserts past this many meshes */
#define MOD_ACCESSORY_DOBJS 32
#define MOD_ACCESSORY_ATTACHED                                                \
    (JOBJ_USER_DEF_MTX | JOBJ_MTX_INDEP_PARENT | JOBJ_MTX_INDEP_SRT)

/* the m-ex costume extras under an archive's mexCostume root, checked by
 * check_dress in tools/costumepack.py */
typedef struct modCostumeAcc_Desc {
    /* +0 */ HSD_Joint* joint;
    /* +4 */ s32 bone;
    /* +8 */ s32 dynamics_num;
    /* +C */ BoneDynamicsTemplate** dynamics;
    /* +10 */ FtPartsDesc parts;
} modCostumeAcc_Desc;

typedef struct modCostumeAcc_Dress {
    /* +0 */ FtPartsDesc* parts;
    /* +4 */ void* materials;
    /* +8 */ s32 count;
    /* +C */ modCostumeAcc_Desc** accessories;
} modCostumeAcc_Dress;

typedef struct modCostumeAcc_Model {
    HSD_JObj* jobj;
    s32 bone;
    FtPartsVis vis;
    DObjList dobjs;
    HSD_DObj* dobj_data[MOD_ACCESSORY_DOBJS];
    s32 dynamics_num;
    DynamicsDesc dynamics[MOD_ACCESSORY_DYNAMICS];
} modCostumeAcc_Model;

typedef struct modCostumeAcc_Fighter {
    Fighter* fp;
    s32 count;
    modCostumeAcc_Model models[MOD_ACCESSORY_MAX];
} modCostumeAcc_Fighter;

static const char modCostumeAcc_Symbol[] = "mexCostume";

static modCostumeAcc_Fighter modCostumeAcc_Fighters[MOD_ACCESSORY_FIGHTERS];

/* vanilla costumes never look, so they stay on the vanilla path */
static modCostumeAcc_Dress* modCostumeAcc_Find(Fighter* fp)
{
    UnkCostumeStruct* list;

    if (modCostumeList_Base(fp->kind, fp->costume_id) == fp->costume_id) {
        return NULL;
    }
    list = CostumeListsForeachCharacter[fp->kind].costume_list;
    if (list[fp->costume_id].x14_archive == NULL) {
        return NULL;
    }
    return HSD_ArchiveGetPublicAddress(list[fp->costume_id].x14_archive,
                                       modCostumeAcc_Symbol);
}

/* the costume's own body parts table, only when it lists the same models
 * the fighter code switches */
static FtPartsDesc* modCostumeAcc_Parts(Fighter* fp)
{
    modCostumeAcc_Dress* dress = modCostumeAcc_Find(fp);

    if (dress == NULL || dress->parts == NULL) {
        return NULL;
    }
    if (dress->parts->model_num != fp->ft_data->x8->x0.model_num) {
        OSReport("mod: costume parts refused, %d models for kind %d\n",
                 dress->parts->model_num, fp->kind);
        return NULL;
    }
    return dress->parts;
}

void modCostumeAcc_InitParts(Fighter* fp)
{
    FtPartsDesc* parts = modCostumeAcc_Parts(fp);

    if (parts != NULL) {
        ftParts_8007487C(parts, &fp->x5AC, 0, &fp->dobj_list, &fp->x203C);
        return;
    }
    ftParts_8007487C(&fp->ft_data->x8->x0, &fp->x5AC,
                     modCostumeList_Base(fp->kind, fp->costume_id),
                     &fp->dobj_list, &fp->x203C);
}

/* a costume with its own parts table reads them as costume 0, like m-ex */
u32 modCostumeAcc_PartsIndex(Fighter* fp)
{
    if (modCostumeAcc_Parts(fp) != NULL) {
        return 0;
    }
    return modCostumeList_Base(fp->kind, fp->costume_id);
}

static modCostumeAcc_Fighter* modCostumeAcc_Slot(Fighter* fp)
{
    s32 i;

    for (i = 0; i < MOD_ACCESSORY_FIGHTERS; i++) {
        if (modCostumeAcc_Fighters[i].fp == fp) {
            return &modCostumeAcc_Fighters[i];
        }
    }
    return NULL;
}

static void modCostumeAcc_Follow(modCostumeAcc_Model* model, Mtx bone)
{
    HSD_JObjCopyMtx(model->jobj, bone);
    model->jobj->flags |= MOD_ACCESSORY_ATTACHED;
    HSD_JObjSetMtxDirty(model->jobj);
}

static void modCostumeAcc_Add(Fighter_GObj* gobj, modCostumeAcc_Model* model,
                              modCostumeAcc_Desc* desc)
{
    Fighter* fp = GET_FIGHTER(gobj);
    s32 i;

    ftPartsPObjSetDefaultClass();
    model->jobj = HSD_JObjLoadJoint(desc->joint);
    ftPartsPObjClearDefaultClass();
    model->bone = desc->bone;
    model->dobjs.count = 0;
    model->dobjs.data = model->dobj_data;
    ftParts_80075650(gobj, model->jobj, &model->dobjs);
    if (desc->parts.model_num != 0) {
        ftParts_8007487C(&desc->parts, &model->vis, 0, &model->dobjs,
                         &model->dobjs);
    } else {
        for (i = 0; i < 5; i++) {
            model->vis.xC[i] = NULL;
        }
        model->vis.model_num = 0;
    }

    modCostumeAcc_Follow(model, fp->parts[model->bone].joint->mtx);

    model->dynamics_num = 0;
    for (i = 0; i < desc->dynamics_num && i < MOD_ACCESSORY_DYNAMICS; i++) {
        BoneDynamicsTemplate* bones = desc->dynamics[i];
        HSD_JObj* jobj = NULL;

        lb_80011E24(model->jobj, &jobj, bones->bone_id, -1);
        lb_8000FD48(jobj, &model->dynamics[i], bones->dyn_desc.count);
        lb_80011710(&bones->dyn_desc, &model->dynamics[i]);
        model->dynamics_num++;
    }
}

/* a match ends by wiping its heap, so its fighters are never destroyed */
void modCostumeAcc_Forget(void)
{
    s32 i;

    for (i = 0; i < MOD_ACCESSORY_FIGHTERS; i++) {
        modCostumeAcc_Fighters[i].fp = NULL;
    }
}

void modCostumeAcc_Create(Fighter_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    modCostumeAcc_Fighter* slot;
    modCostumeAcc_Dress* dress = modCostumeAcc_Find(fp);
    s32 i;

    if (dress == NULL || dress->count == 0) {
        return;
    }
    slot = modCostumeAcc_Slot(NULL);
    if (slot == NULL) {
        OSReport("mod: costume accessories skipped, no free slot\n");
        return;
    }
    slot->fp = fp;
    slot->count = 0;
    for (i = 0; i < dress->count && i < MOD_ACCESSORY_MAX; i++) {
        modCostumeAcc_Add(gobj, &slot->models[i], dress->accessories[i]);
        slot->count++;
    }
    OSReport("mod: costume accessories %d on kind %d costume %d\n",
             slot->count, fp->kind, fp->costume_id);
}

void modCostumeAcc_Destroy(Fighter* fp)
{
    modCostumeAcc_Fighter* slot = modCostumeAcc_Slot(fp);
    s32 i;
    s32 j;

    if (slot == NULL) {
        return;
    }
    for (i = 0; i < slot->count; i++) {
        modCostumeAcc_Model* model = &slot->models[i];

        for (j = 0; j < model->dynamics_num; j++) {
            lb_8000FD18(&model->dynamics[j]);
        }
        HSD_JObjRemoveAll(model->jobj);
    }
    slot->fp = NULL;
}

/* sways only against the body spheres, the ground test stays off so no stage
 * collision is queried */
void modCostumeAcc_Update(Fighter_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    modCostumeAcc_Fighter* slot = modCostumeAcc_Slot(fp);
    s32 i;
    s32 j;

    modCostumeDrift_Update(fp);
    if (slot == NULL) {
        return;
    }
    for (i = 0; i < slot->count; i++) {
        modCostumeAcc_Model* model = &slot->models[i];

        if (model->dynamics_num == 0) {
            continue;
        }
        /* reads the bone's matrix as it stands, never sets it up */
        modCostumeAcc_Follow(model, fp->parts[model->bone].joint->mtx);
        for (j = 0; j < model->dynamics_num; j++) {
            lb_8001044C(&model->dynamics[j], fp->x1670, fp->x166C,
                        fp->cur_pos.y, fp->x2228_b1, 0, 0, false);
        }
    }
}

static void modCostumeAcc_Show(modCostumeAcc_Model* model, s32 idx, bool show)
{
    if (show) {
        ftParts_80074CA0(&model->vis, idx, &model->dobjs);
    } else {
        ftParts_80074D7C(&model->vis, idx, &model->dobjs);
    }
}

/* mirrors ftParts_800750C8 so the accessory's high and low poly meshes
 * follow the body's */
void modCostumeAcc_Toggle(Fighter* fp, s32 idx, bool show)
{
    modCostumeAcc_Fighter* slot = modCostumeAcc_Slot(fp);
    s32 i;

    if (slot == NULL) {
        return;
    }
    for (i = 0; i < slot->count; i++) {
        if (idx == 2) {
            modCostumeAcc_Show(&slot->models[i], 2, show);
            modCostumeAcc_Show(&slot->models[i], 3, show);
        } else {
            modCostumeAcc_Show(&slot->models[i], idx, show);
        }
    }
}

/* drawn like kirby's hat, and hidden with it by the same subaction flag */
void modCostumeAcc_Draw(Fighter_GObj* gobj, s32 pass, Mtx vmtx)
{
    Fighter* fp = GET_FIGHTER(gobj);
    modCostumeAcc_Fighter* slot = modCostumeAcc_Slot(fp);
    s32 i;

    if (slot == NULL || !fp->x2225_b2) {
        return;
    }
    for (i = 0; i < slot->count; i++) {
        modCostumeAcc_Model* model = &slot->models[i];

        modCostumeAcc_Follow(model,
                             HSD_JObjGetMtxPtr(fp->parts[model->bone].joint));
        HSD_JObjDispAll(model->jobj, vmtx, HSD_GObj_80390EB8(pass), 0);
    }
}
