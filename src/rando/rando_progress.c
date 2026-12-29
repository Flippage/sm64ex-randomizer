#include "rando_progress.h"
#include "rando_run.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

/* The file: this header, the records, then a CRC-32 of everything before it. All little-endian. */
struct Header {
    char magic[4];
    u32 version, seed, count;
};
struct Record {
    u32 sourceLow, sourceHigh; /* split so that there's no padding */
    u8 slot, course, value, flags;
};
_Static_assert(sizeof(struct Header) == 16 && sizeof(struct Record) == 12, "the file format has no gaps");

#define VERSION 2 /* 1 knew coins by where the original puts them */
#define MAX_RECORDS 8192 /* the game has about 3000 coins */
#define TABLE_SIZE 32768 /* a power of two, so that searches stay short */
#define NUM_COURSES 32
#define RETRY_STEPS 60
#define OPEN_TRIES 10
#define OPEN_WAIT_MS 100

static struct {
    struct Header header;
    struct Record records[MAX_RECORDS];
    u32 crcSpace;
} sFile;
static u16 sTable[TABLE_SIZE]; /* record number + 1, or 0 */
static s32 sCoinTotal[NUM_COURSES], sRedCoins[NUM_COURSES];
static bool sChanged;
static bool sMainIsGood; /* slotN.progress is this run's latest save, so it can become the backup */
static int sWaitSteps;

static u32 crc32_of(const u8 *data, size_t size) {
    u32 crc = 0xFFFFFFFF;
    while (size-- != 0) {
        crc ^= *data++;
        for (int i = 0; i < 8; i++) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0);
    }
    return ~crc;
}

/* The place in the table that has this record, or where it would go. */
static u16 *find(u64 source, u8 slot) {
    u32 at = (u32) ((source ^ (u64) slot << 56) * 0x9E3779B97F4A7C15ULL >> 49);
    while (sTable[at] != 0) {
        const struct Record *r = &sFile.records[sTable[at] - 1];
        if (r->sourceLow == (u32) source && r->sourceHigh == (u32) (source >> 32) && r->slot == slot) break;
        at = (at + 1) % TABLE_SIZE;
    }
    return &sTable[at];
}

bool rando_record_has(u64 source, u8 slot) {
    return *find(source, slot) != 0;
}

/* Everything known about a record except the record itself. */
static void count_record(u16 *place, u32 index) {
    const struct Record *r = &sFile.records[index];
    *place = index + 1;
    if (r->course < NUM_COURSES) {
        sCoinTotal[r->course] += r->value;
        sRedCoins[r->course] += r->value == 2;
    }
}

bool rando_record_add(u64 source, u8 slot, u8 course, u8 value, u8 flags) {
    u16 *place = find(source, slot);
    if (*place != 0 || sFile.header.count == MAX_RECORDS) return false;
    sFile.records[sFile.header.count] = (struct Record) { (u32) source, (u32) (source >> 32), slot, course, value, flags };
    count_record(place, sFile.header.count++);
    sChanged = true;
    return true;
}

s32 rando_coin_total(s32 course) {
    return course >= 0 && course < NUM_COURSES ? sCoinTotal[course] : 0;
}

s32 rando_red_coin_count(s32 course) {
    return course >= 0 && course < NUM_COURSES ? sRedCoins[course] : 0;
}

s32 rando_secret_count(s32 course, s32 area) {
    s32 count = 0;
    for (u32 i = 0; i < sFile.header.count; i++) {
        const struct Record *r = &sFile.records[i];
        count += (r->flags & RANDO_RECORD_SECRET) && r->course == course && r->slot == area;
    }
    return count;
}

static void forget_all(void) {
    sFile.header.count = 0;
    memset(sTable, 0, sizeof(sTable));
    memset(sCoinTotal, 0, sizeof(sCoinTotal));
    memset(sRedCoins, 0, sizeof(sRedCoins));
    sChanged = false;
    sWaitSteps = 0;
}

static void file_path(int slot, const char *ending, wchar_t out[RANDO_PATH_LENGTH]) {
    char path[RANDO_PATH_LENGTH];
    rando_slot_path(slot, ending, path);
    if (!rando_wide_path(path, out)) out[0] = L'\0';
}

enum Found { FOUND_NOTHING, FOUND_WHOLE, FOUND_UNUSABLE, FOUND_BUSY };

/* Only a file that is whole and belongs to this run changes anything. */
static enum Found try_file(const wchar_t *path) {
    static u8 data[sizeof(sFile) + 1];
    struct Header header;
    DWORD size = 0;
    size_t body;
    u32 crc;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? FOUND_NOTHING : FOUND_BUSY;
    }
    BOOL ok = ReadFile(f, data, sizeof(data), &size, NULL);
    CloseHandle(f);
    if (!ok) return FOUND_BUSY;

    if (size < sizeof(header)) return FOUND_UNUSABLE;
    memcpy(&header, data, sizeof(header));
    if (memcmp(header.magic, "SMRP", 4) != 0 || header.version != VERSION || header.seed != gRandoRun.seed
        || header.count > MAX_RECORDS) return FOUND_UNUSABLE;
    body = sizeof(header) + header.count * sizeof(struct Record);
    if (size != body + sizeof(crc)) return FOUND_UNUSABLE;
    memcpy(&crc, data + body, sizeof(crc));
    if (crc != crc32_of(data, body)) return FOUND_UNUSABLE;

    memcpy(sFile.records, data + sizeof(header), header.count * sizeof(struct Record));
    for (u32 i = 0; i < header.count; i++) {
        const struct Record *r = &sFile.records[i];
        count_record(find(r->sourceLow | (u64) r->sourceHigh << 32, r->slot), i);
    }
    sFile.header.count = header.count;
    return FOUND_WHOLE;
}

