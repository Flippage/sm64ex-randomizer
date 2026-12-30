#include "sm64.h"
#include "rando_looks.h"
#include "rando_colors.h"
#include "rando_run.h"

#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "game/memory.h"
#include "game/rendering_graph_node.h"
#include "pc/cliopts.h"
#include "seq_ids.h"
#include "rando_character.h"
#include "rando_launch.h"

extern Lights1 mario_blue_lights_group, mario_red_lights_group, mario_white_lights_group, mario_brown1_lights_group,
    mario_beige_lights_group, mario_brown2_lights_group;
/* yellow, red, blue */
extern Vtx coin_seg3_vertex_030056C0[4], coin_seg3_vertex_03005740[4], coin_seg3_vertex_03005700[4];
extern const u8 star_seg3_texture_0302A6F0[];
extern u8 gTintedStarTexture[];
extern const Gfx star_seg3_dl_0302B870[], star_seg3_dl_tinted[];
extern const Gfx koopa_no_shorts_dl[], burn_smoke_smooth_dl[];
extern Gfx koopa_shorts_dl[], burn_smoke_texture_dl[];

#define STAR_TEXELS (32 * 32)

static void set_light(Lights1 *light, const u8 color[3]) {
    s32 i;
    for (i = 0; i < 3; i++) {
        light->a.l.col[i] = light->a.l.colc[i] = color[i] / 2;
        light->l[0].l.col[i] = light->l[0].l.colc[i] = color[i];
    }
}

static void set_coin(Vtx *corners, const u8 color[3]) {
    s32 corner, i;
    for (corner = 0; corner < 4; corner++) {
        for (i = 0; i < 3; i++) corners[corner].v.cn[i] = color[i];
    }
}

/* Turns the yellow star's texture into one that any color can shine through. It's drawn as
   color * (1 - alpha) + texture * alpha, so alpha is all that isn't the star's own color:
   its shadows, which are black, and its highlights, which are white. */
static void make_tinted_star(void) {
    f32 whiteness[STAR_TEXELS], shade[STAR_TEXELS], least = 1.0f;
    s32 i;
    for (i = 0; i < STAR_TEXELS; i++) {
        u32 texel = star_seg3_texture_0302A6F0[2 * i] << 8 | star_seg3_texture_0302A6F0[2 * i + 1];
        f32 r = (texel >> 11) / 31.0f, blue = (texel >> 1 & 0x1F) / 31.0f;
        shade[i] = r;
        whiteness[i] = r > 0.0f ? min(blue / r, 1.0f) : 0.0f;
        if (r > 0.0f && whiteness[i] < least) least = whiteness[i];
    }
    for (i = 0; i < STAR_TEXELS; i++) {
        f32 white = least < 1.0f ? max(whiteness[i] - least, 0.0f) / (1.0f - least) : 0.0f;
        f32 alpha = 1.0f - shade[i] * (1.0f - white);
        u8 *out = &gTintedStarTexture[4 * i];
        out[0] = out[1] = out[2] = alpha > 0.0f ? shade[i] * white / alpha * 255.0f + 0.5f : 0;
        out[3] = alpha * 255.0f + 0.5f;
    }
}

void rando_looks_apply(void) {
    static Lights1 *const lights[RANDO_MARIO_COLORS] = {
        &mario_blue_lights_group,   &mario_red_lights_group,   &mario_white_lights_group,
        &mario_brown1_lights_group, &mario_beige_lights_group, &mario_brown2_lights_group,
    };
    static const u8 green[3] = { 0, 255, 0 };
    const struct RandoLooks *looks = &gRandoRun.looks;
    u8 colors[RANDO_MARIO_COLORS][3], coins[3][3];
    s32 i, count = rando_mario_colors(gRandoRun.seed, looks->mario, colors);

    if (gCLIOpts.TextureFix) { /* the title screen's sparkles are in goddard/renderer.c */
        gSPBranchList(koopa_shorts_dl, koopa_no_shorts_dl);
        gSPBranchList(burn_smoke_texture_dl, burn_smoke_smooth_dl);
    }

    if (gCLIOpts.Character[0] != '\0') {
        char problem[200] = "";
        if (!rando_character_load(gCLIOpts.Character, gCLIOpts.CharacterColors, problem))
            rando_refuse("This character can't be used.\n%s\n\n%s", problem, gCLIOpts.Character);
    }

    for (i = 0; i < count; i++) set_light(lights[i], colors[i]);
    if (looks->mario != 0 && gRandoRun.seed == RANDO_LUIGI_SEED) set_light(&mario_red_lights_group, green);

    if (looks->coins) {
        rando_coin_colors(gRandoRun.seed, coins);
        set_coin(coin_seg3_vertex_030056C0, coins[0]);
        set_coin(coin_seg3_vertex_03005740, coins[1]);
        set_coin(coin_seg3_vertex_03005700, coins[2]);
    }
    if (looks->stars) make_tinted_star();
}

u32 rando_sequence(u32 seqId) {
    return gRandoRun.looks.music == 1 ? rando_other_song(gRandoRun.seed, seqId) : seqId;
}

void init_star_color(struct Object *star, u32 course, u32 number) {
    star->starColor = rando_star_color(gRandoRun.seed, gRandoRun.looks.stars, course, number);
}

Gfx *geo_star_body(s32 callContext, struct GraphNode *node, UNUSED void *context) {
    struct Object *star = (struct Object *) gCurGraphNodeObject;
    Gfx *list, *next;
    if (callContext != GEO_CONTEXT_RENDER) return NULL;
    node->flags = (node->flags & 0xFF) | (LAYER_OPAQUE << 8);
    if (star == NULL || star->starColor == 0) return (Gfx *) star_seg3_dl_0302B870;

    list = next = alloc_display_list(3 * sizeof(Gfx));
    if (list == NULL) return (Gfx *) star_seg3_dl_0302B870;
    gDPSetPrimColor(next++, 0, 0, star->starColor >> 16 & 0xFF, star->starColor >> 8 & 0xFF, star->starColor & 0xFF, 0xFF);
    gSPDisplayList(next++, star_seg3_dl_tinted);
    gSPEndDisplayList(next);
    return list;
}
