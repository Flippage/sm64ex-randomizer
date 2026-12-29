// Checks the launcher's rules. Run with launcher/build.ps1 -Test.
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

static class LauncherTests {
    static int checks, failed;

    static void Eq(object got, object want, string what) {
        checks++;
        if (!Equals(got, want)) {
            failed++;
            Console.WriteLine("FAIL {0}: got <{1}>, not <{2}>", what, got, want);
        }
    }

    static CodeResult Parse(string text) {
        var plan = new RunPlan { Seed = 111 };
        uint before = plan.Settings;
        CodeResult r = plan.TryPaste(text);
        if (r != CodeResult.Ok) { // a refused code must not change anything
            Eq(plan.Seed, 111, text + " seed");
            Eq(plan.Settings, before, text + " settings");
        }
        return r;
    }

    /* With exits through the entrance used, kept castle layouts don't keep levels on their own floor. See rando_warps.c. */
    static void CastleHelp() {
        string help = Option.All.First(o => o.Key == "Castle").Help;
        Eq(help.Contains("Entrance used"), true, "the castle layout's help says when floors aren't kept");
    }

    static void Codes() {
        Eq(Parse("  smr2-12345-74606-3 \n"), CodeResult.Ok, "spaces and small letters");
        Eq(Parse("SMR2-12345-74606-127"), CodeResult.Ok, "every extra");
        Eq(Parse("SMR3-12345-74606-3"), CodeResult.WrongVersion, "newer code");
        Eq(Parse("SMR1-12345-74606-3"), CodeResult.WrongVersion, "code from before layouts matched 1.1.2");
        Eq(Parse("SMR2-100000-74606-3"), CodeResult.BadValue, "seed too big");
        Eq(Parse("SMR2-12345-262144-3"), CodeResult.BadValue, "settings too big");
        Eq(Parse("SMR2-12345-262143-3"), CodeResult.BadValue, "settings that don't exist");
        Eq(Parse("SMR2-12345-74606-128"), CodeResult.BadValue, "unknown extra");
        Eq(Parse("SMR2-99999999999999999999-74606-3"), CodeResult.BadValue, "huge number");
        foreach (string bad in new[] { "SMR2-12345-74606", "SMR2-12345-74606-3-1", "SMR2-12345-74606-3x",
                                       "SMR2--12345-74606-3", "SMR2-\u0661-74606-3", "", "hello", null }) {
            Eq(Parse(bad), CodeResult.BadFormat, "'" + bad + "'");
        }
        var plan = new RunPlan();
        plan.TryPaste("SMR2-00042-223824-1");
        Eq(plan.Seed, 42, "pasted seed");
        Eq(plan.Code, "SMR2-00042-223824-1", "a pasted code comes back the same");
        Eq(plan["Moveset"], 1, "pasted moveset");
        Eq(plan["Keep"], 0, "pasted keep");

        int valid = 0, wrong = 0;
        for (uint id = 0; id < 262144; id++) {
            if (plan.TryPaste("SMR2-1-" + id + "-0") == CodeResult.Ok) {
                valid++;
                if (plan.Settings != id) wrong++;
            }
        }
        Eq(valid, 2 * 3 * 2 * 3 * 3 * 2 * 3 * 2 * 13 * 2, "settings the game knows"); // as in test_settings.c
        Eq(wrong, 0, "settings that change on the way");
    }

    /* The game's own table, so the two can't drift apart. */
    static void PresetsMatchTheGame(string source) {
        var rows = Regex.Matches(source, "\\{ \"([^\"]+)\",\\s*\\{([^}]*)\\}, \\{([^}]*)\\} \\}");
        Eq(rows.Count, RunPlan.Presets.Length, "number of presets");
        for (int i = 0; i < rows.Count; i++) {
            var plan = new RunPlan();
            plan.UsePreset(i);
            Eq(RunPlan.Presets[i], rows[i].Groups[1].Value, "preset name");
            string numbers = Regex.Replace(rows[i].Groups[2].Value + "," + rows[i].Groups[3].Value, "\\s", "");
            string mine = string.Join(",", Option.All.Where(o => o.Extra == 0).Select(o => plan[o.Key]));
            Eq(mine, numbers, RunPlan.Presets[i]);
            Eq(plan.Preset, i, RunPlan.Presets[i] + " is recognized");
        }
    }

    static void PresetAndCustom() {
        var plan = new RunPlan();
        Eq(plan.Preset, 0, "starts on Default");
        Eq(plan.Code.EndsWith("-74606-127"), true, "starts with every extra on: " + plan.Code);
        foreach (Option o in Option.All) {
            plan.UsePreset(0);
            plan[o.Key] = plan[o.Key] == 0 ? 1 : 0;
            Eq(plan.Preset, RunPlan.Custom, o.Key + " makes it Custom");
            plan[o.Key] = plan[o.Key] == 0 ? 1 : 0;
        }
        plan["Popups"] = 0;
        plan.UsePreset(2);
        Eq(plan["Popups"], 1, "a preset sets the extras too");
        plan.UsePreset(0);
        plan.Seed = 5;
        Eq(plan.Preset, 0, "the seed isn't part of a preset");
    }

    static void ExitsNeedShuffledLevels() {
        var plan = new RunPlan();
        plan["Exits"] = 1;
        Eq(plan["Exits"], 1, "exits can follow shuffled levels");
        plan["Warps"] = 0;
        Eq(plan["Exits"], 0, "no shuffled levels, no matching exits");
        plan["Exits"] = 1;
        Eq(plan["Exits"], 0, "and it can't be turned on");
    }

