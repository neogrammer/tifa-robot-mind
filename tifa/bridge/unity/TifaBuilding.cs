// The building (Tifa on the Quest 4, the user's direction of 3 November:
// "a multilevel building, say, 5 stories high with a lobby at the bottom and
// a basement and a roof and on each floor has different rooms that are not
// regularly shaped so Tifa has to explore in them to see more from the door
// way so she explores lots of things, and add objects for her to explore").
//
// Made by code when the scene starts, from a seed, so the same seed gives the
// same building: a basement, the lobby, floors 2 to 5 and the roof, joined by
// switchback stairs in a core at the north side. Each floor is a grid of 4 m
// cells grown into rooms of odd shapes (L, T, Z), with doorways between them,
// wall stubs that make alcoves, pillars in the big rooms, and things in every
// room (TifaEntity). People walk rounds on their own floor (TifaWalker) and
// now and then need a hand. Cartoon colours, a theme per floor.
//
// Stage 1 had the stairs closed (her mind kept a flat map). Stage 2 (Quest 4,
// floors): her mind knows floors, so the stairs are open (stairsOpen): her
// body tells her which floor she is on (TifaClient.storyHeight, set here),
// stairs in every core are a thing she sees (a grey post at the landing,
// kind "stairs", "goes" up, down or both), and asked to climb, her body
// takes her up or down a flight to the next floor's landing. The people
// keep to their floors (their rounds are on them).
//
// Set-up: Tifa > Make the building scene (Editor/TifaBuildingSetup.cs) makes
// a copy of the two-room scene with this in it. Nothing else to place: it
// moves Tifa, the dock and the player to the lobby when the scene starts.
using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;
using UnityEngine.AI;
using Unity.AI.Navigation;

[DefaultExecutionOrder(-500)]
public class TifaBuilding : MonoBehaviour
{
    [Header("Who goes where")]
    public Transform tifa;
    public Transform player;
    public Transform dock;
    [Tooltip("A material of the project's render pipeline (URP Lit), so its shader is in the build: every colour is a copy of it.")]
    public Material baseMaterial;

    [Header("The building")]
    public int seed = 4;
    [Header("Things with state (q37, Quest 22; each made on dice of its own: unticked, the building is q36's)")]
    [Tooltip("Doors in half the doorways between rooms, a third of them shut at the start: shut, a door stops her, her eyes and people; she and people open it by its handle; a third of the people shut it behind them.")]
    public bool doors = true;
    [Tooltip("A light switch in each room beside its first doorway, and a lamp; a quarter of the rooms dark at the start (her eyes make out a thing there only within 3 m, clearly within 1.2 m); people put the light on going into a dark room.")]
    public bool lights = true;
    [Tooltip("A cup where people eat, drink or sit and talk, and a bottle where food is kept: things her hand can carry.")]
    public bool cups = true;
    [Tooltip("q41 (25 November): now and then someone standing in the room she is in asks her for something in words (\"I need to sit down\", \"I need a drink\"), waits for her, comes with her when she leads, and says thank you or no to what she shows or brings (TifaAskers). Off: nobody asks, as on q40.")]
    public bool peopleAsk = true;
    public float storyHeight = 3.5f;
    [Tooltip("Stories above ground, the lobby the first.")]
    public int stories = 5;
    public bool basement = true;
    public bool roof = true;

    [Header("Stage")]
    [Tooltip("The stairs are in the NavMesh (Quest 4, stage 2: her mind knows floors). Off: left out, so she stays on her floor.")]
    public bool stairsOpen = true;
    [Tooltip("The level she starts on: -1 the basement, 0 the lobby, 1 floor 2 ...")]
    public int startLevel = 0;

    [Header("People and things")]
    public int peoplePerFloor = 2;
    [Tooltip("Now and then a noise at a thing near her (seconds between, on average; 0 for none).")]
    public float noiseEverySeconds = 150f;
    [Tooltip("Her first run in the building starts with a fresh memory; the old file is kept beside it as <name>-before-building.json.")]
    public bool freshMemoryOnce = true;

    public enum ThingsInFloorMap { Obstacles, Bumps }
    [Header("Her floor map and the things (Tifa on the Quest 15)")]
    [Tooltip("Obstacles: every thing but a flat one (a mat, a rug) is a hole in her floor map: she walks round a chair or a low box as she does round a tall one. Bumps: as before Quest 15, when anything lower than the map's step (0.75 m) was floor to it, and she walked onto boxes, chairs and tables.")]
    public ThingsInFloorMap thingsInFloorMap = ThingsInFloorMap.Obstacles;
    [Tooltip("With the things as obstacles: how far round a thing lower than the map's step (a chair, a crate, a desk) the hole in the map goes, in metres. Her own body is about this wide from its middle. A thing taller than the step is in the map as it always was.")]
    [Range(0f, 0.5f)] public float thingMargin = 0.25f;
    [Tooltip("The floor map is made again, in the background, once a thing has come to rest this far (metres) from where the map has it: after a push, the hole is where the thing is. 0: never (as before Quest 15).")]
    public float remakeAfterMove = 0.1f;

    [Header("Read-only")]
    public string status = "";
    public int roomsMade, thingsMade, peopleMade, collidersMade;
    public float navMeshMs;
    [Tooltip("Quest 15: the times the floor map was made again after a thing had moved, and how long the last took (ms, in the background).")]
    public int floorMapRemakes;
    public float lastRemakeMs;
    public string floorMap = "";  // what the floor map's check said (FloorMapReport)
    [Tooltip("Quest 15: low things that are holes in the floor map, and those of them left as bumps (walked over, as before Quest 15) so that no room is cut off from her dock.")]
    public int thingHoles, thingsLeftBumps;

    // The plan: a grid of cells, 4 m, 10 by 6 (40 m by 24 m); the stair core
    // takes the two cells at x 16 to 24 on the north side.
    const float Cell = 4f;
    const int Cols = 10, Rows = 6;
    const float Wall = 0.2f;
    const float DoorWidth = 1.8f, DoorHeight = 2.3f;
    // The stair core: x 16 to 24, z 20 to 24; lanes of 1.8 m either side of a
    // divider; flights between x 18.7 (the mid landing) and 21.5 (the floor).
    const float CoreX0 = 16f, CoreX1 = 24f, CoreZ0 = 20f, CoreZ1 = 24f;
    const float FlightWest = 18.7f, FlightEast = 21.5f;
    const float LaneS0 = 20.1f, LaneS1 = 21.9f, LaneN0 = 22.1f, LaneN1 = 23.9f;
    const float CoreDoor0 = 21.8f, CoreDoor1 = 23.8f;

    System.Random rng;
    Transform structure, look, peopleRoot;
    readonly Dictionary<string, Material> materials = new Dictionary<string, Material>();
    readonly Dictionary<string, MeshBuilder> meshes = new Dictionary<string, MeshBuilder>();
    readonly List<Level> levels = new List<Level>();
    readonly List<Transform> noisy = new List<Transform>();
    TifaClient client;
    float nextNoise;
    // Quest 15: the floor map, and where it has each thing that is an obstacle in it.
    NavMeshSurface surface;
    // Quest 15: a low thing as a hole in the floor map: its own collider left out of the map, and a
    // box marked not walkable where it stands (the thing and thingMargin round it).
    class Hole
    {
        public Transform t;
        public NavMeshModifier skip;
        public NavMeshModifierVolume box;
        public bool bump;  // left as a bump after all: walked over, as before Quest 15
    }
    readonly List<Hole> holes = new List<Hole>();
    readonly List<Transform> obstacles = new List<Transform>();
    readonly List<Vector3> mappedAt = new List<Vector3>(), lastAt = new List<Vector3>();
    AsyncOperation remaking;
    float nextMapLook, remakeBegan, mapSaidAt = -1f;

    class Room
    {
        public string name;
        public int index;
        public int target;
        public readonly List<Vector2Int> cells = new List<Vector2Int>();
    }

    class Level
    {
        public int index;          // -1 the basement, 0 the lobby, ...
        public string name;
        public float y;            // its floor's top
        public bool isRoof;
        public Color wall, floor;
        public int[,] owner;       // the room of each cell, -2 the stair core
        public readonly List<Room> rooms = new List<Room>();
        public readonly List<Vector3> stops = new List<Vector3>();  // where its people walk
        public readonly List<Vector3> freeSpots = new List<Vector3>();
        public readonly List<(Vector3 from, Vector3 to)> stubs = new List<(Vector3, Vector3)>();  // Quest 8: for the layout log
        public readonly List<Vector3> pillars = new List<Vector3>();
        public Dictionary<long, float> doors;  // Quest 15: kept, for the floor map's account of a room nothing gets to
    }

    // ---------------------------------------------------------------- colours

    static readonly Dictionary<string, Color> Colours = new Dictionary<string, Color>
    {
        { "red", new Color(0.86f, 0.13f, 0.12f) }, { "orange", new Color(1f, 0.55f, 0.08f) },
        { "yellow", new Color(0.98f, 0.86f, 0.12f) }, { "green", new Color(0.16f, 0.68f, 0.22f) },
        { "blue", new Color(0.14f, 0.32f, 0.9f) }, { "purple", new Color(0.52f, 0.2f, 0.82f) },
        { "pink", new Color(1f, 0.6f, 0.72f) }, { "brown", new Color(0.45f, 0.26f, 0.1f) },
        { "white", new Color(0.95f, 0.95f, 0.95f) }, { "silver", new Color(0.7f, 0.71f, 0.73f) },
        { "grey", new Color(0.36f, 0.36f, 0.37f) }, { "black", new Color(0.08f, 0.08f, 0.09f) },
    };
    static readonly string[] Bright = { "red", "orange", "yellow", "green", "blue", "purple", "pink" };

    Material Mat(Color c)
    {
        string key = ColorUtility.ToHtmlStringRGB(c);
        if (materials.TryGetValue(key, out var m)) return m;
        // Quest 10: the building in the same flat tones as its things (TifaToonSolid.shader).
        m = TifaArt.Solid(c);
        if (m != null) { materials[key] = m; return m; }
        if (baseMaterial != null)
        {
            m = new Material(baseMaterial);
            if (m.HasProperty("_BaseColor")) m.SetColor("_BaseColor", c);
            m.color = c;
            if (m.HasProperty("_BaseMap")) m.SetTexture("_BaseMap", null);
            if (m.HasProperty("_Smoothness")) m.SetFloat("_Smoothness", 0.15f);
        }
        else
        {
            var shader = Shader.Find("Universal Render Pipeline/Lit");
            m = new Material(shader != null ? shader : Shader.Find("Standard")) { color = c };
        }
        m.name = "Building " + key;
        materials[key] = m;
        return m;
    }

    Material Mat(string colourWord) => Mat(Colours.TryGetValue(colourWord, out var c) ? c : Color.magenta);

    // ------------------------------------------------------------ the build

    void Awake()
    {
        rng = new System.Random(seed);
        if (freshMemoryOnce) FreshMemoryOnce();
        var started = DateTime.Now;
        structure = new GameObject("Structure").transform;
        structure.SetParent(transform, false);
        look = new GameObject("Look").transform;
        look.SetParent(transform, false);
        peopleRoot = new GameObject("People").transform;
        peopleRoot.SetParent(transform, false);

        int bottom = basement ? -1 : 0;
        for (int l = bottom; l < stories; l++) levels.Add(MakeStory(l));
        if (roof) levels.Add(MakeRoof(stories));
        MakeStairs(bottom, stories);
        for (int l = bottom; l <= (roof ? stories : stories - 1); l++) StairsSign(l, l == bottom ? 1 : (l == (roof ? stories : stories - 1) ? 2 : 3));
        MakeOuterWalls(bottom);
        TifaArt.SetStories(0f, storyHeight);
        foreach (var kv in meshes) kv.Value.Finish(look, kv.Key, Mat(kv.Value.colour));

        surface = structure.gameObject.AddComponent<NavMeshSurface>();
        surface.collectObjects = CollectObjects.Children;
        surface.useGeometry = NavMeshCollectGeometry.PhysicsColliders;
        var sw = System.Diagnostics.Stopwatch.StartNew();
        surface.BuildNavMesh();
        navMeshMs = (float)sw.Elapsed.TotalMilliseconds;

        foreach (var lv in levels) MakePeople(lv);
        PlaceTifaAndYou();
        MendTheFloorMap();  // Quest 15: no room may be cut off from her dock by a thing's hole
        if (doors || lights || cups) MakeStates();  // q37 (Quest 22): doors, light switches and lamps, cups and bottles
        if (dock != null) TifaArt.DressDock(dock.gameObject);
        if (tifa != null) TifaArt.DressTifa(tifa.gameObject);
        Debug.Log($"Tifa art: {TifaArt.ThingsDressed} things and {TifaArt.PeopleDressed} people dressed in the MegaVRMan style");
        if (TifaArt.ThingsDressed > 0) Debug.Log(TifaArt.FloorReport(noisy));
        Lighting();
        nextNoise = Time.time + NextNoiseGap();
        status = $"{levels.Count} levels, {roomsMade} rooms, {thingsMade} things, {peopleMade} people, {collidersMade} colliders; NavMesh in {navMeshMs:F0} ms; built in {(DateTime.Now - started).TotalMilliseconds:F0} ms; stairs {(stairsOpen ? "open" : "closed")} to her";
        Debug.Log("Tifa building: " + status);
        mapSaidAt = Time.time + 2f;  // Quest 15: the floor map's check, said once, two seconds in (Update)
    }

