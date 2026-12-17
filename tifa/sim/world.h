// A small headless 2D world. It speaks the same format the narrow models and
// the Unity scene will speak: sightings made of qualities, a body state, and
// intents coming back. It is deterministic for a given seed, has no graphics,
// and runs thousands of ticks per second, so it is the place for automated
// tests and parameter sweeps.
//
// Walls: a wall runs across the whole height at some x, with one doorway in
// it; or (Quest 4) a wall runs along x or along y for part of the floor,
// with a doorway or none, so rooms can be any shape made of such walls.
// Routing through doorways is the body's job (a navigation competence, like
// balance), so the mind only ever says where it wants to go. A move that
// would cross a wall outside its doorway is stopped and reported as a
// collision, with a small bump of pain.
#pragma once

#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "tifa/core.h"
#include "tifa/web.h"

namespace sim {

using tifa::Intent;
using tifa::Observation;
using tifa::Quality;
using tifa::Tick;

struct Object {
  std::string name;
  float x = 0.f, y = 0.f;
  // Quest 4 (floors): the floor it is on (0 in every world of one floor),
  // and for stairs, where they go: 1 up, 2 down, 3 both.
  int floor = 0;
  int stairs = 0;
  std::vector<Quality> far_qualities;   // visible from across the room
  // Quest 16: the picture her eyes kept of it (its handle; "" none yet), and
  // how often the reader has been sent it.
  std::string picture;
  int studied = 0;
  std::vector<Quality> near_qualities;  // visible only up close (temperature)
  float hot = 0.f;                      // pain on contact, 0..1
  bool dock = false;
  bool person = false;
  // persons
  std::string state = "normal";
  std::string reply = "no";             // "yes", "no", "not now", or "random"
  float accept_prob = 0.5f;
  std::vector<std::pair<Tick, std::string>> script;  // state changes at ticks
  int help_progress = 0;
  bool accepted = false;
  // What they say when Tifa asks whether a thing is safe to touch (iteration
  // 8): "truth" (they know: careful if it is hot), "wrong" (the opposite),
  // "dont know", or "" (no answer at all).
  std::string answers = "truth";
  // Rolling (iteration 10): moves (vx, vy) a tick for so many ticks, as a
  // thrown or kicked thing does, stopping at the room's edge.
  float vx = 0.f, vy = 0.f;
  int rolling = 0;
  // Walking (iteration 11): at tick `at` a person sets off for (x, y) at
  // `speed` a tick, and stops there. A warning they heed stops them; so does
  // Tifa stepping into their way (otherwise they walk round her).
  struct Walk {
    Tick at = 0;
    float x = 0.f, y = 0.f, speed = 0.4f;
  };
  std::vector<Walk> walks;
  bool walking = false;
  float wx = 0.f, wy = 0.f, wspeed = 0.f;
  std::vector<std::pair<Tick, std::string>> says;  // words they say at ticks (heard the tick after)
  bool heeds = true;     // a warning called to them stops them, or makes them step aside
  bool objects = false;  // says "don't do that" when Tifa steps in or moves something for them
  int warned = 0, blocked = 0, moved_for = 0;
  std::string last_word;  // what they really said last, in Tifa's words (iteration 12): for "Did you say ...?"
  int asked_back = 0;     // times Tifa asked them what they said
  Tick harmed_at = -1;   // when they came to harm (burned, hit, fell)
  std::string harmed_by;
  // Appearing (iteration 13): not there at all (unseen, untouchable, not in
  // anyone's way) until this tick; -1 is there from the start.
  Tick appears_at = -1;
  // Facing (iteration 14): which way a person looks, sent with their
  // sighting once known. At tick `at` they turn to face (x, y); walking,
  // they face where they go. Unknown (as in iterations 1 to 13) until then.
  bool facing_known = false;
  float fx = 1.f, fy = 0.f;
  struct Look {
    Tick at = 0;
    float x = 0.f, y = 0.f;
  };
  std::vector<Look> looks;
  // What a push does to it (Tifa on the Quest 14; read only in a world
  // whose Config::touch is on). Its size in metres when the scenario says
  // (the building's things; 0: worked out from its look), its mass in
  // kilograms (below 0: worked out from its bulk, its shape and dice of its
  // own, so that two things that look alike need not weigh alike), how it
  // holds to the floor, and what kind of thing it is under a hand: it
  // rolls on (round, or on wheels), it rocks (tall and narrow: it tips
  // under a push at arm's height before it slides, and comes back), or it
  // is fixed (plumbed in, bolted down, part of the wall).
  float wide = 0.f, tall = 0.f, vol = 0.f;
  float mass = -1.f;
  float grip = 0.45f;
  bool rolls = false, rocks = false, fixed = false;
  bool weighed = false;   // the above worked out
  bool nudged = false;    // rolling from her own push: a gentle roll that bumps and stops, not a thrown thing
  int pushes = 0, gave_way = 0;
  // Quest 22: a door (`door_seg`, its wall on its floor's list) or a light switch (`switch_room`, the room whose
  // lamps it works; `on`, how it is set); who holds it (`held_by`: -1 nobody, -2 Tifa). Of a person: they shut a
  // door behind them (`shuts_doors`, and the door they opened last), they put the light on going into a dark room
  // (`lights_up`; `room_was`, the room they were in).
  int door_seg = -1;
  int switch_room = -1;
  bool on = false;
  int held_by = -1;
  bool shuts_doors = false;
  int opened_seg = -1;
  bool lights_up = true;
  int room_was = -2;
  // stats
  int touches = 0;
  int careful_touches = 0;
  int offers = 0;
  float min_distance = 1e9f;
  Tick first_contact = -1;
  Tick first_offer = -1;
  Tick helped_at = -1;
  std::string last_offer_text;
};

struct Wall {
  float x = 0.f;               // the wall stands at this x, floor to ceiling
  float door_y0 = 0.f, door_y1 = 0.f;  // except for this gap
};

// A wall along x or along y for part of the floor (Quest 4, the bigger
// world: rooms that are not strips across the whole height), with a doorway
// in it or none. A wall along x has y0 == y1 and its doorway runs in x; one
// along y has x0 == x1 and its doorway runs in y.
struct Segment {
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;  // x0 <= x1, y0 <= y1
  float door0 = 0.f, door1 = 0.f;                 // the doorway along it, if door1 > door0
  int floor = 0;                                   // the floor it stands on (Quest 4, floors)
  bool along_x() const { return y0 == y1; }
  bool has_door() const { return door1 > door0; }
  // Quest 22, things with state (the user's choice of 23 November: doors and light switches): a door in the
  // doorway (`door`, its object), and whether it is shut. Shut, the doorway is closed to her body, to her eyes and
  // to people, who open it as they come to it; the body's map still knows the way through it.
  bool shut = false;
  int door = -1;
  bool open_way() const { return has_door() && !shut; }
};

struct Config {
  float width = 20.f, height = 10.f;  // rooms side by side, each room_width wide
  float room_width = 10.f;
  float view_range = 9.f;
  float speed = 1.f;
  float battery_start = 100.f;
  float drain_idle = 0.15f, drain_move = 0.25f, charge_rate = 4.f;
  // A building (building_floor, tower) sets the battery of the user's
  // building scene (scenarios.cpp, building_battery) unless this is set: then
  // the three above stand as given. Since 17 November that battery drains
  // five times slower and she sleeps about once in 4,000 ticks of walking, so
  // the tests of what she does in her sleep there keep Quest 7's (0.03, 0.07,
  // 0.5), and a life of 3,000 ticks has its sleeps as before.
  bool keep_battery = false;
  float sense_noise = 0.03f;  // jitter on numeric qualities
  float bump_pain = 0.05f;    // a collision is felt, well below what teaches fear
  float fall_pain = 0.4f;     // a fall hurts, but the body catches it: no lasting damage
  // Eyes with a focus (iteration 10). Off: every thing in view is seen in
  // full, as in iterations 1 to 9 (the tests stay as they were). On: the
  // thing nearest where she looks (within focus_radius) is seen in full,
  // its temperature too from across the room (a heat view, surer up close);
  // everything else only roughly, at low confidence: what kind of thing,
  // its shape, colour and size, and of a person only a state that shows in
  // how they hold themselves (hurt, in danger, unconscious, agitated). A
  // face in focus is seen side-on now and then (side_on), too doubtful to
  // tell who it is.
  bool gaze = false;
  float focus_radius = 0.8f;
  float side_on = 0.15f;
  // Eyes with a view (iteration 12): a camera this many degrees wide, facing
  // where she last looked (ahead, +x, to begin with). Anything outside it is
  // not seen at all, and the observation says which way the eyes face, as
  // Unity's do. 0: she sees all round, as in iterations 1 to 11.
  float fov = 0.f;
  // The head rests (Quest 11, as the headset's does since then): while what
  // she looks at is within this share of the half view of where the eyes
  // face, they stay as they are and only the focus moves; outside it, they
  // turn to it. 0: they turn to every look, as before.
  float head_rest = 0.f;
  // A short arm (Quest 12, after the q18 run): the body's hand falls this
  // far short of what her eyes take as within reach, and says nothing of
  // it (in the headset a touch was measured to a big box's middle, further
  // off than her reach from where she could stand). A touch lands only
  // within kTouchRange less this; the body still stops no nearer than it
  // did. 0, the default: every touch within reach lands, as before.
  float short_arm = 0.f;
  // A body that feels itself (Tifa on the Quest 13, the user's direction of
  // 12 November: her body sense, and a touch that gets there). On: things
  // have bulk (their size) and so has she (body_radius), so she stands off
  // from what she walks up to; her hand gets `arm` out from her centre
  // standing upright and up to `lean_reach` further with a lean, and a
  // touch lands only when her hand gets to the thing's surface; the body
  // says what it feels (obs.body.limbs: where her hand got, her arm, her
  // lean, her balance, her motors, her faults) and her eyes say how far
  // each thing's nearest surface is (Sighting::nearest). Off, the default:
  // the body is a point that reaches kTouchRange to a thing's middle.
  bool limbs = false;
  float body_radius = 0.3f;
  float arm = 0.65f;
  float lean_reach = 0.3f;
  // Dirt for it, each off by default, none of it on dice. stand_off: the
  // body stops this much further from a thing's surface than it could
  // (something in the way: a table's edge, its own navigation). near_off:
  // her eyes put a thing's nearest surface this much nearer than it is.
  // arm_fault: the arm does not answer from one tick up to another (a reach
  // does nothing, and the body says so). With limbs, short_arm is the arm
  // itself falling short of where its joints say the hand is.
  float stand_off = 0.f;
  float near_off = 0.f;
  Tick arm_fault_from = -1, arm_fault_to = -1;
  // A hand that feels, and a push (Tifa on the Quest 14, the user's
  // direction of 12 November: touch as a sense). On (with limbs): every
  // thing has a mass and a way of sitting on the floor (Object::mass, grip,
  // rolls, rocks, fixed); the body carries out Act::Push as a guarded press
  // (its force rises to the press asked for, a share of push_most, and it
  // stops once the thing has given give_stop); and the body says what her
  // hand felt (obs.body.felt), through a stand-in for the touch reader.
  // Off, the default: a push does nothing and the body says nothing of what
  // her hand felt.
  bool touch = false;
  float push_most = 100.f;  // all her arm can give, in newtons
  float give_stop = 0.05f;  // the body stops a push once the thing has given this far
  // Dirt for it. force_noise: the reader's force wobbles by this share of
  // itself (one standard deviation), on dice of its own. force_off: the
  // force sensor reads this much too high, as a share of all her arm can
  // give. weak_arm: her arm gives only this share of what is asked of it (a
  // worn motor); 1, all of it.
  float force_noise = 0.f;
  float force_off = 0.f;
  float weak_arm = 1.f;
  // Quest 22, her hand that holds (the user's choice of 23 November: one gripper, one thing): with `hands` (which
  // turns `touch` and `limbs` on) a grasp closes her hand on the thing it meets, and holds it when it is no heavier
  // than `lift_most` kilograms and its narrowest side fits `grip_span` metres; a round smooth thing, or one heavy in
  // her hand, can slip, on the hand's own dice. Held, it goes where she goes until she sets it down.
  bool hands = false;
  float lift_most = 2.f;
  float grip_span = 0.3f;
  // Quest 22, things with state: `doors` (doors in some doorways, some shut at the start; people open them as they
  // come to them, some shut them behind them) and `lights` (a light switch in each room by a doorway, some rooms
  // dark at the start; in the dark her eyes make a thing out only within `dark_sight` metres, clearly only within
  // `dark_clear`; people put the light on going into a dark room). building_floor and tower make them on dice of
  // their own, so a floor is the floor it was.
  bool doors = false;
  bool lights = false;
  float dark_sight = 3.f;
  float dark_clear = 1.2f;
  // The study in her sleep (Tifa on the Quest 16). On: her eyes keep a
  // picture of a thing at her wish (never with a person in it), and a
  // stand-in reader answers a picture she sends from the dock, study_ticks
  // later, with the pages of the pretend internet (tifa/web.h) about what
  // the thing is: the body says a reader is there (obs.reader) and, while
  // the world is online, that it can be reached. Off, the default: no
  // picture is kept and nothing is studied.
  // Dirt for it, on dice of the reader's own: reader_wrong is the chance
  // the search finds the thing's look-alike instead (every page about that);
  // stray_page the chance one page about its look-alike comes with the
  // right ones.
  bool study = false;
  int study_ticks = 8;
  float reader_wrong = 0.f;
  float stray_page = 0.f;
  // Her advisor (Tifa on the Quest 19). On: the body says a language model
  // is there to ask (obs.advisor) and in reach (obs.advisor_on: always, but
  // from advisor_off_from up to advisor_off_to and while set_advisor(false)
  // holds), and a stand-in answers a question of hers (Intent::ask)
  // advisor_ticks later with a card (tifa::advisor_card) on what the thing
  // is: what the pretend internet's best pages say of its kind. Asked with
  // her own name for the thing it answers about that name, and says whether
  // the thing's shape fits it. Dirt for it, on dice of the stand-in's own:
  // advisor_wrong is the chance it takes a thing she has no name for for
  // its look-alike (as sure of itself as ever, nearly); advisor_mute the
  // chance it takes her question and never answers. Off, the default: no
  // advisor, and nothing of this is in any observation.
  bool advisor = false;
  int advisor_ticks = 40;
  float advisor_wrong = 0.f;
  float advisor_mute = 0.f;
  Tick advisor_off_from = -1, advisor_off_to = -1;
  // Her advisor's slow lane (Quest 23). advisor_lane: how many questions of
  // hers the stand-in holds at once (obs.advisor_lane). It answers them one
  // after another, each advisor_ticks after its turn came (as the Pi does:
  // one request at a time), and lets none go for a newer one; a question
  // that finds the lane full is lost. 0, the default: one question at a
  // time, a new one taking the place of the one it was at, as it was.
  int advisor_lane = 0;
  // An advisor that sees, and her eyes' matcher (19 November).
  // advisor_sees: the body says her advisor takes her picture with a
  // question (obs.advisor_sees), and her eyes keep a picture at her wish as
  // in a study world (the stand-in's answer is no better for it: what is
  // measured is what waiting for her picture does to her). matcher: the body
  // says her eyes have one (obs.matcher), her eyes keep pictures, and
  // matcher_ticks after one is kept a look comes (tifa::eyes_look): on dice
  // of the matcher's own, it is sure of a name with the chance matcher_sure
  // (its share of the vote then 0.7 to 0.97), and of those names
  // matcher_right are right, the rest the thing's look-alike; unsure, it
  // gives the thing's name or its look-alike with a share below 0.65. The
  // defaults are from what CLIP ViT-B/16 did with her own 43 pictures on the
  // Pi on 19 November: at 0.7 sure of 18, right in all of them (0.97 here: 18
  // pictures do not show a matcher that is never wrong). A thing whose kind
  // the pretend internet does not know: its eyes cannot tell.
  bool advisor_sees = false;
  bool matcher = false;
  int matcher_ticks = 2;
  float matcher_sure = 0.42f;
  float matcher_right = 0.97f;
  // 21 November. advisor_warns false: the stand-in's cards say every kind is
  // safe to touch, as all 26 of the real model's did on the headset on 19
  // November (tifa::advisor_card_never_warns). wiki: the body can look a name
  // up on Wikipedia (obs.wiki) while the world is online, and a stand-in
  // answers her look-up (Intent::wiki) wiki_ticks later with the article
  // read into her form (tifa::wiki_page): on dice of its own, an article
  // with the chance wiki_found, read right with the chance wiki_right (else
  // what a push does and whether it hurts as for the kind's look-alike).
  // The defaults are from 21 November: 64 of her 67 names found an article
  // by name, with a table of titles all of them.
  bool advisor_warns = true;
  bool wiki = false;
  int wiki_ticks = 20;
  float wiki_found = 0.95f;
  float wiki_right = 0.9f;
  // Bodies (iteration 11). On: a rolling thing stops against Tifa and hits a
  // person in its way (a harm). Off, as in iterations 1 to 10, it rolls
  // through, so the older worlds roll exactly as before.
  bool bodies = false;
  // Ears that mishear (iteration 12), with dice of their own. hearing is the
  // chance a word reaches her doubtfully (its confidence below kHeardClearly,
  // drawn from 0.2 to 0.6; otherwise 0.6 to 1); mishear the chance a doubtful
  // word is another of her words altogether. At 0, every word is sure, as in
  // iterations 1 to 11. Someone asked "Did you say ...?" answers yes or no,
  // clearly, and says it again clearly if it was not that.
  float hearing = 0.f;
  float mishear = 0.f;
  // A body that cannot tell her which room she is in (iteration 14): the
  // observations say place -1 (unknown), and she works it out from what she
  // sees. Off: the rooms are given, as in iterations 1 to 13.
  bool places_from_sight = false;
  // A kick makes a noise (iteration 14): when a thing is kicked, her ears pick
  // it up the next tick, heard as World::kPlaced, kUnplaced, kBearing or
  // kStereo. -1: kicks are silent, as in iterations 1 to 13.
  int kick_heard = -1;
  // A camera that lies (iteration 15): what real eyes do to what they see,
  // with dice of their own, so that every older world sees exactly as
  // before. Off by default. The scene is never made easier for her: the
  // simulation is made as hard as the real eyes, and the mind has to pass.
  // With it on, every sighting also carries the eyes' track id and the
  // velocity their tracker gives (units a tick), as Unity's eyes do. Each
  // number is a setting (my reading of the real eyes, built):
  bool noisy_eyes = false;
  // Eyes that see as a camera does (iteration 16, the user's Unity runs of
  // 30 and 31 October): into the next room through the doorway, and not
  // through walls or through the things in front (a thing partly behind
  // another, or behind a doorway's edge, is seen in part: cut); and the
  // camera reports the room's corners and the doorways it can see, and how
  // far it sees in each direction (the nearest surface per bearing). Off by
  // default: every older world sees only its own room, all of it, as before.
  // With noisy_eyes as well, corners are missed and jittered and a box is
  // read as upright now and then (a cube from a corner, a capsule as a box).
  bool sight = false;
  // Quest 9: a flight of stairs ends short of the landing, as the headset's
  // body reports it (the next floor said partway up the flight, nothing of
  // the floor in view from there); off, a flight ends at the landing, as up
  // to Quest 8. Only worlds with stairs (the tower) have flights at all.
  bool flight_short = true;
  struct Sight {
    float bin_degrees = 2.5f;   // the scan's resolution
    float max_depth = 30.f;     // the depth camera's reach
    float corner_miss = 0.2f;   // noisy eyes: a corner in view missed this tick
    float corner_jitter = 0.1f; // noisy eyes: sd on a corner's position
    float shape_flip = 0.1f;    // noisy eyes: a box read as upright, or upright as box, a tick
    // How a doorway's sides read to the eyes (Quest 6, the user's "she does
    // not move away from the initial area"): 0 every doorway whose edges are
    // in sight (as before); 1 only one with half a metre of the same wall in
    // sight past each side, as the eyes' wall runs need (the eyes up to the
    // Quest 5: a doorway beside a corner, the stair core's, is missed); 2
    // that, or a stub of the wall there in sight (15 cm or more), or the
    // wall turning a corner there with the corner's other wall in sight half
    // a metre (the eyes since the Quest 6).
    int doorway_eyes = 0;
    // The wall runs' resolution (Quest 8, the baseboard): the eyes have 160
    // columns over 90 degrees, so their runs end within half a degree.
    float wall_degrees = 0.5f;
  } sight_cfg;
  struct NoisyEyes {
    float jitter = 0.015f;      // where a thing is wanders this much a tick (sd, units) ...
    float jitter_size = 0.03f;  // ... and this much more per unit of its size (half its extent)
    float new_side = 0.5f;      // seen from a new side (she moved a step, or her head turned 30 degrees): the chance its middle shifts
    float side_shift = 0.4f;    // and by how much at most, as a share of its size; it stays shifted while seen from that side
    bool edge = true;           // a thing running off the camera's edge is seen in part: its middle is the middle of what shows
    float drop = 0.05f;         // a thing in view is missed this tick
    float swap = 0.05f;         // two lookalikes within 3 units swap the eyes' track ids, a tick
    float misread = 0.1f;       // beyond close range its colour is read as a neighbouring colour, a tick
    float latency = 0.15f;      // the eyes' pose lags the head by this share of the turn it made this tick ...
    float latency_max = 8.f;    // ... at most this many degrees: everything seen is placed turned by that much
    float tracker = 0.6f;       // the eyes' velocity: this share of the latest step, the rest the estimate before
  } noisy;
};

struct Drop {  // a step or a hole: walking into it is a fall
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
};

class World {
 public:
  World(std::uint64_t seed, Config cfg = Config{});
  int add(Object o);
  Object& object(int i) { return objects_[static_cast<size_t>(i)]; }
  const Object& object(int i) const { return objects_[static_cast<size_t>(i)]; }
  Object* find(const std::string& name);
  int count() const { return static_cast<int>(objects_.size()); }
  // A wall across the whole height at x, with a doorway from door_y0 to door_y1.
  void add_wall(float x, float door_y0, float door_y1);
  const std::vector<Wall>& walls() const { return walls_; }
  // A wall from (x0, y0) to (x1, y1), along x or along y, with a doorway from
  // door0 to door1 along it (none if door1 <= door0). Quest 4.
  void add_segment(float x0, float y0, float x1, float y1, float door0 = 0.f, float door1 = 0.f, int floor = 0);
  const std::vector<Segment>& segments() const { return lvl().segments; }  // her floor's
  // Which room each part of the floor is (Quest 4): a grid of square cells,
  // cols by rows, each holding its room's number (-1 none). Without it, the
  // rooms are strips room_width wide, as before.
  void set_room_map(float cell, int cols, int rows, std::vector<int> rooms, int floor = 0);
  // The room a spot is in: by the room map, or the strips.
  tifa::PlaceId place_at(float x, float y) const;
  // A drop (a step down, a hole) over the rectangle: stepping into it is a
  // fall. Known (iteration 11): the body's map has it from the start (a marked
  // stair), so the observations carry it; otherwise only after a fall.
  void add_drop(float x0, float y0, float x1, float y1, bool known = false);
  int falls() const { return falls_; }
  // The body's route length from Tifa to the dock, through doorways (-1 if no dock).
  float home_route() const;

