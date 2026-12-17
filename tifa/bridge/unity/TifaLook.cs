// Tifa on the Quest 10: what moves, moves. TifaLook walks, breathes, blinks and
// looks for a body TifaArt made: the people (their poses from their state, as
// TifaWalker sets it: frowning, sad, confused, agitated, bored, hurt, ...) and
// Tifa (her body turned to where she walks, her head turned where her eye
// camera looks, her battery's light, a reach when she touches, her head down
// asleep on the dock). Since Quest 13 her reach is her body's own (TifaClient's body sense): she
// leans in as far as the mind asked, her knees let her down for a low thing, and her arm goes to the
// point her hand went for, so what is drawn is what the body felt. TifaThingMotion
// turns the fans and drums, sways the plants, pecks the pigeons, blinks the
// servers' lights, rolls a ball that moves and shakes a thing a noise comes from.
// Nothing here is sent to the mind: it is all for whoever watches.
using System.Collections.Generic;
using UnityEngine;

public class TifaLook : MonoBehaviour
{
    /// <summary>Tifa's body, so people can look at her when she is near.</summary>
    public static Transform Her;

    TifaArt.Rig rig;
    TifaArt.Style st;
    TifaEntity entity;
    TifaClient client;
    TifaEyes eyes;
    System.Random rnd;
    MaterialPropertyBlock block;
    Vector3 lastPos, bodyBase;
    float speed, phase, nextBlink, blinkUntil, lookYaw, lookGoal, nextLook, reachUntil, chargingUntil, lastBattery = -1f;
    string lastAct = "";
    int reachSeen;  // Quest 13: the client's reaches shown so far
    Transform lookRoot;
    Collider self;
    float groundAt = float.NaN;
    static readonly RaycastHit[] Hits = new RaycastHit[8];

    // Her body's turn (Quest 10, after the q16b run: she moonwalked). Her NavMeshAgent may not
    // turn her (her eye camera rides on her body and the mind turns it), so nothing turned her
    // drawing: it kept one way while she walked every way. Now the drawing turns (only the
    // drawing: it is on layer 1, which her camera leaves out, and has no collider). The people
    // need none of this: their agents turn them to where they walk.
    bool turnsBody, turningToLook;
    float bodyYaw, walkSeen, walkFaced;
    int facingReports;
    Vector3 vel;
    static readonly float[] FacingReportAt = { 30f, 600f };  // seconds of walking

    /// <summary>Her figure's height (Quest 13: her arm and her lean are worked out from it).</summary>
    public float BodyHeight => rig != null ? rig.height : 0f;

    public void Bind(TifaArt.Rig r, TifaArt.Style s, TifaEntity e, TifaClient c, uint seed)
    {
        rig = r;
        st = s;
        entity = e;
        client = c;
        eyes = c != null ? c.GetComponent<TifaEyes>() : null;
        rnd = new System.Random((int)(seed & 0x7fffffffu));
        lastPos = transform.position;
        bodyBase = rig.body.localPosition;
        nextBlink = Time.time + 1f + (float)rnd.NextDouble() * st.blinkEvery;
        nextLook = Time.time + 1f + (float)rnd.NextDouble() * 3f;
        block = new MaterialPropertyBlock();
        turnsBody = c != null;  // Tifa: her agent does not turn her; the people's agents turn them
        bodyYaw = transform.eulerAngles.y;
    }

    static Quaternion E(float x, float y, float z) => Quaternion.Euler(x, y, z);