    void FreshMemoryOnce()
    {
        var client = tifa != null ? tifa.GetComponent<TifaClient>() : null;
        if (client == null || string.IsNullOrEmpty(client.memoryFileName)) return;
        string dir = Application.persistentDataPath;
        string marker = Path.Combine(dir, "tifa-building-1.txt");
        if (File.Exists(marker)) return;
        try
        {
            string mem = Path.Combine(dir, client.memoryFileName);
            if (File.Exists(mem))
            {
                string kept = Path.Combine(dir, Path.GetFileNameWithoutExtension(client.memoryFileName) + "-before-building.json");
                File.Copy(mem, kept, true);
                File.Delete(mem);
                Debug.Log("Tifa building: her first run in the building starts with a fresh memory (the old one is kept as " + kept + ")");
            }
            File.WriteAllText(marker, "Tifa woke in the building for the first time on " + DateTime.Now.ToString("u") + "\n");
        }
        catch (Exception e) { Debug.LogWarning("Tifa building: could not start her memory fresh: " + e.Message); }
    }

    bool feetReported;

    float NextNoiseGap() => noiseEverySeconds <= 0f ? float.MaxValue : noiseEverySeconds * (0.6f + 0.8f * (float)rng.NextDouble());

    void Update()
    {
        if (mapSaidAt >= 0f && Time.time >= mapSaidAt)
        {
            mapSaidAt = -1f;
            Debug.Log("Tifa building: " + FloorMapReport());
        }
        WatchTheFloorMap();
        // Once, a few seconds in: are the people's and her feet on the floor (TifaLook sets them down)?
        if (!feetReported && TifaArt.PeopleDressed > 0 && Time.timeSinceLevelLoad > 5f) { feetReported = true; Debug.Log(TifaArt.FeetReport()); }
        if (Time.time < nextNoise) return;
        nextNoise = Time.time + NextNoiseGap();
        if (tifa == null || noisy.Count == 0) return;
        if (client == null) client = tifa.GetComponent<TifaClient>();
        if (client == null) return;
        // A noise at a thing on her floor within 12 m: something going on.
        var near = new List<Transform>();
        foreach (var n in noisy)
            if (n != null && Mathf.Abs(n.position.y - tifa.position.y) < 2.5f && Vector3.Distance(n.position, tifa.position) < 12f) near.Add(n);
        if (near.Count == 0) return;
        var pick = near[rng.Next(near.Count)];
        client.Noise(pick.position.x, pick.position.z, 0.6f, "noise", 0);
        TifaThingMotion.Jiggle(pick);
        Debug.Log($"Tifa building: a noise at {pick.name} ({pick.position.x:F1}, {pick.position.z:F1})");
    }

    // ------------------------------------------------------- her floor map

    // Quest 15 (the q22 run: she walked onto a mat, and onto a 0.4 m box; the floor map's step is
    // 0.75 m, so chairs, tables, parcels and the coffee machine were floor to it too). Every thing
    // but a flat one is marked not walkable when the map is made (MakeThing), so it is a hole in
    // the map as a tall thing always was. And a thing does not stay where it was any more (Quest
    // 14: a push slides it, rolls it on): twice a second this looks whether one has come to rest
    // away from where the map has it, and then has the map made again in the background, so the
    // hole is where the thing is and the spot it left is floor again.
    void WatchTheFloorMap()
    {
        if (remaking != null)
        {
            if (!remaking.isDone) return;
            remaking = null;
            lastRemakeMs = (Time.realtimeSinceStartup - remakeBegan) * 1000f;
            if (floorMapRemakes <= 10) Debug.Log($"Tifa building: the floor map is made again ({lastRemakeMs:F0} ms, in the background; {floorMapRemakes} so far)");
        }
        if (remakeAfterMove <= 0f || surface == null || surface.navMeshData == null || Time.time < nextMapLook) return;
        nextMapLook = Time.time + 0.5f;
        Transform moved = null;
        for (int i = 0; i < obstacles.Count; i++)
        {
            var t = obstacles[i];
            if (t == null) continue;
            Vector3 at = t.position;
            bool atRest = (at - lastAt[i]).sqrMagnitude < 1e-6f;
            lastAt[i] = at;
            if (atRest && moved == null && (at - mappedAt[i]).magnitude >= remakeAfterMove) moved = t;
        }
        if (moved == null) return;
        for (int i = 0; i < obstacles.Count; i++)
            if (obstacles[i] != null) mappedAt[i] = obstacles[i].position;
        floorMapRemakes++;
        remakeBegan = Time.realtimeSinceStartup;
        if (floorMapRemakes <= 10) Debug.Log($"Tifa building: {moved.name} has moved: the floor map is being made again");
        remaking = surface.UpdateNavMesh(surface.navMeshData);
    }

    // The rooms that cannot be walked to from her dock by the floor map as it is (a way that gets
    // all the way to one of the room's cells).
    List<(Level lv, Room r)> RoomsCutOff(out int rooms)
    {
        var cut = new List<(Level, Room)>();
        rooms = 0;
        Vector3 from = dock != null ? dock.position : (tifa != null ? tifa.position : Vector3.zero);
        if (!NavMesh.SamplePosition(from, out var start, 3f, NavMesh.AllAreas)) return cut;
        var path = new NavMeshPath();
        foreach (var lv in levels)
            foreach (var r in lv.rooms)
            {
                if (r.cells.Count == 0) continue;
                rooms++;
                bool ok = false;
                foreach (var c in r.cells)
                {
                    if (!NavMesh.SamplePosition(CellCentre(lv, c), out var hit, 1.5f, NavMesh.AllAreas) || Mathf.Abs(hit.position.y - lv.y) > 1f) continue;
                    if (NavMesh.CalculatePath(start.position, hit.position, NavMesh.AllAreas, path) && path.status == NavMeshPathStatus.PathComplete) { ok = true; break; }
                }
                if (!ok) cut.Add((lv, r));
            }
        return cut;
    }

    static void SetHole(Hole h, bool hole)
    {
        h.bump = !hole;
        if (h.box != null) h.box.enabled = hole;
        if (h.skip != null) h.skip.ignoreFromBuild = hole;
    }

    /// <summary>
    /// Quest 15. The floor map must never lose a room to a thing's hole. First the map as it was
    /// before Quest 15, every low thing a bump: the rooms that cannot be walked to from her dock
    /// even so are not the holes' doing (said in the log, with the things about them). Then the
    /// map with the holes: where it closes off a room more, the low things about that room are
    /// left as bumps, walked over as before, and the map is made again; first those within 2.5 m
    /// of the room, then within 6 m, then all on its floor and the floors next to it, then all.
    /// </summary>
    void MendTheFloorMap()
    {
        thingHoles = holes.Count;
        thingsLeftBumps = 0;
        if (holes.Count == 0 || surface == null) return;
        foreach (var h in holes) SetHole(h, false);
        surface.BuildNavMesh();
        var never = RoomsCutOff(out int all);
        foreach (var h in holes) SetHole(h, true);
        surface.BuildNavMesh();
        var names = new List<string>();
        int lostAtFirst = -1;
        for (int pass = 0; pass < 4; pass++)
        {
            var cut = RoomsCutOff(out _);
            cut.RemoveAll(c => never.Exists(n => n.r == c.r));
            if (lostAtFirst < 0) lostAtFirst = cut.Count;
            if (cut.Count == 0) break;
            int made = 0;
            foreach (var h in holes)
            {
                if (h.bump || h.t == null) continue;
                bool about = pass == 3;
                foreach (var (lv, r) in cut)
                {
                    if (about) break;
                    float up = Mathf.Abs(h.t.position.y - lv.y);
                    if (pass == 2) { about = up < 1.9f * storyHeight; continue; }
                    if (up > 0.9f * storyHeight) continue;
                    float reach = pass == 0 ? 2.5f : 6f;
                    foreach (var c in r.cells)
                    {
                        Vector3 mid = CellCentre(lv, c);
                        float dx = Mathf.Max(0f, Mathf.Abs(h.t.position.x - mid.x) - 0.5f * Cell), dz = Mathf.Max(0f, Mathf.Abs(h.t.position.z - mid.z) - 0.5f * Cell);
                        if (dx * dx + dz * dz <= reach * reach) { about = true; break; }
                    }
                }
                if (!about) continue;
                SetHole(h, false);
                made++;
                if (names.Count < 12) names.Add(h.t.name);
            }
            if (made == 0) continue;
            thingsLeftBumps += made;
            surface.BuildNavMesh();
        }
        var still = RoomsCutOff(out _);
        still.RemoveAll(c => never.Exists(n => n.r == c.r));
        Debug.Log($"Tifa building: the floor map has {thingHoles} low things as holes (the thing and about {thingMargin:F2} m round it)" +
                  (lostAtFirst > 0 ? $"; that closed off {lostAtFirst} of {all} rooms from her dock, so {thingsLeftBumps} of the things are left as bumps, walked over as before Quest 15 ({string.Join(", ", names)}{(thingsLeftBumps > names.Count ? ", ..." : "")})" : "; no room is lost to them") +
                  (still.Count > 0 ? $"; {still.Count} rooms are lost even so" : ""));
        // A room nothing gets to whatever the low things are: older than Quest 15, and not the map's holes.
        // Said with where the way from her dock ends and what stands in and by its doorways.
        foreach (var (lv, r) in never)
            Debug.Log($"Tifa building: the {r.name} ({lv.name}) cannot be walked to from her dock whatever the low things are (so before Quest 15 too). {WhyCutOff(lv, r)}");
    }

    /// <summary>
    /// Quest 15. Why nothing gets to a room: for each of its cells and each of its doorways (in the
    /// doorway and 0.9 m to either side), whether the floor map is there and, where it is, where
    /// the way from her dock ends; and what stands in and by each doorway.
    /// </summary>
    string WhyCutOff(Level lv, Room r)
    {
        Physics.SyncTransforms();
        Vector3 from = dock != null ? dock.position : (tifa != null ? tifa.position : Vector3.zero);
        if (!NavMesh.SamplePosition(from, out var start, 3f, NavMesh.AllAreas)) return "No floor found at her dock.";
        var path = new NavMeshPath();
        bool ended = false;
        Vector3 endedAt = Vector3.zero;
        string At(Vector3 p)
        {
            ended = false;
            if (!NavMesh.SamplePosition(p, out var hit, 0.4f, NavMesh.AllAreas) || Mathf.Abs(hit.position.y - lv.y) > 1f) return "no map";
            if (!NavMesh.CalculatePath(start.position, hit.position, NavMesh.AllAreas, path) || path.corners.Length == 0) return "map, no way at all";
            if (path.status == NavMeshPathStatus.PathComplete) return "map and a way";
            Vector3 end = path.corners[path.corners.Length - 1];
            ended = Mathf.Abs(end.y - lv.y) <= 1f;
            endedAt = end;
            return $"map, the way ends at ({end.x:F1}, {end.z:F1}{(Mathf.Abs(end.y - lv.y) > 1f ? $", {end.y:F1} up" : "")})";
        }
        // The things (not walls) standing within `within` metres of a spot, nearest first.
        string ThingsBy(Vector3 spot, float within)
        {
            var found = new List<(float d, string what)>();
            foreach (var col in Physics.OverlapSphere(spot + Vector3.up * 0.8f, within, ~0, QueryTriggerInteraction.Ignore))
            {
                var ent = col.GetComponent<TifaEntity>();
                if (ent == null || ent.isPerson) continue;
                Bounds bb = col.bounds;
                float d = Mathf.Sqrt(Mathf.Pow(Mathf.Max(0f, Mathf.Abs(spot.x - bb.center.x) - bb.extents.x), 2f) + Mathf.Pow(Mathf.Max(0f, Mathf.Abs(spot.z - bb.center.z) - bb.extents.z), 2f));
                found.Add((d, $"{col.name} at ({bb.center.x:F1}, {bb.center.z:F1}) {bb.size.x:F1} by {bb.size.z:F1}, {bb.size.y:F1} tall, {d:F1} m off"));
            }
            found.Sort((x, y) => x.d.CompareTo(y.d));
            var names = new List<string>();
            foreach (var f in found) if (names.Count < 5) names.Add(f.what);
            return names.Count > 0 ? string.Join("; ", names) : "nothing";
        }
        var sb = new System.Text.StringBuilder("Its cells:");
        foreach (var c in r.cells) sb.Append($" ({c.x},{c.y}) {At(CellCentre(lv, c))};");
        int mine = lv.rooms.IndexOf(r);
        if (lv.doors != null)
            foreach (var kv in lv.doors)
            {
                int ac = (int)(kv.Key >> 20), bc = (int)(kv.Key & 0xfffff);
                var a = new Vector2Int(ac / 100, ac % 100);
                var b = new Vector2Int(bc / 100, bc % 100);
                int ra = lv.owner[a.x, a.y], rb = lv.owner[b.x, b.y];
                if (ra != mine && rb != mine) continue;
                bool eastWest = b.x != a.x;
                Vector3 mid = eastWest ? new Vector3(b.x * Cell, lv.y, a.y * Cell + kv.Value + 0.5f * DoorWidth) : new Vector3(a.x * Cell + kv.Value + 0.5f * DoorWidth, lv.y, b.y * Cell);
                Vector3 across = eastWest ? Vector3.right : Vector3.forward;
                int other = ra == mine ? rb : ra;
                string otherName = other >= 0 && other < lv.rooms.Count ? lv.rooms[other].name : "stair core";
                Vector3 inside = ra == mine ? -across : across;
                sb.Append($" Its doorway to the {otherName} at ({mid.x:F1}, {mid.z:F1}): in it {At(mid)}; 0.9 m inside {At(mid + inside * 0.9f)}; 0.9 m outside {At(mid - inside * 0.9f)}");
                if (ended) sb.Append($" (the things within 2.5 m of where that way ends: {ThingsBy(endedAt, 2.5f)})");
                sb.Append("; in and by it:");
                var half = eastWest ? new Vector3(1.7f, 1f, 0.5f * DoorWidth + 0.7f) : new Vector3(0.5f * DoorWidth + 0.7f, 1f, 1.7f);
                int said = 0;
                var seen = new HashSet<string>();
                foreach (var col in Physics.OverlapBox(mid + Vector3.up * 1.1f, half, Quaternion.identity, ~0, QueryTriggerInteraction.Ignore))
                {
                    Bounds bb = col.bounds;
                    string what = $" {col.name} at ({bb.center.x:F1}, {bb.center.z:F1}) {bb.size.x:F1} by {bb.size.z:F1}, {bb.min.y - lv.y:F1} to {bb.max.y - lv.y:F1} up;";
                    if (!seen.Add(what) || said >= 14) continue;
                    sb.Append(what);
                    said++;
                }
                if (said == 0) sb.Append(" nothing;");
            }
        return sb.ToString();
    }

