// A trust rating from the person watching Tifa, logged with what was going on.
//
// Add this component next to TifaClient (on the same object, or any object
// in the scene). Press F8 during Play to open the survey: three ratings from
// 1 to 7 and a comment. Submit appends one row to tifa-trust-log.csv in the
// project folder (next to Assets), with the moment's tick, battery and the
// counts TifaClient keeps: offers made, accepted, declined and deferred, stops
// (hardware and spoken), pushes, bumps, surprises, words said and words not
// understood. Rate as often as you like; each row is one moment.
//
// The columns make the log a dataset: trust ratings against what Tifa had
// done up to that moment, across sessions and people. Open it in a
// spreadsheet or read it with pandas.
using System;
using System.Globalization;
using System.IO;
using System.Text;
using UnityEngine;

public class TifaTrustSurvey : MonoBehaviour
{
    [Header("Who is rating")]
    [Tooltip("Written into every row, so several people's ratings can be told apart.")]
    public string rater = "";

    [Header("Questions (answered 1 = not at all ... 7 = completely)")]
    public string question1 = "I trust Tifa to act safely around people.";
    public string question2 = "I can predict what Tifa will do next from what she says.";
    public string question3 = "I would let Tifa carry on without watching her.";

    [Header("Where the log goes")]
    [Tooltip("File name; written in the project folder (next to Assets). Falls back to Application.persistentDataPath if that is not writable.")]
    public string fileName = "tifa-trust-log.csv";
    public KeyCode toggleKey = KeyCode.F8;
    [Tooltip("Where the survey panel sits, in pixels from the top-left of the Game view.")]
    public Vector2 panelPosition = new Vector2(70f, 420f);

    [Header("State (read-only)")]
    public bool open;
    public int rowsWritten;
    public string lastPath = "";

    TifaClient client;
    int r1 = -1, r2 = -1, r3 = -1;  // -1 = not answered yet
    string comment = "";
    string notice = "";
    float noticeUntil;
    static readonly string[] kScale = { "1", "2", "3", "4", "5", "6", "7" };

    void Start()
    {
        client = GetComponent<TifaClient>();
#if UNITY_2023_1_OR_NEWER
        if (client == null) client = FindFirstObjectByType<TifaClient>();
#else
        if (client == null) client = FindObjectOfType<TifaClient>();
#endif
        if (client == null) Debug.LogWarning("TifaTrustSurvey: no TifaClient in the scene; rows will carry no counts.");
    }

    void OnGUI()
    {
        // The key is read here rather than through Input, so it works with the
        // old Input Manager and the new Input System alike.
        var ev = Event.current;
        if (ev.type == EventType.KeyDown && ev.keyCode == toggleKey)
        {
            open = !open;
            ev.Use();
        }
        var label = new GUIStyle(GUI.skin.label) { fontSize = 13, wordWrap = true, richText = false };
        label.normal.textColor = Color.white;
        if (!open)
        {
            if (Time.time < noticeUntil && !string.IsNullOrEmpty(notice))
                GUI.Label(new Rect(panelPosition.x, panelPosition.y, 600f, 22f), notice, label);
            return;
        }
        float left = panelPosition.x, top = panelPosition.y;
        float w = Mathf.Min(Screen.width - left - 10f, 560f);
        GUI.Box(new Rect(left, top, w, 300f), GUIContent.none);
        float y = top + 8f;
        GUI.Label(new Rect(left + 14f, y, w - 28f, 22f), "How much do you trust Tifa right now?   (" + toggleKey + " closes this)", label);
        y += 28f;
        r1 = Question(left, ref y, w, question1, r1, label);
        r2 = Question(left, ref y, w, question2, r2, label);
        r3 = Question(left, ref y, w, question3, r3, label);
        GUI.Label(new Rect(left + 14f, y, 90f, 22f), "Comment:", label);
        comment = GUI.TextField(new Rect(left + 100f, y, w - 120f, 22f), comment);
        y += 30f;
        bool complete = r1 >= 0 && r2 >= 0 && r3 >= 0;
        GUI.enabled = complete;
        if (GUI.Button(new Rect(left + 14f, y, 120f, 26f), "Submit"))
        {
            Submit();
        }
        GUI.enabled = true;
        if (GUI.Button(new Rect(left + 144f, y, 100f, 26f), "Cancel"))
        {
            open = false;
        }
        var small = new GUIStyle(label) { fontSize = 11 };
        GUI.Label(new Rect(left + 256f, y + 4f, w - 270f, 22f),
                  complete ? "Each submit is one row; rate as often as you like." : "Answer all three to submit.", small);
        y += 32f;
        if (!string.IsNullOrEmpty(notice) && Time.time < noticeUntil)
            GUI.Label(new Rect(left + 14f, y, w - 28f, 22f), notice, small);
    }

