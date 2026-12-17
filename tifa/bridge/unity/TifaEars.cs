// Tifa's ears in Unity (iteration 12; on the headset since Tifa on the
// Quest 5). Put this on the Tifa GameObject next to TifaClient. It hands
// TifaClient the words heard since the last tick, each with how sure the ears
// are of it, and the noises they heard. Two ways of hearing:
//
//   On the headset (Tifa on the Quest 5; source Auto on Android): her ears
//   run in the app (libtifa_ears_native.so with Vosk, TifaEarsNative.cs) and
//   listen to the headset's own microphone, so what you say in the headset
//   reaches her. The words are yours: TifaClient gives them to you, the
//   visitor (your body when you are a person in her world; as a ghost, a
//   voice from where you are, which she goes to look for). Needs, in the
//   project: StreamingAssets/tifa-ears.zip (the Vosk model's files at its
//   root, vosk-model-small-en-us-0.15, with tifa-ears-calibration.json if you
//   made one), unpacked into the app's storage the first time (as the voice
//   is), and the two libraries in Plugins/Android/arm64-v8a. The first run
//   asks for the microphone in the headset: allow it. What she says herself
//   comes back through the microphone: while she speaks (TifaVoice), and for
//   a moment after, what the ears hear is let go as her own voice, but for a
//   stop that is not in her own words (ears_c_api.h).
//   Hold to speak (Tifa on the Quest 15; the user, 13 November: "to speak to
//   her, I not only have the mic on, but need to hold a button on the
//   controller ... when it is not being pressed all my noise into the mic
//   does not happen in the sim"): the microphone is heard only while the talk
//   button is held (the right trigger; a small "Speak" sign shows, TifaVrPanel).
//   With the button up the ears are fed silence, so nothing of your room
//   reaches her world, their clock runs on and a phrase under way is ended.
//   Until a controller has reported (both asleep), the microphone stays open.
//
//   Through the ears program (iteration 12; source Auto in the Editor): it
//   talks to tifa_ears (a program of its own that listens to the PC's
//   microphone) over TCP. Start tifa_ears first (tifa_ears.exe --model <the
//   Vosk model folder>), then press Play. Without it running, this component
//   says so once and TifaClient carries on with the Say box alone. Who is
//   speaking is TifaClient's business: the words are said by the person you
//   speak as ("speakAs"), or the nearest person within earshot.
//
// The protocol (bridge/PROTOCOL.md), the same both ways: one JSON line each way,
//   {"cmd":"heard"}  ->  {"heard":[{"word":"come here","conf":0.83,"t":12.4}],
//                         "sounds":[{"placed":false,"kind":"noise","level":0.4,"t":20.1}],"fed":21.5}
// The sounds (iteration 13) are noises: loud stretches that were not
// speech (a bang, a clap). A microphone has no direction, so they reach the
// mind as sounds from nowhere she can tell (TifaClient sends them so). With
// a stereo microphone (iteration 14: tifa_ears --stereo) each comes with
// "bearing" (degrees off straight ahead, + to her left), "relative" and
// "front_back" true: TifaClient passes the direction on.
// Her name (iteration 14): the ears write it "tifa" whatever the small
// model heard it as, so "Tifa, come here" reaches her with her name in it.
// Who spoke (iteration 15): with a stereo microphone a heard word comes with
// "bearing", "relative" and "front_back" too, like a noise: TifaClient gives
// the words to the person nearest that line (either way along it), and only
// then to the nearest person within earshot or the one you speak as.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using UnityEngine;
using UnityEngine.Networking;

public class TifaEars : MonoBehaviour
{
    public enum Source { Auto, Program, Headset }

    [Tooltip("Auto: the headset's microphone on Android, the tifa_ears program elsewhere.")]
    public Source source = Source.Auto;

    [Header("The ears program")]
    public string host = "127.0.0.1";
    public int port = 7779;

