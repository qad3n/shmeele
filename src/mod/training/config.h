#ifndef MOD_TRAINING_CONFIG_H
#define MOD_TRAINING_CONFIG_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace config
{
	enum Setting
	{
		Inputs,
		Hitbox,
		Frames,
		Ledge,
		Step,
		Combo,
		Launch,
		Tech,
		Landing,
		Count,
	};

	enum
	{
		InputsOff,
		InputsOn,
	};

	enum
	{
		HitboxOff,
		HitboxActive,
		HitboxAlways,
	};

	enum
	{
		FramesOff,
		FramesBasic,
		FramesFull,
	};

	enum
	{
		LedgeOff,
		LedgeOn,
		LedgeBoxes,
	};

	enum
	{
		StepOff,
		StepOn,
	};

	enum
	{
		ComboOff,
		ComboOn,
	};

	enum
	{
		LaunchOff,
		LaunchPath,
		LaunchFull,
	};

	enum
	{
		TechOff,
		TechOn,
	};

	enum
	{
		LandingOff,
		LandingOn,
	};

	u8 value(Setting setting);
	void set(Setting setting, u8 value);
	u8 count(Setting setting);
	bool applies();
	void report();
	bool training();
}

#endif
