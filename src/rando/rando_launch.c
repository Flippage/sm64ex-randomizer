#define _CRT_RAND_S
#include <stdlib.h>

#include "rando_launch.h"
#include "rando_place.h"
#include "rando_progress.h"
#include "rando_run.h"
#include "rando_warps.h"

#include "game/save_file.h"
#include "pc/cliopts.h"
#include "rando_looks.h"

#include <stdarg.h>
#include <stdio.h>
#include <windows.h>

static struct RandoRun sNewRun;
static bool sIsNew;
static bool sKeepOldStars; /* nobody asked for a new run, so don't erase a save to make one */

void rando_refuse(const char *fmt, ...) {
    char text[1000];
    wchar_t wide[1000];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    fprintf(stderr, "%s\n", text);
    if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, 1000)) {
        wcscpy(wide, L"The game can't start with these options.");
    }
    MessageBoxW(NULL, wide, L"SM64 Randomizer", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    exit(2);
}

static u32 any_number(void) {
    unsigned int value = 0;
    rand_s(&value);
    return value;
}

static void read_code(const char *code) {
    u32 settings;
    switch (rando_code_parse(code, &sNewRun.seed, &settings, &sNewRun.extras)) {
        case RANDO_CODE_OK:
            rando_settings_unpack(settings, &sNewRun.settings);
            return;
        case RANDO_CODE_WRONG_VERSION:
            rando_refuse("This share code is from another version of the game:\n%s\n\n"
                         "You and your friend need the same version.", code);
        default:
            rando_refuse("This isn't a share code the game can use:\n%s\n\n"
                         "A share code looks like SMR2-12345-74606-3.", code);
    }
}

void rando_launch_prepare(const char *saveFolder) {
    int slot = gCLIOpts.Slot;
    rando_run_set_folder(saveFolder);

    if (gCLIOpts.NewRun && gCLIOpts.ContinueRun) {
        rando_refuse("The game was asked to both start a new run and continue one.");
    }
    if (!gCLIOpts.NewRun) {
        switch (rando_run_check(slot)) {
            case RANDO_RUN_READY:
                if (!rando_run_continue(slot)) {
                    rando_refuse("The run in slot %d couldn't be read.", slot);
                }
                break;
            case RANDO_RUN_UNREADABLE:
                rando_refuse("The run in slot %d is damaged, or from a newer version of the game.\n\n"
                             "Nothing was changed. The file is slot%d.run in\n%s", slot, slot, saveFolder);
            case RANDO_RUN_MISSING:
                if (gCLIOpts.ContinueRun) {
                    rando_refuse("There's no run in slot %d to continue.", slot);
                }
                sIsNew = sKeepOldStars = true;
                sNewRun.seed = any_number() % (RANDO_SEED_MAX + 1);
                sNewRun.settings = gRandoPresets[RANDO_PRESET_DEFAULT].settings;
                sNewRun.looks = gRandoPresets[RANDO_PRESET_DEFAULT].looks;
                sNewRun.extras = RANDO_EXTRAS_MAX;
                break;
        }
    } else {
        sIsNew = true;
        read_code(gCLIOpts.NewCode);
    }
    sNewRun.slot = slot;
    if (gCLIOpts.Looks[0] != '\0'
        && !rando_looks_parse(gCLIOpts.Looks, sIsNew ? &sNewRun.looks : &gRandoRun.looks)) {
        rando_refuse("These looks can't be used: %s", gCLIOpts.Looks);
    }
}

static void start_new_run(void) {
    if (sKeepOldStars && save_file_exists(sNewRun.slot - 1)) {
        rando_refuse("Slot %d has stars saved from before it had a randomizer run.\n\n"
                     "To erase them and start a run, add a share code:\n"
                     "--slot %d --new SMR2-12345-74606-3", sNewRun.slot, sNewRun.slot);
    }
    /* Stars first: if the PC stops in between, the old run is empty instead of the new one half done. */
    save_file_erase(sNewRun.slot - 1);
    if (save_file_is_unsaved()) {
        rando_refuse("The stars in slot %d couldn't be cleared. Close anything that uses the save folder and try again.",
                     sNewRun.slot);
    }
    if (!rando_progress_clear(sNewRun.slot)) {
        rando_refuse("The old run in slot %d couldn't be cleared. Close anything that uses the save folder and try again.",
                     sNewRun.slot);
    }
    if (!rando_run_start(&sNewRun)) {
        rando_refuse("The run couldn't be saved. Check that the save folder can be written to.");
    }
}

void rando_launch_begin(void) {
    if (sIsNew) {
        start_new_run();
    }
    if (rando_keep() && !rando_progress_load(gRandoRun.slot)) {
        rando_refuse("The file with the coins you collected in slot %d can't be read, so the game stopped before changing "
                     "it. Another program may be using it. Try again in a moment.", gRandoRun.slot);
    }
    rando_warps_init(gRandoRun.seed, &gRandoRun.settings);
    rando_looks_apply();
    rando_loose_init(any_number());
}

static bool save_the_rest(void) {
    bool saved = rando_progress_finish();
    save_file_retry(TRUE);
    return saved && !save_file_is_unsaved();
}

void rando_save_before_closing(void) {
    /* Opened doors and the drained moat otherwise wait for the next star. Saves only if something changed. */
    save_file_do_save(gRandoRun.slot - 1);
    do {
        /* Virus scanners and backup programs are done with a file in a moment. */
        for (int i = 0; i < 10; i++) {
            if (save_the_rest()) return;
            Sleep(100);
        }
    } while (MessageBoxW(NULL, L"The last things you collected can't be saved, because another program is using the save files, "
                               L"or the disk is full.\n\nChoose Retry to try again. If you cancel, they are lost.",
                         L"SM64 Randomizer", MB_RETRYCANCEL | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) == IDRETRY);
}
