using System;
using System.Collections.Generic;
using System.Linq;

/* One switch or list in the launcher. */
public sealed class Option {
    public string Key, Group, Name, Help;
    public string[] Choices;
    public int Shift = -1;  // where it sits in the settings number, or -1
    public uint Extra;      // its bit in the extras number, or 0
    public bool IsLook { get { return Shift < 0 && Extra == 0; } }
    public bool IsSwitch { get { return Extra != 0; } }

    static readonly string[] OffOn = { "Off", "On" };

    static Option Setting(string key, string group, int shift, string name, string help, params string[] choices) {
        return new Option { Key = key, Group = group, Shift = shift, Name = name, Help = help, Choices = choices };
    }

    static Option Look(string key, string name, string help, params string[] choices) {
        return new Option { Key = key, Group = "Looks", Name = name, Help = help, Choices = choices };
    }

    static Option Switch(string key, uint bit, string name, string help) {
        return new Option { Key = key, Group = "Extras", Extra = bit, Name = name, Help = help, Choices = OffOn };
    }

    /* The settings and looks are in the order of the game's gRandoPresets. */
    public static readonly Option[] All = {
        Setting("Castle", "Levels", 17, "Castle layout", "Kept leaves the key doors locked and every level on its own floor. If you also pick Entrance used, levels from any floor get mixed.", "Mixed", "Kept"),
        Setting("Warps", "Levels", 16, "Level entrances", "Shuffled means any painting can take you to any level.", "Original", "Shuffled"),
        Setting("Exits", "Levels", 14, "Leaving a level", "Which painting you come back out of when entrances are shuffled.", "Level's own exit", "Entrance used"),
        Setting("Objects", "Objects", 13, "What moves", "Stars only moves the stars and whatever hands them out. Everything moves coins, enemies and boxes as well.", "Stars", "Everything"),
        Setting("Nonstop", "Modes", 11, "Nonstop", "Grab a star and keep playing, without getting sent back to the castle. No dance skips the victory pose as well.", "Off", "On", "On, no dance"),
        Setting("Difficulty", "Objects", 9, "Difficulty", "On harder settings, things turn up in higher, steeper and riskier spots, and more coins are really moneybags.", "Easy", "Normal", "Hard"),
        Setting("StarSpawns", "Objects", 8, "Stars that appear later", "Random moves the stars you get from bosses, races and chests. Stars from boxes stay where they pop out.", "Original", "Random"),
        Setting("Doors", "Levels", 6, "Star doors", "How many stars you need to open the other doors in the castle.", "Original", "Random", "No stars"),
        Setting("Spawn", "Levels", 5, "Starting spot in levels", "Random drops you somewhere different every time you enter, even on the same seed.", "Original", "Random"),
        Setting("Door", "Levels", 1, "Final door", "Stars you need for the last Bowser.",
                "0 stars", "10 stars", "20 stars", "30 stars", "40 stars", "50 stars", "60 stars", "70 stars", "80 stars",
                "90 stars", "100 stars", "110 stars", "119 stars"),
        Setting("Demon", "Modes", 0, "Green demon", "A green mushroom hunts you down in every course. If it catches you, you die.", "Off", "On"),

        Look("Mario", "Mario", "Clothes gives him a random outfit. Everything does his skin and hair too.", "Original", "Clothes", "Everything"),
        Look("Music", "Music", "Random swaps the songs around. Off leaves just the sound effects.", "Original", "Random", "Off"),
        Look("Sky", "Sky", "Random picks a sky for each level.", "Original", "Random"),
        Look("Coins", "Coins", "Random recolors the yellow, red and blue coins.", "Original", "Random"),
        Look("StarColors", "Stars", "Recolor every star differently, give each level its own color, or use one color for all of them.", "Original", "Each star", "By level", "One color"),

        Switch("Keep", 2, "Keep progress", "Grab a coin once and it stays grabbed"),
        Switch("Moveset", 1, "Extended Moveset", "Adds moves from Sunshine, Odyssey and more"),
        Switch("Airborne", 4, "Easy airborne coins", "Coins are easier to hit while you're flying"),
        Switch("StarSpawnCut", 8, "Skip star spawn animations", "The camera stays on Mario when a star shows up"),
        Switch("CannonCut", 16, "Skip cannon animations", "Cannons open without cutting away from Mario"),
        Switch("Popups", 32, "Skip popups", "Bosses and races skip the small talk"),
        Switch("Shells", 64, "Respawning Koopa Shell blocks", "Lose your shell and you can go get another"),
    };
}

