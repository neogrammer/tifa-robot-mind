// The VR rig for watching Tifa (Tifa on the Quest, phase 1). Unity's OpenXR
// plugin and UnityEngine.XR only: no XR Interaction Toolkit, no Meta classes,
// so it drops into a project set up the way the user's other Quest projects
// are. Put it on an empty "Player" object with three children: a Camera
// ("Head"), and two empty transforms ("LeftHand", "RightHand"). Each frame
// the head and the hands take the headset's and the controllers' poses,
// relative to this object, which is the floor origin: move this object to
// move the player (TifaVrPlayer does).
//
// The buttons and sticks are read here too (InputDevices), so the other
// scripts ask this one and nothing else touches the controllers:
//   LeftStick, RightStick (Vector2); A/B (right primary/secondary),
//   X/Y (left primary/secondary), grips, triggers, the left menu button.
//   Pressed(button) is true the frame a button goes down.
// Quest 15: the right trigger, held, is the talk button (TifaEars: hold to
// speak); ControllersReport says whether a controller has reported yet.
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.XR;

public class TifaVrRig : MonoBehaviour
{
    [Tooltip("The camera, a child of this object. Its transform follows the headset.")]
    public Camera head;
    [Tooltip("Empty children that follow the controllers.")]
    public Transform leftHand, rightHand;
    [Tooltip("Track from the floor (standing height is real) rather than from the eyes.")]
    public bool floorOrigin = true;
    [Tooltip("Tell Unity not to move the camera itself (the legacy VR path); harmless with the XR plugin, which never does.")]
    public bool disableAutoTracking = true;
    [Tooltip("Read-only: whether a headset is driving the view this frame.")]
    public bool headsetActive;

    public enum Button { A, B, X, Y, LeftGrip, RightGrip, LeftTrigger, RightTrigger, Menu, LeftStickClick, RightStickClick }

    public Vector2 LeftStick { get; private set; }
    public Vector2 RightStick { get; private set; }

    readonly Dictionary<Button, bool> down = new Dictionary<Button, bool>();
    readonly Dictionary<Button, bool> wasDown = new Dictionary<Button, bool>();
    bool originSet;
    // Whether the controllers report, said once in the log (Quest 12, the q19 run: four builds
    // went out with every OpenXR feature off in the project's settings, so no controller ever
    // reported, and nothing in the app or its log said so).
    bool controllersSaid, noControllersSaid;
    float waitedForControllers;

    /// Quest 15: a controller has reported (or there is no headset: the keyboard stands in). Hold to
    /// speak (TifaEars) keeps the microphone open until then, so two sleeping controllers do not
    /// leave you unable to speak to her.
    public bool ControllersReport => controllersSaid || !headsetActive;

    /// Held this frame.
    public bool Held(Button b) => down.TryGetValue(b, out var v) && v;
    /// Went down this frame.
    public bool Pressed(Button b) => Held(b) && !(wasDown.TryGetValue(b, out var w) && w);

    /// The head's yaw (degrees about the vertical), for walking "forward".
    public float HeadYaw => head != null ? head.transform.eulerAngles.y : transform.eulerAngles.y;
    /// Where the head is, in this object's frame (the floor origin).
    public Vector3 HeadLocal => head != null ? head.transform.localPosition : Vector3.zero;

    void Start()
    {
        if (head == null) head = GetComponentInChildren<Camera>();
        if (head != null && disableAutoTracking) XRDevice.DisableAutoXRCameraTracking(head, true);
        Application.onBeforeRender += Track;
    }

    void OnDestroy() { Application.onBeforeRender -= Track; }

    void Update()
    {
        if (!originSet) SetOrigin();
        Track();
        ReadControllers();
    }

    void SetOrigin()
    {
        var subsystems = new List<XRInputSubsystem>();
        SubsystemManager.GetSubsystems(subsystems);
        foreach (var s in subsystems)
        {
            if (!s.running) continue;
            originSet = s.TrySetTrackingOriginMode(floorOrigin ? TrackingOriginModeFlags.Floor : TrackingOriginModeFlags.Device) || originSet;
        }
    }

    static bool Pose(XRNode node, out Vector3 p, out Quaternion q)
    {
        p = Vector3.zero;
        q = Quaternion.identity;
        var d = InputDevices.GetDeviceAtXRNode(node);
        if (!d.isValid) return false;
        bool ok = d.TryGetFeatureValue(CommonUsages.devicePosition, out p);
        ok &= d.TryGetFeatureValue(CommonUsages.deviceRotation, out q);
        return ok;
    }

    void Track()
    {
        headsetActive = XRSettings.isDeviceActive;
        if (head != null && Pose(XRNode.CenterEye, out var hp, out var hq))
        {
            head.transform.localPosition = hp;
            head.transform.localRotation = hq;
        }
        if (leftHand != null && Pose(XRNode.LeftHand, out var lp, out var lq))
        {
            leftHand.localPosition = lp;
            leftHand.localRotation = lq;
        }
        if (rightHand != null && Pose(XRNode.RightHand, out var rp, out var rq))
        {
            rightHand.localPosition = rp;
            rightHand.localRotation = rq;
        }
    }

