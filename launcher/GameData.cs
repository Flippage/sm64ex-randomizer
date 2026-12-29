/* The released game comes without anything from the ROM: game.dat has the program with gaps, and a list that says
   which part of the player's ROM goes in each. Filling them gives exactly the game that was built.
   The ROM keeps numbers with their big end first and its lists are shorter, so each part is read in one of a few ways. */
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;

/* How the ROM's bytes become the game's. */
public enum Form : byte { Bytes, Halves, Words, Vertices, VerticesLater, WideWords, WideBytes, WideMixed, WideHalves, Triangles, TrianglesLater, OneTriangle, Count }

public sealed class RomException : Exception {
    public RomException(string message) : base(message) { }
}

public sealed class Rom {
    public const string Sha1 = "9BEF1128717F958171A4AFAC3ED78EE2BB4E86CE"; // Super Mario 64 (USA)
    const int Size = 0x800000;

    public readonly byte[] Data;
    public readonly List<byte[]> Parts = new List<byte[]>();  // the ROM itself, then everything packed in it
    public readonly List<int[]> Packed = new List<int[]>();   // where in the ROM those are: { start, end }
    readonly Dictionary<int, byte[]> formed = new Dictionary<int, byte[]>();

    /* Takes a ROM in any of the usual byte orders. The message of a RomException is for the player. */
    public static Rom Read(string path) {
        byte[] data;
        try {
            if (new FileInfo(path).Length != Size) throw new RomException(IsZip(path) ? "That's a zip file. Unpack it, and choose the ROM inside." : NotIt);
            data = File.ReadAllBytes(path);
        } catch (IOException e) {
            throw new RomException("That file can't be read. " + e.Message);
        } catch (UnauthorizedAccessException e) {
            throw new RomException("That file can't be read. " + e.Message);
        }
        if (data[0] == 0x37) data = Swap(data, 2);      // .v64
        else if (data[0] == 0x40) data = Swap(data, 4); // .n64
        using (var sha = SHA1.Create()) {
            if (BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "") != Sha1) throw new RomException(NotIt);
        }
        return new Rom(data);
    }

    const string NotIt = "That isn't the right ROM. It has to be the original USA version of Super Mario 64, not a randomized or changed one.";

    static bool IsZip(string path) {
        using (FileStream f = File.OpenRead(path)) return f.ReadByte() == 'P' && f.ReadByte() == 'K';
    }

    Rom(byte[] data) {
        Data = data;
        Parts.Add(data);
        for (int i = 0; i + 16 <= data.Length; i += 4) {
            if (data[i] == 'M' && data[i + 1] == 'I' && data[i + 2] == 'O' && data[i + 3] == '0') Unpack(i);
        }
    }

    static int Word(byte[] d, int i) { return d[i] << 24 | d[i + 1] << 16 | d[i + 2] << 8 | d[i + 3]; }

    void Unpack(int start) {
        byte[] d = Data, part = new byte[Word(d, start + 4)];
        int copies = start + Word(d, start + 8), plain = start + Word(d, start + 12), n = 0;
        for (int bit = 0; n < part.Length; bit++) {
            if ((d[start + 16 + (bit >> 3)] >> (7 - (bit & 7)) & 1) != 0) {
                part[n++] = d[plain++];
            } else {
                int pair = d[copies] << 8 | d[copies + 1];
                copies += 2;
                for (int k = (pair >> 12) + 3; k > 0 && n < part.Length; k--, n++) part[n] = part[n - (pair & 0xFFF) - 1];
            }
        }
        Parts.Add(part);
        Packed.Add(new[] { start, Math.Max(copies, plain) });
    }

    static byte[] Swap(byte[] d, int size) {
        var r = new byte[d.Length / size * size];
        for (int i = 0; i < r.Length; i++) r[i] = d[i / size * size + size - 1 - i % size];
        return r;
    }

    /* A corner of a shape: the game keeps its place as three floats instead of whole numbers of two bytes.
       Then come a spare number, two places in the picture, and four bytes of color. */
    static byte[] Vertices(byte[] d, int first) {
        var r = new byte[d.Length / 16 * 24];
        for (int v = first, o = 0; v + 16 <= d.Length; v += 16, o += 24) {
            for (int i = 0; i < 3; i++) {
                float place = (short) (d[v + i * 2] << 8 | d[v + i * 2 + 1]);
                BitConverter.GetBytes(place).CopyTo(r, o + i * 4);
            }
            for (int i = 0; i < 6; i++) r[o + 12 + i] = d[v + 6 + (i ^ 1)];
            for (int i = 0; i < 4; i++) r[o + 18 + i] = d[v + 12 + i];
        }
        return r;
    }

    /* Four bytes in the ROM's lists take eight in the game's. The order says where each of the four comes from. */
    static byte[] Wide(byte[] d, int a, int b, int c, int e) {
        var r = new byte[d.Length / 4 * 8];
        for (int i = 0; i + 4 <= d.Length; i += 4) {
            r[i * 2] = d[i + a]; r[i * 2 + 1] = d[i + b]; r[i * 2 + 2] = d[i + c]; r[i * 2 + 3] = d[i + e];
        }
        return r;
    }

    /* The ROM draws one triangle at a time and numbers corners in tens; the game draws two, and numbers in twos. */
    static byte[] Triangles(byte[] d, int first) {
        var r = new byte[d.Length + 16];
        for (int i = first; i + 16 <= d.Length; i += 16) {
            for (int t = 0; t < 2; t++) {
                for (int corner = 0; corner < 3; corner++) r[i + t * 8 + 2 - corner] = (byte) (d[i + t * 8 + 5 + corner] / 10 * 2);
            }
            r[i + 3] = 6; // the game's command for two triangles
        }
        return r;
    }

    static byte[] OneTriangle(byte[] d) {
        var r = new byte[d.Length * 2];
        for (int i = 0; i + 8 <= d.Length; i += 8) {
            for (int corner = 0; corner < 3; corner++) r[i * 2 + 2 - corner] = (byte) (d[i + 5 + corner] / 10 * 2);
            r[i * 2 + 3] = 5;
        }
        return r;
    }

    public byte[] Get(int part, Form form) {
        byte[] r, d = Parts[part];
        int key = part * (int) Form.Count + (int) form;
        if (formed.TryGetValue(key, out r)) return r;
        switch (form) {
            case Form.Bytes: r = d; break;
            case Form.Halves: r = Swap(d, 2); break;
            case Form.Words: r = Swap(d, 4); break;
            case Form.Vertices: r = Vertices(d, 0); break;
            case Form.VerticesLater: r = Vertices(d, 8); break;
            case Form.WideWords: r = Wide(d, 3, 2, 1, 0); break;
            case Form.WideBytes: r = Wide(d, 0, 1, 2, 3); break;
            case Form.WideMixed: r = Wide(d, 0, 1, 3, 2); break;
            case Form.WideHalves: r = Wide(d, 1, 0, 3, 2); break;
            case Form.Triangles: r = Triangles(d, 0); break;
            case Form.TrianglesLater: r = Triangles(d, 8); break;
            case Form.OneTriangle: r = OneTriangle(d); break;
            default: throw new InvalidDataException();
        }
        return formed[key] = r;
    }
}