    void Update()
    {
        if (rig == null || rig.body == null) return;
        float dt = Mathf.Max(Time.deltaTime, 1e-4f), t = Time.time, H = rig.height;

        // How fast the body goes over the floor (a jump of more than a metre is a placing, not a walk).
        Vector3 p = transform.position, v = p - lastPos;
        v.y = 0f;
        lastPos = p;
        float now = v.magnitude > 1f ? 0f : Mathf.Min(v.magnitude / dt, 3f);
        speed = Mathf.Lerp(speed, now, 1f - Mathf.Exp(-dt * 8f));
        vel = Vector3.Lerp(vel, v.magnitude > 1f ? Vector3.zero : v / dt, 1f - Mathf.Exp(-dt * 8f));
        float move = Mathf.Clamp01(speed / (0.55f * H / 1.75f));
        float stride = 0.6f * H * st.walkStyle;
        phase = Mathf.Repeat(phase + dt * speed / stride * Mathf.PI * 2f, Mathf.PI * 2f);

        string state = entity != null ? entity.state : "normal";
        bool asleep = false;
        if (client != null)
        {
            if (lastBattery >= 0f && client.battery > lastBattery + 1e-4f) chargingUntil = t + 1.5f;
            lastBattery = client.battery;
            asleep = client.hibernating || t < chargingUntil;
            if (client.lastAct != lastAct)
            {
                lastAct = client.lastAct ?? "";
                if (lastAct.StartsWith("touch")) reachUntil = t + 1.4f;
            }
            // Quest 13: each reach she makes is shown, one after another without the arm coming down between.
            if (client.ReachCount != reachSeen)
            {
                reachSeen = client.ReachCount;
                reachUntil = t < reachUntil - 0.3f ? t + 1.1f : t + 1.4f;
            }
        }

        // Feet on the floor (Quest 10, after the q15 run): the NavMeshAgent carries the body on the
        // NavMesh, which lies a few centimetres over the floor (5 to 18 cm, floor by floor, in the
        // building), so the look is set down on the floor under it: on a stair's step, on the
        // dock while she charges, on a mat.
        Ground(dt);
        if (turnsBody) TurnTheBody(dt, t < reachUntil, asleep);

        // The walk: legs swing, knees bend on the way through, arms swing against the legs.
        float swing = Mathf.Sin(phase) * 26f * move;
        float kneeL = move * (6f + 38f * Mathf.Max(0f, Mathf.Cos(phase)));
        float kneeR = move * (6f + 38f * Mathf.Max(0f, Mathf.Cos(phase + Mathf.PI)));
        Quaternion armL = E(swing * 0.8f, 0f, -4f - 3f * move), armR = E(-swing * 0.8f, 0f, 4f + 3f * move);
        Quaternion foreL = E(-(10f + 18f * move), 0f, 0f), foreR = foreL;
        float lean = 3f * move, twist = swing * 0.25f, headPitch = 0f, headRoll = 0f;
        Vector3 bodyAt = bodyBase + Vector3.up * ((0.5f + 0.5f * Mathf.Cos(2f * phase)) * 0.016f * H / 1.75f * move);
        Quaternion bodyRot = Quaternion.identity;
        float breathe = 1f + 0.008f * Mathf.Sin(t * 1.7f + st.blinkEvery);

        switch (state)
        {
            case "frowning":
                armL = E(-20f, 0f, 12f); foreL = E(-100f, 25f, 0f);
                armR = E(-20f, 0f, -12f); foreR = E(-100f, -25f, 0f);
                headPitch = 6f;
                break;
            case "sad":
                headPitch = 26f; lean += 8f;
                armL = E(swing * 0.3f, 0f, -2f); armR = E(-swing * 0.3f, 0f, 2f);
                break;
            case "confused":
                headRoll = 14f;
                armR = E(-150f, 0f, -25f); foreR = E(-70f, 0f, 0f);
                break;
            case "agitated":
                armL = E(-70f + 35f * Mathf.Sin(t * 9f), 0f, -15f); foreL = E(-40f, 0f, 0f);
                armR = E(-70f + 35f * Mathf.Sin(t * 9f + 1.6f), 0f, 15f); foreR = E(-40f, 0f, 0f);
                bodyAt += Vector3.up * Mathf.Abs(Mathf.Sin(t * 9f)) * 0.02f;
                break;
            case "bored":
                bodyRot = E(0f, 0f, 3f * Mathf.Sin(t * 0.6f));
                headRoll = -5f * Mathf.Sin(t * 0.6f);
                armL = E(8f, 0f, -6f); foreL = E(-35f, 0f, 0f);
                armR = E(8f, 0f, 6f); foreR = E(-35f, 0f, 0f);
                break;
            case "hurt":
                lean += 18f; headPitch = 10f;
                armR = E(-40f, 0f, -25f); foreR = E(-80f, -20f, 0f);
                break;
            case "danger":
                armL = E(-120f, 0f, -20f); foreL = E(-30f, 0f, 0f);
                armR = E(-120f, 0f, 20f); foreR = E(-30f, 0f, 0f);
                break;
            case "unconscious":
                bodyRot = E(-88f, 0f, 0f);
                bodyAt = new Vector3(bodyBase.x, bodyBase.y - rig.hipY + 0.1f * H, bodyBase.z);
                swing = 0f; kneeL = kneeR = 0f;
                armL = E(-10f, 0f, -20f); armR = E(-10f, 0f, 20f);
                break;
        }

        if (asleep)
        {
            headPitch = 28f; lean = 6f;
            armL = E(4f, 0f, -3f); armR = E(4f, 0f, 3f); foreL = foreR = E(-12f, 0f, 0f);
        }
        float aim = 0f, squat = 0f;
        if (t < reachUntil)
        {
            float k = Mathf.Clamp01(Mathf.Min((t - (reachUntil - 1.4f)) / 0.3f, (reachUntil - t) / 0.3f));
            armR = Quaternion.Slerp(armR, E(-78f, 0f, 2f), k);
            foreR = Quaternion.Slerp(foreR, E(-8f, 0f, 0f), k);
            if (client != null && client.feelsBody && client.ReachCount > 0)
            {
                // Quest 13: the reach her body made. She leans in as far as it did, her knees
                // let her down as far as they did (the hips drop, the thighs come forward and
                // the shins back by as much, so her feet stay where they are), and below her
                // arm goes to the point her hand went for.
                var r = client.LastReach;
                lean += k * r.lean * client.maxLeanDegrees;
                float legs = Mathf.Max(rig.hipY - 0.045f * H, 0.1f);  // hip to ankle
                float down = Mathf.Min(k * r.stoop, 0.8f * legs);
                squat = Mathf.Acos(Mathf.Clamp(1f - down / legs, 0f, 1f)) * Mathf.Rad2Deg;
                bodyAt += Vector3.down * down;
                aim = k;
            }
        }

        rig.body.localPosition = bodyAt;
        rig.body.localRotation = bodyRot;
        rig.torso.localRotation = E(lean, twist, 0f);
        rig.torso.localScale = new Vector3(1f, breathe, 1f);
        rig.legL.localRotation = E(-swing - squat, 0f, 0f);
        rig.legR.localRotation = E(swing - squat, 0f, 0f);
        rig.shinL.localRotation = E(kneeL + 2f * squat, 0f, 0f);
        rig.shinR.localRotation = E(kneeR + 2f * squat, 0f, 0f);
        rig.armL.localRotation = armL;
        rig.armR.localRotation = armR;
        rig.foreL.localRotation = foreL;
        rig.foreR.localRotation = foreR;
        if (aim > 0f)
        {
            // Her forearm and hand are 0.22 of her height to the fingertips, her upper arm 0.165 (TifaArt.BuildBody).
            float upper = Vector3.Distance(rig.armR.position, rig.foreR.position);
            AimArm(rig.armR, rig.foreR, upper * (0.22f / 0.165f), client.ReachTarget, aim);
        }

        // Where the head looks: hers where her eye camera looks (from her turned body); people now and then about, and at her when she is near.
        float yaw;
        if (eyes != null && eyes.eye != null)
        {
            Vector3 f = turnsBody ? Quaternion.Euler(0f, -bodyYaw, 0f) * eyes.eye.transform.forward : transform.InverseTransformDirection(eyes.eye.transform.forward);
            yaw = Mathf.Clamp(Mathf.Atan2(f.x, f.z) * Mathf.Rad2Deg, -75f, 75f);
            if (!asleep) headPitch = Mathf.Clamp(-Mathf.Asin(Mathf.Clamp(f.y, -1f, 1f)) * Mathf.Rad2Deg, -30f, 45f);
            lookYaw = Mathf.LerpAngle(lookYaw, yaw, 1f - Mathf.Exp(-dt * 10f));
        }
        else
        {
            if (Her != null && Her != transform && (Her.position - p).sqrMagnitude < 16f && Mathf.Abs(Her.position.y - p.y) < 2f)
            {
                Vector3 to = transform.InverseTransformDirection(Her.position - p);
                lookGoal = Mathf.Clamp(Mathf.Atan2(to.x, to.z) * Mathf.Rad2Deg, -70f, 70f);
            }
            else if (t > nextLook)
            {
                lookGoal = rnd.NextDouble() < 0.5 ? 0f : (float)(rnd.NextDouble() * 80.0 - 40.0);
                nextLook = t + 2f + (float)rnd.NextDouble() * 4f;
            }
            lookYaw = Mathf.LerpAngle(lookYaw, lookGoal, 1f - Mathf.Exp(-dt * 3f));
        }
        rig.head.localRotation = E(headPitch, lookYaw, headRoll);

        // Blinks, and eyes shut asleep.
        if (t > nextBlink)
        {
            blinkUntil = t + 0.12f;
            nextBlink = t + st.blinkEvery * (0.6f + 0.8f * (float)rnd.NextDouble());
        }
        if (rig.eyes != null) rig.eyes.localScale = new Vector3(1f, asleep || t < blinkUntil ? 0.12f : 1f, 1f);

        // Her battery's light: green, yellow or red by her charge; it breathes while she charges.
        if (rig.battery != null && client != null)
        {
            float b = client.battery;
            Color c = b > 50f ? new Color(0.35f, 1f, 0.55f) : (b > 20f ? new Color(1f, 0.85f, 0.25f) : new Color(1f, 0.28f, 0.22f));
            float k = asleep ? 0.55f + 0.45f * (0.5f + 0.5f * Mathf.Sin(t * 2.4f)) : 1f;
            block.SetColor(TifaArt.TintId, new Color(c.r * k, c.g * k, c.b * k, 1f));
            rig.battery.SetPropertyBlock(block);
        }
    }