    [Header("On the headset (Tifa on the Quest 5)")]
    [Tooltip("The Vosk model's files at the root of a zip in StreamingAssets.")]
    public string earsZip = "tifa-ears.zip";
    [Tooltip("The rate asked of the microphone; the ears take whatever it gives.")]
    public int microphoneRate = 16000;
    [Tooltip("Tell the ears when she speaks, so her own voice through the microphone is let go.")]
    public bool letGoHerOwnVoice = true;
    [Tooltip("Check her words against the whole language (two recognizers); untick for the grammar alone.")]
    public bool check = true;

    [Header("Hold to speak (Tifa on the Quest 15)")]
    [Tooltip("The microphone is heard only while the talk button is held; with the button up nothing from it reaches her world. Untick for the open microphone of Quest 5 to 14.")]
    public bool holdToSpeak = true;
    [Tooltip("The button to hold (TifaVrRig's names). In the Editor without a headset: the space bar.")]
    public TifaVrRig.Button talkButton = TifaVrRig.Button.RightTrigger;
    [Tooltip("The microphone is heard for this long after the button comes up, in seconds, so the end of a last word is not cut off.")]
    [Range(0f, 1f)] public float releaseTail = 0.25f;

    [Header("Read-only")]
    public bool connected;          // the program's link is up, or the headset's ears are listening
    public string status = "";      // on the headset: what the ears are doing
    public int wordsHeard;          // phrases the ears handed over so far
    public string lastHeard = "";   // the last one, with how sure the ears were
    public float lastConfidence;
    public int noisesHeard;         // noises the ears handed over so far (iteration 13)
    public float lastNoiseLevel;
    [Tooltip("Quest 15: the microphone is heard now (the talk button is held, or was a moment ago); the times the button went down; the seconds heard so far.")]
    public bool talking;
    public int talks;
    public float talkedSeconds;

    /// True when the words are the headset wearer's (the headset's own
    /// microphone): TifaClient gives them to the visitor.
    public bool FromVisitor => onHeadset;

    /// <summary>
    /// True while the microphone is behind the talk button (hold to speak, a rig, and a controller
    /// that has reported). Then what the ears hear while she speaks is her own voice only if she is
    /// saying those very words: the microphone is fed only while the wearer holds the button to
    /// speak to her (the user's run of 13 November: their "yes" to her question was let go three
    /// times as her own voice).
    /// </summary>
    public bool ByButton => byButton;
    bool byButton;

    TcpClient client;
    StreamReader reader;
    StreamWriter writer;
    bool saidGone;

    // The headset's ears.
    bool onHeadset;
    IntPtr native = IntPtr.Zero;
    AudioClip mic;
    string micDevice;
    int readPos;
    float[] block;
    TifaVoice voice;
    bool sheSpeaks;
    bool quitting;
    // What the microphone gave, for the log (Tifa on the Quest 5: a muted
    // headset microphone gives silence, not an error).
    // Hold to speak (Quest 15).
    TifaVrRig rig;
    bool lookedForRig, talkHeld, saidOpenUntilControllers, saidHoldToSpeak;
    // q45d: the talk button charges her on her dock instead: the client that says so, and whether this hold is one.
    TifaClient charger;
    bool lookedForCharger, chargeHold;
    [Tooltip("q45d: holds of the talk button that charged her on her dock instead of opening the microphone.")]
    public int chargeHolds;
    float heardUntil = -1f;     // real time: the microphone is heard until then (the button, and the tail after it)
    float loudest;              // the loudest sample since the last look, 0 to 1
    float lookedAt;             // when that was (real time)
    bool saidSilent;
    int phrasesAtLook, ownAtLook;

    [Serializable]
    public class HeardWord { public string word; public float conf = 1f; public float t; public string check; public float bearing; public bool relative; public bool front_back; }
    [Serializable]
    public class HeardNoise { public bool placed; public string kind; public float level; public float t; public float bearing; public bool relative; public bool front_back; }
    [Serializable]
    class HeardReply { public HeardWord[] heard; public HeardNoise[] sounds; public float fed; }

    // The noises the last Poll() brought (iteration 13), for TifaClient.
    public readonly List<HeardNoise> noises = new List<HeardNoise>();

    void Start()
    {
        onHeadset = source == Source.Headset || (source == Source.Auto && Application.platform == RuntimePlatform.Android);
        if (onHeadset) StartCoroutine(PrepareHeadset());
        else Connect();
    }

