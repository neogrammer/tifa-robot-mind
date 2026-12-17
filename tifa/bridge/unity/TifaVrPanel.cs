// The bridge's window, on your wrist (Tifa on the Quest, phase 1). Put it on
// the Player object next to TifaVrRig. A panel hangs over the left hand (or
// floats by your head when no hand is tracked, as in the Editor) with pages
// that are the bridge's typed commands: the journal, state, memory, sources,
// worldview, and a help page. The controllers work it:
//
//   X (left)            next page
//   Y (left)            ask her how she feels ("say"), shown on the panel
//   left grip + Y       save her memory now
//   left trigger + Y    sleep: consolidate memory (as "sleep" in the window)
//   B (right)           hide and show the panel
//   A (right)           ghost / person (TifaVrPlayer)
//
// The phrase board (Tifa on the Quest 5), the "say" page after the journal:
// a few lines she understands, for when the headset's microphone is not
// enough (a loud room) or not there. On that page:
//
//   right trigger       the next line;  right grip: the one before
//   Y                   say it, as you (TifaClient.SpeakAsVisitor)
//
// and the page shows what her ears are doing and what they heard last.
//
// Hold to speak (Tifa on the Quest 15; the user, 13 November): the right
// trigger, held, is the talk button (TifaEars), and a small sign that says
// "Speak" hangs low in your view for as long as the microphone is heard. On
// the say page the right grip then chooses the next line (it goes round), and
// the trigger is left to talking.
//
// The header shows the mode, the tick, the battery and her mood; the footer
// her readout. The pages ask TifaClient.Console(), so they read the same
// over TCP with the bridge program.
using UnityEngine;

[RequireComponent(typeof(TifaVrRig))]
public class TifaVrPanel : MonoBehaviour
{
    [Tooltip("Her body: found by itself when empty.")]
    public TifaClient client;
    [Tooltip("Hang the panel on the left hand (else it floats low and left of the head).")]
    public bool attachToHand = true;
    public Vector3 handOffset = new Vector3(0f, 0.09f, 0.04f);
    public Vector3 handTilt = new Vector3(50f, 0f, 0f);
    public Vector3 headOffset = new Vector3(-0.35f, -0.25f, 0.8f);
    public float widthMeters = 0.4f, heightMeters = 0.34f;
    [Tooltip("Letter height in millimetres (the first headset run's 15 mm read only with the wrist at your face).")]
    public int fontSize = 18;
    [Tooltip("Journal lines on the journal page (they wrap; the newest are at the bottom).")]
    public int journalLines = 6;
    public float refreshEvery = 0.5f;
    public bool show = true;
    [Header("The \"Speak\" sign (Tifa on the Quest 15)")]
    [Tooltip("Where the sign hangs, from your head: a little below where you look.")]
    public Vector3 speakOffset = new Vector3(0f, -0.13f, 0.6f);
    public float speakWidth = 0.17f, speakHeight = 0.065f;
    public int speakFontSize = 34;

    enum Page { Journal, Say, State, Memory, Sources, Worldview, Help }

    [Tooltip("The phrase board's lines (the say page): things she understands, said as you.")]
    public string[] phrases =
    {
        "Tifa, come here", "Follow me", "Stop", "Wait", "Careful, that is hot", "It is safe", "Help",
        "Thank you", "How are you?", "What do you see?", "Who am I?", "I am your owner", "Yes", "No",
        "Where is Jo?", "Where is Pat?", "When did you last see Jo?", "What is upstairs?", "What is downstairs?", "What is on the ground floor?",
    };
    // Tifa on the Quest 6: questions about what she may not see, answered by
    // thinking (her memory brought back from the headset's own disk). Added
    // to the board at start if the scene's list does not have them (a list
    // saved in a scene keeps its old lines).
    static readonly string[] kQuest6Phrases =
    {
        "Where is Jo?", "Where is Pat?", "When did you last see Jo?", "What is upstairs?", "What is downstairs?", "What is on the ground floor?",
    };
    // q41 (25 November): needs she answers by what she knows things are for (Quest 21) and with her hand and the
    // light switches (Quest 22), on the board so they can be picked without saying them: until now only the
    // microphone could say one, and in all her runs on the headset nobody had.
    static readonly string[] kQuest21Phrases =
    {
        "I need to sit down", "I need a drink", "It is dark", "Where can I wash my hands?", "Where can I throw this away?", "I want to read",
    };
    int chosen;
    TifaEars ears;
    TifaAdvisor advisor;  // q30: how her advisor's asking goes, on the journal page
    Page page = Page.Journal;
    TifaVrRig rig;
    TifaVrPlayer player;
    TifaVrUi.Panel panel;
    TifaVrUi.Panel speakSign;
    bool speakShown;
    float refreshTimer;
    string lastAnswer = "";
    float answerAt = -100f;
    const int kMaxLines = 16;

