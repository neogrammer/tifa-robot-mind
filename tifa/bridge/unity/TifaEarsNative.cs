// Tifa's ears as a library inside the app (Tifa on the Quest 5). The ears'
// wire without the socket: the same lines TifaEars sends to the tifa_ears
// program over TCP go into libtifa_ears_native.so (Android, arm64) with Vosk
// (libvosk.so beside it), and the same answers come back; the sound comes
// from the headset's microphone, pushed in as it is recorded. The C API is
// include/tifa/ears_c_api.h; this file is its C# side, as TifaEyesNative.cs
// is the eyes'.
//
// Where the libraries go in the project:
//   Assets/Plugins/Android/arm64-v8a/libtifa_ears_native.so   (built by build-android.bat with VOSK_ANDROID set)
//   Assets/Plugins/Android/arm64-v8a/libvosk.so               (from vosk-android-0.3.45.zip, arm64-v8a)
// Each needs Android with CPU ARM64 ticked in the Inspector (its .meta file),
// as the mind's and the eyes' do.
//
// Strings cross the boundary as UTF-8. What the library returns belongs to
// it and is copied here at once (it stays valid only until the next call).
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class TifaEarsNative
{
    const string Lib = "tifa_ears_native";

    [DllImport(Lib, EntryPoint = "tifa_ears_version")] static extern IntPtr Version_();
    [DllImport(Lib, EntryPoint = "tifa_ears_has_vosk")] static extern int HasVosk_();
    [DllImport(Lib, EntryPoint = "tifa_ears_create")] static extern IntPtr Create_(byte[] optionsJson);
    [DllImport(Lib, EntryPoint = "tifa_ears_last_error")] static extern IntPtr LastError_();
    [DllImport(Lib, EntryPoint = "tifa_ears_take_log")] static extern IntPtr TakeLog_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_ears_push")] static extern void Push_(IntPtr h, float[] samples, int n, int rate);
    [DllImport(Lib, EntryPoint = "tifa_ears_self")] static extern void Self_(IntPtr h, byte[] words);
    [DllImport(Lib, EntryPoint = "tifa_ears_command")] static extern IntPtr Command_(IntPtr h, byte[] line);
    [DllImport(Lib, EntryPoint = "tifa_ears_destroy")] static extern void Destroy_(IntPtr h);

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

    /// Whether Vosk is in the library (the ears can listen), false when it
    /// cannot be loaded at all.
    public static bool HasVosk()
    {
        try { return HasVosk_() != 0; }
        catch (Exception) { return false; }
    }

    public static string LastError() => FromUtf8(LastError_());

    /// Opens the ears from the options (JSON, see ears_c_api.h: "model",
    /// "calibration", "check"). Loading the model takes a moment: call it off
    /// the main thread. Null with the reason in LastError().
    public static IntPtr Create(string optionsJson) => Create_(Utf8(optionsJson));

    /// What the program would have printed: the model, the table, and each
    /// phrase let go as her own voice, a line each.
    public static string TakeLog(IntPtr h) => FromUtf8(TakeLog_(h));

    /// The first n samples of the array, at this rate (any rate: the library
    /// brings them to 16 kHz). Returns at once.
    public static void Push(IntPtr h, float[] samples, int n, int rate) { if (h != IntPtr.Zero && n > 0) Push_(h, samples, n, rate); }

    /// She starts saying these words now, or (null or "") she has stopped.
    public static void Self(IntPtr h, string words) { if (h != IntPtr.Zero) Self_(h, Utf8(words)); }

    /// A request line ({"cmd":"heard"}, "status", "grammar", "say", "ping") and its answer.
    public static string Command(IntPtr h, string line) => FromUtf8(Command_(h, Utf8(line)));

    public static void Destroy(IntPtr h) { if (h != IntPtr.Zero) Destroy_(h); }
}
