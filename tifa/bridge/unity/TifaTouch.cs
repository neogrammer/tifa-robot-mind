// What a push does to a thing, and what her hand feels of it (Tifa on the
// Quest 14: touch as a sense, with a push; the user's direction of 12
// November, "what about touch").
//
// The rule (the session brief's rule 11): each sense is built from the sensor
// the robot will really have. For touch that is a force sensor at the wrist
// (or the arm's motor currents) and the hand's travel from the joints: how
// hard a thing pushes back, and how far it gave. No skin: hardness, texture
// and wetness are not here. The mind gets it through her own format (the
// body's "felt" in PROTOCOL.md); this file is the stand-in for the touch
// reader and for the body's guarded press, in the simulation. A narrow AI
// with a real fingertip goes behind the same format later.
//
// The same rules as the text world's (sim/world.cpp: World::weigh,
// World::push_need and its Act::Push), so that what is measured there holds
// here:
//   * every thing has a mass: a density by its shape times its bulk, times
//     0.4 to 2.5 from a number of its own (two things that look alike need
//     not weigh alike: an empty crate and a full one);
//   * a round thing, or one on wheels, rolls on from a push; a tall narrow
//     thing rocks (it tips under a hand at arm's height before it slides,
//     and comes back); some things are fixed (plumbed in, bolted down);
//     anything else slides;
//   * a push is a guarded press: the force rises to the press asked for (a
//     share of all her arm can give) and the body stops as soon as the
//     thing has given a few centimetres.
// Everything here is plain arithmetic with no scene behind it, so the art
// check (Editor/TifaArtCheck.cs) runs it case by case.
using System;
using UnityEngine;

public static class TifaTouch
{
    public const float Gravity = 9.81f;

    /// <summary>What a guarded press came to.</summary>
    public struct Press
    {
        public bool gives;    // the thing gave way
        public bool wentOn;   // it went on ahead of her hand (it rolls)
        public float force;   // the most it pushed back, as a share of all her arm can give
        public float gave;    // how far it gave under her hand, in metres
        public float back;    // how far it came back with her hand as she let off (it rocks)
    }

    /// <summary>A number from 0 to 1 that is always the same for the same seed and index, with no
    /// stream behind it: nothing that was random before is drawn from.</summary>
    public static float Hash01(int seed, int index)
    {
        unchecked
        {
            ulong z = (ulong)(uint)seed * 0x9E3779B97F4A7C15UL + (ulong)(uint)(index + 1) * 0xBF58476D1CE4E5B9UL;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9UL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBUL;
            z ^= z >> 31;
            return (float)((z >> 11) * (1.0 / 9007199254740992.0));
        }
    }

    /// <summary>A number that is always the same for the same name (for a thing put in a scene by hand,
    /// which has no place in a list to be numbered by).</summary>
    public static int NameNumber(string name)
    {
        unchecked
        {
            uint h = 2166136261u;
            if (name != null)
                foreach (char c in name) h = (h ^ c) * 16777619u;
            return (int)(h & 0x7FFFFFFF);
        }
    }

    static readonly string[] FixedNames =
    {
        "boiler", "water tank", "fuse box", "air unit", "washing machine", "dryer", "sink", "counter", "planter", "stove", "oven", "fridge",
        "server rack", "post box", "machine",
    };
    static readonly string[] WheelNames = { "trolley", "cart" };

    static bool Named(string name, string[] any)
    {
        if (string.IsNullOrEmpty(name)) return false;
        string n = name.ToLowerInvariant();
        foreach (var a in any)
            if (n.Contains(a)) return true;
        return false;
    }

    /// <summary>The density that stands for a shape, in kilograms a cubic metre of its bulk (things are
    /// mostly air): the text world's numbers.</summary>
    public static float Density(string shape, string name)
    {
        float d = shape == "round" ? 45f : shape == "upright" ? 70f : shape == "flat" ? 80f : 90f;
        if (Named(name, new[] { "weight" })) d *= 30f;  // a weight is a weight
        return d;
    }

