using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Media.Media3D;

/* Triangles that share a color and a picture. */
public sealed class Shape {
    public int Color;    // which of Mario's six colors
    public int Picture;  // its key in RomModel.Pictures, or 0 for none
    public readonly List<Point3D> Points = new List<Point3D>();
    public readonly List<Vector3D> Normals = new List<Vector3D>();
    public readonly List<Point> Places = new List<Point>(); // in the picture, 0 to 1
}

/* One of Mario's joints and what hangs on it. */
public sealed class Joint {
    public int Parent; // -1 for the first
    public Vector3D Offset;
    public readonly List<Shape> Shapes = new List<Shape>();
    public readonly List<Shape>[] Eyes = { new List<Shape>(), new List<Shape>(), new List<Shape>() }; // his head with open, half open and closed eyes
}

/* Mario and the coins, from the player's ROM. It's always the same ROM, so everything is at a known place in it. */
public sealed class RomModel {
    const int ModelAt = 0x114750, CoinsAt = 0x201410, SkeletonAt = 0x1279B0, MarioAt = SkeletonAt + 0x2DD4, AnimationsAt = 0x4EC000;
    const int CoinPictures = 0x5780, YellowCoin = 0x56C0, RedCoin = 0x5740;
    static readonly int[] Idle = { 0xC3, 0xC4, 0xC5 }; // looks left, right, and ahead
    public const int PictureSize = 32, CoinFrames = 4;

    readonly byte[] rom, model, coins;
    public readonly List<Joint> Joints = new List<Joint>();
    public readonly Dictionary<int, byte[]> Pictures = new Dictionary<int, byte[]>(); // blue, green, red, alpha
    public readonly byte[][] Colors = new byte[6][]; // Mario's own
    public readonly byte[][] CoinColors;             // yellow, red
    public int Frames { get { return Idle.Sum(a => Length(a)); } }

    public RomModel(Rom source) {
        rom = source.Data;
        model = Packed(source, ModelAt);
        coins = Packed(source, CoinsAt);
        for (int i = 0; i < 6; i++) Colors[i] = model.Skip(i * 24 + 8).Take(3).ToArray();
        CoinColors = new[] { YellowCoin, RedCoin }.Select(v => coins.Skip(v + 12).Take(3).ToArray()).ToArray();
        int at = MarioAt, child = 0;
        Walk(ref at, -1, true, false, ref child);
    }

    static byte[] Packed(Rom source, int start) { return source.Parts[source.Packed.FindIndex(p => p[0] == start) + 1]; }
    static int Half(byte[] d, int at) { return (short)(d[at] << 8 | d[at + 1]); }
    static int Word(byte[] d, int at) { return d[at] << 24 | d[at + 1] << 16 | d[at + 2] << 8 | d[at + 3]; }
    static int Address(byte[] d, int at) { return Word(d, at) & 0xFFFFFF; }

    /* The skeleton is a list of commands. Where it has a choice, Mario standing still is always the first,
       and only for his eyes the next two are wanted too. */
    void Walk(ref int at, int parent, bool wanted, bool choice, ref int child) {
        while (true) {
            int command = rom[at], joint = parent, start = at;
            if (command == 0x01 || command == 0x03) return;
            if (command == 0x05) { at += 4; return; }
            if (command == 0x02) { // goes on elsewhere, and comes back
                int there = SkeletonAt + Address(rom, at + 4);
                Walk(ref there, parent, wanted, choice, ref child);
                at += 8;
                continue;
            }
            bool draws = command == 0x15;
            bool use = wanted && (!choice || child == 0 || draws && child < 3);
            switch (command) {
                case 0x0B: at += 4; break;
                case 0x0D: case 0x0E: case 0x12: case 0x15: case 0x16: case 0x18: case 0x1D: at += 8; break;
                case 0x10: at += 16; use = false; break; // the wings of the wing cap
                case 0x13: case 0x1C: at += 12; break;
                default: throw new InvalidDataException("An unknown part in Mario's skeleton");
            }
            if (use && command == 0x13) {
                Joints.Add(new Joint { Parent = parent, Offset = new Vector3D(Half(rom, start + 2), Half(rom, start + 4), Half(rom, start + 6)) });
                joint = Joints.Count - 1;
                if (Word(rom, start + 8) != 0) Draw(Address(rom, start + 8), Joints[joint].Shapes);
            } else if (use && draws) {
                // The game draws only one of the eyes, so each starts from what came before them.
                if (child == 0) colorBefore = color;
                int after = color;
                if (choice) color = colorBefore;
                Draw(Address(rom, start + 4), choice ? Joints[parent].Eyes[child] : Joints[parent].Shapes);
                if (choice && child > 0) color = after;
            }
            child++;
            if (rom[at] == 0x04) {
                at += 4;
                int inside = 0;
                Walk(ref at, joint, use, command == 0x0E, ref inside);
            }
        }
    }

    // What the drawing commands have set so far. It carries over from one part to the next.
    readonly int[] corners = new int[16];
    int color, colorBefore, picture, image;
    double across, down;

