#include "check.h"
#include "rando/rando_progress.h"
#include "rando/rando_run.h"

#include <stdlib.h>
#include <windows.h>

static char sFolder[600];

static const wchar_t *file_path(int slot, const char *ending) {
    static wchar_t wide[4][700];
    static int next;
    char path[700];
    wchar_t *out = wide[next++ % 4];
    snprintf(path, sizeof(path), "%s/slot%d.%s", sFolder, slot, ending);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, out, 700);
    return out;
}

static bool exists(int slot, const char *ending) {
    return GetFileAttributesW(file_path(slot, ending)) != INVALID_FILE_ATTRIBUTES;
}

static size_t read_file(int slot, const char *ending, u8 *out, size_t max) {
    FILE *f = _wfopen(file_path(slot, ending), L"rb");
    if (f == NULL) return 0;
    size_t n = fread(out, 1, max, f);
    fclose(f);
    return n;
}

static void write_file(int slot, const char *ending, const void *data, size_t n) {
    FILE *f = _wfopen(file_path(slot, ending), L"wb");
    CHECK(f != NULL);
    CHECK_EQ(fwrite(data, 1, n, f), n);
    fclose(f);
}

static void clean(void) {
    static const char *endings[] = { "progress", "progress.bak", "progress.old", "progress.tmp" };
    for (int slot = 1; slot <= 4; slot++) {
        for (int i = 0; i < 4; i++) DeleteFileW(file_path(slot, endings[i]));
    }
    gRandoRun.slot = 1;
    gRandoRun.seed = 12345;
    rando_progress_load(1);
}

static void coin(u64 source, u8 slot, u8 course, u8 value) {
    CHECK(rando_record_add(source, slot, course, value, 0));
}

static void save(void) {
    rando_progress_flush();
    rando_progress_finish();
}

/* Stands in for a slow or full disk. The linker sends rando_progress.c here first. */
static int sSlowness;
static volatile LONG sWritesToFail;
bool __real_rando_write_atomic(const char *path, const void *data, size_t size);
bool __wrap_rando_write_atomic(const char *path, const void *data, size_t size) {
    Sleep(sSlowness);
    if (sWritesToFail > 0) {
        InterlockedDecrement(&sWritesToFail);
        return false;
    }
    return __real_rando_write_atomic(path, data, size);
}

/* The game goes on while a slow disk saves, and coins taken meanwhile are saved too. */
static void slow_disk(void) {
    clean();
    sSlowness = 150;
    ULONGLONG start = GetTickCount64();
    for (int step = 0; step < 20; step++) {
        coin(100 + step, 0, 1, 1);
        rando_progress_flush();
    }
    CHECK(GetTickCount64() - start < 100);
    rando_progress_finish();
    sSlowness = 0;
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 20);
}

static void failed_save_is_repeated(void) {
    clean();
    sWritesToFail = 1;
    coin(7, 0, 1, 1);
    for (int step = 0; step < 200; step++) {
        rando_progress_flush();
        Sleep(step < 5 ? 10 : 0);
    }
    rando_progress_finish();
    CHECK_EQ(sWritesToFail, 0);
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 1);
    /* Also when the game closes right after */
    sWritesToFail = 1;
    coin(8, 0, 1, 1);
    save();
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 2);
}

static void survives_saving(void) {
    clean();
    coin(0x1122334455667788ULL, 0, 1, 1);
    coin(0x1122334455667788ULL, 7, 1, 5);
    coin(42, 0, 2, 2);
    save();
    rando_progress_load(2); /* nothing there */
    CHECK_EQ(rando_coin_total(1), 0);
    CHECK(!rando_record_has(42, 0));
    rando_progress_load(1);
    CHECK(rando_record_has(0x1122334455667788ULL, 0));
    CHECK(rando_record_has(0x1122334455667788ULL, 7));
    CHECK(!rando_record_has(0x1122334455667788ULL, 1));
    CHECK(rando_record_has(42, 0));
    CHECK_EQ(rando_coin_total(1), 6);
    CHECK_EQ(rando_coin_total(2), 2);
    CHECK_EQ(rando_red_coin_count(1), 0);
    CHECK_EQ(rando_red_coin_count(2), 1);
}

