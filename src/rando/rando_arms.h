#ifndef RANDO_ARMS_H
#define RANDO_ARMS_H

#include <PR/ultratypes.h>
#include "types.h"

/* Mario holds his arms out to the sides, past his belly, whenever they're at rest. On characters with longer arms that
 * looks odd, so theirs come in closer: more so the longer they are, and only in moves where the arms are at rest. */

/* How long the character's arms are, from shoulder to wrist, and how far the shoulders are to the side. Mario's: 125, 79. */
void rando_arms_measure(f32 length, f32 shoulder);

/* Before the parts of Mario's body are placed, with the animation he's in. */
void rando_arms_start(s32 anim, u32 frame);

/* Moves one of the twenty parts. `in_between` is for the extra pictures at 60 fps, which have places of their own. */
void rando_arms_place(s32 part, s32 in_between, Mat4 place);

#endif