    void Start()
    {
        rig = GetComponent<TifaVrRig>();
        player = GetComponent<TifaVrPlayer>();
        if (client == null) client = FindFirstObjectByType<TifaClient>();
        if (client != null) ears = client.GetComponent<TifaEars>();
        if (client != null) advisor = client.GetComponent<TifaAdvisor>();
        panel = TifaVrUi.Make(transform, "WristPanel", widthMeters, heightMeters, fontSize);
        // Quest 15: the sign that says the microphone is heard, on your head so it is where you look.
        speakSign = TifaVrUi.Make(rig.head != null ? rig.head.transform : transform, "SpeakSign", speakWidth, speakHeight, speakFontSize, TextAnchor.MiddleCenter);
        speakSign.root.transform.localPosition = speakOffset;
        speakSign.root.transform.localRotation = Quaternion.identity;
        speakSign.text.text = "Speak";
        if (speakSign.backing != null) speakSign.backing.color = new Color(0.05f, 0.3f, 0.28f, 0.85f);
        speakSign.Show(false);
        // Quest 28 (the user, 27 November: "Need lines first on wrist"): the six need lines at the top of the say page,
        // there at once (they were at the end of 26 lines, nine shown at a time: the right grip about 20 times).
        var list = new System.Collections.Generic.List<string>(kQuest21Phrases);
        foreach (var q in phrases ?? new string[0])
            if (!list.Contains(q)) list.Add(q);
        foreach (var q in kQuest6Phrases)
            if (!list.Contains(q)) list.Add(q);
        phrases = list.ToArray();
        Refresh();
    }

    void Update()
    {
        if (panel == null) return;
        // The "Speak" sign: up for as long as the microphone is heard, whether the panel shows or not.
        bool heard = ears != null && ears.enabled && ears.talking;
        if (speakSign != null && heard != speakShown)
        {
            speakShown = heard;
            if (heard)
            {
                // On your head, wherever the rig's camera turned up (it may not have been there at Start).
                var sign = speakSign.root.transform;
                if (rig.head != null && sign.parent != rig.head.transform)
                {
                    sign.SetParent(rig.head.transform, false);
                    sign.localPosition = speakOffset;
                    sign.localRotation = Quaternion.identity;
                }
                speakSign.text.text = ears.connected ? "Speak" : "Speak\n<size=16>(her ears are not listening yet)</size>";
            }
            speakSign.Show(heard);
        }
        if (rig.Pressed(TifaVrRig.Button.B)) show = !show;
        panel.Show(show);
        if (!show) return;
        Place();
        if (rig.Pressed(TifaVrRig.Button.X))
        {
            page = (Page)(((int)page + 1) % System.Enum.GetValues(typeof(Page)).Length);
            Refresh();
        }
        if (page == Page.Say && phrases != null && phrases.Length > 0)
        {
            // Quest 15: the talk button is not the line chooser too. With the trigger held to speak, the grip
            // goes on to the next line (round and round); with the grip held to speak, the trigger does.
            bool triggerTalks = TalkButtonIs(TifaVrRig.Button.RightTrigger), gripTalks = TalkButtonIs(TifaVrRig.Button.RightGrip);
            if (!triggerTalks && rig.Pressed(TifaVrRig.Button.RightTrigger)) { chosen = (chosen + 1) % phrases.Length; Refresh(); }
            if (!gripTalks && rig.Pressed(TifaVrRig.Button.RightGrip)) { chosen = (chosen + (triggerTalks ? 1 : phrases.Length - 1)) % phrases.Length; Refresh(); }
        }
        if (rig.Pressed(TifaVrRig.Button.Y) && client != null)
        {
            if (page == Page.Say && phrases != null && phrases.Length > 0 && !rig.Held(TifaVrRig.Button.LeftGrip) && !rig.Held(TifaVrRig.Button.LeftTrigger))
            {
                string line = phrases[Mathf.Clamp(chosen, 0, phrases.Length - 1)];
                client.SpeakAsVisitor(line.ToLowerInvariant(), 1f, false);
                Answer("you said \"" + line + "\"");
            }
            else if (rig.Held(TifaVrRig.Button.LeftGrip))
            {
                client.SaveMemory("asked on the panel");
                Answer("[saved memory]");
            }
            else if (rig.Held(TifaVrRig.Button.LeftTrigger))
            {
                Answer(client.Console("sleep"));
            }
            else
            {
                Answer(client.Console("say"));
            }
        }
        refreshTimer += Time.deltaTime;
        if (refreshTimer >= refreshEvery)
        {
            refreshTimer = 0f;
            Refresh();
        }
    }

