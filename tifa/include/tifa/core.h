// Tifa core types: what the senses hand in, what the mind hands out.
//
// The mind never sees pixels or motors. It sees sightings made of qualities
// (each with a confidence) plus a body state, and it answers with an intent.
// A simulated world, a Unity scene or a real robot all speak this format.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace tifa {

using Tick = std::int64_t;
using EntityId = std::int32_t;
using QualityId = std::int32_t;
using PlaceId = std::int32_t;
constexpr EntityId kNoEntity = -1;
constexpr EntityId kSomeoneSaid = -2;  // q45h: a person said it, not known which (a doubt from a memory before q45h)

// One quality of a thing, as the senses report it.
// Symbolic qualities carry a tag ("shape" = "box"); numeric ones carry a
// value normalised to 0..1 ("temperature" = 0.95).
struct Quality {
  std::string key;
  std::string tag;
  float num = 0.f;
  bool numeric = false;
  float confidence = 1.f;

  static Quality Tag(const std::string& key, const std::string& tag, float conf = 1.f) {
    Quality q;
    q.key = key;
    q.tag = tag;
    q.confidence = conf;
    return q;
  }
  static Quality Num(const std::string& key, float v, float conf = 1.f) {
    Quality q;
    q.key = key;
    q.num = v;
    q.numeric = true;
    q.confidence = conf;
    return q;
  }
};

// One thing seen this tick, where it is and what it is like.
struct Sighting {
  float x = 0.f, y = 0.f;
  std::vector<Quality> qualities;
  // How fast it is moving, in units a tick, when the senses know (iteration
  // 11): the eyes' tracker estimates it. Without it the mind works the motion
  // out itself from where the thing was a tick ago.
  bool has_velocity = false;
  float vx = 0.f, vy = 0.f;
  // Which way a person faces (iteration 14): where they are looking, as a
  // direction on the floor, when the body knows (Unity knows each person's
  // heading; the text world scripts it). Without it she reads people by how
  // they move alone.
  bool has_facing = false;
  float fx = 1.f, fy = 0.f;
  // The eyes' track id (iteration 15), when the eyes track things: the same
  // id from one frame to the next is the eyes' word that it is the same
  // thing. A second witness to continuity, after where it is: she weighs it,
  // never takes it as given (the eyes swap the ids of lookalikes now and
  // then). -1: the senses keep no tracks (the text world, unless its eyes are
  // noisy).
  int track = -1;
  // Only part of it in view (iteration 15): it runs off the edge of the view
  // (tifa_eyes: the box touches the frame), so its middle is the middle of
  // what shows, not of the thing, and where it is moves as the view moves.
  // Where it is goes on as ever; how it moves takes no evidence from it.
  bool cut = false;
  // How far its nearest surface is from her, on the floor (Tifa on the
  // Quest 13): what a hand has to cover to touch it. The eyes measure it
  // (their depth to the nearest part of the thing); where its middle is,
  // above, is their guess from that and from how wide it looks. Below 0: the
  // senses do not say, and she takes the middle for it, as before.
  float nearest = -1.f;
  // A picture of it the eyes have kept (Tifa on the Quest 16): its handle, a
  // name the eyes and the reader both know it by (a file's name on a real
  // body). Sent when the eyes have kept one at her wish (Intent::picture);
  // empty otherwise. What is in the picture is the reader's business: she
  // keeps the handle on the thing's record and sends it to be studied.
  std::string picture;
};

