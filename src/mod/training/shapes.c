#include "shapes.h"

#include <math.h>

#include <dolphin/gx/GXBump.h>
#include <dolphin/gx/GXGeometry.h>
#include <dolphin/gx/GXLighting.h>
#include <dolphin/gx/GXPixel.h>
#include <dolphin/gx/GXTev.h>
#include <dolphin/gx/GXTransform.h>
#include <dolphin/gx/GXVert.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/tev.h>
#include <sysdolphin/baselib/util.h>

#define kStrokePoints 76
#define kStrokes 16
#define kCapSteps 6
#define kLayers 128
// how many pixels of distance fit between two layers
#define kLayerReach 16.0f
// fills of one shape sit this far apart so only one of them shows
#define kFillStep 0.1f
// the color pass sits this much in front of the distances it is checked against
#define kBias 0.05f
#define kMaxStops 5
#define kTiny 0.0001f
// half the width of the soft step on every edge
#define kFeather 0.35f
// points closer than this say nothing about direction
#define kMinGap 0.2f
// the longest a corner may reach past its line
#define kMitreFloor 0.2f
// a path that turns back on itself is cut in two there
#define kHairpin (-0.8f)
#define kHeadAngle 2.6f
#define kHeadScale 0.35f
#define kCapCos 0.8660254f
#define kCapSin 0.5f

// maps the unit circle to the outline of a round bone volume as the camera sees it
typedef struct Outline
{
	f32 xx;
	f32 yx;
	f32 yy;
} Outline;

// one stroke in pixels with the way each point moves when the stroke widens
typedef struct Stroke
{
	Vec2 points[kStrokePoints];
	Vec2 mitres[kStrokePoints];
	const ShapeStyle* style;
	f32 inset;
	s32 count;
	bool closed;
} Stroke;

typedef struct Arc
{
	s32 steps;
	f32 cos;
	f32 sin;
} Arc;

typedef struct Stop
{
	f32 offset;
	GXColor color;
} Stop;

// from the middle of a line to its rim
typedef struct Profile
{
	Stop stops[kMaxStops];
	s32 count;
} Profile;

typedef struct ArcRow
{
	f32 radius;
	Arc arc;
} ArcRow;

// bigger circles in pixels need more corners to stay round
static const ArcRow kArcs[] = {
	{ 5.0f, { 9, 0.9396926f, 0.3420201f } },
	{ 32.0f, { 18, 0.9848078f, 0.1736482f } },
	{ 0.0f, { 36, 0.9961947f, 0.0871557f } },
};

static const GXColor kEdgeColor = { 0x00, 0x00, 0x00, 0xA0 };

static Mtx g_view;
static f32 g_pixel;
static f32 g_near;
static s32 g_layer;
static f32 g_sheet;
static f32 g_step;
static Stroke g_strokes[kStrokes];
static s32 g_count;

static GXColor clear(GXColor color)
{
	color.a = 0;
	return color;
}

// every layer is a sheet in front of the one before with room for the distances of one shape
static void placeLayer(void)
{
	g_step = g_near / (kLayers * kLayerReach);
	g_sheet = g_near * (2.0f - (f32)g_layer / kLayers);
}

// gives the pixels one world unit covers there or 0 behind the camera
static f32 project(const Vec3* point, Vec2* pixel)
{
	Vec3 view;
	f32 scale;

	PSMTXMultVec(g_view, (Vec3*)point, &view);

	if (-view.z <= g_near)
		return 0.0f;

	scale = 1.0f / (-view.z * g_pixel);
	pixel->x = view.x * scale;
	pixel->y = view.y * scale;
	return scale;
}

// depth is the distance to the edge so the nearest shape owns a pixel and overlaps join into one outline
static void putVertex(const Stroke* stroke, s32 i, f32 offset, f32 level, GXColor color)
{
	f32 depth = g_sheet + level * g_step;
	f32 scale = depth * g_pixel;

	GXPosition3f32((stroke->points[i].x + stroke->mitres[i].x * offset) * scale, (stroke->points[i].y + stroke->mitres[i].y * offset) * scale, -depth);
	GXColor4u8(color.r, color.g, color.b, color.a);
}

