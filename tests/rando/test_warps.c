#include "check.h"
#include "sm64.h"
#include "macros.h"
#include "level_table.h"

#include "rando/rando_rng.h"
#include "rando/rando_warps.h"
#include "original/warps.inc.c"

/* What the original does for a seed and settings. */
static void original(u32 seed, const struct RandoSettings *s) {
    gRandomizerGameSeed = seed;
    gOptionsSettings.gameplay.s.keepStructure = s->keepStructure;
    gOptionsSettings.gameplay.s.randomLevelWarp = s->levelWarps;
    gOptionsSettings.gameplay.s.adjustedExits = s->adjustedExits;
    gOptionsSettings.gameplay.s.randomStarDoorCounts = s->starDoors;
    gOptionsSettings.gameplay.s.starDoorRequirement = s->bitsStars;
    init_warp_scramble();
    init_required_stars();
}

static void compare(u32 seed, const struct RandoSettings *s) {
    original(seed, s);
    rando_warps_init(seed, s);
    if (memcmp(gWarpDestinations, original_gWarpDestinations, 37) != 0
        || memcmp(gRequiredStars, original_gRequiredStars, STAR_REQ_MAX) != 0) {
        printf("seed %u with settings %u differs\n", (unsigned) seed, (unsigned) rando_settings_pack(s));
        CHECK(0);
    } else {
        CHECK(1);
    }
}

int main(void) {
    CHECK_EQ((int) STAR_REQ_MAX, (int) ORIGINAL_STAR_REQ_MAX);
    CHECK_EQ(sizeof(gWarpDestinations), sizeof(original_gWarpDestinations));

    for (int preset = 0; preset < RANDO_PRESET_COUNT; preset++) {
        for (u32 seed = 0; seed < 1000; seed++) {
            compare(seed, &gRandoPresets[preset].settings);
        }
    }
    /* every other combination that matters here, with a few seeds each */
    for (u32 id = 0; id < 262144; id++) {
        struct RandoSettings s;
        if (rando_settings_unpack(id, &s) && !s.allObjects && !s.nonstop && !s.spawnDifficulty && !s.starSpawns
            && !s.levelSpawn && !s.greenDemon) {
            for (u32 seed = 99980; seed < 100000; seed++) {
                compare(seed, &s);
            }
        }
    }

    /* every level is behind exactly one entrance, and can be found again */
    rando_warps_init(12345, &gRandoPresets[RANDO_PRESET_DEFAULT].settings);
    int seen[40] = { 0 };
    for (int i = 0; i < 37; i++) {
        seen[gWarpDestinations[i]]++;
        if (gWarpDestinations[i] != 0) {
            CHECK_EQ(rando_entrance_of(gWarpDestinations[i]), i);
        }
    }
    CHECK_EQ(seen[LEVEL_BOB], 1);
    CHECK_EQ(seen[LEVEL_TTM], 1);
    CHECK_EQ(seen[0], 14);
    CHECK_EQ(rando_entrance_of(LEVEL_BOWSER_1), rando_entrance_of(LEVEL_BITDW));
    CHECK_EQ(rando_entrance_of(LEVEL_BOWSER_2), rando_entrance_of(LEVEL_BITFS));
    CHECK_EQ(rando_entrance_of(LEVEL_CASTLE), 0);
    return check_report("warps");
}
