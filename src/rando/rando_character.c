/* Reads character models made for DynOS: named textures, vertices, display lists and geo layouts that point at each
 * other by name. Files come from strangers, so everything is checked before the game gets to see it. */
#include "rando_character.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ultra64.h>
#include "sm64.h"
#include "geo_commands.h"
#include "game/mario_misc.h"
#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "game/camera.h"
#include "game/game_init.h"
#include "game/memory.h"
#include "actors/group0.h"
#include "rando_arms.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb/stb_image.h"

#define MAX_FILE (16 << 20)
#define MAX_UNPACKED (64 << 20)
#define MAX_ITEMS 4096
#define MAX_NODES 4000
#define MAX_DEPTH 28 /* the game has room for 32 */
#define MAX_HOLD_DEPTH 22 /* what he holds has parts of its own */
#define MAX_LISTS 16 /* lists in lists */
#define MAX_PIXELS (64 << 20) /* in all pictures together */
#define MAX_MIXES 32 /* ways to mix colors: the renderer has room for 128 with the game's own */
#define MAX_DRAWN 500000
#define PARTS 8 /* pants, shirt, gloves, shoes, hair, skin, cap, emblem */

enum Kind { KIND_LIGHTS = 1, KIND_TEXTURE, KIND_VERTICES, KIND_LIST, KIND_GEO };
enum { CODE_FUNCTION = 0x434E5546, CODE_POINTER = 0x52544E50, CODE_SAME_TEXTURE = 0x52584554 };

enum { IS_NUMBER, IS_LIST, IS_GEO, IS_FUNCTION }; /* IS_FUNCTION + its number */

struct Item {
    enum Kind kind;
    char name[256];
    size_t at;    /* where its contents start in the file */
    u32 count;
    void *data;
    u8 *what;     /* for a layout: what each of its words is */
    u32 cost;     /* for a display list: how much there is to draw with it, or 0 before it's counted */
    int lists;    /* and how many lists deep it goes, itself included */
    bool counting;
    int width, height;
    Gfx *metal, *faded; /* a display list as it's drawn under the metal cap, and when he can be seen through */
};

static struct Item *sItems;
static int sItemCount;
static size_t sPixels;
static struct { u32 w0, w1; } sMixes[MAX_MIXES];
static int sMixCount;
static const GeoLayout *sGeo;
static Lights1 sPartLights[PARTS];
static bool sHasCaps, sHasWings; /* a model with looks of its own for the caps */
static struct { f32 up, ahead, side, size; } sWings;
static u8 sNoPalette[65536]; /* as much as a texture can load */

/* Reading. Going past the end sets `bad` and gives zeros. */
static const u8 *sFile;
static size_t sSize, sAt;
static bool sBad;
static char *sProblem;

static bool fail(const char *what, const char *name) {
    if (!sBad) snprintf(sProblem, 200, "%s%s%.120s", what, name[0] ? ": " : "", name);
    sBad = true;
    return false;
}

static const u8 *take(size_t length) {
    static const u8 zeros[64];
    if (sBad || length > sSize - sAt) {
        fail("The file is cut short", "");
        return zeros;
    }
    sAt += length;
    return sFile + sAt - length;
}

static u8 read_u8(void) { return *take(1); }
static s16 read_s16(void) { s16 v; memcpy(&v, take(2), 2); return v; }
static u32 read_u32(void) { u32 v; memcpy(&v, take(4), 4); return v; }

static void read_name(char name[256]) {
    u8 length = read_u8();
    if (length > sSize - sAt) { fail("The file is cut short", ""); length = 0; }
    memcpy(name, sFile + sAt, length);
    name[length] = '\0';
    sAt += length;
}

static struct Item *find(const char *name) {
    for (int i = 0; i < sItemCount; i++)
        if (strcmp(sItems[i].name, name) == 0) return &sItems[i];
    return NULL;
}

/* Colors that belong to other players online. Ours are set once, when the file is read. */
static Gfx *no_player_colors(UNUSED s32 context, UNUSED struct GraphNode *node, UNUSED Mat4 *c) {
    return NULL;
}

/* Mario leans with his chest alone. On slimmer characters that looks broken at the waist, so the hips take a share. */
static Gfx *lean(s32 context, struct GraphNode *node, Mat4 *mtx, f32 share) {
    s32 i;
    geo_mario_tilt_torso(context, node, mtx);
    if (context == GEO_CONTEXT_RENDER) {
        struct GraphNodeRotation *turn = (struct GraphNodeRotation *) node->next;
        for (i = 0; i < 3; i++) turn->rotation[i] *= share;
    }
    return NULL;
}

