/* Which colors a seed gives Mario and the coins. The same as src/rando/rando_colors.c, which has the game's. */
public static class SeedColors {
    public const int LuigiSeed = 2401;
    const int CoinsApart = 140;

    /* Overalls, shirt and cap, gloves, shoes, skin, hair. Null where Mario keeps his own. */
    public static byte[][] Mario(int seed, int mode) {
        var colors = new byte[6][];
        if (mode == 0) return colors;
        if (seed == LuigiSeed) {
            colors[1] = new byte[] { 0, 255, 0 };
            return colors;
        }
        var random = new TinyRandom((uint)seed);
        for (int i = 0; i < (mode == 1 ? 4 : 6); i++) colors[i] = Next(random);
        return colors;
    }

    /* Yellow, red, blue. */
    public static byte[][] Coins(int seed) {
        var random = new TinyRandom((uint)seed + 1);
        var colors = new byte[3][];
        colors[0] = Next(random);
        do colors[1] = Next(random); while (TooClose(colors[1], colors[0]));
        do colors[2] = Next(random); while (TooClose(colors[2], colors[0]) || TooClose(colors[2], colors[1]));
        return colors;
    }

    static bool TooClose(byte[] a, byte[] b) {
        int r = a[0] - b[0], g = a[1] - b[1], blue = a[2] - b[2];
        return r * r + g * g + blue * blue < CoinsApart * CoinsApart;
    }

    /* The casts keep every step as short as the game's, so the last digit comes out the same. */
    static byte[] Next(TinyRandom random) {
        uint r = random.Next();
        float hue = (r & 0xFF) / 255f, light = ((r >> 8 & 0x7F) + (r >> 16 & 0x7F)) / 255f;
        float high = light < 0.5f ? (float)(light * 2) : (float)((float)(light + 1f) - light), low = (float)((float)(2 * light) - high);
        return new[] { Part(low, high, (float)(hue + 1 / 3f)), Part(low, high, hue), Part(low, high, (float)(hue - 1 / 3f)) };
    }

    static byte Part(float low, float high, float hue) {
        if (hue < 0) hue = (float)(hue + 1f);
        if (hue > 1) hue = (float)(hue - 1f);
        float c = low;
        if (hue < 1 / 6f) c = (float)(low + (float)((float)((float)(high - low) * 6) * hue));
        else if (hue < 1 / 2f) c = high;
        else if (hue < 2 / 3f) c = (float)(low + (float)((float)((float)(high - low) * (float)(2 / 3f - hue)) * 6));
        return (byte)(float)(c * 255);
    }

    /* TinyMT32, as in src/rando/rando_rng.c. */
    sealed class TinyRandom {
        const uint Mat1 = 0x8f7011ee, Mat2 = 0xfc78ff1f, Tmat = 0x3793fdff;
        readonly uint[] s;

        public TinyRandom(uint seed) {
            s = new[] { seed, Mat1, Mat2, Tmat };
            for (uint i = 1; i < 8; i++) {
                uint before = s[(i - 1) & 3];
                s[i & 3] ^= i + 1812433253 * (before ^ before >> 30);
            }
            for (int i = 0; i < 8; i++) Step();
        }

        void Step() {
            uint y = s[3], x = (s[0] & 0x7fffffff) ^ s[1] ^ s[2];
            x ^= x << 1;
            y ^= y >> 1 ^ x;
            s[0] = s[1];
            s[1] = s[2];
            s[2] = x ^ y << 10;
            s[3] = y;
            if ((y & 1) == 0) return;
            s[1] ^= Mat1;
            s[2] ^= Mat2;
        }

        public uint Next() {
            Step();
            uint t1 = s[0] + (s[2] >> 8), t0 = s[3] ^ t1;
            return (t1 & 1) != 0 ? t0 ^ Tmat : t0;
        }
    }
}