    void ReadControllers()
    {
        foreach (var kv in down) wasDown[kv.Key] = kv.Value;
        var left = InputDevices.GetDeviceAtXRNode(XRNode.LeftHand);
        var right = InputDevices.GetDeviceAtXRNode(XRNode.RightHand);
        NoteControllers(left, right);
        LeftStick = Axis(left);
        RightStick = Axis(right);
        down[Button.X] = Pressed(left, CommonUsages.primaryButton);
        down[Button.Y] = Pressed(left, CommonUsages.secondaryButton);
        down[Button.A] = Pressed(right, CommonUsages.primaryButton);
        down[Button.B] = Pressed(right, CommonUsages.secondaryButton);
        down[Button.LeftGrip] = Pressed(left, CommonUsages.gripButton);
        down[Button.RightGrip] = Pressed(right, CommonUsages.gripButton);
        down[Button.LeftTrigger] = Pressed(left, CommonUsages.triggerButton);
        down[Button.RightTrigger] = Pressed(right, CommonUsages.triggerButton);
        down[Button.Menu] = Pressed(left, CommonUsages.menuButton);
        down[Button.LeftStickClick] = Pressed(left, CommonUsages.primary2DAxisClick);
        down[Button.RightStickClick] = Pressed(right, CommonUsages.primary2DAxisClick);
        // In the Editor without a headset: the keyboard stands in, so the
        // scene can be walked at the desk (WASD the left stick, arrows the right,
        // Tab A, Q B, E X, R Y). Through the Input System package where that is
        // the project's input (Project Settings > Player > Active Input Handling:
        // Input System Package (New), the user's since 12 November: Unity 6.3
        // marks the old Input Manager for removal), else through the old Input
        // Manager. The headset's controllers are read above through
        // UnityEngine.XR.InputDevices, which neither setting touches.
#if ENABLE_INPUT_SYSTEM
        var keys = UnityEngine.InputSystem.Keyboard.current;
        if (!headsetActive && keys != null)
        {
            LeftStick = new Vector2((keys.dKey.isPressed ? 1 : 0) - (keys.aKey.isPressed ? 1 : 0), (keys.wKey.isPressed ? 1 : 0) - (keys.sKey.isPressed ? 1 : 0));
            RightStick = new Vector2((keys.rightArrowKey.isPressed ? 1 : 0) - (keys.leftArrowKey.isPressed ? 1 : 0), (keys.upArrowKey.isPressed ? 1 : 0) - (keys.downArrowKey.isPressed ? 1 : 0));
            down[Button.A] = keys.tabKey.isPressed;
            down[Button.B] = keys.qKey.isPressed;
            down[Button.X] = keys.eKey.isPressed;
            down[Button.Y] = keys.rKey.isPressed;
            down[Button.LeftGrip] = keys.leftShiftKey.isPressed;
            down[Button.LeftTrigger] = keys.leftCtrlKey.isPressed;
            down[Button.RightTrigger] = keys.spaceKey.isPressed;  // Quest 15: hold to speak
            down[Button.RightGrip] = keys.gKey.isPressed;         // (the phrase board's next line)
        }
#elif ENABLE_LEGACY_INPUT_MANAGER
        if (!headsetActive)
        {
            LeftStick = new Vector2((Input.GetKey(KeyCode.D) ? 1 : 0) - (Input.GetKey(KeyCode.A) ? 1 : 0), (Input.GetKey(KeyCode.W) ? 1 : 0) - (Input.GetKey(KeyCode.S) ? 1 : 0));
            RightStick = new Vector2((Input.GetKey(KeyCode.RightArrow) ? 1 : 0) - (Input.GetKey(KeyCode.LeftArrow) ? 1 : 0), (Input.GetKey(KeyCode.UpArrow) ? 1 : 0) - (Input.GetKey(KeyCode.DownArrow) ? 1 : 0));
            down[Button.A] = Input.GetKey(KeyCode.Tab);
            down[Button.B] = Input.GetKey(KeyCode.Q);
            down[Button.X] = Input.GetKey(KeyCode.E);
            down[Button.Y] = Input.GetKey(KeyCode.R);
            down[Button.LeftGrip] = Input.GetKey(KeyCode.LeftShift);
            down[Button.LeftTrigger] = Input.GetKey(KeyCode.LeftControl);
            down[Button.RightTrigger] = Input.GetKey(KeyCode.Space);  // Quest 15: hold to speak
            down[Button.RightGrip] = Input.GetKey(KeyCode.G);         // (the phrase board's next line)
        }
#endif
    }

    // Says once that the controllers report, or, after ten seconds in the headset with neither
    // reporting, that they do not and the two things it can be.
    void NoteControllers(InputDevice left, InputDevice right)
    {
        if (controllersSaid || !headsetActive) return;
        if (left.isValid || right.isValid)
        {
            controllersSaid = true;
            Debug.Log($"Tifa VR: the controllers report (left: {(left.isValid ? left.name : "not yet")}; right: {(right.isValid ? right.name : "not yet")})" +
                      (noControllersSaid ? $", {waitedForControllers:F0} s after the headset started" : ""));
            return;
        }
        waitedForControllers += Time.unscaledDeltaTime;
        if (!noControllersSaid && waitedForControllers > 10f)
        {
            noControllersSaid = true;
            Debug.LogWarning("Tifa VR: no controller has reported in the first 10 s. Either both are asleep (pick one up), or this build went out with no Touch controller profile " +
                             "in the project's OpenXR settings: the log's \"Action Sets\" line says which (\"No action sets registered\" is the second)");
        }
    }

    static Vector2 Axis(InputDevice d)
    {
        if (!d.isValid || !d.TryGetFeatureValue(CommonUsages.primary2DAxis, out var v)) return Vector2.zero;
        return v.magnitude < 0.15f ? Vector2.zero : v;  // the stick's dead zone
    }

    static bool Pressed(InputDevice d, InputFeatureUsage<bool> usage) => d.isValid && d.TryGetFeatureValue(usage, out var b) && b;
}