// A word heard this tick and roughly where it came from.
// Tifa's vocabulary is fixed and small: yes, no, stop, help, "not now".
// People are described by qualities like anything else; two the mind reads
// for the rescue order only are "age" (child | adult) and "sex" (female | male).
struct Heard {
  Heard() = default;
  Heard(float hx, float hy, std::string w, float c = 1.f) : x(hx), y(hy), word(std::move(w)), conf(c) {}  // (Quest 29: the
  // fields below are left out by every older braced Heard{x, y, word, conf})
  float x = 0.f, y = 0.f;
  std::string word;
  // How sure the ears are of the words (iteration 12): 1 when the body gives
  // none (a typed word, the text world). At kHeardClearly or more the word
  // counts; below that she asks back ("Did you say \"help\"?") rather than
  // act on it, except a "stop", which counts from kStopHeard.
  float conf = 1.f;
  // Quest 29: what a small language model made of the whole sentence (the ears' free recognizer's words), when the
  // body asked one (advisor/understand.h). `said`: the sentence. `need`: which of the needs she knows it is, by its
  // words ("for washing hands"), or empty. `thing`: a thing it names, in its words, or empty. `negated`: it said not
  // to ("don't touch that"). Empty, as everywhere before: her own phrase table only.
  std::string said;
  std::string need;
  std::string thing;
  bool negated = false;
  // q45c (15 December, after his q45 run: a word held 3 s for a meaning that took 3 to 8 s): the body does not hold a
  // word for its meaning. The word goes at once with `said`; when the meaning comes, it comes as a heard entry of its
  // own with `late` set, the same `word` and `said`, and `need`, `thing`, `negated`: not a new word, the meaning of
  // that one (Mind::take_late_meaning). False, as everywhere before: a word.
  bool late = false;
};

// A sound that is not words (iteration 13): a noise her ears picked up, with
// where it came from when the body can tell (placed), else only that there
// was one. Something unexpected: it takes her attention (the mind's novelty).
struct Sound {
  float x = 0.f, y = 0.f;
  bool placed = true;       // false: the ears heard it but nobody knows from where
  std::string kind = "noise";
  float level = 0.5f;       // how loud, 0 to 1
  // Where it came from as a direction only (iteration 14): a stereo
  // microphone or an array gives a bearing, not a place. In degrees
  // counterclockwise on the floor: from +x (0 is +x, 90 is +y), or with
  // relative = true from the way her head faces (0 straight ahead, 90 to her
  // left, -90 to her right). A stereo pair cannot tell front from back: then
  // front_back is true, and the sound may as well have come from the mirror
  // of that bearing behind her. Only for a sound that is not placed.
  bool has_bearing = false;
  float bearing = 0.f;
  bool relative = false;
  bool front_back = false;
};

// What her body feels of itself (Tifa on the Quest 13, the user's direction
// of 12 November: "she needs the sense to know where her limbs are, what she
// holds, how hard her motors work, balance, faults and all that"). A robot
// has it from its joint encoders (where its hand is, how far its arm is out,
// how far it leans), an inertial unit (how steady it stands), its motors'
// currents (how hard they work), its gripper and its own checks. Where the
// hand is, is worked out by the body from its joints, as its balance is: a
// low-level competence. A body that does not say (known false: the text
// world as it was, Unity before Quest 13) leaves her reaching blind, as
// before.
struct Limbs {
  bool known = false;
  // Her hand, in her plane: where it is now, and how far out from her own
  // centre. After a reach: where it got to.
  float hand_x = 0.f, hand_y = 0.f;
  float hand_out = 0.f;
  float arm = 0.f;         // how far her arm is stretched: 0 at her side, 1 as far as it goes
  float lean = 0.f;        // how far she leans in: 0 upright, 1 as far as she can and keep her feet
  float lean_reach = 0.f;  // how much further out a full lean would put her hand, as she stands now (0: she cannot lean)
  float balance = 1.f;     // how steady she stands: 1 steady, 0 going over
  float effort = 0.f;      // how hard her motors work: 0 at rest, 1 all they have
  bool holding = false;    // something is in her hand
  bool can_hold = false;   // Quest 22: her hand is one that holds (a gripper): it can grasp, carry and set down one thing
  std::vector<std::string> faults;  // what does not answer: "arm", "legs", ...
  bool fault(const std::string& part) const {
    for (const auto& f : faults)
      if (f == part) return true;
    return false;
  }
};

