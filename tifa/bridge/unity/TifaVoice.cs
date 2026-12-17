// Her voice in the headset (Tifa on the Quest: phase 3's voice half, pulled
// forward on 2 November when the user heard nothing of her warning). Put it
// on the Tifa object next to TifaClient. Everything she says (the reply's
// "speak", once per utterance) is turned into sound on the headset by
// sherpa-onnx's offline text to speech with her Piper voice
// (vits-piper-en_US-lessac-medium: the same lessac voice tifa_voice speaks
// with on the PC, exported for sherpa-onnx, since Piper itself does not build
// for Android), and played by an AudioSource at her mouth, in 3D: she is
// heard from where she stands. Nothing leaves the headset: no network.
//
// What it needs in the project (QUEST.md, section 10):
//   Assets/Plugins/Android/arm64-v8a/libsherpa-onnx-c-api.so and
//   libonnxruntime.so (Android only, ARM64), from sherpa-onnx's release
//   archive sherpa-onnx-vX-android.tar.bz2 (jniLibs/arm64-v8a);
//   Assets/StreamingAssets/tifa-voice.zip holding the voice folder's files
//   at its root: en_US-lessac-medium.onnx, tokens.txt, espeak-ng-data/
//   (the English part is enough: phontab, phonindex, phondata, intonations,
//   en_dict, lang/, voices/).
// The zip is unpacked into the app's storage (persistentDataPath/tifa-voice)
// the first time the app runs with it, since the library wants real files;
// a zip of another size is unpacked again.
//
// In the Editor on Windows the same script speaks through
// sherpa-onnx-c-api.dll and onnxruntime.dll in Assets/Plugins/x86_64
// (the release's win-x64-shared-MD-Release-lib archive), when they are
// there; without them it says so once and stays quiet.
//
// Her words are made on a worker thread (a sentence takes about a second
// on the headset), then played on the main thread. A line called out loud
// ("loud") cuts off whatever she was saying and comes faster and at full
// volume; the rest queue up in order.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using UnityEngine;
using UnityEngine.Networking;

[RequireComponent(typeof(TifaClient))]
public class TifaVoice : MonoBehaviour
{
    [Header("The voice")]
    [Tooltip("The zip in StreamingAssets with the voice's files at its root.")]
    public string voiceZip = "tifa-voice.zip";
    [Tooltip("The model file inside it (a VITS/Piper voice exported for sherpa-onnx).")]
    public string modelFile = "en_US-lessac-medium.onnx";
    public string tokensFile = "tokens.txt";
    public string espeakDataDir = "espeak-ng-data";
    [Tooltip("Threads the synthesis may use; the headset has few cores to spare.")]
    public int threads = 2;
    [Tooltip("Her pace; above 1 is faster.")]
    public float speed = 1.0f;
    [Tooltip("Her pace when she calls out.")]
    public float loudSpeed = 1.15f;

    [Header("The sound")]
    [Range(0f, 1f)] public float volume = 0.85f;
    [Range(0f, 1f)] public float loudVolume = 1f;
    [Tooltip("Where her mouth is, over her feet, in metres.")]
    public float mouthHeight = 1.5f;
    [Tooltip("Heard from where she stands (3D), else flat in both ears.")]
    public bool spatial = true;
    [Tooltip("Within this distance she is at full volume; beyond it her voice falls off, to nothing at maxDistance.")]
    public float minDistance = 1.5f, maxDistance = 30f;
    public bool logTiming = true;

    [Tooltip("Read-only: what the voice is doing.")]
    public string status = "";

    /// Fired on the main thread when a line starts playing (words, loud).
    public event Action<string, bool> OnSpoken;

    /// Whether a line of hers is playing now (Tifa on the Quest 5: her ears
    /// let go of what the headset's microphone hears meanwhile, her own voice).
    public bool Speaking => source != null && source.isPlaying;

    /// Whether her voice is busy with words of hers (24 November): a line waiting to be made, being made, waiting to be
    /// played, or playing. Her mind's wait for a person's answer to a question of hers runs from when this is over
    /// (the observation's "speaking": in the user's q37 run his "yes it is safe" came after the wait had closed three
    /// times, because it had started when she decided to speak and her voice was still saying the sentence before).
    /// Never busy without a voice (the worker not started: no library, or the voice still loading).
    public bool Busy
    {
        get
        {
            if (source == null || worker == null || !worker.IsAlive) return false;
            if (source.isPlaying || playing.Count > 0) return true;
            lock (gate) { return todo.Count > 0 || made.Count > 0 || working > 0; }
        }
    }