static Gfx *lean_hips(s32 context, struct GraphNode *node, Mat4 *mtx) { return lean(context, node, mtx, 0.4f); }
static Gfx *lean_chest(s32 context, struct GraphNode *node, Mat4 *mtx) { return lean(context, node, mtx, 0.6f); }

/* The wings of the wing cap, for a model without any. They go on after the head turns, so they turn as it does. */
static Gfx *turn_head(s32 context, struct GraphNode *node, Mat4 *mtx) {
    geo_mario_head_rotation(context, node, mtx);
    if (context != GEO_CONTEXT_RENDER || sHasWings || sWings.size == 0.0f || !(gBodyStates[0].capState & 2)) return NULL;
    s32 metal = gBodyStates[0].modelState & 0x200, see_through = gBodyStates[0].modelState & 0x100;
    Gfx *list = alloc_display_list(12 * sizeof(Gfx)), *g = list;
    Mtx *places = alloc_display_list(2 * sizeof(Mtx));
    if (list == NULL || places == NULL) return NULL;
    f32 flap = (coss(gBodyStates[0].wingFlutter ? (gAreaUpdateCounter & 7) << 13 : (gAreaUpdateCounter & 0xF) << 12) + 1.0f)
               * (gBodyStates[0].wingFlutter ? 6144.0f : 4096.0f);
    if (see_through) {
        gDPSetEnvColor(g++, 255, 255, 255, gBodyStates[0].modelState & 0xFF);
        gDPSetAlphaCompare(g++, G_AC_DITHER);
    }
    for (s32 i = 0; i < 2; i++) {
        s32 side = i == 0 ? -1 : 1, j;
        Vec3f at = { sWings.up, sWings.ahead, sWings.side * side }, none = { 0, 0, 0 };
        Vec3s set = { -side * 22 * 0x10000 / 360, side * 40 * 0x10000 / 360, -135 * 0x10000 / 360 }, beat = { side * flap, 0, 0 };
        Mat4 place, turned, head;
        mtxf_rotate_zxy_and_translate(turned, none, beat);
        mtxf_rotate_zxy_and_translate(place, at, set);
        mtxf_mul(place, turned, place);
        mtxf_rotate_zxy_and_translate(head, none, ((struct GraphNodeRotation *) node->next)->rotation);
        for (j = 0; j < 3; j++) vec3f_mul(place[j], sWings.size);
        mtxf_mul(place, place, head);
        mtxf_to_mtx(&places[i], place);
        gSPMatrix(g++, &places[i], G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
        gSPDisplayList(g++, see_through ? (metal ? mario_metal_cap_wings_transparent : mario_cap_wings_transparent)
                                        : (metal ? mario_metal_cap_wings : mario_cap_wings));
        gSPPopMatrix(g++, G_MTX_MODELVIEW);
    }
    if (see_through) gDPSetAlphaCompare(g++, G_AC_NONE);
    gSPEndDisplayList(g);
    node->flags = (node->flags & 0xFF) | (see_through ? LAYER_TRANSPARENT : LAYER_ALPHA) << 8;
    return list;
}

static uintptr_t function(s32 number) {
    switch (number) {
        case 0: return (uintptr_t) geo_mirror_mario_set_alpha;
        case 1: return (uintptr_t) geo_switch_mario_stand_run;
        case 2: return (uintptr_t) geo_switch_mario_eyes;
        case 3: return (uintptr_t) geo_mario_tilt_torso;
        case 4: return (uintptr_t) turn_head;
        case 5: return (uintptr_t) geo_switch_mario_hand;
        case 6: return (uintptr_t) geo_mario_hand_foot_scaler;
        case 7: return (uintptr_t) geo_switch_mario_cap_effect;
        case 8: return (uintptr_t) geo_switch_mario_cap_on_off;
        case 9: return (uintptr_t) geo_mario_rotate_wing_cap_wings;
        case 10: return (uintptr_t) geo_switch_mario_hand_grab_pos;
        case 12: return (uintptr_t) geo_mirror_mario_backface_culling;
        case 37: return (uintptr_t) geo_move_mario_part_from_parent;
        case 49: return (uintptr_t) no_player_colors;
        case 100: return (uintptr_t) lean_hips; /* these two are our own */
        case 101: return (uintptr_t) lean_chest;
    }
    fail("It needs something this game doesn't have", "");
    return 0;
}

/* A number, or what a name stands for. *item is set when it's a name. */
static uintptr_t read_value(struct Item **item, u32 *part) {
    char name[256];
    u32 value = read_u32();
    *item = NULL;
    if (value == CODE_FUNCTION) return function((s32) read_u32());
    if (value != CODE_POINTER) return value;
    read_name(name);
    *part = read_u32();
    *item = find(name);
    if (*item == NULL) { fail("Part of it is missing", name); return 0; }
    switch ((*item)->kind) {
        case KIND_LIGHTS: {
            Lights1 *lights = (*item)->data;
            return *part == 1 ? (uintptr_t) &lights->l[0] : (uintptr_t) &lights->a;
        }
        case KIND_VERTICES:
            if (*part >= (*item)->count) { fail("Its corners don't add up", name); return 0; }
            return (uintptr_t) ((Vtx *) (*item)->data + *part);
        default: return (uintptr_t) (*item)->data;
    }
}

/* First pass: what's in the file, with room for each thing, so that names can be looked up in any order. */
static void list_items(void) {
    while (sAt < sSize && !sBad) {
        struct Item *item = &sItems[sItemCount];
        u8 kind = read_u8();
        if (sItemCount == MAX_ITEMS || kind < KIND_LIGHTS || kind > KIND_GEO) {
            fail("It has parts this game can't use", "");
            return;
        }
        item->kind = kind;
        read_name(item->name);
        item->at = sAt;
        size_t each = 0;
        switch (item->kind) {
            case KIND_LIGHTS: item->data = calloc(1, sizeof(Lights1)); take(24); break;
            case KIND_TEXTURE: {
                u32 length = read_u32();
                char same[256];
                if (length == CODE_SAME_TEXTURE) read_name(same);
                else take(length);
                break;
            }
            case KIND_VERTICES: each = sizeof(Vtx); break;
            case KIND_LIST: each = sizeof(Gfx); break;
            case KIND_GEO: each = sizeof(GeoLayout); break;
        }
        if (each != 0) {
            item->count = read_u32();
            if (item->count == 0 || item->count > sSize) { fail("Part of it is empty", item->name); return; }
            item->data = calloc(item->count, each);
            if (item->kind == KIND_GEO) item->what = calloc(item->count, 1);
            for (u32 i = 0; i < item->count && !sBad; i++) {
                char name[256];
                if (item->kind == KIND_VERTICES) { take(16); continue; }
                if (item->kind == KIND_LIST) take(4);
                u32 value = read_u32();
                if (value == CODE_FUNCTION) take(4);
                if (value == CODE_POINTER) { read_name(name); take(4); }
            }
        }
        sItemCount++;
    }
}

static void fill_texture(struct Item *item) {
    u32 length = read_u32();
    if (length == CODE_SAME_TEXTURE) {
        char name[256];
        read_name(name);
        struct Item *other = find(name);
        if (other == NULL || other->kind != KIND_TEXTURE || other >= item) { fail("A texture is missing", name); return; }
        item->data = other->data;
        item->width = other->width;
        item->height = other->height;
    } else if (length == 0) {
        item->data = sNoPalette; /* textures don't use their palette, since they are already in full color */
    } else {
        const u8 *png = take(length);
        int channels;
        if (sBad || !stbi_info_from_memory(png, length, &item->width, &item->height, &channels)
            || item->width > 4096 || item->height > 4096) {
            fail("A texture can't be read", item->name);
            return;
        }
        sPixels += (size_t) item->width * item->height;
        if (sPixels > MAX_PIXELS) { fail("Its textures are too big", ""); return; }
        if ((item->data = stbi_load_from_memory(png, length, &item->width, &item->height, &channels, 4)) == NULL)
            fail("A texture can't be read", item->name);
    }
}

static void fill_vertices(struct Item *item) {
    for (u32 i = 0; i < item->count; i++) {
        Vtx *v = (Vtx *) item->data + i;
        for (int j = 0; j < 3; j++) v->v.ob[j] = read_s16();
        v->v.flag = read_s16();
        v->v.tc[0] = read_s16();
        v->v.tc[1] = read_s16();
        memcpy(v->v.cn, take(4), 4);
    }
}

static bool add_mix(u32 w0, u32 w1) {
    for (int i = 0; i < sMixCount; i++)
        if (sMixes[i].w0 == w0 && sMixes[i].w1 == w1) return true;
    if (sMixCount == MAX_MIXES) return false;
    sMixes[sMixCount].w0 = w0;
    sMixes[sMixCount++].w1 = w1;
    return true;
}

static void fill_list(struct Item *item) {
    bool image = false; /* until it names a texture, the game's own is still there */
    for (u32 i = 0; i < item->count && !sBad; i++) {
        Gfx *g = (Gfx *) item->data + i;
        struct Item *to;
        u32 part = 0, w0 = read_u32();
        uintptr_t w1 = read_value(&to, &part);
        enum Kind want = 0;
        switch (w0 >> 24) {
            case 0x01: { /* vertices */
                u32 n = w0 >> 12 & 0xFF, end = w0 >> 1 & 0x7F;
                want = KIND_VERTICES;
                if (end > 64 || n > end || (to != NULL && to->kind == want && part + n > to->count))
                    fail("Its corners don't add up", item->name);
                break;
            }
            case 0x05: case 0x06: /* triangles */
                for (int shift = 0; shift < 24; shift += 8)
                    if ((w0 >> shift & 0xFF) / 2 >= 64 || (w0 >> 24 == 6 && (w1 >> shift & 0xFF) / 2 >= 64))
                        fail("Its corners don't add up", item->name);
                break;
            case 0xDC: want = KIND_LIGHTS; if ((w0 & 0xFF) != 0x0A) fail("It has parts this game can't use", item->name); break;
            case 0xDE: want = KIND_LIST; break;
            case 0xFD: /* models end by letting go of their texture */
                image = true;
                if (to == NULL && w1 == 0) w1 = (uintptr_t) sNoPalette;
                else want = KIND_TEXTURE;
                break;
            case 0xD2: { /* a player's color: from light slot, to light slot, both in 8 byte steps */
                int from = (int) (w0 >> 16 & 0xFF) / 3 - 4, number = from / 2;
                if (from < 0 || number >= PARTS) { fail("It has parts this game can't use", item->name); break; }
                w1 = from & 1 ? (uintptr_t) &sPartLights[number].a : (uintptr_t) &sPartLights[number].l[0];
                w0 = 0xDC080000 | (w0 & 0xFFFF);
                break;
            }
            case 0x00: /* nothing, or a bone */
                if (w1 != 0 && ((w1 & ~(uintptr_t) 0x1FF) != RANDO_BONE_KEEP || (w1 & 0xFF) >= RANDO_BONES))
                    fail("It has parts this game can't use", item->name);
                break;
            case 0xDB: /* the renderer has room for two lights */
                if ((w0 >> 16 & 0xFF) == G_MW_NUMLIGHT && w1 > 2 * 24) fail("It has parts this game can't use", item->name);
                break;
            case 0xE2: case 0xE3:
                if ((w0 >> 8 & 0xFF) + (w0 & 0xFF) > 31) fail("It has parts this game can't use", item->name);
                break;
            case 0xFC:
                if (!add_mix(w0, w1)) fail("It has too many kinds of surfaces", "");
                break;
            case 0xD7: case 0xD9: case 0xDF: case 0xE6: case 0xE7: case 0xE8:
                break;
            case 0xF0: case 0xF3: case 0xF4: case 0xF5: /* loading textures: slots 5 and 6 are as good as 7, the only one the renderer takes */
                if (w0 >> 24 != 0xF5 && !image) fail("It has a texture this game can't use", item->name);
                if ((w1 >> 24 & 7) == 5 || (w1 >> 24 & 7) == 6) w1 |= 7 << 24;
                if (w0 >> 24 == 0xF5 ? (w1 >> 24 & 7) == 0 && (w1 >> 20 & 0xF) != 0
                                     : (w1 >> 24 & 7) != 7 || (w0 >> 24 != 0xF0 && (w0 & 0xFFFFFF) != 0))
                    fail("It has a texture this game can't use", item->name);
                break;
            case 0xF2: case 0xF8: case 0xF9: case 0xFA: case 0xFB:
                break;
            default: fail("It has parts this game can't use", item->name);
        }
        if (want != 0 ? to == NULL || to->kind != want : to != NULL) fail("It points at the wrong thing", item->name);
        g->words.w0 = w0;
        g->words.w1 = w1;
    }
    if (((Gfx *) item->data)[item->count - 1].words.w0 >> 24 != 0xDF
        && (((Gfx *) item->data)[item->count - 1].words.w0 >> 16) != 0xDE01) fail("Part of it has no end", item->name);
}

static void fill_geo(struct Item *item) {
    for (u32 i = 0; i < item->count && !sBad; i++) {
        struct Item *to;
        u32 part, start[2] = { 0 };
        memcpy(start, sFile + sAt, sSize - sAt < 8 ? sSize - sAt : 8);
        ((GeoLayout *) item->data)[i] = read_value(&to, &part);
        if (to != NULL && to->kind != KIND_LIST && to->kind != KIND_GEO) fail("It points at the wrong thing", item->name);
        item->what[i] = to != NULL ? (to->kind == KIND_LIST ? IS_LIST : IS_GEO) : start[0] == CODE_FUNCTION ? IS_FUNCTION + start[1] : IS_NUMBER;
    }
}

static struct Item *find_data(uintptr_t data) {
    for (int i = 0; i < sItemCount; i++)
        if ((uintptr_t) sItems[i].data == data && sItems[i].kind != KIND_TEXTURE) return &sItems[i];
    return NULL;
}

/* A list that draws itself never ends, and lists of lists of lists can be endless too. */
static u32 count_list(struct Item *item, int depth) {
    if (sBad || item->cost != 0) return item->cost;
    if (item->counting || depth > MAX_LISTS) { fail("It draws itself", item->name); return 0; }
    item->counting = true;
    u32 cost = item->count;
    for (u32 i = 0; i < item->count && !sBad; i++) {
        Gfx *g = (Gfx *) item->data + i;
        if (g->words.w0 >> 24 == 0xDE) {
            struct Item *inner = find_data(g->words.w1);
            cost += count_list(inner, depth + 1);
            if (inner->lists > item->lists) item->lists = inner->lists;
        }
        if (cost > MAX_DRAWN) { fail("It's too big", item->name); break; }
    }
    if (++item->lists > MAX_LISTS) fail("It's too big", item->name);
    item->counting = false;
    return item->cost = cost;
}

/* Goes through a layout as the game will, which trusts it completely. */
static struct {
    int depth, nodes, commands;
    u32 drawn;
    int bones;
    f32 arm, shoulder;
    bool has[MAX_DEPTH + 2]; /* a part at this depth, that others can go in */
    u8 needs[MAX_DEPTH + 2]; /* the command that has to come next at this depth */
} sWalk;

/* `end` is how it has to end: 0x01 goes back to a 0x00 or is the end of it all, and 0x03 goes back to a 0x02. */
static bool walk(struct Item *item, int calls, u32 end);

static bool walk_command(struct Item *item, u32 *at, int calls) {
    static const u8 sizes[0x21] = { 2, 1, 2, 1, 1, 1, 0, 1, 0, 0, 0, 1, 0, 2, 2, 0, 4, 2, 2, 3, 2, 2, 2, 0, 2, 0, 2, 0, 3, 2, 2, 4, 1 };
    const GeoLayout *w = (const GeoLayout *) item->data + *at;
    const u8 *what = item->what + *at;
    u32 op = w[0] & 0xFF, params = w[0] >> 8 & 0xFF, size = op <= 0x20 ? sizes[op] : 0;
    s16 number = (s16) (w[0] >> 16);
    int list = -1; /* where a display list is */
    if (what[0] != IS_NUMBER || size == 0) return fail("It has parts this game can't use", item->name);
    if ((op == 0x11 || op == 0x12 || op == 0x14 || op == 0x1D) && params & 0x80) list = size++;
    if (op == 0x10) {
        int fields = params >> 4 & 7;
        if (fields > 3) return fail("It has parts this game can't use", item->name);
        size = fields == 0 ? 4 : fields == 3 ? 1 : 2;
        if (params & 0x80) list = size++;
    }
    if (op == 0x13) {
        list = 2;
        /* Mario's forearm starts where his upper arm ends, and his hand where the forearm does */
        if (sWalk.bones == 6 || sWalk.bones == 7) {
            f32 x = number, y = (s16) w[1], z = (s16) (w[1] >> 16);
            sWalk.arm += sqrtf(x * x + y * y + z * z);
        }
        if (sWalk.bones == 4) sWalk.shoulder = fabsf((f32) (s16) (w[1] >> 16));
        sWalk.bones++;
    }
    if (op == 0x15) list = 1;
    if (*at + size > item->count) return fail("Part of it has no end", item->name);
    *at += size;
    /* where something other than a number belongs */
    int function = op == 0x0E || op == 0x18 ? 1 : op == 0x1C ? 2 : -1;
    for (int i = 1; i < (int) size; i++) {
        bool right = i == list ? what[i] == IS_LIST || (what[i] == IS_NUMBER && w[i] == 0)
                   : i == function ? what[i] >= IS_FUNCTION || (what[i] == IS_NUMBER && w[i] == 0)
                   : op <= 0x02 ? what[i] == IS_GEO : what[i] == IS_NUMBER;
        if (!right) return fail("It points at the wrong thing", item->name);
    }
    if (list >= 0) {
        if ((op == 0x13 || op == 0x15 ? params : params & 0xF) >= 8) return fail("It has parts this game can't use", item->name);
        if (w[list] != 0) sWalk.drawn += count_list(find_data(w[list]), 0);
        if (sWalk.drawn > MAX_DRAWN) return fail("It's too big", "");
    }

    int d = sWalk.depth;
    switch (op) {
        case 0x00: case 0x02: {
            if (op == 0x02 && params != 1) return fail("It has parts this game can't use", item->name);
            bool ok = walk(find_data(w[1]), calls + 1, op == 0x02 ? 0x03 : 0x01);
            return ok && ((op == 0x02 || sWalk.depth == d) || fail("Its parts don't fit together", item->name));
        }
        case 0x04:
            if (!sWalk.has[d] || d == MAX_DEPTH) return fail("Its parts don't fit together", item->name);
            sWalk.depth++;
            sWalk.has[d + 1] = false;
            sWalk.needs[d + 1] = 0;
            return true;
        case 0x05:
            if (d == 0 || sWalk.needs[d] != 0) return fail("Its parts don't fit together", item->name);
            sWalk.depth--;
            return true;
        case 0x07:
            if (!sWalk.has[d]) return fail("Its parts don't fit together", item->name);
            return true;
        case 0x1A: case 0x1E: case 0x1F: return true;
    }

    /* the others add a part */
    if (sWalk.needs[d] != 0 && sWalk.needs[d] != op) return fail("Its parts don't fit together", item->name);
    sWalk.needs[d] = 0;
    sWalk.has[d] = true;
    if (++sWalk.nodes > MAX_NODES) return fail("It's too big", "");
    if (op == 0x16) {
        if (!((number >= 0 && number <= 2) || (number >= 10 && number <= 12) || number == 99)) return fail("It has parts this game can't use", item->name);
    }
    if (op == 0x1C && d > MAX_HOLD_DEPTH) return fail("Its parts don't fit together", item->name);
    if (function < 0 || w[function] == 0) return true;
    /* each of the game's functions counts on being in the right place, with a number it knows */
    int most = 1;
    bool right;
    if (what[function] == IS_FUNCTION + 7) sHasCaps = true;
    if (what[function] == IS_FUNCTION + 9) sHasWings = true;
    switch (what[function] - IS_FUNCTION) {
        case 1: case 2: case 7: case 8: right = op == 0x0E; break;
        case 5: right = op == 0x0E; most = 0x7FFF; break;
        case 10: right = op == 0x1C; number = params; most = 0; break;
        case 3: case 4: case 100: case 101: right = op == 0x18; sWalk.needs[d] = 0x12; break;
        case 9: right = op == 0x18; most = 3; sWalk.needs[d] = 0x12; break;
        case 6: right = op == 0x18; most = 2; sWalk.needs[d] = 0x1D; break;
        case 0: right = op == 0x18; break;
        default: right = op == 0x18; most = 0x7FFF; break;
    }
    if (d == 0 && sWalk.needs[d] != 0) return fail("Its parts don't fit together", item->name); /* nothing comes next to the first */
    return (right && number >= 0 && number <= most) || fail("It points at the wrong thing", item->name);
}

static bool walk(struct Item *item, int calls, u32 end) {
    if (calls > 6) return fail("It's made of itself", item->name);
    for (u32 at = 0; at < item->count;) {
        u32 op = ((GeoLayout *) item->data)[at] & 0xFF;
        if (item->what[at] == IS_NUMBER && (op == 0x01 || op == 0x03)) return op == end || fail("Its parts don't fit together", item->name);
        if (++sWalk.commands > MAX_NODES * 4) return fail("It's too big", "");
        if (!walk_command(item, &at, calls)) return false;
    }
    return fail("Part of it has no end", item->name);
}

static bool walk_all(struct Item *whole) {
    memset(&sWalk, 0, sizeof(sWalk));
    if (!walk(whole, 0, 0x01)) return false;
    return (sWalk.nodes > 0 && sWalk.needs[0] == 0 && sWalk.depth == 0) || fail("Its parts don't fit together", "");
}

static void fill_items(void) {
    /* textures first, since only then it's known where they are */
    for (int i = 0; i < 2 * sItemCount && !sBad; i++) {
        struct Item *item = &sItems[i % sItemCount];
        if ((item->kind == KIND_TEXTURE) != (i < sItemCount)) continue;
        sAt = item->at;
        if (item->kind > KIND_TEXTURE) take(4);
        switch (item->kind) {
            case KIND_LIGHTS: memcpy(item->data, take(24), 24); break;
            case KIND_TEXTURE: fill_texture(item); break;
            case KIND_VERTICES: fill_vertices(item); break;
            case KIND_LIST: fill_list(item); break;
            case KIND_GEO: fill_geo(item); break;
        }
    }
}

/* Eight RRGGBB colors, one for each part. */
static void set_part_colors(const char *colors) {
    static const char *const usual = "0000FFFF0000FFFFFF721C0E730600FEC179FF0000FF0000";
    if (strlen(colors) != PARTS * 6) colors = usual;
    for (int i = 0; i < PARTS; i++) {
        unsigned int r = 255, g = 255, b = 255;
        sscanf(colors + i * 6, "%2x%2x%2x", &r, &g, &b);
        sPartLights[i] = (Lights1) gdSPDefLights1(r / 2, g / 2, b / 2, r, g, b, 0x28, 0x28, 0x28);
    }
}

/* Where the wings go: at the sides of the head, as far out as it is wide there, and a little back. */
static void measure_head(void) {
    f32 top = 0, back = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < sItemCount; i++) {
            uintptr_t bone = -1;
            if (sItems[i].kind != KIND_LIST) continue;
            for (u32 j = 0; j < sItems[i].count; j++) {
                const Gfx *g = (const Gfx *) sItems[i].data + j;
                if (g->words.w0 == 0 && (g->words.w1 & ~(uintptr_t) 0xFF) == RANDO_BONE_USE) bone = g->words.w1 & 0xFF;
                if (g->words.w0 >> 24 != 0x01 || bone != 2) continue;
                const Vtx *v = (const Vtx *) g->words.w1;
                for (u32 n = g->words.w0 >> 12 & 0xFF; n > 0; n--, v++) {
                    f32 up = v->v.ob[0], ahead = v->v.ob[1], side = fabsf(v->v.ob[2]);
                    if (pass == 0 && up > top) top = up;
                    if (pass == 0 && ahead < back) back = ahead;
                    if (pass == 1 && up > 0.55f * top && up < 0.85f * top && ahead > 0.6f * back && side > sWings.side) sWings.side = side;
                }
            }
        }
    }
    if (top == 0.0f) return;
    sWings.up = 0.62f * top;
    sWings.ahead = 0.3f * back;
    sWings.size = sWings.side / 110.0f; /* Mario's head is that wide to each side */
    if (sWings.size < 0.7f) sWings.size = 0.7f;
    if (sWings.size > 1.2f) sWings.size = 1.2f;
}

