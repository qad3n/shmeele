#include "art.h"

#include "costume.h"
#include "dress.h"
#include <mod/core/gobj.h>
#include <mod/core/heap.h>
#include <mod/core/interrupts.h>
#include <mod/core/log.h>
#include <mod/core/model.h>
#include <mod/core/versus.h>

extern "C"
{
#include <dolphin/dvd.h>
#include <dolphin/gx/GXEnum.h>
#include <dolphin/os.h>
#include <dolphin/os/OSCache.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmresult.h>
#include <melee/gm/types.h>
#include <melee/lb/lb_0195.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjuserdata.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

	extern struct ResultsData lbl_8046DBE8;
}

namespace art
{
	namespace
	{
		const s32 kDoors = 4;
		const s32 kPortraits = kDoors * 8;
		// ahead of fighter preloads at priority 2
		const s32 kUrgent = 1;
		// both fighters of an icon for every player
		const s32 kStocks = kDoors * 2;
		const s32 kSwaps = 16;
		// results panel joint of a player's icon
		const s32 kIcon = 7;
		// links freed with the select screen
		const s32 kClass = 4;
		const s32 kLink = 5;
		const s32 kPrio = 0x80;

		// fixed size records from tools/costumepack.py
		struct Sheet
		{
			const char* file;
			u16 width;
			u16 height;
			GXTexFmt format;
			u16 colors;
			s32 pixels;
			s32 size;
		};

		struct Swap
		{
			HSD_TObj* tobj;
			HSD_Tlut* tlut;
			HSD_ImageDesc* image;
			void* lut;
			GXTlutFmt fmt;
			u16 count;
		};

		// the file has to come first
		struct Picture
		{
			DVDFileInfo file;
			const Sheet* sheet;
			HSD_ImageDesc image;
			HSD_TlutDesc tlut;
			volatile s16 row;
			volatile s16 reading;
		};

		struct Door
		{
			bool live;
			s16 row;
			u8 ckind;
			u8 joint;
		};

		// lower is kept longer
		enum Rank
		{
			RankShown,
			RankColor,
			RankStale,
			RankFree,
		};

		const Sheet kPortrait = { "MnSlCoMd.dat", 136, 188, GX_TF_C8, 256, 136 * 188, 136 * 188 + 256 * sizeof(u16) };
		const Sheet kStock = { "IfCoMd.dat", 24, 24, GX_TF_C4, 16, 24 * 24 / 2, 24 * 24 / 2 + 16 * sizeof(u16) };

		Picture g_stocks[kStocks];
		s32 g_held;
		u8* g_records;
		Door g_doors[kDoors];
		Picture g_pool[kPortraits];
		s32 g_count;
		bool g_wanted;
		DVDFileInfo g_file;
		volatile s32 g_pending;
		volatile bool g_failed;
		bool g_done;
		Swap g_swaps[kSwaps];
		s32 g_swapped;

		// a texture anim picks the palette by index
		HSD_Tlut* palette(HSD_TObj* tobj)
		{
			if (tobj->tluttbl != NULL && tobj->tlut_no != static_cast<u8>(-1))
				return tobj->tluttbl[tobj->tlut_no];

			return tobj->tlut;
		}

		void apply(HSD_TObj* tobj, Picture& picture)
		{
			HSD_Tlut* tlut = palette(tobj);

			if (tlut == NULL || g_swapped >= kSwaps)
				return;

			Swap* swap = &g_swaps[g_swapped++];
			swap->tobj = tobj;
			swap->tlut = tlut;
			swap->image = tobj->imagedesc;
			swap->lut = tlut->lut;
			swap->fmt = tlut->fmt;
			swap->count = tlut->n_entries;
			tobj->imagedesc = &picture.image;
			tlut->lut = picture.tlut.lut;
			tlut->fmt = picture.tlut.fmt;
			tlut->n_entries = picture.tlut.n_entries;
		}

		void restore()
		{
			while (g_swapped > 0)
			{
				Swap* swap = &g_swaps[--g_swapped];

				swap->tobj->imagedesc = swap->image;
				swap->tlut->lut = swap->lut;
				swap->tlut->fmt = swap->fmt;
				swap->tlut->n_entries = swap->count;
			}
		}

