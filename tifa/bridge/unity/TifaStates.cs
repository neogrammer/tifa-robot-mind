// T.I.F.A., q37 (24 November 2026): Quest 22 in the headset, things with state in the building, as the text world
// has them (sim/world.cpp, sim/scenarios.cpp; the user's choices of 23 November: "Doors and light switches").
//
// Doors in half the doorways between rooms, a third of them shut at the start: a hinged panel with a handle. Shut,
// it stops her body (TifaClient asks ShutDoorInWay each frame and stops her short of it, and her body says where its
// way is blocked), her eyes and her eyes' rays (its collider), and people, who open it as they come to it; a third
// of the people shut it behind them once 1.3 m past it, when nobody is in the doorway. Her hand opens it by its
// handle (TifaClient "use"); open, it stands at its hinge, swung away from whoever opened it.
//
// Each room a light switch beside its first doorway, on the room's side of the wall, and a lamp under its ceiling;
// a quarter of the rooms dark at the start (never the lobby's first room). In a dark room her eyes make out a thing
// only within 3 m and clearly only within 1.2 m (TifaEyes, the text world's dark_sight and dark_clear), and her body
// says the light where she stands ("light"). A switch pressed puts its room's lamp on or off; people going into a
// dark room put its light on.
//
// TifaBuilding makes all this after the floor map, on dice of its own (the building's own dice draw nothing more), and
// with its doors, lights and cups unticked the building is the q36 building.
//
// q41 (25 November 2026): the third of the people who shut doors shut any open door they go through, not only one
// they opened themselves (before, every door of the building stood open within minutes, for good); whoever wears the
// headset and walks the building as a person opens a shut door by coming up to it, and no door shuts on them; and
// people ask her for things in words (TifaAskers, at the end of this file).
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;

public class TifaDoor : MonoBehaviour
{
    public int level, roomA = -1, roomB = -1;
    public Vector3 gap0, gap1;   // the doorway's two ends on the wall's line, at the floor
    public bool shut;
    public TifaEntity entity;    // the panel, as her eyes and hand know it
    public Transform swingRoot;  // turns on the hinge (at gap0)
    public float Span => Vector3.Distance(gap0, gap1);
    public Vector3 Middle => 0.5f * (gap0 + gap1);
    public Vector3 Along => (gap1 - gap0).normalized;
    public Vector3 Normal { get { var a = Along; return new Vector3(-a.z, 0f, a.x); } }
    public float Side(Vector3 p) => Vector3.Dot(p - Middle, Normal);
    // Within `near` of the doorway's line, inside its span.
    public bool AtIt(Vector3 p, float near)
    {
        var d = p - Middle;
        d.y = 0f;
        return Mathf.Abs(Vector3.Dot(d, Normal)) <= near && Mathf.Abs(Vector3.Dot(d, Along)) <= 0.5f * Span + 0.1f;
    }

    public void Set(bool toShut, Vector3 from)
    {
        shut = toShut;
        // Open, it swings away from whoever opened it: a quarter turn on its hinge, to the far side.
        float turn = toShut ? 0f : (Side(from) >= 0f ? 90f : -90f);
        swingRoot.localRotation = Quaternion.Euler(0f, turn, 0f);
        if (entity != null) entity.thingState = toShut ? "shut" : "open";
        Physics.SyncTransforms();
    }
}

public class TifaSwitch : MonoBehaviour
{
    public int level, room;
    public TifaEntity entity;
}

public class TifaStates : MonoBehaviour
{
    public static TifaStates Instance;

    [Header("Read-only")]
    public int doorsMade, doorsShutAtStart, switchesMade, darkAtStart, cupsMade;
    public int peopleOpened, peopleShut, peopleLit, switched, doorsOpenedByHer, doorsShutByHer, wearerOpened;
    public bool anyDark;

    public readonly List<TifaDoor> doors = new List<TifaDoor>();
    public readonly List<TifaSwitch> switches = new List<TifaSwitch>();
    readonly HashSet<long> dark = new HashSet<long>();
    readonly Dictionary<long, List<Renderer>> lamps = new Dictionary<long, List<Renderer>>();
    // The building's room at a point (its level and the room's index on it; -1 none), and its people.
    public Func<Vector3, Vector2Int> roomAt;
    public readonly List<TifaWalker> people = new List<TifaWalker>();
    readonly Dictionary<TifaWalker, (TifaDoor door, float side)> goneThrough = new Dictionary<TifaWalker, (TifaDoor, float)>();
    readonly Dictionary<TifaWalker, long> lastRoom = new Dictionary<TifaWalker, long>();
    Material lampOn, lampOff;
    public Transform tifa;  // her body (for "nobody in the doorway")
    // q41 (25 November): whoever wears the headset, while they walk the building as a person (not as a ghost): a door
    // does not shut on them, and a shut one opens as they come up to it.
    public TifaVrPlayer wearer;
    Vector3 wearerWas;

