// Tifa on the Quest 10: the art checked against the colliders, in the editor,
// with no scene touched. Every kind of thing the building makes is built by
// TifaArt.Model as TifaArt.Dress puts it on (the same sizes, from TifaBuilding's
// catalogue), and its lowest and highest points are compared with its
// collider's floor and top; then a grown-up and a child are dressed and their
// lowest points compared with their feet. Writes art-check.txt in the project
// folder (beside Assets). Run it from Tifa > Check the art, or put a file
// art-check-request.txt in the project folder (the open editor picks it up
// within two seconds), or in batch mode: -executeMethod TifaArtCheck.Run.
// With art-scene-request.txt instead, the open editor enters Play mode, waits
// for the building, checks every thing, person, Tifa and the dock as built
// against the floor under it (art-scene.txt, with pictures of the worst in
// art-shots/), and leaves Play mode.
//
// Goes in Assets/Tifa/Editor/.
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

[InitializeOnLoad]
public static class TifaArtCheck
{
    const string RequestFile = "art-check-request.txt", ResultFile = "art-check.txt";
    const string SceneRequestFile = "art-scene-request.txt", SceneResultFile = "art-scene.txt";
    const float Tolerance = 0.005f;  // 5 mm: closer than that to the floor is on it
    static double next;

    static TifaArtCheck()
    {
        EditorApplication.update += Poll;
        playStarted = Time.realtimeSinceStartup;
    }

    static string Root => Directory.GetParent(Application.dataPath).FullName;

    static void Poll()
    {
        if (EditorApplication.timeSinceStartup < next) return;
        next = EditorApplication.timeSinceStartup + 2.0;
        if (EditorApplication.isCompiling || EditorApplication.isUpdating) return;
        string scene = Path.Combine(Root, SceneRequestFile);
        if (File.Exists(scene))
        {
            // The building is made only in Play mode: enter it, check once the building is up, leave it.
            if (!EditorApplication.isPlaying) { if (!EditorApplication.isPlayingOrWillChangePlaymode) EditorApplication.isPlaying = true; return; }
            var b = Object.FindFirstObjectByType<TifaBuilding>();
            if (b == null || string.IsNullOrEmpty(b.status) || Time.realtimeSinceStartup - playStarted < 4f) return;
            File.Delete(scene);
            try { RunInScene(); }
            finally { EditorApplication.isPlaying = false; }
            return;
        }
        string request = Path.Combine(Root, RequestFile);
        if (!File.Exists(request) || EditorApplication.isPlaying) return;
        File.Delete(request);
        Run();
    }

    static float playStarted;

    struct Kind { public string name, shape, colour; public float w, h, d; }

    static Kind K(string n, string s, string c, float w, float h, float d) => new Kind { name = n, shape = s, colour = c, w = w, h = h, d = d };

    // Every kind of thing in TifaBuilding's catalogue (Furnish and Extra), read from its source
    // so the check follows the catalogue, and the stairs' post.
    static List<Kind> Kinds()
    {
        var list = new List<Kind>();
        string path = null;
        foreach (var guid in AssetDatabase.FindAssets("TifaBuilding t:MonoScript"))
        {
            string p = AssetDatabase.GUIDToAssetPath(guid);
            if (Path.GetFileName(p) == "TifaBuilding.cs") path = p;
        }
        if (path == null) return list;
        string src = File.ReadAllText(path);
        int a = src.IndexOf("List<Spec> Furnish(string room)"), b = src.IndexOf("void Things(Level lv, Room r)");
        if (a < 0 || b < a) return list;
        var seen = new HashSet<string>();
        var rx = new System.Text.RegularExpressions.Regex("\\b(Box|Ball|Upright|Flat)\\(\"([^\"]+)\",\\s*(\"[^\"]*\"|AnyBright\\(\\)),\\s*([^)]*)\\)");
        foreach (System.Text.RegularExpressions.Match m in rx.Matches(src.Substring(a, b - a)))
        {
            var n = new List<float>();
            foreach (var x in m.Groups[4].Value.Split(',')) n.Add(float.Parse(x.Trim().TrimEnd('f'), System.Globalization.CultureInfo.InvariantCulture));
            string f = m.Groups[1].Value, colour = m.Groups[3].Value.StartsWith("Any") ? "red" : m.Groups[3].Value.Trim('"');
            Kind k = f == "Box" ? K(m.Groups[2].Value, "box", colour, n[0], n[1], n[2])
                : f == "Ball" ? K(m.Groups[2].Value, "round", colour, n[0], n[0], n[0])
                : f == "Upright" ? K(m.Groups[2].Value, "upright", colour, n[0], n[1], n[0])
                : K(m.Groups[2].Value, "flat", colour, n[0], 0.06f, n[1]);
            if (seen.Add($"{k.name}|{k.shape}|{k.colour}|{k.w}|{k.h}|{k.d}")) list.Add(k);
        }
        list.Add(K("stairs", "upright", "grey", 0.35f, 1.3f, 0.35f));
        return list;
    }

    [MenuItem("Tifa/Check the art")]
    public static void Run()
    {
        var sb = new StringBuilder();
        sb.AppendLine("Tifa art check, " + System.DateTime.Now.ToString("u") + ", Unity " + Application.unityVersion);
        sb.AppendLine("Each model in metres round its collider's centre: its floor is at -h/2, its top at h/2.");
        sb.AppendLine("sink: how far its lowest point is below its floor (cm); gap: how far above it; over: how far its top is over h/2 (cm); out x, out z: past half its width and depth (cm).");
        var kinds = Kinds();
        if (kinds.Count < 2) { Write(sb.AppendLine("TifaBuilding.cs's catalogue not found").ToString()); return; }
        int sunk = 0, floating = 0;
        var lines = new List<(float sink, string line)>();
        foreach (var k in kinds)
        {
            TifaArt.Part[] parts;
            try { parts = TifaArt.Model(k.name, k.shape, k.colour, k.w, k.h, k.d); }
            catch (System.Exception e) { lines.Add((99f, $"{k.name} ({k.shape} {k.w:F2} x {k.h:F2} x {k.d:F2}): build failed: {e.Message}")); continue; }
            bool any = false;
            var lo = new Vector3(float.MaxValue, float.MaxValue, float.MaxValue);
            var hi = new Vector3(float.MinValue, float.MinValue, float.MinValue);
            if (parts != null)
                foreach (var p in parts)
                {
                    if (p.mesh == null) continue;
                    var b = p.mesh.bounds;
                    lo = Vector3.Min(lo, b.min + p.at);
                    hi = Vector3.Max(hi, b.max + p.at);
                    any = true;
                }
            if (!any) { lines.Add((98f, $"{k.name}: no mesh")); continue; }
            float floor = -k.h * 0.5f;
            float sink = floor - lo.y, over = hi.y - k.h * 0.5f;
            float outX = Mathf.Max(hi.x, -lo.x) - k.w * 0.5f, outZ = Mathf.Max(hi.z, -lo.z) - k.d * 0.5f;
            string flag = sink > Tolerance ? "  SINKS" : (-sink > 0.02f ? "  FLOATS" : "");
            if (sink > Tolerance) sunk++;
            if (-sink > 0.02f) floating++;
            lines.Add((sink, $"{k.name} ({k.shape} {k.colour} {k.w:F2} x {k.h:F2} x {k.d:F2}): sink {sink * 100f:F1}, gap {Mathf.Max(0f, -sink) * 100f:F1}, over {over * 100f:F1}, out x {outX * 100f:F1}, out z {outZ * 100f:F1}{flag}"));
        }
        lines.Sort((a, b) => b.sink.CompareTo(a.sink));
        sb.AppendLine($"{kinds.Count} kinds: {sunk} sink into the floor by more than {Tolerance * 1000f:F0} mm, {floating} stand more than 2 cm above it.");
        foreach (var l in lines) sb.AppendLine("  " + l.line);
        People(sb);
        Turns(sb);
        Rests(sb);
        Reaches(sb);
        Hands(sb);
        Pushes(sb);
        Tilts(sb);
        Sides(sb);
        Feet(sb);
        Pictures(sb);
        Write(sb.ToString());
    }

