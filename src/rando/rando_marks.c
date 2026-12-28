#include "sm64.h"
#include "rando_marks.h"

#include "behavior_data.h"
#include "course_table.h"
#include "engine/behavior_script.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/behavior_actions.h"
#include "game/obj_behaviors.h"
#include "game/object_helpers.h"
#include "game/object_list_processor.h"
#include "model_ids.h"

void spawn_marker_sparkle(f32 side, f32 low, f32 height) {
    struct Object *sparkle = spawn_object(gCurrentObject, MODEL_SPARKLES, bhvCoinSparkles);
    sparkle->oPosX += random_float() * 2.0f * side - side;
    sparkle->oPosY += low + random_float() * height;
    sparkle->oPosZ += random_float() * 2.0f * side - side;
}

void spawn_star_number(s32 star) {
    if (gCurrCourseNum >= COURSE_BOB && gCurrCourseNum <= COURSE_RR) {
        struct Object *number = spawn_orange_number(star + 1, 0, 0, 0);
        if (number != NULL) {
            number->oOrangeNumType = ORANGE_NUM_STAR;
        }
    }
}

void delete_star_number(struct Object *star) {
    s32 i;
    for (i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        struct Object *obj = &gObjectPool[i];
        if ((obj->activeFlags & ACTIVE_FLAG_ACTIVE) && obj->parentObj == star && obj_has_behavior(obj, bhvOrangeNumber)
            && obj->oOrangeNumType == ORANGE_NUM_STAR) {
            obj_mark_for_deletion(obj);
        }
    }
}
