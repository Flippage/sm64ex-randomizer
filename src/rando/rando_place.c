/* Finds new places for objects. The search and its limits are SM64 Randomizer v1.1.2's.
   It has its own floor, ceiling, wall and ray checks because that game's collision differs
   from this one's, and here Mario should keep moving like in the original. */
#include <stdio.h>

#include "sm64.h"
#include "rando_place.h"
#include "rando_dump.h"
#include "rando_run.h"

#include "behavior_data.h"
#include "course_table.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "engine/surface_load.h"
#include "game/area.h"
#include "game/object_helpers.h"
#include "game/object_list_processor.h"
#include "game/spawn_object.h"
#include "level_table.h"
#include "model_ids.h"

enum AvoidanceSafety { AVOIDANCE_SAFETY_ALL, AVOIDANCE_SAFETY_MED, AVOIDANCE_SAFETY_HARD };
enum SpawnDifficulty { DIFFICULTY_EASY, DIFFICULTY_NORMAL, DIFFICULTY_HARD };

struct AvoidancePoint {
    const BehaviorScript *behavior;
    Vec3s pos;
    f32 radius, height;
    u32 safety;
};

struct AreaParams {
    f32 minX, maxX, minY, maxY, minZ, maxZ;
    u32 areaParamFlags;
    u32 numAvoidancePoints;
    const struct AvoidancePoint *avoidancePoints;
};

#define AREA_PARAM_FLAG_CHANGING_WATER_LEVEL (1 << 0)

#include "rando_address.h"
#include "rando_data.h"

#define MAX_DYNAMIC_POINTS 50
#define NO_FLOOR (-11000.0f)
#define NO_CEILING 20000.0f
#define CELLS 16
#define SQ(x) ((x) * (x))

bool gIgnoreCollisionDistance;

bool rando_places_match(void) {
    return gIgnoreCollisionDistance && gRandoRun.layout != 1;
}

static struct AvoidancePoint sDynamicPoints[MAX_DYNAMIC_POINTS];
static u32 sNumDynamicPoints;

/* ---- Collision ---- */

static bool outside_level(s32 x, s32 z) {
    return x <= -LEVEL_BOUNDARY_MAX || x >= LEVEL_BOUNDARY_MAX || z <= -LEVEL_BOUNDARY_MAX || z >= LEVEL_BOUNDARY_MAX;
}

static s32 cell_of(s32 coordinate) {
    return ((coordinate + LEVEL_BOUNDARY_MAX) / CELL_SIZE) & (CELLS - 1);
}

/* The game also files a surface under a cell when it's only near it. 1.1.2 doesn't, and what a search finds first
   depends on that. Runs from before that was known keep finding what they did. */
static bool reaches_cell(const struct Surface *s, s32 cellX, s32 cellZ) {
    s32 left = -LEVEL_BOUNDARY_MAX + cellX * CELL_SIZE, near = -LEVEL_BOUNDARY_MAX + cellZ * CELL_SIZE;
    s32 minX = min(s->vertex1[0], min(s->vertex2[0], s->vertex3[0])), maxX = max(s->vertex1[0], max(s->vertex2[0], s->vertex3[0]));
    s32 minZ = min(s->vertex1[2], min(s->vertex2[2], s->vertex3[2])), maxZ = max(s->vertex1[2], max(s->vertex2[2], s->vertex3[2]));
    if (gRandoRun.layout == 1) return true;
    return (maxX >= left || cellX == 0) && (minX < left + CELL_SIZE || cellX == CELLS - 1)
        && (maxZ >= near || cellZ == 0) && (minZ < near + CELL_SIZE || cellZ == CELLS - 1);
}

/* Where surfaces meet, the first one in the game's list counts. 1.1.2 sorts its lists by each surface's highest point,
   the game by its first corner. direction is 1 from high to low, -1 from low to high. */
static bool is_listed_first(const struct Surface *s, const struct Surface *other, s32 direction) {
    if (gRandoRun.layout == 1 || other == NULL) return false;
    if (s->upperY != other->upperY) return s->upperY * direction > other->upperY * direction;
    return s < other;
}

static f32 surface_height(const struct Surface *s, s32 x, s32 z) {
    return -(x * s->normal.x + s->normal.z * z + s->originOffset) / s->normal.y;
}

static bool inside_floor_triangle(const struct Surface *s, s32 x, s32 z) {
    s32 x1 = s->vertex1[0], z1 = s->vertex1[2], x2 = s->vertex2[0], z2 = s->vertex2[2], x3 = s->vertex3[0], z3 = s->vertex3[2];
    return (z1 - z) * (x2 - x1) - (x1 - x) * (z2 - z1) >= 0
        && (z2 - z) * (x3 - x2) - (x2 - x) * (z3 - z2) >= 0
        && (z3 - z) * (x1 - x3) - (x3 - x) * (z1 - z3) >= 0;
}

