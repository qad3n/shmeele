#include "recover.h"

#include <stdarg.h>
#include <string.h>

#include "log.h"
#include <dolphin/base/PPCArch.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlarm.h>
#include <dolphin/os/OSError.h>
#include <dolphin/os/OSThread.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/gmscene.h>
#include <melee/gm/types.h>
#include <mod/stages/stageload.h>
#include <sysdolphin/baselib/perf.h>

// a load gets 15 seconds before the first match frame and a match gets 5 per frame
static const struct
{
	s32 tickMs;
	u32 loadTicks;
	u32 frameTicks;
} kLimits = { 250, 60, 20 };

typedef enum Phase
{
	PhaseIdle,
	PhaseEnter,
	PhaseFrames,
} Phase;

typedef struct ErrorRow
{
	OSError error;
	const char* name;
	OSErrorHandler chain;
} ErrorRow;

static ErrorRow g_errors[] = {
	{ OS_ERROR_DSI, "DSI", NULL },
	{ OS_ERROR_ISI, "ISI", NULL },
	{ OS_ERROR_ALIGNMENT, "alignment", NULL },
	{ OS_ERROR_PROGRAM, "program", NULL },
};

static OSContext g_jump;
static OSThread* g_thread;
static OSAlarm g_alarm;
static u8 g_phase = PhaseIdle;
static bool g_armed;
static bool g_caught;
static bool g_stuck;
static u32 g_frame;
static u32 g_idle;

static struct
{
	const char* cause;
	const char* file;
	u32 address;
	u32 detail;
	u8 phase;
} g_catch;

static const char* const kPhases[] = {
	"between scenes",
	"during load",
	"in match",
};

// a half written gx fifo desyncs the gpu so a catch while drawing is refused
static bool drawing(void)
{
	u32 cpu;
	u32 draw;

	if (g_phase != PhaseFrames)
		return false;

	memcpy(&cpu, &HSD_PerfCurrentStat.cpu_time, sizeof(cpu));
	memcpy(&draw, &HSD_PerfCurrentStat.draw_time, sizeof(draw));
	return cpu != 0 && draw == 0;
}

// a critical section or an interrupt handler would leave os state half updated
static bool reachable(bool main, bool enabled) { return g_armed && !g_caught && main && enabled && !drawing(); }

static bool reachableFrom(OSContext* context) { return reachable(g_thread != NULL && context == &g_thread->context, (context->srr1 & MSR_EE) != 0); }

static void note(const char* cause, const char* file, u32 address, u32 detail)
{
	g_caught = true;
	g_catch.cause = cause;
	g_catch.file = file;
	g_catch.address = address;
	g_catch.detail = detail;
	g_catch.phase = g_phase;
}

// the os loads this context when the handler returns
static void redirect(OSContext* context)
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

static ErrorRow* findRow(OSError error)
{
	s32 i;

	for (i = 0; i < (s32)ARRAY_SIZE(g_errors); i++)
	{
		if (g_errors[i].error == error)
			return &g_errors[i];
	}

	return NULL;
}

static void exception(OSError error, OSContext* context, ...)
{
	ErrorRow* row = findRow(error);
	va_list args;
	u32 dsisr;
	u32 dar;

	va_start(args, context);
	dsisr = va_arg(args, u32);
	dar = va_arg(args, u32);
	va_end(args);

	if (reachableFrom(context))
	{
		note(row->name, NULL, context->srr0, dar);
		redirect(context);
		return;
	}

	modLogError("recover cannot back out of %s at %08x", row->name, context->srr0);

	if (row->chain == NULL)
	{
		// the instruction faults again and takes the sdk unhandled path
		OSSetErrorHandler(error, NULL);
		return;
	}

	row->chain(error, context, dsisr, dar);
}

static void watch(OSAlarm* alarm, OSContext* context)
{
	u32 frame = gm_801A4BA8();
	u32 limit = g_phase == PhaseEnter ? kLimits.loadTicks : kLimits.frameTicks;

	if (frame != g_frame)
	{
		g_frame = frame;
		g_idle = 0;
		return;
	}

	if (++g_idle < limit)
		return;

	if (!reachableFrom(context))
	{
		if (!g_stuck)
		{
			g_stuck = true;
			modLogError("recover sees a hang it cannot leave");
		}

		return;
	}

	note("hang", NULL, context->srr0, 0);
	redirect(context);
}

static void disarm(void)
{
	s32 i;

	if (!g_armed)
		return;

	g_armed = false;
	OSCancelAlarm(&g_alarm);

	for (i = 0; i < (s32)ARRAY_SIZE(g_errors); i++)
		OSSetErrorHandler(g_errors[i].error, g_errors[i].chain);

	modLogDebug("recover disarmed");
}

// the game's own reset path tears the scene down and boots to title
static void back(void)
{
	char* stage = modStageLoadFile(NULL);
	const char* phase = kPhases[g_catch.phase];

	disarm();

	if (g_catch.file != NULL)
		modLogError("recover caught %s in %s line %d %s on %s", g_catch.cause, g_catch.file, g_catch.detail, phase, stage);
	else
		modLogError("recover caught %s at %08x (%08x) %s on %s", g_catch.cause, g_catch.address, g_catch.detail, phase, stage);

	modLogWarn("recover backs out to title");
	g_caught = false;
	g_stuck = false;
	g_phase = PhaseIdle;
	gmMainLib_8046B0F0.resetting = true;
}

// the watchdog alarm must see phase and count change together
static void enter(Phase phase)
{
	bool enabled = OSDisableInterrupts();

	g_phase = phase;
	g_frame = gm_801A4BA8();
	g_idle = 0;

	OSRestoreInterrupts(enabled);
}

// a catch lands back on OSSaveContext with the scene stack dropped
void modRecoverRun(GameScene* scene, GameSceneInfo* info)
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

void modRecoverArm(void)
{
	OSTime period;
	s32 i;

	if (g_armed || g_phase != PhaseEnter || modStageLoadIndex() == kStageNone)
		return;

	g_armed = true;
	g_stuck = false;
	enter(PhaseEnter);

	for (i = 0; i < (s32)ARRAY_SIZE(g_errors); i++)
		g_errors[i].chain = OSSetErrorHandler(g_errors[i].error, exception);

	period = OSMillisecondsToTicks((OSTime)kLimits.tickMs);
	OSCreateAlarm(&g_alarm);
	OSSetPeriodicAlarm(&g_alarm, OSGetTime() + period, period, watch);
	modLogDebug("recover armed for %s", modStageLoadFile(NULL));
}

// only returns when it cannot back out
void modRecoverPanic(const char* file, u32 line)
{
	if (!reachable(OSGetCurrentThread() == g_thread, (PPCMfmsr() & MSR_EE) != 0))
	{
		if (g_armed)
			modLogError("recover cannot back out of panic in %s", file);

		return;
	}

	note("assert", file, 0, line);
	OSLoadContext(&g_jump);
}
