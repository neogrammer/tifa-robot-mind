// Tifa's advisor in Unity (the world model, phase 1). Put this on the Tifa
// GameObject next to TifaClient. It asks the language model on the
// Raspberry Pi 5 (the tifa-llm service) what she could do, given what she
// knows in layers, and hands each suggestion over the moment it arrives:
// the Suggested event, on the main thread, once per suggestion. It
// suggests; she decides. Nothing here makes her do anything.
//
// The asking happens in the native library (libtifa_advisor_native.so on
// the headset, tifa_advisor_native.dll in the Editor) on a thread of its
// own, so Ask() returns at once and Update() hands over what has come:
//
//   advisor.Suggested += s => Debug.Log(s.action + " " + s.confidence + "%: " + s.reason);
//   advisor.Ask(persona, area, working, focus);   // steadiest layer first
//
// Ask again whenever the situation changes: the new one supersedes the old
// (what was still coming for the old one is dropped). Asking the same again
// changes nothing, so calling Ask every frame with what she knows is fine.
// With choices (the thinker's own options), every suggestion is one of them,
// word for word, none twice, the best first.
//
// On the headset (q30) she asks by herself, with Ask On Her Own ticked: who
// she is (her worldview in her own words), the floor she is on, her newest
// thoughts from her journal and how she says she is. One situation at a
// time: when its last suggestion has come and the Pi has rested, the next
// question is about where she is by then. The thought bubble shows each
// suggestion, the wrist panel's journal page says how the asking goes, and
// tifa-advice.txt beside her journal keeps every question and suggestion.
//
// Since Tifa on the Quest 19 (q31) her mind asks for itself: coming to a
// thing she does not understand, she asks what it is, what it is for and
// what her body can do with it, in her own words (TifaClient hands the
// question over with AskCard), and the answer goes back into her mind as a
// card: a possible truth from a source she keeps a record of, like a page
// she read. The Pi answers one thing at a time and her own questions come
// first, so while her mind asks for itself (Understanding on TifaClient)
// she is not asked about on a timer: Ask On Her Own rests.
//
// Since 19 November (q31) the model on the Pi sees: with Send Picture on,
// the picture her eyes kept of the thing rides in her question (the PNG's
// bytes only: never its file's name, which in the sim says what the thing
// is). And her eyes have a matcher on the Pi (Matcher Port; tifa-eyes, a
// CLIP-style model behind the same kind of door as the language model):
// each picture her eyes keep goes to it once (AskLook), and what it looks
// like among her names goes back into her mind as a look (TakeLooks), her
// eyes' own guess, which the same name from her advisor makes stand.
//
// Since 21 November (q32) her body looks names up on Wikipedia for her
// sleep (Look Up Wikipedia): her mind asks for a name it calls a thing by
// (AskWiki), the summary of Wikipedia's article on such things is fetched
// with UnityWebRequest from the REST API (free, no key; the title from the
// native library's console, "wiki title <name>"; a descriptive User-Agent;
// each article kept in tifa-wiki/ beside her memory so it is fetched once),
// and when no question of hers is out, the model on the Pi reads it into
// her card's form ("wiki instructions"). The answer goes back into her mind
// as a page from Wikipedia (TakeWiki): what such things are for, where
// they are found, what a push does, and a warning if they can hurt. The
// headset needs the internet for it, at home or away.
//
// The way to the Pi is found, not set: at home the Pi's own address (Host),
// away from home the house's name on the internet (Away Host), which the
// router there must forward to the Pi. Each is asked for /health, which
// needs no key, and only a tifa-llm answer counts, so the key never goes to
// some other machine that happens to have the Pi's address on another
// network. It looks again when the way it has stops answering and when the
// app comes back from a pause.
//
// The server wants its API key (~/llm-bench/tifa-llm.key on the Pi). Put it
// in a file named tifa-llm.key in Application.persistentDataPath (on the
// headset /sdcard/Android/data/<the app's package>/files/, with adb push;
// see advisor/ADVISOR.md), or type it into Key for the Editor (it is then
// saved with the scene: keep the scene out of what you share). Away from
// home the key crosses the internet as plain text: the advisor speaks HTTP.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using UnityEngine;
using UnityEngine.Networking;

public class TifaAdvisor : MonoBehaviour
{
    [Header("The language model on the Pi 5 (tifa-llm)")]
    [Tooltip("The Pi's address on the house's network: tried first, wherever she is.")]
    public string host = "192.168.0.7";
    public int port = 8080;
    [Tooltip("The house's name on the internet (No-IP), tried when Host does not answer as tifa-llm: away from home. The router there must forward Away Port to the Pi's Port. Empty: only Host is tried.")]
    public string awayHost = "";
    [Tooltip("The port the router forwards to the Pi. 0: the same number as Port.")]
    public int awayPort = 0;
    [Tooltip("The server's API key. Empty: read from Key File.")]
    public string key = "";
    [Tooltip("A file holding the key. A name alone is looked for in Application.persistentDataPath.")]
    public string keyFile = "tifa-llm.key";
    [Tooltip("Suggestions for each situation, one request each (about 20 seconds apiece on the Pi).")]
    [Range(1, 10)] public int suggestions = 3;
    [Tooltip("Ask for no reason with each suggestion: a faster answer.")]
    public bool noReason;
    [Tooltip("Seconds before trying again when the Pi cannot be reached.")]
    public float retrySeconds = 10f;
    [Tooltip("Write what the advisor does (each request, each suggestion, each failure) to the console.")]
    public bool logToConsole = true;

    [Header("Her own situation")]
    [Tooltip("Ask by herself as she goes: who she is, the floor she is on, her newest thoughts from her journal, how she says she is. Off: only Ask() from code and the test in this component's menu. It rests while her mind asks for itself (Understanding on TifaClient, Tifa on the Quest 19): the Pi answers one thing at a time, and her own questions come first.")]
    public bool askOnHerOwn = true;
    [Tooltip("Seconds the Pi rests between the last suggestion for one situation and her next question.")]
    public float restSeconds = 20f;
    [Tooltip("How many of her newest journal lines go into a question.")]
    [Range(1, 12)] public int thoughtsSent = 5;
    [Tooltip("Keep every question and suggestion in tifa-advice.txt beside her journal.")]
    public bool saveAdvice = true;

    [Header("Her picture, and her eyes' matcher (19 November)")]
    [Tooltip("The model on the Pi sees (a vision model): the picture her eyes kept of a thing goes with her question about it. Off for a model that reads words only: it answers a picture with an error.")]
    public bool sendPicture = true;
    [Tooltip("Her eyes' matcher on the Pi (tifa-eyes), on the same machine as the language model: the port it answers at. 0: no matcher.")]
    public int matcherPort = 8082;
    [Tooltip("Seconds a picture may be with the matcher before it is given up.")]
    public float matcherPatience = 30f;
    [Tooltip("q41 (25 November, item 4 of the user's list: \"Her eyes' matcher inside the headset ... her first guess by look then works anywhere, even with the Pi out of reach\"): the same matcher run in her own head (TifaMatcher: the picture half of the Pi's model, by the onnxruntime the app ships). Asked first; the Pi's only while this one is not ready. Off: the Pi's matcher only, as in q40.")]
    public bool lookInHeadset = true;