		void render(HSD_GObj* gobj, intptr_t code)
		{
			HSD_GObj_JObjCallback(gobj, code);

			restore();
		}

		// runs off the disc interrupt
		void landed(s32 result, DVDFileInfo* file)
		{
			Picture* picture = reinterpret_cast<Picture*>(file);

			if (result == picture->sheet->size)
				picture->row = picture->reading;
			else
				g_failed = true;

			picture->reading = -1;
			g_pending--;
		}

		Picture* find(Picture* pictures, s32 count, s32 row)
		{
			for (s32 i = 0; i < count; i++)
			{
				if (pictures[i].row == row)
					return &pictures[i];
			}

			return NULL;
		}

		Rank rate(s32 row)
		{
			Rank rank = RankStale;

			if (row < 0)
				return RankFree;

			for (s32 door = 0; door < kDoors; door++)
			{
				Door* state = &g_doors[door];

				if (!state->live)
					continue;

				if (state->row == row)
					return RankShown;

				if (costume::find(state->ckind, -1, costume::row(row)->slot) == row)
					rank = RankColor;
			}

			return rank;
		}

		s32 next(Rank& rank)
		{
			rank = RankShown;

			for (s32 door = 0; door < kDoors; door++)
			{
				Door* state = &g_doors[door];

				if (state->live && state->row >= 0 && find(g_pool, g_count, state->row) == NULL)
					return state->row;
			}

			rank = RankColor;

			for (s32 door = 0; door < kDoors; door++)
			{
				Door* state = &g_doors[door];

				if (!state->live)
					continue;

				u8 colors = costume::colors(state->ckind);

				for (u8 slot = gm_GetNumCostumesForCKind(state->ckind); slot < colors; slot++)
				{
					s32 row = costume::find(state->ckind, -1, slot);

					if (row >= 0 && find(g_pool, g_count, row) == NULL)
						return row;
				}
			}

			return -1;
		}

		s32 weakest(Rank& rank)
		{
			s32 victim = 0;

			rank = RankShown;

			for (s32 i = 0; i < g_count; i++)
			{
				Rank held = rate(g_pool[i].row);

				if (held > rank)
				{
					rank = held;
					victim = i;
				}
			}

			return victim;
		}

		bool queue(Picture& picture, s32 row)
		{
			interrupts::Guard guard;
			s32 size = picture.sheet->size;

			if (!DVDReadAsyncPrio(&picture.file, picture.image.image_ptr, size, row * size, landed, kUrgent))
				return false;

			g_pending++;
			return true;
		}

		bool read(Picture& picture, const DVDFileInfo& file, s32 row)
		{
			picture.file = file;
			picture.row = -1;
			picture.reading = row;

			DCInvalidateRange(picture.image.image_ptr, picture.sheet->size);

			if (queue(picture, row))
				return true;

			picture.reading = -1;

			log::warn("costume picture %d read refused from %s", row, picture.sheet->file);
			return false;
		}

		void await()
		{
			while (g_pending != 0)
				lb_800195D0();
		}

		void fetch()
		{
			Rank wanted;
			Rank held;

			if (g_pending != 0 || g_done)
				return;

			if (g_failed)
			{
				log::error("costume portrait read failed");

				g_failed = false;
				g_done = true;
				return;
			}

			s32 row = next(wanted);
			if (row < 0)
			{
				g_done = true;
				return;
			}

			s32 victim = weakest(held);

			if (held <= wanted || !read(g_pool[victim], g_file, row))
				g_done = true;
		}

		void setup(Picture& picture, const Sheet& sheet, u8* record)
		{
			picture.sheet = &sheet;
			picture.row = -1;
			picture.reading = -1;
			picture.image.image_ptr = record;
			picture.image.width = sheet.width;
			picture.image.height = sheet.height;
			picture.image.format = sheet.format;
			picture.image.mipmap = 0;
			picture.image.minLOD = 0.0f;
			picture.image.maxLOD = 0.0f;
			picture.tlut.lut = reinterpret_cast<u16*>(record + sheet.pixels);
			picture.tlut.fmt = GX_TL_RGB5A3;
			picture.tlut.tlut_name = 0;
			picture.tlut.n_entries = sheet.colors;
		}

