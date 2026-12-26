#include "menu.h"

#include "config.h"
#include <mod/core/label.h>
#include <mod/core/log.h>

extern "C"
{
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace menu
{
	namespace
	{
		const s32 kCount = 9;
		const s32 kDeflicker = 0xBD;
		const s32 kBadge = 5;

		enum Page
		{
			PageScreen,
			PageTraining,
		};

		enum Focus
		{
			FocusDeflicker,
			FocusEntry,
			FocusCount,
		};

		struct Row
		{
			const char* label;
			config::Setting setting;
			const char* const* values;
			const char* top;
			const char* bottom;
		};

		const char* const kHitbox[] = { "OFF", "ACTIVE", "ALWAYS" };
		const char* const kFrames[] = { "OFF", "BASIC", "FULL" };
		const char* const kToggle[] = { "OFF", "ON" };
		const char* const kLaunch[] = { "OFF", "PATH", "FULL" };
		const char* const kLedge[] = { "OFF", "ON", "BOXES" };

		const Row kRows[kCount] =
		{
			{ "Input Display", config::Inputs, kToggle, "Show buttons and sticks.", "Unusable presses turn red." },
			{ "Hitbox Display", config::Hitbox, kHitbox, "ACTIVE shows boxes in attacks.", "ALWAYS keeps body boxes on." },
			{ "Launch Display", config::Launch, kLaunch, "PATH shows where hits lead.", "FULL adds DI range and angles." },
			{ "Landing Display", config::Landing, kToggle, "Show the path fighters fall.", "Outlines mark where they land." },
			{ "Frame Data", config::Frames, kFrames, "Show moves and frame counts.", "FULL adds frame advantage." },
			{ "Tech Timing", config::Tech, kToggle, "Show L-cancel and tech timing.", "Misses show early or late." },
			{ "Ledge Info", config::Ledge, kLedge, "ON shows ledge timers.", "BOXES adds ledge grab range." },
			{ "Frame Step", config::Step, kToggle, "Press Z in the Training menu.", "Z steps and START resumes." },
			{ "Combo Display", config::Combo, kToggle, "Count the hits of each combo.", "The total damage stays shown." },
		};

		// sample preview joints page two covers
		const s32 kJoints[] = { 1, 2, 3, 4 };

		const struct
		{
			f32 offset;
			f32 entry;
			label::Font row;
			label::Font page;
			Vec2 heading;
			Vec2 list;
			f32 pitch;
			f32 gap;
			f32 desc;
		} kLayout = { 3.5f, -164.0f, { 0.024f, 0.032f }, { 0.032f, 0.042f }, { 2.0f, 6.8f }, { 2.0f, 5.0f }, 1.35f, 14.0f, 8.0f };

		const GXColor kSelected = { 0xFF, 0xFF, 0xFF, 0xFF };
		const GXColor kIdle = { 0x80, 0x80, 0x80, 0xFF };
		const GXColor kOn = { 0x30, 0xE0, 0x30, 0xFF };
		const GXColor kOff = { 0xB4, 0xB4, 0xB4, 0xFF };
		const GXColor kHeading = { 0xA0, 0xA0, 0xA0, 0xFF };

		Page g_page;
		s32 g_focus;
		HSD_Text* g_entry;
		HSD_Text* g_title;
		HSD_Text* g_rows[kCount];
		u32 g_flags[ARRAY_SIZE(kJoints)];

		void explain(Menu* menu)
		{
			label::free(menu->text);

			if (g_page == PageScreen)
			{
				if (g_focus == FocusDeflicker)
					Menu_InitCenterText(menu, kDeflicker);
				else
					menu->text = label::desc(kLayout.desc, "Choose what to show in battle.", "Learn timing and hitboxes.");

				return;
			}

			const Row* row = &kRows[g_focus];
			menu->text = label::desc(kLayout.desc, row->top, row->bottom);
		}

		HSD_JObj* joint(HSD_JObj* root, s32 i)
		{
			HSD_JObj* jobj = NULL;

			lb_80011E24(root, &jobj, kJoints[i], -1);
			return jobj;
		}

		void save(HSD_JObj* root)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kJoints); i++)
			{
				HSD_JObj* jobj = joint(root, i);

				if (jobj != NULL)
					g_flags[i] = jobj->flags;
			}
		}

		void restore(HSD_JObj* root)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kJoints); i++)
			{
				HSD_JObj* jobj = joint(root, i);

				if (jobj != NULL)
					jobj->flags = g_flags[i];
			}
		}

		// the screen animations own these joints
		void hide(HSD_JObj* root)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kJoints); i++)
			{
				HSD_JObj* jobj = joint(root, i);

				if (jobj != NULL)
					jobj->flags |= JOBJ_HIDDEN;
			}
		}

		void open(Page page, Menu* menu, HSD_JObj* root)
		{
			sfxMove();

			if (page == PageTraining)
				save(root);
			else
				restore(root);

			g_page = page;
			g_focus = page == PageTraining ? 0 : FocusEntry;

			free();

			explain(menu);
		}

		void move(u64 events, s32 count, Menu* menu)
		{
			sfxMove();

			if ((events & MenuInput_Up) != 0)
				g_focus = (g_focus + count - 1) % count;
			else
				g_focus = (g_focus + 1) % count;

			free();

			explain(menu);
		}

		void step(s32 delta)
		{
			const Row* row = &kRows[g_focus];
			s32 count = config::count(row->setting);

			sfxMove();

			config::set(row->setting, (config::value(row->setting) + count + delta) % count);

			log::info("%s set %s", row->label, row->values[config::value(row->setting)]);

			label::free(g_rows[g_focus]);
		}

		bool choose(u64 events, Menu* menu, HSD_JObj* root)
		{
			if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
			{
				move(events, FocusCount, menu);
				return true;
			}

			if (g_focus == FocusEntry && (events & MenuInput_AButton) != 0)
			{
				open(PageTraining, menu, root);
				return true;
			}

			return false;
		}

		bool edit(u64 events, Menu* menu, HSD_JObj* root)
		{
			if ((events & MenuInput_Back) != 0)
			{
				open(PageScreen, menu, root);
				return true;
			}

			if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
				move(events, kCount, menu);
			else if ((events & MenuInput_Left) != 0)
				step(-1);
			else if ((events & (MenuInput_Right | MenuInput_AButton)) != 0)
				step(1);

			// page two swallows all input
			return true;
		}

		HSD_Text* create(const Row* row, bool focused)
		{
			u8 value = config::value(row->setting);
			HSD_Text* text = label::create(row->label, kLayout.page.width, kLayout.page.height);

			HSD_SisLib_803A6B98(text, kLayout.gap / kLayout.page.width, 0.0f, row->values[value]);

			label::tint(text, 0, focused ? kSelected : kIdle);
			label::tint(text, 1, value != 0 ? kOn : kOff);
			return text;
		}

		void list(HSD_JObj* root)
		{
			Vec3 pos;

			hide(root);

			if (g_title == NULL)
			{
				g_title = label::create("TRAINING DISPLAY", kLayout.row.width, kLayout.row.height);
				label::tint(g_title, 0, kHeading);
			}

			pos.x = kLayout.heading.x;
			pos.y = kLayout.heading.y;
			pos.z = 0.0f;

			label::place(g_title, pos);

			for (s32 i = 0; i < kCount; i++)
			{
				if (g_rows[i] == NULL)
					g_rows[i] = create(&kRows[i], g_focus == i);

				pos.x = kLayout.list.x;
				pos.y = kLayout.list.y - kLayout.pitch * i;

				label::place(g_rows[i], pos);
			}
		}

		void present(HSD_JObj* root)
		{
			HSD_JObj* badge;

			if (g_entry == NULL)
			{
				g_entry = label::create("Training Display", kLayout.row.width, kLayout.row.height);
				label::tint(g_entry, 0, g_focus == FocusEntry ? kSelected : kIdle);
			}

			lb_80011E24(root, &badge, kBadge, -1);

			label::follow(g_entry, badge);

			g_entry->pos_x += kLayout.entry * kLayout.row.width;
			g_entry->pos_y += kLayout.offset;
		}
	}

	void free()
	{
		label::free(g_entry);
		label::free(g_title);

		for (s32 i = 0; i < kCount; i++)
			label::free(g_rows[i]);
	}

	// already freed by the previous screen
	void reset()
	{
		g_page = PageScreen;
		g_focus = FocusDeflicker;
		g_entry = NULL;
		g_title = NULL;

		for (s32 i = 0; i < kCount; i++)
			g_rows[i] = NULL;
	}

	bool input(u64 events, Menu* menu, HSD_JObj* root)
	{
		if (g_page == PageTraining)
			return edit(events, menu, root);

		return choose(events, menu, root);
	}

	void update(HSD_JObj* root)
	{
		if (g_page == PageTraining)
			list(root);
		else
			present(root);
	}
}
