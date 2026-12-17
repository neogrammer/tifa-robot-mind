// The thinker. One tick: sense -> recognize -> notice the body -> hear ->
// needs -> feel -> learn -> choose.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <utility>
#include <string>
#include <vector>

#include "tifa/affect.h"
#include "tifa/core.h"
#include "tifa/feelings.h"
#include "tifa/json_min.h"
#include "tifa/memory.h"
#include "tifa/personality.h"
#include "tifa/reflex.h"
#include "tifa/virtues.h"
#include "tifa/words.h"
#include "tifa/worldview.h"

namespace tifa {

// The three voices (iteration 7). Every option gets a say from passion (her
// feelings), desire (her drives, and not wanting pain) and reason (what she
// predicts, and how sure she is). At full strength passion has 45 of the say,
// desire 35 and reason 20, so passion beats either of the others alone and
// desire and reason together beat passion. Below full strength each voice
// counts as its share times its strength. The hard rules sit outside the
// vote: forbidden acts never become options at all.
constexpr float kPassionShare = 0.45f;
constexpr float kDesireShare = 0.35f;
constexpr float kReasonShare = 0.20f;
// A voice's say on one option: about what it asks for while it speaks softly,
// never more than its share however loud it gets.
inline float voice_say(float raw, float share) { return share * std::tanh(raw / share); }
// The vote on one option from the three voices. Reason is given already as a
// say (its share times how sure it is times whether the act will work).
inline float vote_of(float passion, float desire, float reason) {
  return voice_say(passion, kPassionShare) + voice_say(desire, kDesireShare) +
         (std::max)(-kReasonShare, (std::min)(kReasonShare, reason));
}

struct Journal {
  std::vector<std::string> lines;
  void log(Tick t, const std::string& s);
  bool contains(const std::string& needle) const;
  int count(const std::string& needle) const;
  std::string tail(int n) const;
};

// What Tifa sees this tick, after recognition.
struct Visible {
  EntityId id = kNoEntity;
  int sighting = -1;
  QualitySet q;
  float x = 0.f, y = 0.f;
  float distance = 0.f;
  bool is_new = false;
  // Seen clearly this tick (iteration 10): in focus, or a world that gives
  // every quality clearly. Otherwise a thing she knows, kept track of from
  // the corner of her eye: what she knows of it is memory, not sight.
  bool clear = true;
  // How far its nearest surface is from her (Quest 13), when the eyes say:
  // what her hand has to cover. Below 0: not said, and its middle stands
  // for it, as before.
  float nearest = -1.f;
  std::string cue;     // a person glimpsed in a state that may be an emergency ("hurt")
  std::string state;   // Quest 22: how it is set, as her eyes see it clearly ("shut", "open", "on", "off"; of a person, their state)
  bool coming = false; // moving toward her, fast
  // On the move toward her a step or two, not yet seen to keep coming
  // (iteration 15): her eyes go to it, nothing more.
  bool maybe_coming = false;
  // Which way a person faces, when the body says (iteration 14).
  bool has_facing = false;
  float fx = 1.f, fy = 0.f;
};

// The evidence for how a thing moves (iteration 15): the latest steps she
// saw it take, newest first, in units a tick. Eyes can be wrong: a big box
// seen from a new side, or cut by the edge of the view, seems to jump, and
// a tracker turns one jump into a velocity it keeps for a while. So motion
// counts only when her own sightings of the thing agree with it, step after
// step: each step above what the eyes' wobble could make (kStepNoise), the
// same way as the motion and about as far. The user's rule of 28 October:
// "a little slower for less false alarms i think is way better".
constexpr float kStepNoise = 0.15f;  // units a tick: a smaller step is the eyes' wobble, not motion
constexpr int kComingSteps = 3;      // a thing coming at someone (her too): three steps, about 0.6 seconds
constexpr int kHeadingSteps = 2;     // a person heading somewhere: two steps (my reading, built)
// Steps the eyes could have made (iteration 15). Eyes place things where they
// were a moment ago while the head swings: as her head starts or stops
// turning, everything seen then seems to slip round her, the other way, by
// part of the turn (the user's run 4: a still box read as coming at Jo while
// her head turned). And a thing running off the edge of the view shows only
// part of itself, its middle moving with the view (the eyes say so: cut). A
// step that goes the way her own turn would make a still thing slip, no
// further than kTurnSlip of the change in her turn could take it at that
// distance (when the change is kStillTurn degrees or more), or a step to or
// from a cut sighting, is not trusted: it may be the eyes. Motion counts only
// with one trusted step at least among the steps that make it.
constexpr float kStillTurn = 5.f;
constexpr float kTurnSlip = 0.2f;
constexpr float kTurnSlipMax = 8.f;  // and at most this many degrees of slip, as a camera's lag is (a tenth of a right angle)
struct Steps {
  float x[4] = {}, y[4] = {};
  bool trusted[4] = {};
  int n = 0;
  void add(float sx, float sy, bool trust = true) {
    for (int k = 3; k > 0; --k) {
      x[k] = x[k - 1];
      y[k] = y[k - 1];
      trusted[k] = trusted[k - 1];
    }
    x[0] = sx;
    y[0] = sy;
    trusted[0] = trust;
    n = n < 4 ? n + 1 : 4;
  }
  void clear() { n = 0; }
  // The motion the latest steps add up to, and how many of them agree with
  // it. Over the latest need + 1 steps (all of them when there are fewer;
  // the oldest of them left out while they are still steps, below the noise,
  // so that a thing just set going is judged by its steps, not its rest):
  // their mean must be above the noise, and a step agrees when it is above
  // the noise itself, within about 37 degrees of the mean and from half to
  // twice as far. The motion given back is the mean of the agreeing steps,
  // and trust says whether one of them at least is a step the eyes could
  // not have made. So one step the eyes got wrong among three good ones does
  // not undo what she has seen (a danger seen does not blink off on a jitter
  // of the eyes), while a wobble back and forth adds up to nothing, and one
  // jump among moving steps is too big to agree with their mean. Gives 0,
  // and no motion, when the mean is below the noise.
  int proven(int need, float& vx, float& vy, bool& trust) const {
    int k = n < need + 1 ? n : need + 1;
    vx = vy = 0.f;
    trust = false;
    if (k <= 0) return 0;
    // The newest step below the noise, and one to trust (her head still
    // enough that the eyes could not have lagged it): it has stopped, as far
    // as she can tell, whatever the steps before it. An untrusted small step
    // may be the eyes', and the steps before it decide.
    if (x[0] * x[0] + y[0] * y[0] < kStepNoise * kStepNoise && trusted[0]) return 0;
    while (k > 1 && x[k - 1] * x[k - 1] + y[k - 1] * y[k - 1] < kStepNoise * kStepNoise) k--;
    float sx = 0.f, sy = 0.f;
    for (int i = 0; i < k; ++i) {
      sx += x[i];
      sy += y[i];
    }
    const float mx = sx / static_cast<float>(k), my = sy / static_cast<float>(k), ml = std::sqrt(mx * mx + my * my);
    if (ml < kStepNoise) return 0;
    int agree = 0;
    float ax = 0.f, ay = 0.f;
    for (int i = 0; i < k; ++i) {
      const float sl = std::sqrt(x[i] * x[i] + y[i] * y[i]);
      if (sl < kStepNoise || sl > 2.f * ml || sl < 0.5f * ml || (x[i] * mx + y[i] * my) < 0.8f * sl * ml) continue;
      agree++;
      ax += x[i];
      ay += y[i];
      trust = trust || trusted[i];
    }
    if (agree == 0) return 0;
    vx = ax / static_cast<float>(agree);
    vy = ay / static_cast<float>(agree);
    return agree;
  }
};

// Something in the corner of her eye that she has not looked at yet
// (iteration 10): rough qualities, where it is, and whether it seems to be a
// person in trouble or something coming at her. It draws her eyes; she does
// nothing else with it until she has looked.
struct Glimpse {
  float x = 0.f, y = 0.f;
  std::vector<Quality> rough;
  bool person = false;
  std::string cue;
  bool coming = false;
  bool maybe_coming = false;  // a step or two toward her, not yet three (iteration 15): a look, nothing more
  Tick t = 0;  // when (iteration 14): a glimpse a tick ago tells how a new thing moves
  float turn = 0.f;  // how far her head had turned the tick it was seen (iteration 15), degrees, + to the left
  bool cut = false;  // only part of it in view
  int track = -1;  // the eyes' track id, if they keep tracks (iteration 15)
  Steps steps;     // how it has moved, glimpse to glimpse (iteration 15)
};

// Serious harm seconds away (iteration 11): a person closing on a hazard she
// knows, a thing coming at a person fast, or a person heading into a drop the
// body knows, with contact within kDangerTicks. Only this lets her act without
// being asked, and only in the smallest way that can work in time.
struct Danger {
  enum Kind { kHazard = 0, kComing = 1, kDrop = 2 };
  int kind = kHazard;
  EntityId person = kNoEntity;
  EntityId thing = kNoEntity;  // the hazard, or the thing coming at them (none for a drop)
  Area drop;                   // the drop, for kDrop
  float ttc = 0.f;             // ticks until contact, if nothing changes
  float cx = 0.f, cy = 0.f;    // where contact would happen
  float confidence = 1.f;      // how sure she is it is dangerous, and of what she sees
  std::string how;             // how she knows: "it hurt me", "Jo told me", "I read it", "the body knows that drop"
  bool clear = false;          // the person seen clearly just now: enough to act on
  bool held = false;           // seen a tick ago as well: not a flicker
  std::string key;             // "3 thing 1", "3 drop 6,0": the danger
  std::string circumstance;    // "thing 1", "drop 6,0": what a "don't" afterwards is about
  // The thing out of the eyes' view, rolling on in her mind (iteration 14):
  // where it should be now and how it moves.
  bool out_of_view = false;
  float tx = 0.f, ty = 0.f, tvx = 0.f, tvy = 0.f;
  // The person out of the camera's view, where she saw them a moment ago
  // (iteration 14).
  bool person_out_of_view = false;
};
// Ticks to contact that make harm "seconds away": about 3 seconds at 5 ticks
// a second (iteration 11, the proposal agreed on 15 October 2026).
constexpr float kDangerTicks = 15.f;

struct Candidate {
  Intent intent;
  float score = 0.f;  // the vote of the three voices, plus commitment and her word
  float exp_pain = 0.f;
  std::string why;
  std::string basis;  // "from 3 memories", "a guess", or empty for a rule
  std::vector<int> sources;  // the remembered experiences the expectation rests on
  bool guessed = false;
  int n = 0;
  float memory_pain = 0.f;
  float guess_pain = 0.f;
  // The three voices on this option.
  float passion = 0.f;  // raw: what her feelings push for (+) or against (-), fear for herself included
  float desire = 0.f;   // raw: the drives it should satisfy, less the pain it should cost and the effort
  float reason = 0.f;   // reason's say: its share x how sure x whether it will work (-1 .. 1)
  float push[kEmotionCount] = {};  // each feeling's part of passion
  float extra = 0.f;    // commitment to the goal under way, and her word: outside the vote
  bool helps = false;   // serves someone in serious need: courage applies
  std::string read_on;  // the site whose untried warning spoke in reason, if any (iteration 8)
  EntityId feared = kNoEntity;  // what she is afraid of at the end of it, if anything
  int kind = 0;         // what sort of option it is, for the feelings that steer it
  std::string focus;    // the focus of her lifestyle that lifted what she wants from it (iteration 9)
  int later = -1;       // a look into something from her "when I am free" list: its index (iteration 13)
  bool go_and_see = false;  // the option that goes to see what is unexpected (iteration 13)
  EntityId step_off = kNoEntity;  // a walk off the thing she stands on, to push it from beside it (Tifa on the Quest 15)
  bool toward_help = false;  // an act of help, or on the way to one: an offer, going to someone who may need her, going back as she said she would (Quest 25: never left to her dice)
};

class Mind {
 public:
  Mind(std::uint64_t seed, Personality p, Virtues v);

  Intent tick(const Observation& obs);
  SleepReport sleep(Tick now);
  // Floors (Quest 4): the floor she is on, the floors she has been on, and
  // the flights she has taken.
  int floor() const { return floor_; }
  std::set<int> floors_been() const {
    std::set<int> f = floors_been_;
    f.insert(floor_);
    return f;
  }
  int climbs() const { return climbs_; }
  int landings() const { return landings_; }  // Quest 9: climbs followed through, off the stairs at the landing
  int rounds_checks() const { return rounds_checks_; }  // Quest 9: known still things gone to see when bored
  int as_left() const { return as_left_; }    // Quest 9: of those, found as she left them

  // Saving and loading the whole mind (persist.cpp). A save is written to a
  // temporary file and renamed over the old one, so a power cut cannot leave
  // a half-written memory.
  json::Value to_json() const;
  bool restore(const json::Value& v, std::string& err);
  bool save(const std::string& path, std::string& err) const;
  // Her store (Tifa on the Quest 6, the user's direction of 3 November): the
  // bodies of what she knows on floors out of her working set kept on this
  // device's disk, in `dir` (made if it is not there). A mind saved with a
  // store names it, and `load` opens it again. Without one, all she knows is
  // in RAM, as before.
  bool use_store(const std::string& dir, std::string& err) { return mem_.attach_store(dir, err); }
  bool has_store() const { return mem_.has_store(); }
  static bool load_file(const std::string& path, json::Value& out, std::string& err);
  static std::unique_ptr<Mind> load(const std::string& path, std::string& err);

  // What Tifa expects an act to do, for a thing like q.
  struct Estimate {
    float d_drive[kDriveCount] = {};
    float d_fear[kFearCount] = {};
    float d_pain = 0.f;
    int n = 0;             // remembered experiences it rests on
    bool guessed = false;  // nothing close remembered: the slow learner's guess
    bool dreamt = false;   // only dreams are close: a possible truth (iteration 8)
    std::vector<int> sources;  // indices of those experiences
    float memory_pain = 0.f;   // the pain memory alone predicted (before fear is added on top)
    float guess_pain = 0.f;    // the slow learner's raw pain guess, before it is discounted
    float fear_cost = 0.f;     // fear for herself she expects at the end of the act (passion, not desire)
    float certainty = 0.f;     // how sure the prediction is, 0 to 1: memories, their reliability, the track record
    // How far hope raised what she expects of a new thing (exploring only):
    // what she wants from it, never what reason knows of it (iteration 9).
    float hoped[kDriveCount] = {};
  };
  // The track record: how often an expectation Tifa acted on came true.
  Memory::TrackRecord track_record(bool guesses = false) const { return mem_.record_total(guesses); }
  // Her word: promises kept, broken, and made moot by events; and the open ones.
  int promises_kept() const { return promises_kept_; }
  int promises_broken() const { return promises_broken_; }
  int promises_moot() const { return promises_moot_; }
  int promises_open() const { return static_cast<int>(promises_.size()); }
  // Honest readouts: built from state, never chosen for reward.
  std::string say_state() const;
  std::string say_about(EntityId id) const;
  std::string explain_last_choice() const { return last_why_; }
  Estimate expect(const QualitySet& q, Act act) const { return estimate(q, act, nullptr); }
  // A thing or person in plain words.
  std::string name_of(EntityId id) const { return mem_.name_of(id); }

  // Drift (iteration 8). Her temperament as she was born, and whether it may
  // drift: a good stretch of acting against her type nudges a letter toward
  // its other end, one intensely bad new memory her type led her into moves
  // it away at once (at most 10 points) and raises her threat, and no letter
  // ever moves more than 30 points from where she was born. Virtues and hard
  // rules never drift. Off, the temperament holds still (for tests).
  const Personality& born() const { return born_; }
  void set_drift(bool on) { drift_on_ = on; }
  bool drift_on() const { return drift_on_; }
  struct DriftStep {
    Tick t = 0;
    int letter = 0;  // 0 E/I, 1 S/N, 2 T/F, 3 J/P, 4 threat
    float from = 0.f, to = 0.f;
    std::string cause;  // "getting hurt by the hot silver box", "the good times exploring"
  };
  const std::vector<DriftStep>& drift_log() const { return drift_log_; }
  // How far each letter (E/I, S/N, T/F, J/P) tipped the goal under way: its
  // score as she is, less its score with that letter at the middle.
  const float* goal_tips() const { return goal_tip_; }
  // How her temperament has shifted, and why: "I used to keep to myself more;
  // the good times exploring changed that." Empty if it has not.
  std::string say_drift() const;
  // Other people's promises to her that are still open.
  int their_promises_open() const { return static_cast<int>(their_promises_.size()); }

  // Belief, values, lifestyle and focuses (iteration 9). A newborn takes her
  // worldview at birth: her belief given (here, or in the file) or rolled,
  // her values from it, and a lifestyle she chooses from those her values
  // allow. A Tifa woken from a save keeps her belief and her lifestyle, and
  // takes up the file's definitions (what her belief makes matter, what her
  // life's focuses are cued by). `lifestyle` sets one by hand, taken as given
  // (for tests). False, with nothing changed, for a name the file lacks.
  // Without a worldview every value is at the middle and nothing is lifted:
  // she is as she was in iteration 8.
  bool take_worldview(const Worldview& wv, const std::string& belief = "", const std::string& lifestyle = "",
                      std::string* err = nullptr);
  bool has_worldview() const { return has_worldview_; }
  const Belief& belief() const { return belief_; }
  const std::string& belief_how() const { return belief_how_; }
  const Values& values() const { return values_; }
  const Lifestyle* lifestyle() const {
    return lifestyle_ >= 0 && lifestyle_ < static_cast<int>(worldview_.lifestyles.size()) ? &worldview_.lifestyles[static_cast<size_t>(lifestyle_)]
                                                                                           : nullptr;
  }
  const std::string& lifestyle_how() const { return lifestyle_how_; }
  const Worldview& worldview() const { return worldview_; }
  // What she believes, what matters to her and how she lives, in her words.
  std::string say_worldview() const;
  // The focus of her lifestyle a thing in memory lights most, and how
  // strongly (0 for none): its cues in the file, or ones she has learned.
  std::string focus_lit_by(EntityId id, float* strength = nullptr) const;
  // Cues she has learned for her focuses from good times with lit things:
  // (focus, quality) -> 0 to 0.6.
  const std::map<std::pair<std::string, QualityId>, float>& learned_cues() const { return cue_strength_; }
  // Where what she knows about a thing came from (iteration 8): lived, told,
  // read, dreamt or guessed.
  std::string provenance(EntityId thing) const;

  const Affect& affect() const { return affect_; }
  const Memory& memory() const { return mem_; }
  Memory& memory() { return mem_; }
  const Journal& journal() const { return journal_; }
  const Personality& personality() const { return personality_; }
  const Virtues& virtues() const { return virtues_; }
  const Weights& weights() const { return weights_; }
  const Intent& goal() const { return goal_; }
  bool has_goal() const { return has_goal_; }
  bool asleep() const { return asleep_; }
  Tick stopped_ticks() const { return stopped_ticks_; }
  const std::vector<Visible>& visible() const { return visible_; }
  // What is in the corner of her eye, not yet looked at (iteration 10).
  const std::vector<Glimpse>& glimpses() const { return glimpses_; }
  // When she last saw a thing clearly (her own clock; -1 never).
  Tick last_looked_at(EntityId id) const {
    auto it = looked_at_.find(id);
    return it == looked_at_.end() ? -1 : it->second;
  }
  // Focus-gated recall (iteration 10). What she has in mind: the thing in
  // focus, her goal's target, what she set aside for an emergency, the
  // person the rescue order chose, anyone with an open need of hers, and the
  // last few things she had in focus (working memory). Only a thing she has
  // in mind is searched for in memory: what she expects of it, what she read
  // or was told of it, what it reminds her of. Anything else in view is seen
  // from the corner of her eye: she knows what it is (tracking) and how she
  // feels about it (fear and liking are on its record, a lookup, not a
  // search), and she does nothing with it but keep away from it if it is
  // feared, until she looks. With eyes that see everything whole (no focus),
  // everything in view is in focus, so nothing changes.
  bool primed(EntityId id) const { return primed_.count(id) > 0; }
  const std::set<EntityId>& primed_things() const { return primed_; }
  // Working memory: the things last in focus, newest first, with when (her clock).
  const std::vector<std::pair<EntityId, Tick>>& working_memory() const { return working_; }
  // How many things working memory holds, and for how long after each was last
  // in focus (her own ticks). My reading, built: 4 things, 25 ticks (5 seconds).
  void set_working_memory(int things, Tick ticks) {
    working_size_ = (std::max)(0, things);
    working_ticks_ = (std::max<Tick>)(0, ticks);
  }
  int working_memory_size() const { return working_size_; }
  Tick working_memory_ticks() const { return working_ticks_; }
  // Memory searches made in weighing her options since this mind was made or
  // woken from a save: one per expectation looked up (episodic recall and the
  // slow learner), per reading checked and per word on a thing checked.
  std::int64_t memory_searches() const { return searches_weighed_; }
  // What she recalls of a thing, in a few words ("it hurt me once; I keep my
  // distance"), or empty when she knows it only by sight. A readout, built
  // from her record at the moment. As a known thing comes into focus (eyes
  // that focus only), the journal says it: "looking at the hot silver box, I
  // recall: it hurt me once; I keep my distance", at most every 40 seconds
  // for each thing.
  std::string recall_of(EntityId id) const;
  // A goal an emergency broke into, kept to go back to (iteration 10).
  bool has_interrupted_goal() const { return has_interrupted_; }
  const std::string& interrupted_phrase() const { return interrupted_phrase_; }  // what was set aside, in words
  const Intent& interrupted_goal() const { return interrupted_; }
  // How often she went back to what an emergency set aside: said ("back to
  // what I was doing") or silently, already at it again.
  int goals_resumed() const { return resumed_; }

