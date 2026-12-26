#ifndef MOD_TRAINING_FIGHTERSTATE_H
#define MOD_TRAINING_FIGHTERSTATE_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <melee/lb/forward.h>

#include <sysdolphin/baselib/controller.h>

#define kFighterNoFrames (-1)
#define kFighterNoPlayer (-1)

typedef struct MotionRange
{
	s32 first;
	s32 last;
} MotionRange;

Fighter* modFighterStateFind(s32 slot);
bool modFighterStateInRange(const MotionRange* range, s32 motion);
bool modFighterStateInHitstun(Fighter* fighter);
s32 modFighterStateHitstunLeft(Fighter* fighter);
bool modFighterStateStunned(Fighter* fighter);
bool modFighterStateActable(Fighter* fighter);
bool modFighterStateReeling(Fighter* fighter);
Fighter* modFighterStateGrabber(Fighter* fighter);
bool modFighterStateHitActive(Fighter* fighter);
bool modFighterStateHitLive(const HitCapsule* hit);
bool modFighterStateTouchable(Fighter* fighter);
HurtCapsuleState modFighterStateProtection(Fighter* fighter);
HSD_Pad modFighterStateBusyInputs(Fighter* fighter);
s32 modFighterStateIntangibleLeft(Fighter* fighter);
s32 modFighterStateInvincibleLeft(Fighter* fighter);
bool modFighterStateScriptIntangible(Fighter* fighter);
s32 modFighterStateHangLeft(Fighter* fighter);
s32 modFighterStateRegrabLeft(Fighter* fighter);
bool modFighterStateLedgeTaken(Fighter* fighter);

#endif