    [Header("Wikipedia in her sleep (21 November)")]
    [Tooltip("Her body looks up on Wikipedia the names her mind asks about in her sleep, and the model on the Pi reads each article into her form. Needs the headset on the internet.")]
    public bool lookUpWikipedia = true;
    [Tooltip("Seconds a fetch from Wikipedia may take before it is given up.")]
    public float wikiFetchSeconds = 20f;
    [Tooltip("Seconds the Pi may take to read an article before it is given up.")]
    public float wikiReadSeconds = 240f;
    [Tooltip("Seconds a question of hers waits for an article the Pi is reading (counted from when the article went out) before the article is put back (the user, 21 November: the article finishes first). 90 since 21 November, late evening (60 before): the night's first article, not yet in the Pi's cache, takes 55 to 70 s.")]
    public float questionWaitsForArticle = 90f;

    [Header("Read-only")]
    public bool ready;              // the library is loaded and the advisor made
    public string route = "";       // "at home" or "away": the way to the Pi that answered
    public string status = "";      // what it is doing, in words
    public long context;            // the newest situation's number
    public int given;               // suggestions handed over for it
    public string lastAction = "";
    public int lastConfidence;
    public string lastReason = "";
    public int cardsAsked;          // Quest 19: her mind's own questions sent to the Pi, and the cards that came back
    public int cardsGiven;
    public string lastCard = "";    // the newest card, as the model wrote it
    public float lastCardSeconds;   // how long the Pi took over it
    public int cardsWithPicture;    // 19 November: her questions that carried her picture
    public int looksAsked;          // pictures sent to her eyes' matcher, and the looks that came back
    public int looksInHeadset;      // q41: of those pictures, the ones looked at in her own head
    public int looksGiven;
    public string lastLook = "";    // the newest look, as the matcher wrote it
    public float lastLookSeconds;
    public int wikiAsked;           // 21 November: names her mind looked up, articles fetched (or kept from before), and read by the Pi
    public int wikiFetched;
    public int wikiRead;
    public string lastWiki = "";    // the newest article as the Pi read it into her form

    /// Each suggestion as it arrives, on the main thread.
    public event Action<Suggestion> Suggested;

    /// The suggestions for the newest situation so far, in the order they came.
    public readonly List<Suggestion> latest = new List<Suggestion>();

    [Serializable]
    public class Suggestion
    {
        public long context;     // the Ask it answers
        public int index;        // 1 for the first suggestion for it, then 2, 3
        public string action;    // what she could do, in a few words
        public int confidence;   // how good an idea the model thinks it is, 0 to 100
        public string reason;    // why, in a sentence
        public string answer;    // a card (Quest 19): the JSON object the model wrote, as text; empty for a suggestion
        public int read;         // prompt tokens the server read for it (what changed)
        public int cached;       // prompt tokens it had already
        public int tokens;       // tokens it wrote
        public float seconds;    // how long the request took
    }

    [Serializable]
    public class AdvisorStatus
    {
        public long context;
        public bool busy;        // a request in flight, or waiting to try again
        public int given;
        public int wanted;
        public bool reachable;   // the last request reached the server
        public int requests;
        public int failed;
        public string error;     // why the last one failed; empty since one that worked
    }

    [Serializable] class Taken { public Suggestion[] suggestions = new Suggestion[0]; }  // filled by JsonUtility
    [Serializable] class Situation { public string persona; public string area; public string working; public string focus; public string question; public string[] choices; public string schema; public string instructions; public string picture; }
    [Serializable] class Options { public string host; public int port; public string key; public string key_file; public int suggestions; public int reason_chars; public int retry_ms; }

    IntPtr native = IntPtr.Zero;
    float statusAt;
    string keyText = "", keyPath = "";
    string usedHost = "";
    int usedPort;
    bool givenUp;                   // the library would not load or refused its options: nothing to try again
    bool started;                   // Start has run (the app's first "not paused" can come before it)

    // The way to the Pi, looked for on a thread of its own (a name to look up and a machine that may not answer).
    class Probe { public volatile bool done; public string name, host, notes = ""; public int port; }
    Probe probe;
    float probedAt = -1000f;
    string probeSaid = "";

    // Her own situation.
    TifaClient client;
    readonly List<string> thoughts = new List<string>();  // her newest journal lines, the tick taken off
    int thoughtCount, thoughtsAsked = -1, ownAsks;
    float idleSince = -1f;
    string persona = "";
    StreamWriter adviceFile;

    // Her mind's own questions (Tifa on the Quest 19): one out at a time, and the cards that have come for the client to take.
    class Card { public string asked, answer; }
    readonly List<Card> cards = new List<Card>();
    string cardAsked = "";          // the handle of the question that is out
    long cardContext = -1;          // the situation it is, to the library
    string cardSchema = "", cardInstructions = "", cardInstructionsPicture = "";
    bool piAnswers;                 // the last word from the Pi: it answered (its /health, or a request)

    // Her eyes' matcher (19 November): a second advisor to the library, at the matcher's port. One picture at a time;
    // the looks that have come wait for the client to take them.
    [Serializable] class LookAnswer { public string name = ""; public float sure; }
    class Look { public string picture, path; public long context = -1; public float asked; }
    IntPtr matcherNative = IntPtr.Zero;
    readonly List<Look> lookQueue = new List<Look>();
    readonly HashSet<string> looked = new HashSet<string>();  // the pictures sent to the matcher this run
    Look lookOut;
    readonly List<string> looks = new List<string>();
    const string LookSchema = "{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"sure\":{\"type\":\"number\"}},\"required\":[\"name\",\"sure\"]}";
    /// Her eyes have a matcher to send pictures to (whether or not it answers now).
    public bool MatcherPresent => enabled && !givenUp && (HeadLooks || (matcherPort > 0 && matcherNative != IntPtr.Zero));
    // q41 (25 November): her eyes' matcher in her own head (TifaMatcher), asked first when it is ready.
    TifaMatcher look;
    bool HeadLooks => look != null && look.Ready;
    /// Her questions carry her picture: the model on the Pi sees.
    public bool Sees => enabled && !givenUp && sendPicture;