  // The focus stack (Tifa on the Quest 6, the user's direction of 3
  // November). A frame is what she was doing, put aside while she turns to
  // something, and why; a thought's frame carries the answer back. Two kinds:
  // what an emergency made her set aside (kept by its own rules, as since
  // iteration 10), and a thought about something she may not see (someone
  // asked where Jo is: she thinks about Jo, brings what she knows of Jo and
  // of the room round Jo back from disk if it is there, works out the
  // answer, says it, and goes back to what she was doing knowing it). At
  // most kFocusDepth frames; the oldest thought is let go to make room, and a
  // thought nobody is waiting for any more is let go, judged neither way.
  // Nothing on it outranks care: a thought waits while an emergency is on.
  struct FocusFrame {
    enum class Kind { SetAside, Thought };
    Kind kind = Kind::Thought;
    std::string doing;  // what she was doing, in words ("" when nothing)
    std::string why;    // why she turned to this: "Visitor asked where Jo is"
    EntityId asker = kNoEntity;
    FarKind question = FarKind::Nothing;
    std::string subject;           // as asked: "jo", "red ball", "kitchen", a floor
    std::string answer;            // what she found, once she has it
    bool answered = false;
    Tick pushed = 0;               // her clock
    Tick thought_at = -1;          // when she worked the answer out (said the tick after)
    int serial = 0;
  };
  static constexpr int kFocusDepth = 4;
  static constexpr Tick kThoughtKeepTicks = 300;  // a thought not got to in this long is let go
  std::vector<FocusFrame> focus_stack() const;     // bottom first: the set-aside goal, then her thoughts
  int thoughts_thought() const { return thoughts_done_; }    // questions thought out and answered
  int thoughts_let_go() const { return thoughts_let_go_; }  // let go: nobody waiting, or no room
  int thought_fetches() const { return thought_fetches_; }  // records brought back from disk to think about
  // What she has in mind from thinking (the subject and the room round it),
  // held as working memory is (primed), for working_memory_ticks() after.
  const std::vector<std::pair<EntityId, Tick>>& thinking_of() const { return thinking_; }
  // A floor as the building's signs count it, and where it is from hers:
  // "floor 3, two floors up", "the ground floor, the floor below".
  std::string floor_words(int floor) const;
  // Acting without asking (iteration 11). The dangers she sees this tick, how
  // many times she has acted unasked by each rung of the ladder (0 a word, 1
  // her body in the way, 2 moving the thing), and whether a person has told
  // her not to step in for them in a circumstance ("thing 1", "drop 6,0"):
  // then she only warns them with words.
  const std::vector<Danger>& dangers() const { return dangers_; }
  int unasked_acts(int rung) const { return rung >= 0 && rung < 3 ? unasked_[rung] : 0; }
  bool words_only(EntityId person, const std::string& circumstance) const { return words_only_.count({person, circumstance}) > 0; }
  // How long she gives a warning to work before the next rung, in her ticks.
  // My reading, built: 1 (the next observation shows whether they stopped).
  // A real body with people slower to react may want 2 or 3.
  void set_word_wait(Tick ticks) { word_wait_ = (std::max<Tick>)(1, ticks); }
  // Off: she sees dangers and her attention snaps to them, but she never acts
  // unasked (iteration 10's behaviour). For the before-and-after sweeps only.
  void set_acting_unasked(bool on) { acting_unasked_ = on; }
  Tick word_wait() const { return word_wait_; }
  // Hearing (iteration 12). A word her ears are not sure of (below
  // kHeardClearly) is asked back rather than acted on: "Did you say "help"?"
  // A clear yes from them makes it theirs, a no lets it go, and with no answer
  // in kDoubtTicks it is let go. A "stop" counts from kStopHeard. The tally:
  // how often she asked back, how often a yes confirmed one, how many she let
  // go, and how many doubtful stops she obeyed. The doubts open now, by person.
  struct Doubt {
    EntityId person = kNoEntity;
    std::string word;  // the word she thinks she heard, in her own words
    std::string said;  // what the ears gave, tidied
    Tick asked = 0;    // her clock
  };
  const std::vector<Doubt>& doubts() const { return doubts_; }
  int asked_back() const { return hearing_[0]; }
  int confirmed_words() const { return hearing_[1]; }
  int words_let_go() const { return hearing_[2]; }
  int doubtful_stops() const { return hearing_[3]; }
  static constexpr Tick kDoubtTicks = 25;  // 5 seconds for an answer
  // 24 November (the user's q37 run: his "yes it is safe" lost three times
  // and credited to another thing once, his "yes" to "Did you say wait?" late
  // by a tick). Her wait for a person's answer to a question of hers is in
  // her ticks (a body whose ticks are short says how many make its seconds),
  // and it runs from when her voice has finished the question
  // (Observation::speaking): while her voice is busy every wait of hers that
  // is open is held. The defaults are what they were: kDoubtTicks for a word
  // asked back, kAnswerTicks for a question about a thing; a body that never
  // says her voice is busy holds nothing.
  static constexpr Tick kAnswerTicks = 30;
  void set_answer_ticks(int n) { answer_ticks_ = n < 1 ? 1 : n; }
  void set_doubt_ticks(int n) { doubt_ticks_ = n < 1 ? 1 : n; }
  Tick answer_ticks() const { return answer_ticks_; }
  Tick doubt_ticks() const { return doubt_ticks_; }
  int held_for_voice() const { return voice_holds_; }  // ticks a wait of hers was held while her voice was busy
  int questions_open() const {                         // her questions about things whose answer she still waits for
    int n = 0;
    for (const auto& q : questions_) n += clock_ - q.when <= answer_ticks_ ? 1 : 0;
    return n;
  }
  // The sweep of her head (iteration 12): glances at people she saw on the
  // move nearby, where they should be by now, when her eyes are not on them;
  // and with a camera on her head, now and then over her shoulder at anyone
  // she knows is nearby but out of its view. How many glances so far; and
  // off, for the before-and-after sweeps only.
  int head_sweeps() const { return head_sweeps_; }
  void set_head_sweep(bool on) { head_sweep_ = on; }
  // A look back at what she went to (iteration 15, my reading, built and
  // measured): through a camera, getting to a thing with her eyes elsewhere,
  // she looks at it one tick before choosing what to do with it, so the
  // choice is made on what is there now. Off unless set: the danger room's
  // lives, case by case, say whether it pays (the notes).
  void set_look_back(bool on) { look_back_ = on; }
  int looks_back() const { return looks_back_; }
  static constexpr Tick kShoulderTicks = 15;  // how often she glances over her shoulder at each person (3 seconds)
  // A closer eye (iteration 14): someone within kWatchReach of a danger she
  // knows of (a hazard that stays put, a drop the body knows) gets a glance
  // every kWatchTicks (a second): a danger is seen at most kDangerTicks (3
  // seconds) ahead, so a glance every 3 seconds comes too late. kWatchReach
  // is how far someone walking briskly (half a unit a tick) gets in that time.
  static constexpr Tick kWatchTicks = 5;
  static constexpr float kWatchReach = 7.5f;
  // Second looks (iteration 14): someone the camera found somewhere other
  // than where she last saw them, kept in view a tick more to see which way
  // they are going. How many so far.
  int second_looks() const { return second_looks_; }
  // Watching what may be coming (iteration 15): a thing on the move toward
  // someone, or her, a step or two, not yet the three steps that make it
  // count. Her eyes go to it, to see whether it keeps coming; nothing is done
  // about it, and what she is doing goes on. How many ticks so far.
  int watches() const { return watches_; }
  bool watching() const { return watch_; }
  // What she is watching and whom it may be coming at, for the readout.
  std::string watching_what() const {
    if (!watch_) return "";
    return (watch_thing_ == kNoEntity ? std::string("something") : mem_.name_of(watch_thing_)) + ", on the move toward " +
           (watch_person_ == kNoEntity ? std::string("me") : mem_.name_of(watch_person_)) + " a step or two, to see whether it keeps coming";
  }
  // A look round on coming into a room (iteration 15): how many rooms so far.
  int room_looks() const { return room_looks_; }
  // A voice from where nobody can be seen (iteration 15): attributed to the
  // person last known there, or gone and looked for. How many of each.
  int voices_attributed() const { return voices_attributed_; }
  int voices_looked_for() const { return voices_looked_for_; }
  // Quest 20, following "until released" (the user, 16 November: she keeps up
  // until they say stop or stay, or she loses them for 30 s; only someone in
  // trouble, danger or a low battery come first; 22 November: "Word stands",
  // "Ends the follow", "Keep the first"). A "follow me" from someone whose
  // word stands with her and who never pushed her is held, not weighed each
  // tick: she keeps within kFollowGap of them, her eyes on them. Out of her
  // sight: a look where they should be by now and at anyone glimpsed, then to
  // where she last saw (or heard) them, a round of looks there, then on their
  // way or through the nearest doorway of her room; after kFollowCallTicks she
  // calls to them ("..., where are you?"), and their voice, from about where
  // she expects them, is theirs and tells her where they are. Their "stop",
  // "stay" (wait), "thank you" or "go away" lets her go, and so does losing
  // them for kFollowLostTicks; their "come here" keeps it. Someone in serious
  // need or a danger to someone, a thing she should keep away from, and her
  // battery come first (tired, she tells them and lets the follow go). While
  // she follows, a second person's "follow me", "come here" or "wait" gets
  // "I am following ... now", and anything unexpected waits for when she is
  // free. Off (`set_follow_holds(false)`): the mind of q34 exactly.
  static constexpr int kFollowLostTicks = 150;  // 30 s at the headset's five ticks a second
  static constexpr float kFollowGap = 2.0f;     // farther than this from them, she closes up
  static constexpr float kFollowNear = 1.5f;    // and stops this close
  static constexpr int kFollowCallTicks = 25;   // out of her sight this long (5 s), she calls to them
  static constexpr float kFollowMoving = 0.1f;  // a tick: slower than this they are taken to be standing
  void set_follow_holds(bool on) { follow_holds_ = on; }
  bool follow_holds() const { return follow_holds_; }
  EntityId following() const { return follow_.who; }
  int follows() const { return follows_; }                // follows taken up (this run)
  int follows_released() const { return follows_released_; }  // let go by their word
  int follows_lost() const { return follows_lost_; }      // let go by losing them
  int follows_refused() const { return follows_refused_; }  // "follow me" not taken: their word does not stand, or she follows someone else
  // Quest 20, finding who spoke from across a room (22 November, the user: "Go
  // straight to look"; in the q27 run she found the caller 4 times of 12). Her
  // name, "come here", "follow me" or "help" from where she can see nobody is
  // someone calling her: once her head has turned to look (who_spoke_ticks),
  // she goes to where it came from at once (nothing unexpected to ask her
  // authority about, nor to watch the others over), and the words wait for
  // her until she has seen that spot up close or kCallKeepTicks have gone by;
  // whoever she sees within kHearRange of the spot on the way takes them.
  // A call puts off something unexpected she was looking into. Off
  // (`set_calls_answered(false)`): the mind of q34 exactly.
  static constexpr int kCallKeepTicks = 150;  // 30 s at five ticks a second
  void set_calls_answered(bool on) { calls_answered_ = on; }
  bool calls_answered() const { return calls_answered_; }
  int calls_heard() const { return calls_heard_; }    // calls from nobody she could see, gone to see about
  // q45g (the user, 16 December: "Need heard out of sight"). His q45f run: Sam asked for washing hands from behind her
  // as she went through a doorway; she looked, went to "look who it was", and let the words go 21 ticks later
  // ("found nobody there") before she ever got to where they came from. On: an ask from someone she cannot see (a need
  // in their words) is gone to and kept as a call is: at once, until she has seen the spot up close or 150 ticks pass.
  void set_asks_from_unseen_kept(bool on) { asks_unseen_kept_ = on; }
  bool asks_from_unseen_kept_on() const { return asks_unseen_kept_; }
  int asks_heard_unseen() const { return asks_heard_unseen_; }  // asks from nobody she could see, gone to see about
  int asks_found() const { return asks_found_; }                // and whose they were, found there
  int calls_found() const { return calls_found_; }    // the words given to someone she found near the spot
  int calls_nobody() const { return calls_nobody_; }  // let go: nobody there, or the time was up
  // q35b (22 November, the headset): the walk to a call's spot is hers until
  // she is within kCallReach of it (it ended after three seconds, five to
  // fourteen metres short, all four calls of her first run). There, with
  // eyes that see ahead only, a look round (left, behind, right) before the
  // words are let go. She keeps on with it as one told to go and see does
  // (only someone in trouble, a danger, an emergency or her battery come
  // first). A walk that gets her no nearer in kCallStuckTicks, or that
  // something stops, is tried another way (by the doorway of her room
  // nearest the spot, one not tried yet, where she knows of one; else a
  // step to one side), kCallTries in all; then she says she cannot get
  // there, and lets the words go. A call again joins the one she is seeing
  // to: from the newest spot, the words' time from then. A call from
  // someone she sees, while she sees to one, says the earlier calls were
  // theirs.
  static constexpr float kCallReach = 1.5f;
  static constexpr int kCallStuckTicks = 25;  // 5 s
  static constexpr int kCallTries = 3;
  int calls_looked_round() const { return calls_looked_round_; }  // looks round at a call's spot
  int calls_cannot_reach() const { return calls_cannot_; }        // "I cannot get to you from here"
  // Quest 21, someone's need (23 November, the user's item 1: "when someone
  // needs something, she picks the thing that is for that and goes to it or
  // leads them there"; and three answers: "Near: show it. Far: lead",
  // "Reading, own words, learning", "Say so, and look"). A need said to her
  // (need_said: "I need to sit down", "I am thirsty", "is there a sink") is a
  // request she holds, as a follow is. The thing: by what she has read things
  // are for, each "use" note of a kind that fits the need (need_fit) counted
  // by its source as a site's vote for a name is (set aside, nothing; right
  // before, more) and by how often it held and failed for someone (once a
  // thing). Of the kinds within kNeedFit of the best (and kNeedFitLeast at
  // least), the thing she calls so on her floor that is nearest, a lesser fit
  // counting as farther, and one of a kind she knows can hurt only when no
  // other kind has a thing there. In sight or in her room she
  // goes to it and says "Here is ..."; elsewhere: "There is ... in ... Come
  // with me.", and she leads: on to it while they keep within kLeadWait of
  // her, else she waits for them, her eyes on them or back along her way;
  // after kLeadCallTicks of waiting, "..., this way.", and then, no sight of
  // them, back to where she last saw them; not seen or heard for
  // kLeadLostTicks, or not coming that long, she lets it go. At the thing,
  // once they are near: "Here is ..." (with a warning if such things can
  // hurt), and she waits kLeadAnswerTicks for their word. Their thanks: the
  // notes she went by held, and the thing's name with them; their "no": a name
  // only read goes (she cannot tell a wrong page from a wrong name), one that
  // stands counts against the notes; and the next thing is tried. (A person's
  // word about their need goes on the note, never on the site's record.) A
  // kind she knows but no such thing where she knows: she says so and looks,
  // they along, by the vote's ways to somewhere new, kLeadLookTicks at most; a
  // thing of the kind seen is the one. Nothing she knows is for it: "I do not
  // know of anything for that yet." Only on another floor: she says where.
  // Their "stop", "go away", "leave it", "follow me" or "come here" end it
  // ("wait": she holds still a while, then goes on); someone in serious need,
  // a danger, an emergency and her battery come first, as for a follow; while
  // she takes someone, a second person's need gets "I am helping ... now.",
  // and anything unexpected waits. Off (`set_needs_answered(false)`): the
  // mind of q35b exactly.
  static constexpr float kNeedFit = 0.5f;
  static constexpr float kNeedFitLeast = 0.5f;
  static constexpr float kLeadWait = 4.f;
  static constexpr float kLeadOnAgain = 2.5f;  // Quest 28: waiting for them, she goes on again when they are this near
  static constexpr int kLeadCallTicks = 25;   // 5 s at five ticks a second
  static constexpr int kLeadLostTicks = 150;  // 30 s
  static constexpr int kLeadAnswerTicks = 60;  // 12 s
  static constexpr int kLeadLookTicks = 300;  // a minute
  static constexpr float kShowReach = 1.5f;
  void set_needs_answered(bool on) { needs_answered_ = on; }
  bool needs_answered() const { return needs_answered_; }
  EntityId leading() const { return lead_.who; }      // whose need she is seeing to
  EntityId leading_to() const { return lead_.thing; }  // the thing she takes them to (none: looking for one)
  const std::string& leading_need() const { return lead_.need.words; }  // q45c: what for, in her words ("for washing hands")
  bool lead_far() const { return lead_.led; }  // (not `far`: a Windows header makes that word nothing)
  int needs_heard() const { return needs_heard_; }          // needs taken up (this run)
  int needs_shown() const { return needs_shown_; }          // a thing near: gone to and shown
  int needs_led() const { return needs_led_; }              // a thing elsewhere: led to
  int needs_thanked() const { return needs_thanked_; }      // thanked at the thing
  int needs_turned_down() const { return needs_turned_down_; }  // a "no" at the thing
  int needs_unknown() const { return needs_unknown_; }      // nothing she knows is for it
  int needs_looked() const { return needs_looked_; }        // looked for one
  int needs_found_looking() const { return needs_found_looking_; }
  int needs_elsewhere() const { return needs_elsewhere_; }  // only on another floor
  int needs_lost() const { return needs_lost_; }            // lost them, or they did not come
  // Quest 22 (the user's choices of 23 November): her hand that holds, and things with state. On (the default),
  // a thing that is for someone's need and that her hand can carry she brings to them; "it is dark" she answers at
  // the room's light switch; a shut door in her way she opens by its handle; a switch she does not know she tries
  // once, to see what it does, and puts back as it was. What her hand finds of a thing (held, slipped, too heavy,
  // too big, does not come) goes on its record and speaks for its kind. Off: the q36 mind.
  void set_hands(bool on) { hands_ = on; }
  bool hands() const { return hands_; }
  EntityId holding() const { return holding_; }
  int needs_brought() const { return needs_brought_; }      // needs she set out to answer by bringing the thing
  int brought() const { return brought_; }                  // things set down by them, with "Here is ..."
  int bring_gave_up() const { return bring_gave_up_; }      // her hand could not carry it: she showed or led instead
  int grasps_tried() const { return grasps_tried_; }
  int grasps_failed() const { return grasps_failed_; }      // slipped, too heavy, too big, or it did not come
  int doors_opened() const { return doors_opened_; }        // shut doors in her way she worked open
  int doors_learned() const { return doors_learned_; }      // ... and saw open (what a door's handle does, found)
  int switches_tried() const { return switches_tried_; }    // switches she tried, to see what they do
  int switches_learned() const { return switches_learned_; }  // ... and saw the light change
  int lights_put_on() const { return lights_put_on_; }      // "it is dark": the light put on for them
  int set_down() const { return set_down_; }                // a thing set down with no one to bring it to
  int doors_ahead() const { return doors_ahead_; }          // q37: shut doors seen ahead on her way that she went to open
  // What fits a need of hers (public for the probes and tests): the weighed
  // fit of a kind's "use" notes, and whether she knows such things can hurt.
  float kind_fit(const std::string& kind, const std::string& about, std::string* best_use = nullptr) const;
  bool kind_can_hurt(const std::string& kind) const;
  // The camera's blind spot (iteration 14): a glance at someone on the move
  // that finds nobody where they should be swings kLostSwing degrees to one
  // side, then the other, to find them where they turned.
  static constexpr float kLostSwing = 40.f;
  // Looking about while she waits (iteration 14): with a camera, nothing to
  // do and nothing in view to look at, a look toward the side of her she has
  // seen least lately, held a moment. Part of the sweep of her head (off with
  // it). How many such looks so far.
  int looked_about() const { return looked_about_; }
  // Whether her last choice was made afresh because where she is changed
  // (what she needs to see to, a feared thing about, being asked to wait,
  // pain, tiredness), or held as a goal under way is held (iteration 14
  // makes it public, for the camera's tests).
  bool situation_changed() const;
  // Second thoughts settled (iteration 12): a thing she has gone up to and
  // turned away from twice without touching it (backed off, or wandered off),
  // with nothing new about it, is left be for a while (kLeaveBeTicks). While
  // that holds she neither goes to it nor touches it.
  bool leaving_be(EntityId id) const {
    auto it = leave_be_until_.find(id);
    return (it != leave_be_until_.end() && clock_ < it->second) || keeping_away(id) || put_off(id) || out_of_reach(id);
  }
  // A hand that meets nothing (Tifa on the Quest 12, after the q18 run).
  // A touch is offered when her eyes put a thing within her reach; a body
  // judges for itself, and one whose hand does not get to the thing says
  // nothing of it: no contact, no bump. With no contact nothing is judged
  // and nothing counts as a touch, so the same touch was the best thing to
  // do again next tick. (In the headset the middle of a 1.6 m cube was
  // further off than her reach from the nearest spot she could stand on:
  // she chose to touch one big box 502 ticks running, and a box she had
  // read could hurt, and wanted to try for herself, could never be
  // tried.) kMissTouches reaches for the same thing that meet
  // nothing, with no touch of it landing between and no more than
  // kStuckTicks from one to the next: her hand does not reach it from
  // here, and she leaves it be a while, as when the body does not get her
  // there. Twice, and she lets it be: out of her reach for this run, left
  // be, nothing to look at, holding no room. A touch of it that lands
  // (however it comes about) puts it within her reach again.
  int missed() const { return missed_; }  // times her hand did not reach a thing
  bool out_of_reach(EntityId id) const { return out_of_reach_.count(id) > 0; }
  static constexpr int kMissTouches = 3;
  // Her body sense, and a touch that gets there (Tifa on the Quest 13, the
  // user's direction of 12 November: "she needs to lean in to touch things
  // if she fails at touching things. that is pretty dumb to try to touch
  // something in front of you and failing. make her get close enough to
  // reach out to touch things if she is checking something out, and to do
  // that ... she needs the sense to know where her limbs are, what she
  // holds, how hard her motors work, balance, faults and all that").
  //  * Her eyes may say how far a thing's nearest surface is
  //    (Sighting::nearest): she is within reach of a thing when its surface
  //    is within her arm, not its middle, and she walks up to arm's length
  //    of that surface.
  //  * Her body may say what it feels (BodyState::limbs): where her hand
  //    got, how far she leans and can lean, how steady she stands, how hard
  //    her motors work, whether her hand is full, what does not answer.
  //    With it a surface a little beyond her arm is touched leaning in, once
  //    she cannot simply step closer (the body has stopped short, or that is
  //    as close as it gets her); and a reach that meets nothing tells her
  //    the surface is further than her hand got, so the next reach leans by
  //    what is missing, and past a full lean she steps closer. Only a full
  //    lean from as close as she gets that still meets nothing is "my hand
  //    does not reach it" (Quest 12's rule, which stands as it was for a
  //    body that feels nothing). Where her hand met a thing is kept as well:
  //    from that spot the surface is as far as her hand got, and the next
  //    touch from there leans as the one that landed did.
  //  * Not steady on her feet, her hand full, or her arm not answering, she
  //    does not reach out.
  // A body and eyes that say neither: everything as before, byte for byte.
  void set_body_sense(bool on) { body_sense_ = on; }  // off: she does not use what the body feels (the sweeps' "before")
  bool feels_body() const { return body_sense_ && limbs_.known; }
  const Limbs& limbs() const { return limbs_; }
  int leans() const { return leans_; }           // touches she chose leaning in
  int fell_short() const { return fell_short_; }  // reaches that met nothing and told her how far her hand got
  // How far a thing's nearest surface is from (x, y), as she takes it: her
  // eyes' word for it this tick, else its middle less how deep that lay
  // behind the surface when her eyes last measured both, else its middle;
  // and never nearer than a reach from near there got (one that met
  // nothing, and a little; or the one that met it).
  float gap_of(const Visible& v, float x, float y) const;
  float gap_from(EntityId id, float x, float y) const;  // the same for a thing out of view, by where she last saw it
  static constexpr int kMissTouchesFelt = 6;   // with the body sense: reaches for one thing that met nothing before she gives it up whatever she has left to try
  static constexpr float kSteady = 0.5f;       // below this balance she does not reach out
  static constexpr float kArmsLength = 0.65f;  // she walks up until a thing's surface is this share of her reach away
  static constexpr float kLeanMargin = 0.05f;  // she leans this much further than the surface seems to need
  static constexpr float kBeyond = 0.1f;       // a reach that met nothing: the surface is at least this much further than her hand got
  static constexpr Tick kLeanStillTicks = 3;   // walking up to a thing and not moving this long: the body has stopped short, and a lean is the way
  static constexpr float kMetSpot = 0.2f;      // within this of where her hand met a thing, she reaches for it again the way that got it there
  static constexpr Tick kStrainTicks = 10;     // her motors working hard (kStrain or more) this long: said once
  static constexpr float kStrain = 0.8f;
  // Touch as a sense, with a push (Tifa on the Quest 14, the user's
  // direction of 12 November: "what about touch"; agreed 19:24, "continue
  // with the plan"). Built from the sensor a robot will really have: a
  // force sensor at the wrist and the hand's travel from its joints, read
  // into her terms outside the mind (BodyState::felt).
  //  * A push is a new act, part of checking a thing out: once a touch of a
  //    thing has landed and did not hurt, she may put her hand on it and
  //    press, gently (kGentle of all her arm can give), to feel how hard it
  //    is to move and see what it does. The body stops as soon as the thing
  //    gives. One that did not give is pushed once more, firmly (kFirm), if
  //    she need not lean far for it (kFirmLean); then she knows: "it does
  //    not give to all I will put into it".
  //  * What the thing did, by her hand: it stayed, it gave and stayed where
  //    it went, it went on from her hand, it tipped and came back. Kept on
  //    its record with how hard it was to move, and on the memory of the
  //    push (an Experience's `did` and `heft`): the first piece of what her
  //    acts do to things.
  //  * Before a push she expects of the thing what things like it did
  //    (expect_push); afterwards she compares, and a wrong guess is a
  //    surprise, said.
  //  * A thing in motion after her push is her own doing: it does not count
  //    as a thing that moves by itself, and is no surprise.
  //  * She does not push a person (the reflex layer forbids it), her dock,
  //    stairs, a thing that hurt her or that she fears or was warned of, a
  //    thing left be, a thing someone is at or that would go their way, a
  //    thing by a drop, nor anything while she is not steady, her hand is
  //    full or her arm does not answer.
  // A body whose hand says nothing: everything as before, byte for byte.
  void set_touch_sense(bool on) { touch_sense_ = on; }  // off: she does not use what her hand feels (the sweeps' "before")
  bool feels_touch() const { return touch_sense_ && feels_body() && felt_.known; }
  const Felt& felt() const { return felt_; }

