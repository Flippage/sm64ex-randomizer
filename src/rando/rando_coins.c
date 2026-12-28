#include "rando_coins.h"
#include "rando_progress.h"
#include "rando_run.h"

#include "behavior_data.h"
#include "course_table.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "game/memory.h"
#include "game/object_list_processor.h"
#include "model_ids.h"
#include "sm64.h"

#define MAX_SLOTS 32

static bool sPretendAll;

static u64 mix(u64 hash, u64 value) {
    for (int i = 0; i < 8; i++) {
        hash = (hash ^ (value >> i * 8 & 0xFF)) * 1099511628211ULL;
    }
    return hash != 0 ? hash : 1; /* 0 means no source */
}

static bool collected(u64 source, u8 slot) {
    return sPretendAll || rando_record_has(source, slot);
}

void rando_coin_source(struct Object *obj, s16 area, u32 model, s16 x, s16 y, s16 z, u32 behParams) {
    if (!rando_keep()) return;
    u64 hash = mix(mix(mix(1469598103934665603ULL, gCurrLevelNum), area), model);
    hash = mix(mix(mix(hash, (u16) x), (u16) y), (u16) z);
    /* The second byte changes as things are collected or killed on this visit. */
    hash = mix(hash, behParams & 0xFFFF00FF);
    /* A level can list the same thing twice in one spot. */
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        const struct Object *other = &gObjectPool[i];
        if ((other->activeFlags & ACTIVE_FLAG_ACTIVE) && other->coinSource == hash && other != obj) {
            hash = mix(hash, 2);
            i = -1;
        }
    }
    obj->coinSource = hash;
}

void rando_coin_inherit(struct Object *child, struct Object *maker) {
    const BehaviorScript *behavior = maker->behavior;
    if (maker->coinSource == 0) return;
    child->coinSource = maker->coinSource;
    child->coinInherited = true;
    /* These boxes' coins are made by a helper that's gone when the coins start. */
    child->coinSlots = behavior == segmented_to_virtual(bhvThreeCoinsSpawn) ? 3
                       : behavior == segmented_to_virtual(bhvTenCoinsSpawn) ? 10 : 1;
}

void rando_coin_sibling(struct Object *child, u32 number) {
    if (child->coinSource != 0) child->coinSource = mix(child->coinSource, number);
}

/* A coin lying around from the same source. */
static bool is_out(u64 source, u8 slot) {
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        const struct Object *coin = &gObjectPool[i];
        if ((coin->activeFlags & ACTIVE_FLAG_ACTIVE) && coin->coinValue != 0 && coin->coinSource == source
            && coin->coinSlot == slot) return true;
    }
    return false;
}

void rando_coin_drop_exact(struct Object *from, struct Object *coin, s32 value, s32 slot) {
    if (from->coinSource == 0) return;
    coin->coinSource = from->coinSource;
    coin->coinSlot = slot;
    coin->coinSlots = 1;
    coin->coinValue = value;
    coin->coinInherited = false;
}

bool rando_coin_drop_part(struct Object *from, struct Object *coin, s32 value, s32 first, s32 slots) {
    if (from->coinSource == 0) return true;
    for (int wanted = 0; wanted < 2; wanted++) {
        for (s32 slot = first; slot < first + slots; slot++) {
            if (collected(from->coinSource, slot) == wanted && !is_out(from->coinSource, slot)) {
                rando_coin_drop_exact(from, coin, value, slot);
                return true;
            }
        }
    }
    coin->activeFlags = ACTIVE_FLAG_DEACTIVATED;
    return false;
}

bool rando_coin_drop(struct Object *from, struct Object *coin, s32 value, s32 slots) {
    return rando_coin_drop_part(from, coin, value, 0, slots);
}

void rando_coin_drop_five(struct Object *from, struct Object *coin) {
    if (from->coinSource == 0) return;
    rando_coin_drop_exact(from, coin, 5, 0);
    coin->coinSlots = 5;
}

u32 rando_coin_mask(struct Object *from, s32 slots) {
    u32 mask = 0;
    for (s32 slot = 0; from->coinSource != 0 && slot < slots && slot < MAX_SLOTS; slot++) {
        if (collected(from->coinSource, slot)) mask |= 1u << slot;
    }
    return mask;
}

void rando_coin_mark(struct Object *coin, s32 value) {
    if (coin->coinSource == 0) return;
    coin->coinValue = value;
    coin->coinSpent = collected(coin->coinSource, coin->coinSlot);
    if (coin->coinSpent) {
        coin->header.gfx.sharedChild = gLoadedGraphNodes[value >= 5 ? MODEL_SPENT_BLUE_COIN : MODEL_SPENT_COIN];
    }
}

bool rando_coin_collect(struct Object *coin) {
    s32 value = coin->oDamageOrCoinValue;
    if (coin->coinSource == 0 || gCurrDemoInput != NULL) return true; /* the title screen's demos save nothing */
    if (coin->coinSpent || collected(coin->coinSource, coin->coinSlot)) return false;
    if (coin->coinSlots == 5 && value == 5) {
        for (int slot = 0; slot < 5; slot++) rando_record_add(coin->coinSource, slot, gCurrCourseNum, 1, 0);
        return true;
    }
    return rando_record_add(coin->coinSource, coin->coinSlot, gCurrCourseNum, value, 0);
}

bool rando_coin_stays(struct Object *obj) {
    return (obj->coinValue != 0 && obj->coinSource != 0 && collected(obj->coinSource, obj->coinSlot))
           || (obj->behavior == segmented_to_virtual(bhvHiddenStarTrigger) && rando_secret_collected(obj));
}

void rando_coin_restore_count(void) {
    s32 total = rando_coin_total(gCurrCourseNum);
    if (!rando_keep() || gCurrCourseNum <= COURSE_NONE || gCurrCourseNum > COURSE_MAX) return;
    if (gMarioState->numCoins < total) {
        gMarioState->numCoins = total;
        gHudDisplay.coins = total;
    }
}

void rando_coin_pretend_all(void) {
    sPretendAll = true;
}

s32 rando_red_coins_collected(void) {
    s32 count = sPretendAll ? 8 : rando_red_coin_count(gCurrCourseNum);
    return count < 8 ? count : 8;
}

bool rando_secret_collected(struct Object *trigger) {
    return rando_keep() && collected(trigger->randoId, trigger->header.gfx.unk18);
}

void rando_secret_collect(struct Object *trigger) {
    if (!rando_keep() || gCurrDemoInput != NULL) return;
    rando_record_add(trigger->randoId, trigger->header.gfx.unk18, gCurrCourseNum, 0, RANDO_RECORD_SECRET);
}

s32 rando_secrets_count(s32 course, s32 area) {
    s32 count = sPretendAll ? 5 : rando_secret_count(course, area);
    return count < 5 ? count : 5;
}
