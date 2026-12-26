#include "combo.h"

#include "config.h"
#include "fighter.h"
#include "hud.h"
#include <mod/core/log.h>

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include <melee/ft/types.h>
#include <melee/if/ifall.h>
#include <melee/pl/player.h>
#include <melee/pl/types.h>
}

namespace combo
{
	namespace
	{
		// frames after the flinch ends
		const s32 kGrace = 12;
		const s32 kHold = 90;
		const s32 kPop = 8;
		const s32 kShake = 14;
		// DmgNum reach under the card origin
		const f32 kUnder = 10.6f;
		const f32 kPad = 0.3f;
		// glyph cells are blank on top
		const f32 kGap = -0.3f;

		struct Heat
		{
			s32 hits;
			GXColor color;
		};

		struct Slot
		{
			s32 find(s32 attacker);
			void tint(const GXColor& color);
			void swell(f32 scale);
			void impact(s32 dealt);
			void warm();
			void tally(Fighter* target);
			void land(Fighter* attacker, s32 victim, s32 hits);
			void strike(s32 attacker);
			void grab(s32 victim);
			void finish(s32 attacker);
			void whiff(s32 attacker);
			bool cut(s32 attacker, Fighter* target);
			void expire(s32 attacker);
			void build(char* str);
			void animate(f32 x, f32 y);
			void show(s32 player);

			hud::Line line;
			s32 stale;
			s32 victim;
			bool live;
			s32 hits;
			f32 percent;
			s32 damage;
			s32 idle;
			s32 hold;
			bool grabbed;
			bool swung;
			u16 swing;
			u16 hit;
			s32 pop;
			f32 scale;
			s32 shake;
			f32 size;
			s32 heat;
		};

		const GXColor kDone = { 0xF0, 0xF0, 0xF0, 0xFF };

		const Heat kHeats[] =
		{
			{ 1, { 0xFF, 0xE0, 0x60, 0xFF } },
			{ 3, { 0xFF, 0xB0, 0x40, 0xFF } },
			{ 5, { 0xFF, 0x70, 0x30, 0xFF } },
			{ 8, { 0xFF, 0x40, 0x40, 0xFF } },
		};

		// fixed table without rng
		const s8 kJitter[][2] =
		{
			{ 1, -1 },
			{ -1, 1 },
			{ 1, 1 },
			{ -1, -1 },
			{ 0, 1 },
			{ 1, 0 },
			{ -1, 0 },
		};

		const struct
		{
			struct
			{
				f32 hit;
				f32 heavy;
				f32 finish;
			} pop;
			struct
			{
				s32 heavy;
				s32 shake;
			} damage;
			f32 jolt;
			struct
			{
				s32 hits;
				s32 damage;
			} big;
		} kFeel = { { 0.25f, 0.45f, 0.6f }, { 13, 30 }, 0.7f, { 4, 40 } };

		const fighter::Span kDead = { ftCo_MS_DeadDown, ftCo_MS_DeadUpFallHitCameraIce };

		Slot g_slots[hud::kPlayers];
		f32 g_percents[hud::kPlayers];

		// a clank also reaches the stale queue
		s32 Slot::find(s32 attacker)
		{
			s32 found = fighter::kNobody;

			for (s32 i = 0; i < hud::kPlayers; i++)
			{
				Fighter* fighter = i != attacker ? fighter::find(i) : NULL;

				if (fighter == NULL || fighter->dmg.x1830_percent <= g_percents[i])
					continue;
				if (i == victim || fighter->dmg.x18c4_source_ply == attacker)
					return i;

				if (found == fighter::kNobody)
					found = i;
			}

			return found;
		}

		void Slot::tint(const GXColor& color)
		{
			if (line.ready())
				line.tint(color);
		}

		void Slot::swell(f32 scale)
		{
			pop = kPop;
			this->scale = scale;
		}

		void Slot::impact(s32 dealt)
		{
			if (dealt < kFeel.damage.heavy)
			{
				swell(kFeel.pop.hit);
				return;
			}

			swell(kFeel.pop.heavy);

			shake = kShake;
			size = kFeel.jolt * MIN(dealt, kFeel.damage.shake) / kFeel.damage.shake;
		}

		void Slot::warm()
		{
			s32 heat = this->heat;

			while (heat + 1 < ARRAY_SIZE(kHeats) && hits >= kHeats[heat + 1].hits)
				heat++;

			if (heat != this->heat)
			{
				this->heat = heat;

				tint(kHeats[heat].color);
			}
		}

		void Slot::tally(Fighter* target) { damage = static_cast<s32>(target->dmg.x1830_percent - percent); }

		void Slot::land(Fighter* attacker, s32 victim, s32 hits)
		{
			hit = attacker->x206C_attack_instance;

			if (!live || victim != this->victim)
			{
				live = true;
				this->victim = victim;
				this->hits = 0;
				percent = g_percents[victim];
				damage = 0;
				heat = 0;

				tint(kHeats[0].color);
			}

			s32 before = damage;

			this->hits += hits;

			tally(fighter::find(victim));

			idle = 0;

			impact(damage - before);

			warm();
		}