		Picture* grow()
		{
			u8* record = static_cast<u8*>(heap::alloc(kPortrait.size));

			if (record == NULL)
				return NULL;

			Picture* portrait = &g_pool[g_count++];
			setup(*portrait, kPortrait, record);
			return portrait;
		}

		void fill()
		{
			s32 count = kDoors * costume::slots();

			if (count > kPortraits)
				count = kPortraits;

			while (g_count < count && grow() != NULL)
			{}

			log::debug("costume portraits %d of %d", g_count, count);
		}

		void cancel(Picture* pictures, s32 count)
		{
			for (s32 i = 0; i < count; i++)
			{
				if (pictures[i].reading >= 0)
					DVDCancel(&pictures[i].file.cb);
			}
		}

		void drop()
		{
			cancel(g_pool, g_count);

			g_pending = 0;
			g_failed = false;
			g_done = false;
			g_wanted = false;
			g_count = 0;

			for (s32 door = 0; door < kDoors; door++)
			{
				g_doors[door].live = false;
				g_doors[door].row = -1;
			}
		}

		// runs when another menu replaces the screen
		void release(void* pool)
		{
			s32 count = g_count;

			drop();

			for (s32 i = 0; i < count; i++)
				heap::free(g_pool[i].image.image_ptr);
		}

		bool claimed(s32 row)
		{
			for (s32 i = 0; i < g_count; i++)
			{
				if (g_pool[i].row == row || g_pool[i].reading == row)
					return true;
			}

			return false;
		}

		bool fits(HSD_TObj* tobj)
		{
			HSD_ImageDesc* image = tobj->imagedesc;

			return image != NULL && image->width == kStock.width && image->height == kStock.height && image->format == kStock.format;
		}

		void paint(HSD_JObj* jobj, Picture& stock)
		{
			for (HSD_DObj* dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next)
			{
				HSD_TObj* tobj = dobj->mobj != NULL ? dobj->mobj->tobj : NULL;

				if (tobj != NULL && fits(tobj))
					apply(tobj, stock);
			}

			for (HSD_JObj* child = jobj->child; child != NULL; child = child->next)
				paint(child, stock);
		}

		void replace(HSD_JObj* jobj, s32 row)
		{
			Picture* stock = row < 0 ? NULL : find(g_stocks, g_held, row);

			if (stock != NULL)
				paint(jobj, *stock);
		}

		s32 lookup(struct MatchPlayerData* player) { return costume::find(player->ckind, player->ftkind, player->x3_u.x0.x3_b0); }

		bool attach(const Sheet& sheet, DVDFileInfo& file)
		{
			s32 entry = costume::entry(sheet.file);

			return entry != -1 && DVDFastOpen(entry, &file);
		}

		s32 collect(s16* rows, s32 count, s32 row)
		{
			if (row < 0)
				return count;

			for (s32 i = 0; i < count; i++)
			{
				if (rows[i] == row)
					return count;
			}

			rows[count] = row;
			return count + 1;
		}

		void request(const s16* rows, s32 count)
		{
			DVDFileInfo file;

			if (count == 0 || !attach(kStock, file))
				return;

			g_records = static_cast<u8*>(heap::alloc(count * kStock.size));
			if (g_records == NULL)
			{
				log::warn("costume stocks left out, no memory");
				return;
			}

			g_held = count;

			for (s32 i = 0; i < count; i++)
				setup(g_stocks[i], kStock, g_records + i * kStock.size);

			for (s32 i = 0; i < count && read(g_stocks[i], file, rows[i]); i++)
			{}

			await();

			if (g_failed)
			{
				log::error("costume stock read failed");

				g_failed = false;
			}

			log::debug("costume stocks %d", count);
		}
	}

