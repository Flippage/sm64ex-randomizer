using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Media.Media3D;

/* How a surface uses its picture: not at all, shaded like its color, or on top of its color and not shaded. */
public enum Use { None, Shaded, Over }

/* Triangles that are drawn the same way. */
public sealed class Surface {
    public int Color; // red, green, blue
    public Use Use;
    public BitmapSource Picture;
    public int Mirror, Clamp; // 1 for across, 2 for down
    public bool SeeThrough, Cut, TwoSided; // cut: a dot is there or it isn't
    public readonly List<int> Corners = new List<int>(); // in Drawing.Points, three for each triangle
    public readonly List<Point> Places = new List<Point>(); // in the picture, 0 to 1
}

/* A character with its eyes one way. */
public sealed class Drawing {
    internal struct Corner { public int Bone, Before; public Point3D At; public Vector3D Normal; public double Pull; public double Across, Down; public int Color; }
    internal readonly List<Corner> Corners = new List<Corner>();
    public readonly List<Surface> Surfaces = new List<Surface>();
    public Point3D[] Points = new Point3D[0];
    public Vector3D[] Normals = new Vector3D[0];

    /* Puts every corner where its bones are. One that is pulled starts from where the bone before put it. */
    public void Move(Matrix3D[] bones) {
        if (Points.Length != Corners.Count) {
            Points = new Point3D[Corners.Count];
            Normals = new Vector3D[Corners.Count];
        }
        for (int i = 0; i < Points.Length; i++) {
            Corner c = Corners[i];
            Point3D p = bones[c.Bone].Transform(c.At);
            Vector3D n = bones[c.Bone].Transform(c.Normal);
            if (n.LengthSquared > 0) n.Normalize();
            if (c.Before >= 0) {
                p = Points[c.Before] + (p - Points[c.Before]) * c.Pull;
                n = Normals[c.Before] + (n - Normals[c.Before]) * c.Pull;
            }
            Points[i] = p;
            Normals[i] = n;
        }
    }
}

/* A character's model, read from its _geo.bin and drawn by the same steps as in the game: see rando_character.c and
 * gfx_pc.c. Files come from strangers. Whatever is wrong with one, it's an InvalidDataException. */
public sealed class CharacterModel {
    const int PackedMax = 16 << 20, UnpackedMax = 64 << 20, PictureMax = 4096, PictureKept = 512, TrianglesMax = 200000, CornersMax = 1000000, SurfacesMax = 1500, ItemsMax = 4096, PixelsMax = 64 << 20;
    const uint Function = 0x434E5546, Pointer = 0x52544E50, SamePicture = 0x52584554;
    const string UsualColors = "0000FFFF0000FFFFFF721C0E730600FEC179FF0000FF0000";

    struct Value { public uint Number; public int Does; public Item To; public int Part; } // Does is a function's number, or -1
    sealed class Item { public int Kind, At, Count; public string Name; public uint[] First; public Value[] Values; public BitmapSource Picture; public bool Tried; }

    /* A part of the tree. */
    sealed class Node { public int Command, Does = -1, Layer, Low, High; public Item List; public Matrix3D Own = Matrix3D.Identity; public Vector3D Offset; public readonly List<Node> Inside = new List<Node>(); }

    struct Bone { public int Parent, Animated; public Matrix3D Own; public Vector3D Offset; }
    struct Task { public Item List; public int Layer, Bone; }

    public Drawing[] Eyes; // one, or with open, half open and closed eyes

    readonly byte[] data;
    readonly int[] partColors;
    readonly Dictionary<string, Item> items = new Dictionary<string, Item>();
    readonly List<Bone> bones = new List<Bone>();
    int at, nodes, steps, found;
    long decoded;

    public static CharacterModel Read(byte[] file, string colors) {
        try {
            return new CharacterModel(file, colors);
        } catch (InvalidDataException) {
            throw;
        } catch (Exception e) { // reading past an end, a picture that is no picture, and so on
            throw new InvalidDataException("This character is broken.", e);
        }
    }

