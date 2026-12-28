#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "sm64.h"
#include "rando_coins.h"
#include "rando_dump.h"
#include "rando_launch.h"
#include "rando_place.h"
#include "rando_rng.h"
#include "rando_run.h"
#include "rando_warps.h"

#include "behavior_data.h"
#include "course_table.h"
#include "engine/level_script.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/camera.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "game/mario.h"
#include "game/object_helpers.h"
#include "game/object_list_processor.h"
#include "game/spawn_object.h"
#include "level_table.h"
#include "levels/scripts.h"
#include "model_ids.h"
#include "pc/cliopts.h"

#define MAX_LEVELS 40

bool gRandoDumping;
static FILE *sOut;
static bool sQuiet;
static unsigned long sSeed, sLastSeed;
static int sLevels[MAX_LEVELS], sNumLevels, sLevelIndex;

#ifdef _WIN32
/* Tests run without anyone watching, so say where it crashed and stop. "nm" on the exe names the place. */
static LONG WINAPI say_where_it_crashed(EXCEPTION_POINTERS *info) {
    fprintf(stderr, "crashed at %p, seed %lu level %d area %d object %u\n", info->ExceptionRecord->ExceptionAddress,
            sSeed, gCurrLevelNum, gCurrAreaIndex, gCurrentObject == NULL ? 0 : gCurrentObject->randoId);
    fflush(stderr);
    _exit(3);
}
#endif

void rando_dump_prepare(void) {
    u32 seed, settings, extras;
    char *text = gCLIOpts.DumpLevels, *end;

    if (rando_code_parse(gCLIOpts.NewCode, &seed, &settings, &extras) != RANDO_CODE_OK
        || sscanf(gCLIOpts.DumpSeeds, "%lu-%lu", &sSeed, &sLastSeed) != 2 || sLastSeed > RANDO_SEED_MAX) {
        fprintf(stderr, "--dump-layout FILE needs --new CODE, --seed-range A-B and --levels L1,L2\n");
        exit(2);
    }
    rando_settings_unpack(settings, &gRandoRun.settings);
    gRandoRun.extras = extras;
    gRandoRun.slot = 1;
    while (sNumLevels < MAX_LEVELS) {
        long level = strtol(text, &end, 10);
        if (end == text || level < LEVEL_MIN || level > LEVEL_MAX) {
            fprintf(stderr, "bad --levels\n");
            exit(2);
        }
        sLevels[sNumLevels++] = level;
        if (*end != ',') break;
        text = end + 1;
    }
    sOut = fopen(gCLIOpts.DumpFile, "w");
    if (sOut == NULL) {
        perror(gCLIOpts.DumpFile);
        exit(2);
    }
#ifdef _WIN32
    SetUnhandledExceptionFilter(say_where_it_crashed);
#endif
    /* Some objects ask where the camera is. */
    static struct Camera camera;
    gCamera = &camera;
    sLevelIndex = -1;
    if (gCLIOpts.DumpCollected) {
        rando_coin_pretend_all();
    }
    gRandoDumping = true;
}

void rando_dump_run(void) {
    struct LevelCommand *cmd = segmented_to_virtual(level_main_scripts_entry);
    while (true) {
        config_gfx_pool();
        cmd = level_script_step(cmd);
        gGlobalTimer++;
    }
}

s32 rando_dump_next_level(void) {
    if (++sLevelIndex == sNumLevels) {
        sLevelIndex = 0;
        if (sSeed++ >= sLastSeed) {
            /* The last line tells a finished file from one that stopped halfway. */
            int failed = fprintf(sOut, "end\n") < 0;
            failed |= fclose(sOut) != 0;
            exit(failed ? 1 : 0);
        }
    }
    gRandoRun.seed = sSeed;
    rando_warps_init(gRandoRun.seed, &gRandoRun.settings);
    gCurrActNum = 1 + sSeed % 6;
    return sLevels[sLevelIndex];
}

/* Where each star would go if something in this area released it. */
static void place_released_stars(Vec3f spots[7]) {
    s32 star;
    for (star = 0; star < 7; star++) {
        struct Object *obj = spawn_object_abs_with_rot(&gMacroObjectDefaultParent, 0, MODEL_STAR, bhvStarSpawnCoordinates,
                                                       0, 0, 0, 0, 0, 0);
        obj->oBehParams = star << 24;
        rando_place_star(obj, rando_hash(gCurrAreaIndex, star));
        vec3f_copy(spots[star], &obj->oHomeX);
        obj_mark_for_deletion(obj);
    }
}

/* Friends release a star at different moments, standing in different places. It must go to the same spot. */
static void dump_released_stars(void) {
    Vec3f first[7], later[7];
    s32 i;
    if (gCurrCourseNum < COURSE_BOB || gCurrCourseNum > COURSE_RR) return;
    place_released_stars(first);
    sQuiet = true;
    for (i = 0; i < 45; i++) {
        /* Somewhere else, where other platforms are close */
        gMarioState->pos[0] = gMarioObject->oPosX = first[i / 7 % 7][0];
        gMarioState->pos[1] = gMarioObject->oPosY = first[i / 7 % 7][1] + 200.0f;
        gMarioState->pos[2] = gMarioObject->oPosZ = first[i / 7 % 7][2];
        gMarioState->health = 0x880;
        area_update_objects();
    }
    place_released_stars(later);
    sQuiet = false;
    for (i = 0; i < 7; i++) {
        if (first[i][0] != later[i][0] || first[i][1] != later[i][1] || first[i][2] != later[i][2]) {
            fprintf(stderr, "star moved: seed %lu level %d area %d star %d\n", sSeed, gCurrLevelNum, gCurrAreaIndex, i);
        }
    }
}

/* The level's script has run, so all its areas are ready to load. */
s32 rando_dump_level(void) {
    s32 i;
    for (i = 1; i < 8; i++) {
        if (gAreaData[i].unk04 == NULL) continue;
        gMarioSpawnInfo->areaIndex = i;
        load_mario_area();
        init_mario();
        /* The second step is for objects whose maker runs after them. */
        area_update_objects();
        area_update_objects();
        dump_released_stars();
        unload_mario_area();
        clear_objects();
    }
    return gCurrLevelNum;
}

void rando_dump_spot(struct Object *obj, u32 id, f32 x, f32 y, f32 z, u32 tries) {
    struct Surface *floor;
    char floorText[16] = "none";
    if (sQuiet) return;
    f32 height = find_floor(x, y, z, &floor);
    if (floor != NULL) snprintf(floorText, sizeof(floorText), "%d", (int) height);
    fprintf(sOut, "%lu %d %d %d %u %d %d %d %d %u %s %llx %llx\n", sSeed, gCurrLevelNum, gCurrAreaIndex, gCurrActNum,
            id, (int) x, (int) y, (int) z, (u16) obj->oFaceAngleYaw, tries,
            floorText, (unsigned long long) (uintptr_t) obj->behavior, (unsigned long long) obj->coinSource);
}

void rando_dump_object(struct Object *obj, u32 tries) {
    rando_dump_spot(obj, obj->randoId, obj->oPosX, obj->oPosY, obj->oPosZ, tries);
}