/* One gap in the game, and what goes there. */
public struct Piece {
    public int To, Part, From, Length;
    public Form Form;
}

public static class GameData {
    const string Magic = "SM64R1";

    public static void Write(string path, byte[] game, List<Piece> pieces) {
        var rest = (byte[]) game.Clone();
        foreach (Piece p in pieces) Array.Clear(rest, p.To, p.Length);
        using (var file = File.Create(path)) {
            var plain = new BinaryWriter(file);
            plain.Write(Magic);
            plain.Write(Hash(game));
            using (var w = new BinaryWriter(new DeflateStream(file, CompressionLevel.Optimal))) {
                w.Write(pieces.Count);
                foreach (Piece p in pieces) w.Write(p.To);
                foreach (Piece p in pieces) w.Write(p.Length);
                foreach (Piece p in pieces) w.Write((byte) p.Part);
                foreach (Piece p in pieces) w.Write((byte) p.Form);
                foreach (Piece p in pieces) w.Write(p.From);
                w.Write(rest.Length);
                w.Write(rest);
            }
        }
    }

    static byte[] Hash(byte[] data) {
        using (var sha = SHA256.Create()) return sha.ComputeHash(data);
    }

    static byte[] ReadHash(BinaryReader r) {
        if (r.ReadString() != Magic) throw new InvalidDataException();
        return r.ReadBytes(32);
    }

    /* Whether the game at this path is the one in game.dat, whole. */
    public static bool IsReady(string data, string game) {
        if (!File.Exists(game)) return false;
        using (var r = new BinaryReader(File.OpenRead(data))) return ReadHash(r).SequenceEqual(Hash(File.ReadAllBytes(game)));
    }

    /* The whole game, or an InvalidDataException when game.dat is damaged. */
    public static byte[] Fill(string data, Rom rom) {
        try {
            return FillWhole(data, rom);
        } catch (Exception e) {
            // A damaged file can go wrong anywhere on the way.
            if (e is EndOfStreamException || e is ArgumentException || e is OverflowException || e is OutOfMemoryException || e is FormatException) throw new InvalidDataException();
            throw;
        }
    }

    static byte[] FillWhole(string data, Rom rom) {
        using (var file = File.OpenRead(data)) {
            byte[] want = ReadHash(new BinaryReader(file));
            using (var r = new BinaryReader(new DeflateStream(file, CompressionMode.Decompress))) {
                var pieces = new Piece[r.ReadInt32()];
                for (int i = 0; i < pieces.Length; i++) pieces[i].To = r.ReadInt32();
                for (int i = 0; i < pieces.Length; i++) pieces[i].Length = r.ReadInt32();
                for (int i = 0; i < pieces.Length; i++) pieces[i].Part = r.ReadByte();
                for (int i = 0; i < pieces.Length; i++) pieces[i].Form = (Form) r.ReadByte();
                for (int i = 0; i < pieces.Length; i++) pieces[i].From = r.ReadInt32();
                byte[] game = r.ReadBytes(r.ReadInt32());
                foreach (Piece p in pieces) Buffer.BlockCopy(rom.Get(p.Part, p.Form), p.From, game, p.To, p.Length);
                if (!Hash(game).SequenceEqual(want)) throw new InvalidDataException();
                return game;
            }
        }
    }
}