    static long Key(int level, int room) => ((long)(level + 16) << 16) | (uint)(room & 0xffff);

    void Awake() { Instance = this; }

    public void Materials(Material on, Material off)
    {
        lampOn = on;
        lampOff = off;
    }

    public void AddLamp(int level, int room, Renderer r)
    {
        long k = Key(level, room);
        if (!lamps.TryGetValue(k, out var list)) lamps[k] = list = new List<Renderer>();
        list.Add(r);
        r.sharedMaterial = dark.Contains(k) ? lampOff : lampOn;
    }

    public bool Dark(int level, int room) => dark.Contains(Key(level, room));

    public static bool DarkAt(Vector3 p)
    {
        var s = Instance;
        if (s == null || !s.anyDark || s.roomAt == null) return false;
        var lr = s.roomAt(p);
        return lr.y >= 0 && s.dark.Contains(Key(lr.x, lr.y));
    }

    public void SetLight(int level, int room, bool on)
    {
        long k = Key(level, room);
        if (on) dark.Remove(k);
        else dark.Add(k);
        anyDark = dark.Count > 0;
        if (lamps.TryGetValue(k, out var list))
            foreach (var r in list) r.sharedMaterial = on ? lampOn : lampOff;
        foreach (var sw in switches)
            if (sw.level == level && sw.room == room && sw.entity != null) sw.entity.thingState = on ? "on" : "off";
    }

    // Her hand on a switch: its room's lamp the other way.
    public void Press(TifaSwitch sw)
    {
        switched++;
        SetLight(sw.level, sw.room, Dark(sw.level, sw.room));
    }

    // A shut door her body is at and wants to go through: within 0.45 m of its line, on her floor, and the way her
    // agent wants to go taking her across it.
    public TifaDoor ShutDoorInWay(Vector3 at, Vector3 wants, float feetY)
    {
        foreach (var d in doors)
        {
            if (!d.shut || Mathf.Abs(d.gap0.y - feetY) > 1f || !d.AtIt(at, 0.45f)) continue;
            float side = d.Side(at);
            float toward = -Mathf.Sign(side == 0f ? 1f : side) * Vector3.Dot(new Vector3(wants.x, 0f, wants.z), d.Normal);
            if (toward > 0.05f) return d;
        }
        return null;
    }

    public TifaDoor DoorOf(TifaEntity e)
    {
        foreach (var d in doors) if (d.entity == e) return d;
        return null;
    }

    public TifaSwitch SwitchOf(TifaEntity e)
    {
        foreach (var s in switches) if (s.entity == e) return s;
        return null;
    }

    // Someone in the doorway: a door does not shut on them.
    public bool SomeoneIn(TifaDoor d)
    {
        if (tifa != null && d.AtIt(tifa.position, 0.6f)) return true;
        if (wearer != null && wearer.Body != null && Mathf.Abs(d.gap0.y - wearer.transform.position.y) <= 1.5f && d.AtIt(wearer.HeadPosition, 0.7f)) return true;
        foreach (var w in people) if (w != null && d.AtIt(w.transform.position, 0.7f)) return true;
        return false;
    }

