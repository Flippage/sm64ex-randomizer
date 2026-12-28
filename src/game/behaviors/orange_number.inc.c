// orange_number.c.inc

void bhv_orange_number_init(void) {
    o->oAnimState = o->oBehParams2ndByte;
    o->oVelY = 26.0f;
}

void bhv_orange_number_loop(void) {
    struct Object *sp1C;

    // The number of a star or treasure chest stays above it.
    if (o->oOrangeNumType != ORANGE_NUM_JUMPS) {
        o->oPosX = o->parentObj->oPosX;
        o->oPosY = o->parentObj->oPosY + (o->oOrangeNumType == ORANGE_NUM_STAR ? 150.0f : 250.0f);
        o->oPosZ = o->parentObj->oPosZ;
        return;
    }

    o->oPosY += o->oVelY;
    o->oVelY -= 2.0f;
    if (o->oVelY < -21.0f)
        o->oVelY = 14.0;

    if (o->oTimer == 35) {
        sp1C = spawn_object(o, MODEL_SPARKLES, bhvGoldenCoinSparkles);
        sp1C->oPosY -= 30.f;
        o->activeFlags = ACTIVE_FLAG_DEACTIVATED;
    }
}