    TifaClient client;
    AudioSource source;
    IntPtr tts = IntPtr.Zero;
    int sampleRate;
    Thread worker;
    readonly object gate = new object();
    readonly Queue<Line> todo = new Queue<Line>();
    readonly Queue<Made> made = new Queue<Made>();
    readonly Queue<Made> playing = new Queue<Made>();
    bool quitting;
    bool libraryMissing;
    int working;  // lines the worker has taken and not yet handed over (under the gate; for Busy)

    struct Line { public string words; public bool loud; }
    class Made { public string words; public bool loud; public float[] samples; public int rate; public float tookMs; }

    void Start()
    {
        client = GetComponent<TifaClient>();
        var mouth = new GameObject("Mouth");
        mouth.transform.SetParent(transform, false);
        mouth.transform.localPosition = new Vector3(0f, mouthHeight, 0f);
        source = mouth.AddComponent<AudioSource>();
        source.playOnAwake = false;
        source.loop = false;
        source.spatialBlend = spatial ? 1f : 0f;
        source.rolloffMode = AudioRolloffMode.Logarithmic;
        source.minDistance = minDistance;
        source.maxDistance = maxDistance;
        source.dopplerLevel = 0f;
        client.OnSpeak += Say;
        StartCoroutine(Prepare());
    }

    // ---- getting ready: the files, then the model ----

    // Application.persistentDataPath may be read on the main thread only, and the
    // voice is unpacked and loaded on threads of their own: the folder is worked
    // out once, on the main thread (Prepare asks for it before either starts).
    string voiceDir;
    string VoiceDir => voiceDir ?? (voiceDir = Path.Combine(Application.persistentDataPath, "tifa-voice"));