  // ---- Names, kinds and the study in her sleep (Tifa on the Quest 16).
  // The user's design of 12 November and choices of 13 November: when she
  // looks at a thing closely for the first time her eyes keep a picture of
  // it; asleep on the dock, with the web there and her memory tidied, she
  // sends her pictures to a reader, the newest first, as many as the night
  // has time for (the rest wait for another night); the reader answers with
  // pages, each a site's word for what the thing is and what is true of
  // things of that kind.
  //  * The name: the sites vote, each once, a site caught out not at all, a
  //    site that has been right before a little more. A name that at least
  //    kNameSites separate sites give and that has kNameShare of the vote is
  //    used at once; it is only read until something she read of the kind
  //    comes true when she tries it on the thing (a warning, or what a push
  //    does: that a thing is safe to touch says little, most things are), or
  //    a person whose word stands says the same.
  //  * What is read of a kind is a possible truth, as every reading is: a
  //    warning speaks quietly before she has touched the thing, nothing read
  //    reassures her about harm, what a push does stands in for a guess when
  //    she has lived nothing like it, and what it is for is only said.
  //  * Tried and wrong: with a name only read, the name goes (she cannot
  //    tell a wrong page from a wrong name, and the name is the weaker), the
  //    picture is studied once more, and no site is blamed (a second study
  //    that gives the same name again makes it stand). With a name tried or
  //    confirmed it counts against the site and the page's word; what a page
  //    says of a kind is the rule, so one exception does not undo it.
  //  * A person may name a thing ("that is a chair"): the thing her eyes are
  //    on, else the nearest in view. Their word stands over what she read
  //    when she trusts it (kNamersWord); otherwise she keeps what she read
  //    and says so.
  // A world with no reader for her pictures: everything as before, byte for byte.
  void set_study(bool on) { study_ = on; }  // off: she wishes for no picture and studies nothing
  bool can_study() const { return study_ && reader_here_; }
  static constexpr int kStudyAfter = 10;      // sleep ticks before the first picture goes out: her memory is tidied first
  static constexpr int kSleepPasses = 20;     // 21 November: her passes over her memories in one sleep, one each 10 ticks (a sleep at
                                              // the old charge of 0.5 a tick held 17 to 20; one at 0.035 lasts about 2,400 ticks)
  static constexpr int kStudyWait = 40;       // sleep ticks she waits for the reader before she lets a picture be for the night
  static constexpr float kNameShare = 0.6f;   // the share of the sites' vote a name needs (set_name_share: the user's first figure was 0.8)
  void set_name_share(float share) { name_share_ = share; }
  // How many ticks she gives herself to look and see who spoke, before a
  // voice from someone she cannot make out is taken for whoever she last saw
  // there, or gone after as a voice (iteration 10: three, which is what the
  // text world's ticks need). A body whose ticks are short says how many a
  // turn of her head and a look take there (the user's run of 13 November on
  // the headset, five ticks a second: ten of their seventeen phrases, heard
  // at 90% and more, were taken for someone else or let go, "its like she
  // cant hear me unless I am yelling when im like 10 feet away"). With more
  // than the three she also keeps looking once the spot is in her view with
  // nobody made out yet: her eyes need the time.
  static constexpr int kWhoSpokeTicks = 3;
  void set_who_spoke_ticks(int n) { who_spoke_ticks_ = n < kWhoSpokeTicks ? kWhoSpokeTicks : n; }
  int who_spoke_ticks() const { return who_spoke_ticks_; }
  float name_share() const { return name_share_; }
  static constexpr int kNameSites = 2;        // and the separate sites that must give it
  static constexpr int kStudyTries = 2;       // times a picture is sent to the reader at most
  static constexpr float kNamersWord = 0.6f;  // how far she must trust a person's word for their name to stand over one she read
  static constexpr float kNameReach = 3.f;    // a thing named to her: the one her eyes are on, else the nearest in view this close
  static constexpr float kReadGuess = 0.3f;   // how sure she is of what a push will do when all she has is what she read
  int pictures() const { return pictures_; }                // pictures her eyes kept at her wish (this run)
  int studies() const { return studies_; }                  // pictures sent to the reader
  int studies_answered() const { return studies_answered_; }
  int names_read() const { return names_read_; }            // names taken from a study
  int names_told() const { return names_told_; }            // names taken from a person
  int names_let_go() const { return names_let_go_; }        // read names dropped when what she read of the kind failed on the thing
  int read_guesses() const { return read_guesses_; }        // pushes she expected something of from reading alone
  int read_guesses_right() const { return read_guesses_right_; }
  int waiting_for_study() const;                            // pictures not yet studied
  // ---- Understanding things: her advisor (Tifa on the Quest 19; the
  // user's design of 19 November, MIDWAY-QUEST-19.md has it word for word).
  // "the model is just a voice suggestion piece to tifa's thought
  // processes": a language model the body can carry a question to. It tells
  // her what things are and what her acts do to them; it never decides, and
  // nothing it says is more than a possible truth until her hand, a study
  // of her picture or a person she trusts settles it.
  //  * Her own memory first: a thing she knows is not asked about, and
  //    come to on her rounds and found as she left it she says so.
  //  * A thing she does not understand, at her first close look at it: she
  //    asks, once for the thing (twice at most), in her own words: what she
  //    is doing, what her body can do, what she knows of the thing. The
  //    question rides on what she does (Intent::ask).
  //  * She takes her time: at a thing she found interesting she waits for
  //    the answer before her hand goes to it (set_wait_first; her patience
  //    is linger_ticks, longer the more she feels like more, shorter when
  //    tired). Someone to help, a request, a danger, her battery and
  //    anything said to her come first, as before anything else.
  //  * The answer is a card (ReadItem::asked): the name her advisor takes
  //    the thing for ("I think it is a kettle": kNamedAdvised, less than a
  //    name read) and what it says of such things, filed by the kind as a
  //    page's word is: possible truths. A name she has stands over it.
  //  * One card serves the kind: a thing that looks like one she has a card
  //    for is taken for the same ("I take it for a kettle": kNamedLike),
  //    and a thing she calls by a name that has a card is not asked about.
  //  * The study in her sleep that gives the same name makes it stand; one
  //    that gives another takes its place. Her advisor's record is kept by
  //    the kind of claim (Memory::advisor): a kind of claim that failed
  //    kAdvisorTries times and more often than it held, she goes by no more.
  //  * Mundane: a thing she had a close look at and could not ask about
  //    (her advisor out of reach, or busy, or silent) is known only by its
  //    look. With her advisor in reach again and nothing interesting left
  //    in the room she is in, she goes back to one and asks.
  //  * What she knows of a thing she can say to whoever asks: what it is,
  //    what it is for, what it does, whether it is dangerous, what it looks
  //    like, each with where she has it from.
  // A world with no advisor: everything as before, byte for byte.
  void set_understanding(bool on) { understanding_ = on; }  // off: she asks nothing and takes no card (the sweeps' "before")
  bool can_ask() const { return understanding_ && advisor_here_; }
  // Her patience at a thing while a question about it is out, in her ticks
  // (the text world's default; a body whose ticks are short says how many
  // make about a minute), and how long she gives a question before she
  // takes it for unanswered.
  static constexpr int kLingerTicks = 60;
  static constexpr int kAskWaitTicks = 150;
  void set_linger_ticks(int n) { linger_ticks_ = n < 0 ? 0 : n; }
  void set_ask_wait_ticks(int n) { ask_wait_ticks_ = n < 1 ? 1 : n; }
  int linger_ticks() const { return linger_ticks_; }
  // Wait for the answer before her hand goes to the thing (the default), or
  // let her hand go to it while the question is out and wait after.
  void set_wait_first(bool on) { wait_first_ = on; }
  static constexpr int kAskTries = 2;         // times she asks about one thing at most
  static constexpr float kCardSure = 0.5f;    // how sure her advisor must say it is for her to take its name for a thing
  static constexpr int kAdvisorTries = 3;     // a kind of claim failed this often, and more often than it held: set aside
  static constexpr int kRemarkEvery = 10;     // ticks between two things she says aloud of her own accord about what she is learning
  int asks() const { return asks_; }                        // questions sent to her advisor (this run)
  int cards() const { return cards_; }                      // answers taken
  int asks_unanswered() const { return asks_unanswered_; }  // questions given up on
  int asks_put_off() const { return asks_put_off_; }        // questions about a guess of hers that gave way to one about a thing she had nothing on
  int names_advised() const { return names_advised_; }      // names taken from her advisor
  int names_by_look() const { return names_by_look_; }      // names taken from a thing it looks like
  int looks_agreed() const { return looks_agreed_; }        // of them, the ones her advisor then gave too
  int looks_overruled() const { return looks_overruled_; }  // and the ones it named otherwise
  int names_agreed() const { return names_agreed_; }        // of her advisor's names, the ones a study or a person gave too
  int names_overruled() const { return names_overruled_; }  // and the ones a study or a person named otherwise
  int cards_unfit() const { return cards_unfit_; }          // cards that said what she told of the thing does not fit its name
  int waited_ticks() const { return waited_ticks_; }        // ticks she stood at a thing waiting for an answer
  int waits() const { return waits_; }                      // things she waited at
  int waits_answered() const { return waits_answered_; }    // of them, the ones whose answer came while she waited
  int went_to_ask() const { return went_to_ask_; }          // mundane things she went back to, to ask
  int mundane() const;                                      // things known only by their look, waiting to be asked about
  bool understood_thing(EntityId id) const { return understood(mem_.tag(id)); }
  // What she says when a question about a thing ends (the user, 19
  // November: "she says what the object ends up being called in her memory
  // and if she understands it or she still has to research it"). A question
  // ends when its card is taken or when it is given up. She says the name
  // the thing now has in her memory, and one of two things. "I understand
  // it": she has her advisor's card for it, and two sources agree on its
  // name (two_agree: her advisor and the study of her picture, a person, or
  // what her own hand found of it). "I still have to research it": anything
  // less. With no name: "I don't know what this is yet. I still have to
  // research it." Aloud when someone is near and she is awake; else her
  // journal has it ("to myself").
  bool sure_of_thing(EntityId id) const { return two_agree(mem_.tag(id)); }
  bool settled_thing(EntityId id) const { return settled(mem_.tag(id)); }
  int ended_understood() const { return ended_understood_; }    // questions that ended with "I understand it"
  int ended_to_research() const { return ended_to_research_; }  // with a name and "I still have to research it"
  int ended_unnamed() const { return ended_unnamed_; }          // with no name for the thing
  // ---- An advisor that sees, and her eyes' matcher (the plan of 19
  // November, which the user took: "yes let us switch to the vision model on
  // the pi", and for the second opinion "lets go with that, with your ideas
  // of the CLIP style").
  //  * Her advisor sees (Observation::advisor_sees): her question carries
  //    the picture her eyes kept of the thing, so she wishes for one of what
  //    she is about to ask about, and the question waits for it, kPictureWait
  //    ticks at most (a person in the frame: no picture, and she asks
  //    without). Her guess by look is not told to her advisor: its answer is
  //    to be a second look, not an echo.
  //  * Her eyes' matcher (Observation::matcher): a look at a picture of hers
  //    (kEyesSite) names the thing by its look when it is sure enough
  //    (look_sure): "I take it for a chair", the weakest of her names, as
  //    one taken from a thing it looks like. She still asks about it, and
  //    takes her time unless she has a card for that name already.
  //  * When her advisor and her eyes give the same name, the name stands
  //    (as one confirmed), it counts for her advisor, and she says "I
  //    understand it". When they differ she goes by her advisor's word and
  //    still has to research it.
  // Her eyes' share of the vote for a name, at least, for her to take it. Set on her own 43 pictures on 19 November with
  // CLIP ViT-B/16: at 0.7 it was sure of 18 and right in all 18; at 0.5 sure of 24 and wrong in one, a chair seen from
  // behind that her advisor took for a stool as well (the one name the two agreed on wrongly).
  static constexpr float kLookSure = 0.7f;
  static constexpr int kPictureWait = 3;    // ticks a question waits for the picture her eyes are to keep
  void set_look_sure(float s) { look_sure_ = s < 0.f ? 0.f : s; }
  float look_sure() const { return look_sure_; }
  int looks() const { return looks_; }                    // looks her eyes gave of her pictures (this run)
  int looks_named() const { return looks_named_; }        // of them, sure enough to go by
  int names_by_eyes() const { return names_by_eyes_; }    // names taken from her eyes
  int eyes_agreed() const { return eyes_agreed_; }        // a name of her advisor's (or one she read or was told) that her eyes gave too: it stands
  int eyes_differed() const { return eyes_differed_; }    // and the ones her eyes named otherwise
  int picture_waits() const { return picture_waits_; }    // questions that waited for their picture
  bool asking_now() const { return ask_now_.thing != kNoEntity || !asks_out_.empty(); }
  EntityId waiting_at() const { return linger_thing_; }
  // ---- Her advisor's slow lane (Tifa on the Quest 23, 24 November 2026).
  // The user, after his q37 run: "we need to have a second thread that runs
  // advisor commands back and forth on a dedicated connection, and then the
  // main thread runs the model with actions that can happen as soon as they
  // occur or initiated. so the advisor dont lock up the model on every new
  // thing", and "she needs another thread to process slower advisor
  // interaction so she can still experience the world as she slowly gains
  // deeper information about mundane geometries". (The thread and the
  // connection were there since q30; what held her was this mind: one
  // question at a time, and standing at a thing for the answer.) His choices
  // that day: "Slow lane, never wait" and, for an answer that comes late,
  // "Name the thing".
  // With a body whose advisor holds a lane of questions
  // (Observation::advisor_lane):
  //  * She never waits. No standing at a thing for its answer, for her turn
  //    to ask or for its picture, and no way back to a mundane thing only to
  //    ask about it: her hand goes to a thing as it would with no advisor.
  //  * Her questions queue. A thing she comes to is asked about at once
  //    while the lane has room, behind the questions already out, and
  //    nothing out gives way to a newer question. The oldest is the one her
  //    advisor is at: only it can run out of time (ask_wait_ticks from when
  //    its turn came).
  //  * Mundane things are asked about from memory. With the lane empty and
  //    nothing before her eyes to ask about, the mundane thing she saw last
  //    is asked about from what she remembers of it, wherever she is by then
  //    (as in her sleep since Quest 19): one at a time, so the thing she
  //    comes to next never waits behind more than one of them.
  //  * An answer names the thing: "I think the third white flat thing is a
  //    table. I still have to research it.", by the name she had for it
  //    until then, aloud to whoever is near, wherever she is.
  // set_slow_lane(false): the body's word is not taken, and she is the q37
  // mind. A body that says nothing of a lane: the q37 mind, byte for byte.
  void set_slow_lane(bool on) { slow_lane_ = on; }
  bool lane_on() const { return lane_ > 0; }
  // Quest 24 (the user, 24 November: "are we missing anything with tifa like maybe a third thread? ... one for
  // reflection"; to the lane in the plan: "yes soon as yu think is good"): the reflection lane, thinking beside what
  // she does while she is awake. Its rules: a few small steps a tick (kReflectSteps), never holding her; what it finds
  // is taken in at the start of the next tick, in the order found; behind this switch (off: the mind as it was), with
  // no draw from any random stream; what she knows is not consolidated here (that stays in her sleep); and nothing it
  // finds outranks care, a hard rule, a stop or her battery. Its first job, the progress check (his answers of 24
  // November): looking around with nothing new, look after look, she takes up what she put off ("Take up what she put
  // off": her list for when she is free, the nearest first, then the things she noted and never looked at; with
  // nothing left she rests); a thing set out for again and again and never reached she leaves for later ("Leave it
  // for later": on her list with the reason, let be a while); said in one short line when someone is near ("Yes, one
  // short line"). While someone is in serious need or something is wrong a look around is not only a look around,
  // and the lane keeps out (reflect_free). What it finds for her to set out for has a pull of its own (kTakePull);
  // the choice between that and a look around stays hers, and a look chosen over it passes it over for a while.
  void set_reflection(bool on) { reflect_.on = on; }
  bool reflection() const { return reflect_.on; }
  int reflect_steps() const { return reflect_.steps; }       // small steps of thinking, in all
  int reflect_idle() const { return reflect_.idle_fired; }   // times she noticed she was only looking around
  int reflect_took_up() const { return reflect_.took_later; }  // things of her list for when she is free, set out for then
  int reflect_looks() const { return reflect_.took_noted; }  // things she had noted, given a look then
  int reflect_floors() const { return reflect_.floors; }     // times what she put off was on another floor, and she wished to go there
  int reflect_rests() const { return reflect_.rests; }       // times nothing was left and she rested
  int reflect_left() const { return reflect_.left; }         // things left for later after setting out for them again and again
  int reflect_said() const { return reflect_.said; }         // of all that, said aloud to someone near
  int reflect_search_looks() const { return reflect_.search_looks; }  // looks around while someone needed her: not hers to count as idle, the lane kept out
  static constexpr int kReflectSteps = 16;    // records or list entries the lane looks at in a tick, at most
  static constexpr int kIdleLooks = 4;        // looks around one after another with nothing new: only looking around
  static constexpr Tick kTakeTicks = 60;      // what she takes up has this long with no goal at all to become her goal
  static constexpr Tick kPassTicks = 600;     // a thing passed over, or a noted thing that had its turn, is not picked again for this long
  static constexpr float kTakePull = 0.1f;    // the pull of a thing she put off, once she has found she is free for it
  static constexpr Tick kRestTicks = 100;     // nothing left that she put off: no look around for its own sake for this long (doubling to kRestMost while nothing changes)
  static constexpr Tick kRestMost = 800;
  static constexpr int kChainTimes = 6;       // set out for one thing this often, each within kChainGap of the last, and never there
  static constexpr Tick kChainGap = 60;
  static constexpr Tick kReflectSayEvery = 300;  // a line aloud about it at most this often (a minute on the headset)
  // ---- Quest 25 (25 November; the user's idea of 17 November, "the weighted, biased but random choice", built as
  // the softmax proposed that day): when a decision is made, her dice are thrown over every option worth doing,
  // each with a share e^(score/T) of the total, so she mostly takes what weighs most, sometimes the next, and the
  // weakest least of all. Off (the default): the q40 mind, where what weighs most is always taken (a coin on a
  // toss-up). The guardrails of the proposal:
  //   * thrown when a decision is made, never every tick: only when what weighs most is not the goal she is on
  //     and that goal is not kept (her commitment, as before). A goal her dice chose is a goal like any other and
  //     is kept as one: measured, she gets to it or leaves it as she would any goal, and does not turn back to
  //     what it was thrown against (a lift for such a goal was built and measured, changed nothing, and was taken
  //     out again);
  //   * the stakes: the higher, the colder. Someone in serious need, an emergency, something to back away from,
  //     an act of help or her word given (an offer, going to someone who may need her, going back as she said she
  //     would), a person's word to her, her battery, something unexpected she is looking into: no dice, she
  //     takes what weighs most (her strict orders stand). Fear or worry felt now cool the throw by as much as
  //     she feels them;
  //   * a habit still settles a toss-up between two options before anything is thrown: her dice take the coin's
  //     place, not a habit's;
  //   * the temperature is hers: her J/P letter (a P runs warmer, a J cooler) and her mood (curious, wondering or
  //     wanting to explore warmer; calm cooler);
  //   * only options the vote found worth doing go into the dice (0.02 and up, never waiting): nothing she would
  //     not do anyway, and nothing a hard rule keeps off the list;
  //   * dice of their own (her seed, her clock, the count of her throws): no draw from rng_, so with the switch
  //     off every older stream runs as it did, and with it on the same seed is the same life.
  void set_soft_choice(bool on) { soft_choice_ = on; }
  bool soft_choice() const { return soft_choice_; }
  // How warm she runs, as a share of kSoftBase (1 by default; 0 takes what weighs most every time; a setting, for
  // whoever watches her to turn up or down).
  void set_soft_scale(float k) { soft_scale_ = (std::max)(0.f, k); }
  float soft_scale() const { return soft_scale_; }
  int soft_rolls() const { return soft_rolls_; }      // decisions her dice were thrown for
  int soft_others() const { return soft_others_; }    // of those, the dice fell on another option than the one that weighed most
  int soft_cold() const { return soft_cold_; }        // decisions with more than one option worth doing where the stakes said no dice
  float soft_last_warmth() const { return soft_last_warmth_; }  // the temperature of her last throw
  // How warm her choice would run now with nothing on her list that says no dice (0: someone needs her, or
  // something is wrong, or her battery is low): her letter, her mood and what she feels is at stake.
  float choice_warmth() const;
  // One throw walked over the shares e^(score/T) of the options (scores in any order; T above 0; u from 0 to 1):
  // which option the throw falls on. `shares`, if given, takes each option's share of the total.
  static size_t soft_pick(const std::vector<float>& scores, float warmth, float u, std::vector<double>* shares = nullptr);
  static constexpr float kSoftBase = 0.06f;    // the temperature of a mind in the middle of J/P, in a middling mood, with nothing at stake: the scale of her scores (a gap of 0.09 between two options, the usual one, gives the weaker one throw in five)
  static constexpr float kSoftLetter = 0.8f;   // her J/P letter moves it from 0.6 of that (a full J) to 1.4 (a full P)
  static constexpr float kSoftMood = 0.5f;     // her mood from 0.75 (calm) to 1.25 (as curious as she gets)
  int lane() const { return lane_; }
  int asks_out() const { return static_cast<int>(asks_out_.size()) + (ask_now_.thing != kNoEntity ? 1 : 0); }  // her questions out now
  int asks_queued() const { return asks_queued_; }            // questions sent while another was still out (this run)
  int asks_from_memory() const { return asks_from_memory_; }  // questions about a mundane thing asked awake, from what she remembers of it
  int lane_most() const { return lane_most_; }                // the most questions out at once
  int lane_was_full() const { return lane_was_full_; }        // things not asked about at her close look because the lane was full: mundane for now
  // ---- Her sources on a name, made stricter (21 November, the user's two
  // choices after her runs with q31 and q31b):
  //  * "Only telling results": her hand is a second source on a name only
  //    when what it found tells kinds apart (it rolled on, it tipped and
  //    came back, it hurt), never "it stayed" or "it gave", and never for
  //    her advisor's name of a thing once its word on that thing failed
  //    under her hand (EntityRecord::hand_told, advisor_wrong).
  //  * "Keep it, but doubtful": a name that stands with her advisor or her
  //    eyes among its sources is not replaced by one study that disagrees.
  //    She keeps it, no longer says she understands it, and the next source
  //    settles it: the same name again and it stands again; the study's
  //    name again and that takes its place (EntityRecord::doubted).
  // Off (`set_sources_strict(false)`): the mind of 19 November.
  void set_sources_strict(bool on) { strict_ = on; }
  bool sources_strict() const { return strict_; }
  int names_doubted() const { return names_doubted_; }      // names that stood and got a source against them
  int doubts_held() const { return doubts_held_; }          // and the next source gave the same name: they stand again
  int doubts_overruled() const { return doubts_overruled_; }  // or it went against the name: another took its place, or it went
  // ---- Wikipedia by name in her sleep (21 November, the user's plan of 19
  // November): asleep, once her memory is tidied (kStudyAfter), for a name
  // she calls a thing by and has not looked up, she asks her body for
  // Wikipedia's article on things of that name (Intent::wiki), up to
  // kWikiPerSleep names a sleep, one a tick, without waiting between them
  // (the user, 21 November: "Up to 5 a sleep"; on the headset a sleep is
  // over in about 33 s and the Pi reads an article in about 40, so before it
  // she got one name a sleep). They are read one after another; what comes
  // after she woke is taken by day. While names are out and nothing has
  // come for wiki_wait_ticks, the oldest is let be for the night; twice
  // unanswered and the rest wait for another night. What
  // the article says comes back read into her own form, a page from a site
  // of its own (kWikiSite): what such things are for, where they are found,
  // what a push does, what they are a kind of, and a warning if they can
  // hurt. It is filed and tried as a page is (Quest 16), with two
  // differences: an article that does not warn assures her of nothing (only
  // its warnings are taken), and, as it was looked up by the name, what of
  // it fails under her hand tells against the name, never against
  // Wikipedia: a name that does not stand goes (she asks or studies again),
  // one that stands becomes doubtful. Each name is looked up once
  // (Memory::wiki_read). Off (`set_wiki(false)`), or with a body that has no
  // Wikipedia (Observation::wiki), she looks nothing up.
  static constexpr int kWikiWait = 60;  // sleep ticks with names out and no article before she lets the oldest be for the night
  static constexpr int kWikiPerSleep = 5;  // names she hands over in one sleep
  // What a push does, as the model reads it from an article, is not taken by
  // default: on 21 November the model on the Pi read the articles on her 67
  // names and gave what the building's things do to a push for 27 of them
  // (an article seldom says; the model guesses), and a wrong word would make
  // her doubt a name that is right. `set_wiki_push(true)`: taken, and tried
  // against her hand as a page's is.
  void set_wiki_push(bool on) { wiki_push_ = on; }
  void set_wiki(bool on) { wiki_ = on; }
  bool wiki_on() const { return wiki_; }
  void set_wiki_wait_ticks(int n) { wiki_wait_ = n < 1 ? 1 : n; }
  // Articles first asleep (21 November, late evening, the user: "Articles first asleep"). On the headset her advisor and the reader of
  // her articles are the same model on the Pi, which answers one request at a time; in her first hour with q33 her
  // questions in her sleep and her articles went in turn, so 3 of the 5 articles of a sleep were read while she slept and
  // the rest after she woke. Now, asleep, she asks her advisor nothing while names she handed over are out, Wikipedia is
  // in reach and none has gone unanswered this night; once their articles have come (or one went unanswered for
  // wiki_wait_ticks, or Wikipedia is out of reach) her questions go as before. By day nothing changes. Off
  // (`set_wiki_first(false)`): the mind of q33 exactly.
  void set_wiki_first(bool on) { wiki_first_ = on; }
  bool wiki_first() const { return wiki_first_; }
  bool reading_first() const { return wiki_first_ && wiki_ && wiki_here_ && !wiki_now_.empty() && wiki_unanswered_ == 0; }
  int wiki_asked() const { return wiki_asked_; }        // names looked up (this run)
  int wiki_found() const { return wiki_found_; }        // with an article she could go by
  int wiki_none() const { return wiki_none_; }          // and with none
  int wiki_warnings() const { return wiki_warnings_; }  // articles that warned such things can hurt
  int wiki_doubts() const { return wiki_doubts_; }      // names an article went against under her hand
  bool looking_up_now() const { return !wiki_now_.empty(); }  // names handed over this sleep and not yet answered
  // ---- Kinds of things (Tifa on the Quest 17, the user's design of 16
  // November; MIDWAY-QUEST-17.md has it word for word). What she knows is
  // held by the kind (Memory::kinds); an instance keeps its place and what
  // is odd about it. Off (`set_kinds(false)`): the Quest 16 mind exactly.
  void set_kinds(bool on) {
    kinds_ = on;
    mem_.save_kinds = on;
  }
  bool kinds_on() const { return kinds_; }
  // Known by its kind: a thing she has not handled, of a kind she has. Its
  // kind (the specific one, else a basic kind she has a name for) never
  // hurt her and has kKindHeld instances she touched (the user, 16
  // November: "three instances seems legit"), and, with a hand that feels,
  // instances she pushed that all did the same; and nothing about this one
  // says otherwise: no warmth near it (that always counts), no likeness to
  // a thing that hurt her, no fear from its looks, no word on it unchecked.
  // Such a thing is not new to her: not looked up, not gone to, not touched
  // to find out, not a lead when she explores.
  bool known_by_kind(const EntityRecord& e) const;
  bool known_by_kind_of(EntityId id) const { return known_by_kind(mem_.tag(id)); }
  // How often she has handled it, for "the same again teaches less": her
  // touches of it, or, known by its kind, of its kind.
  int handled(const EntityRecord& e) const;
  // It moves by itself, so finding it somewhere else is no news: a person
  // seen to have moved; a thing seen to have moved three times; a thing of
  // a kind (specific) of which two and at least half move.
  bool moves_by_itself(const EntityRecord& e) const;
  bool moves_by_itself_of(EntityId id) const { return moves_by_itself(mem_.tag(id)); }
  bool is_place(const EntityRecord& e) const;  // Quest 27: the stairs, a dock (her kinds' class "a place")
  // Copies of one thing (records of the same look at the same spot, never
  // seen side by side at their last look) made one, and every record of the
  // dock made the dock: in her sleep, and once when a memory from before is
  // taken up. Returns how many records were merged away.
  int merge_copies(const char* when);
  // ---- One person, one record (Quest 26; the user's pick of 25 November,
  // "her copies of one thing", and his q41 run: "10 people need help: Ann
  // first, then Ann, then Ann ..."). A face she knows is one person's, and
  // that person has one record:
  //   * A face seen clearly is the record she knows that face by, wherever
  //     she last listed it (the record with that face she has seen most), before
  //     anything nearer that only looks alike. (Before, she looked for the
  //     face in the list of the room she stood in, then took the likeliest
  //     record near the spot: someone she had just seen without a face, "a
  //     someone", took the face of the Ann she had known all along and was a
  //     second Ann. And with several Anns on one room's list, each tick's
  //     look at Ann beyond the doorway took the next and filed it in the
  //     next room: one sighting, ten records, ten needs.)
  //   * Someone she could not tell a moment ago (no face made out: seen from
  //     behind, or by eyes that got no word from the body), on the eyes'
  //     track or at the spot where the face now shows, was that person all
  //     along: the two records are made one (fold_person).
  //   * A face that is another sighting's this tick goes on no second record:
  //     the second is someone whose face she did not make out.
  //   * Records that share a face are made one (merge_people): whenever a
  //     memory is taken up, and in her sleep. What she lived with each copy
  //     she lived with the person; a need held for a copy is the person's,
  //     one need a state, and none for a state they are no longer in.
  // Off (`set_people_known_again(false)`): the q41 mind.
  void set_people_known_again(bool on) { people_known_again_ = on; }
  bool people_known_again_on() const { return people_known_again_; }
  int merge_people(const char* when);                            // how many records were merged away
  int people_merged() const { return people_merged_; }           // records of a person made one with the person's, this life
  int strangers_known() const { return strangers_known_; }       // of those: someone she could not tell who turned out to be a person she knows
  int needs_folded() const { return needs_folded_; }             // needs held for a copy that went with it (the person's one need stands)
  int faces_twice() const { return faces_twice_; }               // a face that was another sighting's the same tick: put on no record
  // ---- An end to a need nobody can be found for (Quest 26, part two; the
  // user, 25 November). A need she holds for someone troubled (not a request
  // of theirs) ended only when she saw them all right again. Now it also
  // ends, worth nothing either way, when she cannot find them: she went
  // back to where she last saw them, with that spot in view, and they were
  // not there; or she has not seen them for kNeedUnseenTicks of the world's
  // time and the need is as old by her own clock. Seen again and still
  // troubled, it is a need again (a new one).
  // Off (`set_needs_end(false)`): the q41 mind, where such a need stood for
  // good and was "someone needs me" at every tick.
  void set_needs_end(bool on) { needs_end_ = on; }
  bool needs_end_on() const { return needs_end_; }
  int needs_unfound() const { return needs_unfound_; }  // needs let go because she could not find the person
  static constexpr Tick kNeedUnseenTicks = 1500;
  int known_again() const { return known_again_; }      // sightings taken for a thing she knew from another room, by its kind and where it is
  int copies_merged() const { return copies_merged_; }
  int pictures_merged() const { return mem_.pictures_merged; }  // pictures of copies, waiting, let go in a merge
  int quiet_moves() const { return quiet_moves_; }      // times a thing that moves by itself was somewhere else, and that was no news
  // ---- The rooms of a big hall (Tifa on the Quest 18; the user, 16
  // November: "Yes, both"; MIDWAY-QUEST-18.md). (a) A room she takes for new
  // is checked against the rooms she knows for its first kRoomKnownTicks of
  // her ticks in it: kRoomKnownBy stay-put things she sees where she left
  // them in another room of the floor, on her side of every doorway, and it
  // is that room. (b) In her sleep, and whenever a memory is taken up, rooms
  // of a floor that share kRoomKnownBy such things at the same spots (and as
  // many as half of the smaller list's) become one, unless their walls say
  // they cannot be (side by side, overlapping by no more than a step). Off (`set_known_rooms(false)`): the Quest 17 mind exactly.
  void set_known_rooms(bool on) { known_rooms_ = on; }
  bool known_rooms_on() const { return known_rooms_; }
  int merge_rooms_by_things(const char* when);  // (b); how many rooms were merged away
  int rooms_merged() const { return rooms_merged_; }            // rooms merged into a room she knew, this life
  int rooms_known_again() const { return rooms_known_again_; }  // rooms taken for new and known again by their things on coming in
  static constexpr int kRoomKnownTicks = 40;  // a room she takes for new is open to being known again this long
  static constexpr int kRoomKnownBy = 2;      // stay-put things that tell a room
  static constexpr int kKindHeld = 3;       // instances touched without harm before the next one is taken for safe
  static constexpr int kKindPushed = 2;     // instances pushed, all doing the same, before the next one is not pushed to find out
  static constexpr float kWarmCounts = 0.5f;  // a temperature read near a thing from which it speaks for itself
  static constexpr float kOneDock = 3.f;    // a dock seen this near where her dock is, is her dock
  int pushes() const { return pushes_; }                       // pushes her hand felt
  int push_guesses() const { return push_guesses_; }           // of them, the ones she expected something of
  int push_guesses_right() const { return push_guesses_right_; }
  int pushes_held() const { return pushes_held_; }             // times she kept her hands off a thing she would have pushed (someone at it, a drop)
  int push_looks() const { return push_looks_made_; }          // looks the way a thing would go, made before pushing it
  struct PushGuess {
    bool known = false;  // she expects something
    int did = 0;         // what (a Did)
    float heft = -1.f;   // how hard to move, when things like it told her
    float sure = 0.f;    // how sure, 0 to 1
    bool own = false;    // from this very thing, pushed before
    bool read = false;   // from what she read of its kind alone (Quest 16)
    std::string site;    // and where
    std::string kind;    // Quest 17: from what the instances of its kind did (the kind's name, many of them), nothing like it lived
  };
  // Quest 17: what the instances of its kind did under a push, then of the
  // kind above, then of the one above that (unknown when it was pushed itself).
  PushGuess kind_push_guess(const EntityRecord& e) const;
  // What she knows of a thing by its kind, in words: its kinds up the three
  // levels, what she lived with them, and what is this one's own.
  std::string say_kind(EntityId id) const;
  // What she expects a push to do to a thing with these qualities: what this
  // very thing did last time, else what the things most like it did.
  PushGuess expect_push(const QualitySet& q, const EntityRecord* ent) const;
  // Quest 16, for the tests and the probes: what she read a push does to
  // things of this thing's kind (the guess she would go by with nothing
  // lived); how strongly what she read warns her of a thing she has not
  // tried it on (0: nothing); whether any word on it is still unchecked.
  PushGuess read_push_guess_of(EntityId id) const { return read_push_guess(mem_.tag(id)); }
  float read_warning_of(EntityId id, std::string* site = nullptr) const { return reading_warning(mem_.tag(id), site); }
  bool unchecked_word_of(EntityId id) const { return unchecked_word_on(mem_.tag(id)); }
  // Why she keeps her hands off a thing she might push, as she stands
  // ("" when nothing does): someone at it or in its way, a drop beyond it.
  std::string push_held_by(const Visible& v, const Observation& obs) const;
  static constexpr float kGentle = 0.3f;      // a first push: this share of all her arm can give, at the most
  static constexpr float kFirm = 0.7f;        // a second, of a thing that did not give: no more than this, ever
  static constexpr float kFirmLean = 0.5f;    // she pushes firmly only when she need lean no further than this
  // Tifa on the Quest 15 (Claude's reading, built while the user was away: a
  // rule of its own, to take out or change): she does not push a thing she
  // stands on. Its surface no further off than kOnIt, it is under her own
  // feet; she walks to a spot kStepOff clear of it, away from its middle, and
  // the push is on offer again from there. (On the headset a mat she stood
  // on does not give to her push, her own weight being on it; pushed from on
  // top of it, she took it for too heavy to move.)
  static constexpr float kOnIt = 0.02f;
  static constexpr float kStepOff = 0.3f;
  static constexpr Tick kStepOffLook = 8;  // her eyes stay on the thing this long as she steps off it (through a camera a push needs them on it)
  int steps_off() const { return steps_off_; }  // times she chose to step off a thing to push it from beside it
  static constexpr float kPushClear = 1.2f;   // someone this near a thing: she keeps her hands off it
  static constexpr float kPushWay = 3.f;      // and someone, or a drop, this far beyond it, the way it would go
  static constexpr Tick kOwnDoing = 8;        // a thing in motion this long after her push: her own doing
  static constexpr int kPushLooks = 3;        // looks the way a thing would go that did not show her the way: then she lets the push be a while
  // Kept away from because the others did (iteration 13): treated as left be.
  bool keeping_away(EntityId id) const {
    auto it = keep_away_until_.find(id);
    return it != keep_away_until_.end() && clock_ < it->second;
  }
  // Put on her list for when she is free a moment ago (iteration 13): "later"
  // is not "now", so for a while it is left be like anything else on the list.
  bool put_off(EntityId id) const {
    auto it = later_wait_until_.find(id);
    return it != later_wait_until_.end() && clock_ < it->second;
  }
  int times_left_be() const { return left_be_; }
  static constexpr Tick kLeaveBeTicks = 100;
  // A body that does not get her there (iteration 15.1): asked to walk to a
  // thing and not moving for this long, she is stuck. Within this much of
  // where she wanted to stop, that is as close as she can get; further off,
  // she cannot get there from here and leaves the thing be a while.
  static constexpr Tick kStuckTicks = 20;
  static constexpr float kAsCloseAsICanGet = 1.0f;
  // Going nowhere (Quest 7): sent on her way this long, not at her goal and
  // nothing stopping her that she knows of, and all that while within this
  // much of where she was, she leaves the goal be a while.
  static constexpr Tick kNowhereTicks = 30;
  static constexpr float kNowhereReach = 2.f;
  // q40 (her q39 run: 47 times "go down the stairs", each walk ended 30 ticks later by "I am getting nowhere toward"
  // them, and the stairs chosen again in the same tick, until she was tired): a walk to the stairs that gets her
  // nowhere leaves those stairs be a while, every record of them she has (kSameStairs: one flight; on the headset she
  // had two of one), as any thing she gets nowhere toward is left be: kLeaveBeTicks the first time, twice as long each
  // time a walk to the stairs on this floor gets her nowhere again, kStairsBeMost at most. A climb from the floor ends
  // the count. (Before, a walk that got her nowhere marked its spot as looked at, which the stairs' offer never reads.)
  static constexpr Tick kStairsBeMost = 800;
  static constexpr float kSameStairs = 2.f;
  // ---- People she cannot get to: "Call out, then wait" (Quest 26; the user's
  // pick of 25 November after his q40 run: of 165 "I cannot get to X from
  // here: I leave it be for a while" with X a person, 161 were followed in
  // the same tick by a goal to the same person; Ann 143 times, a hot oven
  // she fears in the way). What she said and what she did next did not
  // agree: a person was never let be (only a thing was). Now, when her body
  // does not get her to someone (the stuck rule), or she gets nowhere toward
  // them (going round what she fears, or simply no nearer), she says so to
  // them, called out when they are in her sight and within a call
  // (kShoutRange): "Ann, I cannot get to you from here."; in her journal
  // always. Then she leaves them be: kLeaveBeTicks the first time, twice as
  // long each time it comes to this again with them, kPersonBeMost at most.
  // Meanwhile no option sends her to them (weigh_options passes over every
  // walk to them), their need is not "someone needs me" (she cannot act on
  // it), and the rescue order leaves them out. It ends when she is by them
  // (as near as the walk that failed wanted to bring her: they came to her,
  // or she got there after all), and the wait, not the count, ends at a word
  // of theirs to her. (q42b: q42 as first built ended it within speaking
  // distance, kOfferRange, which is where she often stands when something is
  // in the way: in text-world lives she then called out every 22 ticks. And
  // "this is as close as I can get" to someone she came to for a need of
  // theirs, short of where she can offer or help, is not being there: it is
  // not being able to get to them.)
  // Off (`set_call_out(false)`): the q41 mind.
  void set_call_out(bool on) { call_out_ = on; }
  bool call_out_on() const { return call_out_; }
  bool person_let_be(EntityId id) const {
    if (!call_out_ || person_be_.count(id) == 0) return false;
    auto it = leave_be_until_.find(id);
    return it != leave_be_until_.end() && clock_ < it->second;
  }
  int people_let_be() const { return people_let_be_; }    // times someone she could not get to was let be
  int people_called_to() const { return people_called_to_; }  // of those, times she called out to them that she cannot get there
  static constexpr Tick kPersonBeMost = 800;
  // ---- Spots she gets nowhere toward (Quest 26; his pick of 25 November: in
  // his q40 run "go and learn the next room, through the doorway" chose
  // (14, 12) 44 times in 685 ticks, its score rising each time). A walk to a
  // spot that got her nowhere marked the spot as looked at, which only a
  // look around reads. Now the spot is let be by where it is, as the stairs
  // are since q40: no option sends her within kSpotBeReach of it on that
  // floor (weigh_options passes over every such walk) for kLeaveBeTicks,
  // twice as long each time a walk there gets her nowhere again, kSpotBeMost
  // at most. It ends when she comes to stand there (a look around's own
  // arrival, kSpotBeArrive; q42b: q42 as first built took a metre, so a spot
  // she was stuck a step short of was let be for one tick), unless she stood
  // there when she gave up (a back and forth between two spots she reaches:
  // standing there again is no news, and only time ends it). And a thing she
  // leaves be is not checked on meanwhile (the option "check on something
  // familiar" never asked whether she was leaving the thing be).
  // Off (`set_spots_let_be(false)`): the q41 mind.
  void set_spots_let_be(bool on) { spots_be_on_ = on; }
  bool spots_let_be_on() const { return spots_be_on_; }
  bool spot_let_be(float x, float y) const {
    if (!spots_be_on_) return false;
    for (const auto& b : spots_be_)
      if (clock_ < b.until && b.floor == floor_of_x(x) && dist(b.x, b.y, x, y) <= kSpotBeReach) return true;
    return false;
  }
  int spots_let_be() const { return spots_let_be_; }  // times a spot she got nowhere toward was let be
  static constexpr Tick kSpotBeMost = 800;
  static constexpr float kSpotBeReach = 1.5f;
  static constexpr float kSpotBeArrive = 0.6f;  // as a look around is done (goal_done)
  // ---- Quest 27 (26 November 2026; the user's picks after his q42b run: "Stairs copies made one", "Keep a face
  // through gaps", "Strangers fade", "Remember a no", "Longer waits for things", "Open a door while leading"). Each
  // behind a switch that is on; all six off: the q42b mind.
  //
  // (1) A place does not move (`set_things_known_again`). On the headset her eyes lose the stairs' post as she
  // stands on the flight or by it, so each record of the stairs was "gone from where it was" again and again (her
  // records after his q42b run: moves 14, 8, 48 ...), and the kind with them (8 of its 15 records): a thing that
  // moves by itself is known again by its spot only when it is the only one of its kind she knows, so from another
  // room's list the stairs were a new record each time (11 records of three flights), and her sleep, which makes
  // copies of a still thing one (Quest 17), passed over them. Now a place (the stairs, her dock: a kind of the class
  // "a place") never moves by itself, whatever her eyes made of it; and her copies of still things are made one
  // whenever a memory is taken up (merge_copies), as in her sleep.
  void set_things_known_again(bool on) { things_known_again_ = on; }
  bool things_known_again() const { return things_known_again_; }
  // (2) Keep a face through gaps (`set_faces_kept`). The body's word about a person (their face) reaches only the
  // sighting in her focus on the headset, so whoever her eyes leave is a person by their shape alone for a moment;
  // the eyes' track says who they were when it holds (iteration 15). In his q42b run Pat lost it twice in three
  // ticks as she came through a doorway (t=3508, 3510): a stranger each time, made one with Pat a tick later when
  // the face showed. Now someone she cannot tell, where a person she knows by their face stood a moment ago (within
  // kStandInStep, seen the tick before, of their colour, nobody else she sees now nearer to where they were, and not
  // seen by another sighting this tick), is that person: no stranger is made. (Seen within three ticks, as Quest 26's
  // rule has it, took others for them in a crowd: in text-world lives she was then on her way to help Jo where
  // somebody else stood, and back, every other tick.)
  void set_faces_kept(bool on) { faces_kept_on_ = on; }
  bool faces_kept_on() const { return faces_kept_on_; }
  int faces_kept() const { return faces_kept_; }  // sightings with no face taken for the person she saw there a moment ago
  // Quest 27 (the user's pick "The mend's line on headset"): her journal's lines that came from her saved memory; the
  // lines after them she wrote as she took it up ("woke from a saved memory", the mends), which the bridge passes on.
  size_t journal_restored() const { return journal_restored_; }
  // (3) Strangers fade (`set_strangers_fade`). A stranger (a person whose face she never saw) she has not seen for
  // kStrangerFade ticks of the world's time and never dealt with (never met up close, no need of theirs, no word
  // between them, nothing she lived with them in her memory, not where she is going) is let go whenever a memory is
  // taken up and in her sleep: the record stands for nothing any more (empty, on no list). After his q42b run she
  // held 21 strangers, 19 of them last seen the day before.
  void set_strangers_fade(bool on) { strangers_fade_ = on; }
  bool strangers_fade_on() const { return strangers_fade_; }
  int strangers_faded() const { return strangers_faded_; }
  static constexpr Tick kStrangerFade = 3000;
  // (4) Remember a no (`set_nos_kept`). In his q42b run Pat said "no" to the cool big silver box she calls a sink,
  // for washing hands (t=2923); asked the same 856 ticks later, she showed Pat the same box ("there is a sink just
  // here", t=3779) and heard "no" again. A thing someone said no to for a need is not shown to them again for that
  // need: she keeps it, by the person and what the need is for, in her memory.
  void set_nos_kept(bool on) { nos_kept_ = on; }
  bool nos_kept_on() const { return nos_kept_; }
  int nos_heeded() const { return nos_heeded_; }  // needs heard again for which a thing turned down before was passed over
  // (5) Longer waits for things (`set_things_wait_longer`). A thing she cannot get to, or gets nowhere toward, was let
  // be kLeaveBeTicks every time: in his q42b run three things she cannot reach (two old records at the building's
  // outer walls, and a door) were set out for 22 times. Now as people (Quest 26), spots (Quest 26) and the stairs
  // (q40): kLeaveBeTicks the first time, twice as long each time it comes to this again, kThingBeMost at most; the
  // count ends when she sees it from up close (kCloseLookRange: she got to it).
  void set_things_wait_longer(bool on) { things_wait_longer_ = on; }
  bool things_wait_longer() const { return things_wait_longer_; }
  int things_let_be() const { return things_let_be_; }  // times a thing she could not get to was let be longer than the first time
  static constexpr Tick kThingBeMost = 800;
  // (6) Open a door while leading (`set_doors_kept`). Leading Pat to a sink in his q42b run she saw the door ahead
  // shut ("I go and open it", t=3839), her eyes went to Pat (she keeps an eye on whom she leads), and with the door
  // out of her sight she let it go: her body, with the door shut, found no way to the sink and said so 27 ticks in a
  // row ("bumped into something while going to the first white sink"). Now a door she set out to open is kept while
  // it is out of her sight (for the 20 ticks a door ahead is given, or until she sees it open): she goes to where it
  // is and looks at it; and when her body finds no way on (stopped, with no doorway in its way) and a door she knows
  // to be shut lies on the way she is going, she goes and opens it.
  void set_doors_kept(bool on) { doors_kept_ = on; }
  bool doors_kept_on() const { return doors_kept_; }
  int doors_kept() const { return doors_kept_count_; }  // doors gone to out of her sight, or for a way her body found shut
  // Quest 29 (the user, 14 December 2026: "i want us to build her that way", after his q44 run, where she went down to
  // the basement, her body found no way back up, and tired at 20% she walked toward her dock 580 ticks without a word
  // until she hibernated off it). "A way home" (`set_way_home`, on; off: the q44 mind). She knows when she cannot get
  // home: her body has told her its way home before and now has none (a few ticks on end), or a walk home has got her
  // no closer for a while. Then she gets herself back, asking nobody (the user: not "plug me in"): she says so once,
  // her tired point comes earlier (she acts while she has charge), she does not walk toward a dock she cannot reach,
  // she goes back the way she came (the stairs toward her dock's floor), looks round this floor for another way when
  // those stairs get her nowhere, and with no way left and tired she rests where she is to save charge, trying the way
  // home again now and then. Wound down with no way home she stops where she is. She still hibernates at 4%.
  void set_way_home(bool on) { way_home_on_ = on; }
  bool way_home_on() const { return way_home_on_; }
  bool cut_off() const { return cut_off_; }
  int cut_offs() const { return cut_offs_; }  // times she found she could not get home
  int rests_cut_off() const { return rests_cut_off_; }  // ticks rested to save charge with no way home
  // Quest 29, the battery budget (`set_battery_budget`, on): stairs away from her dock's floor are taken only with
  // the charge to come back: what the way home from that floor costs (from the stairs there, the flights back, the
  // walk to her dock), a while on that floor (kTripStayTicks), and kTripReserve over her tired point. Short of it she
  // does not go (said once a floor), unless she was asked or someone needs her there.
  void set_battery_budget(bool on) { budget_on_ = on; }
  bool battery_budget_on() const { return budget_on_; }
  int trips_declined() const { return trips_declined_; }
  // Quest 29, attention (`set_attention`, on): her name said to her alone opens an exchange with that
  // person, and she stays with them until it is settled: they ask for something (and her doing it takes over), thank
  // her or say goodbye or "never mind", are quiet kExchangeQuiet ticks, or go out of her sight. Meanwhile nothing of
  // her own starts (no walk, no question of hers): only what they ask, helping someone, and getting out of danger.
  void set_attention(bool on) { attention_on_ = on; }
  bool attention_on() const { return attention_on_; }
  EntityId attending_to() const { return exch_who_; }
  int exchanges() const { return exchanges_; }
  // Quest 29, understanding (`set_understood`, on): a heard sentence that a small language model made out as one of
  // the needs she knows (Heard::need) is taken as that need, before her phrase table's guess.
  void set_understood(bool on) { understood_on_ = on; }
  int understood() const { return understood_; }
  // q45c (15 December, after his q45 run): the meaning of a sentence comes after its word (Heard::late), since the
  // body no longer holds a word for it. A meaning with a need is taken as that need of whoever said the word, unless
  // she took that need from it already, or the sentence was one of her own phrases word for word (her table knew it:
  // the model has nothing to add there); a need she took from a phrase the sentence was only near to gives way to
  // it. A word still waiting for her to see who said it takes its meaning along. Under `set_understood` too.
  int late_meanings() const { return late_meanings_; }          // late meanings with a need, come to her
  int late_needs_taken() const { return late_needs_taken_; }    // of those, taken as a need (a new one, or in place of hers)
  int late_agreed() const { return late_agreed_; }              // of those, the need she had taken from the word already
  int late_own_words() const { return late_own_words_; }        // of those, let be: the sentence was her own phrase
  int late_unplaced() const { return late_unplaced_; }          // of those, let go: she could not tell whose it was
  // q45c: no's for washing hands let go as a memory from before q45c was taken up (the building's old judge).
  int nos_let_go() const { return nos_let_go_; }
  // q45f (the user, 15 December: "a no at a thing counts against that thing's name first, and against the kind's fact
  // only when a person confirmed the name; she prefers a thing whose name is confirmed"). In his q45e run the two
  // things she called sinks on the lobby floor were not sinks (a silver box, and nothing), named by their look and her
  // own proof, and the two no's took down what she knew sinks are for. On: a no at a thing whose name no person gave or
  // confirmed lets the name go and leaves the kind's word as it was; for a need, a thing whose name a person gave or
  // confirmed comes first, then one whose name stands by her own proof, then one only read; the nearest within that.
  void set_nos_name_first(bool on) { nos_name_first_ = on; }
  bool nos_name_first_on() const { return nos_name_first_; }
  int nos_at_names() const { return nos_at_names_; }       // no's that let a thing's name go and spared the kind's word
  int picked_by_name() const { return picked_by_name_; }   // picks for a need that went past a nearer thing for a surer name
  int names_let_go_at_take_up() const { return names_let_go_at_take_up_; }
  // q45h (the user, 17 December: "take care of those two fixes"). (1) His q45e run, 19:02: asleep, a study of her
  // picture made the silver box a sink again, undoing the doubt Pat's no had put on it. On: a name in doubt by a person's
  // no is settled only by a person (a name told, a thanks), not by a study, her eyes, her advisor or her hand.
  void set_person_nos_hold(bool on) { person_nos_hold_ = on; }
  bool person_nos_hold_on() const { return person_nos_hold_; }
  int doubts_kept_for_a_person() const { return doubts_kept_for_person_; }
  // (2) A record at (0, 0): six of hers (a "sink" shown to Pat among them) had taken the place of a copy merged away
  // before (never seen since, its place 0, 0) as "the later sighting", where her clock had been rebased below 0. On: a
  // merge takes a place only from a copy that was seen, and a thing whose place is 0, 0 is no answer to a need.
  void set_no_places_from_nowhere(bool on) { no_places_from_nowhere_ = on; mem_.copies_keep_place = on; }
  bool no_places_from_nowhere_on() const { return no_places_from_nowhere_; }
  int picks_without_place() const { return picks_without_place_; }  // doubted, or let go if in doubt already
  int uses_taken_up() const { return uses_taken_up_; }  // q45e: words for washing hands taken up again with a memory
  // Quest 29, the progress watcher (`set_progress_watch`, on): every walk she sets out on (to a thing, a person, a
  // spot, to fetch someone; not following or leading, whose own rules watch them, nor the stairs' and the dock's) is
  // watched. No closer by kProgressGain for kProgressTicks: she stops, says why as best she can tell (something keeps
  // getting in her way, it keeps moving, the way she is going does not take her there), leaves it be a while (longer
  // each time, as the stairs' rule), and the second time she asks someone in earshot for a way there, in words. Each
  // such failure is put in her trouble memory (set_learn_from_trouble), which is hers to learn from.
  void set_progress_watch(bool on) { progress_watch_on_ = on; }
  bool progress_watch_on() const { return progress_watch_on_; }
  int no_progress() const { return no_progress_; }  // walks she gave up as getting her no closer
  // Quest 29, "she learns from her own mistakes" (`set_learn_from_trouble`, on). Her failures become her own data,
  // not new rules: each one (a walk that got her no closer, being cut off from her dock, a thing she took for a need
  // that was not it) puts weight on what it was about, at three levels: the thing or spot itself, its kind, and the
  // room it is in (for a need, the need and the kind she took for it). The weights lower what she makes of like
  // choices next time (a little, never to nothing: she still tries), make her give up sooner on a walk like one that
  // failed, and fade with time and with a success. Her reflection lane's second job: now and then she thinks back on
  // her worst trouble not yet thought over, says what else she could have done then, and gives that a little pull
  // (a replay of the choice, with the other move). Saved with her memory ("troubles").
  void set_learn_from_trouble(bool on) { learn_trouble_on_ = on; }
  bool learn_from_trouble_on() const { return learn_trouble_on_; }
  float trouble_weight(const std::string& key) const;  // its weight now (faded); below 0: a pull, from a replay
  float trouble_of(const Intent& it) const;            // what her trouble memory makes of a walk like this
  int troubles_noted() const { return troubles_noted_; }
  int troubles_reviewed() const { return troubles_reviewed_; }
  // Quest 28 (the user, 27 November: his eight picks after his q43b run and the sweeps of Quest 27), six rules of
  // her mind, each behind a switch that is on (all six off: the q43b mind).
  // "Two people at one spot" (found in the sweeps of Quest 27: Jo and Sam, both hurt, 14 cm apart, one sighting to
  // her eyes, taken for Sam when his face showed and for Jo when it did not; each time it was Sam, Quest 26's end to
  // a need let Jo go, and a tick later Jo was "seen" again and hurt: a need let go and back every 2 ticks). Now, come
  // to where she last saw someone who may need help: seen a tick ago, they are there (her eyes missed them a moment,
  // as a thing seen a tick ago is there since iteration 15); and with someone else she sees standing within a step
  // of that spot, they may be beside or behind them: what they needed stands (she goes back when she sees them).
  void set_needs_wait(bool on) { needs_wait_ = on; }
  bool needs_wait_on() const { return needs_wait_; }
  int needs_kept_by_crowd() const { return needs_kept_crowd_; }  // needs kept with someone else where she last saw the person
  // "Asks heard as the asker's" (his q43b run, t=2544: Jo said "where can i wash my hands" while she followed him,
  // and she took it for his: the word went to the nearest person she saw within kHearRange, 4 m, of where it came
  // from, and Jo was out of her sight). Now a voice is the word of someone she sees only when they stand within
  // kVoiceStep of where it came from; else it is someone she does not see, and she goes to look who it is.
  void set_voices_by_spot(bool on) { voices_by_spot_ = on; }
  bool voices_by_spot_on() const { return voices_by_spot_; }
  int voices_not_theirs() const { return voices_unseen_; }  // words not taken as the nearest person's, who stood too far from the voice
  // "A no to the right ask" (his q43b run, t=3983: she had asked Jo whether a ball was safe to touch, then showed
  // Jo a box as a sink; Jo's "no" was taken as a warning about the ball, and the box was not kept as Jo's no). Now a
  // yes or a no from someone she has shown or brought a thing to since she asked them her question is their answer
  // to the thing she showed them.
  void set_answers_latest(bool on) { answers_latest_ = on; }
  bool answers_latest_on() const { return answers_latest_; }
  int answers_to_showing() const { return answers_to_showing_; }  // a yes or no taken for what she showed, not her older question
  // "Lead without back and forth" (his q43 run: "Zoe has fallen behind: I wait for them" and "has caught up: on we
  // go" every 2 ticks, 20 times: she waited beyond kLeadWait and went on within it, the same distance both ways).
  // Now she goes on again only when they are within kLeadOnAgain of her.
  void set_leads_steady(bool on) { leads_steady_ = on; }
  bool leads_steady_on() const { return leads_steady_; }
  // "Copies of other still things" (her memory after his q42b run: her doors 51 of 88 records "moving", light
  // switches 17 of 32, plants, mats, freezers, bins, from eyes that lose what they look past: a thing missed where
  // it was counted as a move, and a thing that moves by itself is known again by its spot only when it is the only
  // one of its kind). Now a thing (not a person) moves by itself only by what she saw: seen somewhere else or in
  // motion, not missed where it was (`missed` counts those); and a memory from before this rule is mended as it is
  // taken up (what each thing had moved goes as missed: she goes by what she sees move from now on), so its copies
  // of still things are made one then too.
  void set_still_things(bool on) { still_things_ = on; mem_.moves_seen_only = on; }
  bool still_things_on() const { return still_things_; }
  int things_made_still() const { return things_made_still_; }  // things of a memory from before taken as still
  // "Doubt a read name" (his q42b and q43b runs: the cool big silver box she called a sink, its name read in her sleep
  // and "tried", turned down for washing hands: the name stood and the no counted against what she had read of
  // sinks). Now a no for a need with a thing whose name she read, or her advisor gave, and that stands only by her own
  // trial puts the name in doubt (the next to say settles it), as a no lets go a name taken by its look.
  void set_read_names_doubted(bool on) { read_names_doubted_ = on; }
  bool read_names_doubted_on() const { return read_names_doubted_; }
  int read_names_doubted() const { return read_names_doubted_count_; }
  // Novelty (iteration 13): something unexpected her senses pick up takes
  // all her focus. A noise, or a thing or person that was not there before in
  // a place she has already looked around (kSettledTicks in it). What she was
  // doing is set aside, judged neither way, and looked at again afterwards.
  // What to do about it is decided in a fixed order: the authority she is
  // taking her orders from (asked, and obeyed within her virtues), then the
  // tribe (what the people around do about it: go to it, keep away, or take
  // no notice, which means no big deal), then her own appraisal. What is left
  // for later goes on a list she works through when she is free.
  struct Novelty {
    std::string what;              // "a noise over by (8, 8)", "the small red ball, which was not here before"
    std::string key;
    EntityId thing = kNoEntity;    // the thing or person, if one
    float x = 0.f, y = 0.f;
    bool placed = true;            // a noise from nobody knows where: false
    float level = 0.f;             // a noise: how loud
    Tick since = 0;                // her clock
    int phase = 0;                 // 0 the authority, 1 asked them, 2 the tribe, 3 my own call, 4 going to see
    EntityId asked = kNoEntity;    // the authority asked, and when
    Tick asked_at = 0;
    Tick tribe_since = 0;
    std::string decided_by;        // "authority", "tribe", "myself"
    bool pushed = false;           // what she was doing was set aside for it
    bool going = false;            // phase 4: the going is her goal under way
    // Where a sound came from (iteration 14). A direction only: she turns her
    // head that way before anything else is decided, and what is new or on
    // the move where she then looks is taken for its source; a stereo pair's
    // mirror behind her is looked at next. A noise from nowhere she can tell,
    // with a camera on her head: a look round, left, behind, right.
    bool directed = false;         // heard from a direction (bearing, world degrees)
    float bearing = 0.f;
    bool front_back = false;       // may be the mirror of that bearing, behind her
    float back = 0.f;              // that mirror, in world degrees
    float head0 = 0.f;             // which way her head faced when she heard it
    bool guessed = false;          // x, y is a guess along the bearing, not where it was
    int search = 0;                // ticks of looking for where it came from still to go
    int search_step = 0;
    int glimpse_looks = 0;         // looks at something caught from the corner of her eye that way
    Tick glimpse_at = -1;          // her clock when she last looked at one, on her way
    Tick found_at = -1;            // her clock when she saw where it came from
    float look_x = 0.f, look_y = 0.f;  // where she looks for it this tick
    std::string heard_as;          // what she heard, before she found where it came from
    int tribe_looks = 0;           // with a camera and nobody in view: looks round for the others
    EntityId kept_on = kNoEntity;  // a noise from nowhere: her eyes kept on this person, near a danger, not a look round
    bool call = false;             // Quest 20: someone calling her from where she can see nobody (straight to phase 3)
    int call_tries = 0;            // q35b: tries at the walk to the spot that got her no nearer
    float call_best = 1e9f;        // the nearest she has come to the spot on this try, and when
    Tick call_best_at = -1;
    Tick call_look_at = -1;        // her clock when her look round at the spot began
    bool call_via = false;         // on her way to the spot another way first: by a doorway of her room, or a step to one side
    float call_via_x = 0.f, call_via_y = 0.f;
    unsigned call_doors = 0;       // the doorways of her room tried that way
  };
  bool has_novelty() const { return has_novelty_; }
  const Novelty& novelty() const { return novelty_; }
  struct Later {                   // something to look into when she is free
    EntityId thing = kNoEntity;
    float x = 0.f, y = 0.f;
    std::string what;
    Tick when = 0;                 // world time it was noticed
    std::string key;
    Tick since = 0;                // her clock when it went on the list: "later" is not "now"
    int tries = 0;                 // times she set out to see about it (Quest 7): after three, she lets it be
  };
  const std::vector<Later>& later() const { return later_; }
  int novelties() const { return novelties_; }
  int novelties_by(int who) const { return novelty_by_[who < 0 ? 0 : (who > 2 ? 2 : who)]; }  // 0 authority, 1 tribe, 2 myself
  int looked_into_later() const { return looked_later_; }
  // Whether she is taking her orders from someone right now, and who: the one
  // she is holding still for, following, or giving room to; her owner
  // (iteration 14: in view, or here a moment ago within call); or someone in
  // view marked as an authority figure; their word must stand. why, when
  // asked for, says which: "order", "owner" or "figure".
  EntityId authority_now(std::string* why = nullptr) const;
  static constexpr Tick kSettledTicks = 30;   // in a place this long, a new thing in it is unexpected
  static constexpr float kDepthJudgeRange = 1.5f;  // Quest 7: beyond this the eyes' depth judges an empty spot; within it the eyes do
  static constexpr Tick kAskTicks = 25;       // how long she waits for the authority's answer
  static constexpr Tick kTribeTicks = 5;      // how long she watches what the others do
  static constexpr Tick kTribeLookTicks = 25;  // someone seen here this lately, out of view, is looked for where they were (iteration 14)
  static constexpr Tick kKeepAwayTicks = 100; // how long she keeps away from what the tribe kept away from
  static constexpr Tick kLaterTicks = 30;     // "later" means at least this long after it went on the list, unless told to go
  static constexpr float kLookedRange = 7.f;  // floor this close, in view and empty, counts as looked at
  static constexpr float kGuessRange = 3.f;   // how far off she guesses a sound heard from a direction only (iteration 14)
  // A standing authority (iteration 14): someone who tells her they are her
  // owner ("I am your owner", "I am in charge of you"), taken as given only
  // from someone she knows and trusts (a good dealing with her on record,
  // their word stands, they never forced her, and their trust is at
  // kOwnerTrust or more: a stranger's claim waits until she knows them
  // better). Her owner in view is asked first about anything unexpected even
  // when they gave her no order. "I am not your owner" from them ends it.
  // Kept with her.
  bool is_owner(EntityId id) const {
    return id >= 0 && id < static_cast<EntityId>(mem_.entities.size()) && mem_.tag(id).owner();
  }
  std::vector<EntityId> owners() const;
  static constexpr float kOwnerTrust = 0.6f;
  static constexpr Tick kOwnerOutOfViewTicks = 150;  // her owner, or an authority figure (iteration 14), seen here this lately, out of view now, is still asked (30 seconds)
  // Her name (iteration 14). Words with her name in them are meant for her:
  // a little surer (kNameLift). Words without it from someone facing another
  // person, not her, are likely not: a little less sure (kAsideDrop), never
  // for a stop. Her name alone: she looks at whoever said it and says "Yes?".
  // With the name required (off by default: she answers to everything said
  // near her, as before), a request or an order without her name is let be,
  // unless that person said her name to her a moment ago.
  void set_name_required(bool on) { name_required_ = on; }
  bool name_required() const { return name_required_; }
  int times_addressed() const { return addressed_count_; }
  static constexpr float kNameLift = 0.1f;
  static constexpr float kAsideDrop = 0.1f;
  static constexpr Tick kAddressedTicks = 30;  // her name a moment ago still counts for what they say next
  // Places from what she sees (iteration 14). A body that cannot tell which
  // place she is in sends place -1; then she knows a place by its stay-put
  // things: when another place's things are where she sees them she is
  // there; when none of what should be in view here is, and things she does
  // not know are, she is somewhere new ("room 3"). A place can be named to
  // her: "this is the kitchen".
  PlaceId place() const { return place_; }
  bool working_out_places() const { return self_place_; }
  std::string place_name(PlaceId p) const;
  int place_switches() const { return place_switches_; }
  int new_places() const { return new_places_; }
  static constexpr float kAnchorStayPut = 0.6f;  // a thing this stay-put tells a place by being there
  // Identity by place (iteration 15, the user's rule of 28 October): a thing
  // seen where she saw a known thing since she came into this place is that
  // thing, whatever it looks like from here; what looked different goes on
  // her list for a closer look when she is free, and until then it keeps its
  // name and its record does not take the odd reading. The eyes' track id is
  // a second witness, for a thing that has moved. How many closer looks she
  // has taken, how many found something else in its place, and how many
  // found she had it wrong from over there (one look from across the room,
  // put right by the record taking what she sees up close).
  int closer_looks() const { return closer_looks_; }
  int told_apart() const { return told_apart_; }
  int put_right() const { return put_right_; }
  int stuck() const { return stuck_; }  // iteration 15.1: times the body did not get her to a thing
  // Rooms by their corners (iteration 16).
  bool rooms_mode() const { return rooms_mode_; }
  // Tifa on the Quest 11: what she made of a thing (0 not judged, 1 interesting, 2 noted for later, 3 a whim), and the tallies.
  int interest_of(EntityId id) const {
    auto it = interest_.find(id);
    return it == interest_.end() ? 0 : it->second;
  }
  int noted_things() const { return noted_count_; }
  int whims() const { return whims_; }
  int stairs_taken_early() const { return stairs_early_; }
  int went_back_to_finish() const { return went_back_; }
  int wished_floor() const { return wish_floor_; }
  bool has_met(EntityId id) const { return met_.count(id) > 0; }
  bool later_has_come() const { return later_has_come_; }
  int rooms_known() const { return static_cast<int>(mem_.rooms.size()); }
  int rooms_with_all_corners() const {
    int n = 0;
    for (const auto& r : mem_.rooms) n += r.known() ? 1 : 0;
    return n;
  }
  int through_door_known() const { return through_door_known_; }  // things seen through a doorway and known to be there
  int through_door_new() const { return through_door_new_; }      // ... not known there: interesting, on her list
  int rooms_to_see() const { return rooms_to_see_; }              // rooms she has not been in, seen through a doorway
  int frame_shifts() const { return frame_shifts_; }              // times her body's reckoning slipped and memory moved with the corners
  int hidden_spots() const { return hidden_spots_; }              // expected things behind something, not counted missing
  int hidden_ticks() const { return hidden_ticks_; }
  int unseen_ticks() const { return unseen_ticks_; }  // Quest 7: expected things the eyes did not make out, with the depth stopping at their spot: not counted missing
  // Quest 7, the user's rule, for the tests: the room beyond a doorway of a
  // room she has been in, and whether it leads on to more to see.
  PlaceId door_beyond(const Room& r, size_t k, bool& known) const;
  PlaceId plain_room_within(float x, float y, float slack) const;  // the plain room, four walls known, that holds the spot well inside; -1 none
  bool door_leads_on(const Room& r, size_t door) const;  // a doorway of a room she has been in, to a room not fully investigated (Quest 7; not been in, before)
  bool thing_to_look_at(const EntityRecord& e) const;      // known only from afar: worth going up to
  bool room_investigated(const Room& r) const;
  int refiled() const { return refiled_; }  // 16.1: things noted in a room before its wall was seen, filed by the wall since
  int walls_filed() const { return walls_filed_; }  // his q38 run: sightings known again by kind and spot that the walls put in another room (or in none)
  int adopted() const { return adopted_; }  // 16.1: things a room took in, their spot inside its known walls
  // Quest 4, the bigger world: rooms that are not plain boxes, the perimeter
  // rule and the exploring rule (the user's).
  int doorways_crossed() const { return doorways_crossed_; }  // times she went through a doorway she had seen, into the room beyond
  int irregular_rooms() const {                                // rooms she knows go round a corner
    int n = 0;
    for (const auto& r : mem_.rooms) n += r.irregular ? 1 : 0;
    return n;
  }
  int more_noted() const { return more_noted_; }  // parts of a room out of sight, noted as more to see (the perimeter rule)
  int more_seen() const { return more_seen_; }    // ... and seen since
  int loops_closed() const { return loops_closed_; }  // Quest 8: rooms whose walls she followed all the way round
  int rooms_seen_through() const { return rooms_done_; }  // Quest 8: rooms seen through (walls all round, every thing looked at)
  // Every option open to her at this observation, as her tick would weigh
  // them, with no look-around spots (so no dice are thrown). Changes nothing;
  // for the tests to see what is on offer and what is not (Quest 8).
  std::vector<Candidate> options_now(const Observation& obs) const;
  int more_open() const {                         // ... not seen yet
    int n = 0;
    for (const auto& r : mem_.rooms)
      for (const auto& m : r.more) n += m.seen ? 0 : 1;
    return n;
  }
  bool floor_has_more(int f) const { return more_on_floor(f); }  // Quest 4, floors: a lead she has not followed on it
  int rooms_on_floor(int f) const {  // rooms she knows on a floor (Quest 4, floors)
    int n = 0;
    for (const auto& r : mem_.rooms) n += r.floor == f ? 1 : 0;
    return n;
  }
  bool closer_look_wanted(EntityId id) const { return closer_.count(id) > 0; }
  static constexpr float kSameSpot = 0.6f;     // a thing's spot: this far, and as far again as its size
  static constexpr float kStandInStep = 1.5f;  // Quest 26: someone she could not tell a moment ago, this near where a face she knows now shows, was that person
  static constexpr Tick kCloserTicks = 300;    // a closer look at a thing goes on her list at most this often (a minute)
  // The motion she has worked out for a thing (units a tick): false if unknown.
  bool motion_of(EntityId id, float& vx, float& vy) const {
    auto it = motion_.find(id);
    if (it == motion_.end() || !it->second.known) return false;
    vx = it->second.vx;
    vy = it->second.vy;
    return true;
  }
  ReflexState reflex() const { return reflex_; }
  EntityId rescue_focus() const { return focus_; }
  float speed_estimate() const { return speed_est_; }
  float drain_estimate() const { return drain_est_; }      // q45c: battery percent a tick while up, as she has learned it
  float home_way_scale() const { return home_way_scale_; }
  float tired_floor() const { return tired_floor_; }