    /// <summary>Works out what a push does to a thing, once: its bulk (w across, h high, d deep, in
    /// metres), its mass unless one was set by hand, and whether it rolls, rocks or is fixed.</summary>
    public static void Weigh(TifaEntity e, string name, string shape, float w, float h, float d, int seed, int index)
    {
        if (e == null || e.weighed) return;
        e.weighed = true;
        if (e.isPerson) return;
        e.tall = Mathf.Max(h, 0.01f);
        e.wide = Mathf.Max(Mathf.Min(w, d), 0.01f);
        e.vol = (shape == "round" ? 0.5236f : 1f) * Mathf.Max(w, 0.01f) * Mathf.Max(h, 0.01f) * Mathf.Max(d, 0.01f);
        if (e.isDock || shape == "stairs" || Named(name, FixedNames)) e.fixedInPlace = true;
        if (e.mass < 0f)
        {
            float filled = 0.4f * Mathf.Pow(6.25f, Hash01(seed, index));  // 0.4 to 2.5 times the usual
            e.mass = Density(shape, name) * e.vol * filled;
        }
        e.rolls = !e.fixedInPlace && (shape == "round" || Named(name, WheelNames));
        e.rocks = !e.fixedInPlace && !e.rolls && shape == "upright" && e.tall >= 1.6f * e.wide;
    }

    /// <summary>The same for a thing somebody put in a scene by hand: its bulk from its colliders, its
    /// shape from its "shape" tag.</summary>
    public static void Weigh(TifaEntity e, int seed, int index)
    {
        if (e == null || e.weighed) return;
        string shape = "box";
        foreach (var t in e.tags)
            if (t.key == "shape") shape = t.tag;
        bool any = false;
        Bounds b = new Bounds(e.transform.position, Vector3.zero);
        foreach (var c in e.GetComponentsInChildren<Collider>())
        {
            if (!c.enabled || c.isTrigger) continue;
            if (any) b.Encapsulate(c.bounds);
            else b = c.bounds;
            any = true;
        }
        Vector3 s = any ? b.size : e.transform.lossyScale;
        Weigh(e, e.name, shape, s.x, s.y, s.z, seed, index);
    }

    /// <summary>How much of all her arm can give it takes to make a thing give, with her hand so high up
    /// it (metres over the floor it stands on): a rolling thing next to nothing; a thing that rocks what
    /// tips it there, if that is less than sliding it; anything else what slides it. Infinity: fixed.</summary>
    public static float Need(float mass, float grip, bool rolls, bool rocks, bool fixedInPlace, float wide, float tall, float handUp, float pushMost)
    {
        if (fixedInPlace || mass < 0f) return float.PositiveInfinity;
        float most = Mathf.Max(pushMost, 1f);
        if (rolls) return 0.03f * mass * Gravity / most;
        float slide = grip * mass * Gravity;
        if (!rocks) return slide / most;
        // Her hand meets it at arm's height or four fifths up a lower thing, never below a tenth of a metre.
        float hand = Mathf.Max(0.1f, Mathf.Min(handUp > 0f ? handUp : 1.1f, 0.8f * tall));
        float tip = mass * Gravity * (0.5f * wide) / hand;
        return Mathf.Min(slide, tip) / most;
    }

    public static float Need(TifaEntity e, float handUp, float pushMost)
    {
        return e == null ? float.PositiveInfinity : Need(e.mass, e.grip, e.rolls, e.rocks, e.fixedInPlace, e.wide, e.tall, handUp, pushMost);
    }

    /// <summary>Whether a push at arm's height tips a thing before it slides it (then it comes back).</summary>
    public static bool Tips(TifaEntity e, float handUp)
    {
        if (e == null || !e.rocks) return false;
        float hand = Mathf.Max(0.1f, Mathf.Min(handUp > 0f ? handUp : 1.1f, 0.8f * e.tall));
        return e.mass * Gravity * (0.5f * e.wide) / hand < e.grip * e.mass * Gravity;
    }

