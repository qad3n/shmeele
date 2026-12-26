#ifndef MOD_TRAINING_FIGHTER_H
#define MOD_TRAINING_FIGHTER_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <melee/lb/forward.h>

#include <sysdolphin/baselib/controller.h>

#define kFighterNone (-1)
#define kFighterNobody (-1)

typedef struct MotionRange
{
	s32 first;
	s32 last;
} MotionRange;

Fighter* modFighterFind(s32 slot);
bool modFighterWithin(const MotionRange* range, s32 motion);
bool modFighterFlinching(Fighter* fighter);
s32 modFighterHitstun(Fighter* fighter);
bool modFighterStunned(Fighter* fighter);
bool modFighterActable(Fighter* fighter);
bool modFighterReeling(Fighter* fighter);
Fighter* modFighterGrabber(Fighter* fighter);
bool modFighterAttacking(Fighter* fighter);
bool modFighterLive(const HitCapsule* hit);
bool modFighterTouchable(Fighter* fighter);
HurtCapsuleState modFighterProtection(Fighter* fighter);
HSD_Pad modFighterInputs(Fighter* fighter);
s32 modFighterIntangible(Fighter* fighter);
s32 modFighterInvincible(Fighter* fighter);
bool modFighterScripted(Fighter* fighter);
s32 modFighterHang(Fighter* fighter);
s32 modFighterRegrab(Fighter* fighter);
bool modFighterRefused(Fighter* fighter);

#endif