  // Her drive is charity (Tifa on the Quest, the user's direction of 2
  // November). Charity is a standing want, like curiosity, not only a reflex
  // to a need in view: it builds with time since she last did someone some
  // good, and doing good eases it (help carried out that put someone right,
  // a request honoured, her word kept; never anything done unasked, which
  // is never credited). She is content when she knows she can be charitable:
  // with someone in view the want is eased entirely, with someone she saw
  // here a moment ago by half; it shows in full when the means are gone
  // (nobody about). The want shown is what the vote sees as the charity
  // deficit when nobody is in need (a need in view is the deficit as before:
  // the reward, and so every memory, counts needs alone, so a "no" is still
  // worth exactly zero and nothing here is learned as reward). With the want
  // up and nobody about, looking around, the next room and a known person
  // out of view are worth more, since they might find someone to help; a
  // person who walks away from her offer (open, or made and not answered)
  // is let go, as a "no" is; and
  // fear for herself, when someone is in serious need, is the fear of being
  // put out of service: it weighs less again beyond what courage takes off.
  float charity_want() const { return charity_want_; }    // how much she wants to do some good, 0 to 1
  // Her want to explore (Tifa on the Quest 6, the user: "she does not seem to
  // move away from the initial area, she needs to want to and goes to
  // explore more"). In a world of rooms (eyes that see corners and
  // doorways), it builds while nothing new turns up (no thing first seen, no
  // room first entered, no part of a room seen round, no floor first stood
  // on) and goes when something new does; a look round what she knows does
  // not ease it, as it eases her curiosity. It lends every way to somewhere
  // new a pull (kExplorePull at the full want: the next room's doorway, a
  // part of the room not seen, the stairs, a thing on her list). Never
  // while an emergency is on. (Measured and left out: a lift for a look
  // round at a spot not visited, and a look round reaching further, kept her
  // wandering her own floor in the tower instead of climbing; and opening
  // the stairs at the full want never comes first, since a floor goes quiet,
  // 400 ticks with no room or part new, before the want can be full.)
  float explore_want() const { return explore_want_; }
  static constexpr float kExploreRise = 1.f / 600.f;  // a tick awake with nothing new: from nothing to full in 600 (two minutes at Unity's rate)
  static constexpr float kExplorePull = 0.1f;
  // Quest 9 (the user's: follow through): a climb is hers until she is off
  // the stairs at the next floor's landing, within kLandingReach of its
  // stairs' spot, kClimbLimit ticks from setting out at most; bored (her
  // curiosity or her want to explore at kBoredAt), a known still thing is
  // worth a check, full value kRoundsStale ticks after she last saw it.
  static constexpr int kClimbLimit = 150;
  static constexpr float kFlightNear = 5.0f;  // on a new floor this near the stairs' spot (the body's frame), no climb under way: on the flight
  static constexpr float kLandingReach = 1.0f;
  static constexpr float kBoredAt = 0.5f;
  static constexpr float kRoundsStale = 300.f;
  static constexpr int kRoundsMin = 60;
  float charity_means() const { return charity_means_; }  // how far the means are at hand, 0 to 1
  float charity_shown() const { return charity_want_ * (1.f - charity_means_); }  // the want the vote sees
  int let_go() const { return let_go_; }                  // people let go after walking away from an offer
  // A world whose clock started again (2 November, found on the headset):
  // how many times the world's tick came behind the last one she lived
  // (Unity counts from 0 each run), and what she knew by world time moved
  // with it.
  int world_clock_restarts() const { return world_clock_restarts_; }
  static constexpr float kCharityBorn = 0.5f;    // a newborn's want
  static constexpr float kCharityRise = 0.003f;  // a tick awake: from nothing to full in about a minute
  static constexpr Tick kCharityHereTicks = 30;     // someone seen here this recently is as good as in view (a camera's blind spot)
  static constexpr Tick kCharityNearTicks = 150;    // someone seen here this recently is half the means at hand
  static constexpr Tick kCharityFindAfterTicks = 75;  // out of view this long (the sweep of her head has looked for them) before she goes to find someone
  static constexpr Tick kCharityFindTicks = 600;    // a person seen this recently is worth going to find
  // The share of the want a look is expected to meet: the chance it finds
  // someone to help. Small, so that a want in full adds about as much again
  // as curiosity to a look somewhere new, and the user's order of exploring
  // stands (something new first, then a room she has not seen, then the
  // known here): wonder at a new thing still comes first.
  static constexpr float kFindNextRoom = 0.06f;     // a room she has not been in
  static constexpr float kFindNewGround = 0.03f;    // somewhere she has not been, out of close range
  static constexpr float kFindHere = 0.f;           // ground she has looked over: nobody was there (someone who comes is seen)
  static constexpr float kFindPerson = 0.1f;        // where she last saw someone she knows
  // What fear for herself is worth against going to someone in serious need:
  // courage's discount, and charity's on top of it.
  float fear_discount_toward_help() const { return (1.f - 0.5f * virtues_.courage) * (1.f - 0.5f * virtues_.charity); }