static bool inside_ceiling_triangle(const struct Surface *s, s32 x, s32 z) {
    s32 x1 = s->vertex1[0], z1 = s->vertex1[2], x2 = s->vertex2[0], z2 = s->vertex2[2], x3 = s->vertex3[0], z3 = s->vertex3[2];
    return (z1 - z) * (x2 - x1) - (x1 - x) * (z2 - z1) <= 0
        && (z2 - z) * (x3 - x2) - (x2 - x) * (z3 - z2) <= 0
        && (z3 - z) * (x1 - x3) - (x3 - x) * (z1 - z3) <= 0;
}

static f32 floor_below(f32 posX, f32 posY, f32 posZ, struct Surface **found) {
    s32 x = posX, y = posY, z = posZ, list;
    f32 best = NO_FLOOR;
    *found = NULL;
    if (outside_level(x, z)) return best;
    for (list = 0; list < 2; list++) {
        struct Surface *here = NULL;
        struct SurfaceNode *node = (list ? gStaticSurfacePartition : gDynamicSurfacePartition)
                                       [cell_of(z)][cell_of(x)][SPATIAL_PARTITION_FLOORS].next;
        for (; node != NULL; node = node->next) {
            struct Surface *s = node->surface;
            if (s->type == SURFACE_INTANGIBLE || s->type == SURFACE_CAMERA_BOUNDARY || s->normal.y == 0.0f
                || y + 78 < s->lowerY || !inside_floor_triangle(s, x, z)) continue;
            f32 height = surface_height(s, x, z);
            if ((height > best || (height == best && is_listed_first(s, here, 1))) && height <= y + 78) {
                best = height;
                *found = here = s;
            }
        }
    }
    return best;
}

static f32 ceiling_above(f32 posX, f32 posY, f32 posZ) {
    s32 x = posX, y = posY, z = posZ, list;
    f32 best = NO_CEILING;
    if (outside_level(x, z)) return best;
    for (list = 0; list < 2; list++) {
        struct SurfaceNode *node = (list ? gStaticSurfacePartition : gDynamicSurfacePartition)
                                       [cell_of(z)][cell_of(x)][SPATIAL_PARTITION_CEILS].next;
        for (; node != NULL; node = node->next) {
            struct Surface *s = node->surface;
            if (y > s->upperY || s->type == SURFACE_CAMERA_BOUNDARY || s->normal.y == 0.0f
                || !inside_ceiling_triangle(s, x, z)) continue;
            f32 height = surface_height(s, x, z);
            if (height <= best && y <= height) best = height;
        }
    }
    return best;
}

/* Is a point in front of the wall, seen along the axis the wall faces most? */
static bool inside_wall_triangle(const struct Surface *s, f32 x, f32 y, f32 z) {
    bool alongX = (s->flags & SURFACE_FLAG_X_PROJECTION) != 0;
    f32 p = alongX ? -z : x, facing = alongX ? s->normal.x : s->normal.z;
    const s16 *v[3] = { s->vertex1, s->vertex2, s->vertex3 };
    s32 i;
    for (i = 0; i < 3; i++) {
        const s16 *a = v[i], *b = v[(i + 1) % 3];
        f32 w1 = alongX ? -a[2] : a[0], w2 = alongX ? -b[2] : b[0], y1 = a[1], y2 = b[1];
        f32 side = (y1 - y) * (w2 - w1) - (w1 - p) * (y2 - y1);
        if (facing > 0.0f ? side > 0.0f : side < 0.0f) return false;
    }
    return true;
}

static void push_out_of_walls(Vec3s pos, f32 radius) {
    f32 x = pos[0], y = pos[1], z = pos[2];
    s32 cellX, cellZ, list;
    if (outside_level(x, z)) return;
    s32 fromX = cell_of(x - radius), toX = cell_of(x + radius), fromZ = cell_of(z - radius), toZ = cell_of(z + radius);
    for (cellX = fromX; cellX <= toX; cellX++) {
        for (cellZ = fromZ; cellZ <= toZ; cellZ++) {
            for (list = 0; list < 2; list++) {
                struct SurfaceNode *node = (list ? gStaticSurfacePartition : gDynamicSurfacePartition)
                                               [cellZ][cellX][SPATIAL_PARTITION_WALLS].next;
                for (; node != NULL; node = node->next) {
                    struct Surface *s = node->surface;
                    if (y < s->lowerY || y > s->upperY || s->type == SURFACE_CAMERA_BOUNDARY
                        || !reaches_cell(s, cellX, cellZ)) continue;
                    f32 offset = s->normal.x * x + s->normal.y * y + s->normal.z * z + s->originOffset;
                    if (offset < -radius || offset > radius || !inside_wall_triangle(s, x, y, z)) continue;
                    x += s->normal.x * (radius - offset);
                    z += s->normal.z * (radius - offset);
                }
            }
        }
    }
    /* Halves round away from zero, as when the original turns positions into whole numbers. */
    pos[0] = x + (x > 0.0f ? 0.5f : -0.5f);
    pos[2] = z + (z > 0.0f ? 0.5f : -0.5f);
}

