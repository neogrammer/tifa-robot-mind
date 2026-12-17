// Tifa's eyes in Unity (iteration 10; inside the app since Tifa on the
// Quest, phase 2). Put this on the Tifa GameObject next to TifaClient, and
// give it a Camera on her head (a child object; made if the field is
// empty). With this component enabled, TifaClient sends the mind what the
// eyes see instead of the TifaEntity list: everything in view roughly, the
// thing she looks at in detail.
//
// Each tick:
//   1. The head turns toward where she last asked to look (intent "look"),
//      up to maxTurnPerTick degrees; since the Quest 11, only when that
//      is outside the middle of the view (headRest): inside it the head
//      rests and the focus alone goes there (the eyes read the thing at the
//      look point wherever it is in the picture).
//   2. The camera renders colour (colorWidth x colorHeight). Depth and heat
//      are built with RaycastCommand on a coarser grid: depth is the ray's
//      length in metres, heat is the TifaEntity's close-up "temperature"
//      on whatever the ray hits (roomTemperature where there is none).
//   3. The frame goes to the eyes, which answer with sightings in the
//      mind's format: inside this app through the eyes' library (inProcess,
//      the default: TifaEyesNative.cs, libtifa_eyes_native.so on the
//      headset), or over TCP to the tifa_eyes program (bridge/PROTOCOL.md,
//      "The eyes' wire"). The same header line and bytes either way, and
//      the same answer.
//   4. The tags the eyes cannot see yet are added from TifaEntity, as the
//      eyes' own hints.h does: what kind of thing it is (person, dock,
//      object), a person's state (in focus at 0.9; from the corner of her
//      eye only an emergency, at 0.4), and in focus only: age, sex, any
//      extra tags (finish, detail) and the face tag where the eyes saw no
//      face (a capsule has none).
//
// Inside the app the eyes find faces when StreamingAssets/tifa-faces holds
// the two face models (face_detection_yunet_2023mar.onnx and
// face_recognition_sface_2021dec.onnx, the program's models folder); on the
// headset they are copied once to the app's storage, as OpenCV reads a
// file. The faces she learns are kept in galleryFile there. Without the
// models she sees no faces, as the program does without --models. If the
// library is not in the app, the program at host:port is tried instead.
//
// For the program: untick inProcess, start tifa_eyes first
// (build/tifa_eyes --port 7778), then tifa_bridge, then press Play. If the
// eyes are not there, TifaClient falls back to the TifaEntity list and says
// so in the Console.
//
// Coordinates: Tifa's x and y are Unity's X and Z, her z (up) is Unity's Y.
// This script uses UnityEngine, Unity.Collections and Unity.Jobs only.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Threading.Tasks;
using Unity.Collections;
using Unity.Jobs;
using UnityEngine;
using UnityEngine.Networking;
// q45d: what a depth ray hit, told apart without its Collider object (which only the main thread may ask for).
#if UNITY_6000_3_OR_NEWER
using HitId = UnityEngine.EntityId;
#else
using HitId = System.Int32;
#endif

public class TifaEyes : MonoBehaviour
{
    [Header("The eyes")]
    [Tooltip("The eyes inside this app (the tifa_eyes_native library). Untick for the tifa_eyes program at host:port.")]
    public bool inProcess = true;
    [Tooltip("Inside the app: the folder in StreamingAssets with the two face models. Missing: she sees no faces.")]
    public string faceModelsFolder = "tifa-faces";
    [Tooltip("Inside the app: the faces she learns, kept in Application.persistentDataPath. Empty: none kept between runs.")]
    public string galleryFile = "tifa-faces.json";
    [Tooltip("The tifa_eyes program, when not inside the app.")]
    public string host = "127.0.0.1";
    public int port = 7778;

    [Header("The head")]
    [Tooltip("The camera on her head. Its forward is where she looks. Made as a child if empty.")]
    public Camera eye;
    public float eyeHeight = 0.9f;
    public float horizontalFov = 90f;
    [Tooltip("How far the head turns in one tick, in degrees (360 a second at 5 ticks).")]
    public float maxTurnPerTick = 72f;
    [Tooltip("Looking at a thing: the head aims this high above the floor.")]
    public float lookHeight = 0.4f;
    [Tooltip("The head rests while what she looks at is within this share of the half view of where the eyes face, across and up and down: the focus moves on the picture, not the head. Outside it the head turns and puts it in the middle. 0: the head turns to every look, as before the Quest 11.")]
    [Range(0f, 0.95f)] public float headRest = 0.7f;
    [Tooltip("Quest 15 (the user, 13 November: \"she is looking down most of the time\"). Her head keeps a resting look a little below level and tilts down only as far as it takes to keep what she looks at in the picture; it comes back up when the look lets it. Untick for the head of Quest 14 and before: what she looks at in the middle of the picture, 0.4 m above the floor, always.")]
    public bool headUp = true;
    [Tooltip("Head up: the resting look, in degrees below level.")]
    [Range(0f, 30f)] public float restTilt = 10f;
    [Tooltip("Head up: the head tilts down when the floor at what she looks at (the nearest part of a thing there: her eyes measure how far a thing is by its foot) comes this near the bottom of the picture, as a share of the half view below its middle...")]
    [Range(0.3f, 0.95f)] public float keepLow = 0.85f;
    [Tooltip("... and then puts it this far below the middle.")]
    [Range(0.1f, 0.9f)] public float putLow = 0.6f;
    [Tooltip("Head up: the head comes back to what the look needs once it is this many degrees off it.")]
    [Range(1f, 30f)] public float tiltSlack = 8f;

    [Header("Frames")]
    public int colorWidth = 640, colorHeight = 480;
    public int depthWidth = 160, depthHeight = 120;
    [Tooltip("Heat where nothing has a temperature: the room, on her scale (0.3).")]
    [Range(0, 1)] public float roomTemperature = 0.3f;
    [Tooltip("Layers the depth rays see (walls, floor, things). Triggers are ignored.")]
    public LayerMask depthLayers = ~0;
    public float maxRange = 30f;

    [Header("Hints: what the eyes cannot see yet")]
    [Tooltip("A TifaEntity this close to a sighting is that sighting.")]
    public float hintRadius = 0.75f;

    [Header("Pictures (Tifa on the Quest 16)")]
    [Tooltip("Her eyes keep a picture of a thing when the mind wishes for one (at her first close look at it): the part of this camera's frame the thing covers, saved as a PNG in Application.persistentDataPath, for the reader to study while she sleeps. Never with a person in it. Off: no picture is kept, and she studies nothing.")]
    public bool keepPictures = true;
    [Tooltip("The folder for them, inside Application.persistentDataPath.")]
    public string picturesFolder = "tifa-pictures";
    [Tooltip("How much of the frame round the thing goes into its picture, as a share of the thing's own box.")]
    [Range(0f, 0.5f)] public float pictureMargin = 0.15f;
    [Tooltip("Read-only: pictures kept this run, wishes refused because a person was in the picture, and the last picture's file.")]
    public int picturesKept, picturesRefused;
    public string lastPicture = "";

    [Header("Read-only")]
    public bool connected;
    [Tooltip("Where the eyes are: inside the app, the program, or why there are none.")]
    public string status = "not started";
    public int focusSighting = -1;
    [Tooltip("Looks at a new spot since the start, and for how many of them the head turned (for the rest the focus moved alone).")]
    public int looksMade, headTurns;
    [Tooltip("Quest 15: how far below level her head is tilted now, in degrees, and on average since the start.")]
    public float headTilt, headTiltMean;
    [Tooltip("The eyes' own time on the last frame, in ms.")]
    public float eyesMilliseconds;
    [Tooltip("The whole look on the last frame (turn, render, read back, rays, the eyes), in ms.")]
    public float lookMilliseconds;
    [Tooltip("Of which the render and its read back, and the depth and heat rays, in ms.")]
    public float renderMilliseconds, raysMilliseconds;
    public int sightingsSeen;
    public long framesSent;
    [Tooltip("q45d: the last look's cost in the headset's frames (the render and read back, the rays sent and read, the answer taken) and on the eyes' own thread, in ms, and how many frames it spanned.")]
    public float lookFrameMilliseconds, lookThreadMilliseconds;
    public int lookFrames;

