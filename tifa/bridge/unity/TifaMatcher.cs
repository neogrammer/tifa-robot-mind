// T.I.F.A., q41 (25 November 2026): her eyes' matcher inside the headset (item 4 of the user's list of 23 November:
// "Her eyes' matcher inside the headset. There is no mind change, and her first guess by look then works anywhere,
// even with the Pi out of reach.").
//
// Until now a picture her eyes kept went to tifa-eyes on the Raspberry Pi 5 (TifaAdvisor.AskLook: CLIP ViT-B/16, her
// 67 names), and came back as a look: the name it looks most like, and how sure. This is the same matcher run in her
// own head: the picture half of the same model (StreamingAssets/tifa-look/vision_model.onnx), her names and their
// vectors as the Pi worked them out (names.txt, names.npy), by the onnxruntime library the app ships with her voice
// (libonnxruntime.so), through her advisor's library (tifa_advisor_look_*: include/tifa/look_c_api.h). The steps are
// the Pi's, so the same picture gets the same look (her 43 pictures: the same name every time, sure to the third
// place). Nothing of her mind changes: a look goes into an observation as it did.
//
// (TifaLook.cs is her look, the body she is drawn with: this is another thing.)
//
// TifaAdvisor adds this component to her when its Look In Headset is ticked, asks it first, and asks the Pi's matcher
// only while this one is not ready (the first start after an install copies the model out of the APK, about 345 MB,
// once: a few seconds; then opening it takes a second or two, on a thread of its own). A look takes about half a
// second on that thread; her frame rate does not wait for it.
//
// The files, in Assets/StreamingAssets/tifa-look/ (the PC's Downloads\tifa-quest-2\models\tifa-look has them, from
// the Pi's ~/tifa-vision):
//   vision_model.onnx   the picture half of Xenova's clip-vit-base-patch16, as the Pi runs it
//   names.txt           her names, one a line
//   names.npy           their vectors (the Pi's names-<tag>.npy)
//   model.txt           a line a file, "name bytes md5": what is copied out, and when it has changed (a copy is
//                       kept beside what was copied out; a file whose line is another now is copied out again)
// Without them (or without the library) she is as she was: the Pi's matcher when it is in reach.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Threading;
using UnityEngine;
using UnityEngine.Networking;

public class TifaMatcher : MonoBehaviour
{
    [Tooltip("The folder in StreamingAssets with the matcher's files (vision_model.onnx, names.txt, names.npy, model.txt).")]
    public string folder = "tifa-look";
    [Tooltip("How many threads a look may use (2, as the Pi's).")]
    [Range(1, 4)] public int threads = 2;
    public bool logToConsole = true;

    [Header("Read-only")]
    public string status = "not started";
    public int looksAsked, looksMade, looksFailed;
    public float lastMs, meanMs;
    public string lastLook = "";

    /// A look as it came back: the picture's handle, the name it looks most like among her names, how sure.
    public class Made
    {
        public string picture, name, json;
        public float sure, ms;
    }

    /// Open, and a picture can be asked about.
    public bool Ready => ready && !closing;

    class Job
    {
        public string picture;
        public Color32[] px;
        public int w, h;
    }

    volatile bool ready, closing;
    Thread worker;
    readonly object gate = new object();
    readonly Queue<Job> jobs = new Queue<Job>();
    readonly Queue<Made> made = new Queue<Made>();
    readonly Queue<string> notes = new Queue<string>();  // the worker's lines, for the console and the status (said on the main thread)
    readonly AutoResetEvent wake = new AutoResetEvent(false);
    static readonly string[] Files = { "vision_model.onnx", "names.npy", "names.txt" };