    CharacterModel(byte[] file, string colors) {
        if (file.Length < 18 || file.Length >= PackedMax || Encoding.ASCII.GetString(file, 0, 8) != "DYNOSBIN") throw new InvalidDataException("This isn't a character.");
        ulong size = BitConverter.ToUInt64(file, 8);
        if (size == 0 || size > UnpackedMax) throw new InvalidDataException("This character is too big.");
        data = new byte[size];
        using (var from = new DeflateStream(new MemoryStream(file, 18, file.Length - 18), CompressionMode.Decompress)) {
            for (int got; at < data.Length; at += got) if ((got = from.Read(data, at, data.Length - at)) == 0) throw new InvalidDataException("This character is cut short.");
        }
        if (colors.Length != UsualColors.Length) colors = UsualColors;
        partColors = Enumerable.Range(0, 8).Select(i => Convert.ToInt32(colors.Substring(i * 6, 6), 16)).ToArray();

        at = 0;
        Item last = null;
        while (at < data.Length) last = ReadItem();
        if (last == null || last.Kind != 5) throw new InvalidDataException("There's no model in it.");
        foreach (Item item in items.Values.Where(i => i.Kind >= 4)) ReadValues(item);
        var top = new Node();
        Grow(last, new List<Node> { top }, 0, 0x01);
        bones.Add(new Bone { Parent = -1, Animated = -1, Own = Matrix3D.Identity });
        bool blinks = false;
        var tasks = new List<Task>[3];
        for (int eyes = 0; eyes < 3; eyes++) {
            tasks[eyes] = new List<Task>();
            int animated = 0;
            Hang(top, 0, eyes, tasks[eyes], ref animated, ref blinks);
        }
        Eyes = tasks.Take(blinks ? 3 : 1).Select(Draw).ToArray();
        if (Eyes[0].Surfaces.Count == 0) throw new InvalidDataException("There's nothing to see of it.");
    }

    uint ReadNumber() { at += 4; return BitConverter.ToUInt32(data, at - 4); }
    string ReadName() { int length = data[at++]; at += length; return Encoding.UTF8.GetString(data, at - length, length); }
    int Half(int from) { return BitConverter.ToInt16(data, from); }

    void Skip(long length) {
        if (length < 0 || length > data.Length - at) throw new InvalidDataException("This character is cut short.");
        at += (int)length;
    }

    /* First only where everything is, since anything can point at anything. */
    Item ReadItem() {
        if (++found > ItemsMax) throw new InvalidDataException("It's too big.");
        var item = new Item { Kind = data[at++], Name = ReadName(), At = at };
        if (item.Kind == 1) {
            Skip(24);
        } else if (item.Kind == 2) {
            uint length = ReadNumber();
            if (length == SamePicture) ReadName();
            else Skip(length);
        } else if (item.Kind >= 3 && item.Kind <= 5) {
            uint count = ReadNumber();
            if (count == 0 || count > data.Length) throw new InvalidDataException("This character is cut short.");
            item.Count = (int)count;
            item.At = at;
            if (item.Kind == 3) Skip(count * 16L);
            else for (uint i = 0; i < count; i++) {
                if (item.Kind == 4) Skip(4);
                uint v = ReadNumber();
                if (v == Function) Skip(4);
                if (v == Pointer) { ReadName(); Skip(4); }
            }
        } else {
            throw new InvalidDataException("It has parts the game can't use.");
        }
        if (!items.ContainsKey(item.Name)) items[item.Name] = item; // the first one counts, as in the game
        return item;
    }

    void ReadValues(Item item) {
        at = item.At;
        item.Values = new Value[item.Count];
        if (item.Kind == 4) item.First = new uint[item.Count];
        for (int i = 0; i < item.Count; i++) {
            if (item.Kind == 4) item.First[i] = ReadNumber();
            var v = new Value { Number = ReadNumber(), Does = -1 };
            if (v.Number == Function) v.Does = (int)ReadNumber();
            if (v.Number == Pointer && !items.TryGetValue(ReadName(), out v.To)) throw new InvalidDataException("Part of it is missing.");
            if (v.Number == Pointer) v.Part = (int)ReadNumber();
            item.Values[i] = v;
        }
    }

    static short Low(uint v) { return (short)v; }
    static short High(uint v) { return (short)(v >> 16); }

