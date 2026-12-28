/* The entrance and star door code of SM64 Randomizer v1.1.2 (d3e17f28), unchanged, to compare ours with. */

enum StarDoorReqIDs {
    ORIGINAL_STAR_REQ_WF,
    ORIGINAL_STAR_REQ_PSS,
    ORIGINAL_STAR_REQ_JRB,
    ORIGINAL_STAR_REQ_CCM,
    ORIGINAL_STAR_REQ_BITDW,
    ORIGINAL_STAR_REQ_BASEMENT,
    ORIGINAL_STAR_REQ_BBH,
    ORIGINAL_STAR_REQ_TOTWC,
    ORIGINAL_STAR_REQ_HMC,
    ORIGINAL_STAR_REQ_DDD,
    ORIGINAL_STAR_REQ_SL,
    ORIGINAL_STAR_REQ_THI,
    ORIGINAL_STAR_REQ_TIPPY,
    ORIGINAL_STAR_REQ_UPSTAIRS,
    ORIGINAL_STAR_REQ_BITS,
    ORIGINAL_STAR_REQ_MAX
};

struct OptionsSettings {
    union {
        struct {
            u32 padding:14; // to make sure settings ids are small

            u32 keepStructure:1;
            u32 randomLevelWarp:1;
            u32 adjustedExits:2;
            u32 objectRandomization:1;
            u32 nonstopMode:2;
            u32 safeSpawns:2;
            u32 randomizeStarSpawns:1;
            u32 randomStarDoorCounts:2;
            u32 randomLevelSpawn:1;
            u32 starDoorRequirement:4;
            u32 demonOn:1;
        } s;
        u32 w;
    } gameplay;
    union {
        struct {
            u32 marioColors:2;
            u32 musicOn:2;
            u32 skyboxOn:1;
            u32 coinsOn:1;
            u32 starColors:2;
        } s;
        u32 w;
    } cosmetic;
};

static struct OptionsSettings gOptionsSettings;
static u32 gRandomizerGameSeed;
static u8 gStarDoorReqLUT[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 119};

static u8 original_gRequiredStars[ORIGINAL_STAR_REQ_MAX];

static u8 sRemainingWarpsStatic[23] = {4,5,7,8,9,10,11,12,13,14,15,17,18,19,20,22,23,24,27,28,29,31,36};
static u8 sRemainingWarpsTemp[23];
static u8 sB1WarpsStatic[9] = { LEVEL_BOB, LEVEL_WF, LEVEL_CCM, LEVEL_JRB, LEVEL_PSS, LEVEL_BITDW, LEVEL_BBH, LEVEL_TOTWC, LEVEL_SA };
static u8 sB1WarpsTemp[9];
static u8 sB2WarpsStatic[7] = { LEVEL_SSL, LEVEL_LLL, LEVEL_HMC, LEVEL_COTMC, LEVEL_DDD, LEVEL_BITFS, LEVEL_VCUTM };
static u8 sB2WarpsTemp[7];
static u8 sB3WarpsStatic[7] = { LEVEL_WDW, LEVEL_TTM, LEVEL_SL, LEVEL_THI, LEVEL_RR, LEVEL_TTC, LEVEL_WMOTR };
static u8 sB3WarpsTemp[7];
static u8 gWarpDestinationsStatic[37] = {0,0,0,0,4,5,0,7,8,9,10,11,12,13,14,15,0,17,18,19,20,0,22,23,24,0,0,27,28,29,0,31,0,0,0,0,36};
static u8 original_gWarpDestinations[37];

// Only uniform if used for floats. [min, max)
static f32 get_val_in_range_uniform(f32 min, f32 max, tinymt32_t *randomState) {
    if (min > max)
        return min;
    return (tinymt32_generate_float(randomState) * (max - min)) + min;
}

