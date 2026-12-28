#ifndef RANDO_SPENT_H
#define RANDO_SPENT_H

#include <stdbool.h>
#include "types.h"

/* With Keep progress on, whether an object has nothing left to give: every coin or the star it holds is
   collected. Such an object is drawn in grey. Coins and stars have grey models of their own. */
bool rando_spent(struct Object *obj);

#endif
