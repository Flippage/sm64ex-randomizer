#include "rando_run.h"

#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define PATH_LENGTH RANDO_PATH_LENGTH
#define FILE_LENGTH 4096
#define MAX_LEVELS 64

struct RandoRun gRandoRun;

static char sFolder[PATH_LENGTH - 20];
static u32 sVisits[MAX_LEVELS];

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
                     "layout=1\nseed=%u\nsettings=%u\nextras=%u\nlooks=%d,%d,%d,%d,%d\nvisits=",
                     (unsigned) gRandoRun.seed, (unsigned) rando_settings_pack(&gRandoRun.settings),
                     (unsigned) gRandoRun.extras, l->mario, l->music, l->sky, l->coins, l->stars);
    const char *comma = "";
    for (int i = 0; i < MAX_LEVELS; i++) {
        if (sVisits[i] != 0) {
            n += snprintf(text + n, sizeof(text) - n, "%s%d:%u", comma, i, (unsigned) sVisits[i]);
            comma = ",";
        }
    }
    n += snprintf(text + n, sizeof(text) - n, "\n");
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

static bool parse_visits(const char *text, u32 visits[MAX_LEVELS]) {
    u32 level;
    while (!at_end(text)) {
        if (!read_number(&text, MAX_LEVELS - 1, &level) || *text++ != ':'
            || !read_number(&text, 0xFFFFFFFE, &visits[level])) {
            return false;
        }
        if (*text == ',') {
            text++;
        } else if (!at_end(text)) {
            return false;
        }
    }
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

static enum RandoRunFile read_run(int slot, struct RandoRun *run, u32 visits[MAX_LEVELS]) {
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

    u32 layout, settings;
    const char *looks = find_line(text, "looks"), *visitText = find_line(text, "visits");
    memset(run, 0, sizeof(*run));
    memset(visits, 0, sizeof(u32) * MAX_LEVELS);
    run->slot = slot;
    if (!find_number(text, "layout", 1, &layout) || layout != 1
        || !find_number(text, "seed", RANDO_SEED_MAX, &run->seed)
        || !find_number(text, "settings", 0xFFFFFFFF, &settings)
        || !rando_settings_unpack(settings, &run->settings)
        || !find_number(text, "extras", RANDO_EXTRAS_MAX, &run->extras)
        || looks == NULL || !rando_looks_parse(looks, &run->looks)
        || visitText == NULL || !parse_visits(visitText, visits)) {
        return RANDO_RUN_UNREADABLE;
    }
    return RANDO_RUN_READY;
}

enum RandoRunFile rando_run_check(int slot) {
    struct RandoRun run;
    u32 visits[MAX_LEVELS];
    return read_run(slot, &run, visits);
}

bool rando_run_start(const struct RandoRun *run) {
    gRandoRun = *run;
    memset(sVisits, 0, sizeof(sVisits));
    return write_run();
}

bool rando_run_continue(int slot) {
    struct RandoRun run;
    u32 visits[MAX_LEVELS];
    if (read_run(slot, &run, visits) != RANDO_RUN_READY) {
        return false;
    }
    gRandoRun = run;
    memcpy(sVisits, visits, sizeof(sVisits));
    return true;
}

u32 rando_run_visits(u32 level) {
    return level < MAX_LEVELS ? sVisits[level] : 0;
}

u32 rando_run_count_visit(u32 level) {
    if (level >= MAX_LEVELS) {
        return 1;
    }
    sVisits[level]++;
    if (!write_run()) {
        fprintf(stderr, "Couldn't save slot%d.run\n", gRandoRun.slot);
    }
    return sVisits[level];
}