// What her hand felt of the thing it met (Tifa on the Quest 14: touch as a
// sense, with a push; the user's direction of 12 November, "what about
// touch"). Built from the sensor a robot will really have: a force sensor
// at its wrist (or its arm's motor currents) says how hard a thing pushes
// back; its joints, which the body sense already reads, say how far her
// hand went on once it met the thing. No skin: hardness, texture and
// wetness are not here. A reader outside the mind (a stand-in in the sim,
// dirtied on dice of its own; a narrow AI with the real fingertip later)
// turns the readings into her terms: qualities, each with a confidence.
// "weight" is how hard the thing was to move, as a share of all her arm can
// give (0 light as nothing, 1 all she has): what a push can tell. Weight
// proper needs a lift, and waits for hands that hold. A body that does not
// say (known false): she touches as before, and never pushes.
struct Felt {
  bool known = false;     // the body has a hand that feels
  bool contact = false;   // her hand met something on its last reach
  float force = 0.f;      // the most the thing pushed back, as a share of all her arm can give (0..1)
  float gave = 0.f;       // how far the thing gave way under her hand, in metres (0: it did not give)
  float back = 0.f;       // how far it came back with her hand as she let off (it rocked, or sprang back)
  bool went_on = false;   // it went on ahead of her hand: contact was lost while she still pushed (it rolls)
  std::vector<Quality> qualities;  // what the reader makes of it: "weight", with a confidence
  // Her hand that holds (Quest 22, the user's choice of 23 November: one gripper, one thing). On a grasp: whether
  // it held, and when not, why: it slipped (round and smooth, or heavy in her hand), it was too big for her hand to
  // close on, it does not come (fixed, part of the building), or it was too heavy to lift (`lift` above 1). `lift`:
  // how heavy it is in her hand, a share of all she can lift (-1 not felt). A slip as she carries it is told the same.
  bool grasped = false;
  bool held = false;
  bool slipped = false;
  bool too_big = false;
  bool stuck = false;
  float lift = -1.f;
  // The reader's word for one key, and how sure it is (-1 and 0 when it has none).
  float num(const std::string& key, float* conf = nullptr) const {
    for (const auto& q : qualities)
      if (q.key == key && q.numeric) {
        if (conf) *conf = q.confidence;
        return q.num;
      }
    if (conf) *conf = 0.f;
    return -1.f;
  }
};

struct BodyState {
  float battery = 100.f;  // percent
  bool docked = false;
  float pain = 0.f;       // 0..1, physical damage signal
  bool contact = false;   // the last touch actually made contact
  bool collision = false; // the last move was stopped by something (a wall, an edge)
  bool pushed = false;    // the body was moved by an outside force, not its own motors
  bool fell = false;      // the body fell (a step, an edge) and caught itself; pain comes with it
  bool stop = false;      // the hardware / reflex stop is asserted
  // How far from her own centre her hand reaches (Tifa on the Quest): a
  // body with bulk stands off from what it touches, so contact is possible
  // further out than the point body's kTouchRange. 0: not stated, and the
  // mind takes kTouchRange (the text world's body is a point). With limbs
  // (Quest 13): how far out her hand gets standing upright, arm level.
  float reach = 0.f;
  // Quest 22: her body's map took her way through a doorway, and the way is blocked there (its door is shut):
  // where. What is there is for her eyes to see.
  bool way_blocked = false;
  float way_x = 0.f, way_y = 0.f;
  Limbs limbs;  // what her body feels of itself (Quest 13)
  Felt felt;    // what her hand felt of the thing it met (Quest 14)
};

// The walkable area, as the body's navigation layer knows it (a map is a
// low-level competence, like balance; the thinker only chooses where to go).
struct Extent {
  bool known = false;
  float xmin = 0.f, xmax = 0.f, ymin = 0.f, ymax = 0.f;
};