  // Her feelings: the eight emotions now, the sparks and the mood (iteration 7).
  const Feelings& emotions() const { return feelings_; }
  // The mood period in her own ticks: 4,500 is 15 minutes at 5 ticks a second.
  void set_mood_ticks(Tick t) { feelings_.mood_ticks = (std::max<Tick>)(8, t); }
  // The mood in plain words: "glad", "wary", "calm".
  std::string mood_words() const;
  // Why the last choice was made, as causes: "desire and reason, over fear".
  const std::string& last_causes() const { return last_causes_; }
  const std::vector<std::string>& last_causes_for() const { return last_for_; }
  const std::vector<std::string>& last_causes_against() const { return last_against_; }
  // Habits: choices made often in the same place with good results. Strength
  // 0..1; at 0.5 and up it is a habit: it skips the thinking pause and settles
  // a close call before the coin, and it never outvotes the three voices.
  struct Habit {
    float strength = 0.f;
    Tick last_used = 0;
    int uses = 0;
    std::string phrase;  // the choice in words, for the journal and the readout
  };
  const std::map<std::string, Habit>& habits() const { return habits_; }
  float habit_strength(const std::string& key) const;
  std::string habit_key(const Intent& it) const;
  // A close call between two options whose habits are this strong: 0 or 1 if
  // a habit settles it (one is a habit, 0.5 or more, and clearly more worn
  // than the other), -1 if it is left to the coin.
  static int settle_close_call(float habit_a, float habit_b) {
    if ((std::max)(habit_a, habit_b) < 0.5f || std::fabs(habit_a - habit_b) <= 0.1f) return -1;
    return habit_b > habit_a ? 1 : 0;
  }

 private:
  // stages
  void recognize(const Observation& obs);
  void notice_body(const Observation& obs);
  void hear(const Observation& obs);
  void update_needs(const Observation& obs);
  void feel(const Observation& obs);
  void felt_fear_now();  // the fear the most feared thing in view stirs now
  void learn(const Observation& obs);
  Intent choose(const Observation& obs);
  // The knowledge ladder (iteration 8): what a look-up found becomes possible
  // truths, settled at once by anything she lived, else tried small.
  void read_web(const Observation& obs);

  // helpers
  float fear_estimate(const EntityRecord& e) const;
  // Fear carried by a thing's qualities, as a temperament with this threat feels it.
  float caution(const EntityRecord& e) const { return caution(e, personality_.threat); }
  float caution(const EntityRecord& e, float threat) const;
  // The fear a thing stirs at a given distance, and how far Tifa keeps from
  // it (0 when it does not trouble her): one notion of "too close", shared by
  // the way she walks and the urge to back away. Each takes the threat to
  // feel it with: hers, or another temperament's when options are weighed
  // again for drift.
  float felt_fear_at(const EntityRecord& e, float distance) const { return felt_fear_at(e, distance, personality_.threat); }
  float felt_fear_at(const EntityRecord& e, float distance, float threat) const;
  float berth_of(const EntityRecord& e) const { return berth_of(e, personality_.threat); }
  float berth_of(const EntityRecord& e, float threat) const;
  // The way from (x0,y0) to (x1,y1) passes inside a feared thing's berth:
  // which one (kNoEntity if the way is clear), and the point to go via instead.
  EntityId feared_on_the_way(float x0, float y0, float x1, float y1) const {
    return feared_on_the_way(x0, y0, x1, y1, personality_.threat);
  }
  EntityId feared_on_the_way(float x0, float y0, float x1, float y1, float threat) const;
  bool detour(float x0, float y0, float& x1, float& y1, EntityId around, const Observation& obs) const {
    return detour(x0, y0, x1, y1, around, obs, personality_.threat);
  }
  bool detour(float x0, float y0, float& x1, float& y1, EntityId around, const Observation& obs, float threat) const;
  Intent leg_toward(const Intent& goal, const Observation& obs, EntityId* around_out) const {
    return leg_toward(goal, obs, around_out, personality_.threat);
  }
  Intent leg_toward(const Intent& goal, const Observation& obs, EntityId* around_out, float threat) const;
  float warmth(const EntityRecord& e) const;  // how much Tifa likes being near this person
  Estimate estimate(const QualitySet& q, Act act, const EntityRecord* e) const {
    return estimate(q, act, e, personality_.match_threshold());
  }
  // With the likeness a memory needs to count (her S/N, or another temperament's).
  Estimate estimate(const QualitySet& q, Act act, const EntityRecord* e, float match_threshold) const;
  // What an act should do for her drives (the desire voice, before pain and effort).
  float drive_value(const Estimate& est, const Affect& a) const { return drive_value(est, a, weights_); }
  float drive_value(const Estimate& est, const Affect& a, const Weights& w) const;
  // Reason's say on an act: its share x how sure the prediction is x whether
  // the act will work (+1) or hurt or fail (-1). Silent with nothing to go on.
  float reason_for(const Estimate& est, const Intent& it, bool toward_help) const { return reason_for(est, it, toward_help, weights_); }
  float reason_for(const Estimate& est, const Intent& it, bool toward_help, const Weights& w) const;
  // A temperament to weigh options with: hers, or hers with one letter set to
  // the middle (drift asks how far each letter tipped a choice).
  struct Temperament {
    Personality p;
    Weights w;
  };
  // Where a look around might go this tick (six spots, drawn once).
  using Spots = std::vector<std::pair<float, float>>;
  Spots draw_explore_spots(const Observation& obs);
  // Every option open to her now, weighed by the three voices as this
  // temperament would weigh them. Changes nothing.
  std::vector<Candidate> weigh_options(const Observation& obs, const Temperament& t, const Spots& spots) const;
  // The vote on an option; without fear for herself (for courage) if asked.
  float vote(const Candidate& c, bool without_self_fear = false) const;
  // The causes of a choice: each voice's say for it or against it, set
  // against doing nothing; a coin or a habit names itself when it settled a
  // close call, and courage when it carried the choice.
  struct Causes {
    std::vector<std::string> pro, con;
    std::string text;
  };
  Causes causes_of(const Candidate& c, bool coin, bool habit, bool courage) const;
  std::string causes_in_words() const;
  // Feelings felt from the situation, each tick: fear by distance, worry for
  // someone in a bad state, affection for trusted people nearby.
  void update_feelings(const Observation& obs);
  void spark(int e, float amount);  // an event: scaled by her leaning toward that feeling
  // Habits: the choice under way is a candidate habit; its outcome, when it
  // ends, makes the habit stronger (good) or weaker (bad). Drift is judged on
  // the same outcome, and abandoned with it.
  void close_goal_habit();
  void abandon_goal_habit();
  // Drift (iteration 8).
  void derive_weights();
  // How far each letter tipped this pick: weighed again with that letter at
  // the middle (before the goal changes, so the weighing is as it was).
  void tip_choice(const Observation& obs, const Spots& spots, const Candidate& pick, float tips[4]) const;
  void shift_letter(int letter, float delta, const std::string& cause, bool trauma);
  void close_goal_drift();
  void trauma(float strength, const std::string& cause);
  std::string drift_context(const Intent& goal) const;
  // The knowledge ladder (iteration 8).
  void take_reading(const ReadItem& item);
  void judge_reading_by_lived(size_t index);
  void settle_readings(EntityId thing, bool hurt);
  void check_dreams(const Experience& lived);
  // The quiet warning untried readings give about touching a thing (0 = none),
  // and the site it comes from.
  float reading_warning(const EntityRecord& e, std::string* site = nullptr) const;
  // Something read about a thing, or said by someone whose word is set aside,
  // that she has not checked yet.
  bool unchecked_word_on(const EntityRecord& e) const;
  // The falsehood rule (iteration 8): something untrue sets a person's word
  // aside; a deed brings it back. Neither grows into ill will or warmth.
  void note_falsehood(EntityId person, const std::string& what);
  // A deed already told in its own journal line is written again only when
  // it brings their word back.
  void note_deed(EntityId person, const std::string& what, bool already_said = false);
  void review_their_promises();
  void fade_habits();
  bool goal_done(const Observation& obs) const;
  std::string situation_signature(const Observation& obs) const;
  Need* find_need(EntityId person, const std::string& state);
  Need* active_need(EntityId person);
  const Need* active_need(EntityId person) const;
  Need* request_of(EntityId person, const std::string& state);
  const Need* request_of(EntityId person, const std::string& state) const;
  void add_request(EntityId person, const std::string& state, float severity);
  const Visible* visible_of(EntityId id) const;
  const Visible* nearest_person(float within) const;
  void verify_lookalike(EntityRecord& e, const QualitySet& q, Tick t, float distance = 0.f);
  // Attention (iteration 10). A thing seen only from the corner of her eye:
  // one she knows is kept track of, anything else is a glimpse.
  // at_spot (iteration 15): the entry in this place's list it was taken for
  // by where it is, with everything she sees, or -1.
  void track_glimpse(const Observation& obs, int index, const std::vector<Quality>& rough, std::set<EntityId>& matched, int at_spot = -1);
  // What breaks in at once: someone in serious trouble or asking for help
  // right now, or something coming at her. A new one snaps her eyes to it
  // and sets aside what she was doing, with no credit or blame for it.
  void attend(const Observation& obs);
  // Where to look next, in order: an emergency, a person asking for help,
  // what she is doing, what reminds her of a focus, then by curiosity.
  void choose_gaze(const Observation& obs, Intent& intent);
  // Focus-gated recall: what she has in mind this tick, and what she recalls
  // of a known thing as it comes into focus (said, once a while per thing).
  void prime(const Observation& obs);
  // Acting without asking (iteration 11). How each thing in view is moving,
  // from tick to tick (or as the eyes say); the dangers that gives; and, if
  // one is seconds away, the smallest act that can work in time, chosen
  // before her options are weighed and outside the vote.
  void track_motion(const Observation& obs);
  void find_dangers(const Observation& obs);
  bool act_unasked(const Observation& obs, Intent& out);
  // A thing she knows to be dangerous to a person, not a guess: it hurt her,
  // someone whose word stands told her, or she read it and has not found
  // otherwise. A thing she only fears, an unchecked lookalike or a doubtful
  // sighting is never one.
  bool known_hazard(const EntityRecord& e, float* confidence, std::string* how) const;
  std::string danger_words(const Danger& d) const;  // "Jo is heading for the hot silver box"
  float severity_of(const std::string& state) const;
  std::string intent_phrase(const Intent& it, bool gerund) const;
  std::string feelings() const;
  void score_expectation(const Experience& outcome, const Observation& obs);

