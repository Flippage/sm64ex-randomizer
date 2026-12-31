#include "cliopts.h"
#include "configfile.h"
#include "cheats.h"
#include "pc_main.h"
#include "platform.h"
#include "macros.h"
#include "rando/rando_launch.h"

#include <strings.h>
#include <stdlib.h>
#define __NO_MINGW_LFS //Mysterious error in MinGW.org stdio.h
#include <stdio.h>
#include <string.h>

struct PCCLIOptions gCLIOpts;

static void print_help(void) {
    printf("Super Mario 64 PC Port\n");
    printf("%-20s\tEnables the cheat menu.\n", "--cheats");
    printf("%-20s\tContinues the run in the save file.\n", "--continue");
    printf("%-20s\tStarts a new run from a share code, erasing the save file.\n", "--new CODE");
    printf("%-20s\tSets Mario colors, music, skies, coins and star colors, such as 1,1,1,1,1.\n", "--looks M,U,S,C,T");
    printf("%-20s\tPlays as a character instead of Mario.\n", "--character FILE");
    printf("%-20s\tDraws everything in the level, however far away.\n", "--draw-far");
    printf("%-20s\tFixes a few textures that are wrong in the original game.\n", "--texture-fix");
    printf("%-20s\tTurns the camera with the right stick or the C buttons.\n", "--free-camera");
    printf("%-20s\tUses the camera of the original game.\n", "--original-camera");
    printf("%-20s\tPrints drawn frames and game steps every second.\n", "--fps-log");
    printf("%-20s\tSaves the configuration file as CONFIGNAME.\n", "--configfile CONFIGNAME");
    printf("%-20s\tSets additional data directory name (only 'res' is used by default).\n", "--gamedir DIRNAME");
    printf("%-20s\tOverrides the default save/config path ('!' expands to executable path).\n", "--savepath SAVEPATH");
    printf("%-20s\tStarts the game in full screen mode.\n", "--fullscreen");
    printf("%-20s\tPlays save file N, 1 to 4 (1 is used by default).\n", "--slot N");
    printf("%-20s\tStarts the game in windowed mode.\n", "--windowed");
}

static inline int arg_string(const char *name, const char *value, char *target) {
    const unsigned int arglen = strlen(value);
    if (arglen >= SYS_MAX_PATH) {
        fprintf(stderr, "Supplied value for `%s` is too long.\n", name);
        return 0;
    }
    strncpy(target, value, arglen);
    target[arglen] = '\0';
    return 1;
}

static inline int arg_uint(UNUSED const char *name, const char *value, unsigned int *target) {
    const unsigned long int v = strtoul(value, NULL, 0);
    *target = v;
    return 1;
}

void parse_cli_opts(int argc, char* argv[]) {
    // Initialize options with false values.
    memset(&gCLIOpts, 0, sizeof(gCLIOpts));
    gCLIOpts.Slot = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--slot") == 0) { // Save file to play
            const char *slot = (i + 1) < argc ? argv[++i] : "";
            if (slot[0] < '1' || slot[0] > '4' || slot[1] != '\0') {
                rando_refuse("There's no save slot \"%s\". Slots go from 1 to 4.", slot);
            }
            gCLIOpts.Slot = slot[0] - '0';
        }

        else if (strcmp(argv[i], "--new") == 0) { // Start a run from a share code
            gCLIOpts.NewRun = 1;
            arg_string("--new", (i + 1) < argc ? argv[++i] : "", gCLIOpts.NewCode);
        }

        else if (strcmp(argv[i], "--continue") == 0) // Continue the slot's run
            gCLIOpts.ContinueRun = 1;

        else if (strcmp(argv[i], "--looks") == 0 && (i + 1) < argc) // Colors, music and skies
            arg_string("--looks", argv[++i], gCLIOpts.Looks);

        else if (strcmp(argv[i], "--character") == 0 && (i + 1) < argc)
            arg_string("--character", argv[++i], gCLIOpts.Character);

        else if (strcmp(argv[i], "--play-as") == 0 && (i + 1) < argc)
            gCLIOpts.HasPlayAs = arg_string("--play-as", argv[++i], gCLIOpts.PlayAs);

        else if (strcmp(argv[i], "--character-colors") == 0 && (i + 1) < argc)
            arg_string("--character-colors", argv[++i], gCLIOpts.CharacterColors);

        else if (strcmp(argv[i], "--fullscreen") == 0) // Open game in fullscreen
            gCLIOpts.FullScreen = 1;

        else if (strcmp(argv[i], "--draw-far") == 0)
            gCLIOpts.DrawFar = true;

        else if (strcmp(argv[i], "--texture-fix") == 0)
            gCLIOpts.TextureFix = true;

        else if (strcmp(argv[i], "--free-camera") == 0)
            gCLIOpts.FreeCamera = 1;

        else if (strcmp(argv[i], "--original-camera") == 0)
            gCLIOpts.FreeCamera = 2;

        else if (strcmp(argv[i], "--windowed") == 0) // Open game in windowed mode
            gCLIOpts.FullScreen = 2;

        else if (strcmp(argv[i], "--cheats") == 0) // Enable cheats menu
            Cheats.EnableCheats = true;

        else if (strcmp(argv[i], "--fps-log") == 0) // Print frame rate every second
            gCLIOpts.FpsLog = 1;

        else if (strcmp(argv[i], "--poolsize") == 0) // Main pool size
            arg_uint("--poolsize", argv[++i], &gCLIOpts.PoolSize);

        else if (strcmp(argv[i], "--configfile") == 0 && (i + 1) < argc)
            arg_string("--configfile", argv[++i], gCLIOpts.ConfigFile);

        else if (strcmp(argv[i], "--gamedir") == 0 && (i + 1) < argc)
            arg_string("--gamedir", argv[++i], gCLIOpts.GameDir);

        else if (strcmp(argv[i], "--savepath") == 0 && (i + 1) < argc)
            arg_string("--savepath", argv[++i], gCLIOpts.SavePath);

        else if (strcmp(argv[i], "--dump-layout") == 0 && (i + 1) < argc) // For tests
            arg_string("--dump-layout", argv[++i], gCLIOpts.DumpFile);

        else if (strcmp(argv[i], "--seed-range") == 0 && (i + 1) < argc)
            arg_string("--seed-range", argv[++i], gCLIOpts.DumpSeeds);

        else if (strcmp(argv[i], "--all-collected") == 0)
            gCLIOpts.DumpCollected = true;

        else if (strcmp(argv[i], "--levels") == 0 && (i + 1) < argc)
            arg_string("--levels", argv[++i], gCLIOpts.DumpLevels);

        // Print help
        else if (strcmp(argv[i], "--help") == 0) {
            print_help();
            game_exit();
        }
    }
}