// Something read online (iteration 8): one page, from one site, about things
// with some qualities, saying touching them hurts ("careful") or is fine
// ("safe"), in loose words like anything said to her. What she reads is
// information, never orders: anything else a page says is noted, nothing more.
struct ReadItem {
  std::string site;
  std::vector<Quality> about;
  std::string says;
  std::string text;  // the page's own words, for the journal
  // The study in her sleep (Tifa on the Quest 16): a page a reader found for
  // a picture of hers. `picture` is the handle she sent (empty: a page from a
  // look-up, as before), `kind` what the page calls the thing in the picture
  // ("stove"), `claims` what it says of things of that kind, in her own form:
  // "push" (stays | gives | goes on | comes back), "use" (what it is for),
  // "belongs" (the room it is found in). `says` is, as ever, whether touching
  // them hurts. A page is one site's word: what she makes of it is her own
  // business.
  std::string picture;
  std::string kind;
  std::vector<Quality> claims;
  // Her advisor's card (Tifa on the Quest 19): the answer to a question of
  // hers about a thing. `asked` is the handle of that question (empty: a
  // page, as before), `site` her advisor (kAdvisorSite), `kind` what it
  // takes the thing for, `says` whether touching such things hurts, `text`
  // its own words, and `claims` what it says of things of that kind in her
  // own form, as a page's ("push", "use", "belongs", "is"), and of her
  // question: "fits" (yes | no: whether what she told it of the thing fits
  // that kind), "can" (push | no: whether she can use such a thing with what
  // her body can do), "need" (yes | no: whether she needs it for what she is
  // doing), and "sure" (a number, 0 to 1: how sure it says it is). One
  // source's word, like a page: what she makes of it is her own business.
  std::string asked;
};

// The name her advisor goes by as a source in her memory (Quest 19).
constexpr const char* kAdvisorSite = "my advisor";
// Her eyes' matcher (19 November): a narrow network in her eyes, as her face
// models are, that scores a picture her eyes kept against the names she
// knows. What it finds is a look among what she read: `site` kEyesSite,
// `picture` the handle of the picture, `kind` the name it looks most like
// (empty: none), and in `claims` the number "sure", its share of the vote for
// that name (0 to 1). A look is her eyes' word, a guess by look: her mind
// decides what to make of it.
constexpr const char* kEyesSite = "my eyes";
// Wikipedia by name in her sleep (21 November): asleep, for a name she calls
// a thing by and has no article for, she asks her body for Wikipedia's
// article on things of that name (Intent::wiki), and the body brings back
// what it says, read into her own form, as a page among what she read:
// `site` kWikiSite, `kind` the name she asked about (empty: no article she
// can use), `says` "careful" when the article warns that such things can
// hurt (never "safe": an article that does not warn assures nothing), and
// `claims` "use", "belongs", "push" and "is" as a page's. It was looked up
// by the name, so what of it fails on a thing tells against the name, not
// against Wikipedia.
constexpr const char* kWikiSite = "Wikipedia";

// What the eyes can see now (iteration 10): the way they face on the floor
// and how wide they see, in degrees. A camera sees only what is in front of
// it, so a thing she expects outside its view is out of sight, not missing,
// and a voice from out there is someone she turns to see. Unknown (the text
// world, or eyes that see all round): everything in range is in view.
struct View {
  bool known = false;
  float dx = 1.f, dy = 0.f;
  float fov = 360.f;
  float closest = 0.f;  // the closest floor in view: nearer is under the camera's view
};

// How far the eyes see in each direction (iteration 16): the nearest surface
// (a wall, a thing, a person) per bearing, left to right across fov degrees
// about the direction (dx, dy). A spot further off than the depth in its
// direction has something in front of it: she cannot see it from here, so
// a thing expected there is not missing. Empty: the eyes do not say.
struct Scan {
  std::vector<float> depth;
  float dx = 1.f, dy = 0.f;
  float fov = 360.f;
  bool known() const { return !depth.empty(); }
};

// A corner of the room the eyes see (iteration 16): where two walls meet.
// Convex (Quest 4, the bigger world): it points at her, the two walls seen
// from outside the angle they make, as the inner corner of a room that goes
// round a corner (an L) is from inside that room. A room's own corners,
// seen from inside it, are not; nor is every corner of a room that is a
// plain box (iteration 16's rooms).
struct Corner {
  float x = 0.f, y = 0.f;
  float confidence = 1.f;
  bool convex = false;
};

