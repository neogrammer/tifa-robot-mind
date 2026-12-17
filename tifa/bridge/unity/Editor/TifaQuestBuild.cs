// Tifa on the Quest 10: builds the headset's APK without the Build Profiles
// window, so a build can be started from a shell on the PC. Put a file
// build-request.txt in the project folder (beside Assets) with the APK's name
// in it (Tifa-q15.apk, or a full path); within two seconds, once Unity is not
// compiling, it builds the enabled scenes for Android to that path and writes
// build-result.txt beside it (Succeeded or Failed, the size, the errors).
// Tifa > Build the headset APK does the same from the menu (Tifa-new.apk).
//
// Tifa on the Quest 12 (12 November, "the controllers are not working"): the
// headset's controllers reach the app only through OpenXR's interaction
// profiles, which the project keeps in
// Assets/XR/Settings/OpenXR Package Settings.asset. That file was rewritten
// on 10 November with every feature off (the PC had locked itself and Unity
// was closed), and every build from q16 to q19 went out with no controllers:
// the headset's log said "Features requested to be enabled: (0)" and "Action
// Sets: No action sets registered" where q15's said (4) and "Action Sets
// (3)". Nothing in a build says so. So before every build the four features
// the headset needs (Meta Quest Support and the three Touch controller
// profiles) are checked, switched on if they are off, and named in the
// result; a build that would go out without them is refused.
// Tifa > Check the headset's OpenXR features does the check by itself, and
// in batch mode: -executeMethod TifaQuestBuild.CheckOpenXrFromCommandLine
// (it writes openxr-check.txt beside Assets).
//
// Tifa on the Quest 15 (13 November): two more requests for a shell on the PC
// while the editor is open, so that a check needs no click. A file
// run-request.txt beside Assets with the name of one of the project's own
// static methods that take nothing ("TifaArtCheck.Run"): it is run, and
// run-result.txt says "Ran ..." or why not. Only a class whose name begins
// with Tifa. And refresh-request.txt (anything in it): the assets are read
// again from disk and the scripts are compiled again, as when the editor's
// window comes to the front; refresh-result.txt says when. Ask for it
// before a build whenever a script has changed: a build asked of an editor
// that still runs the old scripts fails ("script class layout is
// incompatible between the editor and the player").
//
// Goes in Assets/Tifa/Editor/.
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.XR.OpenXR.Features;
using UnityEngine;
using UnityEngine.XR.OpenXR;
using UnityEngine.XR.OpenXR.Features;

[InitializeOnLoad]
public static class TifaQuestBuild
{
    const string RequestFile = "build-request.txt", ResultFile = "build-result.txt", OpenXrFile = "openxr-check.txt";
    const string RunFile = "run-request.txt", RunResultFile = "run-result.txt", RefreshFile = "refresh-request.txt", RefreshResultFile = "refresh-result.txt";
    static double next;

    // What the headset needs of OpenXR, by the features' own ids (the "featureIdInternal" lines of
    // the settings file) and the names the Project Settings window shows.
    static readonly string[][] OpenXrWanted =
    {
        new[] { "com.unity.openxr.feature.metaquest", "Meta Quest Support" },
        new[] { "com.unity.openxr.feature.input.oculustouch", "Oculus Touch Controller Profile" },
        new[] { "com.unity.openxr.feature.input.metaquestplus", "Meta Quest Touch Plus Controller Profile" },
        new[] { "com.unity.openxr.feature.input.metaquestpro", "Meta Quest Touch Pro Controller Profile" },
    };

    static TifaQuestBuild()
    {
        EditorApplication.update += Poll;
    }

    static string Root => Directory.GetParent(Application.dataPath).FullName;