    // q45d: her look in stages (TifaClient's Think Off Frame), so that no frame of the headset is held while she looks:
    // the rays on Unity's job threads, the eyes' library on a thread of its own, one stage a frame.
    readonly object eyesLock = new object();  // one caller at a time into the eyes' library or their program
    int lookStage;                            // 0: no look under way; 1: the rays are out; 2: the eyes are looking
    string lookHeader;
    System.Diagnostics.Stopwatch lookClock;
    int lookStartFrame;
    float lookMainMs, visionMs;
    NativeArray<RaycastCommand> rayCommands;
    NativeArray<RaycastHit> rayHits;
    JobHandle raysDone;
    bool raysOut;
    Task<string> vision;
    readonly Dictionary<HitId, short> heatOfHit = new Dictionary<HitId, short>();  // a look's heat by what was hit; -1: gone

    TcpClient client;
    NetworkStream stream;
    StreamReader reader;
    IntPtr native = IntPtr.Zero;   // the eyes inside the app (inProcess)
    RenderTexture target;
    Texture2D readback;
    byte[] color;                  // the frame's pictures, kept from tick to tick
    float[] depth;
    byte[] heat;
    bool haveLook;
    Vector2 lookPoint;
    bool headTurning;       // a turn under way goes on until what she looks at is in the middle
    bool lookIsNew;         // the look point moved since the head last dealt with it
    int looksLogged, turnsLogged;
    // Quest 15: her head's tilt tick by tick, for the log: the sum and the ticks tilted well down, since the last report and in all.
    double tiltSum, tiltSumAll;
    int tiltTicks, tiltTicksDown, tiltTicksAll;
    const float kWellDown = 25f;
    readonly StringBuilder sb = new StringBuilder(1 << 16);

    // The last answer from the eyes, merged with the hints.
    public List<Sighting> sightings = new List<Sighting>();

    [Serializable]
    public class Quality { public string key; public string tag; public float num; public float conf = 1f; public bool Numeric => tag == null; }
    [Serializable]
    public class Sighting
    {
        public float x, y; public List<Quality> qualities = new List<Quality>(); public int track = -1; public float vx, vy; public bool focus; public bool cut;
        public float nearest = -1f;  // how far its nearest part is from her, on the floor (Quest 13); below 0: the eyes do not say
        public string picture;       // the handle of a picture kept of it this tick (Quest 16); null: none
    }
    // The room, as the eyes read it from the depth map (iteration 16): how far they see each way
    // (the nearest surface per column, left to right), the corners where two walls meet, and
    // the doorways (an opening in a wall: its two edge points).
    [Serializable]
    public class Scan { public float x = 1f, y, fov = 90f; public List<float> depth = new List<float>(); }
    [Serializable]
    public class Corner { public float x, y, confidence = 1f; public bool convex; }  // convex (Quest 4): pointing at her
    [Serializable]
    public class Doorway { public float x0, y0, x1, y1; }
    // A stretch of wall standing on the floor (Tifa on the Quest 8, the user's baseboard rule), and
    // what ends it at each end: view, corner, opening, thing or free (bridge/PROTOCOL.md).
    [Serializable]
    public class Wall { public float x0, y0, x1, y1; public string end0 = "view", end1 = "view"; }
    [Serializable]
    class Reply
    {
        public long frame; public int focus = -1; public float ms; public List<Sighting> sightings; public string error;
        public Scan scan; public List<Corner> corners; public List<Doorway> doorways;  // iteration 16
        public List<Wall> walls;  // Quest 8
    }
    Scan scan;                                    // the last frame's room (iteration 16)
    List<Corner> corners = new List<Corner>();
    List<Doorway> doorways = new List<Doorway>();
    List<Wall> walls = new List<Wall>();          // Quest 8
    public int cornersSeen, doorwaysSeen, wallsSeen;  // read-only: in the last frame

    void Start()
    {
        if (eye == null)
        {
            var go = new GameObject("Tifa eye");
            go.transform.SetParent(transform, false);
            go.transform.localPosition = new Vector3(0f, eyeHeight, 0f);
            eye = go.AddComponent<Camera>();
        }
        eye.enabled = false;  // rendered by hand, once a tick
        eye.cullingMask &= ~(1 << TifaArt.SelfLayer);  // Quest 10: not her own hair, arms and body
        eye.nearClipPlane = 0.05f;
        eye.farClipPlane = maxRange;
        eye.aspect = (float)colorWidth / colorHeight;
        eye.fieldOfView = VerticalFov();
        target = new RenderTexture(colorWidth, colorHeight, 24, RenderTextureFormat.ARGB32);
        eye.targetTexture = target;
        readback = new Texture2D(colorWidth, colorHeight, TextureFormat.RGB24, false);
        color = new byte[colorWidth * colorHeight * 3];
        depth = new float[depthWidth * depthHeight];
        heat = new byte[depthWidth * depthHeight];
        if (inProcess && StartInProcess()) return;
        try
        {
            client = new TcpClient(host, port);
            client.NoDelay = true;
            stream = client.GetStream();
            reader = new StreamReader(stream, Encoding.UTF8);
            connected = true;
            status = $"the tifa_eyes program at {host}:{port}";
            Debug.Log($"Tifa eyes: connected to tifa_eyes at {host}:{port}");
        }
        catch (Exception e)
        {
            Debug.LogWarning($"Tifa eyes: could not connect to tifa_eyes ({e.Message}); the mind gets the TifaEntity list instead.");
            connected = false;
            status = inProcess ? "neither the eyes' library nor the tifa_eyes program" : "tifa_eyes not running?";
        }
    }

    // The headset off or the app put away: the faces she learned are saved
    // now, as her memory is (an app put away may be closed without a word).
    void OnApplicationPause(bool paused)
    {
        if (!paused) return;
        lock (eyesLock)  // (q45d: after a look the eyes' thread may be in)
        {
            if (native != IntPtr.Zero) TifaEyesNative.Command(native, "{\"cmd\":\"save\"}");
        }
    }

    void OnDestroy()
    {
        DropRays();
        lock (eyesLock)
        {
            TifaEyesNative.Destroy(native);  // saves the faces she learned
            native = IntPtr.Zero;
            reader?.Dispose();
            stream?.Dispose();
            client?.Close();
            reader = null;
            stream = null;
            client = null;
        }
        if (target != null) target.Release();
    }

    // The eyes inside this app (Tifa on the Quest, phase 2): the library,
    // opened as the program starts, with the face models and the gallery.
    bool StartInProcess()
    {
        string version = TifaEyesNative.Version();
        if (version.StartsWith("not loaded"))
        {
            Debug.LogWarning("Tifa eyes: the tifa_eyes_native library is " + version + "; trying the tifa_eyes program at " + host + ":" + port + " (bridge/unity/QUEST.md says how to put the library in the app).");
            return false;
        }
        string Str(string v) => "\"" + v.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
        var o = new StringBuilder("{");
        string models = FaceModels();
        if (models != null) o.Append("\"models\":").Append(Str(models));
        if (!string.IsNullOrEmpty(galleryFile))
        {
            if (o.Length > 1) o.Append(",");
            o.Append("\"gallery\":").Append(Str(Path.Combine(Application.persistentDataPath, galleryFile)));
        }
        o.Append("}");
        native = TifaEyesNative.Create(o.ToString());
        if (native == IntPtr.Zero)
        {
            Debug.LogWarning("Tifa eyes: the eyes would not open: " + TifaEyesNative.LastError() + "; trying the tifa_eyes program at " + host + ":" + port + ".");
            return false;
        }
        foreach (var line in TifaEyesNative.TakeLog(native).Split('\n'))
            if (line.Length > 0) Debug.Log(line);  // the program's own notes: "tifa_eyes: faces on (...)"
        connected = true;
        status = "inside the app";
        Debug.Log("Tifa eyes: inside the app (" + version + ")");
        return true;
    }

