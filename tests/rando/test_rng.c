#include "check.h"
#include <PR/ultratypes.h>
#include <stdlib.h>
#include "original/tinymt.inc.c"

#include "rando/rando_rng.h"

static int by_value(const void *a, const void *b) {
    u32 x = *(const u32 *) a, y = *(const u32 *) b;
    return (x > y) - (x < y);
}

int main(void) {
    static const u32 seeds[] = { 0, 1, 12345, 99999, 0xFFFFFFFF };
    for (int s = 0; s < 5; s++) {
        struct original_TINYMT32_T theirs;
        tinymt32_t ours;
        original_tinymt32_init(&theirs, seeds[s]);
        tinymt32_init(&ours, seeds[s]);
        for (int i = 0; i < 100; i++) {
            CHECK_EQ(tinymt32_generate_u32(&ours), original_tinymt32_generate_u32(&theirs));
        }
        for (int i = 0; i < 100; i++) {
            CHECK(tinymt32_generate_float(&ours) == original_tinymt32_generate_float(&theirs));
        }
        CHECK_EQ(random_u16_seeded(seeds[s]), original_random_u16_seeded(seeds[s]));
    }

    /* FNV-1a of eight zero bytes, and of 01 00 00 00 02 00 00 00, worked out separately */
    CHECK_EQ(rando_hash(0, 0), 0x9BE17165);
    CHECK_EQ(rando_hash(1, 2), 0xDED89066);

    /* no two objects of a kind share a number, nor do the kinds */
    static u32 ids[3 * 39 * 9 * 256];
    int n = 0;
    for (int kind = RANDO_ID_LEVEL; kind <= RANDO_ID_SPECIAL; kind++) {
        for (int level = 0; level < 39; level++) {
            for (int area = 0; area < 9; area++) {
                for (int index = 0; index < 256; index++) {
                    ids[n++] = rando_object_id(kind, level, area, index);
                }
            }
        }
    }
    qsort(ids, n, sizeof(ids[0]), by_value);
    CHECK(ids[0] != 0);
    for (int i = 1; i < n; i++) {
        CHECK(ids[i] != ids[i - 1]);
    }

    /* children differ from each other and from their parent */
    u32 parent = rando_object_id(RANDO_ID_LEVEL, 26, 1, 3);
    CHECK(rando_child_id(parent, 0) != parent);
    CHECK(rando_child_id(parent, 0) != rando_child_id(parent, 1));
    CHECK_EQ(rando_child_id(parent, 1), rando_child_id(parent, 1));
    return check_report("rng");
}
