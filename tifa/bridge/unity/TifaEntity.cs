// Attach to any GameObject Tifa should be able to see. Fill in the qualities
// that a narrow perception model would report. "state" is only for people.
//
// Qualities Tifa understands today (add your own freely; they are just keys):
//   kind: object | person | dock        shape: box | round | flat | upright ...
//   color: silver | red | ...            size: 0..1 (numeric)
//   temperature: 0..1 (numeric, only reported up close)
//   face: <a stable id from a face/re-identification model>  (people)
//   state: normal | frowning | sad | confused | agitated | hurt | danger | unconscious (people)
//   age: child | adult   and   sex: female | male   (people; read only by the
//        rescue order when two or more people need help at once; see PROTOCOL.md)
//
// Tifa names things by their qualities in its narration: a cube with
// shape=box, color=silver and temperature 0.95 up close becomes "the hot
// silver box"; a person is called by their face tag ("Jo").
using System;
using System.Collections.Generic;
using UnityEngine;

public class TifaEntity : MonoBehaviour
{
    [Serializable]
    public class QualityTag { public string key; public string tag; [Range(0, 1)] public float confidence = 1f; }
    [Serializable]
    public class QualityNum { public string key; [Range(0, 1)] public float value; [Range(0, 1)] public float confidence = 1f; }

    [Tooltip("Visible from across the room.")]
    public List<QualityTag> tags = new List<QualityTag>();
    public List<QualityNum> numbers = new List<QualityNum>();

    [Tooltip("Only visible within close-look range (e.g. temperature).")]
    public List<QualityNum> closeUpNumbers = new List<QualityNum>();

    [Header("People only")]
    public bool isPerson = false;
    public string state = "normal";
    [Tooltip("What this person says when Tifa offers help: yes | no | not now")]
    public string replyToOffers = "no";

    [Header("Things only")]
    [Tooltip("Pain Tifa feels on contact, 0..1 (a hot stove is ~0.95).")]
    [Range(0, 1)] public float painOnContact = 0f;
    public bool isDock = false;

    [Header("Under a hand (Tifa on the Quest 14)")]
    [Tooltip("Its mass in kilograms. Below 0: worked out when it is first needed, from its bulk, its shape and a number of its own (TifaTouch.Weigh), so that two things that look alike need not weigh alike.")]
    public float mass = -1f;
    [Tooltip("How it holds to the floor: the share of its weight a push must overcome for it to slide.")]
    [Range(0f, 1.5f)] public float grip = 0.45f;
    [Tooltip("Set by TifaTouch.Weigh unless the mass above was set by hand: it rolls on from a push (round, or on wheels); it rocks (tall and narrow); it is fixed (plumbed in, bolted down).")]
    public bool rolls, rocks, fixedInPlace;
    [NonSerialized] public bool weighed;
    [NonSerialized] public float wide, tall, vol;

    [Header("Things with state (q37, Quest 22)")]
    [Tooltip("How it is set, as her eyes see it clearly: a door shut or open, a light switch on or off (TifaStates keeps it); empty for anything else.")]
    [NonSerialized] public string thingState = "";
    [NonSerialized] public bool heldByHer;  // in her hand (TifaClient "grasp"): carried, not on the floor for her eyes

    // Stats the demo scene can show.
    [NonSerialized] public int touches, offers, pushes;

    // Every enabled TifaEntity registers itself here, so TifaClient never has
    // to search the scene.
    public static readonly List<TifaEntity> All = new List<TifaEntity>();
    void OnEnable() { if (!All.Contains(this)) All.Add(this); }
    void OnDisable() { All.Remove(this); }
}
