#include "recover.h"

#include "interrupts.h"
#include "log.h"
#include <mod/stages/loader.h>

extern "C"
{
#include <stdarg.h>
#include <string.h>

#include <dolphin/base/PPCArch.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlarm.h>
#include <dolphin/os/OSError.h>
#include <dolphin/os/OSThread.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/gmscene.h>
#include <melee/gm/types.h>
#include <sysdolphin/baselib/perf.h>
}

namespace recover
{
	namespace
	{
		// period in milliseconds and limits in periods
		const struct
		{
			s32 period;
			u32 load;
			u32 frame;
		} kLimits = { 250, 60, 20 };

		enum Phase
		{
			PhaseIdle,
			PhaseEnter,
			PhaseFrames,
		};

		struct Fault
		{
			OSError error;
			const char* name;
			OSErrorHandler chain;
		};

		Fault g_errors[] =
		{
			{ OS_ERROR_DSI, "DSI", NULL },
			{ OS_ERROR_ISI, "ISI", NULL },
			{ OS_ERROR_ALIGNMENT, "alignment", NULL },
			{ OS_ERROR_PROGRAM, "program", NULL },
		};

		OSContext g_jump;
		OSThread* g_thread;
		OSAlarm g_alarm;
		u8 g_phase = PhaseIdle;
		bool g_armed;
		bool g_caught;
		bool g_stuck;
		u32 g_frame;
		u32 g_idle;

		struct
		{
			const char* cause;
			const char* file;
			u32 address;
			u32 detail;
			u8 phase;
		} g_catch;

		const char* const kPhases[] =
		{
			"between scenes",
			"during load",
			"in match",
		};

		// the gx fifo is half written while drawing
		bool drawing()
		{
			u32 cpu;
			u32 draw;

			if (g_phase != PhaseFrames)
				return false;

			memcpy(&cpu, &HSD_PerfCurrentStat.cpu_time, sizeof(cpu));
			memcpy(&draw, &HSD_PerfCurrentStat.draw_time, sizeof(draw));
			return cpu != 0 && draw == 0;
		}

		// unsafe in critical sections and interrupt handlers
		bool reachable(bool main, bool enabled) { return g_armed && !g_caught && main && enabled && !drawing(); }

		bool ready(OSContext* context) { return reachable(g_thread != NULL && context == &g_thread->context, (context->srr1 & MSR_EE) != 0); }

		void note(const char* cause, const char* file, u32 address, u32 detail)
		{
			g_caught = true;
			g_catch.cause = cause;
			g_catch.file = file;
			g_catch.address = address;
			g_catch.detail = detail;
			g_catch.phase = g_phase;
		}

		// loaded when the handler returns
		void redirect(OSContext* context)
		{
			memcpy(context->gpr, g_jump.gpr, sizeof(context->gpr));
			memcpy(context->gqr, g_jump.gqr, sizeof(context->gqr));

			context->cr = g_jump.cr;
			context->lr = g_jump.lr;
			context->ctr = g_jump.ctr;
			context->xer = g_jump.xer;
			context->srr0 = g_jump.srr0;
			context->srr1 = g_jump.srr1;
		}

		Fault* find(OSError error)
		{
			for (u32 i = 0; i < ARRAY_SIZE(g_errors); i++)
			{
				if (g_errors[i].error == error)
					return &g_errors[i];
			}

			return NULL;
		}

		void exception(OSError error, OSContext* context, ...)
		{
			Fault* row = find(error);
			va_list args;

			va_start(args, context);

			u32 dsisr = va_arg(args, u32);
			u32 dar = va_arg(args, u32);

			va_end(args);

			if (ready(context))
			{
				note(row->name, NULL, context->srr0, dar);

				redirect(context);
				return;
			}

			log::error("recover cannot back out of %s at %08x", row->name, context->srr0);

			if (row->chain == NULL)
			{
				// the fault repeats into the sdk handler
				OSSetErrorHandler(error, NULL);
				return;
			}

			row->chain(error, context, dsisr, dar);
		}

		void watch(OSAlarm* alarm, OSContext* context)
		{
			u32 frame = gm_801A4BA8();
			u32 limit = g_phase == PhaseEnter ? kLimits.load : kLimits.frame;

			if (frame != g_frame)
			{
				g_frame = frame;
				g_idle = 0;
				return;
			}

			if (++g_idle < limit)
				return;

			if (!ready(context))
			{
				if (!g_stuck)
				{
					g_stuck = true;

					log::error("recover sees a hang it cannot leave");
				}

				return;
			}

			note("hang", NULL, context->srr0, 0);

			redirect(context);
		}

		void disarm()
		{
			if (!g_armed)
				return;

			g_armed = false;

			OSCancelAlarm(&g_alarm);

			for (u32 i = 0; i < ARRAY_SIZE(g_errors); i++)
				OSSetErrorHandler(g_errors[i].error, g_errors[i].chain);

			log::debug("recover disarmed");
		}

		void back()
		{
			char* stage = loader::file(NULL);
			const char* phase = kPhases[g_catch.phase];

			disarm();

			if (g_catch.file != NULL)
				log::error("recover caught %s in %s line %d %s on %s", g_catch.cause, g_catch.file, g_catch.detail, phase, stage);
			else
				log::error("recover caught %s at %08x (%08x) %s on %s", g_catch.cause, g_catch.address, g_catch.detail, phase, stage);

			log::warn("recover backs out to title");

			g_caught = false;
			g_stuck = false;
			g_phase = PhaseIdle;
			gmMainLib_8046B0F0.resetting = true;
		}

		// phase and count change together
		void enter(Phase phase)
		{
			interrupts::Guard guard;

			g_phase = phase;
			g_frame = gm_801A4BA8();
			g_idle = 0;
		}
	}

	// a catch lands back on OSSaveContext
	void run(GameScene* scene, GameSceneInfo* info)
	{
		if (OSSaveContext(&g_jump) != 0)
		{
			back();
			return;
		}

		g_thread = OSGetCurrentThread();
		g_phase = PhaseEnter;

		if (scene->on_enter != NULL)
			scene->on_enter(info->enter_data);

		enter(PhaseFrames);

		gm_801A4D34(scene->on_frame, info);

		disarm();

		g_phase = PhaseIdle;
	}

	void arm()
	{
		if (g_armed || g_phase != PhaseEnter || loader::index() == stages::kNone)
			return;

		g_armed = true;
		g_stuck = false;

		enter(PhaseEnter);

		for (u32 i = 0; i < ARRAY_SIZE(g_errors); i++)
			g_errors[i].chain = OSSetErrorHandler(g_errors[i].error, exception);

		OSTime period = OSMillisecondsToTicks(static_cast<OSTime>(kLimits.period));

		OSCreateAlarm(&g_alarm);
		OSSetPeriodicAlarm(&g_alarm, OSGetTime() + period, period, watch);

		log::debug("recover armed for %s", loader::file(NULL));
	}

	// only returns when it cannot back out
	void panic(const char* file, u32 line)
	{
		if (!reachable(OSGetCurrentThread() == g_thread, (PPCMfmsr() & MSR_EE) != 0))
		{
			if (g_armed)
				log::error("recover cannot back out of panic in %s", file);

			return;
		}

		note("assert", file, 0, line);

		OSLoadContext(&g_jump);
	}
}