    // Wikipedia in her sleep (21 November): the names her mind asked for, the one fetched or read now, and the pages that
    // have come for the client to take (answer: the model's JSON as text; null: Wikipedia has no article on such things).
    [Serializable] class WikiSummary { public string type = "", title = "", extract = ""; }
    class WikiLookUp { public string name, title = "", extract; public long context = -1; public float asked, sent; public bool fetching, fetched; }
    class WikiPage { public string name, answer; }
    readonly List<WikiLookUp> wikiQueue = new List<WikiLookUp>();
    WikiLookUp wikiOut;
    readonly List<WikiPage> wikiPages = new List<WikiPage>();
    string wikiInstructions = "";
    // 21 November, evening: her question asked while the Pi reads an article for her waits for it (the user: "Article
    // finishes first"), at most questionWaitsForArticle seconds; then it goes. A newer question takes its place.
    class WaitingCard { public string asked, json, note; public bool picture; }
    WaitingCard cardWaiting;
    // Quest 23 (24 November; the user: "Slow lane, never wait"): her advisor's slow lane. With a mind that queues its
    // questions (TifaClient's Slow Lane) they wait here, the oldest first, and go to the Pi one after another: each when
    // the one before it is answered or let go by the library. None gives way to a newer one. The library's own thread and
    // connection carry each request, as since q30; this is the queue in front of it.
    readonly List<WaitingCard> cardQueue = new List<WaitingCard>();
    bool laneInUse;            // a question has come for the lane this run
    bool cardIdleSeen;         // the library said once already that the question that is out is no longer being worked on
    const int LaneMost = 8;    // more waiting than this and the oldest waiting one is let go (her mind sends no more than its lane holds)
    /// How many questions of hers the lane holds now: the one the Pi is at and the ones waiting behind it.
    public int LaneCount => cardQueue.Count + (cardAsked.Length > 0 ? 1 : 0);
    [Tooltip("Read-only (Quest 23): her questions that waited their turn in the lane, the most that waited at once, and the ones that got no card (refused, or let go).")]
    public int cardsQueued;
    public int laneLongest, cardsNoCard;
    const string WikiAgent = "TIFA/1.0 (a personal robot-mind project; reads the summary of a kind of household thing)";
    /// Her body can look a name up on Wikipedia now: the switch, the Pi to read it, and the internet.
    public bool WikiReady => Present && lookUpWikipedia && Reachable && Application.internetReachability != NetworkReachability.NotReachable;

    /// She has an advisor at all: the library is there (whether or not the Pi answers now).
    public bool Present => enabled && !givenUp;
    /// Her advisor can be asked now: the Pi answers.
    public bool Reachable => enabled && native != IntPtr.Zero && piAnswers;

    void Start()
    {
        keyText = key.Trim();
        if (keyText.Length == 0)
        {
            string path = keyFile.Trim();
            if (path.Length > 0 && !Path.IsPathRooted(path)) path = Path.Combine(Application.persistentDataPath, path);
            if (path.Length > 0 && File.Exists(path)) keyPath = path;
            else Debug.LogWarning("TifaAdvisor: no key (put tifa-llm.key in " + Application.persistentDataPath + ", or type it into Key): the server will refuse with 401");
        }
        client = GetComponent<TifaClient>();
        if (client != null) client.OnJournalLine += Thought;
        if (saveAdvice)
        {
            try { adviceFile = new StreamWriter(Path.Combine(Application.persistentDataPath, "tifa-advice.txt"), true) { AutoFlush = true }; }
            catch (Exception e) { Debug.LogWarning("TifaAdvisor: tifa-advice.txt is not kept (" + e.Message + ")"); }
        }
        // q41: her eyes' matcher in her own head, whether or not the Pi is ever found.
        if (lookInHeadset)
        {
            look = GetComponent<TifaMatcher>();
            if (look == null) look = gameObject.AddComponent<TifaMatcher>();
        }
        status = "looking for the Pi";
        started = true;
        StartProbe();
    }

    // Which way the Pi answers: its own address first (at home), then the
    // house's name (away). On a thread of its own; Update takes the answer.
    void StartProbe()
    {
        var p = new Probe();
        string h1 = (host ?? "").Trim(), h2 = (awayHost ?? "").Trim();
        int p1 = port, p2 = awayPort > 0 ? awayPort : port;
        probe = p;
        probedAt = Time.unscaledTime;
        var t = new Thread(() =>
        {
            string why;
            if (h1.Length > 0)
            {
                if (Answers(h1, p1, 1500, out why)) { p.name = "home"; p.host = h1; p.port = p1; }
                else p.notes = "at home " + h1 + ":" + p1 + " " + why;
            }
            if (p.host == null && h2.Length > 0 && !(h2 == h1 && p2 == p1))
            {
                if (Answers(h2, p2, 5000, out why)) { p.name = "away"; p.host = h2; p.port = p2; }
                else p.notes += (p.notes.Length > 0 ? "; " : "") + "away " + h2 + ":" + p2 + " " + why;
            }
            p.done = true;  // written last: the main thread reads the rest only after it
        });
        t.IsBackground = true;
        t.Name = "TifaAdvisor probe";
        t.Start();
    }

    // Does tifa-llm answer there? GET /health needs no key, so nothing secret
    // is sent to a machine before it has shown itself to be the Pi's server
    // (ready, or still loading its model).
    static bool Answers(string h, int p, int ms, out string why)
    {
        why = "";
        TcpClient c = null;
        try
        {
            c = new TcpClient(AddressFamily.InterNetwork);
            var ar = c.BeginConnect(h, p, null, null);
            if (!ar.AsyncWaitHandle.WaitOne(ms)) { why = "does not answer"; return false; }
            c.EndConnect(ar);
            c.SendTimeout = ms;
            c.ReceiveTimeout = ms;
            var s = c.GetStream();
            byte[] ask = Encoding.ASCII.GetBytes("GET /health HTTP/1.1\r\nHost: " + h + ":" + p + "\r\nConnection: close\r\n\r\n");
            s.Write(ask, 0, ask.Length);
            var buf = new byte[2048];
            int n = 0;
            try
            {
                while (n < buf.Length)
                {
                    int k = s.Read(buf, n, buf.Length - n);
                    if (k <= 0) break;
                    n += k;
                }
            }
            catch (IOException) { /* it stopped sending: what has come is judged */ }
            string text = Encoding.ASCII.GetString(buf, 0, n);
            if (text.StartsWith("HTTP/1.") && ((text.Contains("\"status\"") && text.Contains("ok")) || text.Contains("Loading model"))) return true;
            int eol = text.IndexOf('\r');
            why = n == 0 ? "connects, but says nothing" : "answers, but not as tifa-llm (" + (eol > 0 ? text.Substring(0, Math.Min(eol, 60)) : "no HTTP") + ")";
            return false;
        }
        catch (Exception e)
        {
            var inner = e.InnerException ?? e;
            why = "cannot be reached (" + inner.GetType().Name + ")";
            return false;
        }
        finally
        {
            try { if (c != null) c.Close(); } catch (Exception) { }
        }
    }

    // The probe's answer, on the main thread: make the advisor for the way
    // that answered, or make it again when the way has changed.
    void Probed(Probe p)
    {
        if (p.host == null)
        {
            piAnswers = false;  // no way to the Pi at all: her mind is told her advisor cannot be asked now
            string none = "tifa-llm does not answer: " + (p.notes.Length > 0 ? p.notes : "no address to try");
            if (native == IntPtr.Zero) status = none;
            if (none != probeSaid)
            {
                probeSaid = none;
                Debug.LogWarning("TifaAdvisor: " + none + " (looking again every " + Mathf.Max(2f, retrySeconds).ToString("F0", CultureInfo.InvariantCulture) + " s)");
            }
            return;
        }
        if (native != IntPtr.Zero && p.host == usedHost && p.port == usedPort) return;  // the way she has is the way that answers
        if (native != IntPtr.Zero)
        {
            TifaAdvisorNative.Destroy(native);  // the request in flight goes with it; she asks again below
            native = IntPtr.Zero;
            DropMatcher();
            ready = false;
        }
        if (!Make(p.host, p.port)) return;
        route = p.name == "home" ? "at home" : "away";
        string found = "tifa-llm answers " + (p.name == "home" ? "at home" : "away from home") + " (" + p.host + ":" + p.port + ")" + (p.notes.Length > 0 ? "; " + p.notes : "");
        probeSaid = found;
        Debug.Log("TifaAdvisor: " + TifaAdvisorNative.Version() + ", " + found);
        Note(found);
    }

