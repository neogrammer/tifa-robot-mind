// You, in Tifa's world (Tifa on the Quest, phase 1). Put it on the Player
// object next to TifaVrRig. Two ways of being there, swapped with the A
// button (right controller):
//
//   Ghost: fly anywhere with the sticks (left: forward, back and sideways
//          along where you look; right: up and down, and smooth turns),
//          through walls, at any height. Nothing of you is in the scene:
//          she cannot see you. For watching.
//   Person: walk at your real height with a body she can see: a capsule and
//          a head at the headset, a face on the front, and a TifaEntity with
//          isPerson, so to her you are someone (named by the face tag below;
//          a stranger until she learns otherwise). Walls stop you; smooth
//          turns; the left stick walks along where you look.
//
// The body she sees is built here at start (no prefab to make), coloured
// bodyColor, and reported with the qualities below. TifaClient's entity list
// picks it up when it is enabled, so in ghost mode the TifaEntity is
// switched off and the body hidden.
using UnityEngine;
using UnityEngine.AI;

[RequireComponent(typeof(TifaVrRig))]
public class TifaVrPlayer : MonoBehaviour
{
    public enum Mode { Ghost, Person }

    [Tooltip("How you start: a ghost she cannot see, or a person in the room.")]
    public Mode startMode = Mode.Ghost;
    [Tooltip("Read-only: the mode now.")]
    public Mode mode;

    [Header("Moving")]
    public float flySpeed = 3f;      // metres a second, ghost
    public float walkSpeed = 1.4f;   // metres a second, person
    [Tooltip("Turn smoothly with the right stick (the user's preference); untick for snap turns.")]
    public bool smoothTurn = true;
    public float turnDegreesPerSecond = 90f;
    public float snapTurnDegrees = 45f;
    public float bodyRadius = 0.25f;

    [Header("The body she sees (person mode)")]
    [Tooltip("The face tag the mind names you by (Jo's is jo). Lower case; she says it with a capital.")]
    public string faceName = "visitor";
    public Color bodyColor = new Color(0.2f, 0.6f, 0.3f);
    [Tooltip("What her eyes would read as your colour (a TifaEntity quality).")]
    public string colorTag = "green";
    [Tooltip("A photo for the face on the front of your head (optional; a plain face otherwise).")]
    public Texture2D facePhoto;
    [Tooltip("What you say when she offers help: yes | no | not now.")]
    public string replyToOffers = "not now";

    /// Fired when the mode changes (the panel shows it).
    public event System.Action<Mode> OnModeChanged;

    /// You as she can see you (Tifa on the Quest 5, for who said what you
    /// say into the headset): your body's TifaEntity as a person, null as a
    /// ghost.
    public TifaEntity Body => mode == Mode.Person && entity != null && entity.enabled ? entity : null;
    /// Where your head is in the world: a ghost's voice comes from there.
    public Vector3 HeadPosition => rig != null && rig.head != null ? rig.head.transform.position : transform.position + Vector3.up * 1.6f;

    TifaVrRig rig;
    CharacterController body;
    NavMeshObstacle obstacle;   // so her NavMeshAgent walks round you, not through you
    GameObject avatar;          // the capsule, the head and the face
    Transform avatarHead;
    TifaEntity entity;
    Renderer[] avatarRenderers = new Renderer[0];
    float fallSpeed;
    bool turnReady = true;

    void Start()
    {
        rig = GetComponent<TifaVrRig>();
        body = GetComponent<CharacterController>();
        if (body == null) body = gameObject.AddComponent<CharacterController>();
        body.radius = bodyRadius;
        body.height = 1.7f;
        body.center = new Vector3(0f, 0.85f, 0f);
        body.stepOffset = 0.3f;
        body.skinWidth = 0.02f;
        body.minMoveDistance = 0f;
        obstacle = GetComponent<NavMeshObstacle>();
        if (obstacle == null) obstacle = gameObject.AddComponent<NavMeshObstacle>();
        obstacle.shape = NavMeshObstacleShape.Capsule;
        obstacle.radius = bodyRadius + 0.1f;
        obstacle.height = 1.8f;
        obstacle.carving = true;
        obstacle.carveOnlyStationary = false;
        BuildAvatar();
        SetMode(startMode, true);
    }

