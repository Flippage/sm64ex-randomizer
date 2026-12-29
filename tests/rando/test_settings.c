#include "check.h"
#include "rando/rando_settings.h"

static u32 pack_preset(int i) { return rando_settings_pack(&gRandoPresets[i].settings); }

static const char *format(u32 seed, u32 settings, u32 extras) {
    static char out[32];
    rando_code_format(out, seed, settings, extras);
    return out;
}

static enum RandoCodeResult parse(const char *in) {
    u32 seed = 111, settings = 222, extras = 333;
    enum RandoCodeResult r = rando_code_parse(in, &seed, &settings, &extras);
    if (r != RANDO_CODE_OK) { /* a refused code must not change anything */
        CHECK_EQ(seed, 111);
        CHECK_EQ(settings, 222);
        CHECK_EQ(extras, 333);
    }
    return r;
}

int main(void) {
    CHECK_EQ(pack_preset(RANDO_PRESET_DEFAULT), 74606);
    CHECK_EQ(pack_preset(RANDO_PRESET_DEFAULT_PLUS), 74606);
    CHECK_EQ(pack_preset(RANDO_PRESET_EXTREME), 222580);
    CHECK_EQ(pack_preset(RANDO_PRESET_EASY), 75914);
    CHECK_EQ(pack_preset(RANDO_PRESET_NEW_GAME), 223824);
    CHECK_EQ(pack_preset(RANDO_PRESET_CALM), 131598);
    CHECK_EQ(pack_preset(RANDO_PRESET_SPRINT), 78758);

    CHECK_STR(format(12345, 74606, 3), "SMR2-12345-74606-3");
    CHECK_STR(format(7, 74606, 0), "SMR2-00007-74606-0");

    CHECK_EQ(parse("  smr2-12345-74606-3 \n"), RANDO_CODE_OK);
    CHECK_EQ(parse("SMR1-12345-74606-3"), RANDO_CODE_WRONG_VERSION); /* before layouts matched 1.1.2 */
    CHECK_EQ(parse("SMR3-12345-74606-3"), RANDO_CODE_WRONG_VERSION);
    CHECK_EQ(parse("SMR2-100000-74606-3"), RANDO_CODE_BAD_VALUE);
    CHECK_EQ(parse("SMR2-12345-262144-3"), RANDO_CODE_BAD_VALUE);
    CHECK_EQ(parse("SMR2-12345-74606-127"), RANDO_CODE_OK); /* every extra */
    CHECK_EQ(parse("SMR2-12345-74606-128"), RANDO_CODE_BAD_VALUE);
    CHECK_EQ(parse("SMR2-12345-74606"), RANDO_CODE_BAD_FORMAT);
    CHECK_EQ(parse("SMR2-12345-74606-3-1"), RANDO_CODE_BAD_FORMAT);
    CHECK_EQ(parse("SMR2-12345-74606-3x"), RANDO_CODE_BAD_FORMAT);
    CHECK_EQ(parse("SMR2--12345-74606-3"), RANDO_CODE_BAD_FORMAT);
    CHECK_EQ(parse("SMR2-99999999999999999999-74606-3"), RANDO_CODE_BAD_VALUE);
    CHECK_EQ(parse(""), RANDO_CODE_BAD_FORMAT);
    CHECK_EQ(parse("hello"), RANDO_CODE_BAD_FORMAT);

    u32 seed, settings, extras;
    CHECK_EQ(rando_code_parse("SMR2-00042-223824-1", &seed, &settings, &extras), RANDO_CODE_OK);
    CHECK_EQ(seed, 42);
    CHECK_EQ(settings, 223824);
    CHECK_EQ(extras, 1);

    int valid = 0;
    for (u32 id = 0; id < 262144; id++) {
        struct RandoSettings s;
        if (rando_settings_unpack(id, &s)) {
            valid++;
            CHECK_EQ(rando_settings_pack(&s), id);
        }
    }
    /* keep 2 x (warps, exits) 3 x objects 2 x nonstop 3 x difficulty 3 x stars 2
       x doors 3 x spawn 2 x final door 13 x demon 2 */
    CHECK_EQ(valid, 2 * 3 * 2 * 3 * 3 * 2 * 3 * 2 * 13 * 2);
    CHECK_EQ(rando_settings_unpack(262144, &(struct RandoSettings) { 0 }), 0);
    return check_report("settings");
}