static void drawBand(const Stroke* stroke, const Stop* from, const Stop* to, f32 side)
{
	s32 count = stroke->closed ? stroke->count + 1 : stroke->count;
	f32 sign = stroke->inset != 0.0f ? side : 1.0f;
	s32 i;

	GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT0, count * 2);

	for (i = 0; i < count; i++)
	{
		s32 at = i == stroke->count ? 0 : i;

		putVertex(stroke, at, side * from->offset, sign * from->offset, from->color);
		putVertex(stroke, at, side * to->offset, sign * to->offset, to->color);
	}

	GXEnd();
}

// the distance pass needs only the outermost stop
static void drawSide(const Stroke* stroke, const Profile* profile, f32 side, bool colored)
{
	s32 i;

	if (!colored)
	{
		drawBand(stroke, &profile->stops[0], &profile->stops[profile->count - 1], side);
		return;
	}

	for (i = 1; i < profile->count; i++)
		drawBand(stroke, &profile->stops[i - 1], &profile->stops[i], side);
}

// a half turn of offsets around the end point closes the line without a seam
static void drawCap(const Stroke* stroke, const Profile* profile, bool atStart, bool colored)
{
	s32 end = atStart ? 0 : stroke->count - 1;
	f32 sign = atStart ? -1.0f : 1.0f;
	Stroke cap;
	s32 i;

	cap.count = kCapSteps + 1;
	cap.closed = false;
	cap.inset = 0.0f;
	cap.points[0] = stroke->points[end];
	cap.mitres[0].x = sign * stroke->mitres[end].x;
	cap.mitres[0].y = sign * stroke->mitres[end].y;

	for (i = 1; i < cap.count; i++)
	{
		cap.points[i] = stroke->points[end];
		cap.mitres[i].x = cap.mitres[i - 1].x * kCapCos - cap.mitres[i - 1].y * kCapSin;
		cap.mitres[i].y = cap.mitres[i - 1].x * kCapSin + cap.mitres[i - 1].y * kCapCos;
	}

	drawSide(&cap, profile, 1.0f, colored);
}

static void drawFill(const Stroke* stroke, f32 level)
{
	s32 i;

	GXBegin(GX_TRIANGLEFAN, GX_VTXFMT0, stroke->count);

	for (i = 0; i < stroke->count; i++)
		putVertex(stroke, i, -stroke->inset, level, stroke->style->fill);

	GXEnd();
}

static void addStop(Profile* profile, f32 offset, GXColor color)
{
	profile->stops[profile->count].offset = offset;
	profile->stops[profile->count].color = color;
	profile->count++;
}

static void buildOuter(Profile* profile, const ShapeStyle* style)
{
	f32 reach = 0.5f * style->width;

	profile->count = 0;
	addStop(profile, 0.0f, style->line);
	addStop(profile, reach - kFeather, style->line);

	if (style->edge == 0.0f)
	{
		addStop(profile, reach + kFeather, clear(style->line));
		return;
	}

	addStop(profile, reach + kFeather, kEdgeColor);
	addStop(profile, reach + style->edge - kFeather, kEdgeColor);
	addStop(profile, reach + style->edge + kFeather, clear(kEdgeColor));
}

// the inner rim melts into the fill and ends right where the fill starts
static void buildInner(Profile* profile, const Stroke* stroke)
{
	profile->count = 0;
	addStop(profile, 0.0f, stroke->style->line);
	addStop(profile, MIN(0.5f * stroke->style->width - kFeather, stroke->inset), stroke->style->line);
	addStop(profile, stroke->inset, stroke->style->fill);
}