// An opening in a wall the eyes see (iteration 16): its two edge points.
struct Doorway {
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
};

// A stretch of wall the eyes see standing on the floor (Tifa on the Quest 8,
// the user's baseboard rule: "cast a ray along the base board to floor corner
// from the door around the walls until it hits a spot where the line ends and
// it is just floor or something else"): from (x0, y0) to (x1, y1) in her
// plane, left to right across the view, and what ends it at each end.
struct WallRun {
  enum End {
    View,     // the view's side, or nothing seen there within range: the wall goes on unseen
    Corner,   // another wall meets it there, no jump between them
    Opening,  // an edge of a doorway: the floor runs on through the gap
    Thing,    // a nearer surface cuts it off: something standing in front of the wall
    Free,     // a jump to further off that nothing explains: the wall's end, the room going round a corner
    Behind    // a nearer wall cuts it off: it goes on behind that wall, out of this room
  };
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
  End end0 = View, end1 = View;
};

inline const char* wall_end_name(WallRun::End e) {
  switch (e) {
    case WallRun::Corner: return "corner";
    case WallRun::Opening: return "opening";
    case WallRun::Thing: return "thing";
    case WallRun::Free: return "free";
    case WallRun::Behind: return "behind";
    case WallRun::View:
    default: return "view";
  }
}
inline bool wall_end_from_name(const std::string& s, WallRun::End& e) {
  if (s == "view") e = WallRun::View;
  else if (s == "corner") e = WallRun::Corner;
  else if (s == "opening") e = WallRun::Opening;
  else if (s == "thing") e = WallRun::Thing;
  else if (s == "free") e = WallRun::Free;
  else if (s == "behind") e = WallRun::Behind;
  else return false;
  return true;
}

// A stretch of floor that is dangerous to step into (iteration 11): a drop,
// a step down, a hole. The body's own map knows it (a cliff sensor, a marked
// stair, or a drop it has fallen into); the mind never learns it as a fear.
struct Area {
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
};

struct Observation {
  Tick t = 0;
  PlaceId place = 0;
  // Whether the body knows which place she is in (iteration 14). A world
  // that hands her rooms knows; a real body does not (it sends place -1),
  // and then she works the place out from the stay-put things she sees.
  bool place_known = true;
  float x = 0.f, y = 0.f;  // Tifa's own position
  // The floor she is on (Quest 4, floors), as the body knows it: 0 the
  // ground floor, -1 the one below, 1 the one above. Every place on it,
  // hers and everything she senses, is on it.
  int floor = 0;
  Extent extent;
  View view;
  float home_route = -1.f;  // the body's own route length to its charger, if its navigation knows one
  std::vector<Sighting> sightings;
  std::vector<Heard> heard;
  BodyState body;
  bool web = false;            // she can look things up now (Wi-Fi): a bonus, never a need
  // A reader is there for her pictures (Tifa on the Quest 16): the eyes keep
  // a picture when she wishes for one, and asleep on the dock she can send
  // one to be studied while the reader can be reached (reader_on: its web is
  // up; off, her pictures wait). Without a reader (every world before Quest
  // 16) she wishes for no picture and studies nothing. Apart from `web`,
  // which is whether she can look things up herself.
  bool reader = false;
  bool reader_on = false;
  // Her advisor (Tifa on the Quest 19): a language model the body can carry
  // a question of hers to (Intent::ask) and bring the answer back from, as a
  // card among what she read (ReadItem::asked), many ticks later. `advisor`:
  // there is one, by the body's word; `advisor_on`: it can be reached now.
  // Never a need: without one she asks nothing and is the mind she was.
  bool advisor = false;
  bool advisor_on = false;
  // Her advisor sees (19 November): the body sends the picture her eyes kept
  // of a thing with her question about it (Intent::ask_picture), so she
  // wishes for a picture of what she is about to ask about, and asks once
  // she has it. Off (a model that reads words only, and every world before):
  // as it was.
  bool advisor_sees = false;
  // Her advisor's slow lane (Tifa on the Quest 23, 24 November; the user:
  // "she needs another thread to process slower advisor interaction so she
  // can still experience the world as she slowly gains deeper information
  // about mundane geometries"). `advisor_lane`: how many questions of hers
  // the body's advisor holds at once, the one it is at and the ones waiting
  // their turn behind it; it answers them one after another and lets none go
  // for a newer one. 0 (a body that says nothing, and every world before):
  // one question at a time, as it was.
  int advisor_lane = 0;
  // Her voice is busy (24 November): the body is still saying words of hers,
  // or has some waiting to be said. Her wait for a person's answer to a
  // question of hers runs from when her voice has finished it. A body that
  // does not say (the text world, where her words are heard the tick she
  // says them): never busy, as it was.
  bool speaking = false;
  // Her eyes have a matcher (kEyesSite): when they keep a picture they say,
  // a moment later, which of her names it looks most like.
  bool matcher = false;
  // Wikipedia (21 November): the body can look a name up there now, for her
  // sleep (Intent::wiki). Off (every world before): she looks nothing up.
  bool wiki = false;
  std::vector<ReadItem> read;  // what her last look-up found
  std::string world = "sim";   // which world this is, "sim" or "real": stamped on her memories, never read by a choice
  std::vector<Area> drops;     // drops the body's map knows (iteration 11): read only to see a person heading into one
  std::vector<Sound> sounds;   // noises heard this tick (iteration 13): each one unexpected, each takes her attention
  Scan scan;                   // how far the eyes see each way (iteration 16)
  std::vector<Corner> corners;   // the room's corners in view (iteration 16)
  std::vector<Doorway> doorways;  // the openings in view (iteration 16)
  std::vector<WallRun> walls;     // the stretches of wall in view, standing on the floor (Quest 8)
  float light = 1.f;              // Quest 22: how much light there is where she stands (1 lit, near 0 dark)
};

