/* Where objects may go in each level, from SM64 Randomizer v1.1.2 (randomizer_data.h).
   Included by rando_place.c only. */

// Use bhvStub for avoidance points for all objects.
// Use bhv<OBJECT> for points that only those OBJECTs should avoid.
static const struct AvoidancePoint wfAvoidancePoints[] = {
    {bhvStub, {0, 3780, 710}, 300.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // WF tower platform
    {bhvStub, {710, 3980, 0}, 300.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // WF tower platform
    {bhvStub, {0, 4180, -710}, 300.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // WF tower platform
    {bhvStub, {-710, 4380, 0}, 300.0f, 100.0f, AVOIDANCE_SAFETY_ALL} // WF tower platform
};

static const struct AvoidancePoint jrbAvoidancePoints[] = {
    {bhvBobombBuddyOpensCannon, {1300, 1896, 2206}, 700.0f, 100.0f, AVOIDANCE_SAFETY_MED} // Under the Mr. I vanilla spawn
};

static const struct AvoidancePoint ccmAvoidancePoints[] = {
    {bhvSmallPenguin, {-4963, -5350, 0}, 6000.0f, 1200.0f, AVOIDANCE_SAFETY_HARD}, // Part 1 of WKWW Pengu fixes
    {bhvSmallPenguin, {-850, -5060, -3350}, 2500.0f, 3000.0f, AVOIDANCE_SAFETY_HARD}, // Part 2 of WKWW Pengu fixes

    {bhvStub, {-4230, -1450, 1813}, 200.0f, 400.0f, AVOIDANCE_SAFETY_ALL} // Snowman's body platform
};

static const struct AvoidancePoint bbhAvoidancePoints[] = {
    {bhvStub, {0, -100, 0}, 200.0f, 400.0f, AVOIDANCE_SAFETY_ALL} // In the BBH Pillar in the main room
};

static const struct AvoidancePoint hmcAvoidancePoints[] = {
    {bhvStub, {-5717, 237, -632}, 1200.0f, 1200.0f, AVOIDANCE_SAFETY_HARD} // Above bottomless pit
};

static const struct AvoidancePoint lllAvoidancePoints[] = {
    {bhvStub, {-3200, -40, 3456}, 200.0f, 1500.0f, AVOIDANCE_SAFETY_ALL}, // Under the Mr. I vanilla spawn
    {bhvStub, {0, 90, 0}, 250.0f, 1000.0f, AVOIDANCE_SAFETY_ALL} // Inside the volcano
};

static const struct AvoidancePoint sslAvoidancePoints[] = {
    {bhvStub, {-2047, 1250, -1023}, 720.0f, 800.0f, AVOIDANCE_SAFETY_HARD},    // Top of pyramid
};

static const struct AvoidancePoint sslPyrAvoidancePoints[] = {
    {bhvStub, {0, 4862, 256}, 600.0f, 1000.0f, AVOIDANCE_SAFETY_ALL},    // In Elevator
    {bhvStub, {0, -200, -1400}, 1000.0f, 1000.0f, AVOIDANCE_SAFETY_ALL} // Past Eyerok Loading Zone
};

static const struct AvoidancePoint dddAvoidancePoints[] = {
    {bhvTreasureChestBottom, {-3177, -4750, 100}, 650.0f, 300.0f, AVOIDANCE_SAFETY_ALL} // Under Whirlpool
};

static const struct AvoidancePoint wdwAvoidancePoints[] = {
    {bhvStub, {4069, -1200, -3339}, 800.0f, 2400.0f, AVOIDANCE_SAFETY_ALL} // In cage
};

static const struct AvoidancePoint wdwTownAvoidancePoints[] = {
    {bhvExclamationBox, {2254, -2692, 3790}, 1100.0f, 2000.0f, AVOIDANCE_SAFETY_ALL}, // Corner of WDW Town
    {bhvStub,      {2254, -3209, 894}, 1200.0f, 1300.0f, AVOIDANCE_SAFETY_ALL}, // In a building
    {bhvStub,      {-3583, -2708, -2047}, 200.f, 400.f, AVOIDANCE_SAFETY_ALL}, // Over the lowermost water tap
};

static const struct AvoidancePoint thiHugeAvoidancePoints[] = {
    {bhvMessagePanel, {-4874, -2969, 6452}, 300.0f, 200.0f, AVOIDANCE_SAFETY_ALL} // Small tunnel
};

static const struct AvoidancePoint rrAvoidancePoints[] = {
    {bhvBobombBuddyOpensCannon, {5020, 3769, 4050}, 1500.0f, 100.0f, AVOIDANCE_SAFETY_ALL} // Cannon Only Platform
};

static const struct AvoidancePoint wmotrAvoidancePoints[] = {
    {bhvBobombBuddyOpensCannon, {-3000, 4437, -4000}, 1500.0f, 200.0f, AVOIDANCE_SAFETY_ALL} // Highest Platform
};

static const struct AvoidancePoint bitdwAvoidancePoints[] = {
    {bhvStub, {-672, 500, 537}, 1000.0f, 400.0f, AVOIDANCE_SAFETY_HARD}, // Slopes under low seesaw platform
    {bhvStub, {1998, 500, 537}, 1000.0f, 400.0f, AVOIDANCE_SAFETY_HARD}, // Slopes under high seesaw platform
};

static const struct AvoidancePoint bitfsAvoidancePoints[] = {
    {bhvStub, {6772, 2850, 106}, 400.0f, 1000.0f, AVOIDANCE_SAFETY_ALL}, // In Bowser Warp
    {bhvStub, {4000, -700, 280}, 1000.0f, 800.0f, AVOIDANCE_SAFETY_HARD}, // Above Cage
    {bhvStub, {6772, 3900, 106}, 900.0f, 1200.0f, AVOIDANCE_SAFETY_HARD}, // Above Bowser Warp
};

static const struct AvoidancePoint icBasAvoidancePoints[] = {
    {bhvStub, {6000, -1124, 2000}, 1000.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // Behind DDD Painting
    {bhvStub, {-1023, -1124, 589}, 400.0f, 100.0f, AVOIDANCE_SAFETY_ALL}   // Behind First Key Door
};

static const struct AvoidancePoint icUpAvoidancePoints[] = {
    {bhvStub, {-1963, 2140, 4815}, 900.0f, 200.0f, AVOIDANCE_SAFETY_ALL}, // RR side under first stair
    {bhvStub, {1250, 2140, 4815}, 900.0f, 200.0f, AVOIDANCE_SAFETY_ALL}, // WMotR side under first stair

    {bhvStub, {2975, 2716, 5884}, 300.0f, 200.0f, AVOIDANCE_SAFETY_ALL}, // WMotR entrance

    {bhvStub, {3135, 1563, 3141}, 100.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // SL Pillar
    {bhvStub, {3793, 1563, 2754}, 100.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // SL Pillar
    {bhvStub, {3230, 1563, 1328}, 100.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // SL Pillar
    {bhvStub, {3249, 1563, 294}, 100.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // SL Pillar
    {bhvStub, {3942, 1563, 709}, 100.0f, 100.0f, AVOIDANCE_SAFETY_ALL}, // SL Pillar

    {bhvStub, {-236, 3100, -87}, 3900.0f, 2130.0f, AVOIDANCE_SAFETY_ALL}, // Endless staircase area
};

// Main courses
static const struct AreaParams bobParams[] = {
    {-8192, 8192, 0, 4500, -8192, 8192, 0, 0, NULL} // BoB
};
static const struct AreaParams wfParams[] = {
    {-3300, 5100, 256, 6500, -4100, 5700, 0, ARRAY_COUNT(wfAvoidancePoints), wfAvoidancePoints} // WF
};
static const struct AreaParams jrbParams[] = {
    {-7800, 8000, -5200, 3000, -7500, 8000, 0, ARRAY_COUNT(jrbAvoidancePoints), jrbAvoidancePoints}, // JRB main area
    {-1000, 1200, -300, 1500, -3000, 3500, AREA_PARAM_FLAG_CHANGING_WATER_LEVEL, 0, NULL} // JRB sunken ship
};
static const struct AreaParams ccmParams[] = {
    {-6500, 6500, -4600, 4600, -5500, 6500, 0, ARRAY_COUNT(ccmAvoidancePoints), ccmAvoidancePoints}, // CCM main area
    {-7500, 7500, -5800, 7400, -7000, 7000, 0, 0, NULL} // CCM slide
};
static const struct AreaParams bbhParams[] = {
    {-4200, 5500, -3000, 3500, -4000, 6700, 0, ARRAY_COUNT(bbhAvoidancePoints), bbhAvoidancePoints} // BBH
};
static const struct AreaParams hmcParams[] = {
    {-7800, 7600, -6300, 3000, -8192, 8192, 0, ARRAY_COUNT(hmcAvoidancePoints), hmcAvoidancePoints} // HMC
};
static const struct AreaParams lllParams[] = {
    {-8192, 8192, 0, 1600, -8192, 8192, 0, ARRAY_COUNT(lllAvoidancePoints), lllAvoidancePoints}, // LLL main area
    {-3000, 3000, 0, 5000, -3000, 3000, 0, 0, NULL} // LLL volcano
};
static const struct AreaParams sslParams[] = {
    {-8192, 8192, -250, 2000, -8192, 8192, 0, ARRAY_COUNT(sslAvoidancePoints), sslAvoidancePoints}, // SSL main area
    {-4000, 4000, -250, 5500, -4200, 6600, 0, ARRAY_COUNT(sslPyrAvoidancePoints), sslPyrAvoidancePoints}, // SSL pyramid
    {-1000, 1000, -1500, -500, -4000, -1800, 0, 0, NULL} // SSL eyerok
};
static const struct AreaParams dddParams[] = {
    {-6500, 2000, -5200, 1000, -3500, 3500, 0, ARRAY_COUNT(dddAvoidancePoints), dddAvoidancePoints}, // DDD starting area
    {-1500, 7000, -4000, 1600, -4000, 6000, 0, 0, NULL} // DDD sub area
};
static const struct AreaParams slParams[] = {
    {-7891, 6868, 800, 5500, -7891, 7892, 0, 0, NULL}, // SL main area
    {-2000, 2000, 0, 650, -2000, 2500, 0, 0, NULL} // SL igloo
};
static const struct AreaParams wdwParams[] = {
    {-3800, 4500, 0, 5000, -3800, 4500, AREA_PARAM_FLAG_CHANGING_WATER_LEVEL, ARRAY_COUNT(wdwAvoidancePoints), wdwAvoidancePoints}, // WDW starting area
    {-3800, 2300, -2500, 250, -2300, 3800, AREA_PARAM_FLAG_CHANGING_WATER_LEVEL, ARRAY_COUNT(wdwTownAvoidancePoints), wdwTownAvoidancePoints} // WDW downtown
};
static const struct AreaParams ttmParams[] = {
    {-4100, 5300, -4500, 3200, -5300, 6700, 0, 0, NULL}, // TTM main area
    {-2600, 8192, -200, 8192, -2900, 8192, 0, 0, NULL}, // TTM slide first section
    {-8192, 8192, -7000, 6300, -8192, 8192, 0, 0, NULL}, // TTM slide second section
    {-8192, 8192, -8192, 5500, -8192, 8192, 0, 0, NULL} // TTM slide third section
};
static const struct AreaParams thiParams[] = {
    {-8192, 8192, -3400, 5000, -8192, 8192, 0, ARRAY_COUNT(thiHugeAvoidancePoints), thiHugeAvoidancePoints}, // THI huge island
    {-2500, 2500, -1100, 2000, -5000, 2500, 0, 0, NULL}, // THI small island
    {-2000, 2000, 500, 2500, -2000, 2000, 0, 0, NULL} // THI wiggler's cave
};
static const struct AreaParams ttcParams[] = {
    {-2000, 3000, -5200, 7500, -2000, 3000, 0, 0, NULL} // TTC
};
static const struct AreaParams rrParams[] = {
    {-8000, 7500, -4600, 7200, -7000, 7500, 0, ARRAY_COUNT(rrAvoidancePoints), rrAvoidancePoints} // RR
};

// Secret courses
static const struct AreaParams pssParams[] = {
    {-7700, 6000, -4500, 7500, -7200, 6600, 0, 0, NULL} // PSS
};
static const struct AreaParams saParams[] = {
    {-2750, 2750, -4250, -250, -2750, 2750, 0, 0, NULL} // SA
};
static const struct AreaParams wmotrParams[] = {
    {-4200, 4600, -2750, 5500, -5200, 6000, 0, ARRAY_COUNT(wmotrAvoidancePoints), wmotrAvoidancePoints} // WMotR
};
static const struct AreaParams totwcParams[] = {
    {-1500, 1500, -2100, -500, -1500, 1500, 0, 0, NULL} // TotWC
};
static const struct AreaParams cotmcParams[] = {
    {-5000, 1400, -600, 1500, -7500, 2000, 0, 0, NULL} // CotMC
};
static const struct AreaParams vcutmParams[] = {
    {-6500, 5000, -3300, 6500, -6500, 1700, 0, 0, NULL} // VCutM
};
static const struct AreaParams bitdwParams[] = {
    {-8000, 7500, -3400, 3800, -3000, 4400, 0, ARRAY_COUNT(bitdwAvoidancePoints), bitdwAvoidancePoints} // BitDW
};
static const struct AreaParams bitfsParams[] = {
    {-8000, 8000, -3000, 6000, -2500, 1500, 0, ARRAY_COUNT(bitfsAvoidancePoints), bitfsAvoidancePoints} // BitFS
};
static const struct AreaParams bitsParams[] = {
    {-7500, 7600, -5000, 7000, -7000, 500, 0, 0, NULL} // BitS
};

// Castle areas
static const struct AreaParams cgParams[] = {
    {-8192, 8192, -500, 7500, -7000, 7000, 0, 0, NULL} // Castle grounds
};
static const struct AreaParams ccParams[] = {
    {-3700, 3700, -200, 500, -3800, 500, 0, 0, NULL} // Castle courtyard
};
static const struct AreaParams icParams[] = {
    {-7500, 4300, -1000, 600, -5000, 2200, 0, 0, NULL}, // Castle foyer
    {-7300, 4300, 500, 5300, -3700, 7000, 0, ARRAY_COUNT(icUpAvoidancePoints), icUpAvoidancePoints}, // Castle upstairs
    {-4200, 7800, -2500, -500, -4000, 3000, 0, ARRAY_COUNT(icBasAvoidancePoints), icBasAvoidancePoints} // Castle basement
};

/* By level number, starting at LEVEL_BBH. NULL for levels with no moved objects. */
static const struct AreaParams *const sLevelParams[] = {
    bbhParams,
    ccmParams,
    icParams,
    hmcParams,
    sslParams,
    bobParams,
    slParams,
    wdwParams,
    jrbParams,
    thiParams,
    ttcParams,
    rrParams,
    cgParams,
    bitdwParams,
    vcutmParams,
    bitfsParams,
    saParams,
    bitsParams,
    lllParams,
    dddParams,
    wfParams,
    NULL,
    ccParams,
    pssParams,
    cotmcParams,
    totwcParams,
    NULL,
    wmotrParams,
    NULL,
    NULL,
    NULL,
    NULL,
    ttmParams
};
