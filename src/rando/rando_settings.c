#include "rando_settings.h"

#include <stdio.h>

/* Same order and values as gPresets in the randomizer v1.1.2 */
const struct RandoPreset gRandoPresets[RANDO_PRESET_COUNT] = {
    { "Default",      { 0, 1, 0, 1, 0, 1, 1, 1, 1,  7, 0 }, { 0, 0, 0, 0, 0 } },
    { "Default Plus", { 0, 1, 0, 1, 0, 1, 1, 1, 1,  7, 0 }, { 1, 1, 1, 1, 1 } },
    { "Extreme",      { 1, 1, 1, 1, 0, 2, 1, 1, 1, 10, 0 }, { 2, 1, 1, 1, 2 } },
    { "Easy",         { 0, 1, 0, 1, 1, 0, 0, 2, 0,  5, 0 }, { 0, 0, 1, 0, 0 } },
    { "New Game",     { 1, 1, 1, 1, 1, 1, 0, 1, 0,  8, 0 }, { 1, 1, 0, 1, 3 } },
    { "Calm",         { 1, 0, 0, 0, 0, 1, 0, 0, 0,  7, 0 }, { 0, 0, 0, 0, 0 } },
    { "Sprint",       { 0, 1, 0, 1, 2, 1, 1, 2, 1,  3, 0 }, { 1, 0, 1, 0, 1 } },
};

const u8 gRandoFinalDoorStars[13] = { 0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 119 };

/* Shifts, not a bitfield: the ROM's bitfields run high to low, a PC's low to high. */
u32 rando_settings_pack(const struct RandoSettings *s) {
    return (u32) s->keepStructure << 17
         | (u32) s->levelWarps << 16
         | (u32) s->adjustedExits << 14
         | (u32) s->allObjects << 13
         | (u32) s->nonstop << 11
         | (u32) s->spawnDifficulty << 9
         | (u32) s->starSpawns << 8
         | (u32) s->starDoors << 6
         | (u32) s->levelSpawn << 5
         | (u32) s->bitsStars << 1
         | (u32) s->greenDemon;
}

bool rando_settings_unpack(u32 id, struct RandoSettings *out) {
    if (id >> 18) {
        return false;
    }
    const struct RandoSettings s = {
        .keepStructure = id >> 17 & 1,
        .levelWarps = id >> 16 & 1,
        .adjustedExits = id >> 14 & 3,
        .allObjects = id >> 13 & 1,
        .nonstop = id >> 11 & 3,
        .spawnDifficulty = id >> 9 & 3,
        .starSpawns = id >> 8 & 1,
        .starDoors = id >> 6 & 3,
        .levelSpawn = id >> 5 & 1,
        .bitsStars = id >> 1 & 15,
        .greenDemon = id & 1,
    };
    if (s.adjustedExits > 1 || (s.adjustedExits && !s.levelWarps) || s.nonstop > 2
        || s.spawnDifficulty > 2 || s.starDoors > 2 || s.bitsStars > 12) {
        return false;
    }
    *out = s;
    return true;
}

void rando_code_format(char out[32], u32 seed, u32 settings, u32 extras) {
    snprintf(out, 32, "SMR%d-%05u-%u-%u", RANDO_LAYOUT, (unsigned) seed, (unsigned) settings, (unsigned) extras);
}

/* Reads digits at *p and moves past them. Huge numbers stop growing so they can't wrap around. */
static bool read_number(const char **p, u32 *out) {
    u32 value = 0;
    if (**p < '0' || **p > '9') {
        return false;
    }
    for (; **p >= '0' && **p <= '9'; (*p)++) {
        if (value < 100000000) {
            value = value * 10 + (**p - '0');
        }
    }
    *out = value;
    return true;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

enum RandoCodeResult rando_code_parse(const char *in, u32 *seed, u32 *settings, u32 *extras) {
    u32 version, values[3];
    struct RandoSettings unused;

    while (is_space(*in)) {
        in++;
    }
    for (const char *prefix = "SMR"; *prefix; prefix++, in++) {
        if (*in != *prefix && *in != *prefix + ('a' - 'A')) {
            return RANDO_CODE_BAD_FORMAT;
        }
    }
    if (!read_number(&in, &version)) {
        return RANDO_CODE_BAD_FORMAT;
    }
    if (version != RANDO_LAYOUT) {
        return RANDO_CODE_WRONG_VERSION;
    }
    for (int i = 0; i < 3; i++) {
        if (*in++ != '-' || !read_number(&in, &values[i])) {
            return RANDO_CODE_BAD_FORMAT;
        }
    }
    while (is_space(*in)) {
        in++;
    }
    if (*in) {
        return RANDO_CODE_BAD_FORMAT;
    }
    if (values[0] > RANDO_SEED_MAX || !rando_settings_unpack(values[1], &unused)
        || values[2] > RANDO_EXTRAS_MAX) {
        return RANDO_CODE_BAD_VALUE;
    }
    *seed = values[0];
    *settings = values[1];
    *extras = values[2];
    return RANDO_CODE_OK;
}