#define ALMOST_ZERO __FLT_EPSILON__
#define MAGNITUDE(x) ((x) < 0.0f ? -(x) : (x))

static bool ray_hits(Vec3f origin, Vec3f dir, f32 reach, struct Surface *s, f32 *length) {
    Vec3f v0, v1, v2, e1, e2, h, t, q;
    if (s->type == SURFACE_INTANGIBLE || (s->flags & SURFACE_FLAG_NO_CAM_COLLISION)) return false;
    vec3s_to_vec3f(v0, s->vertex1);
    vec3s_to_vec3f(v1, s->vertex2);
    vec3s_to_vec3f(v2, s->vertex3);
    vec3f_dif(e1, v1, v0);
    vec3f_dif(e2, v2, v0);
    vec3f_cross(h, dir, e2);
    f32 det = vec3f_dot(e1, h);
    if (det > -ALMOST_ZERO && det < ALMOST_ZERO) return false;
    f32 f = 1.0f / det;
    vec3f_dif(t, origin, v0);
    f32 u = f * vec3f_dot(t, h);
    if (u < 0.0f || u > 1.0f) return false;
    vec3f_cross(q, t, e1);
    f32 v = f * vec3f_dot(dir, q);
    if (v < 0.0f || u + v > 1.0f) return false;
    *length = f * vec3f_dot(e2, q);
    return *length > ALMOST_ZERO && *length <= reach;
}

static void ray_cell(s32 cellX, s32 cellZ, Vec3f origin, Vec3f dir, f32 reach, struct Surface **hit, f32 *nearest) {
    static const s32 kinds[] = { SPATIAL_PARTITION_CEILS, SPATIAL_PARTITION_FLOORS, SPATIAL_PARTITION_WALLS };
    f32 end = origin[1] + dir[1] * reach, top = max(origin[1], end), bottom = min(origin[1], end), length;
    s32 i, list;
    if (cellX < 0 || cellX >= CELLS || cellZ < 0 || cellZ >= CELLS) return;
    for (i = 0; i < 3; i++) {
        for (list = 0; list < 2; list++) {
            struct Surface *here = NULL;
            struct SurfaceNode *node = (list ? gDynamicSurfacePartition : gStaticSurfacePartition)[cellZ][cellX][kinds[i]].next;
            for (; node != NULL; node = node->next) {
                struct Surface *s = node->surface;
                if (s->lowerY > top || s->upperY < bottom || !reaches_cell(s, cellX, cellZ)) continue;
                if (ray_hits(origin, dir, reach, s, &length) && length <= *nearest) {
                    /* Here the last one counts. Walls are in the same order in both games. */
                    if (i < 2 && length == *nearest && is_listed_first(s, here, i == 0 ? -1 : 1)) continue;
                    *hit = here = s;
                    *nearest = length;
                }
            }
        }
    }
}

/* The first surface between origin and origin + ray, or NULL. */
static struct Surface *surface_on_ray(Vec3f origin, Vec3f ray) {
    struct Surface *hit = NULL;
    f32 reach = sqrtf(vec3f_dot(ray, ray)), nearest = reach;
    Vec3f dir;
    s32 i;
    if (reach == 0.0f) return NULL;
    for (i = 0; i < 3; i++) dir[i] = ray[i] / reach;

    f32 x = (origin[0] + LEVEL_BOUNDARY_MAX) / CELL_SIZE, z = (origin[2] + LEVEL_BOUNDARY_MAX) / CELL_SIZE;
    s32 cellX = x, cellZ = z;
    f32 step = 4 * max(MAGNITUDE(ray[0]), MAGNITUDE(ray[2])) / CELL_SIZE;
    if (step == 0.0f) {
        ray_cell(cellX, cellZ, origin, dir, reach, &hit, &nearest);
        return hit;
    }
    f32 dx = ray[0] / step / CELL_SIZE, dz = ray[2] / step / CELL_SIZE;
    for (i = 0; i < step && hit == NULL; i++) {
        s32 oldX = cellX, oldZ = cellZ;
        ray_cell(cellX, cellZ, origin, dir, reach, &hit, &nearest);
        x += dx;
        z += dz;
        /* Nothing is outside the grid, so stop there. */
        if (x < -1.0f || x > CELLS + 1.0f || z < -1.0f || z > CELLS + 1.0f) break;
        cellX = x;
        cellZ = z;
        if (oldX != cellX && oldZ != cellZ) {
            ray_cell(cellX, oldZ, origin, dir, reach, &hit, &nearest);
            ray_cell(oldX, cellZ, origin, dir, reach, &hit, &nearest);
        }
    }
    return hit;
}

