// Checks the launcher's rules. Run with launcher/build.ps1 -Test.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Controls;
using System.Windows.Media.Media3D;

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

    /* Who you play as is in the code, but not so that you can read it. */
    static void CharacterCodes() {
        var mine = new RunPlan { Seed = 12345 };
        string plain = mine.Code;
        mine.Character = "Peach";
        Eq(mine.Code.StartsWith(plain + "-"), true, "a character goes at the end: " + mine.Code);
        Eq(mine.Code.Length, plain.Length + 1 + Characters.TagLength, "as a short tag");
        Eq(mine.Code.ToUpperInvariant().Contains("PEACH"), false, "that doesn't say who it is");
        Eq(mine.Rules, plain, "the rules are the same with any character");
        Eq(mine.NewArguments(1).Contains(mine.Code), false, "the game gets the code without the tag");
        var next = mine.Copy();
        next.Seed = 12346;
        Eq(next.Code.Substring(plain.Length) == mine.Code.Substring(plain.Length), false, "another seed has another tag, so nobody learns them");
        Eq(Characters.Tag("peach", 5), Characters.Tag("Peach!", 5), "small differences in the file's name don't matter");
        Eq(Characters.Tag("Peach", 5) == Characters.Tag("Yoshi", 5), false, "another character has another tag");

        var theirs = new RunPlan { Seed = 1, Character = "Yoshi" };
        Eq(theirs.TryPaste(" " + mine.Code.ToLowerInvariant() + "\n"), CodeResult.Ok, "a code with a character");
        Eq(theirs.Code, mine.Code, "is the same code for them");
        Eq(theirs.IsSecret + "<" + theirs.Character + ">", "True<>", "and keeps the secret");
        var have = new[] { new Character { Name = "Luigi" }, new Character { Name = "PEACH" } };
        theirs.LookFor(have);
        Eq(theirs.Character, "PEACH", "they play as that character if they have it");
        Eq(theirs.IsSecret + theirs.Code, "True" + mine.Code, "which is still a secret");
        theirs.Seed = 7;
        Eq(theirs.Code, new RunPlan { Seed = 7, Character = "Peach" }.Code, "another seed keeps the character");
        Eq(theirs.IsSecret, true, "and the secret");
        theirs.Reveal();
        Eq(theirs.IsSecret + theirs.Character, "FalsePEACH", "until the game shows them");
        theirs.Character = "Luigi";
        Eq(theirs.IsSecret, false, "until they choose one themselves");

        theirs.TryPaste(mine.Code);
        theirs.LookFor(have.Take(1));
        theirs.Reveal();
        Eq(theirs.Character + theirs.Code, mine.Code, "without that character they play as Mario, with the code as it was");
        theirs.LookFor(have);
        Eq(theirs.Character, "PEACH", "until they get it");
        theirs.TryPaste(mine.Code);
        theirs.Seed = 8;
        Eq(theirs.IsSecret, false, "another seed without having it is Mario's");
        theirs.Character = "Yoshi";
        theirs.TryPaste(plain);
        Eq(theirs.Character + theirs.Code, plain, "a code without a character is Mario's");
        theirs.TryPaste(mine.Code);
        theirs.UsePreset(3);
        Eq(theirs.IsSecret + " " + theirs.Preset, "True 3", "presets leave the character alone, and it isn't part of them");
        foreach (string bad in new[] { "ABCD", "ABCDEF", "AB+DE", "ABC\u00c4E" }) Eq(Parse(plain + "-" + bad), CodeResult.BadFormat, "a tag " + bad);
        Eq(Parse(plain + "-"), CodeResult.BadFormat, "an empty tag");
        Eq(Parse(plain + "-ABCDE-1"), CodeResult.BadFormat, "more after the tag");
    }

    static void CharacterFiles() {
        string folder = Path.Combine(Path.GetTempPath(), "launcher ch\u00e4rs " + Guid.NewGuid());
        Func<string> names = () => string.Join("|", Characters.In(folder).Select(c => c.Name));
        Eq(names(), "", "no folder");
        Directory.CreateDirectory(folder);
        try {
            foreach (string file in new[] { "peach_geo.bin", "Toon_Link_geo.bin", "Wario.BIN", "\u30d4\u30fc\u30c1_geo.bin", "peach.png", "peach.dae.paint.json", "_geo.bin", "readme.txt" })
                File.WriteAllText(Path.Combine(folder, file), "");
            Eq(names(), "Peach|Toon Link|Wario|\u30d4\u30fc\u30c1", "only characters, by name");
            Eq(Characters.In(folder)[0].Path, Path.Combine(folder, "peach_geo.bin"), "with their files");
            File.WriteAllText(Path.Combine(folder, "Peach.bin"), "");
            Eq(names(), "Peach|Peach 2|Toon Link|Wario|\u30d4\u30fc\u30c1", "two with one name are told apart");
            string colors = Path.Combine(folder, "Wario_colors.txt"), all = "0400FFffffffD1B96AD1B96A910006FFA76EFF0006FF0006";
            Eq(Characters.In(folder)[3].Colors, "", "no colors of its own");
            File.WriteAllText(colors, all + "\r\n");
            Eq(Characters.In(folder)[3].Colors, all, "its own colors");
            File.WriteAllText(colors, all.Substring(1) + "\"");
            Eq(Characters.In(folder)[3].Colors, "", "damaged colors are left out");
            Eq(Characters.Find(Characters.In(folder), "TOON LINK").Name, "Toon Link", "found by name");
            Eq(Characters.Find(Characters.In(folder), "Yoshi"), null, "or not");
            Eq(Characters.Arguments(Characters.In(folder)[3], "Wario"), " --play-as \"Wario\" --character \"" + Path.Combine(folder, "Wario.BIN") + "\"", "what the game gets");
            Eq(Characters.Arguments(null, "Yoshi"), " --play-as \"Yoshi\"", "a run remembers a character that's gone");
            Eq(Characters.Arguments(null, "a\\\"b\\\\"), " --play-as \"a\\b\"", "nothing in a name ends it early");
            string signs = Path.Combine(folder, new string('!', 70) + "Bowser.bin");
            File.WriteAllText(signs, "");
            Eq(names().Contains("!"), false, "a name needs letters");
            Eq(Characters.Arguments(null, ""), " --play-as \"\"", "Mario");
        } finally {
            Directory.Delete(folder, true);
        }
    }

    /* Writes small characters, piece by piece. Numbers are uint, and whatever else follows is a name to point at. */
    sealed class Actor {
        readonly MemoryStream all = new MemoryStream();
        readonly BinaryWriter w;
        public Actor() { w = new BinaryWriter(all, Encoding.UTF8); }
        void Start(int kind, string name) { w.Write((byte)kind); w.Write(name); }
        void Value(object v) {
            string s = v as string;
            if (s == null) { w.Write(Convert.ToUInt32(v)); return; }
            if (s[0] == '!') { w.Write(0x434E5546u); w.Write(uint.Parse(s.Substring(1))); return; }
            w.Write(0x52544E50u); w.Write(s.TrimStart('1', '2', '3', '+')); w.Write(s.Contains("+") ? uint.Parse(s.Split('+')[0]) : 0u);
        }
        public Actor Light(string name, byte r, byte g, byte b) {
            Start(1, name);
            var four = new byte[] { (byte)(r / 2), (byte)(g / 2), (byte)(b / 2), 0 };
            w.Write(four); w.Write(four); w.Write(new byte[] { r, g, b, 0, r, g, b, 0, 40, 40, 40, 0, 0, 0, 0, 0 });
            return this;
        }
        public Actor Picture(string name, byte[] png) { Start(2, name); w.Write(png.Length); w.Write(png); return this; }
        /* x, y, z, how far to pull, across, down */
        public Actor Corners(string name, params int[] v) {
            Start(3, name); w.Write(v.Length / 6);
            for (int i = 0; i < v.Length; i += 6) { for (int j = 0; j < 6; j++) w.Write((ushort)v[i + j]); w.Write(new byte[] { 0, 0, 127, 255 }); }
            return this;
        }
        public Actor List(string name, params object[] v) { Start(4, name); w.Write(v.Length / 2); for (int i = 0; i < v.Length; i++) Value(v[i]); return this; }
        public Actor Tree(string name, params object[] v) { Start(5, name); w.Write(v.Length); foreach (object o in v) Value(o); return this; }
        public byte[] Done() {
            var packed = new MemoryStream();
            var head = new BinaryWriter(packed);
            head.Write(Encoding.ASCII.GetBytes("DYNOSBIN")); head.Write((ulong)all.Length); head.Write((ushort)0x9C78);
            using (var z = new System.IO.Compression.DeflateStream(packed, System.IO.Compression.CompressionMode.Compress, true)) z.Write(all.ToArray(), 0, (int)all.Length);
            head.Write(0); // the checksum
            return packed.ToArray();
        }
    }

    static string Say(Point3D p) { return Math.Round(p.X, 2) + "," + Math.Round(p.Y, 2) + "," + Math.Round(p.Z, 2); }

    static string Corners(CharacterModel m, int eyes, int surface, Vector3D move, params int[][] turns) {
        Drawing d = m.Eyes[eyes];
        d.Move(m.Pose(move, turns));
        return string.Join(" ", d.Surfaces[surface].Corners.Select(c => Say(d.Points[c])));
    }

    static byte[] Png(int width, int height) {
        var pixels = Enumerable.Repeat((byte)200, width * height * 4).ToArray();
        var png = new System.Windows.Media.Imaging.PngBitmapEncoder();
        png.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(System.Windows.Media.Imaging.BitmapSource.Create(width, height, 96, 96, System.Windows.Media.PixelFormats.Bgra32, null, pixels, width * 4)));
        var to = new MemoryStream();
        png.Save(to);
        return to.ToArray();
    }

    /* The launcher draws characters the way the game does. */
    static void CharacterModels() {
        const uint end = 0xDF000000, three = 0x01003006, tri = 0x05000204;
        int[] still = { 0, 0, 0 }, quarter = { 0, 0, 0x4000 };
        var none = new Vector3D();
        int[] corners = { 0, 0, 0, 0, 0, 0, 10, 0, 0, 0, 2048, 0, 0, 10, 0, 0, 0, 1024 };

        // two bones, the second one 100 up and drawn first in the file
        byte[] plain = new Actor().Light("red", 200, 10, 20).Corners("c", corners)
            .List("dl", 0xDC08060Au, "1+red", three, "c", tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x113u, 0u, 0u, 4u, 0x113u, 100u, "dl", 5u, 5u, 1u).Done();
        CharacterModel m = CharacterModel.Read(plain, "");
        Eq(m.Eyes.Length, 1, "no eyes to blink with");
        Eq(m.Eyes[0].Surfaces.Count, 1, "one surface");
        Eq(m.Eyes[0].Surfaces[0].Color, 0xC80A14, "in its own color");
        Eq(Corners(m, 0, 0, new Vector3D(0, 5, 0), still, still), "0,105,0 10,105,0 0,115,0", "standing where its bones are");
        Eq(Corners(m, 0, 0, none, quarter, still), "-100,0,0 -100,10,0 -110,0,0", "turned by the first bone");
        Eq(Corners(m, 0, 0, none, still, quarter), "0,100,0 0,110,0 -10,100,0", "and by its own");
        Eq(Corners(m, 0, 0, none), "0,100,0 10,100,0 0,110,0", "bones past the end of an animation stay still");

        // skin: the first bone puts the corners down, the second pulls two of them over
        int[] skin = corners.Concat(new[] { 0, 0, 0, 32768, 0, 0, 10, 0, 0, 65535, 0, 0 }).ToArray();
        m = CharacterModel.Read(new Actor().Corners("c", skin).List("k0", 0u, 0x424F4E00u, end, 0u).List("k1", 0u, 0x424F4E01u, end, 0u)
            .List("dl", 0u, 0x424F4F00u, three, "c", 0u, 0x424F4F01u, 0x01002004u, "3+c", tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x113u, 0u, "k0", 4u, 0x113u, 100u, "k1", 5u, 0x115u, "dl", 5u, 1u).Done(), "");
        Eq(Corners(m, 0, 0, none, still, still), "0,50,0 10,100,0 0,10,0", "skin between two bones");

        // half of a triangle from the bone before, as packs from other games do
        m = CharacterModel.Read(new Actor().Corners("c", corners).List("a", three, "c", end, 0u).List("b", 0x01001002u, "c", tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x113u, 0u, "a", 4u, 0x113u, 100u, "b", 5u, 5u, 1u).Done(), "");
        Eq(Corners(m, 0, 0, none), "0,100,0 10,0,0 0,10,0", "corners stay where an earlier bone put them");

        // eyes: three kinds, of which the third is missing, so it's the first again
        m = CharacterModel.Read(new Actor().Corners("c", corners).Corners("far", 0, 0, 9, 0, 0, 0, 10, 0, 9, 0, 0, 0, 0, 10, 9, 0, 0, 0)
            .List("open", three, "c", tri, 0u, end, 0u).List("shut", three, "far", tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x0Eu, "!2", 4u, 0x115u, "open", 0x115u, "shut", 5u, 5u, 1u).Done(), "");
        Eq(m.Eyes.Length, 3, "eyes to blink with");
        Eq(Corners(m, 1, 0, none), "0,0,9 10,0,9 0,10,9", "half open");
        Eq(Corners(m, 2, 0, none), "0,0,0 10,0,0 0,10,0", "a missing kind");

        // the wings of the wing cap hide beside the cap, and other choices show the first
        m = CharacterModel.Read(new Actor().Corners("c", corners).List("dl", three, "c", tri, 0u, end, 0u).List("no", three, "c", tri, 0u, tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x0Eu, "!8", 4u, 0x115u, "dl", 0x115u, "no", 5u, 0x10u, 0u, 0u, 0u, 4u, 0x115u, "no", 5u, 5u, 1u).Done(), "");
        Eq(m.Eyes[0].Surfaces.Sum(s => s.Corners.Count), 3, "no wings, and only the first choice");

        // colors the pack leaves to the game, and a picture that is stretched, mirrored and only drawn where it isn't see-through
        m = CharacterModel.Read(new Actor().Corners("c", corners).Picture("p", Png(8, 4))
            .List("dl", 0xD212060Au, 0u, 0xFC147E28u, 0x44FE7B3Du, 0xFD100000u, "p", 0xF5100000u, 0x07000000u, 0xF3000000u, 0x077FF080u, 0xF5102000u, 0x00014160u, 0xF2000000u, 0x000FC07Cu,
                  0xD7000002u, 0x80008000u, three, "c", tri, 0u, end, 0u)
            .Tree("geo", 0x0Bu, 4u, 0x115u, "dl", 5u, 1u).Done(), "0000FF00112233");
        Surface s0 = m.Eyes[0].Surfaces[0];
        Eq(s0.Color.ToString("X6"), "FF0000", "the usual colors when its own are damaged");
        Eq(s0.Use + " " + s0.Picture.PixelWidth + " " + s0.Mirror + " " + s0.Clamp, "Over 8 1 0", "a picture over its color, that is mirrored across");
        Eq(string.Join(" ", s0.Places.Select(p => Math.Round(p.X, 3) + "," + Math.Round(p.Y, 3))), "0.008,0.016 0.508,0.016 0.008,0.516", "at the game's places");
        Eq(s0.SeeThrough, false, "solid");

        // nothing in a broken file may take the launcher down with it
        var loop = new Actor().List("a", 0xDE000000u, "a", end, 0u).Tree("geo", 0x0Bu, 4u, 0x115u, "a", 5u, 1u).Done();
        var tower = new Actor().Tree("geo", 0x0Bu, 4u, 0u, "geo", 5u, 1u).Done();
        var deep = new Actor().Tree("geo", Enumerable.Range(0, 100000).Select(i => (object)(i % 2 == 0 ? 0x0Bu : 4u)).ToArray()).Done();
        Func<uint, uint, byte[]> piece = (start, ends) => new Actor().Corners("c", corners).List("dl", three, "c", tri, 0u, end, 0u).Tree("piece", 0x115u, "dl", ends).Tree("geo", 0x0Bu, 4u, start, "piece", 5u, 1u).Done();
        Eq(Broken(piece(0u, 1u)) + " " + Broken(piece(0x102u, 3u)), "False False", "pieces that end as the game wants");
        Eq(Broken(piece(0u, 3u)) + " " + Broken(piece(0x102u, 1u)), "True True", "and ones that don't");
        foreach (byte[] bad in new[] { loop, tower, deep, new byte[0], Encoding.ASCII.GetBytes("DYNOSBIN"), plain.Take(40).ToArray() }) Eq(Broken(bad), true, "a broken character");
        var random = new Random(5);
        for (int i = 0; i < 3000; i++) {
            var hurt = Unpacked(plain);
            for (int n = 0; n < 1 + i % 4; n++) hurt[random.Next(hurt.Length)] = (byte)random.Next(256);
            Broken(Packed(hurt)); // or not, but it has to come back
        }
    }

    /* Pictures can be made to take far more memory than their file. */
    static void CharacterPictures() {
        const uint end = 0xDF000000;
        Func<string, object[]> show = p => new object[] { 0xFC127E24u, 0xFFFFF9FCu, 0xFD100000u, p, 0xF5100000u, 0x07000000u, 0xF3000000u, 0x077FF080u, 0xF5100000u, 0x00080200u, 0xF2000000u, 0x0007C07Cu,
                                                      0xD7000002u, 0xFFFFFFFFu, 0x01003006u, "c", 0x05000204u, 0u };
        int[] far = { 0, 0, 0, 0, 0, 0, 10, 0, 0, 0, 9999, 0, 0, 10, 0, 0, 0, 9999 };
        // many surfaces of different colors with one picture, held at its edges
        var one = new Actor().Corners("c", far).Picture("p", Png(256, 256));
        var list = new System.Collections.Generic.List<object>();
        for (int i = 0; i < 100; i++) { one.Light("l" + i, (byte)i, 0, 0); list.AddRange(new object[] { 0xDC08060Au, "1+l" + i }); list.AddRange(show("p")); }
        list.AddRange(new object[] { end, 0u });
        CharacterModel m = CharacterModel.Read(one.List("dl", list.ToArray()).Tree("geo", 0x0Bu, 4u, 0x115u, "dl", 5u, 1u).Done(), "");
        var paints = new Paints(m);
        Eq(paints.Of.Count + " " + paints.Of.Values.Select(p => ((System.Windows.Media.Media3D.DiffuseMaterial)p).Brush).Distinct().Count(), "100 1", "surfaces share their picture");
        Eq(paints.Of.Values.All(p => p.IsFrozen), true, "and are ready for the window");

        var many = new Actor().Corners("c", far);
        list.Clear();
        for (int i = 0; i < 40; i++) { many.Picture("p" + i, Png(512, 512)); list.AddRange(show("p" + i)); }
        list.AddRange(new object[] { end, 0u });
        m = CharacterModel.Read(many.List("dl", list.ToArray()).Tree("geo", 0x0Bu, 4u, 0x115u, "dl", 5u, 1u).Done(), "");
        string what = "drawn";
        try { new Paints(m); } catch (InvalidDataException) { what = "refused"; }
        Eq(what, "refused", "more than the window has room for");

        var huge = new Actor().Corners("c", far);
        list.Clear();
        for (int i = 0; i < 5; i++) { huge.Picture("p" + i, Png(4096, 4096)); list.AddRange(show("p" + i)); }
        list.AddRange(new object[] { end, 0u });
        Eq(Broken(huge.List("dl", list.ToArray()).Tree("geo", 0x0Bu, 4u, 0x115u, "dl", 5u, 1u).Done()), true, "more than the game takes");

        // colors alone can't make it endless either
        var colors = new Actor().Corners("c", far);
        list.Clear();
        for (int i = 0; i < 3000; i++) { colors.Light("l" + i, (byte)i, (byte)(i >> 8), 0); list.AddRange(new object[] { 0xDC08060Au, "1+l" + i, 0x01003006u, "c", 0x05000204u, 0u }); }
        list.AddRange(new object[] { end, 0u });
        Eq(Broken(colors.List("dl", list.ToArray()).Tree("geo", 0x0Bu, 4u, 0x115u, "dl", 5u, 1u).Done()), true, "too many surfaces");
    }

    static bool Broken(byte[] file) {
        try {
            CharacterModel m = CharacterModel.Read(file, "");
            m.Eyes[0].Move(m.Pose(new Vector3D(), new int[0][]));
            return false;
        } catch (InvalidDataException) {
            return true;
        }
    }

    static byte[] Unpacked(byte[] file) {
        using (var z = new System.IO.Compression.DeflateStream(new MemoryStream(file, 18, file.Length - 18), System.IO.Compression.CompressionMode.Decompress)) {
            var to = new MemoryStream();
            z.CopyTo(to);
            return to.ToArray();
        }
    }

    static byte[] Packed(byte[] raw) {
        var to = new MemoryStream();
        to.Write(Encoding.ASCII.GetBytes("DYNOSBIN"), 0, 8);
        to.Write(BitConverter.GetBytes((ulong)raw.Length), 0, 8);
        to.Write(new byte[] { 0x78, 0x9C }, 0, 2);
        using (var z = new System.IO.Compression.DeflateStream(to, System.IO.Compression.CompressionMode.Compress, true)) z.Write(raw, 0, raw.Length);
        return to.ToArray();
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
            Eq(slot.Plan.Character, "", "played as Mario");
            File.AppendAllText(run, "character=P\u00eache\n");
            Eq(SaveSlot.Read(folder, 2).Plan.Character, "P\u00eache", "a run with a character");
            Eq(SaveSlot.Read(folder, 2).Plan.Rules, slot.Plan.Code, "has the same rules");
            File.WriteAllText(run, "layout=1\nseed=86813\nsettings=222580\nextras=3\nlooks=2,1,1,1,2\n");
            Eq(slot.Beaten, false, "not beaten yet");
            File.AppendAllText(run, "beaten=1\n");
            Eq(SaveSlot.Read(folder, 2).Beaten, true, "a beaten run");
            Eq(SaveSlot.Read(folder, 2).Plan.Code, slot.Plan.Code, "is still the same run");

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

            // As in the game, the backup counts when the star file is gone or damaged.
            string backup = Path.Combine(folder, "sm64_save_file.bak");
            File.WriteAllBytes(backup, Saves(2, 0x03000001, 0xFF, 0x81));
            Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars from the backup of a cut off file");
            File.Delete(saves);
            Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars from the backup of a missing file");
            File.WriteAllBytes(saves, Saves(2, 0));
            Eq(SaveSlot.Read(folder, 2).Stars, 0, "a whole star file counts, not its backup");
            byte[] both = Saves(2, 1);
            both[112 + 12] = both[112 + 56 + 12] = 77;
            File.WriteAllBytes(saves, both);
            Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars from the backup of a damaged slot");
            using (File.Open(saves, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) {
                Eq(SaveSlot.Read(folder, 2).Stars, 10, "stars while another program keeps the file busy");
            }
            File.Delete(backup);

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

    static string Refusal(Action action) {
        try {
            action();
            return "";
        } catch (RomException e) {
            return e.Message;
        }
    }

    static byte[] Reversed(byte[] data, int size) {
        var r = new byte[data.Length];
        for (int i = 0; i < r.Length; i++) r[i] = data[i ^ (size - 1)];
        return r;
    }

    /* A player's ROM, and the game that is made with it. */
    static void Roms(string real) {
        string folder = Path.Combine(Path.GetTempPath(), "launcher r\u00f6m " + Guid.NewGuid()), chosen = Path.Combine(folder, "my \u30de\u30ea\u30aa.n64");
        Directory.CreateDirectory(folder);
        try {
            byte[] data = File.ReadAllBytes(real);
            var files = new GameFiles(folder);
            Eq(files.IsRelease, false, "a folder without game.dat");
            Eq(files.FindRom(null), null, "no ROM anywhere");
            File.WriteAllBytes(chosen, Reversed(data, 4));
            Eq(Rom.Read(chosen).Data.SequenceEqual(data), true, "an .n64 ROM");
            string other = Path.Combine(folder, "other.v64");
            File.WriteAllBytes(other, Reversed(data, 2));
            Eq(Rom.Read(other).Data.SequenceEqual(data), true, "a .v64 ROM");
            File.Delete(other);

            byte[] changed = (byte[])data.Clone();
            changed[0x700000] ^= 1;
            string bad = Path.Combine(folder, "a changed.z64");
            File.WriteAllBytes(bad, changed);
            Eq(Refusal(() => Rom.Read(bad)).Contains("original USA version"), true, "a changed ROM");
            string zip = Path.Combine(folder, "rom.zip");
            File.WriteAllBytes(zip, new byte[] { (byte)'P', (byte)'K', 3, 4 });
            Eq(Refusal(() => Rom.Read(zip)).Contains("Unpack"), true, "a zip");
            File.WriteAllBytes(zip, new byte[0]);
            Eq(Refusal(() => Rom.Read(zip)).Contains("original USA version"), true, "an empty file");
            Eq(Refusal(() => Rom.Read(Path.Combine(folder, "none.z64"))) != "", true, "a missing file");
            using (File.Open(chosen, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) {
                Eq(Refusal(() => Rom.Read(chosen)).Contains("can't be read"), true, "a busy file");
            }

            // A small game with something of the ROM in every form
            Rom rom = Rom.Read(real);
            byte[] game = Enumerable.Range(0, 5000).Select(i => (byte)(i * 7)).ToArray();
            var pieces = new System.Collections.Generic.List<Piece>();
            for (int i = 0; i < (int)Form.Count; i++) {
                var piece = new Piece { To = 100 + i * 300, Part = i * 5, Form = (Form)i, From = 48 * i, Length = 200 + i };
                Buffer.BlockCopy(rom.Get(piece.Part, piece.Form), piece.From, game, piece.To, piece.Length);
                pieces.Add(piece);
            }
            GameData.Write(files.DataPath, game, pieces);
            Eq(files.IsRelease, true, "a folder with game.dat");
            Eq(files.IsReady, false, "no game yet");
            Eq(files.FindRom(null), chosen, "a ROM beside the launcher is found, and the wrong one isn't");
            Eq(files.FindRom(real), real, "the ROM from last time comes first");
            Eq(files.FindRom(bad), chosen, "unless it's no longer right");
            Eq(Refusal(() => files.Make(bad)) != "", true, "no game from a wrong ROM");
            Eq(File.Exists(files.GamePath), false, "which leaves nothing behind");
            Eq(Refusal(() => files.Make(chosen)), "", "the game is made");
            Eq(File.ReadAllBytes(files.GamePath).SequenceEqual(game), true, "exactly as it was built");
            Eq(files.IsReady, true, "and is ready");

            byte[] old = (byte[])game.Clone();
            old[0]++;
            File.WriteAllBytes(files.GamePath, old);
            Eq(files.IsReady, false, "the game of another version isn't ready");
            using (File.Open(files.GamePath, FileMode.Open, FileAccess.Read, FileShare.Read)) {
                Eq(Refusal(() => files.Make(chosen)).Contains("Close the game"), true, "a game that is running can't be replaced");
            }
            Eq(File.ReadAllBytes(files.GamePath).SequenceEqual(old), true, "and stays whole");
            Eq(Refusal(() => files.Make(chosen)), "", "then it is replaced");
            Eq(files.IsReady, true, "by the right one");

            byte[] cut = File.ReadAllBytes(files.DataPath);
            foreach (int length in new[] { 0, 3, 30, 200, cut.Length - 20 }) {
                File.WriteAllBytes(files.DataPath, cut.Take(length).ToArray());
                Eq(files.IsReady && length < 39, false, "game.dat cut off at " + length);
                Eq(Refusal(() => files.Make(chosen)).Contains("game.dat is damaged"), true, "says so at " + length);
            }
            foreach (byte filler in new byte[] { 0, 1, 255 }) { // with the game already made
                File.WriteAllBytes(files.DataPath, Enumerable.Repeat(filler, 512).Concat(cut.Skip(512)).ToArray());
                Eq(files.IsReady, false, "game.dat with a damaged start, " + filler);
                Eq(Refusal(() => files.Make(chosen)).Contains("game.dat is damaged"), true, "says so with " + filler);
            }
            Eq(Directory.GetFiles(folder, "*.tmp").Length, 0, "nothing is left lying around");
        } finally {
            Directory.Delete(folder, true);
        }
    }

    /* The game's own colors for every seed: tests/rando/test_colors.c has the same number. */
    static void ColorsMatchTheGame() {
        uint hash = 0x811C9DC5;
        for (int seed = 0; seed < 100000; seed++) {
            foreach (byte[] color in SeedColors.Mario(seed, seed == SeedColors.LuigiSeed ? 0 : 2).Concat(SeedColors.Coins(seed))) {
                for (int i = 0; i < 3; i++) hash = (hash ^ (color == null ? (byte)0 : color[i])) * 0x01000193;
            }
        }
        Eq(hash, 0x2D4FD64Du, "the colors of every seed");
        Eq(SeedColors.Mario(41544, 1).Count(c => c != null), 4, "Clothes leaves his skin and hair alone");
        Eq(SeedColors.Mario(41544, 0).Count(c => c != null), 0, "Original leaves everything alone");
        Eq(string.Join(" ", SeedColors.Mario(2401, 2).Select(c => c == null ? "-" : string.Join(",", c))), "- 0,255,0 - - - -", "Luigi's seed");
    }

    static void ModelIsWhole(string real) {
        var m = new RomModel(Rom.Read(real));
        Eq(string.Join(" ", m.Colors.Select(c => string.Join(",", c))), "0,0,255 255,0,0 255,255,255 114,28,14 254,193,121 115,6,0", "Mario's own colors");
        Eq(string.Join(" ", m.CoinColors.Select(c => string.Join(",", c))), "255,255,0 255,0,0", "the coins' own colors");
        Eq(m.Joints.Count, 20, "Mario's joints");
        Eq(m.Joints.Count(j => j.Eyes.All(e => e.Count > 0)), 1, "one head, with three kinds of eyes");
        var all = m.Joints.SelectMany(j => j.Shapes.Concat(j.Eyes[0])).ToArray();
        Eq(string.Join(" ", all.Select(s => s.Color).Distinct().OrderBy(c => c)), "0 1 2 3 4 5", "every color is used");
        var head = m.Joints.Single(j => j.Eyes[0].Count > 0);
        foreach (var eyes in head.Eyes) {
            Eq(string.Join(" ", eyes.Select(s => s.Color + (s.Picture == 0 ? "" : "p"))),
               string.Join(" ", head.Eyes[0].Select(s => s.Color + (s.Picture == 0 ? "" : "p"))), "blinking changes only his eyes");
        }
        Eq(m.Pictures.Count, 7, "buttons, cap, sideburns, mustache and three kinds of eyes");
        for (int frame = 0; frame < m.Frames; frame += 7) {
            var pose = m.Pose(frame);
            var points = m.Joints.SelectMany((j, i) => j.Shapes.Concat(j.Eyes[0]).SelectMany(s => s.Points).Select(p => pose[i].Transform(p))).ToArray();
            double low = points.Min(p => p.Y), high = points.Max(p => p.Y), wide = points.Max(p => p.X) - points.Min(p => p.X);
            if (low < -15 || low > 15 || high < 550 || high > 750 || wide > 550) Eq(low + " " + high + " " + wide, "standing", "Mario in frame " + frame);
        }
        Eq(m.Coin(0, new byte[] { 255, 0, 0 }).Where((b, i) => i % 4 < 2).All(b => b == 0), true, "a red coin has only red");
    }

    /* A remembered character can be read before the ROM is, or after. */
    static void CharacterIsDrawnInAnyOrder(string real) {
        int[] corners = { 0, 0, 0, 0, 0, 0, 10, 0, 0, 0, 2048, 0, 0, 10, 0, 0, 0, 1024 };
        const uint end = 0xDF000000, three = 0x01003006, tri = 0x05000204;
        var rom = new RomModel(Rom.Read(real));
        foreach (bool early in new[] { true, false }) {
            string got = "";
            var window = new Thread(() => {
                try {
                    CharacterModel who = CharacterModel.Read(new Actor().Light("red", 200, 10, 20).Corners("c", corners)
                        .List("dl", 0xDC08060Au, "1+red", three, "c", tri, 0u, end, 0u).Tree("geo", 0x0Bu, 4u, 0x113u, 100u, "dl", 5u, 1u).Done(), "");
                    var view = new Viewport3D();
                    var preview = new Preview(view, new Image(), new Image());
                    if (!early) preview.Load(rom);
                    preview.Play(who, new Paints(who));
                    if (early) preview.Load(rom);
                    got = string.Join(" ", view.Children.Cast<ModelVisual3D>().Skip(2).Select(v => v.Content == null ? 0 : ((Model3DGroup)v.Content).Children.Count));
                } catch (Exception e) {
                    got = e.GetType().Name;
                }
            });
            window.SetApartmentState(ApartmentState.STA);
            window.Start();
            window.Join();
            Eq(got, "0 1", "a character read " + (early ? "before" : "after") + " the ROM is drawn, and not Mario");
        }
    }

    static void Arguments() {
        var plan = new RunPlan { Seed = 7 };
        plan["Mario"] = 2;
        Eq(plan.NewArguments(3), "--slot 3 --new SMR2-00007-74606-127 --looks 2,0,0,0,0", "a new run");
    }

    static string ReleaseText(string tag, string address, string digest, long size, string more) {
        return "{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false,\"body\":\"" + more + "\",\"assets\":["
             + "{\"name\":\"other.zip\",\"size\":1,\"digest\":\"sha256:00\",\"browser_download_url\":\"https://example.com/other.zip\"},"
             + "{\"name\":\"SM64-Randomizer-PC.zip\",\"size\":" + size + ",\"digest\":" + (digest == null ? "null" : "\"" + digest + "\"")
             + ",\"browser_download_url\":\"" + address + "\"}]}";
    }

    static void Releases() {
        const string good = "https://github.com/Flippage/sm64ex-randomizer/releases/download/v1.10.0/SM64-Randomizer-PC.zip";
        string hash = "sha256:" + new string('A', 64);
        Release r = Release.Read(ReleaseText("v1.10", good, hash, 5000, "**What's new in 1.10**\\r\\n\\r\\n- A *new* `thing`.\\r\\n- [Two](https://example.com).\\r\\n\\r\\n**Updating:** no"), Updater.Downloads);
        Eq(r == null ? null : r.Version, new Version(1, 10, 0), "a release's version");
        Eq(r.Address + " " + r.Size + " " + r.Digest, good + " 5000 " + new string('a', 64), "its download");
        Eq(r.News, "\u2022 A new thing.\n\u2022 Two.", "only what's new, without the marks");
        Eq(r.IsAfter(new Version(1, 9, 9, 0)), true, "1.10 comes after 1.9.9");
        Eq(r.IsAfter(new Version(1, 10, 0, 0)), false, "1.10 is 1.10.0");
        Eq(r.IsAfter(new Version(2, 0)), false, "an older release is no update");
        string many = string.Join("\\n", Enumerable.Range(1, 40).Select(i => "- Line " + i));
        Eq(Release.Read(ReleaseText("v2.0", good, hash, 5, "**What's new**\\n" + many), Updater.Downloads).News.Split('\n').Length, 7, "long news is cut");
        Eq(Release.Read(ReleaseText("v2.0", good, hash, 5, "Hello"), Updater.Downloads).News, "", "news that isn't there");
        foreach (string bad in new[] { "", "{", "[]", "null", "{\"message\":\"rate limit\"}", "{\"tag_name\":\"v2.0\"}", "{\"tag_name\":\"v2.0\",\"assets\":[1,{}]}",
            ReleaseText("next", good, hash, 5, ""), ReleaseText("v2.0", good, null, 5, ""), ReleaseText("v2.0", good, "md5:1", 5, ""),
            ReleaseText("v2.0", good, hash, 0, ""), ReleaseText("v2.0", good, hash, 900000000, ""),
            ReleaseText("v2.0", "https://example.com/SM64-Randomizer-PC.zip", hash, 5, ""),
            ReleaseText("v2.0", "https://github.com/Flippage/sm64ex-randomizer/releases/download/../../../other/x.zip", hash, 5, ""),
            ReleaseText("v2.0", good, hash, 5, "").Replace("\"prerelease\":false", "\"prerelease\":true") })
            Eq(Release.Read(bad, Updater.Downloads), null, "no update from " + bad);
    }

    static byte[] ZipOf(params string[] files) { // name, content, name, content
        var made = new MemoryStream();
        using (var zip = new ZipArchive(made, ZipArchiveMode.Create, true))
            for (int i = 0; i < files.Length; i += 2)
                using (var w = new StreamWriter(zip.CreateEntry(files[i]).Open())) w.Write(files[i + 1]);
        return made.ToArray();
    }

    static string FilesIn(string folder) {
        return string.Join(" ", Directory.GetFiles(folder, "*", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal)
            .Select(f => f.Substring(folder.Length + 1) + "=" + File.ReadAllText(f)));
    }

    static string Wrong(Action work) {
        try {
            work();
            return null;
        } catch (UpdateException e) {
            return e.Message;
        }
    }

    static void Installing() {
        string folder = Path.Combine(Path.GetTempPath(), "sm64 update " + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(Path.Combine(folder, "characters"));
        string exe = Path.Combine(folder, "My launcher.exe"); // someone renamed it
        foreach (string f in new[] { "My launcher.exe", "game.dat", "README.txt", "SM64 Randomizer Game.exe", "my.z64", "characters\\Peach_geo.bin" })
            File.WriteAllText(Path.Combine(folder, f), "1");
        string before = FilesIn(folder);
        var updater = new Updater(folder, exe, null);

        Eq(Wrong(() => updater.Install(ZipOf("SM64 Randomizer.exe", "2"))) != null, true, "a download without the game is refused");
        Eq(Wrong(() => updater.Install(new byte[] { 1, 2, 3 })) != null, true, "a download that isn't a zip is refused");
        foreach (string name in new[] { "../bad.txt", "characters/Peach_geo.bin", "C:\\bad.txt", "a:b", "SM64 Randomizer Game.exe", "NUL", "bad.txt." })
            Eq(Wrong(() => updater.Install(ZipOf("SM64 Randomizer.exe", "2", "game.dat", "2", name, "2"))) != null, true, "a download with " + name + " is refused");
        Eq(FilesIn(folder), before, "and nothing changed");

        byte[] good = ZipOf("SM64 Randomizer.exe", "2", "game.dat", "2", "README.txt", "2", "Extra.txt", "2");
        foreach (string busy in new[] { "game.dat", "README.txt", "My launcher.exe" })
            using (new FileStream(Path.Combine(folder, busy), FileMode.Open, FileAccess.Read, FileShare.Read))
                Eq(Wrong(() => updater.Install(good)) != null, true, "an update while " + busy + " is busy says so");
        Eq(FilesIn(folder), before, "and puts everything back");

        Eq(Wrong(() => updater.Install(good)), null, "an update");
        updater.CleanUp();
        Eq(FilesIn(folder), "Extra.txt=2 My launcher.exe=2 README.txt=2 SM64 Randomizer Game.exe=1 characters\\Peach_geo.bin=1 game.dat=2 my.z64=1", "changes the download's files and no others");
        File.SetAttributes(Path.Combine(folder, "README.txt"), FileAttributes.ReadOnly);
        for (int i = 1; i <= 2; i++) {
            Eq(Wrong(() => updater.Install(good)), null, "update " + i + " over a read-only file");
            updater.CleanUp();
            Eq(Directory.GetFiles(folder, "*-version").Length, 0, "and it leaves nothing over");
        }

        // The new launcher can be busy or gone right after it came, because of a virus scanner
        Eq(updater.Reopen("", 1), false, "a launcher that can't start says so");
        File.Copy(Path.Combine(Environment.SystemDirectory, "rundll32.exe"), exe, true); // does nothing without arguments
        var held = new FileStream(exe, FileMode.Open, FileAccess.Read, FileShare.None);
        System.Threading.Tasks.Task.Delay(700).ContinueWith(t => held.Dispose());
        Eq(updater.Reopen("", 10), true, "a busy launcher starts a moment later");
        System.Threading.Thread.Sleep(500);
        File.Move(exe, exe + ".old-version");
        Eq(updater.Reopen("", 3) && File.Exists(exe), true, "and a removed one is replaced by the one from before");
        System.Threading.Thread.Sleep(500);
        Directory.Delete(folder, true);
    }

    /* A pretend GitHub on this computer. */
    static void Downloading() {
        var web = new HttpListener();
        int port = 0;
        for (var random = new Random(); port == 0;) {
            int n = random.Next(20000, 60000);
            web = new HttpListener();
            web.Prefixes.Add("http://localhost:" + n + "/");
            try {
                web.Start();
                port = n;
            } catch (HttpListenerException) { }
        }
        string home = "http://localhost:" + port + "/", asked = "";
        var pages = new Dictionary<string, byte[]>();
        var serve = new System.Threading.Thread(() => {
            try {
                while (true) {
                    HttpListenerContext c = web.GetContext();
                    byte[] page;
                    asked = c.Request.UserAgent;
                    if (pages.TryGetValue(c.Request.Url.AbsolutePath, out page)) c.Response.OutputStream.Write(page, 0, page.Length);
                    else c.Response.StatusCode = 404;
                    c.Response.Close();
                }
            } catch (HttpListenerException) { } catch (ObjectDisposedException) { } catch (InvalidOperationException) { }
        }) { IsBackground = true };
        serve.Start();
        byte[] zip = ZipOf("SM64 Randomizer.exe", "2", "game.dat", "2");
        string hash;
        using (var sha = SHA256.Create()) hash = "sha256:" + BitConverter.ToString(sha.ComputeHash(zip)).Replace("-", "");
        var updater = new Updater(Path.GetTempPath(), "x.exe", home + "latest");
        Eq(updater.Find(new Version(1, 0)), null, "a page that isn't there is no update");
        pages["/latest"] = Encoding.UTF8.GetBytes(ReleaseText("v1.2", home + "SM64-Randomizer-PC.zip", hash, zip.Length, ""));
        Eq(updater.Find(new Version(1, 2)), null, "the newest version has no update");
        Release r = updater.Find(new Version(1, 1));
        Eq(r == null ? null : r.Version, new Version(1, 2, 0), "an older one has");
        Eq(asked, "SM64-Randomizer-Launcher", "it says only what program asks");
        Eq(Wrong(() => updater.Download(r, p => { })) != null, true, "a download that isn't there says so");
        pages["/SM64-Randomizer-PC.zip"] = zip.Concat(new byte[] { 1 }).ToArray();
        Eq(Wrong(() => updater.Download(r, p => { })) != null, true, "a longer download is refused");
        pages["/SM64-Randomizer-PC.zip"] = zip.Take(zip.Length - 1).ToArray();
        Eq(Wrong(() => updater.Download(r, p => { })) != null, true, "a shorter download is refused");
        pages["/SM64-Randomizer-PC.zip"] = zip.Select((b, i) => i == 40 ? (byte)(b ^ 1) : b).ToArray();
        Eq(Wrong(() => updater.Download(r, p => { })) != null, true, "a damaged download is refused");
        pages["/SM64-Randomizer-PC.zip"] = zip;
        int last = 0;
        Eq(updater.Download(r, p => last = p).SequenceEqual(zip), true, "a right one arrives");
        Eq(last, 100, "and says how far it is");
        web.Close();
        Eq(updater.Find(new Version(1, 1)), null, "without a connection there's no update");
        Eq(new Updater("x", "x", "off").Find(new Version(0, 1)), null, "tests can turn it off");
        Eq(new Updater("x", "x", "http://example.com/latest").Source, Updater.Latest, "and only this computer can stand in for GitHub");
    }

    static int Main(string[] args) {
        Console.OutputEncoding = Encoding.UTF8;
        Codes();
        CastleHelp();
        PresetsMatchTheGame(File.ReadAllText(args[0]));
        ColorsMatchTheGame();
        if (File.Exists(args[1])) {
            Roms(args[1]);
            ModelIsWhole(args[1]);
            CharacterIsDrawnInAnyOrder(args[1]);
        } else Console.WriteLine("SKIP the ROM's checks: there is no " + args[1]);
        PresetAndCustom();
        ExitsNeedShuffledLevels();
        RandomOptions();
        CharacterCodes();
        CharacterFiles();
        CharacterModels();
        CharacterPictures();
        Slots();
        Releases();
        Installing();
        Downloading();
        Arguments();
        Console.WriteLine("{0} launcher: {1} checks, {2} failed", failed == 0 ? "PASS" : "FAIL", checks, failed);
        return failed == 0 ? 0 : 1;
    }
}
