#include "shapes.h"

extern "C"
{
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
}

namespace shapes
{
	namespace
	{
		const s32 kPoints = 76;
		const s32 kStrokes = 16;
		const s32 kSteps = 6;
		const s32 kLayers = 128;
		// pixels of distance between two layers
		const f32 kReach = 16.0f;
		// depth step between fills of one shape
		const f32 kStep = 0.1f;
		// color pass offset in front of distances
		const f32 kBias = 0.05f;
		const s32 kStops = 5;
		const f32 kTiny = 0.0001f;
		// half of the soft edge width
		const f32 kFeather = 0.35f;
		// points closer than this have no direction
		const f32 kGap = 0.2f;
		// longest a corner reaches past its line
		const f32 kMitre = 0.2f;
		// sharper turns cut the path in two
		const f32 kHairpin = -0.8f;
		const f32 kBarb = 2.6f;
		const f32 kHead = 0.35f;
		const f32 kCos = 0.8660254f;
		const f32 kSin = 0.5f;

		// unit circle to the outline on screen
		struct Outline
		{
			f32 xx;
			f32 yx;
			f32 yy;
		};

		struct Arc
		{
			s32 steps;
			f32 cos;
			f32 sin;
		};

		struct Stop
		{
			f32 offset;
			GXColor color;
		};

		struct Stroke;

		// from the line middle to its rim
		struct Profile
		{
			void stop(f32 offset, GXColor color);
			void rim(const Style& style);
			void core(const Stroke& stroke);

			Stop stops[kStops];
			s32 count;
		};

		struct Stroke
		{
			void emit(s32 i, f32 offset, f32 level, GXColor color) const;
			void band(const Stop& from, const Stop& to, f32 side) const;
			void flank(const Profile& profile, f32 side, bool colored) const;
			void tip(const Profile& profile, bool first, bool colored) const;
			void fill(f32 level) const;
			void append(const Vec2& point);
			void finish();
			void curve(const Vec2& center, f32 scale, const Outline& outline, const Arc& arc, Vec2& turn);

			Vec2 points[kPoints];
			Vec2 mitres[kPoints];
			const Style* style;
			f32 inset;
			s32 count;
			bool closed;
		};

		struct Tier
		{
			f32 radius;
			Arc arc;
		};

		const Tier kArcs[] =
		{
			{ 5.0f, { 9, 0.9396926f, 0.3420201f } },
			{ 32.0f, { 18, 0.9848078f, 0.1736482f } },
			{ 0.0f, { 36, 0.9961947f, 0.0871557f } },
		};

		const GXColor kEdge = { 0x00, 0x00, 0x00, 0xA0 };

		Mtx g_view;
		f32 g_pixel;
		f32 g_near;
		s32 g_layer;
		f32 g_sheet;
		f32 g_step;
		Stroke g_strokes[kStrokes];
		s32 g_count;

		GXColor clear(GXColor color)
		{
			color.a = 0;
			return color;
		}

		// one depth sheet per layer
		void place()
		{
			g_step = g_near / (kLayers * kReach);
			g_sheet = g_near * (2.0f - static_cast<f32>(g_layer) / kLayers);
		}

		// pixels per world unit or 0 behind camera
		f32 project(const Vec3& point, Vec2& pixel)
		{
			Vec3 view;

			PSMTXMultVec(g_view, const_cast<Vec3*>(&point), &view);

			if (-view.z <= g_near)
				return 0.0f;

			f32 scale = 1.0f / (-view.z * g_pixel);
			pixel.x = view.x * scale;
			pixel.y = view.y * scale;
			return scale;
		}

		// depth is the distance to the edge
		void Stroke::emit(s32 i, f32 offset, f32 level, GXColor color) const
		{
			f32 depth = g_sheet + level * g_step;
			f32 scale = depth * g_pixel;

			GXPosition3f32((points[i].x + mitres[i].x * offset) * scale, (points[i].y + mitres[i].y * offset) * scale, -depth);
			GXColor4u8(color.r, color.g, color.b, color.a);
		}