    /// <summary>Faster than this over the floor (metres a second) is walking: her body turns to where she goes.</summary>
    public const float WalkTurnSpeed = 0.2f;
    /// <summary>Her body turns at most this fast (degrees a second).</summary>
    public const float MaxBodyTurn = 400f;

    /// <summary>
    /// Which way her drawn body faces next (its yaw in degrees, the world's): walking, to where she
    /// goes; standing, to where her eyes look once they look more than 60 degrees aside (until within
    /// 8), or when she reaches for a thing (it is what she looks at). Eased, at most MaxBodyTurn a
    /// second. A pure function of its inputs, so the editor's art check runs the headset's own turn.
    /// </summary>
    public static float TurnBody(float bodyYaw, Vector3 velocity, float eyeYaw, bool reaching, ref bool turningToLook, float dt)
    {
        float target = bodyYaw, k = 0f;
        velocity.y = 0f;
        if (velocity.sqrMagnitude > WalkTurnSpeed * WalkTurnSpeed)
        {
            target = Mathf.Atan2(velocity.x, velocity.z) * Mathf.Rad2Deg;
            k = 7f;
            turningToLook = false;
        }
        else
        {
            float off = Mathf.Abs(Mathf.DeltaAngle(bodyYaw, eyeYaw));
            if (reaching || off > 60f) turningToLook = true;
            else if (off < 8f) turningToLook = false;
            if (turningToLook) { target = eyeYaw; k = reaching ? 6f : 3f; }
        }
        if (k <= 0f) return bodyYaw;
        float step = Mathf.DeltaAngle(bodyYaw, target) * (1f - Mathf.Exp(-dt * k));
        float cap = MaxBodyTurn * dt;
        return Mathf.Repeat(bodyYaw + Mathf.Clamp(step, -cap, cap), 360f);
    }