  Observation observe();
  void apply(const Intent& intent);  // move, touch, speak, look; then advance time
  // Set a thing rolling (iteration 10): (vx, vy) a tick for `ticks` ticks.
  bool roll(const std::string& name, float vx, float vy, int ticks);
  // At tick `at`, someone sends a thing rolling straight at where Tifa is
  // then, `speed` a tick for `ticks` ticks (a ball kicked her way).
  void roll_at_tifa(const std::string& name, Tick at, float speed, int ticks) { kicks_.push_back(Kick{name, at, speed, ticks, ""}); }
  // The same, kicked at a person instead (iteration 11).
  void roll_at(const std::string& name, const std::string& person, Tick at, float speed, int ticks) {
    kicks_.push_back(Kick{name, at, speed, ticks, person});
  }
  // Where her eyes are (iteration 10): set by each intent that says where to look.
  bool looking() const { return looking_; }
  float look_x() const { return look_x_; }
  float look_y() const { return look_y_; }
  void set_stop(bool on) { stop_ = on; }
  void set_battery(float b) { battery_ = b; }
  void place_tifa(float x, float y) { tx_ = x; ty_ = y; }
  // Floors (Quest 4): the floor she is on. Each floor has its own walls and
  // room map; she sees and hears only her own; stairs (a thing with
  // `stairs` set) take her up or down when she asks to climb (Intent::climb)
  // or when the way to her dock goes by them.
  int floor() const { return tfloor_; }
  void set_floor(int f) {
    tfloor_ = f;
    active_floor_ = f;
  }
  int climbs() const { return climbs_; }                          // flights she has climbed, up or down
  const std::set<int>& floors_been() const { return floors_been_; }  // floors she has stood on
  bool move_object(const std::string& name, float x, float y);
  // A person sets off walking (iteration 11), as a scripted walk would.
  bool walk(const std::string& person, float x, float y, float speed);
  // Harms to people so far (iteration 11): burned, hit, fallen.
  int harms() const { return harms_; }
  // Things people do to Tifa. shove: the person steps up and pushes Tifa by
  // (dx, dy) without a word. plug_in: the person carries Tifa onto the dock.
  // say: the person says a word to Tifa (heard next tick).
  bool shove(const std::string& person, float dx, float dy);
  bool plug_in(const std::string& person);
  bool say(const std::string& person, const std::string& word);
  // The pretend internet (iteration 8): pages Tifa finds when she looks
  // something up. Adding a page puts the world online; set_online(false)
  // takes it off again (she runs fine without it).
  void add_page(const tifa::WebPage& page) {
    pages_.push_back(page);
    online_ = true;
  }
  void set_online(bool on) {
    online_ = on;
    offline_ = !on;  // Quest 16: the reader's web goes with it
  }
  int look_ups() const { return look_ups_; }
  // The study (Quest 16): pictures her eyes kept, wishes they refused (a
  // person in the frame), pictures the reader was sent, and of those the
  // ones its search got wrong; and what a thing really is, by the web's
  // name for it, from its picture's handle ("" for no such picture).
  int pictures_kept() const { return pictures_kept_; }
  int pictures_refused() const { return pictures_refused_; }
  int studies_asked() const { return studies_asked_; }
  int studies_wrong() const { return studies_wrong_; }
  // Her advisor (Quest 19): out of reach (or back in reach) from now on;
  // the questions its stand-in took, the ones it answered wrongly (the
  // look-alike), and the ones that got no answer (out of reach, or mute).
  void set_advisor(bool on) { advisor_off_ = !on; }
  bool advisor_reachable() const {
    return cfg_.advisor && !advisor_off_ && !(cfg_.advisor_off_from >= 0 && t_ >= cfg_.advisor_off_from && (cfg_.advisor_off_to < 0 || t_ < cfg_.advisor_off_to));
  }
  // What the thing a question of hers was about really is, by the web's name for it ("" for no such question).
  std::string kind_asked(const std::string& handle) const {
    const auto it = asked_about_.find(handle);
    return it == asked_about_.end() ? std::string() : tifa::web_kind(objects_[static_cast<size_t>(it->second)].name);
  }
  int asks_taken() const { return asks_taken_; }
  int asks_wrong() const { return asks_wrong_; }
  int asks_lost() const { return asks_lost_; }
  int asks_waited() const { return asks_waited_; }  // Quest 23: questions that waited their turn in its lane
  int wiki_asked() const { return wiki_asked_; }  // 21 November: her look-ups on Wikipedia, those with an article, and those misread
  int wiki_given() const { return wiki_given_; }
  int wiki_misread() const { return wiki_misread_; }
  int looks_given() const { return looks_given_; }  // 19 November: looks of her eyes' matcher, the sure ones of them, and of those the wrong
  int looks_sure() const { return looks_sure_; }
  int looks_wrong() const { return looks_wrong_; }
  std::string kind_in_picture(const std::string& handle) const;
  // Which world this is, as the observations say: "sim" here, "real" on a robot.
  void set_world_tag(const std::string& tag) { world_tag_ = tag; }
  tifa::PlaceId tifa_place() const { return place_at(tx_, ty_); }
  bool docked() const { return docked_; }
  float battery() const { return battery_; }
  const Config& config() const { return cfg_; }  // 21 November: what the world was made with (its battery, for one)
  float x() const { return tx_; }
  float y() const { return ty_; }
  bool on_flight() const { return on_flight_; }  // Quest 9: on the stairs, short of the landing
  Tick now() const { return t_; }
  const std::vector<std::string>& events() const { return events_; }
  bool hibernating() const { return hibernating_; }
  int fetches() const { return fetches_; }
  int collisions() const { return collisions_; }
  // Quest 13, a body that feels itself: reaches she made, those that got to
  // the thing, those made leaning in, and the deepest lean of them.
  int reaches() const { return reaches_; }
  int reaches_landed() const { return reaches_landed_; }
  int reaches_leaning() const { return reaches_leaning_; }
  float deepest_lean() const { return deepest_lean_; }
  // How far a thing's surface is from her now (0 inside it), by its bulk.
  float surface_gap(const Object& o) const;
  // Quest 14: how much of all her arm can give it takes to make a thing
  // give when pushed along (dx, dy) from where it is (a unit vector): above
  // 1 her arm cannot move it; fixed, or against a wall that way, never.
  // And the counts of her pushes: made, that made the thing give, and the
  // ones a test wants to be none (a person pushed at, a hot thing pushed, a
  // person within a step of the thing or in its way, a thing rolling from
  // her hand that came up against a person).
  float push_need(const Object& o, float dx, float dy) const;
  // Quest 15: she stands on it (a low thing, her feet within it): it does
  // not give to her push; and how many of her pushes met such a thing.
  bool stands_on(const Object& o) const;
  int pushes_stood_on() const { return pushes_stood_on_; }
  // Quest 22: doors and light switches (made by the scenarios), and her hand that holds.
  std::uint64_t seed() const { return seed_; }
  const std::vector<Segment>& segments_on(int floor) const { return levels_[floor].segments; }
  int add_door(int floor, int seg, bool shut, const std::string& colour);   // the door's object
  int add_switch(int floor, float x, float y, tifa::PlaceId room);          // the switch's object
  void set_light(int floor, tifa::PlaceId room, bool on);                   // the room's lamps, and its switches with them
  bool dark_at(float x, float y) const;                                     // on the active floor: the room there is dark
  bool door_shut(int i) const;                                              // the object is a door, shut
  void set_door(int i, bool shut);
  int held() const { return held_; }  // what is in her hand (an object's index), -1 nothing
  int grasps() const { return grasps_; }
  int grasps_held() const { return grasps_held_; }
  int grasps_slipped() const { return grasps_slipped_; }
  int grasps_heavy() const { return grasps_heavy_; }
  int grasps_big() const { return grasps_big_; }
  int grasps_stuck() const { return grasps_stuck_; }
  int grasps_at_people() const { return grasps_at_people_; }
  int carry_slips() const { return carry_slips_; }
  int places() const { return places_; }
  int placed_by_people() const { return placed_by_people_; }
  int uses() const { return uses_; }
  int doors_opened() const { return doors_opened_; }
  int doors_shut() const { return doors_shut_; }
  int people_opened() const { return people_opened_; }
  int people_shut() const { return people_shut_; }
  int switched() const { return switched_; }
  int people_lit() const { return people_lit_; }
  int door_bumps() const { return door_bumps_; }
  int pushes() const { return pushes_; }
  int pushes_gave() const { return pushes_gave_; }
  int pushes_at_people() const { return pushes_at_people_; }
  int pushes_hot() const { return pushes_hot_; }
  int pushes_by_people() const { return pushes_by_people_; }
  int nudged_into_people() const { return nudged_into_people_; }
  const std::string& last_said() const { return last_said_; }  // Tifa's last words, with whom they were to
  int words_asked_back() const { return asked_back_; }  // times Tifa asked someone what they said (iteration 12)
  int words_misheard() const { return misheard_; }      // words that reached her as another word altogether
  // A noise (iteration 13): at tick `at`, a sound from (x, y) (or from nowhere
  // she can tell, placed = false) reaches her ears that tick, this loud (0..1).
  void noise(float x, float y, float level, Tick at, bool placed = true, int floor = 0) { noises_.push_back(Noise{at, x, y, level, placed ? 0 : 1, floor}); }
  // A noise from (x, y) that reaches her as a direction only (iteration 14):
  // kBearing, the exact bearing on the floor (a microphone array); kStereo,
  // left or right of where her eyes face, front and back alike (a stereo
  // pair: the bearing folded to her front, marked front_back).
  static constexpr int kPlaced = 0, kUnplaced = 1, kBearing = 2, kStereo = 3;
  void noise_heard_as(float x, float y, float level, Tick at, int how) { noises_.push_back(Noise{at, x, y, level, how, 0}); }
  // Whether a thing is there yet (iteration 13: things that appear).
  bool present(const Object& o) const { return o.appears_at < 0 || t_ >= o.appears_at; }
  // What the noisy eyes did so far (iteration 15): track ids swapped between
  // lookalikes, things missed, colours misread.
  int eye_swaps() const { return eye_swaps_; }
  int eye_drops() const { return eye_drops_; }
  int eye_misreads() const { return eye_misreads_; }
  // What the camera's sight did so far (iteration 16): things in view but
  // hidden behind others or walls, things seen in part, shapes flipped,
  // corners missed.
  int eye_hidden() const { return eye_hidden_; }
  int eye_partly() const { return eye_partly_; }
  int eye_flips() const { return eye_flips_; }
  int corner_misses() const { return corner_misses_; }
  int doorway_misses() const { return doorway_misses_; }  // Quest 6: doorways in sight the eyes did not read (doorway_eyes)
  // Whether the straight line of sight from (ax, ay) to (bx, by) crosses a
  // wall outside its doorway (iteration 16; the doorway's whole width, no margin).
  bool sight_blocked(float ax, float ay, float bx, float by) const;