		void Stroke::band(const Stop& from, const Stop& to, f32 side) const
		{
			s32 count = closed ? this->count + 1 : this->count;
			f32 sign = inset != 0.0f ? side : 1.0f;

			GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT0, count * 2);

			for (s32 i = 0; i < count; i++)
			{
				s32 at = i == this->count ? 0 : i;

				emit(at, side * from.offset, sign * from.offset, from.color);
				emit(at, side * to.offset, sign * to.offset, to.color);
			}

			GXEnd();
		}

		// distances only need the outermost stop
		void Stroke::flank(const Profile& profile, f32 side, bool colored) const
		{
			if (!colored)
			{
				band(profile.stops[0], profile.stops[profile.count - 1], side);
				return;
			}

			for (s32 i = 1; i < profile.count; i++)
				band(profile.stops[i - 1], profile.stops[i], side);
		}

		void Stroke::tip(const Profile& profile, bool first, bool colored) const
		{
			s32 end = first ? 0 : count - 1;
			f32 sign = first ? -1.0f : 1.0f;
			Stroke cap;

			cap.count = kSteps + 1;
			cap.closed = false;
			cap.inset = 0.0f;
			cap.points[0] = points[end];
			cap.mitres[0].x = sign * mitres[end].x;
			cap.mitres[0].y = sign * mitres[end].y;

			for (s32 i = 1; i < cap.count; i++)
			{
				cap.points[i] = points[end];
				cap.mitres[i].x = cap.mitres[i - 1].x * kCos - cap.mitres[i - 1].y * kSin;
				cap.mitres[i].y = cap.mitres[i - 1].x * kSin + cap.mitres[i - 1].y * kCos;
			}

			cap.flank(profile, 1.0f, colored);
		}

		void Stroke::fill(f32 level) const
		{
			GXBegin(GX_TRIANGLEFAN, GX_VTXFMT0, count);

			for (s32 i = 0; i < count; i++)
				emit(i, -inset, level, style->fill);

			GXEnd();
		}

		void Profile::stop(f32 offset, GXColor color)
		{
			stops[count].offset = offset;
			stops[count].color = color;
			count++;
		}

		void Profile::rim(const Style& style)
		{
			f32 reach = 0.5f * style.width;

			count = 0;

			stop(0.0f, style.line);
			stop(reach - kFeather, style.line);

			if (style.edge == 0.0f)
			{
				stop(reach + kFeather, clear(style.line));
				return;
			}

			stop(reach + kFeather, kEdge);
			stop(reach + style.edge - kFeather, kEdge);
			stop(reach + style.edge + kFeather, clear(kEdge));
		}

		// the inner rim ends where fill starts
		void Profile::core(const Stroke& stroke)
		{
			count = 0;

			stop(0.0f, stroke.style->line);
			stop(MIN(0.5f * stroke.style->width - kFeather, stroke.inset), stroke.style->line);
			stop(stroke.inset, stroke.style->fill);
		}

