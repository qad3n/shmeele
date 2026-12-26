#include "dress.h"

#include "costume.h"
#include "drift.h"
#include <mod/core/gobj.h>
#include <mod/core/log.h>

extern "C"
{
#include <melee/ft/dobjlist.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/types.h>
#include <melee/lb/lb_00F9.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
}

namespace dress
{
	namespace
	{
		// four players and their twins
		const s32 kWearers = 8;
		// ftParts_80075650 asserts past this
		const s32 kMeshes = 32;
		// mirrors Dress in tools/costumepack.py
		const s32 kAccessories = 2;
		const s32 kDynamics = 4;
		const u32 kAttached = JOBJ_USER_DEF_MTX | JOBJ_MTX_INDEP_PARENT | JOBJ_MTX_INDEP_SRT;

		// checked by check_dress in tools/costumepack.py
		struct Accessory
		{
			/* +0 */ HSD_Joint* joint;
			/* +4 */ s32 bone;
			/* +8 */ s32 count;
			/* +C */ BoneDynamicsTemplate** dynamics;
			/* +10 */ FtPartsDesc parts;
		};

		struct Dress
		{
			/* +0 */ FtPartsDesc* parts;
			/* +4 */ void* materials;
			/* +8 */ s32 count;
			/* +C */ Accessory** accessories;
		};

		struct Model
		{
			void follow(Mtx bone);
			void show(s32 index, bool shown);

			HSD_JObj* jobj;
			s32 bone;
			FtPartsVis vis;
			DObjList dobjs;
			HSD_DObj* meshes[kMeshes];
			s32 count;
			DynamicsDesc dynamics[kDynamics];
		};

		struct Wearer
		{
			Fighter* fighter;
			s32 count;
			Model models[kAccessories];
		};

		const char kSymbol[] = "mexCostume";

		Wearer g_wearers[kWearers];

		Dress* open(Fighter* fighter)
		{
			if (costume::base(fighter->kind, fighter->costume_id) == fighter->costume_id)
				return NULL;

			UnkCostumeStruct* list = CostumeListsForeachCharacter[fighter->kind].costume_list;
			if (list[fighter->costume_id].x14_archive == NULL)
				return NULL;

			return static_cast<Dress*>(HSD_ArchiveGetPublicAddress(list[fighter->costume_id].x14_archive, kSymbol));
		}

		// must list the models the fighter code switches
		FtPartsDesc* pick(Fighter* fighter)
		{
			Dress* dress = open(fighter);

			if (dress == NULL || dress->parts == NULL)
				return NULL;

			if (dress->parts->model_num != fighter->ft_data->x8->x0.model_num)
			{
				log::warn("costume parts refused, %d models for kind %d", dress->parts->model_num, fighter->kind);
				return NULL;
			}

			return dress->parts;
		}

		Wearer* find(Fighter* fighter)
		{
			for (s32 i = 0; i < kWearers; i++)
			{
				if (g_wearers[i].fighter == fighter)
					return &g_wearers[i];
			}

			return NULL;
		}

		void Model::follow(Mtx bone)
		{
			HSD_JObjCopyMtx(jobj, bone);

			jobj->flags |= kAttached;

			HSD_JObjSetMtxDirty(jobj);
		}

		void add(Fighter_GObj* gobj, Model& model, Accessory& desc)
		{
			Fighter* fighter = gobj::data<Fighter>(gobj);

			ftPartsPObjSetDefaultClass();

			model.jobj = HSD_JObjLoadJoint(desc.joint);

			ftPartsPObjClearDefaultClass();

			model.bone = desc.bone;
			model.dobjs.count = 0;
			model.dobjs.data = model.meshes;

			ftParts_80075650(gobj, model.jobj, &model.dobjs);

			if (desc.parts.model_num != 0)
				ftParts_8007487C(&desc.parts, &model.vis, 0, &model.dobjs, &model.dobjs);
			else
			{
				for (u32 i = 0; i < ARRAY_SIZE(model.vis.xC); i++)
					model.vis.xC[i] = NULL;

				model.vis.model_num = 0;
			}

			model.follow(fighter->parts[model.bone].joint->mtx);

			model.count = 0;
			for (s32 i = 0; i < desc.count && i < kDynamics; i++)
			{
				BoneDynamicsTemplate* bones = desc.dynamics[i];
				HSD_JObj* jobj = NULL;

				lb_80011E24(model.jobj, &jobj, bones->bone_id, -1);
				lb_8000FD48(jobj, &model.dynamics[i], bones->dyn_desc.count);
				lb_80011710(&bones->dyn_desc, &model.dynamics[i]);

				model.count++;
			}
		}

