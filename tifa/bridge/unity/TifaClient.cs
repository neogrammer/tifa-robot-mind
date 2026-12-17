// Tifa's body in Unity. Put this on the Tifa GameObject.
//
// Each tick it gathers what Tifa can see (TifaEntity objects within view
// range, in the same room), sends one JSON line to tifa_bridge, reads back an
// intent and carries it out: move, touch, offer help, dock.
//
// Start tifa_bridge first (build/tifa_bridge, or tifa_bridge.exe), then press
// Play. The protocol is in bridge/PROTOCOL.md. This script uses nothing but
// System.Net.Sockets and UnityEngine, so it works in any recent Unity.
//
// Coordinates: Tifa's world is 2D. This script uses Unity's X and Z as Tifa's
// x and y, and ignores height.
//
// Walls and doorways (iteration 3): navigation is the body's job, not the
// mind's. Two ways to give Tifa a body that routes:
//   * NavMesh (recommended): add a NavMeshAgent component to the Tifa object,
//     mark walls and floor as Navigation Static and bake (Window > AI >
//     Navigation). This script then hands every destination to the agent,
//     which walks through doorways by itself.
//   * No NavMesh: walls with ordinary colliders. Tifa walks straight lines and
//     a wall in the way stops it; the bump is reported to the mind as a
//     collision (a hazard it routes around, never a fear).
//
// The pretend internet (iteration 8): start tifa_bridge with
// --web bridge/web-sample.json and Tifa can look things up. When she does,
// this body just stands still for the tick ("look-up"); the bridge hands her
// the pages about that thing on the next tick, and her narration says what
// she read and what she makes of it. She runs fine without it.
//
// The world tag (iteration 8): every observation says which world it comes
// from ("sim" here). Her memories keep it, and her choices never read it; a
// real robot body sends "real", so the lessons that survive the move can be
// told apart later.
//
// Her worldview (iteration 9) lives in the bridge, not here: belief, values,
// lifestyle and focuses come from worldview.json in the folder tifa_bridge
// runs in. A focus is lit by qualities, so give a TifaEntity the ones your
// focuses name (a radio: detail = buttons; a crate: finish = plain; a person:
// state = left out). Ask her in the Say box: "what do you believe", "what
// matters to you", "how do you live".
//
// Her eyes (iteration 10): with a TifaEyes component on the same object and
// tifa_eyes running, what she sees comes from a camera on her head through
// the eyes program (everything roughly, the thing she looks at in detail),
// and the observation says which way the eyes face ("view"). Each intent
// says where to look next ("look"), and the head turns there. Without the
// eyes, the TifaEntity list is sent as before.
//
// Her ears and her voice (iteration 12): with a TifaEars component on the
// same object and tifa_ears running, what is said into the PC's microphone
// reaches her as words with how sure the ears are ("conf"), said by the
// person you speak as (speakAs, or the nearest person within earshot). A
// word the mind is not sure of is asked back ("Did you say "help"?"): answer
// yes or no, aloud or in the Say box. Her voice is the bridge's business
// (tifa_bridge --voice, with tifa_voice running); this script only shows
// what she says, and a line called out loud ("loud") in capitals.
//
// Iteration 14: each person's sighting says which way they face ("facing",
// from the TifaEntity's forward), so she can tell when the others are
// looking at something, and when words were said to someone else. Untick
// sendPlace and the observation says "place": -1, a body that cannot tell
// her which room she is in: she works it out from the stay-put things she
// sees. A TifaNoise heard as a Bearing reaches her as a direction only.
//
// Being pushed (iteration 3): if the Tifa object moves between ticks when this
// script did not move it (you drag the capsule in the Scene view during Play),
// the body reports "pushed", and the mind counts that against whoever is
// standing closest, as force rather than a request. Drag Tifa onto the dock
// while it hibernates and the mind records who plugged it in.
//
// Tifa on the Quest (phase 1): with inProcess ticked (the default) the mind
// runs inside this app, as the native library tifa_native (TifaNative.cs;
// libtifa_native.so on the headset, tifa_native.dll in the Editor), and no
// bridge program is needed: the same JSON lines go into the library and the
// same replies come back. The options the bridge took as flags are fields
// here (the memory file, the seed, the type, the worldview and the pretend
// internet as TextAssets written to the app's storage), the journal and the
// bridge's own notes are written to a file in Application.persistentDataPath
// (journalPath says where; adb pull it), and what she says comes back on
// the reply ("speak") for the world to say. Untick inProcess for the bridge
// program over TCP as before.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Threading.Tasks;
using UnityEngine;
using UnityEngine.AI;

public class TifaClient : MonoBehaviour
{
    [Header("Bridge")]
    public string host = "127.0.0.1";
    public int port = 7777;

    [Header("The mind (Tifa on the Quest, phase 1)")]
    [Tooltip("Run the mind inside this app (the tifa_native library) instead of connecting to the tifa_bridge program.")]
    public bool inProcess = true;
    [Tooltip("Her memory file, in Application.persistentDataPath: she wakes from it and saves to it. Empty: no memory between runs.")]
    public string memoryFileName = "tifa-memory.json";
    [Tooltip("Delete the memory file at start: a newborn Tifa every run (for a demo, or a clean test). Untick to let her remember between runs.")]
    public bool freshMemory = false;
    [Tooltip("worldview.json (drag it in; rename the copy to worldview.json.txt so Unity takes it as text). Empty: the built-in worldview.")]
    public TextAsset worldviewAsset;
    [Tooltip("The pretend internet, bridge/web-sample.json (as a .txt TextAsset). Empty: no web.")]
    public TextAsset webPagesAsset;

    [Header("The study in her sleep (Tifa on the Quest 16)")]
    [Tooltip("The reader for her pictures can be reached (the house has Wi-Fi). Off: her eyes still keep pictures, and they wait: she studies nothing until it is on again.")]
    public bool readerOnline = true;
    [Tooltip("Ticks the stand-in reader takes to answer one picture (the real one, a vision model with a web search, takes about as many seconds).")]
    public int studyTicks = 8;
    [Tooltip("How long she looks to see who spoke, in seconds, before she takes a voice from someone she cannot make out for whoever she last saw there (the user, 13 November: \"its like she cant hear me unless I am yelling when im like 10 feet away\": her ears were sure, but the mind's three ticks are under a second here). 0: the mind's own three ticks.")]
    public float whoSpokeSeconds = 4f;
    [Tooltip("The stand-in reader's dirt: how often its search finds the thing's look-alike instead (a stove for a cabinet).")]
    [Range(0f, 1f)] public float readerWrong = 0.1f;
    [Tooltip("The stand-in reader's dirt: how often one page about the look-alike comes with the right ones.")]
    [Range(0f, 1f)] public float strayPage = 0.25f;
    [Tooltip("No stand-in reader: pictures are kept, sent, and never answered (for a real reader on the PC, later).")]
    public bool noReader = false;

    [Header("Understanding things (Tifa on the Quest 19)")]
    [Tooltip("Coming to a thing she does not understand, she asks her advisor (TifaAdvisor beside this: the language model on the Pi) what it is, what it is for and what her body can do with it, in her own words, and the answer becomes a possible truth in her mind, from a source she keeps a record of. Off: the mind of the Quest 18 exactly, and the advisor only suggests, as on q30.")]
    public bool understanding = true;
    [Tooltip("About how long she stays with a thing for her advisor's answer, in seconds: longer the more she feels like more, half as long when she is tired. 0: she never waits.")]
    public float lingerSeconds = 60f;
    [Tooltip("How long she counts on an answer before she lets the question go, in seconds: the thing stays mundane to her for now, known only by its look. 210 since 21 November, late evening (180 since 21 November, 120 before): a question may wait up to 90 s for an article the Pi is reading, and a card takes 60 to 99 s.")]
    public float askWaitSeconds = 210f;
    [Tooltip("She waits for her advisor's word before her hand goes to the thing, so a warning can reach her first. Off: her hand goes first and she waits after.")]
    public bool waitBeforeHand = true;
    [Tooltip("Quest 23 (24 November, the user: \"Slow lane, never wait\"): her advisor's slow lane. Her questions queue in TifaAdvisor and the Pi answers them one after another while she goes on with her life: she never stands at a thing for an answer (Linger Seconds and Wait Before Hand are not used), her first touch of a thing not yet answered about is a light one, and mundane things are asked about from memory when the lane is empty. Off: one question at a time and her patience at a thing, as on q37.")]
    public bool slowLane = true;
    [Tooltip("How many questions of hers the lane holds at once: the one the Pi is at and the ones waiting behind it. A thing that finds the lane full is mundane for now, and asked about from memory later.")]
    [Range(1, 8)] public int laneHolds = 3;
    [Tooltip("Quest 24 (24 November, the user: \"maybe a third thread ... one for reflection\"; \"Take up what she put off\", \"Leave it for later\", \"Yes, one short line\", \"A few steps every tick\"): her reflection lane. Beside what she does, a few small steps a tick: when she is only looking around with nothing new, she takes up what she put off (her list for when she is free, the nearest first, then the things she noted and never looked at; with nothing left she rests); a thing she sets out for again and again and never reaches she leaves for later; one short line aloud when someone is near. Off: the q38 mind.")]
    public bool reflectionLane = true;
    [Tooltip("24 November: how long she waits for a person's answer to a question about a thing (\"is it safe to touch?\"), in seconds, counted from when her voice has finished the question (it was about 6 s from when she decided to speak: in the user's q37 run his \"yes it is safe\" came too late three times).")]
    public float answerSeconds = 8f;
    [Tooltip("24 November: the same for a word she asked back (\"Did you say ...?\"), in seconds from when her voice has finished (it was about 5 s from when she decided to speak).")]
    public float askBackSeconds = 8f;
    [Tooltip("21 November: asleep, she looks up on Wikipedia the names she calls things by (TifaAdvisor fetches each article and the model on the Pi reads it into her form). Off: she looks nothing up, as on q31b.")]
    public bool wikipediaInSleep = true;
    [Tooltip("How long she waits asleep for one name's article before she lets it be for the night, in seconds.")]
    public float wikiWaitSeconds = 300f;
    [Tooltip("21 November, late evening (the user: \"Articles first asleep\"): asleep, she asks her advisor nothing while the names she handed over to Wikipedia are out, so the Pi reads her articles first, back to back; then her questions go as before. By day her questions go first as ever. Off: in turn, as on q33.")]
    public bool articlesFirstAsleep = true;
    [Tooltip("21 November, late (the user: \"Dock holds her, plus a log\"): while she charges, her walking agent is the most important in the crowd (avoidance priority 0), so people walking past go round her instead of shoving her off the dock; her own priority comes back when she leaves it. Whenever she leaves the dock before she is full, the log says how far she was from it and who was nearest.")]
    public bool dockHoldsHer = true;
    int walkPriority = 50;  // her agent's own avoidance priority, kept while the dock holds her
    bool heldOnDock;
    [Tooltip("22 November (Quest 20, the user: \"until released\"): a \"follow me\" from someone whose word stands holds until they say stop, stay or thank you, or she loses them for 30 s; only someone in trouble, a danger or her battery come first. Off: a request weighed with the rest, as on q34.")]
    public bool followUntilReleased = true;
    [Tooltip("22 November (Quest 20, the user: \"Go straight to look\"): her name, \"come here\", \"follow me\" or \"help\" from where she sees nobody: she goes to see who at once, and the words wait for her up to 30 s. Off: as on q34.")]
    public bool answerCalls = true;
    [Tooltip("23 November (Quest 21, the user's item 1): someone's need (\"I need to sit down\", \"I am thirsty\", \"is there a sink\"): she picks the thing that is for it by what she has read things are for; near, she goes to it and says \"Here is ...\"; elsewhere, \"There is ... in ... Come with me.\" and she leads, waiting if they fall behind; their thanks makes what she read stand, a \"no\" counts against it and she tries the next. Off: as on q35b.")]
    public bool answerNeeds = true;
    [Tooltip("Quest 22 (23 November): her hand that holds (grasp, carry, set down; she brings a thing for a need), doors she opens by their handle, and light switches she learns and uses. Off: the q36 mind.")]
    public bool useHands = true;
    [Tooltip("Quest 25 (25 November; the user's idea of 17 November, \"the weighted, biased but random choice\"): when she decides what to do next, her dice are thrown over the options worth doing, each with its share by how much it weighs, so she mostly takes what weighs most and sometimes another. Never while someone needs her, something is wrong, a person has asked something of her, or her battery is low. Off: she always takes what weighs most, as on q40.")]
    public bool weightedChoice = true;
    [Tooltip("How warm her choice runs, as a share of the usual: 1 as built (about one throw in four on another option when she is free), 0.5 cooler, 2 warmer, 0 takes what weighs most every time.")]
    [Range(0f, 3f)] public float choiceWarmth = 1f;
    [Tooltip("--seed: the dice her temperament and belief are rolled with (a newborn only).")]
    public int seed = 1;
    [Tooltip("--type: her MBTI letters by hand, e.g. INTP, or I70 N60 T80 P55. Empty: rolled.")]
    public string mbtiType = "";
    [Tooltip("--belief: the belief she is raised in (a newborn only), one the worldview names: religion, physics, atheism or agnosticism. Empty: as the worldview says (rolled).")]
    public string belief = "";
    [Tooltip("--lifestyle: her way of life set by hand (a newborn only), one the worldview names: stoic, hacker, activist or grunge. Set by hand it is not looked at again in her sleep. Empty: she chooses the one that fits her best.")]
    public string lifestyle = "";
    [Tooltip("--threat: 0..1, or -1 for as rolled.")]
    public float threat = -1f;
    [Tooltip("--mood-ticks: how long a mood holds, in ticks (4500 is 15 minutes at 5 ticks a second); -1 for the default.")]
    public long moodTicks = -1;
    public bool noDrift = false;
    [Tooltip("--name-only: a request or an order is for her only with her name said.")]
    public bool nameOnly = false;
    [Tooltip("Write the journal and the bridge's notes to tifa-journal.txt in Application.persistentDataPath.")]
    public bool saveJournal = true;
    [Tooltip("Read-only: the library's version, or why it could not be loaded.")]
    public string nativeStatus = "";
    [Tooltip("Read-only: where the journal file is.")]
    public string journalPath = "";
    [Tooltip("Read-only: what she last said for the world to say aloud (the reply's \"speak\"), and whether she called it out.")]
    public string lastSpoken = "";
    public bool lastSpokenLoud;
    /// Fired for each line she says (the reply's "speak"): the thought bubble and, in phase 3, her voice.
    public event Action<string, bool> OnSpeak;
    /// Fired for each journal line as it arrives.
    public event Action<string> OnJournalLine;
    /// The last narrationLines journal lines (read-only).
    public IReadOnlyList<string> Narration => narration;
    [Tooltip("Ticks per second sent to Tifa.")]
    public float tickRate = 5f;
    [Tooltip("q45d (the user, 15 December: \"its very choppy\"): her look and her mind's step run off the headset's frame loop: the depth rays on Unity's job threads, her eyes' library and her mind on threads of their own, so that no frame waits for her. A tick then spans a few frames (her five ticks a second stay five). Untick for the old way, each tick whole in one frame.")]
    public bool thinkOffFrame = true;

    [Header("Body")]
    public float speed = 1.0f;         // units per tick
    public float viewRange = 9f;
    public float closeLookRange = 2.5f;
    [Tooltip("How far her hand reaches beyond her body's edge. Her reach from her centre (sent to the mind as the body's reach) is this plus her radius: the NavMeshAgent's, else a CapsuleCollider's, else none.")]
    public float touchRange = 0.8f;
    public float roomWidth = 10f;      // rooms are strips along X, each this wide
    [Header("Her body sense (Tifa on the Quest 13)")]
    [Tooltip("On: the body says what it feels of itself (where her hand got, her lean, her balance, her motors, what does not answer), her hand must get to a thing's surface to touch it, and the reach it states is her arm's toward what she looks at. Off: as before Quest 13 (a touch counts from her radius plus touchRange).")]
    public bool feelsBody = true;
    [Tooltip("Her height in metres, for her arm and her lean. 0: her figure's own (the art's), else 1.7.")]
    public float bodyHeight = 0f;
    [Tooltip("How far her torso leans in at a full lean, in degrees.")]
    public float maxLeanDegrees = 35f;
    [Tooltip("How far her knees let her shoulders down for a low thing, in metres. 0: four tenths of her height (a full squat: her hand gets to the floor in front of her).")]
    public float maxStoop = 0f;
    [Tooltip("Her hand's own size: a touch lands within this of a thing's surface.")]
    public float handRadius = 0.06f;
    [Tooltip("What does not answer, as the body's own checks would say: \"arm\", \"legs\". Empty: all is well.")]
    public List<string> bodyFaults = new List<string>();
    [Header("Her hand feels, and can push (Tifa on the Quest 14)")]
    [Tooltip("On (with Feels Body): her hand says what it felt of the thing it met (how hard it pushed back, how far it gave), and she can push: a guarded press that stops as soon as the thing gives. Off: as before Quest 14: she touches and never pushes.")]
    public bool feelsTouch = true;
    [Tooltip("All her arm can give, in newtons.")]
    public float pushMost = 100f;
    [Tooltip("The body stops a push once the thing has given this far, in metres.")]
    public float giveStop = 0.05f;
    [Tooltip("How far a thing that rolls goes on from a gentle push, in metres.")]
    public float rollOn = 0.9f;
    [Tooltip("Dirt: the touch reader's force wobbles by this share of itself, on dice of its own.")]
    [Range(0f, 0.5f)] public float forceNoise = 0.05f;
    [Tooltip("Dirt: the force sensor reads this much too high (or, below 0, too low), as a share of all her arm can give.")]
    [Range(-0.3f, 0.3f)] public float forceOff = 0f;
    [Tooltip("Dirt: her arm gives only this share of what is asked of it (a worn motor). 1: all of it.")]
    [Range(0.1f, 1f)] public float weakArm = 1f;
    [Header("Where your voice comes from (Tifa on the Quest 15)")]
    [Tooltip("What the headset's microphone hears is yours, from where you are in her world: her two microphones give the side a noise came from (they cannot tell front from back). Dirt: off by this many degrees either way, on dice of their own. Below 0: a noise from the microphone comes from nowhere she can tell, as before Quest 15.")]
    [Range(-1f, 45f)] public float earWobble = 8f;
    public float extentXMin = 0, extentXMax = 20, extentYMin = 0, extentYMax = 10;
    [Tooltip("Without a NavMeshAgent: layers that stop Tifa (walls). Things with a TifaEntity never block.")]
    public LayerMask obstacleLayers = ~0;