    IEnumerator Start()
    {
        string dir = null;
        string src = Application.streamingAssetsPath + "/" + folder;
        if (!src.Contains("://"))
        {
            // The Editor and Windows: StreamingAssets is a folder, read where it is.
            foreach (var f in Files)
                if (!File.Exists(Path.Combine(src, f)))
                {
                    status = "no matcher in this build (" + folder + "/" + f + ")";
                    yield break;
                }
            dir = src;
        }
        else
        {
            // The headset: inside the APK, where only a request reads. model.txt says what there is; what is already
            // copied out and the same size stays (a new build with the same model copies nothing).
            dir = Path.Combine(Application.persistentDataPath, folder);
            string list = null;
            using (var req = UnityWebRequest.Get(src + "/model.txt"))
            {
                yield return req.SendWebRequest();
                if (req.result == UnityWebRequest.Result.Success) list = req.downloadHandler.text;
            }
            if (string.IsNullOrEmpty(list))
            {
                status = "no matcher in this build (" + folder + "/model.txt)";
                if (logToConsole) Debug.Log("Tifa matcher: " + status + ": her eyes' matcher is the Pi's, when it is in reach");
                yield break;
            }
            var want = new Dictionary<string, long>();
            var lineOf = new Dictionary<string, string>();
            foreach (var line in list.Split('\n'))
            {
                var part = line.Trim().Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                if (part.Length < 2 || !long.TryParse(part[1], NumberStyles.Integer, CultureInfo.InvariantCulture, out long bytes)) continue;
                want[part[0]] = bytes;
                lineOf[part[0]] = string.Join(" ", part);
            }
            // What was copied out before, as that build's model.txt said it: a file whose line is another now (other
            // bytes, or the same count of them and another sum) is copied out again.
            var had = new Dictionary<string, string>();
            string kept = Path.Combine(dir, "model.txt");
            try
            {
                if (File.Exists(kept))
                    foreach (var line in File.ReadAllLines(kept))
                    {
                        var part = line.Trim().Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                        if (part.Length >= 2) had[part[0]] = string.Join(" ", part);
                    }
            }
            catch (Exception) { }
            var clock = System.Diagnostics.Stopwatch.StartNew();
            int copied = 0;
            string failed = null;
            try { Directory.CreateDirectory(dir); }
            catch (Exception e) { failed = e.Message; }
            foreach (var f in Files)
            {
                if (failed != null) break;
                if (!want.TryGetValue(f, out long bytes)) { failed = "model.txt does not list " + f; break; }
                string to = Path.Combine(dir, f);
                bool have = false;
                try { have = File.Exists(to) && new FileInfo(to).Length == bytes && had.TryGetValue(f, out string was) && was == lineOf[f]; }
                catch (Exception) { }
                if (have) continue;
                status = "copying " + f + " out of the app (once)";
                string part = to + ".part";
                var into = new DownloadHandlerFile(part) { removeFileOnAbort = true };
                using (var req = new UnityWebRequest(src + "/" + f, UnityWebRequest.kHttpVerbGET, into, null))
                {
                    yield return req.SendWebRequest();
                    if (req.result != UnityWebRequest.Result.Success) failed = f + ": " + req.error;
                }
                if (failed != null) break;
                try
                {
                    long got = new FileInfo(part).Length;
                    if (got != bytes) failed = f + ": " + got + " bytes copied, " + bytes + " wanted";
                    else
                    {
                        if (File.Exists(to)) File.Delete(to);
                        File.Move(part, to);
                        copied++;
                    }
                }
                catch (Exception e) { failed = f + ": " + e.Message; }
            }
            if (failed != null)
            {
                status = "not copied out: " + failed;
                Debug.LogWarning("Tifa matcher: her eyes' matcher is not in her head this run (" + failed + "): the Pi's, when it is in reach");
                yield break;
            }
            if (copied > 0 || !File.Exists(kept))
            {
                try { File.WriteAllText(kept, list); }
                catch (Exception) { }
            }
            if (copied > 0 && logToConsole) Debug.Log("Tifa matcher: " + copied + " of the matcher's files copied to " + dir + " (" + clock.ElapsedMilliseconds + " ms, once a model)");
        }
        if (closing) yield break;
        // Opening reads the model (a second or two): on the worker's thread, which then makes the looks.
        string options = "{\"model\":" + Quote(Path.Combine(dir, "vision_model.onnx")) + ",\"names\":" + Quote(Path.Combine(dir, "names.txt")) + ",\"vectors\":" +
                         Quote(Path.Combine(dir, "names.npy")) + ",\"runtime\":\"\",\"threads\":" + Mathf.Clamp(threads, 1, 4).ToString(CultureInfo.InvariantCulture) + "}";
        status = "opening";
        worker = new Thread(() => Work(options)) { IsBackground = true, Name = "TifaMatcher", Priority = System.Threading.ThreadPriority.BelowNormal };
        worker.Start();
    }

