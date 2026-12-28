#ifndef RANDO_RNG_H
#define RANDO_RNG_H

#include <PR/ultratypes.h>

/* TinyMT 32-bit, as in the randomizer. Same seed, same numbers, on any PC. */
typedef struct {
    u32 status[4];
} tinymt32_t;

void tinymt32_init(tinymt32_t *random, u32 seed);
u32 tinymt32_generate_u32(tinymt32_t *random);
f32 tinymt32_generate_float(tinymt32_t *random); /* 0 <= r < 1 */
u16 random_u16_seeded(u32 seed);

/* Mixes two numbers into one seed (FNV-1a over their eight bytes, low byte first). */
u32 rando_hash(u32 a, u32 b);

/* Every object has a number that never changes between starts, PCs or acts, so the
   seed always puts it in the same place. Zero means it has none. */
enum RandoIdKind { RANDO_ID_LEVEL = 1, RANDO_ID_MACRO, RANDO_ID_SPECIAL };
u32 rando_object_id(enum RandoIdKind kind, u32 level, u32 area, u32 index);
/* For objects made by another object. */
u32 rando_child_id(u32 parentId, u32 index);

#endif
