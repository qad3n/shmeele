#include "loader.h"

#include <mod/core/gobj.h>
#include <mod/core/log.h>
#include <mod/rules/hazards.h>

extern "C"
{
#include <stdio.h>

#include <melee/gr/granime.h>
#include <melee/gr/grdisplay.h>
#include <melee/gr/grmaterial.h>
#include <melee/gr/groldpupupu.h>
#include <melee/gr/ground.h>
#include <melee/gr/grtseak.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/mobj.h>
}

namespace loader
{
	namespace
	{
		// Dream Land has 9 archive sets
		const s32 kSets = 9;
		const u32 kLights = 0xC0000000;
		// the far pass draws first
		const s32 kPass = 2;
		const s32 kRender = RENDER_ZMODE_ALWAYS | RENDER_NO_ZUPDATE;
		const s32 kLink = 3;
		const s32 kPrio = 4;

		struct Swap
		{
			StageData* data;
			StageCallbacks* callbacks;
			Event on_init;
		};

		// names tools/stagepack.py installs
		const char kFile[] = "/GrMd%02d.dat";
		const char kTrack[] = "md%02d_%d.hps";

		s32 g_preload = stages::kNone;
		s32 g_current = stages::kNone;
		s32 g_bgm = kSilent;
		u8 g_turn;
		char g_file[16];
		char g_track[16];
		Swap g_swap;
		StageCallbacks g_callbacks[kSets];

		// only bases tools/stagepack.py lets change
		StageData* const kDescriptors[] =
		{
			&grOp_StageData,
			&grTSk_StageData,
		};

		s32 pick(StKind kind)
		{
			if (stages::find(kind) == NULL)
				return stages::kNone;

			return stages::index(kind);
		}

		char* path(s32 index)
		{
			sprintf(g_file, kFile, index);
			return g_file;
		}

		StageData* find(StKind vanilla)
		{
			GrKind grkind = Stage_8022519C(vanilla);

			for (s32 i = 0; i < ARRAY_SIZE(kDescriptors); i++)
			{
				if (kDescriptors[i]->grkind == grkind)
					return kDescriptors[i];
			}

			return NULL;
		}

		// same draw setup as grOldPupupu_80211110
		void backdrop(Ground_GObj* gobj)
		{
			Ground* ground = gobj::data<Ground>(gobj);

			ground->x11_flags.b012 = kPass;

			grMaterial_801C8858(gobj::model(gobj), kRender);
		}

		void animate(Ground_GObj* gobj)
		{
			Ground* ground = gobj::data<Ground>(gobj);

			grAnime_801C8138(gobj, ground->map_id, 0);
		}

		void sky(Ground_GObj* gobj)
		{
			animate(gobj);

			backdrop(gobj);
		}

		void solid(Ground_GObj* gobj)
		{
			Ground* ground = gobj::data<Ground>(gobj);

			Ground_InitMapColl(gobj::model(gobj), ground->map_id);

			animate(gobj);
		}

		void update(Ground_GObj* gobj) { Ground_UpdateMapColl(gobj); }

		// mirrors the stage files map gobj setup
		void create(s32 set)
		{
			StageCallbacks* callbacks = &g_callbacks[set];
			Ground_GObj* gobj = Ground_GetStageGObj(set);

			if (gobj == NULL)
			{
				log::error("stage init has no gobj for set %d", set);
				return;
			}

			Ground* ground = gobj::data<Ground>(gobj);
			ground->x8_callback = NULL;
			ground->xC_callback = NULL;

			GObj_SetupGXLink(gobj, grDisplay_801C5DB0, kLink, 0);

			callbacks->on_init(gobj);

			if (callbacks->gobj_proc != NULL)
				HSD_GObj_SetupProc(gobj, callbacks->gobj_proc, kPrio);
		}

		// replaces an init inside the stage file
		void generic()
		{
			const stages::Pack* row = current();

			if ((row->flags & stages::kRespawn) != 0)
				stage_info.unk8C.b5 = true;

			for (s32 set = 0; set < row->sets; set++)
				create(set);

			Ground_801C39C0();
			Ground_801C3BB4();
		}