    /// <summary>
    /// Quest 15. The floor map checked against the building, in one line: how many of the rooms can
    /// be walked to from her dock (a way that gets all the way there), how many of the things can
    /// be walked up to within her reach, and how many things other than flat ones the map lets her
    /// stand on (none, with the things as obstacles). Said in the log two seconds after the start,
    /// and by the editor's art check in batch mode before a build.
    /// </summary>
    public string FloorMapReport()
    {
        Vector3 from = dock != null ? dock.position : (tifa != null ? tifa.position : Vector3.zero);
        if (!NavMesh.SamplePosition(from, out var start, 3f, NavMesh.AllAreas)) return floorMap = "the floor map: no floor found at her dock";
        var path = new NavMeshPath();
        var cutOff = RoomsCutOff(out int rooms);
        int reached = rooms - cutOff.Count;
        var cut = new List<string>();
        foreach (var (lv, r) in cutOff)
            if (cut.Count < 6) cut.Add(r.name + " (" + lv.name + ")");
        int things = 0, walkedUpTo = 0, walkedOnto = 0, mapOnTop = 0;
        var far = new List<string>();
        var onto = new List<string>();
        var holed = new HashSet<Transform>();
        foreach (var h in holes) if (!h.bump && h.t != null) holed.Add(h.t);
        float gapLeast = float.MaxValue, gapMost = 0f, gapSum = 0f;
        int gaps = 0;
        foreach (var t in noisy)
        {
            if (t == null) continue;
            var col = t.GetComponent<Collider>();
            var e = t.GetComponent<TifaEntity>();
            if (col == null || e == null) continue;
            things++;
            Bounds b = col.bounds;
            bool flat = b.size.y <= 0.25f;
            // Floor map on top of it (a bump) or under it (neither a bump nor a hole), within its own
            // footprint: she can walk onto it, or into it, if a way leads there from her dock; a
            // taller thing with a broad top has map on it that no way leads to.
            if (!flat)
                foreach (float y in new[] { b.max.y, b.min.y })
                {
                    if (!NavMesh.SamplePosition(new Vector3(b.center.x, y, b.center.z), out var on, 0.3f, NavMesh.AllAreas) || Mathf.Abs(on.position.y - y) > 0.2f ||
                        TifaClient.GapTo(e, new Vector2(on.position.x, on.position.z)) > 0.001f) continue;
                    if (NavMesh.CalculatePath(start.position, on.position, NavMesh.AllAreas, path) && path.status == NavMeshPathStatus.PathComplete)
                    {
                        walkedOnto++;
                        if (onto.Count < 6) onto.Add(t.name);
                    }
                    else mapOnTop++;
                    break;
                }
            // The nearest floor map to it, and whether she can get there and reach it from there (her arm and a lean: 1.2 m).
            bool near = false;
            if (NavMesh.SamplePosition(new Vector3(b.center.x, b.min.y, b.center.z), out var by, Mathf.Max(b.extents.x, b.extents.z) + 1.5f, NavMesh.AllAreas))
            {
                float gap = TifaClient.GapTo(e, new Vector2(by.position.x, by.position.z));
                if (holed.Contains(t))
                {
                    gapLeast = Mathf.Min(gapLeast, gap);
                    gapMost = Mathf.Max(gapMost, gap);
                    gapSum += gap;
                    gaps++;
                }
                near = gap <= 1.2f && NavMesh.CalculatePath(start.position, by.position, NavMesh.AllAreas, path) && path.status == NavMeshPathStatus.PathComplete;
            }
            if (near) walkedUpTo++;
            else if (far.Count < 6) far.Add(t.name);
        }
        floorMap = $"the floor map ({(thingsInFloorMap == ThingsInFloorMap.Obstacles ? $"things other than flat ones are obstacles: {thingHoles - thingsLeftBumps} low ones holes the size of the thing, {thingsLeftBumps} left as bumps" : "things lower than its step are bumps, as before Quest 15")}): " +
                   $"{reached} of {rooms} rooms can be walked to from her dock{(cut.Count > 0 ? " (not: " + string.Join(", ", cut) + ")" : "")}; " +
                   $"{walkedUpTo} of {things} things can be walked up to within her reach{(far.Count > 0 ? " (not: " + string.Join(", ", far) + ")" : "")}; " +
                   $"{walkedOnto} things other than flat ones can be walked onto or into{(onto.Count > 0 ? " (" + string.Join(", ", onto) + (walkedOnto > onto.Count ? ", ..." : "") + ")" : "")}" +
                   (mapOnTop > 0 ? $"; {mapOnTop} taller ones have floor map on top that no way leads to" : "") +
                   (gaps > 0 ? $"; the map keeps {gapLeast:F2} to {gapMost:F2} m from the {gaps} low things that are holes ({gapSum / gaps:F2} on average)" : "");
        return floorMap;
    }

    // -------------------------------------------------------------- a story

    static readonly string[][] RoomNames =
    {
        new[] { "parking", "storage", "boiler room", "laundry", "archive", "utility room", "workshop" },             // the basement
        new[] { "hall", "cafe", "mail room", "security office", "lounge", "restroom", "cloakroom" },                // the lobby
        new[] { "library", "playroom", "classroom", "reading nook", "art room", "office", "restroom" },             // floor 2
        new[] { "dining hall", "kitchen", "meeting room", "lounge", "office", "pantry", "store room" },             // floor 3
        new[] { "gallery", "lab", "workshop", "server room", "office", "archive", "studio" },                      // floor 4
        new[] { "gym", "studio", "apartment", "apartment", "nursery", "laundry", "office" },                        // floor 5
    };
    static readonly Color[] WallTheme =
    {
        new Color(0.62f, 0.65f, 0.7f), new Color(0.98f, 0.9f, 0.74f), new Color(0.8f, 0.95f, 0.78f),
        new Color(0.8f, 0.88f, 1f), new Color(0.88f, 0.82f, 0.98f), new Color(1f, 0.85f, 0.88f),
    };
    static readonly Color[] FloorTheme =
    {
        new Color(0.34f, 0.36f, 0.4f), new Color(0.74f, 0.45f, 0.3f), new Color(0.45f, 0.56f, 0.44f),
        new Color(0.4f, 0.46f, 0.62f), new Color(0.5f, 0.44f, 0.62f), new Color(0.62f, 0.45f, 0.5f),
    };

    static string LevelName(int l) => l < 0 ? "basement" : l == 0 ? "lobby" : "floor " + (l + 1);

    Level MakeStory(int l)
    {
        int theme = Mathf.Clamp(l + 1, 0, RoomNames.Length - 1);
        var lv = new Level { index = l, name = LevelName(l), y = l * storyHeight, wall = WallTheme[theme], floor = FloorTheme[theme] };
        lv.owner = new int[Cols, Rows];
        for (int i = 0; i < Cols; i++) for (int j = 0; j < Rows; j++) lv.owner[i, j] = -1;
        for (int i = 4; i <= 5; i++) lv.owner[i, Rows - 1] = -2;
        GrowRooms(lv, RoomNames[theme], l == 0);
        Slab(lv, l == (basement ? -1 : 0));
        var doors = Doors(lv);
        lv.doors = doors;
        Walls(lv, doors);
        Stubs(lv);
        Pillars(lv);
        LogLayout(lv, doors);
        foreach (var r in lv.rooms) Things(lv, r);
        foreach (var r in lv.rooms) foreach (var c in r.cells) lv.stops.Add(CellCentre(lv, c));
        Sign(lv);
        roomsMade += lv.rooms.Count;
        return lv;
    }

    Vector3 CellCentre(Level lv, Vector2Int c) => new Vector3((c.x + 0.5f) * Cell, lv.y, (c.y + 0.5f) * Cell);

    void GrowRooms(Level lv, string[] names, bool lobby)
    {
        int free = 0;
        for (int i = 0; i < Cols; i++) for (int j = 0; j < Rows; j++) if (lv.owner[i, j] == -1) free++;
        int n = names.Length;
        // The first room is the big one: the lobby's hall takes about a third.
        int big = lobby ? 20 : 12 + rng.Next(4);
        int rest = (free - big) / (n - 1);
        var used = new HashSet<Vector2Int>();
        for (int k = 0; k < n; k++)
        {
            var room = new Room { name = names[k], index = k, target = k == 0 ? big : rest };
            Vector2Int seedCell;
            if (k == 0) seedCell = lobby ? new Vector2Int(4, 1) : new Vector2Int(2 + rng.Next(6), 1 + rng.Next(3));
            else
            {
                int tries = 0;
                do { seedCell = new Vector2Int(rng.Next(Cols), rng.Next(Rows)); tries++; }
                while ((lv.owner[seedCell.x, seedCell.y] != -1 || NearAny(seedCell, used)) && tries < 200);
                if (lv.owner[seedCell.x, seedCell.y] != -1) continue;
            }
            lv.owner[seedCell.x, seedCell.y] = lv.rooms.Count;
            room.index = lv.rooms.Count;
            room.cells.Add(seedCell);
            used.Add(seedCell);
            lv.rooms.Add(room);
        }
        // Grow: a room still short of its size takes a free cell beside it,
        // chosen by the dice, so the shapes come out odd.
        var frontier = new List<Vector2Int>();
        for (int guard = 0; guard < 10000; guard++)
        {
            bool any = false;
            for (int i = 0; i < Cols && !any; i++) for (int j = 0; j < Rows && !any; j++) if (lv.owner[i, j] == -1) any = true;
            if (!any) break;
            // Pick a room, more often the further it is from its size.
            float total = 0f;
            foreach (var r in lv.rooms) total += Mathf.Max(0.3f, r.target - r.cells.Count);
            float pick = (float)rng.NextDouble() * total;
            Room room = lv.rooms[lv.rooms.Count - 1];
            foreach (var r in lv.rooms) { pick -= Mathf.Max(0.3f, r.target - r.cells.Count); if (pick <= 0f) { room = r; break; } }
            frontier.Clear();
            foreach (var c in room.cells)
                foreach (var d in Steps4)
                {
                    var nb = c + d;
                    if (nb.x >= 0 && nb.y >= 0 && nb.x < Cols && nb.y < Rows && lv.owner[nb.x, nb.y] == -1 && !frontier.Contains(nb)) frontier.Add(nb);
                }
            if (frontier.Count == 0) continue;
            var take = frontier[rng.Next(frontier.Count)];
            lv.owner[take.x, take.y] = room.index;
            room.cells.Add(take);
        }
    }

    static readonly Vector2Int[] Steps4 = { new Vector2Int(1, 0), new Vector2Int(-1, 0), new Vector2Int(0, 1), new Vector2Int(0, -1) };

    static bool NearAny(Vector2Int c, HashSet<Vector2Int> used)
    {
        foreach (var u in used) if (Mathf.Abs(u.x - c.x) + Mathf.Abs(u.y - c.y) < 2) return true;
        return false;
    }

    // A cell edge: the line between cell a and its neighbour b.
    struct Edge { public Vector2Int a, b; }

    Dictionary<long, float> Doors(Level lv)
    {
        // A spanning tree of the rooms by doorways, then a couple more for
        // loops; each doorway a 1.8 m gap at a random place along a 4 m edge.
        var doors = new Dictionary<long, float>();
        var pairs = new Dictionary<long, List<Edge>>();
        for (int i = 0; i < Cols; i++)
            for (int j = 0; j < Rows; j++)
                foreach (var d in new[] { new Vector2Int(1, 0), new Vector2Int(0, 1) })
                {
                    int i2 = i + d.x, j2 = j + d.y;
                    if (i2 >= Cols || j2 >= Rows) continue;
                    int ra = lv.owner[i, j], rb = lv.owner[i2, j2];
                    if (ra < 0 || rb < 0 || ra == rb) continue;
                    long key = PairKey(ra, rb);
                    if (!pairs.TryGetValue(key, out var list)) pairs[key] = list = new List<Edge>();
                    list.Add(new Edge { a = new Vector2Int(i, j), b = new Vector2Int(i2, j2) });
                }
        var keys = new List<long>(pairs.Keys);
        Shuffle(keys);
        var parent = new int[lv.rooms.Count];
        for (int k = 0; k < parent.Length; k++) parent[k] = k;
        int Find(int x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; }
        var unused = new List<long>();
        foreach (var key in keys)
        {
            int ra = (int)(key >> 16), rb = (int)(key & 0xffff);
            int fa = Find(ra), fb = Find(rb);
            if (fa == fb) { unused.Add(key); continue; }
            parent[fa] = fb;
            var e = pairs[key][rng.Next(pairs[key].Count)];
            doors[EdgeKey(e.a, e.b)] = 0.6f + (float)rng.NextDouble() * (Cell - DoorWidth - 1.2f);
        }
        for (int k = 0; k < Mathf.Min(2, unused.Count); k++)
        {
            var e = pairs[unused[k]][rng.Next(pairs[unused[k]].Count)];
            doors[EdgeKey(e.a, e.b)] = 0.6f + (float)rng.NextDouble() * (Cell - DoorWidth - 1.2f);
        }
        return doors;
    }

