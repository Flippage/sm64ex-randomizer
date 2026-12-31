#include "check.h"

#include <math.h>
#include <string.h>

#include "rando/rando_arms.h"
#include "mario_animation_ids.h"

/* How the shoulder, upper arm and forearm are turned, left and then right, in degrees. From Mario's own animations. */
typedef const f32 Pose[6][3];
static Pose standing = { { 180, 180, 92 }, { -7, -63, -61 }, { 0, 0, -76 }, { 180, 180, 92 }, { 7, 62, -72 }, { 0, 0, -79 } };
static Pose twirling = { { 180, 180, 92 }, { 0, -90, 0 }, { 0, 0, -5 }, { 180, 180, 92 }, { 0, 90, 0 }, { 0, 0, -5 } };

static u32 frame;

static void turn(Mat4 m, const f32 a[3]) { /* as mtxf_rotate_xyz_and_translate does */
    f32 k = 3.14159265f / 180, sx = sinf(a[0] * k), cx = cosf(a[0] * k), sy = sinf(a[1] * k), cy = cosf(a[1] * k), sz = sinf(a[2] * k), cz = cosf(a[2] * k);
    Mat4 t = { { cy * cz, cy * sz, -sy, 0 }, { sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy, 0 },
               { cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy, 0 }, { 5, 6, 7, 1 } };
    memcpy(m, t, sizeof(t));
}

static void times(Mat4 out, Mat4 a, Mat4 b) {
    Mat4 m = { { 0 } };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) m[i][j] += a[i][k] * b[k][j];
    memcpy(out, m, sizeof(m));
}

/* How far to the side each arm points, from 0 for down to 90 for straight out: upper and lower, left and right. */
static void look(Pose pose, s32 in_between, f32 out[4]) {
    for (int side = 0; side < 2; side++) {
        Mat4 seen, place;
        for (int i = 0; i < 3; i++) {
            turn(place, pose[side * 3 + i]);
            rando_arms_place(4 + side * 4 + i, in_between, place);
            CHECK(place[3][0] == 5 && place[3][1] == 6 && place[3][2] == 7); /* where a joint is never changes */
            for (int row = 0; row < 3; row++) {
                f32 length = place[row][0] * place[row][0] + place[row][1] * place[row][1] + place[row][2] * place[row][2];
                CHECK(fabsf(length - 1) < 0.001f);
            }
            if (i == 0) memcpy(seen, place, sizeof(seen));
            else {
                times(seen, place, seen);
                out[side * 2 + i - 1] = acosf(-seen[0][0]) * 57.29578f * (seen[0][2] * (side ? -1 : 1) < -0.02f ? -1 : 1);
            }
        }
    }
}

static void wait(s32 anim, int frames) { while (frames-- > 0) rando_arms_start(anim, ++frame); }

int main(void) {
    f32 mario[4], now[4], before[4];
    /* arms like Mario's stay as they are */
    rando_arms_measure(125, 79);
    wait(MARIO_ANIM_IDLE_HEAD_LEFT, 20);
    look(standing, 0, mario);
    CHECK(mario[0] > 55 && mario[2] > 55);
    rando_arms_measure(86, 47);
    look(standing, 0, now);
    for (int i = 0; i < 4; i++) CHECK(fabsf(now[i] - mario[i]) < 0.1f);

    /* long ones hang, on both sides, but don't cross in front */
    rando_arms_measure(235, 116);
    look(standing, 0, now);
    for (int i = 0; i < 4; i++) CHECK(now[i] > 0 && now[i] < 38);
    CHECK(now[0] < mario[0] - 25 && now[2] < mario[2] - 25);

    /* somewhat long ones come in somewhat, and so do those on narrow shoulders */
    f32 most = now[0];
    rando_arms_measure(145, 79);
    look(standing, 0, now);
    CHECK(now[0] > most + 5 && now[0] < mario[0] - 5);
    rando_arms_measure(235, 27);
    look(standing, 0, now);
    CHECK(now[0] > most + 5 && now[0] < mario[0] - 5);
    rando_arms_measure(235, 116);

    /* while running too */
    wait(MARIO_ANIM_RUNNING, 20);
    look(standing, 0, now);
    CHECK(now[0] < mario[0] - 25 && now[2] < mario[2] - 25);

    /* moves that need the arms out, or up, keep them, and nothing jumps on the way there */
    look(twirling, 0, before);
    for (int i = 0; i < 20; i++) {
        wait(MARIO_ANIM_TWIRL, 1);
        look(twirling, 1, now); /* the picture in between comes first */
        for (int j = 0; j < 4; j++) CHECK(fabsf(now[j] - before[j]) < 15);
        look(twirling, 0, now);
        for (int j = 0; j < 4; j++) { CHECK(fabsf(now[j] - before[j]) < 20); before[j] = now[j]; }
    }
    for (int i = 0; i < 4; i++) CHECK(now[i] > 80);

    /* a frame that's drawn twice counts once */
    rando_arms_start(MARIO_ANIM_IDLE_HEAD_LEFT, ++frame);
    look(standing, 0, before);
    rando_arms_start(MARIO_ANIM_IDLE_HEAD_LEFT, frame);
    look(standing, 0, now);
    CHECK(now[0] == before[0]);
    return check_report("arms");
}
