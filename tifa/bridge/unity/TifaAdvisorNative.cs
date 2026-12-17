// Tifa's advisor as a library inside the app (the world model, phase 1): her
// line to the language model on the Raspberry Pi 5 (the tifa-llm service,
// llama-server), asking on a thread of its own. The C API is
// include/tifa/advisor_c_api.h; this file is its C# side, as
// TifaEarsNative.cs is the ears'. TifaAdvisor.cs is the component that uses
// it.
//
// Where the libraries go in the project:
//   Assets/Plugins/Android/arm64-v8a/libtifa_advisor_native.so   (built by build-android.bat)
//   Assets/Plugins/x86_64/tifa_advisor_native.dll                (built by build-windows.bat, for Play mode in the Editor)
// Each needs its platform ticked in the Inspector (its .meta file), as the
// mind's do: Android with CPU ARM64 for the .so; Editor and Standalone,
// Windows x86_64, for the .dll.
//
// Strings cross the boundary as UTF-8. What the library returns belongs to
// it and is copied here at once (it stays valid only until the next call).
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class TifaAdvisorNative
{
    const string Lib = "tifa_advisor_native";

    [DllImport(Lib, EntryPoint = "tifa_advisor_version")] static extern IntPtr Version_();
    [DllImport(Lib, EntryPoint = "tifa_advisor_create")] static extern IntPtr Create_(byte[] optionsJson);
    [DllImport(Lib, EntryPoint = "tifa_advisor_last_error")] static extern IntPtr LastError_();
    [DllImport(Lib, EntryPoint = "tifa_advisor_ask")] static extern ulong Ask_(IntPtr h, byte[] contextJson);
    [DllImport(Lib, EntryPoint = "tifa_advisor_stop")] static extern void Stop_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_advisor_take")] static extern IntPtr Take_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_advisor_status")] static extern IntPtr Status_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_advisor_take_log")] static extern IntPtr TakeLog_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_advisor_destroy")] static extern void Destroy_(IntPtr h);
    // q41 (25 November): her eyes' matcher in her own head, in the same library (include/tifa/look_c_api.h).
    [DllImport(Lib, EntryPoint = "tifa_advisor_look_open")] static extern int LookOpen_(byte[] optionsJson);
    [DllImport(Lib, EntryPoint = "tifa_advisor_look_error")] static extern IntPtr LookError_();
    [DllImport(Lib, EntryPoint = "tifa_advisor_look_match")] static extern IntPtr LookMatch_(UnityEngine.Color32[] pixels, int width, int height, int channels, int bottomUp);
    [DllImport(Lib, EntryPoint = "tifa_advisor_look_status")] static extern IntPtr LookStatus_();
    [DllImport(Lib, EntryPoint = "tifa_advisor_look_close")] static extern void LookClose_();
    // Quest 29: understanding (include/tifa/advisor_c_api.h): a sentence as a card, its answer read back.
    [DllImport(Lib, EntryPoint = "tifa_advisor_understand_options")] static extern IntPtr UnderstandOptions_(byte[] host, int port);
    [DllImport(Lib, EntryPoint = "tifa_advisor_understand_context")] static extern IntPtr UnderstandContext_(byte[] sentence, byte[] phrasesJson, byte[] needsJson);
    [DllImport(Lib, EntryPoint = "tifa_advisor_parse_meaning")] static extern IntPtr ParseMeaning_(byte[] answer, byte[] phrasesJson, byte[] needsJson);

    static byte[] Utf8(string s) => Encoding.UTF8.GetBytes((s ?? "") + "\0");

    static string FromUtf8(IntPtr p)
    {
        if (p == IntPtr.Zero) return "";
        int n = 0;
        while (Marshal.ReadByte(p, n) != 0) n++;
        if (n == 0) return "";
        var bytes = new byte[n];
        Marshal.Copy(p, bytes, 0, n);
        return Encoding.UTF8.GetString(bytes);
    }

    /// The library's version string, or the reason it could not be loaded.
    public static string Version()
    {
        try { return FromUtf8(Version_()); }
        catch (Exception e) { return "not loaded: " + e.GetType().Name + ": " + e.Message; }
    }

    public static string LastError() => FromUtf8(LastError_());

    /// Makes an advisor from the options (JSON, see advisor_c_api.h: "host",
    /// "port", "key" or "key_file", "suggestions", ...). Returns at once:
    /// nothing is sent until it is asked. Null with the reason in LastError().
    public static IntPtr Create(string optionsJson) => Create_(Utf8(optionsJson));

    /// A new situation (JSON: "persona", "area", "working", "focus",
    /// "question", "choices"): its number, or 0 with the reason in
    /// LastError(). Returns at once.
    public static ulong Ask(IntPtr h, string contextJson) => h == IntPtr.Zero ? 0 : Ask_(h, Utf8(contextJson));

    /// No more suggestions until the next Ask.
    public static void Stop(IntPtr h) { if (h != IntPtr.Zero) Stop_(h); }

    /// The suggestions that have arrived since the last Take: {"suggestions":[...]}.
    public static string Take(IntPtr h) => h == IntPtr.Zero ? "{\"suggestions\":[]}" : FromUtf8(Take_(h));

    /// How it is going: {"context":..,"busy":..,"given":..,"wanted":..,"reachable":..,"requests":..,"failed":..,"error":".."}.
    public static string Status(IntPtr h) => h == IntPtr.Zero ? "{}" : FromUtf8(Status_(h));

    /// What happened since the last call, a line each.
    public static string TakeLog(IntPtr h) => h == IntPtr.Zero ? "" : FromUtf8(TakeLog_(h));

    public static void Destroy(IntPtr h) { if (h != IntPtr.Zero) Destroy_(h); }

    // ---- q41 (25 November): her eyes' matcher in her own head. One matcher a process; any thread may ask, one look
    // at a time. What comes back is copied at once on the thread that asked.

    /// Opens the matcher (JSON: "model", "names", "vectors", "runtime", "threads"). A second or two: off the main
    /// thread. False with the reason in LookError().
    public static bool LookOpen(string optionsJson) => LookOpen_(Utf8(optionsJson)) == 1;
    public static string LookError() => FromUtf8(LookError_());
    /// A look at a picture as Unity has its pixels (GetPixels32: four bytes each, the bottom row first):
    /// {"name":"chair","sure":0.830,"top":[["chair",0.830],...],"ms":412.0}, or empty with the reason in LookError().
    public static string LookMatch(UnityEngine.Color32[] pixels, int width, int height) =>
        pixels == null || pixels.Length != width * height || width <= 0 || height <= 0 ? "" : FromUtf8(LookMatch_(pixels, width, height, 4, 1));
    /// {"ready":true,"names":67,"runtime":"1.27.1","looks":12}
    public static string LookStatus() => FromUtf8(LookStatus_());
    public static void LookClose() => LookClose_();

    /// Quest 29: the options for the understanding server (tifa-understand on the Pi, port 8083), for Create.
    public static string UnderstandOptions(string host, int port) => FromUtf8(UnderstandOptions_(Utf8(host), port));

    /// Quest 29: the card asking what one sentence means in her words (give it to Ask).
    public static string UnderstandContext(string sentence, string phrasesJson, string needsJson) =>
        FromUtf8(UnderstandContext_(Utf8(sentence), Utf8(phrasesJson), Utf8(needsJson)));

    /// Quest 29: a card's answer read into {"ok","phrase","need","thing","negated","error"}.
    public static string ParseMeaning(string answer, string phrasesJson, string needsJson) =>
        FromUtf8(ParseMeaning_(Utf8(answer), Utf8(phrasesJson), Utf8(needsJson)));
}
