#include "rando_run.h"

#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define PATH_LENGTH RANDO_PATH_LENGTH
#define FILE_LENGTH 4096

struct RandoRun gRandoRun;

static char sFolder[PATH_LENGTH - 20];

#define RETRY_STEPS 60
static bool sUnsaved;
static int sWaitSteps;

bool rando_wide_path(const char *path, wchar_t out[PATH_LENGTH]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, PATH_LENGTH) != 0;
}

bool rando_write_atomic(const char *path, const void *data, size_t size) {
    wchar_t target[PATH_LENGTH], temp[PATH_LENGTH + 4];
    if (!rando_wide_path(path, target)) {
        return false;
    }
    wcscpy(temp, target);
    wcscat(temp, L".tmp");

    FILE *f = _wfopen(temp, L"wb");
    if (f == NULL) {
        return false;
    }
    bool ok = fwrite(data, 1, size, f) == size && fflush(f) == 0 && _commit(_fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    ok = ok && MoveFileExW(temp, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) {
        DeleteFileW(temp);
    }
    return ok;
}

void rando_run_set_folder(const char *folder) {
    snprintf(sFolder, sizeof(sFolder), "%s", folder);
}

void rando_slot_path(int slot, const char *ending, char out[PATH_LENGTH]) {
    snprintf(out, PATH_LENGTH, "%s/slot%d.%s", sFolder, slot, ending);
}

static bool write_run(void) {
    char path[PATH_LENGTH], text[FILE_LENGTH];
    const struct RandoLooks *l = &gRandoRun.looks;
    int n = snprintf(text, sizeof(text),
                     "layout=%d\nseed=%u\nsettings=%u\nextras=%u\nlooks=%d,%d,%d,%d,%d\n%s%s%s%s",
                     gRandoRun.layout, (unsigned) gRandoRun.seed, (unsigned) rando_settings_pack(&gRandoRun.settings),
                     (unsigned) gRandoRun.extras, l->mario, l->music, l->sky, l->coins, l->stars,
                     gRandoRun.beaten ? "beaten=1\n" : "", gRandoRun.character[0] ? "character=" : "", gRandoRun.character,
                     gRandoRun.character[0] ? "\n" : "");
    rando_slot_path(gRandoRun.slot, "run", path);
    return rando_write_atomic(path, text, n);
}

/* Reads a whole number and moves past it. */
static bool read_number(const char **p, u32 max, u32 *out) {
    char *end;
    if (**p < '0' || **p > '9') {
        return false;
    }
    unsigned long long value = strtoull(*p, &end, 10);
    *p = end;
    *out = (u32) value;
    return value <= max;
}

static bool at_end(const char *p) {
    return *p == '\0' || *p == '\r' || *p == '\n';
}

bool rando_looks_parse(const char *text, struct RandoLooks *out) {
    static const u8 max[5] = { 2, 2, 1, 1, 3 };
    u32 v[5];
    for (int i = 0; i < 5; i++) {
        if ((i != 0 && *text++ != ',') || !read_number(&text, max[i], &v[i])) {
            return false;
        }
    }
    if (!at_end(text)) {
        return false;
    }
    *out = (struct RandoLooks) { v[0], v[1], v[2], v[3], v[4] };
    return true;
}

/* The text after "name=" at the start of a line, or NULL. */
static const char *find_line(const char *text, const char *name) {
    size_t length = strlen(name);
    while (text != NULL) {
        if (strncmp(text, name, length) == 0 && text[length] == '=') {
            return text + length + 1;
        }
        text = strchr(text, '\n');
        text = text ? text + 1 : NULL;
    }
    return NULL;
}

static bool find_number(const char *text, const char *name, u32 max, u32 *out) {
    const char *value = find_line(text, name);
    return value != NULL && read_number(&value, max, out) && at_end(value);
}

/* One line of text. */
static void copy_name(char out[sizeof(gRandoRun.character)], const char *name) {
    size_t n = 0;
    while (n < sizeof(gRandoRun.character) - 1 && (u8) name[n] >= ' ') n++;
    memmove(out, name, n);
    out[n] = '\0';
}

static enum RandoRunFile read_run(int slot, struct RandoRun *run) {
    char path[PATH_LENGTH], text[FILE_LENGTH];
    wchar_t wide[PATH_LENGTH];
    rando_slot_path(slot, "run", path);
    if (!rando_wide_path(path, wide)) {
        return RANDO_RUN_UNREADABLE;
    }
    if (GetFileAttributesW(wide) == INVALID_FILE_ATTRIBUTES) {
        return RANDO_RUN_MISSING;
    }
    FILE *f = _wfopen(wide, L"rb");
    if (f == NULL) {
        return RANDO_RUN_UNREADABLE;
    }
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';

    u32 layout, settings, beaten;
    const char *looks = find_line(text, "looks");
    memset(run, 0, sizeof(*run));
    run->slot = slot;
    if (!find_number(text, "layout", RANDO_LAYOUT, &layout) || layout == 0
        || !find_number(text, "seed", RANDO_SEED_MAX, &run->seed)
        || !find_number(text, "settings", 0xFFFFFFFF, &settings)
        || !rando_settings_unpack(settings, &run->settings)
        || !find_number(text, "extras", RANDO_EXTRAS_MAX, &run->extras)
        || looks == NULL || !rando_looks_parse(looks, &run->looks)) {
        return RANDO_RUN_UNREADABLE;
    }
    run->layout = layout;
    run->beaten = find_number(text, "beaten", 1, &beaten) && beaten == 1;
    const char *character = find_line(text, "character");
    if (character != NULL) copy_name(run->character, character);
    return RANDO_RUN_READY;
}

enum RandoRunFile rando_run_check(int slot) {
    struct RandoRun run;
    return read_run(slot, &run);
}

bool rando_run_start(const struct RandoRun *run) {
    gRandoRun = *run;
    gRandoRun.layout = RANDO_LAYOUT;
    gRandoRun.beaten = false;
    sUnsaved = false;
    return write_run();
}

bool rando_run_continue(int slot) {
    struct RandoRun run;
    if (read_run(slot, &run) != RANDO_RUN_READY) {
        return false;
    }
    gRandoRun = run;
    sUnsaved = false;
    return true;
}

void rando_run_beat(void) {
    if (gRandoRun.slot == 0 || gRandoRun.beaten) return;
    gRandoRun.beaten = true;
    sUnsaved = true;
    sWaitSteps = 0;
}

void rando_run_play_as(struct RandoRun *run, const char *name) {
    char old[sizeof(run->character)];
    strcpy(old, run->character);
    copy_name(run->character, name);
    if (run == &gRandoRun && run->slot != 0 && strcmp(old, run->character) != 0) {
        sUnsaved = true;
        sWaitSteps = 0;
    }
}

void rando_run_flush(void) {
    if (!sUnsaved || --sWaitSteps > 0) return;
    sUnsaved = !write_run();
    if (sUnsaved) {
        fprintf(stderr, "Couldn't save what changed in run %d\n", gRandoRun.slot);
        sWaitSteps = RETRY_STEPS;
    }
}

bool rando_run_finish(void) {
    sWaitSteps = 0;
    rando_run_flush();
    return !sUnsaved;
}
