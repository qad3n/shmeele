#include "framestep.h"

#include "debugcfg.h"
#include <dolphin/os.h>
#include <melee/gm/gmscene.h>
#include <sysdolphin/baselib/controller.h>

/* bit 2 is the training pause, bit 0 is the develop full stop */
#define TRAINING_PAUSE_BIT 2
#define FREEZE_BIT 0
#define REPEAT_DELAY 24
#define REPEAT_RATE 2

static bool modFrameStep_Frozen;
static bool modFrameStep_Running;
static s32 modFrameStep_Held;

/* the scene loop still polls pads while frozen, the evaluated input does not
 */
static HSD_Pad modFrameStep_Buttons(bool triggered)
{
    HSD_Pad buttons = 0;
    s32 i;

    for (i = 0; i < PAD_MAX_CONTROLLERS; i++) {
        HSD_PadStatus* pad = &HSD_PadMasterStatus[(u8) i];

        if (pad->err == 0) {
            buttons |= triggered ? pad->trigger : pad->button;
        }
    }
    return buttons;
}

/* the training menu uses the stick, dpad and A, so Z is free while it is open
 */
static bool modFrameStep_Wanted(void)
{
    return modDebugCfg_Get(ModSetting_FrameStep) != ModFrameStep_Off &&
           modDebugCfg_IsTraining() && gm_GetDbPauseFlag(TRAINING_PAUSE_BIT);
}

static void modFrameStep_Thaw(void)
{
    gm_ClearDbPauseFlag(FREEZE_BIT);
    modFrameStep_Frozen = false;
}

static bool modFrameStep_StepPressed(HSD_Pad pressed)
{
    if (pressed & HSD_PAD_Z) {
        modFrameStep_Held = 0;
        return true;
    }
    if (!(modFrameStep_Buttons(false) & HSD_PAD_Z)) {
        modFrameStep_Held = 0;
        return false;
    }
    modFrameStep_Held++;
    return modFrameStep_Held > REPEAT_DELAY &&
           modFrameStep_Held % REPEAT_RATE == 0;
}

/* runs in the scene loop before the frame, so clearing the freeze here lets
 * exactly one frame through, and START thaws on the frame the vanilla unpause
 * check sees it */
void modFrameStep_Poll(void)
{
    HSD_Pad pressed;

    if (modFrameStep_Running) {
        gm_SetDbPauseFlag(FREEZE_BIT);
        modFrameStep_Running = false;
    }
    if (!modFrameStep_Wanted()) {
        if (modFrameStep_Frozen) {
            modFrameStep_Thaw();
        }
        return;
    }
    pressed = modFrameStep_Buttons(true);
    if (!modFrameStep_Frozen) {
        if (pressed & HSD_PAD_Z) {
            gm_SetDbPauseFlag(FREEZE_BIT);
            modFrameStep_Frozen = true;
            modFrameStep_Held = 0;
            OSReport("mod: frame step frozen\n");
        }
        return;
    }
    if (pressed & HSD_PAD_START) {
        modFrameStep_Thaw();
        return;
    }
    if (modFrameStep_StepPressed(pressed)) {
        gm_ClearDbPauseFlag(FREEZE_BIT);
        modFrameStep_Running = true;
    }
}
