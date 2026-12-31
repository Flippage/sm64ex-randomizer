using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;

/* Its message is for the player. */
public sealed class UpdateException : Exception {
    public UpdateException(string message) : base(message) { }
}

/* A release on GitHub. */
public sealed class Release {
    public const string FileName = "SM64-Randomizer-PC.zip";
    const long MostBytes = 200000000;
    const int MostLines = 6, MostLetters = 170;

    public Version Version;
    public string Address, Digest, News;
    public long Size;

    /* Null when it isn't something to update from. Downloads have to come from the given address. */
    public static Release Read(string json, string from) {
        try {
            var all = new JavaScriptSerializer { MaxJsonLength = 10000000 }.DeserializeObject(json) as Dictionary<string, object>;
            if (all == null || Equals(Get(all, "draft"), true) || Equals(Get(all, "prerelease"), true)) return null;
            Version version;
            if (!Version.TryParse((Get(all, "tag_name") as string ?? "").TrimStart('v'), out version)) return null;
            var file = (Get(all, "assets") as object[] ?? new object[0]).OfType<Dictionary<string, object>>().FirstOrDefault(a => Equals(Get(a, "name"), FileName));
            if (file == null) return null;
            Uri address;
            string digest = Get(file, "digest") as string ?? "";
            long size = Convert.ToInt64(Get(file, "size"));
            if (!Uri.TryCreate(Get(file, "browser_download_url") as string, UriKind.Absolute, out address)
                || !address.AbsoluteUri.StartsWith(from, StringComparison.Ordinal)
                || !Regex.IsMatch(digest, "^sha256:[0-9a-fA-F]{64}$") || size <= 0 || size > MostBytes) return null;
            return new Release { Version = Three(version), Address = address.AbsoluteUri, Digest = digest.Substring(7).ToLowerInvariant(), Size = size,
                                 News = ReadNews(Get(all, "body") as string ?? "") };
        } catch (Exception e) {
            if (e is ArgumentException || e is InvalidOperationException || e is FormatException || e is InvalidCastException || e is OverflowException) return null;
            throw;
        }
    }

    static object Get(Dictionary<string, object> from, string key) {
        object value;
        return from.TryGetValue(key, out value) ? value : null;
    }

    static Version Three(Version v) { return new Version(v.Major, v.Minor, Math.Max(v.Build, 0)); }

    public bool IsAfter(Version current) { return Version > Three(current); }

    /* The list under "What's new", without GitHub's marks. */
    static string ReadNews(string body) {
        var lines = body.Replace("\r", "").Split('\n').SkipWhile(l => l.IndexOf("What's new", StringComparison.OrdinalIgnoreCase) < 0).Skip(1)
            .TakeWhile(l => !Regex.IsMatch(l, @"^(\*\*[^*]+\*\*\s*$|#|\*\*Updating)")).Where(l => Regex.IsMatch(l, @"^[-*] "))
            .Select(l => "\u2022 " + Shorten(Regex.Replace(Regex.Replace(l.Substring(2), @"\[([^\]]*)\]\([^)]*\)", "$1"), "[*`]", "").Trim())).ToList();
        if (lines.Count > MostLines) {
            lines.RemoveRange(MostLines, lines.Count - MostLines);
            lines.Add("\u2022 And more");
        }
        return string.Join("\n", lines);
    }

    static string Shorten(string line) {
        if (line.Length <= MostLetters) return line;
        int end = line.LastIndexOf(' ', MostLetters);
        return line.Substring(0, end > 0 ? end : MostLetters).TrimEnd(' ', ',', '.', ';', ':') + "\u2026";
    }
}

/* Finds a newer release on GitHub, and puts it in place of this one. */
public sealed class Updater {
    const string Project = "https://github.com/Flippage/sm64ex-randomizer/releases/";
    public const string Latest = "https://api.github.com/repos/Flippage/sm64ex-randomizer/releases/latest";
    public const string Downloads = Project + "download/", Page = Project + "latest";
    const string LauncherFile = "SM64 Randomizer.exe", New = ".new-version", Old = ".old-version";
    const long MostBytes = 500000000;

    readonly string folder, launcher, from;
    public readonly string Source; // null for none

    /* Tests give a source of their own, which only works on this computer, or "off". */
    public Updater(string folder, string launcher, string source) {
        this.folder = folder;
        this.launcher = launcher;
        Uri test;
        bool local = Uri.TryCreate(source, UriKind.Absolute, out test) && test.Scheme == Uri.UriSchemeHttp && test.IsLoopback;
        Source = source == "off" ? null : local ? source : Latest;
        from = local ? test.GetLeftPart(UriPartial.Authority) + "/" : Downloads;
    }

    static HttpWebRequest Ask(string address) {
        var request = (HttpWebRequest)WebRequest.Create(address);
        request.UserAgent = "SM64-Randomizer-Launcher"; // GitHub wants a name
        request.Timeout = 15000;
        request.ReadWriteTimeout = 30000;
        return request;
    }

    /* Null when there's none, or no way to tell. */
    public Release Find(Version current) {
        if (Source == null) return null;
        try {
            using (WebResponse answer = Ask(Source).GetResponse())
            using (var text = new StreamReader(answer.GetResponseStream(), Encoding.UTF8)) {
                Release found = Release.Read(text.ReadToEnd(), from);
                return found != null && found.IsAfter(current) ? found : null;
            }
        } catch (WebException) {
        } catch (IOException) { }
        return null;
    }