static u16 calulate_star_total(u32 level) {
    switch (original_gWarpDestinations[level]) {
        case LEVEL_PSS:
        return 2;

        case LEVEL_BITDW:
        case LEVEL_SA:
        case LEVEL_TOTWC:
        case LEVEL_COTMC:
        case LEVEL_BITFS:
        case LEVEL_VCUTM:
        case LEVEL_BITS: // Just to be thorough
        return 1;

        case LEVEL_HMC:
        return calulate_star_total(LEVEL_COTMC) + 7; // Is fine since original_gWarpDestinations[LEVEL_COTMC] =/= LEVEL_HMC
        break;

        case LEVEL_BOB:
        case LEVEL_SSL:
        return 6; // tryna watch out for wing cap
        case LEVEL_WMOTR:
        return 0; // same

        default:
        return 7;
    }
}

// Get the maximum requirement for a star door based on:
// BitS requirement
// If no keep structure, layer (0 for easily accessible doors, 1 for doors behind other doors)
// If keep structure, section (0 for lobby, 1 for basement, 2 for upstairs)
// Min factor (usually / 2 for important doors and / 3 for most )
// Maximum stars available at this point, if lower than regular max
static u8 get_star_requirement(u8 layer, u8 section, u8 maxAvailable, u8 factor, tinymt32_t *randomState) {
    u8 bitsStars = gStarDoorReqLUT[gOptionsSettings.gameplay.s.starDoorRequirement];
    u8 maxStars = 0;
    u8 starReq;

    if (bitsStars == 0) bitsStars = 70;

    if (gOptionsSettings.gameplay.s.keepStructure) {
        switch (section) {
        case 0:
            maxStars = (u8)(bitsStars*0.2f); // lobby
            break;
        case 1:
            maxStars = (u8)(bitsStars*0.4f); // basement
            break;
        case 2:
            maxStars = (u8)(bitsStars*0.7f); // upstairs
        }
    } else {
        if (layer == 0) {
            maxStars = (u8)(bitsStars*0.35f); // layer 1
        } else {
            maxStars = (u8)(bitsStars*0.8f); // layer 2
        }
    }
    starReq = get_val_in_range_uniform(maxStars / factor, maxStars, randomState);
    return MIN(starReq, get_val_in_range_uniform(MAX(maxAvailable - 5, 0), maxAvailable, randomState));
}

static void randomize_star_doors(void) {
    u16 starTotal = calulate_star_total(LEVEL_BOB);
    u8 i, tmp, index;
    u8 starLevels[15] = {LEVEL_WF, LEVEL_PSS, LEVEL_JRB /* + SA */, LEVEL_CCM, LEVEL_BITDW,
                        /* MIPS + moat */ 8, LEVEL_BBH, LEVEL_TOTWC, LEVEL_HMC, /*BitFS*/ LEVEL_DDD, LEVEL_SL, LEVEL_THI, /*Tippy*/ 50, /*Key 2 ( TTM + WDW) */ 30, 70};
    u8 firstFloor[7] = {ORIGINAL_STAR_REQ_WF, ORIGINAL_STAR_REQ_PSS, ORIGINAL_STAR_REQ_JRB, ORIGINAL_STAR_REQ_CCM, ORIGINAL_STAR_REQ_BITDW, ORIGINAL_STAR_REQ_BBH, ORIGINAL_STAR_REQ_TOTWC};
    tinymt32_t randomState;
    tinymt32_init(&randomState, gRandomizerGameSeed);

    for (i = 0; i <= 6; i++){
        index = get_val_in_range_uniform(i, 6, &randomState);
        tmp = firstFloor[i];
        firstFloor[i] = firstFloor[index];
        firstFloor[index] = tmp;

        original_gRequiredStars[firstFloor[i]] = get_star_requirement(0, 0, starTotal, 3, &randomState);
        starTotal += calulate_star_total(starLevels[firstFloor[i]]);
    }

    original_gRequiredStars[ORIGINAL_STAR_REQ_BASEMENT] = get_star_requirement(0, 1, starTotal, 2, &randomState);
    starTotal += calulate_star_total(LEVEL_SSL);
    starTotal += calulate_star_total(LEVEL_LLL);
    starTotal += calulate_star_total(LEVEL_VCUTM);

    original_gRequiredStars[ORIGINAL_STAR_REQ_HMC] = get_star_requirement(1, 1, starTotal, 3, &randomState);
    starTotal += calulate_star_total(LEVEL_HMC);

    original_gRequiredStars[ORIGINAL_STAR_REQ_DDD] = get_star_requirement(0, 1, starTotal, 3, &randomState);
    starTotal += calulate_star_total(LEVEL_DDD);

    original_gRequiredStars[ORIGINAL_STAR_REQ_UPSTAIRS] = get_star_requirement(0, 2, starTotal, 2, &randomState);
    starTotal += calulate_star_total(LEVEL_WDW);
    starTotal += calulate_star_total(LEVEL_TTM);

    original_gRequiredStars[ORIGINAL_STAR_REQ_SL] = get_star_requirement(1, 2, starTotal, 3, &randomState);
    original_gRequiredStars[ORIGINAL_STAR_REQ_THI] = get_star_requirement(1, 2, starTotal, 3, &randomState);
    starTotal += calulate_star_total(LEVEL_SL);
    starTotal += calulate_star_total(LEVEL_THI);

    original_gRequiredStars[ORIGINAL_STAR_REQ_TIPPY] = get_star_requirement(1, 2, starTotal, 2, &randomState);

    if (gOptionsSettings.gameplay.s.keepStructure) {
        original_gRequiredStars[ORIGINAL_STAR_REQ_BASEMENT] = 0;
        original_gRequiredStars[ORIGINAL_STAR_REQ_UPSTAIRS] = 0;
    }
}

