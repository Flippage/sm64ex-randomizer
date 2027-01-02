using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Media.Media3D;
using System.Windows.Threading;

/* What a character's surfaces are painted with. It can be made on any thread. */
sealed class Paints {
    const long PixelsMax = 32 << 20;
    public readonly Dictionary<Surface, Material> Of = new Dictionary<Surface, Material>();
    readonly Dictionary<string, ImageBrush> brushes = new Dictionary<string, ImageBrush>();
    readonly List<BitmapSource> pictures = new List<BitmapSource>();
    long pixels;

    public Paints(CharacterModel character) {
        foreach (Surface s in character.Eyes.SelectMany(e => e.Surfaces)) {
            Material m = Paint(s);
            m.Freeze();
            Of[s] = m;
        }
    }

    Material Paint(Surface s) {
        Color color = Color.FromRgb((byte)(s.Color >> 16), (byte)(s.Color >> 8), (byte)s.Color);
        var plain = new DiffuseMaterial(new SolidColorBrush(color));
        if (s.Use == Use.None) return plain;
        if (s.Use == Use.Over) return new MaterialGroup { Children = { plain, new DiffuseMaterial(Brush(s, "black", i => 0, a => a)), new EmissiveMaterial(Brush(s, "lit", c => c, a => a)) } };
        ImageBrush brush = !s.SeeThrough ? Brush(s, "solid", c => c, a => 255) : s.Cut ? Brush(s, "cut", c => c, a => a > 76 ? 255 : 0) : Brush(s, "clear", c => c, a => a);
        return new DiffuseMaterial(brush) { Color = color };
    }

    /* A picture that repeats, or goes on with its outermost dots. */
    ImageBrush Brush(Surface s, string how, Func<int, int> shade, Func<int, int> cover) {
        const double over = 0.02; // less than this past an edge isn't seen
        bool across = (s.Clamp & 1) != 0 && s.Places.Any(p => p.X < -over || p.X > 1 + over), down = (s.Clamp & 2) != 0 && s.Places.Any(p => p.Y < -over || p.Y > 1 + over);
        bool flipX = (s.Mirror & 1) != 0 && !across, flipY = (s.Mirror & 2) != 0 && !down;
        if (!pictures.Contains(s.Picture)) pictures.Add(s.Picture);
        string key = pictures.IndexOf(s.Picture) + " " + how + " " + across + down + flipX + flipY;
        ImageBrush brush;
        if (brushes.TryGetValue(key, out brush)) return brush;
        int wide = s.Picture.PixelWidth, high = s.Picture.PixelHeight;
        if ((pixels += (long)wide * high * (across ? 3 : 1) * (down ? 3 : 1)) > PixelsMax) throw new InvalidDataException("Its pictures are too big.");
        var dots = new byte[wide * high * 4];
        s.Picture.CopyPixels(dots, wide * 4, 0);
        for (int i = 0; i < dots.Length; i++) dots[i] = (byte)(i % 4 == 3 ? cover(dots[i]) : shade(dots[i]));
        brush = Stretched(dots, wide, high, across, down);
        brush.TileMode = flipX ? flipY ? TileMode.FlipXY : TileMode.FlipX : flipY ? TileMode.FlipY : TileMode.Tile;
        brush.Freeze();
        return brushes[key] = brush;
    }

    /* Past its edges a picture goes on with its outermost dots, as on the N64. */
    public static ImageBrush Stretched(byte[] picture, int width, int height, bool across, bool down) {
        int wide = across ? 3 * width : width, high = down ? 3 * height : height, left = across ? width : 0, top = down ? height : 0;
        var all = new byte[wide * high * 4];
        for (int i = 0; i < wide * high; i++) {
            int x = Math.Max(0, Math.Min(width - 1, i % wide - left)), y = Math.Max(0, Math.Min(height - 1, i / wide - top));
            Buffer.BlockCopy(picture, (y * width + x) * 4, all, i * 4, 4);
        }
        return new ImageBrush(Preview.Bitmap(all, wide, high)) { ViewportUnits = BrushMappingMode.Absolute, Viewport = new Rect(across ? -1 : 0, down ? -1 : 0, across ? 3 : 1, down ? 3 : 1) };
    }
}