    void TurnTheBody(float dt, bool reaching, bool asleep)
    {
        if (lookRoot == null) return;
        float eyeYaw = bodyYaw;
        if (!asleep && eyes != null && eyes.eye != null)
        {
            Vector3 f = eyes.eye.transform.forward;
            if (f.x * f.x + f.z * f.z > 1e-4f) eyeYaw = Mathf.Atan2(f.x, f.z) * Mathf.Rad2Deg;
        }
        if (reaching && !asleep && client != null && client.feelsBody && client.ReachCount > 0 && rig != null && rig.armR != null)
        {
            // Quest 13: reaching, she turns to the point her hand goes for, and a little past it
            // to her left, so that her right shoulder is in line with it.
            Vector3 to = client.ReachTarget - transform.position;
            float off = Mathf.Sqrt(to.x * to.x + to.z * to.z);
            float side = Mathf.Abs(rig.armR.localPosition.x) * Mathf.Abs(rig.torso.lossyScale.x);
            if (off > 1e-3f) eyeYaw = Mathf.Atan2(to.x, to.z) * Mathf.Rad2Deg - (off > side + 0.05f ? Mathf.Asin(side / off) * Mathf.Rad2Deg : 0f);
        }
        bodyYaw = TurnBody(bodyYaw, vel, eyeYaw, reaching && !asleep, ref turningToLook, dt);
        lookRoot.rotation = Quaternion.Euler(0f, bodyYaw, 0f);
        // For the log: how much of her walking her body faced where she went (within 30 degrees).
        Vector3 flat = new Vector3(vel.x, 0f, vel.z);
        if (flat.sqrMagnitude > WalkTurnSpeed * WalkTurnSpeed)
        {
            walkSeen += dt;
            if (Mathf.Abs(Mathf.DeltaAngle(bodyYaw, Mathf.Atan2(flat.x, flat.z) * Mathf.Rad2Deg)) <= 30f) walkFaced += dt;
            if (facingReports < FacingReportAt.Length && walkSeen >= FacingReportAt[facingReports])
            {
                facingReports++;
                Debug.Log(FacingReport());
            }
        }
    }

