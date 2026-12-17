// Tifa > Make the building scene (Tifa on the Quest 4): a copy of the
// two-room scene (Assets/Scenes/SampleScene.unity) as
// Assets/Scenes/TifaBuilding.unity, with the two rooms' walls, floor and
// things taken out of the copy, a Building object (TifaBuilding) that makes
// the building when the scene starts, Tifa's body set for it (she works out
// her rooms herself, the building's extent), and the new scene first in the
// build list (the two-room scene kept, unticked). Running it again only
// wires the copy again. The two-room scene itself is not changed.
//
// Goes in Assets/Tifa/Editor/.
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

public static class TifaBuildingSetup
{
    const string Source = "Assets/Scenes/SampleScene.unity";
    const string Target = "Assets/Scenes/TifaBuilding.unity";
    static readonly string[] TwoRoomThings = { "WallCube A", "WallCube B", "Floor", "Noise cube", "Cool box", "Ball", "Twin A", "Twin B", "Stove", "Jo", "Sam", "Pat" };

    [MenuItem("Tifa/Make the building scene")]
    public static void Make()
    {
        var active = EditorSceneManager.GetActiveScene();
        if (active.isDirty)
        {
            EditorSceneManager.SaveScene(active);
            Debug.Log("Tifa building set-up: saved " + active.path + " first");
        }
        if (!File.Exists(Target))
        {
            if (!AssetDatabase.CopyAsset(Source, Target)) { Debug.LogError("Tifa building set-up: could not copy " + Source); return; }
            Debug.Log("Tifa building set-up: copied " + Source + " to " + Target);
        }
        var scene = EditorSceneManager.OpenScene(Target, OpenSceneMode.Single);
        GameObject tifa = null, player = null, dock = null, building = null;
        int removed = 0;
        foreach (var go in scene.GetRootGameObjects())
        {
            if (System.Array.IndexOf(TwoRoomThings, go.name) >= 0) { Object.DestroyImmediate(go); removed++; continue; }
            if (go.name == "Tifa") tifa = go;
            else if (go.name == "Player") player = go;
            else if (go.name == "Dock") dock = go;
            else if (go.name == "Building") building = go;
        }
        if (tifa == null) { Debug.LogError("Tifa building set-up: no root object named Tifa in " + Target); return; }
        if (building == null) building = new GameObject("Building");
        var b = building.GetComponent<TifaBuilding>();
        if (b == null) b = building.AddComponent<TifaBuilding>();
        b.tifa = tifa.transform;
        b.player = player != null ? player.transform : null;
        b.dock = dock != null ? dock.transform : null;
        Renderer look = dock != null ? dock.GetComponent<Renderer>() : null;
        if (look == null) look = tifa.GetComponentInChildren<Renderer>();
        b.baseMaterial = look != null ? look.sharedMaterial : null;
        EditorUtility.SetDirty(b);

        var client = tifa.GetComponent<TifaClient>();
        if (client != null)
        {
            client.sendPlace = false;  // she works out her rooms herself (a body cannot be told its room)
            client.extentXMin = 0f; client.extentXMax = 40f;
            client.extentYMin = 0f; client.extentYMax = 24f;
            client.freshMemory = false;  // TifaBuilding starts her fresh once, the first time
            EditorUtility.SetDirty(client);
        }
        EditorSceneManager.MarkSceneDirty(scene);
        EditorSceneManager.SaveScene(scene);

        EditorBuildSettings.scenes = new[]
        {
            new EditorBuildSettingsScene(Target, true),
            new EditorBuildSettingsScene(Source, false),
        };
        AssetDatabase.SaveAssets();  // writes the build list to ProjectSettings now, not only when Unity closes
        Debug.Log($"Tifa building set-up: done. {Target} has the Building (base material {(b.baseMaterial != null ? b.baseMaterial.name : "none")}), {removed} two-room objects taken out of the copy, Tifa's body set (rooms her own, extent 40 by 24), and it is first in the build list.");
    }
}