/* Mario and the coins as the run on screen will color them, or another character. Drawn with the player's ROM. */
sealed class Preview {
    readonly Viewport3D view;
    readonly Image coin, redCoin;
    readonly SolidColorBrush[] brushes = Enumerable.Range(0, 6).Select(i => new SolidColorBrush()).ToArray();
    readonly DispatcherTimer timer = new DispatcherTimer(DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(33) }; // the game's own pace
    RomModel model;
    MatrixTransform3D[] joints;
    ModelVisual3D body, head;
    Model3DGroup mario;
    Model3DGroup[] eyes;
    Camera marioCamera;
    Vector3D back; // from him to whoever looks
    CharacterModel character; // instead of Mario, or null
    Paints paints;
    MeshGeometry3D[][] skin;  // its surfaces, for each kind of eyes
    Model3DGroup[] skins;
    readonly BitmapSource[][] coins = new BitmapSource[2][];
    int tick;

    public Preview(Viewport3D view, Image coin, Image redCoin) {
        this.view = view;
        this.coin = coin;
        this.redCoin = redCoin;
        timer.Tick += (s, e) => { tick++; Pose(); };
    }

    public bool IsLoaded { get { return model != null; } }

    public void Load(RomModel from) {
        CharacterModel who = character; // it can be here before the ROM is
        character = null;
        model = from;
        view.Children.Clear();
        // The game's light: half everywhere, the rest from behind, above and to the right of whoever looks.
        back = new Vector3D(-0.42, 0.12, 1);
        back.Normalize();
        Vector3D right = Vector3D.CrossProduct(new Vector3D(0, 1, 0), back);
        right.Normalize();
        view.Children.Add(new ModelVisual3D { Content = new AmbientLight(Color.FromRgb(127, 127, 127)) });
        view.Children.Add(new ModelVisual3D { Content = new DirectionalLight(Colors.White, -(right + back + Vector3D.CrossProduct(back, right))) });

        var pictures = model.Pictures.ToDictionary(p => p.Key, p => Painted(p.Value));
        mario = new Model3DGroup();
        joints = model.Joints.Select(j => new MatrixTransform3D()).ToArray();
        for (int j = 0; j < joints.Length; j++) {
            Joint joint = model.Joints[j];
            mario.Children.Add(Solid(joint.Shapes, pictures, joints[j]));
            if (joint.Eyes[0].Count == 0) continue;
            MatrixTransform3D place = joints[j];
            eyes = joint.Eyes.Select(e => Solid(e, pictures, place)).ToArray();
        }
        view.Children.Add(body = new ModelVisual3D());
        view.Children.Add(head = new ModelVisual3D());
        Pose();
        // Stand back far enough to fit him, a little to the side.
        Rect3D size = mario.Bounds;
        size.Union(eyes[0].Bounds);
        var middle = new Point3D(size.X + size.SizeX / 2, size.Y + size.SizeY / 2, 0);
        marioCamera = Camera(middle, size.SizeY * 3.22);
        Play(who, paints);
    }

    Camera Camera(Point3D middle, double away) { return new PerspectiveCamera(middle + back * away, -back, new Vector3D(0, 1, 0), 15) { NearPlaneDistance = away / 100 }; }

    /* Shows this character, or Mario for null. False if there's nothing to see of it. */
    public bool Play(CharacterModel who, Paints with) {
        character = who;
        paints = with;
        if (model == null) return true; // Load comes back to it
        Camera camera = marioCamera;
        if (who != null) {
            skin = who.Eyes.Select(e => e.Surfaces.Select(s => new MeshGeometry3D {
                TextureCoordinates = new PointCollection(s.Places), TriangleIndices = Sides(s),
                Positions = new Point3DCollection(s.Corners.Select(c => new Point3D())), Normals = new Vector3DCollection(s.Corners.Select(c => new Vector3D()))
            }).ToArray()).ToArray();
            skins = who.Eyes.Select((e, i) => new Model3DGroup { Children = new Model3DCollection(e.Surfaces.Select((s, n) => new GeometryModel3D(skin[i][n], paints.Of[s]))) }).ToArray();
            // Room for all he does, seen from where he's looked at.
            Vector3D up = new Vector3D(0, 1, 0), right = Vector3D.CrossProduct(up, back);
            right.Normalize();
            double low = double.MaxValue, high = double.MinValue, side = 0;
            for (int i = 0; i < 12; i++) {
                who.Eyes[0].Move(Bones(model.Frames * i / 12));
                foreach (Surface s in who.Eyes[0].Surfaces) foreach (int c in s.Corners) {
                    var p = (Vector3D)who.Eyes[0].Points[c];
                    low = Math.Min(low, p.Y);
                    high = Math.Max(high, p.Y);
                    side = Math.Max(side, Math.Abs(Vector3D.DotProduct(p, right)));
                }
            }
            double away = Math.Max((high - low) * 3.22, side * 8.1);
            if (away > 0.01 && away < 1e6) camera = Camera(new Point3D(0, (low + high) / 2, 0), away);
            else character = null;
        }
        view.Camera = camera;
        body.Content = character == null ? mario : null;
        Pose();
        return character == who;
    }