		// one push per landed attack
		void Slot::strike(s32 attacker)
		{
			StaleMoveTable* table = Player_GetStaleMoveTableIndexPtr(attacker);

			while (stale != table->current_index)
			{
				u16 move = table->StaleMoves[stale].move_id;

				stale = (stale + 1) % ARRAY_SIZE(table->StaleMoves);

				s32 victim = move != FtMoveId_None ? find(attacker) : fighter::kNobody;
				if (victim != fighter::kNobody)
					land(fighter::find(attacker), victim, 1);
			}
		}

		void Slot::grab(s32 victim)
		{
			Fighter* fighter = fighter::find(victim);
			Fighter* grabber = fighter != NULL ? fighter::grabber(fighter) : NULL;
			bool grabbed = grabber != NULL && grabber->player_idx < hud::kPlayers;

			if (grabbed && !this->grabbed)
				g_slots[grabber->player_idx].land(grabber, victim, 0);

			this->grabbed = grabbed;
		}

		void Slot::finish(s32 attacker)
		{
			live = false;
			hold = kHold;

			tint(kDone);

			if (hits >= kFeel.big.hits || damage >= kFeel.big.damage)
				swell(kFeel.pop.finish);

			if (hits > 1)
				log::debug("combo P%d %d hits %d%%", attacker + 1, hits, damage);
		}

		// an attack instance that had hitboxes out
		void Slot::whiff(s32 attacker)
		{
			Fighter* fighter = fighter::find(attacker);

			if (fighter == NULL)
			{
				swung = false;
				return;
			}

			if (fighter->x206C_attack_instance != swing)
			{
				bool missed = swung && hit != swing && fighter->victim_gobj == NULL;

				swing = fighter->x206C_attack_instance;
				swung = false;

				if (missed && live)
					finish(attacker);
			}

			if (fighter::attacking(fighter))
				swung = true;
		}

		bool Slot::cut(s32 attacker, Fighter* target)
		{
			Fighter* fighter = fighter::find(attacker);

			return target == NULL || kDead.holds(target->motion_id) || (fighter != NULL && fighter::flinching(fighter));
		}

		// reaction state and not hitstun
		void Slot::expire(s32 attacker)
		{
			if (!live)
			{
				if (hold > 0)
					hold--;

				return;
			}

			Fighter* target = fighter::find(victim);
			if (cut(attacker, target))
			{
				finish(attacker);
				return;
			}

			// later hits never reach the stale queue
			tally(target);

			if (fighter::reeling(target))
				idle = 0;
			else if (++idle >= kGrace)
				finish(attacker);
		}

		void Slot::build(char* str)
		{
			switch (hits)
			{
				case 0:
					sprintf(str, "GRAB");
					break;

				case 1:
					sprintf(str, "1 HIT %d%s", damage, hud::kPercent);
					break;

				default:
					sprintf(str, "%d HIT COMBO %d%s", hits, damage, hud::kPercent);
					break;
			}
		}

		void Slot::animate(f32 x, f32 y)
		{
			f32 swell = scale * pop * pop / (kPop * kPop);

			if (shake > 0)
			{
				f32 size = this->size * shake / kShake;
				const s8* jitter = kJitter[shake % ARRAY_SIZE(kJitter)];

				x += jitter[0] * size;
				y += jitter[1] * size;
				shake--;
			}

			if (pop > 0)
				pop--;

			line.scale(1.0f + swell);
			line.place(x, y);
		}

		f32 lift(f32 card)
		{
			f32 half = hud::height() / 2;
			f32 under = card - kUnder - kGap - half;

			return MAX(under, hud::bottom() + kPad + half);
		}

		void Slot::show(s32 player)
		{
			char str[hud::kChars];
			Vec3* card = ifAll_GetPlayerHUDPosition(player);

			if (!line.ready())
				return;

			bool shown = hud::visible(player) && (live || hold > 0);
			line.show(shown);

			if (!shown)
				return;

			build(str);

			animate(card->x, lift(card->y));

			line.write(str);
		}
	}

	bool on() { return config::value(config::Combo) != config::ComboOff; }

	// waits for the last slot
	void update(s32 player)
	{
		if (player != hud::kPlayers - 1)
			return;

		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			if (hud::playing(i) && fighter::find(i) != NULL)
				g_slots[i].strike(i);

			g_slots[i].grab(i);
		}

		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			g_slots[i].whiff(i);
			g_slots[i].expire(i);

			Fighter* fighter = fighter::find(i);
			if (fighter != NULL)
				g_percents[i] = fighter->dmg.x1830_percent;
		}

		for (s32 i = 0; i < hud::kPlayers; i++)
			g_slots[i].show(i);
	}

	void hide()
	{
		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			if (g_slots[i].line.ready())
				g_slots[i].line.show(false);
		}
	}

	void create()
	{
		for (s32 i = 0; i < hud::kPlayers; i++)
		{
			Slot* slot = &g_slots[i];

			slot->line.forget();

			slot->victim = fighter::kNobody;
			slot->live = false;
			slot->hits = 0;
			slot->hold = 0;
			slot->grabbed = false;
			slot->swung = false;
			slot->swing = 0;
			slot->hit = 0;
			slot->pop = 0;
			slot->shake = 0;
			slot->heat = 0;
			g_percents[i] = 0.0f;

			if (!hud::playing(i))
				continue;

			slot->stale = Player_GetStaleMoveTableIndexPtr(i)->current_index;

			slot->line.create(kHeats[0].color, label::Center);
		}
	}

	void destroy()
	{
		for (s32 i = 0; i < hud::kPlayers; i++)
			g_slots[i].line.free();
	}
}
