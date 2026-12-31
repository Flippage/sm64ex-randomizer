#define _CRT_RAND_S
#include <stdlib.h>

#include "rando_launch.h"
#include "rando_character.h"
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

/* The launcher keeps this file for as long as it's open: the game writes in it, and the launcher can answer there. */
static HANDLE open_told(void) {
    wchar_t path[1000];
    DWORD length = GetEnvironmentVariableW(L"RANDO_TELL", path, 1000);
    if (length == 0 || length >= 1000) return INVALID_HANDLE_VALUE;
    return CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING, 0, NULL);
}

static bool tell(const char *kind, const char *text) {
    char all[2100];
    DWORD done = 0, length = snprintf(all, sizeof(all), "%s\n%s", kind, text);
    if (length >= sizeof(all)) length = sizeof(all) - 1;
    HANDLE file = open_told();
    if (file == INVALID_HANDLE_VALUE) return false;
    bool ok = WriteFile(file, all, length, &done, NULL) && done == length;
    CloseHandle(file);
    return ok;
}

bool rando_tell(const char *text) {
    return tell("stop", text);
}

#define NOT_SAVED "The last things you collected can't be saved, because another program is using the save files, " \
                  "or the disk is full."

/* Something still couldn't be saved. True to try again. */
static bool ask_to_retry(void) {
    HANDLE file;
    if (tell("ask", NOT_SAVED)) {
        while ((file = open_told()) != INVALID_HANDLE_VALUE) {
            char answer[8] = "";
            DWORD length = 0;
            ReadFile(file, answer, sizeof(answer) - 1, &length, NULL);
            CloseHandle(file);
            if (strcmp(answer, "retry") == 0) return true;
            if (strcmp(answer, "close") == 0) return false;
            MSG message;
            while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
            Sleep(100);
        }
    }
    return MessageBoxW(NULL, L"" NOT_SAVED "\n\nChoose Retry to try again. If you cancel, they are lost.", L"SM64 Randomizer",
                       MB_RETRYCANCEL | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) == IDRETRY;
}

void rando_refuse(const char *fmt, ...) {
    char text[1000];
    wchar_t wide[1000];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    fprintf(stderr, "%s\n", text);
    if (rando_tell(text)) exit(2);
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
    if (gCLIOpts.HasPlayAs) rando_run_play_as(sIsNew ? &sNewRun : &gRandoRun, gCLIOpts.PlayAs);
    /* before anything is erased for a new run */
    char problem[200] = "";
    if (gCLIOpts.Character[0] != '\0' && !rando_character_load(gCLIOpts.Character, gCLIOpts.CharacterColors, problem))
        rando_refuse("This character can't be used.\n%s\n\n%s", problem, gCLIOpts.Character);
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
    saved = rando_run_finish() && saved;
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
    } while (ask_to_retry());
}