static void init_required_stars(void) {
    u32 i;
    u8 defaultStar[ORIGINAL_STAR_REQ_MAX] = {
        1, // ORIGINAL_STAR_REQ_WF
        1, // ORIGINAL_STAR_REQ_PSS
        3, // ORIGINAL_STAR_REQ_JRB
        3, // ORIGINAL_STAR_REQ_CCM
        8, // ORIGINAL_STAR_REQ_BITDW
        8, // ORIGINAL_STAR_REQ_BASEMENT
        12, // ORIGINAL_STAR_REQ_BBH
        10, // ORIGINAL_STAR_REQ_TOTWC
        0, // ORIGINAL_STAR_REQ_HMC
        30, // ORIGINAL_STAR_REQ_DDD
        0, // ORIGINAL_STAR_REQ_SL
        0, // ORIGINAL_STAR_REQ_THI
        50, // ORIGINAL_STAR_REQ_TIPPY
        30, // ORIGINAL_STAR_REQ_UPSTAIRS
        70 // ORIGINAL_STAR_REQ_BITS
    };

    switch (gOptionsSettings.gameplay.s.randomStarDoorCounts) {
        case 1:
            randomize_star_doors();
            break;
        case 0:
            for (i = 0; i < sizeof(original_gRequiredStars); i++) {
                original_gRequiredStars[i] = defaultStar[i];
            }
            if (gOptionsSettings.gameplay.s.keepStructure) {
                original_gRequiredStars[ORIGINAL_STAR_REQ_BASEMENT] = 0;
                original_gRequiredStars[ORIGINAL_STAR_REQ_UPSTAIRS] = 0;
            }
            break;
        case 2:
            for (i = 0; i < sizeof(original_gRequiredStars); i++) {
                original_gRequiredStars[i] = 0;
            }
            break;
    }
    original_gRequiredStars[ORIGINAL_STAR_REQ_BITS] = gStarDoorReqLUT[gOptionsSettings.gameplay.s.starDoorRequirement]; // Final Bowser Door is special.
}

