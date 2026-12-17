// Tifa on the Quest 10: what every thing, person and Tifa herself look like,
// built in code in the style of the user's MegaVRMan game (flat-faced low-poly
// shapes, four flat tones, inked edges: TifaShapes and TifaToon.shader).
//
// What her eyes go by is not changed: each thing keeps the collider its
// primitive was made with (her eyes' depth rays hit it, the NavMesh is built
// from it), and its look is a child that fills about the same room, painted
// mostly in the thing's own colour, so the colour her eyes read is still the
// thing's. The primitive's own renderer is switched off; the look's scale
// undoes the primitive's, so every model is made in metres round the
// collider's centre (y from -h/2 at the floor to h/2, its front along +z).
//
// People: a jointed body (TifaLook walks it); Tifa: her own original look
// (short copper hair, a teal work jacket, a light at her chest that shows her
// battery), on a layer her own eye camera leaves out.
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;

public static class TifaArt
{
    /// <summary>Her own look's layer (TransparentFX, used by nothing else here): her eye camera leaves it out.</summary>
    public const int SelfLayer = 1;
    public static readonly int EyeViewId = Shader.PropertyToID("_TifaEyeView");
    public static readonly int TintId = Shader.PropertyToID("_Tint");
    static readonly int BaseColorId = Shader.PropertyToID("_BaseColor");

    public struct Part { public Mesh mesh; public Vector3 at; public string motion; }

    static Material toon;
    static bool toonTried;
    static readonly Dictionary<string, Material> solids = new Dictionary<string, Material>();
    static readonly Dictionary<string, Part[]> made = new Dictionary<string, Part[]>();
    public static int ThingsDressed, PeopleDressed;

    public static Material Toon
    {
        get
        {
            if (toon == null && !toonTried)
            {
                toonTried = true;
                var sh = Shader.Find("Tifa/Toon");
                if (sh == null) Debug.LogWarning("Tifa art: the shader Tifa/Toon is not in the build (Resources/TifaShaders): things keep their plain look.");
                else toon = new Material(sh) { name = "Tifa toon", enableInstancing = true };
            }
            return toon;
        }
    }

    /// <summary>A plain material of one colour in the same four tones (the building's walls and floors), or null.</summary>
    public static Material Solid(Color c)
    {
        string key = ColorUtility.ToHtmlStringRGB(c);
        if (solids.TryGetValue(key, out var m)) return m;
        var sh = Shader.Find("Tifa/ToonSolid");
        if (sh == null) return null;
        m = new Material(sh) { name = "Tifa solid " + key, enableInstancing = true };
        m.SetColor(BaseColorId, c);
        solids[key] = m;
        return m;
    }

    /// <summary>The building tells the floors' shader where its stories are (for the baseboards).</summary>
    public static void SetStories(float ground, float story)
    {
        Shader.SetGlobalFloat("_TifaGround", ground);
        Shader.SetGlobalFloat("_TifaStory", story);
        Shader.SetGlobalFloat(EyeViewId, 0f);
    }

    static readonly Dictionary<string, Color> Palette = new Dictionary<string, Color>
    {
        { "red", new Color(0.86f, 0.13f, 0.12f) }, { "orange", new Color(1f, 0.55f, 0.08f) },
        { "yellow", new Color(0.98f, 0.86f, 0.12f) }, { "green", new Color(0.16f, 0.68f, 0.22f) },
        { "blue", new Color(0.14f, 0.32f, 0.9f) }, { "purple", new Color(0.52f, 0.2f, 0.82f) },
        { "pink", new Color(1f, 0.6f, 0.72f) }, { "brown", new Color(0.45f, 0.26f, 0.1f) },
        { "white", new Color(0.95f, 0.95f, 0.95f) }, { "silver", new Color(0.7f, 0.71f, 0.73f) },
        { "grey", new Color(0.36f, 0.36f, 0.37f) }, { "black", new Color(0.08f, 0.08f, 0.09f) },
    };
    public static Color Colour(string word) => word != null && Palette.TryGetValue(word, out var c) ? c : new Color(0.6f, 0.6f, 0.6f);

    static Color Dk(Color c, float k = 0.75f) => new Color(c.r * k, c.g * k, c.b * k);
    static Color Lt(Color c, float k = 0.3f) => Color.Lerp(c, Color.white, k);
    static readonly Color Steel = new Color(0.66f, 0.67f, 0.7f), Iron = new Color(0.3f, 0.31f, 0.34f), Coal = new Color(0.1f, 0.1f, 0.12f);
    static readonly Color Glass = new Color(0.12f, 0.15f, 0.2f), Paper = new Color(0.94f, 0.92f, 0.86f), Wood = new Color(0.5f, 0.31f, 0.14f);
    static readonly Color Ember = new Color(1f, 0.42f, 0.1f), Leaf = new Color(0.16f, 0.6f, 0.2f), Soil = new Color(0.3f, 0.2f, 0.12f);

    // --------------------------------------------------------------- things

    /// <summary>Dresses a thing the building made (its primitive keeps its collider); false if the art is not in the build.</summary>
    public static bool Dress(GameObject thing, string name, string shape, string colour, float w, float h, float d)
    {
        var mat = Toon;
        if (mat == null) return false;
        var parts = Model(name, shape, colour, w, h, d);
        if (parts == null || parts.Length == 0) return false;
        var r = thing.GetComponent<Renderer>();
        if (r != null) r.enabled = false;
        var look = LookRoot(thing.transform, 0);
        TifaThingMotion motion = null;
        foreach (var p in parts)
        {
            if (p.mesh == null) continue;
            var go = PartObject(look, p.motion == "" ? "part" : p.motion, p.mesh, mat, 0);
            go.transform.localPosition = p.at;
            if (p.motion != "")
            {
                if (motion == null) motion = thing.AddComponent<TifaThingMotion>();
                motion.Add(go.transform, p.motion);
            }
        }
        if (shape == "round" && name != "pigeon")
        {
            if (motion == null) motion = thing.AddComponent<TifaThingMotion>();
            motion.RollWith(look, w * 0.5f);
        }
        ThingsDressed++;
        return true;
    }

    /// <summary>
    /// A thing's model as Dress puts it on: built once a kind and size, in metres round the
    /// collider's centre, standing on the collider's bottom (TifaArtCheck checks the same models).
    /// </summary>
    public static Part[] Model(string name, string shape, string colour, float w, float h, float d)
    {
        string key = name + "|" + shape + "|" + colour + "|" + w.ToString("F2") + "|" + h.ToString("F2") + "|" + d.ToString("F2");
        if (!made.TryGetValue(key, out var parts))
        {
            parts = StandOnFloor(Build(name, shape, Colour(colour), w, h, d), h);
            made[key] = parts;
        }
        return parts;
    }

    /// <summary>
    /// Every model stands on its floor (Quest 10, after the q15 run): its lowest point goes to -h/2,
    /// the collider's bottom, whatever its own shape reaches (a cushion's soft underside, a pot's
    /// round belly, a radio's feet), so no thing sinks into the floor or stands off it.
    /// </summary>
    static Part[] StandOnFloor(Part[] parts, float h)
    {
        if (parts == null) return null;
        float low = float.MaxValue;
        foreach (var p in parts) if (p.mesh != null) low = Mathf.Min(low, p.mesh.bounds.min.y + p.at.y);
        if (low == float.MaxValue) return parts;
        float shift = -h * 0.5f - low;
        if (Mathf.Abs(shift) > 0.001f) for (int i = 0; i < parts.Length; i++) parts[i].at.y += shift;
        return parts;
    }

    /// <summary>
    /// For the log at start (Quest 10): how far each thing's look stands off the floor under it, the
    /// floor found by a ray down past the thing itself, as her eyes' rays find floors.
    /// </summary>
    public static string FloorReport(List<Transform> things)
    {
        Physics.SyncTransforms();
        int n = 0, on = 0, noFloor = 0;
        float worst = 0f;
        string worstName = "";
        var hits = new RaycastHit[8];
        foreach (var t in things)
        {
            if (t == null) continue;
            var look = t.Find("look");
            var col = t.GetComponent<Collider>();
            if (look == null || col == null) continue;
            float low = float.MaxValue;
            foreach (var r in look.GetComponentsInChildren<Renderer>()) low = Mathf.Min(low, r.bounds.min.y);
            if (low == float.MaxValue) continue;
            n++;
            float floor = FloorUnder(col.bounds.center, col.bounds.min.y + 0.3f, 1f, col, hits);
            if (float.IsNaN(floor)) { noFloor++; continue; }
            float off = low - floor;
            if (Mathf.Abs(off) <= 0.01f) on++;
            if (Mathf.Abs(off) > Mathf.Abs(worst)) { worst = off; worstName = t.name; }
        }
        return $"Tifa art: {on} of {n} things stand on the floor under them (within 1 cm){(noFloor > 0 ? $", {noFloor} with no floor found under them" : "")}; the furthest off: {(worstName == "" ? "none" : $"{worstName} {worst * 100f:F1} cm")}";
    }

    /// <summary>For the log a few seconds in (Quest 10): how far each body's lowest point is from the floor under it.</summary>
    public static string FeetReport()
    {
        int n = 0, on = 0;
        float worst = 0f;
        string worstName = "";
        foreach (var l in Object.FindObjectsByType<TifaLook>(FindObjectsSortMode.None))
        {
            float off = l.FeetOff();
            if (float.IsNaN(off)) continue;
            n++;
            if (Mathf.Abs(off) <= 0.02f) on++;
            if (Mathf.Abs(off) > Mathf.Abs(worst)) { worst = off; worstName = l.name; }
        }
        return $"Tifa art: {on} of {n} bodies (the people and Tifa) have their feet on the floor under them (within 2 cm); the furthest off: {(worstName == "" ? "none" : $"{worstName} {worst * 100f:F1} cm")}";
    }

    /// <summary>
    /// The floor under a point: the nearest hit straight down from height y that is the building
    /// itself (not a thing, a person, Tifa or you), or NaN if there is none within reach. With
    /// standOnLow, for a body's feet: a thing low enough to step on counts as floor too (the dock,
    /// a mat, a rug, a cushion; the NavMesh runs over the mats and under the dock).
    /// </summary>
    public static float FloorUnder(Vector3 at, float y, float reach, Collider self, RaycastHit[] hits, bool standOnLow = false)
    {
        int k = Physics.RaycastNonAlloc(new Vector3(at.x, y, at.z), Vector3.down, hits, reach, ~0, QueryTriggerInteraction.Ignore);
        float floor = float.NaN, best = float.MaxValue;
        for (int i = 0; i < k; i++)
        {
            var c = hits[i].collider;
            if (c == null || c == self || c is CharacterController) continue;
            if (c.GetComponentInParent<TifaClient>() != null) continue;
            var e = c.GetComponentInParent<TifaEntity>();
            if (e != null && (!standOnLow || e.isPerson || c.bounds.size.y > 0.25f)) continue;
            if (hits[i].distance < best) { best = hits[i].distance; floor = hits[i].point.y; }
        }
        return floor;
    }

    /// <summary>The dock in the scene: a charging pad with a glowing ring, round its own collider.</summary>
    public static void DressDock(GameObject dock)
    {
        var mat = Toon;
        if (mat == null || dock == null) return;
        var mf = dock.GetComponent<MeshFilter>();
        Vector3 size = new Vector3(0.6f, 0.2f, 0.6f);
        if (mf != null && mf.sharedMesh != null) size = Vector3.Scale(mf.sharedMesh.bounds.size, dock.transform.lossyScale);
        var r = dock.GetComponent<Renderer>();
        if (r != null) r.enabled = false;
        var look = LookRoot(dock.transform, 0);
        var s = new TifaShapes();
        float rad = Mathf.Max(0.15f, Mathf.Min(size.x, size.z) * 0.5f), h = Mathf.Max(0.04f, size.y), b = -h * 0.5f;
        s.Prism(new Vector3(0f, b, 0f), rad, rad * 0.92f, h * 0.7f, 20, Coal);
        s.Prism(new Vector3(0f, b + h * 0.7f, 0f), rad * 0.92f, rad * 0.8f, h * 0.3f, 20, Iron);
        s.Ring(new Vector3(0f, b + h * 0.99f, 0f), Quaternion.identity, rad * 0.55f, rad * 0.68f, 0.01f, 20, new Color(0.3f, 0.95f, 0.95f), 1f);
        // A bolt of light in the middle: the sign for charge.
        s.Triangle(new Vector3(-0.03f, b + h + 0.004f, 0.09f), new Vector3(0.04f, b + h + 0.004f, 0.01f), new Vector3(-0.005f, b + h + 0.004f, 0.0f), Vector3.up, new Color(1f, 0.9f, 0.3f), 1f);
        s.Triangle(new Vector3(0.03f, b + h + 0.004f, -0.09f), new Vector3(-0.04f, b + h + 0.004f, -0.01f), new Vector3(0.005f, b + h + 0.004f, 0.0f), Vector3.up, new Color(1f, 0.9f, 0.3f), 1f);
        PartObject(look, "pad", s.ToMesh("dock"), mat, 0);
    }

    static Transform LookRoot(Transform owner, int layer)
    {
        var look = new GameObject("look").transform;
        look.gameObject.layer = layer;
        look.SetParent(owner, false);
        var sc = owner.localScale;
        look.localScale = new Vector3(1f / Mathf.Max(1e-4f, sc.x), 1f / Mathf.Max(1e-4f, sc.y), 1f / Mathf.Max(1e-4f, sc.z));
        return look;
    }

    static GameObject PartObject(Transform parent, string name, Mesh mesh, Material mat, int layer)
    {
        var go = new GameObject(name);
        go.layer = layer;
        go.transform.SetParent(parent, false);
        if (mesh != null)
        {
            go.AddComponent<MeshFilter>().sharedMesh = mesh;
            var mr = go.AddComponent<MeshRenderer>();
            mr.sharedMaterial = mat;
            mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            mr.receiveShadows = false;
            mr.lightProbeUsage = UnityEngine.Rendering.LightProbeUsage.Off;
            mr.reflectionProbeUsage = UnityEngine.Rendering.ReflectionProbeUsage.Off;
        }
        return go;
    }

    static Part[] One(TifaShapes s, string n) => new[] { new Part { mesh = s.ToMesh(n), at = Vector3.zero, motion = "" } };

    static Part[] With(TifaShapes s, string n, params (TifaShapes shapes, Vector3 at, string motion)[] moving)
    {
        var list = new List<Part> { new Part { mesh = s.ToMesh(n), at = Vector3.zero, motion = "" } };
        foreach (var m in moving) list.Add(new Part { mesh = m.shapes.ToMesh(n + " " + m.motion), at = m.at, motion = m.motion });
        return list.ToArray();
    }