static void drawStrokes(bool colored)
{
	s32 i;

	for (i = 0; i < g_count; i++)
	{
		const Stroke* stroke = &g_strokes[i];
		Profile outer;
		Profile inner;

		buildOuter(&outer, stroke->style);
		drawSide(stroke, &outer, 1.0f, colored);

		if (stroke->inset != 0.0f)
		{
			buildInner(&inner, stroke);
			drawSide(stroke, &inner, -1.0f, colored);
			drawFill(stroke, -stroke->inset - kFillStep * (i + 1));
			continue;
		}

		drawSide(stroke, &outer, -1.0f, colored);

		if (!stroke->closed)
		{
			drawCap(stroke, &outer, true, colored);
			drawCap(stroke, &outer, false, colored);
		}
	}
}

// strokes of one style wait until here and come out as one shape
void modShapesMerge(void)
{
	if (g_count == 0)
		return;

	// a lone stroke has nothing to join and leaves the depth buffer alone
	if (g_count == 1)
		GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	else
	{
		if (g_layer < kLayers - 1)
			g_layer++;

		placeLayer();
		GXSetColorUpdate(GX_FALSE);
		GXSetZMode(GX_TRUE, GX_LESS, GX_TRUE);
		drawStrokes(false);

		GXSetColorUpdate(GX_TRUE);
		GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
		g_sheet -= kBias * g_step;
	}

	drawStrokes(true);
	g_count = 0;
}

static Stroke* startStroke(const ShapeStyle* style, bool closed)
{
	Stroke* stroke;

	if (g_count == kStrokes || (g_count > 0 && g_strokes[0].style != style))
		modShapesMerge();

	stroke = &g_strokes[g_count];
	stroke->style = style;
	stroke->inset = 0.0f;
	stroke->count = 0;
	stroke->closed = closed;
	return stroke;
}

static bool apart(const Vec2* from, const Vec2* to)
{
	f32 x = to->x - from->x;
	f32 y = to->y - from->y;

	return x * x + y * y > kMinGap * kMinGap;
}

static void addPoint(Stroke* stroke, const Vec2* point)
{
	if (stroke->count == kStrokePoints || (stroke->count > 0 && !apart(&stroke->points[stroke->count - 1], point)))
		return;

	stroke->points[stroke->count] = *point;
	stroke->count++;
}

// points to the outside of a shape that is walked counterclockwise
static void normalOf(const Vec2* from, const Vec2* to, Vec2* normal)
{
	f32 x = to->x - from->x;
	f32 y = to->y - from->y;
	f32 length = sqrtf(x * x + y * y);

	normal->x = y / length;
	normal->y = -x / length;
}

// both segments of a corner share its points so nothing can open between them
static void finishStroke(Stroke* stroke)
{
	Vec2 before;
	Vec2 after;
	s32 last;
	s32 i;

	if (stroke->closed && stroke->count > 1 && !apart(&stroke->points[stroke->count - 1], &stroke->points[0]))
		stroke->count--;
	if (stroke->count < (stroke->closed ? 3 : 2))
		return;

	last = stroke->count - 1;
	normalOf(&stroke->points[stroke->closed ? last : 0], &stroke->points[stroke->closed ? 0 : 1], &before);

	for (i = 0; i <= last; i++)
	{
		f32 stretch;

		if (i < last || stroke->closed)
			normalOf(&stroke->points[i], &stroke->points[i == last ? 0 : i + 1], &after);

		stretch = 1.0f / MAX(1.0f + before.x * after.x + before.y * after.y, kMitreFloor);
		stroke->mitres[i].x = (before.x + after.x) * stretch;
		stroke->mitres[i].y = (before.y + after.y) * stretch;
		before = after;
	}

	g_count++;
}