/* Looks around in eight directions. Seeing the back of a surface means the spot is inside something. */
static bool is_inside_geometry(Vec3s pos) {
    Vec3f from = { pos[0], pos[1] + 50.0f, pos[2] };
    s32 i;
    for (i = 0; i < 8; i++) {
        s16 yaw = i * 0x2000;
        Vec3f ray = { 0x10000 * sins(yaw), 0.0f, 0x10000 * coss(yaw) };
        struct Surface *s = surface_on_ray(from, ray);
        if (s != NULL && s->normal.x * ray[0] + s->normal.z * ray[2] > 0.0f) return true;
    }
    return false;
}

/* ---- What makes a spot good ---- */

static bool is_slippery(s16 type) {
    switch (type) {
        case SURFACE_SLIPPERY: case SURFACE_NOISE_SLIPPERY: case SURFACE_HARD_SLIPPERY: case SURFACE_NO_CAM_COL_SLIPPERY:
        case SURFACE_VERY_SLIPPERY: case SURFACE_ICE: case SURFACE_HARD_VERY_SLIPPERY: case SURFACE_NOISE_VERY_SLIPPERY:
            return true;
    }
    return false;
}

static bool is_burning_or_quicksand(s16 type) {
    switch (type) {
        case SURFACE_BURNING: case SURFACE_DEEP_QUICKSAND: case SURFACE_INSTANT_QUICKSAND:
        case SURFACE_DEEP_MOVING_QUICKSAND: case SURFACE_SHALLOW_MOVING_QUICKSAND: case SURFACE_QUICKSAND:
        case SURFACE_MOVING_QUICKSAND: case SURFACE_INSTANT_MOVING_QUICKSAND:
            return true;
    }
    return false;
}

static bool is_never_a_floor(s16 type) {
    switch (type) {
        case SURFACE_DEATH_PLANE: case SURFACE_INTANGIBLE: case SURFACE_VERTICAL_WIND: case SURFACE_WARP:
        case SURFACE_INSTANT_WARP_1B: case SURFACE_INSTANT_WARP_1C: case SURFACE_INSTANT_WARP_1D: case SURFACE_INSTANT_WARP_1E:
        case SURFACE_CAMERA_BOUNDARY:
            return true;
    }
    return type >= SURFACE_PAINTING_WOBBLE_A6;
}

static bool is_floor_safe(struct Surface *floor, u8 floorSafety, u32 flags) {
    u32 difficulty = gRandoRun.settings.spawnDifficulty;
    f32 steepest = difficulty == DIFFICULTY_EASY ? 0.85f : difficulty == DIFFICULTY_HARD ? 0.3f : 0.7f;

    /* Nothing on the ground, or in Dire, Dire Docks, goes on a moving platform. */
    if ((floorSafety == FLOOR_SAFETY_HIGH || gCurrLevelNum == LEVEL_DDD) && (floor->flags & SURFACE_FLAG_DYNAMIC)) return false;
    if (floorSafety == FLOOR_SAFETY_HIGH || (flags & RAND_TYPE_SAFE)) steepest = 0.95f;
    if (floor->normal.y <= steepest) return false;
    if ((flags & RAND_TYPE_SAFE) && floorSafety == FLOOR_SAFETY_HIGH && is_slippery(floor->type)
        && floor->normal.y <= 0.99f) return false;

    if (is_never_a_floor(floor->type)) return false;
    if (is_burning_or_quicksand(floor->type)) {
        return difficulty == DIFFICULTY_HARD && floorSafety == FLOOR_SAFETY_LOW && !(flags & RAND_TYPE_SAFE);
    }
    return true;
}

static bool is_near_point(Vec3s pos, struct Object *obj, const struct AvoidancePoint *point) {
    u32 difficulty = gRandoRun.settings.spawnDifficulty;
    if (point->safety == AVOIDANCE_SAFETY_MED && difficulty != DIFFICULTY_EASY) return false;
    if (point->safety == AVOIDANCE_SAFETY_HARD && difficulty == DIFFICULTY_HARD) return false;
    if (point->behavior != bhvStub && obj->behavior != segmented_to_virtual(point->behavior)) return false;
    return (f32) SQ(pos[0] - point->pos[0]) + (f32) SQ(pos[2] - point->pos[2]) < SQ(point->radius)
        && pos[1] > point->pos[1] && pos[1] < point->pos[1] + point->height;
}