/* The same corners and triangles, with other looks. */
static void make_looks(void) {
    for (int i = 0; i < sItemCount; i++) {
        if (sItems[i].kind != KIND_LIST) continue;
        sItems[i].metal = calloc(sItems[i].count, sizeof(Gfx));
        sItems[i].faded = calloc(sItems[i].count, sizeof(Gfx));
    }
    for (int i = 0; i < sItemCount; i++) {
        if (sItems[i].kind != KIND_LIST) continue;
        for (u32 j = 0; j < sItems[i].count; j++) {
            const Gfx *g = (const Gfx *) sItems[i].data + j;
            Gfx *metal = sItems[i].metal + j, *faded = sItems[i].faded + j;
            u32 w0 = g->words.w0, w1 = g->words.w1;
            *metal = *faded = *g;
            switch (w0 >> 24) {
                case 0x00: case 0x01: case 0x05: case 0x06: case 0xDF: break;
                case 0xD9: /* it always shines */
                    metal->words.w0 = w0 | G_TEXTURE_GEN | G_LIGHTING;
                    break;
                case 0xDE: {
                    struct Item *inner = find_data(g->words.w1);
                    metal->words.w1 = (uintptr_t) inner->metal;
                    faded->words.w1 = (uintptr_t) inner->faded;
                    break;
                }
                case 0xFC: { /* the same colors, but how solid is up to the game, times the picture's own holes */
                    bool holes = (w0 >> 12 & 7) == 1 || (w1 >> 9 & 7) == 1 || (w0 >> 9 & 7) == 1;
                    memset(metal, 0, sizeof(*metal));
                    w0 = (w0 & ~(7u << 12 | 7u << 9)) | (holes ? 1u : 7u) << 12 | (holes ? 5u : 7u) << 9;
                    w1 = (w1 & ~(7u << 12 | 7u << 9)) | 7u << 12 | (holes ? 7u : 5u) << 9;
                    faded->words.w0 = w0;
                    faded->words.w1 = w1;
                    break;
                }
                default: memset(metal, 0, sizeof(*metal));
            }
        }
    }
    measure_head();
}

