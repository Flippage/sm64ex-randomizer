#include "rando_spent.h"
#include "rando_coins.h"
#include "rando_run.h"

#include "behavior_data.h"
#include "course_table.h"
#include "dialog_ids.h"
#include "game/area.h"
#include "game/object_list_processor.h"
#include "game/save_file.h"
#include "level_table.h"
#include "object_constants.h"
#include "object_fields.h"
#include "sm64.h"

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
#define IS(bhv) (obj->behavior == segmented_to_virtual(bhv))

/* What always has the same number of coins. */
static const struct { const BehaviorScript *behavior; u8 coins; } sCoins[] = {
    { bhvBobomb, 1 },          { bhvBreakableBoxSmall, 3 }, { bhvChuckya, 5 },           { bhvEnemyLakitu, 5 },
    { bhvFlyGuy, 2 },          { bhvFlyingBookend, 1 },     { bhvBoo, 1 },               { bhvGhostHuntBoo, 1 },
    { bhvMerryGoRoundBoo, 1 }, { bhvJumpingBox, 5 },        { bhvMoneybag, 5 },          { bhvMoneybagHidden, 5 },
    { bhvMoneybagHiddenRando, 5 }, { bhvMrBlizzard, 3 },    { bhvPiranhaPlant, 1 },      { bhvPokey, 1 },
    { bhvScuttlebug, 3 },      { bhvScuttlebugNoRando, 3 }, { bhvSkeeter, 3 },           { bhvSmallBully, 1 },
    { bhvSmallChillBully, 1 }, { bhvSmallWhomp, 10 },       { bhvSnufit, 2 },            { bhvSpindrift, 3 },
    { bhvSwoop, 1 },           { bhvLllBowserPuzzle, 5 },
    { bhvBobombRespawn, 1 },   { bhvBreakableBoxSmallRespawn, 3 },
};

/* What gives the star that its first parameter names. */
static const BehaviorScript *const sStarGivers[] = {
    bhvKingBobomb,      bhvWhompKingBoss, bhvBigBully,       bhvBigBullyWithMinions, bhvBigChillBully,
    bhvTuxiesMother,    bhvEyerokBoss,    bhvSnowmansHead,   bhvWigglerHead,         bhvRacingPenguin,
    bhvUkikiCage,       bhvMantaRay,      bhvGhostHuntBigBoo, bhvMerryGoRoundBigBoo, bhvBalconyBigBoo,
    bhvTreasureChests,  bhvTreasureChestsJrb,
};

/* Pieces that belong to the object that made them. */
static const BehaviorScript *const sParts[] = {
    bhvPokeyBodyPart, bhvLllBowserPuzzlePiece, bhvWigglerBody, bhvEyerokHand, bhvMrIBody,
    bhvTreasureChestBottom, bhvTreasureChestTop,
};

static bool any(struct Object *obj, const BehaviorScript *const *list, u32 length) {
    for (u32 i = 0; i < length; i++) {
        if (IS(list[i])) return true;
    }
    return false;
}

static bool has_star(s32 course, s32 star) {
    return course >= COURSE_MIN && (save_file_get_star_flags(gCurrSaveFileNum - 1, course - 1) & 1 << star) != 0;
}

/* How many coins an object gives in all, or 0. */
static s32 coins_of(struct Object *obj) {
    s32 kind = obj->oBehParams2ndByte;
    for (u32 i = 0; i < LENGTH(sCoins); i++) {
        if (IS(sCoins[i].behavior)) return sCoins[i].coins;
    }
    if (IS(bhvBreakableBox) || IS(bhvHiddenObject)) return kind == 1 ? 3 : kind == 2 ? 5 : 0;
    if (IS(bhvExclamationBox)) return kind == 4 ? 1 : kind == 5 ? 3 : kind == 6 ? 10 : 0;
    if (IS(bhvGoomba) || IS(bhvGoombaTriplet)) return (kind & GOOMBA_BP_SIZE_MASK) == GOOMBA_SIZE_HUGE ? 5 : 1;
    if (IS(bhvFirePiranhaPlant)) return (u16)(obj->oBehParams >> 16) != 0 ? 2 : 1;
    if (IS(bhvWoodenPost)) return obj->oBehParams & WOODEN_POST_BP_NO_COINS_MASK ? 0 : 5;
    if (IS(bhvKoopa)) return kind < KOOPA_BP_KOOPA_THE_QUICK_BASE || kind >= KOOPA_BP_TINY ? 1 : 0;
    if (IS(bhvMrI)) return kind == 0 ? 1 : 0;
    return 0;
}