    /* Progress is in percent. */
    public byte[] Download(Release release, Action<int> progress) {
        const string Damaged = "The download didn't arrive whole.";
        try {
            var bytes = new byte[release.Size];
            using (WebResponse answer = Ask(release.Address).GetResponse())
            using (Stream stream = answer.GetResponseStream()) {
                int have = 0, told = -1;
                while (have < bytes.Length) {
                    int more = stream.Read(bytes, have, Math.Min(65536, bytes.Length - have));
                    if (more == 0) throw new UpdateException(Damaged);
                    have += more;
                    int percent = (int)(have * 100L / bytes.Length);
                    if (percent != told) progress(told = percent);
                }
                if (stream.ReadByte() >= 0) throw new UpdateException(Damaged);
            }
            using (var sha = SHA256.Create())
                if (BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-", "").ToLowerInvariant() != release.Digest) throw new UpdateException(Damaged);
            return bytes;
        } catch (WebException e) {
            throw new UpdateException("It couldn't be downloaded. " + e.Message);
        } catch (IOException e) {
            throw new UpdateException("It couldn't be downloaded. " + e.Message);
        }
    }

    /* Only plain names: nothing goes in another folder, and the player's own game is made by the launcher. */
    static bool IsAllowed(string name) {
        return name != "" && name.IndexOfAny(Path.GetInvalidFileNameChars()) < 0 && !name.EndsWith(".") && !name.EndsWith(" ")
            && !Regex.IsMatch(name, @"^(CON|PRN|AUX|NUL|COM\d|LPT\d)(\..*)?$", RegexOptions.IgnoreCase)
            && !name.Equals(GameFiles.GameFile, StringComparison.OrdinalIgnoreCase);
    }

    static Dictionary<string, byte[]> Unpack(byte[] download) {
        const string Wrong = "The download isn't a version of this game.";
        var files = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
        try {
            using (var zip = new ZipArchive(new MemoryStream(download), ZipArchiveMode.Read)) {
                if (zip.Entries.Sum(e => e.Length) > MostBytes) throw new UpdateException(Wrong);
                foreach (ZipArchiveEntry entry in zip.Entries) {
                    if (!IsAllowed(entry.FullName) || files.ContainsKey(entry.FullName)) throw new UpdateException(Wrong);
                    var bytes = new MemoryStream();
                    using (Stream stream = entry.Open()) stream.CopyTo(bytes);
                    files[entry.FullName] = bytes.ToArray();
                }
            }
        } catch (InvalidDataException) {
            throw new UpdateException(Wrong);
        }
        if (!files.ContainsKey(LauncherFile) || !files.ContainsKey("game.dat")) throw new UpdateException(Wrong);
        return files;
    }

    /* All of it or nothing. Windows lets a program that's running be renamed, so the old files step aside until CleanUp. */
    public void Install(byte[] download) {
        Dictionary<string, byte[]> files = Unpack(download);
        // The launcher last, under the name it has here
        var places = files.Keys.OrderBy(f => f.Equals(LauncherFile, StringComparison.OrdinalIgnoreCase))
            .Select(f => new { Bytes = files[f], Path = f.Equals(LauncherFile, StringComparison.OrdinalIgnoreCase) ? launcher : Path.Combine(folder, f) }).ToArray();
        var undo = new Stack<Action>();
        try {
            foreach (var place in places) {
                string path = place.Path;
                undo.Push(() => Forget(path + New));
                File.WriteAllBytes(path + New, place.Bytes);
            }
            foreach (var place in places) {
                string path = place.Path;
                if (File.Exists(path)) {
                    Delete(path + Old);
                    File.Move(path, path + Old);
                    undo.Push(() => File.Move(path + Old, path));
                }
                File.Move(path + New, path);
                undo.Push(() => File.Delete(path));
            }
        } catch (Exception e) {
            bool restored = true;
            foreach (Action back in undo) {
                try {
                    back();
                } catch (IOException) {
                    restored = false;
                } catch (UnauthorizedAccessException) {
                    restored = false;
                }
            }
            if (!restored) throw new UpdateException("Some files couldn't be put back. Download the game again, and unzip it over this folder.");
            if (!(e is IOException || e is UnauthorizedAccessException)) throw;
            throw new UpdateException(e is UnauthorizedAccessException
                ? "Windows doesn't let the launcher change this folder. Move the whole folder somewhere else, such as Documents, and try again."
                : "A file couldn't be replaced. " + e.Message);
        }
    }

    /* Starts the launcher that's there now. A virus scanner can keep it busy at first, or take it away: then the old one comes back. */
    public bool Reopen(string arguments, int tries) {
        for (int i = 0; i < tries; i++) {
            if (i > 0) Thread.Sleep(500);
            try {
                if (!File.Exists(launcher) && File.Exists(launcher + Old)) File.Move(launcher + Old, launcher);
                using (Process.Start(new ProcessStartInfo(launcher, arguments) { UseShellExecute = false })) { }
                return true;
            } catch (Win32Exception) {
            } catch (IOException) {
            } catch (UnauthorizedAccessException) { }
        }
        return false;
    }

    /* What the last update left. */
    public void CleanUp() {
        try {
            foreach (string f in Directory.GetFiles(folder).Where(f => f.EndsWith(Old) || f.EndsWith(New))) Forget(f);
        } catch (IOException) {
        } catch (UnauthorizedAccessException) { }
    }

    static void Delete(string path) {
        if (!File.Exists(path)) return;
        File.SetAttributes(path, FileAttributes.Normal); // read-only files can be renamed, but not deleted
        File.Delete(path);
    }

    static void Forget(string path) {
        try {
            Delete(path);
        } catch (IOException) {
        } catch (UnauthorizedAccessException) { }
    }
}