    static void RandomOptions() {
        var random = new Random(1);
        var plan = new RunPlan();
        plan["Popups"] = 0;
        var seen = Option.All.ToDictionary(o => o.Key, o => new System.Collections.Generic.HashSet<int>());
        for (int i = 0; i < 2000; i++) {
            plan.Randomize(random);
            foreach (Option o in Option.All) seen[o.Key].Add(plan[o.Key]);
            Eq(new RunPlan().TryPaste(plan.Code), CodeResult.Ok, "random options make a real code");
        }
        Eq(seen["Popups"].Count, 1, "extras are left alone");
        Eq(seen["Demon"].Max(), 0, "never the green demon");
        Eq(seen["Music"].Max(), 1, "never without music");
        Eq(seen["Door"].Min() + "-" + seen["Door"].Max(), "1-11", "final door");
        Eq(seen["Warps"].Count * seen["Exits"].Count * seen["StarColors"].Count, 2 * 2 * 4, "everything comes up");
    }

    static byte[] Saves(int slot, uint flags, params byte[] stars) {
        var data = new byte[512];
        for (int copy = 0; copy < 2; copy++) {
            int at = (slot - 1) * 112 + copy * 56;
            for (int i = 0; i < 4; i++) data[at + 8 + i] = (byte)(flags >> (24 - 8 * i));
            stars.CopyTo(data, at + 12);
            data[at + 52] = 0x44;
            data[at + 53] = 0x41;
            int sum = 0;
            for (int i = 0; i < 54; i++) sum += data[at + i];
            data[at + 54] = (byte)(sum >> 8);
            data[at + 55] = (byte)sum;
        }
        return data;
    }

    static void Slots() {
        string folder = Path.Combine(Path.GetTempPath(), "launcher t\u00ebst " + Guid.NewGuid());
        Eq(SaveSlot.Read(folder, 1).State, SlotState.Empty, "no folder yet");
        Directory.CreateDirectory(folder);
        try {
            string run = Path.Combine(folder, "slot2.run"), saves = Path.Combine(folder, "sm64_save_file.bin");
            Eq(SaveSlot.Read(folder, 2).State, SlotState.Empty, "nothing saved");
            File.WriteAllText(run, "layout=1\nseed=86813\nsettings=222580\nextras=3\nlooks=2,1,1,1,2\nvisits=9:4\n");
            SaveSlot slot = SaveSlot.Read(folder, 2);
            Eq(slot.State, SlotState.Run, "a run");
            Eq(slot.Stars, 0, "no star file yet");
            Eq(slot.Plan.Code, "SMR1-86813-222580-3", "the code of a run from before layouts matched 1.1.2");
            Eq(slot.Plan.NewArguments(2), "--slot 2 --new SMR2-86813-222580-3 --looks 2,1,1,1,2", "starting over uses the new layouts");
            RunPlan changed = slot.Plan.Copy();
            Eq(changed.Code, slot.Plan.Code, "a copy keeps the layout");
            Eq(changed.TryPaste("SMR2-86813-222580-3"), CodeResult.Ok, "the same seed as a new code");
            Eq(changed.Code, "SMR2-86813-222580-3", "is for the new layouts");
            File.WriteAllText(run, "layout=2\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\n");
            Eq(SaveSlot.Read(folder, 2).Plan.Code, "SMR2-00005-74606-3", "the code of a new run");
            File.WriteAllText(run, "layout=1\nseed=86813\nsettings=222580\nextras=3\nlooks=2,1,1,1,2\n");
            Eq(slot.Plan["StarColors"], 2, "its looks");

            // 7 stars in the first course with its cannon open, 1 in the second, 2 in the castle
            File.WriteAllBytes(saves, Saves(2, 0x03000001, 0xFF, 0x81));
            Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars");
            Eq(SaveSlot.Read(folder, 1).State, SlotState.Empty, "another slot");
            byte[] half = Saves(2, 0x03000001, 0xFF, 0x81);
            half[112 + 12] = 1; // the first copy no longer adds up
            File.WriteAllBytes(saves, half);
            Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars from the second copy");
            File.WriteAllBytes(saves, new byte[7]);
            Eq(SaveSlot.Read(folder, 2).Stars, 0, "a cut off star file");

            File.WriteAllBytes(saves, Saves(3, 1, 1));
            Eq(SaveSlot.Read(folder, 3).State, SlotState.StarsOnly, "stars without a run");
            foreach (string bad in new[] { "", "layout=3\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\nvisits=\n",
                                           "layout=1\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,7\nvisits=\n",
                                           "layout=1\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\nvisits=\n" }) {
                File.WriteAllText(run, bad);
                Eq(SaveSlot.Read(folder, 2).State, SlotState.Unreadable, "damaged run");
            }
        } finally {
            Directory.Delete(folder, true);
        }
    }

    static void Arguments() {
        var plan = new RunPlan { Seed = 7 };
        plan["Mario"] = 2;
        Eq(plan.NewArguments(3), "--slot 3 --new SMR2-00007-74606-127 --looks 2,0,0,0,0", "a new run");
    }

    static int Main(string[] args) {
        Console.OutputEncoding = Encoding.UTF8;
        Codes();
        CastleHelp();
        PresetsMatchTheGame(File.ReadAllText(args[0]));
        PresetAndCustom();
        ExitsNeedShuffledLevels();
        RandomOptions();
        Slots();
        Arguments();
        Console.WriteLine("{0} launcher: {1} checks, {2} failed", failed == 0 ? "PASS" : "FAIL", checks, failed);
        return failed == 0 ? 0 : 1;
    }
}