    /// <summary>The guarded press: the force rises to `press` (a share of all her arm can give, less what
    /// a worn arm loses) and stops as soon as the thing has given `giveStop`. `blocked`: a thing that
    /// would slide has nowhere to slide to (a wall behind it): it does not give.</summary>
    public static Press Guarded(float need, float press, float weakArm, float giveStop, bool rolls, bool tips, bool blocked)
    {
        var p = new Press();
        float limit = Mathf.Clamp01(press) * Mathf.Clamp01(weakArm);
        if (blocked && !rolls && !tips) need = float.PositiveInfinity;
        p.gives = limit + 1e-6f >= need;
        p.force = p.gives ? need : limit;
        if (!p.gives) return p;
        p.gave = giveStop;
        if (rolls) p.wentOn = true;
        else if (tips) p.back = giveStop;
        return p;
    }

    /// <summary>The touch reader's word for how hard the thing was to move, from the force her wrist
    /// felt: read too high throughout by `forceOff`, wobbling by `forceNoise` of itself on dice of its
    /// own (`dice`, a number from a bell curve), kept within 0 and 1; and how sure it is: 0.9 when the
    /// thing gave (a measurement), 0.6 when it did not (only "at least this"), less the wobble.</summary>
    public static float Read(float force, bool gave, float forceOff, float forceNoise, float dice, out float sure)
    {
        float w = force + forceOff;
        if (forceNoise > 0f) w *= 1f + forceNoise * dice;
        sure = Mathf.Max(0.2f, (gave ? 0.9f : 0.6f) - Mathf.Min(0.4f, 1.5f * forceNoise));
        return Mathf.Clamp01(w);
    }

    /// <summary>A number from a bell curve (mean 0, deviation 1) from two plain random numbers.</summary>
    public static float Bell(System.Random dice)
    {
        double u1 = 1.0 - dice.NextDouble(), u2 = dice.NextDouble();
        return (float)(Math.Sqrt(-2.0 * Math.Log(u1)) * Math.Cos(2.0 * Math.PI * u2));
    }
}

/// <summary>
/// The motion of a thing her hand set going (Tifa on the Quest 14): it slides a little and stays, it
/// tips and comes back, or it rolls on, slowing, until it stops or comes up against something. Added
/// to the thing by TifaClient when she pushes it, and gone when the motion is over. The thing keeps
/// its collider all the while, so her eyes see it where it is.
/// </summary>
public class TifaNudge : MonoBehaviour
{
    public enum Kind { Slide, Rock, Roll }
    Kind kind;
    Vector3 dir;          // along the floor, a unit vector
    float left;           // metres still to go (slide, roll), or seconds of rocking left
    float speed0;         // metres a second as it sets off (it slows evenly to a stop)
    float total;          // rock: its whole time; slide and roll: its whole way
    bool spins;           // roll: it turns as it goes (a ball; a trolley does not)
    Vector3 pivot;        // rock: the foot of its far edge
    Vector3 axis;         // rock: the line it tips about
    float tipped;         // rock: degrees tipped now
    float tipMost;        // rock: degrees at the most
    float radius;         // roll: its own radius, for the turn it makes as it goes
    public bool Done { get; private set; }
    /// <summary>It came up against a person and stopped (a gentle roll: nobody is hurt).</summary>
    public bool MetSomeone { get; private set; }
    public static int RolledUpAgainstSomeone;  // counted for the run