    // The folder with the face models as a real folder (OpenCV reads a file),
    // or null when there are none. In the Editor and on Windows StreamingAssets
    // is a folder; on the headset it is inside the APK, so the models are
    // copied out once a build (a few seconds the first time).
    string FaceModels()
    {
        if (string.IsNullOrEmpty(faceModelsFolder)) return null;
        string[] files = { "face_detection_yunet_2023mar.onnx", "face_recognition_sface_2021dec.onnx" };
        string src = Application.streamingAssetsPath + "/" + faceModelsFolder;
        if (!src.Contains("://"))
        {
            foreach (var f in files)
                if (!File.Exists(Path.Combine(src, f)))
                {
                    Debug.Log("Tifa eyes: no face models in StreamingAssets/" + faceModelsFolder + " (" + f + "): she will see no faces.");
                    return null;
                }
            return src;
        }
        string dir = Path.Combine(Application.persistentDataPath, faceModelsFolder);
        string marker = Path.Combine(dir, "copied-" + Application.version + "-" + Application.buildGUID + ".txt");
        if (File.Exists(marker)) return dir;
        var clock = System.Diagnostics.Stopwatch.StartNew();
        try
        {
            Directory.CreateDirectory(dir);
            foreach (var old in Directory.GetFiles(dir, "copied-*.txt")) File.Delete(old);
            foreach (var f in files)
            {
                // Inside the APK only a request reads it. Waited for here, in
                // Start, before her first tick: the eyes open with their faces.
                var into = new DownloadHandlerFile(Path.Combine(dir, f)) { removeFileOnAbort = true };
                using (var req = new UnityWebRequest(src + "/" + f, UnityWebRequest.kHttpVerbGET, into, null))
                {
                    var op = req.SendWebRequest();
                    while (!op.isDone) System.Threading.Thread.Sleep(5);
                    if (req.result != UnityWebRequest.Result.Success)
                    {
                        Debug.Log("Tifa eyes: no face models (StreamingAssets/" + faceModelsFolder + "/" + f + ": " + req.error + "): she will see no faces.");
                        return null;
                    }
                }
            }
            File.WriteAllText(marker, DateTime.Now.ToString("s") + "\n");
        }
        catch (Exception e)
        {
            Debug.LogWarning("Tifa eyes: could not copy the face models (" + e.Message + "): she will see no faces.");
            return null;
        }
        Debug.Log("Tifa eyes: the face models are copied to " + dir + " (" + clock.ElapsedMilliseconds + " ms, once a build)");
        return dir;
    }

    float VerticalFov() => VerticalFovOf(horizontalFov, (float)colorWidth / colorHeight);

    // Where she asked to look, from the last intent.
    public void Look(bool looks, float x, float y)
    {
        if (!looks) return;
        var p = new Vector2(x, y);
        if (!haveLook || (p - lookPoint).magnitude > 0.5f) lookIsNew = true;
        haveLook = true;
        lookPoint = p;
    }

    /// <summary>The view's height in degrees for its width and the picture's shape.</summary>
    public static float VerticalFovOf(float horizontalFov, float aspect)
    {
        float half = Mathf.Tan(0.5f * horizontalFov * Mathf.Deg2Rad) / Mathf.Max(0.1f, aspect);
        return 2f * Mathf.Atan(half) * Mathf.Rad2Deg;
    }

    /// <summary>
    /// Does the head stay where it is for a look that way? (Quest 11, the user: "focus should be
    /// movable on the screen if she is changing her focus to something on the current camera
    /// render".) `local` is the way to what she looks at in the eyes' own frame (z ahead, x to the
    /// right, y up). True when it is ahead of her and within `rest` of the half view, across and up
    /// and down. A pure function, so the editor's art check runs the headset's own rule.
    /// </summary>
    public static bool HeadRests(Vector3 local, float horizontalFov, float verticalFov, float rest)
    {
        if (rest <= 0f || local.z <= 1e-4f) return false;
        float across = Mathf.Abs(Mathf.Atan2(local.x, local.z)) * Mathf.Rad2Deg;
        float upDown = Mathf.Abs(Mathf.Atan2(local.y, local.z)) * Mathf.Rad2Deg;
        return across <= rest * 0.5f * horizontalFov && upDown <= rest * 0.5f * verticalFov;
    }

    /// <summary>
    /// Quest 15. The tilt her head wants, in degrees below level, for a look whose lowest point that
    /// must stay in the picture lies `lowDown` degrees below level from her eyes (the floor at what
    /// she looks at; a person's face) and whose highest lies `highDown` below level (the same point,
    /// but for a person seen whole): her resting tilt, unless that leaves the low point lower in the
    /// picture than `share` of the half view below its middle, or the high point higher than that
    /// above it; then just enough more or less. Both at once not to be had: the middle between them.
    /// A pure function, so the editor's art check runs the headset's own rule.
    /// </summary>
    public static float TiltFor(float lowDown, float highDown, float verticalFov, float restDown, float share)
    {
        float room = share * 0.5f * verticalFov;
        float least = lowDown - room, most = highDown + room;
        float want = least > most ? 0.5f * (lowDown + highDown) : Mathf.Clamp(restDown, least, most);
        return Mathf.Clamp(want, -45f, 80f);
    }

    /// <summary>
    /// Quest 15. Does her head keep the tilt it has (`tiltNow` degrees below level)? Yes while the low
    /// point is no lower in the picture than `keepLow` of the half view below the middle, the high
    /// point no higher than that above it, and the head is no more than `slack` degrees off the tilt
    /// the look wants (TiltFor with `putLow`): so it tilts down for a thing at her feet, and comes
    /// back up when she looks across the room again.
    /// </summary>
    public static bool TiltRests(float tiltNow, float lowDown, float highDown, float verticalFov, float restDown, float keepLow, float putLow, float slack)
    {
        float room = keepLow * 0.5f * verticalFov;
        if (lowDown - tiltNow > room && tiltNow < 79f) return false;   // about to run off the bottom of the picture
        if (tiltNow - highDown > room && tiltNow > -44f) return false;  // or off the top
        return Mathf.Abs(tiltNow - TiltFor(lowDown, highDown, verticalFov, restDown, putLow)) <= slack;
    }

    /// <summary>How far below level a point `up` above the floor and `away` along it lies, seen from eyes `eyeUp` above the floor, in degrees.</summary>
    public static float DownTo(float eyeUp, float up, float away) => Mathf.Atan2(eyeUp - up, Mathf.Max(away, 0.05f)) * Mathf.Rad2Deg;

    // Which way the eyes face on the floor, and how wide they see: the "view" of the observation.
    public Vector2 Facing => new Vector2(eye.transform.forward.x, eye.transform.forward.z).normalized;
    /// <summary>Where she looks, on the floor (Quest 13: the body states her hand's reach toward it), once she has looked somewhere.</summary>
    public Vector2 LookPoint => lookPoint;
    public bool HasLook => haveLook;
    public float Fov => horizontalFov;
    // Where the floor comes into view: nearer than this is under the camera.
    public float NearFloor()
    {
        var low = eye.ViewportPointToRay(new Vector3(0.5f, 0f, 0f)).direction;
        if (low.y >= -1e-3f) return 1e9f;
        float t = -(eye.transform.position.y - FloorY) / low.y;
        return new Vector2(low.x * t, low.z * t).magnitude;
    }

    // Turn the head toward the look point, render, send, read the answer and
    // add the hints. False when the eyes are not there (use the entity list).
    // (q45d: the way before, the whole look in one frame, for TifaClient with
    // Think Off Frame unticked; BeginLook and LookDone spread it over frames.)
    public bool See(long tick, float tickSeconds)
    {
        if (!BeginLook(tick, tickSeconds)) return false;
        var clock = System.Diagnostics.Stopwatch.StartNew();
        ReadRays();  // (its Complete() waits for the job threads here)
        float read = (float)clock.Elapsed.TotalMilliseconds;
        raysMilliseconds += read;
        lookMainMs += read;
        string line = null;
        Exception error = null;
        try { line = Vision(lookHeader); }
        catch (Exception e) { error = e; }
        lookStage = 0;
        return TakeAnswer(line, error, true);
    }

    /// <summary>q45d: a look begun, in this frame: the head turned toward the look point, the picture rendered and read
    /// back, and the depth and heat rays sent to Unity's job threads. LookDone carries it on in the frames after. False
    /// when the eyes are not there (the client sends the TifaEntity list) or a look is under way.</summary>
    public bool BeginLook(long tick, float tickSeconds)
    {
        if (!connected || lookStage != 0) return false;
        lookClock = System.Diagnostics.Stopwatch.StartNew();
        lookStartFrame = Time.frameCount;
        TurnHead();
        RenderColor();
        renderMilliseconds = (float)lookClock.Elapsed.TotalMilliseconds;
        lookHeader = Header(tick, tickSeconds);
        float before = (float)lookClock.Elapsed.TotalMilliseconds;
        SendRays();
        raysMilliseconds = (float)lookClock.Elapsed.TotalMilliseconds - before;
        lookMainMs = (float)lookClock.Elapsed.TotalMilliseconds;
        visionMs = 0f;
        lookStage = 1;
        return true;
    }