    static Part[] Build(string name, string shape, Color c, float w, float h, float d)
    {
        var s = new TifaShapes();
        float b = -h * 0.5f, t = h * 0.5f;
        switch (name)
        {
            case "twin": Crate(s, w, h, d, c, true); return One(s, name);
            case "crate": case "seed bin": Crate(s, w, h, d, c, false); if (name == "seed bin") SeedLid(s, w, h, d, c); return One(s, name);
            case "hot big silver box": Oven(s, w, h, d, c); return One(s, name);
            case "cool big silver box": case "cooler": return Cooler(s, w, h, d, c, name);
            case "noise box": return Speaker(s, w, h, d, c);
            case "parcel": Parcel(s, w, h, d, c); return One(s, name);
            case "reception desk": Reception(s, w, h, d, c); return One(s, name);
            case "coffee machine": Coffee(s, w, h, d, c); return One(s, name);
            case "cool silver cabinet": case "cabinet": Cabinet(s, w, h, d, c, 2, 1, Iron); return One(s, name);
            case "filing cabinet": Cabinet(s, Mathf.Min(w, 0.5f), h, Mathf.Min(d, 0.5f), c, 0, 4, Steel); return One(s, name);
            case "tool chest": ToolChest(s, w, h, d, c); return One(s, name);
            case "fuse box": FuseBox(s, w, h, d, c); return One(s, name);
            case "stove": Stove(s, w, h, d, c); return One(s, name);
            case "fridge": Fridge(s, Mathf.Min(w, d) * 0.86f, h, Mathf.Min(w, d) * 0.8f, c); return One(s, name);
            case "sink": Sink(s, w, h, d, c); return One(s, name);
            case "washing machine": case "dryer": return Washer(s, w, h, d, c, name == "dryer");
            case "table": case "long table": Table(s, w, h, d, c); return One(s, name);
            case "desk": Desk(s, w, h, d, c); return One(s, name);
            case "chair": Chair(s, w, h, d, c); return One(s, name);
            case "sofa": Sofa(s, w, h, d, c, 2); return One(s, name);
            case "reading chair": Sofa(s, w, h, d, c, 1); return One(s, name);
            case "bench": if (h >= 0.8f) LabBench(s, w, h, d, c); else Bench(s, w, h, d, c); return One(s, name);
            case "bed": Bed(s, w, h, d, c); return One(s, name);
            case "cot": Cot(s, w, h, d, c); return One(s, name);
            case "book pile": Books(s, w, h, d, c); return One(s, name);
            case "box file": BoxFile(s, w, h, d, c); return One(s, name);
            case "toy box": ToyBox(s, w, h, d, c); return One(s, name);
            case "toolbox": ToolBox(s, w, h, d, c); return One(s, name);
            case "radio": Radio(s, w, h, d, c); return One(s, name);
            case "screen": Monitor(s, w, h, d, c); return One(s, name);
            case "machine": Machine(s, w, h, d, c); return One(s, name);
            case "air unit": return AirUnit(s, w, h, d, c);
            case "planter": Planter(s, w, h, d, c); return One(s, name);
            case "trolley": Trolley(s, w, h, d, c); return One(s, name);
            case "sack": Sack(s, w, h, d, c); return One(s, name);
            case "basket": Basket(s, w, h, d, c); return One(s, name);
            case "rug": case "play mat": case "mat": case "cushion": Flat(s, name, w, h, d, c); return One(s, name);
            case "plant": return Plant(s, w, h, c);
            case "post box": PostBox(s, w, h, c); return One(s, name);
            case "lamp": Lamp(s, w, h, c); return One(s, name);
            case "bin": Bin(s, w, h, c); return One(s, name);
            case "coat stand": CoatStand(s, w, h, c); return One(s, name);
            case "easel": Easel(s, w, h, c); return One(s, name);
            case "statue": Statue(s, w, h, c); return One(s, name);
            case "sculpture": Sculpture(s, w, h, c); return One(s, name);
            case "server rack": return Rack(s, w, h, c);
            case "stool": Stool(s, w, h, c); return One(s, name);
            case "barrel": Barrel(s, w, h, c); return One(s, name);
            case "cone": Cone(s, w, h, c); return One(s, name);
            case "boiler": Boiler(s, w, h, c); return One(s, name);
            case "water tank": Tank(s, w, h, c); return One(s, name);
            case "stairs": StairsPost(s, w, h, c); return One(s, name);
            case "ball": case "exercise ball": Ball(s, w, c, name == "ball"); return One(s, name);
            case "vase": Vase(s, w, c); return One(s, name);
            case "paint pot": PaintPot(s, w, c); return One(s, name);
            case "flask": Flask(s, w, c); return One(s, name);
            case "weight": Kettlebell(s, w, c); return One(s, name);
            case "pigeon": return Pigeon(s, w, c);
        }
        // Anything else, by its shape.
        if (shape == "round") s.Ball(Vector3.zero, Vector3.one * w * 0.5f, c, 0f, true);
        else if (shape == "upright") { s.Prism(new Vector3(0f, b, 0f), w * 0.48f, w * 0.46f, h, 14, c); s.Ring(new Vector3(0f, t - 0.04f, 0f), Quaternion.identity, w * 0.44f, w * 0.49f, 0.03f, 14, Dk(c)); }
        else if (shape == "flat") s.Chamfer(Vector3.zero, new Vector3(w, h, d), h * 0.4f, c);
        else { s.Chamfer(Vector3.zero, new Vector3(w, h, d), 0.03f, c); s.Box(new Vector3(0f, 0f, d * 0.5f), new Vector3(w * 0.7f, h * 0.06f, 0.01f), Dk(c)); }
        return One(s, name);
    }

    // ------------------------------------------------- boxes and cabinets

    static void Crate(TifaShapes s, float w, float h, float d, Color c, bool brackets)
    {
        s.Box(Vector3.zero, new Vector3(w * 0.94f, h * 0.94f, d * 0.94f), Dk(c, 0.7f));
        int n = Mathf.Clamp(Mathf.RoundToInt(h / 0.16f), 3, 9);
        float ph = h / n;
        for (int i = 0; i < n; i++)
        {
            float y = -h * 0.5f + ph * (i + 0.5f);
            Color pc = i % 2 == 0 ? c : Dk(c, 0.9f);
            s.Box(new Vector3(0f, y, d * 0.475f), new Vector3(w * 0.9f, ph * 0.86f, d * 0.05f), pc);
            s.Box(new Vector3(0f, y, -d * 0.475f), new Vector3(w * 0.9f, ph * 0.86f, d * 0.05f), pc);
            s.Box(new Vector3(w * 0.475f, y, 0f), new Vector3(w * 0.05f, ph * 0.86f, d * 0.9f), pc);
            s.Box(new Vector3(-w * 0.475f, y, 0f), new Vector3(w * 0.05f, ph * 0.86f, d * 0.9f), pc);
        }
        int m = Mathf.Clamp(Mathf.RoundToInt(w / 0.16f), 3, 9);
        float pw = w / m;
        for (int i = 0; i < m; i++)
            s.Box(new Vector3(-w * 0.5f + pw * (i + 0.5f), h * 0.475f, 0f), new Vector3(pw * 0.86f, h * 0.05f, d * 0.92f), i % 2 == 0 ? c : Dk(c, 0.9f));
        Color post = brackets ? Steel : Dk(c, 0.72f);
        float k = brackets ? 0.07f : 0.08f;
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                s.Box(new Vector3(sx * (w * 0.5f - w * k * 0.5f), 0f, sz * (d * 0.5f - d * k * 0.5f)), new Vector3(w * k, h * 1.0f, d * k), post);
        if (brackets)
            for (int sy = -1; sy <= 1; sy += 2)
                s.Box(new Vector3(0f, sy * (h * 0.5f - h * 0.03f), d * 0.49f), new Vector3(w * 0.95f, h * 0.05f, d * 0.03f), Dk(c, 0.62f));
        // A stencilled mark on the front.
        s.Box(new Vector3(0f, 0f, d * 0.502f), new Vector3(w * 0.26f, h * 0.12f, 0.004f), Dk(c, 0.55f));
    }

    static void SeedLid(TifaShapes s, float w, float h, float d, Color c)
    {
        for (int i = 0; i < 9; i++)
            s.Box(new Vector3(-w * 0.3f + (i % 3) * w * 0.3f, h * 0.505f, -d * 0.2f + (i / 3) * d * 0.2f), new Vector3(0.03f, 0.012f, 0.02f), new Color(0.86f, 0.74f, 0.46f));
        s.Box(new Vector3(0f, h * 0.2f, d * 0.505f), new Vector3(w * 0.36f, h * 0.14f, 0.006f), Paper);
    }

    static void Oven(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        s.Box(new Vector3(0f, b + 0.04f, 0f), new Vector3(w * 0.9f, 0.08f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.04f, 0f), new Vector3(w, h - 0.08f, d), 0.03f, c);
        float fz = d * 0.5f + 0.006f;
        s.Chamfer(new Vector3(0f, -0.02f, fz), new Vector3(w * 0.8f, h * 0.66f, 0.03f), 0.01f, Lt(c, 0.12f));
        s.Box(new Vector3(0f, 0.05f, fz + 0.016f), new Vector3(w * 0.42f, h * 0.2f, 0.01f), Ember, 1f);   // the window, glowing
        s.Bar(new Vector3(-w * 0.28f, h * 0.26f, fz + 0.05f), new Vector3(w * 0.28f, h * 0.26f, fz + 0.05f), 0.018f, 0.018f, 8, Iron);
        s.Disc(new Vector3(w * 0.3f, h * 0.42f, fz), Vector3.forward, 0.05f, 10, Coal);
        s.Box(new Vector3(-w * 0.3f, h * 0.42f, fz), new Vector3(0.1f, 0.07f, 0.006f), new Color(0.98f, 0.8f, 0.1f));
        for (int i = 0; i < 5; i++)
            s.Box(new Vector3(-w * 0.3f + i * w * 0.15f, h * 0.5f + 0.004f, -d * 0.2f), new Vector3(w * 0.08f, 0.01f, d * 0.4f), Iron);
    }

    static Part[] Cooler(TifaShapes s, float w, float h, float d, Color c, string name)
    {
        float b = -h * 0.5f, fz = d * 0.5f + 0.006f;
        s.Box(new Vector3(0f, b + 0.04f, 0f), new Vector3(w * 0.9f, 0.08f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.04f, 0f), new Vector3(w, h - 0.08f, d), 0.03f, c);
        var fan = new TifaShapes();
        Vector3 hub = Vector3.zero;
        if (name == "cooler")
        {
            // A big fan in a grille on the front, louvres beside it.
            hub = new Vector3(-w * 0.12f, 0.06f, fz);
            float fr = Mathf.Min(w, h) * 0.32f;
            s.Disc(hub + Vector3.forward * 0.004f, Vector3.forward, fr, 18, Coal);
            s.Ring(hub + Vector3.forward * 0.012f, Quaternion.Euler(90f, 0f, 0f), fr * 0.96f, fr * 1.06f, 0.016f, 18, Iron);
            for (int i = 0; i < 4; i++)
            {
                Quaternion q = Quaternion.Euler(0f, 0f, i * 90f);
                fan.Triangle(Vector3.zero, q * new Vector3(fr * 0.86f, fr * 0.2f, 0f), q * new Vector3(fr * 0.86f, -fr * 0.18f, 0f), Vector3.forward, Steel);
            }
            fan.Disc(Vector3.zero, Vector3.forward, fr * 0.16f, 10, Iron);
            for (int i = 0; i < 6; i++) s.Box(new Vector3(w * 0.34f, h * 0.3f - i * h * 0.1f, fz), new Vector3(w * 0.2f, 0.02f, 0.01f), Iron);
            return With(s, name, (fan, hub + Vector3.forward * 0.02f, "spin z"));
        }
        // The cold room's door: a long handle and a little blue display.
        s.Chamfer(new Vector3(-w * 0.04f, 0.0f, fz), new Vector3(w * 0.78f, h * 0.84f, 0.04f), 0.012f, Lt(c, 0.1f));
        s.Bar(new Vector3(w * 0.3f, -h * 0.2f, fz + 0.05f), new Vector3(w * 0.3f, h * 0.22f, fz + 0.05f), 0.02f, 0.02f, 8, Iron);
        s.Box(new Vector3(-w * 0.04f, h * 0.36f, fz + 0.025f), new Vector3(0.16f, 0.06f, 0.01f), new Color(0.5f, 0.85f, 1f), 1f);
        s.Box(new Vector3(-w * 0.04f, -h * 0.36f, fz + 0.022f), new Vector3(w * 0.7f, h * 0.06f, 0.008f), new Color(0.8f, 0.9f, 0.98f));
        return One(s, name);
    }