    static long PairKey(int a, int b) => a < b ? ((long)a << 16) | (uint)b : ((long)b << 16) | (uint)a;
    static long EdgeKey(Vector2Int a, Vector2Int b) => ((long)(a.x * 100 + a.y) << 20) | (uint)(b.x * 100 + b.y);

    void Shuffle<T>(List<T> list)
    {
        for (int k = list.Count - 1; k > 0; k--) { int r = rng.Next(k + 1); (list[k], list[r]) = (list[r], list[k]); }
    }

    void Walls(Level lv, Dictionary<long, float> doors)
    {
        float h = storyHeight - Wall;
        for (int i = 0; i < Cols; i++)
            for (int j = 0; j < Rows; j++)
            {
                // East edge of cell (i, j) and north edge, between two rooms.
                if (i + 1 < Cols) EdgeWall(lv, new Vector2Int(i, j), new Vector2Int(i + 1, j), doors, h);
                if (j + 1 < Rows) EdgeWall(lv, new Vector2Int(i, j), new Vector2Int(i, j + 1), doors, h);
            }
        // The stair core's walls on this floor: west, east, and south with
        // the doorway into the stair landing.
        float y = lv.y;
        WallSegment(lv, new Vector3(CoreX0, y, CoreZ0), new Vector3(CoreX0, y, CoreZ1), h, -1f);
        WallSegment(lv, new Vector3(CoreX1, y, CoreZ0), new Vector3(CoreX1, y, CoreZ1), h, -1f);
        WallSegment(lv, new Vector3(CoreX0, y, CoreZ0), new Vector3(CoreX1, y, CoreZ0), h, CoreDoor0 - CoreX0);
    }

    void EdgeWall(Level lv, Vector2Int a, Vector2Int b, Dictionary<long, float> doors, float h)
    {
        int ra = lv.owner[a.x, a.y], rb = lv.owner[b.x, b.y];
        if (ra == rb) return;
        if (ra == -2 || rb == -2) return;  // the core's own walls
        float door = doors.TryGetValue(EdgeKey(a, b), out var at) ? at : -1f;
        Vector3 p0, p1;
        if (b.x != a.x) { float x = b.x * Cell; p0 = new Vector3(x, lv.y, a.y * Cell); p1 = new Vector3(x, lv.y, (a.y + 1) * Cell); }
        else { float z = b.y * Cell; p0 = new Vector3(a.x * Cell, lv.y, z); p1 = new Vector3((a.x + 1) * Cell, lv.y, z); }
        WallSegment(lv, p0, p1, h, door);
    }

    // A wall from p0 to p1 (along x or z) on the floor at p0.y, h high, with a
    // doorway starting doorAt metres from p0 (or none for a negative doorAt).
    void WallSegment(Level lv, Vector3 p0, Vector3 p1, float h, float doorAt)
    {
        float len = Vector3.Distance(p0, p1);
        Vector3 dir = (p1 - p0) / len;
        if (doorAt < 0f) { WallBox(lv, p0, p1, 0f, h); return; }
        Vector3 d0 = p0 + dir * doorAt, d1 = p0 + dir * (doorAt + DoorWidth);
        if (doorAt > 0.01f) WallBox(lv, p0, d0, 0f, h);
        if (doorAt + DoorWidth < len - 0.01f) WallBox(lv, d1, p1, 0f, h);
        WallBox(lv, d0, d1, DoorHeight, h);  // the lintel over the doorway
    }

    void WallBox(Level lv, Vector3 p0, Vector3 p1, float from, float to)
    {
        bool alongX = Mathf.Abs(p1.x - p0.x) > Mathf.Abs(p1.z - p0.z);
        float len = alongX ? Mathf.Abs(p1.x - p0.x) : Mathf.Abs(p1.z - p0.z);
        var size = alongX ? new Vector3(len + Wall, to - from, Wall) : new Vector3(Wall, to - from, len + Wall);
        var centre = (p0 + p1) * 0.5f + Vector3.up * ((from + to) * 0.5f);
        Solid(lv.name + " wall", centre, size, Quaternion.identity, lv.wall, true);
    }

    void Slab(Level lv, bool bottom)
    {
        // The floor of this level: whole for the bottom one; above it, open
        // over the flights (x 16 to 21.5 of the core). The stair landing is a
        // piece of its own, left out of the NavMesh while the stairs are closed.
        float y = lv.y - Wall * 0.5f;
        void Piece(float x0, float z0, float x1, float z1, bool landing)
        {
            var go = Solid(lv.name + (landing ? " stair landing" : " floor"), new Vector3((x0 + x1) * 0.5f, y, (z0 + z1) * 0.5f), new Vector3(x1 - x0, Wall, z1 - z0), Quaternion.identity, lv.floor, true);
            if (landing && !stairsOpen) Ignore(go);
        }
        Piece(0f, 0f, Cols * Cell, CoreZ0, false);
        Piece(0f, CoreZ0, CoreX0, CoreZ1, false);
        Piece(FlightEast, CoreZ0, CoreX1, CoreZ1, true);
        Piece(CoreX1, CoreZ0, Cols * Cell, CoreZ1, false);
        if (bottom) Piece(CoreX0, CoreZ0, FlightEast, CoreZ1, false);
    }

    void Stubs(Level lv)
    {
        // In rooms of four cells or more, a wall stub or two jutting from a
        // wall along an edge inside the room: an alcove, a corner she cannot
        // see round from the doorway.
        foreach (var r in lv.rooms)
        {
            if (r.cells.Count < 4) continue;
            int want = r.cells.Count >= 8 ? 2 : 1, made = 0;
            var inner = new List<Edge>();
            foreach (var c in r.cells)
            {
                var e = new Vector2Int(c.x + 1, c.y);
                if (e.x < Cols && lv.owner[e.x, e.y] == r.index) inner.Add(new Edge { a = c, b = e });
                var n = new Vector2Int(c.x, c.y + 1);
                if (n.y < Rows && lv.owner[n.x, n.y] == r.index) inner.Add(new Edge { a = c, b = n });
            }
            Shuffle(inner);
            foreach (var ed in inner)
            {
                if (made >= want) break;
                // The edge's two ends; a stub starts at an end on the room's
                // boundary (some cell at that corner is not this room).
                Vector3 e0, e1;
                if (ed.b.x != ed.a.x) { float x = ed.b.x * Cell; e0 = new Vector3(x, lv.y, ed.a.y * Cell); e1 = new Vector3(x, lv.y, (ed.a.y + 1) * Cell); }
                else { float z = ed.b.y * Cell; e0 = new Vector3(ed.a.x * Cell, lv.y, z); e1 = new Vector3((ed.a.x + 1) * Cell, lv.y, z); }
                bool at0 = OnBoundary(lv, r.index, e0), at1 = OnBoundary(lv, r.index, e1);
                if (!at0 && !at1) continue;
                Vector3 from = at0 ? e0 : e1, to = at0 ? e1 : e0;
                float len = 2.0f + (float)rng.NextDouble() * 0.4f;
                Vector3 end = from + (to - from).normalized * len;
                WallBox(lv, from, end, 0f, storyHeight - Wall);
                lv.stubs.Add((from, end));
                made++;
            }
        }
    }

    bool OnBoundary(Level lv, int room, Vector3 corner)
    {
        int ci = Mathf.RoundToInt(corner.x / Cell), cj = Mathf.RoundToInt(corner.z / Cell);
        for (int di = -1; di <= 0; di++)
            for (int dj = -1; dj <= 0; dj++)
            {
                int i = ci + di, j = cj + dj;
                if (i < 0 || j < 0 || i >= Cols || j >= Rows) return true;
                if (lv.owner[i, j] != room) return true;
            }
        return false;
    }

    void Pillars(Level lv)
    {
        foreach (var r in lv.rooms)
        {
            if (r.cells.Count < 6) continue;
            for (int ci = 1; ci < Cols; ci++)
                for (int cj = 1; cj < Rows; cj++)
                {
                    if (lv.owner[ci - 1, cj - 1] != r.index || lv.owner[ci, cj - 1] != r.index || lv.owner[ci - 1, cj] != r.index || lv.owner[ci, cj] != r.index) continue;
                    if (rng.NextDouble() > 0.5) continue;
                    var c = new Vector3(ci * Cell, lv.y + (storyHeight - Wall) * 0.5f, cj * Cell);
                    Solid(lv.name + " pillar", c, new Vector3(0.5f, storyHeight - Wall, 0.5f), Quaternion.identity, lv.wall * 0.92f, true);
                    lv.pillars.Add(new Vector3(ci * Cell, lv.y, cj * Cell));
                }
        }
    }

    // The level's layout, to the log (Tifa on the Quest 8): each room's
    // cells and bounds, each doorway with the wall it is in and the rooms it
    // joins, the stubs and pillars, and the stair core's doorway, so a run's
    // rooms (her journal, her memory file) can be checked against the truth.
    // One line each, every line prefixed, so a filter on "Tifa" keeps them
    // all (logcat splits a message's lines).
    void LogLayout(Level lv, Dictionary<long, float> doors)
    {
        string L(Vector3 p) => $"({p.x:F1}, {p.z:F1})";
        Debug.Log($"Tifa building: layout of the {lv.name} (x east, z north, metres; cells {Cell:F0} m; the stair core x {CoreX0:F0} to {CoreX1:F0}, z {CoreZ0:F0} to {CoreZ1:F0}, its doorway in its south wall z {CoreZ0:F0} from x {CoreDoor0:F1} to {CoreDoor1:F1})");
        foreach (var r in lv.rooms)
        {
            int x0 = int.MaxValue, x1 = int.MinValue, z0 = int.MaxValue, z1 = int.MinValue;
            var cells = new System.Text.StringBuilder();
            foreach (var c in r.cells)
            {
                x0 = Mathf.Min(x0, c.x); x1 = Mathf.Max(x1, c.x + 1); z0 = Mathf.Min(z0, c.y); z1 = Mathf.Max(z1, c.y + 1);
                cells.Append(cells.Length > 0 ? " " : "").Append($"({c.x},{c.y})");
            }
            Debug.Log($"Tifa building: layout {lv.name} room {r.index} \"{r.name}\": {r.cells.Count} cells {cells}, within x {x0 * Cell:F0} to {x1 * Cell:F0}, z {z0 * Cell:F0} to {z1 * Cell:F0}");
        }
        foreach (var kv in doors)
        {
            int ac = (int)(kv.Key >> 20), bc = (int)(kv.Key & 0xfffff);
            var a = new Vector2Int(ac / 100, ac % 100);
            var b = new Vector2Int(bc / 100, bc % 100);
            int ra = lv.owner[a.x, a.y], rb = lv.owner[b.x, b.y];
            string na = ra >= 0 && ra < lv.rooms.Count ? lv.rooms[ra].name : ra.ToString(), nb = rb >= 0 && rb < lv.rooms.Count ? lv.rooms[rb].name : rb.ToString();
            if (b.x != a.x)
            {
                float x = b.x * Cell, zd0 = a.y * Cell + kv.Value, zd1 = zd0 + DoorWidth;
                Debug.Log($"Tifa building: layout {lv.name} doorway between \"{na}\" (west) and \"{nb}\" (east) in the wall x {x:F0}, from z {zd0:F1} to {zd1:F1}");
            }
            else
            {
                float z = b.y * Cell, xd0 = a.x * Cell + kv.Value, xd1 = xd0 + DoorWidth;
                Debug.Log($"Tifa building: layout {lv.name} doorway between \"{na}\" (south) and \"{nb}\" (north) in the wall z {z:F0}, from x {xd0:F1} to {xd1:F1}");
            }
        }
        foreach (var st in lv.stubs) Debug.Log($"Tifa building: layout {lv.name} wall stub from {L(st.from)} to {L(st.to)} in \"{RoomNameAt(lv, (st.from + st.to) * 0.5f + (st.to - st.from).normalized * 0.01f)}\"");
        foreach (var pl in lv.pillars) Debug.Log($"Tifa building: layout {lv.name} pillar at {L(pl)} (0.5 m square) in \"{RoomNameAt(lv, pl + new Vector3(0.3f, 0f, 0.3f))}\"");
    }

    string RoomNameAt(Level lv, Vector3 p)
    {
        int i = Mathf.FloorToInt(p.x / Cell), j = Mathf.FloorToInt(p.z / Cell);
        if (i < 0 || j < 0 || i >= Cols || j >= Rows) return "outside";
        int r = lv.owner[i, j];
        return r >= 0 && r < lv.rooms.Count ? lv.rooms[r].name : (r == -2 ? "stair core" : "no room");
    }

    // ----------------------------------------------------------- the stairs