static bool is_near_any_point(Vec3s pos, struct Object *obj, const struct AreaParams *area) {
    u32 i;
    for (i = 0; i < area->numAvoidancePoints; i++) {
        if (is_near_point(pos, obj, &area->avoidancePoints[i])) return true;
    }
    for (i = 0; i < sNumDynamicPoints; i++) {
        if (is_near_point(pos, obj, &sDynamicPoints[i])) return true;
    }
    return false;
}

void create_dynamic_avoidance_point(Vec3f pos, f32 radius, f32 height, f32 downOffset) {
    if (sNumDynamicPoints == MAX_DYNAMIC_POINTS) return;
    struct AvoidancePoint *point = &sDynamicPoints[sNumDynamicPoints++];
    point->behavior = bhvStub;
    point->pos[0] = pos[0];
    point->pos[1] = pos[1] - downOffset;
    point->pos[2] = pos[2];
    point->radius = radius;
    point->height = height;
    point->safety = AVOIDANCE_SAFETY_ALL;
}

void rando_place_new_area(void) {
    gIgnoreCollisionDistance = true;
    sNumDynamicPoints = 0;
}

f32 get_val_in_range_uniform(f32 min, f32 max, tinymt32_t *random) {
    if (min > max) return min;
    return tinymt32_generate_float(random) * (max - min) + min;
}

/* ---- The search ---- */

static const struct AreaParams *current_area(void) {
    s32 level = gCurrLevelNum - LEVEL_BBH;
    if (level < 0 || level >= ARRAY_COUNT(sLevelParams) || sLevelParams[level] == NULL) return NULL;
    return &sLevelParams[level][gCurrAreaIndex - 1];
}

/* Slides start at the top and give their stars at the bottom, and so on. */
static void narrow_limits(struct AreaParams *area, u32 flags) {
    if (gCurrLevelNum == LEVEL_THI && gCurrAreaIndex == 3) {
        if (flags & RAND_TYPE_THI_A3_ABOVE_MESH) area->minY = 2200;
        else area->maxY = 1750;
    } else if (gCurrLevelNum == LEVEL_PSS) {
        if (flags & RAND_TYPE_SPAWN_TOP_OF_SLIDE) {
            area->minY = 6100;
            area->minX = 3100;
        } else if (flags & RAND_TYPE_SPAWN_BOTTOM_OF_SLIDE) {
            area->maxY = -3500;
            area->minZ = 4000;
        } else {
            area->minY = -1000;
        }
    } else if (gCurrLevelNum == LEVEL_CCM && gCurrAreaIndex == 2) {
        if (flags & RAND_TYPE_SPAWN_TOP_OF_SLIDE) {
            area->minY = 6600;
            area->maxX = -4800;
        } else if (flags & RAND_TYPE_SPAWN_BOTTOM_OF_SLIDE) {
            area->maxY = -3900;
            area->maxZ = -6400;
        }
    }
}

struct Search {
    struct Object *obj;
    struct AreaParams area;
    f32 minHeight, maxHeight;
    tinymt32_t *random;
    u8 floorSafety;
    u32 flags;
};