    /// <summary>
    /// Her arm to a point (Quest 13): the upper arm and the forearm turned so that her fingertips come
    /// to `target`, the elbow below the line from shoulder to hand; a point further off than her arm is
    /// long gets a straight arm toward it. `arm` hangs along its own -Y from the shoulder, `fore` is its
    /// child at the elbow and `foreLength` is from there to the fingertips. In the world's space, by the
    /// joints' own places, so it holds however her body is turned and leant. k eases it in (0 to 1).
    /// The art check runs it on two bare joints.
    /// </summary>
    public static void AimArm(Transform arm, Transform fore, float foreLength, Vector3 target, float k)
    {
        if (arm == null || fore == null || k <= 0f) return;
        Vector3 shoulder = arm.position;
        float u = Vector3.Distance(shoulder, fore.position), f = foreLength;
        Vector3 to = target - shoulder;
        float far = to.magnitude;
        if (u < 1e-4f || f < 1e-4f || far < 1e-4f) return;
        Vector3 line = to / far;
        float d = Mathf.Clamp(far, Mathf.Abs(u - f) + 1e-3f, u + f - 1e-3f);
        // Across the line, the way that points most nearly down: where the elbow goes.
        Vector3 across = Vector3.down - line * Vector3.Dot(Vector3.down, line);
        if (across.sqrMagnitude < 1e-6f) across = -arm.forward - line * Vector3.Dot(-arm.forward, line);  // reaching straight down or up: the elbow back
        if (across.sqrMagnitude < 1e-6f) return;
        across.Normalize();
        float c = Mathf.Clamp((u * u + d * d - f * f) / (2f * u * d), -1f, 1f);
        Vector3 upperWay = (line * c + across * Mathf.Sqrt(1f - c * c)).normalized;
        Vector3 elbow = shoulder + upperWay * u;
        Vector3 foreWay = (shoulder + line * d - elbow).normalized;
        Quaternion a0 = arm.rotation;
        arm.rotation = Quaternion.Slerp(a0, Quaternion.FromToRotation(a0 * Vector3.down, upperWay) * a0, k);
        Quaternion f0 = fore.rotation;
        fore.rotation = Quaternion.Slerp(f0, Quaternion.FromToRotation(f0 * Vector3.down, foreWay) * f0, k);
    }

    /// <summary>For the log (after 30 s and 600 s of her walking): how much of it her body faced where she went.</summary>
    public string FacingReport() =>
        $"Tifa art: her body faced where she walked for {100f * walkFaced / Mathf.Max(walkSeen, 1e-3f):F0}% of {walkSeen:F0} s of walking (within 30 degrees; it turns at most {MaxBodyTurn:F0} degrees a second)";

    /// <summary>How far the body's lowest point is from the floor under it (metres), or NaN (for the log).</summary>
    public float FeetOff()
    {
        if (rig == null || rig.body == null) return float.NaN;
        float low = float.MaxValue;
        foreach (var r in rig.body.GetComponentsInChildren<Renderer>()) if (r.enabled) low = Mathf.Min(low, r.bounds.min.y);
        float floor = TifaArt.FloorUnder(transform.position, transform.position.y + 0.3f, 3f, GetComponent<Collider>(), Hits, true);
        return low == float.MaxValue || float.IsNaN(floor) ? float.NaN : low - floor;
    }