    /// <summary>q45d: the look carried on, a stage a frame: once the rays' jobs are done, their depth and heat are read
    /// and the eyes' library looks at the frame on a thread of its own; once it has answered, the answer is taken, with
    /// the hints. True when the look is over; seen says whether the eyes answered (when not, the client sends the
    /// TifaEntity list, as for See's false).</summary>
    public bool LookDone(out bool seen)
    {
        seen = false;
        if (lookStage == 1)
        {
            if (!raysDone.IsCompleted) return false;
            var clock = System.Diagnostics.Stopwatch.StartNew();
            ReadRays();
            float read = (float)clock.Elapsed.TotalMilliseconds;
            raysMilliseconds += read;
            lookMainMs += read;
            string header = lookHeader;
            vision = Task.Run(() =>
            {
                var c = System.Diagnostics.Stopwatch.StartNew();
                try { return Vision(header); }
                finally { visionMs = (float)c.Elapsed.TotalMilliseconds; }
            });
            lookStage = 2;
            return false;
        }
        if (lookStage == 2)
        {
            if (!vision.IsCompleted) return false;
            string line = null;
            Exception error = null;
            try { line = vision.Result; }
            catch (AggregateException e) { error = e.InnerException ?? e; }
            vision = null;
            lookStage = 0;
            seen = TakeAnswer(line, error, false);
            return true;
        }
        return true;
    }

    /// <summary>q45d: a look is under way (begun, not over).</summary>
    public bool Looking => lookStage != 0;

    // q45d: the eyes' library (or their program) looks at the frame: on the eyes' own thread, or in the frame (See).
    // The picture, the depth and the heat are not touched in the frames until the look is over.
    string Vision(string header)
    {
        lock (eyesLock)
        {
            if (native != IntPtr.Zero) return TifaEyesNative.See(native, header, color, color.Length, depth, depth.Length, heat, heat.Length);
            if (stream == null) throw new IOException("the eyes are closed");
            SendFrame(header);
            string line = reader.ReadLine();
            if (line == null) throw new IOException("the eyes hung up");
            return line;
        }
    }

    // The eyes' answer taken, with the hints: the end of a look, in the frame. False when the eyes did not answer.
    bool TakeAnswer(string line, Exception error, bool inOneFrame)
    {
        var clock = System.Diagnostics.Stopwatch.StartNew();
        try
        {
            if (error != null) throw error;
            var reply = JsonUtility.FromJson<Reply>(line);
            // An answer of {"error": ...} has no sightings, but JsonUtility gives
            // a missing list as an empty one: the error is what says so.
            if (reply == null || !string.IsNullOrEmpty(reply.error) || reply.sightings == null)
            {
                Debug.LogWarning("Tifa eyes: " + (reply != null && !string.IsNullOrEmpty(reply.error) ? reply.error : "no sightings in the answer"));
                return false;
            }
            sightings = reply.sightings;
            focusSighting = reply.focus;
            eyesMilliseconds = reply.ms;
            sightingsSeen = sightings.Count;
            framesSent++;
            // The room (iteration 16). JsonUtility leaves a missing list empty, never null.
            scan = reply.scan != null && reply.scan.depth != null && reply.scan.depth.Count > 0 ? reply.scan : null;
            corners = reply.corners ?? new List<Corner>();
            doorways = reply.doorways ?? new List<Doorway>();
            walls = reply.walls ?? new List<Wall>();  // Quest 8
            cornersSeen = corners.Count;
            doorwaysSeen = doorways.Count;
            wallsSeen = walls.Count;
        }
        catch (Exception e)
        {
            Debug.LogWarning($"Tifa eyes: lost the eyes ({e.Message}); the mind gets the TifaEntity list from now on.");
            connected = false;
            status = "lost the eyes: " + e.Message;
            return false;
        }
        AddHints();
        if (TifaStates.Instance != null) SeeStates();  // q37 (Quest 22): doors and switches, and the dark
        lookMainMs += (float)clock.Elapsed.TotalMilliseconds;
        lookMilliseconds = (float)lookClock.Elapsed.TotalMilliseconds;
        lookFrameMilliseconds = lookMainMs;
        lookThreadMilliseconds = inOneFrame ? 0f : visionMs;
        lookFrames = Time.frameCount - lookStartFrame + 1;
        // What the eyes cost, in the log now and then (the first frames, then
        // once a minute at five ticks a second), and whether the camera drew.
        if (framesSent <= 3 || framesSent % 300 == 0)
        {
            if (inOneFrame)
                Debug.Log($"Tifa eyes: frame {framesSent}: {sightingsSeen} sightings, {cornersSeen} corners, {doorwaysSeen} doorways, {wallsSeen} walls; the eyes {eyesMilliseconds:F1} ms, the whole look {lookMilliseconds:F1} ms (the render and its read back {renderMilliseconds:F1}, the rays {raysMilliseconds:F1}); brightness {Brightness():F0} of 255");
            else
                Debug.Log($"Tifa eyes: frame {framesSent}: {sightingsSeen} sightings, {cornersSeen} corners, {doorwaysSeen} doorways, {wallsSeen} walls; the eyes {eyesMilliseconds:F1} ms on their own thread ({visionMs:F1} by the clock); in the frames {lookFrameMilliseconds:F1} ms (the render and its read back {renderMilliseconds:F1}, the rays sent and read {raysMilliseconds:F1}); the look over {lookFrames} frames, {lookMilliseconds:F1} ms; brightness {Brightness():F0} of 255");
        }
        return true;
    }

    // The colour picture's mean brightness on a sparse grid: 0 means the
    // camera drew nothing (a render pipeline that ignores Camera.Render).
    float Brightness()
    {
        if (color == null || color.Length < 3) return 0f;
        long sum = 0;
        int n = 0;
        for (int i = 0; i + 2 < color.Length; i += 3 * 97)
        {
            sum += color[i] + color[i + 1] + color[i + 2];
            n += 3;
        }
        return n > 0 ? (float)sum / n : 0f;
    }

    void TurnHead()
    {
        if (!haveLook) return;
        if (headUp)
        {
            TurnHeadUp();
            return;
        }
        var pos = eye.transform.position;
        var aim = new Vector3(lookPoint.x, FloorY + lookHeight, lookPoint.y);
        var want = aim - pos;
        if (want.magnitude < 0.3f) return;
        NoteTilt(Mathf.Asin(Mathf.Clamp(-eye.transform.forward.y, -1f, 1f)) * Mathf.Rad2Deg);
        var wantRot = Quaternion.LookRotation(want.normalized, Vector3.up);
        // Quest 11 (the user, 11 November: "she should be able to move the focus onto that spot
        // without moving her head since it is in view just not focus ... so her head quits bouncing
        // around"): what she looks at well inside the view gets the focus alone (the eyes read the
        // thing at the look point wherever it is in the picture) and the head stays; outside that,
        // the head turns and goes on turning until it is in the middle.
        bool counted = lookIsNew;
        if (lookIsNew)
        {
            lookIsNew = false;
            looksMade++;
        }
        if (!headTurning)
        {
            Vector3 local = Quaternion.Inverse(eye.transform.rotation) * want.normalized;
            if (HeadRests(local, horizontalFov, VerticalFov(), headRest)) { ReportHead(); return; }
            headTurning = true;
            if (counted) headTurns++;
        }
        eye.transform.rotation = Quaternion.RotateTowards(eye.transform.rotation, wantRot, maxTurnPerTick);
        if (Quaternion.Angle(eye.transform.rotation, wantRot) < 2f) headTurning = false;
        ReportHead();
    }

