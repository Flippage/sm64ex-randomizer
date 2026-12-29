#include "check.h"
#include "sm64.h"
#include "rando/rando_coins.h"
#include "rando/rando_progress.h"
#include "rando/rando_run.h"
#include "behavior_data.h"
#include "game/area.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"
#include "model_ids.h"
#include "course_table.h"

/* The parts of the game that coins need. */
struct Object gObjectPool[OBJECT_POOL_CAPACITY];
static struct GraphNode sNodes[256];
struct GraphNode *sNodePointers[256];
struct GraphNode **gLoadedGraphNodes = sNodePointers;
struct DemoInput *gCurrDemoInput;
struct MarioState gMarioStates[1], *gMarioState = gMarioStates;
struct HudDisplay gHudDisplay;
s16 gCurrCourseNum = COURSE_BOB, gCurrLevelNum = 9;
const BehaviorScript bhvThreeCoinsSpawn[1], bhvTenCoinsSpawn[1], bhvGoomba[1], bhvHiddenStarTrigger[1];

void *segmented_to_virtual(const void *addr) { return (void *) addr; }

static int sNext;

static void start(u32 extras) {
    memset(gObjectPool, 0, sizeof(gObjectPool));
    memset(gMarioStates, 0, sizeof(gMarioStates));
    memset(&gHudDisplay, 0, sizeof(gHudDisplay));
    sNext = 0;
    gRandoRun.extras = extras;
    for (int i = 0; i < 256; i++) sNodePointers[i] = &sNodes[i];
}

/* A new game: nothing collected. */
static void fresh(void) {
    start(RANDO_EXTRA_KEEP);
    rando_progress_clear(gRandoRun.slot);
}

/* The level loads again. */
static void reload(void) { start(gRandoRun.extras); }

static struct Object *make(void) {
    struct Object *obj = &gObjectPool[sNext++];
    memset(obj, 0, sizeof(*obj));
    obj->activeFlags = ACTIVE_FLAG_ACTIVE;
    return obj;
}

static struct Object *placed(u32 randoId) {
    struct Object *obj = make();
    obj->randoId = randoId;
    rando_coin_source(obj);
    return obj;
}

static struct Object *child(struct Object *maker) {
    struct Object *obj = make();
    rando_coin_inherit(obj, maker);
    return obj;
}

static bool take(struct Object *coin, s32 value) {
    coin->oDamageOrCoinValue = value;
    bool counts = rando_coin_collect(coin);
    coin->activeFlags = 0;
    return counts;
}

/* Jolly Roger Bay has two rings of coins in one spot, so only their numbers tell them apart. */
static void every_object_has_its_own(void) {
    fresh();
    u64 a = placed(1)->coinSource, b = placed(2)->coinSource;
    CHECK(a != 0 && b != 0 && a != b);
    reload();
    CHECK(placed(2)->coinSource == b); /* without the first one, which may not come back */
    CHECK(placed(1)->coinSource == a);
}

static void placed_coin_stays_collected(void) {
    fresh();
    struct Object *coin = placed(1);
    rando_coin_mark(coin, 1);
    CHECK(!coin->coinSpent && !rando_coin_stays(coin));
    CHECK(take(coin, 1));
    CHECK(rando_coin_stays(coin));
    CHECK(!take(coin, 1));
    reload();
    coin = placed(1);
    rando_coin_mark(coin, 1);
    CHECK(coin->coinSpent);
    CHECK(coin->header.gfx.sharedChild == &sNodes[MODEL_SPENT_COIN]);
    CHECK(!take(coin, 1));
    CHECK_EQ(rando_coin_total(COURSE_BOB), 1);
    coin = placed(2);
    CHECK(take(coin, 5));
    rando_coin_mark(coin, 5);
    CHECK(coin->header.gfx.sharedChild == &sNodes[MODEL_SPENT_BLUE_COIN]);
}

