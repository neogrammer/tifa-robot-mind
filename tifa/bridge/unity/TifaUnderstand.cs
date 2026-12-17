// Understanding (Quest 29, 15 December 2026): what a sentence someone said to her means, in her own words. Her ears
// know a fixed list of phrases (a grammar) and her mind a table of needs; the ears' second recognizer hears the whole
// sentence ("where can I wash my hands"), and here it goes to a small language model on the Pi 5 (tifa-understand,
// port 8083: advisor/understand-setup.sh), which can answer only in her format: whether they want something at all,
// which of her needs it is or none, whether they said not to, and a thing named (advisor/understand.h).
//
// q45c (after his q45 run): no word waits for its meaning. TifaClient sends the word at once with its sentence, and
// the meaning after it when it comes (her mind takes a need from it unless her own words already gave it); a meaning
// that has not come in Max Wait Seconds is let go. The card lists her needs with the ways each is said and has no
// phrase list (her ears give the phrase). The server is asked with tifa-llm's key, as TifaAdvisor is (q45 sent none,
// and tifa-understand refuses a request without it).
//
// She is whole without it: with no server, or one that does not answer, every word goes on as before with its
// sentence alone. "stop" is never asked about.
//
// Add it beside TifaClient (on Tifa). The advisor library (libtifa_advisor_native) carries the asking; the mind's
// library (libtifa_native) gives her needs.
using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;

public class TifaUnderstand : MonoBehaviour
{
    [Tooltip("Ask the small model what each heard sentence means. Untick: her phrase table only, as before Quest 29.")]
    public bool understand = true;
    [Tooltip("The Pi's address. Empty: TifaAdvisor's Host, else 192.168.0.7.")]
    public string host = "";
    [Tooltip("The understanding server's port on the Pi (tifa-understand).")]
    public int port = 8083;
    [Tooltip("q45c: how long a sentence's meaning is waited for, in seconds; past it the meaning is let go (the word went on long before).")]
    [Range(2f, 20f)] public float maxWaitSeconds = 10f;

    [Header("Read-only")]
    public string status = "not started";
    public int asked, answered, needsMadeOut, late, failed;
    public string lastSentence = "", lastMeaning = "";

    [Serializable] public class Meaning { public bool ok; public string phrase; public string need; public string thing; public bool negated; public bool asks; public string error; }
    [Serializable] class Suggestion { public ulong context; public string answer; }
    [Serializable] class Suggestions { public Suggestion[] suggestions; }
    [Serializable] class Status { public bool reachable; public int requests; public int failed; public string error; }
    [Serializable] class Options { public string host; public int port; public string key; public string key_file; public int suggestions; public int card_tokens; public int reason_chars; public int answer_ms; public int retry_ms; public int connect_ms; }

    IntPtr native = IntPtr.Zero;
    string needs = "[]";
    const string Phrases = "[]";  // q45c: her phrases are not in the card
    readonly Dictionary<ulong, Meaning> meanings = new Dictionary<ulong, Meaning>();
    readonly Dictionary<ulong, float> askedAt = new Dictionary<ulong, float>();
    readonly Dictionary<ulong, string> sentences = new Dictionary<ulong, string>();
    ulong warmId;
    float warmAt;
    bool warmed;

    /// How long TifaClient waits for a sentence's meaning before letting it go.
    public float MaxWait => maxWaitSeconds;

