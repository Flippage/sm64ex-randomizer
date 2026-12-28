#ifndef RANDO_MARKS_H
#define RANDO_MARKS_H

#include "types.h"

/* Small things that help find what the randomizer has moved. All are for the object being updated. */

/* A sparkle somewhere around it: up to side units away, and from low to low + height above. */
void spawn_marker_sparkle(f32 side, f32 low, f32 height);
/* Which star it is, above it, as numbered on the star select screen. Main courses only. */
void spawn_star_number(s32 star);
void delete_star_number(struct Object *star);

#endif
