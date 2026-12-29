#include "rando_address.h"
#include "rando_rng.h"

static const struct {
    u32 id, count, address;
} sRows[] = {
#include "rando_addresses.h"
};

u32 rando_object_address(u32 id) {
    for (u32 i = 0; i < sizeof(sRows) / sizeof(sRows[0]); i++) {
        u32 index = id - sRows[i].id;
        if (index < sRows[i].count) {
            return sRows[i].address + index * (id >> 28 == RANDO_ID_MACRO ? 10 : 28);
        }
    }
    return 0;
}

u32 rando_object_seed(int layout, u32 seed, u32 id, u32 address) {
    return layout == 1 ? rando_hash(seed, id) : seed + address / 4;
}