    bool Make(string h, int p)
    {
        var o = new Options
        {
            host = h,
            port = p,
            key = keyText,
            key_file = keyPath,
            suggestions = suggestions,
            reason_chars = noReason ? 0 : 160,
            retry_ms = Mathf.Max(100, Mathf.RoundToInt(retrySeconds * 1000f)),
        };
        try
        {
            native = TifaAdvisorNative.Create(JsonUtility.ToJson(o));
        }
        catch (Exception e)  // the library is not in the build (DllNotFoundException) or not for this platform
        {
            givenUp = true;
            status = "not loaded: " + e.GetType().Name;
            Debug.LogWarning("TifaAdvisor: the library would not load (" + e.GetType().Name + ": " + e.Message + "): no suggestions");
            return false;
        }
        if (native == IntPtr.Zero)
        {
            givenUp = true;
            status = "not made: " + TifaAdvisorNative.LastError();
            Debug.LogWarning("TifaAdvisor: " + status);
            return false;
        }
        usedHost = h;
        usedPort = p;
        ready = true;
        // Her eyes' matcher: on the same machine, at its own port, with the same key. None there: she is as she was.
        DropMatcher();
        if (matcherPort > 0)
        {
            o.port = matcherPort;
            o.suggestions = 1;
            try { matcherNative = TifaAdvisorNative.Create(JsonUtility.ToJson(o)); }
            catch (Exception) { matcherNative = IntPtr.Zero; }
            if (matcherNative == IntPtr.Zero) Debug.LogWarning("TifaAdvisor: no way to her eyes' matcher (" + h + ":" + matcherPort + "): " + TifaAdvisorNative.LastError());
        }
        piAnswers = true;  // it has just answered; from the first request on, the requests say (Update)
        status = "ready, not asked yet";
        // A new advisor counts its situations from 1 again.
        context = 0;
        given = 0;
        latest.Clear();
        thoughtsAsked = -1;
        ownAsks = 0;
        idleSince = -1f;
        cardAsked = "";  // what was out went with the old advisor: her mind asks again when it has waited long enough
        cardContext = -1;
        cardWaiting = null;
        return true;
    }

    /// A new situation, its layers steadiest first (any may be empty or
    /// null): who she is, this area as she remembers it, what is around her
    /// now, the thing in focus. Suggestions for it follow through Suggested,
    /// one at a time. Returns its number (each Suggestion carries it), 0 when
    /// there is no advisor (none made yet: the Pi has not answered).
    public long Ask(string persona, string area, string working, string focus, string question = null, string[] choices = null)
    {
        if (native == IntPtr.Zero) return 0;
        var s = new Situation
        {
            persona = persona ?? "",
            area = area ?? "",
            working = working ?? "",
            focus = focus ?? "",
            question = question ?? "",
            choices = choices ?? new string[0],
        };
        ulong id = TifaAdvisorNative.Ask(native, JsonUtility.ToJson(s));
        if (id == 0)
        {
            Debug.LogWarning("TifaAdvisor: " + TifaAdvisorNative.LastError());
            return 0;
        }
        if ((long)id != context)
        {
            context = (long)id;
            given = 0;
            latest.Clear();
        }
        return context;
    }

    /// Her mind's own question about a thing (Tifa on the Quest 19), in her
    /// own words: where she is, what she is doing and what her body can do,
    /// what she knows of the thing, and the question. `asked` is the
    /// question's handle (the intent's ask.id): the card that answers it
    /// carries it back (TakeCards). Answered once, in the form her mind
    /// gives (the console's "card schema"), with her mind's own first layer
    /// ("card instructions"). A new question supersedes one still out.
    /// False when it could not be sent (no advisor yet, or no form).
    /// `picturePath` (19 November): the file of the picture her eyes kept of the thing, or null. With Send Picture on its
    /// bytes go with the question, and the instructions say so.
    /// `lane` (Quest 23): her advisor's slow lane. The question does not take the place of one still out: it waits its
    /// turn behind the ones before it, and the Pi answers them one after another.
    public bool AskCard(string asked, string area, string working, string focus, string question, string picturePath = null, bool lane = false)
    {
        if (native == IntPtr.Zero || client == null || string.IsNullOrEmpty(asked)) return false;
        if (cardSchema.Length == 0)
        {
            string schema = client.Console("card schema") ?? "", say = client.Console("card instructions") ?? "";
            string sayPicture = client.Console("card instructions picture") ?? "";
            cardInstructionsPicture = sayPicture.Length >= 40 && sayPicture.StartsWith("You are") ? sayPicture : "";  // (a mind from before 19 November has no such words)
            if (!schema.StartsWith("{") || say.Length < 40)  // a mind from before the Quest 19 knows no such words
            {
                Debug.LogWarning("TifaAdvisor: this mind gives no form for a card (" + (schema.Length > 60 ? schema.Substring(0, 60) : schema) + "): her question is not sent");
                return false;
            }
            cardSchema = schema;
            cardInstructions = say;
        }
        if (persona.Length == 0) persona = Persona();
        string picture = sendPicture ? PictureBase64(picturePath) : "";
        var s = new Situation
        {
            persona = persona,
            area = area ?? "",
            working = working ?? "",
            focus = focus ?? "",
            question = question ?? "",
            choices = new string[0],
            schema = cardSchema,
            instructions = picture.Length > 0 && cardInstructionsPicture.Length > 0 ? cardInstructionsPicture : cardInstructions,
            picture = picture,
        };
        string note = "she asks (" + asked + (picture.Length > 0 ? ", her picture with it" : "") + "): " + (focus ?? "") + " | " + (question ?? "");
        if (lane)
        {
            // Quest 23: to the lane's end. It goes from Update, after what the library has answered is taken (a request
            // made here could let an answer go that has come and is not yet taken).
            laneInUse = true;
            if (cardQueue.Count >= LaneMost)
            {
                Note("her advisor's lane is full: her question (" + cardQueue[0].asked + ") is let go");
                cardQueue.RemoveAt(0);
                cardsNoCard++;
            }
            cardQueue.Add(new WaitingCard { asked = asked, json = JsonUtility.ToJson(s), note = note, picture = picture.Length > 0 });
            if (LaneCount > 1) { cardsQueued++; Note(note + " (it waits its turn: " + (LaneCount - 1) + " before it)"); }
            laneLongest = Mathf.Max(laneLongest, LaneCount);
            idleSince = -1f;
            return true;
        }
        if (wikiOut != null && wikiOut.context >= 0)
        {
            // The Pi is reading an article for her: her question waits for it (SendWaitingCard).
            if (cardWaiting != null) Note("her question (" + cardWaiting.asked + ") gives way to a newer one");
            cardWaiting = new WaitingCard { asked = asked, json = JsonUtility.ToJson(s), note = note, picture = picture.Length > 0 };
            cardAsked = asked;  // out, as far as her mind and the articles go
            cardContext = -1;
            idleSince = -1f;
            Note(note + " (it waits for the article on " + wikiOut.name + ", being read)");
            return true;
        }
        cardWaiting = null;
        return SendCard(asked, JsonUtility.ToJson(s), picture.Length > 0, note);
    }

