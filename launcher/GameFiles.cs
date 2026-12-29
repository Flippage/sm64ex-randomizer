using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

/* The files beside the launcher. A release has game.dat, and the game is made from it with the player's ROM. */
public sealed class GameFiles {
    /* Not the usual name of sm64ex games, so another one that's open isn't taken for this one. */
    public const string GameFile = "SM64 Randomizer Game.exe";

    readonly string folder;
    public readonly string GamePath, DataPath;

    public GameFiles(string folder) {
        this.folder = folder;
        GamePath = Path.Combine(folder, GameFile);
        DataPath = Path.Combine(folder, "game.dat");
    }

    public bool IsRelease { get { return File.Exists(DataPath); } }

    /* Whether the game is there, whole, and from this release. */
    public bool IsReady {
        get {
            try {
                return GameData.IsReady(DataPath, GamePath);
            } catch (IOException) { // damaged or busy: making the game says what's wrong
                return false;
            } catch (UnauthorizedAccessException) {
                return false;
            } catch (InvalidDataException) {
                return false;
            } catch (FormatException) {
                return false;
            } catch (ArgumentException) {
                return false;
            }
        }
    }

    /* The ROM from last time, or one beside the launcher. Null when there is none. */
    public string FindRom(string last) {
        var paths = new List<string>();
        if (!string.IsNullOrEmpty(last)) paths.Add(last);
        try {
            paths.AddRange(Directory.GetFiles(folder).Where(f => new[] { ".z64", ".n64", ".v64" }.Contains(Path.GetExtension(f).ToLowerInvariant())).OrderBy(f => f));
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
        return paths.FirstOrDefault(IsRight);
    }

    static bool IsRight(string path) {
        try {
            Rom.Read(path);
            return true;
        } catch (RomException) {
            return false;
        }
    }

    /* Makes the game with this ROM. Throws a RomException that says what to do. */
    public void Make(string romPath) {
        Rom rom = Rom.Read(romPath);
        byte[] game;
        try {
            game = GameData.Fill(DataPath, rom);
        } catch (InvalidDataException) {
            throw new RomException("game.dat is damaged. Download the game again.");
        } catch (IOException e) {
            throw new RomException("game.dat can't be read. " + e.Message);
        } catch (UnauthorizedAccessException e) {
            throw new RomException("game.dat can't be read. " + e.Message);
        }
        string part = GamePath + ".tmp";
        try {
            File.WriteAllBytes(part, game);
            if (File.Exists(GamePath)) File.Replace(part, GamePath, null);
            else File.Move(part, GamePath);
        } catch (IOException e) {
            Forget(part);
            throw new RomException(File.Exists(GamePath) ? "The game can't be replaced now. Close the game if it's open, and try again."
                                                         : "The game can't be saved in this folder. " + e.Message);
        } catch (UnauthorizedAccessException) {
            Forget(part);
            throw new RomException(File.Exists(GamePath) ? "The game can't be replaced now. Close the game if it's open, and try again."
                                                         : "Windows doesn't let the launcher save in this folder. Move the whole folder somewhere else, such as Documents.");
        }
    }

    static void Forget(string path) {
        try {
            File.Delete(path);
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
    }
}
