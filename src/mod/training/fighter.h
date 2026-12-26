#ifndef MOD_TRAINING_FIGHTER_H
#define MOD_TRAINING_FIGHTER_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <melee/lb/forward.h>

#include <sysdolphin/baselib/controller.h>

	// melee/ft/fighter.h only compiles as c
	extern ftCommonData* p_ftCommonData;
}

namespace fighter
{
	const s32 kNone = -1;
	const s32 kNobody = -1;

	struct Span
	{
		s32 first;
		s32 last;

		bool holds(s32 motion) const;
	};

	Fighter* find(s32 slot);
	bool flinching(Fighter* fighter);
	s32 hitstun(Fighter* fighter);
	bool stunned(Fighter* fighter);
	bool actable(Fighter* fighter);
	bool reeling(Fighter* fighter);
	Fighter* grabber(Fighter* fighter);
	bool attacking(Fighter* fighter);
	bool live(const HitCapsule& hit);
	bool touchable(Fighter* fighter);
	HurtCapsuleState protection(Fighter* fighter);
	HSD_Pad inputs(Fighter* fighter);
	s32 intangible(Fighter* fighter);
	s32 invincible(Fighter* fighter);
	bool scripted(Fighter* fighter);
	s32 hang(Fighter* fighter);
	s32 regrab(Fighter* fighter);
	bool refused(Fighter* fighter);
}

#endif
