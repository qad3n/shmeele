#include "smoke.h"

#ifdef MOD_STAGE_SMOKE

#include <melee/gm/forward.h>

#include "stagelist.h"
#include <dolphin/os.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmvs.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjproc.h>

#define SMOKE_MAGIC 0x534D4F4B
#define SMOKE_IDLE (-1)
/* the vs state of gm_Mode_DebugVs_States */
#define SMOKE_VS_STATE 1
/* MOD_STAGE_SMOKE_FAULT values for the crash catcher control */
#define SMOKE_FAULT_ASSERT 1
#define SMOKE_FAULT_READ 2
#define SMOKE_FAULT_LOOP 3
/* hud.c uses the same gobj class and link for its match gobj */
#define SMOKE_GOBJ_CLASS 0xE
#define SMOKE_GOBJ_LINK 0xF

static const struct {
    u32 hold_frames;
    u8 proc_prio;
} Limits = {
    300,
    17,
};

/* tools/smoke.py finds the magic in the dol and patches the first stage */
static volatile s32 modSmoke_First[2] = { SMOKE_MAGIC, 0 };
static s32 modSmoke_next = SMOKE_IDLE;
static s32 modSmoke_stage = SMOKE_IDLE;
static u32 modSmoke_frames;
static bool modSmoke_done;

/* boot and the crash catcher both land on the title screen */
u8 modSmoke_Mode(u8 mode)
{
    if (modSmoke_done) {
        return mode;
    }
    switch (mode) {
    case GM_TITLE:
    case GM_OPENING_MV:
        return GM_DEBUG_VS;
    default:
        return mode;
    }
}

void modSmoke_Setup(StartMeleeData* start)
{
    modStageList_Load();
    if (modSmoke_next == SMOKE_IDLE) {
        modSmoke_next = modSmoke_First[1];
    }
    modSmoke_stage = SMOKE_IDLE;
    if (modSmoke_next >= modStageList_Count()) {
        modSmoke_done = true;
        OSReport("mod: smoke done\n");
        return;
    }
    modSmoke_stage = modSmoke_next;
    modSmoke_next++;
    start->rules.stkind = modStageList_Kind(modSmoke_stage);
    OSReport("mod: smoke stage %d start\n", modSmoke_stage);
}

#if MOD_STAGE_SMOKE_FAULT
static void modSmoke_Fault(s32 kind)
{
    volatile u32* bad = NULL;
    volatile bool spin = true;

    if (modSmoke_stage != 0) {
        return;
    }
    OSReport("mod: smoke fault %d\n", kind);
    switch (kind) {
    case SMOKE_FAULT_ASSERT:
        __assert(__FILE__, __LINE__, "smoke fault");
        break;
    case SMOKE_FAULT_READ:
        /* a word past null like the read stage 19 dies on */
        modSmoke_frames = bad[1];
        break;
    case SMOKE_FAULT_LOOP:
        while (spin) {
        }
        break;
    }
}
#endif

static void modSmoke_Think(HSD_GObj* gobj)
{
    if (modSmoke_frames == 0) {
#if MOD_STAGE_SMOKE_FAULT == SMOKE_FAULT_LOOP
        modSmoke_Fault(SMOKE_FAULT_LOOP);
#endif
    }
    if (++modSmoke_frames != Limits.hold_frames) {
        return;
    }
    OSReport("mod: smoke stage %d ready\n", modSmoke_stage);
    gm_SetNextGameModeStateId(SMOKE_VS_STATE);
    gm_8016B328();
}

/* runs at match hud create so a crash while the match runs shows too */
void modSmoke_Watch(void)
{
    HSD_GObj* gobj;

    if (modSmoke_stage == SMOKE_IDLE || gm_GetCurrentGameMode() != GM_DEBUG_VS)
    {
        return;
    }
#if MOD_STAGE_SMOKE_FAULT == SMOKE_FAULT_ASSERT ||                            \
    MOD_STAGE_SMOKE_FAULT == SMOKE_FAULT_READ
    modSmoke_Fault(MOD_STAGE_SMOKE_FAULT);
#endif
    modSmoke_frames = 0;
    gobj = GObj_Create(SMOKE_GOBJ_CLASS, SMOKE_GOBJ_LINK, 0);
    HSD_GObj_SetupProc(gobj, modSmoke_Think, Limits.proc_prio);
}

#endif
