#include "check.h"
#include <PR/ultratypes.h>
#include "original/tinymt.inc.c"
#include "original/colors.inc.c"

#include "rando/rando_colors.h"
#include "seq_ids.h"

#define CHECK_COLOR(got, r, g, b) do { CHECK_EQ((got)[0], r); CHECK_EQ((got)[1], g); CHECK_EQ((got)[2], b); } while (0)

/* The original keeps drawing colors until coins can be told apart. */
static void original_coins(u32 seed, u8 c[3][3]) {
    original_tinymt32_t random;
    original_tinymt32_init(&random, seed + 1);
    get_random_color(c[0], &random);
    do get_random_color(c[1], &random);
    while (RMSE(c[0][0], c[1][0], c[0][1], c[1][1], c[0][2], c[1][2]) < 140.f);
    do get_random_color(c[2], &random);
    while (RMSE(c[0][0], c[2][0], c[0][1], c[2][1], c[0][2], c[2][2]) < 140.f
           || RMSE(c[1][0], c[2][0], c[1][1], c[2][1], c[1][2], c[2][2]) < 140.f);
}

int main(void) {
    for (u32 seed = 0; seed < 3000; seed++) {
        original_tinymt32_t random;
        u8 ours[RANDO_MARIO_COLORS][3], coins[3][3], want[3][3], one[3];

        if (seed != 2401) {
            CHECK_EQ(rando_mario_colors(seed, 1, ours), 4);
            CHECK_EQ(rando_mario_colors(seed, 2, ours), 6);
            original_tinymt32_init(&random, seed);
            for (int i = 0; i < 6; i++) {
                get_random_color(one, &random);
                CHECK_COLOR(ours[i], one[0], one[1], one[2]);
            }
        }
        rando_coin_colors(seed, coins);
        original_coins(seed, want);
        for (int i = 0; i < 3; i++) CHECK_COLOR(coins[i], want[i][0], want[i][1], want[i][2]);

        for (int course = 0; course < 26; course += 5) {
            for (int star = 0; star < 7; star++) {
                static const int multiplier[] = { 0, 8, 1, 0 };
                for (int mode = 1; mode <= 3; mode++) {
                    u32 index = course * multiplier[mode] + (mode == 1 ? star : 0);
                    original_tinymt32_init(&random, index * 0x20000 + seed);
                    get_random_color(one, &random);
                    CHECK_EQ(rando_star_color(seed, mode, course, star), 0xFF000000u | one[0] << 16 | one[1] << 8 | one[2]);
                }
            }
        }
        for (int level = 1; level < 39; level += 3) {
            CHECK_EQ(rando_sky(seed, level), original_random_u16_seeded(seed + level) % 10);
        }
    }

    /* seed 2401 is the randomizer's joke: Luigi's green cap and shirt, nothing else */
    u8 luigi[RANDO_MARIO_COLORS][3];
    CHECK_EQ(rando_mario_colors(2401, 1, luigi), 0);
    CHECK_EQ(rando_star_color(5, 0, 3, 2), 0);

    /* Songs in the order the randomizer lists them. */
    static const u8 songs[19] = { 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0E, 0x0F, 0x11, 0x13, 0x16, 0x18, 0x19, 0x21 };
    for (u32 seed = 0; seed < 500; seed++) {
        CHECK_EQ(rando_area_song(seed, 9, 1), songs[original_random_u16_seeded(seed + 9 * 8 + 1) % 19]);
        /* The randomizer has these under other numbers, and picks by them. */
        CHECK_EQ(rando_other_song(seed, SEQ_EVENT_BOSS), songs[original_random_u16_seeded(seed - 0x1D) % 19]);
        CHECK_EQ(rando_other_song(seed, SEQ_EVENT_POWERUP), songs[original_random_u16_seeded(seed - 0x19) % 19]);
        CHECK_EQ(rando_other_song(seed, SEQ_EVENT_METAL_CAP), songs[original_random_u16_seeded(seed - 0x1A) % 19]);
        CHECK_EQ(rando_other_song(seed, SEQ_LEVEL_SLIDE), songs[original_random_u16_seeded(seed - 0x15) % 19]);
        CHECK_EQ(rando_other_song(seed, SEQ_LEVEL_INSIDE_CASTLE), songs[original_random_u16_seeded(seed - 0x10) % 19]);
        /* The marker for a song's other version is part of the pick, and is kept. */
        CHECK_EQ(rando_other_song(seed, SEQ_EVENT_POWERUP | SEQ_VARIATION),
                 SEQ_VARIATION | songs[original_random_u16_seeded(seed - (0x19 | SEQ_VARIATION)) % 19]);
        /* Songs it never changes. */
        CHECK_EQ(rando_other_song(seed, SEQ_EVENT_CUTSCENE_CREDITS), SEQ_EVENT_CUTSCENE_CREDITS);
    }

    /* The launcher picks the same colors by itself: LauncherTests.cs has the same number. */
    u32 hash = 0x811C9DC5;
    for (u32 seed = 0; seed < 100000; seed++) {
        u8 all[9][3] = { { 0 } };
        rando_mario_colors(seed, 2, all);
        rando_coin_colors(seed, all + 6);
        for (int i = 0; i < 27; i++) hash = (hash ^ all[i / 3][i % 3]) * 0x01000193;
    }
    CHECK_EQ(hash, 0x2D4FD64Du);
    return check_report("colors");
}
