#ifndef RANDO_WARPS_H
#define RANDO_WARPS_H

#include "rando_settings.h"

/* Doors and other places that need stars. */
enum StarReq {
    STAR_REQ_WF,
    STAR_REQ_PSS,
    STAR_REQ_JRB,
    STAR_REQ_CCM,
    STAR_REQ_BITDW,
    STAR_REQ_BASEMENT,
    STAR_REQ_BBH,
    STAR_REQ_TOTWC,
    STAR_REQ_HMC,
    STAR_REQ_DDD,
    STAR_REQ_SL,
    STAR_REQ_THI,
    STAR_REQ_TIPPY,
    STAR_REQ_UPSTAIRS,
    STAR_REQ_BITS,
    STAR_REQ_MAX
};

#define WARP_DESTINATION_COUNT 37

/* Where leaving a level puts Mario in the castle. */
struct RandoExit {
    u8 level;
    u8 area;
    u8 starNode;
    u8 deathNode;
};

/* The level each level's usual entrance leads to. 0 where there is no entrance. */
extern u8 gWarpDestinations[WARP_DESTINATION_COUNT];
extern u8 gRequiredStars[STAR_REQ_MAX];
/* By the level whose entrance it is. */
extern const struct RandoExit gRandoExits[WARP_DESTINATION_COUNT];

void rando_warps_init(u32 seed, const struct RandoSettings *settings);
/* The level whose usual entrance leads to this level, or 0. */
u8 rando_entrance_of(u32 level);

#endif