static bool try_position(const struct Search *search, Vec3s pos) {
    const struct AreaParams *area = &search->area;
    tinymt32_t *random = search->random;
    u32 flags = search->flags;
    bool isHard = gRandoRun.settings.spawnDifficulty == DIFFICULTY_HARD;
    bool waterChanges = (area->areaParamFlags & AREA_PARAM_FLAG_CHANGING_WATER_LEVEL) != 0;
    bool canBeUnderwater = waterChanges || (flags & (RAND_TYPE_CAN_BE_UNDERWATER | RAND_TYPE_MUST_BE_UNDERWATER));
    bool overHighDrop = false;
    f32 wallRadius = (flags & RAND_TYPE_SPAWN_FAR_FROM_WALLS) ? 300.0f : 50.0f;
    f32 highestAboveFloor = gCurrLevelNum == LEVEL_BBH ? 350.0f : 800.0f;
    struct Surface *floor, *highFloor;

    pos[0] = get_val_in_range_uniform(area->minX, area->maxX, random);
    pos[1] = get_val_in_range_uniform(area->minY, area->maxY, random);
    pos[2] = get_val_in_range_uniform(area->minZ, area->maxZ, random);

    f32 floorHeight = floor_below(pos[0], pos[1] + 20, pos[2], &floor);
    if (floor == NULL || pos[1] - floorHeight > highestAboveFloor) return false;
    if (floorHeight + 20 <= area->maxY) pos[1] = floorHeight + 20;

    /* Out of walls first: a push could end outside the level or in a ceiling. */
    push_out_of_walls(pos, wallRadius);
    floorHeight = floor_below(pos[0], pos[1], pos[2], &floor);
    if (floor == NULL || pos[1] - floorHeight > highestAboveFloor) return false;
    pos[1] = floorHeight;
    if (!is_floor_safe(floor, search->floorSafety, flags)) return false;
    s8 room = floor->room;

    f32 water = find_water_level(pos[0], pos[2]);
    f32 minHeight = pos[1] + search->minHeight, maxHeight = pos[1] + search->maxHeight;

    /* Things that may be underwater can be anywhere between the ground and the surface. */
    if ((flags & RAND_TYPE_MUST_BE_UNDERWATER)
        || (search->floorSafety != FLOOR_SAFETY_HIGH && canBeUnderwater && water > maxHeight && !waterChanges)) {
        maxHeight = water;
    }
    /* Mario always starts above the water. */
    if (search->obj->behavior == segmented_to_virtual(bhvSpinAirborneWarp) && water > pos[1]) {
        minHeight = water + search->minHeight;
        maxHeight = water + search->maxHeight;
    }
    if (gCurrLevelNum == LEVEL_BBH && pos[1] < water && maxHeight > water) maxHeight = water + 100.0f;
    if (maxHeight > area->maxY) maxHeight = area->maxY;
    /* On hard, half of these go anywhere in the sky where there's a wing cap to reach them. */
    if (isHard && (flags & RAND_TYPE_HARD_HEIGHT)
        && (gCurrLevelNum == LEVEL_BOB || (gCurrLevelNum == LEVEL_SSL && gCurrAreaIndex == 1))
        && (tinymt32_generate_u32(random) & 2) == 0) {
        maxHeight = area->maxY;
    }
    pos[1] = get_val_in_range_uniform(minHeight, maxHeight, random);

    if (isHard && search->floorSafety == FLOOR_SAFETY_LOW && !(flags & RAND_TYPE_SAFE)) {
        /* Off to the side, possibly over an edge, but not through a surface. */
        Vec3f old, shift;
        vec3s_to_vec3f(old, pos);
        pos[0] += get_val_in_range_uniform(-200, 200, random);
        pos[2] += get_val_in_range_uniform(-200, 200, random);
        push_out_of_walls(pos, wallRadius);
        shift[0] = pos[0] - old[0];
        shift[1] = pos[1] - old[1];
        shift[2] = pos[2] - old[2];
        if (surface_on_ray(old, shift) != NULL) return false;
        water = find_water_level(pos[0], pos[2]);
        floorHeight = floor_below(pos[0], pos[1], pos[2], &floor);
        if (floor == NULL) return false;
        room = floor->room;
        overHighDrop = pos[1] - floorHeight > 800.0f;
    }

    f32 ceiling = ceiling_above(pos[0], floorHeight + 80, pos[2]);
    if (pos[1] > ceiling - (overHighDrop ? 200.0f : 100.0f)) return false;

    /* Not under a floor, unless that floor is far above. */
    f32 highFloorHeight = floor_below(pos[0], ceiling - 80, pos[2], &highFloor);
    if (highFloorHeight > pos[1] + 20 && highFloorHeight - pos[1] < 1500) return false;
    if (pos[1] - highFloorHeight < search->minHeight - 50.0f) return false;

    if (!canBeUnderwater && water > pos[1]) return false;
    if ((flags & RAND_TYPE_MUST_BE_UNDERWATER) && water < pos[1]) return false;
    /* Rooms with only a few ways out. */
    if ((flags & RAND_TYPE_LIMITED_BBH_HMC_SPAWNS)
        && ((gCurrLevelNum == LEVEL_BBH && room == 9) || (gCurrLevelNum == LEVEL_HMC && room == 8))) return false;

    return !is_near_any_point(pos, search->obj, area) && !is_inside_geometry(pos);
}

static u32 gave_up(struct Object *obj) {
    fprintf(stderr, "no free place for object %u: seed %u level %d area %d\n", obj->randoId, gRandoRun.seed,
            gCurrLevelNum, gCurrAreaIndex);
    return RANDO_MAX_TRIES + 1;
}

