/* Which level is behind which entrance, and how many stars each door needs.
   Draws random numbers in exactly the order of the randomizer v1.1.2, so a seed gives
   the same castle there. tests/rando/test_warps.c compares the two. */
#include "rando_warps.h"
#include "rando_rng.h"

#include <string.h>
#include "sm64.h"
#include "level_table.h"
#include "macros.h"

#define MAX_FAILURES 50

u8 gWarpDestinations[WARP_DESTINATION_COUNT];
u8 gRequiredStars[STAR_REQ_MAX];

const struct RandoExit gRandoExits[WARP_DESTINATION_COUNT] = {
    [LEVEL_BBH] = { LEVEL_CASTLE_COURTYARD, 1, 0x0A, 0x0B },
    [LEVEL_CCM] = { LEVEL_CASTLE, 1, 0x33, 0x65 },
    [LEVEL_CASTLE] = { LEVEL_CASTLE_GROUNDS, 1, 0x00, 0x03 },
    [LEVEL_HMC] = { LEVEL_CASTLE, 3, 0x34, 0x66 },
    [LEVEL_SSL] = { LEVEL_CASTLE, 3, 0x33, 0x65 },
    [LEVEL_BOB] = { LEVEL_CASTLE, 1, 0x32, 0x64 },
    [LEVEL_SL] = { LEVEL_CASTLE, 2, 0x36, 0x68 },
    [LEVEL_WDW] = { LEVEL_CASTLE, 2, 0x32, 0x64 },
    [LEVEL_JRB] = { LEVEL_CASTLE, 1, 0x35, 0x67 },
    [LEVEL_THI] = { LEVEL_CASTLE, 2, 0x37, 0x69 },
    [LEVEL_TTC] = { LEVEL_CASTLE, 2, 0x35, 0x67 },
    [LEVEL_RR] = { LEVEL_CASTLE, 2, 0x3A, 0x6C },
    [LEVEL_CASTLE_GROUNDS] = { LEVEL_CASTLE_GROUNDS, 1, 0x00, 0x03 },
    [LEVEL_BITDW] = { LEVEL_CASTLE, 1, 0x24, 0x25 },
    [LEVEL_VCUTM] = { LEVEL_CASTLE_GROUNDS, 1, 0x08, 0x06 },
    [LEVEL_BITFS] = { LEVEL_CASTLE, 3, 0x36, 0x68 },
    [LEVEL_SA] = { LEVEL_CASTLE, 1, 0x27, 0x28 },
    [LEVEL_BITS] = { LEVEL_CASTLE, 2, 0x00, 0x6B },
    [LEVEL_LLL] = { LEVEL_CASTLE, 3, 0x32, 0x64 },
    [LEVEL_DDD] = { LEVEL_CASTLE, 3, 0x35, 0x67 },
    [LEVEL_WF] = { LEVEL_CASTLE, 1, 0x34, 0x66 },
    [LEVEL_CASTLE_COURTYARD] = { LEVEL_CASTLE_GROUNDS, 1, 0x00, 0x03 },
    [LEVEL_PSS] = { LEVEL_CASTLE, 1, 0x26, 0x23 },
    [LEVEL_COTMC] = { LEVEL_HMC, 1, 0x0C, 0x0D },
    [LEVEL_TOTWC] = { LEVEL_CASTLE, 1, 0x26, 0x23 },
    [LEVEL_WMOTR] = { LEVEL_CASTLE, 2, 0x38, 0x6D },
    [LEVEL_TTM] = { LEVEL_CASTLE, 2, 0x34, 0x66 },
};

/* A list levels are drawn from. The first `used` are already placed. */
struct Pool {
    u8 count;
    u8 used;
    u8 levels[23];
};

static const struct Pool sAll = { 23, 0, {
    LEVEL_BBH, LEVEL_CCM, LEVEL_HMC, LEVEL_SSL, LEVEL_BOB, LEVEL_SL, LEVEL_WDW, LEVEL_JRB,
    LEVEL_THI, LEVEL_TTC, LEVEL_RR, LEVEL_BITDW, LEVEL_VCUTM, LEVEL_BITFS, LEVEL_SA, LEVEL_LLL,
    LEVEL_DDD, LEVEL_WF, LEVEL_PSS, LEVEL_COTMC, LEVEL_TOTWC, LEVEL_WMOTR, LEVEL_TTM,
} };
static const struct Pool sFloors[3] = {
    { 9, 0, { LEVEL_BOB, LEVEL_WF, LEVEL_CCM, LEVEL_JRB, LEVEL_PSS, LEVEL_BITDW, LEVEL_BBH, LEVEL_TOTWC, LEVEL_SA } },
    { 7, 0, { LEVEL_SSL, LEVEL_LLL, LEVEL_HMC, LEVEL_COTMC, LEVEL_DDD, LEVEL_BITFS, LEVEL_VCUTM } },
    { 7, 0, { LEVEL_WDW, LEVEL_TTM, LEVEL_SL, LEVEL_THI, LEVEL_RR, LEVEL_TTC, LEVEL_WMOTR } },
};
enum { LOBBY, BASEMENT, UPSTAIRS };

