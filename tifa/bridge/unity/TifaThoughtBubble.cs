// What she is thinking, over her head (Tifa on the Quest, phase 1). Put it on
// the Tifa object next to TifaClient. A panel floats above her, turned to
// face you, with the last few journal lines as they come, and what she says
// in bold for a few seconds. In the headset you read her mind as she walks;
// nothing to take off, no console to look at.
using System.Collections.Generic;
using UnityEngine;

[RequireComponent(typeof(TifaClient))]
public class TifaThoughtBubble : MonoBehaviour
{
    [Tooltip("How high over her feet the bubble's bottom edge floats, in metres: just over her head, which is 2 m up (Quest 7; it was 2.1 over her centre before, so 3.1 over the floor, and in the building most of it was in the ceiling, only the last line to be read from beside her).")]
    public float bottomOverFeet = 2.15f;  // (renamed from height, so a scene saved with the old value takes the new one)
    [Tooltip("The bubble's top never goes above this over her feet (the story's ceiling less a hand, from TifaClient.storyHeight when the body knows it): it grows with your distance only as far as that.")]
    public float ceilingClearance = 3.1f;
    public float widthMeters = 1.6f, heightMeters = 0.6f;
    [Tooltip("Letter height in millimetres at scaleAtMeters; the first headset run's 30 mm read only up close.")]
    public int fontSize = 44;
    [Tooltip("Grow the bubble with your distance from it, so the letters keep their size in your eyes (a label, not a sign).")]
    public bool scaleWithDistance = true;
    [Tooltip("The distance at which the bubble is its natural size; nearer it stays that size, further it grows, up to maxScale.")]
    public float scaleAtMeters = 2f;
    public float maxScale = 4f;
    [Tooltip("How many journal lines show at once; the newest is the lowest, nearest her head, so it is the one read from beside her.")]
    public int linesShown = 3;  // (renamed from lines, so a scene saved with 4 takes the new value)
    [Tooltip("How long what she says stays up, in seconds.")]
    public float sayFor = 5f;
    [Tooltip("How long a suggestion from her advisor stays up, in seconds (TifaAdvisor beside TifaClient; it only suggests, she decides).")]
    public float adviceFor = 15f;
    [Tooltip("The camera the bubble turns to face: the rig's head, found by itself when empty.")]
    public Camera facing;
    public bool show = true;

    TifaClient client;
    TifaVrUi.Panel panel;
    readonly List<string> recent = new List<string>();
    string said = "";
    float saidAt = -100f;
    bool saidLoud;
    string advice = "";
    float adviceAt = -100f;

    void Start()
    {
        client = GetComponent<TifaClient>();
        client.OnJournalLine += line =>
        {
            recent.Add(Trim(line));
            while (recent.Count > linesShown) recent.RemoveAt(0);
            Refresh();
        };
        client.OnSpeak += (words, loud) =>
        {
            said = words;
            saidLoud = loud;
            saidAt = Time.time;
            Refresh();
        };
        // What her advisor suggests (the language model on the Pi), as each suggestion comes: for you to read, not for her to obey.
        var advisor = GetComponent<TifaAdvisor>();
        if (advisor != null)
            advisor.Suggested += s =>
            {
                advice = s.action + " (" + s.confidence + "%)";
                adviceAt = Time.time;
                Refresh();
            };
        panel = TifaVrUi.Make(transform, "ThoughtBubble", widthMeters, heightMeters, fontSize, TextAnchor.LowerLeft);
        panel.root.transform.position = new Vector3(transform.position.x, client.FeetY + bottomOverFeet + 0.5f * heightMeters, transform.position.z);
        panel.backing.color = new Color(0.08f, 0.09f, 0.14f, 0.78f);
        // The newest line is at the bottom: when there is more than fits,
        // the oldest spill out of the top rather than the newest off the bottom.
        panel.text.verticalOverflow = VerticalWrapMode.Overflow;
        // Something to read before her first thought, so a blank bubble
        // means the text itself is not showing, not that she is silent.
        recent.Add(client.inProcess ? "(waking up: the mind is " + (string.IsNullOrEmpty(client.nativeStatus) ? "starting" : client.nativeStatus) + ")"
                                    : "(waiting for the bridge)");
        Refresh();
    }

    // "t=  36  " off the front: the tick is the console's business.
    static string Trim(string line)
    {
        int i = line.IndexOf("  ");
        if (line.StartsWith("t=") && i > 0)
        {
            int j = i;
            while (j < line.Length && line[j] == ' ') j++;
            return line.Substring(j);
        }
        return line;
    }

    void Update()
    {
        if (panel == null) return;
        panel.Show(show);
        if (!show) return;
        if (facing == null)
        {
            var rig = FindFirstObjectByType<TifaVrRig>();
            facing = rig != null && rig.head != null ? rig.head : Camera.main;
        }
        // Its size in your eyes: natural at scaleAtMeters, growing with the
        // distance beyond that (the panel's own scale is 1 mm a unit).
        // Over her feet (Quest 7), not her centre: her object's position is
        // the middle of her 2 m body.
        var feet = new Vector3(transform.position.x, client.FeetY, transform.position.z);
        float s = 1f;
        if (scaleWithDistance && facing != null)
        {
            float d = Vector3.Distance(facing.transform.position, feet + Vector3.up * bottomOverFeet);
            s = Mathf.Clamp(d / Mathf.Max(0.1f, scaleAtMeters), 1f, Mathf.Max(1f, maxScale));
        }
        // Under the ceiling (Quest 7): the top of the bubble stays a hand
        // below it (the story height less the slab and a hand), so the lines
        // are read from beside her, not from the floor above.
        float ceiling = client.storyHeight > 0f ? client.storyHeight - 0.4f : ceilingClearance;
        float room = Mathf.Max(0.2f, ceiling - bottomOverFeet);
        if (heightMeters * s > room) s = Mathf.Max(0.5f, room / heightMeters);
        panel.root.transform.localScale = Vector3.one * (0.001f * s);
        // The bottom edge stays at bottomOverFeet whatever the scale.
        panel.root.transform.position = feet + Vector3.up * (bottomOverFeet + 0.5f * heightMeters * s);
        TifaVrUi.FaceCamera(panel.root.transform, facing);
        if (!string.IsNullOrEmpty(said) && Time.time - saidAt > sayFor)
        {
            said = "";
            Refresh();
        }
        if (advice.Length > 0 && Time.time - adviceAt > adviceFor)
        {
            advice = "";
            Refresh();
        }
    }

    void Refresh()
    {
        if (panel == null) return;
        var sb = new System.Text.StringBuilder();
        foreach (var l in recent) sb.Append("<color=#cfd3dcff>").Append(l).Append("</color>\n");
        if (advice.Length > 0) sb.Append("<color=#7fe0d0ff>her advisor: ").Append(advice).Append("</color>\n");
        if (!string.IsNullOrEmpty(said))
            sb.Append("<b><color=#ffe6a0ff>“").Append(saidLoud ? said.ToUpperInvariant() : said).Append("”</color></b>");
        panel.text.text = sb.ToString().TrimEnd('\n');
    }
}