    static void Poll()
    {
        if (EditorApplication.timeSinceStartup < next) return;
        next = EditorApplication.timeSinceStartup + 2.0;
        if (EditorApplication.isCompiling || EditorApplication.isUpdating || BuildPipeline.isBuildingPlayer) return;
        // Quest 15: read the assets again from disk, and run one of the project's own checks, at a shell's request.
        string refresh = Path.Combine(Root, RefreshFile);
        if (File.Exists(refresh))
        {
            File.Delete(refresh);
            File.WriteAllText(Path.Combine(Root, RefreshResultFile), "Refreshing at " + System.DateTime.Now.ToString("u") + "\n");
            AssetDatabase.Refresh();
            // And the scripts compiled again whether or not the refresh found them changed: a player
            // build that failed had already read a changed script in, and the editor then went on
            // with its old assembly ("script class layout is incompatible between the editor and
            // the player") until something else changed.
            UnityEditor.Compilation.CompilationPipeline.RequestScriptCompilation();
            return;  // scripts are compiling now: the other requests wait for the next look
        }
        string run = Path.Combine(Root, RunFile);
        if (File.Exists(run))
        {
            string what = File.ReadAllText(run).Trim();
            File.Delete(run);
            RunByName(what);
            return;
        }
        string request = Path.Combine(Root, RequestFile);
        if (!File.Exists(request)) return;
        string apk = File.ReadAllText(request).Trim();
        File.Delete(request);
        if (apk.Length == 0) apk = "Tifa-new.apk";
        Build(Path.IsPathRooted(apk) ? apk : Path.Combine(Root, apk));
    }

    [MenuItem("Tifa/Build the headset APK")]
    public static void BuildFromMenu() => Build(Path.Combine(Root, "Tifa-new.apk"));

    /// <summary>
    /// For Unity in batch mode when the editor is closed (or the PC locked, so the open editor
    /// never refreshes): Unity.exe -batchmode -quit -projectPath ... -buildTarget Android
    /// -executeMethod TifaQuestBuild.BuildFromCommandLine -tifaApk Tifa-q15.apk -logFile build.log
    /// </summary>
    public static void BuildFromCommandLine()
    {
        string apk = "Tifa-new.apk";
        var args = System.Environment.GetCommandLineArgs();
        for (int i = 0; i + 1 < args.Length; i++)
            if (args[i] == "-tifaApk") apk = args[i + 1];
        Build(Path.IsPathRooted(apk) ? apk : Path.Combine(Root, apk));
        if (!File.ReadAllText(Path.Combine(Root, ResultFile)).StartsWith("Succeeded")) EditorApplication.Exit(1);
    }

    /// <summary>
    /// The headset's OpenXR features (Quest 12): whether each of the four is on for Android, with
    /// those that were off switched on (and the settings saved) when `switchOn` is set. Returns the
    /// line to say; `ok` is false if one of them is not on at the end.
    /// </summary>
    public static string CheckOpenXr(bool switchOn, out bool ok)
    {
        const BuildTargetGroup group = BuildTargetGroup.Android;
        var on = new List<string>();
        var switched = new List<string>();
        var off = new List<string>();
        bool refreshed = false;
        foreach (var want in OpenXrWanted)
        {
            OpenXRFeature f = FeatureHelpers.GetFeatureWithIdForBuildTarget(group, want[0]);
            if (f == null && !refreshed)
            {
                // Not in the settings file at all: let the package list its features again
                // (it adds the ones the file lacks), then look once more.
                FeatureHelpers.RefreshFeatures(group);
                refreshed = true;
                f = FeatureHelpers.GetFeatureWithIdForBuildTarget(group, want[0]);
            }
            if (f == null)
            {
                off.Add(want[1] + " (not in the project's OpenXR settings)");
                continue;
            }
            if (!f.enabled && switchOn)
            {
                f.enabled = true;
                EditorUtility.SetDirty(f);
                if (f.enabled) switched.Add(want[1]);
            }
            if (f.enabled) on.Add(want[1]);
            else off.Add(want[1]);
        }
        if (switched.Count > 0)
        {
            OpenXRSettings settings = OpenXRSettings.GetSettingsForBuildTargetGroup(group);
            if (settings != null) EditorUtility.SetDirty(settings);
            AssetDatabase.SaveAssets();
        }
        ok = off.Count == 0;
        string line = "OpenXR for the headset: " + on.Count + " of " + OpenXrWanted.Length + " features on (" + string.Join(", ", on) + ")";
        if (switched.Count > 0) line += "; switched on now, they were off: " + string.Join(", ", switched);
        if (off.Count > 0) line += "; OFF: " + string.Join(", ", off) + " (without the Touch controller profiles the headset's controllers do nothing in the app)";
        return line;
    }