		void Model::show(s32 index, bool shown)
		{
			if (shown)
				ftParts_80074CA0(&vis, index, &dobjs);
			else
				ftParts_80074D7C(&vis, index, &dobjs);
		}
	}

	void init(Fighter* fighter)
	{
		FtPartsDesc* parts = pick(fighter);

		if (parts != NULL)
		{
			ftParts_8007487C(parts, &fighter->x5AC, 0, &fighter->dobj_list, &fighter->x203C);
			return;
		}

		ftParts_8007487C(&fighter->ft_data->x8->x0, &fighter->x5AC, costume::base(fighter->kind, fighter->costume_id), &fighter->dobj_list, &fighter->x203C);
	}

	// own parts table counts as costume 0
	u32 index(Fighter* fighter)
	{
		if (pick(fighter) != NULL)
			return 0;

		return costume::base(fighter->kind, fighter->costume_id);
	}

	// a match end wipes fighters without destroy
	void forget()
	{
		for (s32 i = 0; i < kWearers; i++)
			g_wearers[i].fighter = NULL;
	}

	void create(Fighter_GObj* gobj)
	{
		Fighter* fighter = gobj::data<Fighter>(gobj);
		Dress* dress = open(fighter);

		if (dress == NULL || dress->count == 0)
			return;

		Wearer* wearer = find(NULL);
		if (wearer == NULL)
		{
			log::warn("costume accessories skipped, no free slot");
			return;
		}

		wearer->fighter = fighter;
		wearer->count = 0;
		for (s32 i = 0; i < dress->count && i < kAccessories; i++)
		{
			add(gobj, wearer->models[i], *dress->accessories[i]);

			wearer->count++;
		}

		log::debug("costume accessories %d on kind %d costume %d", wearer->count, fighter->kind, fighter->costume_id);
	}

	void destroy(Fighter* fighter)
	{
		Wearer* wearer = find(fighter);

		if (wearer == NULL)
			return;

		for (s32 i = 0; i < wearer->count; i++)
		{
			Model* model = &wearer->models[i];

			for (s32 j = 0; j < model->count; j++)
				lb_8000FD18(&model->dynamics[j]);

			HSD_JObjRemoveAll(model->jobj);
		}

		wearer->fighter = NULL;
	}

	// ground test stays off
	void update(Fighter_GObj* gobj)
	{
		Fighter* fighter = gobj::data<Fighter>(gobj);
		Wearer* wearer = find(fighter);

		drift::update(fighter);

		if (wearer == NULL)
			return;

		for (s32 i = 0; i < wearer->count; i++)
		{
			Model* model = &wearer->models[i];

			if (model->count == 0)
				continue;

			model->follow(fighter->parts[model->bone].joint->mtx);

			for (s32 j = 0; j < model->count; j++)
				lb_8001044C(&model->dynamics[j], fighter->x1670, fighter->x166C, fighter->cur_pos.y, fighter->x2228_b1, static_cast<Fighter_Part>(0), 0, false);
		}
	}

	// mirrors ftParts_800750C8
	void toggle(Fighter* fighter, s32 index, bool shown)
	{
		Wearer* wearer = find(fighter);

		if (wearer == NULL)
			return;

		for (s32 i = 0; i < wearer->count; i++)
		{
			if (index == 2)
			{
				wearer->models[i].show(2, shown);
				wearer->models[i].show(3, shown);
			}
			else
				wearer->models[i].show(index, shown);
		}
	}

	// shares the hide flag of kirby's hat
	void draw(Fighter_GObj* gobj, s32 pass, Mtx view)
	{
		Fighter* fighter = gobj::data<Fighter>(gobj);
		Wearer* wearer = find(fighter);

		if (wearer == NULL || !fighter->x2225_b2)
			return;

		for (s32 i = 0; i < wearer->count; i++)
		{
			Model* model = &wearer->models[i];

			model->follow(HSD_JObjGetMtxPtr(fighter->parts[model->bone].joint));

			HSD_JObjDispAll(model->jobj, view, HSD_GObj_80390EB8(pass), 0);
		}
	}
}