    // Quest 15 (the user, 13 November: "she is looking down most of the time"). Until now her head put
    // what she looked at in the middle of the picture, 0.4 m above the floor: from eyes 1.9 m up that
    // is 20 degrees down at four metres, 37 at two, 56 at one, and she is nearly always within four
    // metres of what she looks at. Now her head has a resting tilt, a little below level (the room,
    // the people in it and the floor from under two metres on are all in the picture), and leaves it
    // only as far as the look needs:
    //   a spot on the floor: the floor there stays in the picture (the mind takes a spot it looks at
    //     to be in view);
    //   a thing: the floor at its nearest part stays in the picture (her eyes measure how far a
    //     thing is by its foot, and one cut off by the picture's edge is not seen clearly);
    //   a person: their face, and nothing lower (a person is known by the face, and one cut off at
    //     the knees is still that person to her).
    // Across, the head rests as before (Quest 11): what she looks at within headRest of the half view.
    void TurnHeadUp()
    {
        var pos = eye.transform.position;
        float eyeUp = Mathf.Max(0.3f, pos.y - FloorY);
        var me = new Vector2(pos.x, pos.z);
        float away = Vector2.Distance(lookPoint, me);
        if (body == null) body = GetComponent<TifaClient>();
        TifaEntity there = body != null ? body.At(lookPoint) : null;
        float lowDown, highDown;
        if (there != null && there.isPerson)
        {
            lowDown = highDown = DownTo(eyeUp, FaceUp(there), away);
        }
        else
        {
            float near = there != null ? Mathf.Min(away, TifaClient.GapTo(there, me)) : away;
            // Where it will be a tick from now, at the pace she walks toward it: the head is there first,
            // so that a thing she walks up to is not cut off at the bottom of the next picture.
            if (body != null) near -= body.StepToward(lookPoint);
            lowDown = highDown = DownTo(eyeUp, 0f, Mathf.Max(near, 0.3f));
        }
        float vfov = VerticalFov();
        Vector3 f = eye.transform.forward;
        float tiltNow = Mathf.Asin(Mathf.Clamp(-f.y, -1f, 1f)) * Mathf.Rad2Deg;
        float yawNow = Mathf.Atan2(f.x, f.z) * Mathf.Rad2Deg;
        float yawWant = away > 0.05f ? Mathf.Atan2(lookPoint.x - pos.x, lookPoint.y - pos.z) * Mathf.Rad2Deg : yawNow;
        NoteTilt(tiltNow);
        bool counted = lookIsNew;
        if (lookIsNew)
        {
            lookIsNew = false;
            looksMade++;
        }
        if (!headTurning)
        {
            bool across = headRest > 0f && Mathf.Abs(Mathf.DeltaAngle(yawNow, yawWant)) <= headRest * 0.5f * horizontalFov;
            if (across && TiltRests(tiltNow, lowDown, highDown, vfov, restTilt, keepLow, putLow, tiltSlack)) { ReportHead(); return; }
            headTurning = true;
            if (counted) headTurns++;
        }
        var wantRot = Quaternion.Euler(TiltFor(lowDown, highDown, vfov, restTilt, putLow), yawWant, 0f);
        eye.transform.rotation = Quaternion.RotateTowards(eye.transform.rotation, wantRot, maxTurnPerTick);
        if (Quaternion.Angle(eye.transform.rotation, wantRot) < 2f) headTurning = false;
        ReportHead();
    }

    // How high a person's face is above her floor: a little under the top of their collider.
    float FaceUp(TifaEntity person)
    {
        var c = person.GetComponent<Collider>();
        float top = c != null ? c.bounds.max.y : person.transform.position.y + 0.8f;
        return Mathf.Max(0.3f, top - FloorY - 0.12f);
    }

    void NoteTilt(float tiltNow)
    {
        headTilt = tiltNow;
        tiltSum += tiltNow;
        tiltSumAll += tiltNow;
        tiltTicks++;
        tiltTicksAll++;
        if (tiltNow > kWellDown) tiltTicksDown++;
        headTiltMean = (float)(tiltSumAll / tiltTicksAll);
    }

    // For the log, every 200 looks at a new spot: how often the head turned for one, and (Quest 15)
    // how far down it was tilted over those ticks.
    void ReportHead()
    {
        if (looksMade - looksLogged < 200) return;
        int looks = looksMade - looksLogged, turns = headTurns - turnsLogged;
        looksLogged = looksMade;
        turnsLogged = headTurns;
        string tilt = "";
        if (tiltTicks > 0)
            tilt = $"; over those {tiltTicks} ticks her head was {tiltSum / tiltTicks:F0} degrees below level on average and more than {kWellDown:F0} below for {100f * tiltTicksDown / tiltTicks:F0}% of them" +
                   (headUp ? $" (it rests {restTilt:F0} below level)" : " (the head of Quest 14: what she looks at in the middle of the picture)");
        tiltSum = 0.0;
        tiltTicks = tiltTicksDown = 0;
        Debug.Log($"Tifa eyes: of her last {looks} looks at a new spot her head turned for {turns}; for the other {looks - turns} the focus moved and the head stayed (it rests within {headRest:F2} of the half view){tilt}");
    }

    void RenderColor()
    {
        // Quest 10: her camera sees things as they are, without the drawing's ink and the people's drawn faces.
        Shader.SetGlobalFloat(TifaArt.EyeViewId, 1f);
        try { eye.Render(); }
        finally { Shader.SetGlobalFloat(TifaArt.EyeViewId, 0f); }  // your view keeps its ink and faces whatever happens
        var old = RenderTexture.active;
        RenderTexture.active = target;
        readback.ReadPixels(new Rect(0, 0, colorWidth, colorHeight), 0, 0, false);
        RenderTexture.active = old;
        // RGB24, rows from the bottom up: the header says so, and the eyes turn it over.
        var raw = readback.GetRawTextureData<byte>();
        if (color == null || color.Length != raw.Length) color = new byte[raw.Length];
        raw.CopyTo(color);
    }

    // q45d: the depth and heat rays, one for each pixel of the depth picture
    // (19,200), aimed and cast on Unity's job threads; ReadRays takes what they
    // hit, in a later frame (or at once, in See). Aimed as before: row 0 is the
    // top of the picture.
    struct AimRays : IJobParallelFor
    {
        [WriteOnly] public NativeArray<RaycastCommand> commands;
        public Vector3 origin, f, r, u;
        public float fl, maxRange;
        public int width, height, layers;
#if UNITY_2022_2_OR_NEWER
        public PhysicsScene scene;
#endif
        public void Execute(int k)
        {
            int j = k / width, i = k - j * width;
            var dir = (f + r * ((i + 0.5f - 0.5f * width) / fl) - u * ((j + 0.5f - 0.5f * height) / fl)).normalized;
#if UNITY_2022_2_OR_NEWER
            commands[k] = new RaycastCommand(scene, origin, dir, new QueryParameters(layers, false, QueryTriggerInteraction.Ignore, false), maxRange);
#else
            commands[k] = new RaycastCommand(origin, dir, maxRange, layers, 1);
#endif
        }
    }

    void SendRays()
    {
        DropRays();
        int n = depthWidth * depthHeight;
        rayCommands = new NativeArray<RaycastCommand>(n, Allocator.TempJob, NativeArrayOptions.UninitializedMemory);
        rayHits = new NativeArray<RaycastHit>(n, Allocator.TempJob);
        var aim = new AimRays
        {
            commands = rayCommands,
            origin = eye.transform.position,
            f = eye.transform.forward,
            r = eye.transform.right,
            u = eye.transform.up,
            fl = 0.5f * depthWidth / Mathf.Tan(0.5f * horizontalFov * Mathf.Deg2Rad),
            maxRange = maxRange,
            width = depthWidth,
            height = depthHeight,
            layers = depthLayers,
#if UNITY_2022_2_OR_NEWER
            scene = Physics.defaultPhysicsScene,
#endif
        };
        var aimed = aim.Schedule(n, 512);
        raysDone = RaycastCommand.ScheduleBatch(rayCommands, rayHits, 256, aimed);
        raysOut = true;
        JobHandle.ScheduleBatchedJobs();
    }

    // What the rays hit, into the depth and heat pictures (in the frame: a
    // Collider may be asked for on the main thread only). The heat of what a
    // ray hit is found once a look for each collider, not once a ray (19,200
    // rays, a handful of colliders): the same heat for less of the headset's
    // time. (q45d: a hit told apart by its id; its Collider asked for once.)
    void ReadRays()
    {
        if (!raysOut) return;
        raysDone.Complete();
        raysOut = false;
        int n = depthWidth * depthHeight;
        heatOfHit.Clear();
        byte room = (byte)Mathf.RoundToInt(roomTemperature * 255f);
        HitId last = default(HitId);
        short lastHeat = -1;
        bool haveLast = false;
        for (int k = 0; k < n; k++)
        {
            var h = rayHits[k];
            HitId id = IdOf(h);
            if (id == default(HitId)) { depth[k] = 0f; heat[k] = room; continue; }
            if (!haveLast || id != last)
            {
                if (!heatOfHit.TryGetValue(id, out lastHeat))
                {
                    lastHeat = HeatOf(h.collider);
                    heatOfHit[id] = lastHeat;
                }
                last = id;
                haveLast = true;
            }
            if (lastHeat < 0) { depth[k] = 0f; heat[k] = room; continue; }  // its collider is gone: as if nothing was hit
            depth[k] = h.distance;
            heat[k] = (byte)lastHeat;
        }
        rayCommands.Dispose();
        rayHits.Dispose();
    }

    // A collider's heat, as the depth picture's heat has it: the temperature its thing feels of close up, else the room's.
    // -1 when the collider is gone.
    short HeatOf(Collider c)
    {
        if (c == null) return -1;
        float temperature = roomTemperature;
        var e = c.GetComponentInParent<TifaEntity>();
        if (e != null) foreach (var q in e.closeUpNumbers) if (q.key == "temperature") temperature = q.value;
        return (short)Mathf.RoundToInt(Mathf.Clamp01(temperature) * 255f);
    }

#if UNITY_6000_3_OR_NEWER
    static HitId IdOf(RaycastHit h) => h.colliderEntityId;
#else
    static HitId IdOf(RaycastHit h) => h.colliderInstanceID;
#endif