    /* The tree is a list of commands: rando_character.c has their sizes. `open` ends with the part that new ones go in,
       and `end` is the command that a piece has to end with. */
    void Grow(Item item, List<Node> open, int calls, int end) {
        if (item.Kind != 5 || calls > 6) throw new InvalidDataException("Its parts don't fit together.");
        for (int i = 0; ;) {
            uint w = item.Values[i].Number;
            int command = (int)(w & 0xFF), options = (int)(w >> 8 & 0xFF), kept = open.Count;
            Func<int, uint> number = n => item.Values[i + n].Number;
            if (++steps > 20000) throw new InvalidDataException("It's too big.");
            switch (command) {
                case 0x01: case 0x03:
                    if (command != end) throw new InvalidDataException("Its parts don't fit together.");
                    return;
                case 0x00: case 0x02:
                    if (item.Values[i + 1].To == null) throw new InvalidDataException("It points at the wrong thing.");
                    Grow(item.Values[i + 1].To, open, calls + 1, command == 0x02 ? 0x03 : 0x01);
                    if (open.Count > kept) open.RemoveRange(kept, open.Count - kept);
                    i += 2;
                    continue;
                case 0x04:
                    Node into = open[open.Count - 1].Inside.LastOrDefault();
                    if (into == null || open.Count > 30) throw new InvalidDataException("Its parts don't fit together.");
                    open.Add(into);
                    i++;
                    continue;
                case 0x05:
                    if (open.Count < 2) throw new InvalidDataException("Its parts don't fit together.");
                    open.RemoveAt(open.Count - 1);
                    i++;
                    continue;
                case 0x07: i++; continue;
                case 0x1A: case 0x1E: i += 2; continue;
                case 0x1F: i += 4; continue;
            }
            var node = new Node { Command = command };
            int list = -1;
            switch (command) {
                case 0x0B: case 0x20: i++; break;
                case 0x16: i += 2; break;
                case 0x0D: node.Low = Low(number(1)); node.High = High(number(1)); i += 2; break;
                case 0x0E: case 0x18: node.Does = item.Values[i + 1].Does; i += 2; break;
                case 0x1C: i += 3; break;
                case 0x10: {
                    int kind = options >> 4 & 7;
                    if (kind == 0) { node.Own = Turned(High(number(2)), Low(number(3)), High(number(3)), Low(number(1)), High(number(1)), Low(number(2))); i += 4; }
                    else if (kind == 1) { node.Own = Turned(0, 0, 0, High(w), Low(number(1)), High(number(1))); i += 2; }
                    else if (kind == 2) { node.Own = Turned(High(w), Low(number(1)), High(number(1)), 0, 0, 0); i += 2; }
                    else if (kind == 3) { node.Own = Turned(0, High(w), 0, 0, 0, 0); i++; }
                    else throw new InvalidDataException("It has parts the game can't use.");
                    if ((options & 0x80) != 0) list = i++;
                    break;
                }
                case 0x11: case 0x14: node.Own = Turned(0, 0, 0, High(w), Low(number(1)), High(number(1))); i += 2; if ((options & 0x80) != 0) list = i++; break;
                case 0x12: node.Own = Turned(High(w), Low(number(1)), High(number(1)), 0, 0, 0); i += 2; if ((options & 0x80) != 0) list = i++; break;
                case 0x1D: { double size = number(1) / 65536.0; node.Own.Scale(new Vector3D(size, size, size)); i += 2; if ((options & 0x80) != 0) list = i++; break; }
                case 0x13: node.Offset = new Vector3D(High(w), Low(number(1)), High(number(1))); list = i + 2; i += 3; break;
                case 0x15: list = i + 1; i += 2; break;
                default: throw new InvalidDataException("It has parts the game can't use.");
            }
            if (list >= 0) {
                node.Layer = command == 0x13 || command == 0x15 ? options : options & 15;
                node.List = item.Values[list].To;
            }
            if (++nodes > 4000) throw new InvalidDataException("It's too big.");
            open[open.Count - 1].Inside.Add(node);
        }
    }

