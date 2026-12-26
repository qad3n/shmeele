#ifndef MOD_TRAINING_SHAPES_H
#define MOD_TRAINING_SHAPES_H

#include <Runtime/platform.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>

// widths are in pixels of the 480 line picture and an edge of 0 leaves the dark rim out
typedef struct ShapeStyle
{
	GXColor fill;
	GXColor line;
	f32 width;
	f32 edge;
} ShapeStyle;

void modShapesBegin(void);
void modShapesEnd(void);
void modShapesMerge(void);
void modShapesCapsule(const Vec3* start, const Vec3* end, MtxPtr bone, f32 radius, const ShapeStyle* style);
void modShapesStrip(const Vec3* points, s32 count, const ShapeStyle* style);
void modShapesLoop(const Vec3* points, s32 count, const ShapeStyle* style);
void modShapesArrow(const Vec3* start, f32 angle, f32 length, const ShapeStyle* style);
void modShapesCross(const Vec3* center, f32 size, const ShapeStyle* style);

#endif