    // Quest 15 (the user, 13 November: "she is looking down most of the time"): her head's tilt,
    // TifaEyes.TiltFor and TiltRests, the functions the headset's head runs, for eyes 1.9 m up and
    // a view 90 by 73.7 degrees: a resting tilt 10 degrees below level, left only as far as it takes
    // to keep what she looks at in the picture (no lower than 0.85 of the half view below its middle;
    // then put at 0.6), and come back to once the head is 8 degrees off what the look needs.
    static void Tilts(StringBuilder sb)
    {
        const float hfov = 90f, restDown = 10f, keepLow = 0.85f, putLow = 0.6f, slack = 8f, eyeUp = 1.9f;
        float vfov = TifaEyes.VerticalFovOf(hfov, 640f / 480f);
        var rows = new List<string>();
        int fails = 0;
        void Wants(string what, float lowDown, float highDown, float wanted)
        {
            float got = TifaEyes.TiltFor(lowDown, highDown, vfov, restDown, putLow);
            bool ok = Mathf.Abs(got - wanted) <= 0.06f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what} ({lowDown:F1} degrees below level): her head wants {got:F1} below level ({wanted:F1} wanted)");
        }
        void Stays(string what, float tiltNow, float lowDown, bool wanted)
        {
            bool rests = TifaEyes.TiltRests(tiltNow, lowDown, lowDown, vfov, restDown, keepLow, putLow, slack);
            if (rests != wanted) fails++;
            rows.Add($"  {(rests == wanted ? "ok" : "FAILS")}: her head {tiltNow:F0} below level, {what} ({lowDown:F1} below level): it {(rests ? "stays" : "moves")} ({(wanted ? "to stay" : "to move")} wanted)");
        }
        float spot4 = TifaEyes.DownTo(eyeUp, 0f, 4f), spot2 = TifaEyes.DownTo(eyeUp, 0f, 2f), foot = TifaEyes.DownTo(eyeUp, 0f, 0.84f);
        float face = TifaEyes.DownTo(eyeUp, 1.63f, 1f), child = TifaEyes.DownTo(eyeUp, 1.08f, 0.8f);
        Wants("a spot on the floor 4 m off", spot4, spot4, 10f);
        Wants("a spot on the floor 10 m off", TifaEyes.DownTo(eyeUp, 0f, 10f), TifaEyes.DownTo(eyeUp, 0f, 10f), 10f);
        Wants("a spot on the floor 2 m off", spot2, spot2, 21.41f);
        Wants("a thing whose foot is 0.84 m off (at arm's length)", foot, foot, 44.03f);
        Wants("the face of someone a metre off", face, face, 10f);
        Wants("a child's face 0.8 m off", child, child, 23.59f);
        Wants("something 30 degrees above level", -30f, -30f, -7.88f);
        Wants("a low point 70 below level and a high one level with her eyes, both to be kept", 70f, 0f, 35f);
        Stays("a spot 4 m off", 10f, spot4, true);
        Stays("a spot 2 m off (it nears the bottom of the picture)", 10f, spot2, false);
        Stays("a spot 2 m off", 21.4f, spot2, true);
        Stays("a spot 4 m off, after a look at her feet (it comes back up)", 44f, spot4, false);
        Stays("a spot 4 m off (within the slack)", 15f, spot4, true);
        Stays("the face of someone a metre off", 10f, face, true);
        Stays("the face of someone a metre off, after a look at her feet", 44f, face, false);
        Stays("a thing whose foot is 0.84 m off", 30f, foot, false);
        Stays("a thing whose foot is 0.84 m off", 40f, foot, true);
        sb.AppendLine($"Her head's tilt (TifaEyes.TiltFor and TiltRests, eyes {eyeUp:F1} m up, a view {hfov:F0} by {vfov:F1} degrees, resting {restDown:F0} below level): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Quest 15 (the user: "if noise is not giving her a sense of direction from where it came from, it
    // should"): the side a noise from the headset's microphone came from, as her two microphones
    // give it: TifaClient.EarBearing, the function the headset runs.
    static void Sides(StringBuilder sb)
    {
        var rows = new List<string>();
        int fails = 0;
        void Hears(string what, float off, float wobble, float dice, float wanted)
        {
            float got = TifaClient.EarBearing(off, wobble, dice);
            bool ok = Mathf.Abs(got - wanted) <= 0.01f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: her ears say {got:F1} ({wanted:F1} wanted; + is to her left)");
        }
        Hears("a noise 30 degrees to her left", 30f, 0f, 0f, 30f);
        Hears("a noise 60 to her right", -60f, 0f, 0f, -60f);
        Hears("a noise behind her to the left, 120 off ahead (folded to the front)", 120f, 0f, 0f, 60f);
        Hears("a noise behind her to the right, 150 off ahead", -150f, 0f, 0f, -30f);
        Hears("a noise right behind her", 180f, 0f, 0f, 0f);
        Hears("a noise 85 to her left, her ears 8 degrees off that way", 85f, 8f, 1f, 87f);
        Hears("a noise 85 to her right, her ears 8 degrees off that way", -85f, 8f, -1f, -87f);
        Hears("a noise straight ahead, her ears 4 degrees off", 0f, 8f, 0.5f, 4f);
        Hears("a wobble below 0 is none", 40f, -1f, 2f, 40f);
        Hears("a noise 170 to her left, her ears 16 off that way (round the back)", 170f, 8f, 2f, -6f);
        sb.AppendLine($"Her ears' side for a noise (TifaClient.EarBearing): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Quest 15 (the q22 run's mat): a thing under her feet. Her own figure (2.03 m tall, her knees
    // letting her down 0.81 m, a full lean 35 degrees, a hand of 0.06) and a mat 0.06 m thick that she
    // stands on: measured from her soles, its top is where her feet are, and her hand gets down to it
    // upright; measured as it was from the floor map's height, 0.15 m over the mat, its top lay below
    // her feet, and only a lean of 0.9 got her hand there (the run's own numbers).
    // Her pictures (Quest 16): the part of the frame a thing covers, as pixels (TifaEyes.PictureBox, the
    // function that cuts a picture out of her camera's frame), and a picture's file name
    // (TifaEyes.PictureName, which the stand-in reader reads what the picture shows from).
    static void Pictures(StringBuilder sb)
    {
        var rows = new List<string>();
        int fails = 0;
        void Box(string what, float x0, float y0, float x1, float y1, float margin, bool kept, int x, int y, int w, int h)
        {
            bool got = TifaEyes.PictureBox(x0, y0, x1, y1, 640, 480, margin, out RectInt box);
            bool ok = got == kept && (!kept || (box.x == x && box.y == y && box.width == w && box.height == h));
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {(got ? $"a picture {box.width} by {box.height} from ({box.x}, {box.y})" : "no picture")}" +
                     $" ({(kept ? $"{w} by {h} from ({x}, {y}) wanted" : "none wanted")})");
        }
        void Name(int number, string thing, string wanted)
        {
            string got = TifaEyes.PictureName(number, thing);
            bool ok = got == wanted;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: picture {number} of \"{thing}\" is {got} ({wanted} wanted)");
        }
        Box("a thing in the middle of the frame, no margin", 0.25f, 0.25f, 0.75f, 0.75f, 0f, true, 160, 120, 320, 240);
        Box("the same with a margin of a quarter of its box", 0.25f, 0.25f, 0.75f, 0.75f, 0.25f, true, 80, 60, 480, 360);
        Box("a thing at the frame's left edge: the margin is cut at the edge", 0f, 0.375f, 0.25f, 0.625f, 0.5f, true, 0, 120, 240, 240);
        Box("a thing running off the top right: cut to the frame", 0.8f, 0.8f, 1.3f, 1.2f, 0f, true, 512, 384, 128, 96);
        Box("a thing wholly outside the frame", 1.1f, 0.2f, 1.4f, 0.5f, 0f, false, 0, 0, 0, 0);
        Box("a thing a few pixels across: too small for a picture", 0.5f, 0.5f, 0.505f, 0.51f, 0f, false, 0, 0, 0, 0);
        Name(12, "coat stand", "0012_coat-stand.png");
        Name(1, "Stove", "0001_stove.png");
        Name(345, "hot big silver box", "0345_hot-big-silver-box.png");
        Name(7, "  odd / name!! ", "0007_odd-name.png");
        Name(10000, "", "10000_thing.png");
        Name(3, TifaClient.ThingName(null), "0003_thing.png");
        sb.AppendLine($"Her pictures (TifaEyes.PictureBox in a frame 640 by 480, TifaEyes.PictureName): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    static void Feet(StringBuilder sb)
    {
        const float tall = 2.03f, knees = 0.812f, leanDeg = 35f, hand = 0.06f;
        var rows = new List<string>();
        int fails = 0;
        void Reach(string what, float gap, float low, float high, float lean, bool lands, float kneesDown, float handUp)
        {
            var got = TifaClient.ReachFor(gap, low, high, tall, lean, leanDeg, knees, hand);
            bool ok = got.contact == lands && Mathf.Abs(got.stoop - kneesDown) <= 0.005f && Mathf.Abs(got.handUp - handUp) <= 0.005f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}, leaning {lean:F2}: her hand {(got.contact ? "meets it" : "meets nothing")}, her knees down {got.stoop:F2} m, her hand {got.handUp:F2} m up " +
                     $"({(lands ? "to meet it" : "to meet nothing")}, {kneesDown:F2} and {handUp:F2} wanted)");
        }
        Reach("the mat she stands on, from her soles", 0f, -0.06f, 0f, 0f, true, 0.742f, 0f);
        Reach("a mat beside her, 0.3 m off, from her soles", 0.3f, 0f, 0.06f, 0f, true, 0.737f, 0.06f);
        Reach("the mat she stands on, as the floor map's height had it (0.15 m below her feet)", 0f, -0.21f, -0.15f, 0f, false, 0.812f, -0.07f);
        Reach("the same", 0f, -0.21f, -0.15f, 0.69f, false, 0.812f, -0.12f);
        Reach("the same", 0f, -0.21f, -0.15f, 0.9f, true, 0.808f, -0.15f);
        Reach("a 0.4 m box she stood on, as the floor map's height had it", 0f, -0.55f, -0.15f, 0.97f, true, 0.795f, -0.15f);
        sb.AppendLine($"A thing under her feet (TifaClient.ReachFor, her own figure {tall:F2} m tall): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Her own arm (Quest 13, the user's "she needs to lean in to touch things ... make her get close
    // enough to reach out"): what a reach comes to, TifaClient.ReachFor and ReachOut, the functions
    // the headset's touch and its body sense run, for a figure 1.7 m tall (her arm 0.65 m and a hand
    // of 0.06, her shoulders 1.33 m up, a full lean 35 degrees, her knees letting her down 0.45 m);
    // and her drawn arm, TifaLook.AimArm, on two bare joints: her fingertips come to the point.
    static void Hands(StringBuilder sb)
    {
        var rows = new List<string>();
        int fails = 0;
        const float H = 1.7f, Lean = 35f, Stoop = 0.45f, Hand = 0.06f;
        void Reach(string what, float gap, float low, float high, float lean, bool contact, float handOut, float stoop)
        {
            var r = TifaClient.ReachFor(gap, low, high, H, lean, Lean, Stoop, Hand);
            bool ok = r.contact == contact && Mathf.Abs(r.handOut - handOut) <= 0.01f && Mathf.Abs(r.stoop - stoop) <= 0.01f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {(r.contact ? "her hand gets there" : "her hand meets nothing")}, {r.handOut:F2} m out and {r.handUp:F2} m up, her arm {r.arm:F2} stretched, her knees down {r.stoop:F2} m ({(contact ? "gets there" : "meets nothing")}, {handOut:F2} m out, knees {stoop:F2} m wanted)");
        }
        void Out(string what, float low, float high, float lean, float wanted)
        {
            float got = TifaClient.ReachOut(low, high, H, lean, Lean, Stoop, Hand);
            bool ok = Mathf.Abs(got - wanted) <= 0.01f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {got:F2} m ({wanted:F2} wanted)");
        }
        Reach("a face from the floor to 2 m, 0.5 m off, upright", 0.5f, 0f, 2f, 0f, true, 0.5f, 0f);
        Reach("the same 0.8 m off, upright: beyond her arm", 0.8f, 0f, 2f, 0f, false, 0.71f, 0f);
        Reach("the same 0.8 m off, leaning in half way", 0.8f, 0f, 2f, 0.5f, true, 0.8f, 0f);
        Reach("the same 1.3 m off, leaning in all the way: beyond her arm and her lean", 1.3f, 0f, 2f, 1f, false, 0.99f, 0f);
        Reach("a thing 0.4 m high, 0.3 m off, upright: her knees let her down to it", 0.3f, 0f, 0.4f, 0f, true, 0.3f, 0.28f);
        Reach("the same 0.6 m off, upright: beyond her arm with her knees right down", 0.6f, 0f, 0.4f, 0f, false, 0.56f, 0.45f);
        Reach("the same 0.6 m off, leaning in all the way", 0.6f, 0f, 0.4f, 1f, true, 0.6f, 0.20f);
        Reach("a shelf from 2.2 to 2.4 m up, 0.3 m off: over her reach", 0.3f, 2.2f, 2.4f, 0f, false, 0.23f, 0f);
        Out("how far out her hand gets toward a tall face, upright", 0f, 2f, 0f, 0.71f);
        Out("the same with a full lean", 0f, 2f, 1f, 0.99f);
        Out("toward a thing 0.4 m high, upright (her knees right down)", 0f, 0.4f, 0f, 0.53f);
        Out("the same with a full lean", 0f, 0.4f, 1f, 0.87f);

        var made = new List<GameObject>();
        try
        {
            void Arm(string what, Vector3 target, bool within)
            {
                var arm = new GameObject("art check arm");
                var fore = new GameObject("art check forearm");
                made.Add(arm);
                made.Add(fore);
                arm.transform.position = new Vector3(0.2f, 1.33f, 0f);
                fore.transform.SetParent(arm.transform, false);
                fore.transform.localPosition = new Vector3(0f, -0.28f, 0f);
                const float foreLength = 0.374f;
                TifaLook.AimArm(arm.transform, fore.transform, foreLength, target, 1f);
                Vector3 tip = fore.transform.TransformPoint(new Vector3(0f, -foreLength, 0f));
                Vector3 shoulder = arm.transform.position;
                Vector3 wanted = within ? target : shoulder + (target - shoulder).normalized * (0.28f + foreLength);
                float off = Vector3.Distance(tip, wanted);
                bool elbowLow = fore.transform.position.y <= Mathf.Max(shoulder.y, tip.y) + 0.01f;
                bool ok = off <= 0.01f && elbowLow;
                if (!ok) fails++;
                rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: her fingertips {off * 100f:F1} cm from {(within ? "the point" : "where a straight arm toward it ends")}, her elbow {(elbowLow ? "below the line" : "ABOVE the line")}");
            }
            Arm("her arm to a point 0.5 m ahead of her shoulder, level with it", new Vector3(0.2f, 1.33f, 0.5f), true);
            Arm("to a point 0.4 m ahead, 0.5 m down and 0.15 m across", new Vector3(0.05f, 0.83f, 0.4f), true);
            Arm("to a point close in front of her chest", new Vector3(0.2f, 1.2f, 0.2f), true);
            Arm("to a point 2 m ahead: a straight arm toward it", new Vector3(0.2f, 1.33f, 2f), false);
            Arm("to a point straight down by her side", new Vector3(0.2f, 0.75f, 0f), true);
        }
        finally
        {
            foreach (var go in made) Object.DestroyImmediate(go);
        }
        sb.AppendLine($"Her own arm (TifaClient.ReachFor and ReachOut, TifaLook.AimArm): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Her hand's push (Quest 14: touch as a sense, with a push): what a thing weighs, how much of all
    // her arm can give it takes to make it give, what a guarded press comes to, and what the touch
    // reader makes of the force. TifaTouch's own arithmetic, the functions the headset's push runs;
    // the numbers wanted were worked out apart, from the same formulas.
    static void Pushes(StringBuilder sb)
    {
        var rows = new List<string>();
        int fails = 0;
        void Row(string what, bool ok, string got)
        {
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {got}");
        }
        bool Near(float a, float b, float within = 0.005f) => Mathf.Abs(a - b) <= within;

        // A number of its own for each thing, the same every time.
        float h0 = TifaTouch.Hash01(4, 0), h7 = TifaTouch.Hash01(4, 7);
        Row("a thing's own number is the same every time, and another thing's is another", Near(h0, 0.159355f, 1e-4f) && Near(h7, 0.123076f, 1e-4f) && TifaTouch.Hash01(4, 7) == h7,
            $"{h0:F6} and {h7:F6} (0.159355 and 0.123076 wanted)");
        Row("a name's number is the same every time", TifaTouch.NameNumber("ball") == 881791844 && TifaTouch.NameNumber("twin (lobby)") == 655189120,
            $"{TifaTouch.NameNumber("ball")} and {TifaTouch.NameNumber("twin (lobby)")} (881791844 and 655189120 wanted)");

        var made = new List<GameObject>();
        try
        {
            TifaEntity Thing(string name, string shape, float across, float up, float deep, int index, bool dock = false)
            {
                var go = new GameObject("art check " + name);
                made.Add(go);
                var e = go.AddComponent<TifaEntity>();
                e.isDock = dock;
                TifaTouch.Weigh(e, name, shape, across, up, deep, 4, index);
                return e;
            }
            var crate = Thing("crate", "box", 0.6f, 0.6f, 0.6f, 7);
            Row("a crate 0.6 m each way weighs what its bulk, its shape and its own number make it", Near(crate.mass, 9.743f, 0.01f) && !crate.rolls && !crate.rocks && !crate.fixedInPlace,
                $"{crate.mass:F2} kg (9.74 wanted), {HowItMoves(crate)}");
            var ball = Thing("ball", "round", 0.4f, 0.4f, 0.4f, 3);
            Row("a ball 0.4 m across rolls", Near(ball.mass, 1.346f, 0.01f) && ball.rolls && !ball.rocks, $"{ball.mass:F2} kg (1.35 wanted), {HowItMoves(ball)}");
            var plant = Thing("plant", "upright", 0.5f, 1.2f, 0.5f, 5);
            Row("a plant 0.5 m across and 1.2 m tall rocks", Near(plant.mass, 19.54f, 0.02f) && plant.rocks && !plant.rolls, $"{plant.mass:F2} kg (19.54 wanted), {HowItMoves(plant)}");
            var barrel = Thing("barrel", "upright", 0.6f, 0.95f, 0.6f, 9);
            Row("a barrel 0.6 m across and 0.95 m tall is too squat to rock: it slides", !barrel.rocks && !barrel.rolls && !barrel.fixedInPlace, HowItMoves(barrel));
            var boiler = Thing("boiler", "upright", 1.0f, 2.0f, 1.0f, 11);
            var washer = Thing("washing machine", "box", 0.7f, 0.9f, 0.7f, 12);
            var dock = Thing("dock", "flat", 0.8f, 0.06f, 0.8f, 13, true);
            Row("a boiler, a washing machine and her dock are fixed", boiler.fixedInPlace && washer.fixedInPlace && dock.fixedInPlace && !boiler.rocks,
                $"{HowItMoves(boiler)}, {HowItMoves(washer)}, {HowItMoves(dock)}");
            var trolley = Thing("trolley", "box", 0.9f, 0.9f, 0.6f, 14);
            Row("a trolley rolls for all it is a box", trolley.rolls && !trolley.fixedInPlace, HowItMoves(trolley));
            var again = Thing("crate", "box", 0.6f, 0.6f, 0.6f, 8);
            Row("two crates that look alike need not weigh alike", Mathf.Abs(again.mass - crate.mass) > 0.5f, $"{crate.mass:F2} kg and {again.mass:F2} kg");
            var set = new GameObject("art check a mass set by hand").AddComponent<TifaEntity>();
            made.Add(set.gameObject);
            set.mass = 3f;
            TifaTouch.Weigh(set, "box", "box", 0.4f, 0.4f, 0.4f, 4, 20);
            Row("a mass set by hand stands", Near(set.mass, 3f, 1e-4f), $"{set.mass:F2} kg");

            // How much of all her arm can give (100 N) it takes.
            float box4 = TifaTouch.Need(4f, 0.45f, false, false, false, 0.6f, 0.6f, 1.1f, 100f);
            Row("a 4 kg box takes 0.18 of what her arm has to slide", Near(box4, 0.1766f), $"{box4:F3} (0.177 wanted)");
            float ball15 = TifaTouch.Need(1.5f, 0.45f, true, false, false, 0.4f, 0.4f, 0.3f, 100f);
            Row("a 1.5 kg ball takes next to nothing", Near(ball15, 0.0044f, 0.001f), $"{ball15:F4} (0.0044 wanted)");
            float rock8 = TifaTouch.Need(8f, 0.45f, false, true, false, 0.6f, 1.2f, 1.1f, 100f);
            Row("an 8 kg thing 1.2 m tall and 0.6 m across tips at 0.25, less than the 0.35 that slides it", Near(rock8, 0.2453f), $"{rock8:F3} (0.245 wanted)");
            float lowHand = TifaTouch.Need(8f, 0.45f, false, true, false, 0.6f, 1.2f, 0.3f, 100f);
            Row("the same with her hand low on it (0.3 m up) slides before it tips", Near(lowHand, 0.3532f), $"{lowHand:F3} (0.353 wanted)");
            float never = TifaTouch.Need(80f, 0.45f, false, false, true, 0.7f, 0.9f, 1.0f, 100f);
            Row("a fixed thing never gives", float.IsInfinity(never), float.IsInfinity(never) ? "never" : never.ToString("F3"));

            // The guarded press.
            var g = TifaTouch.Guarded(0.1766f, 0.3f, 1f, 0.05f, false, false, false);
            Row("a gentle press (0.3) on the 4 kg box: it gives, and stays where it went", g.gives && Near(g.force, 0.1766f) && Near(g.gave, 0.05f) && g.back == 0f && !g.wentOn, Felt(g));
            g = TifaTouch.Guarded(0.6f, 0.3f, 1f, 0.05f, false, false, false);
            Row("the same press on a thing that takes 0.6: it stays, and she felt all 0.3", !g.gives && Near(g.force, 0.3f) && g.gave == 0f, Felt(g));
            g = TifaTouch.Guarded(0.6f, 0.7f, 1f, 0.05f, false, false, false);
            Row("a firm press (0.7) on it: it gives", g.gives && Near(g.force, 0.6f) && Near(g.gave, 0.05f), Felt(g));
            g = TifaTouch.Guarded(0.0044f, 0.3f, 1f, 0.05f, true, false, false);
            Row("a ball: it goes on from her hand", g.gives && g.wentOn && g.back == 0f, Felt(g));
            g = TifaTouch.Guarded(0.2453f, 0.3f, 1f, 0.05f, false, true, false);
            Row("a thing that rocks: it tips and comes back", g.gives && !g.wentOn && Near(g.back, 0.05f), Felt(g));
            g = TifaTouch.Guarded(0.1766f, 0.7f, 1f, 0.05f, false, false, true);
            Row("the 4 kg box with a wall behind it: nowhere to slide to, it stays", !g.gives && Near(g.force, 0.7f), Felt(g));
            g = TifaTouch.Guarded(0.1766f, 0.3f, 0.5f, 0.05f, false, false, false);
            Row("a worn arm that gives half of what is asked: 0.15 arrives, short of the 0.18 it takes", !g.gives && Near(g.force, 0.15f), Felt(g));

            // The touch reader.
            float read = TifaTouch.Read(0.2f, true, 0.1f, 0f, 0f, out float sure);
            Row("the reader, a sensor that reads 0.1 too high: 0.2 is read as 0.3, sure 0.9 of a thing that gave", Near(read, 0.3f) && Near(sure, 0.9f), $"{read:F2}, sure {sure:F2}");
            read = TifaTouch.Read(0.3f, false, 0f, 0f, 0f, out sure);
            Row("of a thing that did not give it is only \"at least this\": sure 0.6", Near(read, 0.3f) && Near(sure, 0.6f), $"{read:F2}, sure {sure:F2}");
            read = TifaTouch.Read(0.2f, true, 0f, 0.2f, 1f, out sure);
            Row("a wobble of a fifth, the dice at one deviation: 0.24, and less sure (0.6)", Near(read, 0.24f) && Near(sure, 0.6f), $"{read:F2}, sure {sure:F2}");
            read = TifaTouch.Read(0.9f, true, 0.3f, 0f, 0f, out sure);
            Row("a reading is never over all her arm can give", Near(read, 1f), $"{read:F2}");
            var dice = new System.Random(7411);
            float sum = 0f, sq = 0f;
            for (int k = 0; k < 2000; k++)
            {
                float bell = TifaTouch.Bell(dice);
                sum += bell;
                sq += bell * bell;
            }
            float mean = sum / 2000f, dev = Mathf.Sqrt(sq / 2000f - mean * mean);
            Row("the reader's dice fall on a bell curve about 0, one deviation wide", Mathf.Abs(mean) < 0.1f && Mathf.Abs(dev - 1f) < 0.1f, $"mean {mean:F3}, deviation {dev:F3} over 2000");
        }
        finally
        {
            foreach (var go in made) Object.DestroyImmediate(go);
        }
        sb.AppendLine($"Her hand's push (TifaTouch.Weigh, Need, Guarded and Read): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    static string HowItMoves(TifaEntity e) => e.fixedInPlace ? "fixed" : e.rolls ? "rolls" : e.rocks ? "rocks" : "slides";
    static string Felt(TifaTouch.Press p) =>
        $"{(p.gives ? (p.wentOn ? "it goes on" : p.back > 0f ? "it tips and comes back" : "it gives") : "it stays")}, she felt {p.force:F3}, it gave {p.gave:F2} m";

    // Her hand's reach (Quest 12, the q18 run: "her hand does not reach the big things"): how far a
    // spot on the floor is from a thing's nearest face, TifaClient.GapTo, the function the headset's
    // touch runs. Her reach is her radius and 0.8 m (1.3 m in the scene).
    static void Reaches(StringBuilder sb)
    {
        var rows = new List<string>();
        int fails = 0;
        var made = new List<GameObject>();
        TifaEntity Thing(PrimitiveType prim, Vector3 at, Vector3 scale, float turn)
        {
            var go = GameObject.CreatePrimitive(prim);
            go.name = "art check " + prim;
            go.transform.position = at;
            go.transform.localScale = scale;
            go.transform.rotation = Quaternion.Euler(0f, turn, 0f);
            made.Add(go);
            return go.AddComponent<TifaEntity>();
        }
        void Check(string what, TifaEntity e, Vector2 from, float wanted)
        {
            float got = TifaClient.GapTo(e, from);
            bool ok = Mathf.Abs(got - wanted) <= 0.02f;
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {got:F2} m ({wanted:F2} wanted)");
        }
        try
        {
            var cube = Thing(PrimitiveType.Cube, new Vector3(0f, 0.8f, 0f), new Vector3(1.6f, 1.6f, 1.6f), 0f);
            var ball = Thing(PrimitiveType.Sphere, new Vector3(5f, 0.2f, 0f), new Vector3(0.4f, 0.4f, 0.4f), 0f);
            var post = Thing(PrimitiveType.Cylinder, new Vector3(10f, 0.75f, 0f), new Vector3(0.5f, 0.75f, 0.5f), 0f);
            var turned = Thing(PrimitiveType.Cube, new Vector3(15f, 0.5f, 0f), new Vector3(1f, 1f, 1f), 45f);
            var bare = new GameObject("art check bare");
            bare.transform.position = new Vector3(20f, 0f, 0f);
            made.Add(bare);
            var none = bare.AddComponent<TifaEntity>();
            Physics.SyncTransforms();
            Check("a 1.6 m cube from 1.4 m off its middle, straight at a face (the middle is out of a 1.3 m reach, the face is not)", cube, new Vector2(1.4f, 0f), 0.6f);
            Check("the same cube from beyond a corner, 1.5 m off each way", cube, new Vector2(1.5f, 1.5f), 0.99f);
            Check("the same cube from a spot inside it", cube, new Vector2(0.2f, 0.1f), 0f);
            Check("a ball 0.4 m across from 1 m off its middle", ball, new Vector2(6f, 0f), 0.8f);
            Check("an upright 0.5 m across from 1 m off its middle", post, new Vector2(10f, 1f), 0.75f);
            Check("a 1 m cube turned 45 degrees, from 1.2 m off its middle toward a corner", turned, new Vector2(16.2f, 0f), 0.49f);
            Check("a thing with no collider, by its middle as before", none, new Vector2(21f, 0f), 1f);
        }
        finally
        {
            foreach (var go in made) Object.DestroyImmediate(go);
        }
        sb.AppendLine($"Her hand's reach (TifaClient.GapTo, a spot on the floor to a thing's nearest face): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Quest 11 (the user, 11 November: "focus should be movable on the screen ... so her head quits
    // bouncing around"): when the head rests and when it turns, TifaEyes.HeadRests, the function the
    // headset runs, for her eyes' view (90 degrees across, a 4:3 picture: 73.7 up and down) and the
    // scene's setting (0.7 of the half view: 31.5 degrees across, 25.8 up and down).
    static void Rests(StringBuilder sb)
    {
        const float hfov = 90f, rest = 0.7f;
        float vfov = TifaEyes.VerticalFovOf(hfov, 640f / 480f);
        var rows = new List<string>();
        int fails = 0;
        Vector3 Way(float acrossDeg, float upDeg) => Quaternion.Euler(-upDeg, acrossDeg, 0f) * Vector3.forward;
        void Check(string what, Vector3 local, float share, bool wanted)
        {
            bool rests = TifaEyes.HeadRests(local, hfov, vfov, share);
            if (rests != wanted) fails++;
            rows.Add($"  {(rests == wanted ? "ok" : "FAILS")}: {what}: the head {(rests ? "rests, the focus moves" : "turns")} ({(wanted ? "rest" : "a turn")} wanted)");
        }
        Check("a look straight ahead", Way(0f, 0f), rest, true);
        Check("a thing 20 degrees to the right", Way(20f, 0f), rest, true);
        Check("a thing 30 degrees to the left", Way(-30f, 0f), rest, true);
        Check("a thing 35 degrees to the right (in view, outside the middle)", Way(35f, 0f), rest, false);
        Check("a thing 60 degrees to the left (out of view)", Way(-60f, 0f), rest, false);
        Check("a thing on the floor 20 degrees down", Way(0f, -20f), rest, true);
        Check("a thing at her feet 32 degrees down (in view, outside the middle)", Way(0f, -32f), rest, false);
        Check("a thing 25 degrees right and 20 down", Way(25f, -20f), rest, true);
        Check("a thing behind her", Way(180f, 0f), rest, false);
        Check("any look with headRest 0 (the head turns to every look, as before)", Way(5f, 0f), 0f, false);
        sb.AppendLine($"Her head's rest (TifaEyes.HeadRests, a view {hfov:F0} by {vfov:F1} degrees, the head resting within {rest:F1} of the half view): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    // Quest 10, after the q16b run (she moonwalked: her drawing kept one way while she walked every
    // way): her drawn body's turn, TifaLook.TurnBody, the function the headset runs, frame by frame
    // at 72 frames a second. Yaw in degrees: 0 is +z, 90 is +x.
    static void Turns(StringBuilder sb)
    {
        const float dt = 1f / 72f;
        var rows = new List<string>();
        int fails = 0;
        float cap = TifaLook.MaxBodyTurn * dt + 1e-3f;
        Vector3 Dir(float deg, float speed) => Quaternion.Euler(0f, deg, 0f) * Vector3.forward * speed;
        float Off(float a, float b) => Mathf.Abs(Mathf.DeltaAngle(a, b));
        void Check(string what, bool ok, string detail)
        {
            if (!ok) fails++;
            rows.Add($"  {(ok ? "ok" : "FAILS")}: {what}: {detail}");
        }
        // Runs the turn for some seconds with the same inputs; the yaw at the end, the largest turn
        // in one frame, and when it first came within 30 degrees of a goal (-1: never).
        float Sim(float from, Vector3 velocity, float eye, bool reach, float seconds, ref bool turning, float goal, out float maxStep, out float within30)
        {
            maxStep = 0f;
            within30 = -1f;
            float at = from;
            int frames = Mathf.RoundToInt(seconds / dt);
            for (int i = 0; i < frames; i++)
            {
                float next = TifaLook.TurnBody(at, velocity, eye, reach, ref turning, dt);
                maxStep = Mathf.Max(maxStep, Off(at, next));
                at = next;
                if (within30 < 0f && Off(at, goal) <= 30f) within30 = (i + 1) * dt;
            }
            return at;
        }
        bool look = false;
        float y = Sim(0f, Dir(90f, 1.5f), 0f, false, 1f, ref look, 90f, out float most, out float w30);
        Check("walking east (1.5 m/s) from facing north", Off(y, 90f) < 2f && w30 > 0f && w30 < 0.35f && most <= cap,
            $"after 1 s she faces {y:F1} (90 wanted), within 30 degrees after {w30:F2} s, at most {most / dt:F0} degrees a second");
        look = false;
        y = Sim(90f, Dir(270f, 1.5f), 90f, false, 1.5f, ref look, 270f, out most, out w30);
        Check("turning round to walk back the way she came", Off(y, 270f) < 2f && most <= cap,
            $"after 1.5 s she faces {y:F1} (270 wanted), at most {most / dt:F0} degrees a second");
        look = false;
        y = Sim(0f, Dir(0f, 1.5f), 150f, false, 2f, ref look, 0f, out most, out w30);
        Check("walking north while her eyes look back over her shoulder", Off(y, 0f) < 1f,
            $"she faces {y:F1} (0 wanted: the walk, not the eyes)");
        look = false;
        y = Sim(0f, Dir(90f, 0.1f), 0f, false, 3f, ref look, 0f, out most, out w30);
        Check("a drift of 0.1 m/s (her agent settling, someone's nudge)", Off(y, 0f) < 0.01f,
            $"she faces {y:F2} (0 wanted: a drift is not a walk)");
        look = false;
        y = Sim(0f, Vector3.zero, 40f, false, 3f, ref look, 0f, out most, out w30);
        Check("standing, her eyes 40 degrees aside", Off(y, 0f) < 0.01f, $"she faces {y:F2} (0 wanted: the head turns, not the body)");
        look = false;
        y = Sim(0f, Vector3.zero, 100f, false, 3f, ref look, 100f, out most, out w30);
        Check("standing, her eyes 100 degrees aside", Off(y, 100f) < 8f && most <= cap, $"after 3 s she faces {y:F1} (within 8 of 100 wanted)");
        look = false;
        y = Sim(0f, Vector3.zero, 30f, true, 1f, ref look, 30f, out most, out w30);
        Check("reaching for a thing 30 degrees aside", Off(y, 30f) < 3f, $"after 1 s she faces {y:F1} (30 wanted: she faces what she touches)");
        // A winding walk, as the headset's log measures it: a new way every 3 s, up to 120 degrees off
        // the last, a minute of it; the share of walking time her body faced where she went (at worst,
        // 0.25 s of each 3 s turning: 92%).
        var rnd = new System.Random(1);
        float yaw = 0f, way = 0f, faced = 0f, seen = 0f;
        look = false;
        for (int leg = 0; leg < 20; leg++)
        {
            way = Mathf.Repeat(way + (float)(rnd.NextDouble() * 240.0 - 120.0), 360f);
            for (int i = 0; i < Mathf.RoundToInt(3f / dt); i++)
            {
                yaw = TifaLook.TurnBody(yaw, Dir(way, 1.5f), way + 60f, false, ref look, dt);
                seen += dt;
                if (Off(yaw, way) <= 30f) faced += dt;
            }
        }
        Check("a winding walk (a new way every 3 s, up to 120 degrees off, 60 s)", faced / seen >= 0.9f, $"her body faced where she walked {100f * faced / seen:F0}% of the time (90% or more wanted)");
        sb.AppendLine($"Her body's turn (TifaLook.TurnBody, frame by frame at 72 a second): {rows.Count - fails} of {rows.Count} cases as they should be.");
        foreach (var r in rows) sb.AppendLine(r);
    }

    static void People(StringBuilder sb)
    {
        sb.AppendLine("People, dressed as the building dresses them (feet at 0):");
        foreach (var (name, child, sex, role) in new[] { ("Pat", false, "female", "authority"), ("Max", false, "male", ""), ("Kim", false, "female", ""), ("Ivy", true, "female", "") })
        {
            float tall = child ? 1.2f : 1.75f, wide = child ? 0.45f : 0.6f;
            var go = EditorUtility.CreateGameObjectWithHideFlags("Tifa art check " + name, HideFlags.HideAndDontSave);
            try
            {
                go.transform.localScale = new Vector3(wide, tall * 0.5f, wide);
                go.transform.position = new Vector3(0f, tall * 0.5f, 0f);
                TifaArt.DressPerson(go, name, child, tall, sex, "blue", role);
                float low = float.MaxValue, top = float.MinValue;
                foreach (var r in go.GetComponentsInChildren<Renderer>(true))
                {
                    if (!r.enabled) continue;
                    low = Mathf.Min(low, r.bounds.min.y);
                    top = Mathf.Max(top, r.bounds.max.y);
                }
                sb.AppendLine($"  {name} ({(child ? "child" : "grown-up")}, {tall:F2} m): lowest {low * 100f:F1} cm, top {top:F2} m{(low < -Tolerance ? "  SINKS" : "")}");
            }
            catch (System.Exception e) { sb.AppendLine($"  {name}: {e.Message}"); }
            finally { Object.DestroyImmediate(go); }
        }
    }

    static void Write(string text, string file = ResultFile)
    {
        File.WriteAllText(Path.Combine(Root, file), text);
        Debug.Log("Tifa art check: written to " + file + "\n" + text);
    }

    // ------------------------------------------------------------ the running scene

    /// <summary>
    /// In Play mode, with the building made: every thing, person, Tifa and the dock as built, each
    /// one's collider bottom and look's lowest point against the floor under it (a ray down past its
    /// own collider), worst first; and a picture of each of the worst (art-shots/ in the project folder).
    /// </summary>
    [MenuItem("Tifa/Check the art in the running scene")]
    public static void RunInScene()
    {
        var sb = new StringBuilder();
        sb.AppendLine("Tifa art check in the running scene, " + System.DateTime.Now.ToString("u"));
        sb.AppendLine("Each: its collider's bottom and its look's lowest point against the floor under it (cm, below the floor negative), where it is.");
        var rows = new List<(float worst, Transform t, string line)>();
        Physics.SyncTransforms();
        foreach (var e in Object.FindObjectsByType<TifaEntity>(FindObjectsSortMode.None))
            rows.Add(Measure(e.transform, e.isPerson ? "person" : "thing"));
        var her = Object.FindFirstObjectByType<TifaClient>();
        if (her != null) rows.Add(Measure(her.transform, "Tifa"));
        var building = Object.FindFirstObjectByType<TifaBuilding>();
        if (building != null && building.dock != null) rows.Add(Measure(building.dock, "dock"));
        rows.Sort((x, y) => x.worst.CompareTo(y.worst));
        int sunk = 0, noFloor = 0;
        foreach (var r in rows) { if (r.worst < -0.01f) sunk++; if (r.worst <= -900f) noFloor++; }
        sb.AppendLine($"{rows.Count} checked: {sunk} with a look or collider more than 1 cm below the floor under it ({noFloor} with no floor found under them).");
        foreach (var r in rows) sb.AppendLine("  " + r.line);
        string shots = Path.Combine(Root, "art-shots");
        Directory.CreateDirectory(shots);
        int n = 0;
        foreach (var r in rows)
        {
            if (n >= 8 || r.worst > -0.01f) break;
            Shoot(r.t, Path.Combine(shots, $"{n:D2} {Safe(r.t.name)}.png"));
            n++;
        }
        if (n == 0 && rows.Count > 0)
            for (int i = 0; i < rows.Count && n < 6; i += Mathf.Max(1, rows.Count / 6)) { Shoot(rows[i].t, Path.Combine(shots, $"sample {n:D2} {Safe(rows[i].t.name)}.png")); n++; }
        sb.AppendLine($"{n} pictures in art-shots/.");
        Write(sb.ToString(), SceneResultFile);
    }

    /// <summary>
    /// For Unity in batch mode (the editor closed, or the PC locked so the open editor never
    /// refreshes): opens the building scene, makes the building in edit mode with TifaBuilding's
    /// own Awake (her memory on the PC left alone), checks it as in Play mode, and leaves without
    /// saving: Unity.exe -batchmode -quit -projectPath ... -executeMethod TifaArtCheck.SceneInBatch
    /// </summary>
    public static void SceneInBatch()
    {
        EditorSceneManager.OpenScene("Assets/Scenes/TifaBuilding.unity", OpenSceneMode.Single);
        var b = Object.FindFirstObjectByType<TifaBuilding>();
        if (b == null) { Write("No TifaBuilding in Assets/Scenes/TifaBuilding.unity\n", SceneResultFile); return; }
        b.freshMemoryOnce = false;
        var awake = typeof(TifaBuilding).GetMethod("Awake", BindingFlags.NonPublic | BindingFlags.Instance);
        try { awake.Invoke(b, null); }
        catch (System.Exception e) { Debug.LogWarning("Tifa art check: the building's Awake in edit mode: " + (e.InnerException ?? e)); }
        RunInScene();
        // Pictures asked for by name (-tifaShoot "plant,twin"), and the view from where you start.
        string shots = Path.Combine(Root, "art-shots");
        var args = System.Environment.GetCommandLineArgs();
        for (int i = 0; i + 1 < args.Length; i++)
            if (args[i] == "-tifaShoot")
                foreach (var want in args[i + 1].Split(','))
                {
                    var e = System.Array.Find(Object.FindObjectsByType<TifaEntity>(FindObjectsSortMode.None), x => x.name.StartsWith(want.Trim()));
                    if (e != null) Shoot(e.transform, Path.Combine(shots, "shot " + Safe(e.name) + ".png"));
                }
        if (b.player != null && b.dock != null)
            ShootFrom(b.player.position + Vector3.up * 1.6f, b.dock.position + Vector3.up * 0.8f, Path.Combine(shots, "view from your start.png"));
    }

    /// <summary>
    /// Quest 15, for Unity in batch mode before a build: her floor map checked against the building.
    /// Opens the building scene, makes the building in edit mode with TifaBuilding's own Awake, once
    /// with the things as bumps (as before Quest 15) and once as obstacles, and writes what
    /// TifaBuilding.FloorMapReport says of each to floor-map.txt in the project folder; nothing is saved.
    /// Unity.exe -batchmode -quit -projectPath ... -executeMethod TifaArtCheck.FloorMapInBatch
    /// </summary>
    public static void FloorMapInBatch()
    {
        var sb = new StringBuilder();
        sb.AppendLine("Tifa's floor map checked against the building, " + System.DateTime.Now.ToString("u") + ", Unity " + Application.unityVersion);
        foreach (var mode in new[] { TifaBuilding.ThingsInFloorMap.Bumps, TifaBuilding.ThingsInFloorMap.Obstacles })
        {
            EditorSceneManager.OpenScene("Assets/Scenes/TifaBuilding.unity", OpenSceneMode.Single);
            var b = Object.FindFirstObjectByType<TifaBuilding>();
            if (b == null) { Write("No TifaBuilding in Assets/Scenes/TifaBuilding.unity\n", "floor-map.txt"); return; }
            b.freshMemoryOnce = false;
            b.thingsInFloorMap = mode;
            var awake = typeof(TifaBuilding).GetMethod("Awake", BindingFlags.NonPublic | BindingFlags.Instance);
            try { awake.Invoke(b, null); }
            catch (System.Exception e) { Debug.LogWarning("Tifa floor map check: the building's Awake in edit mode: " + (e.InnerException ?? e)); }
            Physics.SyncTransforms();
            sb.AppendLine(b.FloorMapReport());
            sb.AppendLine("  (" + b.status + ")");
        }
        Write(sb.ToString(), "floor-map.txt");
    }

    static string Safe(string s)
    {
        foreach (char c in Path.GetInvalidFileNameChars()) s = s.Replace(c, '_');
        return s;
    }

    static (float, Transform, string) Measure(Transform t, string kind)
    {
        var col = t.GetComponent<Collider>();
        Bounds cb = col != null ? col.bounds : new Bounds(t.position, Vector3.zero);
        float lookLow = float.MaxValue;
        var look = t.Find("look");
        foreach (var r in (look != null ? look : t).GetComponentsInChildren<Renderer>(false))
            if (r.enabled && (look != null || r.transform == t)) lookLow = Mathf.Min(lookLow, r.bounds.min.y);
        // The floor: the first thing straight down from just above its bottom that is the building's
        // own structure (not itself, not another thing, person or Tifa).
        float floor = float.NaN;
        var hits = Physics.RaycastAll(new Vector3(cb.center.x, cb.min.y + 0.3f, cb.center.z), Vector3.down, 3f, ~0, QueryTriggerInteraction.Ignore);
        System.Array.Sort(hits, (a, b) => a.distance.CompareTo(b.distance));
        foreach (var h in hits)
        {
            if (h.collider == col || h.collider.GetComponentInParent<TifaEntity>() != null || h.collider.GetComponentInParent<TifaClient>() != null || h.collider is CharacterController) continue;
            floor = h.point.y;
            break;
        }
        string where = $"at ({t.position.x:F1}, {t.position.y:F2}, {t.position.z:F1})";
        if (float.IsNaN(floor)) return (-999f, t, $"{t.name} [{kind}] {where}: no floor under it within 3 m (collider bottom {cb.min.y:F2})");
        float colOff = cb.min.y - floor, lookOff = lookLow < float.MaxValue ? lookLow - floor : 0f;
        float worst = Mathf.Min(colOff, lookOff);
        return (worst, t, $"{t.name} [{kind}] {where}: floor {floor:F2}, collider bottom {colOff * 100f:F1}, look's lowest {lookOff * 100f:F1}{(worst < -0.01f ? "  BELOW" : "")}");
    }

    static void Shoot(Transform t, string file)
    {
        var c = t.GetComponent<Collider>();
        Vector3 at = c != null ? c.bounds.center : t.position;
        float size = c != null ? Mathf.Max(0.6f, c.bounds.size.magnitude) : 1f;
        // From the side and a little above, as a visitor standing near it would see it.
        ShootFrom(at + new Vector3(0.7f, 0.55f, -0.7f).normalized * (size * 1.6f + 0.6f), at, file);
    }

    static void ShootFrom(Vector3 from, Vector3 at, string file)
    {
        var go = new GameObject("Tifa art check camera");
        go.hideFlags = HideFlags.HideAndDontSave;
        var rt = new RenderTexture(640, 400, 24);
        try
        {
            var cam = go.AddComponent<Camera>();
            cam.targetTexture = rt;
            cam.fieldOfView = 60f;
            cam.nearClipPlane = 0.05f;
            cam.cullingMask = ~0;
            go.transform.position = from;
            go.transform.LookAt(at);
            cam.Render();
            var prev = RenderTexture.active;
            RenderTexture.active = rt;
            var tex = new Texture2D(640, 400, TextureFormat.RGB24, false);
            tex.ReadPixels(new Rect(0, 0, 640, 400), 0, 0);
            tex.Apply();
            RenderTexture.active = prev;
            File.WriteAllBytes(file, tex.EncodeToPNG());
            Object.DestroyImmediate(tex);
        }
        catch (System.Exception e) { Debug.LogWarning("Tifa art check: no picture " + file + ": " + e.Message); }
        finally
        {
            Object.DestroyImmediate(go);
            rt.Release();
            Object.DestroyImmediate(rt);
        }
    }
}
