// A person of the building (Tifa on the Quest 4): walks rounds on their own
// floor with a NavMeshAgent, stops a while at each place, and now and then
// needs a hand (frowning, sad, confused, agitated or bored) for a while,
// standing still meanwhile so Tifa can come and offer. TifaClient's "help"
// puts their state back to normal; so does the end of the while.
//
// TifaBuilding makes these; any person with a TifaEntity and a NavMeshAgent
// can have one (set the stops in the Inspector).
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;

[RequireComponent(typeof(NavMeshAgent))]
public class TifaWalker : MonoBehaviour
{
    [Tooltip("Places on their floor they walk between (world positions on the NavMesh).")]
    public List<Vector3> stops = new List<Vector3>();
    [Tooltip("Seconds they stay at a place, from and to.")]
    public Vector2 pause = new Vector2(4f, 15f);
    [Tooltip("Chance, at each stop, that they come to need a hand.")]
    [Range(0f, 1f)] public float needChance = 0.12f;
    [Tooltip("How long a need lasts if nobody helps, seconds from and to.")]
    public Vector2 needSeconds = new Vector2(25f, 50f);
    public string[] needs = { "frowning", "sad", "confused", "agitated", "bored" };
    [Tooltip("Stays where they are (a receptionist): needs still come and go.")]
    public bool stayPut = false;
    [Tooltip("Their own dice, so a building's people move the same way each run.")]
    public int seed = 1;
    [Tooltip("q37 (Quest 22): shuts a door behind them once through it (a third of the building's people; TifaStates does it).")]
    public bool shutsDoors;

    // q41 (25 November, TifaAskers): someone who has asked her for something waits where they are until this time, or
    // comes along behind `follow` (her, when she says "Come with me").
    [System.NonSerialized] public float heldUntil;
    [System.NonSerialized] public Transform follow;

    [Header("Read-only")]
    public string doing = "";
    public int rounds, needsHad;

    NavMeshAgent agent;
    public NavMeshAgent Agent => agent;  // q37: for TifaStates (doors on their way, lights going into a dark room)
    TifaEntity entity;
    System.Random rng;
    float waitUntil, needUntil;
    bool walking;

    float Between(Vector2 r) => r.x + (float)rng.NextDouble() * (r.y - r.x);

    void Start()
    {
        agent = GetComponent<NavMeshAgent>();
        entity = GetComponent<TifaEntity>();
        rng = new System.Random(seed);
        waitUntil = Time.time + Between(pause);
        doing = "waiting";
    }

    void Update()
    {
        if (agent == null || !agent.isOnNavMesh) return;
        bool inNeed = entity != null && entity.state != "normal";
        if (needUntil > 0f && (!inNeed || Time.time > needUntil))
        {
            // Helped (TifaClient set it back), or the while is over.
            if (entity != null) entity.state = "normal";
            needUntil = 0f;
            inNeed = false;
            waitUntil = Time.time + Between(pause);
            doing = "waiting";
        }
        if (inNeed)
        {
            if (walking) { agent.ResetPath(); walking = false; }
            return;
        }
        if (Time.time < heldUntil)
        {
            // Waiting for her, or coming with her: a step or two behind.
            if (follow != null && (follow.position - transform.position).sqrMagnitude > 1.6f * 1.6f)
            {
                agent.isStopped = false;
                agent.SetDestination(follow.position);
                walking = true;
                doing = "coming with her";
            }
            else if (walking)
            {
                agent.ResetPath();
                walking = false;
                doing = "waiting for her";
            }
            return;
        }
        if (follow != null)
        {
            // Let go: back to their rounds from where they are.
            follow = null;
            if (walking) { agent.ResetPath(); walking = false; }
            waitUntil = Time.time + Between(pause);
            doing = "waiting";
        }
        if (walking)
        {
            if (agent.pathPending || agent.remainingDistance > agent.stoppingDistance + 0.25f) return;
            walking = false;
            rounds++;
            waitUntil = Time.time + Between(pause);
            doing = "waiting";
            if (entity != null && needs.Length > 0 && rng.NextDouble() < needChance)
            {
                entity.state = needs[rng.Next(needs.Length)];
                needUntil = Time.time + Between(needSeconds);
                needsHad++;
                doing = "needs a hand: " + entity.state;
            }
            return;
        }
        if (stayPut || stops.Count == 0 || Time.time < waitUntil) return;
        agent.SetDestination(stops[rng.Next(stops.Count)]);
        walking = true;
        doing = "walking";
    }
}