	// the pool is taken after the screen's objects
	void open()
	{
		drop();

		if (!attach(kPortrait, g_file))
			return;

		HSD_GObj* gobj = GObj_Create(kClass, kLink, kPrio);
		GObj_InitUserData(gobj, kClass, release, g_pool);

		g_wanted = true;
	}

	void ready()
	{
		if (!g_wanted)
			return;

		for (s32 door = 0; door < kDoors; door++)
		{
			Door* state = &g_doors[door];

			if (!state->live || state->row < 0 || claimed(state->row))
				continue;

			Picture* portrait = grow();
			if (portrait == NULL || !read(*portrait, g_file, state->row))
				break;
		}

		await();
	}

	// runs at every scene end
	void close()
	{
		cancel(g_stocks, g_held);

		g_held = 0;
		g_records = NULL;

		drop();

		dress::forget();
	}

	u8 door(s32 door, u8 joint, u8 ckind, u8 color)
	{
		Door* state = &g_doors[door];
		s32 row = -1;

		if (versus::match(gm_GetCurrentGameMode()))
			row = costume::find(ckind, -1, color);

		if (!state->live || row != state->row || ckind != state->ckind)
			g_done = false;

		state->live = true;
		state->row = row;
		state->ckind = ckind;
		state->joint = joint;

		if (row < 0)
			return costume::icon(static_cast<CharacterKind>(ckind), -1, color);

		return costume::row(row)->base;
	}

	void draw(HSD_GObj* gobj, intptr_t code)
	{
		HSD_JObj* root = gobj::model(gobj);

		if (g_wanted)
		{
			g_wanted = false;

			fill();
		}

		if (g_count != 0)
			fetch();

		for (s32 door = 0; door < kDoors; door++)
		{
			Door* state = &g_doors[door];
			HSD_JObj* jobj;

			if (!state->live || state->row < 0)
				continue;

			Picture* portrait = find(g_pool, g_count, state->row);
			if (portrait == NULL)
				continue;

			lb_80011E24(root, &jobj, state->joint, -1);

			HSD_TObj* tobj = jobj != NULL ? model::find(jobj) : NULL;
			if (tobj != NULL)
				apply(tobj, *portrait);
		}

		render(gobj, code);
	}

	void load()
	{
		s16 rows[kStocks];
		s32 count = 0;

		if (!versus::match(gm_GetCurrentGameMode()))
			return;

		for (s32 player = 0; player < kDoors; player++)
		{
			if (Player_GetPlayerSlotType(player) == Gm_PKind_NA)
				continue;

			s32 row = costume::find(Player_GetPlayerCharacter(player), -1, Player_GetCostumeId(player));
			if (row < 0)
				continue;

			count = collect(rows, count, row);
			count = collect(rows, count, costume::partner(row));
		}

		request(rows, count);
	}

	void reload()
	{
		struct MatchPlayerData* players = lbl_8046DBE8.x94->player_standings;
		s16 rows[kStocks];
		s32 count = 0;

		if (!versus::match(gm_GetCurrentGameMode()))
			return;

		for (s32 slot = 0; slot < kDoors; slot++)
		{
			if (players[slot].pkind != Gm_PKind_NA)
				count = collect(rows, count, lookup(&players[slot]));
		}

		request(rows, count);
	}

	void unload()
	{
		heap::free(g_records);

		g_records = NULL;
		g_held = 0;
	}

	void stock(HSD_GObj* gobj, intptr_t code, s32 player)
	{
		if (g_held != 0)
			replace(gobj::model(gobj), costume::find(Player_GetPlayerCharacter(player), Player_80036394(player), Player_GetCostumeId(player)));

		render(gobj, code);
	}

	void results(HSD_GObj* gobj, intptr_t code)
	{
		struct ResultsData* data = &lbl_8046DBE8;

		for (s32 slot = 0; g_held != 0 && slot < kDoors; slot++)
		{
			struct MatchPlayerData* player = &data->x94->player_standings[slot];
			HSD_JObj* icon = data->player_data[slot].jobjs[kIcon];

			if (player->pkind != Gm_PKind_NA && icon != NULL)
				replace(icon, lookup(player));
		}

		fn_80175038(gobj, code);

		restore();
	}
}