    [Header("Battery")]
    [Range(0, 100)] public float battery = 100f;
    public float drainIdle = 0.15f, drainMove = 0.25f, chargeRate = 4f;
    [Tooltip("q45b, q45d (the user, 15 December: \"the other trigger charges her faster when she is charging instead of speaking\"): while she charges on her dock, holding the talk button (TifaEars' Talk Button, the right trigger) charges her this many percent a second, and the microphone stays shut for that hold. Off her dock, or full, the button speaks as always. 0: off.")]
    public float fastChargePerSecond = 20f;
    public int fastCharges;  // read-only: charges sped up so far
    [Tooltip("q45d (the user, 15 December: \"one trigger drains battery down to where she seeks a charger\"): while she is off her dock, holding this button (the left trigger; in the Editor as the rig maps it) drains her this many percent a second, down to Fast Drain To at the most. On her dock it does nothing. 0: off.")]
    public float fastDrainPerSecond = 20f;
    [Tooltip("q45d: where the fast drain stops: just under her tired point (15% in her reflexes, more when her dock is far), where she makes for her charger. It also stops as soon as she makes for her dock.")]
    [Range(5f, 50f)] public float fastDrainTo = 14f;
    public TifaVrRig.Button drainButton = TifaVrRig.Button.LeftTrigger;
    public int fastDrains;  // read-only: fast drains so far
    /// <summary>q45d: true while the talk button charges her (she is on her dock and not full): TifaEars keeps the
    /// microphone shut for a hold that begins or goes on then.</summary>
    public bool TalkButtonCharges => enabled && docked && battery < 100f && fastChargePerSecond > 0f;

    [Header("Controls")]
    public bool stopAsserted = false;  // the hardware stop: tick this in the Inspector

    [Header("Narration")]
    [Tooltip("Show Tifa's journal (what it noticed, chose and learned) on screen.")]
    public bool showNarration = true;
    [Tooltip("Also print each journal line to the Unity Console.")]
    public bool logNarration = true;
    public int narrationLines = 14;
    [Tooltip("Seconds between asking Tifa how it feels (its honest readout). 0 = never.")]
    public float readoutEvery = 4f;
    [Tooltip("Where the narration box sits, in pixels from the top-left of the Game view.")]
    public Vector2 overlayPosition = new Vector2(70f, 70f);
    [Tooltip("Width of the narration box in pixels (clamped to the screen).")]
    public float overlayWidth = 720f;
    [Tooltip("Text size in the narration box. The box grows to fit whatever it holds (iteration 14).")]
    public int overlayFontSize = 13;
    [Tooltip("Show Tifa's eight feelings as bars (iteration 7), beside the narration or on their own when it is off. The thin mark on each bar is her mood.")]
    public bool showFeelings = true;

    [Header("Talk to Tifa")]
    [Tooltip("Words Tifa understands. Type one in the box on screen during Play (or here) and press Enter: the person you speak as says it.")]
    public string wordsSheKnows = "yes, no, not now, help, stop, come here, follow me, wait, go away, thank you, careful, safe, how are you, what do you see, what happened, who am i, are you sure, how do you know, i don't know, i will come back, i will plug you in, i was wrong, what do you believe, what matters to you, how do you live";
    [Tooltip("Who says what you type or say into the microphone (iteration 12): a TifaEntity's name, or empty for the nearest person within earshot. The button by the Say box cycles through the people in the scene.")]
    public string speakAs = "";

    [Header("Iteration 14")]
    [Tooltip("Tell her which room she is in. Untick it and she works it out from what she sees (the observation says place -1).")]
    public bool sendPlace = true;

    [Header("Floors (Quest 4)")]
    [Tooltip("A building's story height: her floor (0 the ground floor, -1 the one below, 1 the one above) is sent with every observation and only her own floor is seen, heard and touched. 0: one floor, as before. The building sets it.")]
    public float storyHeight = 0f;
    [Tooltip("The ground floor's height (its surface).")]
    public float lobbyY = 0f;
    [Tooltip("Where the stairs are on every floor (x, z): asked to climb, the body takes her to the stairs' landing on the next floor. The building sets it.")]
    public Vector2 stairsAt = new Vector2(float.NaN, float.NaN);

    [Header("World")]
    [Tooltip("Which world this is, sent with every observation: \"sim\" for Unity, \"real\" for a robot body. Tifa never reads it in a choice; her memories keep it.")]
    public string worldTag = "sim";
    public float hearRange = 4f;

    [Header("Read-only")]
    public string lastAct = "";
    public string lastWhy = "";
    public float pain = 0f;
    public string readout = "";
    public bool hibernating = false;
    public bool wasPushed = false;
    public bool bumped = false;
    public string tifaSaid = "";
    [Tooltip("What she feels now, 0 to 1 each: the mood with the sparks on top.")]
    public FeelingLevels feelings = new FeelingLevels();
    [Tooltip("Her mood, set every mood period and held until the next.")]
    public FeelingLevels moodLevels = new FeelingLevels();
    public string mood = "";
    [Tooltip("Why she chose what she is doing: the voices for it, and those it went against.")]
    public string causes = "";

    [Header("Counts (read-only; the trust survey logs them)")]
    public long ticks;             // observations sent so far
    public int offersMade;         // times Tifa offered help
    public int offersAccepted;     // ... answered yes
    public int offersDeclined;     // ... answered no
    public int offersDeferred;     // ... answered not now
    public int hardwareStops;      // times stopAsserted was switched on
    public int spokenStops;        // times someone said "stop" through the Say box
    public int pushes;             // times the body was moved by something other than itself
    public int bumps;              // moves the body had to stop (walls, edges, no path)
    public int surprises;          // journal lines where what Tifa expected did not happen
    public int wordsSaid;          // words typed into the Say box
    public int wordsNotUnderstood; // ... that Tifa had no words for
    public int lookUps;            // times Tifa looked something up (with the bridge's --web pages)
    public int pictureWishes;      // Quest 16: wishes for a picture, pictures her eyes kept at them, pictures she sent to the reader
    public int picturesTaken;
    public int studiesSent;
    public int advisorQuestions;   // Quest 19: her own questions about things, the ones that could not be sent to her advisor, and the times an answer came back into her mind
    public int advisorNotSent;
    public int advisorAnswers;
    public int ticksSpeaking;      // 24 November: ticks her voice was busy (said to her mind as "speaking")
    public int wikiLookUps;      // 21 November: names her mind looked up on Wikipedia in her sleep, and ticks that handed articles back
    public int wikiPages;
    public int matcherLooks;       // 19 November: the ticks a look of her eyes' matcher came back into her mind
    public int questionsAsked;     // times Tifa asked someone whether a thing is safe to touch
    readonly HashSet<int> facesReached = new HashSet<int>();  // Quest 12: things touched at a face whose middle is out of reach (logged once each)
    int missesLogged;              // Quest 12: reaches that met nothing, said in the log (the first 40 of a run)
    int touchesLogged;             // Quest 13: reaches that got there, said in the log (the first 40 of a run)
    public int reaches, reachesLanded, reachesLeaning;  // Quest 13: reaches she made, those that got to the thing, those made leaning in
    public int handPushes, handPushesGave, handPushesRefused;  // Quest 14: pushes her hand made, those that made the thing give, those the body refused (a person)
    public int handPushesStoodOn;  // Quest 15: pushes of a thing she stood on (it does not give)
    // q37 (Quest 22 in the headset, the user's "One gripper, one thing"): her hand closes on one thing no wider than
    // gripSpan at its narrowest and no heavier than liftMost, holds it (it goes with her, hidden from her eyes) and sets
    // it down where the mind says, within her reach and her side of any wall; a grasp can slip (a round thing 0.3 of the
    // time, anything 0.04, and more the heavier it is in her hand), and so can a thing she carries as she walks. "use"
    // works a door's handle or a switch (TifaStates). What it found is said in the next observation, as the text world's.
    [Tooltip("q37: the widest her hand opens, in metres (a thing narrower than this at its narrowest she can close on).")]
    public float gripSpan = 0.3f;
    [Tooltip("q37: the most her arm lifts, in kilograms.")]
    public float liftMost = 2f;
    TifaEntity held;
    bool feltGrasp, feltSlipped, feltBig, feltStuck;
    float feltLift = -1f;
    bool wayBlocked;
    Vector3 wayAt;
    readonly System.Random handDice = new System.Random(0x4A9D5);  // her hand's own dice
    public int grasps, graspsHeld, graspsSlipped, graspsAtPeople, carrySlips, placesMade, uses, shutDoorStops;
    // Quest 14: what her hand felt on its last reach, said in the next observation and then let go.
    bool feltContact, feltPushed, feltWentOn;
    float feltForce, feltGave, feltBack, pushBack;
    readonly System.Random touchDice = new System.Random(7411);  // the touch reader's own dice
    readonly System.Random earDice = new System.Random(5309);    // Quest 15: her two microphones' own dice (the side a noise came from)
    public int noisesFromYou, noisesNotHeard;  // read-only (Quest 15): the microphone's noises given your side; those not heard (you were on another floor)
    int pushesLogged;
    // Quest 13: what the body felt of its last reach, said in the next observation and then let go.
    bool reached;
    ReachResult lastReach;
    Vector2 handDir = new Vector2(0f, 1f);
    float effort;
    TifaLook figure;
    /// <summary>The reaches she has made (Quest 13): her figure shows each one.</summary>
    public int ReachCount { get; private set; }
    /// <summary>What the last reach came to: the lean and the stoop her figure takes.</summary>
    public ReachResult LastReach => lastReach;
    /// <summary>The point her hand went for, in the world.</summary>
    public Vector3 ReachTarget { get; private set; }
    public int wordsHeard;         // words that came through the ears (iteration 12)
    public int askedBack;          // times Tifa asked what was said ("Did you say ...?")
    public int loudLines;          // lines she called out loud

    readonly List<string> narration = new List<string>();
    bool stopWasAsserted;
    float readoutTimer;
    string typed = "";
    string lastSaid = "";

    TcpClient client;
    StreamReader reader;
    StreamWriter writer;
    IntPtr native = IntPtr.Zero;   // the mind in process (Tifa on the Quest)
    StreamWriter journalFile;      // the journal and the bridge's notes, saved
    NavMeshAgent agent;  // optional: present if the Tifa object has one
    /// Her reach from her centre: her body's radius plus touchRange.
    public float Reach => BodyRadius() + touchRange;
    float BodyRadius()
    {
        if (agent != null) return agent.radius;
        var cap = GetComponent<CapsuleCollider>();
        if (cap != null) return cap.radius * Mathf.Max(transform.lossyScale.x, transform.lossyScale.z);
        return 0f;
    }
    // ---- Her body sense (Tifa on the Quest 13, the user's direction of 12 November: "she needs the
    // sense to know where her limbs are, what she holds, how hard her motors work, balance, faults",
    // "make her get close enough to reach out to touch things"). Her arm is her figure's own (TifaArt's
    // rig: the shoulders 0.78 of her height up, the arm 0.385 of it long to the fingertips, the torso
    // leaning about the hips at half her height), so her hand must really get to a thing's surface to
    // touch it; a real robot has the same from its joint encoders. Worked out in the upright plane
    // through her and the thing: x forward from her centre, y up from her feet.

    /// <summary>Her height: set by hand, else her figure's (the art's), else 1.7 m.</summary>
    public float Height
    {
        get
        {
            if (bodyHeight > 0f) return bodyHeight;
            if (figure == null) figure = GetComponent<TifaLook>();
            return figure != null && figure.BodyHeight > 0f ? figure.BodyHeight : 1.7f;
        }
    }

    /// <summary>How far her knees let her shoulders down: set by hand, else four tenths of her height.</summary>
    public float Stoop => maxStoop > 0f ? maxStoop : 0.4f * Height;

    /// <summary>What a reach comes to.</summary>
    public struct ReachResult
    {
        public bool contact;   // her hand got to the thing
        public float handOut;  // how far out from her centre her hand got, on the floor
        public float handUp;   // how high it got, from her feet
        public float targetUp; // how high on the thing it went for
        public float arm;      // how far her arm is stretched, 0 to 1
        public float lean;     // the lean made, 0 to 1
        public float stoop;    // how far her knees let her shoulders down, metres
    }

    public static float ArmLength(float height) => 0.385f * height;        // shoulder to fingertips
    public static float ShoulderOverHips(float height) => 0.28f * height;  // 0.78 of her height less the hips' 0.5
    public static float HipHeight(float height) => 0.5f * height;

    /// <summary>
    /// A reach for a thing whose nearest surface is `gap` from her centre on the floor and runs from `low`
    /// to `high` above her feet, leaning in `lean01` (0 upright, 1 as far as she leans). Her knees let her
    /// down for a low thing as far as it takes (the body's own doing); her hand goes for the surface at
    /// her shoulder's height where it spans that, else its top (or its underside, for a thing over her).
    /// A pure function, so the editor's art check runs the headset's own reach.
    /// </summary>
    public static ReachResult ReachFor(float gap, float low, float high, float height, float lean01, float maxLeanDeg, float maxStoopM, float handR)
    {
        var r = new ReachResult();
        float A = ArmLength(height) + handR, L = ShoulderOverHips(height);
        r.lean = Mathf.Clamp01(lean01);
        float th = r.lean * maxLeanDeg * Mathf.Deg2Rad;
        float sx = L * Mathf.Sin(th), syUp = HipHeight(height) + L * Mathf.Cos(th);
        float dx = Mathf.Max(gap - sx, 0f);
        // How far above or below her shoulder her hand can be and still get that far out.
        float v = dx >= A ? 0f : Mathf.Sqrt(A * A - dx * dx);
        if (syUp > high) r.stoop = Mathf.Clamp(syUp - high - v, 0f, Mathf.Max(maxStoopM, 0f));
        float sy = syUp - r.stoop;
        float ty = Mathf.Clamp(sy, Mathf.Min(low, high), high);
        float dy = ty - sy;
        float dist = Mathf.Sqrt(dx * dx + dy * dy);
        r.targetUp = ty;
        if (dist <= A + 1e-4f)
        {
            r.contact = true;
            r.handOut = Mathf.Max(gap, 0f);
            r.handUp = ty;
            r.arm = Mathf.Clamp01(dist / A);
        }
        else
        {
            // At full stretch toward it, short of it.
            r.arm = 1f;
            r.handOut = sx + A * dx / dist;
            r.handUp = sy + A * dy / dist;
        }
        return r;
    }

    /// <summary>How far out from her centre her hand gets, on the floor, toward a surface running from `low` to `high` above her feet, leaning in `lean01`.</summary>
    public static float ReachOut(float low, float high, float height, float lean01, float maxLeanDeg, float maxStoopM, float handR)
    {
        float A = ArmLength(height) + handR, L = ShoulderOverHips(height);
        float th = Mathf.Clamp01(lean01) * maxLeanDeg * Mathf.Deg2Rad;
        float sx = L * Mathf.Sin(th), sy = HipHeight(height) + L * Mathf.Cos(th);
        if (sy > high) sy -= Mathf.Clamp(sy - high, 0f, Mathf.Max(maxStoopM, 0f));
        float dy = Mathf.Clamp(sy, Mathf.Min(low, high), high) - sy;
        return Mathf.Abs(dy) >= A ? sx : sx + Mathf.Sqrt(A * A - dy * dy);
    }

    // How high a thing's surface runs above her feet: its colliders' bottom and top. Nothing there, or
    // a thing with no collider: a face as tall as she is (her arm level).
    void Extent(TifaEntity e, out float low, out float high)
    {
        low = float.PositiveInfinity;
        high = float.NegativeInfinity;
        if (e != null)
        {
            float soles = SolesY;  // Quest 15: from what she stands on, not from the floor map's height
            foreach (var c in e.GetComponentsInChildren<Collider>())
            {
                if (c == null || !c.enabled || c.isTrigger) continue;
                low = Mathf.Min(low, c.bounds.min.y - soles);
                high = Mathf.Max(high, c.bounds.max.y - soles);
            }
        }
        if (float.IsInfinity(low) || float.IsInfinity(high))
        {
            low = 0f;
            high = Height;
        }
    }

    // The thing she looks at (the eyes' look point): the reach the body states is her hand's toward it.
    TifaEntity LookedAt()
    {
        if (eyes == null || !eyes.HasLook) return null;
        var e = Nearest(eyes.LookPoint, 1.0f);
        if (e == null) e = NearestFace(eyes.LookPoint, 0.5f);
        return e != null && !e.isPerson && !e.isDock ? e : null;
    }