static int floor_of(u8 entrance) {
    for (int floor = LOBBY; floor < UPSTAIRS; floor++) {
        if (memchr(sFloors[floor].levels, entrance, sFloors[floor].count) != NULL) {
            return floor;
        }
    }
    return UPSTAIRS;
}

static f32 draw(f32 min, f32 max, tinymt32_t *random) {
    if (min > max) {
        return min; /* without using up a random number */
    }
    return tinymt32_generate_float(random) * (max - min) + min;
}

/* Combinations that could leave the player stuck, or that the randomizer avoids. */
static bool is_allowed(u8 entrance, u8 level, bool ownFloor, bool keepStructure) {
    bool smallEntrance = entrance == LEVEL_COTMC || entrance == LEVEL_BITFS;
    if (smallEntrance && (level == LEVEL_HMC || level == LEVEL_DDD)) {
        return false;
    }
    if (ownFloor) {
        return entrance != level && !(smallEntrance && level == LEVEL_BITFS);
    }
    if (entrance == LEVEL_BOB && level == LEVEL_WMOTR) {
        return false;
    }
    if (keepStructure) {
        /* The key to each floor stays on the floor before it. */
        if (level == LEVEL_BITDW && floor_of(entrance) != LOBBY) {
            return false;
        }
        if (level == LEVEL_BITFS && (floor_of(entrance) != BASEMENT || smallEntrance)) {
            return false;
        }
    }
    return true;
}

static void shuffle_entrances(u32 seed, const struct RandoSettings *settings) {
    bool ownFloor = settings->keepStructure && !settings->adjustedExits;
    struct Pool all, floors[3];
    tinymt32_t random;
    int failures;
    tinymt32_init(&random, seed);

restart:
    failures = 0;
    all = sAll;
    memcpy(floors, sFloors, sizeof(floors));
    memset(gWarpDestinations, 0, sizeof(gWarpDestinations));

    for (int entrance = WARP_DESTINATION_COUNT - 1; entrance > 0; entrance--) {
        if (memchr(sAll.levels, entrance, sAll.count) == NULL) {
            continue; /* no such entrance */
        }
        struct Pool *pool = ownFloor ? &floors[floor_of(entrance)] : &all;
        u8 index = draw(pool->used, pool->count, &random);
        while (!is_allowed(entrance, pool->levels[index], ownFloor, settings->keepStructure)) {
            if (++failures > MAX_FAILURES) {
                goto restart;
            }
            index = draw(pool->used, pool->count, &random);
        }
        u8 level = pool->levels[index];
        pool->levels[index] = pool->levels[pool->used];
        pool->levels[pool->used++] = level;
        gWarpDestinations[entrance] = level;
    }
}

/* Stars that can be had behind an entrance, without needing the caps. */
static u16 stars_behind(u32 entrance) {
    switch (gWarpDestinations[entrance]) {
        case LEVEL_PSS:
            return 2;
        case LEVEL_BITDW:
        case LEVEL_SA:
        case LEVEL_TOTWC:
        case LEVEL_COTMC:
        case LEVEL_BITFS:
        case LEVEL_VCUTM:
        case LEVEL_BITS:
            return 1;
        case LEVEL_HMC:
            return stars_behind(LEVEL_COTMC) + 7; /* never leads back to HMC, see is_allowed */
        case LEVEL_BOB:
        case LEVEL_SSL:
            return 6;
        case LEVEL_WMOTR:
            return 0;
        default:
            return 7;
    }
}

/* Stars needed for a door: a share of the final door's, but never more than can be had by then.
   behindDoor is for doors that are themselves behind a door. */
static u8 draw_requirement(const struct RandoSettings *settings, bool behindDoor, int floor, u8 available,
                           u8 divisor, tinymt32_t *random) {
    static const f32 floorShare[3] = { 0.2f, 0.4f, 0.7f };
    u8 finalDoor = gRandoFinalDoorStars[settings->bitsStars];
    if (finalDoor == 0) {
        finalDoor = 70;
    }
    f32 share = settings->keepStructure ? floorShare[floor] : behindDoor ? 0.8f : 0.35f;
    u8 most = finalDoor * share;
    u8 wanted = draw(most / divisor, most, random);
    f32 least = available > 5 ? available - 5 : 0;

    /* The original's MIN macro draws the limit a second time when the limit is what it uses. */
    if (wanted < draw(least, available, random)) {
        return wanted;
    }
    return draw(least, available, random);
}