/* The format is written down in the plan, so check the bytes themselves. */
static void has_the_right_bytes(void) {
    static const u8 expected[] = { 'S', 'M', 'R', 'P', 1, 0, 0, 0, 0x39, 0x30, 0, 0, 1, 0, 0, 0,
                                   8, 7, 6, 5, 4, 3, 2, 1, 9, 3, 5, 0 };
    u8 data[100];
    clean();
    coin(0x0102030405060708ULL, 9, 3, 5);
    save();
    CHECK_EQ(read_file(1, "progress", data, sizeof(data)), sizeof(expected) + 4);
    CHECK_EQ(memcmp(data, expected, sizeof(expected)), 0);
    /* Python: zlib.crc32(expected) */
    CHECK_EQ(data[28] | data[29] << 8 | data[30] << 16 | (u32) data[31] << 24, 0xB41A402Bu);
}

static void stored_once(void) {
    clean();
    coin(5, 0, 1, 1);
    CHECK(!rando_record_add(5, 0, 1, 1, 0));
    CHECK_EQ(rando_coin_total(1), 1);
}

static void writes_only_changes(void) {
    clean();
    save();
    CHECK(!exists(1, "progress"));
    coin(5, 0, 1, 1);
    save();
    CHECK(exists(1, "progress"));
    DeleteFileW(file_path(1, "progress"));
    save();
    CHECK(!exists(1, "progress"));
    CHECK(!rando_record_add(5, 0, 1, 1, 0));
    save();
    CHECK(!exists(1, "progress"));
}

static void two_saves(void) {
    clean();
    coin(1, 0, 1, 1);
    save();
    coin(2, 0, 1, 1);
    save();
}

/* Damage of any kind falls back to the save before it. */
static void damaged_uses_backup(void) {
    u8 data[200];
    size_t n;
    for (int kind = 0; kind < 6; kind++) {
        two_saves();
        n = read_file(1, "progress", data, sizeof(data));
        CHECK_EQ(n, 16 + 2 * 12 + 4);
        switch (kind) {
            case 0: n = 20; break;             /* cut short in a record */
            case 1: data[20] ^= 1; break;      /* one flipped bit */
            case 2: n = 0; break;
            case 3: data[n++] = 0; break;      /* too long */
            case 4: data[12] = 0xFF; data[15] = 0xFF; break; /* absurd count */
            case 5: n = 3; break;
        }
        write_file(1, "progress", data, n);
        rando_progress_load(1);
        CHECK(rando_record_has(1, 0));
        CHECK(!rando_record_has(2, 0));
        /* The next save must not replace the good backup with the damaged file. */
        coin(3, 0, 1, 1);
        save();
        write_file(1, "progress", "x", 1);
        rando_progress_load(1);
        CHECK(rando_record_has(1, 0));
    }
}

/* The PC stopped between moving the old file away and moving the new one in. */
static void missing_uses_backup(void) {
    two_saves();
    DeleteFileW(file_path(1, "progress"));
    rando_progress_load(1);
    CHECK(rando_record_has(1, 0));
}

static HANDLE lock(const char *ending) {
    HANDLE f = CreateFileW(file_path(1, ending), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE);
    return f;
}

static DWORD WINAPI unlock_soon(void *f) {
    Sleep(300);
    CloseHandle(f);
    return 0;
}

/* Another program is using the file. It must not be taken for a damaged or missing one. */
static void busy_is_not_damaged(void) {
    two_saves();
    HANDLE f = lock("progress");
    CHECK(!rando_progress_load(1));
    CloseHandle(f);
    CHECK(rando_progress_load(1));
    CHECK(rando_record_has(2, 0));

    f = lock("progress");
    HANDLE thread = CreateThread(NULL, 0, unlock_soon, f, 0, NULL);
    CHECK(rando_progress_load(1)); /* it waits a moment */
    CHECK(rando_record_has(2, 0));
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);

    DeleteFileW(file_path(1, "progress"));
    f = lock("progress.bak");
    CHECK(!rando_progress_load(1)); /* the backup is all there is */
    CloseHandle(f);
    CHECK(rando_progress_load(1));
    CHECK(rando_record_has(1, 0));
    clean();
    CHECK(rando_progress_load(1)); /* nothing there is fine */
}

