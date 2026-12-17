// A plain text panel in the world (Tifa on the Quest, phase 1): a Canvas in
// world space with a dark backing and one Text, built in code so the scene
// needs no prefab and no TextMeshPro set-up. Used by the thought bubble over
// her head and the panel on your wrist.
using UnityEngine;
using UnityEngine.UI;

public static class TifaVrUi
{
    public class Panel
    {
        public GameObject root;
        public Canvas canvas;
        public Image backing;
        public Text text;
        public void Show(bool on) { if (root != null && root.activeSelf != on) root.SetActive(on); }
    }

    /// A panel widthMeters by heightMeters, facing +Z of its own transform
    /// (so the parent decides where it hangs). 1 canvas unit is 1 mm.
    public static Panel Make(Transform parent, string name, float widthMeters, float heightMeters, int fontSize, TextAnchor anchor = TextAnchor.UpperLeft)
    {
        var p = new Panel();
        p.root = new GameObject(name);
        p.root.transform.SetParent(parent, false);
        p.canvas = p.root.AddComponent<Canvas>();
        p.canvas.renderMode = RenderMode.WorldSpace;
        var rt = p.root.GetComponent<RectTransform>();
        rt.sizeDelta = new Vector2(widthMeters * 1000f, heightMeters * 1000f);
        rt.localScale = Vector3.one * 0.001f;
        p.root.AddComponent<CanvasScaler>().dynamicPixelsPerUnit = 2f;

        var back = new GameObject("Backing");
        back.transform.SetParent(p.root.transform, false);
        p.backing = back.AddComponent<Image>();
        p.backing.color = new Color(0.05f, 0.06f, 0.08f, 0.82f);
        var brt = back.GetComponent<RectTransform>();
        brt.anchorMin = Vector2.zero;
        brt.anchorMax = Vector2.one;
        brt.offsetMin = Vector2.zero;
        brt.offsetMax = Vector2.zero;

        var t = new GameObject("Text");
        t.transform.SetParent(p.root.transform, false);
        p.text = t.AddComponent<Text>();
        p.text.font = BuiltInFont();
        p.text.fontSize = fontSize;
        p.text.color = new Color(0.95f, 0.95f, 0.92f);
        p.text.alignment = anchor;
        p.text.horizontalOverflow = HorizontalWrapMode.Wrap;
        p.text.verticalOverflow = VerticalWrapMode.Truncate;
        p.text.supportRichText = true;
        var trt = t.GetComponent<RectTransform>();
        trt.anchorMin = Vector2.zero;
        trt.anchorMax = Vector2.one;
        trt.offsetMin = new Vector2(14f, 10f);
        trt.offsetMax = new Vector2(-14f, -10f);
        return p;
    }

    static Font cached;
    /// The font the panels use: TifaFont.ttf from a Resources folder in the
    /// project (bridge/unity/Resources/TifaFont.ttf, Lato under the OFL; a
    /// Resources folder is always in the build), else Unity's built-in font
    /// (stripped from a build when nothing in a scene uses it: the first
    /// headset run showed blank panels), else a font of the OS.
    public static Font BuiltInFont()
    {
        if (cached != null) return cached;
        cached = Resources.Load<Font>("TifaFont");
        if (cached == null)
        {
            try { cached = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf"); }
            catch (System.Exception) { cached = null; }
        }
        if (cached == null) cached = Font.CreateDynamicFontFromOSFont(new[] { "Roboto", "Arial", "DejaVu Sans" }, 16);
        if (cached == null) Debug.LogWarning("Tifa: no font for the panels (put TifaFont.ttf in a Resources folder)");
        return cached;
    }

    /// Turn a transform to face the camera (flat: no tilt), so text reads.
    public static void FaceCamera(Transform t, Camera cam, bool flat = true)
    {
        if (cam == null) return;
        var to = t.position - cam.transform.position;
        if (flat) to.y = 0f;
        if (to.sqrMagnitude < 1e-6f) return;
        t.rotation = Quaternion.LookRotation(to.normalized, Vector3.up);
    }
}
