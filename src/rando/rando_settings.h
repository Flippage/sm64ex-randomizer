#ifndef RANDO_SETTINGS_H
#define RANDO_SETTINGS_H

#include <stdbool.h>
#include <PR/ultratypes.h>

#define RANDO_SEED_MAX 99999

/* What the seed is played with. Everyone sharing a code must have the same values. */
struct RandoSettings {
    u8 keepStructure;   /* 1: castle key doors stay locked and levels stay on their floor */
    u8 levelWarps;      /* 1: entrances are shuffled */
    u8 adjustedExits;   /* 1: leaving a level returns to the entrance used */
    u8 allObjects;      /* 1: objects are moved, not only stars */
    u8 nonstop;         /* 0 off, 1 stay in the level, 2 no star dance either */
    u8 spawnDifficulty; /* 0 easy, 1 normal, 2 hard */
    u8 starSpawns;      /* 1: released stars move too */
    u8 starDoors;       /* 0 original, 1 random, 2 none need stars */
    u8 levelSpawn;      /* 1: random starting spot in a level */
    u8 bitsStars;       /* index into gRandoFinalDoorStars */
    u8 greenDemon;      /* 1: a green mushroom chases Mario */
};

/* How it looks and sounds. Never affects where anything is. */
struct RandoLooks {
    u8 mario; /* 0 original, 1 clothes random, 2 skin and hair too */
    u8 music; /* 0 original, 1 random, 2 off */
    u8 sky;
    u8 coins;
    u8 stars; /* 0 original, 1 per star, 2 per level, 3 one color */
};

enum {
    RANDO_EXTRA_MOVESET = 1,
    RANDO_EXTRA_KEEP = 2,
    RANDO_EXTRA_AIRBORNE_COINS = 4,
    RANDO_EXTRA_SKIP_STAR_SPAWN = 8,
    RANDO_EXTRA_SKIP_CANNON = 16,
    RANDO_EXTRA_SKIP_POPUPS = 32,
    RANDO_EXTRA_SHELL_BLOCKS = 64,
    RANDO_EXTRAS_MAX = 127 /* all of them */
};

enum RandoCodeResult {
    RANDO_CODE_OK,
    RANDO_CODE_BAD_FORMAT,
    RANDO_CODE_WRONG_VERSION,
    RANDO_CODE_BAD_VALUE
};

enum RandoPresetId {
    RANDO_PRESET_DEFAULT,
    RANDO_PRESET_DEFAULT_PLUS,
    RANDO_PRESET_EXTREME,
    RANDO_PRESET_EASY,
    RANDO_PRESET_NEW_GAME,
    RANDO_PRESET_CALM,
    RANDO_PRESET_SPRINT,
    RANDO_PRESET_COUNT
};

struct RandoPreset {
    const char *name;
    struct RandoSettings settings;
    struct RandoLooks looks;
};

extern const struct RandoPreset gRandoPresets[RANDO_PRESET_COUNT];
extern const u8 gRandoFinalDoorStars[13];

/* The randomizer's own "Settings ID", so the number matches the one the ROM shows. */
u32 rando_settings_pack(const struct RandoSettings *s);
/* False, leaving out untouched, when id is not a combination the game supports. */
bool rando_settings_unpack(u32 id, struct RandoSettings *out);

/* How places follow from a seed. Goes up when they change, so that old runs and codes can be told apart. */
#define RANDO_LAYOUT 2

/* Share codes: SMR<layout>-<seed>-<settings>-<extras> */
void rando_code_format(char out[32], u32 seed, u32 settings, u32 extras);
/* Outputs are only written when the result is RANDO_CODE_OK. */
enum RandoCodeResult rando_code_parse(const char *in, u32 *seed, u32 *settings, u32 *extras);

#endif