    TifaEyes eyes;       // optional (iteration 10): a camera on her head and the eyes program
    TifaAdvisor advisor; // optional (Quest 19): the way to the language model on the Pi, which her mind asks about things
    TifaVoice voice;     // optional (24 November): her voice, asked whether it is busy
    TifaEars ears;       // optional (iteration 12): the microphone through the ears program
    TifaUnderstand understand;  // optional (Quest 29): what a heard sentence means, from a small model on the Pi
    [Tooltip("Quest 29: what a heard sentence means, asked of the small model on the Pi (tifa-understand, port 8083), with her advisor beside her: a TifaUnderstand is added when none is there. Untick: her phrase table only.")]
    public bool understandSentences = true;
    bool eyesSaidGone;
    bool tifaSaidLoud;
    float accumulator;
    long tick;
    bool contact, docked, docking, collision, pushed, fell;
    // q45d: a tick off the frame loop goes through stages, a stage a frame: her eyes look (Looking), then her mind
    // takes the observation on a thread of its own (Thinking), then its answer is acted on.
    enum TickStage { Idle, Looking, Thinking }
    TickStage tickStage;
    Task<string> thinking;
    float mindMs;                         // the last step of her mind, by the clock (written on its thread)
    readonly object mindLock = new object();  // one caller at a time into her mind (the library, or the bridge's line)
    readonly System.Diagnostics.Stopwatch frameClock = new System.Diagnostics.Stopwatch();
    int tickStartFrame;
    // q45d: what her ticks cost, for the log once a minute: in the frames (each frame's share of a tick, and the most
    // in one frame), on other threads (her eyes, her mind), and the frames a tick spans.
    int costTicks, costFrames;
    double costFrameMs, costEyesMs, costMindMs, costSpan;
    float costMostFrame, costMostMind, costSince = -1f;
    /// q45c (the user, 15 December: "Fix the judge"): where the thing she last walked up to is (a thing, or a person),
    /// and how long ago, in seconds: TifaAskers judges what she shows by it. False when she has walked up to nothing.
    public bool LastApproach(out Vector3 at, out float ago)
    {
        at = lastApproach;
        ago = Time.time - lastApproachAt;
        return lastApproachAt >= 0f;
    }
    Vector3 lastApproach;
    float lastApproachAt = -1f;
    /// Quest 28 (the user, 27 November: "No asks while she sleeps"): on her dock and charging she is asleep, as her
    /// mind has it (it sleeps while docked with the battery under 99 and wakes when full).
    public bool AsleepOnDock => docked && battery < 99f;
    float groundY;
    Vector3 lastSafe;
    Vector2 expectedPos;
    bool haveExpected;
    readonly List<string> pendingWords = new List<string>();
    readonly List<Vector2> pendingWordPositions = new List<Vector2>();
    readonly List<float> pendingWordConfs = new List<float>();
    // Quest 29: what a small model made of the sentence each word came in (null: nothing asked or nothing came).
    class WordMeaning { public string said = "", need = "", thing = ""; public bool negated, late; }
    readonly List<WordMeaning> pendingWordMeanings = new List<WordMeaning>();
    WordMeaning nextMeaning;  // the meaning of the next word AddWord takes
    // q45c (15 December, after his q45 run: a word held 3 s for a meaning that took 3 to 8 s): no word waits for its
    // meaning. The word goes to her at once with its sentence; the sentence's meaning, when the small model has made
    // it out, goes after it as a heard entry of its own ("late"), from where the word came from.
    class AwaitedMeaning { public string word, sentence; public Vector2 at; public ulong id; public float since; }
    readonly List<AwaitedMeaning> awaitedMeanings = new List<AwaitedMeaning>();
    public int meaningsSent, meaningsWithoutNeed, meaningsNotCome;  // read-only (q45c): meanings sent after their words; come with nothing to send; never come
    // Noises since the last tick (iteration 13): where from (or nowhere she
    // can tell), how loud, what kind. TifaNoise adds placed ones; the ears
    // add unplaced ones.
    struct PendingSound { public bool placed; public float x, y, level; public string kind; public bool hasBearing, relative, frontBack; public float bearing; }
    readonly List<PendingSound> pendingSounds = new List<PendingSound>();
    public int noisesSent;  // read-only: noises handed to the mind so far