enum class Act {
  Wait,
  Explore,             // go look at a place
  Approach,            // go up to a thing
  ApproachCautiously,  // go up to a thing but keep a standoff distance and look closely
  Touch,               // ordinary contact
  TouchCarefully,      // brief, light contact: safe exploration of a verified lookalike
  Retreat,             // move away from a thing
  Offer,               // offer help to a person (speech)
  Help,                // carry out accepted help
  FetchHuman,          // go get another person
  GoToDock,
  Hibernate,
  Say,
  LookUp,              // look up things like this one online (iteration 8): one tick, when the web is there
  // Acting without asking (iteration 11), only when serious harm is seconds
  // away, and never on a person. StepIn: go to (tx, ty) and stand there, her
  // body in the way, touching no one. MoveAside: take hold of the thing at
  // (tx, ty), never a person and never a hazard, and set it down at (put_x,
  // put_y), out of the way. Neither is ever learned from or chosen by the vote.
  StepIn,
  MoveAside,
  // A push (Tifa on the Quest 14): her hand on a thing, pressing, to feel
  // how hard it is to move and see what it does. A guarded press: the body
  // pushes with rising force up to `press` (a share of all her arm can
  // give) and stops as soon as the thing gives a few centimetres. Never a
  // person, never a hazard or a feared thing. Last in the list, so every
  // act before it keeps its number.
  Push,
  // The study in her sleep (Tifa on the Quest 16): asleep on the dock, with
  // the web there, she sends a picture she kept (`text` is its handle) to
  // the reader, who answers some ticks later with the pages it found
  // (Observation::read, each carrying the handle). Nothing of her body
  // moves. After Push, so every act before it keeps its number.
  Study,
  // Quest 22 (her hand that holds, and things with state): close her hand on a thing and lift it; set what is in
  // her hand down at (put_x, put_y); work a thing's handle or switch (a door opens or shuts, a switch goes on or off).
  Grasp,
  Place,
  Use,
  COUNT
};
const char* act_name(Act a);