    IEnumerator Prepare()
    {
        status = "unpacking the voice";
        string zipPath = Path.Combine(Application.streamingAssetsPath, voiceZip);
        byte[] zip = null;
        string err = null;
        if (zipPath.Contains("://"))
        {
            // Inside the APK on Android: only a request reads it.
            using (var req = UnityWebRequest.Get(zipPath))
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
            status = "no voice: cannot read StreamingAssets/" + voiceZip + " (" + err + ")";
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        string marker = Path.Combine(VoiceDir, "unpacked-" + zip.Length + ".txt");
        if (!File.Exists(marker) || !File.Exists(Path.Combine(VoiceDir, modelFile)))
        {
            // Unpacking 60 MB takes a few seconds: off the main thread.
            string unpackError = null;
            bool done = false;
            var t = new Thread(() =>
            {
                try { Unpack(zip, VoiceDir); File.WriteAllText(marker, DateTime.Now.ToString("s") + "\n"); }
                catch (Exception e) { unpackError = e.Message; }
                done = true;
            });
            t.IsBackground = true;
            t.Start();
            while (!done) yield return null;
            if (unpackError != null)
            {
                status = "no voice: could not unpack the voice (" + unpackError + ")";
                Debug.LogWarning("Tifa: " + status);
                yield break;
            }
            Debug.Log("Tifa: the voice is unpacked to " + VoiceDir);
        }
        zip = null;
        status = "loading the voice";
        // The model loads in a second or two: also off the main thread, so the
        // scene does not stall while she wakes.
        string loadError = null;
        bool loaded = false;
        var lt = new Thread(() =>
        {
            try { Load(); }
            catch (DllNotFoundException e) { libraryMissing = true; loadError = "the sherpa-onnx library is not in the app (" + e.Message + ")"; }
            catch (Exception e) { loadError = e.Message; }
            loaded = true;
        });
        lt.IsBackground = true;
        lt.Start();
        while (!loaded) yield return null;
        if (loadError != null)
        {
            status = (libraryMissing ? "no voice library: " : "no voice: ") + loadError;
            Debug.LogWarning("Tifa: " + status);
            yield break;
        }
        status = "ready (" + sampleRate + " Hz)";
        Debug.Log("Tifa: her voice is ready (sherpa-onnx, " + modelFile + ", " + sampleRate + " Hz)");
        worker = new Thread(Work) { IsBackground = true, Name = "TifaVoice" };
        worker.Start();
    }

    static void Unpack(byte[] zip, string dir)
    {
        Directory.CreateDirectory(dir);
        using (var ms = new MemoryStream(zip))
        using (var za = new ZipArchive(ms, ZipArchiveMode.Read))
        {
            foreach (var entry in za.Entries)
            {
                // Entry names as the zip tool wrote them: either slash, maybe a
                // leading "./"; a directory entry ends in a slash.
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

    void Load()
    {
        var cfg = new OfflineTtsConfig();
        cfg.Model = new OfflineTtsModelConfig();
        cfg.Model.Vits = new OfflineTtsVitsModelConfig
        {
            Model = Path.Combine(VoiceDir, modelFile),
            Lexicon = "",
            Tokens = Path.Combine(VoiceDir, tokensFile),
            DataDir = Path.Combine(VoiceDir, espeakDataDir),
            NoiseScale = 0.667f,
            NoiseScaleW = 0.8f,
            LengthScale = 1.0f,
            DictDir = "",
        };
        cfg.Model.Matcha = OfflineTtsMatchaModelConfig.Empty();
        cfg.Model.Kokoro = OfflineTtsKokoroModelConfig.Empty();
        cfg.Model.Kitten = OfflineTtsKittenModelConfig.Empty();
        cfg.Model.ZipVoice = OfflineTtsZipVoiceModelConfig.Empty();
        cfg.Model.Pocket = OfflineTtsPocketModelConfig.Empty();
        cfg.Model.Supertonic = OfflineTtsSupertonicModelConfig.Empty();
        cfg.Model.NumThreads = Mathf.Max(1, threads);
        cfg.Model.Debug = 0;
        cfg.Model.Provider = "cpu";
        cfg.RuleFsts = "";
        cfg.MaxNumSentences = 1;
        cfg.RuleFars = "";
        cfg.SilenceScale = 0.2f;
        tts = SherpaOnnxCreateOfflineTts(ref cfg);
        if (tts == IntPtr.Zero) throw new Exception("sherpa-onnx refused the voice files in " + VoiceDir + " (the logcat has its reason)");
        sampleRate = SherpaOnnxOfflineTtsSampleRate(tts);
    }

    // ---- speaking ----

    /// Say these words (the thought bubble shows them too). Loud lines cut in.
    public void Say(string words, bool loud)
    {
        if (string.IsNullOrEmpty(words)) return;
        lock (gate)
        {
            if (loud) todo.Clear();  // what she was about to say can wait: this cannot
            todo.Enqueue(new Line { words = words, loud = loud });
            Monitor.Pulse(gate);
        }
    }

    void Work()
    {
        while (true)
        {
            Line line;
            lock (gate)
            {
                while (todo.Count == 0 && !quitting) Monitor.Wait(gate);
                if (quitting) return;
                line = todo.Dequeue();
                working++;
            }
            float[] samples = null;
            int rate = sampleRate;
            var sw = System.Diagnostics.Stopwatch.StartNew();
            try
            {
                samples = Generate(line.words, line.loud ? loudSpeed : speed, out rate);
            }
            catch (Exception e)
            {
                Debug.LogWarning("Tifa: the voice failed on \"" + line.words + "\": " + e.Message);
            }
            lock (gate)
            {
                working--;
                if (samples != null && samples.Length > 0)
                    made.Enqueue(new Made { words = line.words, loud = line.loud, samples = samples, rate = rate, tookMs = (float)sw.Elapsed.TotalMilliseconds });
            }
        }
    }

    float[] Generate(string words, float pace, out int rate)
    {
        rate = sampleRate;
        byte[] utf8 = Encoding.UTF8.GetBytes(words);
        var z = new byte[utf8.Length + 1];
        Array.Copy(utf8, z, utf8.Length);
        IntPtr audio = SherpaOnnxOfflineTtsGenerate(tts, z, 0, pace);
        if (audio == IntPtr.Zero) return null;
        try
        {
            var a = (GeneratedAudio)Marshal.PtrToStructure(audio, typeof(GeneratedAudio));
            if (a.NumSamples <= 0 || a.Samples == IntPtr.Zero) return null;
            var samples = new float[a.NumSamples];
            Marshal.Copy(a.Samples, samples, 0, a.NumSamples);
            rate = a.SampleRate;
            return samples;
        }
        finally
        {
            SherpaOnnxDestroyOfflineTtsGeneratedAudio(audio);
        }
    }

    void Update()
    {
        if (source == null) return;
        // What the worker made, in order; a loud line cuts in.
        lock (gate)
        {
            while (made.Count > 0)
            {
                var m = made.Dequeue();
                if (m.loud)
                {
                    playing.Clear();
                    if (source.isPlaying) source.Stop();
                }
                playing.Enqueue(m);
            }
        }
        if (!source.isPlaying && playing.Count > 0)
        {
            var m = playing.Dequeue();
            if (source.clip != null) Destroy(source.clip);  // the last line's clip: a long session makes thousands
            var clip = AudioClip.Create("tifa-says", m.samples.Length, 1, m.rate, false);
            clip.SetData(m.samples, 0);
            source.clip = clip;
            source.volume = m.loud ? loudVolume : volume;
            source.Play();
            if (logTiming) Debug.Log("Tifa says (" + (m.loud ? "loud, " : "") + m.tookMs.ToString("F0") + " ms to make, " + (m.samples.Length / (float)m.rate).ToString("F1") + " s): " + m.words);
            OnSpoken?.Invoke(m.words, m.loud);
        }
    }

    void OnDestroy()
    {
        if (client != null) client.OnSpeak -= Say;
        lock (gate)
        {
            quitting = true;
            Monitor.PulseAll(gate);
        }
        if (worker != null && worker.IsAlive) worker.Join(2000);
        if (tts != IntPtr.Zero)
        {
            try { SherpaOnnxDestroyOfflineTts(tts); } catch (Exception) { }
            tts = IntPtr.Zero;
        }
    }

    // ---- sherpa-onnx's C API (v1.13.7: the structs must match its c-api.h field for field) ----

    const string Lib = "sherpa-onnx-c-api";

    [StructLayout(LayoutKind.Sequential)]
    struct GeneratedAudio
    {
        public IntPtr Samples;   // const float*
        public int NumSamples;
        public int SampleRate;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsVitsModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string Model;
        [MarshalAs(UnmanagedType.LPStr)] public string Lexicon;
        [MarshalAs(UnmanagedType.LPStr)] public string Tokens;
        [MarshalAs(UnmanagedType.LPStr)] public string DataDir;
        public float NoiseScale;
        public float NoiseScaleW;
        public float LengthScale;
        [MarshalAs(UnmanagedType.LPStr)] public string DictDir;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsMatchaModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string AcousticModel;
        [MarshalAs(UnmanagedType.LPStr)] public string Vocoder;
        [MarshalAs(UnmanagedType.LPStr)] public string Lexicon;
        [MarshalAs(UnmanagedType.LPStr)] public string Tokens;
        [MarshalAs(UnmanagedType.LPStr)] public string DataDir;
        public float NoiseScale;
        public float LengthScale;
        [MarshalAs(UnmanagedType.LPStr)] public string DictDir;
        public static OfflineTtsMatchaModelConfig Empty() => new OfflineTtsMatchaModelConfig { AcousticModel = "", Vocoder = "", Lexicon = "", Tokens = "", DataDir = "", NoiseScale = 0.667f, LengthScale = 1f, DictDir = "" };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsKokoroModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string Model;
        [MarshalAs(UnmanagedType.LPStr)] public string Voices;
        [MarshalAs(UnmanagedType.LPStr)] public string Tokens;
        [MarshalAs(UnmanagedType.LPStr)] public string DataDir;
        public float LengthScale;
        [MarshalAs(UnmanagedType.LPStr)] public string DictDir;
        [MarshalAs(UnmanagedType.LPStr)] public string Lexicon;
        [MarshalAs(UnmanagedType.LPStr)] public string Lang;
        public static OfflineTtsKokoroModelConfig Empty() => new OfflineTtsKokoroModelConfig { Model = "", Voices = "", Tokens = "", DataDir = "", LengthScale = 1f, DictDir = "", Lexicon = "", Lang = "" };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsKittenModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string Model;
        [MarshalAs(UnmanagedType.LPStr)] public string Voices;
        [MarshalAs(UnmanagedType.LPStr)] public string Tokens;
        [MarshalAs(UnmanagedType.LPStr)] public string DataDir;
        public float LengthScale;
        public static OfflineTtsKittenModelConfig Empty() => new OfflineTtsKittenModelConfig { Model = "", Voices = "", Tokens = "", DataDir = "", LengthScale = 1f };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsZipVoiceModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string Tokens;
        [MarshalAs(UnmanagedType.LPStr)] public string Encoder;
        [MarshalAs(UnmanagedType.LPStr)] public string Decoder;
        [MarshalAs(UnmanagedType.LPStr)] public string Vocoder;
        [MarshalAs(UnmanagedType.LPStr)] public string DataDir;
        [MarshalAs(UnmanagedType.LPStr)] public string Lexicon;
        public float FeatScale;
        public float Tshift;
        public float TargetRms;
        public float GuidanceScale;
        public static OfflineTtsZipVoiceModelConfig Empty() => new OfflineTtsZipVoiceModelConfig { Tokens = "", Encoder = "", Decoder = "", Vocoder = "", DataDir = "", Lexicon = "", FeatScale = 0.1f, Tshift = 0.5f, TargetRms = 0.1f, GuidanceScale = 1f };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsPocketModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string LmFlow;
        [MarshalAs(UnmanagedType.LPStr)] public string LmMain;
        [MarshalAs(UnmanagedType.LPStr)] public string Encoder;
        [MarshalAs(UnmanagedType.LPStr)] public string Decoder;
        [MarshalAs(UnmanagedType.LPStr)] public string TextConditioner;
        [MarshalAs(UnmanagedType.LPStr)] public string VocabJson;
        [MarshalAs(UnmanagedType.LPStr)] public string TokenScoresJson;
        public int VoiceEmbeddingCacheCapacity;
        public static OfflineTtsPocketModelConfig Empty() => new OfflineTtsPocketModelConfig { LmFlow = "", LmMain = "", Encoder = "", Decoder = "", TextConditioner = "", VocabJson = "", TokenScoresJson = "", VoiceEmbeddingCacheCapacity = 50 };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsSupertonicModelConfig
    {
        [MarshalAs(UnmanagedType.LPStr)] public string DurationPredictor;
        [MarshalAs(UnmanagedType.LPStr)] public string TextEncoder;
        [MarshalAs(UnmanagedType.LPStr)] public string VectorEstimator;
        [MarshalAs(UnmanagedType.LPStr)] public string Vocoder;
        [MarshalAs(UnmanagedType.LPStr)] public string TtsJson;
        [MarshalAs(UnmanagedType.LPStr)] public string UnicodeIndexer;
        [MarshalAs(UnmanagedType.LPStr)] public string VoiceStyle;
        public static OfflineTtsSupertonicModelConfig Empty() => new OfflineTtsSupertonicModelConfig { DurationPredictor = "", TextEncoder = "", VectorEstimator = "", Vocoder = "", TtsJson = "", UnicodeIndexer = "", VoiceStyle = "" };
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsModelConfig
    {
        public OfflineTtsVitsModelConfig Vits;
        public int NumThreads;
        public int Debug;
        [MarshalAs(UnmanagedType.LPStr)] public string Provider;
        public OfflineTtsMatchaModelConfig Matcha;
        public OfflineTtsKokoroModelConfig Kokoro;
        public OfflineTtsKittenModelConfig Kitten;
        public OfflineTtsZipVoiceModelConfig ZipVoice;
        public OfflineTtsPocketModelConfig Pocket;
        public OfflineTtsSupertonicModelConfig Supertonic;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct OfflineTtsConfig
    {
        public OfflineTtsModelConfig Model;
        [MarshalAs(UnmanagedType.LPStr)] public string RuleFsts;
        public int MaxNumSentences;
        [MarshalAs(UnmanagedType.LPStr)] public string RuleFars;
        public float SilenceScale;
    }

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)]
    static extern IntPtr SherpaOnnxCreateOfflineTts(ref OfflineTtsConfig config);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)]
    static extern void SherpaOnnxDestroyOfflineTts(IntPtr tts);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)]
    static extern int SherpaOnnxOfflineTtsSampleRate(IntPtr tts);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)]
    static extern IntPtr SherpaOnnxOfflineTtsGenerate(IntPtr tts, [MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.I1)] byte[] utf8Text, int sid, float speed);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)]
    static extern void SherpaOnnxDestroyOfflineTtsGeneratedAudio(IntPtr audio);
}