    bool TalkButtonIs(TifaVrRig.Button b) => ears != null && ears.enabled && ears.holdToSpeak && ears.FromVisitor && ears.talkButton == b;

    // How to speak to her, for the say page and the help page.
    string HowToSpeak()
    {
        if (ears == null || !ears.enabled || !ears.FromVisitor) return "";
        if (!ears.holdToSpeak) return "just talk: the headset hears you";
        return "hold the " + ButtonName(ears.talkButton) + " and talk: she hears the microphone only while it is held";
    }

    // q45d: the battery's two buttons, for the help page.
    string BatteryButtons()
    {
        if (client == null) return "";
        string s = "";
        if (client.fastDrainPerSecond > 0f)
            s += ButtonName(client.drainButton) + " held, off her dock: drain her fast, down to where she makes for her charger\n";
        if (client.fastChargePerSecond > 0f && ears != null && ears.enabled && ears.holdToSpeak)
            s += ButtonName(ears.talkButton) + " held while she charges on her dock: charge her fast (no speaking)\n";
        return s;
    }

    static string ButtonName(TifaVrRig.Button b)
    {
        switch (b)
        {
            case TifaVrRig.Button.RightTrigger: return "right trigger";
            case TifaVrRig.Button.RightGrip: return "right grip";
            case TifaVrRig.Button.LeftTrigger: return "left trigger";
            case TifaVrRig.Button.LeftGrip: return "left grip";
            case TifaVrRig.Button.LeftStickClick: return "left stick (pressed in)";
            case TifaVrRig.Button.RightStickClick: return "right stick (pressed in)";
            case TifaVrRig.Button.Menu: return "menu button";
            default: return b + " button";
        }
    }

    void Answer(string text)
    {
        lastAnswer = (text ?? "").Trim();
        answerAt = Time.time;
        Refresh();
    }

    void Place()
    {
        var t = panel.root.transform;
        bool onHand = attachToHand && rig.leftHand != null && rig.headsetActive;
        if (onHand)
        {
            t.SetParent(rig.leftHand, false);
            t.localPosition = handOffset;
            t.localRotation = Quaternion.Euler(handTilt);
        }
        else if (rig.head != null)
        {
            t.SetParent(rig.head.transform, false);
            t.localPosition = headOffset;
            t.localRotation = Quaternion.identity;
        }
    }

    void Refresh()
    {
        if (panel == null) return;
        var sb = new System.Text.StringBuilder();
        string mode = player != null ? player.mode.ToString().ToLowerInvariant() : "";
        if (client != null)
        {
            sb.Append("<b>").Append(mode).Append("</b>  tick ").Append(client.ticks).Append("  battery ").Append(Mathf.RoundToInt(client.battery)).Append("%");
            if (!string.IsNullOrEmpty(client.mood)) sb.Append("  mood: ").Append(client.mood);
            if (client.hibernating) sb.Append("  <color=#ff9f80ff>hibernating</color>");
            sb.Append('\n');
        }
        sb.Append("<color=#9fb4ffff>").Append(page.ToString().ToLowerInvariant()).Append("</color>  ")
          .Append(page == Page.Say ? (TalkButtonIs(TifaVrRig.Button.RightTrigger) ? "(X: next page, grip: next line, Y: say it, B: hide)\n\n" : "(X: next page, trigger / grip: choose, Y: say it, B: hide)\n\n")
                                   : "(X: next page, Y: how are you, B: hide)\n\n");
        sb.Append(PageText());
        if (!string.IsNullOrEmpty(lastAnswer) && Time.time - answerAt < 12f)
            sb.Append("\n<color=#ffe6a0ff>").Append(Clip(lastAnswer, 6)).Append("</color>");
        panel.text.text = sb.ToString();
    }

