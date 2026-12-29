#include "check.h"
#include "rando/rando_address.h"
#include "rando/rando_rng.h"

int main(void) {
    /* read from the running ROM: SM64 Randomizer 1.1.2 */
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_LEVEL, 9, 1, 0)), 0x802C143C);
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_LEVEL, 12, 1, 1)), 0x802C186C); /* its lists are in another order */
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_LEVEL, 4, 1, 34)), 0x802C1200);
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_LEVEL, 36, 4, 2)), 0x802C13C4);
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_MACRO, 22, 2, 1)), 0x802C2D40);

    /* the first after a list, the special objects, objects made by others and none at all */
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_MACRO, 9, 1, 88)), 0);
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_LEVEL, 12, 1, 67)), 0); /* not in 1.1.2 */
    CHECK_EQ(rando_object_address(rando_object_id(RANDO_ID_SPECIAL, 9, 1, 0)), 0);
    CHECK_EQ(rando_object_address(rando_child_id(rando_object_id(RANDO_ID_LEVEL, 9, 1, 0), 1)), 0);
    CHECK_EQ(rando_object_address(0), 0);

    int found = 0;
    for (int kind = RANDO_ID_LEVEL; kind <= RANDO_ID_SPECIAL; kind++) {
        for (int level = 0; level < 39; level++) {
            for (int area = 0; area < 9; area++) {
                for (int index = 0; index < 256; index++) {
                    found += rando_object_address(rando_object_id(kind, level, area, index)) != 0;
                }
            }
        }
    }
    CHECK_EQ(found, 881 + 1528);

    /* runs from before keep their places; new ones are as in 1.1.2, where big sums wrap around */
    CHECK_EQ(rando_object_seed(1, 12345, 77, 0x802C143C), rando_hash(12345, 77));
    CHECK_EQ(rando_object_seed(2, 12345, 77, 0x802C143C), 12345 + 0x802C143C / 4);
    CHECK_EQ(rando_object_seed(2, 99999, 77, (u32) (-1000 * 4)), 99999 + 0x3FFFFC18);
    CHECK_EQ(rando_object_seed(2, 5, 0, 0), 5);
    return check_report("address");
}