    static string Quote(string s)
    {
        return "\"" + (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
    }

    void Say(string line)
    {
        lock (gate) notes.Enqueue(line);
    }

    // The worker: opens the matcher, then a look a picture, in the order they were asked.
    void Work(string options)
    {
        try
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            if (!TifaAdvisorNative.LookOpen(options))
            {
                Say("!not opened: " + TifaAdvisorNative.LookError());
                return;
            }
            Say("=ready, " + TifaAdvisorNative.LookStatus() + ", opened in " + clock.ElapsedMilliseconds + " ms");
            ready = true;
            while (!closing)
            {
                Job job = null;
                lock (gate) { if (jobs.Count > 0) job = jobs.Dequeue(); }
                if (job == null)
                {
                    wake.WaitOne(500);
                    continue;
                }
                string json = TifaAdvisorNative.LookMatch(job.px, job.w, job.h);
                string why = json.Length == 0 ? TifaAdvisorNative.LookError() : "";
                lock (gate) made.Enqueue(new Made { picture = job.picture, json = json, name = why });  // (a failed look carries its reason in name, and no json)
            }
        }
        catch (Exception e)  // the library is not in the build, or not this one: she is as she was
        {
            Say("!not loaded: " + e.GetType().Name + ": " + e.Message);
        }
        finally
        {
            ready = false;
            try { TifaAdvisorNative.LookClose(); } catch (Exception) { }
        }
    }

    /// A picture her eyes kept: its handle and its PNG file. Read here, on the main thread; the look is made on the
    /// worker's and comes back through Take. False when the matcher is not ready or the file is no picture.
    public bool Ask(string picture, string path)
    {
        if (!Ready || string.IsNullOrEmpty(picture) || string.IsNullOrEmpty(path)) return false;
        Texture2D tex = null;
        try
        {
            var info = new FileInfo(path);
            if (!info.Exists || info.Length == 0 || info.Length > 4000000) return false;
            tex = new Texture2D(2, 2, TextureFormat.RGBA32, false);
            if (!tex.LoadImage(File.ReadAllBytes(path), false) || tex.width < 1 || tex.height < 1 || tex.width > 4096 || tex.height > 4096) return false;
            var job = new Job { picture = picture, px = tex.GetPixels32(), w = tex.width, h = tex.height };
            lock (gate) jobs.Enqueue(job);
            wake.Set();
            looksAsked++;
            return true;
        }
        catch (Exception e)
        {
            if (logToConsole) Debug.LogWarning("Tifa matcher: " + picture + " could not be read (" + e.Message + ")");
            return false;
        }
        finally
        {
            if (tex != null) Destroy(tex);
        }
    }

    /// The looks made since the last call.
    public List<Made> Take()
    {
        var all = new List<Made>();
        lock (gate)
        {
            while (made.Count > 0) all.Add(made.Dequeue());
        }
        var good = new List<Made>();
        foreach (var m in all)
        {
            // {"name":"chair","sure":0.830,"top":[["chair",0.830],...],"ms":412.0}
            string name = string.IsNullOrEmpty(m.json) ? "" : Text(m.json, "\"name\":\"");
            if (name.Length == 0 || !Number(m.json, "\"sure\":", out float sure))
            {
                looksFailed++;
                if (logToConsole) Debug.LogWarning("Tifa matcher: no look at " + m.picture + " (" + (string.IsNullOrEmpty(m.json) ? m.name : m.json) + ")");
                continue;
            }
            Number(m.json, "\"ms\":", out float ms);
            m.name = name;
            m.sure = sure;
            m.ms = ms;
            looksMade++;
            lastMs = ms;
            meanMs += (ms - meanMs) / looksMade;
            lastLook = m.json;
            good.Add(m);
        }
        return good;
    }

    // The text after `key` up to the next quote (her names have no quotes in them), and the number after `key`.
    static string Text(string json, string key)
    {
        int at = json.IndexOf(key, StringComparison.Ordinal);
        if (at < 0) return "";
        at += key.Length;
        int end = json.IndexOf('"', at);
        return end > at ? json.Substring(at, end - at) : "";
    }

    static bool Number(string json, string key, out float value)
    {
        value = 0f;
        int at = json.IndexOf(key, StringComparison.Ordinal);
        if (at < 0) return false;
        at += key.Length;
        int end = at;
        while (end < json.Length && (char.IsDigit(json[end]) || json[end] == '.' || json[end] == '-' || json[end] == 'e' || json[end] == 'E' || json[end] == '+')) end++;
        return end > at && float.TryParse(json.Substring(at, end - at), NumberStyles.Float, CultureInfo.InvariantCulture, out value);
    }

    void Update()
    {
        // What the worker had to say.
        while (true)
        {
            string line = null;
            lock (gate) { if (notes.Count > 0) line = notes.Dequeue(); }
            if (line == null) break;
            status = line.Substring(1);
            if (line[0] == '!') Debug.LogWarning("Tifa matcher: her eyes' matcher is not in her head this run (" + status + "): the Pi's, when it is in reach");
            else if (logToConsole) Debug.Log("Tifa matcher: her eyes' matcher is in her own head (" + status + ")");
        }
    }

    void OnDestroy()
    {
        closing = true;
        wake.Set();
        if (worker != null && worker.IsAlive) worker.Join(1500);
    }
}