// the game measures a body radius in bone space so a scaled bone stretches its bubble
static bool measure(MtxPtr bone, f32 radius, Outline* outline)
{
	Mtx mtx;
	f32 xx;
	f32 xy;
	f32 yy;

	if (bone == NULL)
	{
		outline->xx = radius;
		outline->yx = 0.0f;
		outline->yy = radius;
		return radius > kTiny;
	}

	PSMTXConcat(g_view, bone, mtx);
	xx = mtx[0][0] * mtx[0][0] + mtx[0][1] * mtx[0][1] + mtx[0][2] * mtx[0][2];
	xy = mtx[0][0] * mtx[1][0] + mtx[0][1] * mtx[1][1] + mtx[0][2] * mtx[1][2];
	yy = mtx[1][0] * mtx[1][0] + mtx[1][1] * mtx[1][1] + mtx[1][2] * mtx[1][2];

	if (xx < kTiny * kTiny)
		return false;

	outline->xx = sqrtf(xx);
	outline->yx = xy / outline->xx;
	yy -= outline->yx * outline->yx;

	if (yy < kTiny * kTiny)
		return false;

	outline->yy = radius * sqrtf(yy);
	outline->xx *= radius;
	outline->yx *= radius;
	return outline->xx > kTiny && outline->yy > kTiny;
}

// walks half the outline around one end and leaves the turn ready for the other
static void addHalf(Stroke* stroke, const Vec2* center, f32 scale, const Outline* outline, const Arc* arc, Vec2* turn)
{
	s32 i;

	for (i = 0; i <= arc->steps; i++)
	{
		f32 x = turn->x;
		Vec2 point;

		point.x = center->x + scale * outline->xx * x;
		point.y = center->y + scale * (outline->yx * x + outline->yy * turn->y);
		addPoint(stroke, &point);

		if (i == arc->steps)
			return;

		turn->x = x * arc->cos - turn->y * arc->sin;
		turn->y = x * arc->sin + turn->y * arc->cos;
	}
}

static bool hairpin(const Vec2* before, const Vec2* corner, const Vec2* after)
{
	Vec2 in;
	Vec2 out;

	normalOf(before, corner, &in);
	normalOf(corner, after, &out);
	return in.x * out.x + in.y * out.y < kHairpin;
}

static void addStrip(const Vec3* points, s32 count, const ShapeStyle* style, bool closed)
{
	Stroke* stroke = startStroke(style, closed);
	s32 i;

	for (i = 0; i < count; i++)
	{
		Vec2 point;
		Vec2 corner;

		if (project(&points[i], &point) == 0.0f)
			return;

		if (!closed && stroke->count >= 2 && apart(&stroke->points[stroke->count - 1], &point) && hairpin(&stroke->points[stroke->count - 2], &stroke->points[stroke->count - 1], &point))
		{
			corner = stroke->points[stroke->count - 1];
			finishStroke(stroke);
			stroke = startStroke(style, false);
			addPoint(stroke, &corner);
		}

		addPoint(stroke, &point);
	}

	finishStroke(stroke);
}

void modShapesBegin(void)
{
	HSD_CObj* cobj = HSD_CObjGetCurrent();
	HSD_RectF32 viewport;
	GXColor black = { 0, 0, 0, 0 };

	HSD_CObjGetViewingMtx(cobj, g_view);
	HSD_CObjGetViewportf(cobj, &viewport);
	g_near = HSD_CObjGetNear(cobj);
	g_pixel = 2.0f * tanf(0.5f * MTXDegToRad(HSD_CObjGetFov(cobj))) / (viewport.ymax - viewport.ymin);
	g_layer = 0;
	g_count = 0;

	HSD_StateInvalidate(-1);
	HSD_StateInitTev();
	GXSetColorUpdate(GX_TRUE);
	GXSetAlphaUpdate(GX_FALSE);
	GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, black);
	GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_NOOP);
	GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
	GXSetZCompLoc(GX_TRUE);
	GXSetCullMode(GX_CULL_NONE);
	GXSetNumTexGens(0);
	GXSetNumIndStages(0);
	GXSetNumTevStages(1);
	GXSetTevDirect(GX_TEVSTAGE0);
	GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
	GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
	GXSetNumChans(1);
	GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
	GXClearVtxDesc();
	GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
	GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GXLoadPosMtxImm(HSD_identityMtx, GX_PNMTX0);
	GXSetCurrentMtx(GX_PNMTX0);
	placeLayer();
}

