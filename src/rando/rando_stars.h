#ifndef RANDO_STARS_H
#define RANDO_STARS_H

#include <stdbool.h>
#include <stddef.h>
#include "types.h"

/* The game's own save file, with the stars of all four slots. It's only ever replaced as a whole, and a file
   that can't be read is never taken for an empty one. The file before it is kept as a backup. */

#define RANDO_STARS_SIZE 512

enum RandoStarsFile { RANDO_STARS_MISSING, RANDO_STARS_READY, RANDO_STARS_UNREADABLE };

/* Path as UTF-8, ending in .bin */
void rando_stars_set_file(const char *path);
/* Falls back to the backup when the file is missing or cut short. out only changes when it's READY. */
enum RandoStarsFile rando_stars_load(u8 out[RANDO_STARS_SIZE]);
bool rando_stars_read_backup(u8 out[RANDO_STARS_SIZE]);
/* Changes a part of the file. Returns false when nothing was changed. */
bool rando_stars_write(size_t at, const void *data, size_t size);
/* What's in the file now is fine, so from here on it becomes the backup when it's replaced. */
void rando_stars_are_good(void);
/* Copies the file to .old, for damage that can't be repaired. */
void rando_stars_put_aside(void);

#endif