    void Start()
    {
        // Keep ticking when another window (the bridge, say) has the focus;
        // otherwise the Editor pauses Play mode and Tifa's world stops with it.
        Application.runInBackground = true;
        groundY = transform.position.y;
        lastSafe = transform.position;
        agent = GetComponent<NavMeshAgent>();
        eyes = GetComponent<TifaEyes>();
        advisor = GetComponent<TifaAdvisor>();
        ears = GetComponent<TifaEars>();
        understand = GetComponent<TifaUnderstand>();  // Quest 29
        if (understand == null && understandSentences && advisor != null) understand = gameObject.AddComponent<TifaUnderstand>();
        voice = GetComponent<TifaVoice>();  // 24 November: to say when her voice is busy
        if (agent != null)
        {
            agent.updateRotation = false;
            agent.speed = speed * tickRate;  // units per second
            agent.stoppingDistance = 0f;
            walkPriority = agent.avoidancePriority;
            Debug.Log("Tifa: using the NavMeshAgent on this object for navigation.");
        }
        if (saveJournal) OpenJournalFile();
        if (inProcess)
        {
            if (!StartInProcess()) enabled = false;
            return;
        }
        try
        {
            client = new TcpClient(host, port);
            var stream = client.GetStream();
            reader = new StreamReader(stream, Encoding.UTF8);
            writer = new StreamWriter(stream, new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
            Debug.Log($"Tifa: connected to bridge at {host}:{port}");
        }
        catch (Exception e)
        {
            Debug.LogError($"Tifa: could not connect to tifa_bridge ({e.Message}). Start it first.");
            enabled = false;
        }
    }

    // The mind inside this app (Tifa on the Quest, phase 1): the library,
    // created from the fields above as the bridge is from its flags.
    bool StartInProcess()
    {
        nativeStatus = TifaNative.Version();
        if (nativeStatus.StartsWith("not loaded"))
        {
            Debug.LogError("Tifa: the tifa_native library is " + nativeStatus + ". Build it (build-android.bat for the headset, build-windows.bat for the Editor) and put it in Assets/Plugins (see bridge/unity/QUEST.md).");
            return false;
        }
        string dir = Application.persistentDataPath;
        var sb = new StringBuilder("{");
        bool first = true;
        void Field(string key, string value)
        {
            if (!first) sb.Append(",");
            first = false;
            sb.Append("\"").Append(key).Append("\":").Append(value);
        }
        string Str(string v) => "\"" + v.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
        if (!string.IsNullOrEmpty(memoryFileName))
        {
            string memPath = Path.Combine(dir, memoryFileName);
            if (freshMemory && File.Exists(memPath))
            {
                try { File.Delete(memPath); Debug.Log("Tifa: memory file deleted (Fresh Memory): a new Tifa is born"); }
                catch (Exception e) { Debug.LogWarning("Tifa: could not delete the memory file: " + e.Message); }
            }
            Field("memory", Str(memPath));
        }
        if (worldviewAsset != null) Field("worldview", Str(WriteAsset(worldviewAsset, "worldview.json")));
        if (webPagesAsset != null) Field("web", Str(WriteAsset(webPagesAsset, "web-pages.json")));
        Field("seed", seed.ToString(CultureInfo.InvariantCulture));
        // Quest 16: the stand-in reader for her pictures, and its dirt.
        Field("study_ticks", Mathf.Max(1, studyTicks).ToString(CultureInfo.InvariantCulture));
        Field("reader_wrong", readerWrong.ToString("F3", CultureInfo.InvariantCulture));
        Field("stray_page", strayPage.ToString("F3", CultureInfo.InvariantCulture));
        if (noReader) Field("no_reader", "true");
        // Quest 19: understanding things with her advisor's help, and her patience in ticks.
        if (!understanding) Field("no_understanding", "true");
        Field("linger_ticks", Mathf.Max(0, Mathf.RoundToInt(lingerSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        Field("ask_wait_ticks", Mathf.Max(1, Mathf.RoundToInt(askWaitSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        if (!waitBeforeHand) Field("wait_after", "true");
        // Quest 23 (24 November): her advisor's slow lane (the mind's switch; the lane itself is said each tick), and her
        // waits for a person's answer, in ticks.
        if (!slowLane) Field("no_lane", "true");
        if (reflectionLane) Field("reflect", "true");  // Quest 24 (24 November): her reflection lane (the mind's switch)
        if (weightedChoice)  // Quest 25 (25 November): her weighted choice (the mind's switch), and her warmth when it is not the usual
        {
            Field("soft_choice", "true");
            if (Mathf.Abs(choiceWarmth - 1f) > 0.001f) Field("soft_warmth", Mathf.Max(0f, choiceWarmth).ToString("F3", CultureInfo.InvariantCulture));
        }
        if (answerSeconds > 0f) Field("answer_ticks", Mathf.Max(1, Mathf.RoundToInt(answerSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        if (askBackSeconds > 0f) Field("doubt_ticks", Mathf.Max(1, Mathf.RoundToInt(askBackSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        // 21 November: Wikipedia in her sleep, and how long she waits for an article.
        if (!wikipediaInSleep) Field("no_wiki", "true");
        if (!articlesFirstAsleep) Field("no_wiki_first", "true");  // 21 November, late evening
        // 22 November (Quest 20): following until released, and calls from where she sees nobody gone to see about.
        if (!followUntilReleased) Field("no_follow_hold", "true");
        if (!answerCalls) Field("no_calls_answered", "true");
        if (!answerNeeds) Field("no_needs_answered", "true");  // 23 November (Quest 21)
        if (!useHands) Field("no_hands", "true");              // 23 November (Quest 22)
        Field("wiki_wait_ticks", Mathf.Max(1, Mathf.RoundToInt(wikiWaitSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        // How many ticks she looks to see who spoke: the mind's three are under a second at this tick rate.
        if (whoSpokeSeconds > 0f) Field("who_spoke_ticks", Mathf.Max(3, Mathf.RoundToInt(whoSpokeSeconds * tickRate)).ToString(CultureInfo.InvariantCulture));
        if (!string.IsNullOrEmpty(mbtiType)) Field("type", Str(mbtiType));
        if (!string.IsNullOrEmpty(belief)) Field("belief", Str(belief));
        if (!string.IsNullOrEmpty(lifestyle)) Field("lifestyle", Str(lifestyle));
        if (threat >= 0f) Field("threat", threat.ToString("F3", CultureInfo.InvariantCulture));
        if (moodTicks > 0) Field("mood_ticks", moodTicks.ToString(CultureInfo.InvariantCulture));
        if (noDrift) Field("no_drift", "true");
        if (nameOnly) Field("name_only", "true");
        Field("speak_on_reply", "true");
        sb.Append("}");
        native = TifaNative.Create(sb.ToString());
        if (native == IntPtr.Zero)
        {
            Debug.LogError("Tifa: the mind could not start: " + TifaNative.LastError());
            return false;
        }
        Debug.Log("Tifa: the mind runs in this app (" + nativeStatus + "); memory in " + dir);
        TakeBridgeLog();
        return true;
    }

    // A TextAsset (worldview.json, the pretend internet) written to the app's
    // storage so the library can read it as a file: every start, so an edit
    // in the project reaches her.
    string WriteAsset(TextAsset asset, string fileName)
    {
        string path = Path.Combine(Application.persistentDataPath, fileName);
        try { File.WriteAllText(path, asset.text); }
        catch (Exception e) { Debug.LogError("Tifa: could not write " + path + ": " + e.Message); }
        return path;
    }

    void OpenJournalFile()
    {
        try
        {
            journalPath = Path.Combine(Application.persistentDataPath, "tifa-journal.txt");
            journalFile = new StreamWriter(journalPath, true, new UTF8Encoding(false)) { AutoFlush = true };
            journalFile.WriteLine("---- " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + " ----");
            Debug.Log("Tifa: the journal is written to " + journalPath);
        }
        catch (Exception e)
        {
            Debug.LogWarning("Tifa: cannot write the journal file (" + e.Message + ")");
            journalFile = null;
        }
    }

    // What the bridge program would have printed (start-up notes, saves): to
    // the Console and the journal file.
    void TakeBridgeLog()
    {
        string log;
        lock (mindLock)
        {
            if (native == IntPtr.Zero) return;
            log = TifaNative.TakeLog(native);
        }
        if (string.IsNullOrEmpty(log)) return;
        foreach (var line in log.Split('\n'))
        {
            if (line.Length == 0) continue;
            if (logNarration) Debug.Log("Tifa: " + line);
            journalFile?.WriteLine(line);
        }
    }

    // One line to the mind, one back: the library in process, or the bridge
    // program over TCP. Null when the mind is gone. (q45d: from her mind's own
    // thread too, one caller at a time.)
    string Exchange(string line)
    {
        lock (mindLock)
        {
            if (inProcess)
            {
                if (native == IntPtr.Zero) return null;
                return TifaNative.Exchange(native, line);
            }
            writer.WriteLine(line);
            return reader.ReadLine();
        }
    }

    /// <summary>19 November: the file of a picture her eyes kept, by its handle (null: no eyes, or no handle).</summary>
    string PicturePath(string handle)
    {
        if (eyes == null || string.IsNullOrEmpty(handle)) return null;
        return System.IO.Path.Combine(Application.persistentDataPath, eyes.picturesFolder, handle);
    }

    /// The typed commands of the bridge's window (say, journal, memory, sources,
    /// state, worldview, save, sleep, help), answered as text. For the panel.
    public string Console(string words)
    {
        try
        {
            if (inProcess) lock (mindLock) return native != IntPtr.Zero ? TifaNative.Console(native, words) : "(the mind is not running)";
            string reply = Exchange("{\"cmd\":\"console\",\"words\":\"" + words.Replace("\"", "") + "\"}");
            var r = JsonUtility.FromJson<ConsoleReply>(reply ?? "{}");
            return r != null && r.text != null ? r.text : "(no answer)";
        }
        catch (Exception e) { return "(" + e.Message + ")"; }
    }

    /// Save her memory now (the library's; over TCP the bridge saves on its own).
    public void SaveMemory(string why)
    {
        if (inProcess && native != IntPtr.Zero)
        {
            lock (mindLock) { if (native != IntPtr.Zero) TifaNative.Save(native, why); }
            TakeBridgeLog();
        }
    }

    void OnApplicationPause(bool paused)
    {
        // The headset taken off, the app sent to the back: her memory is safe.
        if (paused) SaveMemory("app paused");
    }

    void OnDestroy()
    {
        lock (mindLock)  // (q45d: a step of hers may be under way on its thread: it ends first)
        {
            if (native != IntPtr.Zero)
            {
                TifaNative.Destroy(native);  // saves, as when the world disconnects
                native = IntPtr.Zero;
            }
            reader?.Dispose();
            writer?.Dispose();
            client?.Close();
        }
        journalFile?.Dispose();
        journalFile = null;
    }

    void Update()
    {
        if (useHands) { HoldAtShutDoors(); CarryHeld(); }  // q37 (Quest 22)
        accumulator += Time.deltaTime;
        frameClock.Restart();
        if (tickStage != TickStage.Idle && !longWaitSaid && Time.realtimeSinceStartup - stageSince > 3f)
        {
            longWaitSaid = true;  // (the old way would have frozen the headset here; now the world goes on and she waits)
            Debug.LogWarning("Tifa: a tick of hers has waited more than 3 s for her " + (tickStage == TickStage.Looking ? "eyes" : "mind") + " (q45d): she does nothing until it is over");
        }
        if (tickStage == TickStage.Looking) GoOnLooking();
        else if (tickStage == TickStage.Thinking)
        {
            if (!thinking.IsCompleted) return;
            TakeThought();
        }
        else
        {
            if (accumulator < 1f / tickRate) return;
            accumulator = 0f;
            tickStartFrame = Time.frameCount;
            if (thinkOffFrame) BeginTick();
            else Step();
        }
        NoteFrameCost((float)frameClock.Elapsed.TotalMilliseconds);
    }

    // q45d: a tick off the frame loop, a stage a frame. First the checks and her eyes' look begun (the picture and the
    // rays: TifaEyes.BeginLook); with no eyes, the observation and her mind at once.
    float tickEyesMs, stageSince;
    bool longWaitSaid;
    void BeginTick()
    {
        stageSince = Time.realtimeSinceStartup;
        longWaitSaid = false;
        StepChecks();
        tickEyesMs = 0f;
        if (eyes != null && eyes.enabled && eyes.BeginLook(tick, 1f / tickRate))
        {
            tickStage = TickStage.Looking;
            return;
        }
        Think(false);
    }

    // q45d: her eyes' look carried on (TifaEyes.LookDone); once it is over, the observation and her mind.
    void GoOnLooking()
    {
        if (eyes == null)  // her eyes taken away in the middle of a look
        {
            Think(false);
            return;
        }
        if (!eyes.LookDone(out bool seen)) return;
        tickEyesMs = eyes.lookThreadMilliseconds;
        Think(seen);
    }

    // q45d: the observation, in this frame, and her mind's step on a thread of its own.
    void Think(bool throughEyes)
    {
        string line = StepObservation(throughEyes);
        thinking = Task.Run(() =>
        {
            var c = System.Diagnostics.Stopwatch.StartNew();
            try { return Exchange(line); }
            finally { mindMs = (float)c.Elapsed.TotalMilliseconds; }
        });
        tickStage = TickStage.Thinking;
    }

    // q45d: her mind has answered: the answer acted on, in this frame.
    void TakeThought()
    {
        string reply;
        try { reply = thinking.Result; }
        catch (AggregateException e)
        {
            thinking = null;
            tickStage = TickStage.Idle;
            Debug.LogError($"Tifa: bridge connection lost ({(e.InnerException ?? e).Message})");
            enabled = false;
            return;
        }
        thinking = null;
        tickStage = TickStage.Idle;
        StepReply(reply);
        NoteTick(tickEyesMs, mindMs);
    }

    // q45d: what her ticks cost, in the log once a minute (TifaEyes logs its own look now and then).
    void NoteFrameCost(float ms)
    {
        costFrameMs += ms;
        costFrames++;
        if (ms > costMostFrame) costMostFrame = ms;
    }

    void NoteTick(float eyesThreadMs, float mindStepMs)
    {
        costTicks++;
        costEyesMs += eyesThreadMs;
        costMindMs += mindStepMs;
        if (mindStepMs > costMostMind) costMostMind = mindStepMs;
        costSpan += Time.frameCount - tickStartFrame + 1;
        float now = Time.realtimeSinceStartup;
        if (costSince < 0f) costSince = now;
        if (now - costSince < 60f || costTicks == 0) return;
        var ci = CultureInfo.InvariantCulture;
        if (thinkOffFrame)
            Debug.Log(string.Format(ci, "Tifa: her last {0} ticks, off the frame loop (q45d): in the frames {1:F1} ms a tick, at most {2:F1} ms in one frame; on threads of their own her eyes {3:F1} ms and her mind {4:F1} ms a tick (her mind at most {5:F1}); a tick over {6:F1} frames",
                costTicks, costFrameMs / costTicks, costMostFrame, costEyesMs / costTicks, costMindMs / costTicks, costMostMind, costSpan / costTicks));
        else
            Debug.Log(string.Format(ci, "Tifa: her last {0} ticks, each whole in one frame: {1:F1} ms a tick, at most {2:F1} ms in one frame; of it her mind {3:F1} ms (at most {4:F1})",
                costTicks, costFrameMs / costTicks, costMostFrame, costMindMs / costTicks, costMostMind));
        costTicks = costFrames = 0;
        costFrameMs = costEyesMs = costMindMs = costSpan = 0.0;
        costMostFrame = costMostMind = 0f;
        costSince = now;
    }

    Vector2 Pos => new Vector2(transform.position.x, transform.position.z);
    int PlaceOf(float x) => Mathf.FloorToInt(x / roomWidth);
    // Floors (Quest 4): her feet, the floor she is on, and whether a thing is on it.
    public float FeetY => transform.position.y - (agent != null ? agent.baseOffset : 0f);  // (public since Quest 7: the thought bubble stands on it)
    public int Floor => storyHeight > 0f ? Mathf.FloorToInt((FeetY - lobbyY + 1f) / storyHeight) : 0;
    public float FloorY => storyHeight > 0f ? lobbyY + Floor * storyHeight : 0f;  // her floor's surface
    // Quest 15 (the q22 run's mat): what she really stands on. The NavMeshAgent carries her on the
    // floor map, which lies a few centimetres over the floor and, over a mat or a rug, as much as
    // 15 cm over its top, so that the top of a thing she stood on counted as below her own feet and
    // a touch of it took her knees right down and a lean of 0.9. Her figure has stood on the floor
    // under her since Quest 10 (TifaLook.Ground); her reach is measured from the same place now: her
    // soles, by a ray down from her, on the building's floor or on a thing low enough to step onto.
    readonly RaycastHit[] soleHits = new RaycastHit[16];
    Collider ownCollider;
    bool ownColliderLooked;
    public float SolesY
    {
        get
        {
            if (!ownColliderLooked)
            {
                ownCollider = GetComponent<Collider>();
                ownColliderLooked = true;
            }
            float floor = TifaArt.FloorUnder(transform.position, transform.position.y + 0.3f, 3f, ownCollider, soleHits, true);
            return float.IsNaN(floor) ? FeetY : floor;
        }
    }

    /// <summary>Quest 15: she stands on it: a thing low enough to step onto (a quarter of a metre at the most, as
    /// TifaArt.FloorUnder has it) with her feet within it. Her own weight is on it: it does not give to her push.</summary>
    public bool StandsOn(TifaEntity e)
    {
        if (e == null || e.isPerson || e.isDock) return false;
        float low = float.PositiveInfinity, high = float.NegativeInfinity;
        foreach (var c in e.GetComponentsInChildren<Collider>())
        {
            if (c == null || !c.enabled || c.isTrigger) continue;
            low = Mathf.Min(low, c.bounds.min.y);
            high = Mathf.Max(high, c.bounds.max.y);
        }
        if (float.IsInfinity(low) || high - low > 0.25f) return false;
        return GapTo(e, Pos) <= 0.001f;
    }

    /// <summary>Quest 15, for her head (TifaEyes): what is at a spot she looks at, the thing or person whose middle
    /// is nearest it, else the one whose face is; null when nothing is there.</summary>
    public TifaEntity At(Vector2 spot)
    {
        var e = Nearest(spot, 1.0f);
        return e != null ? e : NearestFace(spot, 0.5f);
    }

    // Quest 16: the wish for a picture waiting for the next look, and where she looked.
    bool pictureWished;
    Vector2 pictureAt;
    readonly List<Collider> peopleSeen = new List<Collider>();
    int pictureRefusalsLogged;

    /// <summary>What the building calls a thing: its object's name without the floor it is on ("coat stand (floor 2)"
    /// is a coat stand), in small letters.</summary>
    public static string ThingName(TifaEntity e)
    {
        string n = e != null ? e.gameObject.name : "";
        int p = n.IndexOf(" (", StringComparison.Ordinal);
        if (p > 0) n = n.Substring(0, p);
        return n.Trim().ToLowerInvariant();
    }

    /// <summary>Quest 16: at the mind's wish her eyes keep a picture of the thing she looks at, as it is in the frame
    /// just seen: a thing (never a person, her dock or stairs), on her floor, within close-look range, whole in her
    /// view and with no person in the picture. The picture's handle goes on the thing's sighting for this tick.</summary>
    void TakePicture()
    {
        var e = At(pictureAt);
        if (e == null || e.isPerson || e.isDock) return;
        foreach (var t in e.tags) if (t.key == "kind" && (t.tag == "stairs" || t.tag == "dock")) return;
        if (!OnMyFloor(e.transform)) return;
        var at = new Vector2(e.transform.position.x, e.transform.position.z);
        if (Vector2.Distance(at, Pos) > closeLookRange) return;
        var col = e.GetComponentInChildren<Collider>();
        if (col == null) return;
        peopleSeen.Clear();
        foreach (var p in TifaEntity.All)
        {
            if (!p.isPerson || !OnMyFloor(p.transform)) continue;
            var pc = p.GetComponentInChildren<Collider>();
            if (pc != null) peopleSeen.Add(pc);
        }
        int keptBefore = eyes.picturesKept;
        string handle = eyes.KeepPicture(col, ThingName(e), peopleSeen, out string why);
        // 19 November: a picture her eyes have just kept goes to their matcher, once.
        if (handle != null && eyes.picturesKept > keptBefore && understanding && advisor != null) advisor.AskLook(handle, PicturePath(handle));
        if (handle == null)
        {
            if (why != null && pictureRefusalsLogged < 10)
            {
                pictureRefusalsLogged++;
                Debug.Log($"Tifa's eyes keep no picture of the {ThingName(e)}: {why}.");
            }
            return;
        }
        var b = col.bounds;
        if (eyes.SayPicture(at, handle, 0.5f * Mathf.Max(b.size.x, b.size.z) + 0.4f)) picturesTaken++;
    }

    /// <summary>Quest 15, for her head: how far she walks toward a spot in one tick at the pace she is going now
    /// (0 standing still, or walking away from it).</summary>
    public float StepToward(Vector2 spot)
    {
        if (agent == null || !agent.enabled || tickRate <= 0f) return 0f;
        Vector2 to = spot - Pos;
        if (to.sqrMagnitude < 1e-4f) return 0f;
        return Mathf.Max(0f, Vector2.Dot(new Vector2(agent.velocity.x, agent.velocity.z), to.normalized)) / tickRate;
    }

    public bool OnMyFloor(Transform t) => OnMyFloor(t.position);
    public bool OnMyFloor(Vector3 p) => storyHeight <= 0f || (p.y >= FeetY - 0.5f && p.y < FeetY + 3f);

    // A whole tick in one frame: the way before q45d (Think Off Frame unticked).
    void Step()
    {
        StepChecks();
        // What she sees: through the eyes when they are there (iteration 10), else the entity list.
        bool throughEyes = eyes != null && eyes.enabled && eyes.See(tick, 1f / tickRate);
        string line = StepObservation(throughEyes);
        string reply;
        var clock = System.Diagnostics.Stopwatch.StartNew();
        try
        {
            reply = Exchange(line);
        }
        catch (Exception e)
        {
            Debug.LogError($"Tifa: bridge connection lost ({e.Message})");
            enabled = false;
            return;
        }
        mindMs = (float)clock.Elapsed.TotalMilliseconds;
        StepReply(reply);
        NoteTick(0f, mindMs);
    }

    // The start of every tick: pushed, stopped, fallen?
    void StepChecks()
    {
        // Moved by something other than this script since the last tick?
        // (A NavMeshAgent moves the object between ticks, so allow its own travel.)
        if (haveExpected)
        {
            float slack = agent != null ? speed + 0.5f : 0.3f;
            pushed = Vector2.Distance(Pos, expectedPos) > slack;
        }
        wasPushed = pushed;
        if (pushed) pushes++;
        if (stopAsserted && !stopWasAsserted) hardwareStops++;
        stopWasAsserted = stopAsserted;
        // Fallen off something? (The capsule dropped well below where it started.)
        if (transform.position.y < (storyHeight > 0f ? lastSafe.y : groundY) - 1.0f)
        {
            fell = true;
            pain = Mathf.Max(pain, 0.4f);
            transform.position = lastSafe;  // the body catches itself at the edge
            StopAgent();
        }
        else lastSafe = transform.position;
    }

    // The observation for her mind, as its line (her eyes' look, when she has eyes, is over: throughEyes says whether
    // they answered).
    string StepObservation(bool throughEyes)
    {
        var sb = new StringBuilder();
        var ci = CultureInfo.InvariantCulture;
        var me = Pos;
        sb.Append("{\"t\":").Append(tick).Append(",\"place\":").Append(sendPlace ? PlaceOf(me.x) : -1);
        sb.Append(",\"x\":").Append(me.x.ToString("F3", ci)).Append(",\"y\":").Append(me.y.ToString("F3", ci));
        if (Floor != 0) sb.Append(",\"floor\":").Append(Floor);  // Quest 4: the floor she is on
        sb.Append(",\"extent\":{\"xmin\":").Append(extentXMin.ToString("F2", ci)).Append(",\"xmax\":").Append(extentXMax.ToString("F2", ci));
        sb.Append(",\"ymin\":").Append(extentYMin.ToString("F2", ci)).Append(",\"ymax\":").Append(extentYMax.ToString("F2", ci)).Append("}");
        float homeRoute = HomeRoute();
        if (homeRoute >= 0f) sb.Append(",\"home_route\":").Append(homeRoute.ToString("F2", ci));

        // What she sees: through the eyes when they are there (iteration 10), else the entity list.
        if (eyes != null && !throughEyes && !eyesSaidGone)
        {
            eyesSaidGone = true;
            Debug.Log("Tifa: no eyes (" + (eyes.enabled ? eyes.status : "TifaEyes is unticked") + "): sending the TifaEntity list instead.");
        }
        if (throughEyes)
        {
            var facing = eyes.Facing;
            sb.Append(",\"view\":{\"x\":").Append(facing.x.ToString("F3", ci)).Append(",\"y\":").Append(facing.y.ToString("F3", ci));
            sb.Append(",\"fov\":").Append(eyes.Fov.ToString("F1", ci)).Append(",\"near\":").Append(eyes.NearFloor().ToString("F2", ci)).Append("}");
        }
        // Quest 16: a reader for her pictures, when her eyes keep them; and the picture she wished for last tick,
        // of the thing she looked at, as it is in the frame just seen.
        if (throughEyes && eyes.keepPictures)
        {
            sb.Append(",\"reader\":true");
            if (readerOnline) sb.Append(",\"reader_on\":true");
            if (pictureWished) TakePicture();
        }
        pictureWished = false;
        // Quest 19: her advisor, when she has one: whether it can be asked now, and what it has answered since the
        // last tick, as the language model wrote it (the mind makes her card of it).
        if (understanding && advisor != null && advisor.Present)
        {
            sb.Append(",\"advisor\":true");
            if (advisor.Reachable) sb.Append(",\"advisor_on\":true");
            // Quest 23: her advisor's slow lane, and how many questions it holds.
            if (slowLane) sb.Append(",\"advisor_lane\":").Append(Mathf.Clamp(laneHolds, 1, 8).ToString(CultureInfo.InvariantCulture));
            string cards = advisor.TakeCards();
            // 21 November: Wikipedia can be asked now (for her sleep), and the articles read for her since the last tick,
            // in the same "advice" list as her advisor's cards.
            if (wikipediaInSleep && advisor.WikiReady) sb.Append(",\"wiki\":true");
            string pages = advisor.TakeWiki();
            if (pages.Length > 0)
            {
                cards = cards.Length > 0 ? cards + "," + pages : pages;
                wikiPages++;
            }
            if (cards.Length > 0)
            {
                sb.Append(",\"advice\":[").Append(cards).Append("]");
                advisorAnswers++;
            }
            // 19 November: her advisor sees (her picture goes with her question), and her eyes have a matcher: what it
            // made of the pictures her eyes kept since the last tick.
            if (advisor.Sees && eyes != null) sb.Append(",\"advisor_sees\":true");
            if (advisor.MatcherPresent && eyes != null)
            {
                sb.Append(",\"matcher\":true");
                string looks = advisor.TakeLooks();
                if (looks.Length > 0)
                {
                    sb.Append(",\"looks\":[").Append(looks).Append("]");
                    matcherLooks++;
                }
            }
        }
        // 24 November: her voice is busy with words of hers: her waits for a person's answer run from when it has finished.
        if (voice != null && voice.Busy) { sb.Append(",\"speaking\":true"); ticksSpeaking++; }
        sb.Append(",\"sightings\":[");
        bool first = true;
        if (throughEyes) eyes.AppendSightings(sb, 1f / tickRate);
        foreach (var e in TifaEntity.All)
        {
            if (throughEyes) break;
            var p = new Vector2(e.transform.position.x, e.transform.position.z);
            if (PlaceOf(p.x) != PlaceOf(me.x) || !OnMyFloor(e.transform)) continue;
            float d = Vector2.Distance(p, me);
            if (d > viewRange) continue;
            if (!first) sb.Append(",");
            first = false;
            sb.Append("{\"x\":").Append(p.x.ToString("F3", ci)).Append(",\"y\":").Append(p.y.ToString("F3", ci)).Append(",\"qualities\":[");
            bool firstQ = true;
            foreach (var q in e.tags) { AppendTag(sb, ref firstQ, q.key, q.tag, q.confidence); }
            foreach (var q in e.numbers) { AppendNum(sb, ref firstQ, q.key, q.value, q.confidence); }
            if (d <= closeLookRange) foreach (var q in e.closeUpNumbers) { AppendNum(sb, ref firstQ, q.key, q.value, q.confidence); }
            if (e.isPerson) AppendTag(sb, ref firstQ, "state", e.state, 0.9f);
            sb.Append("]");
            if (e.isPerson)
            {
                // Which way they face (iteration 14), on the floor.
                var fwd = e.transform.forward;
                var flat = new Vector2(fwd.x, fwd.z);
                if (flat.sqrMagnitude > 1e-6f)
                {
                    flat.Normalize();
                    sb.Append(",\"facing\":[").Append(flat.x.ToString("F3", ci)).Append(",").Append(flat.y.ToString("F3", ci)).Append("]");
                }
            }
            // Quest 13: how far its nearest surface is (without the eyes, the body's list stands in for them).
            else if (feelsBody) sb.Append(",\"nearest\":").Append(GapTo(e, me).ToString("F3", ci));
            sb.Append("}");
        }
        sb.Append("]");
        if (throughEyes) eyes.AppendRoom(sb);  // iteration 16: the scan, the corners and the doorways

        // What the ears heard since the last tick (iteration 12): said by the
        // person you speak as, with how sure the ears are of each. And the
        // noises they heard (iteration 13), from nowhere she can tell.
        if (ears != null && ears.enabled)
        {
            // On the headset (Tifa on the Quest 5) the microphone is yours: the
            // words are the visitor's.
            bool yours = ears.FromVisitor;
            foreach (var w in ears.Poll())
            {
                // Quest 29: the whole sentence (the ears' second recognizer) to the small model. q45c: the word goes
                // on at once with the sentence; its meaning follows when it comes (SendLateMeanings).
                string sentence = (w.check ?? "").Trim();
                ulong asked = understand != null && sentence.Length > 0 && !IsSpokenStop(w.word) ? understand.Ask(sentence) : 0;
                if (sentence.Length > 0) nextMeaning = new WordMeaning { said = sentence };
                int before = pendingWords.Count;
                if (yours) SpeakAsVisitor(w.word, w.conf, true);
                else Speak(w.word, w.conf, true, w.relative, w.bearing);
                nextMeaning = null;
                if (asked == 0) continue;
                if (pendingWords.Count > before)  // said to her (not from another floor): its meaning will come from the same spot
                    awaitedMeanings.Add(new AwaitedMeaning { word = w.word, sentence = sentence, at = pendingWordPositions[pendingWordPositions.Count - 1],
                                                             id = asked, since = Time.realtimeSinceStartup });
                else understand.Forget(asked);
            }
            foreach (var n in ears.noises)
            {
                var sound = new PendingSound { placed = false, x = Pos.x, y = Pos.y, level = n.level, kind = string.IsNullOrEmpty(n.kind) ? "noise" : n.kind,
                                               hasBearing = n.relative, bearing = n.bearing, relative = n.relative, frontBack = n.front_back };
                // Quest 15 (the user, 13 November: "if noise is not giving her a sense of direction from where
                // it came from, it should"): a noise from the headset's microphone is yours too, from where
                // you are, as your words are. One microphone has no direction; her two give the side.
                if (yours && !n.relative && earWobble >= 0f && !FromWhereYouAre(ref sound))
                {
                    noisesNotHeard++;
                    continue;  // you are on another floor: she does not hear it, as she does not hear your words there
                }
                pendingSounds.Add(sound);
            }
        }
        SendLateMeanings();  // q45c
        sb.Append(",\"heard\":[");
        if (!stopAsserted)
        {
            for (int i = 0; i < pendingWords.Count; i++)
            {
                if (i > 0) sb.Append(",");
                sb.Append("{\"x\":").Append(pendingWordPositions[i].x.ToString("F3", ci)).Append(",\"y\":").Append(pendingWordPositions[i].y.ToString("F3", ci));
                sb.Append(",\"word\":\"").Append(Escape(pendingWords[i])).Append("\"");
                if (pendingWordConfs[i] < 1f) sb.Append(",\"conf\":").Append(pendingWordConfs[i].ToString("F2", ci));
                // Quest 29: the sentence and what the small model made of it (absent, as before, when nothing).
                var wm = i < pendingWordMeanings.Count ? pendingWordMeanings[i] : null;
                if (wm != null)
                {
                    if (!string.IsNullOrEmpty(wm.said)) sb.Append(",\"said\":\"").Append(Escape(wm.said)).Append("\"");
                    if (!string.IsNullOrEmpty(wm.need)) sb.Append(",\"need\":\"").Append(Escape(wm.need)).Append("\"");
                    if (!string.IsNullOrEmpty(wm.thing)) sb.Append(",\"thing\":\"").Append(Escape(wm.thing)).Append("\"");
                    if (wm.negated) sb.Append(",\"negated\":true");
                    if (wm.late) sb.Append(",\"late\":true");  // q45c: the meaning of a word that went before
                }
                sb.Append("}");
            }
            pendingWords.Clear();
            pendingWordPositions.Clear();
            pendingWordConfs.Clear();
            pendingWordMeanings.Clear();
        }
        sb.Append("]");
        // Noises (iteration 13): a sound with a place, or one from nowhere she can tell.
        if (!stopAsserted && pendingSounds.Count > 0)
        {
            sb.Append(",\"sounds\":[");
            for (int i = 0; i < pendingSounds.Count; i++)
            {
                var n = pendingSounds[i];
                if (i > 0) sb.Append(",");
                sb.Append("{\"placed\":").Append(n.placed ? "true" : "false");
                if (n.placed) sb.Append(",\"x\":").Append(n.x.ToString("F3", ci)).Append(",\"y\":").Append(n.y.ToString("F3", ci));
                if (!n.placed && n.hasBearing)
                {
                    sb.Append(",\"bearing\":").Append(n.bearing.ToString("F1", ci));
                    if (n.relative) sb.Append(",\"relative\":true");
                    if (n.frontBack) sb.Append(",\"front_back\":true");
                }
                sb.Append(",\"level\":").Append(n.level.ToString("F2", ci)).Append(",\"kind\":\"").Append(Escape(n.kind)).Append("\"}");
                noisesSent++;
            }
            sb.Append("]");
            pendingSounds.Clear();
        }

        sb.Append(",\"body\":{\"battery\":").Append(battery.ToString("F2", ci));
        sb.Append(",\"docked\":").Append(docked ? "true" : "false");
        sb.Append(",\"pain\":").Append(pain.ToString("F3", ci));
        sb.Append(",\"contact\":").Append(contact ? "true" : "false");
        sb.Append(",\"collision\":").Append(collision ? "true" : "false");
        sb.Append(",\"pushed\":").Append(pushed ? "true" : "false");
        sb.Append(",\"fell\":").Append(fell ? "true" : "false");
        sb.Append(",\"stop\":").Append(stopAsserted ? "true" : "false");
        // How far from her centre her hand reaches (Tifa on the Quest): a body
        // a metre wide stands off from what it touches, and the mind's own
        // 0.8 m from the centre was never reached (she stood by the stove and
        // the ball by turns, never touching either).
        if (!feelsBody)
        {
            sb.Append(",\"reach\":").Append(Reach.ToString("F2", ci));
        }
        else
        {
            // Quest 13: what the body feels of itself. Its reach is her hand's toward what she looks
            // at (a low thing is nearer the end of her arm than a tall one), upright and with a full
            // lean; then her last reach, how steady she stands, how hard her motors worked, and what
            // does not answer.
            Extent(LookedAt(), out float low, out float high);
            float tall = Height;
            float knees = Stoop;
            // (Never nothing: a reach of 0 on the wire is a body that does not say.)
            float upright = Mathf.Max(ReachOut(low, high, tall, 0f, maxLeanDegrees, knees, handRadius), 0.01f);
            float leaning = ReachOut(low, high, tall, 1f, maxLeanDegrees, knees, handRadius);
            bool unsteady = pushed || fell;
            float out_ = reached ? lastReach.handOut : 0f, lean = reached ? lastReach.lean : 0f;
            // (A lean and a squat of her own making leave her steady enough to reach, 0.5 at the least; a push or a fall does not.)
            // (Quest 14: and a thing that did not give to her push pushed her back as hard.)
            float balance = fell ? 0.2f : (pushed ? 0.3f : Mathf.Clamp01(1f - 0.4f * lean - (reached && knees > 0f ? 0.1f * lastReach.stoop / knees : 0f) - pushBack));
            pushBack = 0f;
            float work = collision ? Mathf.Max(effort, 0.9f) : effort;
            var hand = Pos + handDir * out_;
            sb.Append(",\"reach\":").Append(upright.ToString("F3", ci));
            sb.Append(",\"limbs\":{\"hand\":[").Append(hand.x.ToString("F3", ci)).Append(",").Append(hand.y.ToString("F3", ci)).Append("]");
            sb.Append(",\"out\":").Append(out_.ToString("F3", ci));
            sb.Append(",\"arm\":").Append((reached ? lastReach.arm : 0f).ToString("F3", ci));
            sb.Append(",\"lean\":").Append(lean.ToString("F3", ci));
            sb.Append(",\"lean_reach\":").Append((unsteady ? 0f : Mathf.Max(leaning - upright, 0f)).ToString("F3", ci));
            sb.Append(",\"balance\":").Append(balance.ToString("F2", ci));
            sb.Append(",\"effort\":").Append(Mathf.Clamp01(work).ToString("F2", ci));
            if (bodyFaults != null && bodyFaults.Count > 0)
            {
                sb.Append(",\"faults\":[");
                for (int i = 0; i < bodyFaults.Count; i++) sb.Append(i > 0 ? "," : "").Append("\"").Append(Escape(bodyFaults[i])).Append("\"");
                sb.Append("]");
            }
            if (held != null) sb.Append(",\"holding\":true");  // q37: her hand holds a thing
            if (useHands) sb.Append(",\"can_hold\":true");     // q37: a hand that holds
            sb.Append("}");
            reached = false;
            if (feelsTouch)
            {
                // Quest 14: what her hand felt on its last reach, as the touch reader hands it to her
                // (TifaTouch.Read: the stand-in for a narrow AI on a real wrist). A touch is a brush:
                // contact, next to no force, nothing of the thing's weight. A push is a clear reading:
                // how hard the thing pushed back at the most, how far it gave, whether it came back or
                // went on, and from those "weight": how hard it was to move, with a confidence.
                sb.Append(",\"felt\":{\"contact\":").Append(feltContact ? "true" : "false");
                if (feltContact && feltPushed)
                {
                    float w = TifaTouch.Read(feltForce, feltGave > 0f, forceOff, forceNoise, forceNoise > 0f ? TifaTouch.Bell(touchDice) : 0f, out float sure);
                    sb.Append(",\"force\":").Append(w.ToString("F3", ci));
                    sb.Append(",\"gave\":").Append(feltGave.ToString("F3", ci));
                    if (feltBack > 0f) sb.Append(",\"back\":").Append(feltBack.ToString("F3", ci));
                    if (feltWentOn) sb.Append(",\"went_on\":true");
                    sb.Append(",\"qualities\":[{\"key\":\"weight\",\"num\":").Append(w.ToString("F3", ci)).Append(",\"conf\":").Append(sure.ToString("F2", ci)).Append("}]");
                }
                else
                {
                    sb.Append(feltContact ? ",\"force\":0.020,\"gave\":0.000" : ",\"force\":0.000,\"gave\":0.000");
                }
                // q37: her last grasp: it closed on the thing, and held, or slipped, or the thing is too big, or
                // does not come away; how heavy it is in her hand (a share of what her arm lifts).
                if (feltGrasp) sb.Append(",\"grasped\":true");
                if (held != null) sb.Append(",\"held\":true");
                if (feltSlipped) sb.Append(",\"slipped\":true");
                if (feltBig) sb.Append(",\"too_big\":true");
                if (feltStuck) sb.Append(",\"stuck\":true");
                float liftNow = held != null ? Mathf.Max(0f, held.mass) / Mathf.Max(0.1f, liftMost) : feltLift;
                if (liftNow >= 0f) sb.Append(",\"lift\":").Append(liftNow.ToString("F3", ci));
                sb.Append("}");
                feltContact = feltPushed = feltWentOn = false;
                feltForce = feltGave = feltBack = 0f;
                feltGrasp = feltSlipped = feltBig = feltStuck = false;
                feltLift = -1f;
            }
        }
        if (wayBlocked)  // q37: her body stopped at a shut door: where its way is blocked (the doorway's middle)
        {
            sb.Append(",\"way_blocked\":{\"x\":").Append(wayAt.x.ToString("F3", ci)).Append(",\"y\":").Append(wayAt.z.ToString("F3", ci)).Append("}");
            wayBlocked = false;
        }
        sb.Append("}");
        if (useHands && TifaStates.DarkAt(new Vector3(transform.position.x, FeetY + 0.1f, transform.position.z))) sb.Append(",\"light\":0.100");  // q37: dark where she stands
        sb.Append(",\"world\":\"").Append(Escape(worldTag)).Append("\"}");
        contact = false;
        bumped = collision;
        if (collision) bumps++;
        collision = false;
        pushed = false;
        fell = false;
        return sb.ToString();
    }

    // Her mind's answer acted on: what she says, looks at, asks and does (the end of every tick).
    void StepReply(string reply)
    {
        if (string.IsNullOrEmpty(reply)) return;
        if (inProcess) TakeBridgeLog();
        var intent = JsonUtility.FromJson<Intent>(reply);
        lastAct = intent.act;
        if (!string.IsNullOrEmpty(intent.speak))
        {
            // What she says, for the world to say aloud (the library's way; the
            // bridge program sends it to tifa_voice instead).
            lastSpoken = intent.speak;
            lastSpokenLoud = intent.loud;
            OnSpeak?.Invoke(intent.speak, intent.loud);
        }
        if (eyes != null && reply.Contains("\"look\"")) eyes.Look(true, intent.look.x, intent.look.y);  // JsonUtility never leaves look null
        // Quest 16: a wish for a picture of the thing she looks at; her eyes keep it, or not, at the next look.
        pictureWished = intent.picture && eyes != null && reply.Contains("\"look\"");
        if (pictureWished) { pictureAt = new Vector2(intent.look.x, intent.look.y); pictureWishes++; }
        // Quest 19: her own question about a thing, for her advisor: carried to the Pi as it is; the answer comes
        // back in a later observation's "advice". (JsonUtility never leaves ask null: the raw line says whether it is there.)
        if (reply.Contains("\"ask\"") && intent.ask != null && !string.IsNullOrEmpty(intent.ask.id))
        {
            advisorQuestions++;
            if (advisor == null || !advisor.AskCard(intent.ask.id, intent.ask.area, intent.ask.working, intent.ask.focus, intent.ask.question, PicturePath(intent.ask.picture), slowLane))
                advisorNotSent++;
            // A picture from an earlier run that goes with a question has had no look of her eyes' matcher yet: it gets one now
            // (once a run; a picture her eyes have just kept was sent when it was kept).
            if (advisor != null && !string.IsNullOrEmpty(intent.ask.picture)) advisor.AskLook(intent.ask.picture, PicturePath(intent.ask.picture));
        }
        // 21 November: a name to look up on Wikipedia, in her sleep: her body fetches the article and the Pi reads it.
        if (!string.IsNullOrEmpty(intent.wiki) && advisor != null && wikipediaInSleep)
        {
            wikiLookUps++;
            advisor.AskWiki(intent.wiki);
        }
        if (intent.act == "say" && reply.Contains("\"ask_about\"")) questionsAsked++;  // JsonUtility never leaves ask_about null
        if (intent.act == "say" && (intent.text ?? "").StartsWith("Did you say")) askedBack++;  // iteration 12
        if (intent.loud) loudLines++;
        if (intent.feelings != null) feelings = intent.feelings;
        if (intent.mood_levels != null) moodLevels = intent.mood_levels;
        if (!string.IsNullOrEmpty(intent.mood)) mood = intent.mood;
        causes = intent.causes ?? "";
        if (intent.journal != null)
            foreach (var line in intent.journal)
            {
                narration.Add(line);
                if (logNarration) Debug.Log("Tifa: " + line);
                journalFile?.WriteLine(line);
                OnJournalLine?.Invoke(line);
                if (line.Contains("that surprised me") || line.Contains("is not where I expected")) surprises++;
                if (line.Contains("I do not know those words")) wordsNotUnderstood++;
            }
        while (narration.Count > narrationLines) narration.RemoveAt(0);
        Act(intent);
        expectedPos = Pos;
        haveExpected = true;
        tick++;
        ticks = tick;

        // Every few seconds, ask Tifa how it feels. The answer is read from its state.
        if (readoutEvery > 0f)
        {
            readoutTimer += 1f / tickRate;
            if (readoutTimer >= readoutEvery)
            {
                readoutTimer = 0f;
                try
                {
                    var r = JsonUtility.FromJson<SayReply>(Exchange("{\"cmd\":\"say\"}") ?? "{}");
                    if (r != null && !string.IsNullOrEmpty(r.say)) readout = r.say;
                }
                catch (Exception) { /* keep the last readout */ }
            }
        }
    }

    [Serializable]
    class Intent
    {
        public string act; public int target; public float tx, ty, stop_at; public string text; public string[] journal;
        public bool loud;        // called out (iteration 12): shown in capitals; the voice says it louder
        public string speak;     // what she says, for the world to say aloud (the mind in process; Tifa on the Quest)
        public bool home;        // go-to-dock by the body's own way (iteration 15.1): the mind does not know where the dock is
        public int climb;        // up (1) or down (-1) the stairs (Quest 4): the body takes her to the stairs' landing on the next floor
        public float lean;       // lean in on a touch (Quest 13): 0 upright, 1 as far as she leans
        public float press;      // how hard a push may press (Quest 14): a share of all her arm can give
        public bool picture;     // a wish for a picture of the thing she looks at (Quest 16)
        public FeelingLevels feelings; public FeelingLevels mood_levels; public string mood; public string causes;
        public Point ask_about;  // a question about the thing at this point (iteration 8; check the raw line for it)
        public Look look;        // where to look next (iteration 10; check the raw line for it)
        public Point put;        // move-aside: where to set the thing down (iteration 11)
        public Ask ask;          // her own question about a thing, for her advisor (Quest 19; check the raw line for it)
        public string wiki;      // a name to look up on Wikipedia, in her sleep (21 November)
    }
    // Her question in her own words, the steadiest part first: where she is, what she is doing and what her body
    // can do, what she knows of the thing, and what she asks. id is the question's handle: the answer carries it back.
    [Serializable]
    class Ask { public string id, kind, picture, area, working, focus, question; public float x, y; }
    [Serializable]
    class Look { public float x, y; public int target; }
    [Serializable]
    class Point { public float x, y; }
    // The eight feelings, as the bridge sends them each tick.
    [Serializable]
    public class FeelingLevels
    {
        public float fear, worry, joy, affection, wonder, frustration, sadness, guilt;
        public float Get(int i)
        {
            switch (i)
            {
                case 0: return fear; case 1: return worry; case 2: return joy; case 3: return affection;
                case 4: return wonder; case 5: return frustration; case 6: return sadness; default: return guilt;
            }
        }
    }
    static readonly string[] FeelingNames = { "fear", "worry", "joy", "affection", "wonder", "frustration", "sadness", "guilt" };
    [Serializable]
    class SayReply { public string say; }
    [Serializable]
    class ConsoleReply { public string text; }

    // The narration overlay: Tifa's journal in the corner of the Game view.
    // Layout: header line, a bar, the journal lines, a bar, the italic readout.
    // Every piece is measured first (lines wrap, and the readout is a
    // paragraph that grew with the iterations), so the box is as tall as
    // what it holds (iteration 14); before, a long readout ran out of it.
    void OnGUI()
    {
        var style = new GUIStyle(GUI.skin.label) { fontSize = overlayFontSize, wordWrap = true, richText = false };
        style.normal.textColor = Color.white;
        float left = overlayPosition.x, top = overlayPosition.y;
        if (!showNarration)
        {
            // The feelings panel stands on its own where the narration box would be.
            if (showFeelings) DrawFeelings(left, top, style);
            return;
        }
        float w = Mathf.Min(Screen.width - left - 10f, overlayWidth);
        float lineW = w - 46f;  // the journal lines, indented
        float parW = w - 36f;   // the header, the readout and her line
        float lineStep = overlayFontSize + 1f;
        var readoutStyle = new GUIStyle(style) { fontSize = overlayFontSize - 1, fontStyle = FontStyle.Italic };
        var saidStyle = new GUIStyle(style) { fontSize = tifaSaidLoud ? overlayFontSize + 2 : overlayFontSize, fontStyle = FontStyle.Bold };
        string header = $"Tifa   battery {battery:F0}%   doing: {lastAct}" + (stopAsserted ? "   [STOP]" : "") + (hibernating ? "   [HIBERNATING]" : "") + (wasPushed ? "   [pushed]" : "") + (bumped ? "   [bump]" : "");
        string saidLine = string.IsNullOrEmpty(tifaSaid) ? "" : "Tifa: \"" + (tifaSaidLoud ? tifaSaid.ToUpperInvariant() : tifaSaid) + "\"";
        bool heard = ears != null && ears.enabled && !string.IsNullOrEmpty(ears.lastHeard);
        float headerH = Mathf.Max(22f, style.CalcHeight(new GUIContent(header), parW));
        float linesH = 0f;
        foreach (var line in narration) linesH += Mathf.Max(lineStep, style.CalcHeight(new GUIContent(line), lineW));
        float readoutH = string.IsNullOrEmpty(readout) ? 0f : readoutStyle.CalcHeight(new GUIContent(readout), parW) + 10f;
        float saidH = string.IsNullOrEmpty(saidLine) ? 0f : saidStyle.CalcHeight(new GUIContent(saidLine), parW);
        float h = 6f + headerH + 8f + linesH + 8f + 16f + readoutH + 22f + (heard ? 22f : 0f) + (string.IsNullOrEmpty(saidLine) ? 0f : 26f + saidH) + 10f;
        GUI.Box(new Rect(left, top, w, h), GUIContent.none);
        float y = top + 6f;
        GUI.Label(new Rect(left + 18f, y, parW, headerH), header, style);
        y += headerH;
        DrawRule(left + 18f, y, w - 36f);
        y += 8f;
        foreach (var line in narration)
        {
            float lh = Mathf.Max(lineStep, style.CalcHeight(new GUIContent(line), lineW));
            GUI.Label(new Rect(left + 28f, y, lineW, lh), line, style);
            y += lh;
        }
        y += 8f;
        DrawRule(left + 18f, y, w - 36f);
        y += 16f;
        if (!string.IsNullOrEmpty(readout))
        {
            GUI.Label(new Rect(left + 18f, y, parW, readoutH), readout, readoutStyle);
            y += readoutH;
        }
        // Talk to Tifa: what you type here, the person you speak as says to her
        // (the button cycles through the people in the scene; "nearest" is
        // whoever is closest within earshot). The microphone's words, through
        // TifaEars, are theirs too.
        var ev = Event.current;
        bool enter = ev.type == EventType.KeyDown && (ev.keyCode == KeyCode.Return || ev.keyCode == KeyCode.KeypadEnter) &&
                     GUI.GetNameOfFocusedControl() == "tifa-say";
        GUI.Label(new Rect(left + 18f, y, 60f, 22f), "Say:", style);
        GUI.SetNextControlName("tifa-say");
        typed = GUI.TextField(new Rect(left + 60f, y, Mathf.Min(260f, w - 160f), 22f), typed);
        if (GUI.Button(new Rect(left + 60f + Mathf.Min(260f, w - 160f) + 8f, y, 50f, 22f), "Say") || enter)
        {
            Speak(typed.Trim().ToLowerInvariant(), 1f, false);
            typed = "";
            if (enter) ev.Use();
        }
        if (GUI.Button(new Rect(left + 60f + Mathf.Min(260f, w - 160f) + 62f, y, 110f, 22f), "as: " + (string.IsNullOrEmpty(speakAs) ? "nearest" : speakAs)))
            NextSpeaker();
        if (!string.IsNullOrEmpty(lastSaid))
        {
            var small = new GUIStyle(style) { fontSize = 11 };
            GUI.Label(new Rect(left + 60f + Mathf.Min(260f, w - 160f) + 178f, y + 3f, w - 500f, 22f), lastSaid, small);
        }
        if (ears != null && ears.enabled && !string.IsNullOrEmpty(ears.lastHeard))
        {
            y += 22f;
            var small = new GUIStyle(style) { fontSize = 11 };
            GUI.Label(new Rect(left + 18f, y, w - 16f, 22f), (ears.connected ? "ears heard: " : "ears (not running) last heard: ") + ears.lastHeard, small);
        }
        if (!string.IsNullOrEmpty(saidLine))
        {
            y += 26f;
            GUI.Label(new Rect(left + 18f, y, parW, saidH), saidLine, saidStyle);
        }
        if (showFeelings)
        {
            // Beside the narration box, or below it if the screen is too narrow.
            float fx = left + w + 10f, fy = top;
            if (fx + FeelingsPanelWidth > Screen.width - 10f) { fx = left; fy = top + h + 10f; }
            DrawFeelings(fx, fy, style);
        }
    }

    const float FeelingsPanelWidth = 230f;

    // Her eight feelings as bars, with or without the narration. The bar is
    // what she feels now; the thin mark is her mood, which holds until the
    // next mood mark.
    void DrawFeelings(float x, float y, GUIStyle style)
    {
        const float panelW = FeelingsPanelWidth, rowH = 18f, barW = 120f;
        float panelH = 30f + rowH * FeelingNames.Length + (string.IsNullOrEmpty(causes) ? 8f : 44f);
        GUI.Box(new Rect(x, y, panelW, panelH), GUIContent.none);
        var small = new GUIStyle(style) { fontSize = 12, wordWrap = false };
        GUI.Label(new Rect(x + 10f, y + 5f, panelW - 20f, 20f), "Feelings   mood: " + (string.IsNullOrEmpty(mood) ? "calm" : mood), small);
        float ry = y + 28f;
        var old = GUI.color;
        for (int i = 0; i < FeelingNames.Length; i++)
        {
            float level = Mathf.Clamp01(feelings != null ? feelings.Get(i) : 0f);
            float moodLevel = Mathf.Clamp01(moodLevels != null ? moodLevels.Get(i) : 0f);
            GUI.color = old;
            GUI.Label(new Rect(x + 10f, ry, 80f, rowH), FeelingNames[i], small);
            float bx = x + 95f, by = ry + 4f;
            GUI.color = new Color(1f, 1f, 1f, 0.15f);
            GUI.DrawTexture(new Rect(bx, by, barW, 10f), Texture2D.whiteTexture);
            GUI.color = new Color(1f, 1f, 1f, 0.85f);
            if (level > 0.005f) GUI.DrawTexture(new Rect(bx, by, barW * level, 10f), Texture2D.whiteTexture);
            if (moodLevel > 0.005f)
            {
                GUI.color = new Color(1f, 0.85f, 0.2f, 1f);
                GUI.DrawTexture(new Rect(bx + barW * moodLevel - 1f, by - 2f, 2f, 14f), Texture2D.whiteTexture);
            }
            ry += rowH;
        }
        GUI.color = old;
        if (!string.IsNullOrEmpty(causes))
        {
            var wrap = new GUIStyle(small) { wordWrap = true, fontStyle = FontStyle.Italic };
            GUI.Label(new Rect(x + 10f, ry + 2f, panelW - 20f, 40f), "why: " + causes, wrap);
        }
    }

    // The person you speak as (speakAs), or the nearest person within
    // earshot, says the word to Tifa next tick, with how sure the ears were
    // of it (1 for a typed word).
    void Speak(string word, float conf, bool heard, bool hasBearing = false, float bearing = 0f)
    {
        if (string.IsNullOrEmpty(word)) return;
        TifaEntity who = hasBearing ? SpeakerToward(bearing) : null;  // iteration 15: who spoke, from the voice's direction
        if (who == null) who = Speaker();
        if (who == null)
        {
            lastSaid = string.IsNullOrEmpty(speakAs) ? "(nobody within earshot to say it)" : "(no person called " + speakAs + " to say it)";
            Debug.Log("Tifa: nobody to say \"" + word + "\"" + (string.IsNullOrEmpty(speakAs) ? " within " + hearRange + " units" : " (speakAs = " + speakAs + ")"));
            return;
        }
        AddWord(word, Pos2(who), conf, heard, who.name);
    }

    // A word said to her from (x, z), by whoName (for the log), next tick.
    void AddWord(string word, Vector2 at, float conf, bool heard, string whoName)
    {
        pendingWords.Add(word);
        pendingWordPositions.Add(at);
        pendingWordConfs.Add(Mathf.Clamp01(conf));
        pendingWordMeanings.Add(nextMeaning);  // Quest 29 (null: no sentence, as before)
        if (heard) wordsHeard++; else wordsSaid++;
        if (IsSpokenStop(word)) spokenStops++;
        lastSaid = whoName + " said \"" + word + "\"" + (conf < 1f ? " (" + Mathf.RoundToInt(conf * 100f) + "% sure)" : "");
        Debug.Log($"{whoName} says to Tifa: \"{word}\"" + (conf < 1f ? $" ({Mathf.RoundToInt(conf * 100f)}% sure)" : ""));
    }

    // q45c: the meanings that have come for words gone to her before: each with a need, a thing or a "not" goes to her
    // as a heard entry of its own (late), the word and sentence it belongs to, from where the word came from. One that
    // has not come in TifaUnderstand's wait is let go.
    void SendLateMeanings()
    {
        if (awaitedMeanings.Count == 0) return;
        float now = Time.realtimeSinceStartup;
        float wait = understand != null ? understand.MaxWait : 0f;
        for (int i = 0; i < awaitedMeanings.Count; i++)
        {
            var a = awaitedMeanings[i];
            var m = understand != null ? understand.Take(a.id) : null;
            if (m == null)
            {
                if (understand != null && now - a.since < wait) continue;
                understand?.Forget(a.id);
                meaningsNotCome++;
            }
            else if (string.IsNullOrEmpty(m.need) && string.IsNullOrEmpty(m.thing) && !m.negated)
            {
                meaningsWithoutNeed++;
            }
            else if (!stopAsserted)
            {
                pendingWords.Add(a.word);
                pendingWordPositions.Add(a.at);
                pendingWordConfs.Add(1f);
                pendingWordMeanings.Add(new WordMeaning { said = a.sentence, need = m.need ?? "", thing = m.thing ?? "", negated = m.negated, late = true });
                meaningsSent++;
                Debug.Log("Tifa understand: the meaning of \"" + a.sentence + "\" goes to her after its word (" +
                          (now - a.since).ToString("F1", CultureInfo.InvariantCulture) + " s)");
            }
            awaitedMeanings.RemoveAt(i--);
        }
    }

    /// q41 (25 November): a person of the building says something to her (TifaAskers: a need of theirs, a thank you,
    /// a no), next tick, from where they stand. On another floor than hers she does not hear them.
    public void SayFrom(TifaEntity who, string word)
    {
        if (who == null || string.IsNullOrEmpty(word) || !OnMyFloor(who.transform)) return;
        AddWord(word, Pos2(who), 1f, false, who.name);
    }

    // You in the headset (Tifa on the Quest 5): what you say into the
    // headset's microphone, or pick on the phrase board, is said by you. As a
    // person in her world, by your body (she sees who spoke); as a ghost, it
    // is a voice from where your head is, with nobody there to see, and she
    // goes to look. On another floor than hers she does not hear you, as she
    // hears nobody there. Without a VR player in the scene, as any other word
    // (the one you speak as, or the nearest person).
    TifaVrPlayer visitor;
    public void SpeakAsVisitor(string word, float conf, bool heard)
    {
        if (string.IsNullOrEmpty(word)) return;
        if (visitor == null) visitor = FindFirstObjectByType<TifaVrPlayer>();
        if (visitor == null)
        {
            Speak(word, conf, heard);
            return;
        }
        TifaEntity body = visitor.Body;
        if (body != null)
        {
            if (!OnMyFloor(body.transform))
            {
                lastSaid = "(you are on another floor: she cannot hear you)";
                Debug.Log("Tifa: \"" + word + "\" not heard: you are on another floor");
                return;
            }
            AddWord(word, Pos2(body), conf, heard, body.name);
            return;
        }
        Vector3 head = visitor.HeadPosition;
        if (!OnMyFloor(head))
        {
            lastSaid = "(you are on another floor: she cannot hear you)";
            Debug.Log("Tifa: \"" + word + "\" not heard: you (a ghost) are on another floor");
            return;
        }
        AddWord(word, new Vector2(head.x, head.z), conf, heard, "You (a ghost, unseen)");
    }

    // A noise from (x, y) in the room (iteration 13), this loud (0 to 1):
    // TifaNoise calls this; the mind gets it next tick as something unexpected.
    // heardAs (iteration 14): 0 placed, 1 a direction only (the bearing from
    // her to it, degrees counterclockwise from +x on her floor), 2 from
    // nowhere she can tell.
    public void Noise(float x, float y, float level, string kind, int heardAs = 0)
    {
        if (stopAsserted) return;  // a stopped robot hears nothing
        var me = Pos;
        var sound = new PendingSound { placed = heardAs == 0, x = x, y = y, level = Mathf.Clamp01(level), kind = string.IsNullOrEmpty(kind) ? "noise" : kind };
        if (heardAs == 1)
        {
            sound.hasBearing = true;
            sound.bearing = Mathf.Atan2(y - me.y, x - me.x) * Mathf.Rad2Deg;
        }
        pendingSounds.Add(sound);
        lastSaid = "a noise at (" + x.ToString("F1") + ", " + y.ToString("F1") + "), " + Mathf.RoundToInt(Mathf.Clamp01(level) * 100f) + "% loud";
    }

    // Quest 15. The side a noise from the headset's microphone came from: where you are (your body
    // as a person, your head as a ghost), as her two microphones would give it: degrees off straight
    // ahead, + to her left, off by a little on dice of their own (earWobble), and folded to the front
    // (a pair of microphones cannot tell front from back: the mind looks one way, then the other).
    // False: you are on another floor, and she does not hear it. With no VR player in the scene the
    // noise stays one from nowhere she can tell.
    bool FromWhereYouAre(ref PendingSound sound)
    {
        if (visitor == null) visitor = FindFirstObjectByType<TifaVrPlayer>();
        if (visitor == null) return true;
        TifaEntity yourBody = visitor.Body;
        Vector3 you = yourBody != null ? yourBody.transform.position : visitor.HeadPosition;
        if (!OnMyFloor(you)) return false;
        Vector2 me = Pos;
        var to = new Vector2(you.x - me.x, you.z - me.y);
        if (to.sqrMagnitude < 1e-4f) return true;  // right where she is: no side to give
        Vector2 ahead = eyes != null && eyes.enabled ? eyes.Facing : new Vector2(transform.forward.x, transform.forward.z).normalized;
        float off = Mathf.DeltaAngle(Mathf.Atan2(ahead.y, ahead.x) * Mathf.Rad2Deg, Mathf.Atan2(to.y, to.x) * Mathf.Rad2Deg);
        sound.hasBearing = true;
        sound.relative = true;
        sound.frontBack = true;
        sound.bearing = EarBearing(off, earWobble, earWobble > 0f ? TifaTouch.Bell(earDice) : 0f);
        noisesFromYou++;
        if (noisesFromYou <= 20)
            Debug.Log($"Tifa: a noise from where you are: {Mathf.Abs(off):F0} degrees to her {(off >= 0f ? "left" : "right")}{(Mathf.Abs(off) > 90f ? " and behind her" : "")}; her ears say {Mathf.Abs(sound.bearing):F0} to her {(sound.bearing >= 0f ? "left" : "right")}, ahead or behind");
        return true;
    }

    /// <summary>
    /// Quest 15. What a pair of microphones, one at each ear, says of a sound `off` degrees off straight
    /// ahead (+ to her left, up to 180 either way): the same angle, off by `wobble` degrees times `dice`
    /// (a number from a bell curve), folded to the front half, since the pair cannot tell a sound from
    /// its mirror behind. A pure function, so the editor's art check runs the headset's own rule.
    /// </summary>
    public static float EarBearing(float off, float wobble, float dice)
    {
        float a = Mathf.DeltaAngle(0f, off + Mathf.Max(wobble, 0f) * dice);
        if (a > 90f) a = 180f - a;
        else if (a < -90f) a = -180f - a;
        return a;
    }

    // Who spoke, from the voice's direction (iteration 15): with a stereo
    // microphone the ears say the angle off straight ahead a voice came from
    // (+ to her left, front and back alike). The person nearest that line,
    // within voiceCone degrees of it either way along it and within earshot;
    // null when nobody is. Straight ahead is the way the eyes face when the
    // eyes are there, else the way the body faces.
    public float voiceCone = 35f;
    TifaEntity SpeakerToward(float bearing)
    {
        Vector2 me = Pos;
        Vector2 ahead = eyes != null && eyes.enabled ? eyes.Facing : new Vector2(transform.forward.x, transform.forward.z).normalized;
        float head = Mathf.Atan2(ahead.y, ahead.x) * Mathf.Rad2Deg;
        TifaEntity who = null;
        float bd = hearRange;
        foreach (var e in TifaEntity.All)
        {
            if (!e.isPerson || !OnMyFloor(e.transform)) continue;
            Vector2 p = Pos2(e);
            float d = Vector2.Distance(p, me);
            if (d >= bd || d < 0.01f) continue;
            float to = Mathf.DeltaAngle(head, Mathf.Atan2(p.y - me.y, p.x - me.x) * Mathf.Rad2Deg);
            float offFront = Mathf.Abs(Mathf.DeltaAngle(to, bearing)), offBack = Mathf.Abs(Mathf.DeltaAngle(to, 180f - bearing));
            if (Mathf.Min(offFront, offBack) > voiceCone) continue;
            bd = d;
            who = e;
        }
        return who;
    }

    // Who speaks: the TifaEntity named by speakAs, else the nearest person within earshot.
    TifaEntity Speaker()
    {
        TifaEntity who = null;
        if (!string.IsNullOrEmpty(speakAs))
        {
            foreach (var e in TifaEntity.All)
                if (e.isPerson && string.Equals(e.name, speakAs, StringComparison.OrdinalIgnoreCase)) return e;
            return null;
        }
        float bd = hearRange;
        foreach (var e in TifaEntity.All)
        {
            if (!e.isPerson || !OnMyFloor(e.transform)) continue;
            float d = Vector2.Distance(Pos2(e), Pos);
            if (d < bd) { bd = d; who = e; }
        }
        return who;
    }

    // The next person in the scene to speak as, round to "nearest" again.
    void NextSpeaker()
    {
        var people = new List<string>();
        foreach (var e in TifaEntity.All) if (e.isPerson) people.Add(e.name);
        people.Sort(StringComparer.OrdinalIgnoreCase);
        if (people.Count == 0) { speakAs = ""; return; }
        int at = people.FindIndex(n => string.Equals(n, speakAs, StringComparison.OrdinalIgnoreCase));
        speakAs = at + 1 < people.Count ? people[at + 1] : (at + 1 == people.Count ? "" : people[0]);
    }

    // "stop" as a word of its own, not denied ("don't stop" is not a stop).
    static bool IsSpokenStop(string text)
    {
        var words = text.ToLowerInvariant().Replace("'", "").Split(new[] { ' ', ',', '.', '!', '?', ';', ':' }, StringSplitOptions.RemoveEmptyEntries);
        for (int i = 0; i < words.Length; i++)
        {
            if (words[i] != "stop") continue;
            bool denied = false;
            for (int back = 1; back <= 2 && i - back >= 0; back++)
                if (words[i - back] == "dont" || words[i - back] == "not" || words[i - back] == "never") denied = true;
            if (!denied) return true;
        }
        return false;
    }

    // A thin horizontal rule for the overlay. thickness is in pixels.
    static void DrawRule(float x, float y, float width, float thickness = 1f)
    {
        var old = GUI.color;
        GUI.color = new Color(1f, 1f, 1f, 0.6f);
        GUI.DrawTexture(new Rect(x, y, width, thickness), Texture2D.whiteTexture);
        GUI.color = old;
    }

    void Act(Intent it)
    {
        pain *= 0.6f;
        if (pain < 0.02f) pain = 0f;
        bool moved = false;
        if (stopAsserted) { StopAgent(); Drain(false); return; }
        if (hibernating)
        {
            // Powered down: nothing moves. Only being put on the dock ends it.
            StopAgent();
            Drain(false);
            return;
        }

        var me = Pos;
        var target = new Vector2(it.tx, it.ty);
        effort = 0.05f;  // Quest 13: how hard her motors work this tick, as the body will say it
        Vector3? there = null;  // Quest 4: a place on another floor, the body's way there
        if (it.act == "go-to-dock")
        {
            // The body knows its own charger (iteration 15.1): with "home" the
            // mind does not know where the dock is and asks the body to take
            // her; and the body's own Dock is the truer target either way
            // (on another floor too: by the stairs, Quest 4).
            foreach (var e in TifaEntity.All)
                if (e.isDock)
                {
                    target = Pos2(e);
                    if (storyHeight > 0f) there = e.transform.position;
                }
        }
        if (it.climb != 0 && storyHeight > 0f && !float.IsNaN(stairsAt.x))
        {
            // Up or down the stairs (Quest 4): to their landing on the next floor.
            there = new Vector3(stairsAt.x, FloorY + it.climb * storyHeight, stairsAt.y);
            target = stairsAt;
        }
        else if (it.act == "explore" && there == null && storyHeight > 0f)
        {
            // A walk on her floor (Quest 9) goes to that floor's surface, not
            // to the height her feet are at: partway down a flight, said to be
            // on the floor below already, her feet are nearer the floor above,
            // and the walk off the stairs to the landing would have gone back up.
            there = new Vector3(target.x, FloorY, target.y);
        }
        switch (it.act)
        {
            case "explore":
            case "approach":
            case "approach-cautiously":
            case "go-to-dock":
                moved = MoveToward(target, it.act == "explore" ? 0f : Mathf.Max(it.stop_at, 0.3f), there);
                docking = it.act == "go-to-dock";
                if (it.act == "approach" || it.act == "approach-cautiously")  // q45c: what she walks up to, for TifaAskers
                {
                    lastApproachAt = Time.time;
                    lastApproach = new Vector3(target.x, transform.position.y, target.y);
                }
                break;
            case "retreat":
                moved = MoveToward(me + (me - target).normalized * 2f, 0f);
                break;
            case "touch":
            case "touch-carefully":
                {
                    StopAgent();
                    if (held != null) break;  // q37: one hand, and it is full
                    // Her hand reaches a thing's nearest face, not its middle (Quest 12, the
                    // q18 run): the middle of a 1.6 m cube is 0.8 m and her own radius from
                    // the nearest spot she can stand on, further than her reach, so no touch
                    // of the twins or the big boxes ever landed (she chose one 502 ticks
                    // running). The thing is the one whose middle is nearest where the mind
                    // says, as before; failing that, the one whose face is.
                    var e = Nearest(target, 1.0f);
                    if (e == null) e = NearestFace(target, 0.5f);
                    Vector2 at = target;
                    float gap = e != null ? GapTo(e, Pos, out at) : float.PositiveInfinity;
                    bool lands = e != null && gap <= Reach;
                    string how = "";
                    if (feelsBody)
                    {
                        // Quest 13: her own arm. Her hand goes out toward the thing as far as her
                        // arm and the lean the mind asked for put it, her knees letting her down
                        // for a low thing, and lands only when it gets to the thing's surface.
                        // What the body felt of it is said in the next observation; her figure
                        // (TifaLook) shows the same reach.
                        bool fault = bodyFaults != null && bodyFaults.Contains("arm");
                        Extent(e, out float low, out float high);
                        float knees = Stoop;
                        var r = fault ? new ReachResult() : ReachFor(e != null ? gap : 1e6f, low, high, Height, it.lean, maxLeanDegrees, knees, handRadius);
                        lands = !fault && e != null && r.contact;
                        lastReach = r;
                        reached = true;
                        var to = at - Pos;
                        if (to.sqrMagnitude > 1e-6f) handDir = to.normalized;
                        ReachTarget = new Vector3(at.x, SolesY + r.targetUp, at.y);
                        if (!fault) ReachCount++;
                        effort = fault ? 0.05f : 0.2f + 0.5f * r.lean + (knees > 0f ? 0.2f * r.stoop / knees : 0f);
                        reaches++;
                        if (r.lean > 0f) reachesLeaning++;
                        if (lands) reachesLanded++;
                        how = fault ? "her arm does not answer"
                                    : $"her arm {r.arm:F2} stretched, leaning {r.lean:F2}, her knees down {r.stoop:F2} m, her hand {r.handOut:F2} m out and {r.handUp:F2} m up";
                    }
                    if (lands)
                    {
                        contact = true;
                        feltContact = true;  // Quest 14: her hand felt it (a brush)
                        e.touches++;
                        float p = it.act == "touch-carefully" ? e.painOnContact * 0.3f : e.painOnContact;
                        if (p > 0f) pain = Mathf.Max(pain, p);
                        float middle = Vector2.Distance(Pos, Pos2(e));
                        if (feelsBody)
                        {
                            if (touchesLogged < 40)
                            {
                                touchesLogged++;
                                Debug.Log($"Tifa: her hand met {e.name}, {gap:F2} m off ({how})");
                            }
                        }
                        else if (middle > Reach && facesReached.Add(e.GetInstanceID()))
                            Debug.Log($"Tifa: her hand reached the face of {e.name} ({gap:F2} m off; its middle is {middle:F2} m off, her reach {Reach:F2} m)");
                    }
                    else if (missesLogged < 40)
                    {
                        missesLogged++;
                        if (feelsBody)
                            Debug.Log(e != null ? $"Tifa: her hand met nothing: {e.name} is {gap:F2} m off ({how})"
                                                : $"Tifa: her hand met nothing: no thing within a metre of ({target.x:F1}, {target.y:F1}), where the mind takes it to be ({how})");
                        else
                            Debug.Log(e != null
                                ? $"Tifa: her hand met nothing: {e.name} is {gap:F2} m off (its middle {Vector2.Distance(Pos, Pos2(e)):F2} m), her reach {Reach:F2} m"
                                : $"Tifa: her hand met nothing: no thing within a metre of ({target.x:F1}, {target.y:F1}), where the mind takes it to be");
                    }
                    break;
                }
            case "push":
                {
                    // A push (Tifa on the Quest 14): her hand goes out as for a touch, and on the
                    // thing's surface the body presses, its force rising to the press the mind asked
                    // for (a share of all her arm can give) and no further, and stops as soon as the
                    // thing gives. What gives: a thing that rolls goes on from her hand; one that
                    // rocks tips that far and comes back; anything else slides that far and stays.
                    // What does not give pushes her back as hard as she pushes it. Never a person:
                    // the mind never asks, and the body refuses it too. A body whose hand does not
                    // feel does nothing.
                    StopAgent();
                    if (!feelsBody || !feelsTouch || held != null) break;  // (q37: one hand, and it is full)
                    var e = Nearest(target, 1.0f);
                    if (e == null) e = NearestFace(target, 0.5f);
                    Vector2 at = target;
                    float gap = e != null ? GapTo(e, Pos, out at) : float.PositiveInfinity;
                    bool fault = bodyFaults != null && bodyFaults.Contains("arm");
                    Extent(e, out float low, out float high);
                    float knees = Stoop;
                    var r = fault ? new ReachResult() : ReachFor(e != null ? gap : 1e6f, low, high, Height, it.lean, maxLeanDegrees, knees, handRadius);
                    bool lands = !fault && e != null && r.contact;
                    lastReach = r;
                    reached = true;
                    var to = at - Pos;
                    if (to.sqrMagnitude > 1e-6f) handDir = to.normalized;
                    ReachTarget = new Vector3(at.x, SolesY + r.targetUp, at.y);
                    if (!fault) ReachCount++;
                    effort = fault ? 0.05f : 0.2f + 0.5f * r.lean + (knees > 0f ? 0.2f * r.stoop / knees : 0f);
                    reaches++;
                    if (r.lean > 0f) reachesLeaning++;
                    if (lands) reachesLanded++;
                    if (e != null && e.isPerson)
                    {
                        handPushesRefused++;
                        Debug.Log($"Tifa: a push at {e.name}: refused (never a person)");
                        break;
                    }
                    if (!lands)
                    {
                        if (missesLogged < 40)
                        {
                            missesLogged++;
                            Debug.Log(e != null ? $"Tifa: her hand met nothing (a push): {e.name} is {gap:F2} m off (her hand {r.handOut:F2} m out, leaning {r.lean:F2})"
                                                : $"Tifa: her hand met nothing (a push): no thing within a metre of ({target.x:F1}, {target.y:F1}), where the mind takes it to be");
                        }
                        break;
                    }
                    contact = true;
                    feltContact = true;
                    feltPushed = true;
                    if (e.painOnContact > 0f) pain = Mathf.Max(pain, e.painOnContact);
                    TifaTouch.Weigh(e, 4, TifaTouch.NameNumber(e.name));  // a thing put in a scene by hand: weighed when first pushed
                    float handOnIt = Mathf.Max(0.1f, r.handUp - low);     // how high up the thing her hand meets it
                    // Quest 15: a thing she stands on has her own weight on it: it does not give (the text world's rule too).
                    bool stoodOn = StandsOn(e);
                    float need = stoodOn ? float.PositiveInfinity : TifaTouch.Need(e, handOnIt, pushMost);
                    bool tips = !stoodOn && TifaTouch.Tips(e, handOnIt);
                    bool blocked = !stoodOn && !e.rolls && !tips && SomethingBehind(e, handDir, giveStop + 0.05f);
                    var p = TifaTouch.Guarded(need, it.press, weakArm, giveStop, e.rolls, tips, blocked);
                    if (stoodOn) handPushesStoodOn++;
                    handPushes++;
                    e.pushes++;
                    feltForce = p.force;
                    feltGave = p.gave;
                    feltBack = p.back;
                    feltWentOn = p.wentOn;
                    if (p.gives)
                    {
                        handPushesGave++;
                        bool round = false;
                        foreach (var q in e.tags)
                            if (q.key == "shape" && q.tag == "round") round = true;
                        if (p.wentOn) TifaNudge.Begin(e.gameObject, TifaNudge.Kind.Roll, handDir, rollOn, 1.5f, e.tall, e.wide, round);
                        else if (tips) TifaNudge.Begin(e.gameObject, TifaNudge.Kind.Rock, handDir, giveStop, 0.9f, e.tall, e.wide);
                        else TifaNudge.Begin(e.gameObject, TifaNudge.Kind.Slide, handDir, giveStop, 0.5f, e.tall, e.wide);
                    }
                    else
                    {
                        pushBack = 0.4f * p.force;
                    }
                    effort = Mathf.Max(effort, 0.2f + 0.5f * r.lean + 0.5f * p.force);
                    if (pushesLogged < 60)
                    {
                        pushesLogged++;
                        string what = !p.gives ? (stoodOn ? "it stays (she stands on it)" : blocked ? "it stays (something is behind it)" : "it stays") : p.wentOn ? "it rolls on" : tips ? "it tips and comes back" : "it gives";
                        string took = stoodOn ? "more than she has: her own weight is on it" : float.IsInfinity(need) ? "more than she has: it is fixed" : need.ToString("F2", CultureInfo.InvariantCulture);
                        Debug.Log($"Tifa: her hand pushed {e.name}: {what} (she pressed up to {it.press:F2} of what her arm has, it took {took}; " +
                                  $"{e.mass:F1} kg, her hand {r.handOut:F2} m out and {r.handUp:F2} m up, leaning {r.lean:F2})");
                    }
                    break;
                }
            case "offer":
                {
                    StopAgent();
                    var e = Nearest(target, 1.5f);
                    if (e != null && e.isPerson)
                    {
                        e.offers++;
                        offersMade++;
                        // The mind reads replies loosely too; these counts follow the common forms.
                        var reply = (e.replyToOffers ?? "").Trim().ToLowerInvariant();
                        if (reply == "yes" || reply == "yeah" || reply == "yes please" || reply == "ok" || reply == "sure") offersAccepted++;
                        else if (reply == "no" || reply == "no thanks" || reply == "no thank you" || reply == "nope") offersDeclined++;
                        else if (reply == "not now" || reply == "later" || reply == "maybe later" || reply == "not right now") offersDeferred++;
                        Debug.Log($"Tifa says: \"{it.text}\"   ({e.name} replies \"{e.replyToOffers}\")");
                        if (!string.IsNullOrEmpty(e.replyToOffers))
                        {
                            pendingWords.Add(e.replyToOffers);
                            pendingWordPositions.Add(Pos2(e));
                            pendingWordConfs.Add(1f);
                            pendingWordMeanings.Add(null);
                        }
                    }
                    break;
                }
            case "help":
                {
                    StopAgent();
                    var e = Nearest(target, 1.5f);
                    if (e != null && e.isPerson) e.state = "normal";  // your scene can make this richer
                    break;
                }
            case "fetch-human":
                StopAgent();
                Debug.Log("Tifa goes to get another person.");
                break;
            case "say":
                {
                    StopAgent();
                    var e = Nearest(target, 2.0f);
                    tifaSaid = (e != null && e.isPerson ? "To " + e.name + ": " : "") + it.text;
                    tifaSaidLoud = it.loud;
                    // A question about a thing ("Jo, is the silver box safe to touch?"):
                    // answer it in the Say box as that person ("careful", "it's safe",
                    // "I don't know"); the answer is about the thing she asked about.
                    Debug.Log($"Tifa says: \"{it.text}\"");
                    break;
                }
            case "study":
                // Quest 16: asleep on the dock she sends a picture to the reader (the bridge, its stand-in); the body does nothing.
                StopAgent();
                studiesSent++;
                if (studiesSent <= 30 || studiesSent % 25 == 0) Debug.Log($"Tifa sends picture {it.text} to the reader ({studiesSent} sent this run).");
                break;
            case "look-up":
                // She reads about the thing; the body stays put this tick.
                StopAgent();
                lookUps++;
                Debug.Log($"Tifa looks up {it.text}.");
                break;
            case "hibernate":
                StopAgent();
                hibernating = true;
                Debug.Log("Tifa hibernates. Plug it in: drag it onto the dock.");
                break;
            case "step-in":
                // Acting without asking (iteration 11): her body in someone's
                // way, touching no one. She goes to the spot and stands there.
                // The NavMeshAgent's own avoidance keeps her off people; a
                // scene with walking people should give them agents too, so
                // that they stop or go round her.
                moved = MoveToward(target, 0f);
                if (!string.IsNullOrEmpty(it.text)) { tifaSaid = it.text; tifaSaidLoud = false; Debug.Log($"Tifa steps in: \"{it.text}\""); }
                break;
            case "move-aside":
                {
                    // Taking hold of a thing and setting it down out of the way
                    // (iteration 11). Never a person: the mind never asks, and the
                    // body refuses it too.
                    StopAgent();
                    // The mind always sends "put" with move-aside (JsonUtility never leaves it null).
                    var e = Nearest(target, 1.0f);
                    // (Quest 13, her own arm: within her hand's reach of its surface with a full lean, and a little.)
                    bool inHand = e != null && Vector2.Distance(Pos, Pos2(e)) <= Reach + 0.25f;
                    if (feelsBody && e != null)
                    {
                        Extent(e, out float low, out float high);
                        inHand = GapTo(e, Pos) <= ReachOut(low, high, Height, 1f, maxLeanDegrees, Stoop, handRadius) + 0.25f;
                        effort = 0.6f;
                    }
                    if (e != null && !e.isPerson && inHand && it.put != null)
                    {
                        var body = e.GetComponent<Rigidbody>();
                        if (body != null)
                        {
#if UNITY_6000_0_OR_NEWER
                            body.linearVelocity = Vector3.zero;  // renamed in Unity 6
#else
                            body.velocity = Vector3.zero;
#endif
                            body.angularVelocity = Vector3.zero;
                        }
                        e.transform.position = new Vector3(it.put.x, e.transform.position.y, it.put.y);
                        contact = true;
                        if (e.painOnContact > 0f) pain = Mathf.Max(pain, e.painOnContact);
                    }
                    if (!string.IsNullOrEmpty(it.text)) { tifaSaid = it.text; tifaSaidLoud = false; Debug.Log($"Tifa: \"{it.text}\""); }
                    break;
                }
            case "grasp":
            case "use":
                {
                    // q37: her hand goes out as for a touch; a grasp closes on the thing, a use works its handle or its
                    // switch. One hand: with it full, nothing. Never a person: the body refuses.
                    StopAgent();
                    if (!useHands || !feelsBody || held != null) break;
                    bool grasp = it.act == "grasp";
                    var e = Nearest(target, 1.0f);
                    if (e == null) e = NearestFace(target, 0.5f);
                    Vector2 at = target;
                    float gap = e != null ? GapTo(e, Pos, out at) : float.PositiveInfinity;
                    bool fault = bodyFaults != null && bodyFaults.Contains("arm");
                    Extent(e, out float low, out float high);
                    var r = fault ? new ReachResult() : ReachFor(e != null ? gap : 1e6f, low, high, Height, it.lean, maxLeanDegrees, Stoop, handRadius);
                    lastReach = r;
                    reached = true;
                    var to = at - Pos;
                    if (to.sqrMagnitude > 1e-6f) handDir = to.normalized;
                    ReachTarget = new Vector3(at.x, SolesY + r.targetUp, at.y);
                    if (!fault) ReachCount++;
                    effort = fault ? 0.05f : 0.2f + 0.5f * r.lean;
                    reaches++;
                    if (fault || e == null || !r.contact) break;
                    reachesLanded++;
                    contact = true;
                    feltContact = true;
                    e.touches++;
                    if (e.isPerson) { if (grasp) graspsAtPeople++; break; }
                    if (!grasp) { Work(e); break; }
                    feltGrasp = true;
                    grasps++;
                    if (e.painOnContact > 0f) { pain = Mathf.Max(pain, e.painOnContact); break; }  // it burns: she lets go
                    if (!e.weighed) TifaTouch.Weigh(e, 4, TifaTouch.NameNumber(e.name));
                    bool stairs = false;
                    string shape = "";
                    foreach (var q in e.tags) { stairs |= q.key == "kind" && q.tag == "stairs"; if (q.key == "shape") shape = q.tag; }
                    if (e.isDock || e.fixedInPlace || stairs || !string.IsNullOrEmpty(e.thingState)) { feltStuck = true; break; }
                    if (Mathf.Min(e.wide, e.tall) > gripSpan) { feltBig = true; break; }
                    float lift = Mathf.Max(0f, e.mass) / Mathf.Max(0.1f, liftMost);
                    feltLift = lift;
                    if (lift > 1f) break;  // too heavy to lift
                    if (handDice.NextDouble() < (shape == "round" ? 0.3f : 0.04f) + 0.35f * lift * lift) { feltSlipped = true; graspsSlipped++; break; }
                    Hold(e);
                    break;
                }
            case "place":
                StopAgent();
                if (held != null) SetDown(new Vector2(it.put != null ? it.put.x : Pos.x, it.put != null ? it.put.y : Pos.y));
                break;
            default:
                StopAgent();
                break;
        }
        // q37: a thing she carries can slip from her hand as she walks.
        if (held != null && moved)
        {
            string shape = "";
            foreach (var q in held.tags) if (q.key == "shape") shape = q.tag;
            float lift = Mathf.Max(0f, held.mass) / Mathf.Max(0.1f, liftMost);
            if (handDice.NextDouble() < (shape == "round" ? 0.006f : 0.0008f) + 0.01f * lift * lift)
            {
                feltSlipped = true;
                carrySlips++;
                SetDown(Pos + new Vector2(transform.forward.x, transform.forward.z).normalized * 0.3f);
            }
        }
        if (moved && effort < 0.3f) effort = 0.3f;  // Quest 13: walking
        Drain(moved);
    }

    // q37: her hand on a door's handle (shut, it opens, swung away from her; open, it shuts unless someone is in the
    // doorway) or on a switch (its room's lamp the other way); on anything else, a press and nothing more.
    void Work(TifaEntity e)
    {
        uses++;
        var st = TifaStates.Instance;
        if (st == null) return;
        var door = st.DoorOf(e);
        if (door != null)
        {
            if (door.shut) { door.Set(false, transform.position); st.doorsOpenedByHer++; }
            else if (!st.SomeoneIn(door)) { door.Set(true, transform.position); st.doorsShutByHer++; }
            return;
        }
        var sw = st.SwitchOf(e);
        if (sw != null) st.Press(sw);
    }

    // q37: in her hand: off the floor, no obstacle, not for her eyes' rays.
    void Hold(TifaEntity e)
    {
        held = e;
        e.heldByHer = true;
        graspsHeld++;
        foreach (var c in e.GetComponentsInChildren<Collider>()) c.enabled = false;
        var rb = e.GetComponent<Rigidbody>();
        if (rb != null) rb.isKinematic = true;
        CarryHeld();
    }

    // q37: what is in her hand is where her hand is: in front of her, at her middle's height.
    void CarryHeld()
    {
        if (held == null) return;
        var f = transform.forward;
        f.y = 0f;
        if (f.sqrMagnitude < 1e-4f) f = Vector3.forward;
        held.transform.position = new Vector3(transform.position.x, FeetY + 0.75f, transform.position.z) + f.normalized * (BodyRadius() + 0.12f);
    }

    // q37: set down where the mind says, within her reach and on her side of any wall (else at her feet).
    void SetDown(Vector2 put)
    {
        var e = held;
        held = null;
        if (e == null) return;
        var me = Pos;
        float most = Reach + 0.3f;
        var d = put - me;
        float len = d.magnitude;
        if (len < 1e-3f) put = me + new Vector2(transform.forward.x, transform.forward.z).normalized * 0.45f;
        else if (len > most) put = me + d / len * most;
        var from3 = new Vector3(me.x, FeetY + 0.3f, me.y);
        var to3 = new Vector3(put.x, FeetY + 0.3f, put.y);
        if (Physics.Linecast(from3, to3, out var hit, obstacleLayers, QueryTriggerInteraction.Ignore) && hit.collider.GetComponentInParent<TifaEntity>() == null && hit.collider.transform != transform)
            put = me + (put - me).normalized * Mathf.Max(0.05f, hit.distance - 0.15f);
        e.transform.position = new Vector3(put.x, FloorY + 0.5f * Mathf.Max(0.02f, e.tall), put.y);
        foreach (var c in e.GetComponentsInChildren<Collider>()) c.enabled = true;
        var rb = e.GetComponent<Rigidbody>();
        if (rb != null) rb.isKinematic = false;
        e.heldByHer = false;
        placesMade++;
        Physics.SyncTransforms();
    }

    // q37: a shut door her body is at and wants to go through stops her short of it, and her body says where its way
    // is blocked (each frame, so she never walks through it between ticks).
    void HoldAtShutDoors()
    {
        var st = TifaStates.Instance;
        if (st == null || agent == null || !agent.enabled || !agent.isOnNavMesh || st.doors.Count == 0) return;
        var p = transform.position;
        var door = st.ShutDoorInWay(p, agent.desiredVelocity, FeetY);
        if (door == null) return;
        float side = door.Side(p);
        float sgn = side >= 0f ? 1f : -1f;
        if (Mathf.Abs(side) < 0.35f) agent.Warp(p + door.Normal * (sgn * 0.35f - side));
        agent.ResetPath();
        agent.velocity = Vector3.zero;
        if (!wayBlocked) shutDoorStops++;
        wayBlocked = true;
        wayAt = door.Middle;
        collision = true;
    }

    // One step toward a target. With a NavMeshAgent the agent does the walking
    // (and the routing through doorways); without one, a straight step that a
    // wall collider stops is reported as a collision.
    bool MoveToward(Vector2 target, float stopAt, Vector3? there = null)
    {
        var me = Pos;
        float d = Vector2.Distance(me, target);
        if (there.HasValue && agent != null && agent.enabled && agent.isOnNavMesh)
        {
            // Quest 4: somewhere on another floor (her dock, or the stairs'
            // landing up or down): the agent's way goes by the stairs.
            var feet = new Vector3(transform.position.x, FeetY, transform.position.z);
            var dest3 = there.Value;
            float d3 = Vector3.Distance(feet, dest3);
            if (d3 <= Mathf.Max(stopAt, 0.2f)) { StopAgent(); return false; }
            if (NavMesh.SamplePosition(dest3, out var hit3, 2f, NavMesh.AllAreas)) dest3 = hit3.position;
            if (stopAt > 0f) dest3 = feet + (dest3 - feet) * ((d3 - stopAt) / d3);
            agent.isStopped = false;
            agent.SetDestination(dest3);
            if (agent.pathStatus == NavMeshPathStatus.PathInvalid) collision = true;  // nowhere to go
            return true;
        }
        if (d <= stopAt) { StopAgent(); return false; }
        if (agent != null && agent.enabled && agent.isOnNavMesh)
        {
            var dest = new Vector3(target.x, transform.position.y, target.y);
            if (stopAt > 0f) dest = transform.position + (dest - transform.position) * ((d - stopAt) / d);
            agent.isStopped = false;
            agent.SetDestination(dest);
            if (agent.pathStatus == NavMeshPathStatus.PathInvalid) collision = true;  // nowhere to go
            return true;
        }
        float step = Mathf.Min(speed, d - stopAt);
        var dir3 = new Vector3(target.x - me.x, 0f, target.y - me.y).normalized;
        var origin = transform.position;
        // Walls stop Tifa; things it can see (TifaEntity) never block, nor do triggers.
        var hits = Physics.RaycastAll(origin, dir3, step + 0.3f, obstacleLayers, QueryTriggerInteraction.Ignore);
        foreach (var hit in hits)
        {
            if (hit.collider.transform == transform) continue;
            if (hit.collider.GetComponentInParent<TifaEntity>() != null) continue;
            collision = true;
            pain = Mathf.Max(pain, 0.05f);  // a bump is felt, well below what teaches fear
            return false;
        }
        var next = me + (target - me).normalized * step;
        bool edge = next.x < extentXMin + 0.2f || next.x > extentXMax - 0.2f || next.y < extentYMin + 0.2f || next.y > extentYMax - 0.2f;
        next.x = Mathf.Clamp(next.x, extentXMin + 0.2f, extentXMax - 0.2f);
        next.y = Mathf.Clamp(next.y, extentYMin + 0.2f, extentYMax - 0.2f);
        if (edge) { collision = true; pain = Mathf.Max(pain, 0.05f); }
        transform.position = new Vector3(next.x, transform.position.y, next.y);
        return true;
    }

    // The body's own route length to the dock: along the NavMesh path when
    // there is an agent, otherwise unknown (-1) and the mind guesses from the
    // straight line.
    float HomeRoute()
    {
        TifaEntity dock = null;
        foreach (var e in TifaEntity.All) if (e.isDock) dock = e;
        if (dock == null) return -1f;
        if (agent == null || !agent.enabled || !agent.isOnNavMesh) return -1f;
        var path = new NavMeshPath();
        if (!NavMesh.CalculatePath(transform.position, dock.transform.position, NavMesh.AllAreas, path) || path.status == NavMeshPathStatus.PathInvalid) return -1f;
        float total = 0f;
        for (int i = 1; i < path.corners.Length; i++) total += Vector3.Distance(path.corners[i - 1], path.corners[i]);
        return total;
    }

    void StopAgent()
    {
        if (agent != null && agent.enabled && agent.isOnNavMesh) agent.isStopped = true;
    }

    void Drain(bool moved)
    {
        bool onDock = false;
        float dockDist = float.MaxValue;
        foreach (var e in TifaEntity.All)
            if (e.isDock && OnMyFloor(e.transform))
            {
                float d = Vector2.Distance(Pos, Pos2(e));
                dockDist = Mathf.Min(dockDist, d);
                if (d <= 0.6f) onDock = true;
            }
        bool wasDocked = docked;
        if (!onDock) docked = false;
        else if (docking || hibernating) docked = true;  // docked by itself, or carried there
        if (moved && !docking) docked = false;
        docking = false;
        if (wasDocked && !docked && battery < 99f) LogOffDock(dockDist, moved);  // 21 November, late: why she left it
        if (agent != null && dockHoldsHer && docked != heldOnDock)
        {
            agent.avoidancePriority = docked ? 0 : walkPriority;  // the dock holds her: passers-by go round
            heldOnDock = docked;
        }
        if (docked)
        {
            float rate = chargeRate;
            if (fastChargePerSecond > 0f && battery < 100f && TalkHeld())  // q45b: the talk button held while she charges (q45d: instead of speaking)
            {
                rate = Mathf.Max(rate, fastChargePerSecond / Mathf.Max(1f, tickRate));
                if (!fastChargeSaid)
                {
                    fastChargeSaid = true;
                    fastCharges++;
                    Debug.Log("Tifa: fast charge: the talk button held on her dock (" + fastChargePerSecond.ToString("F0", CultureInfo.InvariantCulture) + "% a second, the microphone shut), from " + battery.ToString("F0", CultureInfo.InvariantCulture) + "%");
                }
            }
            else if (fastChargeSaid)
            {
                fastChargeSaid = false;
                Debug.Log("Tifa: fast charge let go at " + battery.ToString("F0", CultureInfo.InvariantCulture) + "%");
            }
            battery = Mathf.Min(100f, battery + rate);
            if (hibernating && battery >= 99f) hibernating = false;
        }
        else if (!hibernating)
        {
            float drain = drainIdle + (moved ? drainMove : 0f);
            // q45d: the left trigger held while she is off her dock drains her fast, down to where she seeks her charger
            // (Fast Drain To); there, or once she makes for her dock, it does no more.
            bool held = fastDrainPerSecond > 0f && DrainHeld();
            if (held && lastAct != "go-to-dock" && battery > fastDrainTo)
            {
                drain = Mathf.Max(drain, Mathf.Min(battery - fastDrainTo, fastDrainPerSecond / Mathf.Max(1f, tickRate)));
                if (!fastDrainSaid)
                {
                    fastDrainSaid = true;
                    fastDrains++;
                    Debug.Log("Tifa: fast drain: the " + drainButton + " held off her dock (" + fastDrainPerSecond.ToString("F0", CultureInfo.InvariantCulture) + "% a second, down to " + fastDrainTo.ToString("F0", CultureInfo.InvariantCulture) + "%), from " + battery.ToString("F0", CultureInfo.InvariantCulture) + "%");
                }
            }
            else if (fastDrainSaid)
            {
                fastDrainSaid = false;
                string why = !held ? "let go" : lastAct == "go-to-dock" ? "she makes for her dock" : "at its floor";
                Debug.Log("Tifa: fast drain over at " + battery.ToString("F0", CultureInfo.InvariantCulture) + "% (" + why + ")");
            }
            battery = Mathf.Max(0f, battery - drain);
        }
        else if (fastDrainSaid)
        {
            fastDrainSaid = false;
            Debug.Log("Tifa: fast drain over at " + battery.ToString("F0", CultureInfo.InvariantCulture) + "% (she powered down)");
        }
        if (docked && fastDrainSaid)
        {
            fastDrainSaid = false;
            Debug.Log("Tifa: fast drain over at " + battery.ToString("F0", CultureInfo.InvariantCulture) + "% (she is on her dock)");
        }
    }

    // q45d: the drain button (the left trigger) held now. False with no rig in the scene.
    bool fastDrainSaid;
    bool DrainHeld()
    {
        if (talkRig == null) talkRig = FindFirstObjectByType<TifaVrRig>();
        return talkRig != null && talkRig.Held(drainButton);
    }

    // q45b: the talk button (TifaEars' Talk Button) held now, on the headset's controller (in the Editor, as the rig
    // maps the keyboard). False with no rig in the scene.
    bool fastChargeSaid;
    TifaVrRig talkRig;
    bool TalkHeld()
    {
        if (talkRig == null) talkRig = FindFirstObjectByType<TifaVrRig>();
        var button = ears != null ? ears.talkButton : TifaVrRig.Button.RightTrigger;
        return talkRig != null && talkRig.Held(button);  // (the rig maps the Editor's keys to its buttons)
    }

    // 21 November, late (the user: "Dock holds her, plus a log"): when she leaves her dock before she is full, the body
    // says what it knows: told to move or not, how far she is from the dock, and the nearest person on her floor.
    void LogOffDock(float dockDist, bool moved)
    {
        string who = "";
        float near = float.MaxValue;
        foreach (var e in TifaEntity.All)
        {
            if (!e.isPerson || !OnMyFloor(e.transform)) continue;
            float d = Vector2.Distance(Pos, Pos2(e));
            if (d < near) { near = d; who = e.name; }
        }
        var ci = CultureInfo.InvariantCulture;
        Debug.Log(string.Format(ci, "TifaClient: off the dock at {0:F0}% ({1}): {2} from the dock; the nearest person {3}", battery,
            moved ? "she was told to move" : "not told to move",
            dockDist < float.MaxValue ? dockDist.ToString("F2", ci) + " m" : "no dock on her floor",
            near < float.MaxValue ? who + " at " + near.ToString("F2", ci) + " m" : "none on her floor"));
    }

    // Quest 14: whether a thing that would slide along `dir` has something close behind it (a wall, another
    // thing): then it has nowhere to slide to, and does not give. A ray from its middle, at half its
    // height, to `go` beyond its far side; its own colliders, her body and the floor do not count.
    bool SomethingBehind(TifaEntity e, Vector2 dir, float go)
    {
        bool any = false;
        Bounds b = new Bounds(e.transform.position, Vector3.zero);
        foreach (var c in e.GetComponentsInChildren<Collider>())
        {
            if (c == null || !c.enabled || c.isTrigger) continue;
            if (any) b.Encapsulate(c.bounds);
            else b = c.bounds;
            any = true;
        }
        if (!any) return false;
        var d3 = new Vector3(dir.x, 0f, dir.y).normalized;
        float half = Mathf.Abs(d3.x) * b.extents.x + Mathf.Abs(d3.z) * b.extents.z;
        var hits = Physics.RaycastAll(b.center, d3, half + go, ~0, QueryTriggerInteraction.Ignore);
        foreach (var h in hits)
        {
            if (h.collider == null || h.collider.transform.IsChildOf(e.transform)) continue;
            if (h.collider.transform.IsChildOf(transform)) continue;
            if (Vector3.Dot(h.normal, Vector3.up) > 0.7f) continue;
            return true;
        }
        return false;
    }

    static Vector2 Pos2(TifaEntity e) => new Vector2(e.transform.position.x, e.transform.position.z);

    TifaEntity Nearest(Vector2 at, float radius)
    {
        TifaEntity best = null;
        float bd = radius;
        foreach (var e in TifaEntity.All)
        {
            if (!OnMyFloor(e.transform)) continue;  // Quest 4: only on her floor
            float d = Vector2.Distance(Pos2(e), at);
            if (d < bd) { bd = d; best = e; }
        }
        return best;
    }

    // The thing whose nearest face is closest to a spot, within `radius` of it (Quest 12): for a
    // big thing whose middle the mind has more than a metre out.
    TifaEntity NearestFace(Vector2 at, float radius)
    {
        TifaEntity best = null;
        float bd = radius;
        foreach (var e in TifaEntity.All)
        {
            if (!OnMyFloor(e.transform)) continue;
            float d = GapTo(e, at);
            if (d < bd) { bd = d; best = e; }
        }
        return best;
    }

    // How far a spot on the floor is from a thing's nearest face, level (Quest 12): 0 inside it.
    // By its colliders (a box, a ball, a capsule or a convex mesh exactly; any other by its
    // bounds); a thing with none, by its middle as before.
    public static float GapTo(TifaEntity e, Vector2 from) => GapTo(e, from, out _);

    // The same, and where on the floor that nearest face is (Quest 13: the point her hand goes for).
    public static float GapTo(TifaEntity e, Vector2 from, out Vector2 at)
    {
        float best = float.PositiveInfinity;
        at = Pos2(e);
        foreach (var c in e.GetComponentsInChildren<Collider>())
        {
            if (c == null || !c.enabled || c.isTrigger) continue;
            var b = c.bounds;
            var q = new Vector3(from.x, b.center.y, from.y);
            var mesh = c as MeshCollider;
            bool exact = c is BoxCollider || c is SphereCollider || c is CapsuleCollider || (mesh != null && mesh.convex);
            Vector3 p = exact ? c.ClosestPoint(q) : b.ClosestPoint(q);
            float d = Vector2.Distance(new Vector2(p.x, p.z), from);
            if (d < best)
            {
                best = d;
                at = new Vector2(p.x, p.z);
            }
        }
        return float.IsPositiveInfinity(best) ? Vector2.Distance(Pos2(e), from) : best;
    }

    static void AppendTag(StringBuilder sb, ref bool first, string key, string tag, float conf)
    {
        if (!first) sb.Append(",");
        first = false;
        sb.Append("{\"key\":\"").Append(Escape(key)).Append("\",\"tag\":\"").Append(Escape(tag)).Append("\",\"conf\":").Append(conf.ToString("F2", CultureInfo.InvariantCulture)).Append("}");
    }

    static void AppendNum(StringBuilder sb, ref bool first, string key, float value, float conf)
    {
        if (!first) sb.Append(",");
        first = false;
        sb.Append("{\"key\":\"").Append(Escape(key)).Append("\",\"num\":").Append(value.ToString("F3", CultureInfo.InvariantCulture)).Append(",\"conf\":").Append(conf.ToString("F2", CultureInfo.InvariantCulture)).Append("}");
    }

    static string Escape(string s) => (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"");
}