    [MenuItem("Tifa/Check the headset's OpenXR features")]
    public static void CheckOpenXrFromMenu()
    {
        string line = CheckOpenXr(true, out bool ok);
        if (ok) Debug.Log("Tifa: " + line);
        else Debug.LogError("Tifa: " + line);
    }

    /// <summary>
    /// The check by itself in batch mode: Unity.exe -batchmode -quit -projectPath ... -buildTarget
    /// Android -executeMethod TifaQuestBuild.CheckOpenXrFromCommandLine -logFile openxr-check.log.
    /// Writes openxr-check.txt beside Assets; with -tifaNoSwitch it only looks.
    /// </summary>
    public static void CheckOpenXrFromCommandLine()
    {
        bool switchOn = System.Array.IndexOf(System.Environment.GetCommandLineArgs(), "-tifaNoSwitch") < 0;
        string line = CheckOpenXr(switchOn, out bool ok);
        File.WriteAllText(Path.Combine(Root, OpenXrFile), (ok ? "ok: " : "NOT OK: ") + line + "\nchecked " + System.DateTime.Now.ToString("u") + (switchOn ? "" : " (looking only)") + "\n");
        Debug.Log("Tifa: " + line);
        if (!ok) EditorApplication.Exit(1);
    }

    /// <summary>
    /// One of the project's own static methods that take nothing, by its name ("TifaArtCheck.Run"), for a shell
    /// on the PC while the editor is open. What came of it goes to run-result.txt beside Assets.
    /// </summary>
    static void RunByName(string what)
    {
        string result;
        try
        {
            int dot = what.LastIndexOf('.');
            if (dot <= 0 || !what.StartsWith("Tifa")) result = "Refused: " + what + " (a class of this project and a method: TifaArtCheck.Run)";
            else
            {
                System.Type type = null;
                foreach (var a in System.AppDomain.CurrentDomain.GetAssemblies())
                {
                    type = a.GetType(what.Substring(0, dot));
                    if (type != null) break;
                }
                var method = type == null ? null : type.GetMethod(what.Substring(dot + 1),
                    System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic, null, System.Type.EmptyTypes, null);
                if (method == null) result = "Failed: no such method: " + what;
                else
                {
                    method.Invoke(null, null);
                    result = "Ran " + what + " at " + System.DateTime.Now.ToString("u");
                }
            }
        }
        catch (System.Exception e)
        {
            result = "Failed: " + what + ": " + (e.InnerException ?? e).Message;
        }
        File.WriteAllText(Path.Combine(Root, RunResultFile), result + "\n");
        Debug.Log("Tifa: " + result);
    }

    static void Build(string apk)
    {
        var scenes = new List<string>();
        foreach (var s in EditorBuildSettings.scenes) if (s.enabled) scenes.Add(s.path);
        string result = Path.Combine(Root, ResultFile);
        File.WriteAllText(result, "building " + apk + " from " + string.Join(", ", scenes) + " at " + System.DateTime.Now.ToString("u") + "\n");
        string openxr = CheckOpenXr(true, out bool ok);
        Debug.Log("Tifa quest build: " + openxr);
        if (!ok)
        {
            File.WriteAllText(result, "Failed " + apk + ": not built. " + openxr + "\n");
            Debug.LogError("Tifa quest build: not built. " + openxr);
            return;
        }
        var options = new BuildPlayerOptions
        {
            scenes = scenes.ToArray(),
            locationPathName = apk,
            target = BuildTarget.Android,
            targetGroup = BuildTargetGroup.Android,
            options = BuildOptions.None,
        };
        BuildReport report = BuildPipeline.BuildPlayer(options);
        var sum = report.summary;
        string line = $"{sum.result} {apk} {sum.totalSize} bytes, {sum.totalErrors} errors, {sum.totalWarnings} warnings, {sum.totalTime.TotalSeconds:F0} s, done {System.DateTime.Now:u}";
        foreach (var step in report.steps)
            foreach (var m in step.messages)
                if (m.type == LogType.Error || m.type == LogType.Exception) line += "\n" + m.content;
        File.WriteAllText(result, line + "\n" + openxr + "\n");
        Debug.Log("Tifa quest build: " + line);
    }
}
