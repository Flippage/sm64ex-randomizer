#include "check.h"
#include "rando/rando_run.h"

#include <stdlib.h>
#include <windows.h>

static char sFolder[600];

static FILE *open_slot(int slot, const wchar_t *mode) {
    char path[700];
    wchar_t wide[700];
    snprintf(path, sizeof(path), "%s/slot%d.run", sFolder, slot);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 700);
    return _wfopen(wide, mode);
}

static const char *read_slot(int slot) {
    static char buffers[8][4096];
    static int next;
    char *out = buffers[next++ % 8];
    FILE *f = open_slot(slot, L"rb");
    if (!f) return "(missing)";
    out[fread(out, 1, 4095, f)] = 0;
    fclose(f);
    return out;
}

static void write_slot(int slot, const char *text) {
    FILE *f = open_slot(slot, L"wb");
    CHECK(f != NULL);
    fwrite(text, 1, strlen(text), f);
    fclose(f);
}

static void make_folder(const char *path) {
    wchar_t wide[700];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 700);
    CreateDirectoryW(wide, NULL);
}

static struct RandoRun sample(int slot, u32 seed) {
    struct RandoRun run = { .slot = slot, .seed = seed, .extras = 1, .looks = { 2, 1, 0, 1, 3 } };
    CHECK(rando_settings_unpack(222580, &run.settings));
    return run;
}

/* Every line a run file must have, with one of them replaced. */
static void refuses(const char *what, const char *text) {
    struct RandoRun before = gRandoRun;
    write_slot(3, text);
    if (rando_run_continue(3)) {
        printf("accepted a file with %s\n", what);
        CHECK(0);
    }
    CHECK_EQ(rando_run_check(3), RANDO_RUN_UNREADABLE);
    CHECK_EQ(memcmp(&before, &gRandoRun, sizeof(before)), 0);
    CHECK_STR(read_slot(3), text);
}