static void enemy_gives_each_coin_once(void) {
    fresh();
    struct Object *enemy = placed(1), *coin[4];
    for (int i = 0; i < 3; i++) CHECK(rando_coin_drop(enemy, coin[i] = child(enemy), 1, 3));
    CHECK(!rando_coin_drop(enemy, coin[3] = child(enemy), 1, 3)); /* all three are out */
    CHECK_EQ(coin[3]->activeFlags, 0);
    CHECK(take(coin[1], 1));
    reload();
    /* Two are left, and come before the grey one. */
    enemy = placed(1);
    for (int i = 0; i < 3; i++) {
        rando_coin_drop(enemy, coin[i] = child(enemy), 1, 3);
        rando_coin_mark(coin[i], 1);
        CHECK_EQ(coin[i]->coinSpent, i == 2);
        CHECK_EQ(take(coin[i], 1), i != 2);
    }
    CHECK_EQ(rando_coin_total(COURSE_BOB), 3);
}

/* Boxes make a helper object that makes the coins, and both may be gone before the coins start. */
static void box_coins(void) {
    fresh();
    struct Object *box = placed(1), *helper = child(box), *coins[10];
    helper->behavior = bhvTenCoinsSpawn;
    for (int i = 0; i < 10; i++) coins[i] = child(helper);
    memset(box, 0, sizeof(*box));
    memset(helper, 0, sizeof(*helper));
    for (int i = 0; i < 10; i++) {
        CHECK(coins[i]->coinInherited);
        CHECK(rando_coin_drop(coins[i], coins[i], 1, coins[i]->coinSlots));
    }
    for (int i = 0; i < 10; i++) CHECK(take(coins[i], 1));
}

static void siblings_have_their_own(void) {
    fresh();
    struct Object *spawner = placed(1), *a = child(spawner), *b = child(spawner);
    rando_coin_sibling(a, 0);
    rando_coin_sibling(b, 1);
    struct Object *coinA = child(a), *coinB = child(b);
    CHECK(rando_coin_drop(a, coinA, 1, 1) && rando_coin_drop(b, coinB, 1, 1));
    CHECK(take(coinA, 1) && take(coinB, 1));
}

/* Trios of ghosts and goombas are often next to each other in a level's list. */
static void neighbours_children_differ(void) {
    fresh();
    u64 sources[16];
    int count = 0;
    for (u32 maker = 0x11A10004; maker < 0x11A10008; maker++) {
        struct Object *spawner = placed(maker);
        sources[count++] = spawner->coinSource;
        for (u32 i = 0; i < 3; i++) {
            struct Object *one = child(spawner);
            rando_coin_sibling(one, i);
            sources[count++] = one->coinSource;
        }
    }
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < i; j++) CHECK(sources[i] != sources[j]);
    }
}

static void five_in_one(void) {
    fresh();
    struct Object *goomba = placed(1), *coin = child(goomba);
    rando_coin_drop_five(goomba, coin);
    CHECK(take(coin, 5));
    CHECK_EQ(rando_coin_mask(goomba, 5), 0x1F);
    CHECK_EQ(rando_coin_total(COURSE_BOB), 5);
    rando_coin_drop_five(goomba, coin = child(goomba));
    rando_coin_mark(coin, 5);
    CHECK(coin->coinSpent && !take(coin, 5));
    CHECK_EQ(rando_coin_total(COURSE_BOB), 5);
}

static void red_coins_counted(void) {
    fresh();
    for (int i = 0; i < 9; i++) {
        CHECK_EQ(rando_red_coins_collected(), i > 8 ? 8 : i);
        CHECK(take(placed(i + 1), 2));
    }
    CHECK_EQ(rando_red_coins_collected(), 8);
    gCurrCourseNum = COURSE_WF;
    CHECK_EQ(rando_red_coins_collected(), 0);
    gCurrCourseNum = COURSE_BOB;
}

/* The title screen's demos show the player's file, but it isn't the player who collects. */
static void demos_save_nothing(void) {
    fresh();
    struct Object *coin = placed(1);
    rando_coin_mark(coin, 1);
    gCurrDemoInput = (struct DemoInput *) &gCurrDemoInput;
    coin->oDamageOrCoinValue = 1;
    CHECK(rando_coin_collect(coin));
    rando_secret_collect(coin);
    gCurrDemoInput = NULL;
    CHECK_EQ(rando_coin_total(gCurrCourseNum), 0);
    CHECK_EQ(rando_secret_count(gCurrCourseNum, 0), 0);
    CHECK(rando_coin_collect(coin));
    CHECK_EQ(rando_coin_total(gCurrCourseNum), 1);
}