    void Update()
    {
        // q41 (25 November): whoever wears the headset and walks the building as a person opens a shut door by coming
        // up to it, as its people do. (Their body has no hand for a handle, and now that doors are shut again behind
        // those who shut doors, they would stand before one until somebody came.) Walking toward it from within
        // 0.75 m of its line, or standing right at it: it swings away from them, and stays open until someone who
        // shuts doors goes through.
        if (wearer != null && wearer.Body != null)
        {
            Vector3 head = wearer.HeadPosition;
            Vector3 at = new Vector3(head.x, wearer.transform.position.y, head.z);
            Vector3 step = at - wearerWas;
            wearerWas = at;
            float dt = Mathf.Max(Time.deltaTime, 0.001f);
            foreach (var d in doors)
            {
                if (!d.shut || Mathf.Abs(d.gap0.y - at.y) > 1f || !d.AtIt(at, 0.75f)) continue;
                float side = d.Side(at);
                Vector3 toward = -Mathf.Sign(side == 0f ? 1f : side) * d.Normal;
                bool coming = step.sqrMagnitude < 1f && Vector3.Dot(step, toward) / dt > 0.15f;  // (not a jump to a new place)
                if (!coming && !d.AtIt(at, 0.45f)) continue;
                d.Set(false, at);
                wearerOpened++;
            }
        }
        foreach (var w in people)
        {
            if (w == null) continue;
            var agent = w.Agent;
            if (agent == null || !agent.isOnNavMesh) continue;
            var p = w.transform.position;
            float feet = p.y - agent.baseOffset;
            // A shut door they are coming to, their way through it: they open it as they come to it.
            if (agent.hasPath)
                foreach (var d in doors)
                {
                    if (!d.shut || Mathf.Abs(d.gap0.y - feet) > 1f || !d.AtIt(p, 0.8f)) continue;
                    var next = agent.steeringTarget;
                    float sp = d.Side(p), sn = d.Side(next);
                    bool across = sp * sn < 0f || (Mathf.Abs(sn) < 0.2f && Vector3.Dot(agent.desiredVelocity, d.Normal) * sp < 0f);
                    if (!across) continue;
                    d.Set(false, p);
                    peopleOpened++;
                    if (w.shutsDoors) goneThrough[w] = (d, sp);
                }
            // q41 (25 November): those who shut doors shut any door they go through, not only one they opened
            // themselves. (Until now a door once opened by someone who leaves doors open stood open for good: within
            // minutes every door of the building was open, and in all her runs since q37 she met a shut door once, in
            // the first minute. Of the 65 doors in her memory after her q40 run she had read every one open.)
            if (w.shutsDoors && agent.hasPath && !goneThrough.ContainsKey(w))
                foreach (var d in doors)
                {
                    if (d.shut || Mathf.Abs(d.gap0.y - feet) > 1f || !d.AtIt(p, 0.6f)) continue;
                    float sp = d.Side(p);
                    float across = Vector3.Dot(agent.velocity, d.Normal);
                    if (Mathf.Abs(sp) < 0.05f || Mathf.Abs(across) < 0.2f || across * sp > 0f) continue;  // not on their way through it
                    goneThrough[w] = (d, sp);
                    break;
                }
            // Gone through, 1.3 m past it, and nobody in the doorway: those who shut doors shut it behind them.
            if (goneThrough.TryGetValue(w, out var gt))
            {
                float s = gt.door.Side(p);
                if (gt.door.shut || Vector3.Distance(p, gt.door.Middle) > 5f) goneThrough.Remove(w);
                else if (s * gt.side < 0f && Mathf.Abs(s) >= 1.3f && !SomeoneIn(gt.door))
                {
                    gt.door.Set(true, p);
                    peopleShut++;
                    goneThrough.Remove(w);
                }
            }
            // Into a dark room: the light on.
            if (anyDark && roomAt != null)
            {
                var lr = roomAt(p);
                long k = lr.y >= 0 ? Key(lr.x, lr.y) : -1;
                if (!lastRoom.TryGetValue(w, out var was) || was != k)
                {
                    lastRoom[w] = k;
                    if (k >= 0 && dark.Contains(k))
                    {
                        SetLight(lr.x, lr.y, true);
                        peopleLit++;
                    }
                }
            }
        }
    }

    public string Report() =>
        $"{doorsMade} doors ({doorsShutAtStart} shut at the start), {switchesMade} light switches, {darkAtStart} rooms dark at the start, {cupsMade} cups and bottles";
}

// q41 (25 November 2026): people of the building who ask her for something in words.
//
// Quest 21 (q36) gave her this: someone's need ("I need to sit down") answered by what she has read things are for,
// the thing shown when it is near, the way led when it is far; Quest 22 (q37) her hand, which brings a cup for "I need
// a drink". In the text world a visitor says such things. In the headset's building nobody did: its people only look
// troubled, and the wrist board had no such line, so in all her runs from q36 to q40 she never heard a need, never led
// anyone, never picked anything up (her journal after the q40 run: 59,501 lines, none of them). Now, every few
// minutes, someone standing in the room she is in says one to her, waits for her, comes with her when she says "Come
// with me", and answers what she shows or brings with "thank you" or "no" by what the thing really is. One asker at a
// time, on dice of their own (the building's own dice draw nothing more). TifaBuilding adds this beside TifaStates;
// unticked (on), nobody asks, as on q40.
public class TifaAskers : MonoBehaviour
{
    public bool on = true;
    [Tooltip("Seconds between one person's asking and the next, from and to.")]
    public Vector2 everySeconds = new Vector2(150f, 360f);
    [Tooltip("How long someone waits for her to see to what they asked, seconds.")]
    public float patience = 120f;
    [Tooltip("How long they wait for a first word from her before they give up, seconds.")]
    public float firstWord = 25f;

