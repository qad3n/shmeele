#ifndef MOD_TRAINING_CONFIG_H
#define MOD_TRAINING_CONFIG_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

typedef enum ModSetting
{
	ModSettingInputs,
	ModSettingHitbox,
	ModSettingFrames,
	ModSettingLedge,
	ModSettingStep,
	ModSettingCombo,
	ModSettingLaunch,
	ModSettingTech,
	ModSettingLanding,
	ModSettingCount,
} ModSetting;

typedef enum ModInputs
{
	ModInputsOff,
	ModInputsOn,
} ModInputs;

typedef enum ModHitbox
{
	ModHitboxOff,
	ModHitboxActive,
	ModHitboxAlways,
} ModHitbox;

typedef enum ModFrames
{
	ModFramesOff,
	ModFramesBasic,
	ModFramesFull,
} ModFrames;

typedef enum ModLedge
{
	ModLedgeOff,
	ModLedgeOn,
	ModLedgeBoxes,
} ModLedge;

typedef enum ModStep
{
	ModStepOff,
	ModStepOn,
} ModStep;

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

typedef enum ModLanding
{
	ModLandingOff,
	ModLandingOn,
} ModLanding;

u8 modConfigValue(ModSetting setting);
void modConfigSet(ModSetting setting, u8 value);
u8 modConfigCount(ModSetting setting);
bool modConfigApplies(void);
void modConfigReport(void);
bool modConfigTraining(void);

#endif
