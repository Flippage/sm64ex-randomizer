#include "rando_stars.h"
#include "rando_run.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#define TRIES 10
#define WAIT_MS 100

static char sPath[RANDO_PATH_LENGTH], sBackup[RANDO_PATH_LENGTH], sAside[RANDO_PATH_LENGTH];
static u8 sContent[RANDO_STARS_SIZE]; /* what was last in the file, in case it goes missing while playing */
static bool sIsGood, sPutAside;

void rando_stars_set_file(const char *path) {
    int stem = (int) strlen(path) - 4; /* without .bin */
    snprintf(sPath, sizeof(sPath), "%s", path);
    snprintf(sBackup, sizeof(sBackup), "%.*s.bak", stem, path);
    snprintf(sAside, sizeof(sAside), "%.*s.old", stem, path);
    memset(sContent, 0, sizeof(sContent));
    sIsGood = sPutAside = false;
}

enum FileState { FILE_MISSING, FILE_WHOLE, FILE_CUT_SHORT, FILE_BUSY };

static enum FileState read_file(const char *path, u8 out[RANDO_STARS_SIZE]) {
    wchar_t wide[RANDO_PATH_LENGTH];
    u8 data[RANDO_STARS_SIZE + 1];
    DWORD size = 0;
    if (!rando_wide_path(path, wide)) return FILE_BUSY;
    HANDLE f = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? FILE_MISSING : FILE_BUSY;
    }
    BOOL ok = ReadFile(f, data, sizeof(data), &size, NULL);
    CloseHandle(f);
    if (!ok) return FILE_BUSY;
    if (size != RANDO_STARS_SIZE) return FILE_CUT_SHORT;
    memcpy(out, data, RANDO_STARS_SIZE);
    return FILE_WHOLE;
}

static enum RandoStarsFile load(u8 *out) {
    enum FileState state = read_file(sPath, out);
    /* Virus scanners and backup programs are done with it in a moment. */
    for (int i = 1; i < TRIES && state == FILE_BUSY; i++) {
        Sleep(WAIT_MS);
        state = read_file(sPath, out);
    }
    if (state == FILE_WHOLE) return RANDO_STARS_READY;
    if (state == FILE_BUSY) return RANDO_STARS_UNREADABLE;
    switch (read_file(sBackup, out)) {
        case FILE_WHOLE:
            fprintf(stderr, "%s is missing or damaged, so its backup was used\n", sPath);
            return RANDO_STARS_READY;
        case FILE_MISSING:
            return state == FILE_MISSING ? RANDO_STARS_MISSING : RANDO_STARS_UNREADABLE;
        default:
            return RANDO_STARS_UNREADABLE;
    }
}

enum RandoStarsFile rando_stars_load(u8 out[RANDO_STARS_SIZE]) {
    enum RandoStarsFile found = load(out);
    if (found == RANDO_STARS_READY) memcpy(sContent, out, RANDO_STARS_SIZE);
    return found;
}

bool rando_stars_read_backup(u8 out[RANDO_STARS_SIZE]) {
    return read_file(sBackup, out) == FILE_WHOLE;
}

bool rando_stars_write(size_t at, const void *data, size_t size) {
    if (at > RANDO_STARS_SIZE || size > RANDO_STARS_SIZE - at) return false;
    enum FileState state = read_file(sPath, sContent);
    if (state == FILE_BUSY) return false;
    if (state == FILE_WHOLE && sIsGood && !rando_write_atomic(sBackup, sContent, RANDO_STARS_SIZE)) {
        fprintf(stderr, "Couldn't save %s\n", sBackup);
    }
    memcpy(sContent + at, data, size);
    return rando_write_atomic(sPath, sContent, RANDO_STARS_SIZE);
}

void rando_stars_are_good(void) {
    sIsGood = true;
}

void rando_stars_put_aside(void) {
    wchar_t from[RANDO_PATH_LENGTH], to[RANDO_PATH_LENGTH];
    if (sPutAside) return; /* the rest of the file is being repaired already */
    sPutAside = true;
    if (rando_wide_path(sPath, from) && rando_wide_path(sAside, to)) CopyFileW(from, to, FALSE);
}
