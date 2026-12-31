#ifndef RANDO_CHARACTER_H
#define RANDO_CHARACTER_H

#include <stdbool.h>
#include <PR/ultratypes.h>
#include "types.h"

/* Tags for G_NOOP, with a bone's number in the last byte. See gfx_bone in gfx_pc.c. */
#define RANDO_BONES 16
#define RANDO_BONE_KEEP 0x424F4E00
#define RANDO_BONE_USE 0x424F4F00

/* Reads a character's model (a DynOS actor, *_geo.bin) to use in place of Mario's. False if it can't be used. */
bool rando_character_load(const char *path, const char *colors, char problem[200]);

/* The model to use as Mario's: the character's if there is one. */
const GeoLayout *rando_character_geo(const GeoLayout *mario);

/* A character's textures are ready to draw, unlike the game's. */
bool rando_character_texture(const void *address, int *width, int *height);

/* Whether Mario is someone else. */
bool rando_character_on(void);

/* What to draw in place of one of the character's display lists, and where, while he's metal or can be seen through. */
void *rando_character_list(void *list, s16 *layer);

#endif