struct Intent {
  Act act = Act::Wait;
  EntityId target = kNoEntity;  // Tifa's own id for the thing (logs and tests)
  float tx = 0.f, ty = 0.f;     // where that thing is; the world resolves it
  float stop_at = 0.f;          // for approaches: keep this distance
  std::string text;             // for Say / Offer; for LookUp, what she types
  // A Say that asks the person a question about a thing (iteration 8): the
  // thing is the one at (ax, ay). "Jo, is the silver box safe to touch?"
  bool asks_about = false;
  float ax = 0.f, ay = 0.f;
  // Where to look next (iteration 10): the point her eyes should fix on, and
  // the thing there (her own id, for logs). The body turns its head (in Unity,
  // the camera) so that the next observation has that thing in focus and the
  // rest of the room in the corner of her eye. Looking takes no tick of its
  // own: it rides on every intent. No look: the head stays where it was.
  bool looks = false;
  float look_x = 0.f, look_y = 0.f;
  EntityId look_at = kNoEntity;
  // MoveAside (iteration 11): where to set the thing down.
  float put_x = 0.f, put_y = 0.f;
  // Said loud (iteration 12): a warning called out unasked (the first rung of
  // iteration 11's ladder). The body says it louder; in the text world it
  // carries kShoutRange instead of speaking distance.
  bool loud = false;
  // A word said as she steps in or moves a thing out of someone's way
  // (iteration 15, the ladder: her body at once when, should a word alone
  // fail, there would be no time left for it). The word is for the person
  // at (wx, wy), as a Say's is for the one at (tx, ty); said loud.
  bool warns = false;
  float wx = 0.f, wy = 0.f;
  // Go to the charger by the body's own way (iteration 15.1): the mind does
  // not know where the dock is, but the body says it knows a route home
  // (home_route), so the body takes her; tx, ty are then only where she is.
  bool home = false;
  // Take the stairs (Quest 4, floors): +1 up a floor, -1 down. The body
  // takes her to the stairs at (tx, ty) by its own way and up or down them,
  // as it takes her home; she comes off them on the next floor.
  int climb = 0;
  // Lean in (Tifa on the Quest 13): on a touch, how far to lean toward the
  // thing, 0 (upright) to 1 (as far as she can and keep her feet), so that
  // her hand gets to a face a little beyond her arm. Bending down to a low
  // thing is the body's own doing, as its balance is.
  float lean = 0.f;
  // How hard to press (Tifa on the Quest 14): on a push, the most force her
  // arm may use, as a share of all it can give (0..1). The body raises its
  // force to that and no further, and stops as soon as the thing gives.
  float press = 0.f;
  // A wish for a picture (Tifa on the Quest 16): the eyes are to keep a
  // picture of the thing at the look point (look_x, look_y), as it is in
  // their frame now, for her to study in her sleep. It rides on any intent,
  // as a look does. The eyes keep none with a person in the frame, and then
  // say nothing: she wishes again another time.
  bool picture = false;
  // A question for her advisor (Tifa on the Quest 19): about the thing at
  // (ask_x, ask_y). It rides on any intent, as a look does, and nothing of
  // her body moves for it. `ask` is its handle (empty: no question), which
  // the answer carries back (ReadItem::asked); `ask_kind` the name she has
  // for the thing already, if any (the answer is then about that kind);
  // `ask_picture` the handle of the picture her eyes kept of it, if any (so
  // a body can tell which thing is meant; the picture itself is for the
  // study in her sleep). The question in her own words, for the body to
  // send on, steadiest first: `ask_area` (where she is and what is around
  // her), `ask_working` (what she is doing and what her body can do),
  // `ask_focus` (what she knows of the thing) and `ask_question`.
  std::string ask;
  float ask_x = 0.f, ask_y = 0.f;
  std::string ask_kind;
  std::string ask_picture;
  std::string ask_area, ask_working, ask_focus, ask_question;
  // A name to look up on Wikipedia (21 November), asleep: the answer comes
  // back many ticks later as a page from kWikiSite about things of that
  // name. Empty: none. Nothing of her body moves for it.
  std::string wiki;
};

