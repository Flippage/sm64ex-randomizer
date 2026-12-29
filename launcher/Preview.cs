using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Media.Media3D;
using System.Windows.Threading;

/* Mario and the coins as the run on screen will color them. Drawn with the player's ROM. */
sealed class Preview {
    readonly Viewport3D view;
    readonly Image coin, redCoin;
    readonly SolidColorBrush[] brushes = Enumerable.Range(0, 6).Select(i => new SolidColorBrush()).ToArray();
    readonly DispatcherTimer timer = new DispatcherTimer(DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(33) }; // the game's own pace
    RomModel model;
    MatrixTransform3D[] joints;
    ModelVisual3D head;
    Model3DGroup[] eyes;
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
        model = from;
        view.Children.Clear();
        // The game's light: half everywhere, the rest from behind, above and to the right of whoever looks.
        var back = new Vector3D(-0.42, 0.12, 1);
        back.Normalize();
        Vector3D right = Vector3D.CrossProduct(new Vector3D(0, 1, 0), back);
        right.Normalize();
        view.Children.Add(new ModelVisual3D { Content = new AmbientLight(Color.FromRgb(127, 127, 127)) });
        view.Children.Add(new ModelVisual3D { Content = new DirectionalLight(Colors.White, -(right + back + Vector3D.CrossProduct(back, right))) });

        var pictures = model.Pictures.ToDictionary(p => p.Key, p => Painted(p.Value));
        var mario = new Model3DGroup();
        joints = model.Joints.Select(j => new MatrixTransform3D()).ToArray();
        for (int j = 0; j < joints.Length; j++) {
            Joint joint = model.Joints[j];
            mario.Children.Add(Solid(joint.Shapes, pictures, joints[j]));
            if (joint.Eyes[0].Count == 0) continue;
            MatrixTransform3D place = joints[j];
            eyes = joint.Eyes.Select(e => Solid(e, pictures, place)).ToArray();
        }
        head = new ModelVisual3D();
        view.Children.Add(new ModelVisual3D { Content = mario });
        view.Children.Add(head);
        Pose();
        // Stand back far enough to fit him, a little to the side.
        Rect3D size = mario.Bounds;
        size.Union(eyes[0].Bounds);
        var middle = new Point3D(size.X + size.SizeX / 2, size.Y + size.SizeY / 2, 0);
        back *= size.SizeY * 3.22;
        view.Camera = new PerspectiveCamera(middle + back, -back, new Vector3D(0, 1, 0), 15);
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
        var black = (byte[])picture.Clone();
        for (int i = 0; i < black.Length; i++) if (i % 4 != 3) black[i] = 0;
        return new MaterialGroup { Children = { new DiffuseMaterial(Stretched(black)), new EmissiveMaterial(Stretched(picture)) } };
    }

    /* Past its edges a picture goes on with its outermost dots, as on the N64. */
    static ImageBrush Stretched(byte[] picture) {
        const int size = RomModel.PictureSize, wide = 3 * size;
        var all = new byte[wide * wide * 4];
        for (int i = 0; i < wide * wide; i++) {
            int x = Math.Max(0, Math.Min(size - 1, i % wide - size)), y = Math.Max(0, Math.Min(size - 1, i / wide - size));
            Buffer.BlockCopy(picture, (y * size + x) * 4, all, i * 4, 4);
        }
        return new ImageBrush(Bitmap(all, wide)) { ViewportUnits = BrushMappingMode.Absolute, Viewport = new Rect(-1, -1, 3, 3) };
    }

    static BitmapSource Bitmap(byte[] pixels, int size = RomModel.PictureSize) {
        BitmapSource b = BitmapSource.Create(size, size, 96, 96, PixelFormats.Bgra32, null, pixels, size * 4);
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
        Matrix3D[] pose = model.Pose(tick);
        for (int i = 0; i < pose.Length; i++) joints[i].Matrix = pose[i];
        int blink = tick / 2 % 48; // two quick ones, now and then, as in the game
        head.Content = eyes[blink < 7 ? new[] { 1, 2, 1, 0, 1, 2, 1 }[blink] : 0];
        ShowCoins();
    }

    void ShowCoins() {
        if (coins[0] == null) return;
        int frame = tick / 2 % RomModel.CoinFrames;
        coin.Source = coins[0][frame];
        redCoin.Source = coins[1][frame];
    }
}
