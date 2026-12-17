// Understanding (Quest 29, 15 December 2026): what a sentence someone said to her means, in her own words. Her ears
// know a fixed list of phrases (a grammar) and her mind a table of needs; the ears' second recognizer hears the whole
// sentence ("where can I wash my hands"), and here it goes to a small language model on the Pi 5 (tifa-understand,
// port 8083: advisor/understand-setup.sh), which can answer only in her format: one of her phrases or none, one of
// her needs or none, a thing named, and whether they said not to. TifaClient holds a heard word for its meaning a
// short while and sends both to her mind (Heard's said, need, thing, negated); her mind takes such a need before
// her phrase table's guess.
//
// She is whole without it: until the server has answered once, and whenever it stops answering, a word goes on to
// her at once as before, and only the sentence goes with it. "stop" is never held.
//
// Add it beside TifaClient (on Tifa). The advisor library (libtifa_advisor_native) carries the asking; the mind's
// library (libtifa_native) gives the two lists.
using System;
using System.Collections.Generic;
using UnityEngine;

public class TifaUnderstand : MonoBehaviour
{
    [Tooltip("Ask the small model what each heard sentence means. Untick: her phrase table only, as before Quest 29.")]
    public bool understand = true;
    [Tooltip("The Pi's address. Empty: TifaAdvisor's Host, else 192.168.0.7.")]
    public string host = "";
    [Tooltip("The understanding server's port on the Pi (tifa-understand).")]
    public int port = 8083;
    [Tooltip("How long a heard word waits for its meaning, in seconds, once the server has answered before. Past it the word goes on alone.")]
    [Range(0.5f, 8f)] public float holdSeconds = 3f;

    [Header("Read-only")]
    public string status = "not started";
    public int asked, answered, needsMadeOut, late, failed;
    public string lastSentence = "", lastMeaning = "";

    [Serializable] public class Meaning { public bool ok; public string phrase; public string need; public string thing; public bool negated; public string error; }
    [Serializable] class Suggestion { public ulong context; public string answer; }
    [Serializable] class Suggestions { public Suggestion[] suggestions; }
    [Serializable] class Status { public bool reachable; public int requests; public int failed; public string error; }

    IntPtr native = IntPtr.Zero;
    string phrases = "[]", needs = "[]";
    bool everAnswered;
    readonly Dictionary<ulong, Meaning> meanings = new Dictionary<ulong, Meaning>();
    readonly Dictionary<ulong, float> askedAt = new Dictionary<ulong, float>();

    /// The server has answered before and is reachable now: a heard word may wait for its meaning.
    public bool Holds => understand && native != IntPtr.Zero && everAnswered && Reachable;
    bool Reachable { get; set; }

    void Start()
    {
        if (!understand) { status = "off"; return; }
        try
        {
            phrases = TifaNative.PhrasesJson();
            needs = TifaNative.NeedWordsJson();
            if (phrases == "[]" || needs == "[]") { status = "off: the mind's library gives no lists (an older library)"; return; }
            string h = (host ?? "").Trim();
            if (h.Length == 0)
            {
                var adv = GetComponent<TifaAdvisor>();
                h = adv != null && !string.IsNullOrEmpty(adv.host) ? adv.host.Trim() : "192.168.0.7";
            }
            native = TifaAdvisorNative.Create(TifaAdvisorNative.UnderstandOptions(h, port));
            if (native == IntPtr.Zero) { status = "off: " + TifaAdvisorNative.LastError(); return; }
            status = "asking " + h + ":" + port + " (not answered yet)";
            Debug.Log("Tifa understand: " + status);
        }
        catch (Exception e)
        {
            native = IntPtr.Zero;
            status = "off: the advisor's library is not in the app (" + e.GetType().Name + ")";
            Debug.Log("Tifa understand: " + status);
        }
    }

    void OnDestroy()
    {
        if (native != IntPtr.Zero) TifaAdvisorNative.Destroy(native);
        native = IntPtr.Zero;
    }

    /// Asks what the sentence means; its number (0 when not asked). Returns at once.
    public ulong Ask(string sentence)
    {
        if (!understand || native == IntPtr.Zero || string.IsNullOrEmpty(sentence)) return 0;
        ulong id = TifaAdvisorNative.Ask(native, TifaAdvisorNative.UnderstandContext(sentence, phrases, needs));
        if (id == 0) { failed++; return 0; }
        asked++;
        askedAt[id] = Time.realtimeSinceStartup;
        lastSentence = sentence;
        return id;
    }

    /// The meaning of an asked sentence once it has come (null before it has, or when it was no meaning).
    public Meaning Take(ulong id)
    {
        Poll();
        if (id == 0 || !meanings.TryGetValue(id, out var m)) return null;
        meanings.Remove(id);
        askedAt.Remove(id);
        return m;
    }

    /// Lets go of a sentence whose word went on alone; its answer, if it comes, is counted late and dropped.
    public void Forget(ulong id)
    {
        if (id == 0) return;
        meanings.Remove(id);
        if (askedAt.Remove(id)) late++;
    }

    void Update() => Poll();

    int polledFrame = -1;
    void Poll()
    {
        if (native == IntPtr.Zero || polledFrame == Time.frameCount) return;
        polledFrame = Time.frameCount;
        Suggestions got = null;
        try { got = JsonUtility.FromJson<Suggestions>(TifaAdvisorNative.Take(native)); } catch (Exception) { }
        if (got != null && got.suggestions != null)
            foreach (var s in got.suggestions)
            {
                if (s == null || string.IsNullOrEmpty(s.answer)) continue;
                everAnswered = true;
                answered++;
                Meaning m = null;
                try { m = JsonUtility.FromJson<Meaning>(TifaAdvisorNative.ParseMeaning(s.answer, phrases, needs)); } catch (Exception) { }
                if (m == null || !m.ok) { failed++; continue; }
                if (!string.IsNullOrEmpty(m.need)) needsMadeOut++;
                lastMeaning = (string.IsNullOrEmpty(m.phrase) ? "" : "\"" + m.phrase + "\" ") + (string.IsNullOrEmpty(m.need) ? "" : "need " + m.need + " ") +
                              (string.IsNullOrEmpty(m.thing) ? "" : "thing " + m.thing + " ") + (m.negated ? "(not)" : "");
                if (askedAt.ContainsKey(s.context)) meanings[s.context] = m;
                else late++;
                Debug.Log("Tifa understand: \"" + lastSentence + "\" means " + (lastMeaning.Length > 0 ? lastMeaning : "nothing of hers"));
            }
        if (Time.frameCount % 30 == 0)
        {
            Status st = null;
            try { st = JsonUtility.FromJson<Status>(TifaAdvisorNative.Status(native)); } catch (Exception) { }
            if (st != null)
            {
                Reachable = st.reachable;
                status = (everAnswered ? (st.reachable ? "answering" : "not answering now") : "not answered yet") +
                         (string.IsNullOrEmpty(st.error) ? "" : ": " + st.error);
            }
        }
    }

    /// How long a word waits for its meaning.
    public float HoldFor => holdSeconds;
}
