/* Compiles the game's bubbles with stand-ins for the rest, to look at the very first frame they're drawn. */
#include "check.h"
#include "../../src/game/envfx_bubbles.c"

#include <stdlib.h>

u32 gGlobalTimer = 100;
s8 gEnvFxMode;
struct EnvFxParticle *gEnvFxBuffer;
struct MemoryPool *gEffectsMemoryPool;
f32 gSineTable[0x1400];
f32 gDefaultSoundArgs[3];
const u8 *const lava_bubble_ptr_0B006020[60], *const flower_bubbles_textures_ptr_0B002008[60], *const bubble_ptr_0B006848[60];
const Gfx tiny_bubble_dl_0B006AB0[1], tiny_bubble_dl_0B006D38[1], tiny_bubble_dl_0B006D68[1];

static u8 sPool[100000];
static size_t sUsed;
static Vtx *sFirstVertices;
void *alloc_display_list(u32 size) {
    void *p = sPool + sUsed;
    if (sUsed != 0 && sFirstVertices == NULL) sFirstVertices = p; /* after the list itself */
    sUsed += (size + 15) & ~15u;
    return p;
}
void *mem_pool_alloc(struct MemoryPool *pool, u32 size) { (void) pool; return calloc(1, size); }
void *segmented_to_virtual(const void *p) { return (void *) p; }
f32 find_floor(f32 x, f32 y, f32 z, struct Surface **s) { (void) x; (void) y; (void) z; *s = NULL; return 0; }
f32 find_floor_height_and_data(f32 x, f32 y, f32 z, struct FloorGeometry **g) { (void) x; (void) y; (void) z; *g = NULL; return 0; }
void play_sound(s32 s, f32 *pos) { (void) s; (void) pos; }
f32 random_float(void) { return 0.5f; }
u16 random_u16(void) { return 7; }
void orbit_from_positions(Vec3s a, Vec3s b, s16 *r, s16 *p, s16 *y) { (void) a; (void) b; *r = *p = *y = 0; }
void rotate_triangle_vertices(Vec3s a, Vec3s b, Vec3s c, s16 p, s16 y) { (void) a; (void) b; (void) c; (void) p; (void) y; }
void *vec3s_copy(Vec3s d, Vec3s s) { memmove(d, s, 6); return d; }
void interpolate_vectors_s16(Vec3s r, Vec3s a, Vec3s b) { for (int i = 0; i < 3; i++) r[i] = (a[i] + b[i]) / 2; }

/* Leaves something recognizable where the next function keeps its variables. */
static void __attribute__((noinline)) dirty_the_stack(void) {
    volatile s16 junk[2000];
    for (int i = 0; i < 2000; i++) junk[i] = 0x5A5A;
}

int main(void) {
    Vec3s from = { 0, 0, 0 }, to = { 0, 0, 0 };
    sBubbleParticleMaxCount = sBubbleParticleCount = 5;
    gEnvFxBuffer = calloc(60, sizeof(*gEnvFxBuffer));
    dirty_the_stack();
    envfx_update_bubble_particles(ENVFX_WHIRLPOOL_BUBBLES, to, from, to);
    CHECK(sFirstVertices != NULL);
    /* A bubble's corners are at most 100 apart. */
    for (int k = 0; k < 15; k++) {
        for (int axis = 0; axis < 3; axis++) {
            CHECK(abs(sFirstVertices[k].v.ob[axis] - sFirstVertices[k / 3 * 3].v.ob[axis]) <= 100);
            CHECK((u16) sFirstVertices[k].v.ob[axis] != 0x5A5A);
        }
    }
    return check_report("bubbles");
}