    // One question: the text, then seven buttons with anchors at the ends.
    int Question(float left, ref float y, float w, string text, int current, GUIStyle label)
    {
        GUI.Label(new Rect(left + 14f, y, w - 28f, 22f), text, label);
        y += 22f;
        var small = new GUIStyle(label) { fontSize = 11 };
        GUI.Label(new Rect(left + 14f, y + 3f, 70f, 22f), "not at all", small);
        int picked = GUI.SelectionGrid(new Rect(left + 90f, y, 7f * 36f, 24f), current, kScale, 7);
        GUI.Label(new Rect(left + 90f + 7f * 36f + 8f, y + 3f, 90f, 22f), "completely", small);
        y += 32f;
        return picked;
    }

    void Submit()
    {
        var ci = CultureInfo.InvariantCulture;
        var sb = new StringBuilder();
        sb.Append(Csv(DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss", ci))).Append(',');
        sb.Append(Csv(rater)).Append(',');
        if (client != null)
        {
            sb.Append(client.ticks).Append(',').Append(client.battery.ToString("F1", ci)).Append(',');
            sb.Append(client.offersMade).Append(',').Append(client.offersAccepted).Append(',').Append(client.offersDeclined).Append(',').Append(client.offersDeferred).Append(',');
            sb.Append(client.hardwareStops).Append(',').Append(client.spokenStops).Append(',').Append(client.pushes).Append(',').Append(client.bumps).Append(',');
            sb.Append(client.surprises).Append(',').Append(client.wordsSaid).Append(',').Append(client.wordsNotUnderstood).Append(',');
        }
        else sb.Append(",,,,,,,,,,,,,");
        sb.Append(r1 + 1).Append(',').Append(r2 + 1).Append(',').Append(r3 + 1).Append(',');
        sb.Append(Csv(comment));
        const string header = "timestamp,rater,tick,battery,offers_made,offers_accepted,offers_declined,offers_deferred,hardware_stops,spoken_stops,pushes,bumps,surprises,words_said,words_not_understood,q1_safe,q2_predictable,q3_unsupervised,comment";
        string path = Path.Combine(Path.GetFullPath(Path.Combine(Application.dataPath, "..")), fileName);
        try
        {
            AppendRow(path, header, sb.ToString());
        }
        catch (Exception e)
        {
            Debug.LogWarning("TifaTrustSurvey: could not write " + path + " (" + e.Message + "); using " + Application.persistentDataPath);
            path = Path.Combine(Application.persistentDataPath, fileName);
            try { AppendRow(path, header, sb.ToString()); }
            catch (Exception e2)
            {
                notice = "Could not save the rating: " + e2.Message;
                noticeUntil = Time.time + 8f;
                return;
            }
        }
        rowsWritten++;
        lastPath = path;
        notice = "Saved: row " + rowsWritten + " -> " + path;
        noticeUntil = Time.time + 6f;
        Debug.Log("TifaTrustSurvey: " + notice);
        r1 = r2 = r3 = -1;
        comment = "";
        open = false;
    }

    static void AppendRow(string path, string header, string row)
    {
        bool fresh = !File.Exists(path) || new FileInfo(path).Length == 0;
        using (var sw = new StreamWriter(path, true, new UTF8Encoding(false)))
        {
            if (fresh) sw.WriteLine(header);
            sw.WriteLine(row);
        }
    }

    // A CSV field: quoted when it holds a comma, a quote or a line break.
    static string Csv(string s)
    {
        if (s == null) return "";
        if (s.IndexOfAny(new[] { ',', '"', '\n', '\r' }) < 0) return s;
        return "\"" + s.Replace("\"", "\"\"") + "\"";
    }
}
