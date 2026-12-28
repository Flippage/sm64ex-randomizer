/* The random number code of SM64 Randomizer v1.1.2 (d3e17f28), only renamed, to compare ours with. */
#define tinymt32_t original_tinymt32_t
#define TINYMT32_T original_TINYMT32_T
#define tinymt32_next_state original_tinymt32_next_state
#define tinymt32_temper original_tinymt32_temper
#define tinymt32_generate_u32 original_tinymt32_generate_u32
#define tinymt32_generate_float original_tinymt32_generate_float
#define period_certification original_period_certification
#define tinymt32_init original_tinymt32_init
#define random_u16_seeded original_random_u16_seeded

/* TinyMT 32-bit implementation */

#define TINYMT32_MEXP 127
#define TINYMT32_SH0 1
#define TINYMT32_SH1 10
#define TINYMT32_SH8 8
#define TINYMT32_MASK 0x7fffffffU
#define TINYMT32_MUL (1.0f / 16777216.0f)

#define TINYMT32_MAT1 0x8f7011eeU
#define TINYMT32_MAT2 0xfc78ff1fU
#define TINYMT32_TMAT 0x3793fdffU
/**
 * tinymt32 internal state vector and parameters
 */
struct TINYMT32_T {
    u32 status[4];
};

typedef struct TINYMT32_T tinymt32_t;





/**
 * This function changes internal state of tinymt32.
 * Users should not call this function directly.
 * @param random tinymt internal status
 */
static void tinymt32_next_state(tinymt32_t * random) {
    u32 x;
    u32 y;

    y = random->status[3];
    x = (random->status[0] & TINYMT32_MASK)
        ^ random->status[1]
        ^ random->status[2];
    x ^= (x << TINYMT32_SH0);
    y ^= (y >> TINYMT32_SH0) ^ x;
    random->status[0] = random->status[1];
    random->status[1] = random->status[2];
    random->status[2] = x ^ (y << TINYMT32_SH1);
    random->status[3] = y;
    s32 a = -((s32)(y & 1)) & (s32)TINYMT32_MAT1;
    s32 b = -((s32)(y & 1)) & (s32)TINYMT32_MAT2;
    random->status[1] ^= (u32)a;
    random->status[2] ^= (u32)b;
}

/**
 * This function outputs 32-bit unsigned integer from internal state.
 * Users should not call this function directly.
 * @param random tinymt internal status
 * @return 32-bit unsigned pseudorandom number
 */
static u32 tinymt32_temper(tinymt32_t * random) {
    u32 t0, t1;
    t0 = random->status[3];
    t1 = random->status[0]
        + (random->status[2] >> TINYMT32_SH8);
    t0 ^= t1;
    if ((t1 & 1) != 0) {
        t0 ^= TINYMT32_TMAT;
    }
    return t0;
}

/**
 * This function outputs 32-bit unsigned integer from internal state.
 * @param random tinymt internal status
 * @return 32-bit unsigned integer r (0 <= r < 2^32)
 */
u32 tinymt32_generate_u32(tinymt32_t * random) {
    tinymt32_next_state(random);
    return tinymt32_temper(random);
}

/**
 * This function outputs floating point number from internal state.
 * This function is implemented using multiplying by (1 / 2^24).
 * @param random tinymt internal status
 * @return floating point number r (0.0 <= r < 1.0)
 */
f32 tinymt32_generate_float(tinymt32_t * random) {
    tinymt32_next_state(random);
    return (f32)(tinymt32_temper(random) >> 8) * TINYMT32_MUL;
}

#define MIN_LOOP 8
#define PRE_LOOP 8

/**
 * This function certificate the period of 2^127-1.
 * @param random tinymt state vector.
 */
static void period_certification(tinymt32_t * random) {
    if ((random->status[0] & TINYMT32_MASK) == 0 &&
        random->status[1] == 0 &&
        random->status[2] == 0 &&
        random->status[3] == 0) {
        random->status[0] = 'T';
        random->status[1] = 'I';
        random->status[2] = 'N';
        random->status[3] = 'Y';
    }
}

/**
 * This function initializes the internal state array with a 32-bit
 * unsigned integer seed.
 * @param random tinymt state vector.
 * @param seed a 32-bit unsigned integer used as a seed.
 */
void tinymt32_init(tinymt32_t * random, u32 seed) {

    random->status[0] = seed;
    random->status[1] = TINYMT32_MAT1;
    random->status[2] = TINYMT32_MAT2;
    random->status[3] = TINYMT32_TMAT;
    for (u32 i = 1; i < MIN_LOOP; i++) {
        random->status[i & 3] ^= i + 1812433253U
            * (random->status[(i - 1) & 3]
               ^ (random->status[(i - 1) & 3] >> 30));
    }
    period_certification(random);
    for (u32 i = 0; i < PRE_LOOP; i++) {
        tinymt32_next_state(random);
    }
}



u16 random_u16_seeded(u32 seed) {
    tinymt32_t randomState;
    tinymt32_init(&randomState, seed);
    return tinymt32_generate_u32(&randomState) & 0xFFFF;
}

#undef tinymt32_t
#undef TINYMT32_T
#undef tinymt32_next_state
#undef tinymt32_temper
#undef tinymt32_generate_u32
#undef tinymt32_generate_float
#undef period_certification
#undef tinymt32_init
#undef random_u16_seeded
