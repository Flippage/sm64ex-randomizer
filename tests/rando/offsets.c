/* Prints struct layouts for drive.py. Built by tests/rando/offsets.sh. */
#include <stdio.h>
#include <stddef.h>
#include "sm64.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/camera.h"
#include "game/save_file.h"
#include "game/object_list_processor.h"
#include "object_fields.h"
#define F(s, m) fprintf(f, "%s.%s=%u\n", #s, #m, (unsigned) offsetof(struct s, m))
#undef main
int main(int argc, char **argv) {
    static struct Object obj;
    struct Object *o = &obj;
    FILE *f = fopen(argv[argc - 1], "wb");
    if (f == NULL) return 1;
#define O(m) fprintf(f, "Object.%s=%u\n", #m, (unsigned) ((char *) &o->m - (char *) o))
    F(MarioState, pos); F(MarioState, vel); F(MarioState, forwardVel); F(MarioState, faceAngle);
    F(MarioState, action); F(MarioState, actionTimer); F(MarioState, waterLevel); F(MarioState, numStars); F(MarioState, numCoins); F(MarioState, health);
    F(MarioState, numLives); F(MarioState, flags); F(MarioState, capTimer); F(MarioState, floorHeight); F(MarioState, intendedYaw);
    O(activeFlags); O(curBhvCommand); O(oHomeX); O(behavior); O(randoId); O(starColor); O(oHiddenStarTriggerCounter); O(coinSource); O(coinSlot); O(coinValue); O(coinSpent); O(spent); O(oInteractStatus); O(oFloorType); O(oForwardVel); O(oVelY); O(oHeldState); O(oIntangibleTimer); O(oPosX); O(oAction); O(oSubAction); O(oHealth); O(oBehParams); O(oBehParams2ndByte); O(oTimer);
    O(parentObj); O(oKoopaRaceEndpointRaceStatus); O(oRacingPenguinMarioWon); O(oWigglerTextStatus); O(oWigglerSquishSpeed);
    F(MarioBodyState, modelState); F(Controller, controllerData);
    fprintf(f, "OSContPad.size=%u\nOSContPad.ext_stick_x=%u\n", (unsigned) sizeof(OSContPad), (unsigned) offsetof(OSContPad, ext_stick_x));
    F(Camera, cutscene); F(Area, camera); F(Area, index); F(Area, musicParam2); F(Area, warpNodes); F(Area, paintingWarpNodes);
    F(Object, header.gfx.unk38.animFrame);
    O(header.gfx.node.flags); O(oDrawingDistance); O(oDistanceToMario);
    fprintf(f, "Vtx.cn=%u\n", (unsigned) offsetof(Vtx, v.cn));
    F(SaveFile, flags); F(SaveFile, courseStars); F(SaveFile, courseCoinScores);
    fprintf(f, "Object.size=%u\nSaveFile.size=%u\npool=%d\n", (unsigned) sizeof(struct Object),
            (unsigned) sizeof(struct SaveFile), OBJECT_POOL_CAPACITY);
    return fclose(f);
}
