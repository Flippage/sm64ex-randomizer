#include "rando_arms.h"

#include <math.h>
#include <string.h>

#include "mario_animation_ids.h"

#define MARIO_LENGTH 125.0f
#define LONG_LENGTH 175.0f /* from here on they come in all the way */
#define WIDE 48.0f /* with narrower shoulders than this, the arms would end up in the body */
#define TURN (3.14159265f / 180.0f)

enum { SHOULDER = 4, UPPER, FOREARM, RIGHT = 4 };
enum { AS_IS, AT_REST, STANDING }; /* arms at rest come in, and hang straighter too while he stands */

static f32 sShare, sRest[2], sStand[2]; /* now, and the frame before */
static u32 sFrame;
static Mat4 sArm[2], sUpper[2]; /* the shoulder, and the upper arm as it ended up, as seen from the chest */

static s32 kind(s32 anim) {
    switch (anim) {
        case MARIO_ANIM_IDLE_HEAD_LEFT: case MARIO_ANIM_IDLE_HEAD_RIGHT: case MARIO_ANIM_IDLE_HEAD_CENTER:
        case MARIO_ANIM_FIRST_PERSON: case MARIO_ANIM_START_SLEEP_IDLE: case MARIO_ANIM_START_SLEEP_SCRATCH:
        case MARIO_ANIM_STOP_SKID: case MARIO_ANIM_STOP_SLIDE: case MARIO_ANIM_GENERAL_LAND:
        case MARIO_ANIM_LAND_FROM_SINGLE_JUMP: case MARIO_ANIM_LAND_FROM_DOUBLE_JUMP: case MARIO_ANIM_SLIDEFLIP_LAND:
        case MARIO_ANIM_TWIRL_LAND: case MARIO_ANIM_STOP_CROUCHING: case MARIO_ANIM_SOFT_BACK_KB: case MARIO_ANIM_SOFT_FRONT_KB:
        case MARIO_ANIM_RETURN_FROM_STAR_DANCE: case MARIO_ANIM_RETURN_STAR_APPROACH_DOOR: case MARIO_ANIM_SHIVERING_RETURN_TO_IDLE:
        case MARIO_ANIM_WAKE_FROM_SLEEP: case MARIO_ANIM_WAKE_FROM_LYING: case MARIO_ANIM_PLACE_LIGHT_OBJ:
        case MARIO_ANIM_CREDITS_LOOK_UP: case MARIO_ANIM_CREDITS_RETURN_FROM_LOOK_UP:
            return STANDING;
        case MARIO_ANIM_WALKING: case MARIO_ANIM_RUNNING: case MARIO_ANIM_RUNNING_UNUSED: case MARIO_ANIM_TIPTOE: case MARIO_ANIM_START_TIPTOE:
        case MARIO_ANIM_WALK_PANTING: case MARIO_ANIM_TURNING_PART1: case MARIO_ANIM_TURNING_PART2:
        case MARIO_ANIM_IDLE_IN_QUICKSAND: case MARIO_ANIM_MOVE_IN_QUICKSAND: case MARIO_ANIM_STAND_UP_FROM_LAVA_BOOST:
        case MARIO_ANIM_GROUND_THROW: case MARIO_ANIM_GROUND_KICK:
        case MARIO_ANIM_FIRST_PUNCH_FAST: case MARIO_ANIM_SECOND_PUNCH_FAST:
        case MARIO_ANIM_CREDITS_START_WALK_LOOK_UP: case MARIO_ANIM_CREDITS_LOOK_BACK_THEN_RUN:
            return AT_REST;
    }
    return AS_IS;
}

void rando_arms_measure(f32 length, f32 shoulder) {
    sShare = (length - MARIO_LENGTH) / (LONG_LENGTH - MARIO_LENGTH);
    if (sShare < 0.0f) sShare = 0.0f;
    if (sShare > 1.0f) sShare = 1.0f;
    if (shoulder < WIDE) sShare *= shoulder / WIDE;
}

static f32 towards(f32 now, f32 goal) {
    f32 step = goal - now;
    return now + (step > 0.2f ? 0.2f : step < -0.2f ? -0.2f : step);
}

void rando_arms_start(s32 anim, u32 frame) {
    s32 now = kind(anim);
    if (frame == sFrame) return;
    sFrame = frame;
    sRest[1] = sRest[0];
    sStand[1] = sStand[0];
    sRest[0] = towards(sRest[0], now != AS_IS);
    sStand[0] = towards(sStand[0], now == STANDING);
}

static void turn_mul(Mat4 out, Mat4 a, Mat4 b) { /* only the turns */
    Mat4 m;
    memset(m, 0, sizeof(m));
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) m[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    memcpy(out, m, sizeof(m));
}

static void turn_back(Mat4 out, Mat4 a, Mat4 b) { /* a times the opposite of b */
    Mat4 m;
    memset(m, 0, sizeof(m));
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) m[i][j] = a[i][0] * b[j][0] + a[i][1] * b[j][1] + a[i][2] * b[j][2];
    memcpy(out, m, sizeof(m));
}

/* Turns what points along x of `m` so that its angle from straight down, on the way to `axis`, shrinks. Seen from the
 * chest, x is up, y is ahead and z is to the left. Arms straight up stay, and in between nothing jumps. */
static void lower(Mat4 m, int axis, f32 side, f32 share) {
    f32 angle = atan2(m[0][axis] * side, -m[0][0]) / TURN; /* not atan2f: the game has one of its own, the other way around */
    if (angle <= 0.0f || share <= 0.0f) return;
    if (angle > 135.0f) share *= (180.0f - angle) / 45.0f;
    f32 by = angle * share * TURN * side, c = cosf(by), s = sinf(by);
    for (int i = 0; i < 3; i++) {
        f32 x = m[i][0], o = m[i][axis];
        m[i][0] = x * c - o * s;
        m[i][axis] = o * c + x * s;
    }
}

void rando_arms_place(s32 part, s32 in_between, Mat4 place) {
    f32 rest = in_between ? (sRest[0] + sRest[1]) / 2 : sRest[0], stand = in_between ? (sStand[0] + sStand[1]) / 2 : sStand[0];
    f32 side = part < SHOULDER + RIGHT ? 1.0f : -1.0f;
    Mat4 seen;
    if (sShare * rest <= 0.0f || part < SHOULDER || part > FOREARM + RIGHT) return;
    in_between = in_between != 0;
    part = (part - SHOULDER) % RIGHT + SHOULDER;
    if (part == SHOULDER) {
        turn_mul(sArm[in_between], place, (Mat4) { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } });
        return;
    }
    if (part > FOREARM) return;
    static Mat4 sWas[2]; /* the upper arm as Mario would have it */
    turn_mul(seen, place, part == UPPER ? sArm[in_between] : sWas[in_between]);
    if (part == UPPER) memcpy(sWas[in_between], seen, sizeof(seen));
    /* standing, the hands would meet in front of slim characters if the forearms came in as far */
    lower(seen, 2, side, (part == FOREARM ? 0.72f - 0.4f * stand : 0.72f) * sShare * rest);
    lower(seen, 1, 1.0f, 0.5f * sShare * stand);
    Mat4 out;
    turn_back(out, seen, part == UPPER ? sArm[in_between] : sUpper[in_between]);
    if (part == UPPER) memcpy(sUpper[in_between], seen, sizeof(seen));
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) place[i][j] = out[i][j];
}
