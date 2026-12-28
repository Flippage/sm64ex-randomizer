#ifndef RANDO_LOOKS_H
#define RANDO_LOOKS_H

#include "types.h"

/* Shows the run's random colors, skies and music. rando_colors.h picks them. */

/* Colors Mario and the coins. Once, when the game has its run. */
void rando_looks_apply(void);
/* The song to play in place of seqId, a SEQ_ number that may include SEQ_VARIATION. */
u32 rando_sequence(u32 seqId);
#define SEQUENCE_ARGS_RANDO(priority, seqId) SEQUENCE_ARGS(priority, rando_sequence(seqId))
/* The grand star counts as star 0 of COURSE_CAKE_END. */
void init_star_color(struct Object *star, u32 course, u32 number);
/* Draws the star itself, without its eyes, in the color of the object being drawn. */
Gfx *geo_star_body(s32 callContext, struct GraphNode *node, void *context);

#endif