    // Her question to the Pi: now, or when the article it waited for is done.
    bool SendCard(string asked, string json, bool picture, string note)
    {
        if (picture) cardsWithPicture++;
        ulong id = TifaAdvisorNative.Ask(native, json);
        if (id == 0)
        {
            Debug.LogWarning("TifaAdvisor: " + TifaAdvisorNative.LastError());
            return false;
        }
        if (wikiOut != null && wikiOut.context >= 0)
        {
            // An article still out after her question waited its time: it goes back to wait.
            wikiOut.context = -1;
            wikiQueue.Insert(0, wikiOut);
            wikiOut = null;
        }
        context = (long)id;
        given = 0;
        latest.Clear();
        cardAsked = asked;
        cardContext = (long)id;
        cardIdleSeen = false;
        cardsAsked++;
        idleSince = -1f;
        Note(note);
        return true;
    }

    // Quest 23: the lane's next question, once the Pi is free of the one before it (and of an article it is reading for
    // her, or the article has had its time: as a single question waits, since 21 November).
    void SendNextCard(float now)
    {
        if (cardQueue.Count == 0 || cardAsked.Length > 0) return;
        if (wikiOut != null && wikiOut.context >= 0 && now - wikiOut.sent < questionWaitsForArticle) return;
        var w = cardQueue[0];
        cardQueue.RemoveAt(0);
        if (!SendCard(w.asked, w.json, w.picture, cardQueue.Count > 0 ? w.note + " (" + cardQueue.Count + " more waiting)" : w.note))
        {
            cardsNoCard++;  // not sent: her mind takes it for unanswered when it has waited long enough
            cardAsked = "";
            cardContext = -1;
        }
    }

    // A question that waited: sent once no article is being read, or once it has waited questionWaitsForArticle seconds.
    void SendWaitingCard(float now)
    {
        if (cardWaiting == null) return;
        if (wikiOut != null && wikiOut.context >= 0 && now - wikiOut.sent < questionWaitsForArticle) return;
        var w = cardWaiting;
        cardWaiting = null;
        if (!SendCard(w.asked, w.json, w.picture, "her question (" + w.asked + ") goes now: " + w.note))
        {
            cardAsked = "";  // not sent: her mind asks again when it has waited long enough
            cardContext = -1;
        }
    }

    // A picture's bytes as base64 text ("" when there is no such file, or it is too big to be one of hers).
    static string PictureBase64(string path)
    {
        if (string.IsNullOrEmpty(path)) return "";
        try
        {
            var info = new FileInfo(path);
            if (!info.Exists || info.Length == 0 || info.Length > 600000) return "";
            return Convert.ToBase64String(File.ReadAllBytes(path));
        }
        catch (Exception) { return ""; }
    }

    /// A picture her eyes have just kept (19 November): to her eyes' matcher, once, in its turn. `picture` is its handle
    /// (the look that comes back names it by that), `path` its file.
    public void AskLook(string picture, string path)
    {
        if (!MatcherPresent || string.IsNullOrEmpty(picture) || string.IsNullOrEmpty(path)) return;
        if (!looked.Add(picture)) return;  // once a run for each picture: a new one her eyes kept, or an old one that goes with a question
        // q41: in her own head when the matcher there is ready; else to the Pi's, as before.
        if (HeadLooks && look.Ask(picture, path))
        {
            looksAsked++;
            looksInHeadset++;
            return;
        }
        if (matcherPort > 0 && matcherNative != IntPtr.Zero) lookQueue.Add(new Look { picture = picture, path = path });
    }

    // q41: the looks her own head has made since the last frame, into the same list as the Pi's.
    void TendLook()
    {
        if (look == null) return;
        foreach (var m in look.Take())
        {
            looks.Add("{\"picture\":" + Quote(m.picture) + ",\"kind\":" + Quote(m.name ?? "") + ",\"sure\":" +
                      Mathf.Clamp01(m.sure).ToString("F3", CultureInfo.InvariantCulture) + "}");
            looksGiven++;
            lastLook = m.json;
            lastLookSeconds = m.ms / 1000f;
            Note("her eyes' matcher, in her own head, on " + m.picture + ": " + m.json);
        }
    }

    /// The looks that have come since the last call, each as {"picture": handle, "kind": name, "sure": share}, joined by
    /// commas for an observation's "looks" list. Empty when none has come.
    public string TakeLooks()
    {
        if (looks.Count == 0) return "";
        string all = string.Join(",", looks.ToArray());
        looks.Clear();
        return all;
    }

    void DropMatcher()
    {
        if (matcherNative != IntPtr.Zero)
        {
            TifaAdvisorNative.Destroy(matcherNative);
            matcherNative = IntPtr.Zero;
        }
        lookOut = null;
    }

    // Her eyes' matcher: the next picture out when it is free, the look that came back, a picture it has had too long.
    void TendMatcher(float now)
    {
        if (matcherNative == IntPtr.Zero) return;
        var taken = JsonUtility.FromJson<Taken>(TifaAdvisorNative.Take(matcherNative));
        if (taken != null && taken.suggestions != null && lookOut != null)
            foreach (var s in taken.suggestions)
            {
                if (lookOut == null || s.context != lookOut.context || string.IsNullOrEmpty(s.answer)) continue;
                LookAnswer a = null;
                try { a = JsonUtility.FromJson<LookAnswer>(s.answer); } catch (Exception) { }
                if (a != null)
                {
                    looks.Add("{\"picture\":" + Quote(lookOut.picture) + ",\"kind\":" + Quote(a.name ?? "") + ",\"sure\":" +
                              Mathf.Clamp01(a.sure).ToString("F3", CultureInfo.InvariantCulture) + "}");
                    looksGiven++;
                    lastLook = s.answer;
                    lastLookSeconds = s.seconds;
                    Note("her eyes' matcher on " + lookOut.picture + ": " + s.answer + " [" + s.seconds.ToString("F1", CultureInfo.InvariantCulture) + " s]");
                }
                lookOut = null;
            }
        if (lookOut != null && now - lookOut.asked > Mathf.Max(5f, matcherPatience))
        {
            Note("her eyes' matcher has not answered about " + lookOut.picture + ": given up");
            TifaAdvisorNative.Stop(matcherNative);
            lookOut = null;
        }
        if (logToConsole)
        {
            string log = TifaAdvisorNative.TakeLog(matcherNative);
            if (log.Length > 0)
                foreach (var line in log.Split('\n'))
                    if (line.Length > 0) Debug.Log("matcher: " + line);
        }
        if (lookOut != null || lookQueue.Count == 0) return;
        var next = lookQueue[0];
        lookQueue.RemoveAt(0);
        string picture = PictureBase64(next.path);
        if (picture.Length == 0) return;
        var q = new Situation
        {
            persona = "", area = "", working = "", focus = "",
            question = "Which of her names does this picture look most like?",
            choices = new string[0],
            schema = LookSchema,
            instructions = "Her eyes' matcher.",
            picture = picture,
        };
        ulong id = TifaAdvisorNative.Ask(matcherNative, JsonUtility.ToJson(q));
        if (id == 0)
        {
            Debug.LogWarning("TifaAdvisor: her eyes' matcher: " + TifaAdvisorNative.LastError());
            return;
        }
        next.context = (long)id;
        next.asked = now;
        lookOut = next;
        looksAsked++;
    }

