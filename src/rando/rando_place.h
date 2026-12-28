#ifndef RANDO_PLACE_H
#define RANDO_PLACE_H

#include "types.h"
#include "rando_rng.h"

enum FloorSafeLevels {
    FLOOR_SAFETY_LOW,    /* most hovering objects */
    FLOOR_SAFETY_MEDIUM, /* never above dangerous floors: ! boxes and nonstop stars */
    FLOOR_SAFETY_HIGH    /* never on slippery or steep floors: things on the ground and starting spots */
};

/* A search that finds nothing by then leaves the object where the original game has it. */
#define RANDO_MAX_TRIES 10000

/* True while an area's first step runs. Moving platforms are then solid at any distance,
   so where Mario starts doesn't change where objects go. */
extern bool gIgnoreCollisionDistance;

/* Call when an area loads, before its objects. */
void rando_place_new_area(void);
/* Call in an area's first step, once all its platforms are there, and again when the step is over.
   Stars that appear later are placed by how things were then. */
void rando_place_keep_platforms(void);
void rando_place_area_ready(void);
/* Keeps later objects away from a spot. */
void create_dynamic_avoidance_point(Vec3f pos, f32 radius, f32 height, f32 downOffset);
/* Finds a free spot minHeight to maxHeight above a floor. Returns the number of tries,
   or RANDO_MAX_TRIES + 1 with pos unchanged when there is none. */
u32 get_safe_position(struct Object *obj, Vec3s pos, f32 minHeight, f32 maxHeight, tinymt32_t *random,
                      u8 floorSafety, u32 flags);
/* Only uniform for floats. [min, max) */
f32 get_val_in_range_uniform(f32 min, f32 max, tinymt32_t *random);
/* Where a star that something releases ends up. Changes its home. The id is the releaser's. */
void rando_place_star(struct Object *star, u32 id);
/* Where Mario comes into a level, which differs each time. */
void rando_place_start(struct Object *warp, Vec3s pos);
/* The RANDOMIZE_OBJ(flags) behavior command. */
void rando_randomize_object(struct Object *obj, u32 flags);

#endif