static void copy_remaining_warps(void) { // Initialises sRemainingWarpsTemp for use with the warp scrambler
    int i;
    for (i = 0; i < ARRAY_COUNT(sRemainingWarpsTemp); i++) {
        sRemainingWarpsTemp[i] = sRemainingWarpsStatic[i];
    }
    for (i = 0; i < ARRAY_COUNT(sB1WarpsTemp); i++) {
        sB1WarpsTemp[i] = sB1WarpsStatic[i];
    }
    for (i = 0; i < ARRAY_COUNT(sB2WarpsTemp); i++) {
        sB2WarpsTemp[i] = sB2WarpsStatic[i];
        sB3WarpsTemp[i] = sB3WarpsStatic[i];
    }
    for (i = 0; i < ARRAY_COUNT(original_gWarpDestinations); i++) {
        original_gWarpDestinations[i] = gWarpDestinationsStatic[i];
    }
}

static void init_warp_scramble(void) {
    int currentEntrance, index = 0;
    int warpsProcessed = 0, lobbyWarpsProcessed = 0, basementWarpsProcessed = 0, upstairsWarpsProcessed = 0;
    u8 tmp;
    tinymt32_t randomState;
    u16 failedScrambles = 0;
    tinymt32_init(&randomState, gRandomizerGameSeed);

    copy_remaining_warps();

    // Iterate backwards over every level
    // currentEntrance: Level ID of the entrance currently being randomized
    // original_gWarpDestinations[currentEntrance]: Level ID of the level the current entrance leads to.
    //     Will be the same as currentEntrance until set, or 0 if it doesnt exist.
    for (currentEntrance = 36; currentEntrance > 0; currentEntrance--) {
        if (failedScrambles > 50) {
            copy_remaining_warps();
            failedScrambles = 0;
            warpsProcessed = 0;
            lobbyWarpsProcessed = 0;
            basementWarpsProcessed = 0;
            upstairsWarpsProcessed = 0;
            currentEntrance = 36;
        }

        if (original_gWarpDestinations[currentEntrance] != 0) { // Ignore non-existant levels
            if (!gOptionsSettings.gameplay.s.keepStructure || gOptionsSettings.gameplay.s.adjustedExits) {
                index = (u8) get_val_in_range_uniform(warpsProcessed, 23, &randomState);

                // Forbidden cases
                // WMotR can't spawn in the BoB painting
                if ((currentEntrance == LEVEL_BOB) && (sRemainingWarpsTemp[index] == LEVEL_WMOTR)) {
                    currentEntrance += 1;
                    failedScrambles += 1;
                    continue;
                }

                // HMC and DDD can't spawn in the CotMC or BitFS entrances
                if ((currentEntrance == LEVEL_COTMC) || (currentEntrance == LEVEL_BITFS)) {
                    if ((sRemainingWarpsTemp[index] == LEVEL_HMC) || (sRemainingWarpsTemp[index] == LEVEL_DDD)) {
                        currentEntrance += 1;
                        failedScrambles += 1;
                        continue;
                    }
                }

                // If Keep Structure is on, additional requirements for Bowser levels
                if (gOptionsSettings.gameplay.s.keepStructure) {
                    // If the level is BitDW, it must spawn in the lobby
                    if (sRemainingWarpsTemp[index] == LEVEL_BITDW) {
                        if ((currentEntrance != LEVEL_BOB) &&
                            (currentEntrance != LEVEL_JRB) &&
                            (currentEntrance != LEVEL_WF) &&
                            (currentEntrance != LEVEL_CCM) &&
                            (currentEntrance != LEVEL_PSS) &&
                            (currentEntrance != LEVEL_BITDW) &&
                            (currentEntrance != LEVEL_SA) &&
                            (currentEntrance != LEVEL_TOTWC) &&
                            (currentEntrance != LEVEL_BBH)) {
                            currentEntrance += 1;
                            failedScrambles += 1;
                            continue;
                        }
                    }
                    // If the level is BitFS, it must spawn in the basement, and not in CotMC
                    if (sRemainingWarpsTemp[index] == LEVEL_BITFS) {
                        if ((currentEntrance != LEVEL_HMC) &&
                            (currentEntrance != LEVEL_LLL) &&
                            (currentEntrance != LEVEL_SSL) &&
                            (currentEntrance != LEVEL_DDD) &&
                            (currentEntrance != LEVEL_VCUTM)) {
                            currentEntrance += 1;
                            failedScrambles += 1;
                            continue;
                        }
                    }
                }

                // Use simple scramble algorithm to scramble the list
                tmp = sRemainingWarpsTemp[warpsProcessed];
                sRemainingWarpsTemp[warpsProcessed] = sRemainingWarpsTemp[index];
                sRemainingWarpsTemp[index] = tmp;

                original_gWarpDestinations[currentEntrance] = sRemainingWarpsTemp[warpsProcessed];
                warpsProcessed++;

            } else { // Keep Structure ON
                switch (currentEntrance) {
                    // Lobby courses
                    case LEVEL_BOB:
                    case LEVEL_JRB:
                    case LEVEL_WF:
                    case LEVEL_CCM:
                    case LEVEL_PSS:
                    case LEVEL_BITDW:
                    case LEVEL_SA:
                    case LEVEL_TOTWC:
                    case LEVEL_BBH:
                        index = (u8) get_val_in_range_uniform(lobbyWarpsProcessed, 9, &randomState);

                        // Courses can't lead to themselves
                        if (currentEntrance == sB1WarpsTemp[index]) {
                            currentEntrance += 1;
                            failedScrambles += 1;
                            continue;
                        }

                        tmp = sB1WarpsTemp[lobbyWarpsProcessed];
                        sB1WarpsTemp[lobbyWarpsProcessed] = sB1WarpsTemp[index];
                        sB1WarpsTemp[index] = tmp;

                        original_gWarpDestinations[currentEntrance] = sB1WarpsTemp[lobbyWarpsProcessed];
                        lobbyWarpsProcessed++;
                        break;

                    // Basement courses
                    case LEVEL_SSL:
                    case LEVEL_HMC:
                    case LEVEL_LLL:
                    case LEVEL_COTMC:
                    case LEVEL_DDD:
                    case LEVEL_BITFS:
                    case LEVEL_VCUTM:
                        index = (u8) get_val_in_range_uniform(basementWarpsProcessed, 7, &randomState);

                        // HMC, DDD and BitFS can't spawn in the CotMC or BitFS entrances
                        if ((currentEntrance == LEVEL_COTMC) || (currentEntrance == LEVEL_BITFS)) {
                            if ((sB2WarpsTemp[index] == LEVEL_HMC) || (sB2WarpsTemp[index] == LEVEL_DDD) || (sB2WarpsTemp[index] == LEVEL_BITFS)) {
                                currentEntrance += 1;
                                failedScrambles += 1;
                                continue;
                            }
                        }

                        // Courses can't lead to themselves
                        if (currentEntrance == sB2WarpsTemp[index]) {
                            currentEntrance += 1;
                            failedScrambles += 1;
                            continue;
                        }

                        tmp = sB2WarpsTemp[basementWarpsProcessed];
                        sB2WarpsTemp[basementWarpsProcessed] = sB2WarpsTemp[index];
                        sB2WarpsTemp[index] = tmp;

                        original_gWarpDestinations[currentEntrance] = sB2WarpsTemp[basementWarpsProcessed];
                        basementWarpsProcessed++;
                        break;

                    // Upstairs courses
                    default:
                        index = (u8) get_val_in_range_uniform(upstairsWarpsProcessed, 7, &randomState);

                        // Courses can't lead to themselves
                        if (currentEntrance == sB3WarpsTemp[index]) {
                            currentEntrance += 1;
                            failedScrambles += 1;
                            continue;
                        }

                        tmp = sB3WarpsTemp[upstairsWarpsProcessed];
                        sB3WarpsTemp[upstairsWarpsProcessed] = sB3WarpsTemp[index];
                        sB3WarpsTemp[index] = tmp;

                        original_gWarpDestinations[currentEntrance] = sB3WarpsTemp[upstairsWarpsProcessed];
                        upstairsWarpsProcessed++;
                        break;
                }

            }
        }
    }
}