    string PageText()
    {
        if (client == null) return "(no TifaClient in the scene)";
        switch (page)
        {
            case Page.Journal:
                {
                    var lines = client.Narration;
                    var sb = new System.Text.StringBuilder();
                    int from = Mathf.Max(0, lines.Count - Mathf.Max(1, journalLines));
                    for (int i = from; i < lines.Count; ++i) sb.Append(lines[i]).Append('\n');
                    if (!string.IsNullOrEmpty(client.readout)) sb.Append("<i>").Append(client.readout).Append("</i>");
                    if (advisor != null && advisor.enabled) sb.Append("\n<color=#7fe0d0ff>advisor: ").Append(advisor.Summary()).Append("</color>");
                    return sb.ToString();
                }
            case Page.Say:
                {
                    var sb = new System.Text.StringBuilder();
                    int n = phrases != null ? phrases.Length : 0;
                    int from = Mathf.Clamp(chosen - 4, 0, Mathf.Max(0, n - 9)), to = Mathf.Min(n, from + 9);
                    for (int i = from; i < to; ++i)
                        sb.Append(i == chosen ? "<color=#ffe6a0ff>> " + phrases[i] + "</color>" : "   " + phrases[i]).Append('\n');
                    if (ears != null && ears.enabled)
                    {
                        sb.Append("\n<i>her ears: ").Append(string.IsNullOrEmpty(ears.status) ? (ears.connected ? "listening" : "not listening") : ears.status).Append("</i>");
                        if (!string.IsNullOrEmpty(ears.lastHeard)) sb.Append("\n<i>heard last: ").Append(ears.lastHeard).Append("</i>");
                        if (HowToSpeak().Length > 0) sb.Append("\n<i>to speak: ").Append(HowToSpeak()).Append("</i>");
                    }
                    else sb.Append("\n<i>her ears: none in the scene (the board is how she hears you)</i>");
                    return sb.ToString();
                }
            case Page.State: return Clip(client.Console("state"), kMaxLines);
            case Page.Memory: return Clip(client.Console("memory"), kMaxLines);
            case Page.Sources: return Clip(client.Console("sources"), kMaxLines);
            case Page.Worldview: return Clip(client.Console("worldview"), kMaxLines);
            default:
                return "X: next page\nY: ask her how she feels\nleft grip + Y: save her memory\nleft trigger + Y: sleep (consolidate memory)\n" +
                       (TalkButtonIs(TifaVrRig.Button.RightTrigger) ? "say page: right grip for the next line, Y to say it\n" : "say page: right trigger / grip to choose a line, Y to say it\n") +
                       (HowToSpeak().Length > 0 ? "to speak: " + HowToSpeak() + "\n" : "") +
                       BatteryButtons() +
                       "B: hide / show this panel\nA: ghost (fly, unseen) / person (walk, she sees you)\n" +
                       "left stick: move along where you look; right stick: turn (ghost: up and down)\n\n" +
                       "journal file: " + client.journalPath + "\nmind: " + client.nativeStatus;
        }
    }

    // The last n lines of a long answer (memory grows): the panel is small.
    static string Clip(string text, int n)
    {
        if (string.IsNullOrEmpty(text)) return "";
        var lines = text.TrimEnd('\n').Split('\n');
        if (lines.Length <= n) return text.TrimEnd('\n');
        var sb = new System.Text.StringBuilder("...\n");
        for (int i = lines.Length - n; i < lines.Length; ++i) sb.Append(lines[i]).Append('\n');
        return sb.ToString().TrimEnd('\n');
    }
}
