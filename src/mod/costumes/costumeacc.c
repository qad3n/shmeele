#include "costumeacc.h"

#include "costumedrift.h"
#include "costumelist.h"
#include <melee/ft/dobjlist.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/inlines.h>
#include <melee/ft/types.h>
#include <melee/lb/lb_00F9.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/lb/types.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>

// four players plus nana and the zelda or sheik twin
#define kWearers 8
// ftParts_80075650 asserts past this many meshes
#define kMeshes 32
// mirrors Dress in tools/costumepack.py
#define kAccessories 2
#define kDynamics 4
#define kAttached (JOBJ_USER_DEF_MTX | JOBJ_MTX_INDEP_PARENT | JOBJ_MTX_INDEP_SRT)

// checked by check_dress in tools/costumepack.py
typedef struct Accessory
{
	/* +0 */ HSD_Joint* joint;
	/* +4 */ s32 bone;
	/* +8 */ s32 dynamicsCount;
	/* +C */ BoneDynamicsTemplate** dynamics;
	/* +10 */ FtPartsDesc parts;
} Accessory;

typedef struct Dress
{
	/* +0 */ FtPartsDesc* parts;
	/* +4 */ void* materials;
	/* +8 */ s32 count;
	/* +C */ Accessory** accessories;
} Dress;

typedef struct Model
{
	HSD_JObj* jobj;
	s32 bone;
	FtPartsVis vis;
	DObjList dobjs;
	HSD_DObj* meshes[kMeshes];
	s32 dynamicsCount;
	DynamicsDesc dynamics[kDynamics];
} Model;

typedef struct Wearer
{
	Fighter* fighter;
	s32 count;
	Model models[kAccessories];
} Wearer;

static const char kSymbol[] = "mexCostume";

static Wearer g_wearers[kWearers];

// vanilla costumes never look so they stay on the vanilla path
static Dress* findDress(Fighter* fighter)
{
	UnkCostumeStruct* list;

	if (modCostumeListBase(fighter->kind, fighter->costume_id) == fighter->costume_id)
		return NULL;

	list = CostumeListsForeachCharacter[fighter->kind].costume_list;
	if (list[fighter->costume_id].x14_archive == NULL)
		return NULL;

	return HSD_ArchiveGetPublicAddress(list[fighter->costume_id].x14_archive, kSymbol);
}

// only valid when it lists the same models the fighter code switches
static FtPartsDesc* findParts(Fighter* fighter)
{
	Dress* dress = findDress(fighter);

	if (dress == NULL || dress->parts == NULL)
		return NULL;

	if (dress->parts->model_num != fighter->ft_data->x8->x0.model_num)
	{
		modLogWarn("costume parts refused, %d models for kind %d", dress->parts->model_num, fighter->kind);
		return NULL;
	}

	return dress->parts;
}

static Wearer* findWearer(Fighter* fighter)
{
	s32 i;

	for (i = 0; i < kWearers; i++)
	{
		if (g_wearers[i].fighter == fighter)
			return &g_wearers[i];
	}

	return NULL;
}

static void follow(Model* model, Mtx bone)
{
	HSD_JObjCopyMtx(model->jobj, bone);
	model->jobj->flags |= kAttached;
	HSD_JObjSetMtxDirty(model->jobj);
}

static void add(Fighter_GObj* gobj, Model* model, Accessory* desc)
{
	Fighter* fighter = GET_FIGHTER(gobj);
	s32 i;

	ftPartsPObjSetDefaultClass();
	model->jobj = HSD_JObjLoadJoint(desc->joint);
	ftPartsPObjClearDefaultClass();

	model->bone = desc->bone;
	model->dobjs.count = 0;
	model->dobjs.data = model->meshes;

	ftParts_80075650(gobj, model->jobj, &model->dobjs);

	if (desc->parts.model_num != 0)
		ftParts_8007487C(&desc->parts, &model->vis, 0, &model->dobjs, &model->dobjs);
	else
	{
		for (i = 0; i < (s32)ARRAY_SIZE(model->vis.xC); i++)
			model->vis.xC[i] = NULL;

		model->vis.model_num = 0;
	}

	follow(model, fighter->parts[model->bone].joint->mtx);

	model->dynamicsCount = 0;
	for (i = 0; i < desc->dynamicsCount && i < kDynamics; i++)
	{
		BoneDynamicsTemplate* bones = desc->dynamics[i];
		HSD_JObj* jobj = NULL;

		lb_80011E24(model->jobj, &jobj, bones->bone_id, -1);
		lb_8000FD48(jobj, &model->dynamics[i], bones->dyn_desc.count);
		lb_80011710(&bones->dyn_desc, &model->dynamics[i]);
		model->dynamicsCount++;
	}
}

