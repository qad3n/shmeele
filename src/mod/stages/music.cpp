#include "music.h"

#include "loader.h"
#include "page.h"
#include "stages.h"
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/core/versus.h>

extern "C"
{
#include <stdio.h>
#include <string.h>

#include <dolphin/pad.h>
#include <melee/gm/gm_1A36.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace music
{
	namespace
	{
		const s32 kNone = -1;
		const u32 kOpen = HSD_PAD_X;
		// merged repeat state of every port
		const s32 kMerged = 4;
		const s32 kRows = 10;
		const s32 kOwn = 8;
		const s32 kEntries = 136;
		const s32 kName = 32;

		enum Part
		{
			PartDim,
			PartBack,
			PartTop,
			PartBottom,
			PartLeft,
			PartRight,
			PartRule,
			PartTitle,
			PartCount,
		};

		enum Hint
		{
			HintPage,
			HintMusic,
			HintCount,
		};

		// draws over every stage select model
		const struct
		{
			u16 kind;
			u8 link;
			u8 prio;
			u8 layer;
			u8 order;
		} kCanvas = { 7, 8, 0x80, 4, 0xFF };

		// world units at z 0
		const struct
		{
			f32 width;
			f32 header;
			f32 pitch;
			f32 footer;
			f32 frame;
			f32 pad;
			f32 rule;
			label::Font dim;
			label::Font row;
			label::Font title;
			struct
			{
				label::Font font;
				f32 right;
				f32 bottom;
				f32 pitch;
				f32 width;
			} hint;
		} kLayout = { 30.0f, 3.4f, 2.2f, 1.0f, 0.15f, 0.8f, 0.08f, { 96.0f, 52.0f }, { 0.045f, 0.05f }, { 0.052f, 0.058f }, { { 0.036f, 0.04f }, 1.3f, -17.8f, 1.6f, 16.0f } };

		// Sound Test names in alphabetical order
		struct Song
		{
			s8 bgm;
			const char* name;
		};

		const Song kSongs[] =
		{
			{ 0x02, "Balloon Fight" },
			{ 0x3F, "Battle Theme" },
			{ 0x51, "Battlefield" },
			{ 0x03, "Big Blue" },
			{ 0x61, "Brinstar" },
			{ 0x33, "Brinstar Depths" },
			{ 0x06, "Corneria" },
			{ 0x07, "Dr. Mario" },
			{ 0x3A, "Dream Land N64" },
			{ 0x1F, "EarthBound" },
			{ 0x4E, "Final Destination" },
			{ 0x01, "Fire Emblem" },
			{ 0x1E, "Flat Zone" },
			{ 0x31, "Fountain of Dreams" },
			{ 0x22, "Great Bay" },
			{ 0x23, "Green Greens" },
			{ 0x28, "Icicle Mountain" },
			{ 0x32, "Jungle Japes" },
			{ 0x21, "Kongo Jungle" },
			{ 0x39, "Kongo Jungle N64" },
			{ 0x37, "Mach Rider" },
			{ 0x3C, "Mother" },
			{ 0x3D, "Mother 2" },
			{ 0x26, "Multi-Man Melee 1" },
			{ 0x27, "Multi-Man Melee 2" },
			{ 0x29, "Mushroom Kingdom" },
			{ 0x2B, "Mushroom Kingdom II" },
			{ 0x38, "Mute City" },
			{ 0x41, "Poke Floats" },
			{ 0x40, "Pokemon Stadium" },
			{ 0x04, "Princess Peach's Castle" },
			{ 0x42, "Rainbow Cruise" },
			{ 0x4A, "Saria's Theme" },
			{ 0x4D, "Super Mario Bros. 3" },
			{ 0x4B, "Temple" },
			{ 0x54, "Venom" },
			{ 0x5F, "Yoshi's Island" },
			{ 0x3B, "Yoshi's Island N64" },
			{ 0x60, "Yoshi's Story" },
		};

		// songs of each stage's grGroundParam row
		struct Stage
		{
			u8 kind;
			s8 main;
			s8 alt;
		};

		const Stage kStages[] =
		{
			{ St_Kind_Izumi, 0x31, loader::kSilent },
			{ St_Kind_PStadium, 0x40, 0x3F },
			{ St_Kind_Castle, 0x04, loader::kSilent },
			{ St_Kind_Kongo, 0x21, loader::kSilent },
			{ St_Kind_Zebes, 0x61, loader::kSilent },
			{ St_Kind_Corneria, 0x06, loader::kSilent },
			{ St_Kind_Story, 0x60, loader::kSilent },
			{ St_Kind_Onett, 0x3C, 0x3D },
			{ St_Kind_MuteCity, 0x38, loader::kSilent },
			{ St_Kind_RCruise, 0x42, loader::kSilent },
			{ St_Kind_Garden, 0x32, loader::kSilent },
			{ St_Kind_GreatBay, 0x22, 0x4A },
			{ St_Kind_Shrine, 0x4B, 0x01 },
			{ St_Kind_Kraid, 0x33, loader::kSilent },
			{ St_Kind_Yoster, 0x5F, 0x4D },
			{ St_Kind_Greens, 0x23, loader::kSilent },
			{ St_Kind_Fourside, 0x1F, loader::kSilent },
			{ St_Kind_Inishie1, 0x29, 0x07 },
			{ St_Kind_Inishie2, 0x2B, 0x07 },
			{ St_Kind_Venom, 0x54, loader::kSilent },
			{ St_Kind_Pura, 0x41, loader::kSilent },
			{ St_Kind_BigBlue, 0x03, 0x37 },
			{ St_Kind_Icemt, 0x28, 0x02 },
			{ St_Kind_Flatzone, 0x1E, loader::kSilent },
			{ St_Kind_OldPupupu, 0x3A, loader::kSilent },
			{ St_Kind_OldYoshi, 0x3B, loader::kSilent },
			{ St_Kind_OldKongo, 0x39, loader::kSilent },
			{ St_Kind_Battle, 0x51, 0x26 },
			{ St_Kind_Last, 0x4E, 0x27 },
		};

		// mod track when bgm is loader::kSilent
		struct Entry
		{
			void write(char* name) const;

			s8 bgm;
			s8 stage;
			u8 track;
		};

		const GXColor kDim = { 0x00, 0x00, 0x00, 0x90 };
		const GXColor kBack = { 0x00, 0x00, 0x00, 0xE0 };
		const GXColor kFrame = { 0xCC, 0xCC, 0xCC, 0xFF };
		const GXColor kRule = { 0x80, 0x80, 0x80, 0xFF };
		const GXColor kHighlight = { 0xFF, 0xFF, 0xFF, 0x38 };
		const GXColor kSelected = { 0xFF, 0xFF, 0xFF, 0xFF };
		const GXColor kIdle = { 0xA0, 0xA0, 0xA0, 0xFF };
		const GXColor kHint = { 0xB4, 0xB4, 0xB4, 0xFF };

		const char* const kHints[HintCount] =
		{
			"Z  %s",
			"X  Music",
		};

		Entry g_list[kEntries];
		s32 g_count;
		s32 g_own;
		s32 g_cursor;
		s32 g_scroll;

		s32 g_canvas = kNone;
		HSD_Text* g_parts[PartCount];
		HSD_Text* g_rows[kRows];
		HSD_Text* g_bar;
		HSD_Text* g_divider;
		HSD_Text* g_counter;
		HSD_Text* g_hints[HintCount];
		u8 g_page;
		bool g_opened;

		Entry g_pick;
		bool g_picked;
		u8 g_slot;

		// kept for sudden death
		bool g_armed;
		u8 g_mode;

		const char* title(s32 bgm)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kSongs); i++)
			{
				if (kSongs[i].bgm == bgm)
					return kSongs[i].name;
			}

			return "";
		}

		void Entry::write(char* name) const
		{
			if (bgm != loader::kSilent)
			{
				strcpy(name, title(bgm));
				return;
			}

			const stages::Pack* row = stages::find(stages::kind(stage));
			if (row != NULL && row->tracks > 1)
			{
				sprintf(name, "%s %d", stages::name(stage), track + 1);
				return;
			}

			strcpy(name, stages::name(stage));
		}

		s32 lower(s32 letter) { return letter >= 'A' && letter <= 'Z' ? letter - 'A' + 'a' : letter; }

		s32 compare(const char* left, const char* right)
		{
			while (*left != '\0' && lower(*left) == lower(*right))
			{
				left++;
				right++;
			}

			return lower(*left) - lower(*right);
		}

		void add(s32 bgm, s32 stage, s32 track)
		{
			if (g_count >= kEntries)
			{
				log::warn("stage music list is full");
				return;
			}

			Entry* entry = &g_list[g_count++];
			entry->bgm = bgm;
			entry->stage = stage;
			entry->track = track;
		}

		void insert(s32 bgm, s32 stage, s32 track)
		{
			char name[kName];
			char other[kName];
			Entry entry;
			s32 i;

			if (g_count >= kEntries)
			{
				log::warn("stage music list is full");
				return;
			}

			entry.bgm = bgm;
			entry.stage = stage;
			entry.track = track;

			entry.write(name);

			for (i = g_count; i > g_own; i--)
			{
				g_list[i - 1].write(other);

				if (compare(other, name) <= 0)
					break;

				g_list[i] = g_list[i - 1];
			}

			g_list[i] = entry;
			g_count++;
		}

		const Stage* find(StKind kind)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kStages); i++)
			{
				if (kStages[i].kind == kind)
					return &kStages[i];
			}

			return NULL;
		}

		void gather(StKind kind)
		{
			const stages::Pack* row = stages::find(kind);

			if (row != NULL && row->tracks != 0)
			{
				for (s32 i = 0; i < row->tracks && i < kOwn; i++)
					add(loader::kSilent, stages::index(kind), i);

				return;
			}

			const Stage* stage = find(row != NULL ? static_cast<StKind>(row->base) : kind);
			if (stage == NULL)
				return;

			add(stage->main, stages::kNone, 0);

			if (stage->alt != loader::kSilent)
				add(stage->alt, stages::kNone, 0);
		}

		void build(StKind kind)
		{
			g_count = 0;

			gather(kind);

			g_own = g_count;

			for (s32 i = 0; i < ARRAY_SIZE(kSongs); i++)
				insert(kSongs[i].bgm, stages::kNone, 0);

			for (s32 i = 0; i < stages::count(); i++)
			{
				const stages::Pack* row = stages::find(stages::kind(i));

				for (s32 track = 0; row != NULL && track < row->tracks; track++)
					insert(loader::kSilent, i, track);
			}
		}

		f32 peak() { return (kLayout.header + kRows * kLayout.pitch + kLayout.footer) / 2; }

		HSD_Text* box(f32 left, f32 top, f32 width, f32 height, const GXColor& color)
		{
			HSD_Text* text = label::blank(label::kSpare, g_canvas, 1.0f, 1.0f);

			text->pos_x = left;
			text->pos_y = -top;
			text->pos_z = 0.0f;
			text->box_size_x = width;
			text->box_size_y = height;
			text->bg_color = color;
			return text;
		}

		// sis aligns a line around its x origin
		f32 origin(label::Align align, f32 box)
		{
			switch (align)
			{
				case label::Center:
					return box / 2;

				case label::Right:
					return box;

				default:
					return 0.0f;
			}
		}

		HSD_Text* print(f32 left, f32 y, f32 width, label::Align align, const label::Font& font, const char* str, const GXColor& color)
		{
			HSD_Text* text = label::blank(label::kSpare, g_canvas, font.width, font.height);
			Vec3 pos;

			pos.x = left;
			pos.y = y;
			pos.z = 0.0f;

			label::place(text, pos);

			text->box_size_x = width / font.width;
			text->default_alignment = align;
			text->default_fitting = true;

			s32 line = HSD_SisLib_803A6B98(text, origin(align, text->box_size_x), 0.0f, "%s", str);
			label::tint(text, line, color);
			return text;
		}

		void panel()
		{
			HSD_Text** parts = g_parts;
			f32 top = peak();
			f32 left = -kLayout.width / 2;
			f32 edge = kLayout.frame;

			parts[PartDim] = box(-kLayout.dim.width / 2, kLayout.dim.height / 2, kLayout.dim.width, kLayout.dim.height, kDim);
			parts[PartBack] = box(left, top, kLayout.width, top * 2, kBack);
			parts[PartTop] = box(left, top, kLayout.width, edge, kFrame);
			parts[PartBottom] = box(left, edge - top, kLayout.width, edge, kFrame);
			parts[PartLeft] = box(left, top, edge, top * 2, kFrame);
			parts[PartRight] = box(-left - edge, top, edge, top * 2, kFrame);
			parts[PartRule] = box(left + kLayout.pad, top - kLayout.header, kLayout.width - kLayout.pad * 2, kLayout.rule, kRule);
			parts[PartTitle] = print(left, top - kLayout.header / 2, kLayout.width, label::Center, kLayout.title, "Music", kSelected);
		}

		void clear()
		{
			label::free(g_bar);
			label::free(g_divider);
			label::free(g_counter);

			for (s32 i = 0; i < kRows; i++)
				label::free(g_rows[i]);
		}

		void draw()
		{
			f32 top = peak() - kLayout.header;
			f32 left = -kLayout.width / 2 + kLayout.pad;
			f32 width = kLayout.width - kLayout.pad * 2;
			s32 own = g_own - g_scroll;
			char name[kName];

			clear();

			g_bar = box(left, top - kLayout.pitch * (g_cursor - g_scroll), width, kLayout.pitch, kHighlight);

			if (own > 0 && own < kRows)
				g_divider = box(left, top - kLayout.pitch * own + kLayout.rule / 2, width, kLayout.rule, kRule);

			for (s32 i = 0; i < kRows; i++)
			{
				s32 index = g_scroll + i;

				if (index >= g_count)
					break;

				g_list[index].write(name);

				g_rows[i] = print(left, top - kLayout.pitch * (i + 0.5f), width, label::Center, kLayout.row, name, index == g_cursor ? kSelected : kIdle);
			}

			sprintf(name, "%d/%d", g_cursor + 1, g_count);

			g_counter = print(left, peak() - kLayout.header / 2, width, label::Right, kLayout.hint.font, name, kIdle);
		}

		// hints end at the STAGE SELECT logo
		void place(Hint hint, const char* text) { g_hints[hint] = print(kLayout.hint.right - kLayout.hint.width, kLayout.hint.bottom + kLayout.hint.pitch * (HintCount - 1 - hint), kLayout.hint.width, label::Right, kLayout.hint.font, text, kHint); }

		void refresh()
		{
			char text[kName];

			label::free(g_hints[HintPage]);

			g_page = page::current();

			sprintf(text, kHints[HintPage], page::next());

			place(HintPage, text);
		}

		void prepare()
		{
			place(HintMusic, kHints[HintMusic]);

			if (page::count() != 0)
				refresh();
		}

		void reveal(bool shown)
		{
			for (s32 i = 0; i < HintCount; i++)
			{
				if (g_hints[i] != NULL)
					g_hints[i]->hidden = !shown;
			}
		}

		void hide()
		{
			clear();

			for (s32 i = 0; i < PartCount; i++)
				label::free(g_parts[i]);

			reveal(true);

			g_opened = false;
		}

		void show(u8 hover)
		{
			StKind kind = page::kind(hover);

			if (kind == stages::kNone || g_canvas == kNone)
				return;

			build(kind);

			if (g_count == 0)
				return;

			g_cursor = 0;
			g_scroll = 0;

			reveal(false);

			panel();

			draw();

			g_opened = true;

			sfxForward();

			log::debug("stage music list for stage %d, %d songs", kind, g_count);
		}

		void move(s32 step)
		{
			s32 count = g_count;

			g_cursor = (g_cursor + step + count) % count;
			if (g_cursor < g_scroll)
				g_scroll = g_cursor;
			else if (g_cursor >= g_scroll + kRows)
				g_scroll = g_cursor - kRows + 1;

			draw();

			sfxMove();
		}

		void choose(u8 hover)
		{
			char name[kName];

			g_pick = g_list[g_cursor];
			g_picked = true;
			g_slot = hover;

			g_pick.write(name);

			log::info("stage music picks %s", name);
		}

		// a soft reset never closes the screen
		void forget()
		{
			g_picked = false;
			g_opened = false;
			g_canvas = kNone;
			g_bar = NULL;
			g_divider = NULL;
			g_counter = NULL;

			for (s32 i = 0; i < PartCount; i++)
				g_parts[i] = NULL;

			for (s32 i = 0; i < kRows; i++)
				g_rows[i] = NULL;

			for (s32 i = 0; i < HintCount; i++)
				g_hints[i] = NULL;
		}
	}

	void create(HSD_GObj* camera)
	{
		forget();

		if (!versus::match(gm_GetCurrentGameMode()))
			return;

		g_canvas = HSD_SisLib_803A611C(label::kSpare, camera, kCanvas.kind, kCanvas.link, kCanvas.prio, kCanvas.layer, kCanvas.order, 0);

		prepare();
	}

	// a pick hands the screen an A press
	void think(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover)
	{
		if (g_hints[HintPage] != NULL && g_page != page::current())
			refresh();

		if (!g_opened)
		{
			if (busy || (*trigger & kOpen) == 0)
				return;

			show(hover);

			if (!g_opened)
				return;

			*trigger = 0;
			*stickX = 0;
			*stickY = 0;
			return;
		}

		u64 repeat = gm_801A36C0(port < 0 ? kMerged : port);

		if ((*trigger & HSD_PAD_A) != 0)
		{
			choose(hover);

			hide();

			*trigger = HSD_PAD_A;
		}
		else if ((*trigger & (HSD_PAD_B | kOpen)) != 0)
		{
			hide();

			sfxBack();

			*trigger = 0;
		}
		else
		{
			if ((repeat & PAD_ANY_UP) != 0)
				move(-1);
			else if ((repeat & PAD_ANY_DOWN) != 0)
				move(1);
			else if ((repeat & PAD_ANY_LEFT) != 0)
				move(-kRows);
			else if ((repeat & PAD_ANY_RIGHT) != 0)
				move(kRows);

			*trigger = 0;
		}

		*stickX = 0;
		*stickY = 0;
	}

	void close(bool start, u8 hover)
	{
		g_armed = start && g_picked && hover == g_slot;
		g_mode = gm_GetCurrentGameMode();

		if (g_armed)
			log::debug("stage music armed");

		forget();
	}

	// runs after the vanilla pick
	s32 start(s32 bgm)
	{
		const Entry* pick = &g_pick;

		if (!g_armed || gm_GetCurrentGameMode() != g_mode)
		{
			loader::arm(bgm);
			return bgm;
		}

		loader::ready();

		if (pick->bgm == loader::kSilent)
		{
			loader::queue(bgm, pick->stage, pick->track);
			return bgm;
		}

		log::info("stage music plays bgm %d", pick->bgm);
		return pick->bgm;
	}
}
