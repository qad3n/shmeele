#include "recover.h"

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
#include <mod/stages/stageload.h>
#include <sysdolphin/baselib/perf.h>

#define NO_STAGE (-1)

/* the watchdog ticks four times a second, a load gets 15 seconds before the
 * first match frame and a match 5 seconds per frame */
static const struct {
    s32 tick_ms;
    u32 load_ticks;
    u32 frame_ticks;
} Limits = {
    250,
    60,
    20,
};

typedef enum {
    Phase_Idle,
    Phase_Enter,
    Phase_Frames,
} Phase;

/* cpu exceptions a broken stage archive can raise */
typedef struct {
    OSError error;
    const char* name;
    OSErrorHandler chain;
} ErrorRow;

static ErrorRow modRecover_Errors[] = {
    { OS_ERROR_DSI, "DSI", NULL },
    { OS_ERROR_ISI, "ISI", NULL },
    { OS_ERROR_ALIGNMENT, "alignment", NULL },
    { OS_ERROR_PROGRAM, "program", NULL },
};

/* where the scene loop resumes after a catch, saved once per scene */
static OSContext modRecover_jump;
static OSThread* modRecover_thread;
static OSAlarm modRecover_alarm;
static u8 modRecover_phase = Phase_Idle;
static bool modRecover_armed;
static bool modRecover_caught;
static bool modRecover_stuck;
static u32 modRecover_frame;
static u32 modRecover_idle;

static struct {
    const char* cause;
    const char* file;
    u32 address;
    u32 detail;
    u8 phase;
} modRecover_catch;

static const char* const modRecover_Phases[] = {
    "between scenes",
    "during load",
    "in match",
};

/* the render pass fills the gx fifo and leaving it half written desyncs the
 * gpu so a catch there falls through to the vanilla handler */
static bool modRecover_Drawing(void)
{
    u32 cpu;
    u32 draw;

    if (modRecover_phase != Phase_Frames) {
        return false;
    }
    memcpy(&cpu, &HSD_PerfCurrentStat.cpu_time, sizeof(cpu));
    memcpy(&draw, &HSD_PerfCurrentStat.draw_time, sizeof(draw));
    return cpu != 0 && draw == 0;
}

/* only the main thread with interrupts on can drop its stack, a critical
 * section or an interrupt handler would leave os state half updated */
static bool modRecover_Reachable(bool main, bool enabled)
{
    return modRecover_armed && !modRecover_caught && main && enabled &&
           !modRecover_Drawing();
}

static bool modRecover_ReachableFrom(OSContext* context)
{
    return modRecover_Reachable(modRecover_thread != NULL &&
                                    context == &modRecover_thread->context,
                                (context->srr1 & MSR_EE) != 0);
}

static void modRecover_Note(const char* cause, const char* file, u32 address,
                            u32 detail)
{
    modRecover_caught = true;
    modRecover_catch.cause = cause;
    modRecover_catch.file = file;
    modRecover_catch.address = address;
    modRecover_catch.detail = detail;
    modRecover_catch.phase = modRecover_phase;
}

/* the os loads this context when the handler returns */
static void modRecover_Redirect(OSContext* context)
{
    memcpy(context->gpr, modRecover_jump.gpr, sizeof(context->gpr));
    memcpy(context->gqr, modRecover_jump.gqr, sizeof(context->gqr));
    context->cr = modRecover_jump.cr;
    context->lr = modRecover_jump.lr;
    context->ctr = modRecover_jump.ctr;
    context->xer = modRecover_jump.xer;
    context->srr0 = modRecover_jump.srr0;
    context->srr1 = modRecover_jump.srr1;
}

static ErrorRow* modRecover_Row(OSError error)
{
    s32 i;

    for (i = 0; i < (s32) ARRAY_SIZE(modRecover_Errors); i++) {
        if (modRecover_Errors[i].error == error) {
            return &modRecover_Errors[i];
        }
    }
    return NULL;
}

static void modRecover_Exception(OSError error, OSContext* context, ...)
{
    ErrorRow* row = modRecover_Row(error);
    va_list args;
    u32 dsisr;
    u32 dar;

    va_start(args, context);
    dsisr = va_arg(args, u32);
    dar = va_arg(args, u32);
    va_end(args);

    if (modRecover_ReachableFrom(context)) {
        modRecover_Note(row->name, NULL, context->srr0, dar);
        modRecover_Redirect(context);
        return;
    }
    OSReport("mod: recover cannot back out of %s at %08x\n", row->name,
             context->srr0);
    if (row->chain == NULL) {
        /* the instruction faults again and takes the sdk unhandled path */
        OSSetErrorHandler(error, NULL);
        return;
    }
    row->chain(error, context, dsisr, dar);
}