    void OnDestroy()
    {
        quitting = true;
        reader?.Dispose();
        writer?.Dispose();
        client?.Close();
        if (mic != null) Microphone.End(micDevice);
        if (native != IntPtr.Zero)
        {
            TifaEarsNative.Destroy(native);
            native = IntPtr.Zero;
        }
        if (voice != null) voice.OnSpoken -= HerLine;
    }

    // ---- through the ears program ----

    void Connect()
    {
        try
        {
            client = new TcpClient(host, port);
            var stream = client.GetStream();
            stream.ReadTimeout = 300;
            reader = new StreamReader(stream, Encoding.UTF8);
            writer = new StreamWriter(stream, new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
            connected = true;
            Debug.Log($"Tifa: ears connected to tifa_ears at {host}:{port}");
        }
        catch (Exception e)
        {
            connected = false;
            if (!saidGone)
            {
                saidGone = true;
                Debug.Log($"Tifa: no ears (tifa_ears not running? {e.Message}): the Say box is all she hears.");
            }
        }
    }

    // ---- on the headset ----

    string EarsDir => Path.Combine(Application.persistentDataPath, "tifa-ears");

    IEnumerator PrepareHeadset()
    {
        status = "loading the ears' library";
        string version = TifaEarsNative.Version();
        if (version.StartsWith("not loaded"))
        {
            status = "no ears: the ears' library is not in the app (" + version + "); the phrase board still works";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        if (!TifaEarsNative.HasVosk())
        {
            status = "no ears: the ears' library was built without Vosk (build-android.bat needs VOSK_ANDROID)";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        Debug.Log("Tifa ears: inside the app (" + version + ")");
        // The model: unpacked from the zip the first time (or when the zip changes).
        status = "unpacking the ears";
        string zipPath = Path.Combine(Application.streamingAssetsPath, earsZip);
        byte[] zip = null;
        string err = null;
        if (zipPath.Contains("://"))
        {
            using (var req = UnityWebRequest.Get(zipPath))  // inside the APK: only a request reads it
            {
                yield return req.SendWebRequest();
                if (req.result != UnityWebRequest.Result.Success) err = req.error;
                else zip = req.downloadHandler.data;
            }
        }
        else
        {
            try { zip = File.ReadAllBytes(zipPath); }
            catch (Exception e) { err = e.Message; }
        }
        if (zip == null)
        {
            status = "no ears: cannot read StreamingAssets/" + earsZip + " (" + err + ")";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        string marker = Path.Combine(EarsDir, "unpacked-" + zip.Length + ".txt");
        if (!File.Exists(marker) || !File.Exists(Path.Combine(EarsDir, "am", "final.mdl")))
        {
            string unpackError = null;
            bool done = false;
            var t = new Thread(() =>
            {
                try
                {
                    if (Directory.Exists(EarsDir)) Directory.Delete(EarsDir, true);  // another zip's files must not linger
                    Unpack(zip, EarsDir);
                    File.WriteAllText(marker, DateTime.Now.ToString("s") + "\n");
                }
                catch (Exception e) { unpackError = e.Message; }
                done = true;
            });
            t.IsBackground = true;
            t.Start();
            while (!done) yield return null;
            if (unpackError != null)
            {
                status = "no ears: could not unpack the model (" + unpackError + ")";
                Debug.LogWarning("Tifa: " + status);
                yield break;
            }
            Debug.Log("Tifa ears: the model is unpacked to " + EarsDir);
        }
        zip = null;
        // The model loads in a second or two: off the main thread.
        status = "loading the model";
        IntPtr made = IntPtr.Zero;
        string loadError = null;
        bool loaded = false;
        string options = "{\"model\":\"" + Escape(EarsDir) + "\",\"check\":" + (check ? "true" : "false") + "}";
        var lt = new Thread(() =>
        {
            try
            {
                made = TifaEarsNative.Create(options);
                if (made == IntPtr.Zero) loadError = TifaEarsNative.LastError();
            }
            catch (Exception e) { loadError = e.Message; }
            loaded = true;
        });
        lt.IsBackground = true;
        lt.Start();
        while (!loaded) yield return null;
        if (made == IntPtr.Zero)
        {
            status = "no ears: " + loadError;
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        if (quitting)
        {
            TifaEarsNative.Destroy(made);
            yield break;
        }
        native = made;
        LogFromEars();
        // The microphone: the headset asks you once.
#if UNITY_ANDROID && !UNITY_EDITOR
        if (!UnityEngine.Android.Permission.HasUserAuthorizedPermission(UnityEngine.Android.Permission.Microphone))
        {
            status = "asking for the microphone (allow it in the headset)";
            Debug.Log("Tifa ears: " + status);
            UnityEngine.Android.Permission.RequestUserPermission(UnityEngine.Android.Permission.Microphone);
            float asked = Time.realtimeSinceStartup;
            while (!UnityEngine.Android.Permission.HasUserAuthorizedPermission(UnityEngine.Android.Permission.Microphone))
            {
                if (Time.realtimeSinceStartup - asked > 120f)
                {
                    status = "no microphone: it was not allowed (the phrase board still works; allow it in the headset's settings for this app and start her again)";
                    Debug.LogWarning("Tifa: " + status);
                    yield break;
                }
                yield return new WaitForSecondsRealtime(0.5f);
            }
        }
#endif
        if (Microphone.devices.Length == 0)
        {
            status = "no microphone on this device (the phrase board still works)";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        micDevice = Microphone.devices[0];
        mic = Microphone.Start(micDevice, true, 2, microphoneRate);
        if (mic == null)
        {
            status = "no microphone: it would not start";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        float started = Time.realtimeSinceStartup;
        while (Microphone.GetPosition(micDevice) <= 0)
        {
            if (Time.realtimeSinceStartup - started > 5f)
            {
                status = "no microphone: it gave no sound in five seconds";
                Debug.LogWarning("Tifa: " + status);
                yield break;
            }
            yield return null;
        }
        readPos = Microphone.GetPosition(micDevice);
        block = new float[Mathf.Max(1, mic.frequency / 100)];  // a hundredth of a second
        voice = GetComponent<TifaVoice>();
        if (voice != null && letGoHerOwnVoice) voice.OnSpoken += HerLine;
        connected = true;
        status = "listening (" + micDevice + ", " + mic.frequency + " Hz)";
        Debug.Log("Tifa ears: listening to the headset's microphone (" + micDevice + ", " + mic.frequency + " Hz" +
                  (voice != null && letGoHerOwnVoice ? "; her own voice let go" : "") + ")");
    }

    static string Escape(string s) => (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"");

    static void Unpack(byte[] zip, string dir)
    {
        Directory.CreateDirectory(dir);
        using (var ms = new MemoryStream(zip))
        using (var za = new ZipArchive(ms, ZipArchiveMode.Read))
        {
            foreach (var entry in za.Entries)
            {
                string name = entry.FullName.Replace('\\', '/');
                while (name.StartsWith("./")) name = name.Substring(2);
                if (name.Length == 0 || name.EndsWith("/") || name.Contains("..")) continue;
                string path = Path.Combine(dir, name.Replace('/', Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                using (var src = entry.Open())
                using (var dst = File.Create(path))
                    src.CopyTo(dst);
            }
        }
    }

    // She starts a line: what the microphone hears now is her own voice.
    void HerLine(string words, bool loud)
    {
        if (native == IntPtr.Zero) return;
        TifaEarsNative.Self(native, words);
        sheSpeaks = true;
    }

    void Update()
    {
        if (native == IntPtr.Zero || mic == null || block == null) return;  // not listening yet
        // She has finished speaking: the ears hear others again (after a moment).
        if (sheSpeaks && (voice == null || !voice.Speaking))
        {
            TifaEarsNative.Self(native, null);
            sheSpeaks = false;
        }
        // What the microphone recorded since the last frame, a hundredth of a
        // second at a time, pushed to the ears (they hear it on a thread of
        // their own).
        int total = mic.samples;
        int pos = Microphone.GetPosition(micDevice);
        int avail = pos - readPos;
        if (avail < 0) avail += total;
        if (avail > total / 2)
        {
            readPos = pos;  // a long stall: skip to now rather than hear old sound late
            return;
        }
        bool open = MicrophoneHeard();
        while (avail >= block.Length)
        {
            int n = Mathf.Min(block.Length, total - readPos);
            float[] buf = n == block.Length ? block : new float[n];  // the piece before the clip loops
            mic.GetData(buf, readPos);
            for (int i = 0; i < n; i++) loudest = Mathf.Max(loudest, Mathf.Abs(buf[i]));  // (the microphone itself, heard or not: a muted one is still found out)
            if (!open) Array.Clear(buf, 0, n);  // Quest 15: the talk button is up: silence
            else talkedSeconds += (float)n / Mathf.Max(1, mic.frequency);
            TifaEarsNative.Push(native, buf, n, mic.frequency);
            readPos = (readPos + n) % total;
            avail -= n;
        }
        LogFromEars();
        LookAtTheMicrophone();
    }

    // Quest 15: is the microphone heard this frame? Always, without hold to speak. With it: while
    // the talk button is held and for releaseTail after; and, so that nobody is left unable to
    // speak to her, for as long as there is no rig to ask or no controller has reported yet.
    bool MicrophoneHeard()
    {
        if (!holdToSpeak)
        {
            talking = false;
            byButton = false;
            return true;
        }
        if (rig == null && !lookedForRig)
        {
            rig = FindFirstObjectByType<TifaVrRig>();
            lookedForRig = true;
            if (rig == null) Debug.Log("Tifa ears: hold to speak is on, but there is no TifaVrRig in the scene to ask for the button: the microphone stays open");
        }
        if (rig == null)
        {
            talking = false;
            byButton = false;
            return true;
        }
        if (!rig.ControllersReport)
        {
            if (!saidOpenUntilControllers)
            {
                saidOpenUntilControllers = true;
                Debug.Log("Tifa ears: hold to speak: no controller has reported yet, so the microphone is open until one does");
            }
            talking = false;
            byButton = false;
            return true;
        }
        byButton = true;
        bool held = rig.Held(talkButton);
        // q45d (the user, 15 December: "the other trigger charges her faster when she is charging instead of speaking"):
        // a hold of the talk button that begins or goes on while she charges on her dock charges her (TifaClient's Fast
        // Charge Per Second): the microphone stays shut until the button is let go.
        if (held)
        {
            if (!lookedForCharger)
            {
                charger = GetComponent<TifaClient>();
                lookedForCharger = true;
            }
            if (!chargeHold && charger != null && charger.TalkButtonCharges)
            {
                chargeHold = true;
                chargeHolds++;
                if (chargeHolds == 1) Debug.Log("Tifa ears: the talk button is held while she charges on her dock: it charges her, and the microphone stays shut until it is let go");
            }
        }
        else chargeHold = false;
        if (chargeHold) held = false;
        float now = Time.realtimeSinceStartup;
        if (held)
        {
            if (!talkHeld)
            {
                talks++;
                if (!saidHoldToSpeak)
                {
                    saidHoldToSpeak = true;
                    Debug.Log("Tifa ears: hold to speak: the talk button (" + talkButton + ") is down for the first time; the microphone is heard while it is held and for " + releaseTail.ToString("F2") + " s after");
                }
            }
            heardUntil = now + Mathf.Max(0f, releaseTail);
        }
        talkHeld = held;
        talking = held || now < heardUntil;
        return talking;
    }

    // Every half minute: whether the microphone gives any sound at all (a
    // headset with its microphone muted in its settings gives silence, and
    // nothing says so), and what the ears made of it, in the log and on the
    // phrase board's page.
    void LookAtTheMicrophone()
    {
        float now = Time.realtimeSinceStartup;
        if (lookedAt == 0f) { lookedAt = now; return; }
        if (now - lookedAt < 30f) return;
        var st = JsonUtility.FromJson<EarsStatus>(TifaEarsNative.Command(native, "{\"cmd\":\"status\"}"));
        bool silent = loudest <= 0f;
        if (silent && !saidSilent)
        {
            status = "listening, but the microphone gives only silence (is the headset's microphone muted in its settings?)";
            Debug.LogWarning("Tifa ears: " + status);
        }
        else if (!silent && saidSilent)
        {
            status = "listening (" + micDevice + ", " + mic.frequency + " Hz)";
            Debug.Log("Tifa ears: the microphone gives sound again");
        }
        saidSilent = silent;
        if (st != null)
            Debug.Log("Tifa ears: the last " + Mathf.RoundToInt(now - lookedAt) + " s: loudest " + Mathf.RoundToInt(loudest * 100f) + "%, " +
                      (st.phrases - phrasesAtLook) + " phrases, " + (st.own_voice - ownAtLook) + " of her own voice let go; " +
                      st.fed.ToString("F0") + " s heard in all, " + st.waiting.ToString("F2") + " s waiting" +
                      (holdToSpeak ? "; hold to speak: the button went down " + talks + " times, " + talkedSeconds.ToString("F0") + " s of the microphone heard in all" : ""));
        if (st != null) { phrasesAtLook = st.phrases; ownAtLook = st.own_voice; }
        loudest = 0f;
        lookedAt = now;
    }

    [Serializable]
    class EarsStatus { public int phrases; public int own_voice; public float fed; public float waiting; public float level; }

    void LogFromEars()
    {
        if (native == IntPtr.Zero) return;
        string log = TifaEarsNative.TakeLog(native);
        if (string.IsNullOrEmpty(log)) return;
        foreach (var line in log.Split('\n'))
            if (line.Length > 0) Debug.Log("Tifa ears: " + line);
    }

    // ---- what was heard ----

    // The phrases heard since the last call. Empty when the ears are not
    // there; the program's connection is tried again now and then.
    public List<HeardWord> Poll()
    {
        var words = new List<HeardWord>();
        noises.Clear();
        string line;
        if (onHeadset)
        {
            if (native == IntPtr.Zero) return words;
            line = TifaEarsNative.Command(native, byButton ? "{\"cmd\":\"heard\",\"button\":true}" : "{\"cmd\":\"heard\"}");
        }
        else
        {
            if (!connected)
            {
                if (Time.frameCount % 150 == 0) Connect();  // every few seconds
                return words;
            }
            try
            {
                writer.WriteLine("{\"cmd\":\"heard\"}");
                line = reader.ReadLine();
                if (string.IsNullOrEmpty(line)) throw new IOException("the ears hung up");
            }
            catch (Exception e)
            {
                Debug.Log($"Tifa: ears lost ({e.Message}); trying again in a moment.");
                connected = false;
                reader?.Dispose();
                writer?.Dispose();
                client?.Close();
                client = null;
                return words;
            }
        }
        HeardReply reply = null;
        try { reply = JsonUtility.FromJson<HeardReply>(line); }
        catch (Exception e) { Debug.LogWarning("Tifa: the ears' answer was not read (" + e.Message + "): " + line); }
        if (reply == null) return words;
        if (reply.sounds != null)
            foreach (var n in reply.sounds)
            {
                noises.Add(n);
                noisesHeard++;
                lastNoiseLevel = n.level;
                lastHeard = "a noise (" + Mathf.RoundToInt(n.level * 100f) + "% loud" +
                            (n.relative ? ", from " + Mathf.RoundToInt(Mathf.Abs(n.bearing)) + " degrees to the " + (n.bearing >= 0f ? "left" : "right") : "") + ")";
            }
        if (reply.heard == null) return words;
        foreach (var w in reply.heard)
        {
            if (string.IsNullOrEmpty(w.word)) continue;
            words.Add(w);
            wordsHeard++;
            lastHeard = w.word + " (" + Mathf.RoundToInt(w.conf * 100f) + "% sure" +
                        (w.relative ? ", from " + Mathf.RoundToInt(Mathf.Abs(w.bearing)) + " degrees to the " + (w.bearing >= 0f ? "left" : "right") : "") + ")";
            lastConfidence = w.conf;
        }
        return words;
    }
}