		void vanilla()
		{
			g_swap.on_init();

			Ground_GObj* gobj = Ground_GetMapGObj(current()->sky);
			if (gobj == NULL)
			{
				log::error("stage init has no sky set");
				return;
			}

			gobj::data<Ground>(gobj)->x10_flags.b2 = 0;

			backdrop(gobj);
		}

		void build(const stages::Pack& row)
		{
			for (s32 set = 0; set < kSets; set++)
			{
				StageCallbacks* callbacks = &g_callbacks[set];

				// unbound sets may carry junk bind counts
				bool collision = (row.collision >> set) & 1;

				callbacks->on_init = animate;
				callbacks->gobj_proc = NULL;

				if (collision)
				{
					callbacks->on_init = solid;
					callbacks->gobj_proc = update;
				}
				else if (set == row.sky)
					callbacks->on_init = sky;

				callbacks->callback1 = NULL;
				callbacks->callback3 = NULL;
				callbacks->x10.flags = set == row.lights ? kLights : 0;
			}
		}

		void restore()
		{
			if (g_swap.data == NULL)
				return;

			g_swap.data->callbacks = g_swap.callbacks;
			g_swap.data->on_init = g_swap.on_init;
			g_swap.data = NULL;
		}

		void replace(const stages::Pack& row)
		{
			if (row.sets == 0 && row.sky == stages::kUnset)
				return;

			StageData* data = find(static_cast<StKind>(row.base));
			if (data == NULL || row.sets > kSets)
			{
				log::error("stage init cannot change base %d", row.base);
				return;
			}

			g_swap.data = data;
			g_swap.callbacks = data->callbacks;
			g_swap.on_init = data->on_init;

			if (row.sets != 0)
			{
				build(row);

				data->callbacks = g_callbacks;
				data->on_init = generic;

				log::debug("stage init generic %d sets, sky %d, lights %d, collision %x", row.sets, row.sky, row.lights, row.collision);
			}
			else
			{
				data->on_init = vanilla;

				log::debug("stage init base with sky %d", row.sky);
			}
		}
	}

	// the game only knows the base id
	StKind base(StKind kind)
	{
		const stages::Pack* row = stages::find(kind);

		if (row != NULL)
			return static_cast<StKind>(row->base);

		if (stages::index(kind) != stages::kNone)
		{
			log::error("stage %d is not in the stage list", kind);
			return St_Kind_Battle;
		}

		return kind;
	}

	StKind preload(StKind kind)
	{
		g_preload = pick(kind);
		return base(kind);
	}

	StKind enter(StKind kind)
	{
		restore();

		g_current = pick(kind);
		if (g_current != stages::kNone)
		{
			log::info("stage load %s on base %d", path(g_current), base(kind));

			replace(*current());
		}

		hazards::report(base(kind));
		return base(kind);
	}

	// no target test spawns on mod stages
	bool spawns() { return g_current == stages::kNone; }

	const char* redirect(const char* file)
	{
		if (g_preload == stages::kNone)
			return file;

		return path(g_preload);
	}

	char* file(char* file)
	{
		if (g_current == stages::kNone)
			return file;

		return path(g_current);
	}

	const stages::Pack* current() { return stages::find(stages::kind(g_current)); }

	s32 index() { return g_current; }

	// music starts last in match setup
	void ready()
	{
		g_bgm = kSilent;

		if (current() != NULL)
			log::info("stage ready %s", path(g_current));
	}

	void queue(s32 bgm, s32 index, s32 track)
	{
		sprintf(g_track, kTrack, index, track);

		g_bgm = bgm;
	}

	// tracks take turns without rng
	void arm(s32 bgm)
	{
		const stages::Pack* row = current();

		ready();

		if (row == NULL || row->tracks == 0)
			return;

		queue(bgm, g_current, g_turn++ % row->tracks);
	}

	// one shot per music start
	const char* track(s32 bgm, const char* file)
	{
		bool armed = g_bgm == bgm;

		g_bgm = kSilent;

		if (!armed)
			return file;

		log::info("stage music %s", g_track);
		return g_track;
	}
}