u32 get_safe_position(struct Object *obj, Vec3s pos, f32 minHeight, f32 maxHeight, tinymt32_t *random,
                      u8 floorSafety, u32 flags) {
    const struct AreaParams *params = current_area();
    Vec3s found;
    u32 tries;

    if (params == NULL) return gave_up(obj);

    /* In nonstop mode Mario stays in the level after a star, so he must be able to land. */
    if (gRandoRun.settings.nonstop == 1
        && (obj->behavior == segmented_to_virtual(bhvStar) || obj->behavior == segmented_to_virtual(bhvStarSpawnCoordinates)
            || obj->behavior == segmented_to_virtual(bhvHiddenRedCoinStar) || obj->behavior == segmented_to_virtual(bhvHiddenStar))) {
        floorSafety = FLOOR_SAFETY_MEDIUM;
        flags |= RAND_TYPE_SAFE;
    }
    struct Search search = { obj, *params, minHeight, maxHeight, random, floorSafety, flags };
    narrow_limits(&search.area, flags);

    for (tries = 1; tries <= RANDO_MAX_TRIES; tries++) {
        if (try_position(&search, found)) {
            pos[0] = found[0];
            pos[1] = found[1];
            pos[2] = found[2];
            if (flags & RAND_TYPE_CREATE_AVOIDANCE_POINT) {
                Vec3f at = { found[0], found[1], found[2] };
                create_dynamic_avoidance_point(at, 100.0f, 200.0f, 50.0f);
            }
            return tries;
        }
    }
    return gave_up(obj);
}

/* Coins in the two wing cap levels can be anywhere in the air. */
static u32 place_in_the_sky(struct Object *obj, tinymt32_t *random) {
    static const s16 limits[2][6] = { { -2000, 2000, -1800, 1000, -2000, 2000 }, { -4000, 4000, -2000, 4000, -4000, 4000 } };
    const s16 *l = limits[gCurrLevelNum == LEVEL_WMOTR];
    u32 tries;
    for (tries = 1; tries <= RANDO_MAX_TRIES; tries++) {
        struct Surface *floor;
        f32 x = get_val_in_range_uniform(l[0], l[1], random);
        f32 y = get_val_in_range_uniform(l[2], l[3], random);
        f32 z = get_val_in_range_uniform(l[4], l[5], random);
        f32 ceiling = ceiling_above(x, floor_below(x, y, z, &floor) + 80, z);
        if (y > ceiling - 100.0f || y < floor_below(x, ceiling - 80, z, &floor) - 20.0f) continue;
        Vec3s whole = { x + (x > 0.0f ? 0.5f : -0.5f), y + (y > 0.0f ? 0.5f : -0.5f), z + (z > 0.0f ? 0.5f : -0.5f) };
        if (is_inside_geometry(whole)) continue;
        obj->oPosX = x;
        obj->oPosY = y;
        obj->oPosZ = z;
        return tries;
    }
    return gave_up(obj);
}

static void replace_object(struct Object *obj, u32 model, const BehaviorScript *behavior, s32 behParams) {
    struct Object *other = spawn_object_abs_with_rot(&gMacroObjectDefaultParent, 0, model, behavior,
                                                     obj->oPosX, obj->oPosY, obj->oPosZ, 0, 0, 0);
    other->oBehParams = behParams;
    other->randoId = obj->randoId;
    other->randoAddress = obj->randoAddress;
    other->coinSource = obj->coinSource;
    obj_mark_for_deletion(obj);
}

/* When only important objects move, ! boxes with a star turn into the star and other boxes stay. */
static bool replace_star_box(struct Object *obj, u32 *flags) {
    s32 content = obj->oBehParams2ndByte, star = -1;
    if ((gCurrLevelNum == LEVEL_JRB && gCurrAreaIndex == 2) || gCurrLevelNum == LEVEL_PSS) return false;
    *flags &= ~RAND_TYPE_IMPORTANT;
    if (content == 8) star = (obj->oBehParams >> 24) & 0xFF;
    else if (content >= 10 && content <= 14) star = content - 9;
    if (star == -1) return false;
    replace_object(obj, MODEL_STAR, bhvStar, star << 24);
    return true;
}