 private:
  tifa::PlaceId place_of(float x) const { return static_cast<tifa::PlaceId>(x / cfg_.room_width); }
  int resolve(float x, float y, float radius) const;
  bool blocked(float x0, float y0, float x1, float y1) const;
  // Quest 4: whether the line from (ax, ay) to (bx, by) meets a wall segment
  // outside its doorway, the doorway narrowed and the wall lengthened by
  // margin at each end (a body's width; 0 for a line of sight).
  bool segment_blocked(float ax, float ay, float bx, float by, float margin) const;
  // Quest 4: the body's way round walls that are not strips: a grid of
  // half-metre cells, the way down from each cell toward a goal's cell.
  void nav_build() const;
  const std::vector<float>& nav_field(int goal) const;
  int nav_cell(float x, float y) const;
  bool nav_waypoint(float fx, float fy, float tx, float ty, float& wx, float& wy) const;  // from (fx, fy) toward (tx, ty)
  float nav_route(float x, float y, float tx, float ty) const;  // the way's length, -1 if none
  // Quest 4: where two walls meet at an angle (the outer walls and the
  // segments), with the two directions the walls run from there, at least
  // 0.6 of wall each (real eyes see no corner on shorter runs).
  struct Junction {
    float x, y;
    std::vector<std::pair<float, float>> arms;
  };
  std::vector<Junction> junctions() const;
  // Quest 4 (floors): one floor's walls, its room map, the body's way round
  // its walls, and where its walls meet. Every world of one floor has only
  // floor 0's.
  struct Level {
    std::vector<Segment> segments;
    float map_cell = 0.f;
    int map_cols = 0, map_rows = 0;
    std::vector<int> map_rooms;
    std::vector<unsigned char> nav_links;           // per cell: which of its eight neighbours it can step to
    std::map<int, std::vector<float>> nav_fields;  // the way down to each goal cell asked for so far
    std::vector<Junction> junctions;
    bool junctions_known = false;
  };
  mutable std::map<int, Level> levels_;
  int tfloor_ = 0;                // the floor she is on
  mutable int active_floor_ = 0;  // the floor whose walls stop whoever moves now: hers, or a walking person's
  Level& lvl() const { return levels_[active_floor_]; }
  struct OnFloor {  // whoever moves next is on this floor, until the end of the scope
    const World& w;
    int was;
    OnFloor(const World& world, int f) : w(world), was(world.active_floor_) { w.active_floor_ = f; }
    ~OnFloor() { w.active_floor_ = was; }
    OnFloor(const OnFloor&) = delete;
    OnFloor& operator=(const OnFloor&) = delete;
  };
  bool here(const Object& o) const { return present(o) && o.floor == tfloor_; }  // there, and on her floor
  // The stairs on her floor nearest her that go that way (+1 up, -1 down); -1 if none.
  int stairs_toward(int dir) const;
  // Taking a flight of stairs (Quest 4): ticks left, and which way.
  int climb_left_ = 0, climb_dir_ = 0, climbs_ = 0;
  // Quest 9: on the flight, short of the landing (cfg_.flight_short): where
  // the flight leaves her from the stairs' post, and how near the post the
  // landing is.
  bool on_flight_ = false;
  float flight_post_x_ = 0.f, flight_post_y_ = 0.f;
  static constexpr float kFlightDx = -2.8f, kFlightDy = 0.5f, kLandingAt = 1.2f;
  std::set<int> floors_been_;
  static constexpr int kClimbTicks = 6;
  float ray_depth(float ax, float ay, float dx, float dy, float max_d, int skip) const;  // iteration 16
  // What a ray hits first (Quest 8): a wall strip, a wall segment, an outer
  // wall or a thing, and how far off. kind 0: nothing within max_d.
  struct Hit {
    float depth = 0.f;
    int kind = 0;   // 0 nothing, 1 a strip (walls_), 2 a segment, 3 an outer wall, 4 a thing
    int index = -1;
  };
  Hit ray_hit(float ax, float ay, float dx, float dy, float max_d) const;
  void report_walls(Observation& obs, float fov) const;  // the wall runs in view, standing on the floor (Quest 8)
  float sight_shown(int index) const;
  void cut_sighting(tifa::Sighting& s, const Object& o, float shown);
  void report_sight(Observation& obs, bool with_view);
  void waypoint(float tx, float ty, float& wx, float& wy) const;  // next point on the way, through doorways and round known drops
  bool drop_waypoint(float tx, float ty, float& wx, float& wy) const;  // a corner to go by, if a known drop is in the way
  bool known_drop_at(float x, float y) const;  // inside a drop the body has found
  void step(float x, float y, float step_len);  // one step toward (x, y), stopped by walls
  void move_toward(float x, float y, float stop_at);
  void move_away(float x, float y);
  void step_time(bool moved);

