#ifndef RANDO_PROGRESS_H
#define RANDO_PROGRESS_H

#include <stdbool.h>
#include "types.h"

/* What the current run has collected, kept in slotN.progress in the save folder.
   A record is one coin or star secret: who gave it, and which of that giver's coins it was. */

#define RANDO_RECORD_SECRET 2 /* in flags */

/* Replaces what's in memory with the slot's file, if it belongs to the current run's seed.
   Returns false when another program keeps the file busy. Then nothing may be saved, or what's in it is lost. */
bool rando_progress_load(int slot);
/* Saves to the current run's slot if anything was added since the last time.
   The writing happens beside the game, so a slow disk doesn't hold it up. Call this on every step. */
void rando_progress_flush(void);
/* Saves what isn't saved yet and waits for it, for when the game closes. Returns whether it worked. */
bool rando_progress_finish(void);
/* Forgets everything in a slot. Returns false when its files couldn't be removed. */
bool rando_progress_clear(int slot);

bool rando_record_has(u64 source, u8 slot);
/* Returns false when it was already there. */
bool rando_record_add(u64 source, u8 slot, u8 course, u8 value, u8 flags);

/* What the collected coins in a course are worth. */
s32 rando_coin_total(s32 course);
s32 rando_red_coin_count(s32 course);
/* How many of a course's star secrets are collected in one of its areas, which is their slot. */
s32 rando_secret_count(s32 course, s32 area);

#endif
