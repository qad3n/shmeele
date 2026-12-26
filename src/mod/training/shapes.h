#ifndef MOD_TRAINING_SHAPES_H
#define MOD_TRAINING_SHAPES_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
}

namespace shapes
{
	// widths in pixels of the 480 line picture
	struct Style
	{
		GXColor fill;
		GXColor line;
		f32 width;
		f32 edge;
	};

	void begin();
	void end();
	void merge();
	void capsule(const Vec3& start, const Vec3& end, MtxPtr bone, f32 radius, const Style& style);
	void strip(const Vec3* points, s32 count, const Style& style);
	void loop(const Vec3* points, s32 count, const Style& style);
	void arrow(const Vec3& start, f32 angle, f32 length, const Style& style);
	void cross(const Vec3& center, f32 size, const Style& style);
}

#endif