static void modRecover_Watch(OSAlarm* alarm, OSContext* context)
{
    u32 frame = gm_801A4BA8();
    u32 limit = modRecover_phase == Phase_Enter ? Limits.load_ticks
                                                : Limits.frame_ticks;

    if (frame != modRecover_frame) {
        modRecover_frame = frame;
        modRecover_idle = 0;
        return;
    }
    if (++modRecover_idle < limit) {
        return;
    }
    if (!modRecover_ReachableFrom(context)) {
        if (!modRecover_stuck) {
            modRecover_stuck = true;
            OSReport("mod: recover sees a hang it cannot leave\n");
        }
        return;
    }
    modRecover_Note("hang", NULL, context->srr0, 0);
    modRecover_Redirect(context);
}

static void modRecover_Disarm(void)
{
    s32 i;

    if (!modRecover_armed) {
        return;
    }
    modRecover_armed = false;
    OSCancelAlarm(&modRecover_alarm);
    for (i = 0; i < (s32) ARRAY_SIZE(modRecover_Errors); i++) {
        OSSetErrorHandler(modRecover_Errors[i].error,
                          modRecover_Errors[i].chain);
    }
}

/* the game's own reset switch path tears the scene down and boots to title */
static void modRecover_Back(void)
{
    char* stage = modStageLoad_File(NULL);
    const char* phase = modRecover_Phases[modRecover_catch.phase];

    modRecover_Disarm();
    if (modRecover_catch.file != NULL) {
        OSReport("mod: recover caught %s in %s line %d %s on %s\n",
                 modRecover_catch.cause, modRecover_catch.file,
                 modRecover_catch.detail, phase, stage);
    } else {
        OSReport("mod: recover caught %s at %08x (%08x) %s on %s\n",
                 modRecover_catch.cause, modRecover_catch.address,
                 modRecover_catch.detail, phase, stage);
    }
    OSReport("mod: recover backs out to title\n");
    modRecover_caught = false;
    modRecover_stuck = false;
    modRecover_phase = Phase_Idle;
    gmMainLib_8046B0F0.resetting = true;
}

/* each phase starts its own count so load time never counts against a frame,
 * interrupts stay off so the watchdog alarm sees phase and count change
 * together */
static void modRecover_Watched(Phase phase)
{
    bool enabled = OSDisableInterrupts();

    modRecover_phase = phase;
    modRecover_frame = gm_801A4BA8();
    modRecover_idle = 0;
    OSRestoreInterrupts(enabled);
}

/* runs the scene like gm_801A4014 does, behind a jump point that a catch
 * lands on with the scene stack dropped */
void modRecover_Run(GameScene* scene, GameSceneInfo* info)
{
    if (OSSaveContext(&modRecover_jump) != 0) {
        modRecover_Back();
        return;
    }
    modRecover_thread = OSGetCurrentThread();
    modRecover_phase = Phase_Enter;
    if (scene->on_enter != NULL) {
        scene->on_enter(info->enter_data);
    }
    modRecover_Watched(Phase_Frames);
    gm_801A4D34(scene->on_frame, info);
    modRecover_Disarm();
    modRecover_phase = Phase_Idle;
}

/* called once the match scene picked its stage, armed only on a mod stage */
void modRecover_Arm(void)
{
    OSTime period;
    s32 i;

    if (modRecover_armed || modRecover_phase != Phase_Enter ||
        modStageLoad_Index() == NO_STAGE)
    {
        return;
    }
    modRecover_armed = true;
    modRecover_stuck = false;
    modRecover_Watched(Phase_Enter);
    for (i = 0; i < (s32) ARRAY_SIZE(modRecover_Errors); i++) {
        modRecover_Errors[i].chain = OSSetErrorHandler(
            modRecover_Errors[i].error, modRecover_Exception);
    }
    period = OSMillisecondsToTicks((OSTime) Limits.tick_ms);
    OSCreateAlarm(&modRecover_alarm);
    OSSetPeriodicAlarm(&modRecover_alarm, OSGetTime() + period, period,
                       modRecover_Watch);
    OSReport("mod: recover armed for %s\n", modStageLoad_File(NULL));
}

/* asserts reach here through HSD_Panic, returns when it cannot back out */
void modRecover_Panic(const char* file, u32 line)
{
    if (!modRecover_Reachable(OSGetCurrentThread() == modRecover_thread,
                              (PPCMfmsr() & MSR_EE) != 0))
    {
        if (modRecover_armed) {
            OSReport("mod: recover cannot back out of panic in %s\n", file);
        }
        return;
    }
    modRecover_Note("assert", file, 0, line);
    OSLoadContext(&modRecover_jump);
}