    void MakeStairs(int bottom, int top)
    {
        // Switchback flights in the core from each story to the next, the
        // roof the last; a mid landing at the west end; a divider between
        // the lanes the whole height; filled under the basement's flights.
        float h = storyHeight, rise = h * 0.5f, run = FlightEast - FlightWest;
        var stairColour = new Color(0.98f, 0.76f, 0.22f);
        for (int l = bottom; l < top; l++)
        {
            float y0 = l * h;
            // Flight 1, south lane: up from the floor (east) to the landing (west).
            Ramp(new Vector3(FlightEast, y0, 0f), new Vector3(FlightWest, y0 + rise, 0f), LaneS0, LaneS1, stairColour);
            var landing = Solid("stair mid landing", new Vector3((CoreX0 + Wall * 0.5f + FlightWest) * 0.5f, y0 + rise - Wall * 0.5f, (LaneS0 + LaneN1) * 0.5f),
                new Vector3(FlightWest - CoreX0 - Wall * 0.5f, Wall, LaneN1 - LaneS0), Quaternion.identity, stairColour, true);
            if (!stairsOpen) Ignore(landing);
            // Flight 2, north lane: from the landing up to the next floor.
            Ramp(new Vector3(FlightWest, y0 + rise, 0f), new Vector3(FlightEast, y0 + h, 0f), LaneN0, LaneN1, stairColour);
        }
        float yb = bottom * h;
        // The divider between the lanes, from the bottom floor to the roof's railing height.
        var divider = Solid("stair divider", new Vector3((FlightWest + FlightEast) * 0.5f, (yb + top * h + 1.1f) * 0.5f, (LaneS1 + LaneN0) * 0.5f),
            new Vector3(run, top * h + 1.1f - yb, LaneN0 - LaneS1), Quaternion.identity, new Color(0.9f, 0.9f, 0.9f), true);
        if (!stairsOpen) Ignore(divider);
        // Under the bottom flights and landing: solid, so nothing walks into the gap.
        Solid("under the stairs", new Vector3((FlightWest + FlightEast) * 0.5f, yb + rise * 0.5f, (LaneN0 + LaneN1) * 0.5f), new Vector3(run, rise, LaneN1 - LaneN0), Quaternion.identity, new Color(0.5f, 0.5f, 0.5f), true);
        Solid("under the landing", new Vector3((CoreX0 + FlightWest) * 0.5f, yb + (rise - Wall) * 0.5f, (LaneS0 + LaneN1) * 0.5f), new Vector3(FlightWest - CoreX0, rise - Wall, LaneN1 - LaneS0), Quaternion.identity, new Color(0.5f, 0.5f, 0.5f), true);
    }