    void BuildAvatar()
    {
        avatar = new GameObject("Avatar");
        avatar.transform.SetParent(transform, false);
        var torso = GameObject.CreatePrimitive(PrimitiveType.Capsule);
        torso.name = "Body";
        Destroy(torso.GetComponent<Collider>());  // the CharacterController is the collider
        torso.transform.SetParent(avatar.transform, false);
        torso.transform.localScale = new Vector3(0.4f, 0.6f, 0.4f);  // 1.2 m tall capsule, below the head
        torso.transform.localPosition = new Vector3(0f, 0.75f, 0f);
        var headObj = GameObject.CreatePrimitive(PrimitiveType.Sphere);
        headObj.name = "Head";
        Destroy(headObj.GetComponent<Collider>());
        headObj.transform.SetParent(avatar.transform, false);
        headObj.transform.localScale = Vector3.one * 0.24f;
        avatarHead = headObj.transform;
        var face = GameObject.CreatePrimitive(PrimitiveType.Quad);
        face.name = "Face";
        Destroy(face.GetComponent<Collider>());
        face.transform.SetParent(avatarHead, false);
        face.transform.localPosition = new Vector3(0f, 0f, 0.51f);
        // A Quad shows its front toward -Z: turned round so the face shows
        // outward, to her, and its back (culled) is what your own eyes
        // would see (the first headset run had it the other way: a plate
        // 12 cm in front of your eyes).
        face.transform.localRotation = Quaternion.Euler(0f, 180f, 0f);
        face.transform.localScale = new Vector3(0.7f, 0.7f, 1f);
        var shader = Shader.Find("Universal Render Pipeline/Lit") ?? Shader.Find("Standard");
        var bodyMat = new Material(shader) { color = bodyColor };
        torso.GetComponent<Renderer>().sharedMaterial = bodyMat;
        headObj.GetComponent<Renderer>().sharedMaterial = bodyMat;
        var faceMat = new Material(shader) { color = facePhoto != null ? Color.white : new Color(0.95f, 0.8f, 0.7f) };
        if (facePhoto != null) faceMat.mainTexture = facePhoto;
        face.GetComponent<Renderer>().sharedMaterial = faceMat;
        avatarRenderers = avatar.GetComponentsInChildren<Renderer>();
        // What she sees of you: a person, this face, this colour, about a
        // person's size, standing normally.
        entity = avatar.AddComponent<TifaEntity>();
        entity.isPerson = true;
        entity.state = "normal";
        entity.replyToOffers = replyToOffers;
        entity.tags.Add(new TifaEntity.QualityTag { key = "kind", tag = "person", confidence = 1f });
        entity.tags.Add(new TifaEntity.QualityTag { key = "face", tag = faceName, confidence = 1f });
        entity.tags.Add(new TifaEntity.QualityTag { key = "shape", tag = "upright", confidence = 1f });
        entity.tags.Add(new TifaEntity.QualityTag { key = "color", tag = colorTag, confidence = 1f });
        entity.numbers.Add(new TifaEntity.QualityNum { key = "size", value = 0.9f, confidence = 1f });
        avatar.name = char.ToUpperInvariant(faceName[0]) + faceName.Substring(1);
    }

    public void SetMode(Mode m, bool force = false)
    {
        if (!force && m == mode) return;
        mode = m;
        bool person = mode == Mode.Person;
        body.enabled = person;
        if (obstacle != null) obstacle.enabled = person;
        if (entity != null) entity.enabled = person;
        foreach (var r in avatarRenderers) r.enabled = person;
        if (person)
        {
            // Down to the floor, feet under the head.
            var p = transform.position;
            if (Physics.Raycast(p + Vector3.up * 0.5f, Vector3.down, out var hit, 50f)) p.y = hit.point.y;
            else p.y = 0f;
            transform.position = p;
            fallSpeed = 0f;
        }
        OnModeChanged?.Invoke(mode);
    }

    void Update()
    {
        if (rig.Pressed(TifaVrRig.Button.A)) SetMode(mode == Mode.Ghost ? Mode.Person : Mode.Ghost);
        SnapTurn();
        if (mode == Mode.Ghost) Fly();
        else Walk();
        PlaceAvatar();
    }

    void SnapTurn()
    {
        float x = rig.RightStick.x;
        // Turn about the head, not the floor origin, so the view stays put.
        var pivot = rig.head != null ? rig.head.transform.position : transform.position;
        if (smoothTurn)
        {
            if (Mathf.Abs(x) < 0.2f) return;
            transform.RotateAround(pivot, Vector3.up, x * turnDegreesPerSecond * Time.deltaTime);
            return;
        }
        if (Mathf.Abs(x) < 0.6f) { turnReady = true; return; }
        if (!turnReady) return;
        turnReady = false;
        transform.RotateAround(pivot, Vector3.up, Mathf.Sign(x) * snapTurnDegrees);
    }

    Vector3 Along(Vector2 stick)
    {
        // The stick along the head's yaw: forward is where you look, flat.
        var yaw = Quaternion.Euler(0f, rig.HeadYaw, 0f);
        return yaw * new Vector3(stick.x, 0f, stick.y);
    }

    void Fly()
    {
        var move = Along(rig.LeftStick) + Vector3.up * rig.RightStick.y;
        transform.position += move * (flySpeed * Time.deltaTime);
    }

    void Walk()
    {
        // The collider under the head: the head wanders inside the play
        // space, so the body follows it.
        var hl = rig.HeadLocal;
        float h = Mathf.Clamp(hl.y + 0.1f, 1.0f, 2.3f);
        body.height = h;
        body.center = new Vector3(hl.x, h * 0.5f, hl.z);
        obstacle.center = body.center;
        obstacle.height = h;
        var move = Along(rig.LeftStick) * walkSpeed;
        if (body.isGrounded && fallSpeed < 0f) fallSpeed = -1f;
        fallSpeed += Physics.gravity.y * Time.deltaTime;
        move.y = fallSpeed;
        body.Move(move * Time.deltaTime);
    }

    void PlaceAvatar()
    {
        if (avatar == null || mode != Mode.Person) return;
        // The body stands under the head, facing where the head faces (flat).
        var hl = rig.HeadLocal;
        avatar.transform.localPosition = new Vector3(hl.x, 0f, hl.z);
        avatar.transform.localRotation = Quaternion.Euler(0f, rig.head != null ? rig.head.transform.localEulerAngles.y : 0f, 0f);
        avatarHead.localPosition = new Vector3(0f, Mathf.Max(0.3f, hl.y), 0f);
        // The torso reaches up to just under the head, whatever your height.
        var torso = avatar.transform.Find("Body");
        if (torso != null)
        {
            float top = Mathf.Max(0.5f, hl.y - 0.15f);
            torso.localScale = new Vector3(0.4f, top * 0.5f, 0.4f);
            torso.localPosition = new Vector3(0f, top * 0.5f, 0f);
        }
    }
}