    /* As mtxf_rotate_zxy_and_translate, from degrees. */
    static Matrix3D Turned(int x, int y, int z, double toX, double toY, double toZ) {
        const double unit = Math.PI / 180;
        double sx = Math.Sin(x * unit), cx = Math.Cos(x * unit), sy = Math.Sin(y * unit), cy = Math.Cos(y * unit), sz = Math.Sin(z * unit), cz = Math.Cos(z * unit);
        return new Matrix3D(cy * cz + sx * sy * sz, cx * sz, -sy * cz + sx * cy * sz, 0,
                            -cy * sz + sx * sy * cz, cx * cz, sy * sz + sx * cy * cz, 0,
                            cx * sy, -sx, cx * cy, 0,
                            toX, toY, toZ, 1);
    }

    /* What there is to draw when he stands still with his cap on, and the bone for each. */
    void Hang(Node node, int bone, int eyes, List<Task> tasks, ref int animated, ref bool blinks) {
        if (node.Command == 0x13 || node.Command >= 0x10 && node.Command <= 0x14 || node.Command == 0x1D) {
            bones.Add(new Bone { Parent = bone, Own = node.Own, Offset = node.Offset, Animated = node.Command == 0x13 ? animated++ : -1 });
            bone = bones.Count - 1;
        }
        if (node.List != null) tasks.Add(new Task { List = node.List, Layer = node.Layer, Bone = bone });
        if (node.Command == 0x0D && !(node.Low <= 0 && node.High > 0)) return;
        if (node.Command == 0x0E) {
            blinks |= node.Does == 2;
            if (node.Inside.Count > 0) Hang(node.Inside[(node.Does == 2 ? eyes : 0) % node.Inside.Count], bone, eyes, tasks, ref animated, ref blinks);
            return;
        }
        bool cap = node.Inside.Any(n => n.Command == 0x0E && n.Does == 8);
        foreach (Node n in node.Inside) if (!(cap && n.Command == 0x10)) Hang(n, bone, eyes, tasks, ref animated, ref blinks); // the wings
    }

    /* Where the bones are when the animated ones turn like this. `move` is for the first. */
    public Matrix3D[] Pose(Vector3D move, int[][] turns) {
        var pose = new Matrix3D[bones.Count];
        for (int i = 0; i < pose.Length; i++) {
            Bone b = bones[i];
            Matrix3D own = b.Own;
            if (b.Animated >= 0) {
                int[] t = b.Animated < turns.Length ? turns[b.Animated] : new[] { 0, 0, 0 };
                own = RomModel.Turn(t[0], t[1], t[2], b.Offset + (b.Animated == 0 ? move : new Vector3D()));
            }
            pose[i] = b.Parent < 0 ? own : own * pose[b.Parent];
        }
        return pose;
    }

    // What the drawing commands have set so far. As in the game it carries over from one list to the next.
    sealed class State {
        public readonly int[] Loaded = new int[64], Kept = new int[16];
        public int Bone, Layer, Color = 0xFFFFFF, Tile, Mirror, Clamp;
        public bool Pulls;
        public uint Modes = 0x20400; // lit, with the backs hidden
        public uint Mix0, Mix1;
        public double Across = 1, Down = 1, Left, Top, Width = 32, Height = 32;
        public Item Next;
        public readonly Item[] Pictures = new Item[2];
        public int Triangles, Steps;
        public Drawing Out;
        public Dictionary<string, Surface> Surfaces = new Dictionary<string, Surface>();
    }

    Drawing Draw(List<Task> tasks) {
        var s = new State { Out = new Drawing() };
        for (int i = 0; i < 64; i++) s.Loaded[i] = -1;
        foreach (Task task in tasks.OrderBy(t => t.Layer)) { // which keeps their order within a layer
            s.Bone = task.Bone;
            s.Layer = task.Layer;
            s.Pulls = false;
            Run(task.List, s, 0);
        }
        s.Out.Surfaces.AddRange(s.Surfaces.Values.OrderBy(f => f.SeeThrough));
        return s.Out;
    }

