#ifndef MOD_DEBUGCFG_H
#define MOD_DEBUGCFG_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

typedef enum ModSetting {
    ModSetting_InputDisplay,
    ModSetting_HitboxDisplay,
    ModSetting_FrameData,
    ModSetting_LedgeInfo,
    ModSetting_FrameStep,
    ModSetting_Combo,
    ModSetting_Count,
} ModSetting;

typedef enum ModInputLevel {
    ModInput_Off,
    ModInput_On,
} ModInputLevel;

typedef enum ModHitboxLevel {
    ModHitbox_Off,
    ModHitbox_Active,
    ModHitbox_Always,
} ModHitboxLevel;

typedef enum ModFrameDataLevel {
    ModFrameData_Off,
    ModFrameData_Basic,
    ModFrameData_Full,
} ModFrameDataLevel;

typedef enum ModLedgeInfoLevel {
    ModLedgeInfo_Off,
    ModLedgeInfo_On,
    ModLedgeInfo_Boxes,
} ModLedgeInfoLevel;

typedef enum ModFrameStepLevel {
    ModFrameStep_Off,
    ModFrameStep_On,
} ModFrameStepLevel;

typedef enum ModComboLevel {
    ModCombo_Off,
    ModCombo_On,
} ModComboLevel;

u8 modDebugCfg_Get(ModSetting setting);
void modDebugCfg_Set(ModSetting setting, u8 value);
u8 modDebugCfg_ValueCount(ModSetting setting);
bool modDebugCfg_Applies(void);
bool modDebugCfg_IsTraining(void);

#endif
