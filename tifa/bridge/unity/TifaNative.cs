// Tifa as a library inside the app (Tifa on the Quest, phase 1). The bridge's
// line protocol without the socket: the same JSON lines TifaClient sends to
// tifa_bridge over TCP go into libtifa_native.so (Android, arm64) or
// tifa_native.dll (Windows, for Play mode in the Editor), and the same
// replies come back. The C API is include/tifa/c_api.h; this file is its
// C# side. Nothing here is Unity-specific but the plugin's name.
//
// Where the library goes in the project:
//   Assets/Plugins/Android/arm64-v8a/libtifa_native.so   (built by build-android.bat)
//   Assets/Plugins/x86_64/tifa_native.dll                (built by build-windows.bat)
// Select each in the Project window and in the Inspector set its platform
// (Android with CPU ARM64; Editor and Windows x86_64).
//
// Strings cross the boundary as UTF-8. What the library returns belongs to
// it and is copied here at once (it stays valid only until the next call).
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class TifaNative
{
    const string Lib = "tifa_native";

    [DllImport(Lib, EntryPoint = "tifa_bridge_version")] static extern IntPtr Version_();
    [DllImport(Lib, EntryPoint = "tifa_bridge_create")] static extern IntPtr Create_(byte[] optionsJson);
    [DllImport(Lib, EntryPoint = "tifa_bridge_last_error")] static extern IntPtr LastError_();
    [DllImport(Lib, EntryPoint = "tifa_bridge_exchange")] static extern IntPtr Exchange_(IntPtr h, byte[] line);
    [DllImport(Lib, EntryPoint = "tifa_bridge_console")] static extern IntPtr Console_(IntPtr h, byte[] words);
    [DllImport(Lib, EntryPoint = "tifa_bridge_take_log")] static extern IntPtr TakeLog_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_bridge_save")] static extern void Save_(IntPtr h, byte[] why);
    [DllImport(Lib, EntryPoint = "tifa_bridge_destroy")] static extern void Destroy_(IntPtr h);
    // Quest 29: the phrases and needs she knows, for the understanding server's lists.
    [DllImport(Lib, EntryPoint = "tifa_phrases_json")] static extern IntPtr PhrasesJson_();
    [DllImport(Lib, EntryPoint = "tifa_need_words_json")] static extern IntPtr NeedWordsJson_();
    [DllImport(Lib, EntryPoint = "tifa_need_cues_json")] static extern IntPtr NeedCuesJson_();  // q45c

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

    /// Creates her from the options (JSON, see c_api.h). Null with the reason
    /// in LastError() when an option is wrong.
    public static IntPtr Create(string optionsJson) => Create_(Utf8(optionsJson));

    /// One line in, one line out, exactly the wire's.
    public static string Exchange(IntPtr h, string line) => FromUtf8(Exchange_(h, Utf8(line)));

    /// The typed commands of the bridge's window, as text.
    public static string Console(IntPtr h, string words) => FromUtf8(Console_(h, Utf8(words)));

    /// What the bridge program would have printed since the last call.
    public static string TakeLog(IntPtr h) => FromUtf8(TakeLog_(h));

    public static void Save(IntPtr h, string why) => Save_(h, Utf8(why));

    public static void Destroy(IntPtr h) { if (h != IntPtr.Zero) Destroy_(h); }

    /// Quest 29: the phrases she knows, a JSON array of strings ("[]" when the library is older or missing).
    public static string PhrasesJson()
    {
        try { return FromUtf8(PhrasesJson_()); }
        catch (Exception) { return "[]"; }
    }

    /// Quest 29: the needs she knows, by their words ("for washing hands"), a JSON array ("[]" when not there).
    public static string NeedWordsJson()
    {
        try { return FromUtf8(NeedWordsJson_()); }
        catch (Exception) { return "[]"; }
    }

    /// q45c: the needs she knows with a few of the ways each is said, a JSON array of {"need", "says"} (the
    /// understanding card lists them so); her needs' words alone from a library older than q45c.
    public static string NeedCuesJson()
    {
        try { return FromUtf8(NeedCuesJson_()); }
        catch (Exception) { return NeedWordsJson(); }
    }
}