    void Run(Item list, State s, int calls) {
        if (list.Kind != 4 || calls > 16) throw new InvalidDataException("It draws itself.");
        for (int i = 0; ; i++) {
            uint a = list.First[i], b = list.Values[i].Number;
            Item to = list.Values[i].To;
            if (++s.Steps > 1000000) throw new InvalidDataException("It's too big.");
            switch (a >> 24) {
                case 0xDF: return;
                case 0xDE:
                    if (to == null) throw new InvalidDataException("It points at the wrong thing.");
                    Run(to, s, calls + 1);
                    if ((a >> 16 & 0xFF) == 1) return;
                    break;
                case 0x00: // a bone
                    if ((b & 0xFFFFFE00) != 0x424F4E00) break;
                    if ((b & 0x100) == 0) s.Kept[b & 15] = s.Bone;
                    else { s.Bone = s.Kept[b & 15]; s.Pulls = true; }
                    break;
                case 0x01: Load(to, list.Values[i].Part, (int)(a >> 12 & 0xFF), (int)(a >> 1 & 0x7F), s); break;
                case 0x05: Triangle(a, s); break;
                case 0x06: Triangle(a, s); Triangle(b, s); break;
                case 0xD2: { // one of the eight colors that packs leave to the game
                    int from = (int)(a >> 16 & 0xFF) / 3 - 4;
                    if (from >= 0 && from % 2 == 0 && from / 2 < 8) s.Color = partColors[from / 2];
                    break;
                }
                case 0xDC:
                    if (to != null && to.Kind == 1 && list.Values[i].Part == 1) s.Color = data[to.At + 8] << 16 | data[to.At + 9] << 8 | data[to.At + 10];
                    break;
                case 0xD7: s.Across = (b >> 16) / 65536.0; s.Down = (b & 0xFFFF) / 65536.0; break;
                case 0xD9: s.Modes = s.Modes & (a | 0xFF000000) | b; break;
                case 0xFC: s.Mix0 = a; s.Mix1 = b; break;
                case 0xFD: s.Next = to; break;
                case 0xF5:
                    if ((b >> 24 & 7) >= 5) s.Tile = (a & 0x1FF) == 0 ? 0 : 1; // where the next picture goes
                    else if ((b >> 24 & 7) == 0) { s.Mirror = (int)(b >> 8 & 1 | (b >> 18 & 1) << 1); s.Clamp = (int)(b >> 9 & 1 | (b >> 19 & 1) << 1); }
                    break;
                case 0xF3: case 0xF4: s.Pictures[s.Tile] = s.Next; break;
                case 0xF2:
                    if ((b >> 24 & 7) != 0) break;
                    s.Left = (a >> 12 & 0xFFF) / 4.0; s.Top = (a & 0xFFF) / 4.0;
                    s.Width = Math.Max(0.25, (b >> 12 & 0xFFF) / 4.0 + 1 - s.Left); s.Height = Math.Max(0.25, (b & 0xFFF) / 4.0 + 1 - s.Top);
                    break;
            }
        }
    }

    void Load(Item from, int first, int count, int end, State s) {
        if (from == null || from.Kind != 3 || first < 0 || first + count > from.Count || end > 64 || count > end || s.Out.Corners.Count > CornersMax) throw new InvalidDataException("Its corners don't add up.");
        for (int i = 0; i < count; i++) {
            int v = from.At + (first + i) * 16, to = end - count + i;
            double pull = s.Pulls ? (ushort)Half(v + 6) / 65535.0 : 0;
            s.Out.Corners.Add(new Drawing.Corner {
                Bone = s.Bone, At = new Point3D(Half(v), Half(v + 2), Half(v + 4)), Normal = new Vector3D((sbyte)data[v + 12], (sbyte)data[v + 13], (sbyte)data[v + 14]),
                Before = pull > 0 ? s.Loaded[to] : -1, Pull = pull, Color = data[v + 12] << 16 | data[v + 13] << 8 | data[v + 14],
                Across = Math.Floor(Half(v + 8) * s.Across) / 32, Down = Math.Floor(Half(v + 10) * s.Down) / 32
            });
            s.Loaded[to] = s.Out.Corners.Count - 1;
        }
    }