    void Ground(float dt)
    {
        if (lookRoot == null)
        {
            lookRoot = rig.body != null ? rig.body.parent : null;
            self = GetComponent<Collider>();
            if (lookRoot == null) return;
        }
        float floor = TifaArt.FloorUnder(transform.position, transform.position.y + 0.3f, 3f, self, Hits, true);
        if (float.IsNaN(floor)) return;
        float want = floor - rig.feet;  // the look's origin, with its feet line rig.feet below it on the floor
        groundAt = float.IsNaN(groundAt) || Mathf.Abs(want - groundAt) > 0.6f ? want : Mathf.Lerp(groundAt, want, 1f - Mathf.Exp(-dt * 20f));
        var at = lookRoot.position;
        lookRoot.position = new Vector3(at.x, groundAt, at.z);
    }
}

public class TifaThingMotion : MonoBehaviour
{
    struct Mover
    {
        public Transform t;
        public string kind;
        public Quaternion rot;
        public Vector3 scale;
        public float seed;
    }

    readonly List<Mover> movers = new List<Mover>();
    Transform rollLook, look;
    float rollRadius, shakeUntil;
    Vector3 lastPos, lookAt;

    public void Add(Transform part, string kind)
    {
        movers.Add(new Mover { t = part, kind = kind, rot = part.localRotation, scale = part.localScale, seed = Random.value * 10f });
    }

    public void RollWith(Transform lookRoot, float radius)
    {
        rollLook = lookRoot;
        rollRadius = Mathf.Max(0.05f, radius);
        lastPos = transform.position;
    }

    /// <summary>A noise came from this thing: it shakes a moment (a speaker's cone pumps).</summary>
    public static void Jiggle(Transform thing)
    {
        if (thing == null) return;
        var m = thing.GetComponent<TifaThingMotion>();
        if (m == null) m = thing.gameObject.AddComponent<TifaThingMotion>();
        m.shakeUntil = Time.time + 1.2f;
    }

    void Update()
    {
        float t = Time.time;
        for (int i = 0; i < movers.Count; i++)
        {
            var m = movers[i];
            if (m.t == null) continue;
            switch (m.kind)
            {
                case "spin y": m.t.localRotation = m.rot * Quaternion.Euler(0f, t * 240f + m.seed * 36f, 0f); break;
                case "spin z": m.t.localRotation = m.rot * Quaternion.Euler(0f, 0f, t * 200f + m.seed * 36f); break;
                case "sway": m.t.localRotation = m.rot * Quaternion.Euler(Mathf.Sin(t * 0.9f + m.seed) * 2.5f, 0f, Mathf.Sin(t * 0.7f + m.seed * 1.3f) * 2.5f); break;
                case "peck":
                {
                    float c = Mathf.Repeat(t * 0.6f + m.seed, 3f);
                    float dip = c < 0.3f ? Mathf.Sin(c / 0.3f * Mathf.PI) : 0f;
                    m.t.localRotation = m.rot * Quaternion.Euler(dip * 55f, Mathf.Sin(t * 0.5f + m.seed) * 25f, 0f);
                    break;
                }
                case "blink":
                {
                    bool on = Mathf.Repeat(t * 1.3f + m.seed, 1f) > 0.15f;
                    if (m.t.gameObject.activeSelf != on) m.t.gameObject.SetActive(on);
                    break;
                }
                case "pulse": m.t.localScale = m.scale * (shakeUntil > t ? 1f + 0.12f * Mathf.Sin(t * 60f) : 1f); break;
            }
        }
        if (rollLook != null)
        {
            Vector3 p = transform.position, d = p - lastPos;
            d.y = 0f;
            if (d.sqrMagnitude > 1e-8f && d.magnitude < 1f)
                rollLook.Rotate(Vector3.Cross(Vector3.up, d.normalized), d.magnitude / rollRadius * Mathf.Rad2Deg, Space.World);
            lastPos = p;
        }
        if (look == null) { look = transform.Find("look"); if (look != null) lookAt = look.localPosition; }
        if (look != null)
        {
            if (shakeUntil > t) look.localPosition = lookAt + new Vector3(Mathf.Sin(t * 70f) * 0.01f, Mathf.Abs(Mathf.Sin(t * 55f)) * 0.008f, Mathf.Cos(t * 63f) * 0.01f);
            else if (look.localPosition != lookAt) look.localPosition = lookAt;
        }
    }
}