    // q45d: rays sent and not read (the eyes put away): waited for and let go.
    void DropRays()
    {
        if (!raysOut) return;
        raysDone.Complete();
        raysOut = false;
        rayCommands.Dispose();
        rayHits.Dispose();
    }

    // The frame's header line (bridge/PROTOCOL.md, "The eyes' wire"), the
    // same for the library and the program.
    string Header(long tick, float tickSeconds)
    {
        var ci = CultureInfo.InvariantCulture;
        var pos = eye.transform.position;
        var fwd = eye.transform.forward;
        var up = eye.transform.up;
        sb.Clear();
        sb.Append("{\"frame\":").Append(tick).Append(",\"t\":").Append(tick).Append(",\"dt\":").Append(tickSeconds.ToString("F3", ci));
        // Its height above her floor (Quest 4: a building's floors; 0 on one floor).
        sb.Append(",\"camera\":{\"x\":").Append(pos.x.ToString("F3", ci)).Append(",\"y\":").Append(pos.z.ToString("F3", ci)).Append(",\"z\":").Append((pos.y - FloorY).ToString("F3", ci));
        sb.Append(",\"forward\":[").Append(fwd.x.ToString("F4", ci)).Append(",").Append(fwd.z.ToString("F4", ci)).Append(",").Append(fwd.y.ToString("F4", ci)).Append("]");
        sb.Append(",\"up\":[").Append(up.x.ToString("F4", ci)).Append(",").Append(up.z.ToString("F4", ci)).Append(",").Append(up.y.ToString("F4", ci)).Append("]");
        sb.Append(",\"hfov\":").Append(horizontalFov.ToString("F2", ci)).Append("}");
        if (haveLook) sb.Append(",\"look\":{\"x\":").Append(lookPoint.x.ToString("F3", ci)).Append(",\"y\":").Append(lookPoint.y.ToString("F3", ci)).Append("}");
        var tc = GetComponent<TifaClient>();
        if (tc != null)
            sb.Append(",\"extent\":{\"xmin\":").Append(tc.extentXMin.ToString("F2", ci)).Append(",\"xmax\":").Append(tc.extentXMax.ToString("F2", ci))
              .Append(",\"ymin\":").Append(tc.extentYMin.ToString("F2", ci)).Append(",\"ymax\":").Append(tc.extentYMax.ToString("F2", ci)).Append("}");
        // Who is who, for a real face the eyes might see: the face tag of each person.
        sb.Append(",\"names\":[");
        bool first = true;
        foreach (var e in TifaEntity.All)
        {
            if (!e.isPerson || !OnHerFloor(e)) continue;
            string face = null;
            foreach (var q in e.tags) if (q.key == "face") face = q.tag;
            if (string.IsNullOrEmpty(face)) continue;
            if (!first) sb.Append(",");
            first = false;
            sb.Append("{\"x\":").Append(e.transform.position.x.ToString("F3", ci)).Append(",\"y\":").Append(e.transform.position.z.ToString("F3", ci))
              .Append(",\"name\":\"").Append(Escape(face)).Append("\"}");
        }
        sb.Append("]");
        sb.Append(",\"color\":{\"w\":").Append(colorWidth).Append(",\"h\":").Append(colorHeight).Append(",\"format\":\"rgb8\",\"rows\":\"bottom-up\",\"bytes\":").Append(color.Length).Append("}");
        sb.Append(",\"depth\":{\"w\":").Append(depthWidth).Append(",\"h\":").Append(depthHeight).Append(",\"format\":\"f32\",\"kind\":\"range\",\"bytes\":").Append(depth.Length * 4).Append("}");
        sb.Append(",\"heat\":{\"w\":").Append(depthWidth).Append(",\"h\":").Append(depthHeight).Append(",\"format\":\"u8\",\"bytes\":").Append(heat.Length).Append("}}");
        return sb.ToString();
    }

    // The frame to the program: the header line, then the bytes.
    void SendFrame(string headerLine)
    {
        var header = Encoding.UTF8.GetBytes(headerLine + "\n");
        stream.Write(header, 0, header.Length);
        stream.Write(color, 0, color.Length);
        var depthBytes = new byte[depth.Length * 4];
        Buffer.BlockCopy(depth, 0, depthBytes, 0, depthBytes.Length);  // little-endian floats on every Unity platform
        stream.Write(depthBytes, 0, depthBytes.Length);
        stream.Write(heat, 0, heat.Length);
        stream.Flush();
    }

    static bool Emergency(string state) => state == "hurt" || state == "danger" || state == "unconscious" || state == "agitated";

    // Floors (Quest 4): her floor's surface, and whether a thing is on it (the body knows).
    TifaClient body;
    float FloorY
    {
        get
        {
            if (body == null) body = GetComponent<TifaClient>();
            return body != null ? body.FloorY : 0f;
        }
    }
    bool OnHerFloor(TifaEntity e)
    {
        if (body == null) body = GetComponent<TifaClient>();
        return body == null || body.OnMyFloor(e.transform);
    }

    // What the body knows that the eyes cannot see (the same rules as the
    // eyes' own hints.cpp): each sighting takes the nearest TifaEntity not
    // yet taken, within hintRadius.
    void AddHints()
    {
        var taken = new HashSet<TifaEntity>();
        for (int i = 0; i < sightings.Count; i++)
        {
            var s = sightings[i];
            TifaEntity best = null;
            float bd = hintRadius;
            foreach (var e in TifaEntity.All)
            {
                if (taken.Contains(e) || !OnHerFloor(e) || e.heldByHer) continue;  // (q37: what is in her hand is not on the floor for her eyes)
                float d = Vector2.Distance(new Vector2(e.transform.position.x, e.transform.position.z), new Vector2(s.x, s.y));
                if (d <= bd) { bd = d; best = e; }
            }
            if (best == null) continue;
            taken.Add(best);
            bool focus = i == focusSighting;
            // What kind of thing: the dock, a person, the stairs (Quest 4), or an object.
            string kind = best.isDock ? "dock" : (best.isPerson ? "person" : "object");
            foreach (var q in best.tags) if (q.key == "kind" && q.tag == "stairs") kind = "stairs";
            foreach (var q in s.qualities) if (q.key == "kind") q.tag = kind;
            if (best.isPerson && !string.IsNullOrEmpty(best.state))
            {
                if (focus) s.qualities.Add(new Quality { key = "state", tag = best.state, conf = 0.9f });
                else if (Emergency(best.state)) s.qualities.Add(new Quality { key = "state", tag = best.state, conf = 0.4f });
            }
            if (!focus) continue;
            bool hasFace = false;
            foreach (var q in s.qualities) hasFace = hasFace || q.key == "face";
            foreach (var q in best.tags)
            {
                if (q.key == "kind" || q.key == "shape" || q.key == "color" || q.key == "state") continue;  // the eyes read these
                if (q.key == "face" && hasFace) continue;
                if (q.key == "age" || q.key == "sex") { if (best.isPerson) s.qualities.Add(new Quality { key = q.key, tag = q.tag, conf = q.confidence }); continue; }
                if (q.key == "face") { if (best.isPerson) s.qualities.Add(new Quality { key = "face", tag = q.tag, conf = 0.9f }); continue; }
                s.qualities.Add(new Quality { key = q.key, tag = q.tag, conf = q.confidence });
            }
        }
    }