/* A busy file can't be replaced, but it's still good. If the next save goes wrong too, it must be the backup. */
static void busy_file_becomes_the_backup(void) {
    clean();
    for (int i = 1; i <= 3; i++) {
        coin(i, 0, 1, 1);
        save();
    }
    HANDLE f = lock("progress");
    coin(4, 0, 1, 1);
    save();
    CloseHandle(f);
    sWritesToFail = 1;
    save();
    CHECK_EQ(sWritesToFail, 0);
    rando_progress_load(1); /* as if the PC stopped here */
    CHECK_EQ(rando_coin_total(1), 3);
}

static void leftover_temp_ignored(void) {
    two_saves();
    write_file(1, "progress.tmp", "half a file", 11);
    rando_progress_load(1);
    CHECK(rando_record_has(1, 0) && rando_record_has(2, 0));
    coin(3, 0, 1, 1);
    save();
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 3);
}

static void other_seed_left_alone(void) {
    u8 before[200], after[200];
    size_t n;
    clean();
    coin(1, 0, 1, 1);
    save();
    n = read_file(1, "progress", before, sizeof(before));
    gRandoRun.seed = 777;
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 0);
    CHECK_EQ(read_file(1, "progress", after, sizeof(after)), n);
    CHECK_EQ(memcmp(before, after, n), 0);
    /* Playing on puts it aside rather than losing it. */
    coin(9, 0, 1, 5);
    save();
    CHECK_EQ(read_file(1, "progress.old", after, sizeof(after)), n);
    CHECK_EQ(memcmp(before, after, n), 0);
    rando_progress_load(1);
    CHECK_EQ(rando_coin_total(1), 5);
}

static void clears_one_slot(void) {
    two_saves();
    gRandoRun.slot = 2;
    rando_progress_load(2);
    coin(8, 0, 4, 5);
    save();
    CHECK(rando_progress_clear(1));
    CHECK(!exists(1, "progress") && !exists(1, "progress.bak"));
    CHECK_EQ(rando_coin_total(4), 5);
    rando_progress_load(2);
    CHECK_EQ(rando_coin_total(4), 5);
    CHECK(rando_progress_clear(2));
    CHECK_EQ(rando_coin_total(4), 0);
    CHECK(rando_progress_clear(3)); /* nothing there */
}

/* More than the game has. Finding them must not depend on the order they came in. */
static void holds_many(void) {
    clean();
    for (u32 i = 1; i <= 5000; i++) coin(i * 0x9E3779B97F4A7C15ULL, i % 8, i % 16, 1);
    save();
    rando_progress_load(1);
    int found = 0;
    for (u32 i = 1; i <= 5000; i++) found += rando_record_has(i * 0x9E3779B97F4A7C15ULL, i % 8);
    CHECK_EQ(found, 5000);
    CHECK_EQ(rando_coin_total(3), 313);
}

int main(int argc, char **argv) {
    snprintf(sFolder, sizeof(sFolder), "%s/progr\u00e8s", argc > 1 ? argv[1] : ".");
    wchar_t wide[700];
    MultiByteToWideChar(CP_UTF8, 0, sFolder, -1, wide, 700);
    CreateDirectoryW(wide, NULL);
    rando_run_set_folder(sFolder);

    survives_saving();
    has_the_right_bytes();
    stored_once();
    writes_only_changes();
    damaged_uses_backup();
    missing_uses_backup();
    busy_is_not_damaged();
    busy_file_becomes_the_backup();
    leftover_temp_ignored();
    other_seed_left_alone();
    clears_one_slot();
    holds_many();
    slow_disk();
    failed_save_is_repeated();
    clean();
    return check_report("progress");
}
