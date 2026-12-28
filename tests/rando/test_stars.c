#include "check.h"
#include "rando/rando_stars.h"

#include <windows.h>

static char sPath[600];
static wchar_t sWide[4][700]; /* the file, its backup, the one put aside, a temporary one */

static void put(int which, const void *data, size_t size) {
    FILE *f = _wfopen(sWide[which], L"wb");
    CHECK(f != NULL);
    fwrite(data, 1, size, f);
    fclose(f);
}

static int first_byte(int which) {
    FILE *f = _wfopen(sWide[which], L"rb");
    if (f == NULL) return -1;
    int byte = fgetc(f);
    fclose(f);
    return byte;
}

static void clean(void) {
    for (int i = 0; i < 4; i++) DeleteFileW(sWide[i]);
}

static u8 sOnes[RANDO_STARS_SIZE], sTwos[RANDO_STARS_SIZE], sOut[RANDO_STARS_SIZE];

int main(int argc, char **argv) {
    static const char *const endings[] = { "bin", "bak", "old", "bin.tmp" };
    snprintf(sPath, sizeof(sPath), "%s/\xC3\xA9toiles.bin", argc > 1 ? argv[1] : ".");
    for (int i = 0; i < 4; i++) {
        char path[700];
        snprintf(path, sizeof(path), "%s/\xC3\xA9toiles.%s", argc > 1 ? argv[1] : ".", endings[i]);
        MultiByteToWideChar(CP_UTF8, 0, path, -1, sWide[i], 700);
    }
    memset(sOnes, 1, sizeof(sOnes));
    memset(sTwos, 2, sizeof(sTwos));

    clean();
    rando_stars_set_file(sPath);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_MISSING);

    /* writing a part keeps the rest */
    CHECK(rando_stars_write(0, sOnes, RANDO_STARS_SIZE));
    CHECK(rando_stars_write(100, sTwos, 50));
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_READY);
    CHECK(sOut[99] == 1 && sOut[100] == 2 && sOut[149] == 2 && sOut[150] == 1);
    CHECK(!rando_stars_write(500, sTwos, 50)); /* past the end */

    /* a backup of the file before, once the game says the file is fine */
    CHECK_EQ(first_byte(1), -1);
    CHECK(!rando_stars_read_backup(sOut));
    put(0, sOnes, RANDO_STARS_SIZE);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_READY);
    rando_stars_are_good();
    CHECK(rando_stars_write(0, sTwos, RANDO_STARS_SIZE));
    CHECK_EQ(first_byte(0), 2);
    CHECK_EQ(first_byte(1), 1);

    /* missing or cut short: the backup */
    DeleteFileW(sWide[0]);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_READY);
    CHECK_EQ(sOut[0], 1);
    put(0, sTwos, 100);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_READY);
    CHECK_EQ(sOut[0], 1);
    CHECK_EQ(first_byte(1), 1);
    /* cut short without a backup */
    DeleteFileW(sWide[1]);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_UNREADABLE);
    CHECK_EQ(first_byte(0), 2);

    /* locked by another program: neither read as empty nor written over */
    clean();
    put(0, sOnes, RANDO_STARS_SIZE);
    put(1, sTwos, RANDO_STARS_SIZE);
    HANDLE lock = CreateFileW(sWide[0], GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_UNREADABLE);
    CHECK(!rando_stars_write(100, sTwos, 50));
    CloseHandle(lock);
    CHECK_EQ(rando_stars_load(sOut), RANDO_STARS_READY);
    CHECK(sOut[0] == 1 && sOut[100] == 1);

    /* a copy of what couldn't be repaired */
    rando_stars_put_aside();
    CHECK_EQ(first_byte(2), 1);
    CHECK_EQ(first_byte(0), 1);
    clean();
    return check_report("stars");
}