    void Start()
    {
        if (!understand) { status = "off"; return; }
        try
        {
            needs = TifaNative.NeedCuesJson();  // q45c: with the ways each is said (an older library: the words alone)
            if (needs == "[]") { status = "off: the mind's library gives no needs (an older library)"; return; }
            var adv = GetComponent<TifaAdvisor>();
            string h = (host ?? "").Trim();
            if (h.Length == 0) h = adv != null && !string.IsNullOrEmpty(adv.host) ? adv.host.Trim() : "192.168.0.7";
            var o = JsonUtility.FromJson<Options>(TifaAdvisorNative.UnderstandOptions(h, port));
            // q45c: the server's key, as TifaAdvisor has it (its Key, else its Key File in persistentDataPath).
            string key = adv != null ? (adv.key ?? "").Trim() : "";
            string keyFile = "";
            if (key.Length == 0)
            {
                string path = adv != null ? (adv.keyFile ?? "").Trim() : "tifa-llm.key";
                if (path.Length > 0 && !Path.IsPathRooted(path)) path = Path.Combine(Application.persistentDataPath, path);
                if (path.Length > 0 && File.Exists(path)) keyFile = path;
            }
            o.key = key;
            o.key_file = keyFile;
            native = TifaAdvisorNative.Create(JsonUtility.ToJson(o));
            if (native == IntPtr.Zero) { status = "off: " + TifaAdvisorNative.LastError(); Debug.Log("Tifa understand: " + status); return; }
            status = "asking " + h + ":" + port + " (not answered yet)" + (key.Length == 0 && keyFile.Length == 0 ? "; no key: the server will refuse" : "");
            Debug.Log("Tifa understand: " + status);
            // q45c: one sentence of nobody's at once, so that the server reads the card now (about 30 s the first
            // time after it starts) and her first real sentence is quick; its meaning goes nowhere.
            warmId = TifaAdvisorNative.Ask(native, TifaAdvisorNative.UnderstandContext("hello", Phrases, needs));
            warmAt = Time.realtimeSinceStartup;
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
        ulong id = TifaAdvisorNative.Ask(native, TifaAdvisorNative.UnderstandContext(sentence, Phrases, needs));
        if (id == 0) { failed++; return 0; }
        asked++;
        askedAt[id] = Time.realtimeSinceStartup;
        sentences[id] = sentence;
        lastSentence = sentence;
        return id;
    }

    /// The meaning of an asked sentence once it has come (null before it has, or when it could not be read).
    public Meaning Take(ulong id)
    {
        Poll();
        if (id == 0 || !meanings.TryGetValue(id, out var m)) return null;
        meanings.Remove(id);
        askedAt.Remove(id);
        sentences.Remove(id);
        return m;
    }

    /// Lets go of a sentence whose meaning was not waited for any longer; its answer, if it comes, is counted late.
    public void Forget(ulong id)
    {
        if (id == 0) return;
        meanings.Remove(id);
        sentences.Remove(id);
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
                if (s.context == warmId && warmId != 0)
                {
                    warmId = 0;
                    warmed = true;
                    Debug.Log("Tifa understand: ready (the card read in " + (Time.realtimeSinceStartup - warmAt).ToString("F1") + " s)");
                    continue;
                }
                answered++;
                Meaning m = null;
                try { m = JsonUtility.FromJson<Meaning>(TifaAdvisorNative.ParseMeaning(s.answer, Phrases, needs)); } catch (Exception) { }
                if (m == null || !m.ok) { failed++; continue; }
                if (!string.IsNullOrEmpty(m.need)) needsMadeOut++;
                string said = sentences.TryGetValue(s.context, out var t) ? t : lastSentence;
                lastMeaning = (m.asks ? "asks " : "asks nothing ") + (string.IsNullOrEmpty(m.need) ? "" : "need " + m.need + " ") +
                              (string.IsNullOrEmpty(m.thing) ? "" : "thing " + m.thing + " ") + (m.negated ? "(not)" : "");
                float took = askedAt.TryGetValue(s.context, out var at) ? Time.realtimeSinceStartup - at : -1f;
                if (askedAt.ContainsKey(s.context)) meanings[s.context] = m;
                else late++;
                Debug.Log("Tifa understand: \"" + said + "\" means " + lastMeaning.Trim() + (took >= 0f ? " (" + took.ToString("F1") + " s)" : " (too late: let go)"));
            }
        if (Time.frameCount % 30 == 0)
        {
            Status st = null;
            try { st = JsonUtility.FromJson<Status>(TifaAdvisorNative.Status(native)); } catch (Exception) { }
            if (st != null)
                status = (answered > 0 || warmed ? (st.reachable ? "answering" : "not answering now") : "not answered yet") +
                         (string.IsNullOrEmpty(st.error) ? "" : ": " + st.error);
        }
    }
}
