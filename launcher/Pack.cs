/* Makes the game.dat of a release: finds everything in the built game that is also in the ROM, and takes it out.
   Usage: pack <ROM> <game> <game.dat> [file that gets a map of what was taken out] */
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

static class Pack {
    const int Shortest = 8, Good = 24, Block = 1 << 18;

    struct Source { public int Part; public Form Form; public byte[] Data; }

    /* Finds stretches that begin with the same few bytes. */
    sealed class Index {
        const int Bits = 24, MostTries = 200;
        readonly int key;
        readonly List<Source> sources;
        readonly int[] first = new int[1 << Bits];
        int[] next = new int[1 << 22], at = new int[1 << 22];
        ushort[] source = new ushort[1 << 22];
        int count = 1;

        uint Slot(byte[] d, int i) {
            ulong h = BitConverter.ToUInt64(d, i) * 0x9E3779B97F4A7C15;
            if (key == 16) h = (h ^ h >> 29 ^ BitConverter.ToUInt64(d, i + 8)) * 0xBF58476D1CE4E5B9;
            return (uint) (h >> (64 - Bits));
        }

        /* One value over and over, which is found at its start only. */
        static bool Flat(byte[] d, int i) { return BitConverter.ToUInt64(d, i) == BitConverter.ToUInt64(d, i - 8); }

        public Index(int key, Rom rom, List<Source> sources) {
            this.key = key;
            this.sources = sources;
            for (int s = 0; s < sources.Count; s++) {
                Source source = sources[s];
                int skip = 0;
                for (int i = 0; i + key <= source.Data.Length; i += 2) {
                    if (BitConverter.ToUInt64(source.Data, i) == 0 || i >= 8 && Flat(source.Data, i)) continue;
                    if (source.Part == 0) { // what's packed there is no use
                        int from = (int) ((long) i * rom.Data.Length / source.Data.Length);
                        while (skip < rom.Packed.Count && from >= rom.Packed[skip][1]) skip++;
                        if (skip < rom.Packed.Count && from >= rom.Packed[skip][0]) continue;
                    }
                    if (count == next.Length) {
                        Array.Resize(ref next, count * 2);
                        Array.Resize(ref at, count * 2);
                        Array.Resize(ref this.source, count * 2);
                    }
                    uint slot = Slot(source.Data, i);
                    at[count] = i;
                    this.source[count] = (ushort) s;
                    next[count] = first[slot];
                    first[slot] = count++;
                }
            }
        }

        public Piece Longest(byte[] game, int i, int end) {
            var best = new Piece();
            if (i + key > end) return best;
            int tries = 0;
            for (int e = first[Slot(game, i)]; e != 0 && tries < MostTries; e = next[e], tries++) {
                Source s = sources[source[e]];
                int from = at[e], n = 0;
                while (i + n < end && from + n < s.Data.Length && s.Data[from + n] == game[i + n]) n++;
                if (n > best.Length) best = new Piece { To = i, Part = s.Part, Form = s.Form, From = from, Length = n };
            }
            return best;
        }
    }

    static int Main(string[] args) {
        Rom rom = Rom.Read(args[0]);
        byte[] game = File.ReadAllBytes(args[1]);
        var sources = new List<Source>();
        for (int part = 0; part < rom.Parts.Count; part++) {
            for (Form form = 0; form < Form.Count; form++) sources.Add(new Source { Part = part, Form = form, Data = rom.Get(part, form) });
        }
        Index sure = null, quick = null;
        Parallel.Invoke(() => sure = new Index(16, rom, sources), () => quick = new Index(8, rom, sources));
        Func<int, int, Piece> find = (i, end) => {
            if (game[i] == 0 && BitConverter.ToUInt64(game, i) == 0) return new Piece();
            Piece a = sure.Longest(game, i, end);
            if (a.Length >= Good) return a;
            Piece b = quick.Longest(game, i, end);
            return a.Length >= b.Length ? a : b;
        };

        // In blocks, a few at a time. A piece that crosses from one to the next just becomes two.
        var blocks = new List<int[]>();
        foreach (int[] section in Sections(game)) {
            for (int start = section[0]; start < section[1]; start += Block) blocks.Add(new[] { start, Math.Min(start + Block, section[1]) });
        }
        var found = new List<Piece>[blocks.Count];
        Parallel.For(0, blocks.Count, new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, block => {
            var pieces = new List<Piece>();
            int i = blocks[block][0], end = blocks[block][1];
            while (i + 8 <= end) {
                Piece best = find(i, end);
                // A short one may only be in the way of a longer one that starts a little later.
                for (int later = i + 1; best.Length >= Shortest && best.Length < Good && later <= i + 8 && later + 8 <= end; later++) {
                    Piece other = find(later, end);
                    if (other.Length > best.Length + later - i + 4) { best = other; break; }
                }
                if (best.Length >= Shortest) {
                    pieces.Add(best);
                    i = best.To + best.Length;
                } else {
                    i++;
                }
            }
            found[block] = pieces;
        });
        List<Piece> all = found.SelectMany(p => p).ToList();
        GameData.Write(args[2], game, all);
        if (!GameData.Fill(args[2], rom).SequenceEqual(game)) {
            Console.Error.WriteLine("The game doesn't come back the same.");
            return 1;
        }
        if (args.Length > 3) {
            var map = new byte[game.Length];
            foreach (Piece p in all) for (int i = 0; i < p.Length; i++) map[p.To + i] = 1;
            File.WriteAllBytes(args[3], map);
        }
        Console.WriteLine("Taken out: {0:N0} of {1:N0} bytes, in {2:N0} pieces. game.dat is {3:N0} bytes.",
            all.Sum(p => (long) p.Length), game.Length, all.Count, new FileInfo(args[2]).Length);
        return 0;
    }

    /* Where the game keeps its data, as { start, end } in the file. The program itself stays as it is. */
    static IEnumerable<int[]> Sections(byte[] exe) {
        int pe = BitConverter.ToInt32(exe, 0x3C), table = pe + 24 + BitConverter.ToUInt16(exe, pe + 20);
        for (int i = 0; i < BitConverter.ToUInt16(exe, pe + 6); i++) {
            int at = table + i * 40;
            string name = System.Text.Encoding.ASCII.GetString(exe, at, 8).TrimEnd('\0');
            int size = Math.Min(BitConverter.ToInt32(exe, at + 8), BitConverter.ToInt32(exe, at + 16)), start = BitConverter.ToInt32(exe, at + 20);
            if (name == ".data" || name == ".rdata") yield return new[] { start, start + size };
        }
    }
}
