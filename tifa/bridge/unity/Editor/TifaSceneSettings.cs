// Tifa on the Quest 18, after the q28 run (17 November 2026). The user, having
// watched her go upstairs, explore, and come back down to charge when tired:
// "her charge.. it drains waaay too fast. it needs to drain like 5 times
// slower". The building scene's TifaClient drained 0.03 a tick standing and
// 0.07 more walking (Quest 7): a full battery lasted about 800 of her ticks,
// under three minutes. BatteryFiveTimesSlower sets the scene's battery to a
// fifth of that (0.006 and 0.014; the charge on the dock as it was, 0.5 a
// tick) and saves the scene, in the editor itself, so it works with the
// editor open: run-request.txt beside Assets with
// TifaSceneSettings.BatteryFiveTimesSlower (or the menu Tifa > Set the
// building's battery). It writes scene-settings.txt beside Assets: what the
// scene said before and says now, or why nothing was changed (Play mode,
// changes in the scene not saved yet). Running it again changes nothing.
// The text world's copy of the building says the same (sim/scenarios.cpp,
// building_battery).
//
// 21 November 2026 (evening), the user: "make her sleep take longer, like 8
// mins to charge, so she has time to get a lot of those sleep things done".
// The charge on the dock is 0.035 a tick since (it was 0.5: from the 16% she
// docks at, about 166 ticks, 33 s; now about 2,400 ticks, 8 minutes). The
// build script of q33 set the scene's value; running this again keeps it.
//
// Goes in Assets/Tifa/Editor/.
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

public static class TifaSceneSettings
{
    public const float DrainIdle = 0.006f, DrainMove = 0.014f, ChargeRate = 0.035f;
    const string ScenePath = "Assets/Scenes/TifaBuilding.unity", ResultFile = "scene-settings.txt";

    [MenuItem("Tifa/Set the building's battery (five times slower than Quest 7)")]
    static void BatteryFiveTimesSlower()
    {
        string result;
        try { result = SetBattery(); }
        catch (System.Exception e) { result = "Failed: " + e.Message; }
        File.WriteAllText(Path.Combine(Path.GetDirectoryName(Application.dataPath), ResultFile), result + "\n");
        Debug.Log("Tifa: " + result);
    }

    static string Says(SerializedObject so) => string.Format(CultureInfo.InvariantCulture,
        "drainIdle {0}, drainMove {1}, chargeRate {2}", so.FindProperty("drainIdle").floatValue,
        so.FindProperty("drainMove").floatValue, so.FindProperty("chargeRate").floatValue);

    static string SetBattery()
    {
        if (EditorApplication.isPlayingOrWillChangePlaymode) return "Refused: the editor is in Play mode (stop it first): nothing changed.";
        Scene scene = default;
        bool open = false;
        for (int i = 0; i < SceneManager.sceneCount; ++i)
        {
            Scene s = SceneManager.GetSceneAt(i);
            if (s.path == ScenePath && s.isLoaded) { scene = s; open = true; }
        }
        if (open && scene.isDirty)
            return "Refused: " + ScenePath + " has changes in the editor that are not saved (save or drop them first): nothing changed.";
        bool openedHere = false;
        if (!open)
        {
            scene = EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Additive);
            openedHere = true;
        }
        try
        {
            var clients = new List<TifaClient>();
            foreach (GameObject go in scene.GetRootGameObjects()) clients.AddRange(go.GetComponentsInChildren<TifaClient>(true));
            if (clients.Count != 1) return "Refused: " + clients.Count + " TifaClients in " + ScenePath + " (one expected): nothing changed.";
            var so = new SerializedObject(clients[0]);
            string before = Says(so);
            so.FindProperty("drainIdle").floatValue = DrainIdle;
            so.FindProperty("drainMove").floatValue = DrainMove;
            so.FindProperty("chargeRate").floatValue = ChargeRate;
            if (!so.ApplyModifiedPropertiesWithoutUndo()) return "Already so: " + ScenePath + " says " + before + ": nothing to save.";
            EditorSceneManager.MarkSceneDirty(scene);
            bool saved = EditorSceneManager.SaveScene(scene);
            so.Update();
            return (saved ? "Saved " : "NOT saved ") + ScenePath + " at " + System.DateTime.Now.ToString("u") + ": before " + before + "; now " + Says(so) + ".";
        }
        finally
        {
            if (openedHere) EditorSceneManager.CloseScene(scene, true);
        }
    }
}
