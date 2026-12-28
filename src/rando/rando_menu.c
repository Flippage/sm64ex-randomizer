#include "rando_menu.h"
#include "rando_run.h"

#include <stdio.h>

#include "sm64.h"
#include "gfx_dimensions.h"
#include "game/game_init.h"
#include "game/ingame_menu.h"
#include "game/segment2.h"

/* Letters, digits, spaces, hyphens and colons only: the dialog font numbers its characters differently. */
static void print_ascii(s16 x, s16 y, const char *text) {
    u8 out[40];
    int n = 0;
    for (; text[n] != '\0' && n < (int) sizeof(out) - 1; n++) {
        char c = text[n];
        if (c >= '0' && c <= '9') {
            out[n] = c - '0';
        } else if (c >= 'A' && c <= 'Z') {
            out[n] = c - 'A' + 0x0A;
        } else if (c >= 'a' && c <= 'z') {
            out[n] = c - 'a' + 0x24;
        } else {
            out[n] = c == ':' ? 0xE6 : c == '-' ? 0x9F : 0x9E;
        }
    }
    out[n] = 0xFF;
    print_generic_string(x, y, out);
}

void rando_menu_print_run(int alpha) {
    s16 x = GFX_DIMENSIONS_FROM_LEFT_EDGE(8);
    u32 settings = rando_settings_pack(&gRandoRun.settings);
    char text[40];

    snprintf(text, sizeof(text), "Settings: %u", (unsigned) settings);
    for (int i = 0; i < RANDO_PRESET_COUNT; i++) {
        if (rando_settings_pack(&gRandoPresets[i].settings) == settings) {
            snprintf(text, sizeof(text), "Preset: %s", gRandoPresets[i].name);
            break;
        }
    }

    gSPDisplayList(gDisplayListHead++, dl_ia_text_begin);
    gDPSetEnvColor(gDisplayListHead++, 255, 255, 255, alpha);
    print_ascii(x, 4, text);
    snprintf(text, sizeof(text), "Seed: %05u", (unsigned) gRandoRun.seed);
    print_ascii(x, 18, text);
    gSPDisplayList(gDisplayListHead++, dl_ia_text_end);
}