    /// 21 November: her mind asks her body to look a name up on Wikipedia (Intent::wiki, in her sleep). Each name once
    /// while it waits; the answer comes back through TakeWiki.
    public void AskWiki(string name)
    {
        if (string.IsNullOrEmpty(name) || !lookUpWikipedia || native == IntPtr.Zero) return;
        if (wikiOut != null && wikiOut.name == name) return;
        foreach (var w in wikiQueue) if (w.name == name) return;
        wikiQueue.Add(new WikiLookUp { name = name, asked = Time.unscaledTime });
        wikiAsked++;
    }

    /// The articles read since the last call, each as {"wiki": the name, "answer": the model's JSON as text, or null for
    /// no article}, joined by commas for an observation's "advice" list. Empty when none has come.
    public string TakeWiki()
    {
        if (wikiPages.Count == 0) return "";
        var sb = new StringBuilder();
        foreach (var w in wikiPages)
        {
            if (sb.Length > 0) sb.Append(",");
            sb.Append("{\"wiki\":").Append(Quote(w.name)).Append(",\"answer\":").Append(w.answer == null ? "null" : Quote(w.answer)).Append("}");
        }
        wikiPages.Clear();
        return sb.ToString();
    }

    // The next look-up: fetched (or kept from before), then, when no question of hers is out, sent to the Pi to read into
    // her form. A fetch that fails, or a reading that takes too long, is let be: her mind tries the name another night.
    void TendWiki(float now)
    {
        if (wikiOut == null && wikiQueue.Count > 0)
        {
            wikiOut = wikiQueue[0];
            wikiQueue.RemoveAt(0);
            if (!wikiOut.fetched)
            {
                string kept = WikiFile(wikiOut.name);
                WikiSummary k = null;
                try { if (File.Exists(kept)) k = JsonUtility.FromJson<WikiSummary>(File.ReadAllText(kept)); }
                catch (Exception) { k = null; }
                if (k != null)
                {
                    wikiOut.title = k.title ?? "";
                    wikiOut.extract = k.extract ?? "";
                    wikiOut.fetched = true;
                    wikiFetched++;
                }
                else
                {
                    wikiOut.fetching = true;
                    StartCoroutine(FetchWiki(wikiOut));
                }
            }
        }
        if (wikiOut == null || wikiOut.fetching) return;
        if (wikiOut.extract == null)  // the fetch failed
        {
            wikiOut = null;
            return;
        }
        if (wikiOut.context >= 0)
        {
            if (now - wikiOut.sent > wikiReadSeconds)
            {
                Note("the Pi did not read Wikipedia's article on " + wikiOut.name + " in " + wikiReadSeconds.ToString("F0", CultureInfo.InvariantCulture) + " s: let be");
                wikiOut = null;
            }
            return;
        }
        if (wikiOut.extract.Length == 0)
        {
            wikiPages.Add(new WikiPage { name = wikiOut.name, answer = null });
            Note("Wikipedia has no article for her on " + wikiOut.name);
            wikiOut = null;
            return;
        }
        if (cardAsked.Length > 0 || cardQueue.Count > 0) return;  // a question of hers is out (or waits in her lane): the article waits its turn
        if (client == null) return;
        if (cardSchema.Length == 0) cardSchema = client.Console("card schema") ?? "";
        if (wikiInstructions.Length == 0) wikiInstructions = client.Console("wiki instructions") ?? "";
        if (!cardSchema.StartsWith("{") || !wikiInstructions.StartsWith("You read Wikipedia"))
        {
            Debug.LogWarning("TifaAdvisor: this mind gives no form for reading Wikipedia: the look-up of " + wikiOut.name + " is not read");
            wikiOut = null;
            return;
        }
        if (persona.Length == 0) persona = Persona();
        var sit = new Situation
        {
            persona = persona,
            area = "She is asleep on her dock, going over the names she knows.",
            working = "",
            focus = "The name she calls such things by: " + wikiOut.name + ". Wikipedia's article \"" + wikiOut.title + "\" says: " + wikiOut.extract,
            question = "What does the article tell of things called " + wikiOut.name + "?",
            choices = new string[0],
            schema = cardSchema,
            instructions = wikiInstructions,
            picture = "",
        };
        ulong id = TifaAdvisorNative.Ask(native, JsonUtility.ToJson(sit));
        if (id == 0)
        {
            Debug.LogWarning("TifaAdvisor: " + TifaAdvisorNative.LastError());
            wikiOut = null;
            return;
        }
        wikiOut.context = (long)id;
        wikiOut.sent = now;
        Note("Wikipedia's \"" + wikiOut.title + "\" to the Pi, for her (" + wikiOut.name + ", " + wikiOut.extract.Length + " characters)");
    }

