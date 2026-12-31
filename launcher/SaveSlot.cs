using System;
using System.IO;
using System.Linq;

/* StarsOnly: a save from before the slot had a run. Unreadable: damaged, or from a newer game. */
public enum SlotState { Empty, Run, StarsOnly, Unreadable }

/* What's in one of the four save files. The launcher only reads them; the game does the writing. */
public sealed class SaveSlot {
    const int FileSize = 56, SaveSize = 512;

    public SlotState State;
    public RunPlan Plan; // only for Run
    public int Stars;
    public bool Beaten; // the last Bowser

    public static SaveSlot Read(string folder, int slot) {
        var result = new SaveSlot {
            // The game goes on with the backup when the star file is gone or damaged, so what's in it isn't lost.
            Stars = ReadStars(Path.Combine(folder, "sm64_save_file.bin"), slot) ?? ReadStars(Path.Combine(folder, "sm64_save_file.bak"), slot) ?? 0
        };
        string run = Path.Combine(folder, "slot" + slot + ".run");
        if (!File.Exists(run)) {
            result.State = result.Stars > 0 ? SlotState.StarsOnly : SlotState.Empty;
            return result;
        }
        try {
            string[] lines = File.ReadAllLines(run);
            result.Plan = ReadPlan(lines);
            result.Beaten = result.Plan != null && lines.Contains("beaten=1");
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
        result.State = result.Plan != null ? SlotState.Run : SlotState.Unreadable;
        return result;
    }

    static RunPlan ReadPlan(string[] lines) {
        Func<string, string> value = name =>
            lines.Where(l => l.StartsWith(name + "=", StringComparison.Ordinal)).Select(l => l.Substring(name.Length + 1)).FirstOrDefault() ?? "";
        var plan = new RunPlan();
        bool ok = (value("layout") == "1" || value("layout") == RunPlan.NewLayout.ToString())
            && plan.TryPaste("SMR" + RunPlan.NewLayout + "-" + value("seed") + "-" + value("settings") + "-" + value("extras")) == CodeResult.Ok
            && plan.TrySetLooks(value("looks"));
        if (!ok) return null;
        plan.Layout = int.Parse(value("layout"));
        plan.Character = value("character");
        return plan;
    }

    /* Null when the slot can't be read from this file. */
    static int? ReadStars(string path, int slot) {
        byte[] data;
        try {
            data = File.ReadAllBytes(path);
        } catch (IOException) {
            return null;
        } catch (UnauthorizedAccessException) {
            return null;
        }
        if (data.Length != SaveSize) return null;
        for (int copy = 0; copy < 2; copy++) { // the second is a backup
            byte[] file = data.Skip((slot - 1) * 2 * FileSize + copy * FileSize).Take(FileSize).ToArray();
            if ((file.Take(54).Sum(b => b) & 0xFFFF) != (file[54] << 8 | file[55]) || file[52] != 0x44 || file[53] != 0x41) continue;
            // the castle's stars, then one byte for each of 25 courses; the top bit means something else
            return Bits(file[8]) + file.Skip(12).Take(25).Sum(b => Bits(b));
        }
        return null;
    }

    static int Bits(byte b) { return Enumerable.Range(0, 7).Count(i => (b >> i & 1) != 0); }
}