  // The expectation behind the last act, kept until its outcome is in.
  struct Expectation {
    bool active = false;
    Act act = Act::Wait;
    EntityId target = kNoEntity;
    float d_pain = 0.f;       // what Tifa expected all told (memory, guess and fear)
    float memory_pain = 0.f;  // what memory alone said: the sources answer for this
    float guess_pain = 0.f;   // the raw guess: the slow learner answers for this
    std::vector<int> sources;
    bool guessed = false;
    bool held = false;  // a real expectation (memory, a guess, or fear), not just "let's see"
  };
  Expectation expecting_;

  // Other people's promises to her (iteration 8): "I will come back" is kept
  // when they come back after going, "I will plug you in" when they do. A
  // broken one is a falsehood; a kept one is a deed.
  struct TheirPromise {
    EntityId person = kNoEntity;
    std::string kind;  // "come back" or "plug in"
    Tick made = 0, due = 0;
    bool left = false;  // come back: they have gone out of sight since
  };
  std::vector<TheirPromise> their_promises_;
  // Questions she asked about things, waiting for an answer (iteration 8).
  struct Question {
    EntityId to = kNoEntity, about = kNoEntity;
    Tick when = 0;
  };
  std::vector<Question> questions_;
  Tick answer_ticks_ = kAnswerTicks, doubt_ticks_ = kDoubtTicks;  // 24 November: her wait for an answer, by the body's word
  int voice_holds_ = 0;
  std::set<std::pair<EntityId, EntityId>> asked_about_;  // (person, thing): asked once
  std::map<EntityId, Tick> asked_help_of_;  // she asked them for help: being moved by them is help until then
  std::set<EntityId> looked_up_;            // things she has looked up online
  std::string world_ = "sim";               // the world of this tick, stamped on what she lives

  // Tifa's own word. "Not now" is answered with a promise to come back and
  // ask again; the promise is kept by coming back, moot if the need goes
  // away first (or they are gone when she returns), broken if she never goes
  // back while they still need her. The tally is a readout like any other.
  struct Promise {
    EntityId person = kNoEntity;
    std::string state;  // the need it was made about
    Tick made = 0, due = 0;
  };
  std::vector<Promise> promises_;
  int promises_kept_ = 0, promises_broken_ = 0, promises_moot_ = 0;
  Promise* promise_to(EntityId person, const std::string& state);
  const Promise* promise_to(EntityId person, const std::string& state) const;
  void settle_promise(size_t index, const std::string& outcome, const std::string& why);
  void review_promises();

  // The rescue order, applied only when two or more people need help at once.
  struct RescueCase {
    EntityId person = kNoEntity;
    std::string state;
    float severity = 0.f, distance = 0.f, travel = 0.f, deadline = 1e9f;
    bool reachable = true, child = false, female = false, male = false, asked = false;
    bool silent = false;  // offered to more than once and never answered
  };
  int rescue_before(const RescueCase& a, const RescueCase& b, std::string& reason);
  void update_rescue_focus(const Observation& obs);

  std::mt19937_64 rng_;
  // The last coin's verdict between two things (iteration 9): it stands
  // between the same two until she moves on to something else.
  EntityId coin_won_ = kNoEntity, coin_lost_ = kNoEntity;
  Personality personality_;  // drifts (iteration 8); born_ is where it started
  Personality born_;
  const Virtues virtues_;
  Weights weights_;
  ReflexConfig reflex_cfg_;
  ReflexState reflex_ = ReflexState::Normal;
  CollisionMemo collision_;

  Memory mem_;
  Affect affect_;
  Affect prev_affect_;
  Journal journal_;
  Feelings feelings_;

  // Feelings at work (iteration 7).
  std::map<EntityId, Tick> surprised_at_;  // when a thing appeared, moved or went missing: wonder looks closer
  std::set<EntityId> owe_apology_;         // people she broke her word to: "I am sorry" when next in earshot
  EntityId guilt_toward_ = kNoEntity;      // the last person she broke her word to: guilt draws her back
  bool asked_for_help_stuck_ = false;      // frustration's words, said once until it settles
  std::set<std::string> said_coming_;      // "afraid, but coming", said once per person and need
  std::map<EntityId, Tick> room_until_;    // sent away: no going back to be near them until then (or until they call)

  // Why the last choice was made.
  std::string last_causes_;
  std::vector<std::string> last_for_, last_against_;

  // Belief, values, lifestyle and focuses (iteration 9).
  void choose_lifestyle(bool again);  // from the lives her values allow, by fit, a coin on a tie
  void reconsider_lifestyle();        // in sleep: only if drift has changed her
  void apply_lifestyle_tunings();     // how fast her feelings settle
  // How strongly a focus is lit by a thing: 1 for one of its cues in the file
  // (on what she sees of it now, or remembers of it), else the strongest cue
  // she has learned for it, up to 0.6.
  float focus_light(const Focus& f, const EntityRecord& e, const std::vector<Quality>* seen) const;
  // A person she has a history with (benevolence), or a stranger (universalism).
  bool known_person(const EntityRecord& e) const;
  void note_focuses(const Observation& obs);  // "the black box has my attention: how things work", once per focus and thing
  void learn_cues();                          // at the close of a goal on a lit thing
  void share_findings(const Observation& obs);  // a sharing focus: tell people what she found out
  std::uint64_t seed_ = 0;
  bool has_worldview_ = false;
  Worldview worldview_;
  Belief belief_;
  std::string belief_how_;     // "rolled at birth" or "given"
  Values values_;
  int lifestyle_ = -1;         // which of worldview_.lifestyles, -1 for none
  std::string lifestyle_how_;  // "chose", "a coin" or "set by hand"
  Personality lifestyle_with_; // her temperament when she chose it
  std::map<std::pair<std::string, QualityId>, float> cue_strength_;
  std::set<std::pair<std::string, EntityId>> focus_noted_;  // (focus, thing): said once
  std::set<std::pair<EntityId, EntityId>> shared_;          // (person, thing): what she found, told once
  std::map<EntityId, Tick> shared_at_;
  std::string goal_focus_;     // the focus that lifted the goal under way, if any
  EntityId goal_focus_thing_ = kNoEntity;

  // Habits.
  std::map<std::string, Habit> habits_;
  std::string goal_habit_;            // the habit the goal under way would strengthen
  std::string goal_habit_phrase_;
  float goal_habit_reward_ = 0.f;     // what the goal has brought so far
  bool goal_habit_open_ = false;
  std::string habit_thought_sig_;     // the situation a habit last spared a thinking pause in
  Tick habits_faded_at_ = 0;          // her own clock at the last sleep's fading: unused since then fades next

  // Drift (iteration 8).
  bool drift_on_ = true;
  std::vector<DriftStep> drift_log_;
  std::map<std::pair<int, std::string>, float> drift_causes_;  // (letter, cause): how far it has moved her, signed
  float drift_logged_[5] = {};  // each letter where the journal last left it
  float goal_tip_[4] = {};      // how far each letter tipped the goal under way
  bool goal_open_ = false;      // the goal under way will be judged for drift when it ends
  float goal_reward_ = 0.f;
  bool goal_hurt_ = false;
  std::string goal_context_;    // "exploring", "with Jo": where the good times were