    System.Collections.IEnumerator FetchWiki(WikiLookUp w)
    {
        string title = client != null ? client.Console("wiki title " + w.name) ?? "" : "";
        if (title.Length == 0) title = w.name;
        string url = "https://en.wikipedia.org/api/rest_v1/page/summary/" + Uri.EscapeDataString(title.Replace(' ', '_')) + "?redirect=true";
        using (var req = UnityWebRequest.Get(url))
        {
            req.SetRequestHeader("User-Agent", WikiAgent);
            req.SetRequestHeader("Accept", "application/json");
            req.timeout = Mathf.Max(5, Mathf.RoundToInt(wikiFetchSeconds));
            yield return req.SendWebRequest();
            if (req.result == UnityWebRequest.Result.Success)
            {
                WikiSummary j = null;
                try { j = JsonUtility.FromJson<WikiSummary>(req.downloadHandler.text); }
                catch (Exception) { j = null; }
                bool article = j != null && j.type == "standard" && !string.IsNullOrEmpty(j.extract);
                w.title = article ? j.title : title;
                w.extract = article ? j.extract : "";
                wikiFetched++;
                try
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(WikiFile(w.name)));
                    File.WriteAllText(WikiFile(w.name), JsonUtility.ToJson(new WikiSummary { type = article ? "standard" : "none", title = w.title, extract = w.extract }));
                }
                catch (Exception e) { Debug.LogWarning("TifaAdvisor: could not keep the article on " + w.name + ": " + e.Message); }
                Note("Wikipedia on " + w.name + ": " + (article ? "\"" + w.title + "\", " + w.extract.Length + " characters" : "no article (" + (j == null ? "unreadable" : j.type) + ")"));
            }
            else if (req.responseCode == 404)
            {
                w.title = title;
                w.extract = "";
                wikiFetched++;
                Note("Wikipedia on " + w.name + ": no article (" + title + ")");
            }
            else
            {
                w.extract = null;  // not fetched: her mind tries the name another night
                Note("Wikipedia on " + w.name + ": not fetched (" + req.responseCode + " " + req.error + ")");
            }
        }
        w.fetching = false;
        w.fetched = w.extract != null;
    }

    static string WikiFile(string name)
    {
        var sb = new StringBuilder();
        foreach (char ch in name ?? "") sb.Append(char.IsLetterOrDigit(ch) ? char.ToLowerInvariant(ch) : '-');
        return Path.Combine(Path.Combine(Application.persistentDataPath, "tifa-wiki"), sb.ToString() + ".json");
    }

    /// The cards that have come since the last call, each as {"asked":
    /// handle, "answer": the model's JSON as text}, joined by commas for an
    /// observation's "advice" list. Empty when none has come.
    public string TakeCards()
    {
        if (cards.Count == 0) return "";
        var sb = new StringBuilder();
        foreach (var c in cards)
        {
            if (sb.Length > 0) sb.Append(",");
            sb.Append("{\"asked\":").Append(Quote(c.asked)).Append(",\"answer\":").Append(Quote(c.answer)).Append("}");
        }
        cards.Clear();
        return sb.ToString();
    }

    // A string as JSON: the quotes, the backslashes and the control characters escaped.
    static string Quote(string s)
    {
        var sb = new StringBuilder("\"");
        foreach (char ch in s ?? "")
        {
            if (ch == '"') sb.Append("\\\"");
            else if (ch == '\\') sb.Append("\\\\");
            else if (ch == '\n') sb.Append("\\n");
            else if (ch == '\r') sb.Append("\\r");
            else if (ch == '\t') sb.Append("\\t");
            else if (ch < ' ') sb.Append("\\u").Append(((int)ch).ToString("x4", CultureInfo.InvariantCulture));
            else sb.Append(ch);
        }
        return sb.Append('"').ToString();
    }

    /// No more suggestions until the next Ask (the request in flight is dropped).
    public void Stop()
    {
        if (native != IntPtr.Zero) TifaAdvisorNative.Stop(native);
    }

    /// How it is going (null when there is no advisor).
    public AdvisorStatus Status()
    {
        return native == IntPtr.Zero ? null : JsonUtility.FromJson<AdvisorStatus>(TifaAdvisorNative.Status(native));
    }

    /// How it is going in a line or two, for the wrist panel: the way to the
    /// Pi, what it is doing, the last suggestion.
    public string Summary()
    {
        string s = status;
        if (!string.IsNullOrEmpty(lastAction)) s += "\nlast: " + lastAction + " (" + lastConfidence + "%)";
        if (cardsAsked > 0)
            s += "\nher questions: " + cardsAsked + " asked" + (cardsWithPicture > 0 ? " (" + cardsWithPicture + " with her picture)" : "") + ", " + cardsGiven + " answered" +
                 (cardsGiven > 0 ? " (the last in " + lastCardSeconds.ToString("F0", CultureInfo.InvariantCulture) + " s)" : "");
        if (laneInUse) s += "\nher lane: " + LaneCount + " out now (" + cardQueue.Count + " waiting), " + cardsQueued + " waited their turn, " + laneLongest + " at most" + (cardsNoCard > 0 ? ", " + cardsNoCard + " got no card" : "");
        if (looksAsked > 0) s += "\nher eyes' matcher: " + looksAsked + " pictures, " + looksGiven + " looks" + (looksInHeadset > 0 ? " (" + looksInHeadset + " in her own head)" : "");
        else if (look != null) s += "\nher eyes' matcher in her own head: " + look.status;
        return s;
    }

    void Update()
    {
        float now = Time.unscaledTime;
        if (probe != null && probe.done)
        {
            var p = probe;
            probe = null;
            Probed(p);
        }
        TendLook();  // q41: her own head's looks, with or without the Pi
        if (native == IntPtr.Zero)
        {
            // No way to the Pi yet: look again now and then.
            if (!givenUp && probe == null && now - probedAt >= Mathf.Max(2f, retrySeconds)) StartProbe();
            return;
        }
        TendMatcher(now);
        TendWiki(now);
        var taken = JsonUtility.FromJson<Taken>(TifaAdvisorNative.Take(native));
        if (taken != null && taken.suggestions != null)
        {
            foreach (var s in taken.suggestions)
            {
                if (!string.IsNullOrEmpty(s.answer))
                {
                    // A card: her mind's own question answered. It goes back into her mind (TifaClient takes it), not to the Suggested listeners.
                    if (s.context == cardContext && cardAsked.Length > 0)
                    {
                        cards.Add(new Card { asked = cardAsked, answer = s.answer });
                        cardsGiven++;
                        lastCard = s.answer;
                        lastCardSeconds = s.seconds;
                        given = 1;
                        Note("her advisor answers (" + cardAsked + "): " + s.answer + " [" + s.seconds.ToString("F1", CultureInfo.InvariantCulture) + " s, read " + s.read + " tokens and " + s.cached + " from the cache, wrote " + s.tokens + "]");
                        cardAsked = "";
                        cardContext = -1;
                    }
                    else if (wikiOut != null && wikiOut.context >= 0 && s.context == wikiOut.context)
                    {
                        // 21 November: an article, read into her form.
                        wikiPages.Add(new WikiPage { name = wikiOut.name, answer = s.answer });
                        wikiRead++;
                        lastWiki = s.answer;
                        Note("Wikipedia read for her (" + wikiOut.name + ", \"" + wikiOut.title + "\"): " + s.answer + " [" + s.seconds.ToString("F1", CultureInfo.InvariantCulture) + " s]");
                        wikiOut = null;
                    }
                    continue;
                }
                if (s.context == context)
                {
                    latest.Add(s);
                    given = s.index;
                }
                lastAction = s.action;
                lastConfidence = s.confidence;
                lastReason = s.reason;
                Note(s.context + "." + s.index + ": " + s.action + " (" + s.confidence + "%) " + s.reason + " [" + s.seconds.ToString("F1", CultureInfo.InvariantCulture) + " s]");
                try { Suggested?.Invoke(s); }
                catch (Exception e) { Debug.LogException(e); }  // one listener's fault stops no others' suggestions
            }
        }
        SendWaitingCard(now);  // 21 November, evening: a question that waited for an article, once it is read (or has waited its time)
        SendNextCard(now);     // Quest 23: her lane's next question, once the Pi is free of the one before it
        if (logToConsole)
        {
            string log = TifaAdvisorNative.TakeLog(native);
            if (log.Length > 0)
                foreach (var line in log.Split('\n'))
                    if (line.Length > 0) Debug.Log(line);
        }
        if (now - statusAt > 0.5f)
        {
            statusAt = now;
            var st = Status();
            if (st != null && st.requests > 0) piAnswers = st.reachable;
            // Quest 23: the library is no longer at the question that is out, and no card has come for it (a refusal, or an
            // answer that was no card): the lane moves on. Seen at two looks half a second apart, so that a card which came
            // between this frame's taking and this look is taken first.
            if (laneInUse && cardAsked.Length > 0 && cardContext >= 0 && st != null && st.context == cardContext && !st.busy)
            {
                if (cardIdleSeen)
                {
                    Note("her question (" + cardAsked + ") got no card" + (string.IsNullOrEmpty(st.error) ? "" : " (" + st.error + ")") + ": the lane moves on");
                    cardsNoCard++;
                    cardAsked = "";
                    cardContext = -1;
                    cardIdleSeen = false;
                }
                else cardIdleSeen = true;
            }
            else cardIdleSeen = false;
            status = (route.Length > 0 ? route + ", " : "") + Describe(st);
            // The way she has stopped answering: she may have gone out, or come home. Look again.
            if (st != null && st.requests > 0 && !st.reachable && probe == null && now - probedAt >= Mathf.Max(2f, retrySeconds)) StartProbe();
            AskHerOwn(st, now);
        }
    }

    // Her own question: one situation at a time. While the Pi works on one
    // she does not ask; when its last suggestion has come and the Pi has
    // rested, she asks about where she is by then, if she has thought
    // anything new since. Asleep on her dock she does not ask.
    void AskHerOwn(AdvisorStatus st, float now)
    {
        if (!askOnHerOwn || client == null) return;
        if (client.understanding) return;  // Quest 19: her mind asks for itself, and its questions come first
        if (st != null && st.busy) { idleSince = -1f; return; }
        if (idleSince < 0f) idleSince = now;
        if (!client.enabled || client.hibernating || client.ticks <= 0 || thoughts.Count == 0 || thoughtCount == thoughtsAsked) return;
        if (ownAsks > 0 && now - idleSince < restSeconds) return;
        if (persona.Length == 0) persona = Persona();
        var sb = new StringBuilder("Her newest thoughts, from her journal, the oldest first:");
        for (int i = Mathf.Max(0, thoughts.Count - Mathf.Max(1, thoughtsSent)); i < thoughts.Count; i++) sb.Append("\n- ").Append(thoughts[i]);
        string says = (client.readout ?? "").Trim();
        thoughtsAsked = thoughtCount;  // whether or not it is taken: the same thoughts are not asked about twice
        long id = Ask(persona, "She is on " + FloorWords(client.Floor) + ".", sb.ToString(), says.Length > 0 ? "Asked how she is, she says: " + says : "");
        if (id == 0) return;
        ownAsks++;
        idleSince = -1f;
        Note("asked " + id + ": " + (says.Length > 0 ? says : thoughts[thoughts.Count - 1]));
    }

    // Who she is: the steadiest layer, the same words every time so the
    // server keeps what it has read of them. Her worldview is her own
    // answer to "what do you believe" (the first line of the console's page).
    string Persona()
    {
        string s = "Tifa is a robot with a mind of her own, in a building of five stories with a basement and a roof, where people walk about. " +
                   "What she wants most is to be of use to people, never against their will. She explores to find someone to help and to learn what things do, " +
                   "by looking at them, touching them and pushing them, and she keeps away from what has hurt her. " +
                   "When her battery runs low she goes to her dock to sleep and charge.";
        string w = client.Console("worldview");
        if (!string.IsNullOrEmpty(w) && w.StartsWith("Tifa: "))
        {
            int end = w.IndexOf('\n');
            string own = (end > 0 ? w.Substring(6, end - 6) : w.Substring(6)).Trim();
            if (own.Length > 0) s += " In her own words: " + own;
        }
        return s;
    }

    static string FloorWords(int floor)
    {
        return floor < 0 ? "the basement" : floor == 0 ? "the ground floor, where the lobby is" : "floor " + floor + " above the lobby";
    }

    // A journal line as it comes: the tick taken off the front, the coin
    // flips and a line said twice left out, a long one cut.
    void Thought(string line)
    {
        string t = line ?? "";
        if (t.StartsWith("t="))
        {
            int j = 2;
            while (j < t.Length && t[j] == ' ') j++;
            while (j < t.Length && char.IsDigit(t[j])) j++;
            t = t.Substring(j);
        }
        t = t.Trim();
        if (t.Length == 0 || t == "toss-up: flipped a coin") return;
        if (thoughts.Count > 0 && thoughts[thoughts.Count - 1] == t) return;
        if (t.Length > 200) t = t.Substring(0, 200) + " ...";
        thoughts.Add(t);
        while (thoughts.Count > 12) thoughts.RemoveAt(0);
        thoughtCount++;
    }

    // A line for tifa-advice.txt, with the clock and her tick.
    void Note(string what)
    {
        if (adviceFile == null) return;
        try { adviceFile.WriteLine(DateTime.Now.ToString("HH:mm:ss", CultureInfo.InvariantCulture) + " tick " + (client != null ? client.ticks : 0) + "  " + what); }
        catch (Exception) { adviceFile = null; }  // the disk is full or gone: she goes on without the file
    }

    static string Describe(AdvisorStatus st)
    {
        if (st == null) return "";
        if (st.context == 0) return "ready, not asked yet";
        string s = (st.busy ? "asking: " : "done: ") + st.given + " of " + st.wanted;
        if (st.requests > 0 && !st.reachable) s += ", the Pi cannot be reached";
        if (!string.IsNullOrEmpty(st.error)) s += " (" + st.error + ")";
        return s;
    }

    // Back from a pause (the headset put on again, perhaps somewhere else):
    // look for the Pi again.
    void OnApplicationPause(bool paused)
    {
        if (!paused && started && !givenUp && probe == null && Time.unscaledTime - probedAt > 2f) StartProbe();
    }

    /// A situation to try it with, from the component's menu in the
    /// Inspector: the suggestions come to the console.
    [ContextMenu("Ask a test situation")]
    void AskTest()
    {
        Ask("Tifa is a young mind in a small robot body: curious, careful, and slow to trust a thing that once hurt her.",
            "The kitchen. The stove is by the left wall, the sink under the window, a table with two chairs in the middle.",
            "On the table, a red cup and a plate of cookies. On the stove, the silver kettle, steaming. Jay sits at the table, reading.",
            "The silver kettle. It looks like the thing that burned her hand last week, and it has started to whistle.");
    }

    void OnDestroy()
    {
        if (client != null) client.OnJournalLine -= Thought;
        if (native != IntPtr.Zero)
        {
            TifaAdvisorNative.Destroy(native);  // the request in flight is dropped; its thread ends at once
            native = IntPtr.Zero;
        }
        DropMatcher();
        ready = false;
        if (adviceFile != null)
        {
            try { adviceFile.Dispose(); } catch (Exception) { }
            adviceFile = null;
        }
    }
}