void *rando_character_list(void *list, s16 *layer) {
    s32 state = gBodyStates[0].modelState;
    if (sGeo == NULL || sHasCaps || !(state & 0x300)) return list;
    struct Item *item = find_data((uintptr_t) list);
    if (item == NULL || item->kind != KIND_LIST) return list;
    static Lights1 white = gdSPDefLights1(0x7F, 0x7F, 0x7F, 0xFF, 0xFF, 0xFF, 0x28, 0x28, 0x28);
    Gfx *whole = alloc_display_list(32 * sizeof(Gfx)), *g = whole;
    if (whole == NULL) return list;
    bool metal = state & 0x200, see_through = state & 0x100;
    gDPPipeSync(g++);
    gDPSetEnvColor(g++, 255, 255, 255, see_through ? state & 0xFF : 255);
    if (see_through) { /* what's nearest hides the rest of him */
        gDPSetAlphaCompare(g++, G_AC_DITHER);
        gDPSetRenderMode(g++, G_RM_AA_ZB_XLU_SURF | Z_UPD, G_RM_AA_ZB_XLU_SURF2);
    }
    if (metal) {
        /* up to the lights, this is how Mario's own metal starts */
        for (const Gfx *from = mario_metal_butt; from->words.w0 >> 24 != 0xDC && g < whole + 15; from++) *g++ = *from;
        gSPLight(g++, &white.l[0], 1);
        gSPLight(g++, &white.a, 2);
    } else {
        gDPSetCombineLERP(g++, 0, 0, 0, SHADE, 0, 0, 0, ENVIRONMENT, 0, 0, 0, SHADE, 0, 0, 0, ENVIRONMENT);
    }
    gSPDisplayList(g++, metal ? item->metal : item->faded);
    if (metal) {
        gSPClearGeometryMode(g++, G_TEXTURE_GEN);
        gSPTexture(g++, 0x0F80, 0x07C0, 0, G_TX_RENDERTILE, G_OFF);
    }
    gDPPipeSync(g++);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    gDPSetEnvColor(g++, 255, 255, 255, 255);
    if (see_through) {
        gDPSetRenderMode(g++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
        gDPSetAlphaCompare(g++, G_AC_NONE);
    }
    gSPEndDisplayList(g);
    if (see_through) *layer = LAYER_TRANSPARENT;
    return whole;
}

static u8 *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    u8 *packed = malloc(MAX_FILE), *out = NULL;
    size_t length = fread(packed, 1, MAX_FILE, f);
    fclose(f);
    if (length > 16 && length < MAX_FILE && memcmp(packed, "DYNOSBIN", 8) == 0) {
        unsigned long long full;
        memcpy(&full, packed + 8, 8);
        if (full > 0 && full <= MAX_UNPACKED) {
            out = malloc(full);
            if (stbi_zlib_decode_buffer((char *) out, (int) full, (const char *) packed + 16, (int) length - 16) != (int) full) {
                free(out);
                out = NULL;
            }
            *size = full;
        }
    }
    free(packed);
    return out;
}