  std::vector<Visible> visible_;
  // Attention (iteration 10).
  std::vector<Glimpse> glimpses_, prev_glimpses_;
  std::map<EntityId, Tick> looked_at_;  // her clock when each thing was last seen clearly
  std::set<std::string> emergencies_;   // what is breaking in now ("person 3", "coming 5", "glimpse 4,7")
  bool interrupt_now_ = false;          // something broke in this tick: choose afresh
  bool has_interrupted_ = false;        // a goal set aside by an emergency, to go back to
  Intent interrupted_;
  std::string interrupted_phrase_;
  bool resume_check_ = false;           // the emergency is over: look at going back to it
  int resumed_ = 0;                     // went back to what was set aside, said or not
  // A free look (nothing more pressing): where, at what, and since when.
  bool gaze_free_ = false;
  EntityId gaze_at_ = kNoEntity;
  float gaze_x_ = 0.f, gaze_y_ = 0.f;
  Tick gaze_since_ = 0;
  // Looking about while she waits, with a camera (iteration 14): when each
  // side of her was last in the camera's view (eight sides, by the floor's
  // directions), and the look she holds.
  static constexpr int kLookAboutSides = 8;
  static constexpr Tick kLookAboutTicks = 10;  // a side seen this lately (2 seconds) needs no look
  static constexpr Tick kLookAboutHold = 2;    // each look about is held this long
  std::array<Tick, kLookAboutSides> side_seen_{};
  // A look round on coming into a room (iteration 15, my reading, built): with
  // a camera, the four quarters of the room she came into (ahead, left,
  // behind, right of where she faced coming in), one look each, held a
  // moment, before her eyes are free for anything else below an emergency,
  // someone in trouble, a voice or a danger. So everyone in the room is
  // someone she knows is there. How many quarters are left to see, which way
  // she faced coming in, and how many rooms she has looked round so far.
  int room_look_left_ = 0;
  float room_look_head_ = 0.f;
  Tick room_look_until_ = -1;
  int room_looks_ = 0;
  Tick look_about_until_ = -1;
  float look_about_x_ = 0.f, look_about_y_ = 0.f;
  int looked_about_ = 0;
  void note_sides_seen(const Observation& obs);
  int stalest_side(Tick seen_before) const;
  bool near_danger(float x, float y) const;  // iteration 14  // -1: every side seen since then
  std::set<std::pair<int, int>> eyed_glimpses_;  // glimpses already said to catch her eye (rounded place)
  std::map<std::pair<int, int>, int> doubtful_looks_;  // looks at someone whose face she could not make out, by place
  std::set<EntityId> gone_;  // things she went to check on and did not find where they were: not checked on again until seen
  // Words from someone she has not looked at yet: kept a moment while she turns to see who.
  struct PendingWord {
    Heard heard;
    int tries = 0;
    bool call = false;  // Quest 20: someone calling her from where she can see nobody, gone to see about
    bool ask = false;   // q45g: the call is an ask (a need in their words), gone to see about as a call is
    Tick since = 0;     // her clock when she set out to see who called
    std::string key;    // the call's key, as the novelty has it
    bool fresh = false;  // Quest 28: heard this tick
    std::vector<EntityId> not_them;  // Quest 28: people she saw standing away from where it came from, as it came: they did not say it
  };
  std::vector<PendingWord> pending_words_;
  // Focus-gated recall (iteration 10).
  std::set<EntityId> primed_, prev_primed_;
  std::vector<std::pair<EntityId, Tick>> working_;  // last in focus, newest first
  int working_size_ = 4;
  Tick working_ticks_ = 25;
  std::map<EntityId, Tick> recalled_at_;  // when she last said what she recalls of a thing
  bool focusing_eyes_ = false;            // her eyes have shown her something roughly: they focus
  mutable std::int64_t searches_ = 0;     // memory searches, all told
  std::int64_t searches_weighed_ = 0;     // those made weighing her options
  // Acting without asking (iteration 11).
  struct Motion {
    float x = 0.f, y = 0.f;
    Tick t = -1;  // world time it was last placed
    float vx = 0.f, vy = 0.f;
    bool known = false;
    Tick moved_at = -1;  // world time it was seen a step or more from where it was last seen (iteration 14)
    Tick stepped_at = -1;  // world time a step of its was last seen (iteration 15): within 3 ticks of the sighting before
    Steps steps;         // the latest steps she saw it take (iteration 15)
    int steady = 0;      // how many of the latest agree with the motion they add up to (Steps::proven)
    bool trusted = false;  // and one at least of those is a step the eyes could not have made
    float pvx = 0.f, pvy = 0.f;  // the motion they agree on (units a tick); what proven_motion gives
    float turn = 0.f;      // how far her head had turned the tick she last saw it, degrees, + to the left
    bool cut = false;      // and whether only part of it was in view then
    bool move_counted = false;  // this motion counted on its record as a move (Quest 7): once an episode
  };
  // Her head's turn this tick (iteration 15), degrees, + to the left; 0 when
  // the body does not say which way it faces.
  float head_turn_ = 0.f;
  float head_dx_ = 1.f, head_dy_ = 0.f;
  bool head_known_ = false;
  // Whether a step from (px, py) to (nx, ny), the head having turned turn_then
  // the tick of the first sighting and head_turn_ now, is one her own turn
  // could have made of a still thing (see Steps).
  bool turn_could_make(float px, float py, float nx, float ny, float turn_then, const Observation& obs) const;
  // Whether a step from (px, py) to (nx, ny) is one to trust: not to or from
  // a sighting only part of which was in view (cut), not one her own turn
  // could have made of a still thing (turn_could_make), and, for a step
  // below the noise (a thing standing still, or stopped), one seen with her
  // head still enough (less than kStillTurn of turn) that the eyes could not
  // have lagged it into looking still.
  bool step_trusted(float px, float py, float nx, float ny, float turn_then, bool cut, const Observation& obs) const;
  float lag_slip(EntityId id, float sx, float sy, const Observation& obs) const;  // how far the eyes' lag could put a thing from its spot
  std::map<EntityId, Motion> motion_;
  // How a thing moves, when the evidence is in (iteration 15): the motion
  // the latest steps she saw it take add up to, if at least `need` of them
  // agree with it (Steps::proven) and one is a step the eyes could not have
  // made, else false (and no motion): a thing coming at someone needs
  // kComingSteps, a person heading somewhere kHeadingSteps. The eyes'
  // velocity, when they give one, says where it will be next (Motion::vx);
  // the proof is her own sightings.
  bool proven_motion(EntityId id, int need, float& vx, float& vy) const;
  std::vector<Danger> dangers_;
  std::set<std::string> prev_danger_keys_;
  Tick prev_danger_t_ = -1;  // the world tick those were seen: a danger holds only from the tick before
  std::vector<Area> drops_;  // the drops the body's map gives this tick
  struct DangerCase {
    EntityId person = kNoEntity;
    std::string about;        // the danger in words, for the line when it is over
    std::string state_then;   // the person's state when it began: hurt by it only if worse now
    bool begun = false;
    Tick word_at = -1;        // her clock when she warned them
    int rung = -1;            // the highest rung used so far
    float qx = 0.f, qy = 0.f; // where she stands in the way
    bool has_q = false;
    bool said_cannot = false, said_words_only = false;
    bool going = false;       // on her way to the thing, to move it (iteration 14)
    bool word_went = false;   // the word went with her body (iteration 15, the ladder): no waiting on it
  };
  std::map<std::string, DangerCase> danger_cases_;
  struct UnaskedAct {
    EntityId person = kNoEntity;
    std::string circumstance;
    Tick at = 0;  // her clock
  };
  std::vector<UnaskedAct> recent_unasked_;  // her body in the way or a thing moved, for a "don't" afterwards
  std::set<std::pair<EntityId, std::string>> words_only_;  // (person, circumstance): they did not want it; words only (saved)
  int unasked_[3] = {};
  EntityId unasked_thing_ = kNoEntity;  // the thing she is going to, or moving, out of someone's way this tick (iteration 14)
  bool unasked_look_ = false;           // and it is within her reach out of view: a look at it first
  Tick word_wait_ = 1;
  bool acting_unasked_ = true;
  std::string danger_set_;  // the people the rescue order last ordered for dangers
  // Hearing (iteration 12).
  std::vector<Doubt> doubts_;
  int hearing_[4] = {};  // asked back, confirmed, let go, doubtful stops obeyed (saved)
  // The sweep of her head (iteration 12): people last seen on the move, where
  // and how fast, in world time; and when she last glanced at each.
  struct Mover {
    float x = 0.f, y = 0.f, vx = 0.f, vy = 0.f;
    Tick t = -1;
    Tick glanced = -1;  // her clock
    int lost = 0;       // glances in a row that found nobody where they should be (iteration 14): the next swings wider
  };
  std::map<EntityId, Mover> movers_;
  std::map<EntityId, Tick> shoulder_glanced_;  // her clock when she last glanced over her shoulder at each person
  int head_sweeps_ = 0;
  int second_looks_ = 0;
  bool head_sweep_ = true;
  bool look_back_ = false;
  int looks_back_ = 0;
  Tick looked_back_at_ = -1000;  // her clock when she last looked back on getting somewhere
  std::set<EntityId> said_eye_on_;  // "keeping an eye on them", said once per person per while
  // What may be coming at someone, or her, not proven yet (iteration 15): the
  // soonest, from find_dangers and the glimpses; her eyes go there.
  bool watch_ = false;
  EntityId watch_thing_ = kNoEntity;  // none: a glimpse of something she does not know
  EntityId watch_person_ = kNoEntity; // whom it may be coming at; none: her
  float watch_x_ = 0.f, watch_y_ = 0.f, watch_ttc_ = 0.f;
  std::string watch_whom_;             // whom it may be coming at, for the journal
  std::set<std::string> said_watching_;  // said once per thing while it lasts
  int watches_ = 0;
  // A voice from where nobody can be seen (iteration 15): looked for as a
  // sound is (notice_novelty), its words kept meanwhile. How long the words
  // are kept, and how many voices she has gone to look for.
  static constexpr int kVoiceKeepTicks = 25;
  std::vector<Sound> voice_sounds_;
  int voices_looked_for_ = 0;
  int voices_attributed_ = 0;
  // Quest 20: calls from where she can see nobody, and following until released.
  bool calls_answered_ = true;
  int calls_heard_ = 0, calls_found_ = 0, calls_nobody_ = 0;
  bool asks_unseen_kept_ = true;  // q45g
  int asks_heard_unseen_ = 0, asks_found_ = 0;
  std::set<std::string> calls_done_;  // calls whose spot she has been to and seen, with nobody there
  std::map<std::string, EntityId> calls_taken_;  // q35b: calls whose words were taken as those of someone she saw calling her
  std::set<std::string> calls_unreached_;        // q35b: calls whose spot she could not get to (and said so)
  int calls_looked_round_ = 0, calls_cannot_ = 0;
  bool call_bumped_ = false;  // q35b: the walk to a call's spot was stopped by something this tick
  bool is_call(const std::string& raw, const std::string& word) const;
  bool call_walk() const;  // q35b: her goal is the walk to the spot of the call she is seeing to
  bool call_act(const Observation& obs, std::vector<Candidate>& cands, bool someone_needs_me, Intent& out);
  // Quest 21: someone's need (set_needs_answered).
  bool needs_answered_ = true;
  struct NeedLead {
    EntityId who = kNoEntity;
    NeedSaid need;
    EntityId thing = kNoEntity;   // the thing she takes them to; none: looking for one
    std::string kind;             // what she calls it
    std::set<std::string> kinds;  // the kinds that fit (looking: a thing she calls so, seen, is the one)
    std::set<EntityId> tried;     // things turned down, or not where she saw them, this time
    bool led = false;             // the thing is elsewhere: she leads them to it; else she goes to it and shows it
    Tick since = 0, seen_at = 0;
    float x = 0.f, y = 0.f;       // where she last saw (or heard) them
    Tick wait_since = -1;         // waiting for them since
    bool called = false;          // "..., this way." said, this wait
    bool back_said = false;       // gone back for them, this wait
    bool yield_said = false;
    bool shown = false;           // "Here is ..." said
    Tick shown_at = -1;
    Tick look_until = -1;         // looking for one, till then
    float best = 1e9f;            // the nearest she has got to the thing, and when
    Tick best_at = 0;
    std::vector<std::pair<float, float>> trail;  // where she has walked, newest last: they would be behind her on it
    // Quest 22: bringing it to them (`stage` 0 going for it, 1 carrying it to them, 2 set down by them; `tries` of
    // her hand), or putting the light on for them (`light`: the switch, `light_at` when she worked it).
    bool bring = false;
    int stage = 0, tries = 0;
    EntityId light = kNoEntity;
    Tick light_at = -1;
    float light_was = 1.f;
    std::set<EntityId> switches_tried;
    // q37: the light where they were when they said so, as she stood by them (-1: she was not by them); the room
    // whose switch she wants (set at the first pick); no switch known there: looking for one by its doorways, as the
    // switches she has seen were (`look_door` the doorway she is going to, `at_door_since` since when she is there).
    float light_there = -1.f;
    PlaceId light_room = -1;
    bool look_switch = false;
    std::set<int> doors_looked;
    int look_door = -1;
    Tick at_door_since = -1;
  };
  NeedLead lead_;
  int needs_heard_ = 0, needs_shown_ = 0, needs_led_ = 0, needs_thanked_ = 0, needs_turned_down_ = 0, needs_unknown_ = 0, needs_looked_ = 0,
      needs_found_looking_ = 0, needs_elsewhere_ = 0, needs_lost_ = 0;
  bool lead_gaze_ = false;  // her eyes on whom she takes, or where she last saw them
  float lead_gx_ = 0.f, lead_gy_ = 0.f;
  EntityId lead_gid_ = kNoEntity;
  void hear_need(EntityId who, const NeedSaid& need, const Observation& obs);
  bool lead_answer(EntityId who, const std::string& word, const Observation& obs);
  int pick_for_need(const Observation& obs, std::string& line, bool again);  // 0 a thing, 1 looking, 2 nothing, 3 another floor only
  bool known_missing(EntityId id) const;
  void settle_use(EntityId thing, bool right);
  void end_lead(const std::string& line, int why);  // why: 0 thanked, 1 lost them, 2 her battery, 3 their word, 4 nothing more to do
  bool lead_act(const Observation& obs, const std::vector<Candidate>& cands, bool someone_needs_me, Intent& out);
  // Quest 22.
  bool hands_ = true;
  EntityId holding_ = kNoEntity, grasping_ = kNoEntity, worked_ = kNoEntity;
  Tick grasp_at_ = -1, worked_at_ = -1;
  float worked_light_ = 1.f;
  bool trying_ = false, put_back_ = false;  // the switch worked is a try; it is to go back as it was
  EntityId back_id_ = kNoEntity, try_target_ = kNoEntity;
  bool way_gaze_ = false;  // her eyes on where her body's way is blocked, this tick
  float way_gx_ = 0.f, way_gy_ = 0.f;
  std::string worked_state_;
  int needs_brought_ = 0, brought_ = 0, bring_gave_up_ = 0, grasps_tried_ = 0, grasps_failed_ = 0, doors_opened_ = 0, doors_learned_ = 0,
      switches_tried_ = 0, switches_learned_ = 0, lights_put_on_ = 0, set_down_ = 0;
  bool limbs_known_ = false, can_hold_ = false;
  // q37: a handle felt for in a doorway where she has no record of the door: what she sees open there after is it;
  // a shut door seen ahead on her way, which she goes to open (and doors she could not get to, left till then); a
  // shut door in her way with her hand full: the thing set down, the door first.
  bool worked_way_ = false;
  float worked_wx_ = 0.f, worked_wy_ = 0.f;
  EntityId door_go_ = kNoEntity, door_first_ = kNoEntity;
  Tick door_go_since_ = -1, door_first_since_ = -1;
  std::map<EntityId, Tick> door_skip_;
  int doors_ahead_ = 0;
  // q37b: within arm's reach the eyes alone judge a thing gone from its spot, and they miss a thing a frame now and
  // then: its spot in clear view without it two ticks running (`gone_look_` the thing, `gone_look_at_` the last tick).
  EntityId gone_look_ = kNoEntity;
  Tick gone_look_at_ = -1;
  int gone_looks_ = 0;
  bool gone_from(const Observation& obs, EntityId id, float x, float y);  // not where she saw it, by the eyes' rule (Quest 7)
  bool switches_by_doorways() const;  // the switches she has seen were each by a doorway
  void take_hand(const Observation& obs);               // what her hand and eyes say of her last grasp or handle
  bool can_bring(EntityId id, std::string* why = nullptr) const;
  bool bring_act(const Observation& obs, Intent& out);
  int pick_switch(const Observation& obs, std::string& line);  // 0 a switch to put the light on with, -1 none
  bool light_act(const Observation& obs, Intent& out);
  void states_override(const Observation& obs, Intent& intent);  // a shut door in her way; a switch to try; a thing left in her hand
  Intent work(const Visible& v, const std::string& say) const;  // her hand to a thing's handle or switch
  bool follow_holds_ = true;
  struct Follow {
    EntityId who = kNoEntity;
    Tick since = 0;           // her clock when it began
    Tick seen_at = 0;         // when she last saw them (or heard them, where she could not see them)
    float x = 0.f, y = 0.f;   // where
    float vx = 0.f, vy = 0.f;  // the way they were going then, a tick (0 when not known)
    bool out_said = false;    // "out of my sight" said for this time out of it
    bool yield_said = false;  // "can wait" said for this time something came first
    float ahead = 0.f;        // metres on their way beyond where she guessed, after rounds of looks there
    unsigned doors_tried = 0;  // the doorways of her room looked through for them, this time out of sight (a bit each)
    bool called = false;      // "where are you?" said, this time out of sight
    int look_step = 0;        // looking about for them where they went
    Tick look_until = 0;
    float look_x = 0.f, look_y = 0.f;
    float look_base = 0.f;    // the way a round of looks starts from (radians)
  };
  Follow follow_;
  int follows_ = 0, follows_released_ = 0, follows_lost_ = 0, follows_refused_ = 0;
  bool follow_acted_ = false;  // this tick's act was the follow's (doing as asked: not learned from)
  bool follow_gaze_ = false;   // her eyes on whom she follows, or where they went
  float follow_gx_ = 0.f, follow_gy_ = 0.f;
  EntityId follow_gid_ = kNoEntity;
  bool follow_word_stands(EntityId person) const;
  void end_follow(const std::string& line, int why);  // why: 0 their word, 1 lost them, 2 her battery
  bool follow_act(const Observation& obs, const std::vector<Candidate>& cands, bool someone_needs_me, Intent& out);
  // Second thoughts settled (iteration 12).
  std::map<EntityId, int> backed_off_;       // times she went up to a thing and turned away without touching it
  std::map<EntityId, Tick> leave_be_until_;  // left be until then
  Tick still_since_ = -1;       // since when the body has not moved while asked to (iteration 15.1)
  std::vector<std::pair<float, float>> nowhere_track_;  // where she has been, the last kNowhereTicks ticks on her way (Quest 7)
  EntityId nowhere_round_ = kNoEntity;                  // the feared thing she went round on that way, if any
  std::map<EntityId, Tick> no_way_round_;               // feared things going round which got her nowhere, and until when that stands
  // q40: stairs she leaves be a while, by where they are (a walk to them got her nowhere): every record of stairs
  // within kSameStairs of the spot on that floor, those she makes later too; and a floor's walks to its stairs that got
  // her nowhere since she was last off it.
  struct StairsBe {
    int floor = 0;
    float x = 0.f, y = 0.f;
    Tick until = 0;
  };
  std::vector<StairsBe> stairs_be_;
  // Quest 26: people she cannot get to, and spots she gets nowhere toward.
  bool call_out_ = true;
  std::map<EntityId, int> person_be_;  // how many times it has come to this with each (the wait itself is leave_be_until_)
  std::map<EntityId, float> person_reach_;  // how near the walk that failed wanted to bring her: "by them" is that near
  int people_let_be_ = 0, people_called_to_ = 0;
  std::string leave_person_be(EntityId id, const Observation& obs);  // the call, the wait; returns the end of her journal's line
  bool spots_be_on_ = true;
  struct SpotBe {
    int floor = 0;
    float x = 0.f, y = 0.f;
    Tick until = 0;
    int times = 0;
    bool there = false;  // she stood at it when she gave up: standing there ends nothing
  };
  std::vector<SpotBe> spots_be_;
  int spots_let_be_ = 0;
  // Quest 27 (see the public part).
  bool things_known_again_ = true, faces_kept_on_ = true, strangers_fade_ = true, nos_kept_ = true, things_wait_longer_ = true, doors_kept_ = true;
  int faces_kept_ = 0, strangers_faded_ = 0, nos_heeded_ = 0, things_let_be_ = 0, doors_kept_count_ = 0;
  EntityId door_kept_for_ = kNoEntity;  // the door she last kept to out of her sight (one count, one line, a set-out)
  size_t journal_restored_ = 0;
  // Quest 28 (see the public part).
  bool needs_wait_ = true, voices_by_spot_ = true, answers_latest_ = true, leads_steady_ = true, still_things_ = true, read_names_doubted_ = true;
  int needs_kept_crowd_ = 0, voices_unseen_ = 0, answers_to_showing_ = 0, things_made_still_ = 0, read_names_doubted_count_ = 0;
  bool someone_else_at(EntityId who, float x, float y) const;  // a person she sees, not `who`, within kStandInStep of (x, y)
  int seen_moves(const EntityRecord& e) const { return still_things_ && !e.person ? (std::max)(0, e.moves - e.missed) : e.moves; }
  std::map<EntityId, int> thing_be_;  // how many times each thing she could not get to has been let be (the wait itself is leave_be_until_)
  std::map<std::pair<EntityId, std::string>, std::set<EntityId>> nos_;  // by person and what the need is for: the things they said no to
  std::string leave_thing_be(EntityId id, const char* first, bool round);  // the wait; returns the end of her journal's line
  int fade_strangers(const char* when);
  static std::string need_key(const NeedSaid& n) { return n.kind.empty() ? n.about : "k:" + n.kind; }
  bool presses(const Need& n) const;  // a serious need, open, of someone she is not leaving be: "someone needs me"
  std::map<int, int> stairs_nowhere_;
  bool stairs_let_be(const EntityRecord& e) const;
  float still_x_ = 0.f, still_y_ = 0.f;
  bool stuck_done_ = false;     // this tick: the goal counts as got there, as close as she can get
  std::map<EntityId, std::pair<float, Tick>> as_close_;  // how close the body got her to a thing, and until when that counts as there
  // As close as the body gets her to a thing (iteration 15.1): within that
  // of it she has got there, and going to it is nothing to choose.
  bool as_close_as_she_gets(EntityId id, float d) const {
    auto it = as_close_.find(id);
    return it != as_close_.end() && clock_ < it->second.second && d <= it->second.first;
  }
  int stuck_ = 0;               // times the body did not get her to a thing
  // Quest 12: reaches for a thing that met nothing (this run; not saved).
  struct Miss {
    int n = 0;       // reaches that met nothing, not yet concluded on
    Tick last = -1;  // her clock at the last of them
    int rounds = 0;  // times she concluded her hand does not reach it
  };
  std::map<EntityId, Miss> miss_;
  std::set<EntityId> out_of_reach_;  // twice concluded: let be for this run
  int missed_ = 0;
  // Quest 13: her body sense (this run; none of it is saved).
  bool body_sense_ = true;
  Limbs limbs_;  // what the body said it feels, this tick
  // How deep a thing's middle lies behind its nearest surface, as her eyes
  // last measured both.
  std::map<EntityId, float> face_depth_;
  // What a reach that met nothing told her: from (x, y) her hand got `out`
  // toward the thing and nothing was there.
  struct Beyond {
    float x = 0.f, y = 0.f, out = 0.f;
    Tick at = 0;
    bool met = false;   // her hand met the thing there (else: it met nothing, and the thing is further)
    float lean = 0.f;   // met: the lean that got her hand there
  };
  std::map<EntityId, Beyond> beyond_;
  int leans_ = 0, fell_short_ = 0;
  int steps_off_ = 0;  // Quest 15
  EntityId step_off_thing_ = kNoEntity;  // the thing she is stepping off, to push it from beside it
  Tick step_off_until_ = -1;             // her eyes stay on it until then (her own clock)
  std::set<std::string> faults_said_;  // the faults she has spoken of, until they clear
  // Quest 14: what her hand felt, this tick; her pushes (this run), what
  // she expected of the one under way, and the things in motion by her own
  // doing, until when.
  bool touch_sense_ = true;
  Felt felt_;
  // Quest 16: the study. Whether a reader is there (the body's word, this
  // tick), the picture out with the reader and when it went (in sleep
  // ticks), the things left for another night, and the counts of this run.
  bool study_ = true;
  float name_share_ = kNameShare;
  int who_spoke_ticks_ = kWhoSpokeTicks;
  bool reader_here_ = false;
  struct StudyUnderWay {
    EntityId thing = kNoEntity;
    std::string picture;
    Tick asked = 0;
  };
  StudyUnderWay study_now_;
  std::set<EntityId> study_left_;
  int study_unanswered_ = 0, studied_this_sleep_ = 0;
  bool study_no_web_said_ = false;
  int pictures_ = 0, studies_ = 0, studies_answered_ = 0, names_read_ = 0, names_told_ = 0, names_let_go_ = 0;
  int read_guesses_ = 0, read_guesses_right_ = 0;
  void note_pictures(const Observation& obs);                // a picture the eyes kept goes on the thing's record
  void wish_picture(const Observation& obs, Intent& intent);  // a wish for a picture of the thing her eyes are on, close
  Intent study_in_sleep(const Observation& obs);             // asleep: the next picture to the reader, or waiting for its answer
  EntityId next_to_study() const;                            // the newest picture not yet studied
  void take_study(const std::vector<ReadItem>& pages);       // the reader's answer: the name by the sites' vote, the pages filed by kind
  void file_kind_page(const ReadItem& page);                 // what one page says of a kind: possible truths
  void judge_kind_by_lived(const std::string& kind);         // all she read of a kind against what she lived of the things she calls that
  // A push's outcome against what she read of the thing's kind; `before`: a push made before she read it.
  void settle_kind_push(EntityId thing, int did, bool firm, bool before);
  void let_name_go(EntityId thing, const std::string& why);  // a read name that did not hold: the thing is unnamed again, its picture studied once more
  bool name_stands(const EntityRecord& e) const { return e.called_confirmed || e.called_tried || e.called_from == kNamedTold; }
  // q45f: a person's word that it is what she calls it: a name told, a read name a person confirmed, or a thanks for
  // the thing when she called it so. Her own proof (a study, her eyes, a push that held) is not a person's word.
  bool name_by_person(const EntityRecord& e) const {
    return !e.called.empty() && (e.called_from == kNamedTold || (e.called_confirmed && e.called_by != kNoEntity) || e.thanked_as == e.called);
  }
  bool name_is_advised(const EntityRecord& e) const { return e.called_from == kNamedAdvised || e.called_from == kNamedLike; }  // Quest 19: her advisor's word, or its look
  // Against a thing that hurt her where the pages say such things are safe,
  // a second study is not enough to make a name stand: a person's word is,
  // or a warning read of the kind that came true on the thing.
  bool name_stands_against_harm(const EntityRecord& e) const {
    return e.called_tried || e.called_from == kNamedTold || (e.called_confirmed && e.called_by != kNoEntity);
  }
  PushGuess read_push_guess(const EntityRecord& e) const;    // what she read a push does to things of its kind
  // Quest 19: her advisor. Whether one is there and in reach (the body's
  // word, this tick), the question out and when it went, the thing she
  // waits at and since when, the question to ride on this tick's intent,
  // the mundane things she means to go back to, and the counts of this run.
  bool understanding_ = true;
  bool advisor_here_ = false, advisor_on_ = false;
  bool wait_first_ = true;
  int linger_ticks_ = kLingerTicks, ask_wait_ticks_ = kAskWaitTicks;
  struct AskUnderWay {
    EntityId thing = kNoEntity;
    std::string handle;
    Tick at = 0;
    bool by_look = false;  // about a thing she takes for something by its look: a guess, which gives way to a question about a thing she has nothing on
  };
  AskUnderWay ask_now_;
  Intent ask_out_;                      // only its ask fields are used: the question to send this tick
  // Quest 23: her advisor's slow lane.
  bool slow_lane_ = true;
  int lane_ = 0;                        // how many questions the body's advisor holds at once, by its word this tick (0: one at a time)
  std::vector<AskUnderWay> asks_out_;   // her questions out, the oldest first (with a lane ask_now_ stays empty)
  Tick lane_front_at_ = 0;              // since when the oldest has been the one her advisor is at
  int asks_queued_ = 0, asks_from_memory_ = 0, lane_most_ = 0, lane_was_full_ = 0;
  std::string say_name_;                // the name she had for the thing a question has ended about (say_where_it_stands names it)
  bool asked_out(EntityId id) const;    // a question about it is out
  bool lane_has_room() const { return static_cast<int>(asks_out_.size()) < lane_; }
  void note_asked(EntityId id, const std::string& handle, bool by_look);  // a question has gone out: the one out, or the lane's last
  void ask_unanswered(const AskUnderWay& ask);                            // a question out longer than she gives one
  bool ask_from_memory(const Observation& obs);  // awake, the lane empty: the mundane thing she saw last, from what she remembers of it
  EntityId linger_thing_ = kNoEntity;
  Tick linger_from_ = 0;
  int linger_for_ = 0;
  bool linger_held_ = false;            // she has stood waiting at it at least a tick
  bool linger_to_ask_ = false;          // her advisor is busy with another question of hers: she waits at the thing for her turn to ask
  std::set<EntityId> to_understand_;    // mundane things she is going back to, to ask about
  std::map<EntityId, Tick> back_since_; // since when she has been going back to each
  std::map<EntityId, int> back_tries_;  // and how often she has set out to (twice at most)
  static constexpr int kBackTicks = 120;  // a way back to a mundane thing that takes longer is let be for now
  std::set<EntityId> mundane_said_;     // said once a thing: "it stays mundane for now"
  Tick remarked_at_ = -1000;
  int asks_ = 0, cards_ = 0, asks_unanswered_ = 0, names_advised_ = 0, names_by_look_ = 0, names_agreed_ = 0, names_overruled_ = 0, cards_unfit_ = 0;
  int waited_ticks_ = 0, waits_ = 0, waits_answered_ = 0, went_to_ask_ = 0, looks_agreed_ = 0, looks_overruled_ = 0, asks_put_off_ = 0;
  int ended_understood_ = 0, ended_to_research_ = 0, ended_unnamed_ = 0;
  bool advisor_sees_ = false, matcher_here_ = false;  // 19 November: by the body's word
  float look_sure_ = kLookSure;
  int looks_ = 0, looks_named_ = 0, names_by_eyes_ = 0, eyes_agreed_ = 0, eyes_differed_ = 0, picture_waits_ = 0;
  std::map<EntityId, Tick> picture_wait_;  // a question held for its picture, since when
  bool linger_picture_ = false;            // the thing she stays with is one whose picture her question waits for
  void take_look(const ReadItem& look);    // her eyes' matcher on a picture of hers
  bool wants_pictures() const { return can_study() || (can_ask() && advisor_sees_) || (understanding_ && matcher_here_); }
  bool has_cards_ = false;              // some thing of hers has a card: likeness has something to go by
  bool two_agree(const EntityRecord& e) const;               // two sources agree on the name she calls it by
  // 21 November: her hand as the second source (only what tells kinds apart; not for her advisor's name once it was wrong here)
  bool hand_counts(const EntityRecord& e) const { return e.hand_told && !(e.advisor_wrong && e.called_from == kNamedAdvised); }
  bool strict_ = true;
  int names_doubted_ = 0, doubts_held_ = 0, doubts_overruled_ = 0;
  void doubt_name(EntityId id, const std::string& rival, const std::string& why, EntityId by = kNoEntity);  // q45h: `by` a person's no  // a standing name with a source against it: kept, doubtful
  void hold_doubted(EntityId id, const std::string& by, bool person = false);  // q45h: `person` a person's word     // the next source gave the same name: it stands again
  void overrule_doubted(EntityId id, const std::string& by, int from);  // the next source went against it: the rival takes its place, or the name goes
  // Wikipedia in her sleep (21 November).
  bool wiki_ = true, wiki_here_ = false, wiki_push_ = false;
  bool wiki_first_ = true;  // 21 November, late evening: asleep, her articles before her questions
  int wiki_wait_ = kWikiWait;
  struct WikiUnderWay {
    std::string name;
    Tick asked = 0;
  };
  std::vector<WikiUnderWay> wiki_now_;  // out, the oldest first
  std::set<std::string> wiki_left_;  // names let be for the night
  int wiki_unanswered_ = 0;
  int wiki_handed_ = 0;   // names handed over this sleep
  Tick wiki_heard_ = 0;   // the sleep tick of the last hand-over to an empty list, or of the last article taken
  int wiki_asked_ = 0, wiki_found_ = 0, wiki_none_ = 0, wiki_warnings_ = 0, wiki_doubts_ = 0;
  Intent wiki_in_sleep(const Observation& obs, Intent in);  // asleep: the next name to Wikipedia, or waiting for its article
  void take_wiki(const ReadItem& page);                      // an article, read into her form: filed as a page, tried against what she lived
  bool settled(const EntityRecord& e) const { return understood(e) && two_agree(e); }  // "I understand it"
  void say_where_it_stands(EntityId id);                     // a question about it has ended: its name in her memory, and whether she understands it
  bool understood(const EntityRecord& e) const;              // carded, or called by a name that has a card
  bool kind_has_card(const std::string& kind) const;         // her advisor has said something of things called that
  EntityId alike_understood(const EntityRecord& e) const;    // the thing most like it that has a name and a card, alike enough to be its kind
  void know_by_look();                                       // things in clear view with no name, like one she has a card for: taken for the same
  void unname_likes_of(EntityId thing);                      // its name went: so do the names taken from it by look
  void consider_ask(const Observation& obs);                 // the thing her eyes are on, close: a question for her advisor, or mundane for now
  void build_question(const Observation& obs, const EntityRecord& e, Intent& out, bool from_memory = false) const;  // the question in her own words
  void tend_ask();                                           // a question out too long is given up
  void take_cards(const Observation& obs);                   // her advisor's answers among what she read
  void take_card(const ReadItem& card);
  bool holds_for_answer(const Observation& obs, const std::vector<Candidate>& cands, Intent& out);  // waiting at a thing for the answer
  void end_linger();
  bool back_to_mundane(const Room& r);                       // nothing interesting left here: a mundane thing to go back to and ask about
  Intent ask_in_sleep(const Observation& obs, Intent in);    // asleep: the newest mundane thing she remembers, asked about
  bool remark(const std::string& text);                      // said aloud, to whoever is near, of her own accord (false: nobody to hear it, or she spoke a moment ago)
  bool advisor_aside(const std::string& key) const;          // she no longer goes by her advisor's word of that kind
  void credit_advisor(const std::string& key, bool right);   // its record by the kind of claim
  std::string source_says(const std::string& site) const;    // "I read on X that", or "my advisor says"
  // What a person asks of the thing her eyes are on (Quest 19): what it is
  // for (1), what it does (2), whether it is dangerous (3), what it looks
  // like (4).
  void say_of_thing(EntityId who, int what, const Observation& obs);
  EntityId thing_meant(const Observation& obs) const;        // the thing a person speaks of: her eyes' own, else the nearest in view
  void name_by_word(EntityId who, const std::string& kind, const Observation& obs);  // "that is a chair"
  void say_what_it_is(EntityId who, const Observation& obs);                         // "what is that?"
  std::string name_source(const EntityRecord& e) const;      // where a thing's name is from, in words
  int pushes_ = 0, push_guesses_ = 0, push_guesses_right_ = 0, pushes_held_ = 0;
  struct PushUnderWay {
    bool active = false;
    EntityId target = kNoEntity;
    PushGuess guess;
    float press = 0.f;
  };
  PushUnderWay pushing_;
  struct PushDone {
    EntityId target = kNoEntity;
    Tick at = -1;       // her clock when her hand felt it
    int did = 0;
    float heft = -1.f;
  };
  // A look the way a thing would go, before she pushes it (through a camera
  // the way beyond the thing may be out of her view: someone could be there).
  struct PushLook {
    float x = 0.f, y = 0.f;
    Tick at = -1;  // her clock when she chose to look first
    EntityId target = kNoEntity;  // the thing she means to push
  };
  // She looked the way this thing would go a tick ago: it need not be in
  // focus again for the push (her eyes were on it the tick before that).
  bool way_looked(EntityId id) const { return push_look_.target == id && push_look_.at == clock_ - 1; }
  PushLook push_look_;
  std::map<EntityId, std::pair<int, Tick>> push_looks_;  // looks made for a thing's push, and when the last was
  int push_looks_made_ = 0;
  PushDone pushed_;                       // the last push her hand felt: stamped on the memory of it
  std::map<EntityId, Tick> own_doing_;    // things she pushed: in motion by her doing until this tick of her clock
  std::set<EntityId> own_motion_said_;    // "I see it roll on: my doing", said once a push
  std::map<EntityId, std::string> push_held_said_;  // why she kept her hands off a thing, said once a reason
  void feel_touch(const Observation& obs);  // what her hand felt of the push just made: what the thing did, against what she expected
  void note_push_holds(const Observation& obs);  // says once why she keeps her hands off a thing she would push
  bool kinds_ = true;
  int known_again_ = 0, copies_merged_ = 0, quiet_moves_ = 0;
  // Quest 26: one person, one record.
  bool people_known_again_ = true;
  int people_merged_ = 0, strangers_known_ = 0, needs_folded_ = 0, faces_twice_ = 0;
  EntityId person_of_face(const std::string& face) const;  // the record she knows that face by: the one she has seen most (none: a face she does not know)
  bool needs_end_ = true;  // Quest 26, part two
  int needs_unfound_ = 0;
  bool fold_person(EntityId from, EntityId to);            // Memory::merge_person, and her own state with it
  // Quest 18: the room she made new and when (her clock), for the check on coming in.
  bool known_rooms_ = true;
  PlaceId fresh_room_ = -1;
  Tick fresh_room_at_ = 0;
  std::map<PlaceId, std::set<EntityId>> fresh_seen_;  // since she came into it: stay-put things of each room she knows, seen where she left them
  int rooms_merged_ = 0, rooms_known_again_ = 0;
  bool room_anchor(const EntityRecord& e) const;  // a stay-put thing that tells a room by being there
  std::set<EntityId> absent_;  // found not where she expected it: not found so again until seen since
  bool like_at_spot(EntityId id, float x, float y) const;  // a thing she sees now, under another record, stands at its spot and could be it
  void know_room_again(const Observation& obs);  // (a), after recognition
  void merge_room(PlaceId from, PlaceId to);     // Memory::merge_rooms, and her own state with it
  std::map<EntityId, Tick> known_again_said_;
  bool her_doing(EntityId id) const {
    auto it = own_doing_.find(id);
    return it != own_doing_.end() && clock_ <= it->second;
  }
  bool unsteady_said_ = false, full_hand_said_ = false, strain_said_ = false;
  Tick strain_since_ = -1;
  void feel_body(const Observation& obs);  // takes in what the body feels, and says what is new of it
  // Where to stop walking up to a thing so that its surface is at arm's
  // length: from its middle, as the body takes a stop. 0.5, as ever, when
  // nothing is known of its surface.
  float stop_at_arms_length(EntityId id, float d, float gap, bool surface_known) const;
  bool stopped_short_of(EntityId id) const;  // walking up to it and not moving for kLeanStillTicks
  // Her eyes were on it a tick ago (seen clearly): what the body states of
  // her reach this tick is her hand's toward it, so only then is a thing
  // judged in or out of her reach by looking.
  bool eyes_were_on(EntityId id) const;
  bool dock_hunt_said_ = false; // "tired, and I do not know where my dock is" said once
  // Rooms by their corners (iteration 16, the user's direction of 31 October).
  bool rooms_mode_ = false;     // the eyes have reported corners or doorways this life: the mind's rooms give the place
  int through_door_known_ = 0, through_door_new_ = 0, rooms_to_see_ = 0, frame_shifts_ = 0, hidden_spots_ = 0, hidden_ticks_ = 0;
  int unseen_ticks_ = 0;        // Quest 7: the depth says something stands where a thing she expects is, the eyes made nothing of it
  int edge_conflicts_ = 0;      // walls seen where this room's walls are not: she is in another room
  int walls_filed_ = 0;  // his q38 run: things known again by kind and spot, filed where the walls put them
  int refiled_ = 0, adopted_ = 0;  // 16.1: entries moved out of a room its known walls exclude; entries a room took in when she went in
  std::set<std::string> door_keys_;  // interesting things and rooms already on her list, by spot
  PlaceId room_place(const Observation& obs);  // the room she stands in, from the rooms she knows
  // Quest 4: the counts above.
  int doorways_crossed_ = 0, more_noted_ = 0, more_seen_ = 0;
  void perimeter(const Observation& obs);       // the perimeter rule: parts of this room out of sight, noted and settled
  // Tifa on the Quest 8 (the user's baseboard rule, 6 November): the wall runs
  // the eyes see standing on the floor, taken into this room's seen walls;
  // the leads they give (a wall going on out of sight, a wall behind a thing,
  // a stretch of a known wall not seen) and their settling; the loop closed.
  void baseboard(const Observation& obs);
  void say_seen_through(Room& r);               // "room N is seen through", once, when it is (walls or no walls reported)
  bool walls_to_see(const Room& r) const;       // a wall lead of it still open (kinds 1 to 3, not let be)
  std::vector<PlaceId> room_trail_;             // the rooms she came through by doorways, the one before last; the way back
  bool entry_known_ = false;                    // she came into this room by a doorway she knows
  Doorway entry_door_;
  std::vector<std::pair<float, float>> refused_doors_;  // doorways reported well inside a plain room's walls, refused and said
  int loops_closed_ = 0, rooms_done_ = 0;
  bool inside_plain_room(const Room& r, const Doorway& d, float margin) const;  // both edges well inside its four known walls
  const char* wall_side(const Room& r, bool along_x, float at) const;          // "west", "east", "south" or "north"
  void count_doors_on_wall(const Room& r, const Doorway& d);                   // the doorways on the wall d is in, said when two or more
  bool unknown_thing_here(const Observation& obs, float avoid_th) const;  // the exploring rule: an unknown thing of this room to see first
  void link_door(Room& r, size_t door, PlaceId to);
  bool beyond_a_doorway(const Observation& obs, const Doorway& d) const;  // seen through another doorway: the next room's
  PlaceId room_by_its_things(const Observation& obs, PlaceId not_this);  // a room she knows by its stay-put things seen at their spots
  PlaceId room_beyond_doorway(const Observation& obs, const Doorway& d, PlaceId cur) const;  // Quest 18: another room of hers with this doorway, on the side she stepped to
  std::vector<std::pair<float, float>> trail_;  // her way since she came into this room
  Tick came_by_door_at_ = -1000;                // her clock when she last came into a room by a doorway
  PlaceId trail_place_ = -1;
  void take_corners(const Observation& obs);   // this tick's corners and doorways into the current room
  void file_by_walls();                        // 16.1: what this room's known walls exclude goes elsewhere; what they hold comes in
  bool walls_put_out(const Room& here, float x, float y, float slack, PlaceId& plain, PlaceId& to) const;  // his q38 run: the walls' one rule for filing a spot
  void frame_check(const Observation& obs);    // on coming into a room: its corners against memory
  void shift_memory(float dx, float dy);       // her body's reckoning slipped: everything she knows moves with it
  PlaceId new_room(const Observation& obs);
  // Floors (Quest 4). Each floor other than 0 is a part of her plane of its
  // own (kFloorShift along x per floor): the observation is moved there as
  // it comes in, the intent back as it goes out, and so rooms, things, the
  // list of things put off, the places looked round and the parts to see
  // keep to their floors with nothing else changed. A world of one floor
  // never leaves floor 0, and goes by tick_here alone.
  Intent tick_here(const Observation& obs);
  void came_to_floor(int f, Tick t, float bx = 0.f, float by = 0.f);  // up or down the stairs: said, and what was the last floor's set down (bx, by: where the body is, in its own frame)
  // The user's exploring rule as they wrote it after the q11 run (Quest 7,
  // 5 November): a room is fully investigated when she has been in it, every
  // part of it is seen (or let be), and every thing in it has been looked at
  // from up close; its doorways to rooms not fully investigated are leads,
  // kept and followed from anywhere on the floor; every thing in every room
  // is looked at before she goes looking for what may have changed; and a
  // known static thing where it was draws no curiosity at all.
  // Looked at up close (the user's words), or handled, or a lookalike
  // settled. (Asking for more, a touch, had her go from one thing to the
  // next and back without touching either, since touching the familiar is
  // worth little; and the known static thing is the user's point.)
  bool looked_at(const EntityRecord& e) const { return e.close_looks > 0 || e.touched > 0 || e.verified_not; }
  bool more_in_room(const Room& r) const;                   // a lead of its own: a part unseen, a thing to look at, something on her list in it
  struct Lead {                                             // the nearest lead on her floor, outside this room
    bool found = false;
    EntityId thing = kNoEntity;  // a thing to look at up close, or
    float x = 0.f, y = 0.f;      // a part of a room to see, or the far side of a doorway
    PlaceId room = -1;
    std::string what;
  };
  Lead nearest_lead(const Observation& obs) const;
  std::map<EntityId, int> look_tries_;  // times she set out to look at a thing up close and got no close look (this life)
  // Tifa on the Quest 11 (the user's rule of 11 November, after the q17 run:
  // "she should see something new, decide if it looks interesting, if not,
  // then log it as something to check out later"). Where she knows rooms.
  // A new thing is judged at its first clear look: interesting (unlike
  // anything she has looked at up close or is going to, or it matters: it
  // moves, it hurt her or looks like what did, someone spoke of it, it is
  // stairs), or noted for later. Only the interesting hold a room and are
  // walked up to; the noted wait for the second look when the room is
  // done, for a whim, or for when nothing unexplored is left anywhere.
  enum Interest : int { kUnjudged = 0, kInteresting = 1, kNoted = 2, kWhim = 3 };
  std::map<EntityId, int> interest_;  // saved
  bool noted(EntityId id) const {
    auto it = interest_.find(id);
    return it != interest_.end() && it->second == kNoted;
  }
  bool matters(const EntityRecord& e) const;               // never just noted: it moves, hurt her, is suspected, was spoken of, is stairs
  float alike_needed() const;                              // how alike two things must be to be one kind to her (her S/N, how she feels)
  EntityId alike_taken_up(const EntityRecord& e, bool looked_only) const;  // a thing like it she has looked at up close (or, not looked_only, is going to)
  float feel_like_more() const;                            // 0 to 1: how much she feels like looking at more (curiosity, her want to explore, her mood)
  float q11_dice(std::uint64_t salt) const;                // 0 to 1, dice of its own (her seed, her clock, the salt): no draw from rng_
  void judge_interest();                                   // each thing seen clearly and not judged yet
  bool interesting_left(const Room& r) const;              // a thing in it still to be looked at up close (the noted ones are not)
  bool second_look(Room& r);                               // the room's interesting things done: the noted ones again, a whim, a floor to go back to
  Tick second_look_at_ = -1000;                            // the stay (its place_since_) whose second look is made
  std::set<PlaceId> second_looked_;                        // rooms whose dice are thrown (once a room, this life)
  static constexpr float kPeopleFirst = 0.1f;              // what going up to someone new is worth over a thing
  void weigh_stairs();                                     // stairs to a floor not been on, seen first: now, or this floor first
  bool later_has_come_ = false;                            // nothing unexplored left on any floor she knows: the noted things are things to look at
  bool later_said_ = false;
  // The stairs before this floor is done (her choice at their first sight,
  // a floor to go back to and finish, a whim's thing on another floor).
  static constexpr int kNoWish = -100000;
  int wish_floor_ = kNoWish;
  Tick wish_at_ = -100000;
  std::string wish_why_;
  int wish_dir() const { return wish_floor_ == kNoWish || wish_floor_ == floor_ ? 0 : (wish_floor_ > floor_ ? 1 : -1); }
  std::set<std::pair<int, int>> stairs_weighed_;           // (floor, direction) she has made up her mind about (this life)
  static constexpr Tick kWishLasts = 1500;                 // a wish not got to in this long is let go (5 minutes at Unity's rate)
  static constexpr float kWishPull = 0.08f;                // what the stairs she wishes for are worth over a doorway
  // People come before things (the user: "people are higher on the
  // interesting list"): someone she has not been up close to is gone up to.
  std::set<EntityId> met_;                                 // saved
  std::map<EntityId, int> meet_tries_;                     // set-outs that did not get her to them (this life)
  Tick meeting_since_ = -1;                                // the goal under way is one of those (its goal_since_)
  static constexpr float kMeetRange = 2.0f;                // seen clearly from this close: met
  static constexpr Tick kMeetFresh = 100;                  // seen in this room this lately (the world's ticks)
  static constexpr float kPersonGlance = 50.f;             // her eyes go back to a person in view this often (her ticks)
  static constexpr Tick kMoverGlance = 10;                 // and to someone on the move in view, with no danger near (2 seconds; 3 ticks near one)
  static constexpr Tick kShoulderRests = 150;              // over her shoulder at someone out of view with no danger near (30 seconds; 3 before)
  static constexpr Tick kLookAboutRests = 50;              // waiting, a side seen this lately needs no look (10 seconds; 2 before)
  static constexpr Tick kSurpriseLook = 10;                // a thing that surprised her has her eyes this long (2 seconds)
  static constexpr Tick kRoomLookAgain = 300;              // a room been in this lately is not looked round again on coming in (a minute)
  int room_looks_spared_ = 0;
  // A walk to a lead keeps the pull it was chosen with (as the stairs do),
  // so that the room she steps into on the way does not take her off it
  // with a lead of its own; and a stretch of wall walked to three times
  // with nothing to show for it is let be.
  float goal_extra_ = 0.f;       // the pull outside the vote the goal under way was chosen with
  float goal_from_dist_ = 0.f;   // how far its spot was when she set out
  int walls_let_be_ = 0;
  int noted_count_ = 0, whims_ = 0, stairs_early_ = 0, went_back_ = 0, taken_up_again_ = 0;
  bool floor_new(int f) const;                      // a floor she has not been on
  // On a floor she has been on: a doorway to a room she has not been in, or
  // a part of a room not seen.
  bool more_on_floor(int f) const;
  // Nothing new on it (a room she had not been in, a part seen) for
  // kFloorQuiet ticks of hers on it, or kFloorLong ticks on it in all: what
  // is left there is what she cannot get to, or can wait while she sees the
  // other floors.
  bool floor_quiet(int f) const;
  // A floor she has been on with more to see: what is left there and not
  // quiet, or stairs from it to a floor she has not been on.
  bool floor_open(int f) const;
  std::map<int, int> quiet_on_;          // her ticks on each floor since anything new on it
  std::map<int, int> ticks_on_;          // her ticks on each floor
  static constexpr int kFloorQuiet = 400, kFloorLong = 1200;
  int stairs_go(EntityId id) const;                 // stairs: 1 up, 2 down, 3 both; 0 not stairs
  float way_to(float x, float y, const Observation& obs) const;  // how far, a floor's stairs counted
  // Quest 29: a way home (set_way_home).
  void watch_way_home(const Observation& obs);
  int dock_floor_dir() const;  // toward her dock's floor from hers: 1 up, -1 down, 0 there (or no dock known)
  bool way_home_on_ = true;
  bool home_route_seen_ = false;  // her body has told her its way home at least once
  Tick no_route_since_ = -1;      // since when it tells her none
  bool home_stalled_ = false;     // a walk home got her no closer
  Tick home_stalled_at_ = -1;
  float home_best_ = 1e9f;        // a walk home: the least way left so far, and when
  Tick home_best_at_ = -1;
  bool cut_off_ = false;
  int cut_offs_ = 0;
  int rests_cut_off_ = 0;
  bool rest_said_ = false;
  bool wind_stop_said_ = false;
  int stall_floor_ = 0;           // the floor a walk home got her no closer on
  // The wind-down's own walk, straight for her dock, given one watched try when what got her nowhere was a chosen
  // walk home and not her body's word (Quest 29, the reader test's life 5: a walk round a hot box that went to and
  // fro, where the wind-down's straight walk took her home in 10 ticks).
  bool cut_by_route_ = false;     // the cut-off is her body's word that it knows no way home
  bool stall_in_wind_ = false;    // the walk home that got her nowhere was the wind-down's own
  bool wind_given_up_ = false;    // the wind-down's straight walk got her no closer either
  Tick wind_try_at_ = -1;
  float wind_try_best_ = 1e9f;
  static constexpr Tick kWindTryTicks = 30;
  // Quest 29: the battery budget.
  bool trip_affordable(const Intent& it, const Observation& obs, float* need = nullptr) const;
  bool budget_on_ = true;
  int trips_declined_ = 0;
  std::set<int> budget_said_;
  static constexpr Tick kTripStayTicks = 600;
  // Quest 29: attention.
  void open_exchange(EntityId who, const std::string& why);
  void tend_exchange(const Observation& obs);
  void settle_exchange(const std::string& line);
  bool exchange_open() const { return attention_on_ && exch_who_ != kNoEntity; }
  bool attention_on_ = true;
  EntityId exch_who_ = kNoEntity;
  Tick exch_last_ = 0, exch_unseen_ = 0;
  int exchanges_ = 0;
  bool understood_on_ = true;
  int understood_ = 0;
  // q45c: whose sentence each recent word was (said, the speaker she took it for), and what need she took from it,
  // kept kLateMeaningTicks for its meaning, which may come after it (take_late_meaning).
  struct SaidBy {
    std::string said;        // the sentence, as the ears' free recognizer heard it (tidied)
    EntityId who = kNoEntity;
    Tick at = 0;
    bool own = false;        // the sentence was the phrase her ears heard, word for word
    std::string need_about;  // the need she took from the word, or empty
  };
  std::vector<SaidBy> said_by_;
  void take_late_meaning(const Heard& late, const Observation& obs);
  int late_meanings_ = 0, late_needs_taken_ = 0, late_agreed_ = 0, late_own_words_ = 0, late_unplaced_ = 0;
  int nos_let_go_ = 0;
  int uses_taken_up_ = 0;
  bool nos_name_first_ = true;  // q45f
  int nos_at_names_ = 0, picked_by_name_ = 0, names_let_go_at_take_up_ = 0;
  bool person_nos_hold_ = true, no_places_from_nowhere_ = true;  // q45h
  int doubts_kept_for_person_ = 0, picks_without_place_ = 0;
  static constexpr Tick kLateMeaningTicks = 75;  // about 15 s on the headset: the body gives up on a meaning after 10
  static constexpr Tick kExchangeQuiet = 50;   // about 10 s on the headset with no word from them or her
  static constexpr Tick kExchangeUnseen = 15;
  static constexpr float kTripReserve = 10.f;
  // Quest 29: the progress watcher.
  void watch_progress(const Observation& obs);
  std::string progress_key(const Intent& g) const;  // what a walk is to: a thing or person, or a 2 m cell of a floor
  bool progress_let_be(const Intent& it) const;
  bool progress_watch_on_ = true;
  bool pw_on_ = false;
  std::string pw_key_;
  float pw_best_ = 0.f, pw_x0_ = 0.f, pw_y0_ = 0.f;
  Tick pw_best_at_ = 0, pw_since_ = 0;
  int pw_bumps_ = 0;
  int no_progress_ = 0;
  std::map<std::string, Tick> progress_be_;    // what a walk got her no closer to, let be until then
  std::map<std::string, int> progress_times_;  // how often
  std::set<std::string> progress_asked_;       // asked someone for a way there
  static constexpr Tick kProgressTicks = 90;
  // Quest 29: her trouble memory.
  enum class Trouble { Reach, CutOff, Mapping };
  void note_trouble(Trouble kind, EntityId target, const std::string& spot_key, float cost, const Observation& obs);
  void note_mapping_trouble(const std::string& about, const std::string& kind, float cost);
  void review_troubles();
  void add_trouble(const std::string& key, float w);
  std::vector<std::string> trouble_keys(const Intent& it) const;
  struct TroubleMark {
    float weight = 0.f;
    int times = 0, goods = 0;
    Tick last = 0;
  };
  struct TroubleEvent {
    std::string what, why_line;
    std::vector<std::string> keys;
    std::vector<std::pair<std::string, std::string>> alts;  // what else was on offer then: its key and its words
    float cost = 0.f;
    Tick when = 0;
    bool reviewed = false;
  };
  bool learn_trouble_on_ = true;
  std::map<std::string, TroubleMark> troubles_;
  std::vector<TroubleEvent> trouble_events_;
  std::vector<std::pair<std::string, std::string>> alts_now_, goal_alts_;
  std::string last_need_about_, last_need_kind_;
  Tick next_review_ = 1500;
  int troubles_noted_ = 0, troubles_reviewed_ = 0;
  static constexpr Tick kTroubleHalf = 20000;      // a weight halves in this long (about 70 minutes on the headset)
  static constexpr float kTroublePull = 0.12f;     // what a weight of 1 takes off a like choice's score
  static constexpr Tick kReviewTicks = 1500;       // how often she thinks back, awake and not busy
  static constexpr float kProgressGain = 1.f;
  static constexpr Tick kNoRouteTicks = 10;     // the body's word of no way home, a couple of seconds on end
  static constexpr Tick kHomeStallTicks = 60;   // a walk home no closer by kHomeStallGain this long
  static constexpr float kHomeStallGain = 1.f;
  static constexpr Tick kHomeRetryTicks = 400;  // a walk home that got her no closer is tried again after this
  static constexpr float kCutOffReserve = 15.f; // her tired point comes this much earlier with no way home
  static constexpr float kRetracePull = 0.16f;  // the stairs back toward her dock, over looking round (twice a wish)
  static float lx(float x) { return floor_local_x(x); }         // a floor's own x, for what she says
  int floor_ = 0;
  std::set<int> floors_been_;
  bool off_ground_ = false;     // she has been on a floor other than 0
  bool floor_arrived_ = false;  // she has just come up or down: the room she is in is found afresh
  bool woke_ = false;           // woken from a saved mind this tick: her floor is where she is
  int climbs_ = 0;
  bool landing_walk_ = false;   // Quest 9: on the next floor, the rest of the climb is a walk to its stairs' landing
  bool landing_up_ = false;     // which way she came (for what she says at the landing)
  Tick landing_since_ = -1;     // the climb's goal_since_: the walk is that goal's, and no other's
  bool on_landing_walk() const { return landing_walk_ && has_goal_ && goal_.act == Act::Explore && goal_.climb == 0 && goal_since_ == landing_since_; }
  int landings_ = 0;            // climbs followed through to the landing (Quest 9)
  int rounds_checks_ = 0;       // Quest 9: set-outs to see whether a known still thing is as she left it
  int as_left_ = 0;             // and found so
  Tick rounds_since_ = -1;      // the goal under way is one of those (its goal_since_), else -1
  float rounds_x_ = 0.f, rounds_y_ = 0.f;  // where she left the thing
  std::map<EntityId, Tick> rounds_made_;   // when each round to a thing was last made (her world's time)
  std::map<int, std::array<float, 4>> reach_by_floor_;  // how far she has got on each floor she has left
  Observation on_floor_;        // the observation, moved to her floor's part of the plane
  Intent arrived_;                           // the goal she last got to the end of, and when (her clock)
  Tick arrived_at_ = -1000;
  bool has_arrived_ = false;
  int left_be_ = 0;
  // Novelty (iteration 13).
  bool has_novelty_ = false;
  Novelty novelty_;
  std::vector<Later> later_;
  std::set<std::string> later_keys_;         // what is on the list, by key, so a thing goes on once
  bool later_pursuing_ = false;              // the goal under way is a look into something from the list
  bool go_later_now_ = false;                // told to go and see what she put off: the next choice goes
  size_t later_index_ = 0;
  std::map<EntityId, Tick> keep_away_until_; // things the tribe kept away from: she does too, for a while
  std::map<EntityId, Tick> later_wait_until_; // things just put on the list: not gone up to before "later" comes
  Tick place_since_ = 0;                     // her clock when she came into this place
  int novelties_ = 0;
  int novelty_by_[3] = {};                   // decided by the authority, the tribe, herself
  int looked_later_ = 0;
  bool tribe_watch_logged_ = false;
  struct TribeWatch {  // what each of the others did about the unexpected thing, watched
    float closing = 0.f, leaving = 0.f;  // fastest closing on it, fastest moving off it (units a tick)
    int facing_it = 0;                   // ticks they faced it (iteration 14)
  };
  std::map<EntityId, TribeWatch> tribe_seen_;
  std::set<EntityId> tribe_looked_for_;  // looked for where they were, out of view (iteration 14)
  // Iteration 14.
  void search_for_source(const Observation& obs);  // looking along a bearing, or round, for where a sound came from
  void take_as_source(EntityId src);               // what she saw that way is where it came from
  EntityId source_where_looked(const Observation& obs, float x, float y, float cone) const;
  const Glimpse* glimpse_that_way(const Observation& obs, float dx, float dy, float cone) const;
  // A person in view, or one in danger the camera has turned from a moment
  // ago, where she saw them (filled into `tmp`); else nullptr.
  const Visible* seen_or_remembered(EntityId id, const Observation& obs, Visible& tmp) const;
  std::map<EntityId, Tick> pending_new_;  // things new on clean floor last tick: judged unexpected a tick later
  // Identity by place (iteration 15).
  Tick place_since_t_ = 0;  // world time she came into this place
  struct TrackSeen {
    EntityId id = kNoEntity;
    Tick t = -1;  // world time
  };
  std::map<int, TrackSeen> track_of_;  // the eyes' track id: whom it was a moment ago
  // Whether the eyes keep tracks (iteration 15): a sighting carried one
  // within the last 25 ticks. Eyes that track (tifa_eyes, a camera that
  // lies) can miss a thing for a frame; the text world's exact eyes never
  // do, so with those a thing in view and not seen is not there at once.
  Tick tracks_seen_at_ = -1000;
  std::map<EntityId, Tick> spot_empty_;  // world time she last had a known thing's spot in clear view without the thing there (iteration 15)
  bool eyes_track() const { return now_ - tracks_seen_at_ <= 25; }
  struct CloserLook {
    std::string key, seen, known;  // the quality that looked different from where she was: what it looked, what she knows
    bool by_spot = true;           // known by where it is; else by the eyes' track or by likeness, from where she last saw it for sure:
    float sure_x = 0.f, sure_y = 0.f;
    Tick sure_t = -1;
  };
  std::map<EntityId, CloserLook> closer_;   // things to look at closer, when she is free
  std::map<EntityId, Tick> closer_listed_;  // her clock when a closer look at each last went on her list
  int closer_looks_ = 0, told_apart_ = 0, put_right_ = 0;
  void drop_later(size_t i);                // take item i off her list for when she is free
  bool name_required_ = false;
  int addressed_count_ = 0;
  std::map<EntityId, Tick> addressed_at_;  // her clock when each person last said her name to her
  std::map<EntityId, Tick> said_yes_at_;   // her "Yes?" to her name, by person, so it is said once a while
  EntityId called_by_ = kNoEntity;         // said her name, or asked something of her, this tick or last: her eyes go to them
  Tick called_at_ = -100;
  bool self_place_ = false;                // the body cannot tell her place: she works it out
  bool place_doubt_ = false;               // none of what should be in view here is, and nothing says where she is
  float sight_range_ = 5.f;                // how far off she has seen things clearly: what she should see from here
  int place_switches_ = 0, new_places_ = 0;
  PlaceId work_out_place(const Observation& obs);
  void tend_owners();                      // a claim to own her, taken once she trusts them
  bool trusted_as_owner(const TrustRecord& t) const;
  bool someone_in_serious_need() const;
  void notice_novelty(const Observation& obs);
  bool appraise_novelty(const Observation& obs, Intent& out);  // true: out is what she does this tick
  void resolve_novelty(const std::string& line, bool to_later);
  void set_aside_goal();                     // what she was doing waits, judged neither way
  std::string novelty_short() const;         // the thing's name, or what the noise was
  std::string novelty_why_not() const;       // why going to see it is not for her to do; empty if nothing against it
  void tend_later(const Observation& obs);   // her list for when she is free: what being there settles, what comes off it
  void finish_later();                       // the look into something from the list is done
  struct LookedFloor {  // by place: floor she has had in view with nothing on it
    std::set<std::pair<int, int>> clean;                 // cells empty as of her last look
    std::map<std::pair<int, int>, Tick> glimpsed_clean;  // cells that were clean when something caught her eye there, and when
  };
  std::map<PlaceId, LookedFloor> looked_cells_;
  std::map<EntityId, Tick> tribe_glanced_;   // watching the others: when she last glanced at each
  bool voice_ = false;  // a voice to turn to this tick
  float voice_x_ = 0.f, voice_y_ = 0.f;
  PlaceId place_ = 0;
  PlaceId last_place_ = -1;
  float surprise_ = 0.f;
  float relief_curiosity_ = 0.f;  // learned something this tick
  float relief_mastery_ = 0.f;
  // The world's clock started again (2 November): what she holds by world
  // time moves by d, and the count of times.
  void shift_world_time(Tick d);
  int world_clock_restarts_ = 0;
  // Her drive is charity (2 November): the standing want (saved), how far
  // the means are at hand this tick, what good she did this tick (eases the
  // want: 1 puts it to nothing), and how many people she has let go.
  float charity_want_ = kCharityBorn;
  float explore_want_ = 0.f;  // Quest 6
  bool explore_primed_ = false, explore_said_ = false;
  size_t explore_things_ = 0, explore_rooms_ = 0, explore_floors_ = 0;
  int explore_more_ = 0;
  void tend_explore_want();
  float charity_means_ = 0.f;
  float charity_relief_ = 0.f;
  int let_go_ = 0;