static enum Found load_file(int slot, const char *ending) {
    wchar_t path[RANDO_PATH_LENGTH];
    file_path(slot, ending, path);
    enum Found found = try_file(path);
    /* Virus scanners and backup programs are done with it in a moment. */
    for (int i = 1; i < OPEN_TRIES && found == FOUND_BUSY; i++) {
        Sleep(OPEN_WAIT_MS);
        found = try_file(path);
    }
    return found;
}

static bool settle(DWORD wait);

bool rando_progress_load(int slot) {
    settle(INFINITE);
    forget_all();
    enum Found found = load_file(slot, "progress");
    sMainIsGood = found == FOUND_WHOLE;
    if (found == FOUND_BUSY) return false;
    if (sMainIsGood) return true;
    found = load_file(slot, "progress.bak");
    if (found == FOUND_WHOLE) {
        fprintf(stderr, "slot%d.progress is missing or damaged, so its backup was used\n", slot);
    }
    return found != FOUND_BUSY;
}

/* One save at a time is handed to a thread of its own. It has its own copy of everything it needs. */
static struct {
    char path[RANDO_PATH_LENGTH];
    wchar_t main[RANDO_PATH_LENGTH], aside[RANDO_PATH_LENGTH];
    size_t body;
    bool moved, ok;
    typeof(sFile) file;
} sJob;
static HANDLE sWake, sDone; /* events */
static bool sSaving;

static void write_job(void) {
    u8 *data = (u8 *) &sJob.file;
    u32 crc = crc32_of(data, sJob.body);
    memcpy(data + sJob.body, &crc, sizeof(crc)); /* after the last record */
    /* If the PC stops after this, loading finds the backup. */
    sJob.moved = MoveFileExW(sJob.main, sJob.aside, MOVEFILE_REPLACE_EXISTING);
    sJob.ok = rando_write_atomic(sJob.path, data, sJob.body + sizeof(crc));
}

static DWORD WINAPI save_thread(void *arg) {
    (void) arg;
    while (true) {
        WaitForSingleObject(sWake, INFINITE);
        write_job();
        SetEvent(sDone);
    }
    return 0;
}

static bool have_thread(void) {
    static HANDLE thread;
    if (thread == NULL) {
        if (sWake == NULL) sWake = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (sDone == NULL) sDone = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (sWake != NULL && sDone != NULL) thread = CreateThread(NULL, 0, save_thread, NULL, 0, NULL);
    }
    return thread != NULL;
}

static void settled(void) {
    /* A busy file stays where it is, as good as before. */
    sMainIsGood = sJob.ok || (sMainIsGood && !sJob.moved);
    if (sJob.ok) return;
    fprintf(stderr, "Couldn't save %s\n", sJob.path);
    sChanged = true;
    sWaitSteps = RETRY_STEPS;
}

/* Takes in how the last save went. Returns false while it's still busy. */
static bool settle(DWORD wait) {
    if (!sSaving) return true;
    if (WaitForSingleObject(sDone, wait) != WAIT_OBJECT_0) return false;
    sSaving = false;
    settled();
    return true;
}

void rando_progress_flush(void) {
    int slot = gRandoRun.slot;
    if (!settle(0) || !sChanged || --sWaitSteps > 0) return;

    memcpy(sFile.header.magic, "SMRP", 4);
    sFile.header.version = VERSION;
    sFile.header.seed = gRandoRun.seed;
    sJob.body = sizeof(struct Header) + sFile.header.count * sizeof(struct Record);
    memcpy(&sJob.file, &sFile, sJob.body);
    rando_slot_path(slot, "progress", sJob.path);
    file_path(slot, "progress", sJob.main);
    /* A file that isn't this run's is kept too. */
    file_path(slot, sMainIsGood ? "progress.bak" : "progress.old", sJob.aside);

    sChanged = false;
    sSaving = true;
    if (have_thread()) {
        SetEvent(sWake);
    } else {
        write_job();
        sSaving = false;
        settled();
    }
}

bool rando_progress_finish(void) {
    settle(INFINITE);
    if (sChanged) {
        sWaitSteps = 0;
        rando_progress_flush();
        settle(INFINITE);
    }
    return !sChanged;
}

bool rando_progress_clear(int slot) {
    static const char *const endings[] = { "progress", "progress.bak", "progress.tmp" };
    bool ok = true;
    settle(INFINITE);
    for (int i = 0; i < 3; i++) {
        wchar_t path[RANDO_PATH_LENGTH];
        file_path(slot, endings[i], path);
        if (!DeleteFileW(path)) {
            DWORD error = GetLastError();
            ok &= error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        }
    }
    if (slot == gRandoRun.slot) {
        forget_all();
        sMainIsGood = false;
    }
    return ok;
}
