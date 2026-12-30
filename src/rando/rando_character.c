/* Reads character models made for DynOS: named textures, vertices, display lists and geo layouts that point at each
 * other by name. Files come from strangers, so everything is checked before the game gets to see it. */
#include "rando_character.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ultra64.h>
#include "sm64.h"
#include "geo_commands.h"
#include "game/mario_misc.h"
#include "engine/graph_node.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb/stb_image.h"

#define MAX_FILE (16 << 20)
#define MAX_UNPACKED (64 << 20)
#define MAX_ITEMS 4096
#define PARTS 8 /* pants, shirt, gloves, shoes, hair, skin, cap, emblem */

enum Kind { KIND_LIGHTS = 1, KIND_TEXTURE, KIND_VERTICES, KIND_LIST, KIND_GEO };
enum { CODE_FUNCTION = 0x434E5546, CODE_POINTER = 0x52544E50, CODE_SAME_TEXTURE = 0x52584554 };

struct Item {
    enum Kind kind;
    char name[256];
    size_t at;    /* where its contents start in the file */
    u32 count;
    void *data;
    int width, height;
};

static struct Item *sItems;
static int sItemCount;
static const GeoLayout *sGeo;
static Lights1 sPartLights[PARTS];
static u8 sNoPalette[8192];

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

static uintptr_t function(s32 number) {
    switch (number) {
        case 0: return (uintptr_t) geo_mirror_mario_set_alpha;
        case 1: return (uintptr_t) geo_switch_mario_stand_run;
        case 2: return (uintptr_t) geo_switch_mario_eyes;
        case 3: return (uintptr_t) geo_mario_tilt_torso;
        case 4: return (uintptr_t) geo_mario_head_rotation;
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
            || item->width > 4096 || item->height > 4096
            || (item->data = stbi_load_from_memory(png, length, &item->width, &item->height, &channels, 4)) == NULL)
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

static void fill_list(struct Item *item) {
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
            case 0xD7: case 0xD9: case 0xDB: case 0xDF: case 0xE2: case 0xE3: case 0xE6: case 0xE7: case 0xE8:
                break;
            case 0xF0: case 0xF3: case 0xF4: case 0xF5: /* loading textures: slots 5 and 6 are as good as 7, the only one the renderer takes */
                if ((w1 >> 24 & 7) == 5 || (w1 >> 24 & 7) == 6) w1 |= 7 << 24;
                if (w0 >> 24 == 0xF5 ? (w1 >> 24 & 7) == 0 && (w1 >> 20 & 0xF) != 0
                                     : (w1 >> 24 & 7) != 7 || (w0 >> 24 != 0xF0 && (w0 & 0xFFFFFF) != 0))
                    fail("It has a texture this game can't use", item->name);
                break;
            case 0xF2: case 0xF8: case 0xF9: case 0xFA: case 0xFB: case 0xFC:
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
        u32 part;
        ((GeoLayout *) item->data)[i] = read_value(&to, &part);
        if (to != NULL && to->kind != KIND_LIST && to->kind != KIND_GEO) fail("It points at the wrong thing", item->name);
    }
}

static void fill_items(void) {
    for (int i = 0; i < sItemCount && !sBad; i++) {
        struct Item *item = &sItems[i];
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
    free((void *) sFile);
    sFile = NULL;
    if (sBad) return false;
    sGeo = last->data;
    return true;
}

const GeoLayout *rando_character_geo(const GeoLayout *mario) {
    return sGeo != NULL ? sGeo : mario;
}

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