    // The stairs as a thing she sees (Quest 4): a grey post on each floor's
    // stair landing, in line with the core's doorway; its "goes" says where
    // they lead (1 up, 2 down, 3 both). It stands where the text world's
    // stairs stand (scenarios.cpp, the tower: 22.7, 22.5), in the middle of
    // the landing: at first it stood in the landing's far corner, half a
    // metre from two walls, and on the headset she never saw it (in two
    // lives, nothing she knew of north of z 19). Left out of the NavMesh, so
    // the way to the flights round it stays open; her eyes' rays still hit it.
    public static readonly Vector2 StairsLanding = new Vector2(22.7f, 22.0f);
    public static readonly Vector2 StairsPost = new Vector2(22.7f, 22.5f);
    void StairsSign(int l, int goes)
    {
        var go = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
        go.name = "stairs (" + LevelName(l) + ")";
        go.transform.SetParent(structure, true);
        go.transform.localScale = new Vector3(0.35f, 0.65f, 0.35f);
        go.transform.position = new Vector3(StairsPost.x, l * storyHeight + 0.65f, StairsPost.y);
        go.GetComponent<Renderer>().sharedMaterial = Mat("grey");
        Ignore(go);
        var e = go.AddComponent<TifaEntity>();
        e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "stairs" });
        e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "upright" });
        e.tags.Add(new TifaEntity.QualityTag { key = "color", tag = "grey" });
        e.tags.Add(new TifaEntity.QualityTag { key = "goes", tag = goes == 1 ? "up" : (goes == 2 ? "down" : "up and down") });
        e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = 0.65f });
        e.closeUpNumbers.Add(new TifaEntity.QualityNum { key = "temperature", value = 0.3f });
        thingsMade++;
        TifaArt.Dress(go, "stairs", "upright", "grey", 0.35f, 1.3f, 0.35f);
    }

    void Ramp(Vector3 low, Vector3 high, float z0, float z1, Color colour)
    {
        var a = new Vector2(low.x, low.y);
        var b = new Vector2(high.x, high.y);
        var d = b - a;
        float len = d.magnitude;
        float angle = Mathf.Atan2(d.y, d.x) * Mathf.Rad2Deg;
        var up = new Vector2(-d.y, d.x).normalized;
        if (up.y < 0f) up = -up;
        var mid = (a + b) * 0.5f - up * (Wall * 0.5f);
        var go = Solid("stair flight", new Vector3(mid.x, mid.y, (z0 + z1) * 0.5f), new Vector3(len, Wall, z1 - z0), Quaternion.Euler(0f, 0f, angle), colour, true);
        if (!stairsOpen) Ignore(go);
    }

    // --------------------------------------------------------- outside walls

    void MakeOuterWalls(int bottom)
    {
        float w = Cols * Cell, d = Rows * Cell, yb = bottom * storyHeight, top = stories * storyHeight;
        float roofTop = roof ? top + 1.1f : top;  // the parapet round the roof
        var colour = new Color(0.97f, 0.97f, 0.95f);
        void Side(Vector3 c, Vector3 s) => Solid("outer wall", c, s, Quaternion.identity, colour, true);
        float hgt = roofTop - (yb - Wall);
        float cy = (roofTop + yb - Wall) * 0.5f;
        Side(new Vector3(-Wall * 0.5f, cy, d * 0.5f), new Vector3(Wall, hgt, d + 2 * Wall));
        Side(new Vector3(w + Wall * 0.5f, cy, d * 0.5f), new Vector3(Wall, hgt, d + 2 * Wall));
        Side(new Vector3(w * 0.5f, cy, -Wall * 0.5f), new Vector3(w, hgt, Wall));
        Side(new Vector3(w * 0.5f, cy, d + Wall * 0.5f), new Vector3(w, hgt, Wall));
        // A lawn round the building, to stand it on something (no collider):
        // four strips outside the walls, none under the building (Quest 7:
        // one plane under it all showed green through the lobby slab's stair
        // opening, between the lobby and the basement).
        var grass = Mat(new Color(0.42f, 0.72f, 0.36f));
        const float reach = 50f;  // how far the lawn runs out from the walls
        float ox0 = -Wall, ox1 = w + Wall, oz0 = -Wall, oz1 = d + Wall;  // the outer faces of the walls
        void Strip(string name, float x0, float z0, float x1, float z1)
        {
            var lawn = GameObject.CreatePrimitive(PrimitiveType.Plane);  // a Plane is 10 by 10 at scale 1
            lawn.name = "Lawn " + name;
            // The Plane comes with a MeshCollider, added by its class's name: named here, the class
            // stays in the build (as the SphereCollider in MakeThing), so neither the lawn nor your
            // face's Quad logs "Can't add component because class 'MeshCollider' doesn't exist!" at
            // every start (Quest 10, the q15 run's logcat); the lawn wants no collider anyway.
            var meshCollider = lawn.GetComponent<MeshCollider>();
            if (meshCollider != null) Destroy(meshCollider);
            lawn.transform.SetParent(look, false);
            lawn.transform.position = new Vector3((x0 + x1) * 0.5f, -0.1f, (z0 + z1) * 0.5f);
            lawn.transform.localScale = new Vector3((x1 - x0) * 0.1f, 1f, (z1 - z0) * 0.1f);
            lawn.GetComponent<Renderer>().sharedMaterial = grass;
        }
        Strip("west", ox0 - reach, oz0 - reach, ox0, oz1 + reach);
        Strip("east", ox1, oz0 - reach, ox1 + reach, oz1 + reach);
        Strip("south", ox0, oz0 - reach, ox1, oz0);
        Strip("north", ox0, oz1, ox1, oz1 + reach);
    }

    // -------------------------------------------------------------- the roof

    Level MakeRoof(int l)
    {
        var lv = new Level { index = l, name = "roof", y = l * storyHeight, isRoof = true, wall = new Color(0.95f, 0.95f, 0.95f), floor = new Color(0.55f, 0.56f, 0.6f) };
        lv.owner = new int[Cols, Rows];
        Slab(lv, false);
        float y = lv.y, hb = 3f;
        var colour = new Color(0.95f, 0.7f, 0.3f);
        // The stair house over the core, with its door to the roof, and a
        // railing where the lane ends with no flight above it.
        WallSegment(lv, new Vector3(CoreX0, y, CoreZ0), new Vector3(CoreX1, y, CoreZ0), hb, CoreDoor0 - CoreX0);
        WallBox(lv, new Vector3(CoreX0, y, CoreZ0), new Vector3(CoreX0, y, CoreZ1), 0f, hb);
        WallBox(lv, new Vector3(CoreX1, y, CoreZ0), new Vector3(CoreX1, y, CoreZ1), 0f, hb);
        WallBox(lv, new Vector3(CoreX0, y, CoreZ1), new Vector3(CoreX1, y, CoreZ1), 1.1f, hb);
        Solid("stair house roof", new Vector3((CoreX0 + CoreX1) * 0.5f, y + hb + Wall * 0.5f, (CoreZ0 + CoreZ1) * 0.5f), new Vector3(CoreX1 - CoreX0 + Wall, Wall, CoreZ1 - CoreZ0 + Wall), Quaternion.identity, colour, true);
        WallBox(lv, new Vector3(FlightEast, y, CoreZ0), new Vector3(FlightEast, y, LaneS1 + 0.1f), 0f, 1.1f);
        // Things on the roof: planters, benches, the warm air units, the water
        // tank, a seed bin and the pigeons.
        var room = new Room { name = "roof", index = 0 };
        for (int i = 0; i < Cols; i++) for (int j = 0; j < Rows; j++) if (!(j == Rows - 1 && (i == 4 || i == 5))) { room.cells.Add(new Vector2Int(i, j)); lv.owner[i, j] = 0; }
        for (int i = 4; i <= 5; i++) lv.owner[i, Rows - 1] = -2;
        lv.rooms.Add(room);
        Things(lv, room);
        foreach (var c in room.cells) lv.stops.Add(CellCentre(lv, c));
        Sign(lv);
        return lv;
    }

    void Sign(Level lv)
    {
        var holder = new GameObject(lv.name + " sign").transform;
        holder.SetParent(look, false);
        holder.position = new Vector3((CoreDoor0 + CoreDoor1) * 0.5f, lv.y + 2.75f, CoreZ0 - Wall * 0.5f - 0.02f);
        // Read from the floor, south of the core, looking north (+z): a
        // world-space panel reads the right way round from the side its +z
        // points away from, so it is not turned (Tifa on the Quest 5: turned
        // half round, "LOBBY" read mirrored from the hall, the user saw).
        holder.rotation = Quaternion.identity;
        var panel = TifaVrUi.Make(holder, "Sign", 2.2f, 0.45f, 300, TextAnchor.MiddleCenter);
        panel.text.text = lv.name.ToUpperInvariant();
        panel.text.color = new Color(0.15f, 0.15f, 0.2f);
        if (panel.backing != null) panel.backing.color = new Color(1f, 1f, 1f, 0.85f);
    }

    // ------------------------------------------------------------- things

    struct Spec
    {
        public string name, shape, colour, detail, finish;
        public float w, h, d, temp, pain;
        public bool noise;
    }

    static Spec Box(string name, string colour, float w, float h, float d) => new Spec { name = name, shape = "box", colour = colour, w = w, h = h, d = d, temp = 0.3f };
    static Spec Ball(string name, string colour, float dia) => new Spec { name = name, shape = "round", colour = colour, w = dia, h = dia, d = dia, temp = 0.3f };
    static Spec Upright(string name, string colour, float dia, float h) => new Spec { name = name, shape = "upright", colour = colour, w = dia, h = h, d = dia, temp = 0.3f };
    static Spec Flat(string name, string colour, float w, float d) => new Spec { name = name, shape = "flat", colour = colour, w = w, h = 0.06f, d = d, temp = 0.3f };
    static Spec Hot(Spec s, float temp, float pain) { s.temp = temp; s.pain = pain; return s; }
    static Spec Temp(Spec s, float temp) { s.temp = temp; return s; }
    static Spec Detail(Spec s, string detail, string finish) { s.detail = detail; s.finish = finish; return s; }

    string AnyBright() => Bright[rng.Next(Bright.Length)];

    List<Spec> Furnish(string room)
    {
        var l = new List<Spec>();
        switch (room)
        {
            case "hall":
                // Your room of 25 October lives on here: the twins, the big
                // silver boxes (a hot one and a cool one), the ball, the box
                // that read greyish pink, by the dock.
                l.Add(Box("twin", "blue", 1.6f, 1.6f, 1.6f)); l.Add(Box("twin", "blue", 1.6f, 1.6f, 1.6f));
                l.Add(Hot(Box("hot big silver box", "silver", 1.2f, 1.2f, 1.2f), 0.95f, 0.95f));
                l.Add(Temp(Box("cool big silver box", "silver", 1.6f, 1.6f, 1.6f), 0.2f));
                l.Add(Ball("ball", "red", 0.4f));
                var noiseBox = Box("noise box", "brown", 0.6f, 0.6f, 0.6f); noiseBox.noise = true; l.Add(noiseBox);
                l.Add(Upright("plant", "green", 0.5f, 1.2f)); l.Add(Upright("plant", "green", 0.5f, 1.2f));
                l.Add(Box("reception desk", "white", 2.0f, 1.0f, 0.8f));
                break;
            case "cafe":
                l.Add(Hot(Box("coffee machine", "silver", 0.6f, 0.7f, 0.5f), 0.85f, 0.7f));
                l.Add(Temp(Box("cool silver cabinet", "silver", 0.6f, 0.7f, 0.5f), 0.2f));
                l.Add(Box("table", "white", 1.0f, 0.75f, 1.0f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f));
                break;
            case "mail room": l.Add(Box("parcel", "brown", 0.5f, 0.4f, 0.4f)); l.Add(Box("parcel", "brown", 0.6f, 0.5f, 0.5f)); l.Add(Upright("post box", "red", 0.5f, 1.2f)); break;
            case "security office": l.Add(Box("desk", "grey", 1.2f, 0.75f, 0.7f)); l.Add(Temp(Box("screen", "black", 0.6f, 0.5f, 0.3f), 0.6f)); break;
            case "lounge": l.Add(Box("sofa", AnyBright(), 1.8f, 0.7f, 0.8f)); l.Add(Upright("lamp", "yellow", 0.35f, 1.4f)); l.Add(Flat("rug", AnyBright(), 1.4f, 1.0f)); break;
            case "restroom": l.Add(Box("sink", "white", 0.6f, 0.9f, 0.5f)); l.Add(Upright("bin", "grey", 0.4f, 0.7f)); break;
            case "cloakroom": l.Add(Upright("coat stand", "brown", 0.4f, 1.8f)); l.Add(Box("bench", "brown", 1.4f, 0.45f, 0.45f)); break;
            case "library": l.Add(Box("book pile", AnyBright(), 0.5f, 0.4f, 0.4f)); l.Add(Box("reading chair", "red", 0.7f, 0.8f, 0.7f)); l.Add(Upright("lamp", "yellow", 0.35f, 1.4f)); l.Add(Box("book pile", AnyBright(), 0.4f, 0.5f, 0.4f)); break;
            case "playroom": l.Add(Ball("ball", "red", 0.4f)); l.Add(Ball("ball", "blue", 0.35f)); l.Add(Ball("ball", "yellow", 0.45f)); l.Add(Box("toy box", "purple", 0.8f, 0.6f, 0.6f)); l.Add(Flat("play mat", "blue", 1.6f, 1.6f)); break;
            case "classroom": l.Add(Box("desk", "white", 1.2f, 0.75f, 0.7f)); l.Add(Box("desk", "white", 1.2f, 0.75f, 0.7f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f)); break;
            case "reading nook": l.Add(Flat("cushion", "pink", 0.8f, 0.8f)); l.Add(Upright("lamp", "yellow", 0.35f, 1.4f)); break;
            case "art room": l.Add(Upright("easel", "brown", 0.6f, 1.6f)); l.Add(Ball("paint pot", "orange", 0.3f)); l.Add(Box("table", "white", 1.2f, 0.75f, 0.8f)); break;
            case "office": l.Add(Box("desk", "brown", 1.4f, 0.75f, 0.7f)); l.Add(Box("chair", "black", 0.5f, 0.5f, 0.5f)); l.Add(Upright("filing cabinet", "grey", 0.6f, 1.3f)); l.Add(Upright("plant", "green", 0.45f, 1.0f)); break;
            case "dining hall": l.Add(Box("table", "brown", 1.4f, 0.75f, 0.9f)); l.Add(Box("table", "brown", 1.4f, 0.75f, 0.9f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f)); l.Add(Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f)); break;
            case "kitchen":
                l.Add(Hot(Box("stove", "silver", 0.9f, 0.9f, 0.7f), 0.95f, 0.95f));
                l.Add(Temp(Box("cabinet", "silver", 0.9f, 0.9f, 0.7f), 0.2f));
                l.Add(Temp(Upright("fridge", "white", 0.8f, 1.8f), 0.1f)); l.Add(Box("table", "white", 1.0f, 0.75f, 0.8f));
                break;
            case "meeting room": l.Add(Box("long table", "white", 2.4f, 0.75f, 1.0f)); l.Add(Box("chair", "black", 0.5f, 0.5f, 0.5f)); l.Add(Box("chair", "black", 0.5f, 0.5f, 0.5f)); break;
            case "pantry": l.Add(Box("crate", "brown", 0.6f, 0.6f, 0.6f)); l.Add(Upright("bin", "grey", 0.4f, 0.7f)); l.Add(Box("sack", "yellow", 0.6f, 0.4f, 0.4f)); break;
            case "store room": l.Add(Box("crate", "brown", 0.7f, 0.7f, 0.7f)); l.Add(Box("crate", "brown", 0.6f, 0.6f, 0.6f)); l.Add(Box("crate", "orange", 0.6f, 0.6f, 0.6f)); break;
            case "gallery": l.Add(Upright("statue", "white", 0.6f, 1.6f)); l.Add(Upright("statue", "black", 0.5f, 1.4f)); l.Add(Ball("vase", "purple", 0.45f)); l.Add(Upright("sculpture", "red", 0.5f, 1.2f)); break;
            case "lab": l.Add(Box("bench", "white", 1.6f, 0.9f, 0.7f)); l.Add(Temp(Box("machine", "grey", 0.8f, 0.8f, 0.8f), 0.6f)); l.Add(Ball("flask", "green", 0.25f)); l.Add(Ball("flask", "blue", 0.25f)); break;
            case "workshop":
                // The workshop's three again: a radio with buttons, a plain
                // crate, a polished vase (the lifestyles' focuses).
                l.Add(Detail(Box("radio", "black", 0.45f, 0.3f, 0.25f), "buttons", ""));
                l.Add(Detail(Box("crate", "brown", 0.7f, 0.6f, 0.6f), "", "plain"));
                l.Add(Detail(Ball("vase", "blue", 0.4f), "", "polished"));
                l.Add(Box("toolbox", "red", 0.6f, 0.35f, 0.35f));
                break;
            case "server room": l.Add(Temp(Upright("server rack", "black", 0.7f, 2.0f), 0.7f)); l.Add(Temp(Upright("server rack", "black", 0.7f, 2.0f), 0.7f)); l.Add(Temp(Box("cooler", "silver", 1.0f, 1.2f, 0.6f), 0.15f)); break;
            case "archive": l.Add(Box("crate", "brown", 0.6f, 0.6f, 0.6f)); l.Add(Upright("filing cabinet", "grey", 0.6f, 1.3f)); l.Add(Box("box file", "blue", 0.4f, 0.3f, 0.3f)); break;
            case "studio": l.Add(Upright("easel", "brown", 0.6f, 1.6f)); l.Add(Upright("stool", AnyBright(), 0.35f, 0.6f)); l.Add(Upright("lamp", "white", 0.35f, 1.5f)); break;
            case "gym": l.Add(Flat("mat", "blue", 1.8f, 0.9f)); l.Add(Flat("mat", "red", 1.8f, 0.9f)); l.Add(Ball("exercise ball", "purple", 0.7f)); l.Add(Box("bench", "black", 1.5f, 0.45f, 0.4f)); l.Add(Ball("weight", "black", 0.3f)); break;
            case "apartment": l.Add(Box("bed", AnyBright(), 2.0f, 0.5f, 1.4f)); l.Add(Box("table", "brown", 0.9f, 0.75f, 0.9f)); l.Add(Upright("lamp", "yellow", 0.35f, 1.4f)); l.Add(Upright("plant", "green", 0.45f, 1.0f)); break;
            case "nursery": l.Add(Box("cot", "white", 1.2f, 0.9f, 0.7f)); l.Add(Ball("ball", "pink", 0.3f)); l.Add(Box("toy box", "yellow", 0.7f, 0.5f, 0.5f)); break;
            case "laundry": l.Add(Temp(Box("washing machine", "white", 0.7f, 0.9f, 0.7f), 0.5f)); l.Add(Temp(Box("dryer", "white", 0.7f, 0.9f, 0.7f), 0.55f)); l.Add(Box("basket", "blue", 0.6f, 0.4f, 0.4f)); break;
            case "parking": l.Add(Upright("barrel", "orange", 0.6f, 0.95f)); l.Add(Upright("barrel", "blue", 0.6f, 0.95f)); l.Add(Box("trolley", "grey", 0.9f, 0.9f, 0.6f)); l.Add(Upright("cone", "orange", 0.35f, 0.6f)); l.Add(Box("crate", "brown", 0.7f, 0.7f, 0.7f)); break;
            case "storage": l.Add(Box("crate", "brown", 0.7f, 0.7f, 0.7f)); l.Add(Box("crate", "brown", 0.6f, 0.6f, 0.6f)); l.Add(Box("crate", "green", 0.6f, 0.6f, 0.6f)); l.Add(Upright("barrel", "red", 0.6f, 0.95f)); break;
            case "boiler room":
                l.Add(Hot(Upright("boiler", "silver", 1.0f, 2.0f), 0.95f, 0.9f));
                l.Add(Temp(Upright("water tank", "silver", 1.0f, 2.0f), 0.25f));
                l.Add(Box("tool chest", "red", 0.8f, 0.9f, 0.5f));
                break;
            case "utility room": l.Add(Upright("bin", "grey", 0.5f, 0.8f)); l.Add(Box("fuse box", "grey", 0.6f, 0.8f, 0.3f)); l.Add(Box("crate", "brown", 0.6f, 0.6f, 0.6f)); break;
            case "roof":
                l.Add(Box("planter", "green", 1.4f, 0.6f, 0.6f)); l.Add(Box("planter", "green", 1.4f, 0.6f, 0.6f)); l.Add(Box("planter", "green", 1.4f, 0.6f, 0.6f));
                l.Add(Box("bench", "brown", 1.6f, 0.45f, 0.5f)); l.Add(Box("bench", "brown", 1.6f, 0.45f, 0.5f));
                l.Add(Temp(Box("air unit", "silver", 1.0f, 0.9f, 1.0f), 0.6f)); l.Add(Temp(Box("air unit", "silver", 1.0f, 0.9f, 1.0f), 0.6f));
                l.Add(Temp(Upright("water tank", "silver", 1.2f, 2.2f), 0.3f));
                l.Add(Detail(Box("seed bin", "brown", 0.6f, 0.6f, 0.6f), "seed", ""));
                for (int k = 0; k < 6; k++) l.Add(Ball("pigeon", "grey", 0.2f));
                break;
        }
        return l;
    }

    // A few things any room may have besides its own.
    Spec Extra()
    {
        switch (rng.Next(8))
        {
            case 0: return Box("chair", AnyBright(), 0.5f, 0.5f, 0.5f);
            case 1: return Upright("plant", "green", 0.45f, 1.1f);
            case 2: return Box("crate", "brown", 0.6f, 0.6f, 0.6f);
            case 3: return Ball("ball", AnyBright(), 0.35f);
            case 4: return Upright("figure", AnyBright(), 0.5f, 1.0f);
            case 5: return Flat("mat", AnyBright(), 1.0f, 1.0f);
            case 6: return Box("box", AnyBright(), 0.4f, 0.4f, 0.4f);
            default: return Upright("bin", "grey", 0.4f, 0.7f);
        }
    }

    void Things(Level lv, Room r)
    {
        var specs = Furnish(r.name);
        int extras = r.name == "roof" ? 0 : Mathf.Clamp(r.cells.Count / 2, 1, 4);
        for (int k = 0; k < extras; k++) specs.Add(Extra());
        // A cell for each: the big ones (over 1.2 m) only in a cell with the
        // room all round it, so no doorway is blocked; the rest at a cell's
        // middle give or take a metre, so a doorway (on a cell's edge) stays clear.
        var free = new List<Vector2Int>(r.cells);
        Shuffle(free);
        var usedCells = new Dictionary<Vector2Int, int>();
        bool twinsPlaced = false;
        Vector3 twinAt = Vector3.zero;
        foreach (var s in specs)
        {
            bool big = Mathf.Max(s.w, s.d) > 1.25f;
            Vector2Int cellAt = new Vector2Int(-1, -1);
            if (s.name == "twin" && twinsPlaced)
            {
                MakeThing(lv, s, twinAt + new Vector3(1.6f, 0f, 0f));
                continue;
            }
            foreach (var c in free)
            {
                usedCells.TryGetValue(c, out int n);
                if (n >= (lv.isRoof ? 2 : 1)) continue;
                if (big && !Inner(lv, r, c)) continue;
                if (lv.index == 0 && c == new Vector2Int(4, 1)) continue;  // the dock's cell in the lobby
                cellAt = c;
                break;
            }
            if (cellAt.x < 0) continue;
            usedCells[cellAt] = (usedCells.TryGetValue(cellAt, out int had) ? had : 0) + 1;
            var centre = CellCentre(lv, cellAt);
            float give = big ? 0.15f : 1.0f - Mathf.Max(s.w, s.d) * 0.5f;
            var at = centre + new Vector3(((float)rng.NextDouble() * 2f - 1f) * Mathf.Max(0f, give), 0f, ((float)rng.NextDouble() * 2f - 1f) * Mathf.Max(0f, give));
            if (s.name == "twin") { at = centre - new Vector3(0.8f, 0f, 0f); twinAt = at; twinsPlaced = true; }
            MakeThing(lv, s, at);
        }
    }

    bool Inner(Level lv, Room r, Vector2Int c)
    {
        foreach (var d in Steps4)
        {
            var nb = c + d;
            if (nb.x < 0 || nb.y < 0 || nb.x >= Cols || nb.y >= Rows || lv.owner[nb.x, nb.y] != r.index) return false;
        }
        return true;
    }

    void MakeThing(Level lv, Spec s, Vector3 floorAt)
    {
        PrimitiveType prim = s.shape == "round" ? PrimitiveType.Sphere : s.shape == "upright" ? PrimitiveType.Cylinder : PrimitiveType.Cube;
        var go = GameObject.CreatePrimitive(prim);
        // CreatePrimitive adds a sphere's collider by its class name only, and a
        // build strips SphereCollider when no scene or script names it: on the
        // headset the round things (the red ball, the vases, the pigeons) had no
        // collider, so her eyes' rays and the NavMesh went through them ("Can't
        // add component because class 'SphereCollider' doesn't exist!"). Named
        // here, the class stays in the build and every round thing is solid.
        if (prim == PrimitiveType.Sphere && go.GetComponent<SphereCollider>() == null) go.AddComponent<SphereCollider>();
        go.name = s.name + " (" + lv.name + ")";
        go.transform.SetParent(structure, true);
        var scale = prim == PrimitiveType.Cylinder ? new Vector3(s.w, s.h * 0.5f, s.d) : new Vector3(s.w, s.h, s.d);
        go.transform.localScale = scale;
        go.transform.position = floorAt + Vector3.up * (s.h * 0.5f);
        // Turned any way but the twins (side by side, as in your room).
        go.transform.rotation = Quaternion.Euler(0f, s.shape == "round" || s.name == "twin" ? 0f : (float)rng.NextDouble() * 360f, 0f);
        go.GetComponent<Renderer>().sharedMaterial = Mat(s.colour);
        var e = go.AddComponent<TifaEntity>();
        e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "object" });
        e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = s.shape });
        e.tags.Add(new TifaEntity.QualityTag { key = "color", tag = s.colour });
        if (!string.IsNullOrEmpty(s.detail)) e.tags.Add(new TifaEntity.QualityTag { key = "detail", tag = s.detail });
        if (!string.IsNullOrEmpty(s.finish)) e.tags.Add(new TifaEntity.QualityTag { key = "finish", tag = s.finish });
        e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = Mathf.Clamp01(0.5f * Mathf.Max(s.w, Mathf.Max(s.h, s.d))) });
        e.closeUpNumbers.Add(new TifaEntity.QualityNum { key = "temperature", value = s.temp });
        e.painOnContact = s.pain;
        // Quest 15: every thing but a flat one is an obstacle in her floor map (not walkable: a hole
        // in the map, as a thing taller than the map's step always was); a mat or a rug is walked on.
        if (s.shape != "flat" && thingsInFloorMap == ThingsInFloorMap.Obstacles)
        {
            // A thing the map's step would take for floor (a chair, a crate, a desk, a ball): its own
            // collider stays out of the map, and a box where it stands is marked not walkable. The
            // map keeps her body's half metre (its agent radius) clear of whatever is not walkable,
            // of such a box as of a wall (q24 on the headset: boxes of the thing's own size and
            // 0.25 m closed off ten rooms of forty-three, one more than q23's things marked not
            // walkable themselves). So the box is smaller than the thing by that half metre less
            // thingMargin, and the hole in the map comes out as the thing and thingMargin round it.
            // The map marks the cells of its grid whose middle lies in the box, so a box is never
            // narrower than a cell and a half: turned any way and standing anywhere, it then holds
            // the middle of a cell (q24c's boxes a hand wide marked no cell at all for most small
            // things, which left them neither bumps nor holes: the map ran through them; q24d's
            // of a cell and a quarter missed for one bin turned 45 degrees). A small thing's hole
            // comes out about 0.4 m round it.
            // A thing taller than the step is in the map as it always was.
            if (s.h <= NavMesh.GetSettingsByID(0).agentClimb + 0.01f)
            {
                var skip = go.AddComponent<NavMeshModifier>();
                skip.ignoreFromBuild = true;
                var box = go.AddComponent<NavMeshModifierVolume>();
                box.area = NotWalkableArea;
                var map = NavMesh.GetSettingsByID(0);
                float less = 2f * (map.agentRadius - thingMargin);
                float least = 1.5f * (map.overrideVoxelSize ? map.voxelSize : map.agentRadius / 3f);
                float wide = Mathf.Max(least, s.w - less), deep = Mathf.Max(least, s.d - less);
                // In the thing's own space: a cube and a ball are 1 across, a cylinder 1 across and 2 high.
                float high = prim == PrimitiveType.Cylinder ? 2f : 1f;
                float down = 0.3f * high / Mathf.Max(0.05f, s.h);  // 0.3 m below its foot, so the floor under it is inside the box
                box.size = new Vector3(wide / Mathf.Max(0.05f, s.w), high + down, deep / Mathf.Max(0.05f, s.d));
                box.center = new Vector3(0f, -0.5f * down, 0f);
                holes.Add(new Hole { t = go.transform, skip = skip, box = box });
            }
            obstacles.Add(go.transform);
            mappedAt.Add(go.transform.position);
            lastAt.Add(go.transform.position);
        }
        // Quest 14: what a push does to it (its mass, whether it rolls, rocks or is fixed), from
        // its bulk, its shape and a number of its own; nothing is drawn from the building's dice.
        TifaTouch.Weigh(e, s.name, s.shape, s.w, s.h, s.d, seed, thingsMade);
        // Any thing may be where a noise comes from now and then (Update):
        // told to her body as TifaNoise would, without one component each.
        noisy.Add(go.transform);
        thingsMade++;
        lv.freeSpots.Add(floorAt);
        TifaArt.Dress(go, s.name, s.shape, s.colour, s.w, s.h, s.d);
    }

    // ------------------------------------------------- things with state (q37)

    // The building's room at a point: its level and the room's index on it (y -1: in no room).
    Vector2Int RoomAt(Vector3 p)
    {
        foreach (var lv in levels)
        {
            if (lv.isRoof || p.y < lv.y - 0.5f || p.y >= lv.y + storyHeight - 0.5f) continue;
            int i = Mathf.FloorToInt(p.x / Cell), j = Mathf.FloorToInt(p.z / Cell);
            if (i < 0 || j < 0 || i >= Cols || j >= Rows) return new Vector2Int(lv.index, -1);
            int r = lv.owner[i, j];
            return new Vector2Int(lv.index, r >= 0 ? r : -1);
        }
        return new Vector2Int(-99, -1);
    }

    // As the text world's make_story does them, on dice of their own (seed * 104729 + (floor + 11) * 7919 + 22), in the
    // same order: the doors, then the lights, then the cups and bottles, then who shuts doors behind them.
    void MakeStates()
    {
        var st = gameObject.AddComponent<TifaStates>();
        st.roomAt = RoomAt;
        if (tifa != null) st.tifa = tifa.transform;
        if (player != null) st.wearer = player.GetComponent<TifaVrPlayer>();  // q41: the wearer and the doors
        st.Materials(Mat(new Color(1f, 0.95f, 0.7f)), Mat(new Color(0.22f, 0.22f, 0.24f)));
        var walkers = new List<TifaWalker>(peopleRoot.GetComponentsInChildren<TifaWalker>());
        st.people.AddRange(walkers);
        // q41 (25 November): people who ask her for something in words, now and then (TifaAskers, in TifaStates.cs).
        if (peopleAsk && tifa != null)
        {
            var askers = gameObject.AddComponent<TifaAskers>();
            askers.states = st;
            askers.client = tifa.GetComponent<TifaClient>();
        }
        foreach (var lv in levels)
        {
            if (lv.isRoof) continue;
            var dice = new System.Random(unchecked(seed * 104729 + (lv.index + 11) * 7919 + 22));
            // The doorways between rooms, in a fixed order, each with its two ends and its rooms.
            var keys = new List<long>(lv.doors.Keys);
            keys.Sort();
            var gaps = new List<(Vector3 d0, Vector3 d1, int ra, int rb)>();
            foreach (var key in keys)
            {
                int ka = (int)(key >> 20), kb = (int)(key & 0xfffff);
                var a = new Vector2Int(ka / 100, ka % 100);
                var b = new Vector2Int(kb / 100, kb % 100);
                int ra = lv.owner[a.x, a.y], rb = lv.owner[b.x, b.y];
                if (ra < 0 || rb < 0) continue;
                Vector3 p0, p1;
                if (b.x != a.x) { float x = b.x * Cell; p0 = new Vector3(x, lv.y, a.y * Cell); p1 = new Vector3(x, lv.y, (a.y + 1) * Cell); }
                else { float z = b.y * Cell; p0 = new Vector3(a.x * Cell, lv.y, z); p1 = new Vector3((a.x + 1) * Cell, lv.y, z); }
                var dir = (p1 - p0).normalized;
                float at = lv.doors[key];
                gaps.Add((p0 + dir * at, p0 + dir * (at + DoorWidth), ra, rb));
            }
            if (doors)
                foreach (var g in gaps)
                {
                    if (dice.NextDouble() >= 0.5) continue;
                    bool shut = dice.NextDouble() < 0.35;
                    MakeDoor(lv, st, g.d0, g.d1, g.ra, g.rb, shut, dice.NextDouble() < 0.5 ? "brown" : "white");
                }
            if (lights)
                foreach (var r in lv.rooms)
                {
                    if (!(lv.index == 0 && r.index == 0) && dice.NextDouble() < 0.25) { st.SetLight(lv.index, r.index, false); st.darkAtStart++; }
                    foreach (var g in gaps)
                    {
                        if (g.ra != r.index && g.rb != r.index) continue;
                        // Beside the doorway, 0.25 m past its far end (or before its near one), on the room's side.
                        var along = (g.d1 - g.d0).normalized;
                        var normal = new Vector3(-along.z, 0f, along.x);
                        var inside = CellCentre(lv, r.cells[0]) - g.d0;
                        float side = Vector3.Dot(inside, normal) >= 0f ? 1f : -1f;
                        var spot = g.d1 + along * 0.25f;  // (a doorway ends at most 3.4 m along its 4 m edge: there is always room past it)
                        MakeSwitch(lv, st, r, spot + normal * side * (0.5f * Wall + 0.02f), normal * side);
                        break;
                    }
                    MakeLamp(lv, st, r);
                }
            if (cups)
                foreach (var r in lv.rooms)
                {
                    string n = r.name;
                    bool cup = n == "cafe" || n == "kitchen" || n == "pantry" || n == "dining hall" || n == "lounge" || n == "meeting room" || n == "office" ||
                               n == "hall" || n == "library" || n == "reading nook";
                    bool bottle = n == "cafe" || n == "kitchen" || n == "pantry" || n == "dining hall";
                    for (int k = 0; k < 2; k++)
                    {
                        if (!(k == 0 ? cup : bottle) || dice.NextDouble() >= 0.8) continue;
                        for (int tries = 0; tries < 12 && r.cells.Count > 0; tries++)
                        {
                            var c = r.cells[dice.Next(r.cells.Count)];
                            var spot = new Vector3((c.x + 0.2f + 0.6f * (float)dice.NextDouble()) * Cell, lv.y, (c.y + 0.2f + 0.6f * (float)dice.NextDouble()) * Cell);
                            bool free = true;
                            foreach (var col in Physics.OverlapSphere(spot + Vector3.up * 0.4f, 0.8f))
                                if (col.GetComponentInParent<TifaEntity>() != null || col.GetComponentInParent<TifaWalker>() != null) free = false;
                            foreach (var pl in lv.pillars) if (Mathf.Abs(pl.x - spot.x) < 1f && Mathf.Abs(pl.z - spot.z) < 1f) free = false;
                            if (!free) continue;
                            string[] cupColours = { "white", "blue", "red", "yellow" }, bottleColours = { "green", "blue", "white" };
                            string colour = k == 0 ? cupColours[dice.Next(4)] : bottleColours[dice.Next(3)];
                            MakeSmall(lv, st, k == 0 ? "cup" : "bottle", colour, k == 0 ? 0.09f : 0.08f, k == 0 ? 0.11f : 0.28f, spot, (float)dice.NextDouble() * 360f);
                            break;
                        }
                    }
                }
            if (doors)
                foreach (var w in walkers)
                    if (Mathf.Abs(w.transform.position.y - w.GetComponent<NavMeshAgent>().baseOffset - lv.y) < 1f) w.shutsDoors = dice.NextDouble() < 0.3;
        }
        Debug.Log("Tifa building: things with state (q37): " + st.Report());
    }

    void MakeDoor(Level lv, TifaStates st, Vector3 d0, Vector3 d1, int ra, int rb, bool shut, string colour)
    {
        var root = new GameObject("door (" + lv.name + ")");
        root.transform.SetParent(structure, true);
        root.AddComponent<NavMeshModifier>().ignoreFromBuild = true;  // not in the floor map: the body's map knows the way through
        var along = (d1 - d0).normalized;
        root.transform.position = d0;
        root.transform.rotation = Quaternion.FromToRotation(Vector3.right, along);
        var swing = new GameObject("hinge").transform;
        swing.SetParent(root.transform, false);
        float w = DoorWidth - 0.04f, h = DoorHeight - 0.03f;
        var panel = GameObject.CreatePrimitive(PrimitiveType.Cube);
        panel.name = "door";
        panel.transform.SetParent(swing, false);
        panel.transform.localPosition = new Vector3(0.02f + 0.5f * w, 0.5f * h + 0.01f, 0f);
        panel.transform.localScale = new Vector3(w, h, 0.05f);
        panel.GetComponent<Renderer>().sharedMaterial = Mat(colour);
        var knob = GameObject.CreatePrimitive(PrimitiveType.Cube);  // its handle, both faces
        knob.name = "handle";
        UnityEngine.Object.Destroy(knob.GetComponent<Collider>());
        knob.transform.SetParent(swing, false);
        knob.transform.localPosition = new Vector3(0.02f + w - 0.15f, 1.0f, 0f);
        knob.transform.localScale = new Vector3(0.06f, 0.05f, 0.16f);
        knob.GetComponent<Renderer>().sharedMaterial = Mat("silver");
        var e = panel.AddComponent<TifaEntity>();
        e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "object" });
        e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "flat" });
        e.tags.Add(new TifaEntity.QualityTag { key = "color", tag = colour });
        e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = 0.5f });
        e.closeUpNumbers.Add(new TifaEntity.QualityNum { key = "temperature", value = 0.3f });
        e.mass = 25f;
        e.fixedInPlace = true;
        e.weighed = true;
        e.wide = 0.9f;
        e.tall = 2f;
        e.vol = 0.9f * 2f * 0.04f;
        var door = root.AddComponent<TifaDoor>();
        door.level = lv.index;
        door.roomA = ra;
        door.roomB = rb;
        door.gap0 = d0;
        door.gap1 = d1;
        door.entity = e;
        door.swingRoot = swing;
        door.Set(shut, d0 - door.Normal);  // (open at the start: swung to one side)
        st.doors.Add(door);
        st.doorsMade++;
        if (shut) st.doorsShutAtStart++;
    }

    void MakeSwitch(Level lv, TifaStates st, Room r, Vector3 at, Vector3 facing)
    {
        var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
        go.name = "light switch (" + lv.name + ")";
        go.transform.SetParent(structure, true);
        go.transform.position = at + Vector3.up * 1.15f;
        go.transform.rotation = Quaternion.LookRotation(facing);
        go.transform.localScale = new Vector3(0.08f, 0.12f, 0.03f);
        go.GetComponent<Renderer>().sharedMaterial = Mat("white");
        go.AddComponent<NavMeshModifier>().ignoreFromBuild = true;
        var e = go.AddComponent<TifaEntity>();
        e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "object" });
        e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "box" });
        e.tags.Add(new TifaEntity.QualityTag { key = "color", tag = "white" });
        e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = 0.06f });
        e.closeUpNumbers.Add(new TifaEntity.QualityNum { key = "temperature", value = 0.3f });
        e.mass = 0.1f;
        e.fixedInPlace = true;
        e.weighed = true;
        e.wide = 0.08f;
        e.tall = 0.12f;
        e.vol = 0.08f * 0.12f * 0.03f;
        var sw = go.AddComponent<TifaSwitch>();
        sw.level = lv.index;
        sw.room = r.index;
        sw.entity = e;
        e.thingState = st.Dark(lv.index, r.index) ? "off" : "on";
        st.switches.Add(sw);
        st.switchesMade++;
    }

    // A lamp under the ceiling of the room's first cell: lit, or grey when the room is dark.
    void MakeLamp(Level lv, TifaStates st, Room r)
    {
        var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
        go.name = "lamp (" + lv.name + ")";
        UnityEngine.Object.Destroy(go.GetComponent<Collider>());
        go.transform.SetParent(look, true);
        go.transform.position = CellCentre(lv, r.cells[0]) + Vector3.up * (storyHeight - Wall - 0.06f);
        go.transform.localScale = new Vector3(0.9f, 0.06f, 0.9f);
        st.AddLamp(lv.index, r.index, go.GetComponent<Renderer>());
    }

    // A cup or a bottle (her hand can carry it), not in the floor map, weighed by its own number; nothing drawn from
    // the building's dice and not among the things a noise comes from.
    void MakeSmall(Level lv, TifaStates st, string name, string colour, float w, float h, Vector3 floorAt, float turn)
    {
        var go = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
        go.name = name + " (" + lv.name + ")";
        go.transform.SetParent(structure, true);
        go.transform.localScale = new Vector3(w, h * 0.5f, w);
        go.transform.position = floorAt + Vector3.up * (h * 0.5f);
        go.transform.rotation = Quaternion.Euler(0f, turn, 0f);
        go.GetComponent<Renderer>().sharedMaterial = Mat(colour);
        go.AddComponent<NavMeshModifier>().ignoreFromBuild = true;
        var e = go.AddComponent<TifaEntity>();
        e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "object" });
        e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "upright" });
        e.tags.Add(new TifaEntity.QualityTag { key = "color", tag = colour });
        e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = Mathf.Clamp01(0.5f * Mathf.Max(w, h)) });
        e.closeUpNumbers.Add(new TifaEntity.QualityNum { key = "temperature", value = 0.3f });
        TifaTouch.Weigh(e, name, "upright", w, h, w, seed, 100000 + st.cupsMade);
        st.cupsMade++;
        TifaArt.Dress(go, name, "upright", colour, w, h, w);
    }

    // ------------------------------------------------------------ people

    static readonly string[] Names = { "Max", "Lee", "Kim", "Ray", "Mia", "Tom", "Eve", "Zoe", "Ben", "Ivy", "Gus", "Nia", "Ada", "Leo" };

    void MakePeople(Level lv)
    {
        var who = new List<(string name, string age, string sex, string reply, bool stay, string role)>();
        if (lv.index == 0)
        {
            who.Add(("Pat", "adult", "female", "yes", true, "authority"));
            who.Add(("Jo", "adult", "female", "yes", false, ""));
            who.Add(("Sam", "adult", "male", "no", false, ""));
            who.Add(("Ann", "child", "female", "yes", false, ""));
        }
        else
        {
            int n = lv.isRoof ? 1 : peoplePerFloor;
            string[] replies = { "yes", "no", "not now", "" };
            for (int k = 0; k < n; k++)
            {
                string name = Names[(peopleMade + k) % Names.Length];
                who.Add((name, "adult", rng.Next(2) == 0 ? "female" : "male", replies[rng.Next(replies.Length)], false, ""));
            }
        }
        var shirts = new[] { "red", "blue", "green", "yellow", "purple", "orange", "pink" };
        foreach (var w in who)
        {
            Vector3 at = lv.stops.Count > 0 ? lv.stops[rng.Next(lv.stops.Count)] : new Vector3(20f, lv.y, 10f);
            if (w.name == "Pat") at = ReceptionSpot(lv, at);
            if (!NavMesh.SamplePosition(at, out var hit, 3f, NavMesh.AllAreas)) continue;
            bool child = w.age == "child";
            var go = GameObject.CreatePrimitive(PrimitiveType.Capsule);
            go.name = w.name;
            go.transform.SetParent(peopleRoot, true);
            float tall = child ? 1.2f : 1.75f, wide = child ? 0.45f : 0.6f;
            go.transform.localScale = new Vector3(wide, tall * 0.5f, wide);
            go.transform.position = hit.position + Vector3.up * (tall * 0.5f);
            string shirt = shirts[rng.Next(shirts.Length)];
            go.GetComponent<Renderer>().sharedMaterial = Mat(shirt);
            var e = go.AddComponent<TifaEntity>();
            e.isPerson = true;
            e.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "person" });
            e.tags.Add(new TifaEntity.QualityTag { key = "face", tag = w.name.ToLowerInvariant() });
            e.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "upright" });
            e.tags.Add(new TifaEntity.QualityTag { key = "age", tag = w.age });
            e.tags.Add(new TifaEntity.QualityTag { key = "sex", tag = w.sex });
            if (!string.IsNullOrEmpty(w.role)) e.tags.Add(new TifaEntity.QualityTag { key = "role", tag = w.role });
            e.numbers.Add(new TifaEntity.QualityNum { key = "size", value = 0.9f });
            e.replyToOffers = w.reply;
            var agent = go.AddComponent<NavMeshAgent>();
            agent.radius = wide * 0.5f;
            agent.height = tall;
            agent.baseOffset = tall * 0.5f;
            agent.speed = 0.6f + (float)rng.NextDouble() * 0.4f;
            agent.angularSpeed = 240f;
            agent.acceleration = 4f;
            agent.stoppingDistance = 0.3f;
            agent.obstacleAvoidanceType = ObstacleAvoidanceType.LowQualityObstacleAvoidance;
            agent.Warp(hit.position);
            var walker = go.AddComponent<TifaWalker>();
            walker.seed = seed * 100 + peopleMade;
            walker.stayPut = w.stay;
            TifaArt.DressPerson(go, w.name, child, tall, w.sex, shirt, w.role);
            foreach (var s in lv.stops)
                if (NavMesh.SamplePosition(s + new Vector3((float)rng.NextDouble() - 0.5f, 0f, (float)rng.NextDouble() - 0.5f), out var sh, 1.5f, NavMesh.AllAreas)) walker.stops.Add(sh.position);
            peopleMade++;
        }
    }

    Vector3 ReceptionSpot(Level lv, Vector3 fallback)
    {
        // Pat stands by the reception desk if there is one.
        foreach (var e in TifaEntity.All)
            if (e != null && e.name.StartsWith("reception desk") && Mathf.Abs(e.transform.position.y - lv.y) < 2f)
                return e.transform.position + e.transform.forward * 1.3f;
        return fallback;
    }

    // ----------------------------------------------- Tifa, the dock and you

    void PlaceTifaAndYou()
    {
        var lv = levels.Find(x => x.index == startLevel) ?? levels[0];
        // Her body knows its floors (Quest 4): the story height, the ground
        // floor's height, and where the stairs' landing is on every floor.
        var body = tifa != null ? tifa.GetComponent<TifaClient>() : null;
        if (body != null)
        {
            body.storyHeight = stairsOpen ? storyHeight : 0f;
            body.lobbyY = 0f;
            body.stairsAt = StairsLanding;
        }
        var dockAt = CellCentre(lv, lv.index == 0 ? new Vector2Int(4, 1) : lv.rooms[0].cells[0]);
        if (dock != null)
        {
            float lift = Mathf.Max(0.02f, dock.position.y);
            dock.position = new Vector3(dockAt.x, lv.y + lift, dockAt.z);
        }
        if (tifa != null)
        {
            var her = dockAt + new Vector3(1.5f, 0f, 0.5f);
            var agent = tifa.GetComponent<NavMeshAgent>();
            if (NavMesh.SamplePosition(her, out var hit, 3f, NavMesh.AllAreas)) her = hit.position;
            if (agent != null)
            {
                agent.enabled = false;
                tifa.position = her + Vector3.up * agent.baseOffset;
                agent.enabled = true;
                agent.Warp(her);
            }
            else tifa.position = her + Vector3.up * 1f;
        }
        if (player != null)
        {
            var you = dockAt + new Vector3(0f, 0f, -3.5f);
            if (NavMesh.SamplePosition(you, out var hit, 3f, NavMesh.AllAreas)) you = hit.position;
            var cc = player.GetComponent<CharacterController>();
            if (cc != null) cc.enabled = false;
            player.position = you;
            player.rotation = Quaternion.LookRotation(new Vector3(dockAt.x - you.x, 0f, dockAt.z - you.z).normalized + new Vector3(0f, 0f, 0.001f));
            if (cc != null) cc.enabled = true;
        }
    }

    void Lighting()
    {
        // Cartoon light: no shadows (cheaper on the headset too), a bright flat ambient.
#if UNITY_2023_1_OR_NEWER
        foreach (var l in FindObjectsByType<Light>(FindObjectsSortMode.None))
#else
        foreach (var l in FindObjectsOfType<Light>())
#endif
            if (l.type == LightType.Directional) l.shadows = LightShadows.None;
        RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Flat;
        RenderSettings.ambientLight = new Color(0.55f, 0.55f, 0.6f);
    }

    // ------------------------------------------------------------- helpers

    // A solid box: a collider under Structure (the NavMesh and her eyes' rays
    // see it) and its look added to the level's combined mesh of that colour.
    GameObject Solid(string name, Vector3 centre, Vector3 size, Quaternion rotation, Color colour, bool collider)
    {
        var go = new GameObject(name);
        go.transform.SetParent(structure, false);
        go.transform.position = centre;
        go.transform.rotation = rotation;
        if (collider)
        {
            var box = go.AddComponent<BoxCollider>();
            box.size = size;
            collidersMade++;
        }
        string key = ColorUtility.ToHtmlStringRGB(colour);
        if (!meshes.TryGetValue(key, out var mb)) meshes[key] = mb = new MeshBuilder { colour = colour };
        mb.AddBox(centre, size, rotation);
        return go;
    }

    // The floor map's built-in area that nobody walks on ("Not Walkable": 1 in every project).
    const int NotWalkableArea = 1;

    static void Ignore(GameObject go)
    {
        var m = go.AddComponent<NavMeshModifier>();
        m.ignoreFromBuild = true;
    }

    class MeshBuilder
    {
        public Color colour;
        readonly List<Vector3> v = new List<Vector3>();
        readonly List<Vector3> n = new List<Vector3>();
        readonly List<int> t = new List<int>();
        readonly List<Mesh> done = new List<Mesh>();

        static readonly Vector3[] Normals = { Vector3.right, Vector3.left, Vector3.up, Vector3.down, Vector3.forward, Vector3.back };

        public void AddBox(Vector3 c, Vector3 s, Quaternion r)
        {
            if (v.Count > 60000) Flush();
            var h = s * 0.5f;
            foreach (var nn in Normals)
            {
                // The face's two in-plane axes.
                Vector3 a = nn.x != 0 ? Vector3.forward : Vector3.right;
                Vector3 b = Vector3.Cross(nn, a);
                int baseIndex = v.Count;
                for (int k = 0; k < 4; k++)
                {
                    float sa = (k == 0 || k == 3) ? -1f : 1f, sb = (k < 2) ? -1f : 1f;
                    var local = Vector3.Scale(nn + a * sa + b * sb, h);
                    v.Add(c + r * local);
                    n.Add(r * nn);
                }
                // Clockwise seen from outside along the normal: Unity's front face.
                t.Add(baseIndex); t.Add(baseIndex + 1); t.Add(baseIndex + 2);
                t.Add(baseIndex); t.Add(baseIndex + 2); t.Add(baseIndex + 3);
            }
        }

        void Flush()
        {
            if (v.Count == 0) return;
            var m = new Mesh();
            m.SetVertices(v);
            m.SetNormals(n);
            m.SetTriangles(t, 0);
            m.RecalculateBounds();
            done.Add(m);
            v.Clear(); n.Clear(); t.Clear();
        }

        public void Finish(Transform parent, string name, Material mat)
        {
            Flush();
            for (int k = 0; k < done.Count; k++)
            {
                var go = new GameObject("Look " + name + " " + k);
                go.transform.SetParent(parent, false);
                go.AddComponent<MeshFilter>().sharedMesh = done[k];
                go.AddComponent<MeshRenderer>().sharedMaterial = mat;
            }
        }
    }
}