    // q37 (Quest 22 in the headset): things with state, and the dark (TifaStates). Her eyes find things by their
    // depth, and a shut door is flush with its wall and a switch nearly so: a narrow detector of doors and switches,
    // as a real robot's would be, reports each one in her view and in her line of sight (a door within 8 m, a switch
    // within 4 m; a frame in six missed beyond 4 m), unless her eyes already have it. How it is set (shut or open, on
    // or off) she reads clearly: a door within 6 m, a switch only in focus within 2 m. In a dark room a thing farther
    // than 3 m from her is not made out at all, and one farther than 1.2 m not clearly: its colour and shape in
    // doubt, and nothing more said of it (the text world's dark_sight and dark_clear).
    readonly System.Random stateDice = new System.Random(9241);
    public int doorsSeen, switchesSeen, darkDropped;
    void SeeStates()
    {
        if (body == null) body = GetComponent<TifaClient>();
        var st = TifaStates.Instance;
        var me = new Vector2(transform.position.x, transform.position.z);
        Vector3 from = eye != null ? eye.transform.position : transform.position + Vector3.up * eyeHeight;
        Vector3 fwd = eye != null ? eye.transform.forward : transform.forward;
        var fwd2 = new Vector2(fwd.x, fwd.z);
        if (fwd2.sqrMagnitude < 1e-6f) fwd2 = new Vector2(0f, 1f);
        fwd2.Normalize();
        Sighting Near(Vector2 at, float r)
        {
            foreach (var s in sightings) if (Vector2.Distance(new Vector2(s.x, s.y), at) <= r) return s;
            return null;
        }
        bool InSight(TifaEntity e, Vector3 at, float range)
        {
            var to = new Vector2(at.x, at.z) - me;
            float d = to.magnitude;
            if (d > range || d < 0.05f) return d < 0.05f;
            if (Vector2.Angle(fwd2, to) > 0.5f * horizontalFov - 2f) return false;
            var dir = at - from;
            if (Physics.Raycast(from, dir.normalized, out var hit, dir.magnitude + 0.05f, depthLayers, QueryTriggerInteraction.Ignore))
                return hit.collider.GetComponentInParent<TifaEntity>() == e;
            return true;
        }
        void Add(TifaEntity e, Vector2 at, string shape, float size, bool clearState)
        {
            var s = Near(at, 0.5f);
            bool made = s == null;
            if (made)
            {
                s = new Sighting { x = at.x, y = at.y };
                s.qualities.Add(new Quality { key = "kind", tag = "object", conf = 0.9f });
                s.qualities.Add(new Quality { key = "shape", tag = shape, conf = 0.8f });
                string colour = "";
                foreach (var t in e.tags) if (t.key == "color") colour = t.tag;
                if (colour != "") s.qualities.Add(new Quality { key = "color", tag = colour, conf = 0.8f });
                s.qualities.Add(new Quality { key = "size", num = size, conf = 0.6f });
                s.nearest = Vector2.Distance(me, at);
                sightings.Add(s);
            }
            if (clearState && !string.IsNullOrEmpty(e.thingState))
            {
                s.qualities.RemoveAll(q => q.key == "state");
                s.qualities.Add(new Quality { key = "state", tag = e.thingState, conf = 0.9f });
            }
        }
        float feet = body != null ? body.FeetY : transform.position.y;
        foreach (var d in st.doors)
        {
            if (d.entity == null || Mathf.Abs(d.gap0.y - feet) > 1f) continue;
            // Shut, it is the face of its doorway toward her; open, the panel where it stands.
            Vector3 at = d.shut ? d.Middle + d.Normal * (d.Side(transform.position) >= 0f ? 0.06f : -0.06f) : d.entity.transform.position;
            float dist = Vector2.Distance(me, new Vector2(at.x, at.z));
            if (!InSight(d.entity, d.entity.transform.position, 8f)) continue;
            if (dist > 4f && stateDice.Next(6) == 0) continue;
            doorsSeen++;
            Add(d.entity, new Vector2(at.x, at.z), "flat", 0.5f, dist <= 6f);
        }
        foreach (var sw in st.switches)
        {
            if (sw.entity == null || !OnHerFloor(sw.entity)) continue;
            var at = sw.entity.transform.position;
            float dist = Vector2.Distance(me, new Vector2(at.x, at.z));
            if (!InSight(sw.entity, at, 4f)) continue;
            if (dist > 4f && stateDice.Next(6) == 0) continue;
            switchesSeen++;
            int before = sightings.Count;
            Add(sw.entity, new Vector2(at.x, at.z), "box", 0.06f, false);
            bool focus = focusSighting >= 0 && focusSighting < before && Vector2.Distance(new Vector2(sightings[focusSighting].x, sightings[focusSighting].y), new Vector2(at.x, at.z)) < 0.4f;
            if ((focus || dist <= 1.2f) && dist <= 2f) Add(sw.entity, new Vector2(at.x, at.z), "box", 0.06f, true);
        }
        if (!st.anyDark) return;
        Sighting fs = focusSighting >= 0 && focusSighting < sightings.Count ? sightings[focusSighting] : null;
        for (int i = sightings.Count - 1; i >= 0; i--)
        {
            var s = sightings[i];
            if (!TifaStates.DarkAt(new Vector3(s.x, feet + 0.1f, s.y))) continue;
            float dist = Vector2.Distance(me, new Vector2(s.x, s.y));
            if (dist > 3f)
            {
                sightings.RemoveAt(i);
                darkDropped++;
                continue;
            }
            if (dist <= 1.2f) continue;
            foreach (var q in s.qualities)
                if (q.key == "color" || q.key == "shape") q.conf = Mathf.Min(q.conf, 0.4f);
            s.qualities.RemoveAll(q => q.key != "kind" && q.key != "color" && q.key != "shape" && q.key != "size");
        }
        focusSighting = fs != null ? sightings.IndexOf(fs) : -1;
    }

    // The sightings as the observation carries them.
    // secondsPerTick: the eyes' tracker gives velocity in metres a second; the
    // mind takes it in units a tick (iteration 11), as "v" on a sighting.
    // The room on the observation (iteration 16), after the sightings: "scan", "corners" and
    // "doorways" as bridge/PROTOCOL.md has them (a doorway is [x0, y0, x1, y1]).
    public void AppendRoom(StringBuilder o)
    {
        var ci = CultureInfo.InvariantCulture;
        if (scan != null)
        {
            o.Append(",\"scan\":{\"x\":").Append(scan.x.ToString("F3", ci)).Append(",\"y\":").Append(scan.y.ToString("F3", ci));
            o.Append(",\"fov\":").Append(scan.fov.ToString("F1", ci)).Append(",\"depth\":[");
            for (int i = 0; i < scan.depth.Count; i++)
            {
                if (i > 0) o.Append(",");
                o.Append(scan.depth[i].ToString("F2", ci));
            }
            o.Append("]}");
        }
        if (corners.Count > 0)
        {
            o.Append(",\"corners\":[");
            for (int i = 0; i < corners.Count; i++)
            {
                if (i > 0) o.Append(",");
                var c = corners[i];
                o.Append("{\"x\":").Append(c.x.ToString("F3", ci)).Append(",\"y\":").Append(c.y.ToString("F3", ci));
                o.Append(",\"confidence\":").Append(c.confidence.ToString("F2", ci));
                if (c.convex) o.Append(",\"convex\":true");  // Quest 4: a room that goes round a corner
                o.Append("}");
            }
            o.Append("]");
        }
        if (doorways.Count > 0)
        {
            o.Append(",\"doorways\":[");
            for (int i = 0; i < doorways.Count; i++)
            {
                if (i > 0) o.Append(",");
                var d = doorways[i];
                o.Append("[").Append(d.x0.ToString("F3", ci)).Append(",").Append(d.y0.ToString("F3", ci)).Append(",");
                o.Append(d.x1.ToString("F3", ci)).Append(",").Append(d.y1.ToString("F3", ci)).Append("]");
            }
            o.Append("]");
        }
        if (walls.Count > 0)  // the wall runs with what ends each (Quest 8)
        {
            o.Append(",\"walls\":[");
            for (int i = 0; i < walls.Count; i++)
            {
                if (i > 0) o.Append(",");
                var w = walls[i];
                o.Append("{\"x0\":").Append(w.x0.ToString("F3", ci)).Append(",\"y0\":").Append(w.y0.ToString("F3", ci));
                o.Append(",\"x1\":").Append(w.x1.ToString("F3", ci)).Append(",\"y1\":").Append(w.y1.ToString("F3", ci));
                o.Append(",\"end0\":\"").Append(w.end0 ?? "view").Append("\",\"end1\":\"").Append(w.end1 ?? "view").Append("\"}");
            }
            o.Append("]");
        }
    }

