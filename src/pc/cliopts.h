#ifndef _CLIOPTS_H
#define _CLIOPTS_H

#include "platform.h"

struct PCCLIOptions  {
    unsigned int Slot; // save file to play, 1 to 4
    unsigned int NewRun;
    unsigned int ContinueRun;
    unsigned int FullScreen; // 1 on, 2 off, 0 as it was
    unsigned int FreeCamera; // the same
    unsigned int PoolSize;
    unsigned int FpsLog;
    bool DrawFar;
    bool TextureFix;
    char ConfigFile[SYS_MAX_PATH];
    char SavePath[SYS_MAX_PATH];
    char GameDir[SYS_MAX_PATH];
    char NewCode[SYS_MAX_PATH]; // share code after --new
    char Looks[SYS_MAX_PATH];
    char Character[SYS_MAX_PATH]; // a model, or nothing for Mario
    bool HasPlayAs;
    char PlayAs[SYS_MAX_PATH]; // its name, to remember in the run
    char CharacterColors[SYS_MAX_PATH];
    char DumpFile[SYS_MAX_PATH]; // rando/rando_dump.h
    char DumpSeeds[SYS_MAX_PATH];
    bool DumpCollected;
    char DumpLevels[SYS_MAX_PATH];
};

extern struct PCCLIOptions gCLIOpts;

void parse_cli_opts(int argc, char* argv[]);

#endif // _CLIOPTS_H
