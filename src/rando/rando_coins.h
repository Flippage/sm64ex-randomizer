#ifndef RANDO_COINS_H
#define RANDO_COINS_H

#include <stdbool.h>
#include "types.h"

/* Keeps coins collected. Every object that is a coin or can give coins has a source: a number worked out from
   where the original game puts it, so it's the same in every act, on every visit and for every seed.
   A coin is its giver's source plus which of its coins it is. Objects without a source work as in the original,
   and with Keep progress off nothing gets one. */

/* For a new object from the level's own lists, with what those lists say about it. */
void rando_coin_source(struct Object *obj, s16 area, u32 model, s16 x, s16 y, s16 z, u32 behParams);
/* Gives a new object its maker's source. */
void rando_coin_inherit(struct Object *child, struct Object *maker);
/* For makers of several objects that each have coins of their own. */
void rando_coin_sibling(struct Object *child, u32 number);

/* Makes coin the next one from an object that has this many. Coins still to collect go first. With all of them
   out already it removes the coin and returns false. */
bool rando_coin_drop(struct Object *from, struct Object *coin, s32 value, s32 slots);
/* The same, for part of an object's coins. */
bool rando_coin_drop_part(struct Object *from, struct Object *coin, s32 value, s32 first, s32 slots);
void rando_coin_drop_exact(struct Object *from, struct Object *coin, s32 value, s32 slot);
/* One blue coin that stands for five yellow ones. */
void rando_coin_drop_five(struct Object *from, struct Object *coin);
/* Which of the first few of an object's coins are collected, as bits. */
u32 rando_coin_mask(struct Object *from, s32 slots);

/* When a coin appears, after its usual model is set: turns it grey if it was collected before. */
void rando_coin_mark(struct Object *coin, s32 value);
/* When Mario touches a coin: returns whether it counts. */
bool rando_coin_collect(struct Object *coin);
/* Whether it's a collected coin that should come back grey with its area. */
bool rando_coin_stays(struct Object *obj);

/* Once per step: Mario has at least what was collected here before. */
void rando_coin_restore_count(void);

/* For checking layouts: from now on every coin counts as collected. */
void rando_coin_pretend_all(void);
s32 rando_red_coins_collected(void); /* 0 to 8, in this course */

/* Star secrets: bhvHiddenStarTrigger. A collected one is still there but can't be touched. */
bool rando_secret_collected(struct Object *trigger);
void rando_secret_collect(struct Object *trigger);
s32 rando_secrets_count(s32 course, s32 area); /* 0 to 5 */

#endif