public enum CodeResult { Ok, BadFormat, WrongVersion, BadValue }

/* A seed with everything it's played with. */
public sealed class RunPlan {
    public const int Custom = -1, SeedMax = 99999, NewLayout = 2; // as RANDO_LAYOUT in the game
    const uint ExtrasMax = 127, SettingsEnd = 1 << 18;

    public static readonly string[] Presets = { "Default", "Default Plus", "Extreme", "Easy", "New Game", "Calm", "Sprint" };
    static readonly int[][] PresetValues = {
        new[] { 0, 1, 0, 1, 0, 1, 1, 1, 1, 7, 0,   0, 0, 0, 0, 0 },
        new[] { 0, 1, 0, 1, 0, 1, 1, 1, 1, 7, 0,   1, 1, 1, 1, 1 },
        new[] { 1, 1, 1, 1, 0, 2, 1, 1, 1, 10, 0,  2, 1, 1, 1, 2 },
        new[] { 0, 1, 0, 1, 1, 0, 0, 2, 0, 5, 0,   0, 0, 1, 0, 0 },
        new[] { 1, 1, 1, 1, 1, 1, 0, 1, 0, 8, 0,   1, 1, 0, 1, 3 },
        new[] { 1, 0, 0, 0, 0, 1, 0, 0, 0, 7, 0,   0, 0, 0, 0, 0 },
        new[] { 0, 1, 0, 1, 2, 1, 1, 2, 1, 3, 0,   1, 0, 1, 0, 1 },
    };

    readonly int[] values = new int[Option.All.Length];
    int seed;
    string character = ""; // "" for Mario, or for a secret one that isn't here
    string tag = "";       // from a friend's code, which doesn't say who it is
    public int Layout = NewLayout; // 1 for a run from before the places matched 1.1.2

    public int Seed {
        get { return seed; }
        set {
            if (value == seed) return;
            if (tag != "") tag = character == "" ? "" : Characters.Tag(character, value);
            seed = value;
        }
    }

    /* Who you play as. Choosing someone yourself ends a secret. */
    public string Character {
        get { return character; }
        set { character = value; tag = ""; }
    }

    public bool IsSecret { get { return tag != ""; } }

    /* No secret any more, if it's someone who is here. */
    public void Reveal() { if (character != "") tag = ""; }

    /* Finds out who a friend's code means, if it's one of these. */
    public void LookFor(IEnumerable<Character> among) {
        if (tag == "") return;
        Character found = among.FirstOrDefault(c => Characters.Tag(c.Name, seed) == tag);
        character = found == null ? "" : found.Name;
    }

    public RunPlan() { UsePreset(0); }

    public RunPlan Copy() {
        var copy = new RunPlan { seed = seed, Layout = Layout, character = character, tag = tag };
        values.CopyTo(copy.values, 0);
        return copy;
    }

    static int IndexOf(string key) { return Array.FindIndex(Option.All, o => o.Key == key); }

    public int this[string key] {
        get { return values[IndexOf(key)]; }
        set {
            values[IndexOf(key)] = value;
            if (this["Warps"] == 0) values[IndexOf("Exits")] = 0; // the game refuses that pair
        }
    }

    /* A preset sets everything, with every extra on. */
    static int PresetValue(int preset, int option) {
        return Option.All[option].IsSwitch ? 1 : PresetValues[preset][option];
    }

    public void UsePreset(int preset) {
        for (int i = 0; i < values.Length; i++) values[i] = PresetValue(preset, i);
    }

    /* The preset that matches, or Custom. */
    public int Preset {
        get {
            for (int p = 0; p < Presets.Length; p++) {
                if (Enumerable.Range(0, values.Length).All(i => values[i] == PresetValue(p, i))) return p;
            }
            return Custom;
        }
    }

    /* The same odds as the randomizer's own "random options". Extras stay as they are. */
    public void Randomize(Random random) {
        Func<int[], int> pick = weights => {
            int n = random.Next(weights.Sum()), i = 0;
            while (n >= weights[i]) n -= weights[i++];
            return i;
        };
        var odds = new Dictionary<string, int[]> {
            { "Warps", new[] { 1, 3 } }, { "Objects", new[] { 1, 3 } }, { "Nonstop", new[] { 2, 1, 1 } },
            { "Doors", new[] { 2, 3, 1 } }, { "Demon", new[] { 1 } }, { "Music", new[] { 1, 1 } },
        };
        foreach (Option o in Option.All.Where(o => !o.IsSwitch)) {
            int[] weights;
            this[o.Key] = o.Key == "Door" ? random.Next(6) + random.Next(6) + 1
                        : odds.TryGetValue(o.Key, out weights) ? pick(weights) : random.Next(o.Choices.Length);
        }
    }

