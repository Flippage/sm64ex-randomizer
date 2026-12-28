#include "rando_rng.h"

#define MAT1 0x8f7011eeU
#define MAT2 0xfc78ff1fU
#define TMAT 0x3793fdffU
#define MASK 0x7fffffffU

static void next_state(tinymt32_t *random) {
    u32 *s = random->status;
    u32 y = s[3];
    u32 x = (s[0] & MASK) ^ s[1] ^ s[2];
    x ^= x << 1;
    y ^= (y >> 1) ^ x;
    s[0] = s[1];
    s[1] = s[2];
    s[2] = x ^ (y << 10);
    s[3] = y;
    if (y & 1) {
        s[1] ^= MAT1;
        s[2] ^= MAT2;
    }
}

static u32 temper(const tinymt32_t *random) {
    const u32 *s = random->status;
    u32 t1 = s[0] + (s[2] >> 8);
    u32 t0 = s[3] ^ t1;
    return t1 & 1 ? t0 ^ TMAT : t0;
}

void tinymt32_init(tinymt32_t *random, u32 seed) {
    u32 *s = random->status;
    s[0] = seed;
    s[1] = MAT1;
    s[2] = MAT2;
    s[3] = TMAT;
    for (u32 i = 1; i < 8; i++) {
        u32 previous = s[(i - 1) & 3];
        s[i & 3] ^= i + 1812433253U * (previous ^ (previous >> 30));
    }
    if ((s[0] & MASK) == 0 && s[1] == 0 && s[2] == 0 && s[3] == 0) {
        s[0] = 'T';
        s[1] = 'I';
        s[2] = 'N';
        s[3] = 'Y';
    }
    for (u32 i = 0; i < 8; i++) {
        next_state(random);
    }
}

u32 tinymt32_generate_u32(tinymt32_t *random) {
    next_state(random);
    return temper(random);
}

f32 tinymt32_generate_float(tinymt32_t *random) {
    next_state(random);
    return (f32) (temper(random) >> 8) * (1.0f / 16777216.0f);
}

u16 random_u16_seeded(u32 seed) {
    tinymt32_t random;
    tinymt32_init(&random, seed);
    return tinymt32_generate_u32(&random) & 0xFFFF;
}

u32 rando_hash(u32 a, u32 b) {
    u32 hash = 0x811C9DC5;
    for (int i = 0; i < 4; i++) {
        hash = (hash ^ (a >> (8 * i) & 0xFF)) * 0x01000193;
    }
    for (int i = 0; i < 4; i++) {
        hash = (hash ^ (b >> (8 * i) & 0xFF)) * 0x01000193;
    }
    return hash;
}

u32 rando_object_id(enum RandoIdKind kind, u32 level, u32 area, u32 index) {
    return (u32) kind << 28 | (level & 0xFF) << 20 | (area & 0xF) << 16 | (index & 0xFFFF);
}

u32 rando_child_id(u32 parentId, u32 index) {
    return rando_hash(parentId, index) | 1U << 31; /* never the same as rando_object_id's */
}
