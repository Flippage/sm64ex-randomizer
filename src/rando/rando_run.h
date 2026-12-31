#ifndef RANDO_RUN_H
#define RANDO_RUN_H

#include <stddef.h>
#include "rando_settings.h"

/* One save slot's run, kept in slotN.run in the save folder. */
struct RandoRun {
    u8 layout; /* RANDO_LAYOUT, or 1 for a run from before the places matched 1.1.2 */
    u8 slot; /* 1 to 4 */
    u32 seed;
    struct RandoSettings settings;
    struct RandoLooks looks;
    u32 extras;
    bool beaten; /* the last Bowser, at least once */
    char character[200]; /* who the launcher plays it as, or nothing for Mario */
};

extern struct RandoRun gRandoRun;

/* Whether what Mario collects stays collected. */
static inline bool rando_keep(void) {
    return (gRandoRun.extras & RANDO_EXTRA_KEEP) != 0;
}

enum RandoRunFile { RANDO_RUN_MISSING, RANDO_RUN_READY, RANDO_RUN_UNREADABLE };

/* Paths are UTF-8. */
void rando_run_set_folder(const char *folder);
/* Unreadable also covers files from a newer version, which are left as they are. */
enum RandoRunFile rando_run_check(int slot);
/* Makes this the current run and replaces the slot's file. */
bool rando_run_start(const struct RandoRun *run);
/* Makes the slot's file the current run. When it returns false nothing has changed. */
bool rando_run_continue(int slot);
/* Remembers that the last Bowser is beaten. Saved by the next flush. */
void rando_run_beat(void);
/* Remembers who it's played as. For the current run, that is saved by the next flush. */
void rando_run_play_as(struct RandoRun *run, const char *name);
/* Called on every step of the game. Repeats a save that failed until it works. */
void rando_run_flush(void);
/* Saves what's left. Returns false if it couldn't. */
bool rando_run_finish(void);
bool rando_looks_parse(const char *text, struct RandoLooks *out);

#define RANDO_PATH_LENGTH 1100
/* A slot's file, such as slot1.run, as UTF-8. */
void rando_slot_path(int slot, const char *ending, char out[RANDO_PATH_LENGTH]);
/* For Windows, which wants UTF-16. Returns false for text that isn't UTF-8 or is too long. */
bool rando_wide_path(const char *path, wchar_t out[RANDO_PATH_LENGTH]);
/* The file is either fully replaced or not touched, even if the PC stops halfway. */
bool rando_write_atomic(const char *path, const void *data, size_t size);

#endif
