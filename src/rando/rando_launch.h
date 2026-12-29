#ifndef RANDO_LAUNCH_H
#define RANDO_LAUNCH_H

/* Shows a message box and ends the game with exit code 2. */
/* Hands a message to the launcher, which shows it in its window. False if there's no launcher to show it. */
bool rando_tell(const char *text);
void rando_refuse(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

/* Works out which run to play from the launch arguments, before the window opens. */
void rando_launch_prepare(const char *saveFolder);

/* Saves whatever isn't saved yet. If another program keeps the files busy, it asks what to do. */
void rando_save_before_closing(void);

/* Clears the slot and writes its run file when the run is new. Needs the saves loaded. */
void rando_launch_begin(void);

#endif