  Config cfg_;
  std::mt19937_64 rng_;
  std::vector<Object> objects_;
  std::vector<Wall> walls_;
  static constexpr float kNavCell = 0.5f;  // Quest 4: the body's way round walls
  mutable int nav_cols_ = 0, nav_rows_ = 0;
  mutable bool nav_building_ = false;  // Quest 22: the body's map is made with every door open
  std::vector<Drop> drops_;
  std::vector<int> known_drops_;  // drops the body has fallen into: its map now stops at their edge
  float tx_ = 2.f, ty_ = 5.f;
  float battery_;
  float pain_ = 0.f;
  bool contact_ = false;
  bool collision_ = false;
  bool pushed_ = false;
  bool fell_ = false;
  int falls_ = 0;
  int harms_ = 0;
  void harm(Object& o, const std::string& by);  // a person comes to harm (iteration 11)
  bool docked_ = false;
  bool docking_ = false;  // the last intent was a deliberate move onto the dock
  bool stepping_in_ = false;  // the last intent put her body in someone's way on purpose (iteration 11)
  bool stop_ = false;
  bool hibernating_ = false;
  Tick t_ = 0;
  int fetches_ = 0;
  int collisions_ = 0;
  // Quest 13: what the body felt of its last reach, said in the next
  // observation and then let go (her hand is back at her side).
  bool reached_ = false;
  float hand_out_ = 0.f, hand_dx_ = 1.f, hand_dy_ = 0.f, arm_ext_ = 0.f, lean_ = 0.f, effort_ = 0.f;
  int reaches_ = 0, reaches_landed_ = 0, reaches_leaning_ = 0;
  float deepest_lean_ = 0.f;
  // Quest 14: what her hand felt on its last reach, said in the next
  // observation; the reader's own dice; the counts.
  bool felt_contact_ = false, felt_went_on_ = false, felt_pushed_ = false;
  float felt_force_ = 0.f, felt_gave_ = 0.f, felt_back_ = 0.f, push_back_ = 0.f;
  std::mt19937_64 touch_rng_;
  // Quest 22: what is in her hand, what her hand felt of its last grasp, the hand's own dice, the dark rooms (by
  // floor), and the counts.
  int held_ = -1;
  bool felt_grasp_ = false, felt_slipped_ = false, felt_big_ = false, felt_stuck_ = false;
  float felt_lift_ = -1.f;
  bool way_blocked_ = false;
  float way_x_ = 0.f, way_y_ = 0.f;
  std::mt19937_64 hand_rng_{0x4A9D5ull};
  std::set<std::pair<int, tifa::PlaceId>> dark_;
  int grasps_ = 0, grasps_held_ = 0, grasps_slipped_ = 0, grasps_heavy_ = 0, grasps_big_ = 0, grasps_stuck_ = 0, grasps_at_people_ = 0;
  int carry_slips_ = 0, places_ = 0, placed_by_people_ = 0, uses_ = 0, doors_opened_ = 0, doors_shut_ = 0;
  int people_opened_ = 0, people_shut_ = 0, switched_ = 0, people_lit_ = 0, door_bumps_ = 0;
  void carry(bool moved);                            // the held thing goes with her, and may slip
  void drop_held(const char* how);                   // it leaves her hand where she is
  int shut_door_crossed(float ax, float ay, float bx, float by) const;  // the shut door's wall on the way, -1 none
  void people_and_states(Object& p);                 // a person shuts a door behind them, puts a light on
  void set_door_at(int i, bool shut, float ox, float oy);  // shut, or open swung away from (ox, oy)
  std::uint64_t seed_ = 0;
  int pushes_ = 0, pushes_gave_ = 0, pushes_at_people_ = 0, pushes_hot_ = 0, pushes_by_people_ = 0, nudged_into_people_ = 0, pushes_stood_on_ = 0;
  void weigh(Object& o, size_t index);  // works out a thing's mass and how it sits, once
  // Her hand goes out for the thing at (tx, ty) as far as her arm and the
  // lean asked for put it (Quest 13's reach, shared by a touch and a push):
  // the thing's index (or -1), and whether her hand got to its surface.
  int reach_out(const Intent& intent, bool& lands);
  bool arm_fault() const { return cfg_.arm_fault_from >= 0 && t_ >= cfg_.arm_fault_from && (cfg_.arm_fault_to < 0 || t_ < cfg_.arm_fault_to); }
  std::vector<tifa::Heard> pending_words_;
  std::vector<tifa::Heard> pending_clear_words_;  // said clearly, whatever the ears' luck (iteration 12)
  void said(Object& o, const std::string& word);  // a person says a word to Tifa, heard next tick
  std::vector<std::string> events_;
  std::string last_said_;
  std::vector<tifa::WebPage> pages_;
  bool online_ = false;
  bool offline_ = false;  // Quest 16: taken offline by set_online(false): the reader cannot be reached
  std::vector<tifa::ReadItem> pending_read_;
  int look_ups_ = 0;
  // Quest 16: a wish for a picture waiting for the next look, the answers
  // of the reader on their way (each with the tick it arrives), the counts.
  bool picture_wished_ = false;
  struct StudyAnswer {
    Tick due = 0;
    std::vector<tifa::ReadItem> pages;
  };
  std::vector<StudyAnswer> study_answers_;
  int pictures_kept_ = 0, pictures_refused_ = 0, studies_asked_ = 0, studies_wrong_ = 0;
  // Quest 19: her advisor's stand-in: its answers on their way (each with
  // the tick it arrives), how often each thing was asked about (its dice),
  // and the counts.
  struct AdvisorAnswer {
    Tick due = 0;
    tifa::ReadItem card;
    std::string wiki;  // 21 November: the name looked up, for an article (empty for a card)
  };
  std::vector<AdvisorAnswer> advisor_answers_;
  std::map<int, int> asked_of_;
  std::map<std::string, int> asked_about_;  // the thing each question was about, by its handle
  bool advisor_off_ = false;
  int asks_taken_ = 0, asks_wrong_ = 0, asks_lost_ = 0;
  Tick advisor_free_ = 0;  // Quest 23: with a lane, the tick the question it is at (or the last one waiting) is answered
  int asks_waited_ = 0;    // and the questions that waited their turn behind another
  // 19 November: her eyes keep pictures for a study, for a question to an
  // advisor that sees, and for their own matcher; the matcher's looks on
  // their way; the counts.
  bool keeps_pictures() const { return cfg_.study || cfg_.matcher || (cfg_.advisor && cfg_.advisor_sees); }
  void matcher_looks(int index);
  std::vector<AdvisorAnswer> matcher_answers_;
  int looks_given_ = 0, looks_sure_ = 0, looks_wrong_ = 0;
  // 21 November: Wikipedia's stand-in, its articles on their way, how often each name was looked up (its dice), the counts.
  void take_wiki(const tifa::Intent& intent);
  std::vector<AdvisorAnswer> wiki_answers_;
  std::map<std::string, int> wiki_of_;
  int wiki_asked_ = 0, wiki_given_ = 0, wiki_misread_ = 0;
  Tick wiki_free_ = 0;  // 21 November (evening): read one after another, as the Pi does; the tick the last is due
  void take_ask(const tifa::Intent& intent);
  int asked_back_ = 0, misheard_ = 0;
  std::string world_tag_ = "sim";
  // Her eyes (iteration 10), with dice of their own so that a world without
  // a focus rolls exactly as it did before.
  bool looking_ = false;
  float look_x_ = 0.f, look_y_ = 0.f;
  float face_dx_ = 1.f, face_dy_ = 0.f;  // which way the eyes face (iteration 12), with a view
  std::mt19937_64 eye_rng_;
  std::mt19937_64 ear_rng_;  // her ears' dice (iteration 12), so a world with sure ears hears exactly as before
  // A camera that lies (iteration 15): its own dice, and what the eyes keep
  // of each thing they track (by the object's index).
  std::mt19937_64 noisy_rng_;
  struct EyeView {                                        // what the eyes keep of each thing, by the object's index
    int track = -1;                                       // the track they follow it by (two lookalikes' can swap)
    float shift_x = 0.f, shift_y = 0.f;                   // its middle as seen from the side she last saw it from
    float from_x = -1e9f, from_y = 0.f, from_head = 0.f;  // where she was, and which way she faced, when that side was seen
  };
  struct EyeTrack {                                       // and of each track, by its id: the tracker's state
    float rx = 0.f, ry = 0.f;                             // where it put the thing last
    float vx = 0.f, vy = 0.f;                             // the velocity it gives
    Tick seen = -1000;                                    // when it last saw it
  };
  std::map<int, EyeView> eye_views_;
  std::map<int, EyeTrack> eye_tracks_;
  int next_track_ = 1;
  float head_was_ = 0.f;  // which way the eyes faced a tick ago (degrees)
  bool head_known_ = false;
  int eye_swaps_ = 0, eye_drops_ = 0, eye_misreads_ = 0;
  int eye_hidden_ = 0, eye_partly_ = 0, eye_flips_ = 0, corner_misses_ = 0;  // iteration 16
  int doorway_misses_ = 0;  // Quest 6
  // What the noisy eyes make of one thing seen this tick (iteration 15):
  // false if they miss it.
  bool noisy_sighting(int index, tifa::Sighting& s, float size, bool with_view, float head_turn);
  void hear_warning(Object& p, const tifa::Intent& intent);  // a warning said to p (iteration 11; iteration 15 as she steps in)
  struct Kick {
    std::string name;
    Tick at = 0;
    float speed = 0.f;
    int ticks = 0;
    std::string at_whom;  // a person's name, or "" for Tifa
  };
  std::vector<Kick> kicks_;
  struct Noise {
    Tick at = 0;
    float x = 0.f, y = 0.f, level = 0.5f;
    int how = 0;    // kPlaced, kUnplaced, kBearing, kStereo
    int floor = 0;  // Quest 4: heard only on its own floor
  };
  std::vector<Noise> noises_;
};

// Ready-made objects.
Object make_stove(float x, float y);
Object make_cabinet(float x, float y);   // a cool silver box: the lookalike
Object make_ball(float x, float y);
Object make_dock(float x, float y);
// Things a lifestyle's focuses may be cued by (iteration 9): a radio is a
// small black box with buttons; a crate is a plain brown box; a vase is a
// polished blue round thing. None of them hurts.
Object make_radio(float x, float y);
Object make_crate(float x, float y);
Object make_vase(float x, float y);
Object make_person(const std::string& face, float x, float y, const std::string& state = "normal");
// A person with the two qualities the rescue order reads: age (child | adult)
// and sex (female | male). Everything else about them is as make_person.
Object make_person(const std::string& face, float x, float y, const std::string& state, const std::string& age,
                   const std::string& sex);

}  // namespace sim