// merging leaves depth in front of everything so it is wiped before the hud draws
void modShapesEnd(void)
{
	modShapesMerge();

	if (g_layer != 0)
		HSD_CObjEraseScreen(HSD_CObjGetCurrent(), 0, 0, 1);

	// the setup goes behind the engine's cache so the cache is dropped
	HSD_StateInvalidate(-1);
	HSD_StateInitTev();
	HSD_ClearVtxDesc();
}

void modShapesCapsule(const Vec3* start, const Vec3* end, MtxPtr bone, f32 radius, const ShapeStyle* style)
{
	Outline outline;
	Vec2 from;
	Vec2 to;
	Vec2 turn;
	Vec2 dir;
	f32 fromScale = project(start, &from);
	f32 toScale = project(end, &to);
	f32 smallest;
	f32 length;
	f32 largest;
	const ArcRow* row = kArcs;
	Stroke* stroke;

	if (fromScale == 0.0f || toScale == 0.0f || !measure(bone, radius, &outline))
		return;

	// the sweep is turned in the space where the outline is a circle
	dir.x = (to.x - from.x) / outline.xx;
	dir.y = (to.y - from.y - outline.yx * dir.x) / outline.yy;
	length = sqrtf(dir.x * dir.x + dir.y * dir.y);
	turn.x = length > kTiny ? dir.y / length : 0.0f;
	turn.y = length > kTiny ? -dir.x / length : -1.0f;

	largest = MAX(outline.xx, outline.yy) * MAX(fromScale, toScale);
	smallest = MIN(outline.xx, outline.yy) * MIN(fromScale, toScale);

	while (row->radius != 0.0f && largest > row->radius)
		row++;

	stroke = startStroke(style, true);
	stroke->inset = MIN(0.5f * style->width + kFeather, 0.8f * smallest);
	addHalf(stroke, &to, toScale, &outline, &row->arc, &turn);
	addHalf(stroke, &from, fromScale, &outline, &row->arc, &turn);
	finishStroke(stroke);
}

void modShapesStrip(const Vec3* points, s32 count, const ShapeStyle* style) { addStrip(points, count, style, false); }

void modShapesLoop(const Vec3* points, s32 count, const ShapeStyle* style) { addStrip(points, count, style, true); }

void modShapesArrow(const Vec3* start, f32 angle, f32 length, const ShapeStyle* style)
{
	Vec3 shaft[2];
	Vec3 head[3];

	shaft[0] = *start;
	shaft[1] = *start;
	shaft[1].x += length * cosf(angle);
	shaft[1].y += length * sinf(angle);

	head[0] = shaft[1];
	head[1] = shaft[1];
	head[2] = shaft[1];
	head[0].x += length * kHeadScale * cosf(angle + kHeadAngle);
	head[0].y += length * kHeadScale * sinf(angle + kHeadAngle);
	head[2].x += length * kHeadScale * cosf(angle - kHeadAngle);
	head[2].y += length * kHeadScale * sinf(angle - kHeadAngle);

	addStrip(shaft, ARRAY_SIZE(shaft), style, false);
	addStrip(head, ARRAY_SIZE(head), style, false);
}

void modShapesCross(const Vec3* center, f32 size, const ShapeStyle* style)
{
	Vec3 line[2];

	line[0] = *center;
	line[1] = *center;
	line[0].x -= size;
	line[0].y -= size;
	line[1].x += size;
	line[1].y += size;

	addStrip(line, ARRAY_SIZE(line), style, false);

	line[0].y = center->y + size;
	line[1].y = center->y - size;
	addStrip(line, ARRAY_SIZE(line), style, false);
}