/* Which star of this course an object gives, or -1. */
static s32 star_of(struct Object *obj) {
    s32 kind = obj->oBehParams2ndByte;
    if (IS(bhvExclamationBox)) return kind == 8 ? 0 : kind >= 10 && kind <= 14 ? kind - 9 : -1;
    if (IS(bhvTreasureChestsShip)) return 0;
    if ((IS(bhvSmallPenguin) || IS(bhvPenguinBaby)) && gCurrLevelNum == LEVEL_CCM) return 1;
    if (any(obj, sStarGivers, LENGTH(sStarGivers)) || ((IS(bhvUnagi) || IS(bhvKlepto)) && kind == 1)
        || (IS(bhvMrI) && kind != 0)
        || (IS(bhvKoopa) && kind >= KOOPA_BP_KOOPA_THE_QUICK_BASE && kind < KOOPA_BP_TINY)) {
        return obj->oBehParams >> 24 & 0xFF;
    }
    return -1;
}

static bool blue_coins_collected(void) {
    s32 found = 0;
    for (s32 i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        struct Object *obj = &gObjectPool[i];
        if (!(obj->activeFlags & ACTIVE_FLAG_ACTIVE) || !IS(bhvHiddenBlueCoin)) continue;
        if (rando_coin_mask(obj, 1) == 0) return false;
        found++;
    }
    return found > 0;
}

bool rando_spent(struct Object *obj) {
    if (!rando_keep()) return false;
    for (s32 depth = 0; depth < 3 && obj->parentObj != NULL && any(obj, sParts, LENGTH(sParts)); depth++) {
        obj = obj->parentObj;
    }

    /* Two coins each, and a star for all five. */
    if (IS(bhvFirePiranhaPlantStar)) {
        return obj->coinSource != 0 && rando_coin_mask(obj, 2) == 3 && has_star(gCurrCourseNum, obj->oBehParams >> 24 & 0xFF);
    }

    s32 coins = coins_of(obj), star = star_of(obj);
    if (coins != 0 && obj->coinSource == 0) return false;
    if (coins != 0) return rando_coin_mask(obj, coins) == (1u << coins) - 1;
    if (star >= 0) return has_star(gCurrCourseNum, star);

    if (IS(bhvBlueCoinSwitch)) return blue_coins_collected();
    if (IS(bhvBobombBuddyOpensCannon)) return save_file_is_cannon_unlocked();
    if (IS(bhvBowser)) {
        return (gCurrLevelNum == LEVEL_BOWSER_1 && (save_file_get_flags() & (SAVE_FLAG_HAVE_KEY_1 | SAVE_FLAG_UNLOCKED_BASEMENT_DOOR)))
               || (gCurrLevelNum == LEVEL_BOWSER_2 && (save_file_get_flags() & (SAVE_FLAG_HAVE_KEY_2 | SAVE_FLAG_UNLOCKED_UPSTAIRS_DOOR)));
    }
    if (IS(bhvToadMessage)) { /* what the Toads with a star say once they have given it */
        return obj->oToadMessageDialogId == DIALOG_154 || obj->oToadMessageDialogId == DIALOG_155
               || obj->oToadMessageDialogId == DIALOG_156;
    }
    return false;
}