bool rando_character_load(const char *path, const char *colors, char problem[200]) {
    sProblem = problem;
    sFile = read_file(path, &sSize);
    if (sFile == NULL) return fail("This isn't a character model", "");
    sItems = calloc(MAX_ITEMS + 1, sizeof(struct Item));
    set_part_colors(colors);
    list_items();
    fill_items();
    /* the whole model comes last, after the pieces it's made of */
    struct Item *last = sItemCount > 0 ? &sItems[sItemCount - 1] : NULL;
    if (!sBad && (last == NULL || last->kind != KIND_GEO)) fail("It has no model in it", "");
    if (!sBad) walk_all(last);
    free((void *) sFile);
    sFile = NULL;
    if (sBad) return false;
    make_looks();
    rando_arms_measure(sWalk.arm, sWalk.shoulder);
    sGeo = last->data;
    return true;
}

const GeoLayout *rando_character_geo(const GeoLayout *mario) {
    return sGeo != NULL ? sGeo : mario;
}

bool rando_character_on(void) { return sGeo != NULL; }

bool rando_character_texture(const void *address, int *width, int *height) {
    if (sGeo == NULL) return false;
    for (int i = 0; i < sItemCount; i++) {
        if (sItems[i].kind == KIND_TEXTURE && sItems[i].data == address && sItems[i].width > 0) {
            *width = sItems[i].width;
            *height = sItems[i].height;
            return true;
        }
    }
    return false;
}
