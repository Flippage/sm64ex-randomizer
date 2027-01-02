using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Automation.Peers;
using System.Windows.Controls;
using System.Windows.Documents;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;

[assembly: AssemblyTitle("SM64 Randomizer PC")]
[assembly: TargetFramework(".NETFramework,Version=v4.8")] // sharp text on every monitor

sealed class Launcher {
    readonly Window window;
    readonly string saveFolder, saveArgument = "";
    readonly GameFiles game = new GameFiles(AppDomain.CurrentDomain.BaseDirectory);
    readonly Random random = new Random();
    readonly SaveSlot[] slots = new SaveSlot[4];
    readonly RadioButton[] files = new RadioButton[4];
    readonly List<Button> presets = new List<Button>();
    readonly Dictionary<string, Control> controls = new Dictionary<string, Control>();
    readonly Dictionary<string, Panel> rows = new Dictionary<string, Panel>();
    readonly Button customPill, newRun, continueRun;
    readonly TextBox seed;
    readonly TextBlock code, note;
    readonly CheckBox dark;
    readonly Preview preview;
    readonly string characterFolder = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "characters");
    List<Character> characters = new List<Character>();
    ComboBox who; // Mario, the characters, and last the one that isn't here or is a secret
    TextBlock whoHelp;
    CheckBox fullscreen, freeCamera, drawFar, textureFix; // for this PC, so they aren't in the code and change any run

    RunPlan plan = new RunPlan();  // what's on screen
    RunPlan draft = new RunPlan(); // your own choices, kept while you look at files that have a run
    int slot;                      // 0 to 3
    string problem;                // shown until the next change
    bool asking;                   // Ask is open
    Action askedNo, askedYes;      // what its buttons do, or null
    bool askedWhy;                 // it's why the game stopped, which can be heard just before the game is gone
    FileStream told;               // where the game says what's wrong
    string romPath;                // the ROM the game was made with
    bool filling, gameRunning, making;
    readonly Updater updater = new Updater(AppDomain.CurrentDomain.BaseDirectory, Assembly.GetExecutingAssembly().Location, Environment.GetEnvironmentVariable("RANDO_UPDATES"));
    readonly Version version = Assembly.GetExecutingAssembly().GetName().Version;
    Release newer;                 // waits for a moment to ask about it
    bool updating, restart;        // getting the update, and then opening it

    T Find<T>(string name) where T : class { return (T)window.FindName(name); }
    Style StyleOf(string name) { return (Style)window.FindResource(name); }

    /* Name, light, dark. Warn is red as text, which needs more contrast than red as a button. */
    static readonly string[,] Colors = {
        { "Page", "#F7F8F4", "#161D1A" }, { "Panel", "#E4EBE2", "#1F2925" }, { "Field", "#FFFFFF", "#2A3631" },
        { "Ink", "#20302A", "#EEF3EF" }, { "Soft", "#53625B", "#A9B8B0" }, { "Line", "#8D9C95", "#6B7C74" },
        { "Hover", "#E4EBE2", "#34423C" }, { "Red", "#C8322B", "#C8322B" }, { "Warn", "#C8322B", "#FF8A80" },
        { "Link", "#A5241E", "#FF9C93" }, { "Gold", "#8A6100", "#FFCD3C" }, { "Focused", "#1F6FE0", "#7FB2FF" },
    };

    void Paint(bool isDark) {
        for (int i = 0; i < Colors.GetLength(0); i++)
            window.Resources[Colors[i, 0]] = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Colors[i, isDark ? 2 : 1]));
        PaintTitle();
    }

    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr window, int attribute, ref int value, int size);

    void PaintTitle() {
        IntPtr handle = new WindowInteropHelper(window).Handle;
        int on = IsOn(dark) ? 1 : 0;
        if (handle != IntPtr.Zero) DwmSetWindowAttribute(handle, 20, ref on, 4); // dark title bar; older Windows ignores it
    }

    Launcher(string[] args) {
        int at = Array.IndexOf(args, "--savepath"); // the game's own option, passed on
        if (at >= 0 && at + 1 < args.Length) {
            saveFolder = Path.GetFullPath(args[at + 1]).TrimEnd('\\');
            saveArgument = " --savepath \"" + saveFolder + "\"";
        } else {
            saveFolder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "sm64-rando-pc");
        }
        using (Stream xaml = Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml")) {
            window = (Window)XamlReader.Load(xaml);
        }
        dark = Find<CheckBox>("Dark");
        dark.Checked += (s, e) => Paint(true);
        dark.Unchecked += (s, e) => Paint(false);
        Paint(false);
        seed = Find<TextBox>("Seed");
        code = Find<TextBlock>("Code");
        note = Find<TextBlock>("Note");
        newRun = Find<Button>("NewRun");
        continueRun = Find<Button>("Continue");
        preview = new Preview(Find<Viewport3D>("MarioView"), Find<Image>("CoinView"), Find<Image>("RedCoinView"));

        for (int i = 0; i < 4; i++) {
            int n = i;
            files[i] = new RadioButton { Style = StyleOf("File") };
            files[i].Checked += (s, e) => { if (!filling) ShowFile(n); };
            Find<Panel>("Files").Children.Add(files[i]);
        }
        for (int i = 0; i < RunPlan.Presets.Length; i++) {
            int n = i;
            AddPill(RunPlan.Presets[i], () => Change(p => p.UsePreset(n)));
        }
        AddPill("Random options", () => Change(p => p.Randomize(random)));
        customPill = AddPill("Custom", null);
        customPill.IsHitTestVisible = customPill.Focusable = false; // it only tells
        BuildOptions();

        seed.PreviewTextInput += (s, e) => e.Handled = e.Text.Any(c => c < '0' || c > '9');
        seed.PreviewKeyDown += (s, e) => e.Handled = e.Key == Key.Space;
        seed.TextChanged += (s, e) => {
            int value;
            if (!filling && int.TryParse(seed.Text, out value)) Change(p => p.Seed = value);
        };
        seed.GotKeyboardFocus += (s, e) => seed.SetResourceReference(Control.BorderBrushProperty, "Line");
        seed.LostKeyboardFocus += (s, e) => { seed.BorderBrush = Brushes.Transparent; Refresh(); };
        DataObject.AddPastingHandler(seed, (s, e) => {
            string text = (e.DataObject.GetData(DataFormats.UnicodeText) as string ?? "").Trim();
            if (text.Length > 0 && text.All(c => c >= '0' && c <= '9')) return;
            e.CancelCommand();
            UseCode(text);
        });
        Find<Button>("RandomSeed").Click += (s, e) => Change(p => p.Seed = random.Next(RunPlan.SeedMax + 1));
        Find<Button>("CopyCode").Click += (s, e) => CopyCode();
        Find<Button>("PasteCode").Click += (s, e) => UseCode(ReadClipboard());
        newRun.Click += (s, e) => StartNew();
        continueRun.Click += (s, e) => Start("--slot " + (slot + 1) + " --continue" + PlayAs(IsChanged ? slots[slot].Plan : plan));
        Find<Button>("AskNo").Click += (s, e) => Answer(askedNo);
        Find<Button>("AskYes").Click += (s, e) => Answer(askedYes);
        Find<Button>("ChangeRom").Click += (s, e) => AskRom("Choose a ROM",
            "The game works with the original USA version of Super Mario 64, as a .z64, .n64 or .v64 file. Your saves stay as they are.", null, true);
        Find<Button>("RomPick").Click += (s, e) => PickRom();
        Find<Button>("RomCancel").Click += (s, e) => CloseRom();
        window.Closing += (s, e) => { if (making) e.Cancel = true; else Remember(); };
        window.Activated += (s, e) => {
            if (gameRunning || making || updating) return;
            ReadFiles();
            bool refused = Find<UIElement>("RomAsk").IsVisible && Find<TextBlock>("RomProblem").Text != ""; // the reason stays
            if (game.IsRelease && !File.Exists(game.GamePath) && !refused && !asking) PrepareGame(); // something removed it
        };

        draft.Seed = random.Next(RunPlan.SeedMax + 1);
        try {
            Directory.CreateDirectory(characterFolder); // so it's there to put them in
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
        Recall();
        gameRunning = IsGameRunning();
        ReadFiles();
        ShowFile(slot);
        window.Loaded += (s, e) => { PrepareGame(); LookForUpdate(); };
        Find<TextBlock>("Version").Text = "Version " + version.ToString(3);
        window.StateChanged += (s, e) => RunPreview();
        var timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        timer.Tick += (s, e) => { WatchGame(); OfferUpdate(); };
        timer.Start();
        window.SourceInitialized += (s, e) => { FitScreen(); PaintTitle(); };
        window.SizeChanged += (s, e) => Arrange(window.ActualWidth < 1120);
    }

    /* Smaller screens get a smaller window, and the options scroll. */
    void FitScreen() {
        window.Width = Math.Min(window.Width, SystemParameters.WorkArea.Width);
        window.Height = Math.Min(window.Height, SystemParameters.WorkArea.Height);
        window.Left = SystemParameters.WorkArea.Left + (SystemParameters.WorkArea.Width - window.Width) / 2;
        window.Top = SystemParameters.WorkArea.Top + (SystemParameters.WorkArea.Height - window.Height) / 2;
    }

    /* Narrow windows get all the options in one column. */
    void Arrange(bool narrow) {
        var second = Find<FrameworkElement>("RightOptions");
        Grid.SetColumn(second, narrow ? 0 : 2);
        Grid.SetRow(second, narrow ? 1 : 0);
        second.Margin = new Thickness(0, narrow ? 18 : 0, 0, 0);
        Find<ColumnDefinition>("OptionsWidth").Width = new GridLength(narrow ? 400 : 700);
        Find<ColumnDefinition>("Gap").Width = new GridLength(narrow ? 0 : 28);
        Find<ColumnDefinition>("SecondColumn").Width = narrow ? new GridLength(0) : new GridLength(1, GridUnitType.Star);
    }

    Button AddPill(string text, Action click) {
        var pill = new Button { Content = text, Style = StyleOf("Pill") };
        if (click != null) {
            pill.Click += (s, e) => click();
            presets.Add(pill);
        }
        Find<Panel>("Presets").Children.Add(pill);
        return pill;
    }

    void BuildOptions() {
        Panel left = Find<Panel>("LeftOptions"), right = Find<Panel>("RightOptions");
        AddGroup(left, "Extras");
        drawFar = AddSwitch(left, "Unlimited draw distance", "See coins and enemies from across the level");
        textureFix = AddSwitch(left, "Texture fixes", "Fixes the burning smoke and Koopa's pink shorts");
        freeCamera = AddSwitch(left, "Free camera", "Look around with the right stick or arrow keys");
        fullscreen = AddSwitch(left, "Fullscreen", "You can also press Alt+Enter while you play");
        AddGroup(left, "Looks");
        AddGroup(right, "Levels", "Warps", "Exits", "Castle", "Doors", "Door", "Spawn");
        AddGroup(right, "Objects", "Objects", "Difficulty", "StarSpawns");
        AddGroup(right, "Modes");
    }

    static bool IsOn(CheckBox box) { return box.IsChecked == true; }

    CheckBox AddSwitch(Panel panel, string name, string help) {
        var box = new CheckBox { Style = StyleOf("Switch") };
        AddRow(panel, name, help, true, box);
        return box;
    }

    void AddGroup(Panel panel, string group, params string[] order) {
        panel.Children.Add(new TextBlock { Text = group, FontSize = 18, Margin = new Thickness(0, panel.Children.Count == 0 ? 0 : 18, 0, 4) });
        if (group == "Looks") AddCharacters(panel);
        foreach (Option option in Option.All.Where(o => o.Group == group).OrderBy(o => Array.IndexOf(order, o.Key))) {
            string key = option.Key;
            Control control;
            if (option.IsSwitch) {
                var box = new CheckBox { Style = StyleOf("Switch") };
                RoutedEventHandler flip = (s, e) => { if (!filling) Change(p => p[key] = box.IsChecked == true ? 1 : 0); };
                box.Checked += flip;
                box.Unchecked += flip;
                control = box;
            } else {
                ComboBox list = NewList();
                list.ItemsSource = option.Choices;
                list.SelectionChanged += (s, e) => { if (!filling) Change(p => p[key] = list.SelectedIndex); };
                control = list;
            }
            controls[key] = control;
            rows[key] = AddRow(panel, option.Name, option.Help, group != "Levels", control);
        }
    }

    ComboBox NewList() {
        var list = new ComboBox { Style = StyleOf("List") };
        list.PreviewMouseWheel += (s, e) => { // scrolling past a list mustn't change it
            if (list.IsDropDownOpen) return;
            e.Handled = true;
            ((UIElement)list.Parent).RaiseEvent(new MouseWheelEventArgs(e.MouseDevice, e.Timestamp, e.Delta) { RoutedEvent = UIElement.MouseWheelEvent });
        };
        return list;
    }

    const string WhoHelp = "Play as anyone in your characters folder. You can change this during a run.";

    void AddCharacters(Panel panel) {
        who = NewList();
        who.SelectionChanged += (s, e) => {
            int n = who.SelectedIndex;
            if (!filling && n >= 0 && n <= characters.Count) Change(p => p.Character = n == 0 ? "" : characters[n - 1].Name);
        };
        Panel row = AddRow(panel, "Character", WhoHelp, true, who);
        whoHelp = row.Children.OfType<TextBlock>().First();
        whoHelp.Margin = new Thickness(0, 1, 0, 0);
        AutomationProperties.SetAutomationId(whoHelp, "WhoHelp");
        AutomationProperties.SetLiveSetting(whoHelp, AutomationLiveSetting.Polite);
        var open = new Button { Style = Find<Button>("ChangeRom").Style, Content = "Open characters folder", FontSize = 12, HorizontalAlignment = HorizontalAlignment.Left, Margin = new Thickness(0, 0, 0, 5) };
        open.Click += (s, e) => OpenCharacters();
        DockPanel.SetDock(open, Dock.Bottom);
        row.Children.Insert(0, open); // the lowest
    }

    void OpenCharacters() {
        try {
            Directory.CreateDirectory(characterFolder);
            using (Process.Start(new ProcessStartInfo(characterFolder) { UseShellExecute = true })) { }
        } catch (Exception e) {
            if (!(e is IOException || e is UnauthorizedAccessException || e is Win32Exception)) throw;
            ShowProblem("The characters folder couldn't be opened. " + e.Message);
        }
    }

    /* A character from a friend's code stays a secret until the game shows it. */
    void ShowWho() {
        plan.LookFor(characters);
        Character character = Characters.Find(characters, plan.Character);
        bool missing = character == null && (plan.IsSecret || plan.Character != "");
        var names = new List<string> { "Mario" };
        names.AddRange(characters.Select(c => c.Name));
        if (plan.IsSecret) names.Add("Surprise");
        else if (missing) names.Add(plan.Character);
        if (who.ItemsSource == null || !names.SequenceEqual((IEnumerable<string>)who.ItemsSource)) who.ItemsSource = names;
        who.SelectedIndex = plan.IsSecret || missing ? names.Count - 1 : character == null ? 0 : characters.IndexOf(character) + 1;
        string help = !missing ? plan.IsSecret ? "Your friend picked someone. You'll see who in the game." : WhoHelp
                    : "You don't have " + (plan.IsSecret ? "the character your friend picked" : plan.Character) + ", so you'll play as Mario.";
        whoHelp.SetResourceReference(TextBlock.ForegroundProperty, missing ? "Gold" : "Soft");
        if (whoHelp.Text != help) {
            whoHelp.Text = help;
            AutomationProperties.SetHelpText(who, help);
            if (help != WhoHelp) Say(whoHelp);
        }
        ShowModel(character);
    }

    /* The character's own model. A secret is a question mark, and a model that can't be drawn just has its name. */
    void ShowModel(Character character) {
        string wanted = character == null ? "" : plan.IsSecret ? "?" : character.Path + "|" + character.Colors + "|" + File.GetLastWriteTimeUtc(character.Path).Ticks;
        if (wanted == shown) return;
        shown = wanted;
        if (character == null || plan.IsSecret) {
            ShowView(null, null, character == null ? "" : "?");
            return;
        }
        Task.Factory.StartNew(() => {
            CharacterModel read = CharacterModel.Read(File.ReadAllBytes(character.Path), character.Colors);
            return Tuple.Create(read, new Paints(read));
        }).ContinueWith(done => {
            bool failed = done.Exception != null; // the game explains what's wrong with it
            if (shown == wanted) ShowView(failed ? null : done.Result.Item1, failed ? null : done.Result.Item2, character.Name);
        }, TaskScheduler.FromCurrentSynchronizationContext());
    }

    string shown = ""; // which model that is

    void ShowView(CharacterModel character, Paints paints, string name) {
        bool seen = preview.Play(character, paints) && (character != null || name == "");
        var view = Find<FrameworkElement>("MarioView");
        AutomationProperties.SetName(view, name == "" ? "Mario in this seed's colors" : name);
        view.Visibility = seen ? Visibility.Visible : Visibility.Hidden;
        Find<UIElement>("SomeoneView").Visibility = seen ? Visibility.Collapsed : Visibility.Visible;
        Find<TextBlock>("SomeoneName").Text = seen ? "" : name;
        Find<TextBlock>("SomeoneName").FontSize = name == "?" ? 104 : 30;
    }

    string PlayAs(RunPlan p) {
        p.LookFor(characters);
        return Characters.Arguments(Characters.Find(characters, p.Character), p.Character);
    }

    /* Whether what's on screen needs a new run. Who you play as doesn't. */
    bool IsChanged {
        get {
            SaveSlot file = slots[slot];
            return file.State == SlotState.Run && (plan.Rules != file.Plan.Rules || plan.Looks != file.Plan.Looks);
        }
    }

    /* Help sits under a switch's name, and under the whole row where there's a list. */
    Panel AddRow(Panel panel, string name, string help, bool showHelp, Control control) {
        var box = control as CheckBox;
        var row = new DockPanel { MinHeight = box != null ? 42 : 37, Background = Brushes.Transparent, LastChildFill = true };
        var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        text.Children.Add(new TextBlock { Text = name });
        if (showHelp) {
            var about = new TextBlock { Text = help, FontSize = 12, FontFamily = new FontFamily("Segoe UI"), TextWrapping = TextWrapping.Wrap };
            about.SetResourceReference(TextBlock.ForegroundProperty, "Soft");
            if (box != null) {
                text.Children.Add(about);
            } else {
                about.Margin = new Thickness(0, 1, 0, 9);
                DockPanel.SetDock(about, Dock.Bottom);
                row.Children.Add(about);
            }
        } else {
            row.ToolTip = help;
        }
        AutomationProperties.SetName(control, name);
        AutomationProperties.SetHelpText(control, help);
        DockPanel.SetDock(control, Dock.Right);
        row.Children.Add(control);
        row.Children.Add(text);
        if (box != null) { // the words work too
            text.Background = Brushes.Transparent;
            text.Cursor = Cursors.Hand;
            text.MouseLeftButtonUp += (s, e) => box.IsChecked = box.IsChecked != true;
        }
        panel.Children.Add(row);
        return row;
    }

    /* Everything you do goes through here. Options that moved along light up for a moment. */
    void Change(Action<RunPlan> change) {
        RunPlan before = plan.Copy();
        change(plan);
        if (plan.Rules != before.Rules) plan.Layout = RunPlan.NewLayout; // only new runs change
        draft = plan.Copy();
        problem = null;
        Refresh();
        string[] moved = Option.All.Where(o => before[o.Key] != plan[o.Key]).Select(o => o.Key).ToArray();
        foreach (string key in moved.Where(k => moved.Length > 1 || !controls[k].IsKeyboardFocusWithin)) Highlight(rows[key]);
    }

    void Highlight(Panel row) {
        byte strength = (byte)(IsOn(dark) ? 70 : 150); // the words stay readable
        var brush = new SolidColorBrush(Color.FromArgb(0, 255, 214, 92));
        row.Background = brush;
        brush.BeginAnimation(SolidColorBrush.ColorProperty,
            new ColorAnimation(Color.FromArgb(strength, 255, 214, 92), Color.FromArgb(0, 255, 214, 92), TimeSpan.FromSeconds(1.1)));
    }

    void ShowFile(int n) {
        slot = n;
        problem = null;
        plan = (slots[n].State == SlotState.Run ? slots[n].Plan : draft).Copy();
        Refresh();
    }

    void ReadFiles() {
        characters = Characters.In(characterFolder);
        for (int i = 0; i < 4; i++) {
            slots[i] = SaveSlot.Read(saveFolder, i + 1);
            SaveSlot s = slots[i];
            string first = s.State == SlotState.Run ? "Seed " + s.Plan.Seed : s.State == SlotState.Empty ? "Empty"
                         : s.State == SlotState.StarsOnly ? "No run" : "Can't be read";
            string second = s.State == SlotState.Run || s.State == SlotState.StarsOnly ? CountStars(s.Stars) : "";
            string third = s.State == SlotState.Run ? PresetName(s.Plan) : "";
            var text = new StackPanel();
            var top = new TextBlock { FontWeight = FontWeights.SemiBold };
            top.Inlines.Add("File " + (i + 1));
            if (s.Beaten) {
                var beaten = new Run("Beaten") { FontSize = 12 };
                beaten.SetResourceReference(TextElement.ForegroundProperty, "Gold");
                top.Inlines.Add(new Run("  "));
                top.Inlines.Add(beaten);
            }
            text.Children.Add(top);
            foreach (string line in new[] { first, second, third }) {
                var small = new TextBlock { Text = line, FontSize = 12 };
                small.SetResourceReference(TextBlock.ForegroundProperty, "Soft");
                text.Children.Add(small);
            }
            files[i].Content = text;
            AutomationProperties.SetName(files[i], "File " + (i + 1) + (s.Beaten ? ", Beaten, " : ", ") + first + (second == "" ? "" : ", " + second) + (third == "" ? "" : ", " + third));
        }
        // Once the game has shown who a friend picked, it's no secret any more.
        draft.LookFor(characters);
        if (slots.Any(s => s.State == SlotState.Run && s.Plan.Rules == draft.Rules && s.Plan.Character == draft.Character)) draft.Reveal();
        string config = Path.Combine(saveFolder, "sm64config.txt"); // the game remembers these two
        try {
            if (!configRead) {
                string[] lines = File.Exists(config) ? File.ReadAllLines(config) : new string[0];
                fullscreen.IsChecked = lines.Contains("fullscreen true");
                freeCamera.IsChecked = lines.Contains("bettercam_enable true");
            }
            configRead = true;
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
        if (plan != null) Refresh();
    }
    bool configRead;

    static string CountStars(int n) { return n == 1 ? "1 star" : n + " stars"; }
    static string PresetName(RunPlan p) { return p.Preset == RunPlan.Custom ? "Custom" : RunPlan.Presets[p.Preset]; }

    void Refresh() {
        filling = true;
        files[slot].IsChecked = true;
        int typed;
        if (!int.TryParse(seed.Text, out typed) || typed != plan.Seed) seed.Text = plan.Seed.ToString();
        foreach (Option option in Option.All) {
            var box = controls[option.Key] as CheckBox;
            if (box != null) box.IsChecked = plan[option.Key] == 1;
            else ((ComboBox)controls[option.Key]).SelectedIndex = plan[option.Key];
        }
        controls["Exits"].IsEnabled = plan["Warps"] == 1;
        int preset = plan.Preset;
        for (int i = 0; i < presets.Count; i++) SetOn(presets[i], i == preset);
        SetOn(customPill, true);
        customPill.Visibility = preset == RunPlan.Custom ? Visibility.Visible : Visibility.Hidden;
        ShowWho();
        code.Text = plan.Code;
        AutomationProperties.SetName(code, "Share code " + plan.Code);
        preview.Show(plan);
        Find<UIElement>("LooksHint").Visibility = plan["Mario"] == 0 && plan["Coins"] == 0 ? Visibility.Visible : Visibility.Hidden;

        SaveSlot file = slots[slot];
        bool used = file.State != SlotState.Empty, hasRun = file.State == SlotState.Run, hasGame = File.Exists(game.GamePath);
        newRun.Content = used ? "New run" : "Start new run";
        newRun.IsEnabled = continueRun.IsEnabled = (hasGame || game.IsRelease) && !gameRunning; // Start makes a missing game again
        Find<Button>("ChangeRom").IsEnabled = !gameRunning; // it can't be replaced while it runs
        continueRun.Visibility = hasRun ? Visibility.Visible : Visibility.Collapsed;
        bool changed = IsChanged;
        Button main = hasRun && !changed ? continueRun : newRun; // red, and what Enter presses
        foreach (Button b in new[] { newRun, continueRun }) {
            b.IsDefault = b == main;
            b.Tag = b == main ? "main" : null;
        }
        string before = note.Text;
        note.Text = !hasGame && game.IsRelease ? problem ?? "" // it asks for the ROM
            : !hasGame ? "The game's files are missing. If you opened this inside a zip file, unpack the whole zip first."
            : gameRunning ? "The game is running."
            : problem ?? (changed ? "Your changes are for a new run. Continue plays seed " + file.Plan.Seed + " as it was."
            : file.State == SlotState.Unreadable ? "This file's run is damaged, or from a newer version of the game."
            : file.State == SlotState.StarsOnly ? "This file has stars from before it had a run. A new run erases them." : "");
        note.SetResourceReference(TextBlock.ForegroundProperty, !hasGame || problem != null || file.State == SlotState.Unreadable ? "Warn" : "Soft");
        if (note.Text != before && note.Text != "") Say(note);
        filling = false;
    }

    /* Screen readers don't notice new text by themselves. */
    static void Say(UIElement text) {
        AutomationPeer peer = UIElementAutomationPeer.CreatePeerForElement(text);
        if (peer != null) peer.RaiseAutomationEvent(AutomationEvents.LiveRegionChanged);
    }

    static void SetOn(Button pill, bool on) {
        pill.Tag = on ? "on" : null;
        AutomationProperties.SetItemStatus(pill, on ? "Selected" : "");
    }

    void ShowProblem(string text) {
        problem = text;
        Refresh();
    }

    static string ReadClipboard() {
        try {
            return Clipboard.GetText();
        } catch (ExternalException) { // another program is using it
            return "";
        }
    }

    void CopyCode() {
        try {
            Clipboard.SetDataObject(plan.Code, true);
            var copy = Find<Button>("CopyCode");
            copy.Content = "Copied";
            var back = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1.5) };
            back.Tick += (s, e) => { back.Stop(); copy.Content = "Copy"; };
            back.Start();
        } catch (ExternalException) {
            ShowProblem("The code couldn't be copied. Try again.");
        }
    }

    void UseCode(string text) {
        CodeResult result = CodeResult.Ok;
        Change(p => result = p.TryPaste(text));
        if (result == CodeResult.BadFormat) ShowProblem("That doesn't look like a share code. Copy one first, such as SMR2-12345-74606-127.");
        if (result == CodeResult.WrongVersion) ShowProblem("That code is from a different version of the game.");
        if (result == CodeResult.BadValue) ShowProblem("That code has a setting this game doesn't know.");
    }

    void StartNew() {
        if (seed.Text == "") { // don't start on a seed that isn't on screen
            Refresh();
            ShowProblem("Type a seed from 0 to " + RunPlan.SeedMax + ".");
            return;
        }
        SaveSlot file = slots[slot] = SaveSlot.Read(saveFolder, slot + 1);
        if (file.State != SlotState.Empty) {
            string erased = file.State == SlotState.Run ? "your run on seed " + file.Plan.Seed + " and its " + CountStars(file.Stars)
                          : file.Stars > 0 ? CountStars(file.Stars) : "what's in it";
            Ask("Start over in file " + (slot + 1) + "?", "This erases " + erased + ".", "Cancel", null, "Erase and start", StartAsked(plan.NewArguments(slot + 1) + PlayAs(plan)));
            return;
        }
        Start(plan.NewArguments(slot + 1) + PlayAs(plan));
    }

    /* What it starts is settled now, whatever changes behind the question. */
    Action StartAsked(string arguments) { return () => Start(arguments); }

    /* Asks over the window. Without a second answer it only tells. */
    void Ask(string title, string text, string noLabel, Action no, string yesLabel, Action yes) {
        Find<Button>("AskNo").Content = noLabel;
        Find<Button>("AskYes").Content = yesLabel;
        Find<UIElement>("AskYes").Visibility = yesLabel == null ? Visibility.Collapsed : Visibility.Visible;
        Find<TextBlock>("AskTitle").Text = title;
        Find<TextBlock>("AskText").Text = text;
        asking = true;
        askedWhy = false;
        askedNo = no;
        askedYes = yes;
        Find<UIElement>("Main").IsEnabled = false;
        Find<UIElement>("Ask").Visibility = Visibility.Visible;
        window.UpdateLayout();
        Say(Find<TextBlock>("AskTitle"));
        AutomationProperties.SetHelpText(Find<Button>("AskNo"), title + " " + text); // read along with the button
        Find<Button>("AskNo").Focus(); // so Enter doesn't erase
    }

    void CloseAsk() {
        if (!asking) return;
        asking = askedWhy = false;
        Find<UIElement>("Ask").Visibility = Visibility.Collapsed;
        Find<UIElement>("Main").IsEnabled = true;
        newRun.Focus();
    }

    void Answer(Action then) {
        CloseAsk();
        if (then != null) then();
    }

    /* A file that is there for as long as the launcher is, for the game to say what's wrong. Without it the game opens a message box. */
    string ToldFile() {
        string path = Path.Combine(Path.GetTempPath(), "sm64-randomizer-" + Process.GetCurrentProcess().Id + ".txt");
        try {
            if (told == null) told = new FileStream(path, FileMode.Create, FileAccess.ReadWrite, FileShare.ReadWrite | FileShare.Delete, 1, FileOptions.DeleteOnClose);
            told.SetLength(0);
            return path;
        } catch (IOException) {
        } catch (UnauthorizedAccessException) { }
        return "";
    }

    /* Shows what the game said, if anything. */
    void Listen() {
        if (told == null || told.Length == 0) return;
        var bytes = new byte[told.Length];
        told.Position = 0;
        int length = told.Read(bytes, 0, bytes.Length);
        string[] said = Encoding.UTF8.GetString(bytes, 0, length).Split(new[] { '\n' }, 2);
        if (said.Length < 2) return; // our own answer, which the game hasn't read yet
        told.SetLength(0);
        if (window.WindowState == WindowState.Minimized) window.WindowState = WindowState.Normal;
        window.Activate();
        if (said[0] == "ask") Ask("Your progress isn't saved yet", said[1] + " If you close the game now, they are lost.",
            "Try again", () => Reply("retry"), "Close anyway", () => Reply("close"));
        else {
            Ask("The game couldn't go on", plan.IsSecret && said[1].StartsWith("This character can't be used.", StringComparison.Ordinal)
            ? "The character your friend picked can't be used here. Pick someone else, or play as Mario." : said[1], "OK", null, null, null);
            askedWhy = true;
        }
    }

    void Reply(string answer) {
        byte[] bytes = Encoding.UTF8.GetBytes(answer);
        told.Position = 0;
        told.Write(bytes, 0, bytes.Length);
        told.Flush();
    }

    /* A release makes its game from the player's ROM: the first time, and again after an update. Then it can start it. */
    void PrepareGame(string startWith = null) {
        ShowRom();
        // Windows can say that the window is loaded and activated at the same time: only one makes the game.
        if (making || !game.IsRelease || gameRunning || game.IsReady) return;
        string last = romPath;
        MakeGame(() => {
            string found = game.FindRom(last);
            if (found != null) game.Make(found);
            return found;
        }, false, startWith);
    }

    /* Once each time the launcher opens. Without an answer, or in a folder that isn't a release, nothing happens. */
    void LookForUpdate() {
        if (!game.IsRelease) return;
        Task.Factory.StartNew(() => {
            updater.CleanUp();
            return updater.Find(version);
        }).ContinueWith(done => {
            if (done.Exception != null) return;
            newer = done.Result;
            OfferUpdate();
        }, TaskScheduler.FromCurrentSynchronizationContext());
    }

    /* Waits while the game runs or something else is asked. When the game can't be made it doesn't wait, as an update may be what helps. */
    void OfferUpdate() {
        bool choosing = Find<UIElement>("RomAsk").IsVisible;
        string title = Find<TextBlock>("RomTitle").Text, text = Find<TextBlock>("RomText").Text, wrong = Find<TextBlock>("RomProblem").Text;
        bool canCancel = Find<UIElement>("RomCancel").Visibility == Visibility.Visible;
        if (newer == null || gameRunning || making || updating || asking || choosing && wrong == "") return;
        Release release = newer;
        newer = null;
        Action back = null;
        if (choosing) {
            back = () => AskRom(title, text, wrong, canCancel);
            CloseRom();
        }
        Ask("Version " + release.Version + " is out", "You have " + version.ToString(3) + ". Your saves, characters and ROM stay as they are."
            + (release.News == "" ? "" : "\n\nWhat's new:\n" + release.News), "Later", back, "Update now", () => Update(release, back));
    }

    /* Back is what to go on with if it fails, or null. */
    void Update(Release release, Action back) {
        updating = true;
        string title = "Updating to version " + release.Version;
        ShowBusy(title, "Downloading\u2026");
        var text = Find<TextBlock>("RomText");
        TaskScheduler here = TaskScheduler.FromCurrentSynchronizationContext();
        Task.Factory.StartNew(() => updater.Download(release, percent =>
            window.Dispatcher.BeginInvoke(new Action(() => { if (!making) text.Text = "Downloading\u2026 " + percent + "%"; })))).ContinueWith(download => {
            if (download.Exception != null) {
                UpdateFailed(download.Exception, back);
                return;
            }
            making = true; // from here it can't be closed
            text.Text = "The launcher opens again in a moment.";
            Task.Run(() => updater.Install(download.Result)).ContinueWith(install => {
                making = false;
                if (install.Exception != null) {
                    UpdateFailed(install.Exception, back);
                    return;
                }
                restart = true;
                window.Close();
            }, here);
        }, here);
    }

    void UpdateFailed(AggregateException why, Action back) {
        updating = false;
        CloseRom();
        Ask("The update didn't work", why.GetBaseException().Message + "\n\nYou can keep playing, or get the new version from its page.", "Keep playing", back, "Open the page", () => {
            if (back != null) back();
            try {
                using (Process.Start(new ProcessStartInfo(Updater.Page) { UseShellExecute = true })) { }
            } catch (Win32Exception e) {
                ShowProblem("The page couldn't be opened. " + e.Message);
            }
        });
    }

    void ShowBusy(string title, string text) {
        AskRom(title, text, null, false);
        Find<UIElement>("RomButtons").Visibility = Visibility.Collapsed;
    }

    const string FirstRomTitle = "Choose your Super Mario 64 ROM";
    const string FirstRomText = "The game takes its levels, pictures and sounds from your own ROM. It has to be the original USA version, "
                              + "as a .z64, .n64 or .v64 file. You only choose it once, and the file isn't changed.";

    void PickRom() {
        var dialog = new OpenFileDialog { Title = FirstRomTitle, Filter = "N64 ROMs|*.z64;*.n64;*.v64|All files|*.*" };
        if (dialog.ShowDialog(window) != true) return;
        string chosen = dialog.FileName;
        MakeGame(() => { game.Make(chosen); return chosen; }, Find<UIElement>("RomCancel").Visibility == Visibility.Visible);
    }

    /* The work returns the ROM it used, or null when there was none. The window stays alive meanwhile. */
    void MakeGame(Func<string> work, bool canCancel, string startWith = null) {
        making = true;
        ShowBusy("Getting the game ready", "This takes a few seconds.");
        Task.Factory.StartNew(work).ContinueWith(done => {
            making = false;
            Exception e = done.Exception == null ? null : done.Exception.GetBaseException();
            if (e == null && done.Result != null) {
                romPath = done.Result;
                Remember();
                CloseRom();
                ShowRom();
                if (startWith != null) Start(startWith, true);
                return;
            }
            string wrong = e == null ? null : e is RomException ? e.Message : "Something went wrong: " + e.Message;
            AskRom(FirstRomTitle, FirstRomText, wrong, canCancel);
        }, TaskScheduler.FromCurrentSynchronizationContext());
    }

    void AskRom(string title, string text, string wrong, bool canCancel) {
        Find<TextBlock>("RomTitle").Text = title;
        Find<TextBlock>("RomText").Text = text;
        var problemText = Find<TextBlock>("RomProblem");
        problemText.Text = wrong ?? "";
        problemText.Visibility = wrong == null ? Visibility.Collapsed : Visibility.Visible;
        Find<UIElement>("RomButtons").Visibility = Visibility.Visible;
        Find<UIElement>("RomCancel").Visibility = canCancel ? Visibility.Visible : Visibility.Collapsed;
        Find<UIElement>("Main").IsEnabled = false;
        Find<UIElement>("RomAsk").Visibility = Visibility.Visible;
        window.UpdateLayout();
        Say(wrong == null ? Find<TextBlock>("RomTitle") : problemText);
        AutomationProperties.SetHelpText(Find<Button>("RomPick"), title + ". " + (wrong ?? text)); // read along with the button
        Find<Button>("RomPick").Focus();
    }

    void CloseRom() {
        Find<UIElement>("RomAsk").Visibility = Visibility.Collapsed;
        Find<UIElement>("Main").IsEnabled = true;
        Refresh();
        (continueRun.IsDefault ? continueRun : newRun).Focus();
    }

    /* Mario and the coins come from the ROM too. Without it there's just no picture. */
    void LoadPreview() {
        string path = romPath;
        if (preview.IsLoaded || loadingPreview) return;
        loadingPreview = true;
        Task.Factory.StartNew(() => {
            path = game.FindRom(path);
            return path == null ? null : new RomModel(Rom.Read(path));
        }).ContinueWith(done => {
            loadingPreview = false;
            if (done.Exception != null || done.Result == null) return;
            if (string.IsNullOrEmpty(romPath)) {
                romPath = path;
                ShowRom();
            }
            preview.Load(done.Result);
            shown = null; // a character may have been waiting for this
            ShowWho();
            preview.Show(plan);
            Find<UIElement>("Preview").Visibility = Visibility.Visible;
            RunPreview();
        }, TaskScheduler.FromCurrentSynchronizationContext());
    }

    bool loadingPreview;

    void RunPreview() { preview.Run(!gameRunning && window.WindowState != WindowState.Minimized); }

    void ShowRom() {
        LoadPreview();
        Find<UIElement>("RomRow").Visibility = game.IsRelease ? Visibility.Visible : Visibility.Collapsed;
        var name = Find<TextBlock>("RomName");
        name.Text = string.IsNullOrEmpty(romPath) ? "None yet" : Path.GetFileName(romPath);
        name.ToolTip = string.IsNullOrEmpty(romPath) ? null : romPath;
    }

    void Start(string arguments, bool justMade = false) {
        if (IsGameRunning()) {
            WatchGame();
            return;
        }
        Remember();
        bool missing = game.IsRelease && !File.Exists(game.GamePath);
        if (missing && !justMade) {
            PrepareGame(arguments);
            return;
        }
        if (missing) {
            ShowProblem("Something removed the game right after it was made, perhaps your virus scanner. Allow this folder there, then press Start again.");
            return;
        }
        try {
            var info = new ProcessStartInfo(game.GamePath, arguments + (IsOn(fullscreen) ? " --fullscreen" : " --windowed")
                + (IsOn(freeCamera) ? " --free-camera" : " --original-camera")
                + (IsOn(drawFar) ? " --draw-far" : "") + (IsOn(textureFix) ? " --texture-fix" : "") + saveArgument) {
                UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(game.GamePath)
            };
            info.EnvironmentVariables["RANDO_TELL"] = ToldFile();
            using (Process.Start(info)) { }
        } catch (Win32Exception e) {
            ShowProblem("The game couldn't be started. " + e.Message);
            return;
        }
        gameRunning = true;
        RunPreview();
        Refresh();
        window.WindowState = WindowState.Minimized;
    }

    static bool IsGameRunning() {
        Process[] games = Process.GetProcessesByName(Path.GetFileNameWithoutExtension(GameFiles.GameFile));
        foreach (Process p in games) p.Dispose();
        return games.Length > 0;
    }

    /* Comes back, with new star counts, when the game closes. */
    void WatchGame() {
        bool running = IsGameRunning();
        if (running && gameRunning) Listen();
        if (running == gameRunning) return;
        gameRunning = running;
        RunPreview();
        if (!askedWhy) CloseAsk(); // the files may have changed
        configRead = running;
        ReadFiles();
        if (running) return;
        ShowFile(slot);
        PrepareGame(); // an update can have come meanwhile
        if (window.WindowState == WindowState.Minimized) window.WindowState = WindowState.Normal;
        if (!making && !Find<UIElement>("RomAsk").IsVisible) Listen();
    }

    string MemoryFile { get { return Path.Combine(saveFolder, "launcher.txt"); } }

    void Remember() {
        try {
            Directory.CreateDirectory(saveFolder);
            File.WriteAllLines(MemoryFile, new[] { (slot + 1).ToString(), draft.Code, draft.Looks, IsOn(dark) ? "dark" : "light",
                IsOn(drawFar) ? "draw far" : "draw near", IsOn(textureFix) ? "fixed textures" : "original textures", RomLine + romPath,
                CharacterLine + (draft.IsSecret ? "" : draft.Character) });
        } catch (IOException) { // only the last choices are lost
        } catch (UnauthorizedAccessException) {
        }
    }

    const string RomLine = "rom ", CharacterLine = "character "; // a secret one is only in the code

    void Recall() {
        drawFar.IsChecked = textureFix.IsChecked = true; // until you turn them off
        try {
            string[] lines = File.Exists(MemoryFile) ? File.ReadAllLines(MemoryFile) : new string[0];
            int file;
            dark.IsChecked = lines.Contains("dark");
            drawFar.IsChecked = !lines.Contains("draw near");
            textureFix.IsChecked = !lines.Contains("original textures");
            romPath = lines.Where(l => l.StartsWith(RomLine, StringComparison.Ordinal)).Select(l => l.Substring(RomLine.Length)).FirstOrDefault(l => l != "");
            if (lines.Length < 3) return;
            if (int.TryParse(lines[0], out file) && file >= 1 && file <= 4) slot = file - 1;
            if (draft.TryPaste(lines[1].Replace("SMR1-", "SMR2-")) == CodeResult.Ok) draft.TrySetLooks(lines[2]);
            string chosen = lines.Where(l => l.StartsWith(CharacterLine, StringComparison.Ordinal)).Select(l => l.Substring(CharacterLine.Length)).FirstOrDefault() ?? "";
            if (chosen != "") draft.Character = chosen;
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
    }

    [DllImport("user32.dll")] static extern bool AllowSetForegroundWindow(int process);
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr window);

    void ComeForward() {
        if (window.WindowState == WindowState.Minimized) window.WindowState = WindowState.Normal;
        SetForegroundWindow(new WindowInteropHelper(window).Handle);
    }

    /* For tests/rando/launcher_ui.ps1: saves a picture of itself where a file asks for one, since Windows draws nothing
     * on a desktop that isn't shown. */
    void TakePictures(string asked) {
        var look = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
        look.Tick += (s, e) => {
            if (!File.Exists(asked) || !window.IsLoaded) return;
            var root = (FrameworkElement)window.Content;
            double scale = PresentationSource.FromVisual(window).CompositionTarget.TransformToDevice.M11;
            var picture = new RenderTargetBitmap((int)(root.ActualWidth * scale), (int)(root.ActualHeight * scale), 96 * scale, 96 * scale, PixelFormats.Pbgra32);
            picture.Render(window);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(picture));
            using (FileStream file = File.Create(asked + ".png")) png.Save(file);
            File.Delete(asked);
        };
        look.Start();
    }

    /* Two launchers in one folder would make the same game at once. The second shows the first one's window instead. */
    static EventWaitHandle OnlyOne(out bool first) {
        byte[] folder = Encoding.UTF8.GetBytes(AppDomain.CurrentDomain.BaseDirectory.ToLowerInvariant());
        using (var sha = SHA256.Create()) {
            try {
                return new EventWaitHandle(false, EventResetMode.AutoReset, "SM64 Randomizer " + BitConverter.ToString(sha.ComputeHash(folder)), out first);
            } catch (UnauthorizedAccessException) { // it was opened as administrator
                first = true;
                return new EventWaitHandle(false, EventResetMode.AutoReset);
            }
        }
    }

    [STAThread]
    static void Main(string[] args) {
        bool first, restart;
        using (EventWaitHandle called = OnlyOne(out first)) {
            if (!first) {
                AllowSetForegroundWindow(-1);
                called.Set();
                return;
            }
            // Windows only gives the thread this once the window is running, and a remembered character is read before that
            SynchronizationContext.SetSynchronizationContext(new DispatcherSynchronizationContext());
            var launcher = new Launcher(args);
            string asked = Environment.GetEnvironmentVariable("RANDO_PICTURE");
            if (asked != null) launcher.TakePictures(asked);
            RegisteredWaitHandle waiting = ThreadPool.RegisterWaitForSingleObject(called,
                (state, late) => launcher.window.Dispatcher.BeginInvoke(new Action(launcher.ComeForward)), null, -1, false);
            new Application().Run(launcher.window);
            waiting.Unregister(null);
            restart = launcher.restart;
        }
        if (!restart) return; // only now, or the new one would bring this one forward
        string again = string.Join(" ", args.Select(a => "\"" + a.TrimEnd('\\') + "\""));
        if (!new Updater(AppDomain.CurrentDomain.BaseDirectory, Assembly.GetExecutingAssembly().Location, "off").Reopen(again, 20)) // there's no window left to say it in
            MessageBox.Show("The update is in, but the launcher couldn't be opened again. Please open it yourself.", "SM64 Randomizer PC");
    }
}