static void draw_star_doors(u32 seed, const struct RandoSettings *settings) {
    static const u8 levels[] = {
        [STAR_REQ_WF] = LEVEL_WF,       [STAR_REQ_PSS] = LEVEL_PSS, [STAR_REQ_JRB] = LEVEL_JRB,
        [STAR_REQ_CCM] = LEVEL_CCM,     [STAR_REQ_BITDW] = LEVEL_BITDW, [STAR_REQ_BBH] = LEVEL_BBH,
        [STAR_REQ_TOTWC] = LEVEL_TOTWC,
    };
    u8 lobby[7] = { STAR_REQ_WF, STAR_REQ_PSS, STAR_REQ_JRB, STAR_REQ_CCM, STAR_REQ_BITDW, STAR_REQ_BBH, STAR_REQ_TOTWC };
    u16 stars = stars_behind(LEVEL_BOB);
    tinymt32_t random;
    tinymt32_init(&random, seed);

    for (int i = 0; i < 7; i++) {
        u8 index = draw(i, 6, &random);
        u8 door = lobby[index];
        lobby[index] = lobby[i];
        gRequiredStars[door] = draw_requirement(settings, false, LOBBY, stars, 3, &random);
        stars += stars_behind(levels[door]);
    }

    gRequiredStars[STAR_REQ_BASEMENT] = draw_requirement(settings, false, BASEMENT, stars, 2, &random);
    stars += stars_behind(LEVEL_SSL) + stars_behind(LEVEL_LLL) + stars_behind(LEVEL_VCUTM);

    gRequiredStars[STAR_REQ_HMC] = draw_requirement(settings, true, BASEMENT, stars, 3, &random);
    stars += stars_behind(LEVEL_HMC);

    gRequiredStars[STAR_REQ_DDD] = draw_requirement(settings, false, BASEMENT, stars, 3, &random);
    stars += stars_behind(LEVEL_DDD);

    gRequiredStars[STAR_REQ_UPSTAIRS] = draw_requirement(settings, false, UPSTAIRS, stars, 2, &random);
    stars += stars_behind(LEVEL_WDW) + stars_behind(LEVEL_TTM);

    gRequiredStars[STAR_REQ_SL] = draw_requirement(settings, true, UPSTAIRS, stars, 3, &random);
    gRequiredStars[STAR_REQ_THI] = draw_requirement(settings, true, UPSTAIRS, stars, 3, &random);
    stars += stars_behind(LEVEL_SL) + stars_behind(LEVEL_THI);

    gRequiredStars[STAR_REQ_TIPPY] = draw_requirement(settings, true, UPSTAIRS, stars, 2, &random);
}

void rando_warps_init(u32 seed, const struct RandoSettings *settings) {
    static const u8 original[STAR_REQ_MAX] = {
        [STAR_REQ_WF] = 1,        [STAR_REQ_PSS] = 1,  [STAR_REQ_JRB] = 3,    [STAR_REQ_CCM] = 3,
        [STAR_REQ_BITDW] = 8,     [STAR_REQ_BASEMENT] = 8, [STAR_REQ_BBH] = 12, [STAR_REQ_TOTWC] = 10,
        [STAR_REQ_HMC] = 0,       [STAR_REQ_DDD] = 30, [STAR_REQ_SL] = 0,     [STAR_REQ_THI] = 0,
        [STAR_REQ_TIPPY] = 50,    [STAR_REQ_UPSTAIRS] = 30,
    };

    shuffle_entrances(seed, settings);

    switch (settings->starDoors) {
        case 0:
            memcpy(gRequiredStars, original, sizeof(gRequiredStars));
            break;
        case 1:
            draw_star_doors(seed, settings);
            break;
        default:
            memset(gRequiredStars, 0, sizeof(gRequiredStars));
            break;
    }
    if (settings->keepStructure) { /* these doors take keys instead */
        gRequiredStars[STAR_REQ_BASEMENT] = 0;
        gRequiredStars[STAR_REQ_UPSTAIRS] = 0;
    }
    gRequiredStars[STAR_REQ_BITS] = gRandoFinalDoorStars[settings->bitsStars];
}

u8 rando_entrance_of(u32 level) {
    if (level == LEVEL_BOWSER_1) {
        level = LEVEL_BITDW;
    } else if (level == LEVEL_BOWSER_2) {
        level = LEVEL_BITFS;
    }
    for (int i = 0; i < WARP_DESTINATION_COUNT; i++) {
        if (gWarpDestinations[i] != 0 && gWarpDestinations[i] == level) {
            return i;
        }
    }
    return 0;
}