int main(int argc, char **argv) {
    CHECK_EQ(argc, 2);
    snprintf(sFolder, sizeof(sFolder), "%s/\xC3\x9Cn\xC3\xAF test", argv[1]);
    make_folder(sFolder);
    rando_run_set_folder(sFolder);
    for (int i = 1; i <= 4; i++) {
        char path[700];
        wchar_t wide[700];
        snprintf(path, sizeof(path), "%s/slot%d.run", sFolder, i);
        MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 700);
        DeleteFileW(wide);
    }

    /* nothing there yet */
    CHECK_EQ(rando_run_check(1), RANDO_RUN_MISSING);
    CHECK_EQ(rando_run_continue(1), 0);

    /* write and read */
    struct RandoRun run = sample(1, 54321);
    CHECK(rando_run_start(&run));
    CHECK_EQ(gRandoRun.seed, 54321);
    CHECK_EQ(gRandoRun.layout, 2);
    CHECK_STR(read_slot(1), "layout=2\nseed=54321\nsettings=222580\nextras=1\nlooks=2,1,0,1,3\n");
    memset(&gRandoRun, 0, sizeof(gRandoRun));
    CHECK_EQ(rando_run_check(1), RANDO_RUN_READY);
    CHECK_EQ(gRandoRun.slot, 0); /* checking doesn't load */
    CHECK(rando_run_continue(1));
    CHECK_EQ(gRandoRun.slot, 1);
    CHECK_EQ(gRandoRun.seed, 54321);
    CHECK_EQ(rando_settings_pack(&gRandoRun.settings), 222580);
    CHECK_EQ(gRandoRun.extras, 1);
    CHECK_EQ(memcmp(&gRandoRun.looks, &run.looks, sizeof(run.looks)), 0);

    /* starting slot 2 leaves the others alone */
    for (int i = 3; i <= 4; i++) {
        struct RandoRun other = sample(i, i);
        CHECK(rando_run_start(&other));
    }
    const char *one = read_slot(1), *three = read_slot(3), *four = read_slot(4);
    struct RandoRun two = sample(2, 22222);
    CHECK(rando_run_start(&two));
    CHECK_STR(read_slot(1), one);
    CHECK_STR(read_slot(3), three);
    CHECK_STR(read_slot(4), four);

    /* beating the last Bowser is remembered by that run only */
    rando_run_beat();
    CHECK(rando_run_finish());
    CHECK_STR(read_slot(2), "layout=2\nseed=22222\nsettings=222580\nextras=1\nlooks=2,1,0,1,3\nbeaten=1\n");
    CHECK_STR(read_slot(1), one);
    memset(&gRandoRun, 0, sizeof(gRandoRun));
    CHECK(rando_run_continue(2));
    CHECK(gRandoRun.beaten);
    CHECK(rando_run_continue(1));
    CHECK_EQ(gRandoRun.beaten, 0);

    /* who you play as belongs to a run too, and can change while you play it */
    struct RandoRun peach = sample(2, 22222);
    rando_run_play_as(&peach, "P\xC3\xAA" "che\nbeaten=1");
    CHECK(rando_run_start(&peach));
    CHECK_STR(read_slot(2), "layout=2\nseed=22222\nsettings=222580\nextras=1\nlooks=2,1,0,1,3\ncharacter=P\xC3\xAA" "che\n");
    memset(&gRandoRun, 0, sizeof(gRandoRun));
    CHECK(rando_run_continue(2));
    CHECK_STR(gRandoRun.character, "P\xC3\xAA" "che");
    CHECK_EQ(gRandoRun.beaten, 0);
    rando_run_play_as(&gRandoRun, "");
    CHECK(rando_run_finish());
    CHECK_STR(read_slot(2), "layout=2\nseed=22222\nsettings=222580\nextras=1\nlooks=2,1,0,1,3\n");
    char longest[600];
    memset(longest, 'x', sizeof(longest) - 1);
    longest[599] = '\0';
    rando_run_play_as(&gRandoRun, longest);
    CHECK_EQ(strlen(gRandoRun.character), sizeof(gRandoRun.character) - 1);
    CHECK(rando_run_finish());
    CHECK(rando_run_continue(2));
    CHECK_EQ(strlen(gRandoRun.character), sizeof(gRandoRun.character) - 1);

    /* while another program holds the file, it isn't lost */
    CHECK(rando_run_continue(4));
    FILE *held = open_slot(4, L"rb");
    rando_run_beat();
    rando_run_flush();
    CHECK_EQ(rando_run_finish(), 0);
    CHECK_STR(read_slot(4), four);
    fclose(held);
    for (int i = 0; i < 61; i++) rando_run_flush();
    CHECK(strstr(read_slot(4), "\nbeaten=1\n") != NULL);
    CHECK(rando_run_finish());

    /* a new run in the same slot starts over, even from a copy of a beaten one */
    two = gRandoRun;
    two.slot = 2;
    CHECK(rando_run_start(&two));
    CHECK_EQ(gRandoRun.beaten, 0);
    CHECK(strstr(read_slot(2), "beaten") == NULL);

    /* files that can't be used are refused and kept */
    refuses("a newer layout", "layout=3\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\nvisits=\nnew=1\n");
    refuses("no layout", "layout=0\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\n");
    refuses("nothing in it", "");
    refuses("no seed", "layout=1\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\nvisits=\n");
    refuses("a bad seed", "layout=1\nseed=100000\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\nvisits=\n");
    refuses("bad settings", "layout=1\nseed=5\nsettings=262143\nextras=3\nlooks=0,0,0,0,0\nvisits=\n");
    refuses("bad extras", "layout=1\nseed=5\nsettings=74606\nextras=128\nlooks=0,0,0,0,0\nvisits=\n");
    refuses("bad looks", "layout=1\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,7\nvisits=\n");
    refuses("a cut off end", "layout=1\nseed=5\nsettings=74606\nextras=3\n");

    /* Windows line endings, from someone's text editor, and the visits that older versions counted */
    write_slot(3, "layout=1\r\nseed=5\r\nsettings=74606\r\nextras=3\r\nlooks=0,0,0,0,0\r\nvisits=9:4\r\n");
    CHECK(rando_run_continue(3));
    CHECK_EQ(gRandoRun.seed, 5);
    CHECK_EQ(gRandoRun.layout, 1); /* it keeps the places it started with */

    struct RandoLooks looks;
    CHECK(rando_looks_parse("2,2,1,1,3", &looks));
    CHECK_EQ(looks.stars, 3);
    CHECK_EQ(rando_looks_parse("2,2,1,1", &looks), 0);
    CHECK_EQ(rando_looks_parse("3,2,1,1,3", &looks), 0);
    CHECK_EQ(rando_looks_parse("2,2,1,1,3,1", &looks), 0);

    /* no folder to write to */
    rando_run_set_folder("Z:/does/not/exist");
    CHECK_EQ(rando_run_start(&run), 0);
    return check_report("run");
}