  // what Tifa did last tick, for credit assignment
  bool has_prev_ = false;
  Intent prev_intent_;
  QualitySet prev_q_;
  int prev_touch_count_ = 0;
  bool hurt_by_person_ = false;  // this tick's pain was someone's doing, not a thing's
  EntityId fear_source_ = kNoEntity;       // the thing the felt fear is about this tick
  EntityId prev_fear_source_ = kNoEntity;  // and last tick: fear changes are its doing, nobody else's credit
  std::vector<NeedKey> superseded_;  // needs replaced by a changed state this tick: nobody's credit

  // commitment
  Intent goal_;
  std::string goal_why_;  // why the goal was chosen, kept for as long as it is
  bool has_goal_ = false;
  Tick goal_since_ = 0;
  Tick at_goal_since_ = -1;  // her clock when she first came within reach of a thing she is going to, out of sight (iteration 15); -1 not yet
  int goal_kind_ = 0;        // what sort of option the goal was (OptionKind), for what counts as done
  std::string last_signature_;
  bool situation_changed_ = false;
  int think_left_ = 0;
  bool thought_last_tick_ = false;  // the last tick was spent thinking: choose afresh now
  std::string last_thought_sig_;    // the situation already thought about (no second think on it)
  std::string last_why_;
  std::string last_basis_;
  bool idle_logged_ = false;
  EntityId going_round_ = kNoEntity;  // the feared thing the current leg goes round, for the journal

  // rescue order
  EntityId focus_ = kNoEntity;
  std::string rescue_set_;
  std::string rescue_reason_;
  std::map<std::pair<EntityId, EntityId>, bool> rescue_coins_;

  Tick now_ = 0;      // world time, for the journal
  Tick clock_ = 0;    // Tifa's own time: does not advance while stopped
  Tick stopped_ticks_ = 0;
  Tick last_fetch_ = -1000000;
  // Things to say, each a readout built from state at the moment of saying.
  struct PendingSay {
    EntityId to = kNoEntity;
    std::string question;  // answered at the moment of saying, from the state of that moment
    std::string text;      // or a fixed line (a warning)
    EntityId about = kNoEntity;  // a question about this thing (iteration 8)
    int thought = 0;             // the answer of this thought (Quest 6): its frame comes off the stack once it is said
    bool loud = false;           // Quest 26: called out, to someone a call away
  };
  // Thinking about something far away (Quest 6).
  std::vector<FocusFrame> thoughts_;               // the thought frames, oldest first
  std::vector<std::pair<EntityId, Tick>> thinking_;  // what thinking brought to mind, and when
  int thought_serial_ = 0, thoughts_done_ = 0, thoughts_let_go_ = 0, thought_fetches_ = 0;
  void push_thought(EntityId asker, const FarQuestion& q);
  void think(FocusFrame& f);
  void tend_thoughts();
  void pop_thought(int serial);
  bool thought_this_tick(int serial) const;
  void let_go_thoughts(const std::string& why);
  std::string question_words(const FocusFrame& f) const;
  std::string ago(Tick world_ticks) const;
  EntityId thing_by_words(const std::string& subject) const;  // the thing a question's words are about (the one seen last)
  std::vector<PendingSay> to_say_;
  std::vector<std::string> not_understood_;  // phrases answered with "I did not understand that", once each (oldest first)
  std::string answer(EntityId who, const std::string& question);
  EntityId claimed_thing(EntityId speaker, float sx, float sy) const;
  Tick hold_until_ = -1;        // "wait": holding still until this tick
  EntityId hold_for_ = kNoEntity;
  bool hold_logged_ = false;
  std::set<PlaceId> visited_;
  std::map<std::pair<int, int>, int> visit_grid_;  // coarse map of where Tifa has been
  float reach_min_x_ = 1e9f, reach_max_x_ = -1e9f, reach_min_y_ = 1e9f, reach_max_y_ = -1e9f;  // how far it has got
  float last_x_ = 0.f, last_y_ = 0.f;
  bool has_last_pos_ = false;
  float speed_est_ = 1.f;  // how far the body goes in a tick, learned from its own movement
  float touch_range_ = kTouchRange;  // how far from her centre contact is possible: the body's reach when it says, else kTouchRange
  float drain_est_ = 0.3f;  // battery percent lost per tick while up, learned from the readings
  float last_battery_ = -1.f;
  float tired_floor_ = 15.f;  // where the tired drive appears: 15%, more when the dock is far
  // How much more a trip home costs than the way itself, learned from her
  // own trips in a world of rooms (Quest 7): what the trip cost against
  // what she kept for it. 1 to start, never less; the look round each room
  // on the way, the doorways and the berths taught lives that hibernated
  // short of the dock.
  float home_way_scale_ = 1.f;
  float latch_battery_ = -1.f;  // the battery when tiredness latched, and the straight way's cost then
  float latch_cost_ = 0.f;
  struct HazardSpot {  // where the body fell: kept clear of for a while
    float x = 0.f, y = 0.f;
    Tick until = 0;
  };
  std::vector<HazardSpot> hazard_spots_;
  bool tired_latched_ = false;  // once tired, tired until charged: the drive is flat and does not flicker
  bool asleep_ = false;
  bool hibernating_ = false;   // the hibernate reflex has been said: her own time stands still
  bool winding_down_ = false;  // the wind-down reflex has been said
  Tick sleep_ticks_ = 0;
  Tick last_sleep_ = 0;
  // Quest 24: the reflection lane (see set_reflection). Nothing of it is saved: it is thinking, not knowledge.
  enum ReflectKind : int { kFoundLater = 1, kFoundNoted, kFoundFloor, kFoundRest, kFoundLeave };
  struct ReflectFinding {
    int kind = 0;
    EntityId thing = kNoEntity;   // the thing noted, or the thing set out for
    std::string key;              // the key on her list of the thing put off
    int floor = 0;                // the floor with what she put off
    int times = 0;                // how often she had set out
  };
  struct ReflectChain {           // one thing set out for, of late
    Act act = Act::Wait;
    EntityId target = kNoEntity;
    Tick last = -1;
    int times = 0;
  };
  struct Reflection {
    bool on = false;
    // The progress check: looks around one after another with nothing new.
    int idle_looks = 0;
    size_t things = 0, rooms = 0;  // what she knew when the run began
    bool idle_due = false;         // noticed: a pass over what she put off is due
    // The pass over what she put off, a few steps a tick.
    int pass = 0;                  // 0 none, 1 her list for when she is free, 2 the things she noted
    size_t cursor = 0;
    float best_d = 0.f;
    std::string best_key;
    EntityId best_thing = kNoEntity;
    int other_floor = 0;           // a floor with something she put off, when none of it is on this one
    bool other_floor_set = false;
    // What she took in.
    std::vector<ReflectFinding> found;
    std::string take_key;          // the thing of her list to set out for now
    Tick take_until = -1;
    std::map<std::string, Tick> passed_over;  // things of her list she was to set out for and did not: passed over until then
    std::map<EntityId, Tick> passed_things;   // things she noted that had their turn: not picked again until then
    Tick rest_until = -1;          // no look around for its own sake until then
    Tick rest_len = 0;             // how long the last rest was (the next is twice as long while nothing changes)
    std::vector<ReflectChain> chains;
    std::map<EntityId, int> left_times;  // how often a thing was left for later
    std::map<EntityId, Tick> left_until;  // and until when it is let be: no walk to it till then
    Tick said_at = -1000000;
    int steps = 0, idle_fired = 0, took_later = 0, took_noted = 0, floors = 0, rests = 0, left = 0, said = 0, search_looks = 0;
  };
  Reflection reflect_;
  // Quest 25: the weighted choice (set_soft_choice).
  bool soft_choice_ = false;
  float soft_scale_ = 1.f;
  int soft_rolls_ = 0, soft_others_ = 0, soft_cold_ = 0;
  float soft_last_warmth_ = 0.f;
  float soft_warmth(bool someone_needs_me, const std::vector<Candidate>& cands) const;  // 0: no dice now
  float soft_dice() const;                                                              // 0 to 1, dice of their own
  void reflect_goal(const Intent& chosen, bool plain_look);  // a new goal: the lane's count of it
  void reflect_arrived();                                    // she got to her goal
  void reflect_step(const Observation& obs);                 // the lane's few small steps of this tick
  void take_reflections(const Observation& obs);             // what the lane found, taken in at the start of a tick
  bool reflect_free() const;                                 // nobody in serious need of her and nothing wrong: free to think of what she put off
  bool reflect_can_take(const Later& L, const Observation& obs) const;  // a thing of her list she could set out for now
  bool reflect_can_look(const EntityRecord& e) const;        // a thing she noted that a look could still be taken at
  void reflect_say(const std::string& journal, const std::string& aloud);
  bool reflect_taking() const { return reflect_.on && !reflect_.take_key.empty() && clock_ <= reflect_.take_until; }
  bool reflect_resting() const { return reflect_.on && clock_ < reflect_.rest_until; }
};

}  // namespace tifa
