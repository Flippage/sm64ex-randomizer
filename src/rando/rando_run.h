#ifndef RANDO_RUN_H
#define RANDO_RUN_H

#include <stddef.h>
#include "rando_settings.h"

/* One save slot's run, kept in slotN.run in the save folder. */
struct RandoRun {
    u8 slot; /* 1 to 4 */
    u32 seed;
    struct RandoSettings settings;
    struct RandoLooks looks;
    u32 extras;
};

extern struct RandoRun gRandoRun;

enum RandoRunFile { RANDO_RUN_MISSING, RANDO_RUN_READY, RANDO_RUN_UNREADABLE };

/* Paths are UTF-8. */
void rando_run_set_folder(const char *folder);
/* Unreadable also covers files from a newer version, which are left as they are. */
enum RandoRunFile rando_run_check(int slot);
/* Makes this the current run and replaces the slot's file. */
bool rando_run_start(const struct RandoRun *run);
/* Makes the slot's file the current run. When it returns false nothing has changed. */
bool rando_run_continue(int slot);
/* Counts one more visit to a level, saves it, and returns the count: 1 for the first. */
u32 rando_run_count_visit(u32 level);
u32 rando_run_visits(u32 level);
bool rando_looks_parse(const char *text, struct RandoLooks *out);

/* The file is either fully replaced or not touched, even if the PC stops halfway. */
bool rando_write_atomic(const char *path, const void *data, size_t size);

#endif
