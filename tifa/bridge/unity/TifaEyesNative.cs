// Tifa's eyes as a library inside the app (Tifa on the Quest, phase 2). The
// eyes' wire without the socket: the same header line and bytes TifaEyes
// sends to the tifa_eyes program over TCP go into libtifa_eyes_native.so
// (Android, arm64) or tifa_eyes_native.dll (Windows, for Play mode in the
// Editor), and the same answer comes back. The C API is
// include/tifa/eyes_c_api.h; this file is its C# side, as TifaNative.cs is
// the mind's.
//
// Where the library goes in the project:
//   Assets/Plugins/Android/arm64-v8a/libtifa_eyes_native.so   (built by build-android.bat with OpenCV's Android SDK)
//   Assets/Plugins/x86_64/tifa_eyes_native.dll                (built by build-windows.bat with OpenCV; optional)
// Select each in the Project window and in the Inspector set its platform
// (Android with CPU ARM64; Editor and Windows x86_64), as for the mind's.
//
// Strings cross the boundary as UTF-8. What the library returns belongs to
// it and is copied here at once (it stays valid only until the next call).
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class TifaEyesNative
{
    const string Lib = "tifa_eyes_native";

    [DllImport(Lib, EntryPoint = "tifa_eyes_version")] static extern IntPtr Version_();
    [DllImport(Lib, EntryPoint = "tifa_eyes_create")] static extern IntPtr Create_(byte[] optionsJson);
    [DllImport(Lib, EntryPoint = "tifa_eyes_last_error")] static extern IntPtr LastError_();
    [DllImport(Lib, EntryPoint = "tifa_eyes_take_log")] static extern IntPtr TakeLog_(IntPtr h);
    [DllImport(Lib, EntryPoint = "tifa_eyes_see")]
    static extern IntPtr See_(IntPtr h, byte[] header, byte[] color, UIntPtr colorBytes, float[] depth, UIntPtr depthBytes, byte[] heat, UIntPtr heatBytes);
    [DllImport(Lib, EntryPoint = "tifa_eyes_command")] static extern IntPtr Command_(IntPtr h, byte[] line);
    [DllImport(Lib, EntryPoint = "tifa_eyes_destroy")] static extern void Destroy_(IntPtr h);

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

    /// Opens the eyes from the options (JSON, see eyes_c_api.h: "models",
    /// "yunet", "sface", "gallery"). Null with the reason in LastError() when
    /// an option is wrong.
    public static IntPtr Create(string optionsJson) => Create_(Utf8(optionsJson));

    /// What the program would have printed at start (its notes on the faces).
    public static string TakeLog(IntPtr h) => FromUtf8(TakeLog_(h));

    /// One frame: the header line and the three pictures, exactly as the
    /// wire carries them (depth as the floats themselves). The answer line.
    public static string See(IntPtr h, string header, byte[] color, int colorBytes, float[] depth, int depthFloats, byte[] heat, int heatBytes)
        => FromUtf8(See_(h, Utf8(header), color, new UIntPtr((uint)colorBytes), depth, new UIntPtr((uint)depthFloats * 4u), heat, new UIntPtr((uint)heatBytes)));

    /// A control line ({"cmd": "ping"}, "save", "faces") and its answer.
    public static string Command(IntPtr h, string line) => FromUtf8(Command_(h, Utf8(line)));

    /// Closes the eyes; the faces they learned are saved first (with a gallery).
    public static void Destroy(IntPtr h) { if (h != IntPtr.Zero) Destroy_(h); }
}