static void counter_restored(void) {
    fresh();
    take(placed(1), 5);
    reload();
    rando_coin_restore_count();
    CHECK_EQ(gMarioStates[0].numCoins, 5);
    CHECK_EQ(gHudDisplay.coins, 5);
    gMarioStates[0].numCoins = 9;
    rando_coin_restore_count();
    CHECK_EQ(gMarioStates[0].numCoins, 9);
    CHECK_EQ(gHudDisplay.coins, 5);
    reload();
    gCurrCourseNum = COURSE_NONE; /* the castle has no counter */
    rando_coin_restore_count();
    CHECK_EQ(gMarioStates[0].numCoins, 0);
    gCurrCourseNum = COURSE_BOB;
}

static void off_changes_nothing(void) {
    fresh();
    take(placed(1), 5);
    start(0);
    struct Object *coin = placed(1);
    CHECK(coin->coinSource == 0);
    rando_coin_mark(coin, 1);
    CHECK(!coin->coinSpent && coin->header.gfx.sharedChild == NULL);
    CHECK(rando_coin_collect(coin) && rando_coin_collect(coin));
    CHECK(!rando_coin_stays(coin));
    for (int i = 0; i < 5; i++) CHECK(rando_coin_drop(coin, child(coin), 1, 1));
    rando_coin_restore_count();
    CHECK_EQ(gMarioStates[0].numCoins, 0);
    CHECK_EQ(rando_coin_total(COURSE_BOB), 5);
}

static struct Object *trigger(u32 id, s16 area) {
    struct Object *obj = make();
    obj->behavior = bhvHiddenStarTrigger;
    obj->randoId = id;
    obj->header.gfx.unk18 = area;
    return obj;
}

static void secrets_kept(void) {
    fresh();
    for (u32 id = 1; id <= 3; id++) {
        struct Object *secret = trigger(id, 1);
        CHECK(!rando_secret_collected(secret) && !rando_coin_stays(secret));
        rando_secret_collect(secret);
        CHECK(rando_secret_collected(secret) && rando_coin_stays(secret));
        CHECK_EQ(rando_secrets_count(COURSE_BOB, 1), id);
    }
    rando_secret_collect(trigger(3, 1)); /* again */
    CHECK_EQ(rando_secrets_count(COURSE_BOB, 1), 3);
    rando_secret_collect(trigger(4, 2));
    CHECK_EQ(rando_secrets_count(COURSE_BOB, 1), 3);
    CHECK_EQ(rando_secrets_count(COURSE_BOB, 2), 1);
    CHECK_EQ(rando_secrets_count(COURSE_WF, 1), 0);
    CHECK_EQ(rando_coin_total(COURSE_BOB), 0);
    CHECK_EQ(rando_red_coin_count(COURSE_BOB), 0);
    rando_record_add(50, 1, COURSE_BOB, 1, 0); /* a coin isn't a secret */
    CHECK_EQ(rando_secrets_count(COURSE_BOB, 1), 3);
    reload();
    CHECK(rando_secret_collected(trigger(2, 1)) && !rando_secret_collected(trigger(5, 1)));

    start(0);
    rando_progress_clear(1);
    struct Object *secret = trigger(1, 1);
    rando_secret_collect(secret);
    CHECK(!rando_secret_collected(secret) && !rando_coin_stays(secret));
    CHECK_EQ(rando_secrets_count(COURSE_BOB, 1), 0);
}

int main(void) {
    gRandoRun.slot = 1;
    rando_run_set_folder("no such folder");
    every_object_has_its_own();
    placed_coin_stays_collected();
    enemy_gives_each_coin_once();
    box_coins();
    siblings_have_their_own();
    neighbours_children_differ();
    five_in_one();
    red_coins_counted();
    counter_restored();
    demos_save_nothing();
    off_changes_nothing();
    secrets_kept();
    return check_report("coins");
}
