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

#define VERSION 1
#define MAX_RECORDS 8192 /* the game has about 3000 coins */
#define TABLE_SIZE 32768 /* a power of two, so that searches stay short */
#define NUM_COURSES 32
#define RETRY_STEPS 60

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

/* Returns whether the file is whole and belongs to this run. Only then does it change anything. */
static bool load_file(int slot, const char *ending) {
    wchar_t path[RANDO_PATH_LENGTH];
    static u8 data[sizeof(sFile) + 1];
    struct Header header;
    size_t size, body;
    u32 crc;
    file_path(slot, ending, path);
    FILE *f = _wfopen(path, L"rb");
    if (f == NULL) return false;
    size = fread(data, 1, sizeof(data), f);
    fclose(f);

    if (size < sizeof(header)) return false;
    memcpy(&header, data, sizeof(header));
    if (memcmp(header.magic, "SMRP", 4) != 0 || header.version != VERSION || header.seed != gRandoRun.seed
        || header.count > MAX_RECORDS) return false;
    body = sizeof(header) + header.count * sizeof(struct Record);
    if (size != body + sizeof(crc)) return false;
    memcpy(&crc, data + body, sizeof(crc));
    if (crc != crc32_of(data, body)) return false;

    memcpy(sFile.records, data + sizeof(header), header.count * sizeof(struct Record));
    for (u32 i = 0; i < header.count; i++) {
        const struct Record *r = &sFile.records[i];
        count_record(find(r->sourceLow | (u64) r->sourceHigh << 32, r->slot), i);
    }
    sFile.header.count = header.count;
    return true;
}

void rando_progress_load(int slot) {
    forget_all();
    sMainIsGood = load_file(slot, "progress");
    if (!sMainIsGood && load_file(slot, "progress.bak")) {
        fprintf(stderr, "slot%d.progress is missing or damaged, so its backup was used\n", slot);
    }
}

void rando_progress_flush(void) {
    char path[RANDO_PATH_LENGTH];
    wchar_t main[RANDO_PATH_LENGTH], aside[RANDO_PATH_LENGTH];
    int slot = gRandoRun.slot;
    if (!sChanged || --sWaitSteps > 0) return;

    memcpy(sFile.header.magic, "SMRP", 4);
    sFile.header.version = VERSION;
    sFile.header.seed = gRandoRun.seed;
    size_t body = sizeof(struct Header) + sFile.header.count * sizeof(struct Record);
    u32 crc = crc32_of((const u8 *) &sFile, body);
    memcpy((u8 *) &sFile + body, &crc, sizeof(crc)); /* after the last record, where the next one will go */

    /* If the PC stops after this, loading finds the backup. A file that isn't this run's is kept too. */
    file_path(slot, "progress", main);
    file_path(slot, sMainIsGood ? "progress.bak" : "progress.old", aside);
    MoveFileExW(main, aside, MOVEFILE_REPLACE_EXISTING);

    rando_slot_path(slot, "progress", path);
    sMainIsGood = rando_write_atomic(path, &sFile, body + sizeof(crc));
    if (sMainIsGood) {
        sChanged = false;
    } else {
        fprintf(stderr, "Couldn't save slot%d.progress\n", slot);
        sWaitSteps = RETRY_STEPS;
    }
}

bool rando_progress_clear(int slot) {
    static const char *const endings[] = { "progress", "progress.bak", "progress.tmp" };
    bool ok = true;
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
