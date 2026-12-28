#ifndef RANDO_DUMP_H
#define RANDO_DUMP_H

#include <stdbool.h>
#include "types.h"

/* Writes where objects end up for many seeds, without a window or sound.
   One line per object: seed level area act randoId x y z yaw tries floor behavior
   ("none" for floor means there's nothing below it). Used by tests/rando/check_layouts.py. */

extern bool gRandoDumping;

/* Reads the --dump-layout options. */
void rando_dump_prepare(void);
/* Never returns. */
void rando_dump_run(void);

/* Called by the game while dumping. */
s32 rando_dump_next_level(void);
s32 rando_dump_level(void);
void rando_dump_spot(struct Object *obj, u32 id, f32 x, f32 y, f32 z, u32 tries);
void rando_dump_object(struct Object *obj, u32 tries);

#endif
