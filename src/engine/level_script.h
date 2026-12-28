#ifndef LEVEL_SCRIPT_H
#define LEVEL_SCRIPT_H

#include <PR/ultratypes.h>

struct LevelCommand;

extern u8 level_script_entry[];

/* Runs the script until it waits for the next frame, without drawing. */
struct LevelCommand *level_script_step(struct LevelCommand *cmd);
struct LevelCommand *level_script_execute(struct LevelCommand *cmd);

#endif // LEVEL_SCRIPT_H