    void Triangle(uint which, State s) {
        if (++s.Triangles > TrianglesMax) throw new InvalidDataException("It's too big.");
        int[] corners = { s.Loaded[(which >> 16 & 0xFF) / 2], s.Loaded[(which >> 8 & 0xFF) / 2], s.Loaded[(which & 0xFF) / 2] };
        if (corners.Any(c => c < 0)) throw new InvalidDataException("Its corners don't add up.");
        Use use = PictureUse(s);
        BitmapSource picture = use == Use.None ? null : Picture(s.Pictures[0], 0);
        if (picture == null) use = Use.None;
        bool lit = (s.Modes & 0x20000) != 0, twoSided = (s.Modes & 0x400) == 0;
        int color = lit ? s.Color : s.Out.Corners[corners[0]].Color, mirror = use == Use.None ? 0 : s.Mirror, clamp = use == Use.None ? 0 : s.Clamp;
        string key = use + " " + color + " " + twoSided + " " + Math.Min(s.Layer, 5) + (use == Use.None ? "" : " " + mirror + " " + clamp + " " + s.Pictures[0].Name);
        Surface to;
        if (!s.Surfaces.TryGetValue(key, out to)) {
            if (s.Surfaces.Count == SurfacesMax) throw new InvalidDataException("It's too big.");
            s.Surfaces[key] = to = new Surface { Color = color, Use = use, Picture = picture, Mirror = mirror, Clamp = clamp, TwoSided = twoSided, SeeThrough = s.Layer >= 4, Cut = s.Layer == 4 };
        }
        to.Corners.AddRange(corners);
        foreach (int c in corners) { // half a dot more, as the game does for smooth pictures
            Drawing.Corner corner = s.Out.Corners[c];
            to.Places.Add(new Point((corner.Across - s.Left + 0.5) / s.Width, (corner.Down - s.Top + 0.5) / s.Height));
        }
    }

    /* The game mixes (a - b) * c + d. */
    static Use PictureUse(State s) {
        uint a = s.Mix0 >> 20 & 15, c = s.Mix0 >> 15 & 31, b = s.Mix1 >> 28, d = s.Mix1 >> 15 & 7;
        const int texel = 1, texelAlpha = 8;
        if (c == texelAlpha && a == texel) return Use.Over;
        return a == texel || b == texel || c == texel || d == texel ? Use.Shaded : Use.None;
    }

    BitmapSource Picture(Item item, int calls) {
        if (item == null || item.Kind != 2) return null;
        if (item.Tried) return item.Picture;
        item.Tried = true;
        uint length = BitConverter.ToUInt32(data, item.At);
        if (length == 0) return null;
        if (length == SamePicture) {
            at = item.At + 4;
            Item same;
            return item.Picture = calls < 8 && items.TryGetValue(ReadName(), out same) ? Picture(same, calls + 1) : null;
        }
        var from = new PngBitmapDecoder(new MemoryStream(data, item.At + 4, (int)length), BitmapCreateOptions.PreservePixelFormat | BitmapCreateOptions.DelayCreation, BitmapCacheOption.None);
        BitmapSource picture = from.Frames[0];
        if (picture.PixelWidth > PictureMax || picture.PixelHeight > PictureMax) throw new InvalidDataException("A picture is too big.");
        if ((decoded += (long)picture.PixelWidth * picture.PixelHeight) > PixelsMax) throw new InvalidDataException("Its pictures are too big.");
        if (picture.PixelWidth > PictureKept || picture.PixelHeight > PictureKept)
            picture = new TransformedBitmap(picture, new ScaleTransform(Math.Min(1.0, (double)PictureKept / picture.PixelWidth), Math.Min(1.0, (double)PictureKept / picture.PixelHeight)));
        picture = new FormatConvertedBitmap(picture, PixelFormats.Bgra32, null, 0);
        var pixels = new byte[picture.PixelWidth * picture.PixelHeight * 4];
        picture.CopyPixels(pixels, picture.PixelWidth * 4, 0);
        item.Picture = BitmapSource.Create(picture.PixelWidth, picture.PixelHeight, 96, 96, PixelFormats.Bgra32, null, pixels, picture.PixelWidth * 4);
        item.Picture.Freeze(); // so the window can use it
        return item.Picture;
    }
}
