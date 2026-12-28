#ifndef RANDO_MOVESET_H
#define RANDO_MOVESET_H

#include <stdbool.h>
#include "rando_run.h"

/* The Extended Moveset. With it off Mario must move exactly as in the original: tests/rando/play_moves.py
   compares the two frame by frame. */
static inline bool rando_moveset_on(void) {
    return (gRandoRun.extras & RANDO_EXTRA_MOVESET) != 0;
}

/* Rolling takes the R button, so the camera moves to the right of the D-pad. */
#define CAMERA_BUTTON (rando_moveset_on() ? R_JPAD : R_TRIG)

#endif