    [Header("Read-only")]
    public int asked, thanked, saidNo, gaveUp, toldNone;
    public string doing = "nobody is asking";

    [System.NonSerialized] public TifaStates states;
    [System.NonSerialized] public TifaClient client;

    class Need
    {
        public string says;
        public string[] kinds;  // what really is for it, by the building's own names
    }
    // What really is for each need: the building's kinds that the mind's own kind table says so of (tifa::kind_fact's
    // "use" with need_fit at 1, the rule of the text world's visitor in tools/probes/handprobe.cpp), worked out
    // from that table on 25 November, not chosen here.
    static readonly Need[] needs =
    {
        new Need { says = "I need to sit down", kinds = new[] { "bench", "chair", "cushion", "exercise ball", "reading chair", "sofa", "stool" } },
        new Need { says = "I need a drink", kinds = new[] { "bottle", "cooler", "cup" } },
        new Need { says = "Where can I wash my hands", kinds = new[] { "sink" } },
        new Need { says = "Where can I throw this away", kinds = new[] { "bin" } },
        new Need { says = "I want to read", kinds = new[] { "book pile", "reading chair" } },
    };

    readonly System.Random dice = new System.Random(77041);
    TifaWalker who;
    TifaEntity whoEntity;
    Need need;
    float nextAt, askedAt, heardAt = -1f, answerAt = -1f, letGoAt = -1f;
    string answer = "", shown = "";
    bool hooked, brought;

    float Between(Vector2 r) => r.x + (float)dice.NextDouble() * (r.y - r.x);

    void Start()
    {
        nextAt = Time.time + 0.5f * Between(everySeconds);
    }

    void OnDestroy()
    {
        if (hooked && client != null) client.OnSpeak -= Heard;
    }

    void Update()
    {
        if (!on || states == null || client == null || states.tifa == null) return;
        if (!hooked)
        {
            client.OnSpeak += Heard;
            hooked = true;
        }
        float now = Time.time;
        if (who == null)
        {
            if (now < nextAt) return;
            nextAt = now + 5f;  // nobody fit to ask just now: look again shortly
            // Quest 28 (the user, 27 November: "No asks while she sleeps"): his q43b run, 3 of 13 asks said while she slept on
            // her dock, never heard. Nobody asks her until she is awake.
            if (client.AsleepOnDock)
            {
                doing = "nobody is asking: she is asleep on her dock";
                return;
            }
            if (states.roomAt == null) return;
            var hers = states.roomAt(states.tifa.position);
            if (hers.y < 0) return;
            foreach (var w in states.people)
            {
                if (w == null || w.Agent == null || !w.Agent.isOnNavMesh || now < w.heldUntil) continue;
                var e = w.GetComponent<TifaEntity>();
                if (e == null || e.state != "normal" || w.Agent.velocity.sqrMagnitude > 0.05f) continue;  // standing, and not in a need of another sort
                var theirs = states.roomAt(w.transform.position);
                if (theirs.x != hers.x || theirs.y != hers.y) continue;  // in the room she is in
                if (Vector3.Distance(w.transform.position, states.tifa.position) > 6f) continue;
                who = w;
                whoEntity = e;
                break;
            }
            if (who == null) return;
            need = needs[dice.Next(needs.Length)];
            client.SayFrom(whoEntity, need.says.ToLowerInvariant());
            who.follow = null;
            who.heldUntil = now + patience;
            askedAt = now;
            heardAt = answerAt = letGoAt = -1f;
            answer = shown = "";
            brought = false;
            asked++;
            doing = whoEntity.name + " asked: " + need.says;
            Debug.Log("Tifa building: " + whoEntity.name + " asks her: \"" + need.says + "\"");
            return;
        }
        // Their answer to what she showed or brought, a moment after she said it.
        if (answerAt > 0f && now >= answerAt)
        {
            answerAt = -1f;
            client.SayFrom(whoEntity, answer);
            Debug.Log("Tifa building: " + whoEntity.name + " answers her: \"" + answer + "\" (" + (brought ? "by them: " : "by her: ") + shown + ")");
            if (answer == "thank you")
            {
                thanked++;
                letGoAt = now + 4f;
            }
            else
            {
                saidNo++;
                who.heldUntil = Mathf.Max(who.heldUntil, now + 60f);  // she tries the next thing: they wait for it
            }
        }
        // Over: their patience is spent (it grows while she is at it: each "come with me", "this way" and "I will
        // bring" of hers, and their own "no"), or three times their patience since they asked, whatever she says; no
        // word from her at all; or it is done.
        bool over = now >= who.heldUntil || now - askedAt > 3f * patience || (heardAt < 0f && now - askedAt > firstWord) || (letGoAt > 0f && now >= letGoAt);
        if (!over) return;
        if (letGoAt < 0f) gaveUp++;
        who.heldUntil = 0f;  // (TifaWalker lets go of following by itself)
        doing = "nobody is asking (the last: " + whoEntity.name + ", " + need.says + ")";
        who = null;
        whoEntity = null;
        nextAt = now + Between(everySeconds);
    }

