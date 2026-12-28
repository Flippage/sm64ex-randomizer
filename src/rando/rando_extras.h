#ifndef RANDO_EXTRAS_H
#define RANDO_EXTRAS_H

#include <stdbool.h>
#include "game/ingame_menu.h"
#include "pc/cliopts.h"
#include "rando_run.h"

/* The launcher's extra switches: RANDO_EXTRA_... in rando_settings.h. */
static inline bool rando_extra(u32 extra) {
    return (gRandoRun.extras & extra) != 0;
}

/* Everything is there and drawn from anywhere in the level, not only near Mario. */
static inline bool rando_draw_far(void) {
    return gCLIOpts.DrawFar;
}

/* True if a character's text box should be left out and its answer taken as given. Put it before the call that
   shows the box. Boxes start and stop boss music, so that still happens here. */
static inline bool rando_skip_popup(s16 dialogID) {
    if (!rando_extra(RANDO_EXTRA_SKIP_POPUPS)) return false;
    handle_special_dialog_text(dialogID);
    return true;
}

#endif