    static Int32Collection Sides(Surface s) {
        var all = new List<int>();
        for (int i = 0; i < s.Corners.Count; i += 3) {
            all.AddRange(new[] { i, i + 1, i + 2 });
            if (s.TwoSided) all.AddRange(new[] { i, i + 2, i + 1 }); // with the same light as the front, as in the game
        }
        return new Int32Collection(all);
    }

    Matrix3D[] Bones(int frame) {
        Vector3D move;
        int[][] turns = model.Turns(frame, out move);
        return character.Pose(move, turns);
    }

    Model3DGroup Solid(IEnumerable<Shape> shapes, Dictionary<int, MaterialGroup> pictures, Transform3D place) {
        var group = new Model3DGroup { Transform = place };
        foreach (Shape shape in shapes) {
            Material material = new DiffuseMaterial(brushes[shape.Color]);
            if (shape.Picture != 0) material = new MaterialGroup { Children = { material, pictures[shape.Picture] } };
            group.Children.Add(new GeometryModel3D(new MeshGeometry3D {
                Positions = new Point3DCollection(shape.Points), Normals = new Vector3DCollection(shape.Normals), TextureCoordinates = new PointCollection(shape.Places)
            }, material));
        }
        return group;
    }

    /* The game doesn't light Mario's pictures: black where they go, then the picture as light of its own. */
    static MaterialGroup Painted(byte[] picture) {
        const int size = RomModel.PictureSize;
        var black = (byte[])picture.Clone();
        for (int i = 0; i < black.Length; i++) if (i % 4 != 3) black[i] = 0;
        return new MaterialGroup { Children = { new DiffuseMaterial(Paints.Stretched(black, size, size, true, true)), new EmissiveMaterial(Paints.Stretched(picture, size, size, true, true)) } };
    }

    public static BitmapSource Bitmap(byte[] pixels, int width = RomModel.PictureSize, int height = RomModel.PictureSize) {
        BitmapSource b = BitmapSource.Create(width, height, 96, 96, PixelFormats.Bgra32, null, pixels, width * 4);
        b.Freeze();
        return b;
    }

    public void Show(RunPlan plan) {
        if (model == null) return;
        byte[][] mario = SeedColors.Mario(plan.Seed, plan["Mario"]), coinColors = plan["Coins"] == 1 ? SeedColors.Coins(plan.Seed) : model.CoinColors;
        for (int i = 0; i < 6; i++) {
            byte[] c = mario[i] ?? model.Colors[i];
            brushes[i].Color = Color.FromRgb(c[0], c[1], c[2]);
        }
        for (int i = 0; i < 2; i++) {
            byte[] color = coinColors[i];
            coins[i] = Enumerable.Range(0, RomModel.CoinFrames).Select(f => Bitmap(model.Coin(f, color))).ToArray();
        }
        ShowCoins();
    }

    /* Moves only while there's something to see. */
    public void Run(bool on) {
        timer.IsEnabled = on && model != null && SystemParameters.ClientAreaAnimation;
    }

    void Pose() {
        int blink = tick / 2 % 48, look = blink < 7 ? new[] { 1, 2, 1, 0, 1, 2, 1 }[blink] : 0; // two quick ones, now and then, as in the game
        if (character == null) {
            Matrix3D[] pose = model.Pose(tick);
            for (int i = 0; i < pose.Length; i++) joints[i].Matrix = pose[i];
            head.Content = eyes[look];
        } else {
            look %= character.Eyes.Length;
            Drawing drawing = character.Eyes[look];
            drawing.Move(Bones(tick));
            for (int i = 0; i < drawing.Surfaces.Count; i++) {
                List<int> corners = drawing.Surfaces[i].Corners;
                MeshGeometry3D mesh = skin[look][i];
                Point3DCollection points = mesh.Positions;
                Vector3DCollection normals = mesh.Normals;
                mesh.Positions = null; // or each corner tells the window that it moved
                mesh.Normals = null;
                for (int c = 0; c < corners.Count; c++) {
                    points[c] = drawing.Points[corners[c]];
                    normals[c] = drawing.Normals[corners[c]];
                }
                mesh.Positions = points;
                mesh.Normals = normals;
            }
            head.Content = skins[look];
        }
        ShowCoins();
    }

    void ShowCoins() {
        if (coins[0] == null) return;
        int frame = tick / 2 % RomModel.CoinFrames;
        coin.Source = coins[0][frame];
        redCoin.Source = coins[1][frame];
    }
}