    // What she says while someone has asked: which way it goes for them.
    void Heard(string words, bool loud)
    {
        if (who == null || string.IsNullOrEmpty(words)) return;
        string said = words.ToLowerInvariant();
        float now = Time.time;
        heardAt = now;
        if (said.Contains("i will bring"))
        {
            brought = true;  // she fetches it: they wait where they are
            who.heldUntil = Mathf.Max(who.heldUntil, now + 90f);
        }
        else if (said.Contains("come with me") || said.Contains("this way"))
        {
            brought = false;
            who.follow = states.tifa;  // she leads: they come along
            who.heldUntil = Mathf.Max(who.heldUntil, now + 60f);
        }
        else if (said.Contains("too heavy for me") || said.Contains("too big for my hand") || said.Contains("does not come away") || said.Contains("keeps slipping"))
        {
            brought = false;  // her hand could not carry it: she shows it instead
        }
        else if (said.Contains("here is ") || said.Contains("the light is on"))
        {
            answer = Fits() ? "thank you" : "no";
            answerAt = now + 2f;
        }
        else if (said.Contains("i do not know of anything") || said.Contains("i could not find") || said.Contains("i am helping") || said.Contains("i am following") ||
                 said.Contains("battery is low") || said.Contains("the nearest ") || said.Contains("you are welcome"))
        {
            if (letGoAt < 0f)
            {
                if (!said.Contains("you are welcome")) toldNone++;
                letGoAt = now + 3f;
            }
        }
    }

    // Is it really for what they asked? What she brought is by them, the nearest thing within 1.5 m of them. q45c (the
    // user, 15 December: "Fix the judge"): what she shows is the thing she walked up to, the nearest within 1.5 m of
    // where she last walked up to, when that walk was since they asked and she stands within 3 m of it; else (it was
    // within her reach: no walk), as before, the nearest thing within 3 m of her. (Until q45c it was always the nearest to her, so a plant beside a sink she showed got a
    // "no", and her mind kept that no for good: after his q45 run no sink was shown for washing hands to anyone who had
    // asked her before.) A door, a switch, her dock and people are no answer to a need; and the thing is what it
    // really is (its own name in the building), whatever she calls it.
    bool Fits()
    {
        shown = "nothing";
        if (need == null || states == null || states.tifa == null) return false;
        Vector3 from = brought && who != null ? who.transform.position : states.tifa.position;
        float best = brought ? 1.5f : 3f;
        if (!brought && client != null && client.LastApproach(out var walkedTo, out var ago) && Time.time - ago >= askedAt &&
            Vector2.Distance(new Vector2(walkedTo.x, walkedTo.z), new Vector2(from.x, from.z)) <= 3f)
        {
            from = walkedTo;
            best = 1.5f;
        }
        TifaEntity nearest = null;
        foreach (var e in TifaEntity.All)
        {
            if (e == null || e.isPerson || e.isDock || !string.IsNullOrEmpty(e.thingState)) continue;
            Vector3 at = e.transform.position;
            if (Mathf.Abs(at.y - from.y) > 2.5f) continue;  // (on her floor)
            float d = Vector2.Distance(new Vector2(at.x, at.z), new Vector2(from.x, from.z));
            if (d >= best) continue;
            best = d;
            nearest = e;
        }
        if (nearest == null) return false;
        shown = nearest.name;
        string name = nearest.name.ToLowerInvariant();
        foreach (var k in need.kinds)
            if (name == k || name.StartsWith(k + " ")) return true;
        return false;
    }
}
