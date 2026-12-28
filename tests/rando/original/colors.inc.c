/* The color code of SM64 Randomizer v1.1.2 (d3e17f28), unchanged, to compare ours with.
   Needs tinymt.inc.c. */
#include <math.h>
#define tinymt32_t original_tinymt32_t
#define tinymt32_generate_u32 original_tinymt32_generate_u32

// stolen from stackoverflow
f32 hue_to_rgb(f32 p, f32 q, f32 t) {
    if (t < 0.f)
        t += 1.f;
    if (t > 1.f)
        t -= 1.f;

    if (t < 1/6.f)
        return p + (q - p) * 6 * t;
    if (t < 1/2.f)
        return q;
    if (t < 2/3.f)
        return p + (q - p) * (2/3.f - t) * 6;
    return p;
}

void hsl_to_rgb(u8 h, u8 s, u8 l, u8 *RGB) {
    f32 r,g,b;
    f32 hf = h / 255.0f;
    f32 sf = s / 255.0f;
    f32 lf = l / 255.0f;

    if (s == 0.f) {
        r = g = b = lf;
    } else {
        f32 q = (lf < 1/2.f) ? (lf * (1 + sf)) : (lf + sf - lf * sf);
        f32 p = 2 * lf - q;
        r = hue_to_rgb(p, q, hf + 1/3.f);
        g = hue_to_rgb(p, q, hf);
        b = hue_to_rgb(p, q, hf - 1/3.f);
    }

    RGB[0] = r * 255;
    RGB[1] = g * 255;
    RGB[2] = b * 255;
}

void get_random_color(u8 *RGB, tinymt32_t *randomState) {
    u32 rand = tinymt32_generate_u32(randomState);
    hsl_to_rgb(rand & 0xFF,
               0xFF,
               ((rand >> 8) & 0x7F) + ((rand >> 16) & 0x7F),
               RGB);
}

f32 RMSE(u8 r1, u8 r2, u8 g1, u8 g2, u8 b1, u8 b2) {
    f32 r, g, b;
    r = r1 - r2;
    g = g1 - g2;
    b = b1 - b2;
    return sqrtf(r * r + g * g + b * b);
}

#undef tinymt32_t
#undef tinymt32_generate_u32