    static Part[] Speaker(TifaShapes s, float w, float h, float d, Color c)
    {
        s.Chamfer(Vector3.zero, new Vector3(w, h, d), 0.03f, c);
        float fz = d * 0.5f;
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sy = -1; sy <= 1; sy += 2)
                s.Box(new Vector3(sx * w * 0.44f, sy * h * 0.44f, 0f), new Vector3(w * 0.12f, h * 0.12f, d * 1.0f), Coal);
        float cr = Mathf.Min(w, h) * 0.3f;
        Vector3 at = new Vector3(0f, -h * 0.08f, fz);
        s.Ring(at + Vector3.forward * 0.006f, Quaternion.Euler(90f, 0f, 0f), cr * 0.92f, cr * 1.06f, 0.012f, 16, Coal);
        s.Disc(new Vector3(0f, h * 0.3f, fz + 0.004f), Vector3.forward, cr * 0.25f, 10, Coal);
        var cone = new TifaShapes();
        cone.Prism(Vector3.zero, Quaternion.Euler(90f, 0f, 0f), cr * 0.9f, cr * 0.3f, 0.03f, 16, Iron, Coal);
        cone.Disc(new Vector3(0f, 0f, 0.032f), Vector3.forward, cr * 0.28f, 10, Coal);
        return With(s, "noise box", (cone, at, "pulse"));
    }

    static void Parcel(TifaShapes s, float w, float h, float d, Color c)
    {
        s.Chamfer(Vector3.zero, new Vector3(w, h, d), 0.01f, c);
        Color tape = new Color(0.78f, 0.62f, 0.4f);
        s.Box(new Vector3(0f, h * 0.502f, 0f), new Vector3(w * 1.0f, 0.004f, d * 0.16f), tape);
        s.Box(new Vector3(w * 0.502f, h * 0.25f, 0f), new Vector3(0.004f, h * 0.5f, d * 0.16f), tape);
        s.Box(new Vector3(-w * 0.502f, h * 0.25f, 0f), new Vector3(0.004f, h * 0.5f, d * 0.16f), tape);
        s.Box(new Vector3(w * 0.18f, h * 0.505f, d * 0.28f), new Vector3(w * 0.3f, 0.004f, d * 0.2f), Paper);
    }

    static void Reception(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        s.Box(new Vector3(0f, b + 0.05f, 0f), new Vector3(w * 0.96f, 0.1f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.03f, d * 0.08f), new Vector3(w, h - 0.12f, d * 0.82f), 0.02f, c);
        s.Chamfer(new Vector3(0f, h * 0.5f - 0.02f, 0f), new Vector3(w, 0.04f, d), 0.01f, Lt(c, 0.4f));
        s.Box(new Vector3(0f, h * 0.18f, d * 0.5f + 0.004f), new Vector3(w * 0.9f, 0.06f, 0.008f), Steel);
        s.Prism(new Vector3(w * 0.3f, h * 0.5f, d * 0.25f), 0.05f, 0.03f, 0.05f, 10, Steel);
        s.Ball(new Vector3(w * 0.3f, h * 0.5f + 0.05f, d * 0.25f), Vector3.one * 0.012f, Steel);
        s.Box(new Vector3(-w * 0.25f, h * 0.5f + 0.1f, -d * 0.2f), new Vector3(0.4f, 0.2f, 0.03f), Coal);
    }

    static void Coffee(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, fz = d * 0.5f;
        s.Chamfer(new Vector3(0f, b + h * 0.12f, 0f), new Vector3(w, h * 0.24f, d), 0.02f, c);
        s.Chamfer(new Vector3(0f, h * 0.22f, -d * 0.06f), new Vector3(w, h * 0.56f, d * 0.88f), 0.02f, c);
        s.Box(new Vector3(0f, b + h * 0.36f, d * 0.2f), new Vector3(w * 0.8f, h * 0.24f, d * 0.5f), Coal);   // the recess
        s.Box(new Vector3(0f, b + h * 0.25f, d * 0.3f), new Vector3(w * 0.8f, 0.02f, d * 0.4f), Iron);       // the drip tray
        for (int sx = -1; sx <= 1; sx += 2)
        {
            s.Prism(new Vector3(sx * w * 0.2f, b + h * 0.43f, fz * 0.5f), 0.04f, 0.035f, 0.05f, 10, Steel);
            s.Bar(new Vector3(sx * w * 0.2f, b + h * 0.43f, fz * 0.5f), new Vector3(sx * w * 0.2f, b + h * 0.43f, fz + 0.04f), 0.012f, 0.014f, 6, Coal);
            s.Prism(new Vector3(sx * w * 0.2f, b + h * 0.26f, d * 0.3f), 0.03f, 0.035f, 0.06f, 10, Paper);
        }
        s.Disc(new Vector3(w * 0.36f, h * 0.38f, fz - d * 0.06f), Vector3.forward, 0.018f, 8, new Color(1f, 0.25f, 0.2f), 1f);
        for (int i = 0; i < 4; i++) s.Box(new Vector3(-w * 0.3f + i * w * 0.2f, h * 0.5f + 0.004f, 0f), new Vector3(w * 0.12f, 0.008f, d * 0.6f), Iron);
    }

    static void Cabinet(TifaShapes s, float w, float h, float d, Color c, int doors, int drawers, Color handle)
    {
        float b = -h * 0.5f, kick = Mathf.Min(0.08f, h * 0.08f);
        s.Box(new Vector3(0f, b + kick * 0.5f, -0.01f), new Vector3(w * 0.94f, kick, d * 0.88f), Dk(c, 0.5f));
        s.Chamfer(new Vector3(0f, b + kick + (h - kick) * 0.5f, 0f), new Vector3(w, h - kick, d * 0.96f), 0.015f, c);
        float fz = d * 0.48f + 0.008f, top = h * 0.5f - 0.03f, bot = b + kick + 0.03f;
        int rows = drawers + (doors > 0 ? 2 : 0);
        float dh = rows > 0 ? (top - bot) / rows : 0f, y = top;
        Color face = Lt(c, 0.08f);
        for (int i = 0; i < drawers; i++)
        {
            float cy = y - dh * 0.5f;
            s.Box(new Vector3(0f, cy, fz), new Vector3(w * 0.9f, dh * 0.86f, 0.016f), face);
            s.Box(new Vector3(0f, cy + dh * 0.18f, fz + 0.014f), new Vector3(w * 0.28f, 0.018f, 0.02f), handle);
            y -= dh;
        }
        if (doors > 0)
        {
            float doorH = y - bot, dw = w * 0.9f / doors;
            for (int i = 0; i < doors; i++)
            {
                float cx = -w * 0.45f + dw * (i + 0.5f);
                s.Box(new Vector3(cx, y - doorH * 0.5f, fz), new Vector3(dw * 0.95f, doorH * 0.95f, 0.016f), face);
                float hx = doors == 1 ? cx + dw * 0.36f : (i == 0 ? cx + dw * 0.38f : cx - dw * 0.38f);
                s.Box(new Vector3(hx, y - doorH * 0.25f, fz + 0.016f), new Vector3(0.02f, Mathf.Min(0.2f, doorH * 0.3f), 0.022f), handle);
            }
        }
    }

    static void ToolChest(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                s.Prism(new Vector3(sx * w * 0.4f, b, sz * d * 0.36f), 0.035f, 0.03f, 0.07f, 8, Coal);
        s.offset = new Vector3(0f, 0.04f, 0f);
        Cabinet(s, w, h - 0.08f, d, c, 0, 6, Steel);
        s.offset = Vector3.zero;
        s.Box(new Vector3(0f, h * 0.5f - 0.006f, 0f), new Vector3(w * 0.98f, 0.012f, d * 0.96f), Coal);
    }

    static void FuseBox(TifaShapes s, float w, float h, float d, Color c)
    {
        s.Chamfer(new Vector3(0f, 0f, -d * 0.1f), new Vector3(w, h, d * 0.8f), 0.02f, c);
        float fz = d * 0.3f + 0.008f;
        s.Chamfer(new Vector3(0f, 0f, fz), new Vector3(w * 0.86f, h * 0.88f, 0.02f), 0.008f, Lt(c, 0.12f));
        s.Box(new Vector3(w * 0.34f, 0f, fz + 0.016f), new Vector3(0.03f, 0.12f, 0.02f), Coal);
        Color warn = new Color(0.98f, 0.82f, 0.1f);
        Vector3 tc = new Vector3(0f, h * 0.22f, fz + 0.012f);
        s.Triangle(tc + new Vector3(-0.07f, -0.05f, 0f), tc + new Vector3(0.07f, -0.05f, 0f), tc + new Vector3(0f, 0.07f, 0f), Vector3.forward, warn);
        s.Box(tc + new Vector3(0f, -0.005f, 0.002f), new Vector3(0.012f, 0.05f, 0.002f), Coal);
        s.Bar(new Vector3(0f, h * 0.5f, -d * 0.1f), new Vector3(0f, h * 0.5f + 0.1f, -d * 0.1f), 0.03f, 0.03f, 8, Iron);
        s.Box(new Vector3(0f, -h * 0.2f, fz + 0.012f), new Vector3(w * 0.5f, 0.05f, 0.004f), Paper);
    }

    static void Stove(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, top = h * 0.5f - 0.1f, fz = d * 0.5f;
        s.Box(new Vector3(0f, b + 0.03f, 0f), new Vector3(w * 0.94f, 0.06f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, (b + 0.06f + top) * 0.5f, 0f), new Vector3(w, top - b - 0.06f, d), 0.015f, c);
        // The oven door: a window and a handle; the knobs above it.
        float doorTop = top - 0.12f, doorBot = b + 0.1f;
        s.Chamfer(new Vector3(0f, (doorTop + doorBot) * 0.5f, fz + 0.008f), new Vector3(w * 0.86f, doorTop - doorBot, 0.02f), 0.008f, Lt(c, 0.1f));
        s.Box(new Vector3(0f, (doorTop + doorBot) * 0.5f - 0.02f, fz + 0.02f), new Vector3(w * 0.5f, (doorTop - doorBot) * 0.42f, 0.006f), Glass);
        s.Bar(new Vector3(-w * 0.32f, doorTop - 0.05f, fz + 0.06f), new Vector3(w * 0.32f, doorTop - 0.05f, fz + 0.06f), 0.014f, 0.014f, 8, Iron);
        for (int i = 0; i < 4; i++)
        {
            Vector3 k = new Vector3(-w * 0.33f + i * w * 0.22f, top - 0.06f, fz + 0.004f);
            s.Prism(k, Quaternion.Euler(90f, 0f, 0f), 0.026f, 0.022f, 0.03f, 8, Coal, Coal);
        }
        // The top: four burners, the front two red hot; a backsplash behind.
        for (int i = 0; i < 4; i++)
        {
            float bx = (i % 2 == 0 ? -1f : 1f) * w * 0.24f, bz = (i < 2 ? 1f : -1f) * d * 0.2f;
            Vector3 bc = new Vector3(bx, top + 0.006f, bz);
            float br = Mathf.Min(w, d) * 0.16f;
            s.Ring(bc, Quaternion.identity, br * 0.62f, br, 0.012f, 12, Coal);
            s.Disc(bc + Vector3.up * 0.004f, Vector3.up, br * 0.6f, 12, i < 2 ? Ember : Iron, i < 2 ? 1f : 0f);
        }
        s.Chamfer(new Vector3(0f, top + 0.05f, -d * 0.46f), new Vector3(w, 0.1f, d * 0.08f), 0.01f, c);
    }

    static void Fridge(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, fz = d * 0.5f;
        s.Box(new Vector3(0f, b + 0.03f, 0f), new Vector3(w * 0.9f, 0.06f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.03f, 0f), new Vector3(w, h - 0.06f, d), 0.03f, c);
        float split = h * 0.18f;
        s.Chamfer(new Vector3(0f, (split + h * 0.48f) * 0.5f, fz + 0.01f), new Vector3(w * 0.96f, h * 0.48f - split - 0.02f, 0.025f), 0.012f, Lt(c, 0.3f));
        s.Chamfer(new Vector3(0f, (b + 0.08f + split) * 0.5f, fz + 0.01f), new Vector3(w * 0.96f, split - b - 0.1f, 0.025f), 0.012f, Lt(c, 0.3f));
        s.Bar(new Vector3(w * 0.36f, split + 0.06f, fz + 0.05f), new Vector3(w * 0.36f, split + 0.3f, fz + 0.05f), 0.015f, 0.015f, 8, Steel);
        s.Bar(new Vector3(w * 0.36f, split - 0.06f, fz + 0.05f), new Vector3(w * 0.36f, split - 0.6f, fz + 0.05f), 0.015f, 0.015f, 8, Steel);
        s.Box(new Vector3(-w * 0.2f, split - 0.25f, fz + 0.028f), new Vector3(0.14f, 0.2f, 0.01f), new Color(0.8f, 0.82f, 0.85f));
        s.Box(new Vector3(-w * 0.2f, split - 0.18f, fz + 0.034f), new Vector3(0.05f, 0.025f, 0.004f), new Color(0.5f, 0.85f, 1f), 1f);
    }

    static void Sink(TifaShapes s, float w, float h, float d, Color c)
    {
        float top = h * 0.5f - 0.2f;
        s.offset = new Vector3(0f, -0.1f, 0f);
        Cabinet(s, w, h - 0.2f, d, c, 2, 0, Steel);
        s.offset = Vector3.zero;
        s.Chamfer(new Vector3(0f, top + 0.02f, 0f), new Vector3(w, 0.04f, d), 0.01f, Lt(c, 0.3f));
        s.Chamfer(new Vector3(0f, top + 0.05f, d * 0.05f), new Vector3(w * 0.6f, 0.03f, d * 0.6f), 0.01f, new Color(0.78f, 0.8f, 0.84f));
        s.Disc(new Vector3(0f, top + 0.066f, d * 0.05f), Vector3.up, 0.02f, 8, Iron);
        s.Bar(new Vector3(0f, top + 0.04f, -d * 0.36f), new Vector3(0f, top + 0.18f, -d * 0.36f), 0.014f, 0.014f, 8, Steel);
        s.Bar(new Vector3(0f, top + 0.18f, -d * 0.36f), new Vector3(0f, top + 0.16f, -d * 0.18f), 0.012f, 0.01f, 8, Steel);
    }

    static Part[] Washer(TifaShapes s, float w, float h, float d, Color c, bool dryer)
    {
        float b = -h * 0.5f, fz = d * 0.5f;
        s.Box(new Vector3(0f, b + 0.025f, 0f), new Vector3(w * 0.9f, 0.05f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.025f, 0f), new Vector3(w, h - 0.05f, d), 0.025f, c);
        s.Box(new Vector3(0f, h * 0.5f - 0.07f, fz + 0.006f), new Vector3(w * 0.92f, 0.11f, 0.012f), new Color(0.82f, 0.84f, 0.87f));
        s.Disc(new Vector3(w * 0.3f, h * 0.5f - 0.07f, fz + 0.012f), Vector3.forward, 0.035f, 10, Steel);
        s.Box(new Vector3(-w * 0.15f, h * 0.5f - 0.07f, fz + 0.014f), new Vector3(0.12f, 0.04f, 0.006f), dryer ? new Color(1f, 0.6f, 0.2f) : new Color(0.4f, 0.9f, 0.5f), 1f);
        Vector3 port = new Vector3(0f, -h * 0.06f, fz + 0.006f);
        float pr = Mathf.Min(w, h) * 0.3f;
        s.Ring(port + Vector3.forward * 0.012f, Quaternion.Euler(90f, 0f, 0f), pr * 0.84f, pr, 0.03f, 18, Steel);
        s.Disc(port, Vector3.forward, pr * 0.86f, 18, Glass);
        // The drum behind the glass, with the wash in it: it turns.
        var drum = new TifaShapes();
        Color[] wash = { new Color(0.85f, 0.3f, 0.3f), new Color(0.3f, 0.5f, 0.9f), new Color(0.95f, 0.9f, 0.6f) };
        for (int i = 0; i < 3; i++)
        {
            Quaternion q = Quaternion.Euler(0f, 0f, i * 120f);
            drum.Ball(q * new Vector3(0f, -pr * 0.42f, 0f), new Vector3(pr * 0.34f, pr * 0.24f, 0.02f), wash[i]);
        }
        return With(s, dryer ? "dryer" : "washing machine", (drum, port + Vector3.forward * 0.004f, "spin z"));
    }

    // -------------------------------------------------------- furniture

    static void Table(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, top = 0.05f;
        s.Chamfer(new Vector3(0f, h * 0.5f - top * 0.5f, 0f), new Vector3(w, top, d), 0.012f, c);
        s.Box(new Vector3(0f, h * 0.5f - top - 0.06f, 0f), new Vector3(w * 0.9f, 0.12f, d * 0.88f), Dk(c, 0.86f));
        float lx = w * 0.5f - 0.07f, lz = d * 0.5f - 0.07f, legH = h - top;
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                s.Box(new Vector3(sx * lx, b + legH * 0.5f, sz * lz), new Vector3(0.08f, legH, 0.08f), Dk(c, 0.8f));
        s.Box(new Vector3(0f, b + 0.16f, 0f), new Vector3(w * 0.86f, 0.03f, d * 0.82f), Dk(c, 0.9f));
    }

    static void Desk(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, top = 0.04f;
        s.Chamfer(new Vector3(0f, h * 0.5f - top * 0.5f, 0f), new Vector3(w, top, d), 0.01f, c);
        float pw = w * 0.36f, ph = h - top;
        s.offset = new Vector3(w * 0.5f - pw * 0.5f, b + ph * 0.5f - h * 0.0f, 0f);
        Cabinet(s, pw, ph, d * 0.96f, Dk(c, 0.94f), 0, 3, Steel);
        s.offset = Vector3.zero;
        s.Box(new Vector3(-w * 0.5f + 0.025f, b + ph * 0.5f, 0f), new Vector3(0.05f, ph, d * 0.94f), Dk(c, 0.9f));
        s.Box(new Vector3(-w * 0.07f, b + ph * 0.62f, -d * 0.42f), new Vector3(w * 0.78f, ph * 0.6f, 0.02f), Dk(c, 0.8f));
    }

    static void Chair(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, seat = b + h * 0.56f;
        s.Chamfer(new Vector3(0f, seat, 0.02f), new Vector3(w * 0.92f, 0.07f, d * 0.86f), 0.02f, c);
        s.Chamfer(new Vector3(0f, (seat + h * 0.5f) * 0.5f + 0.02f, -d * 0.42f), new Vector3(w * 0.92f, h * 0.5f - seat, 0.06f), 0.02f, c);
        Color leg = Dk(c, 0.65f);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            s.Box(new Vector3(sx * w * 0.4f, (b + seat) * 0.5f, d * 0.36f), new Vector3(0.05f, seat - b, 0.05f), leg);
            s.Box(new Vector3(sx * w * 0.4f, (b + seat) * 0.5f, -d * 0.42f), new Vector3(0.05f, seat - b, 0.05f), leg);
            s.Box(new Vector3(sx * w * 0.4f, b + 0.08f, -0.03f), new Vector3(0.035f, 0.035f, d * 0.78f), leg);
        }
    }

    static void Sofa(TifaShapes s, float w, float h, float d, Color c, int seats)
    {
        float b = -h * 0.5f, foot = 0.06f, baseH = h * 0.3f;
        Color dk = Dk(c, 0.82f);
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                s.Box(new Vector3(sx * (w * 0.5f - 0.06f), b + foot * 0.5f, sz * (d * 0.5f - 0.06f)), new Vector3(0.05f, foot, 0.05f), Coal);
        s.Chamfer(new Vector3(0f, b + foot + baseH * 0.5f, 0f), new Vector3(w, baseH, d), 0.03f, dk);
        float arm = Mathf.Min(0.18f, w * 0.14f), armH = h * 0.62f;
        for (int sx = -1; sx <= 1; sx += 2)
            s.Chamfer(new Vector3(sx * (w * 0.5f - arm * 0.5f), b + foot + armH * 0.5f, 0f), new Vector3(arm, armH, d), 0.05f, c);
        float seatTop = b + foot + baseH + h * 0.12f;
        s.Chamfer(new Vector3(0f, (seatTop + h * 0.5f) * 0.5f, -d * 0.5f + 0.11f), new Vector3(w - arm * 2f, h * 0.5f - seatTop + 0.02f, 0.2f), 0.06f, c);
        float sw = (w - arm * 2f) / seats;
        for (int i = 0; i < seats; i++)
            s.Chamfer(new Vector3(-w * 0.5f + arm + sw * (i + 0.5f), b + foot + baseH + h * 0.06f, 0.06f), new Vector3(sw * 0.97f, h * 0.13f, d - 0.24f), 0.05f, Lt(c, 0.08f));
    }

    static void Bench(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, seat = h * 0.5f - 0.04f;
        if (c.r + c.g + c.b < 0.4f)
        {
            // A padded gym bench on a steel frame.
            s.Chamfer(new Vector3(0f, seat - 0.02f, 0f), new Vector3(w, 0.1f, d * 0.8f), 0.04f, c);
            for (int sx = -1; sx <= 1; sx += 2)
            {
                s.Box(new Vector3(sx * w * 0.38f, (b + seat) * 0.5f - 0.03f, 0f), new Vector3(0.05f, seat - b - 0.06f, 0.05f), Steel);
                s.Box(new Vector3(sx * w * 0.38f, b + 0.02f, 0f), new Vector3(0.06f, 0.04f, d), Steel);
            }
            return;
        }
        for (int i = 0; i < 4; i++)
            s.Chamfer(new Vector3(0f, seat, -d * 0.36f + i * d * 0.24f), new Vector3(w, 0.05f, d * 0.2f), 0.01f, i % 2 == 0 ? c : Dk(c, 0.9f));
        for (int sx = -1; sx <= 1; sx += 2)
            s.Box(new Vector3(sx * (w * 0.5f - 0.08f), (b + seat) * 0.5f - 0.02f, 0f), new Vector3(0.06f, seat - b - 0.03f, d * 0.9f), Dk(c, 0.7f));
        s.Box(new Vector3(0f, b + 0.12f, 0f), new Vector3(w * 0.8f, 0.04f, 0.04f), Dk(c, 0.7f));
    }

    static void LabBench(TifaShapes s, float w, float h, float d, Color c)
    {
        s.offset = new Vector3(0f, -0.03f, 0f);
        Cabinet(s, w, h - 0.06f, d * 0.94f, c, 3, 1, Steel);
        s.offset = Vector3.zero;
        s.Chamfer(new Vector3(0f, h * 0.5f - 0.03f, 0f), new Vector3(w, 0.06f, d), 0.01f, Iron);
        s.Bar(new Vector3(w * 0.3f, h * 0.5f, -d * 0.35f), new Vector3(w * 0.3f, h * 0.5f + 0.2f, -d * 0.35f), 0.015f, 0.015f, 8, Steel);
        s.Bar(new Vector3(w * 0.3f, h * 0.5f + 0.2f, -d * 0.35f), new Vector3(w * 0.3f, h * 0.5f + 0.17f, -d * 0.2f), 0.012f, 0.01f, 8, Steel);
    }

    static void Bed(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, frameH = h * 0.4f;
        s.Chamfer(new Vector3(0f, b + frameH * 0.5f, 0f), new Vector3(w, frameH, d), 0.02f, Wood);
        s.Chamfer(new Vector3(-w * 0.5f + 0.04f, b + h * 0.5f, 0f), new Vector3(0.08f, h, d), 0.02f, Dk(Wood, 0.85f));
        s.Chamfer(new Vector3(0.02f, b + frameH + 0.06f, 0f), new Vector3(w - 0.12f, 0.12f, d - 0.06f), 0.03f, Paper);
        s.Chamfer(new Vector3(w * 0.12f, b + frameH + 0.13f, 0f), new Vector3(w * 0.72f, 0.1f, d * 0.98f), 0.04f, c);
        s.Box(new Vector3(-w * 0.22f, b + frameH + 0.155f, 0f), new Vector3(0.12f, 0.05f, d * 0.98f), Lt(c, 0.35f));
        for (int sz = -1; sz <= 1; sz += 2)
            s.Chamfer(new Vector3(-w * 0.36f, b + frameH + 0.16f, sz * d * 0.22f), new Vector3(0.22f, 0.08f, d * 0.36f), 0.035f, Paper);
    }

    static void Cot(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        for (int sx = -1; sx <= 1; sx += 2)
            s.Chamfer(new Vector3(sx * (w * 0.5f - 0.03f), 0f, 0f), new Vector3(0.06f, h, d), 0.015f, c);
        s.Chamfer(new Vector3(0f, b + h * 0.32f, 0f), new Vector3(w - 0.1f, 0.1f, d - 0.06f), 0.02f, new Color(0.7f, 0.82f, 0.95f));
        int n = Mathf.Max(6, Mathf.RoundToInt(w / 0.08f));
        for (int sz = -1; sz <= 1; sz += 2)
        {
            s.Box(new Vector3(0f, h * 0.5f - 0.025f, sz * (d * 0.5f - 0.025f)), new Vector3(w - 0.1f, 0.05f, 0.05f), c);
            s.Box(new Vector3(0f, b + h * 0.26f, sz * (d * 0.5f - 0.025f)), new Vector3(w - 0.1f, 0.05f, 0.05f), c);
            for (int i = 0; i < n; i++)
                s.Box(new Vector3(-w * 0.5f + 0.06f + (w - 0.12f) * (i + 0.5f) / n, h * 0.13f + 0.0f, sz * (d * 0.5f - 0.025f)), new Vector3(0.025f, h * 0.48f, 0.025f), c);
        }
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                s.Box(new Vector3(sx * (w * 0.5f - 0.03f), b + 0.06f, sz * (d * 0.5f - 0.03f)), new Vector3(0.07f, 0.12f, 0.07f), Dk(c, 0.85f));
    }

    static void Books(TifaShapes s, float w, float h, float d, Color c)
    {
        float y = -h * 0.5f;
        int n = Mathf.Clamp(Mathf.RoundToInt(h / 0.07f), 3, 8);
        float bh = h / n;
        for (int i = 0; i < n; i++)
        {
            float k = 0.86f - 0.05f * (i % 3);
            float bw = w * (0.78f + 0.2f * ((i * 7) % 3) / 2f), bd = d * (0.7f + 0.25f * ((i * 5) % 3) / 2f);
            var q = Quaternion.Euler(0f, ((i * 37) % 21) - 10f, 0f);
            Color cover = i % 2 == 0 ? c : Dk(c, k);
            s.Box(new Vector3(0f, y + bh * 0.5f, 0f), new Vector3(bw, bh * 0.92f, bd), q, cover);
            s.Box(new Vector3(0f, y + bh * 0.5f, 0f) + q * new Vector3(0.006f, 0f, 0.006f), new Vector3(bw * 0.97f, bh * 0.7f, bd * 0.98f), q, Paper);
            y += bh;
        }
    }

    static void BoxFile(TifaShapes s, float w, float h, float d, Color c)
    {
        s.Chamfer(Vector3.zero, new Vector3(w, h, d), 0.01f, c);
        s.Box(new Vector3(0f, h * 0.12f, d * 0.502f), new Vector3(w * 0.6f, h * 0.36f, 0.004f), Paper);
        s.Ring(new Vector3(0f, -h * 0.25f, d * 0.502f), Quaternion.Euler(90f, 0f, 0f), 0.015f, 0.03f, 0.006f, 10, Dk(c, 0.5f));
        s.Box(new Vector3(0f, h * 0.38f, 0f), new Vector3(w * 1.005f, 0.008f, d * 1.005f), Dk(c, 0.75f));
    }

    static void ToyBox(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, bodyH = h * 0.78f;
        s.Chamfer(new Vector3(0f, b + bodyH * 0.5f, 0f), new Vector3(w, bodyH, d), 0.03f, c);
        s.Chamfer(new Vector3(0f, b + bodyH + (h - bodyH) * 0.5f, 0f), new Vector3(w * 1.0f, h - bodyH, d * 1.0f), 0.05f, Lt(c, 0.18f));
        Color star = Lt(c, 0.55f);
        for (int i = 0; i < 3; i++)
            s.Box(new Vector3(-w * 0.28f + i * w * 0.28f, b + bodyH * 0.55f, d * 0.502f), new Vector3(0.07f, 0.07f, 0.006f), Quaternion.Euler(0f, 0f, 45f), star);
        for (int sx = -1; sx <= 1; sx += 2)
            s.Bar(new Vector3(sx * w * 0.5f, b + bodyH * 0.7f, -0.06f), new Vector3(sx * w * 0.5f, b + bodyH * 0.7f, 0.06f), 0.015f, 0.015f, 6, Dk(c, 0.6f));
    }

    static void ToolBox(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, bodyH = h * 0.62f;
        s.Chamfer(new Vector3(0f, b + bodyH * 0.5f, 0f), new Vector3(w, bodyH, d), 0.012f, c);
        s.Taper(new Vector3(0f, b + bodyH, 0f), new Vector2(w * 0.5f, d * 0.5f), new Vector2(w * 0.46f, d * 0.3f), h * 0.2f, Quaternion.identity, Dk(c, 0.9f), Dk(c, 0.82f));
        float top = b + bodyH + h * 0.2f;
        s.Bar(new Vector3(-w * 0.22f, top, 0f), new Vector3(-w * 0.22f, h * 0.5f - 0.015f, 0f), 0.012f, 0.012f, 6, Coal);
        s.Bar(new Vector3(w * 0.22f, top, 0f), new Vector3(w * 0.22f, h * 0.5f - 0.015f, 0f), 0.012f, 0.012f, 6, Coal);
        s.Bar(new Vector3(-w * 0.23f, h * 0.5f - 0.02f, 0f), new Vector3(w * 0.23f, h * 0.5f - 0.02f, 0f), 0.016f, 0.016f, 8, Coal);
        for (int sx = -1; sx <= 1; sx += 2) s.Box(new Vector3(sx * w * 0.3f, b + bodyH - 0.02f, d * 0.505f), new Vector3(0.05f, 0.04f, 0.012f), Steel);
    }

    static void Radio(TifaShapes s, float w, float h, float d, Color c)
    {
        float fz = d * 0.5f;
        s.Chamfer(Vector3.zero, new Vector3(w, h * 0.8f, d), 0.03f, c);
        s.Box(new Vector3(-w * 0.18f, -h * 0.04f, fz + 0.002f), new Vector3(w * 0.5f, h * 0.5f, 0.006f), Iron);
        for (int i = 0; i < 5; i++) s.Box(new Vector3(-w * 0.18f, -h * 0.24f + i * h * 0.1f, fz + 0.006f), new Vector3(w * 0.46f, 0.008f, 0.004f), Coal);
        s.Box(new Vector3(w * 0.25f, h * 0.12f, fz + 0.002f), new Vector3(w * 0.32f, h * 0.18f, 0.006f), new Color(0.95f, 0.85f, 0.6f), 0.4f);
        s.Box(new Vector3(w * 0.22f, h * 0.12f, fz + 0.007f), new Vector3(0.006f, h * 0.15f, 0.003f), new Color(0.9f, 0.15f, 0.1f));
        for (int i = 0; i < 2; i++) s.Disc(new Vector3(w * 0.17f + i * w * 0.16f, -h * 0.16f, fz + 0.006f), Vector3.forward, 0.022f, 10, Steel);
        for (int i = 0; i < 4; i++) s.Box(new Vector3(-w * 0.3f + i * w * 0.12f, h * 0.4f + 0.008f, 0f), new Vector3(0.05f, 0.016f, 0.04f), Steel);
        s.Bar(new Vector3(w * 0.32f, h * 0.4f, -d * 0.3f), new Vector3(-w * 0.45f, h * 0.48f, -d * 0.3f), 0.004f, 0.003f, 5, Steel);
    }

    static void Monitor(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        s.Chamfer(new Vector3(0f, b + 0.01f, 0f), new Vector3(w * 0.4f, 0.02f, d * 0.7f), 0.008f, c);
        s.Box(new Vector3(0f, b + h * 0.22f, -d * 0.1f), new Vector3(0.05f, h * 0.4f, 0.03f), c);
        float my = b + h * 0.62f, mh = h * 0.72f;
        s.Chamfer(new Vector3(0f, my, 0f), new Vector3(w, mh, 0.05f), 0.01f, c);
        s.Box(new Vector3(0f, my + 0.01f, 0.026f), new Vector3(w * 0.9f, mh * 0.82f, 0.004f), new Color(0.07f, 0.08f, 0.11f));
        Color text = new Color(0.55f, 0.85f, 0.95f);
        for (int i = 0; i < 4; i++) s.Box(new Vector3(-w * 0.12f + (i % 2) * 0.04f, my + mh * 0.25f - i * mh * 0.14f, 0.029f), new Vector3(w * (0.5f - 0.08f * i), 0.012f, 0.002f), text, 1f);
    }

    static void Machine(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, fz = d * 0.5f;
        s.Box(new Vector3(0f, b + 0.03f, 0f), new Vector3(w * 0.9f, 0.06f, d * 0.9f), Coal);
        s.Chamfer(new Vector3(0f, 0.03f, 0f), new Vector3(w, h - 0.06f, d), 0.03f, c);
        s.Box(new Vector3(-w * 0.12f, h * 0.12f, fz + 0.004f), new Vector3(w * 0.56f, h * 0.36f, 0.008f), Dk(c, 0.7f));
        Color[] lights = { new Color(1f, 0.3f, 0.2f), new Color(0.3f, 1f, 0.4f), new Color(1f, 0.85f, 0.2f) };
        for (int i = 0; i < 6; i++)
            s.Box(new Vector3(-w * 0.3f + (i % 3) * w * 0.18f, h * 0.2f - (i / 3) * h * 0.14f, fz + 0.01f), new Vector3(0.05f, 0.04f, 0.008f), lights[i % 3], 0.9f);
        Vector3 g = new Vector3(w * 0.3f, h * 0.16f, fz + 0.004f);
        s.Disc(g, Vector3.forward, 0.07f, 14, Paper);
        s.Box(g + new Vector3(0.015f, 0.015f, 0.006f), new Vector3(0.008f, 0.06f, 0.002f), Quaternion.Euler(0f, 0f, -40f), new Color(0.9f, 0.15f, 0.1f));
        for (int i = 0; i < 5; i++) s.Box(new Vector3(w * 0.502f, -h * 0.2f + i * 0.05f, 0f), new Vector3(0.008f, 0.02f, d * 0.5f), Coal);
        s.Chamfer(new Vector3(0f, h * 0.5f + 0.0f, -d * 0.1f), new Vector3(w * 0.4f, 0.02f, d * 0.4f), 0.005f, Dk(c, 0.85f));
    }

    static Part[] AirUnit(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, top = h * 0.5f - 0.03f;
        s.Box(new Vector3(0f, b + 0.04f, 0f), new Vector3(w * 0.9f, 0.08f, d * 0.9f), Iron);
        s.Chamfer(new Vector3(0f, 0.01f, 0f), new Vector3(w, h - 0.08f, d), 0.03f, c);
        for (int i = 0; i < 7; i++)
            for (int side = 0; side < 4; side++)
            {
                Quaternion q = Quaternion.Euler(0f, side * 90f, 0f);
                float half = (side % 2 == 0) ? d * 0.5f : w * 0.5f, across = (side % 2 == 0) ? w : d;
                s.Box(q * new Vector3(0f, b + 0.16f + i * (h - 0.36f) / 6f, half + 0.004f), q * new Vector3(across * 0.8f, 0.02f, 0.008f), Dk(c, 0.65f));
            }
        float fr = Mathf.Min(w, d) * 0.38f;
        Vector3 hub = new Vector3(0f, top + 0.01f, 0f);
        s.Disc(hub, Vector3.up, fr, 18, Coal);
        s.Ring(hub + Vector3.up * 0.012f, Quaternion.identity, fr * 0.96f, fr * 1.06f, 0.02f, 18, Iron);
        var fan = new TifaShapes();
        for (int i = 0; i < 3; i++)
        {
            Quaternion q = Quaternion.Euler(0f, i * 120f, 0f);
            fan.Triangle(Vector3.zero, q * new Vector3(fr * 0.86f, 0f, fr * 0.22f), q * new Vector3(fr * 0.86f, 0f, -fr * 0.16f), Vector3.up, Steel);
        }
        fan.Disc(Vector3.zero, Vector3.up, fr * 0.14f, 10, Iron);
        return With(s, "air unit", (fan, hub + Vector3.up * 0.01f, "spin y"));
    }

    static void Planter(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, boxH = h * 0.55f;
        Color box = Dk(c, 0.62f);
        s.Chamfer(new Vector3(0f, b + boxH * 0.5f, 0f), new Vector3(w, boxH, d), 0.02f, box);
        for (int i = 0; i < 3; i++) s.Box(new Vector3(0f, b + boxH * (0.2f + 0.3f * i), d * 0.502f), new Vector3(w * 0.96f, 0.012f, 0.004f), Dk(box, 0.8f));
        s.Box(new Vector3(0f, b + boxH + 0.005f, 0f), new Vector3(w * 0.94f, 0.012f, d * 0.92f), Soil);
        int n = Mathf.Max(3, Mathf.RoundToInt(w / 0.35f));
        for (int i = 0; i < n; i++)
        {
            float x = -w * 0.5f + w * (i + 0.5f) / n;
            float bh = (h - boxH) * (0.75f + 0.25f * (i % 2));
            s.Ball(new Vector3(x, b + boxH + bh * 0.5f, 0f), new Vector3(w / n * 0.48f, bh * 0.5f, d * 0.4f), i % 2 == 0 ? c : Dk(c, 0.82f));
            s.Ball(new Vector3(x + 0.04f, b + boxH + bh * 0.85f, d * 0.2f), Vector3.one * 0.025f, new Color(0.98f, 0.85f, 0.25f));
        }
    }

    static void Trolley(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f, deck = b + 0.14f;
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
            {
                Vector3 wc = new Vector3(sx * (w * 0.5f - 0.08f), b + 0.05f, sz * (d * 0.5f - 0.08f));
                s.Prism(wc - Vector3.right * 0.02f, Quaternion.Euler(0f, 0f, 90f), 0.05f, 0.05f, 0.04f, 10, Coal, Coal);
            }
        s.Chamfer(new Vector3(0f, deck, 0f), new Vector3(w, 0.06f, d), 0.01f, c);
        s.Chamfer(new Vector3(0f, b + h * 0.55f, 0f), new Vector3(w * 0.96f, 0.04f, d * 0.96f), 0.01f, Lt(c, 0.1f));
        for (int sz = -1; sz <= 1; sz += 2)
        {
            s.Bar(new Vector3(-w * 0.46f, deck, sz * d * 0.42f), new Vector3(-w * 0.46f, h * 0.5f - 0.02f, sz * d * 0.42f), 0.018f, 0.018f, 8, c);
            s.Bar(new Vector3(w * 0.46f, deck, sz * d * 0.42f), new Vector3(w * 0.46f, b + h * 0.55f, sz * d * 0.42f), 0.016f, 0.016f, 8, c);
        }
        s.Bar(new Vector3(-w * 0.46f, h * 0.5f - 0.02f, -d * 0.42f), new Vector3(-w * 0.46f, h * 0.5f - 0.02f, d * 0.42f), 0.02f, 0.02f, 8, Coal);
    }

    static void Sack(TifaShapes s, float w, float h, float d, Color c)
    {
        s.Orb(new Vector3(0f, -h * 0.1f, 0f), new Vector3(w * 0.48f, h * 0.4f, d * 0.46f), 10, 6, c, 0f, -90f, 90f, false, Dk(c, 0.92f));
        s.Prism(new Vector3(0f, h * 0.22f, 0f), w * 0.18f, w * 0.1f, h * 0.18f, 8, Dk(c, 0.9f));
        s.Ring(new Vector3(0f, h * 0.3f, 0f), Quaternion.identity, w * 0.1f, w * 0.14f, 0.02f, 8, Wood);
        s.Box(new Vector3(0f, -h * 0.05f, d * 0.44f), new Vector3(w * 0.3f, h * 0.2f, 0.01f), Dk(c, 0.65f));
    }

    static void Basket(TifaShapes s, float w, float h, float d, Color c)
    {
        float b = -h * 0.5f;
        s.Taper(new Vector3(0f, b, 0f), new Vector2(w * 0.42f, d * 0.42f), new Vector2(w * 0.5f, d * 0.5f), h * 0.9f, Quaternion.identity, c, Dk(c, 0.5f));
        for (int i = 0; i < 4; i++)
        {
            float y = b + h * (0.15f + 0.2f * i), k = 0.42f + 0.08f * (0.15f + 0.2f * i) / 0.9f;
            s.Box(new Vector3(0f, y, d * k + 0.006f), new Vector3(w * k * 2f, 0.02f, 0.01f), Dk(c, 0.75f));
            s.Box(new Vector3(0f, y, -d * k - 0.006f), new Vector3(w * k * 2f, 0.02f, 0.01f), Dk(c, 0.75f));
        }
        s.Orb(new Vector3(-w * 0.1f, b + h * 0.86f, 0f), new Vector3(w * 0.3f, h * 0.12f, d * 0.3f), 8, 3, Paper, 0f, -30f, 90f, true);
        s.Orb(new Vector3(w * 0.16f, b + h * 0.88f, d * 0.08f), new Vector3(w * 0.2f, h * 0.1f, d * 0.22f), 8, 3, new Color(0.85f, 0.35f, 0.35f), 0f, -30f, 90f, true);
    }

    static void Flat(TifaShapes s, string name, float w, float h, float d, Color c)
    {
        if (name == "cushion")
        {
            s.Chamfer(Vector3.zero, new Vector3(w, h * 1.6f, d), h * 0.7f, c);
            s.Disc(new Vector3(0f, h * 0.82f, 0f), Vector3.up, 0.03f, 8, Dk(c, 0.7f));
            return;
        }
        if (name == "play mat")
        {
            int n = 4;
            for (int i = 0; i < n; i++)
                for (int j = 0; j < n; j++)
                    s.Box(new Vector3(-w * 0.5f + w * (i + 0.5f) / n, 0f, -d * 0.5f + d * (j + 0.5f) / n), new Vector3(w / n * 0.98f, h * 0.6f, d / n * 0.98f), (i + j) % 2 == 0 ? c : Lt(c, 0.3f));
            return;
        }
        s.Chamfer(new Vector3(0f, -h * 0.15f, 0f), new Vector3(w, h * 0.5f, d), h * 0.2f, c);
        if (name == "rug")
        {
            Color border = Dk(c, 0.66f);
            s.Box(new Vector3(0f, h * 0.12f, d * 0.42f), new Vector3(w * 0.92f, 0.006f, d * 0.05f), border);
            s.Box(new Vector3(0f, h * 0.12f, -d * 0.42f), new Vector3(w * 0.92f, 0.006f, d * 0.05f), border);
            s.Box(new Vector3(w * 0.44f, h * 0.12f, 0f), new Vector3(w * 0.04f, 0.006f, d * 0.8f), border);
            s.Box(new Vector3(-w * 0.44f, h * 0.12f, 0f), new Vector3(w * 0.04f, 0.006f, d * 0.8f), border);
            s.Box(new Vector3(0f, h * 0.12f, 0f), new Vector3(w * 0.3f, 0.006f, d * 0.3f), Quaternion.Euler(0f, 45f, 0f), Lt(c, 0.25f));
            for (int i = 0; i < 9; i++)
                for (int sx = -1; sx <= 1; sx += 2)
                    s.Box(new Vector3(sx * (w * 0.5f - 0.01f), -h * 0.3f, -d * 0.4f + i * d * 0.1f), new Vector3(0.04f, 0.005f, 0.012f), Paper);
        }
        else
        {
            for (int i = 1; i < 3; i++) s.Box(new Vector3(-w * 0.5f + w * i / 3f, h * 0.11f, 0f), new Vector3(0.012f, 0.004f, d * 0.96f), Dk(c, 0.7f));
        }
    }

    // ------------------------------------------------------------ uprights

    static Part[] Plant(TifaShapes s, float w, float h, Color c)
    {
        // A dark pot low down and a full head of broad leaves filling the plant's room above it, so
        // the leaves' green is what shows from every side and from her eyes' height (Quest 10: the
        // q15 plants read "the orange figure", their terracotta pot and the floor seen between thin
        // blades outvoting the leaves).
        float b = -h * 0.5f, potH = h * 0.24f;
        Color pot = new Color(0.2f, 0.19f, 0.19f);
        s.Prism(new Vector3(0f, b, 0f), w * 0.27f, w * 0.34f, potH, 10, pot, Soil);
        s.Ring(new Vector3(0f, b + potH - 0.015f, 0f), Quaternion.identity, w * 0.31f, w * 0.37f, 0.03f, 10, Dk(pot, 0.8f));
        var leaves = new TifaShapes();
        float rise = h - potH;
        Color deep = Dk(c, 0.82f), light = Lt(c, 0.14f);
        // The bush: a round head of leaves from just over the pot to near the top.
        leaves.Ball(new Vector3(0f, rise * 0.5f, 0f), new Vector3(w * 0.42f, rise * 0.42f, w * 0.42f), deep);
        // Broad leaves all round it: a lower ring leaning out, an upper ring higher and more upright.
        for (int i = 0; i < 14; i++)
        {
            bool upper = i >= 7;
            float a = (upper ? 25f : 0f) + (i % 7) * (360f / 7f) + (i % 2) * 9f;
            float tilt = upper ? 18f + (i % 3) * 7f : 30f + (i % 3) * 8f;
            Quaternion q = Quaternion.Euler(0f, a, 0f) * Quaternion.Euler(tilt, 0f, 0f);
            float len = rise * (upper ? 0.28f : 0.3f);
            Vector3 root = new Vector3(0f, rise * (upper ? 0.46f : 0.16f), 0f);
            leaves.Orb(root + q * new Vector3(0f, len, 0f), new Vector3(w * 0.17f, len, w * 0.05f), 6, 4, i % 2 == 0 ? c : light, 0f, -90f, 90f, false, null, q);
        }
        return With(s, "plant", (leaves, new Vector3(0f, b + potH, 0f), "sway"));
    }

    static void PostBox(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.46f;
        s.Prism(new Vector3(0f, b, 0f), r * 1.05f, r * 1.05f, 0.08f, 16, Coal);
        s.Prism(new Vector3(0f, b + 0.08f, 0f), r, r, h - 0.08f - r * 0.6f, 16, c, c, 0f, 0f, false, false);
        s.Orb(new Vector3(0f, h * 0.5f - r * 0.6f, 0f), new Vector3(r * 1.06f, r * 0.6f, r * 1.06f), 16, 3, c, 0f, 0f, 90f, true);
        s.Ring(new Vector3(0f, h * 0.5f - r * 0.6f, 0f), Quaternion.identity, r * 0.98f, r * 1.1f, 0.03f, 16, Dk(c, 0.8f));
        s.Box(new Vector3(0f, h * 0.18f, r * 0.99f), new Vector3(r * 0.9f, 0.04f, 0.02f), Coal);
        s.Box(new Vector3(0f, h * 0.02f, r * 0.99f), new Vector3(r * 0.5f, 0.1f, 0.01f), Paper);
    }

    static void Lamp(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Prism(new Vector3(0f, b, 0f), r * 0.9f, r * 0.8f, 0.04f, 14, Coal);
        s.Bar(new Vector3(0f, b + 0.04f, 0f), new Vector3(0f, b + 0.14f, 0f), 0.02f, 0.02f, 8, Coal);
        // A tall paper lantern on a short stem, its paper lit from inside.
        float lo = b + 0.14f, hi = h * 0.5f - 0.02f;
        s.Prism(new Vector3(0f, lo, 0f), r * 0.92f, r * 0.92f, hi - lo, 14, c, Lt(c, 0.4f), 0.35f);
        for (int i = 0; i < 5; i++) s.Ring(new Vector3(0f, lo + (hi - lo) * i / 4f, 0f), Quaternion.identity, r * 0.9f, r * 0.97f, 0.012f, 14, Dk(c, 0.55f));
    }

    static void Bin(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Prism(new Vector3(0f, b, 0f), r * 0.88f, r, h * 0.9f, 14, c);
        s.Prism(new Vector3(0f, b + h * 0.9f, 0f), r * 1.02f, r * 0.9f, h * 0.07f, 14, Dk(c, 0.7f));
        s.Bar(new Vector3(-r * 0.3f, h * 0.5f - 0.015f, 0f), new Vector3(r * 0.3f, h * 0.5f - 0.015f, 0f), 0.012f, 0.012f, 6, Coal);
        s.Box(new Vector3(0f, b + 0.03f, r * 0.9f), new Vector3(r * 0.5f, 0.03f, 0.08f), Coal);
    }

    static void CoatStand(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        for (int i = 0; i < 4; i++)
        {
            Quaternion q = Quaternion.Euler(0f, i * 90f + 45f, 0f);
            s.Bar(new Vector3(0f, b + 0.06f, 0f), q * new Vector3(r, 0f, 0f) + new Vector3(0f, b + 0.02f, 0f), 0.02f, 0.015f, 6, c);
        }
        s.Bar(new Vector3(0f, b + 0.04f, 0f), new Vector3(0f, h * 0.5f - 0.05f, 0f), 0.025f, 0.02f, 8, c);
        s.Ball(new Vector3(0f, h * 0.5f - 0.035f, 0f), Vector3.one * 0.04f, Dk(c, 0.8f));
        for (int i = 0; i < 4; i++)
        {
            Quaternion q = Quaternion.Euler(0f, i * 90f, 0f);
            s.Bar(new Vector3(0f, h * 0.5f - 0.18f, 0f), q * new Vector3(r * 0.6f, 0f, 0f) + new Vector3(0f, h * 0.5f - 0.1f, 0f), 0.012f, 0.01f, 6, Dk(c, 0.8f));
        }
        // A coat on one hook and a hat on the next.
        Color coat = new Color(0.55f, 0.36f, 0.2f);
        s.Taper(new Vector3(r * 0.32f, -h * 0.05f, 0.04f), new Vector2(r * 0.42f, r * 0.2f), new Vector2(r * 0.3f, r * 0.14f), h * 0.42f, Quaternion.identity, coat, Dk(coat, 0.8f));
        s.Orb(new Vector3(-r * 0.4f, h * 0.5f - 0.12f, 0f), new Vector3(r * 0.38f, 0.07f, r * 0.38f), 10, 3, Dk(coat, 0.6f), 0f, 0f, 90f, true);
        s.Ring(new Vector3(-r * 0.4f, h * 0.5f - 0.12f, 0f), Quaternion.identity, r * 0.36f, r * 0.55f, 0.012f, 10, Dk(coat, 0.6f));
    }

    static void Easel(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Bar(new Vector3(-r * 0.8f, b, r * 0.4f), new Vector3(0f, h * 0.5f - 0.02f, r * 0.15f), 0.022f, 0.018f, 6, c);
        s.Bar(new Vector3(r * 0.8f, b, r * 0.4f), new Vector3(0f, h * 0.5f - 0.02f, r * 0.15f), 0.022f, 0.018f, 6, c);
        s.Bar(new Vector3(0f, b, -r * 0.8f), new Vector3(0f, h * 0.5f - 0.06f, r * 0.1f), 0.02f, 0.016f, 6, c);
        float ty = b + h * 0.38f;
        s.Box(new Vector3(0f, ty, r * 0.38f), new Vector3(r * 1.5f, 0.03f, 0.08f), Dk(c, 0.85f));
        // The canvas: a sunset over hills, in earth colours.
        Vector3 cc = new Vector3(0f, ty + h * 0.2f, r * 0.33f);
        float cw = r * 1.4f, ch = h * 0.36f;
        var lean = Quaternion.Euler(-8f, 0f, 0f);
        s.Box(cc, new Vector3(cw, ch, 0.02f), lean, new Color(0.62f, 0.4f, 0.2f));
        s.Box(cc + lean * new Vector3(0f, -ch * 0.22f, 0.012f), new Vector3(cw * 0.96f, ch * 0.5f, 0.004f), lean, new Color(0.4f, 0.24f, 0.1f));
        s.Disc(cc + lean * new Vector3(cw * 0.18f, ch * 0.18f, 0.012f), lean * Vector3.forward, ch * 0.12f, 12, new Color(0.85f, 0.5f, 0.15f));
    }

    static void Statue(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.46f, plinth = h * 0.28f;
        Color stone = Dk(c, 0.9f);
        s.Chamfer(new Vector3(0f, b + plinth * 0.5f, 0f), new Vector3(r * 1.5f, plinth, r * 1.5f), 0.02f, stone);
        float fig = h - plinth, y0 = b + plinth;
        // An abstract figure: a robe to the ground, arms folded, a head with no face.
        s.Taper(new Vector3(0f, y0, 0f), new Vector2(r * 0.6f, r * 0.45f), new Vector2(r * 0.42f, r * 0.3f), fig * 0.62f, Quaternion.identity, c, c);
        s.Taper(new Vector3(0f, y0 + fig * 0.62f, 0f), new Vector2(r * 0.42f, r * 0.3f), new Vector2(r * 0.56f, r * 0.32f), fig * 0.18f, Quaternion.identity, c, c);
        s.Bar(new Vector3(-r * 0.5f, y0 + fig * 0.74f, 0.0f), new Vector3(r * 0.1f, y0 + fig * 0.6f, r * 0.34f), r * 0.11f, r * 0.1f, 6, Lt(c, 0.06f));
        s.Bar(new Vector3(r * 0.5f, y0 + fig * 0.74f, 0.0f), new Vector3(-r * 0.1f, y0 + fig * 0.62f, r * 0.34f), r * 0.11f, r * 0.1f, 6, Lt(c, 0.06f));
        s.Prism(new Vector3(0f, y0 + fig * 0.8f, 0f), r * 0.12f, r * 0.1f, fig * 0.04f, 6, c);
        s.Ball(new Vector3(0f, y0 + fig * 0.91f, 0f), new Vector3(r * 0.24f, fig * 0.08f, r * 0.27f), c);
    }

    static void Sculpture(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.46f;
        s.Chamfer(new Vector3(0f, b + 0.07f, 0f), new Vector3(r * 1.6f, 0.14f, r * 1.6f), 0.02f, Iron);
        int n = 6;
        float step = (h - 0.14f - r) / n;
        for (int i = 0; i < n; i++)
        {
            float k = 1f - 0.08f * i;
            s.Chamfer(new Vector3(Mathf.Sin(i * 0.9f) * r * 0.15f, b + 0.14f + step * (i + 0.5f), 0f), new Vector3(r * 1.2f * k, step * 0.9f, r * 0.7f * k), 0.03f, Quaternion.Euler(0f, i * 24f, (i % 2 == 0 ? 6f : -6f)), i % 2 == 0 ? c : Dk(c, 0.85f));
        }
        s.Ball(new Vector3(0f, h * 0.5f - r * 0.5f, 0f), Vector3.one * r * 0.5f, Lt(c, 0.1f), 0f, true);
    }

    static Part[] Rack(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, rw = Mathf.Min(w * 0.8f, 0.6f), rd = Mathf.Min(w * 0.8f, 0.6f), fz = rd * 0.5f;
        s.Chamfer(new Vector3(0f, 0f, 0f), new Vector3(rw, h, rd), 0.02f, c);
        var leds = new TifaShapes();
        int units = Mathf.Clamp(Mathf.RoundToInt((h - 0.2f) / 0.13f), 4, 16);
        float uh = (h - 0.2f) / units;
        for (int i = 0; i < units; i++)
        {
            float y = b + 0.1f + uh * (i + 0.5f);
            s.Box(new Vector3(0f, y, fz + 0.004f), new Vector3(rw * 0.88f, uh * 0.82f, 0.01f), new Color(0.2f, 0.21f, 0.24f));
            for (int k = 0; k < 6; k++) s.Box(new Vector3(-rw * 0.1f + k * rw * 0.07f, y, fz + 0.01f), new Vector3(rw * 0.05f, uh * 0.4f, 0.004f), Coal);
            leds.Box(new Vector3(-rw * 0.36f, y, 0f), new Vector3(0.015f, 0.015f, 0.006f), i % 3 == 0 ? new Color(0.3f, 0.6f, 1f) : new Color(0.3f, 1f, 0.45f), 1f);
            if (i % 2 == 0) leds.Box(new Vector3(-rw * 0.3f, y, 0f), new Vector3(0.015f, 0.015f, 0.006f), new Color(1f, 0.75f, 0.2f), 1f);
        }
        return With(s, "server rack", (leds, new Vector3(0f, 0f, fz + 0.012f), "blink"));
    }

    static void Stool(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Prism(new Vector3(0f, b, 0f), r * 0.8f, r * 0.7f, h * 0.8f, 12, Dk(c, 0.7f));
        s.Ring(new Vector3(0f, b + h * 0.3f, 0f), Quaternion.identity, r * 0.72f, r * 0.82f, 0.02f, 12, Coal);
        s.Orb(new Vector3(0f, b + h * 0.8f, 0f), new Vector3(r, h * 0.2f, r), 12, 3, c, 0f, -30f, 90f, true);
    }

    static void Barrel(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Prism(new Vector3(0f, b, 0f), r, r, h, 16, c, Dk(c, 0.85f));
        for (int i = 0; i < 3; i++) s.Ring(new Vector3(0f, b + 0.04f + i * (h - 0.08f) / 2f, 0f), Quaternion.identity, r * 0.98f, r * 1.04f, 0.035f, 16, Dk(c, 0.72f));
        s.Disc(new Vector3(r * 0.45f, h * 0.5f + 0.004f, 0f), Vector3.up, r * 0.13f, 8, Iron);
        s.Box(new Vector3(0f, 0f, r * 0.99f), new Vector3(r * 0.7f, h * 0.18f, 0.01f), Paper);
    }

    static void Cone(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.48f;
        s.Box(new Vector3(0f, b + 0.02f, 0f), new Vector3(r * 1.9f, 0.04f, r * 1.9f), Coal);
        s.Prism(new Vector3(0f, b + 0.04f, 0f), r * 0.85f, r * 0.12f, h - 0.04f, 12, c);
        for (int i = 0; i < 2; i++)
        {
            float y0 = b + 0.04f + (h - 0.04f) * (0.32f + 0.26f * i), y1 = y0 + (h - 0.04f) * 0.1f;
            float r0 = Mathf.Lerp(r * 0.85f, r * 0.12f, (y0 - b - 0.04f) / (h - 0.04f)) * 1.02f, r1 = Mathf.Lerp(r * 0.85f, r * 0.12f, (y1 - b - 0.04f) / (h - 0.04f)) * 1.02f;
            s.Prism(new Vector3(0f, y0, 0f), r0, r1, y1 - y0, 12, Paper, Paper, 0f, 0f, false, false);
        }
    }

    static void Boiler(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.46f;
        s.Prism(new Vector3(0f, b, 0f), r * 1.04f, r * 1.04f, 0.1f, 18, Iron);
        s.Prism(new Vector3(0f, b + 0.1f, 0f), r, r, h - 0.1f - r * 0.4f, 18, c, c, 0f, 0f, false, false);
        s.Orb(new Vector3(0f, h * 0.5f - r * 0.4f, 0f), new Vector3(r, r * 0.4f, r), 18, 3, c, 0f, 0f, 90f, true);
        for (int i = 0; i < 2; i++) s.Ring(new Vector3(0f, b + 0.4f + i * (h - 0.8f), 0f), Quaternion.identity, r * 0.99f, r * 1.04f, 0.04f, 18, Dk(c, 0.75f));
        Color copper = new Color(0.75f, 0.45f, 0.22f);
        s.Bar(new Vector3(r * 0.7f, b + 0.25f, r * 0.75f), new Vector3(r * 0.7f, h * 0.5f - 0.1f, r * 0.75f), 0.035f, 0.035f, 8, copper);
        s.Bar(new Vector3(-r * 0.5f, b + 0.25f, r * 0.9f), new Vector3(-r * 0.5f, h * 0.2f, r * 0.9f), 0.03f, 0.03f, 8, copper);
        Vector3 g = new Vector3(0f, h * 0.1f, r * 1.0f);
        s.Disc(g, Vector3.forward, 0.08f, 14, Paper);
        s.Ring(g + Vector3.forward * 0.006f, Quaternion.Euler(90f, 0f, 0f), 0.075f, 0.09f, 0.012f, 14, Coal);
        s.Box(g + new Vector3(0.02f, 0.02f, 0.008f), new Vector3(0.008f, 0.07f, 0.002f), Quaternion.Euler(0f, 0f, -30f), new Color(0.9f, 0.15f, 0.1f));
        s.Box(new Vector3(0f, b + 0.3f, r * 0.98f), new Vector3(r * 0.5f, 0.14f, 0.02f), Ember, 1f);
    }

    static void Tank(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.46f;
        s.Prism(new Vector3(0f, b, 0f), r, r, h - 0.06f, 18, c, Dk(c, 0.9f));
        for (int i = 0; i < 4; i++) s.Ring(new Vector3(0f, b + 0.2f + i * (h - 0.4f) / 3f, 0f), Quaternion.identity, r * 0.99f, r * 1.04f, 0.04f, 18, Dk(c, 0.78f));
        s.Prism(new Vector3(0f, h * 0.5f - 0.06f, 0f), r * 0.3f, r * 0.28f, 0.06f, 10, Dk(c, 0.7f));
        for (int sx = -1; sx <= 1; sx += 2)
            s.Bar(new Vector3(sx * 0.12f, b, r * 1.02f), new Vector3(sx * 0.12f, h * 0.5f - 0.1f, r * 1.02f), 0.015f, 0.015f, 6, Iron);
        for (int i = 0; i < 8; i++)
            s.Bar(new Vector3(-0.12f, b + 0.2f + i * (h - 0.4f) / 7f, r * 1.02f), new Vector3(0.12f, b + 0.2f + i * (h - 0.4f) / 7f, r * 1.02f), 0.01f, 0.01f, 6, Iron);
    }

    static void StairsPost(TifaShapes s, float w, float h, Color c)
    {
        float b = -h * 0.5f, r = w * 0.4f;
        s.Chamfer(new Vector3(0f, b + 0.05f, 0f), new Vector3(r * 2.2f, 0.1f, r * 2.2f), 0.015f, Dk(c, 0.8f));
        s.Chamfer(new Vector3(0f, 0f, 0f), new Vector3(r * 1.6f, h - 0.1f, r * 1.6f), 0.02f, c);
        s.Chamfer(new Vector3(0f, h * 0.5f - 0.04f, 0f), new Vector3(r * 2.1f, 0.08f, r * 2.1f), 0.02f, Dk(c, 0.75f));
        // A sign on every side: a white arrow up and one down on a dark plate.
        for (int side = 0; side < 4; side++)
        {
            Quaternion q = Quaternion.Euler(0f, side * 90f, 0f);
            Vector3 p = q * new Vector3(0f, h * 0.18f, r * 0.8f + 0.006f), n = q * Vector3.forward, rt = q * Vector3.right;
            s.Box(p, q * new Vector3(r * 1.3f, 0.3f, 0.01f), Coal);
            s.Triangle(p + n * 0.008f + Vector3.up * 0.13f, p + n * 0.008f + Vector3.up * 0.04f - rt * 0.07f, p + n * 0.008f + Vector3.up * 0.04f + rt * 0.07f, n, Paper, 0.6f);
            s.Triangle(p + n * 0.008f - Vector3.up * 0.13f, p + n * 0.008f - Vector3.up * 0.04f + rt * 0.07f, p + n * 0.008f - Vector3.up * 0.04f - rt * 0.07f, n, Paper, 0.6f);
        }
    }

    // --------------------------------------------------------------- round

    static void Ball(TifaShapes s, float w, Color c, bool seam)
    {
        float r = w * 0.5f;
        s.Ball(Vector3.zero, Vector3.one * r, c, 0f, true, seam ? (Color?)Paper : null, 0.12f);
        s.Disc(new Vector3(0f, r * 0.995f, 0f), Vector3.up, r * 0.06f, 6, Dk(c, 0.6f));
    }

    static void Vase(TifaShapes s, float w, Color c)
    {
        float r = w * 0.5f;
        s.Orb(new Vector3(0f, -r * 0.1f, 0f), new Vector3(r * 0.92f, r * 0.82f, r * 0.92f), 14, 7, c, 0f, -90f, 70f, false);
        s.Prism(new Vector3(0f, r * 0.62f, 0f), r * 0.36f, r * 0.3f, r * 0.24f, 14, c, Dk(c, 0.4f), 0f, 0f, true, false);
        s.Ring(new Vector3(0f, r * 0.86f, 0f), Quaternion.identity, r * 0.28f, r * 0.4f, 0.02f, 14, Lt(c, 0.15f));
        s.Disc(new Vector3(-r * 0.4f, r * 0.2f, r * 0.72f), new Vector3(-0.4f, 0.3f, 0.86f), r * 0.1f, 8, Color.white, 0.7f);
    }

    static void PaintPot(TifaShapes s, float w, Color c)
    {
        float r = w * 0.45f, ht = w * 0.66f, b = -ht * 0.5f;
        s.Prism(new Vector3(0f, b, 0f), r, r, ht, 14, Steel, Steel, 0f, 0f, false, true);
        s.Prism(new Vector3(0f, b + ht * 0.2f, 0f), r * 1.01f, r * 1.01f, ht * 0.62f, 14, c, c, 0f, 0f, false, false);
        s.Ring(new Vector3(0f, b + ht, 0f), Quaternion.identity, r * 0.9f, r * 1.02f, 0.012f, 14, Steel);
        s.Disc(new Vector3(0f, b + ht - 0.01f, 0f), Vector3.up, r * 0.9f, 14, Lt(c, 0.1f));
        s.Orb(new Vector3(r * 0.95f, b + ht * 0.86f, 0f), new Vector3(0.02f, 0.05f, 0.03f), 6, 3, c);
    }

    static void Flask(TifaShapes s, float w, Color c)
    {
        float r = w * 0.5f;
        s.Ball(new Vector3(0f, -r * 0.18f, 0f), Vector3.one * r * 0.78f, c, 0.25f, true);
        s.Bar(new Vector3(0f, r * 0.45f, 0f), new Vector3(0f, r * 0.92f, 0f), r * 0.2f, r * 0.18f, 10, new Color(0.82f, 0.88f, 0.92f));
        s.Prism(new Vector3(0f, r * 0.86f, 0f), r * 0.17f, r * 0.21f, r * 0.12f, 10, Wood);
    }

    static void Kettlebell(TifaShapes s, float w, Color c)
    {
        float r = w * 0.5f;
        s.Orb(new Vector3(0f, -r * 0.2f, 0f), new Vector3(r * 0.86f, r * 0.76f, r * 0.86f), 12, 6, c, 0f, -70f, 90f, true);
        s.Bar(new Vector3(-r * 0.45f, r * 0.35f, 0f), new Vector3(-r * 0.4f, r * 0.85f, 0f), r * 0.1f, r * 0.1f, 8, c);
        s.Bar(new Vector3(r * 0.45f, r * 0.35f, 0f), new Vector3(r * 0.4f, r * 0.85f, 0f), r * 0.1f, r * 0.1f, 8, c);
        s.Bar(new Vector3(-r * 0.42f, r * 0.85f, 0f), new Vector3(r * 0.42f, r * 0.85f, 0f), r * 0.1f, r * 0.1f, 8, c);
        s.Disc(new Vector3(0f, -r * 0.1f, r * 0.85f), Vector3.forward, r * 0.2f, 8, Steel);
    }

    static Part[] Pigeon(TifaShapes s, float w, Color c)
    {
        float r = w * 0.5f;
        Color wing = Dk(c, 0.8f);
        s.Orb(new Vector3(0f, -r * 0.1f, -r * 0.05f), new Vector3(r * 0.5f, r * 0.45f, r * 0.75f), 8, 5, c);
        for (int sx = -1; sx <= 1; sx += 2)
            s.Orb(new Vector3(sx * r * 0.42f, -r * 0.02f, -r * 0.15f), new Vector3(r * 0.14f, r * 0.3f, r * 0.62f), 6, 4, wing, 0f, -90f, 90f, false, Dk(c, 0.6f));
        s.Taper(new Vector3(0f, -r * 0.15f, -r * 0.7f), new Vector2(r * 0.18f, r * 0.05f), new Vector2(r * 0.3f, r * 0.04f), r * 0.3f, Quaternion.Euler(-70f, 0f, 0f), Dk(c, 0.55f), Dk(c, 0.55f));
        Color foot = new Color(0.85f, 0.45f, 0.45f);
        for (int sx = -1; sx <= 1; sx += 2) s.Bar(new Vector3(sx * r * 0.15f, -r * 0.5f, 0f), new Vector3(sx * r * 0.15f, -r * 0.98f, r * 0.05f), 0.006f, 0.006f, 4, foot);
        var head = new TifaShapes();
        head.Ball(new Vector3(0f, r * 0.2f, r * 0.14f), new Vector3(r * 0.28f, r * 0.28f, r * 0.3f), Dk(c, 0.92f));
        head.Ring(new Vector3(0f, r * 0.02f, r * 0.08f), Quaternion.Euler(-30f, 0f, 0f), r * 0.2f, r * 0.31f, r * 0.12f, 8, new Color(0.35f, 0.6f, 0.45f));
        head.Prism(new Vector3(0f, r * 0.2f, r * 0.42f), Quaternion.Euler(90f, 0f, 0f), r * 0.07f, 0f, r * 0.2f, 5, new Color(0.3f, 0.3f, 0.32f), new Color(0.3f, 0.3f, 0.32f));
        for (int sx = -1; sx <= 1; sx += 2) head.Disc(new Vector3(sx * r * 0.2f, r * 0.27f, r * 0.26f), new Vector3(sx, 0.1f, 0.5f), r * 0.05f, 6, new Color(1f, 0.55f, 0.15f), 0.6f);
        return With(s, "pigeon", (head, new Vector3(0f, r * 0.28f, r * 0.42f), "peck"));
    }

    // ---------------------------------------------------------- people

    public class Style
    {
        public float height = 1.75f, build = 1f;
        public bool child, tifa, longSleeves;
        public int hair;              // 0 short, 1 bob, 2 ponytail, 3 bun, 4 long, 5 buzz, 6 pigtails
        public Color skin, hairColour, shirt, pants, shoes, iris, jacket;
        public bool hasJacket;
        public float blinkEvery = 4f, walkStyle = 1f;
    }

    static uint Hash(string s)
    {
        uint h = 2166136261u;
        foreach (char ch in s ?? "") { h ^= ch; h *= 16777619u; }
        return h;
    }

    static readonly Color[] Skins =
    {
        new Color(0.98f, 0.84f, 0.72f), new Color(0.93f, 0.75f, 0.6f), new Color(0.82f, 0.62f, 0.46f),
        new Color(0.66f, 0.46f, 0.32f), new Color(0.5f, 0.33f, 0.22f), new Color(0.38f, 0.25f, 0.17f)
    };
    static readonly Color[] Hairs =
    {
        new Color(0.12f, 0.09f, 0.07f), new Color(0.32f, 0.2f, 0.11f), new Color(0.55f, 0.36f, 0.18f),
        new Color(0.85f, 0.7f, 0.4f), new Color(0.6f, 0.6f, 0.62f), new Color(0.2f, 0.14f, 0.1f)
    };
    static readonly Color[] Pants =
    {
        new Color(0.16f, 0.22f, 0.38f), new Color(0.22f, 0.22f, 0.24f), new Color(0.55f, 0.48f, 0.34f),
        new Color(0.1f, 0.1f, 0.12f), new Color(0.3f, 0.36f, 0.3f)
    };
    static readonly Color[] Irises = { new Color(0.32f, 0.2f, 0.1f), new Color(0.25f, 0.45f, 0.75f), new Color(0.3f, 0.5f, 0.3f), new Color(0.18f, 0.12f, 0.08f) };

    public static Style PersonStyle(string name, bool child, float tall, string sex, string shirt, string role)
    {
        uint h = Hash(name);
        var st = new Style
        {
            height = tall,
            child = child,
            build = child ? 0.9f : (sex == "male" ? 1.06f : 0.95f),
            skin = Skins[h % (uint)Skins.Length],
            hairColour = Hairs[(h / 7u) % (uint)Hairs.Length],
            shirt = Colour(shirt),
            pants = Pants[(h / 13u) % (uint)Pants.Length],
            shoes = (h / 17u) % 2u == 0u ? new Color(0.15f, 0.12f, 0.1f) : new Color(0.9f, 0.9f, 0.92f),
            iris = Irises[(h / 19u) % (uint)Irises.Length],
            longSleeves = (h / 23u) % 2u == 0u,
            blinkEvery = 3f + ((h / 29u) % 30u) / 10f,
            walkStyle = 0.9f + ((h / 31u) % 20u) / 100f,
        };
        if (child) st.hair = sex == "female" ? 6 : 0;
        else if (sex == "female") st.hair = new[] { 1, 2, 3, 4 }[(h / 37u) % 4u];
        else st.hair = new[] { 0, 5, 0, 2 }[(h / 37u) % 4u];
        if (role == "authority") { st.hasJacket = true; st.jacket = new Color(0.12f, 0.17f, 0.34f); st.longSleeves = true; }
        return st;
    }

    /// <summary>Her own look: an original design, not anyone else's character.</summary>
    public static Style TifaStyle(float height) => new Style
    {
        height = height, build = 0.96f, tifa = true, hair = 1, longSleeves = true, hasJacket = true,
        skin = new Color(0.97f, 0.82f, 0.7f), hairColour = new Color(0.72f, 0.35f, 0.15f),
        shirt = new Color(0.86f, 0.87f, 0.9f), jacket = new Color(0.1f, 0.55f, 0.56f),
        pants = new Color(0.22f, 0.23f, 0.27f), shoes = new Color(0.38f, 0.23f, 0.12f),
        iris = new Color(0.12f, 0.62f, 0.56f), blinkEvery = 3.6f, walkStyle = 1f,
    };

    /// <summary>The jointed body's parts, for TifaLook to move.</summary>
    public class Rig
    {
        public Transform body, torso, head, eyes, armL, foreL, armR, foreR, legL, shinL, legR, shinR;
        public Renderer battery;
        public float hipY, height;
        /// <summary>The feet line in the look's own frame (below its origin, the body's centre).</summary>
        public float feet;
    }

    public static void DressPerson(GameObject person, string name, bool child, float tall, string sex, string shirt, string role)
    {
        var mat = Toon;
        if (mat == null) return;
        var r = person.GetComponent<Renderer>();
        if (r != null) r.enabled = false;
        var st = PersonStyle(name, child, tall, sex, shirt, role);
        var look = LookRoot(person.transform, 0);
        var rig = BuildBody(look, st, -tall * 0.5f, mat, 0);
        person.AddComponent<TifaLook>().Bind(rig, st, person.GetComponent<TifaEntity>(), null, Hash(name));
        PeopleDressed++;
    }

    public static void DressTifa(GameObject tifa)
    {
        var mat = Toon;
        if (mat == null || tifa == null) return;
        var r = tifa.GetComponent<Renderer>();
        if (r != null) r.enabled = false;
        var agent = tifa.GetComponent<NavMeshAgent>();
        float feet = -(agent != null ? agent.baseOffset : 1f);
        var eyes = tifa.GetComponent<TifaEyes>();
        float eyeY = eyes != null && eyes.eye != null ? eyes.eye.transform.localPosition.y : (eyes != null ? eyes.eyeHeight : 0.9f);
        float tall = Mathf.Clamp((eyeY - feet) / 0.935f, 0.9f, 2.2f);
        var st = TifaStyle(tall);
        var look = LookRoot(tifa.transform, SelfLayer);
        var rig = BuildBody(look, st, feet, mat, SelfLayer);
        tifa.AddComponent<TifaLook>().Bind(rig, st, null, tifa.GetComponent<TifaClient>(), 7u);
        TifaLook.Her = tifa.transform;
        Debug.Log($"Tifa art: her own look, {tall:F2} m tall (her eyes {eyeY - feet:F2} m over her feet)");
    }

    static Transform Joint(Transform parent, string name, Vector3 at, Mesh mesh, Material mat, int layer)
    {
        var go = PartObject(parent, name, mesh, mat, layer);
        go.transform.localPosition = at;
        return go.transform;
    }

    static Rig BuildBody(Transform look, Style st, float feet, Material mat, int layer)
    {
        float H = st.height, B = st.build;
        bool kid = st.child;
        float hipY = H * (kid ? 0.46f : 0.5f), kneeY = H * (kid ? 0.25f : 0.27f), shoulderY = H * (kid ? 0.76f : 0.8f);
        float headH = H * (kid ? 0.17f : 0.13f), neckY = H - headH - H * 0.025f;
        float shoulderHalf = H * 0.115f * B, hipHalf = H * 0.085f * B, depth = H * 0.055f * B;
        float upper = H * 0.165f, fore = H * 0.15f;
        Color sleeve = st.hasJacket ? st.jacket : st.shirt;
        Color top = st.hasJacket ? st.jacket : st.shirt;
        var rig = new Rig { hipY = hipY, height = H, feet = feet };

        // The hips and the body's root, at hip height.
        var s = new TifaShapes();
        s.Chamfer(new Vector3(0f, 0f, 0f), new Vector3(hipHalf * 2.1f, H * 0.075f, depth * 1.9f), H * 0.012f, st.pants);
        s.Box(new Vector3(0f, H * 0.035f, 0f), new Vector3(hipHalf * 2.14f, H * 0.014f, depth * 1.95f), st.tifa ? new Color(0.3f, 0.2f, 0.12f) : Dk(st.pants, 0.6f));
        rig.body = Joint(look, "body", new Vector3(0f, feet + hipY, 0f), s.ToMesh("hips"), mat, layer);

        // The torso: waist to shoulders, its colour the shirt's (or the jacket's).
        s = new TifaShapes();
        float waist = H * 0.04f, chestH = shoulderY - hipY;
        s.Taper(new Vector3(0f, waist, 0f), new Vector2(hipHalf * 0.98f, depth * 0.9f), new Vector2(shoulderHalf * 0.86f, depth), chestH * 0.55f, Quaternion.identity, top, top, 0f, false);
        s.Chamfer(new Vector3(0f, waist + chestH * 0.55f + (chestH - waist - chestH * 0.55f) * 0.5f, 0f), new Vector3(shoulderHalf * 2f, chestH - waist - chestH * 0.55f + H * 0.02f, depth * 2.05f), H * 0.025f, top);
        float collarY = chestH + H * 0.005f;
        if (st.hasJacket)
        {
            s.Box(new Vector3(0f, collarY - H * 0.012f, depth * 0.55f), new Vector3(shoulderHalf * 0.5f, H * 0.03f, depth * 0.9f), st.shirt);
            s.Box(new Vector3(-shoulderHalf * 0.28f, collarY - H * 0.005f, depth * 0.3f), new Vector3(shoulderHalf * 0.42f, H * 0.035f, depth * 1.4f), Quaternion.Euler(0f, 0f, 18f), Dk(st.jacket, 0.72f));
            s.Box(new Vector3(shoulderHalf * 0.28f, collarY - H * 0.005f, depth * 0.3f), new Vector3(shoulderHalf * 0.42f, H * 0.035f, depth * 1.4f), Quaternion.Euler(0f, 0f, -18f), Dk(st.jacket, 0.72f));
            s.Box(new Vector3(0f, waist + chestH * 0.5f, depth * 1.03f), new Vector3(H * 0.006f, chestH * 0.85f, H * 0.004f), Dk(st.jacket, 0.6f));
            if (st.tifa) s.Box(new Vector3(shoulderHalf * 0.45f, waist + chestH * 0.62f, depth * 1.04f), new Vector3(shoulderHalf * 0.5f, chestH * 0.16f, H * 0.006f), Dk(st.jacket, 0.78f));
            else s.Box(new Vector3(-shoulderHalf * 0.5f, waist + chestH * 0.72f, depth * 1.04f), new Vector3(H * 0.02f, H * 0.02f, H * 0.004f), new Color(0.95f, 0.8f, 0.3f), 0.4f);
        }
        else s.Box(new Vector3(0f, collarY - H * 0.008f, 0f), new Vector3(shoulderHalf * 0.7f, H * 0.02f, depth * 1.6f), Dk(st.shirt, 0.82f));
        rig.torso = Joint(rig.body, "torso", Vector3.zero, s.ToMesh("torso"), mat, layer);
        if (st.tifa)
        {
            // Her battery's light, at the left of her chest: TifaLook gives it the battery's colour.
            var light = new TifaShapes();
            light.Disc(Vector3.zero, Vector3.forward, H * 0.018f, 12, Color.white, 1f);
            light.Ring(Vector3.forward * -0.002f, Quaternion.Euler(90f, 0f, 0f), H * 0.017f, H * 0.024f, 0.006f, 12, new Color(0.75f, 0.76f, 0.8f));
            var lt = Joint(rig.torso, "battery", new Vector3(-shoulderHalf * 0.45f, waist + chestH * 0.7f, depth * 1.06f), light.ToMesh("battery light"), mat, layer);
            rig.battery = lt.GetComponent<Renderer>();
        }

        // The head: on the neck, the drawn face apart (her own camera does not see it).
        s = new TifaShapes();
        float rY = headH * 0.5f, rX = rY * 0.8f, rZ = rY * 0.9f;
        Vector3 hc = new Vector3(0f, H * 0.025f + rY, 0f);
        s.Bar(new Vector3(0f, -H * 0.01f, 0f), new Vector3(0f, H * 0.04f, 0f), H * 0.03f, H * 0.028f, 8, st.skin);
        s.Orb(hc, new Vector3(rX, rY, rZ), 10, 6, st.skin);
        s.Prism(hc + new Vector3(0f, -rY * 0.2f, rZ * 0.88f), Quaternion.Euler(80f, 0f, 0f), rX * 0.12f, rX * 0.02f, rZ * 0.22f, 4, Dk(st.skin, 0.88f), Dk(st.skin, 0.88f));
        for (int sx = -1; sx <= 1; sx += 2) s.Orb(hc + new Vector3(sx * rX * 0.98f, -rY * 0.08f, 0f), new Vector3(rX * 0.12f, rY * 0.22f, rZ * 0.16f), 6, 3, Dk(st.skin, 0.9f));
        Hair(s, st, hc, rX, rY, rZ);
        if (st.tifa)
            for (int sx = -1; sx <= 1; sx += 2)
            {
                // Her ears are her microphones: a small silver disc each side with a teal light.
                s.Disc(hc + new Vector3(sx * rX * 1.1f, -rY * 0.05f, 0f), new Vector3(sx, 0f, 0f), rY * 0.16f, 10, new Color(0.78f, 0.8f, 0.84f), 0f, 0.02f);
                s.Disc(hc + new Vector3(sx * rX * 1.12f, -rY * 0.05f, 0f), new Vector3(sx, 0f, 0f), rY * 0.07f, 8, new Color(0.3f, 0.95f, 0.9f), 1f, 0.01f);
            }
        s.face = true;
        float mouthY = hc.y - rY * 0.5f;
        s.Box(new Vector3(0f, mouthY, SurfaceZ(0f, mouthY - hc.y, rX, rY, rZ) + 0.002f), new Vector3(rX * 0.36f, rY * 0.05f, 0.006f), new Color(0.6f, 0.22f, 0.22f));
        for (int sx = -1; sx <= 1; sx += 2)
        {
            float bx = sx * rX * 0.38f, by = hc.y + rY * 0.2f;
            s.Box(new Vector3(bx, by, SurfaceZ(bx, by - hc.y, rX, rY, rZ) + 0.003f), new Vector3(rX * 0.3f, rY * 0.05f, 0.008f), Quaternion.Euler(0f, 0f, -sx * 8f), Dk(st.hairColour, 0.9f));
        }
        rig.head = Joint(rig.torso, "head", new Vector3(0f, neckY - hipY, 0f), s.ToMesh("head"), mat, layer);

        // The eyes (they blink: TifaLook squeezes this part).
        var e = new TifaShapes { face = true };
        float eyeR = rX * (st.tifa ? 0.2f : 0.17f);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            float ex = sx * rX * 0.38f, ez = SurfaceZ(ex, -rY * 0.04f, rX, rY, rZ);
            Vector3 ec = new Vector3(ex, 0f, ez - eyeR * 0.15f);
            e.Orb(ec, new Vector3(eyeR, eyeR * 0.8f, eyeR * 0.5f), 8, 3, Color.white);
            e.Disc(ec + new Vector3(0f, -eyeR * 0.05f, eyeR * 0.48f), Vector3.forward, eyeR * 0.62f, 10, st.iris);
            e.Disc(ec + new Vector3(0f, -eyeR * 0.05f, eyeR * 0.52f), Vector3.forward, eyeR * 0.3f, 8, Coal);
            e.Disc(ec + new Vector3(-eyeR * 0.2f, eyeR * 0.2f, eyeR * 0.56f), Vector3.forward, eyeR * 0.14f, 6, Color.white, 0.8f);
        }
        rig.eyes = Joint(rig.head, "eyes", new Vector3(0f, hc.y - rY * 0.04f, 0f), e.ToMesh("eyes"), mat, layer);

        // Arms: a sleeve, then the forearm (bare below a short or rolled sleeve) and the hand.
        for (int side = -1; side <= 1; side += 2)
        {
            s = new TifaShapes();
            float ra = H * 0.026f * B;
            s.Ball(Vector3.zero, Vector3.one * ra * 1.25f, sleeve);
            s.Bar(Vector3.zero, new Vector3(0f, -upper, 0f), ra, ra * 0.9f, 8, st.longSleeves || st.hasJacket ? sleeve : (upper > 0f ? sleeve : st.skin));
            var arm = Joint(rig.torso, side < 0 ? "arm L" : "arm R", new Vector3(side * shoulderHalf * 1.02f, shoulderY - hipY - H * 0.02f, 0f), s.ToMesh("arm"), mat, layer);
            s = new TifaShapes();
            float rf = H * 0.022f * B;
            Color foreColour = st.longSleeves && !st.tifa ? sleeve : st.skin;
            s.Bar(Vector3.zero, new Vector3(0f, -fore, 0f), rf, rf * 0.85f, 8, foreColour);
            if (st.tifa) s.Bar(new Vector3(0f, H * 0.005f, 0f), new Vector3(0f, -fore * 0.22f, 0f), rf * 1.25f, rf * 1.2f, 8, Dk(st.jacket, 0.8f));
            s.Ball(new Vector3(0f, -fore - H * 0.03f, 0f), new Vector3(rf * 1.2f, H * 0.04f, rf * 0.8f), st.skin);
            var foreArm = Joint(arm, "fore", new Vector3(0f, -upper, 0f), s.ToMesh("forearm"), mat, layer);
            if (side < 0) { rig.armL = arm; rig.foreL = foreArm; } else { rig.armR = arm; rig.foreR = foreArm; }
        }

        // Legs: thigh, shin and shoe.
        for (int side = -1; side <= 1; side += 2)
        {
            s = new TifaShapes();
            float rt = H * 0.036f * B, thigh = hipY - kneeY;
            s.Bar(Vector3.zero, new Vector3(0f, -thigh, 0f), rt, rt * 0.82f, 8, st.pants);
            var leg = Joint(rig.body, side < 0 ? "leg L" : "leg R", new Vector3(side * hipHalf * 0.55f, -H * 0.01f, 0f), s.ToMesh("thigh"), mat, layer);
            s = new TifaShapes();
            float rs = H * 0.028f * B, shin = kneeY - H * 0.045f;
            s.Bar(Vector3.zero, new Vector3(0f, -shin, 0f), rs * 1.05f, rs * 0.8f, 8, kid ? st.skin : st.pants);
            if (kid) s.Bar(new Vector3(0f, -shin * 0.75f, 0f), new Vector3(0f, -shin, 0f), rs * 0.95f, rs * 0.85f, 8, Paper);
            // The shoe from the feet line up (the ankle is 0.035 H over it, the leg hanging 0.01 H below the hip).
            s.Chamfer(new Vector3(0f, -shin - H * 0.0125f, H * 0.03f), new Vector3(rs * 2.6f, H * 0.045f, H * 0.12f), H * 0.012f, st.shoes);
            if (st.tifa) s.Box(new Vector3(0f, -shin - H * 0.031f, H * 0.03f), new Vector3(rs * 2.7f, H * 0.008f, H * 0.125f), new Color(0.15f, 0.1f, 0.06f));
            var shinT = Joint(leg, "shin", new Vector3(0f, -thigh, 0f), s.ToMesh("shin"), mat, layer);
            if (side < 0) { rig.legL = leg; rig.shinL = shinT; } else { rig.legR = leg; rig.shinR = shinT; }
        }
        return rig;
    }

    static float SurfaceZ(float x, float y, float rX, float rY, float rZ)
    {
        float k = 1f - (x * x) / (rX * rX) - (y * y) / (rY * rY);
        return rZ * Mathf.Sqrt(Mathf.Max(0.02f, k));
    }

    static void Hair(TifaShapes s, Style st, Vector3 hc, float rX, float rY, float rZ)
    {
        Color h = st.hairColour;
        if (st.hair == 5)
        {
            s.Orb(hc + new Vector3(0f, rY * 0.02f, -rZ * 0.02f), new Vector3(rX * 1.03f, rY * 1.02f, rZ * 1.03f), 10, 4, Color.Lerp(h, st.skin, 0.35f), 0f, 15f, 90f);
            return;
        }
        s.Orb(hc + new Vector3(0f, rY * 0.06f, -rZ * 0.04f), new Vector3(rX * 1.08f, rY * 1.04f, rZ * 1.1f), 10, 4, h, 0f, 18f, 90f);
        // The back of the head.
        float backDown = st.hair == 4 ? rY * 2.4f : (st.hair == 1 ? rY * 1.2f : rY * 0.8f);
        s.Chamfer(hc + new Vector3(0f, rY * 0.4f - backDown * 0.5f, -rZ * 0.55f), new Vector3(rX * 2.05f, backDown + rY * 0.2f, rZ * 0.75f), rX * 0.3f, h);
        if (st.hair == 1 || st.hair == 4)
            for (int sx = -1; sx <= 1; sx += 2)
                s.Chamfer(hc + new Vector3(sx * rX * 0.92f, -rY * (st.hair == 4 ? 0.55f : 0.35f), -rZ * 0.15f), new Vector3(rX * 0.32f, rY * (st.hair == 4 ? 1.7f : 1.15f), rZ * 1.1f), rX * 0.12f, h);
        // The fringe: hers swept to one side, everyone else's straight.
        if (st.tifa)
        {
            s.Box(hc + new Vector3(rX * 0.12f, rY * 0.58f, rZ * 0.78f), new Vector3(rX * 1.7f, rY * 0.34f, rZ * 0.3f), Quaternion.Euler(-12f, 0f, 14f), h);
            s.Box(hc + new Vector3(-rX * 0.55f, rY * 0.42f, rZ * 0.74f), new Vector3(rX * 0.6f, rY * 0.4f, rZ * 0.3f), Quaternion.Euler(-12f, 0f, 30f), Dk(h, 0.92f));
        }
        else if (st.hair == 1 || st.hair == 6)
            s.Box(hc + new Vector3(0f, rY * 0.6f, rZ * 0.76f), new Vector3(rX * 1.6f, rY * 0.3f, rZ * 0.3f), Quaternion.Euler(-14f, 0f, 0f), h);
        if (st.hair == 2) s.Bar(hc + new Vector3(0f, rY * 0.4f, -rZ * 1.0f), hc + new Vector3(0f, -rY * 1.6f, -rZ * 1.25f), rX * 0.22f, rX * 0.08f, 6, h);
        if (st.hair == 3) s.Ball(hc + new Vector3(0f, rY * 0.75f, -rZ * 0.85f), Vector3.one * rX * 0.42f, h);
        if (st.hair == 6)
            for (int sx = -1; sx <= 1; sx += 2)
                s.Bar(hc + new Vector3(sx * rX * 1.0f, rY * 0.2f, -rZ * 0.2f), hc + new Vector3(sx * rX * 1.35f, -rY * 0.9f, -rZ * 0.3f), rX * 0.2f, rX * 0.1f, 6, h);
    }
}
