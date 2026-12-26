#ifndef MOD_TRAINING_DEBUGCFG_H
#define MOD_TRAINING_DEBUGCFG_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

typedef enum ModSetting
{
	ModSettingInputDisplay,
	ModSettingHitboxDisplay,
	ModSettingFrameData,
	ModSettingLedgeInfo,
	ModSettingFrameStep,
	ModSettingCombo,
	ModSettingLaunch,
	ModSettingTech,
	ModSettingCount,
} ModSetting;

typedef enum ModInput
{
	ModInputOff,
	ModInputOn,
} ModInput;

typedef enum ModHitbox
{
	ModHitboxOff,
	ModHitboxActive,
	ModHitboxAlways,
} ModHitbox;

typedef enum ModFrameData
{
	ModFrameDataOff,
	ModFrameDataBasic,
	ModFrameDataFull,
} ModFrameData;

typedef enum ModLedgeInfo
{
	ModLedgeInfoOff,
	ModLedgeInfoOn,
	ModLedgeInfoBoxes,
} ModLedgeInfo;

typedef enum ModFrameStep
{
	ModFrameStepOff,
	ModFrameStepOn,
} ModFrameStep;

typedef enum ModCombo
{
	ModComboOff,
	ModComboOn,
} ModCombo;

typedef enum ModLaunch
{
	ModLaunchOff,
	ModLaunchPath,
	ModLaunchFull,
} ModLaunch;

typedef enum ModTech
{
	ModTechOff,
	ModTechOn,
} ModTech;

u8 modDebugCfgValue(ModSetting setting);
void modDebugCfgSet(ModSetting setting, u8 value);
u8 modDebugCfgCount(ModSetting setting);
bool modDebugCfgApplies(void);
void modDebugCfgReport(void);
bool modDebugCfgTraining(void);

#endif