    public uint Settings {
        get { return (uint)Option.All.Where(o => o.Shift >= 0).Sum(o => this[o.Key] << o.Shift); }
    }

    public uint Extras {
        get { return (uint)Option.All.Where(o => o.IsSwitch && this[o.Key] == 1).Sum(o => o.Extra); }
    }

    public string Looks {
        get { return string.Join(",", Option.All.Where(o => o.IsLook).Select(o => this[o.Key])); }
    }

    /* For a friend: the rules, and who you play as without saying who. */
    public string Code { get { return Rules + (tag != "" ? "-" + tag : character != "" ? "-" + Characters.Tag(character, seed) : ""); } }

    /* What decides where everything is. */
    public string Rules { get { return CodeFor(Layout); } }

    string CodeFor(int layout) { return string.Format("SMR{0}-{1:00000}-{2}-{3}", layout, Seed, Settings, Extras); }

    static bool TryNumber(string text, out uint value) {
        value = 0;
        if (text.Length == 0 || text.Any(c => c < '0' || c > '9')) return false;
        if (!uint.TryParse(text, out value)) value = uint.MaxValue; // too big for any of them
        return true;
    }

    /* Takes over a code's seed, options, extras and character. Changes nothing unless the result is Ok. */
    public CodeResult TryPaste(string code) {
        string[] parts = (code ?? "").Trim().ToUpperInvariant().Split('-');
        uint version, seed = 0, settings = 0, extras = 0;
        if (!parts[0].StartsWith("SMR", StringComparison.Ordinal) || !TryNumber(parts[0].Substring(3), out version)) {
            return CodeResult.BadFormat;
        }
        if (version != NewLayout) return CodeResult.WrongVersion;
        if (parts.Length < 4 || parts.Length > 5 || !TryNumber(parts[1], out seed) || !TryNumber(parts[2], out settings)
            || !TryNumber(parts[3], out extras)) {
            return CodeResult.BadFormat;
        }
        string who = parts.Length == 5 ? parts[4] : "";
        if (parts.Length == 5 && !Characters.IsTag(who)) return CodeResult.BadFormat;
        return seed <= SeedMax && TrySet(settings, extras) ? Done((int)seed, who) : CodeResult.BadValue;
    }

    CodeResult Done(int newSeed, string newTag) {
        seed = newSeed;
        character = "";
        tag = newTag;
        Layout = NewLayout;
        return CodeResult.Ok;
    }

    /* False, changing nothing, when the game doesn't know the numbers. */
    public bool TrySet(uint settings, uint extras) {
        if (settings >= SettingsEnd || extras > ExtrasMax) return false;
        var next = (int[])values.Clone();
        uint left = settings;
        for (int i = 0; i < next.Length; i++) { // from the highest bits down
            Option o = Option.All[i];
            if (o.IsSwitch) next[i] = (extras & o.Extra) != 0 ? 1 : 0;
            if (o.Shift < 0) continue;
            next[i] = (int)(left >> o.Shift);
            left -= (uint)next[i] << o.Shift;
            if (next[i] >= o.Choices.Length) return false;
        }
        if (next[IndexOf("Exits")] != 0 && next[IndexOf("Warps")] == 0) return false;
        next.CopyTo(values, 0);
        return true;
    }

    public bool TrySetLooks(string text) {
        var next = (int[])values.Clone();
        string[] parts = text.Split(',');
        int[] at = Enumerable.Range(0, values.Length).Where(i => Option.All[i].IsLook).ToArray();
        if (parts.Length != at.Length) return false;
        for (int i = 0; i < at.Length; i++) {
            uint value;
            if (!TryNumber(parts[i], out value) || value >= Option.All[at[i]].Choices.Length) return false;
            next[at[i]] = (int)value;
        }
        next.CopyTo(values, 0);
        return true;
    }

    public string NewArguments(int slot) {
        return string.Format("--slot {0} --new {1} --looks {2}", slot, CodeFor(NewLayout), Looks);
    }
}