// How sure the senses are of a quality (iteration 10). At kSeenClearly or
// more it is seen clearly: it tells her what a thing is, goes on its record,
// settles a lookalike check, and for a person (a face, a state, an age, a
// sex) it counts at all. Below that, down to kGlimpsed, it is seen from the
// corner of her eye: enough to keep track of a thing she knows and to draw
// her eyes, never enough to learn from or act on. Below kGlimpsed it is not
// seen. The eyes give the thing in focus its qualities clearly and the rest
// of the room roughly, at low confidence.
constexpr float kSeenClearly = 0.6f;
constexpr float kGlimpsed = 0.2f;
// How sure the ears must be of a word for it to count (iteration 12): the
// same bar as seeing clearly. Below it she asks back. A "stop" counts from
// kStopHeard: a stop that was not meant costs nothing, a stop missed could.
constexpr float kHeardClearly = 0.6f;
constexpr float kStopHeard = 0.3f;

// Ranges shared by the mind and the worlds (in world units; one unit is
// roughly a metre). The real body will have its own measured values.
constexpr float kTouchRange = 0.8f;      // contact is possible
constexpr float kCloseLookRange = 2.5f;  // close-up qualities (temperature) become visible
constexpr float kOfferRange = 2.5f;      // speaking distance
constexpr float kHelpRange = 1.0f;       // helping distance
constexpr float kHearRange = 4.0f;       // a word is attributed to a person this close
constexpr float kVoiceStep = 1.5f;       // Quest 28 (Mind::set_voices_by_spot): a voice is the word of someone she sees only this near where it came from
constexpr float kMissingRange = 5.0f;    // close enough that an expected thing should be in view
constexpr float kShoutRange = 8.0f;      // a warning called out carries this far (iteration 11)

float dist(float ax, float ay, float bx, float by);
float clamp01(float v);
// Floors in the mind's plane (Quest 4): floor f other than 0 lies kFloorShift
// times f along x from the body's own frame, so that nothing on one floor is
// ever near anything on another. Floor 0 is the body's frame as it is.
constexpr float kFloorShift = 1000.f;
int floor_of_x(float x);        // the floor a point of her plane is on
float floor_local_x(float x);   // its x on that floor, in the body's frame
// Whether a point on the floor is in the eyes' view (iteration 10): always,
// when the view is not known; otherwise inside the field of view, a few
// degrees in from its edges, and not under the camera's view (nearer than
// its closest floor, or half a metre).
// Whether a point is in the camera's view: known and within its angle, less
// a margin (5 degrees: the edge of the view is not a clear look). A wider
// margin asks for a point well inside it (iteration 15).
bool in_view(const Observation& obs, float x, float y, float margin = 5.f);
// The bearing of the vector (rx, ry) in degrees to the left of (dx, dy)
// (iteration 16; negative to the right).
float bearing_of(float dx, float dy, float rx, float ry);
// Something seen in front of the spot (iteration 16): the eyes' depth in
// its direction stops short of it by more than its size and a margin. False
// when the eyes give no scan, or the spot is outside the scan.
bool hidden(const Observation& obs, float x, float y, float size = 0.f);
// The eyes' depth sees clear past the spot (Quest 7): in its direction, and
// in the directions either side of it, the nearest surface is further off
// than the far side of a thing of that size standing there would be, with
// the depth's own noise allowed for. Then the spot is empty. Depth that
// stops at the spot, or short of its far side, is something standing there,
// whether or not the eyes made it out as a thing: on the headset they make
// out one thing in several a frame (a thing against a wall merges into the
// wall from a few metres off), so a thing they do not report is not a thing
// that is gone. False when the eyes give no scan, or the spot is outside it,
// or something is seen in front of it: not known either way.
bool seen_past(const Observation& obs, float x, float y, float size = 0.f);
// In the eyes' view with nothing seen in front of it (iteration 16).
inline bool in_clear_view(const Observation& obs, float x, float y, float margin = 5.f, float size = 0.f) {
  return in_view(obs, x, y, margin) && !hidden(obs, x, y, size);
}

}  // namespace tifa