		void draw(bool colored)
		{
			for (s32 i = 0; i < g_count; i++)
			{
				const Stroke* stroke = &g_strokes[i];
				Profile outer;
				Profile inner;

				outer.rim(*stroke->style);

				stroke->flank(outer, 1.0f, colored);

				if (stroke->inset != 0.0f)
				{
					inner.core(*stroke);

					stroke->flank(inner, -1.0f, colored);
					stroke->fill(-stroke->inset - kStep * (i + 1));
					continue;
				}

				stroke->flank(outer, -1.0f, colored);

				if (!stroke->closed)
				{
					stroke->tip(outer, true, colored);
					stroke->tip(outer, false, colored);
				}
			}
		}
	}

	void merge()
	{
		if (g_count == 0)
			return;

		if (g_count == 1)
			GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
		else
		{
			if (g_layer < kLayers - 1)
				g_layer++;

			place();

			GXSetColorUpdate(GX_FALSE);
			GXSetZMode(GX_TRUE, GX_LESS, GX_TRUE);

			draw(false);

			GXSetColorUpdate(GX_TRUE);
			GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);

			g_sheet -= kBias * g_step;
		}

		draw(true);

		g_count = 0;
	}

	namespace
	{
		Stroke* acquire(const Style& style, bool closed)
		{
			if (g_count == kStrokes || (g_count > 0 && g_strokes[0].style != &style))
				merge();

			Stroke* stroke = &g_strokes[g_count];
			stroke->style = &style;
			stroke->inset = 0.0f;
			stroke->count = 0;
			stroke->closed = closed;
			return stroke;
		}

		bool apart(const Vec2& from, const Vec2& to)
		{
			f32 x = to.x - from.x;
			f32 y = to.y - from.y;

			return x * x + y * y > kGap * kGap;
		}

		void Stroke::append(const Vec2& point)
		{
			if (count == kPoints || (count > 0 && !apart(points[count - 1], point)))
				return;

			points[count] = point;
			count++;
		}

		// outside of a counterclockwise shape
		void outward(const Vec2& from, const Vec2& to, Vec2& normal)
		{
			f32 x = to.x - from.x;
			f32 y = to.y - from.y;
			f32 length = sqrtf(x * x + y * y);

			normal.x = y / length;
			normal.y = -x / length;
		}

		// both segments of a corner share points
		void Stroke::finish()
		{
			Vec2 before;
			Vec2 after;

			if (closed && count > 1 && !apart(points[count - 1], points[0]))
				count--;
			if (count < (closed ? 3 : 2))
				return;

			s32 last = count - 1;
			outward(points[closed ? last : 0], points[closed ? 0 : 1], before);

			for (s32 i = 0; i <= last; i++)
			{
				if (i < last || closed)
					outward(points[i], points[i == last ? 0 : i + 1], after);

				f32 stretch = 1.0f / MAX(1.0f + before.x * after.x + before.y * after.y, kMitre);
				mitres[i].x = (before.x + after.x) * stretch;
				mitres[i].y = (before.y + after.y) * stretch;
				before = after;
			}

			g_count++;
		}

		// body radius is in bone space
		bool measure(MtxPtr bone, f32 radius, Outline& outline)
		{
			Mtx mtx;

			if (bone == NULL)
			{
				outline.xx = radius;
				outline.yx = 0.0f;
				outline.yy = radius;
				return radius > kTiny;
			}

			PSMTXConcat(g_view, bone, mtx);

			f32 xx = mtx[0][0] * mtx[0][0] + mtx[0][1] * mtx[0][1] + mtx[0][2] * mtx[0][2];
			f32 xy = mtx[0][0] * mtx[1][0] + mtx[0][1] * mtx[1][1] + mtx[0][2] * mtx[1][2];
			f32 yy = mtx[1][0] * mtx[1][0] + mtx[1][1] * mtx[1][1] + mtx[1][2] * mtx[1][2];

			if (xx < kTiny * kTiny)
				return false;

			outline.xx = sqrtf(xx);
			outline.yx = xy / outline.xx;
			yy -= outline.yx * outline.yx;

			if (yy < kTiny * kTiny)
				return false;

			outline.yy = radius * sqrtf(yy);
			outline.xx *= radius;
			outline.yx *= radius;
			return outline.xx > kTiny && outline.yy > kTiny;
		}

		// half the outline around one end
		void Stroke::curve(const Vec2& center, f32 scale, const Outline& outline, const Arc& arc, Vec2& turn)
		{
			for (s32 i = 0; i <= arc.steps; i++)
			{
				f32 x = turn.x;
				Vec2 point;

				point.x = center.x + scale * outline.xx * x;
				point.y = center.y + scale * (outline.yx * x + outline.yy * turn.y);

				append(point);

				if (i == arc.steps)
					return;

				turn.x = x * arc.cos - turn.y * arc.sin;
				turn.y = x * arc.sin + turn.y * arc.cos;
			}
		}

		bool hairpin(const Vec2& before, const Vec2& corner, const Vec2& after)
		{
			Vec2 in;
			Vec2 out;

			outward(before, corner, in);
			outward(corner, after, out);
			return in.x * out.x + in.y * out.y < kHairpin;
		}

		void chain(const Vec3* points, s32 count, const Style& style, bool closed)
		{
			Stroke* stroke = acquire(style, closed);

			for (s32 i = 0; i < count; i++)
			{
				Vec2 point;

				if (project(points[i], point) == 0.0f)
					return;

				if (!closed && stroke->count >= 2 && apart(stroke->points[stroke->count - 1], point) && hairpin(stroke->points[stroke->count - 2], stroke->points[stroke->count - 1], point))
				{
					Vec2 corner = stroke->points[stroke->count - 1];

					stroke->finish();

					stroke = acquire(style, false);
					stroke->append(corner);
				}

				stroke->append(point);
			}

			stroke->finish();
		}
	}

	void begin()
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

		place();
	}

	// merging leaves depth in front
	void end()
	{
		merge();

		if (g_layer != 0)
			HSD_CObjEraseScreen(HSD_CObjGetCurrent(), 0, 0, 1);

		// drops the engine's state cache
		HSD_StateInvalidate(-1);
		HSD_StateInitTev();

		HSD_ClearVtxDesc();
	}

	void capsule(const Vec3& start, const Vec3& end, MtxPtr bone, f32 radius, const Style& style)
	{
		Outline outline;
		Vec2 from;
		Vec2 to;
		Vec2 turn;
		Vec2 dir;
		f32 base = project(start, from);
		f32 tail = project(end, to);
		const Tier* row = kArcs;

		if (base == 0.0f || tail == 0.0f || !measure(bone, radius, outline))
			return;

		// turned where the outline is a circle
		dir.x = (to.x - from.x) / outline.xx;
		dir.y = (to.y - from.y - outline.yx * dir.x) / outline.yy;

		f32 length = sqrtf(dir.x * dir.x + dir.y * dir.y);
		turn.x = length > kTiny ? dir.y / length : 0.0f;
		turn.y = length > kTiny ? -dir.x / length : -1.0f;

		f32 largest = MAX(outline.xx, outline.yy) * MAX(base, tail);
		f32 smallest = MIN(outline.xx, outline.yy) * MIN(base, tail);

		while (row->radius != 0.0f && largest > row->radius)
			row++;

		Stroke* stroke = acquire(style, true);
		stroke->inset = MIN(0.5f * style.width + kFeather, 0.8f * smallest);

		stroke->curve(to, tail, outline, row->arc, turn);
		stroke->curve(from, base, outline, row->arc, turn);
		stroke->finish();
	}

	void strip(const Vec3* points, s32 count, const Style& style) { chain(points, count, style, false); }

	void loop(const Vec3* points, s32 count, const Style& style) { chain(points, count, style, true); }

	void arrow(const Vec3& start, f32 angle, f32 length, const Style& style)
	{
		Vec3 shaft[2];
		Vec3 head[3];

		shaft[0] = start;
		shaft[1] = start;
		shaft[1].x += length * cosf(angle);
		shaft[1].y += length * sinf(angle);

		head[0] = shaft[1];
		head[1] = shaft[1];
		head[2] = shaft[1];
		head[0].x += length * kHead * cosf(angle + kBarb);
		head[0].y += length * kHead * sinf(angle + kBarb);
		head[2].x += length * kHead * cosf(angle - kBarb);
		head[2].y += length * kHead * sinf(angle - kBarb);

		chain(shaft, ARRAY_SIZE(shaft), style, false);
		chain(head, ARRAY_SIZE(head), style, false);
	}

	void cross(const Vec3& center, f32 size, const Style& style)
	{
		Vec3 line[2];

		line[0] = center;
		line[1] = center;
		line[0].x -= size;
		line[0].y -= size;
		line[1].x += size;
		line[1].y += size;

		chain(line, ARRAY_SIZE(line), style, false);

		line[0].y = center.y + size;
		line[1].y = center.y - size;

		chain(line, ARRAY_SIZE(line), style, false);
	}
}
