#ifndef MOD_FIGHTERSTATE_H
#define MOD_FIGHTERSTATE_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <sysdolphin/baselib/controller.h>

#define NO_FRAMES -1

typedef struct MotionRange {
    s32 first;
    s32 last;
} MotionRange;

Fighter* modFighterState_Get(s32 slot);
bool modFighterState_InRange(const MotionRange* range, s32 motion);
bool modFighterState_InHitstun(Fighter* fp);
s32 modFighterState_HitstunLeft(Fighter* fp);
bool modFighterState_IsStunned(Fighter* fp);
bool modFighterState_CanAct(Fighter* fp);
bool modFighterState_Reeling(Fighter* fp);
Fighter* modFighterState_Grabber(Fighter* fp);
bool modFighterState_HitActive(Fighter* fp);
HSD_Pad modFighterState_BusyInputs(Fighter* fp);
s32 modFighterState_IntangibleLeft(Fighter* fp);
s32 modFighterState_InvincibleLeft(Fighter* fp);
bool modFighterState_ScriptIntangible(Fighter* fp);
s32 modFighterState_HangLeft(Fighter* fp);
s32 modFighterState_RegrabLeft(Fighter* fp);
bool modFighterState_LedgeTaken(Fighter* fp);

#endif