void rando_randomize_object(struct Object *obj, u32 flags) {
    const struct RandoSettings *settings = &gRandoRun.settings;
    u32 difficulty = settings->spawnDifficulty, tries = 0;
    bool isCoin = obj->behavior == segmented_to_virtual(bhvYellowCoin);
    tinymt32_t random;
    Vec3s pos;

    if (obj->randoId == 0) {
        fprintf(stderr, "object without a number: level %d area %d\n", gCurrLevelNum, gCurrAreaIndex);
    }
    u32 address = obj->randoAddress != 0 ? obj->randoAddress : rando_object_address(obj->randoId);
    tinymt32_init(&random, rando_object_seed(gRandoRun.layout, gRandoRun.seed, obj->randoId, address));

    if (!settings->allObjects && obj->behavior == segmented_to_virtual(bhvExclamationBox) && replace_star_box(obj, &flags)) return;

    /* A few coins turn out to be a moneybag. */
    if (difficulty != DIFFICULTY_EASY && isCoin
        && tinymt32_generate_float(&random) < (difficulty == DIFFICULTY_HARD ? 1 / 50.0f : 1 / 200.0f)) {
        replace_object(obj, MODEL_YELLOW_COIN, bhvMoneybagHiddenRando, 0);
        return;
    }

    if ((settings->allObjects || (flags & RAND_TYPE_IMPORTANT)) && (settings->starSpawns || !(flags & RAND_TYPE_RANDO_STAR))) {
        if ((gCurrLevelNum == LEVEL_TOTWC || gCurrLevelNum == LEVEL_WMOTR)
            && (isCoin || obj->behavior == segmented_to_virtual(bhvRedCoin) || obj->behavior == segmented_to_virtual(bhvCoinFormation))) {
            tries = place_in_the_sky(obj, &random);
            obj->oFaceAngleYaw = (s16) (s32) get_val_in_range_uniform(0, 65536, &random);
            if (gRandoDumping) rando_dump_object(obj, tries);
            return;
        }

        u8 safety = (flags & RAND_TYPE_SAFE) ? FLOOR_SAFETY_MEDIUM : FLOOR_SAFETY_LOW;
        if (flags & RAND_TYPE_MAX_VARIATION) {
            static const f32 highest[] = { 500.0f, 600.0f, 660.0f };
            tries = get_safe_position(obj, pos, 300.0f, highest[difficulty], &random, safety, flags);
        } else if (flags & RAND_TYPE_GROUNDED) {
            tries = get_safe_position(obj, pos, 0.0f, 0.0f, &random, FLOOR_SAFETY_HIGH, flags);
        } else if (flags & RAND_TYPE_MIN_VARIATION) {
            static const f32 highest[] = { 100.0f, 170.0f, 250.0f };
            tries = get_safe_position(obj, pos, 50.0f, highest[difficulty], &random, safety, flags);
        }

        if (tries != 0 && tries <= RANDO_MAX_TRIES) {
            obj->oPosX = pos[0];
            obj->oPosY = pos[1];
            obj->oPosZ = pos[2];
            if (obj->behavior != segmented_to_virtual(bhvPushableMetalBox)) {
                obj->oFaceAngleYaw = (s16) (s32) get_val_in_range_uniform(0, 65536, &random);
            }
        }
        obj->oHomeX = obj->oPosX;
        obj->oHomeY = obj->oPosY;
        obj->oHomeZ = obj->oPosZ;
        obj->oMoveAngleYaw = obj->oFaceAngleYaw;
        if (gRandoDumping && tries != 0) rando_dump_object(obj, tries);
    }

    if (obj->behavior == segmented_to_virtual(bhvMessagePanel)) {
        s32 message = get_val_in_range_uniform(0, 169, &random);
        obj->oBehParams2ndByte = message == 20 ? 0 : message; /* 20 is Peach's letter, which has its own screen */
    }
}

/* Where Mario starts, where released stars land and how enemies move don't follow the seed, as in 1.1.2. */
static tinymt32_t sLoose;

void rando_loose_init(u32 seed) {
    tinymt32_init(&sLoose, seed);
}

u32 rando_loose_number(void) {
    return tinymt32_generate_u32(&sLoose);
}

void rando_place_star(struct Object *star) {
    Vec3s pos = { star->oHomeX, star->oHomeY, star->oHomeZ };
    if (!gRandoRun.settings.starSpawns) return;
    u32 tries = get_safe_position(star, pos, 400.0f, 700.0f, &sLoose, FLOOR_SAFETY_LOW,
                                  RAND_TYPE_MAX_VARIATION | RAND_TYPE_CAN_BE_UNDERWATER | RAND_TYPE_THI_A3_ABOVE_MESH
                                      | RAND_TYPE_SPAWN_BOTTOM_OF_SLIDE | RAND_TYPE_LIMITED_BBH_HMC_SPAWNS
                                      | RAND_TYPE_CREATE_AVOIDANCE_POINT);
    if (gRandoDumping) rando_dump_spot(star, rando_hash(gCurrAreaIndex, star->oBehParams >> 24), pos[0], pos[1], pos[2], tries);
    if (tries <= RANDO_MAX_TRIES) {
        star->oHomeX = pos[0];
        star->oHomeY = pos[1];
        star->oHomeZ = pos[2];
    }
}

void rando_place_start(struct Object *warp, Vec3s pos) {
    if (gCurrCourseNum == COURSE_NONE || !gRandoRun.settings.levelSpawn) return;
    u32 tries = get_safe_position(warp, pos, 700.0f, 900.0f, &sLoose, FLOOR_SAFETY_HIGH,
                                  RAND_TYPE_MAX_VARIATION | RAND_TYPE_CAN_BE_UNDERWATER | RAND_TYPE_SPAWN_TOP_OF_SLIDE
                                      | RAND_TYPE_LIMITED_BBH_HMC_SPAWNS | RAND_TYPE_SAFE);
    if (gRandoDumping) rando_dump_spot(warp, warp->randoId, pos[0], pos[1], pos[2], tries);
}
