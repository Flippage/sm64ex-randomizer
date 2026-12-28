#include "rando_colors.h"
#include "rando_rng.h"
#include "seq_ids.h"

#define SKIES 10
/* Coins closer than this are hard to tell apart. */
#define COINS_APART 140

static f32 rgb_from_hue(f32 low, f32 high, f32 hue) {
    if (hue < 0.0f) hue += 1.0f;
    if (hue > 1.0f) hue -= 1.0f;
    if (hue < 1 / 6.0f) return low + (high - low) * 6 * hue;
    if (hue < 1 / 2.0f) return high;
    if (hue < 2 / 3.0f) return low + (high - low) * (2 / 3.0f - hue) * 6;
    return low;
}

/* A full, bright color: any hue, and more often half light than nearly black or white. */
static void random_color(u8 color[3], tinymt32_t *random) {
    u32 r = tinymt32_generate_u32(random);
    f32 hue = (r & 0xFF) / 255.0f;
    f32 light = (((r >> 8) & 0x7F) + ((r >> 16) & 0x7F)) / 255.0f;
    f32 high = light < 0.5f ? light * 2 : light + 1.0f - light;
    f32 low = 2 * light - high;
    color[0] = rgb_from_hue(low, high, hue + 1 / 3.0f) * 255;
    color[1] = rgb_from_hue(low, high, hue) * 255;
    color[2] = rgb_from_hue(low, high, hue - 1 / 3.0f) * 255;
}

s32 rando_mario_colors(u32 seed, u32 mode, u8 colors[RANDO_MARIO_COLORS][3]) {
    tinymt32_t random;
    s32 i, count = mode == 0 || seed == RANDO_LUIGI_SEED ? 0 : mode == 1 ? 4 : RANDO_MARIO_COLORS;
    tinymt32_init(&random, seed);
    for (i = 0; i < count; i++) random_color(colors[i], &random);
    return count;
}

static s32 too_close(const u8 a[3], const u8 b[3]) {
    s32 r = a[0] - b[0], g = a[1] - b[1], blue = a[2] - b[2];
    return r * r + g * g + blue * blue < COINS_APART * COINS_APART;
}

void rando_coin_colors(u32 seed, u8 colors[3][3]) {
    tinymt32_t random;
    tinymt32_init(&random, seed + 1);
    random_color(colors[0], &random);
    do random_color(colors[1], &random);
    while (too_close(colors[1], colors[0]));
    do random_color(colors[2], &random);
    while (too_close(colors[2], colors[0]) || too_close(colors[2], colors[1]));
}

u32 rando_star_color(u32 seed, u32 mode, u32 course, u32 star) {
    tinymt32_t random;
    u8 color[3];
    u32 index = mode == 1 ? course * 8 + star : mode == 2 ? course : 0;
    if (mode == 0) return 0;
    tinymt32_init(&random, index * 0x20000 + seed);
    random_color(color, &random);
    return 0xFF000000u | color[0] << 16 | color[1] << 8 | color[2];
}

u32 rando_sky(u32 seed, u32 level) {
    return random_u16_seeded(seed + level) % SKIES;
}

/* Every song that can be picked, with the number that SM64 Randomizer gives it. */
static const struct { u8 song, original; } sSongs[] = {
    { SEQ_MENU_TITLE_SCREEN, 0x0E },   { SEQ_LEVEL_GRASS, 0x0F },         { SEQ_LEVEL_INSIDE_CASTLE, 0x10 },
    { SEQ_LEVEL_WATER, 0x11 },         { SEQ_LEVEL_HOT, 0x12 },           { SEQ_LEVEL_BOSS_KOOPA, 0x13 },
    { SEQ_LEVEL_SNOW, 0x14 },          { SEQ_LEVEL_SLIDE, 0x15 },         { SEQ_LEVEL_SPOOKY, 0x16 },
    { SEQ_EVENT_PIRANHA_PLANT, 0x17 }, { SEQ_LEVEL_UNDERGROUND, 0x18 },   { SEQ_EVENT_POWERUP, 0x19 },
    { SEQ_EVENT_METAL_CAP, 0x1A },     { SEQ_LEVEL_KOOPA_ROAD, 0x1B },    { SEQ_EVENT_MERRY_GO_ROUND, 0x0D },
    { SEQ_EVENT_BOSS, 0x1D },          { SEQ_EVENT_ENDLESS_STAIRS, 0x0C }, { SEQ_LEVEL_BOSS_KOOPA_FINAL, 0x1E },
    { SEQ_MENU_FILE_SELECT, 0x1F },
};
#define SONGS (sizeof(sSongs) / sizeof(sSongs[0]))

u32 rando_area_song(u32 seed, u32 level, u32 area) {
    return sSongs[random_u16_seeded(seed + level * 8 + area) % SONGS].song;
}

u32 rando_other_song(u32 seed, u32 song) {
    u32 i, variation = song & SEQ_VARIATION;
    for (i = 0; i < SONGS; i++) {
        if (sSongs[i].song == (song & ~SEQ_VARIATION)) {
            return variation | sSongs[random_u16_seeded(seed - (sSongs[i].original | variation)) % SONGS].song;
        }
    }
    return song;
}