static void show(Model* model, s32 index, bool shown)
{
	if (shown)
		ftParts_80074CA0(&model->vis, index, &model->dobjs);
	else
		ftParts_80074D7C(&model->vis, index, &model->dobjs);
}

void modCostumeAccInitParts(Fighter* fighter)
{
	FtPartsDesc* parts = findParts(fighter);

	if (parts != NULL)
	{
		ftParts_8007487C(parts, &fighter->x5AC, 0, &fighter->dobj_list, &fighter->x203C);
		return;
	}

	ftParts_8007487C(&fighter->ft_data->x8->x0, &fighter->x5AC, modCostumeListBase(fighter->kind, fighter->costume_id), &fighter->dobj_list, &fighter->x203C);
}

// a costume with its own parts table reads them as costume 0
u32 modCostumeAccPartsIndex(Fighter* fighter)
{
	if (findParts(fighter) != NULL)
		return 0;

	return modCostumeListBase(fighter->kind, fighter->costume_id);
}

// a match ends by wiping its heap so its fighters are never destroyed
void modCostumeAccForget(void)
{
	s32 i;

	for (i = 0; i < kWearers; i++)
		g_wearers[i].fighter = NULL;
}

void modCostumeAccCreate(Fighter_GObj* gobj)
{
	Fighter* fighter = GET_FIGHTER(gobj);
	Wearer* wearer;
	Dress* dress = findDress(fighter);
	s32 i;

	if (dress == NULL || dress->count == 0)
		return;

	wearer = findWearer(NULL);
	if (wearer == NULL)
	{
		modLogWarn("costume accessories skipped, no free slot");
		return;
	}

	wearer->fighter = fighter;
	wearer->count = 0;
	for (i = 0; i < dress->count && i < kAccessories; i++)
	{
		add(gobj, &wearer->models[i], dress->accessories[i]);
		wearer->count++;
	}

	modLogDebug("costume accessories %d on kind %d costume %d", wearer->count, fighter->kind, fighter->costume_id);
}

void modCostumeAccDestroy(Fighter* fighter)
{
	Wearer* wearer = findWearer(fighter);
	s32 i;
	s32 j;

	if (wearer == NULL)
		return;

	for (i = 0; i < wearer->count; i++)
	{
		Model* model = &wearer->models[i];

		for (j = 0; j < model->dynamicsCount; j++)
			lb_8000FD18(&model->dynamics[j]);

		HSD_JObjRemoveAll(model->jobj);
	}

	wearer->fighter = NULL;
}

// the ground test stays off so no stage collision is queried
void modCostumeAccUpdate(Fighter_GObj* gobj)
{
	Fighter* fighter = GET_FIGHTER(gobj);
	Wearer* wearer = findWearer(fighter);
	s32 i;
	s32 j;

	modCostumeDriftUpdate(fighter);

	if (wearer == NULL)
		return;

	for (i = 0; i < wearer->count; i++)
	{
		Model* model = &wearer->models[i];

		if (model->dynamicsCount == 0)
			continue;

		// reads the bone matrix as it stands and never sets it up
		follow(model, fighter->parts[model->bone].joint->mtx);

		for (j = 0; j < model->dynamicsCount; j++)
			lb_8001044C(&model->dynamics[j], fighter->x1670, fighter->x166C, fighter->cur_pos.y, fighter->x2228_b1, 0, 0, false);
	}
}

// mirrors ftParts_800750C8 so high and low poly meshes follow the body
void modCostumeAccToggle(Fighter* fighter, s32 index, bool shown)
{
	Wearer* wearer = findWearer(fighter);
	s32 i;

	if (wearer == NULL)
		return;

	for (i = 0; i < wearer->count; i++)
	{
		if (index == 2)
		{
			show(&wearer->models[i], 2, shown);
			show(&wearer->models[i], 3, shown);
		}
		else
			show(&wearer->models[i], index, shown);
	}
}

// hidden with kirby's hat by the same subaction flag
void modCostumeAccDraw(Fighter_GObj* gobj, s32 pass, Mtx view)
{
	Fighter* fighter = GET_FIGHTER(gobj);
	Wearer* wearer = findWearer(fighter);
	s32 i;

	if (wearer == NULL || !fighter->x2225_b2)
		return;

	for (i = 0; i < wearer->count; i++)
	{
		Model* model = &wearer->models[i];

		follow(model, HSD_JObjGetMtxPtr(fighter->parts[model->bone].joint));
		HSD_JObjDispAll(model->jobj, view, HSD_GObj_80390EB8(pass), 0);
	}
}
