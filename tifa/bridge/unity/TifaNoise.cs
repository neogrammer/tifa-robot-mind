// A noise in Unity (iteration 13). Put this on any GameObject (a door, a
// vase, a cube): press its key in Play mode, or tick `bang` in the
// Inspector, and a sound comes from where that object is, this loud.
// TifaClient sends it to the mind in the next tick's observation, placed
// (the mind knows where it came from): something unexpected that takes all
// her attention, dealt with in her order (the authority she is under, the
// others, her own call). A "heard" noise from the real ears (tifa_ears, a
// microphone) reaches her the same way, only from nowhere she can tell.
//
// Several of these in a scene, each with its own key, make a demo: N for a
// knock at the door, B for a bang behind the cabinet.
//
// How she hears it (iteration 14): Placed (she knows where it came from, as
// before), Bearing (a direction only, as a microphone array would give it:
// she turns her head that way and takes what is new there for its source),
// or Unplaced (from nowhere she can tell: with a camera she looks round).
using UnityEngine;

public class TifaNoise : MonoBehaviour
{
    public enum HeardAs { Placed, Bearing, Unplaced }

    [Tooltip("Press this key in Play mode and the noise happens here")]
    public KeyCode key = KeyCode.N;
    [Range(0f, 1f)] public float level = 0.7f;
    public string kind = "noise";
    [Tooltip("How her ears get it (iteration 14): where it came from, a direction only, or nothing to go by")]
    public HeardAs heardAs = HeardAs.Placed;
    [Tooltip("Tick it to make the noise now (it unticks itself)")]
    public bool bang;

    [Header("Read-only")]
    public int times;

    TifaClient tifa;

    void Start()
    {
#if UNITY_2023_1_OR_NEWER
        tifa = FindFirstObjectByType<TifaClient>();  // FindObjectOfType is obsolete there (the user's Editor, 30 October)
#else
        tifa = FindObjectOfType<TifaClient>();
#endif
        if (tifa == null) Debug.Log("TifaNoise: no TifaClient in the scene; this noise reaches nobody.");
    }

    // The key is read from the GUI event stream, as TifaTrustSurvey reads
    // F8: it works with either of Unity's input systems (UnityEngine.Input
    // throws when the project uses only the new Input System package). The
    // Game view must have the focus, as for any key.
    void OnGUI()
    {
        var ev = Event.current;
        if (ev.type != EventType.KeyDown || ev.keyCode != key) return;
        bang = true;
        ev.Use();
    }

    void Update()
    {
        if (!bang) return;
        bang = false;
        if (tifa == null) return;
        tifa.Noise(transform.position.x, transform.position.z, level, kind, (int)heardAs);
        times++;
        Debug.Log($"{name}: a noise ({kind}, {Mathf.RoundToInt(level * 100f)}% loud) at ({transform.position.x:F1}, {transform.position.z:F1}), heard {heardAs}");
    }
}
