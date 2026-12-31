using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

/* A model to play as instead of Mario, from the characters folder. */
public sealed class Character {
    public string Name, Path, Colors = ""; // the colors of its clothes, for models that leave them to the game
}

public static class Characters {
    public const int TagLength = 5;
    const int NameMax = 60; // the game keeps up to 199 bytes
    const string TagLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // none that look alike

    /* Every _geo.bin in the folder, by name. */
    public static List<Character> In(string folder) {
        var found = new List<Character>();
        string[] files;
        try {
            files = Directory.GetFiles(folder, "*.bin");
        } catch (IOException) { // there's no such folder
            return found;
        } catch (UnauthorizedAccessException) {
            return found;
        }
        var all = files.Select(f => new { File = f, Start = Without(Without(System.IO.Path.GetFileName(f), ".bin"), "_geo") });
        foreach (var one in all.Where(a => Key(a.Start) != "" && Key(NameOf(a.Start)) != "").OrderBy(a => NameOf(a.Start), StringComparer.OrdinalIgnoreCase).ThenByDescending(a => a.File, StringComparer.OrdinalIgnoreCase)) {
            string name = NameOf(one.Start), first = name;
            for (int n = 2; Find(found, name) != null; n++) name = first + " " + n;
            found.Add(new Character { Name = name, Path = one.File, Colors = ReadColors(System.IO.Path.Combine(folder, one.Start + "_colors.txt")) });
        }
        return found;
    }

    static string Without(string text, string ending) {
        return text.EndsWith(ending, StringComparison.OrdinalIgnoreCase) ? text.Substring(0, text.Length - ending.Length) : text;
    }

    static string NameOf(string start) {
        string name = start.Replace('_', ' ').Trim();
        if (name.Length > NameMax) name = name.Substring(0, NameMax).Trim();
        return name.Substring(0, 1).ToUpperInvariant() + name.Substring(1);
    }

    /* What counts when two names are compared: friends may have named the same file a little differently. */
    static string Key(string name) { return new string(name.Where(char.IsLetterOrDigit).ToArray()).ToUpperInvariant(); }

    /* Eight colors of six letters and digits each. */
    static string ReadColors(string path) {
        try {
            string text = File.Exists(path) ? File.ReadAllText(path).Trim() : "";
            return text.Length == 48 && text.All(Uri.IsHexDigit) ? text : "";
        } catch (IOException) {
            return "";
        } catch (UnauthorizedAccessException) {
            return "";
        }
    }

    public static Character Find(IEnumerable<Character> among, string name) {
        return among.FirstOrDefault(c => Key(c.Name) == Key(name));
    }

    /* Stands for a character in a share code without giving away who it is. The seed is in it, so that the same
     * character doesn't always have the same tag. */
    public static string Tag(string name, int seed) {
        using (var sha = SHA256.Create()) {
            byte[] hash = sha.ComputeHash(Encoding.UTF8.GetBytes(seed + " " + Key(name)));
            return new string(hash.Take(TagLength).Select(b => TagLetters[b % TagLetters.Length]).ToArray());
        }
    }

    public static bool IsTag(string text) { return text.Length == TagLength && text.All(c => TagLetters.IndexOf(c) >= 0); }

    /* For the game. The name goes into the run; without a file it's played as Mario. */
    public static string Arguments(Character character, string name) {
        return " --play-as \"" + name.Replace("\"", "").TrimEnd('\\') + "\"" + (character == null ? "" : " --character \"" + character.Path + "\""
            + (character.Colors == "" ? "" : " --character-colors " + character.Colors));
    }
}