    void Draw(int at, List<Shape> shapes) {
        for (; ; at += 8) {
            switch (model[at]) {
                case 0xB8: return;
                case 0x06:
                    Draw(Address(model, at + 4), shapes);
                    if (model[at + 1] == 1) return; // goes on there, without coming back
                    break;
                case 0x03: // a light, and with it the color
                    if (model[at + 1] == 0x86) color = Address(model, at + 4) / 24;
                    break;
                case 0x04:
                    for (int i = 0; i <= model[at + 1] >> 4; i++) corners[(model[at + 1] & 15) + i] = Address(model, at + 4) + i * 16;
                    break;
                case 0xBB:
                    picture = model[at + 3];
                    across = (Half(model, at + 4) & 0xFFFF) / 65536.0;
                    down = (Half(model, at + 6) & 0xFFFF) / 65536.0;
                    break;
                case 0xFD: image = Address(model, at + 4); break;
                case 0xBF: Triangle(at, shapes); break;
            }
        }
    }

    void Triangle(int at, List<Shape> shapes) {
        int key = picture == 0 ? 0 : image;
        if (key != 0 && !Pictures.ContainsKey(key)) Pictures[key] = Picture(key);
        Shape shape = shapes.LastOrDefault();
        if (shape == null || shape.Color != color || shape.Picture != key) shapes.Add(shape = new Shape { Color = color, Picture = key });
        for (int i = 0; i < 3; i++) {
            int v = corners[model[at + 5 + i] / 10];
            shape.Points.Add(new Point3D(Half(model, v), Half(model, v + 2), Half(model, v + 4)));
            shape.Places.Add(new Point(Half(model, v + 8) * across / 32 / PictureSize, Half(model, v + 10) * down / 32 / PictureSize));
            shape.Normals.Add(new Vector3D((sbyte)model[v + 12], (sbyte)model[v + 13], (sbyte)model[v + 14]));
        }
    }

    byte[] Picture(int from) {
        var p = new byte[PictureSize * PictureSize * 4];
        for (int i = 0; i < p.Length / 4; i++) {
            int texel = Half(model, from + i * 2);
            for (int c = 0; c < 3; c++) p[i * 4 + c] = (byte)((texel >> (1 + c * 5) & 31) * 255 / 31);
            p[i * 4 + 3] = (byte)((texel & 1) * 255);
        }
        return p;
    }

    /* A coin at one moment of its turn, in any color. */
    public byte[] Coin(int frame, byte[] tint) {
        var p = new byte[PictureSize * PictureSize * 4];
        for (int i = 0, from = CoinPictures + frame * 2048; i < p.Length; i += 4, from += 2) {
            for (int c = 0; c < 3; c++) p[i + c] = (byte)(coins[from] * tint[2 - c] / 255);
            p[i + 3] = coins[from + 1];
        }
        return p;
    }

    int Animation(int number) { return AnimationsAt + Word(rom, AnimationsAt + 8 + number * 8); }
    int Length(int number) { return Half(rom, Animation(number) + 8); }

    /* How far each joint is turned, some way into Mario's idling, and where the first one is. */
    public int[][] Turns(int frame, out Vector3D move) {
        int i = 0;
        for (frame %= Frames; frame >= Length(Idle[i]); i++) frame -= Length(Idle[i]);
        int start = Animation(Idle[i]), index = start + Word(rom, start + 16), values = start + Word(rom, start + 12), divisor = Half(rom, start + 2);
        Func<int> next = () => {
            int count = Half(rom, index) & 0xFFFF, first = Half(rom, index + 2) & 0xFFFF;
            index += 4;
            return Half(rom, values + (first + Math.Min(frame, count - 1)) * 2);
        };
        double scale = divisor == 0 ? 1 : 189.0 / divisor; // how high Mario's middle is
        move = new Vector3D(next() * scale, next() * scale, next() * scale);
        return Joints.Select(j => new[] { next(), next(), next() }).ToArray();
    }

    public Matrix3D[] Pose(int frame) {
        Vector3D move;
        int[][] turns = Turns(frame, out move);
        var pose = new Matrix3D[Joints.Count];
        for (int j = 0; j < pose.Length; j++) {
            Matrix3D m = Turn(turns[j][0], turns[j][1], turns[j][2], Joints[j].Offset + (j == 0 ? move : new Vector3D()));
            pose[j] = Joints[j].Parent < 0 ? m : m * pose[Joints[j].Parent];
        }
        return pose;
    }

    public static Matrix3D Turn(int x, int y, int z, Vector3D move) {
        const double unit = Math.PI / 32768;
        double sx = Math.Sin(x * unit), cx = Math.Cos(x * unit), sy = Math.Sin(y * unit), cy = Math.Cos(y * unit), sz = Math.Sin(z * unit), cz = Math.Cos(z * unit);
        return new Matrix3D(cy * cz, cy * sz, -sy, 0,
                            sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy, 0,
                            cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy, 0,
                            move.X, move.Y, move.Z, 1);
    }
}