    public static TifaNudge Begin(GameObject thing, Kind kind, Vector2 along, float metres, float seconds, float tallOfIt, float wideOfIt, bool spins = false)
    {
        var old = thing.GetComponent<TifaNudge>();
        if (old != null) old.Finish();
        var n = thing.AddComponent<TifaNudge>();
        n.kind = kind;
        n.dir = new Vector3(along.x, 0f, along.y).normalized;
        n.total = kind == Kind.Rock ? Mathf.Max(seconds, 0.2f) : Mathf.Max(metres, 0.01f);
        n.left = n.total;
        n.speed0 = kind == Kind.Rock ? 0f : 2f * metres / Mathf.Max(seconds, 0.1f);  // slowing evenly to a stop over that way
        n.radius = Mathf.Max(0.5f * wideOfIt, 0.05f);
        n.spins = spins;
        if (kind == Kind.Rock)
        {
            // It tips about the foot of its far edge, by the angle that puts her hand's height `metres` further on.
            var b = BoundsOf(thing);
            n.pivot = new Vector3(b.center.x, b.min.y, b.center.z) + n.dir * (0.5f * wideOfIt);
            n.axis = Vector3.Cross(Vector3.up, n.dir).normalized;
            n.tipMost = Mathf.Rad2Deg * Mathf.Atan2(metres, Mathf.Max(0.8f * tallOfIt, 0.1f));
        }
        return n;
    }

    static Bounds BoundsOf(GameObject thing)
    {
        bool any = false;
        Bounds b = new Bounds(thing.transform.position, Vector3.zero);
        foreach (var c in thing.GetComponentsInChildren<Collider>())
        {
            if (!c.enabled || c.isTrigger) continue;
            if (any) b.Encapsulate(c.bounds);
            else b = c.bounds;
            any = true;
        }
        return b;
    }

    void Update()
    {
        if (Done) return;
        float dt = Time.deltaTime;
        if (kind == Kind.Rock)
        {
            // Over and back: up to the most in the first half, back in the second.
            left -= dt;
            float t = Mathf.Clamp01(1f - left / total);
            float want = tipMost * Mathf.Sin(t * Mathf.PI);
            transform.RotateAround(pivot, axis, want - tipped);
            tipped = want;
            if (left <= 0f) Finish();
            return;
        }
        // Slowing evenly to a stop: its speed falls with the root of the way still to go.
        float speed = Mathf.Max(0.05f, speed0 * Mathf.Sqrt(Mathf.Clamp01(left / total)));
        float step = Mathf.Min(left, speed * dt);
        if (step > 0f && kind == Kind.Roll && Stopped(step)) { Finish(); return; }
        transform.position += dir * step;
        if (kind == Kind.Roll && spins) transform.Rotate(Vector3.Cross(Vector3.up, dir), Mathf.Rad2Deg * step / radius, Space.World);
        left -= step;
        if (left <= 1e-4f) Finish();
    }

    // Something in its way within the next step: a wall, a thing, a person. It stops there.
    bool Stopped(float step)
    {
        var hits = Physics.SphereCastAll(transform.position, radius * 0.9f, dir, step + 0.02f, ~0, QueryTriggerInteraction.Ignore);
        foreach (var h in hits)
        {
            if (h.collider == null || h.collider.transform.IsChildOf(transform)) continue;
            if (h.distance <= 0f) continue;  // what it already stands in or on (the floor, a mat): not in its way
            if (h.collider.GetComponentInParent<TifaClient>() != null) continue;  // her own body: it left her hand
            if (Vector3.Dot(h.normal, Vector3.up) > 0.7f) continue;                // the floor under it
            var e = h.collider.GetComponentInParent<TifaEntity>();
            if (e != null && e.isPerson)
            {
                MetSomeone = true;
                RolledUpAgainstSomeone++;
                Debug.Log($"Tifa: {name} rolled up against {e.name} and stopped");
            }
            return true;
        }
        return false;
    }

    public void Finish()
    {
        if (Done) return;
        if (kind == Kind.Rock && Mathf.Abs(tipped) > 1e-4f) transform.RotateAround(pivot, axis, -tipped);  // upright again, exactly
        Done = true;
        Destroy(this);
    }
}
