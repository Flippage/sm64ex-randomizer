#ifndef RANDO_ADDRESS_H
#define RANDO_ADDRESS_H

#include <PR/ultratypes.h>

/* 1.1.2 gives every object its own random numbers from the seed and the object's place in memory. */

/* That place for one of our numbers (rando_rng.h), or 0 when 1.1.2 has none. */
u32 rando_object_address(u32 id);
/* Layout 1 is from before the places matched 1.1.2. */
u32 rando_object_seed(int layout, u32 seed, u32 id, u32 address);

#endif