    public void AppendSightings(StringBuilder o, float secondsPerTick)
    {
        var ci = CultureInfo.InvariantCulture;
        bool first = true;
        foreach (var s in sightings)
        {
            if (!first) o.Append(",");
            first = false;
            o.Append("{\"x\":").Append(s.x.ToString("F3", ci)).Append(",\"y\":").Append(s.y.ToString("F3", ci)).Append(",\"qualities\":[");
            bool fq = true;
            foreach (var q in s.qualities)
            {
                if (!fq) o.Append(",");
                fq = false;
                o.Append("{\"key\":\"").Append(Escape(q.key)).Append("\",");
                if (q.Numeric) o.Append("\"num\":").Append(q.num.ToString("F3", ci));
                else o.Append("\"tag\":\"").Append(Escape(q.tag)).Append("\"");
                o.Append(",\"conf\":").Append(q.conf.ToString("F2", ci)).Append("}");
            }
            o.Append("]");
            if (s.track >= 0)
            {
                // Iteration 15: the tracker gives a velocity only once its evidence is in (three steps that
                // agree); until then none at all, so the mind goes by its own sightings.
                if (s.vx != 0f || s.vy != 0f)
                    o.Append(",\"v\":[").Append((s.vx * secondsPerTick).ToString("F3", ci)).Append(",").Append((s.vy * secondsPerTick).ToString("F3", ci)).Append("]");
                o.Append(",\"track\":").Append(s.track.ToString(ci));  // iteration 15: the eyes' track, a second witness
            }
            if (s.cut) o.Append(",\"cut\":true");  // iteration 15: only part of it in view
            if (s.nearest >= 0f) o.Append(",\"nearest\":").Append(s.nearest.ToString("F3", ci));  // Quest 13: how far its nearest part is
            if (!string.IsNullOrEmpty(s.picture)) o.Append(",\"picture\":\"").Append(Escape(s.picture)).Append("\"");  // Quest 16: a picture kept of it
            o.Append("}");
        }
    }

    // ---- Pictures (Tifa on the Quest 16).

    readonly Dictionary<int, string> pictureOf = new Dictionary<int, string>();  // by the thing's instance id: the picture it has, this run
    int pictureNumber = -1;  // the next picture's number; below 0: the folder has not been read yet

    /// <summary>The part of the frame a thing's bounds cover, in the frame's own pixels (rows from the bottom up, as the
    /// frame is read back); false when none of it is in front of the camera or inside the frame.</summary>
    public bool BoxInFrame(Bounds b, out RectInt box)
    {
        box = new RectInt();
        float x0 = float.MaxValue, y0 = float.MaxValue, x1 = float.MinValue, y1 = float.MinValue;
        int ahead = 0;
        for (int k = 0; k < 8; ++k)
        {
            var corner = b.center + Vector3.Scale(b.extents, new Vector3((k & 1) == 0 ? -1f : 1f, (k & 2) == 0 ? -1f : 1f, (k & 4) == 0 ? -1f : 1f));
            var v = eye.WorldToViewportPoint(corner);
            if (v.z <= 0.05f) continue;  // behind the camera: says nothing of where it is in the frame
            ahead++;
            x0 = Mathf.Min(x0, v.x); x1 = Mathf.Max(x1, v.x);
            y0 = Mathf.Min(y0, v.y); y1 = Mathf.Max(y1, v.y);
        }
        if (ahead < 8) return false;  // partly behind her: no whole picture of it
        return PictureBox(x0, y0, x1, y1, colorWidth, colorHeight, 0f, out box);
    }

    /// <summary>A box in the view (0 to 1 each way) as pixels of a frame, grown by a margin (a share of the box) and
    /// cut to the frame; false when less than 8 pixels of it either way are inside the frame. Its own function so
    /// that it can be checked without a scene.</summary>
    public static bool PictureBox(float x0, float y0, float x1, float y1, int width, int height, float margin, out RectInt box)
    {
        float mx = margin * (x1 - x0), my = margin * (y1 - y0);
        int px0 = Mathf.Clamp(Mathf.FloorToInt((x0 - mx) * width), 0, width), px1 = Mathf.Clamp(Mathf.CeilToInt((x1 + mx) * width), 0, width);
        int py0 = Mathf.Clamp(Mathf.FloorToInt((y0 - my) * height), 0, height), py1 = Mathf.Clamp(Mathf.CeilToInt((y1 + my) * height), 0, height);
        box = new RectInt(px0, py0, px1 - px0, py1 - py0);
        return box.width >= 8 && box.height >= 8;
    }

    /// <summary>A picture's file name: its number, and what the sim calls the thing (the stand-in reader cannot
    /// see, and reads what a picture shows from here; the real reader looks at the picture): "0012_coat-stand.png".</summary>
    public static string PictureName(int number, string thing)
    {
        var sb = new StringBuilder();
        foreach (char c in (thing ?? "").ToLowerInvariant())
        {
            if (c >= 'a' && c <= 'z' || c >= '0' && c <= '9') sb.Append(c);
            else if (sb.Length > 0 && sb[sb.Length - 1] != '-') sb.Append('-');
        }
        string name = sb.ToString().Trim('-');
        return number.ToString("D4", CultureInfo.InvariantCulture) + "_" + (name.Length > 0 ? name : "thing") + ".png";
    }

    /// <summary>Keeps a picture of a thing as it is in the frame just seen, at the mind's wish: the part of the
    /// frame its bounds cover, with a margin, as a PNG in the pictures' folder. Returns the picture's handle (its
    /// file name); the one it has, if it has one this run. Null, with why: pictures are off, the thing is not whole
    /// in the frame, a person is in the picture, or the file cannot be written.</summary>
    public string KeepPicture(Collider thing, string thingName, List<Collider> people, out string why)
    {
        why = null;
        if (!keepPictures || thing == null || readback == null) { why = "her eyes keep no pictures"; return null; }
        if (pictureOf.TryGetValue(thing.GetInstanceID(), out string has)) return has;
        if (!BoxInFrame(thing.bounds, out RectInt tight)) { why = "it is not whole in her view"; return null; }
        var b = thing.bounds;
        // The picture: the thing's box grown by the margin.
        PictureBox(tight.xMin / (float)colorWidth, tight.yMin / (float)colorHeight, tight.xMax / (float)colorWidth, tight.yMax / (float)colorHeight,
                   colorWidth, colorHeight, pictureMargin, out RectInt box);
        if (people != null)
            foreach (var p in people)
            {
                if (p == null || p == thing) continue;
                if (BoxInFrame(p.bounds, out RectInt pb) && pb.Overlaps(box)) { picturesRefused++; why = "a person is in the picture"; return null; }
                // A person only partly in the frame still counts when the part of the frame they cover meets the picture.
                var v = eye.WorldToViewportPoint(p.bounds.center);
                if (v.z > 0.05f && box.Contains(new Vector2Int(Mathf.RoundToInt(v.x * colorWidth), Mathf.RoundToInt(v.y * colorHeight))))
                { picturesRefused++; why = "a person is in the picture"; return null; }
            }
        try
        {
            string dir = Path.Combine(Application.persistentDataPath, picturesFolder);
            Directory.CreateDirectory(dir);
            if (pictureNumber < 0)
            {
                // The numbers go on from the pictures of earlier runs: her memory keeps their handles.
                pictureNumber = 1;
                foreach (var f in Directory.GetFiles(dir, "*.png"))
                {
                    string n = Path.GetFileName(f);
                    int under = n.IndexOf('_');
                    if (under > 0 && int.TryParse(n.Substring(0, under), NumberStyles.Integer, CultureInfo.InvariantCulture, out int was) && was >= pictureNumber) pictureNumber = was + 1;
                }
            }
            var crop = new Texture2D(box.width, box.height, TextureFormat.RGB24, false);
            crop.SetPixels(readback.GetPixels(box.x, box.y, box.width, box.height));
            crop.Apply(false);
            byte[] png = crop.EncodeToPNG();
            Destroy(crop);
            string handle = PictureName(pictureNumber, thingName);
            File.WriteAllBytes(Path.Combine(dir, handle), png);
            pictureNumber++;
            picturesKept++;
            lastPicture = handle;
            pictureOf[thing.GetInstanceID()] = handle;
            if (picturesKept <= 20 || picturesKept % 25 == 0)
                Debug.Log($"Tifa eyes: kept picture {picturesKept} this run, {handle} ({box.width} by {box.height} pixels of the frame), in {dir}");
            return handle;
        }
        catch (Exception ex)
        {
            why = "the picture could not be saved: " + ex.Message;
            return null;
        }
    }

    /// <summary>Says a picture was kept of the thing at a spot: its handle goes on the sighting nearest the spot
    /// (within the radius: a big thing's middle is the eyes' guess), for this tick's observation. False when no
    /// sighting is that near.</summary>
    public bool SayPicture(Vector2 where, string handle, float radius)
    {
        Sighting best = null;
        float bd = Mathf.Max(radius, hintRadius);
        foreach (var s in sightings)
        {
            float d = Vector2.Distance(new Vector2(s.x, s.y), where);
            if (d <= bd) { bd = d; best = s; }
        }
        if (best == null) return false;
        best.picture = handle;
        return true;
    }

    static string Escape(string s) => (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"");
}
