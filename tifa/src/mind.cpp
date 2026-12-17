#include "tifa/mind.h"
#include "tifa/words.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <sstream>

namespace tifa {

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
  char buf[256];
  std::snprintf(buf, sizeof buf, f, a, b, c);
  return buf;
}

bool learnable(Act a) {
  switch (a) {
    case Act::Approach:
    case Act::ApproachCautiously:
    case Act::Touch:
    case Act::TouchCarefully:
    case Act::Retreat:
    case Act::Offer:
    case Act::Help:
    case Act::FetchHuman:
    case Act::Explore:
    case Act::Push:  // Quest 14: what a push brought her, and what it did to the thing
      return true;
    default:
      return false;
  }
}

bool is_touch(Act a) { return a == Act::Touch || a == Act::TouchCarefully; }
// Her hand going out to a thing (Quest 14): a touch, or a push. What Quest
// 13 built for a reach (leaning in, a reach that met nothing, where her hand
// met a thing) holds for both; what a touch teaches of a thing (it is safe
// or it hurts, a good moment with it) is a touch's alone.
bool is_reach(Act a) { return is_touch(a) || a == Act::Push; }

// Whether a spot is in a drop the body's map knows, or within a margin of it.
bool in_area(const Area& a, float x, float y, float margin) {
  return x >= a.x0 - margin && x <= a.x1 + margin && y >= a.y0 - margin && y <= a.y1 + margin;
}

bool is_move(Act a) {
  return a == Act::Explore || a == Act::Approach || a == Act::ApproachCautiously || a == Act::Retreat ||
         a == Act::GoToDock;
}

// Which way a move sets off from (x, y): toward its point, or away from it
// when backing away (a unit vector). False when it would not move at all.
bool setting_off(const Intent& leg, float x, float y, float& hx, float& hy) {
  if (!is_move(leg.act)) return false;
  float dx = leg.tx - x, dy = leg.ty - y;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (leg.act == Act::Retreat) {
    dx = -dx;
    dy = -dy;
  } else if (len <= (leg.act == Act::Explore ? 0.05f : std::max(leg.stop_at, 0.3f))) {
    return false;  // already there: the body stays put
  }
  if (len < 1e-3f) return false;
  hx = dx / len;
  hy = dy / len;
  return true;
}

const std::set<std::string> kSkipKeys = {"state"};

// How alike what is seen is to a thing on record (iteration 15): the same
// sum as set_similarity on the set the sighting would make, worked out
// before anything is stored, so that what is stored, and in what order,
// stays as it was.
float likeness_seen(const QualityStore& qs, const std::vector<Quality>& clear, const QualitySet& rec) {
  std::map<std::string, QualityRec> seen;
  for (const auto& q : clear)
    if (!kSkipKeys.count(q.key)) seen[q.key] = QualityStore::rec_of(q);
  std::map<std::string, QualityId> had;
  for (QualityId id : rec) had[qs.rec(id).key] = id;  // the last of each key, as set_similarity takes it
  if (seen.empty() && had.empty()) return 1.f;
  std::set<std::string> keys;
  for (const auto& kv : seen) keys.insert(kv.first);
  for (const auto& kv : had) keys.insert(kv.first);
  float total = 0.f;
  for (const auto& k : keys) {
    auto is = seen.find(k);
    auto ih = had.find(k);
    if (is == seen.end() || ih == had.end()) continue;
    const QualityRec& a = is->second;
    const QualityRec& b = qs.rec(ih->second);
    if (a.numeric && b.numeric) total += 1.f - std::fabs(a.num - b.num);
    else if (!a.numeric && !b.numeric && a.tag == b.tag) total += 1.f;
  }
  return total / static_cast<float>(keys.size());
}

// A thing's size on record (half its biggest extent), the reading it was
// given most often (iteration 15); 0.4 when it has none.
float size_on_record(const Memory& mem, const EntityRecord& e, bool* known = nullptr) {
  // Its size as best known (from the tag's summary while its body is in
  // the store, Quest 6), 0.4 when none is.
  const float size = mem.trait_num(e.id, "size", -1.f);
  if (known) *known = size >= 0.f;
  return size >= 0.f ? size : 0.4f;
}

// A door, by how it was set when seen clearly (Quest 22: open or shut; a switch is on or off).
static bool door_state(const std::string& state) { return state == "open" || state == "shut"; }

// Whether the segment a-b crosses the segment c-d.
static bool segments_cross(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
  auto side = [](float px, float py, float qx, float qy, float rx, float ry) { return (qx - px) * (ry - py) - (qy - py) * (rx - px); };
  const float s1 = side(ax, ay, bx, by, cx, cy), s2 = side(ax, ay, bx, by, dx, dy);
  const float s3 = side(cx, cy, dx, dy, ax, ay), s4 = side(cx, cy, dx, dy, bx, by);
  return ((s1 > 0.f) != (s2 > 0.f)) && ((s3 > 0.f) != (s4 > 0.f));
}

// What sort of option it is, for the feelings that steer it.
enum OptionKind { kPlain = 0, kLookCloser, kLookNew, kCheck, kNearFriend, kRequest, kFind, kLookUpClose };  // kFind: going to find someone (2 November); kLookUpClose: going to look at a thing up close (Quest 7)

// One meaning per parameter: temperament and virtues set the weights, at
// birth and again whenever her temperament drifts. Her values (iteration 9)
// scale what they feed, and change nothing at the middle. Nothing scales the
// tired drive: her charge never matters more or less to her.
Weights weights_for(const Personality& p, const Virtues& v, const Values& val) {
  Weights w;
  w.drive[kCharity] = 1.0f * (0.5f + 0.5f * v.kindness) * (0.7f + 0.6f * p.tf);
  w.drive[kCuriosity] = 0.6f * (0.6f + 0.8f * p.jp) * (1.3f - 0.6f * p.ei);
  // Company pulls an E harder than an I (iteration 8): 1 at the middle.
  w.drive[kAttachment] = 0.5f * (0.5f + p.tf) * (1.15f - 0.3f * p.ei);
  w.drive[kMastery] = 0.5f * (0.5f + v.diligence);
  w.drive[kAutonomy] = 0.3f;
  w.fear[kCausingHarm] = 2.0f;
  w.fear[kWorseOff] = 1.0f * (0.5f + 0.5f * v.charity);
  w.fear[kSelfDamage] = 0.8f * (0.5f + p.threat);
  w.tired = 0.7f;
  w.pain = 1.0f * (0.5f + p.threat);
  w.drive[kCuriosity] *= val.factor(kStimulation);
  w.drive[kMastery] *= val.factor(kAchievement);
  w.drive[kAutonomy] *= val.factor(kSelfDirection);
  w.fear[kSelfDamage] *= val.factor(kSecurity);  // keeping her body from damage
  w.pain *= val.factor(kSecurity);
  return w;
}

// The most a cue she has learned for a focus can light it: less than a cue
// the file names.
constexpr float kCueMax = 0.6f;

// ---- drift (iteration 8)
constexpr float kDriftCap = 0.30f;    // no letter moves more than 30 points from birth, over a life
constexpr float kTraumaMax = 0.10f;   // one trauma moves a letter at most 10 points
constexpr float kSlowStep = 0.0001f;  // a good time against type: at most 0.01 points, less near the cap
constexpr float kThreatEase = 0.0002f; // a good time eases a raised threat back 0.02 points
constexpr float kTipFull = 0.03f;     // a letter that tipped a choice this much counts in full
constexpr float kTipFloor = 0.002f;   // below this a letter did not tip it at all

float& letter_of(Personality& p, int letter) {
  switch (letter) {
    case 0: return p.ei;
    case 1: return p.sn;
    case 2: return p.tf;
    case 3: return p.jp;
    default: return p.threat;
  }
}

float letter_value(const Personality& p, int letter) {
  switch (letter) {
    case 0: return p.ei;
    case 1: return p.sn;
    case 2: return p.tf;
    case 3: return p.jp;
    default: return p.threat;
  }
}

// A letter as it reads at a value: "I 70", "E 30", "threat 55%".
std::string letter_text(int letter, float v) {
  static const char ends[4][2] = {{'E', 'I'}, {'S', 'N'}, {'T', 'F'}, {'J', 'P'}};
  char buf[32];
  if (letter == 4) std::snprintf(buf, sizeof buf, "%.0f%%", v * 100.f);
  else if (v >= 0.5f) std::snprintf(buf, sizeof buf, "%c %.0f", ends[letter][1], v * 100.f);
  else std::snprintf(buf, sizeof buf, "%c %.0f", ends[letter][0], (1.f - v) * 100.f);
  return buf;
}

const char* kLetterPairs[5] = {"E/I", "S/N", "T/F", "J/P", "threat"};

// What a shift in a letter means for how she is, now.
std::string shift_words(int letter, float delta) {
  const bool up = delta > 0.f;
  switch (letter) {
    case 0: return up ? "I hold back from new things more" : "I go out to meet new things more";
    case 1: return up ? "I trust a loose likeness more" : "I go by what is close to what I know";
    case 2: return up ? "I weigh feelings more" : "I weigh how things turn out more";
    case 3: return up ? "I take chances on new things more" : "I stick to my plans more";
    default: return up ? "I am warier" : "I am calmer";
  }
}

// How she was before a shift, as she says it after "I used to".
std::string used_to(int letter, float delta) {
  const bool up = delta > 0.f;
  switch (letter) {
    case 0: return up ? "go out to meet new things more" : "keep to myself more";
    case 1: return up ? "go only by what was close to what I knew" : "trust a loose likeness more";
    case 2: return up ? "weigh how things turn out more" : "weigh feelings more";
    case 3: return up ? "stick to my plans more" : "take chances on new things more";
    default: return up ? "be calmer" : "be warier";
  }
}

// Two experiences with the same outcome (as memory's merging judges it).
bool same_outcome_as(const Experience& a, const Experience& b) {
  const bool sign_a = a.reward >= 0.f, sign_b = b.reward >= 0.f;
  return sign_a == sign_b && std::fabs(a.reward - b.reward) < 0.15f && std::fabs(a.d_pain - b.d_pain) < 0.2f;
}

// How long a promise to her has to be kept, in her own ticks: three minutes
// at five ticks a second.
constexpr Tick kTheirPromiseTicks = 900;
// What she recalls of a thing as it comes into focus is said at most this
// often per thing (her own ticks: 40 seconds at five ticks a second).
constexpr Tick kRecallLineTicks = 200;

std::string times_words(int n) {
  return n == 1 ? std::string("once") : n == 2 ? std::string("twice") : std::to_string(n) + " times";
}

std::string join_words(const std::vector<std::string>& words) {
  std::string out;
  for (size_t i = 0; i < words.size(); ++i) {
    if (i > 0) out += (i + 1 == words.size()) ? " and " : ", ";
    out += words[i];
  }
  return out;
}

std::string capitalized(std::string s) {
  if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

// ---- worldview (iteration 9)
std::string lower_words(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Something that was at (px, py) a tick ago and is at (nx, ny) now is coming
// at her, at (ox, oy), if it moved a real step (not a jump: a thing set down
// elsewhere is not thrown) mostly toward her, and is near (iteration 10).
bool comes_at(float ox, float oy, float px, float py, float nx, float ny) {
  const float mx = nx - px, my = ny - py;
  const float step = std::sqrt(mx * mx + my * my);
  if (step < 0.3f || step > 2.5f) return false;
  const float d = dist(ox, oy, nx, ny);
  if (d > 5.f || d < 1e-3f) return false;
  return (mx * (ox - nx) + my * (oy - ny)) / d >= 0.3f;
}

// A person's state that can be seen from the corner of an eye and may be an
// emergency: how they lie or move, not their face (iteration 10).
bool emergency_cue(const std::string& state) { return state == "hurt" || state == "danger" || state == "unconscious" || state == "agitated"; }

// How she names a lifestyle in a sentence: "the hacker way".
std::string life_way(const std::string& name) { return "the " + name + " way"; }

// What matters most to her, and least, in her words.
std::string values_sentence(const Values& v) {
  std::vector<int> order;
  for (int k = 0; k < kValueCount; ++k) order.push_back(k);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return v.v[a] > v.v[b]; });
  std::vector<std::string> most;
  for (size_t i = 0; i < 2 && i < order.size(); ++i)
    if (v.v[order[i]] > 0.5f) most.push_back(value_words(order[i]));
  const int least = order.back();
  if (most.empty() && v.v[least] >= 0.5f) return "All my values weigh alike.";
  std::string out = most.empty() ? std::string("Nothing matters to me much more than the rest") : "What matters most to me is " + join_words(most);
  if (v.v[least] < 0.5f) out += std::string("; least, ") + value_words(least);
  return out + ".";
}


const char* status_phrase(NeedStatus s) {
  switch (s) {
    case NeedStatus::Unasked: return "I have not asked yet";
    case NeedStatus::Offered: return "I have offered";
    case NeedStatus::Accepted: return "they said yes";
    case NeedStatus::Declined: return "they said no, so I leave it";
    case NeedStatus::NotNow: return "they said not now";
    case NeedStatus::Resolved: return "it is over";
  }
  return "";
}

}  // namespace

// ---------------------------------------------------------------- journal

void Journal::log(Tick t, const std::string& s) { lines.push_back(fmt("t=%4.0f  ", static_cast<double>(t)) + s); }

bool Journal::contains(const std::string& needle) const {
  for (const auto& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

int Journal::count(const std::string& needle) const {
  int n = 0;
  for (const auto& l : lines)
    if (l.find(needle) != std::string::npos) n++;
  return n;
}

std::string Journal::tail(int n) const {
  std::ostringstream os;
  const int start = std::max(0, static_cast<int>(lines.size()) - n);
  for (int i = start; i < static_cast<int>(lines.size()); ++i) os << lines[static_cast<size_t>(i)] << "\n";
  return os.str();
}

// ---------------------------------------------------------------- mind

Mind::Mind(std::uint64_t seed, Personality p, Virtues v) : rng_(seed), personality_(p), born_(p), virtues_(v) {
  seed_ = seed;
  derive_weights();
  for (int l = 0; l < 5; ++l) drift_logged_[l] = letter_value(personality_, l);
  // A newborn wants to know everything, get good at things and be near people.
  affect_.deficit[kCuriosity] = 0.8f;
  affect_.deficit[kMastery] = 0.6f;
  affect_.deficit[kAttachment] = 0.4f;
  journal_.log(0, "born: " + p.describe() + (p.set_by_hand ? " (type set by hand)" : ""));
  mem_.moves_seen_only = still_things_;  // Quest 28: her kinds count what she saw move
}

// ---------------------------------------------------------------- feelings

void Mind::derive_weights() { weights_ = weights_for(personality_, virtues_, values_); }

void Mind::spark(int e, float amount) {
  float lean = leaning(personality_, e);
  // Values and lifestyle (iteration 9): hedonism sets how readily she feels
  // joy (a leaning, never a goal: joy is never a reward), and a lifestyle can
  // make being blocked frustrate her less.
  if (e == kJoy) lean *= values_.factor(kHedonism);
  if (e == kFrustration)
    if (const Lifestyle* l = lifestyle()) lean *= l->frustration;
  feelings_.spark_add(e, amount * lean);
}

void Mind::update_feelings(const Observation&) {
  // Fear: what the most feared thing in view stirs at this distance (threat
  // already sets how strongly). Worry: someone in a bad state, as an F and a
  // wary Tifa feel it. Affection: a trusted person nearby, as an F feels it.
  feelings_.spark_to(kFear, affect_.fear[kSelfDamage]);
  feelings_.spark_to(kWorry, leaning(personality_, kWorry) * affect_.fear[kWorseOff]);
  // Affection is for someone liked (good moments together: thanks, help that
  // worked, being plugged in) and trusted, not for any stranger.
  float fond = 0.f;
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    if (!e.person || e.trust().score(virtues_.faith) < 0.5f) continue;
    const float nearness = v.distance <= 3.f ? 1.f : std::exp(-(v.distance - 3.f) / 3.f);
    fond = std::max(fond, clamp01(e.liking - e.specific_fear) * nearness);
  }
  feelings_.spark_to(kAffection, leaning(personality_, kAffection) * fond);
  // Frustration's words are said once, until it settles again.
  if (feelings_.level(kFrustration) < 0.3f) asked_for_help_stuck_ = false;
}

std::string Mind::mood_words() const {
  // The mood in the same words as the feelings themselves, at its own level:
  // the strongest mood that has a word at all. A faint mood is calm.
  std::string words = "calm";
  float best = 0.f;
  for (int e = 0; e < kEmotionCount; ++e) {
    const std::string w = feeling_words(e, feelings_.mood[e]);
    if (!w.empty() && feelings_.mood[e] > best) {
      best = feelings_.mood[e];
      words = w;
    }
  }
  return words;
}

// ---------------------------------------------------------------- habits

std::string Mind::habit_key(const Intent& it) const {
  // A habit is the same choice in the same place: the same act on the same
  // thing or person, here, and whether she was tired. Looking around goes
  // wherever chance sends it, and words are not choices, so neither is one.
  switch (it.act) {
    case Act::Wait:
    case Act::Explore:
    case Act::Say:
    case Act::LookUp:
    case Act::Hibernate:
    case Act::COUNT:
      return "";
    default:
      break;
  }
  return std::string(act_name(it.act)) + ":" + std::to_string(it.target) + "@" + std::to_string(place_) +
         (affect_.tired > 0.f ? "/tired" : "");
}

float Mind::habit_strength(const std::string& key) const {
  if (key.empty()) return 0.f;
  auto it = habits_.find(key);
  return it == habits_.end() ? 0.f : it->second.strength;
}

void Mind::close_goal_habit() {
  if (goal_open_ && !goal_focus_.empty()) learn_cues();  // the same outcome teaches her focus its cues
  close_goal_drift();  // the same outcome judges drift
  if (!goal_habit_open_) return;
  goal_habit_open_ = false;
  if (goal_habit_.empty()) return;
  // Good results make a choice well worn; bad ones wear it away; a choice
  // that came to nothing either way leaves it as it was.
  if (!habits_.count(goal_habit_) && goal_habit_reward_ <= 0.02f) return;  // nothing worn in yet
  Habit& h = habits_[goal_habit_];
  const float before = h.strength;
  // Tradition (a value, iteration 9) sets how readily a choice wears in.
  if (goal_habit_reward_ > 0.02f) h.strength += std::min(1.f, 0.25f * values_.factor(kTradition)) * (1.f - h.strength);
  else if (goal_habit_reward_ < -0.02f) h.strength -= 0.3f * h.strength;
  h.last_used = clock_;
  h.uses++;
  h.phrase = goal_habit_phrase_;
  if (before < 0.5f && h.strength >= 0.5f) journal_.log(now_, "a habit now: " + h.phrase + " here");
  if (h.strength < 0.02f && h.uses > 3) habits_.erase(goal_habit_);
}

void Mind::abandon_goal_habit() {
  // The goal ended by something that was not her doing (a stop, a push, a
  // bump, a fall, a reflex, a request to wait): no credit or blame for it,
  // and nothing about her temperament is judged on it either.
  goal_habit_open_ = false;
  goal_open_ = false;
}

void Mind::fade_habits() {
  // Habits fade when unused: one not used since the last sleep loses a part.
  // Both times are her own clock (it stands still while stopped or asleep).
  for (auto it = habits_.begin(); it != habits_.end();) {
    if (it->second.last_used < habits_faded_at_) it->second.strength *= 0.7f;
    if (it->second.strength < 0.05f) it = habits_.erase(it);
    else ++it;
  }
  habits_faded_at_ = clock_;
}

// Floors (Quest 4): the floor she is on is a part of her plane of its own
// (kFloorShift along x a floor). The observation is moved there as it comes
// in and the intent back as it goes out; a look at a point on another floor
// is no look. On floor 0, never having left it, nothing is moved: every
// world of one floor goes straight to tick_here, as it always did.
Intent Mind::tick(const Observation& obs) {
  // Her store (Quest 6): the floors out of her working set put away, the
  // floors come into it brought back (one a tick), before anything this tick
  // holds a record. What she does is the same either way.
  mem_.tend_store(obs.floor);
  if (kinds_) mem_.kinds_stale = true;  // Quest 17: what she lived last tick is her kinds' this tick
  if (obs.floor == 0 && !off_ground_) {
    woke_ = false;
    return tick_here(obs);
  }
  off_ground_ = true;
  if (obs.floor != floor_ || floors_been_.empty() || woke_) came_to_floor(obs.floor, obs.t, obs.x, obs.y);
  on_floor_ = obs;
  if (obs.floor != 0) {
    const float sh = kFloorShift * static_cast<float>(obs.floor);
    on_floor_.x += sh;
    if (on_floor_.extent.known) {
      on_floor_.extent.xmin += sh;
      on_floor_.extent.xmax += sh;
    }
    for (auto& v : on_floor_.sightings) v.x += sh;
    for (auto& h : on_floor_.heard) h.x += sh;
    for (auto& a : on_floor_.drops) {
      a.x0 += sh;
      a.x1 += sh;
    }
    for (auto& sd : on_floor_.sounds) sd.x += sh;
    for (auto& c : on_floor_.corners) c.x += sh;
    for (auto& d : on_floor_.doorways) {
      d.x0 += sh;
      d.x1 += sh;
    }
  }
  Intent in = tick_here(on_floor_);
  if (in.looks && floor_of_x(in.look_x) != floor_) {
    in.looks = false;
    in.look_at = kNoEntity;
  }
  in.tx = lx(in.tx);
  in.ax = lx(in.ax);
  in.look_x = lx(in.look_x);
  in.put_x = lx(in.put_x);
  in.wx = lx(in.wx);
  if (!in.ask.empty()) in.ask_x = lx(in.ask_x);  // Quest 19
  return in;
}

void Mind::came_to_floor(int f, Tick t, float bx, float by) {
  const int was = floor_;
  // Her first tick, or the first since waking from a saved mind: she is
  // where she is, no stairs taken.
  const bool waking = clock_ == 0 || woke_;
  woke_ = false;
  const bool fresh = floor_new(f);
  if (!waking) floors_been_.insert(was);
  // How far she has got, a floor at a time (the places a look around may go).
  reach_by_floor_[was] = {reach_min_x_, reach_max_x_, reach_min_y_, reach_max_y_};
  auto it = reach_by_floor_.find(f);
  if (it != reach_by_floor_.end()) {
    reach_min_x_ = it->second[0];
    reach_max_x_ = it->second[1];
    reach_min_y_ = it->second[2];
    reach_max_y_ = it->second[3];
  } else {
    reach_min_x_ = 1e9f;
    reach_max_x_ = -1e9f;
    reach_min_y_ = 1e9f;
    reach_max_y_ = -1e9f;
  }
  floor_ = f;
  floors_been_.insert(f);
  floor_arrived_ = true;
  if (fresh) quiet_on_[f] = 0;
  // Her way here, how far she gets in a tick, the body's stuck check: all
  // of the last floor.
  has_last_pos_ = false;
  still_since_ = -1;
  trail_.clear();
  trail_place_ = -1;
  came_by_door_at_ = -1000;
  if (waking || f == was) return;
  climbs_ += std::abs(f - was);
  // q40: she is off that floor (by its stairs, or the body's own way): its count starts again, and its stairs are hers.
  stairs_nowhere_.erase(was);
  stairs_be_.erase(std::remove_if(stairs_be_.begin(), stairs_be_.end(), [was](const StairsBe& o) { return o.floor == was; }), stairs_be_.end());
  const char* way = f > was ? "up the stairs, to the floor above" : "down the stairs, to the floor below";
  journal_.log(t, std::string(way) + fmt(" (my body's floor %.0f)", static_cast<double>(f)) + (fresh ? ": a floor I have not been on" : ""));
  // Quest 9 (the user's: "she does seem to actually go to the stairs now,
  // but gets timid halfway up ... when she decides to do something, she
  // follows through"): the body says she is on the next floor partway up
  // the flight (on the headset, her feet 2.5 m up a 3.5 m story; going
  // down, 1 m below the top), and with the climb done there she stood on
  // the stairs with nothing of the floor in view. What is left of the climb
  // is a walk to the stairs' spot on this floor: the landing, off the stairs.
  if (has_goal_ && goal_.act == Act::Explore && goal_.climb != 0 && floor_of_x(goal_.tx) == was) {
    goal_.tx = floor_local_x(goal_.tx) + kFloorShift * static_cast<float>(f);
    goal_.climb = 0;
    goal_.target = kNoEntity;  // the stairs she took are on the floor she left: this is a walk to a spot
    landing_walk_ = true;
    landing_up_ = f > was;
    landing_since_ = goal_since_;
  } else if (!(has_goal_ && (goal_.act == Act::GoToDock || goal_.home))) {
    if (has_goal_ && is_move(goal_.act) && floor_of_x(goal_.tx) == was) {
      // Taken to another floor with a goal on the one she left (carried, or
      // the body's own way): it stays there (Quest 9: nothing on another
      // floor is gone to but her dock, so it could only time out, holding
      // its thing's record in RAM a floor away meanwhile).
      journal_.log(t, "what I was doing (" + intent_phrase(goal_, false) + ") is on the floor I left: I leave it there");
      abandon_goal_habit();
      has_goal_ = false;
    }
    // On the next floor by the stairs with no climb under way (on the
    // headset a walk to someone she went to find took her up the flight: the
    // body's way to a spot it put on the floor above), by the stairs she
    // knows on the floor she left: she is on the flight, short of the
    // landing, as after a climb. The rest of it first: off the stairs.
    // (Quest 11: so too with a tick's act as her goal as the flight ended,
    // a touch of the stairs or a word on the way up: in a tower life she
    // touched the stairs as she went down them, came off the flight with
    // that her goal, and stood on it 30 ticks with nothing of the floor in
    // view.)
    if (has_goal_ && !is_move(goal_.act)) {
      abandon_goal_habit();
      has_goal_ = false;
    }
    if (!has_goal_) {
      const EntityRecord* st = nullptr;
      float best = kFlightNear;
      for (const auto& e : mem_.entities) {
        if (e.person || e.seen == 0 || floor_of_x(e.lx) != was || stairs_go(e.id) == 0) continue;
        const float d = dist(floor_local_x(e.lx), e.ly, bx, by);
        if (d < best) {
          best = d;
          st = &e;
        }
      }
      if (st != nullptr && best > kLandingReach) {  // (carried to the landing itself, she is off the stairs already)
        Intent off;
        off.act = Act::Explore;
        off.tx = floor_local_x(st->lx) + kFloorShift * static_cast<float>(f);
        off.ty = st->ly;
        goal_ = off;
        goal_why_ = "off the stairs to the landing";
        goal_kind_ = kPlain;
        has_goal_ = true;
        goal_since_ = clock_;
        at_goal_since_ = -1;
        goal_open_ = false;        // nothing to learn from: the rest of a flight
        goal_habit_open_ = false;
        landing_walk_ = true;
        landing_up_ = f > was;
        landing_since_ = goal_since_;
      }
    }
  }
}

bool Mind::floor_new(int f) const {
  if (f == floor_) return false;
  for (const auto& r : mem_.rooms)
    if (r.floor == f && r.last_in >= 0) return false;
  return true;
}

bool Mind::thing_to_look_at(const EntityRecord& e) const {
  // Quest 19: a mundane thing she is going back to, to ask her advisor about, is one to go to though she has looked at it.
  const bool back = !to_understand_.empty() && to_understand_.count(e.id) > 0;
  if (e.person || e.seen == 0 || e.id == mem_.dock || (looked_at(e) && !back)) return false;
  if (!back && known_by_kind(e)) return false;  // Quest 17: one more of a kind she knows is not a lead
  if (!back && rooms_mode_ && noted(e.id) && !later_has_come_) return false;  // Quest 11: noted for later, not a lead now
  if (mem_.trait(e.id, "kind") == "dock") return false;  // a second record of the dock (read another colour from afar) is the dock too
  if (e.specific_fear > virtues_.avoid_threshold() || leaving_be(e.id) || gone_.count(e.id)) return false;
  auto lt = look_tries_.find(e.id);
  if (lt != look_tries_.end() && lt->second >= 2) return false;  // let be: as good a look as she can get
  return true;
}

bool Mind::more_in_room(const Room& r) const {
  for (const auto& m : r.more)
    if (!m.seen && m.tries < 3) return true;  // a part not seen, not yet let be
  for (const auto& e : mem_.entities)
    if (e.last_place == r.place && thing_to_look_at(e)) return true;
  for (const auto& L : later_)
    if (L.tries < 3 && (L.thing != kNoEntity ? mem_.tag(L.thing).last_place == r.place : (r.known() && r.holds(L.x, L.y, 0.f)))) return true;
  return false;
}

bool Mind::room_investigated(const Room& r) const {
  // Quest 8: been in it long enough to have looked around (a room entered
  // and left in a few ticks is not seen through), and nothing left to see.
  return r.last_in >= 0 && r.ticks_in >= kSettledTicks && !more_in_room(r);
}

PlaceId Mind::door_beyond(const Room& r, size_t k, bool& known) const {
  // The room beyond a doorway of r: the one she came through it to, or
  // else the known room whose walls hold the spot a step and a half past
  // it. Known false: no room she knows is there.
  known = true;
  if (r.beyond(k) >= 0) return r.beyond(k);
  const auto& d = r.doors[k];
  const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
  float nx = -(d.y1 - d.y0), ny = d.x1 - d.x0;
  const float nl = std::sqrt(nx * nx + ny * ny);
  if (nl < 1e-3f) return r.place;  // no doorway to speak of: nowhere beyond it
  nx /= nl;
  ny /= nl;
  for (float side : {1.f, -1.f}) {
    const PlaceId p = mem_.room_of_spot(mx + 1.5f * side * nx, my + 1.5f * side * ny, r.place, 0.f);
    if (p == r.place) continue;  // its own side
    if (p < 0 || mem_.room(p) == nullptr) known = false;
    return p;
  }
  return r.place;
}

bool Mind::door_leads_on(const Room& r, size_t k) const {
  bool known = false;
  const PlaceId b = door_beyond(r, k, known);
  if (!known) return true;  // a room she has not learned
  if (b == r.place) return false;
  const Room* there = mem_.room(b);
  return there != nullptr && !room_investigated(*there);
}

bool Mind::more_on_floor(int f) const {
  for (const auto& r : mem_.rooms) {
    if (r.floor != f || r.last_in < 0) continue;
    for (size_t k = 0; k < r.doors.size(); ++k)
      if (door_leads_on(r, k)) return true;
    if (more_in_room(r)) return true;  // Quest 7: a thing not looked at up close is a lead too
  }
  return false;
}

Mind::Lead Mind::nearest_lead(const Observation& obs) const {
  // The nearest lead on her floor outside the room she is in (Quest 7, the
  // user's rule: "any doorways to rooms from there not investigated should
  // be noted and checked out as well"): a thing in a room she has been in
  // not yet looked at up close, a part of one not seen, or a doorway of one
  // to a room not fully investigated, a step and a half beyond the opening.
  Lead best;
  float best_d = 1e9f;
  auto offer = [&](float x, float y, EntityId thing, PlaceId room, const std::string& what) {
    const float d = dist(obs.x, obs.y, x, y);
    if (d < 0.6f || d >= best_d) return;
    best_d = d;
    best.found = true;
    best.thing = thing;
    best.x = x;
    best.y = y;
    best.room = room;
    best.what = what;
  };
  for (const auto& r : mem_.rooms) {
    if (r.floor != floor_ || r.last_in < 0 || r.place == place_) continue;
    for (const auto& e : mem_.entities)
      if (e.last_place == r.place && thing_to_look_at(e)) offer(e.lx, e.ly, e.id, r.place, "a thing there I have not looked at up close");
    for (const auto& m : r.more)
      if (!m.seen && m.tries < 3) offer(m.x, m.y, kNoEntity, r.place, "a part of it I have not seen");
    for (size_t k = 0; k < r.doors.size(); ++k) {
      if (!door_leads_on(r, k)) continue;
      bool known = false;
      if (door_beyond(r, k, known) == place_) continue;  // it leads to the room she is in: no lead out of it (she walked to the far side of one and back, by turns, 69 times)
      const auto& d = r.doors[k];
      const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
      float nx = -(d.y1 - d.y0), ny = d.x1 - d.x0;
      const float nl = std::sqrt(nx * nx + ny * ny);
      if (nl < 1e-3f) continue;
      nx /= nl;
      ny /= nl;
      // The side away from that room: the one its edges do not hold (an
      // edgeless room holds everything: then either).
      const float ax = mx + 1.5f * nx, ay = my + 1.5f * ny, bx = mx - 1.5f * nx, by = my - 1.5f * ny;
      const bool a_in = r.holds(ax, ay, 0.f), b_in = r.holds(bx, by, 0.f);
      if (a_in && !b_in) offer(bx, by, kNoEntity, r.place, "its doorway to a room I have not learned");
      else offer(ax, ay, kNoEntity, r.place, "its doorway to a room I have not learned");
    }
  }
  return best;
}

bool Mind::floor_quiet(int f) const {
  auto it = quiet_on_.find(f);
  if (it != quiet_on_.end() && it->second >= kFloorQuiet) return true;
  auto ot = ticks_on_.find(f);
  return ot != ticks_on_.end() && ot->second >= kFloorLong;
}

bool Mind::floor_open(int f) const {
  if (!floor_quiet(f) && more_on_floor(f)) return true;
  // Its stairs to a floor she has not been on.
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0) continue;
    const Room* r = mem_.room(e.last_place);
    if (r == nullptr || r->floor != f) continue;
    const int goes = stairs_go(e.id);
    if (((goes & 1) && floor_new(f + 1)) || ((goes & 2) && floor_new(f - 1))) return true;
  }
  return false;
}

bool Mind::stairs_let_be(const EntityRecord& e) const {
  for (const auto& b : stairs_be_)
    if (clock_ < b.until && floor_of_x(e.lx) == b.floor && dist(e.lx, e.ly, b.x, b.y) < kSameStairs) return true;
  return false;
}

int Mind::stairs_go(EntityId id) const {
  if (!mem_.has_trait(id, "kind", "stairs")) return 0;
  const std::string g = mem_.trait(id, "goes");
  return g == "up" ? 1 : (g == "down" ? 2 : (g == "up and down" ? 3 : 0));
}

// ------------------------------------------------ Quest 29: her trouble memory
float Mind::trouble_weight(const std::string& key) const {
  const auto f = troubles_.find(key);
  if (f == troubles_.end()) return 0.f;
  const double age = static_cast<double>(clock_ - f->second.last);
  return f->second.weight * static_cast<float>(std::pow(0.5, std::max(0.0, age) / static_cast<double>(kTroubleHalf)));
}

void Mind::add_trouble(const std::string& key, float w) {
  TroubleMark& m = troubles_[key];
  m.weight = std::clamp(trouble_weight(key) + w, -0.5f, 3.f);
  m.last = clock_;
  if (w > 0.f) m.times++;
  else m.goods++;
}

std::vector<std::string> Mind::trouble_keys(const Intent& it) const {
  std::vector<std::string> keys;
  keys.push_back(progress_key(it));
  if (it.target != kNoEntity && it.target < static_cast<EntityId>(mem_.entities.size())) {
    const std::string k = mem_.trait(it.target, "kind");
    if (!k.empty() && k != "dock") keys.push_back("k" + k);
    const int r = mem_.entity(it.target).last_place;
    if (r >= 0) keys.push_back("r" + std::to_string(r));
  } else if (place_ >= 0 && floor_of_x(it.tx) == floor_) {
    keys.push_back("r" + std::to_string(place_));
  }
  if (it.climb != 0) keys.push_back(fmt("f%.0f", static_cast<double>(floor_ + it.climb)));  // a floor that cut her off
  return keys;
}

float Mind::trouble_of(const Intent& it) const {
  if (!learn_trouble_on_ || troubles_.empty()) return 0.f;
  static const float level[] = {1.f, 0.6f, 0.4f, 0.6f};
  const auto keys = trouble_keys(it);
  // A room that cost her weighs on going into it, not on a walk within the room she is in already (15 December: in
  // the soak's one-room worlds a walk round the stove that got her nowhere weighed down every look around there, and
  // she went to and fro between backing away from the stove and her dock, ten times running).
  const std::string here = place_ >= 0 ? "r" + std::to_string(place_) : std::string();
  float w = 0.f;
  for (size_t i = 0; i < keys.size(); ++i)
    if (keys[i] != here) w += level[std::min<size_t>(i, 3)] * trouble_weight(keys[i]);
  return std::clamp(w, -0.5f, 1.5f);
}

void Mind::note_trouble(Trouble kind, EntityId target, const std::string& spot_key, float cost, const Observation& obs) {
  (void)obs;
  if (!learn_trouble_on_) return;
  Intent g = goal_;
  g.target = target;
  if (kind == Trouble::CutOff) {  // the floor she is on, and the room she is in
    g = Intent{};
    g.act = Act::Explore;
    g.tx = obs.x;
    g.ty = obs.y;
  }
  TroubleEvent ev;
  ev.keys = trouble_keys(g);
  if (!spot_key.empty()) ev.keys[0] = spot_key;
  if (kind == Trouble::CutOff) ev.keys.push_back(fmt("f%.0f", static_cast<double>(floor_)));
  static const float level[] = {1.f, 0.5f, 0.3f, 1.f};
  for (size_t i = 0; i < ev.keys.size(); ++i) add_trouble(ev.keys[i], cost * level[std::min<size_t>(i, 3)]);
  ev.what = kind == Trouble::CutOff ? fmt("being cut off from my dock on floor %.0f", static_cast<double>(floor_))
                                    : (target != kNoEntity ? "going to " + mem_.name_of(target) : std::string("a walk over there"));
  ev.alts = goal_alts_;
  ev.cost = cost;
  ev.when = clock_;
  if (trouble_events_.size() >= 32) trouble_events_.erase(trouble_events_.begin());
  trouble_events_.push_back(ev);
  troubles_noted_++;
}

void Mind::note_mapping_trouble(const std::string& about, const std::string& kind, float cost) {
  if (!learn_trouble_on_ || about.empty() || kind.empty()) return;
  add_trouble("m" + about + ">" + kind, cost);
  TroubleEvent ev;
  // q45c: the need in her words ("for washing hands"), not its key ("wash|clean hand", as his q45 run had it).
  const std::string words = need_words_of(about);
  const std::string for_it = words.empty() ? "for " + about : words;
  ev.what = "taking " + plural_of(kind) + " " + for_it;
  ev.keys.push_back("m" + about + ">" + kind);
  ev.cost = cost;
  ev.when = clock_;
  if (trouble_events_.size() >= 32) trouble_events_.erase(trouble_events_.begin());
  trouble_events_.push_back(ev);
  troubles_noted_++;
  journal_.log(now_, "I took " + plural_of(kind) + " to be " + for_it + ", and it was not so: I will think of them less for it");
}

void Mind::review_troubles() {
  // The reflection lane's second job (Quest 29): her worst trouble not yet thought over, and what else she had.
  TroubleEvent* worst = nullptr;
  for (auto& ev : trouble_events_)
    if (!ev.reviewed && (worst == nullptr || ev.cost * (1.f + trouble_weight(ev.keys[0])) > worst->cost * (1.f + trouble_weight(worst->keys[0])))) worst = &ev;
  if (worst == nullptr) return;
  worst->reviewed = true;
  troubles_reviewed_++;
  std::string line = "thinking back on " + worst->what + ": it cost me";
  for (const auto& alt : worst->alts) {
    if (trouble_weight(alt.first) > 0.2f) continue;  // a choice that cost her too is no better
    add_trouble(alt.first, -0.25f * worst->cost);
    line += ". I could have tried " + alt.second + " instead: next time I would try that first";
    break;
  }
  journal_.log(now_, line);
}

// ------------------------------------------------ Quest 29: the progress watcher
std::string Mind::progress_key(const Intent& g) const {
  if (g.target != kNoEntity && g.target < static_cast<EntityId>(mem_.entities.size())) return "e" + std::to_string(g.target);
  return fmt("s%.0f:%.0f:%.0f", static_cast<double>(floor_of_x(g.tx)), std::floor(floor_local_x(g.tx) / 2.f), std::floor(g.ty / 2.f));
}

bool Mind::progress_let_be(const Intent& it) const {
  if (progress_be_.empty() || it.act == Act::GoToDock || it.climb != 0) return false;
  const auto f = progress_be_.find(progress_key(it));
  return f != progress_be_.end() && clock_ < f->second;
}

void Mind::watch_progress(const Observation& obs) {
  if (learn_trouble_on_ && clock_ >= next_review_ && reflex_ == ReflexState::Normal) {  // Quest 29: thinking back, now and then
    next_review_ = clock_ + kReviewTicks;
    if (emergencies_.empty()) review_troubles();
  }
  if (!progress_watch_on_) return;
  const bool watched = has_goal_ && is_move(goal_.act) && goal_.act != Act::GoToDock && !goal_.home && goal_.climb == 0 &&
                       !on_landing_walk() && !call_walk() && follow_.who == kNoEntity && lead_.who == kNoEntity &&
                       reflex_ == ReflexState::Normal && at_goal_since_ < 0 && !asleep_ && is_move(prev_intent_.act) &&
                       prev_intent_.act != Act::Retreat;
  if (!watched) {
    // A walk she was watching that ended at its goal: a good mark on what it was to (Quest 29: weights fade with success).
    if (pw_on_ && learn_trouble_on_ && has_goal_ && at_goal_since_ >= 0 && progress_key(goal_) == pw_key_)
      for (const auto& k : trouble_keys(goal_))
        if (trouble_weight(k) > 0.f) add_trouble(k, -0.5f * trouble_weight(k));
    pw_on_ = false;
    return;
  }
  const bool named = goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size());
  float tx = goal_.tx, ty = goal_.ty;
  if (named) {
    tx = mem_.entity(goal_.target).lx;
    ty = mem_.entity(goal_.target).ly;
  }
  const float left = way_to(tx, ty, obs);
  const std::string key = progress_key(goal_);
  if (!pw_on_ || key != pw_key_) {
    pw_on_ = true;
    pw_key_ = key;
    pw_best_ = left;
    pw_best_at_ = pw_since_ = clock_;
    pw_bumps_ = 0;
    pw_x0_ = tx;
    pw_y0_ = ty;
    goal_alts_.clear();
    for (const auto& al : alts_now_)
      if (al.first != key) goal_alts_.push_back(al);
    return;
  }
  if (obs.body.collision || obs.body.pushed) pw_bumps_++;
  if (left < pw_best_ - kProgressGain) {
    pw_best_ = left;
    pw_best_at_ = clock_;
    return;
  }
  // A walk like one that cost her before gets less of her patience (Quest 29: her trouble memory), never under half.
  const Tick patience = learn_trouble_on_ ? static_cast<Tick>(static_cast<float>(kProgressTicks) * (1.f - 0.5f * std::clamp(trouble_of(goal_), 0.f, 1.f)))
                                          : kProgressTicks;
  if (clock_ - pw_best_at_ < patience) return;
  // No closer: why, as best she can tell; then another way (it waits a while, longer each time), and the second
  // time, words to someone in earshot.
  const bool moved = dist(tx, ty, pw_x0_, pw_y0_) > 2.f;
  const std::string why = pw_bumps_ > kProgressTicks / 4 ? "something keeps getting in my way"
                          : moved                         ? "it keeps moving"
                                                          : "the way I am going does not take me there";
  const std::string what = named ? mem_.name_of(goal_.target) : fmt("over by (%.0f, %.0f)", lx(goal_.tx), goal_.ty);
  const int n = ++progress_times_[key];
  progress_be_[key] = clock_ + (std::min)(Tick{8} * kLeaveBeTicks, kLeaveBeTicks * (Tick{1} << (std::min)(n - 1, 3)));
  no_progress_++;
  journal_.log(now_, "I am getting no closer to " + what + fmt(" (%.0f m, for %.0f ticks): ", static_cast<double>(left), static_cast<double>(clock_ - pw_best_at_)) +
                         why + fmt(". I try another way and leave it be a while (%.0f times now)", static_cast<double>(n)));
  note_trouble(Trouble::Reach, goal_.target, named ? std::string() : key, why == "it keeps moving" ? 0.3f : 0.6f, obs);
  if (n >= 2 && !progress_asked_.count(key)) {
    if (const Visible* pv = nearest_person(kHearRange)) {
      if (!(named && pv->id == goal_.target)) {
        progress_asked_.insert(key);
        to_say_.push_back(PendingSay{pv->id, "", "I cannot find a way to " + (named ? mem_.name_of(goal_.target) : std::string("there")) + ". Could you show me a way?"});
        journal_.log(now_, "asking " + mem_.name_of(pv->id) + " for a way to " + what + ", in words");
      }
    }
  }
  spark(kFrustration, 0.1f);
  abandon_goal_habit();  // the way's doing, not hers: no credit or blame (her trouble memory has it)
  has_goal_ = false;
  pw_on_ = false;
}

// ------------------------------------------------ Quest 29: attention
void Mind::open_exchange(EntityId who, const std::string& why) {
  if (!attention_on_ || who == kNoEntity) return;
  if (exch_who_ != who) {
    exch_who_ = who;
    exchanges_++;
    journal_.log(now_, mem_.name_of(who) + " " + why + ": I give them my attention until we are done");
  }
  exch_last_ = clock_;
  exch_unseen_ = 0;
}

void Mind::settle_exchange(const std::string& line) {
  if (exch_who_ == kNoEntity) return;
  exch_who_ = kNoEntity;
  if (!line.empty()) journal_.log(now_, line + ": I go back to what I was doing");
}

void Mind::tend_exchange(const Observation& obs) {
  if (!attention_on_) {
    exch_who_ = kNoEntity;
    return;
  }
  if (exch_who_ == kNoEntity) return;
  for (const auto& ps : to_say_)
    if (ps.to == exch_who_) exch_last_ = clock_;  // her own words to them keep it open too
  const std::string name = mem_.name_of(exch_who_);
  if (!emergencies_.empty()) return settle_exchange("something needs me at once; " + name + " will have to wait");
  if (visible_of(exch_who_) == nullptr) {
    // Out of her sight beside her (behind her, a step off) is still with her: gone is out of sight and away.
    const auto& pe = mem_.entity(exch_who_);
    const bool away = floor_of_x(pe.lx) != floor_ || dist(lx(pe.lx), pe.ly, lx(obs.x), obs.y) > 6.f;
    if (++exch_unseen_ >= kExchangeUnseen && away) return settle_exchange(name + " is out of my sight");
  } else {
    exch_unseen_ = 0;
  }
  // A request of theirs under way is the exchange's end: her doing it is what they wanted.
  for (const auto& n : affect_.needs)
    if (n.person == exch_who_ && n.request) return settle_exchange("");
  if (follow_.who == exch_who_ || lead_.who == exch_who_) return settle_exchange("");
  if (clock_ - exch_last_ >= kExchangeQuiet) settle_exchange(name + " has said nothing more");
}

// ------------------------------------------------ Quest 29: the battery budget
bool Mind::trip_affordable(const Intent& it, const Observation& obs, float* need) const {
  if (!budget_on_ || it.climb == 0 || mem_.dock == kNoEntity || obs.body.docked) return true;
  const auto& dk = mem_.entity(mem_.dock);
  const int dock_floor = floor_of_x(dk.lx), to = floor_ + it.climb;
  if (std::abs(to - dock_floor) <= std::abs(floor_ - dock_floor)) return true;  // toward her dock, or no further: nothing to budget
  // The way home from that floor: from its stairs (where these come out) up or down the flights to her dock's floor,
  // and on from the stairs there to her dock, the walls allowed for as her own guess does (way_to's 1.3).
  const float flights = 8.f * static_cast<float>(std::abs(to - dock_floor));
  const float on_dock_floor = dist(floor_local_x(it.tx), it.ty, floor_local_x(dk.lx), dk.ly) * 1.3f;
  const float way = flights + on_dock_floor;
  const float cost_home = (way / std::max(0.2f, speed_est_)) * drain_est_ * home_way_scale_ * 1.25f;
  const float stay = drain_est_ * static_cast<float>(kTripStayTicks) * 0.5f;  // a while there, walking half of it
  const float n = reflex_cfg_.tired_at + cost_home + stay + kTripReserve;
  if (need != nullptr) *need = n;
  return obs.body.battery >= n;
}

// ------------------------------------------------ Quest 29: a way home
int Mind::dock_floor_dir() const {
  if (mem_.dock == kNoEntity) return 0;
  const int f = floor_of_x(mem_.entity(mem_.dock).lx);
  return f > floor_ ? 1 : (f < floor_ ? -1 : 0);
}

void Mind::watch_way_home(const Observation& obs) {
  if (!way_home_on_) return;
  const bool was = cut_off_;
  if (obs.body.docked) {
    cut_off_ = home_stalled_ = rest_said_ = wind_stop_said_ = false;
    cut_by_route_ = stall_in_wind_ = wind_given_up_ = false;
    wind_try_at_ = -1;
    wind_try_best_ = 1e9f;
    if (obs.body.battery >= 99.f) budget_said_.clear();  // the battery budget: said again after a full charge
    no_route_since_ = home_best_at_ = -1;
    home_best_ = 1e9f;
    if (was) journal_.log(now_, "on my dock again");
    return;
  }
  if (prev_intent_.act == Act::Wait && was && tired_latched_) rests_cut_off_++;
  // The body's word: it has told her its way home before, and now tells her none.
  if (obs.home_route >= 0.f) {
    home_route_seen_ = true;
    no_route_since_ = -1;
  } else if (home_route_seen_ && no_route_since_ < 0) {
    no_route_since_ = clock_;
  }
  const bool no_route = home_route_seen_ && no_route_since_ >= 0 && clock_ - no_route_since_ >= kNoRouteTicks;
  // Her own watch: a walk home that gets her no closer. (Any walk home, chosen or the wind-down's: on the headset
  // the body's way can stop short of the dock with no word that it does.)
  if (home_stalled_ && (floor_ != stall_floor_ || clock_ - home_stalled_at_ >= kHomeRetryTicks)) home_stalled_ = false;  // a new floor, or a while: try it again
  if (prev_intent_.act == Act::GoToDock && (mem_.dock != kNoEntity || obs.home_route >= 0.f)) {
    float left = obs.home_route;
    if (left < 0.f) {
      const auto& dk = mem_.entity(mem_.dock);
      left = way_to(dk.lx, dk.ly, obs);
    }
    if (home_best_at_ < 0 || left < home_best_ - kHomeStallGain) {
      home_best_ = left;
      home_best_at_ = clock_;
    } else if (clock_ - home_best_at_ >= kHomeStallTicks && !home_stalled_) {
      home_stalled_ = true;
      home_stalled_at_ = clock_;
      stall_in_wind_ = winding_down_;
      stall_floor_ = floor_;
      journal_.log(now_, fmt("I am getting no closer to my dock (%.0f m from it for %.0f ticks)", static_cast<double>(left),
                             static_cast<double>(clock_ - home_best_at_)));
      home_best_at_ = -1;
      home_best_ = 1e9f;
    }
  } else {
    home_best_at_ = -1;
    home_best_ = 1e9f;
  }
  cut_off_ = no_route || home_stalled_;
  cut_by_route_ = no_route;
  if (cut_off_ && !was) {
    cut_offs_++;
    note_trouble(Trouble::CutOff, kNoEntity, std::string(), 1.f, obs);
    journal_.log(now_, std::string("I cannot get to my dock from here (") + (no_route ? "my body knows no way home" : "I get no closer to it") +
                           "): I will find my own way back");
  } else if (!cut_off_ && was) {
    rest_said_ = wind_stop_said_ = false;
    stall_in_wind_ = wind_given_up_ = false;
    wind_try_at_ = -1;
    wind_try_best_ = 1e9f;
    journal_.log(now_, no_route_since_ < 0 && obs.home_route >= 0.f ? "my body knows the way home again" : "I will try the way home again");
  }
}

float Mind::way_to(float x, float y, const Observation& obs) const {
  const int f = floor_of_x(x);
  if (f == floor_) return dist(obs.x, obs.y, x, y);
  return dist(lx(obs.x), obs.y, lx(x), y) + 8.f * static_cast<float>(std::abs(f - floor_));  // a flight, about 8 m
}

// ------------------------------------------------ Tifa on the Quest 11
// The user's rule of 11 November (after the q17 run, where she stood going
// over one small area for hours): "she should see something new, decide if
// it looks interesting, if not, then log it as something to check out
// later, ... once all interesting things are known to her in the room, she
// decides if the uninteresting things in that room are still not very
// interesting and wants to check out another room she sees a doorway for".

float Mind::q11_dice(std::uint64_t salt) const {
  // Dice of their own, from her seed, her clock and what is being decided:
  // nothing is drawn from rng_, so every older stream runs as it did.
  std::mt19937_64 dice(seed_ * 0xA24BAED4963EE407ull + 0x9FB21C651E98DF25ull * (salt + 1) + static_cast<std::uint64_t>(clock_));
  return static_cast<float>(dice() >> 40) / 16777216.f;
}

// ------------------------------------------------ Quest 25: the weighted choice
float Mind::soft_dice() const {
  // Dice of their own, as q11_dice's: her seed, her clock and the count of her throws. Nothing is drawn from rng_.
  std::mt19937_64 dice(seed_ * 0xC2B2AE3D27D4EB4Full + 0x165667B19E3779F9ull * (static_cast<std::uint64_t>(soft_rolls_) + 1) + static_cast<std::uint64_t>(clock_));
  return static_cast<float>(dice() >> 40) / 16777216.f;
}

float Mind::choice_warmth() const {
  const bool someone_needs_me = std::any_of(affect_.needs.begin(), affect_.needs.end(), [this](const Need& n) { return presses(n); });
  return soft_warmth(someone_needs_me, {});
}

size_t Mind::soft_pick(const std::vector<float>& scores, float warmth, float u, std::vector<double>* shares) {
  if (scores.empty()) return 0;
  // Shares in double, each against the best score (so none overflows), walked with the one throw.
  float best = scores[0];
  for (const float v : scores) best = (std::max)(best, v);
  std::vector<double> share(scores.size());
  double total = 0.0;
  for (size_t i = 0; i < scores.size(); ++i) {
    share[i] = std::exp((static_cast<double>(scores[i]) - static_cast<double>(best)) / static_cast<double>((std::max)(warmth, 1e-6f)));
    total += share[i];
  }
  const double at = static_cast<double>(clamp01(u)) * total;
  size_t pick = scores.size() - 1;
  double run = 0.0;
  for (size_t i = 0; i < scores.size(); ++i) {
    run += share[i];
    if (at < run) {
      pick = i;
      break;
    }
  }
  if (shares != nullptr) {
    shares->resize(scores.size());
    for (size_t i = 0; i < scores.size(); ++i) (*shares)[i] = share[i] / total;
  }
  return pick;
}

float Mind::soft_warmth(bool someone_needs_me, const std::vector<Candidate>& cands) const {
  // The stakes: the higher, the colder. Someone in serious need, something wrong, her battery, something unexpected
  // she is looking into (from when she notices it until it is settled), going back to what an emergency broke
  // into: no dice.
  if (someone_needs_me || !emergencies_.empty() || affect_.tired > 0.f) return 0.f;
  if (has_novelty_ || (resume_check_ && has_interrupted_)) return 0.f;
  // Nor with one of these worth doing on the list: an act of help or the way to one (an offer, going to someone
  // who may need her, going back as she said she would: her word is not for dice), a person's word to her,
  // something to back away from, her dock.
  for (const auto& c : cands) {
    if (c.score < 0.02f) continue;
    if (c.helps || c.toward_help || c.kind == kRequest || c.intent.act == Act::Retreat || c.intent.act == Act::GoToDock) return 0.f;
  }
  // What she feels is at stake cools the throw by as much as she feels it.
  const float stakes = clamp01((std::max)(feelings_.level(kFear), feelings_.level(kWorry)));
  // The temperature is hers: her J/P letter (a P warmer, a J cooler), and her mood (curious, wondering or wanting
  // to explore warmer; calm cooler).
  const float letter = 1.f + kSoftLetter * (personality_.jp - 0.5f);
  const float restless = clamp01((std::max)((std::max)(affect_.deficit[kCuriosity], explore_want_), feelings_.level(kWonder)));
  const float mood = 1.f + kSoftMood * (restless - 0.5f);
  return kSoftBase * soft_scale_ * letter * mood * (1.f - stakes);
}

float Mind::feel_like_more() const {
  // How she feels about looking at more: curiosity's want and her want to
  // explore, lifted by wonder and joy, lowered by sadness.
  return clamp01(0.5f * affect_.deficit[kCuriosity] + 0.3f * explore_want_ + 0.3f * feelings_.mood[kWonder] + 0.2f * feelings_.mood[kJoy] -
                 0.3f * feelings_.mood[kSadness]);
}

float Mind::alike_needed() const {
  // An S takes two things for one kind only when they match closely, an N
  // more loosely; feeling like more, she finds differences sooner.
  return std::min(0.97f, 0.84f + 0.12f * (1.f - personality_.sn) + 0.03f * feel_like_more());
}

bool Mind::matters(const EntityRecord& e) const {
  if (stairs_go(e.id) != 0 || e.moves > 0 || e.hurt_count > 0 || (e.suspected != kNoEntity && !e.verified_not) || !e.claims.empty()) return true;
  for (const auto& L : later_)
    if (L.thing == e.id) return true;
  return false;
}

EntityId Mind::alike_taken_up(const EntityRecord& e, bool looked_only) const {
  // The thing most like this one that she has looked at up close (or, not
  // looked_only, has found interesting and is still going to), alike
  // enough to be the same kind to her.
  const QualitySet mine = e.stable();
  EntityId best = kNoEntity;
  float best_sim = alike_needed();
  for (const auto& o : mem_.entities) {
    if (o.id == e.id || o.person || o.seen == 0 || o.id == mem_.dock) continue;
    bool taken = looked_at(o);
    if (!taken && !looked_only) {
      auto it = interest_.find(o.id);
      auto lt = look_tries_.find(o.id);
      taken = it != interest_.end() && (it->second == kInteresting || it->second == kWhim) && !(lt != look_tries_.end() && lt->second >= 2) && !gone_.count(o.id);
    }
    if (!taken) continue;
    const float sim = set_similarity(mem_.qs, mine, o.stable());
    if (sim >= best_sim) {
      best_sim = sim;
      best = o.id;
    }
  }
  return best;
}

void Mind::judge_interest() {
  for (const auto& v : visible_) {
    if (!v.clear || v.id == mem_.dock) continue;
    const auto& e = mem_.entity(v.id);
    if (e.person || mem_.trait(v.id, "kind") == "dock") continue;
    auto it = interest_.find(v.id);
    if (it != interest_.end()) {
      // Noted, and now it matters (it moved, someone spoke of it, it hurt
      // her): interesting after all.
      if (it->second == kNoted && matters(e)) {
        it->second = kInteresting;
        taken_up_again_++;
        journal_.log(now_, mem_.name_of(v.id) + " matters now: interesting after all, a look up close when I can");
      }
      continue;
    }
    if (looked_at(e)) {  // known up close already: nothing to decide
      interest_[v.id] = kInteresting;
      continue;
    }
    const bool weighty = matters(e);
    const EntityId like = weighty ? kNoEntity : alike_taken_up(e, false);
    if (like != kNoEntity) {
      interest_[v.id] = kNoted;
      noted_count_++;
      journal_.log(now_, mem_.name_of(v.id) + " looks like " + mem_.name_of(like) +
                             (looked_at(mem_.tag(like)) ? ", which I have looked at up close" : ", which I am going to look at") + ": not interesting now, noted for later");
    } else {
      interest_[v.id] = kInteresting;
      journal_.log(now_, mem_.name_of(v.id) + (weighty ? " matters to me" : " is unlike anything I have looked at up close") + ": interesting, a look up close when I can");
    }
  }
}

bool Mind::interesting_left(const Room& r) const {
  for (const auto& e : mem_.entities)
    if (e.last_place == r.place && thing_to_look_at(e)) return true;
  return false;
}

bool Mind::second_look(Room& r) {
  // The room's interesting things are all looked at (the user: "once all
  // interesting things are known to her in the room, she decides if the
  // uninteresting things in that room are still not very interesting and
  // wants to check out another room she sees a doorway for"). Are the ones
  // she noted still not interesting? Once each stay; the dice (a whim, a
  // floor to go back to) once a room. True: one of them is worth a look now.
  if (r.place != place_) return false;
  const float avoid_th = virtues_.avoid_threshold();
  auto can_look = [&](const EntityRecord& e) {
    if (e.person || e.seen == 0 || !noted(e.id) || looked_at(e)) return false;
    if (e.specific_fear > avoid_th || leaving_be(e.id) || gone_.count(e.id)) return false;
    auto lt = look_tries_.find(e.id);
    return !(lt != look_tries_.end() && lt->second >= 2);
  };
  std::vector<EntityId> here, away;
  bool more = false;
  for (const auto& e : mem_.entities) {
    if (!can_look(e)) continue;
    if (e.last_place != r.place) {
      const Room* er = mem_.room(e.last_place);
      if (er != nullptr && er->last_in >= 0) away.push_back(e.id);  // in a room she has been in, on any floor
      continue;
    }
    // Nothing like it was looked at after all (the one she went for could
    // not be got to, or is another room's): this one, then.
    if (alike_taken_up(e, true) == kNoEntity) {
      interest_[e.id] = kInteresting;
      taken_up_again_++;
      journal_.log(now_, "nothing like " + mem_.name_of(e.id) + " has been looked at up close after all: a look at it now");
      more = true;
    } else {
      here.push_back(e.id);
    }
  }
  if (more) return true;
  if (can_ask() && back_to_mundane(r)) return true;  // Quest 19: a thing known only by its look, to ask about now
  if (!second_looked_.insert(r.place).second) return false;
  const float feel = feel_like_more();
  // A low chance, by how she feels, of a look at one of them after all.
  if (!here.empty() && q11_dice(11) < 0.04f + 0.12f * feel + 0.04f * personality_.jp) {
    const EntityId pick = here[static_cast<size_t>(q11_dice(12) * static_cast<float>(here.size())) % here.size()];
    interest_[pick] = kWhim;
    whims_++;
    journal_.log(now_, "the things I noted in " + place_name(r.place) + " are still not interesting, but I feel like a look at " + mem_.name_of(pick) + " after all");
    return true;
  }
  // A very low chance of one she noted somewhere else, another floor's too.
  if (!away.empty() && wish_dir() == 0 && q11_dice(13) < 0.01f + 0.03f * feel) {
    const EntityId pick = away[static_cast<size_t>(q11_dice(14) * static_cast<float>(away.size())) % away.size()];
    interest_[pick] = kWhim;
    whims_++;
    const auto& pe = mem_.tag(pick);
    const Room* pr = mem_.room(pe.last_place);
    const int pf = pr != nullptr ? pr->floor : floor_;
    journal_.log(now_, "I feel like a look at " + mem_.name_of(pick) + ", which I noted in " + place_name(pe.last_place) + (pf != floor_ ? " on " + floor_words(pf) : "") + ", after all");
    if (pf != floor_) {
      wish_floor_ = pf;
      wish_at_ = clock_;
      wish_why_ = "for a look at " + mem_.name_of(pick) + " after all";
    }
    return false;
  }
  // A low chance of going back to finish a floor she left with more to see
  // (a J more than a P): else on with this one.
  if (wish_dir() == 0 && more_on_floor(floor_)) {
    int back = kNoWish;
    for (const int f : floors_been_)
      if (f != floor_ && more_on_floor(f) && (back == kNoWish || std::abs(f - floor_) < std::abs(back - floor_))) back = f;
    if (back != kNoWish && q11_dice(15) < 0.04f + 0.12f * (1.f - personality_.jp)) {
      wish_floor_ = back;
      wish_at_ = clock_;
      wish_why_ = "back to " + floor_words(back) + ", to finish what I left there";
      went_back_++;
      journal_.log(now_, "nothing interesting is left in " + place_name(r.place) + ": before the rest of this floor, I go " + wish_why_);
    }
  }
  return false;
}

void Mind::weigh_stairs() {
  // Stairs to a floor she has not been on, known first: are they more
  // interesting than the rest of this floor? A P explores readily, a J
  // finishes what she is on; how she feels tips it. Once for each way.
  if (wish_floor_ != kNoWish && (wish_floor_ == floor_ || clock_ - wish_at_ > kWishLasts)) wish_floor_ = kNoWish;
  if (wish_dir() != 0) return;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0) continue;
    const int goes = stairs_go(e.id);
    if (goes == 0) continue;
    const Room* sr = mem_.room(e.last_place);
    if (sr == nullptr || sr->floor != floor_) continue;
    for (int dir = 1; dir >= -1; dir -= 2) {
      if (!(goes & (dir > 0 ? 1 : 2)) || !floor_new(floor_ + dir)) continue;
      if (!stairs_weighed_.insert({floor_, dir}).second) continue;
      if (!more_on_floor(floor_)) continue;  // this floor is done: the stairs are next anyway
      const float p = 0.15f + 0.5f * personality_.jp + 0.2f * feel_like_more();
      const std::string where = dir > 0 ? "the floor above" : "the floor below";
      if (q11_dice(21 + static_cast<std::uint64_t>(dir > 0 ? 0 : 1)) < p) {
        wish_floor_ = floor_ + dir;
        wish_at_ = clock_;
        wish_why_ = std::string("I would sooner see ") + where + " now than the rest of this one";
        stairs_early_++;
        journal_.log(now_, std::string("stairs ") + (dir > 0 ? "up" : "down") + " to a floor I have not seen: that interests me more than the rest of this floor. Once this room is done, " +
                               (dir > 0 ? "up" : "down") + " I go");
        return;
      }
      journal_.log(now_, std::string("stairs ") + (dir > 0 ? "up" : "down") + " to a floor I have not seen: this floor first, then " + where);
    }
  }
}

Intent Mind::tick_here(const Observation& obs) {
  // A world whose clock started again (found on the headset, 2 November):
  // Unity counts its ticks from 0 each run, and so does a world that
  // connects to the bridge again, while what she knows of things is stamped
  // with the world's time she lived it at. Woken from her saved mind, every
  // thing she had seen was "seen" in the future: here a moment ago, for
  // ever. The world's clock behind the last tick she lived is that clock
  // started again: what she knows by world time moves with it, as if this
  // tick came straight after that one (her own time stood still meanwhile,
  // as it does while she hibernates).
  if (obs.t < now_) shift_world_time(obs.t - 1 - now_);
  now_ = obs.t;
  dangers_.clear();  // seen afresh each tick she is awake (iteration 11): none while stopped or asleep
  // Which place she is in: the body says, or (iteration 14) she works it out
  // from the stay-put things she sees.
  self_place_ = !obs.place_known;
  place_doubt_ = false;
  // Rooms by their corners (iteration 16): once the eyes have shown her a
  // corner or a doorway, the mind's own rooms say where she is, whatever
  // the body says (a real body does not know its rooms).
  if (!obs.corners.empty() || !obs.doorways.empty()) rooms_mode_ = true;
  if (rooms_mode_) {
    place_ = room_place(obs);
    // Her way since she came into this room (Quest 4): the doorways she has
    // gone through are told by it.
    if (place_ != trail_place_) {
      trail_.clear();
      trail_place_ = place_;
    }
    if (trail_.size() >= 2000) trail_.erase(trail_.begin(), trail_.begin() + 1000);
    if (trail_.empty() || dist(trail_.back().first, trail_.back().second, obs.x, obs.y) > 0.01f) trail_.push_back({obs.x, obs.y});
  } else {
    place_ = obs.place_known ? obs.place : work_out_place(obs);
  }
  world_ = obs.world.empty() ? std::string("sim") : obs.world;
  // Where contact is possible (Tifa on the Quest): a body with bulk says
  // how far its hand reaches from its centre; a point body does not, and
  // kTouchRange stands. (In the headset she stood 0.85 m from the stove,
  // as close as a body a metre wide gets, and never within 0.8 of it:
  // "find out for myself" never ended in a touch, and desire brought her
  // back to it and the ball by turns for two thousand ticks.)
  touch_range_ = obs.body.reach > 0.f ? obs.body.reach : kTouchRange;
  limbs_ = obs.body.limbs;  // what the body feels of itself, when it says (Quest 13)
  felt_ = obs.body.felt;    // what her hand felt of the thing it met, when it says (Quest 14)
  reflex_ = reflex_state(obs.body, reflex_cfg_);

  if (reflex_ == ReflexState::Stopped) {
    // Stops carry no value: nothing is learned, planned or recorded as a
    // failure. The goal is kept so the task can resume. The stop itself is
    // logged, because the black-box record must be complete.
    stopped_ticks_++;
    has_prev_ = false;
    // What she saw moving before it is no evidence for after it (iteration
    // 15): she looks again first.
    for (auto& kv : motion_) kv.second.steps.clear();
    for (auto& g : glimpses_) g.steps.clear();
    journal_.log(now_, std::string("stop asserted: holding, not my doing (compulsion)") +
                           (has_goal_ ? " (goal kept: " + intent_phrase(goal_, false) + ")" : ""));
    prev_intent_ = Intent{};
    return Intent{};
  }

  reader_here_ = obs.reader;  // Quest 16: a reader for her pictures, by the body's word
  advisor_here_ = obs.advisor;  // Quest 19: a language model to ask, and whether it can be reached now
  advisor_sees_ = obs.advisor && obs.advisor_sees;  // 19 November: it takes her picture with her question
  matcher_here_ = obs.matcher;                      // and her eyes say what a picture of hers looks like
  wiki_here_ = obs.wiki;                            // 21 November: Wikipedia, for her sleep
  advisor_on_ = obs.advisor && obs.advisor_on;
  lane_ = slow_lane_ && obs.advisor ? std::max(0, obs.advisor_lane) : 0;  // Quest 23: her advisor's slow lane, by the body's word
  // Charging is sleep: while plugged in and not yet full, Tifa sleeps and
  // tidies its memory. It wakes when fully charged (or when woken by a stop).
  if (obs.body.docked && obs.body.battery < 99.f) {
    if (!asleep_) {
      asleep_ = true;
      sleep_ticks_ = 0;
      if (reflect_.on) {  // Quest 24: asleep she is not looking around; the lane starts afresh when she wakes
        reflect_.idle_looks = 0;
        reflect_.idle_due = false;
        reflect_.pass = 0;
        reflect_.found.clear();
        reflect_.take_key.clear();
        reflect_.rest_until = -1;
        reflect_.rest_len = 0;
        reflect_.chains.clear();
      }
      // Quest 16: a new night for the study. A picture still out from the
      // last one got no answer: it waits like the rest.
      study_now_ = StudyUnderWay{};
      study_left_.clear();
      study_unanswered_ = studied_this_sleep_ = 0;
      study_no_web_said_ = false;
      wiki_left_.clear();  // 21 November: a new night for Wikipedia too
      wiki_unanswered_ = wiki_handed_ = 0;
      wiki_now_.clear();
      wiki_heard_ = 0;
      if (prev_intent_.act == Act::GoToDock) close_goal_habit();  // she docked herself: the goal's outcome is in
      fade_habits();  // once a sleep: habits not used since the last one fade
      has_goal_ = false;
      // Who is here matters: if Tifa did not dock itself, someone plugged it in.
      recognize(obs);
      EntityId plugged_by = kNoEntity;
      if (prev_intent_.act != Act::GoToDock) {
        // Carried to the dock: not her doing (compulsion), and a kindness: a
        // good deed, which brings back a word set aside (iteration 8).
        if (const Visible* who = nearest_person(2.5f)) {
          plugged_by = who->id;
          auto& p = mem_.entity(who->id);
          p.trust().helped_me++;
          p.liking = std::min(1.f, p.liking + 0.2f);
          journal_.log(now_, mem_.name_of(who->id) + " plugged me in, carrying me to the dock: not my doing (compulsion); I will remember that");
          note_deed(who->id, "plugged me in", true);
        } else {
          journal_.log(now_, "someone plugged me in while I could not see who: not my doing (compulsion)");
        }
      }
      // A promise to plug her in: kept if it was them, no longer needed otherwise.
      for (size_t i = 0; i < their_promises_.size();) {
        const TheirPromise pr = their_promises_[i];
        if (pr.kind != "plug in") {
          ++i;
          continue;
        }
        their_promises_.erase(their_promises_.begin() + static_cast<std::ptrdiff_t>(i));
        if (pr.person == plugged_by) {
          mem_.entity(pr.person).trust().promises_kept++;
          spark(kJoy, 0.3f);
          note_deed(pr.person, "kept their word to plug me in");
        } else {
          journal_.log(now_, mem_.name_of(pr.person) + " said they would plug me in; I am on the dock now, so there is no need");
        }
      }
      abandon_goal_habit();
      hibernating_ = winding_down_ = false;
      has_prev_ = false;
      journal_.log(now_, fmt("asleep on the dock at %.0f%%", obs.body.battery));
      // What the trip home cost against what she kept for it (Quest 7): the
      // way is that much longer than the straight line, from here on. Only
      // a trip that cost more than kept teaches (a straight way is 1.3 at
      // least, and she keeps a quarter over).
      if (rooms_mode_ && latch_battery_ >= 0.f && latch_cost_ > 0.5f) {
        const float used = latch_battery_ - obs.body.battery;
        const float ratio = used / latch_cost_;
        if (ratio > 1.f) {
          const float was = home_way_scale_;
          home_way_scale_ = std::min(4.f, home_way_scale_ * std::min(2.f, ratio));
          if (home_way_scale_ > was + 0.05f)
            journal_.log(now_, fmt("the way to the dock cost %.0f%% of the %.0f%% I kept for it: I will set out sooner next time", used, latch_cost_ * 1.25f));
        }
      }
      latch_battery_ = -1.f;
    }
    prev_intent_ = Intent{};
    // 21 November (evening): a sleep on the dock lasts about 8 minutes now (the user: "make her sleep take longer, like 8
    // mins to charge"). She goes over her memories as in a sleep of before, every 10 ticks kSleepPasses times, and rests the
    // remaining time while what her sleep sends out (pictures to study, questions, names to look up) is answered.
    if (++sleep_ticks_ % 10 == 0 && sleep_ticks_ <= 10 * kSleepPasses) sleep(now_);
    if (can_ask()) {  // Quest 19: her advisor's answers reach her asleep too, and what is mundane to her is asked about
      take_cards(obs);
      tend_ask();
      end_linger();
      // 21 November, late evening: her articles first (wiki_first_): the names go out first and ask_in_sleep waits while they are out.
      // Off: the order of q33 (a question first, then the next name).
      const Intent studied = can_study() ? study_in_sleep(obs) : Intent{};
      if (wiki_first_) return ask_in_sleep(obs, wiki_in_sleep(obs, studied));
      return wiki_in_sleep(obs, ask_in_sleep(obs, studied));
    }
    if (can_study()) return wiki_in_sleep(obs, study_in_sleep(obs));  // Quest 16: her pictures to the reader, one at a time
    return wiki_in_sleep(obs, Intent{});  // 21 November: and names to Wikipedia
  }
  if (asleep_) {
    asleep_ = false;
    feelings_.fresh_mood();  // a new day: last night's feelings do not carry over
    journal_.log(now_, obs.body.battery >= 99.f ? std::string("awake: fully charged, in a fresh mood")
                                                : std::string("awake: taken off the dock before I was full, not my doing (compulsion); in a fresh mood"));
    if (can_study() && (studied_this_sleep_ > 0 || waiting_for_study() > 0)) {
      const bool out = study_now_.thing != kNoEntity;  // sent, and the answer not here yet: it may still come
      const int waiting = waiting_for_study() - (out ? 1 : 0);
      journal_.log(now_, "in my sleep I studied " + std::to_string(studied_this_sleep_) + " of my pictures" + (out ? "; one is still with the reader" : "") +
                             (waiting > 0 ? "; " + std::to_string(waiting) + (waiting == 1 ? " waits" : " wait") + " for another night" : "; none waits"));
    }
  }

  // Hibernation: the power is cut until someone plugs her in. Her own time
  // does not pass (as when stopped or asleep): no feeling fades, nothing is
  // learned, no promise comes due. Said once.
  if (reflex_ == ReflexState::Hibernate) {
    if (!hibernating_) {
      hibernating_ = true;
      journal_.log(now_, fmt("reflex: hibernate at %.1f%% (nature)", obs.body.battery));
      abandon_goal_habit();  // the reflex took over: no credit or blame for the goal
      has_goal_ = false;
      to_say_.clear();
      let_go_thoughts("my power is gone");  // Quest 6
    }
    Intent intent;
    intent.act = Act::Hibernate;
    has_prev_ = false;
    prev_intent_ = intent;
    last_causes_ = "nature";
    last_for_ = {"nature"};
    last_against_.clear();
    return intent;
  }
  hibernating_ = false;

  clock_++;
  // Her own time passes for her feelings too (not while stopped or asleep):
  // sparks fade, and at each mark the mood is set again from what she feels.
  if (feelings_.tick()) journal_.log(now_, "my mood for the next while: " + mood_words());
  visit_grid_[{static_cast<int>(std::floor(obs.x / 2.f)), static_cast<int>(std::floor(obs.y / 2.f))}]++;
  reach_min_x_ = std::min(reach_min_x_, obs.x);
  reach_max_x_ = std::max(reach_max_x_, obs.x);
  reach_min_y_ = std::min(reach_min_y_, obs.y);
  reach_max_y_ = std::max(reach_max_y_, obs.y);
  // How far the body gets in a tick, learned from its own moves.
  if (has_last_pos_ && is_move(prev_intent_.act) && !obs.body.pushed && !obs.body.collision) {
    const float d = dist(last_x_, last_y_, obs.x, obs.y);
    if (d > 0.05f) speed_est_ = 0.9f * speed_est_ + 0.1f * d;
  }
  last_x_ = obs.x;
  last_y_ = obs.y;
  has_last_pos_ = true;
  feel_body(obs);  // Quest 13: what is new of what her body feels is said
  // Her hand does not reach a thing (Quest 12's verdict, reached in more
  // ways than one since Quest 13): left be a while; twice, let be.
  auto hand_does_not_reach = [&](EntityId id, const std::string& how) {
    Miss& ms = miss_[id];
    ms.n = 0;
    ms.rounds++;
    missed_++;
    beyond_.erase(id);
    const std::string name = mem_.name_of(id);
    if (ms.rounds >= 2) {
      out_of_reach_.insert(id);
      journal_.log(now_, "twice now my hand has not reached " + name + ": I let it be");
    } else {
      leave_be_until_[id] = clock_ + kLeaveBeTicks;
      journal_.log(now_, "my hand does not reach " + name + how + ": I leave it be for a while");
    }
    if (has_goal_ && goal_.target == id) {
      abandon_goal_habit();  // the body's doing, not hers: no credit or blame
      has_goal_ = false;
    }
  };
  // A body that does not get her there (iteration 15.1). The text world's
  // body always walks where it is asked; a real one can be stopped by a
  // thing's own bulk, its own navigation, or a spot it cannot reach, and
  // say nothing of it (no bump). Asked to walk to a thing and not moving
  // for kStuckTicks, with nothing holding her: within kAsCloseAsICanGet of
  // where she wanted to stop, she has got there, as close as she can get;
  // further off, she cannot get there from here, and leaves the thing be a
  // while, as after second thoughts. (In Unity she stood by a ball for 589
  // ticks, going to it, the body never within reach of it, and nothing said.)
  stuck_done_ = false;
  if (has_goal_ && (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) && is_move(prev_intent_.act) &&
      reflex_ == ReflexState::Normal && !obs.body.pushed && !obs.body.collision && !obs.body.fell) {
    if (still_since_ < 0 || dist(still_x_, still_y_, obs.x, obs.y) > 0.3f) {
      still_since_ = clock_;
      still_x_ = obs.x;
      still_y_ = obs.y;
    } else if (clock_ - still_since_ >= kLeanStillTicks && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) &&
               !mem_.tag(goal_.target).person && face_depth_.count(goal_.target) > 0 && mem_.tag(goal_.target).last_place == place_ &&
               eyes_were_on(goal_.target) &&
               gap_from(goal_.target, obs.x, obs.y) <= touch_range_ + (feels_body() && limbs_.balance >= kSteady ? limbs_.lean_reach : 0.f)) {
      // Quest 13: stopped short of where she meant to stand, and her eyes
      // put its surface within her reach, or with her body sense within a
      // lean of it: close enough. She has got there, and reaches from here.
      // (With her eyes on it: the reach the body states is her hand's
      // toward what she looks at.)
      const auto& ge = mem_.tag(goal_.target);
      const bool leaning = gap_from(goal_.target, obs.x, obs.y) > touch_range_;
      journal_.log(now_, "this is close enough to " + mem_.name_of(goal_.target) + (leaning ? ": my hand reaches it if I lean in" : ": it is within my reach"));
      stuck_done_ = true;  // goal_done takes it as got there
      as_close_[goal_.target] = {dist(obs.x, obs.y, ge.lx, ge.ly) + 0.2f, clock_ + kLeaveBeTicks};
      still_since_ = -1;
    } else if (clock_ - still_since_ >= kStuckTicks) {
      float tx = goal_.tx, ty = goal_.ty;
      std::string name = "it";
      if (goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size())) {
        const auto& e = mem_.entity(goal_.target);
        if (e.seen > 0 && e.last_place == place_) {
          tx = e.lx;
          ty = e.ly;
        }
        name = mem_.name_of(goal_.target);
      }
      stuck_++;
      const float d_now = dist(obs.x, obs.y, tx, ty);
      // Quest 26 (q42b): as close as she gets to a person is not there when she came for a need of theirs and from
      // here cannot do the next thing for it (an offer wants speaking distance, help an arm's length): then she
      // cannot get to them, and "Call out, then wait" is for that. (Before, such a walk counted as done, and was
      // chosen again every tick: nothing came of it and nothing else was done.)
      bool short_of_them = false;
      if (call_out_ && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && mem_.entity(goal_.target).person) {
        const Need* n = active_need(goal_.target);
        short_of_them = n != nullptr && n->status != NeedStatus::Declined && d_now > (n->status == NeedStatus::Accepted ? kHelpRange : kOfferRange);
      }
      if (d_now <= goal_.stop_at + kAsCloseAsICanGet && !short_of_them) {
        journal_.log(now_, "I cannot get any closer to " + name + ": this is as close as I can get");
        stuck_done_ = true;  // goal_done takes it as got there
        // And for a while, this close is there: going to it again would
        // only stand her here another 4 seconds.
        if (goal_.target != kNoEntity) as_close_[goal_.target] = {d_now + 0.2f, clock_ + kLeaveBeTicks};
        // Quest 13: and from as close as she gets, her eyes put its surface
        // beyond her arm and a full lean: it is out of her reach, and she
        // knows it without reaching.
        if (feels_body() && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && !mem_.tag(goal_.target).person &&
            face_depth_.count(goal_.target) > 0 && mem_.tag(goal_.target).last_place == place_ && eyes_were_on(goal_.target) &&
            limbs_.balance >= kSteady && gap_from(goal_.target, obs.x, obs.y) > touch_range_ + limbs_.lean_reach)
          hand_does_not_reach(goal_.target, " from as close as I can get, even leaning in");
      } else {
        const bool a_person = goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && mem_.entity(goal_.target).person;
        if (a_person && call_out_) {
          // Quest 26, "Call out, then wait": a person she cannot get to is told so, and let be a while.
          journal_.log(now_, "I cannot get to " + name + " from here" + leave_person_be(goal_.target, obs));
        } else if (things_wait_longer_ && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && !a_person) {
          // Quest 27, "Longer waits for things": longer each time it comes to this again with the thing.
          journal_.log(now_, "I cannot get to " + name + " from here" + leave_thing_be(goal_.target, ": I leave it be for a while", false));
        } else {
          journal_.log(now_, "I cannot get to " + name + " from here: I leave it be for a while");
          if (goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && !a_person) leave_be_until_[goal_.target] = clock_ + kLeaveBeTicks;
        }
        abandon_goal_habit();  // the body's doing, not hers: no credit or blame
        has_goal_ = false;
      }
      still_since_ = -1;
    }
  } else {
    still_since_ = -1;
  }
  // A hand that meets nothing (Quest 12; mind.h has the why). The reach of
  // the tick before, for a thing, with no contact and nothing else the
  // body's doing (a reflex, a push, a fall, a stop): one more that met
  // nothing. A touch that lands clears the count, and the verdict.
  // With her body sense (Quest 13) a reach that met nothing is not the same
  // reach to make again: her hand got so far out and nothing was there, so
  // the thing's surface is further off than that, and she leans in by what
  // is missing, or steps closer. Her hand "does not reach it" only when a
  // full lean from as close as the body gets her met nothing, or after
  // kMissTouchesFelt reaches whatever she had left to try. A reach her arm
  // did not make (it does not answer) says nothing of the thing.
  // (Quest 14: a push's reach is a reach like a touch's.)
  if (has_prev_ && is_reach(prev_intent_.act) && prev_intent_.target != kNoEntity &&
      prev_intent_.target < static_cast<EntityId>(mem_.entities.size()) && !mem_.entity(prev_intent_.target).person) {
    const EntityId id = prev_intent_.target;
    if (obs.body.contact) {
      miss_.erase(id);
      out_of_reach_.erase(id);
      // Where her hand met it is kept, as what a reach that met nothing told
      // her is: from where she stands the surface is that far whatever her
      // eyes say, and the lean that got her hand there is the lean for the
      // next touch from this spot. (Without it she reached short again each
      // time she touched a thing her eyes put too near.)
      // (Quest 15: so too when her hand met it right at her, 0.00 out: a thing
      // at her feet, which only a deep lean got her hand down to. Dropped, as
      // it was while this asked for a hand further out than 0, the push after
      // such a touch began its lean again and never got there: the q22 run's
      // mat. Her arm having gone out is what says the reach was made.)
      if (feels_body() && limbs_.arm >= 0.05f) {
        Beyond& b = beyond_[id];
        b.out = std::min(limbs_.hand_out, touch_range_ + std::max(0.f, limbs_.lean_reach - kLeanMargin));
        b.x = obs.x;
        b.y = obs.y;
        b.at = clock_;
        b.met = true;
        b.lean = clamp01(prev_intent_.lean);
      } else {
        beyond_.erase(id);
      }
    } else if (reflex_ == ReflexState::Normal && !obs.body.pushed && !obs.body.fell && !obs.body.stop && !asleep_) {
      const bool felt = feels_body();
      if (felt && (limbs_.fault("arm") || limbs_.arm < 0.05f)) {
        // Her arm did not go out: nothing to learn about the thing from it.
      } else {
        Miss& ms = miss_[id];
        if (ms.last >= 0 && clock_ - ms.last > kStuckTicks) ms.n = 0;  // long since: not the same reaching
        ms.last = clock_;
        ms.n++;
        if (!felt) {
          if (ms.n >= kMissTouches) hand_does_not_reach(id, " from here");
        } else {
          const auto& te = mem_.entity(id);
          const std::string name = mem_.name_of(id);
          Beyond& b = beyond_[id];
          // What an earlier reach told her still holds from where she stands now.
          // (Each reach that meets nothing puts it a step further than she
          // had it: her joints may say her hand was at the surface.)
          const float carried = b.at > 0 ? b.out - dist(b.x, b.y, obs.x, obs.y) : 0.f;
          b.out = std::max(carried, limbs_.hand_out) + kBeyond;
          b.x = obs.x;
          b.y = obs.y;
          b.at = clock_;
          b.met = false;
          b.lean = 0.f;
          fell_short_++;
          // Whether a lean from here would get her hand that far.
          const bool a_lean_would = limbs_.lean_reach > 0.01f && b.out - touch_range_ + kLeanMargin <= limbs_.lean_reach + 1e-3f;
          const bool closest = as_close_as_she_gets(id, dist(obs.x, obs.y, te.lx, te.ly));
          if (!a_lean_would && closest) hand_does_not_reach(id, ", leaning in from as close as I can get");
          else if (ms.n >= kMissTouchesFelt) hand_does_not_reach(id, ", try as I may");
          else if (!a_lean_would)
            journal_.log(now_, fmt("my hand got %.2f out and met nothing: ", limbs_.hand_out) + name + " is further off than a lean from here would reach. I step closer");
          else
            journal_.log(now_, fmt("my hand got %.2f out and met nothing: ", limbs_.hand_out) + name + " is further off than it looked. I lean in");
        }
      }
    }
  }
  // Quest 13: what a reach that met nothing told her puts the surface past
  // a full lean from here, and the body gets her no closer: her hand does
  // not reach it. (And what such a reach told her is let go once she has
  // walked off, or long after: her eyes' word stands again.)
  if (feels_body() && !beyond_.empty() && reflex_ == ReflexState::Normal && !asleep_ && limbs_.balance >= kSteady && !obs.body.pushed && !obs.body.fell) {
    std::vector<EntityId> done;
    for (auto it = beyond_.begin(); it != beyond_.end();) {
      const EntityId id = it->first;
      const float moved = dist(it->second.x, it->second.y, obs.x, obs.y);
      if (id >= static_cast<EntityId>(mem_.entities.size()) || moved > 3.f || clock_ - it->second.at > 300) {
        it = beyond_.erase(it);
        continue;
      }
      if (it->second.met) {  // her hand met it there: no reason to think it out of reach
        ++it;
        continue;
      }
      const auto& te = mem_.entity(id);
      if (eyes_were_on(id) && it->second.out - moved > touch_range_ + limbs_.lean_reach && as_close_as_she_gets(id, dist(obs.x, obs.y, te.lx, te.ly)))
        done.push_back(id);
      ++it;
    }
    for (EntityId id : done) hand_does_not_reach(id, ", leaning in from as close as I can get");
  }
  // Going nowhere (Quest 7). The body walks where it is sent, but by its own
  // way round the walls, which the mind does not know: sent round a feared
  // thing to a point on the other side of a wall, the body brings her round
  // the wall, from where the straight way is clear again, and she is sent
  // back. (She went round a hot box at a doorway 1,016 times in a tower
  // life, and round a box toward a hurt child 166 times in another, never
  // past either.) Sent on her way kNowhereTicks on end, not at her goal, with
  // nothing stopping her that she knows of, and all that while within
  // kNowhereReach of where she was: she is getting nowhere. She leaves the
  // goal be a while, as when the body does not get her there; the thing she
  // was going round has no way round it from here for as long.
  // (Quest 26: a spot she got nowhere toward and now stands at, as a look around arrives, is let be no longer, and
  // its count is over. Not one she stood at when she gave up: only time ends that.)
  if (!spots_be_.empty())
    spots_be_.erase(std::remove_if(spots_be_.begin(), spots_be_.end(),
                                   [&](const SpotBe& b) { return !b.there && b.floor == floor_of_x(obs.x) && dist(b.x, b.y, obs.x, obs.y) < kSpotBeArrive; }),
                    spots_be_.end());
  {
    const bool under_way = has_goal_ && (goal_.act == Act::Explore || goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) &&
                           is_move(prev_intent_.act) && prev_intent_.act != Act::Retreat && reflex_ == ReflexState::Normal && at_goal_since_ < 0 &&
                           !obs.body.pushed && !obs.body.collision && !obs.body.fell && !asleep_ && !stuck_done_ &&
                           !call_walk();  // (q35b: a walk to a call's spot that gets her no nearer is call_act's)
    if (!under_way) {
      nowhere_track_.clear();
      nowhere_round_ = kNoEntity;
    } else {
      nowhere_track_.push_back({obs.x, obs.y});
      if (going_round_ != kNoEntity) nowhere_round_ = going_round_;  // (the leg goes round it and straight by turns: either way it is what she is going round)
      if (nowhere_track_.size() > static_cast<size_t>(kNowhereTicks)) nowhere_track_.erase(nowhere_track_.begin());
      if (nowhere_track_.size() == static_cast<size_t>(kNowhereTicks)) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const auto& pt : nowhere_track_) {
          x0 = std::min(x0, pt.first);
          x1 = std::max(x1, pt.first);
          y0 = std::min(y0, pt.second);
          y1 = std::max(y1, pt.second);
        }
        if (dist(x0, y0, x1, y1) < kNowhereReach) {
          const bool named = goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size());
          const std::string what = named ? mem_.name_of(goal_.target) : fmt("over by (%.0f, %.0f)", goal_.tx, goal_.ty);
          // q40: a walk to the stairs (mind.h, kStairsBeMost): how many times now on this floor.
          const bool to_stairs = goal_.act == Act::Explore && goal_.climb != 0 && named && stairs_go(goal_.target) != 0;
          const int again = to_stairs ? ++stairs_nowhere_[floor_] : 0;
          // Quest 26: toward a person ("Call out, then wait"), and toward a spot (let be by where it is).
          const bool to_person = call_out_ && named && mem_.entity(goal_.target).person;
          const bool to_spot = spots_be_on_ && goal_.act == Act::Explore && !to_stairs && goal_.climb == 0;
          int spot_again = 0;
          if (to_spot) {
            SpotBe* at = nullptr;
            for (auto& b : spots_be_)
              if (b.floor == floor_of_x(goal_.tx) && dist(b.x, b.y, goal_.tx, goal_.ty) <= kSpotBeReach) at = &b;
            if (at == nullptr) {
              if (spots_be_.size() >= 64) spots_be_.erase(spots_be_.begin());  // the oldest: long since
              spots_be_.push_back(SpotBe{floor_of_x(goal_.tx), goal_.tx, goal_.ty, 0, 0, false});
              at = &spots_be_.back();
            }
            at->there = at->there || (at->floor == floor_of_x(obs.x) && dist(at->x, at->y, obs.x, obs.y) < kSpotBeArrive);
            spot_again = ++at->times;
            at->until = clock_ + (std::min)(kSpotBeMost, kLeaveBeTicks * (Tick{1} << (std::min)(spot_again - 1, 3)));
            spots_let_be_++;
          }
          std::string line = nowhere_round_ != kNoEntity ? "going round " + mem_.name_of(nowhere_round_) + " gets me nowhere" : "I am getting nowhere toward " + what;
          // Quest 27, "Longer waits for things": a thing (not the stairs, not a person) she gets nowhere toward waits
          // longer each time it comes to this again (set here; the wait below is then left as it is).
          const bool to_thing = things_wait_longer_ && named && goal_.act != Act::Explore && !mem_.entity(goal_.target).person;
          const std::string thing_wait = to_thing ? leave_thing_be(goal_.target, nowhere_round_ != kNoEntity ? " be a while" : ": I leave it be a while", nowhere_round_ != kNoEntity) : std::string();
          if (nowhere_round_ != kNoEntity) {
            no_way_round_[nowhere_round_] = clock_ + kLeaveBeTicks;
            if (to_person) line += ": no way round it to " + what + " from here" + leave_person_be(goal_.target, obs);
            else if (spot_again > 1) line += fmt(": no way round it from here, and I leave that spot be a longer while (%.0f times now)", static_cast<double>(spot_again));
            else if (to_thing) line += ": no way round it from here, and I leave " + what + thing_wait;
            else line += ": no way round it from here, and I leave " + what + " be a while";
          } else if (to_person) {
            line += leave_person_be(goal_.target, obs);
          } else if (again > 1) {
            line += fmt(" again (%.0f times now from this floor): I leave the stairs be a longer while", static_cast<double>(again));
          } else if (spot_again > 1) {
            line += fmt(" again (%.0f times now): I leave that spot be a longer while", static_cast<double>(spot_again));
          } else if (to_thing) {
            line += thing_wait;
          } else {
            line += ": I leave it be a while";
          }
          journal_.log(now_, line);
          // Quest 29: what the walk was to goes into her trouble memory, as the progress watcher's do.
          if (!to_stairs) note_trouble(Trouble::Reach, named ? goal_.target : kNoEntity, named ? std::string() : progress_key(goal_), 0.6f, obs);
          if (to_stairs) {
            // Those stairs are let be, where they are: every record of them (their offer, weigh_options, passes them over).
            const auto& st = mem_.tag(goal_.target);
            StairsBe b;
            b.floor = floor_of_x(st.lx);
            b.x = st.lx;
            b.y = st.ly;
            b.until = clock_ + (std::min)(kStairsBeMost, kLeaveBeTicks * (Tick{1} << (std::min)(again - 1, 3)));
            stairs_be_.erase(std::remove_if(stairs_be_.begin(), stairs_be_.end(), [this](const StairsBe& o) { return clock_ >= o.until; }), stairs_be_.end());
            stairs_be_.push_back(b);
          }
          if (goal_.act == Act::Explore) {
            visit_grid_[{static_cast<int>(std::floor(goal_.tx / 2.f)), static_cast<int>(std::floor(goal_.ty / 2.f))}] += 3;
          } else if (named && !mem_.entity(goal_.target).person && !to_thing) {
            leave_be_until_[goal_.target] = clock_ + kLeaveBeTicks;
          }
          spark(kFrustration, 0.15f);
          abandon_goal_habit();  // the way's doing, not hers: no credit or blame
          has_goal_ = false;
          nowhere_track_.clear();
          nowhere_round_ = kNoEntity;
        }
      }
    }
  }
  watch_progress(obs);  // Quest 29: every walk she sets out on, watched
  // How fast the battery goes, from the readings; and so where tiredness
  // must begin: 15% is a floor, and it rises with the way home. "Enough to
  // get to the dock, plus a margin" (the design's rule).
  // A reading that falls by more than a battery can lose in a tick (a swapped
  // battery, a reset reading) says nothing about the drain.
  if (last_battery_ >= 0.f && !obs.body.docked && obs.body.battery < last_battery_ && last_battery_ - obs.body.battery < 2.f)
    drain_est_ = 0.9f * drain_est_ + 0.1f * (last_battery_ - obs.body.battery);
  last_battery_ = obs.body.battery;
  tired_floor_ = reflex_cfg_.tired_at;
  if (obs.home_route >= 0.f || mem_.dock != kNoEntity) {
    // The body's own route length when its navigation knows one; otherwise
    // the straight line, lengthened for walls.
    float way = obs.home_route;
    if (way < 0.f) {
      const auto& dk = mem_.entity(mem_.dock);
      way = way_to(dk.lx, dk.ly, obs) * 1.3f;
    }
    // Quest 7: what a trip home costs over the way itself, as her trips in
    // a world of rooms have taught her (the look round each room she comes
    // into, the berths on the way): 1 until one teaches her more.
    latch_cost_ = (way / std::max(0.2f, speed_est_)) * drain_est_ * home_way_scale_;
    tired_floor_ += latch_cost_ * 1.25f;
  }
  // Quest 29: a way home. Whether she has one, and with none her tired point comes earlier, so that she acts on it
  // while she has the charge to.
  watch_way_home(obs);
  if (way_home_on_ && cut_off_) tired_floor_ += kCutOffReserve;

  superseded_.clear();
  // Her head's turn since last tick (iteration 15), for the steps the eyes
  // could have made.
  head_turn_ = 0.f;
  if (obs.view.known && head_known_) {
    const float c = head_dx_ * obs.view.dx + head_dy_ * obs.view.dy, sn = head_dx_ * obs.view.dy - head_dy_ * obs.view.dx;
    head_turn_ = std::atan2(sn, c) * 57.29578f;
  }
  head_known_ = obs.view.known;
  head_dx_ = obs.view.dx;
  head_dy_ = obs.view.dy;
  recognize(obs);
  if (rooms_mode_) know_room_again(obs);  // Quest 18: a room taken for new, known again by its things
  if (rooms_mode_) baseboard(obs);  // Quest 8: the user's baseboard rule, with the things in view known
  notice_body(obs);
  feel_touch(obs);  // Quest 14: what her hand felt of the push just made
  hear(obs);
  tend_exchange(obs);  // Quest 29: attention
  tend_owners();  // iteration 14
  read_web(obs);
  if (can_ask()) {  // Quest 19: her advisor's answers, and a question out too long
    take_cards(obs);
    tend_ask();
  }
  if (reflect_.on) take_reflections(obs);  // Quest 24: what her reflection lane found, as her advisor's late answer is taken
  update_needs(obs);
  feel(obs);
  update_feelings(obs);
  learn(obs);
  mem_.kinds_stale = true;  // Quest 17: what she just lived is her kinds' at once
  // What she just learned (a hurt, a good moment) changes the fear she feels
  // now: felt again, so the next act is not credited or blamed for it.
  felt_fear_now();
  track_motion(obs);  // iteration 11: how each thing in view is moving
  find_dangers(obs);  // iteration 11: serious harm seconds away
  attend(obs);  // iteration 10: what breaks in at once
  notice_novelty(obs);  // iteration 13: something unexpected takes all her focus
  prime(obs);   // iteration 10: what she has in mind, and what she recalls of it

  Intent intent;
  if (reflex_ == ReflexState::WindDown) {
    // The body takes itself to the dock. Said once; the goal is left (no
    // credit or blame for it), there is no breath to spare for words, and her
    // word waits: time with no choice in it does not count against it.
    if (!winding_down_) {
      winding_down_ = true;
      journal_.log(now_, fmt("reflex: wind-down at %.1f%% (nature)", obs.body.battery));
      abandon_goal_habit();
      has_goal_ = false;
    }
    to_say_.clear();
    let_go_thoughts("no breath to spare for words");  // Quest 6
    for (auto& pr : promises_) pr.due++;
    last_causes_ = "nature";
    last_for_ = {"nature"};
    last_against_.clear();
    bool wind_try = false;
    if (way_home_on_ && cut_off_ && !obs.body.docked && !cut_by_route_ && !stall_in_wind_ && !wind_given_up_ && mem_.dock != kNoEntity) {
      // Quest 29: what got her nowhere was a walk home she chose (its way round things), not her body's word: the
      // wind-down's own walk, straight for her dock, is another way, and gets one try, watched as a walk home is.
      const auto& d = mem_.entity(mem_.dock);
      const float left = way_to(d.lx, d.ly, obs);
      if (wind_try_at_ < 0) journal_.log(now_, "a last try: straight for my dock, not the way that got me nowhere (nature)");
      if (wind_try_at_ < 0 || left < wind_try_best_ - kHomeStallGain) {
        wind_try_best_ = left;
        wind_try_at_ = clock_;
      } else if (clock_ - wind_try_at_ >= kWindTryTicks) {
        wind_given_up_ = true;
      }
      wind_try = !wind_given_up_;
    }
    if (way_home_on_ && cut_off_ && !obs.body.docked && !wind_try) {
      // Quest 29: no way home she knows of: a walk would only spend what is left. She stops where she is.
      if (!wind_stop_said_) {
        wind_stop_said_ = true;
        journal_.log(now_, "no way home from here: I stop where I am and keep what charge I have (nature)");
      }
      intent.act = Act::Wait;
      intent.tx = obs.x;
      intent.ty = obs.y;
    } else if (mem_.dock != kNoEntity && !obs.body.docked) {
      const auto& d = mem_.entity(mem_.dock);
      intent.act = Act::GoToDock;
      intent.target = mem_.dock;
      intent.tx = d.lx;
      intent.ty = d.ly;
      intent.looks = true;  // eyes on the way home
      intent.look_x = d.lx;
      intent.look_y = d.ly;
      intent.look_at = mem_.dock;
    } else if (!obs.body.docked && obs.home_route >= 0.f) {
      // No dock she knows of, but the body knows its way home (iteration
      // 15.1): it takes her. (In Unity she had never had the dock in the
      // camera's view, stood where she was through the wind-down, and
      // hibernated beside Jo with the dock a room away.)
      if (!dock_hunt_said_) {
        dock_hunt_said_ = true;
        journal_.log(now_, "I do not know where my dock is, but my body knows the way: it takes me there (nature)");
      }
      intent.act = Act::GoToDock;
      intent.home = true;
      intent.tx = obs.x;
      intent.ty = obs.y;
    }
    has_prev_ = false;
    prev_intent_ = intent;
    return intent;
  }

  winding_down_ = false;
  note_sides_seen(obs);  // iteration 14: which sides of her the camera shows now
  // Serious harm seconds away (iteration 11): the smallest act that can work
  // in time, chosen before anything is weighed and never learned from.
  if (acting_unasked_ && act_unasked(obs, intent)) {
    choose_gaze(obs, intent);
    has_prev_ = false;
    prev_intent_ = intent;
    prev_q_.clear();
    prev_affect_ = affect_;
    prev_fear_source_ = fear_source_;
    return intent;
  }
  note_push_holds(obs);  // Quest 14: why she keeps her hands off a thing she would push, said once
  if (understanding_ && has_cards_) know_by_look();  // Quest 19: a thing that looks like one she has a card for
  if (can_ask()) {  // Quest 19: the thing her eyes are on, close: a question for her advisor
    if (rooms_mode_) judge_interest();  // what she makes of a thing first seen this tick, before she asks about it (as her choice does at once after)
    consider_ask(obs);
    if (lane_on()) ask_from_memory(obs);  // Quest 23: nothing before her eyes to ask about and the lane empty: a mundane thing, from memory
  }
  follow_acted_ = false;
  if (hands_) take_hand(obs);  // Quest 22: what her hand found of its last grasp, and what working a thing did
  intent = choose(obs);
  if (hands_) states_override(obs, intent);  // Quest 22: a shut door in her way, a switch to try, a thing left in her hand
  choose_gaze(obs, intent);  // iteration 10: where to look next
  wish_picture(obs, intent);  // Quest 16: a picture of what her eyes are on, at the first close look
  if (!ask_out_.ask.empty()) {  // Quest 19: the question rides on whatever she does
    intent.ask = ask_out_.ask;
    intent.ask_x = ask_out_.ask_x;
    intent.ask_y = ask_out_.ask_y;
    intent.ask_kind = ask_out_.ask_kind;
    intent.ask_picture = ask_out_.ask_picture;
    intent.ask_area = ask_out_.ask_area;
    intent.ask_working = ask_out_.ask_working;
    intent.ask_focus = ask_out_.ask_focus;
    intent.ask_question = ask_out_.ask_question;
    ask_out_ = Intent{};
  }

  if (reflect_.on) reflect_step(obs);  // Quest 24: the lane's few small steps, beside what she does

  // Remember what was done, for credit assignment next tick. (Quest 20: the
  // follow's acts are doing as asked, not her choice: nothing to learn from.)
  has_prev_ = learnable(intent.act) && !follow_acted_;
  prev_intent_ = intent;
  prev_q_.clear();
  if (intent.target != kNoEntity) {
    if (const Visible* v = visible_of(intent.target)) prev_q_ = v->q;
    else prev_q_ = mem_.entity(intent.target).stable();
  }
  prev_affect_ = affect_;
  prev_fear_source_ = fear_source_;
  return intent;
}

// The world's clock started again (2 November): everything she holds by
// world time moves by d, so that what she saw last is as long ago as it
// was. Her own clock and what is kept by it do not move.
void Mind::shift_world_time(Tick d) {
  world_clock_restarts_++;
  journal_.log(now_ + d + 1, fmt("the world's clock started again (at t=%.0f, after t=%.0f): what I know by its time moves with it",
                                 static_cast<double>(now_ + d + 1), static_cast<double>(now_)));
  for (auto& e : mem_.entities)
    if (e.seen > 0) e.last_seen += d;
  for (auto& kv : mem_.places)
    for (auto& entry : kv.second) entry.last_seen += d;
  for (auto& x : mem_.experiences) {
    x.first += d;
    x.last += d;
  }
  for (auto& L : later_) L.when += d;
  for (auto& s : drift_log_) s.t += d;
  for (auto& g : glimpses_) g.t += d;
  for (auto& kv : track_of_) kv.second.t += d;
  for (auto& kv : motion_) {
    auto& m = kv.second;
    if (m.t >= 0) m.t += d;
    if (m.stepped_at >= 0) m.stepped_at += d;
    if (m.moved_at >= 0) m.moved_at += d;
  }
  for (auto& kv : movers_) kv.second.t += d;
  for (auto& kv : spot_empty_) kv.second += d;
  for (auto& kv : closer_)
    if (kv.second.sure_t >= 0) kv.second.sure_t += d;
  if (prev_danger_t_ >= 0) prev_danger_t_ += d;
  place_since_t_ += d;
  tracks_seen_at_ += d;
  last_sleep_ += d;
  now_ += d;
}

SleepReport Mind::sleep(Tick now) {
  // Memory is about to be rearranged: nothing pending may point into it.
  has_prev_ = false;
  expecting_.active = false;
  SleepReport rep = mem_.consolidate();
  // Self-play: replay the day's real moments and imagine the other choices.
  // How far back she goes over is her lifestyle's replay (iteration 9): 1 the
  // day since she last slept, 2 the day before it as well (the Stoic going
  // over her days), 0.5 only the later half of today.
  const Lifestyle* life = lifestyle();
  const float replay = life ? life->replay : 1.f;
  const Tick span = std::max<Tick>(0, now - last_sleep_);
  const Tick since = std::max<Tick>(0, now - static_cast<Tick>(std::llround(replay * static_cast<double>(span))));
  const int imagined = mem_.self_play(since, personality_.match_threshold(), static_cast<int>(std::lround(40.f * replay)));
  if (imagined > 0)
    rep.log.push_back("self-play: imagined " + std::to_string(imagined) + " other choices from " +
                      (replay > 1.f ? std::string("today and the days before") : replay < 1.f ? std::string("the later part of today") : std::string("today")));
  // The slow learner: fit the small general model from the whole of memory.
  rep.fitted = mem_.fit_slow();
  if (rep.fitted > 0) rep.log.push_back("slow learner: fitted a general guess for " + std::to_string(rep.fitted) + " kinds of action");
  // A quiet night reads as a quiet night, not as nothing.
  if (rep.merged == 0 && rep.pruned == 0 && imagined == 0) {
    int things = 0;
    for (const auto& e : mem_.entities) things += e.seen > 0 ? 1 : 0;
    if (mem_.experiences.empty())
      rep.log.push_back("slept well: nothing to go over yet");
    else
      rep.log.push_back("slept well: looked over " + std::to_string(mem_.experiences.size()) + " memories of " + std::to_string(things) +
                        " things; nothing to merge or forget, and nothing new to imagine");
  }
  last_sleep_ = now;
  for (const auto& l : rep.log) journal_.log(now, l);
  merge_copies("in my sleep");  // Quest 17
  merge_people("in my sleep");  // Quest 26: records that share a face are one person
  fade_strangers("in my sleep");  // Quest 27: "Strangers fade"
  merge_rooms_by_things("in my sleep");  // Quest 18
  reconsider_lifestyle();  // iteration 9: only if drift has changed her since she chose
  return rep;
}

// ---------------------------------------------------------------- her body sense (Quest 13)

float Mind::gap_of(const Visible& v, float x, float y) const {
  float g = v.distance;
  if (v.nearest >= 0.f) {
    g = v.nearest;
  } else {
    const auto fd = face_depth_.find(v.id);
    if (fd != face_depth_.end()) g = std::max(0.f, v.distance - fd->second);
  }
  if (feels_body()) {
    // A reach from near here that met nothing: the surface is further than
    // her hand got, whatever her eyes say.
    const auto b = beyond_.find(v.id);
    if (b != beyond_.end()) g = std::max(g, b->second.out - dist(b->second.x, b->second.y, x, y));
  }
  return g;
}

float Mind::gap_from(EntityId id, float x, float y) const {
  const auto& e = mem_.tag(id);
  Visible v;
  v.id = id;
  v.distance = dist(x, y, e.lx, e.ly);
  return gap_of(v, x, y);
}

float Mind::stop_at_arms_length(EntityId, float d, float gap, bool surface_known) const {
  if (!surface_known) return 0.5f;  // as ever: right up to its middle, as far as the body gets her
  // Near enough that arriving (within 0.15 of the stop) is within 0.9 of
  // her reach, so that she is not sent on again from where she stands.
  const float at = std::max(0.1f, std::min(kArmsLength * touch_range_, 0.9f * touch_range_ - 0.17f));
  return std::max(0.3f, d - gap + at);
}

bool Mind::eyes_were_on(EntityId id) const {
  const Visible* v = visible_of(id);  // before this tick's sightings are taken in: the tick before's
  return v != nullptr && v->clear;
}

bool Mind::stopped_short_of(EntityId id) const {
  return has_goal_ && goal_.target == id && (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) && still_since_ >= 0 &&
         clock_ - still_since_ >= kLeanStillTicks;
}

void Mind::feel_body(const Observation&) {
  if (!feels_body()) return;
  const Limbs& l = limbs_;
  // What does not answer: said when it starts, and when it ends.
  for (const auto& f : l.faults)
    if (faults_said_.insert(f).second)
      journal_.log(now_, f == "arm" ? std::string("my arm does not answer: I cannot touch things until it does") : "my body tells me of a fault: " + f);
  for (auto it = faults_said_.begin(); it != faults_said_.end();) {
    if (l.fault(*it)) {
      ++it;
      continue;
    }
    journal_.log(now_, *it == "arm" ? std::string("my arm answers again") : "the fault is gone: " + *it);
    it = faults_said_.erase(it);
  }
  // Not steady on her feet, a full hand: said once, until it is over.
  if (l.balance < kSteady) {
    if (!unsteady_said_) journal_.log(now_, "I am not steady on my feet: I do not reach out until I am");
    unsteady_said_ = true;
  } else {
    unsteady_said_ = false;
  }
  if (l.holding) {
    if (!full_hand_said_) journal_.log(now_, "my hand is full: I do not reach out with it");
    full_hand_said_ = true;
  } else {
    full_hand_said_ = false;
  }
  // Her motors working hard for a while: said once, until they have eased.
  if (l.effort >= kStrain) {
    if (strain_since_ < 0) strain_since_ = clock_;
    if (!strain_said_ && clock_ - strain_since_ >= kStrainTicks) {
      strain_said_ = true;
      journal_.log(now_, "my motors have been working hard for a while");
    }
  } else {
    strain_since_ = -1;
    if (l.effort < 0.5f) strain_said_ = false;
  }
}

// ---------------------------------------------------------------- stages

// What she expects a push to do to a thing (Tifa on the Quest 14). This very
// thing, pushed before and not left where a harder push is still to try:
// what it did. Else what the things most like it did when she pushed them
// (her lived memories of pushes of things of its shape, by likeness, as a
// touch's outcome is recalled): the kind most of them agree on, weighted, how hard they were
// to move, and how sure that makes her (how much of the weight agrees, and
// how many memories there are). Nothing like it pushed yet: she expects
// nothing, and finds out.
Mind::PushGuess Mind::expect_push(const QualitySet& q, const EntityRecord* ent) const {
  PushGuess g;
  if (ent && ent->pushed > 0 && ent->did != kDidNotKnown && ent->did != kDidStay) {
    g.known = true;
    g.own = true;
    g.did = ent->did;
    g.heft = ent->heft;
    g.sure = 0.9f;
    return g;
  }
  float w[5] = {0.f, 0.f, 0.f, 0.f, 0.f};
  float wsum = 0.f, hsum = 0.f, hw = 0.f;
  int n = 0;
  for (const auto& m : mem_.recall(q, Act::Push, personality_.match_threshold(), 10)) {
    const auto& x = mem_.experiences[static_cast<size_t>(m.idx)];
    if (x.imagined || x.did <= kDidNotKnown || x.did > kDidComeBack) continue;
    if (ent && x.entity == ent->id) continue;  // this very thing's gentle push says nothing of a harder one
    // What a thing does under a hand goes with its shape: a box that stayed
    // says nothing of a ball. (Without this her first ball was expected to
    // stay because a box had, and every such guess was a surprise.)
    const float shape = mem_.key_similarity(x.q, q, "shape");
    if (shape >= 0.f && shape < 0.5f) continue;
    w[x.did] += m.weight;
    wsum += m.weight;
    if (x.heft >= 0.f) {
      hsum += m.weight * x.heft;
      hw += m.weight;
    }
    n += x.count;
  }
  if (wsum <= 0.f) return g;
  int best = kDidStay;
  for (int k = kDidStay; k <= kDidComeBack; ++k)
    if (w[k] > w[best]) best = k;
  g.known = true;
  g.did = best;
  g.heft = hw > 0.f ? hsum / hw : -1.f;
  g.sure = clamp01((w[best] / wsum) * (1.f - std::pow(0.5f, static_cast<float>(n))));
  return g;
}

// Why she keeps her hands off a thing she might push, as she stands (Tifa on
// the Quest 14): someone at it (within kPushClear of it), or in the way it
// would go (up to kPushWay beyond it, along the line from her through it),
// whether she sees them now, saw them here a moment ago (a camera's blind
// spot) or only made out that someone is there; or a drop the body's map
// knows that way. A push is the smallest act there is, and still it is
// never worth a thing going someone's way or over an edge.
std::string Mind::push_held_by(const Visible& v, const Observation& obs) const {
  float dx = v.x - obs.x, dy = v.y - obs.y;
  const float d = std::sqrt(dx * dx + dy * dy);
  if (d < 1e-3f) return "";
  dx /= d;
  dy /= d;
  auto in_the_way = [&](float px, float py, bool& at_it) {
    at_it = dist(px, py, v.x, v.y) < kPushClear;
    const float along = (px - v.x) * dx + (py - v.y) * dy, off = std::fabs((px - v.x) * dy - (py - v.y) * dx);
    return at_it || (along > 0.f && along < kPushWay && off < 0.8f);
  };
  for (const auto& p : mem_.entities) {
    if (!p.person || p.seen == 0) continue;
    float px = 0.f, py = 0.f;
    if (const Visible* pv = visible_of(p.id)) {
      px = pv->x;
      py = pv->y;
    } else if (p.last_place == place_ && now_ - p.last_seen <= kCharityHereTicks) {
      px = p.lx;
      py = p.ly;
    } else {
      continue;
    }
    bool at_it = false;
    if (in_the_way(px, py, at_it)) return mem_.name_of(p.id) + (at_it ? " is at it" : " is in the way it would go");
  }
  for (const auto& g : glimpses_) {
    bool at_it = false;
    if (g.person && in_the_way(g.x, g.y, at_it)) return at_it ? "someone is at it" : "someone is in the way it would go";
  }
  for (const auto& a : obs.drops)
    for (float t = 0.f; t <= kPushWay; t += 0.25f)
      if (in_area(a, v.x + dx * t, v.y + dy * t, 0.2f)) return "there is a drop the way it would go";
  return "";
}

// She says once, for each thing and reason, why she keeps her hands off a
// thing she would otherwise push now (Tifa on the Quest 14): in reach, seen
// clearly, touched and never pushed. (The choice itself is weigh_options':
// this is only her word on it, for whoever reads her journal.)
void Mind::note_push_holds(const Observation& obs) {
  if (!feels_touch()) return;
  for (const auto& v : visible_) {
    if ((!v.clear && !way_looked(v.id)) || v.id == mem_.dock) continue;
    const auto& e = mem_.tag(v.id);
    if (e.person || e.touched == 0 || e.pushed > 0 || e.hurt_count > 0 || leaving_be(v.id)) continue;
    // (Only of a thing she would push but for that: not stairs, not a thing she fears or was warned of.)
    const std::string kind = mem_.trait(v.id, "kind");
    if (kind == "dock" || kind == "stairs" || fear_estimate(e) > 0.05f || (e.suspected != kNoEntity && !e.verified_not)) continue;
    bool warned = false;
    for (const auto& c : e.claims) warned = warned || !c.safe;
    if (warned) continue;
    if (gap_of(v, obs.x, obs.y) > touch_range_ + limbs_.lean_reach) continue;
    const std::string why = push_held_by(v, obs);
    auto said = push_held_said_.find(v.id);
    if (why.empty()) {
      if (said != push_held_said_.end()) push_held_said_.erase(said);
      continue;
    }
    if (said != push_held_said_.end() && said->second == why) continue;
    push_held_said_[v.id] = why;
    pushes_held_++;
    journal_.log(now_, "I keep my hands off " + mem_.name_of(v.id) + ": " + why);
  }
}

// What her hand felt of the push just made (Tifa on the Quest 14): what the
// thing did, how hard it was to move, and how that sits with what she
// expected. Her hand's word: it went on ahead of her hand (it rolls), it
// gave and came back as she let off (it rocks), it gave and stayed where it
// went (it slides), or it did not give. Kept on the thing's record and, by
// learn, on the memory of the push. A push whose reach met nothing is a
// reach that met nothing (Quest 13's rule has it); one made while the body
// was moved or fell says nothing.
void Mind::feel_touch(const Observation& obs) {
  for (auto it = own_doing_.begin(); it != own_doing_.end();) {
    if (clock_ > it->second) {
      own_motion_said_.erase(it->first);
      it = own_doing_.erase(it);
    } else {
      ++it;
    }
  }
  const PushUnderWay was = pushing_;
  pushing_.active = false;
  if (!feels_touch() || !was.active || !has_prev_ || prev_intent_.act != Act::Push || prev_intent_.target != was.target) return;
  const EntityId id = was.target;
  if (id < 0 || id >= static_cast<EntityId>(mem_.entities.size()) || mem_.tag(id).person) return;
  if (!obs.body.contact || !felt_.contact || obs.body.pushed || obs.body.fell) return;
  float sure = 0.f;
  float heft = felt_.num("weight", &sure);
  if (heft < 0.f) {  // the reader made nothing of it: the force itself, less surely
    heft = felt_.force;
    sure = 0.5f;
  }
  int did = kDidStay;
  if (felt_.went_on) did = kDidGoOn;
  else if (felt_.gave > 0.005f && felt_.back >= 0.5f * felt_.gave) did = kDidComeBack;
  else if (felt_.gave > 0.005f) did = kDidGive;
  auto& e = mem_.entity(id);
  pushes_++;
  e.pushed++;
  e.pressed = std::max(e.pressed, was.press);
  if (did == kDidStay) {
    e.heft = e.heft_least ? std::max(e.heft, heft) : heft;  // at least this hard to move
    e.heft_least = true;
  } else {
    e.heft = heft;
    e.heft_least = false;
    own_doing_[id] = clock_ + kOwnDoing;  // what it does from here on is her doing
    own_motion_said_.erase(id);
  }
  e.did = did;
  e.heft_sure = sure;
  surprised_at_.erase(id);  // found out what it does under her hand: nothing new left to wonder at (a wrong guess, below, is a new surprise)
  pushed_.target = id;
  pushed_.at = clock_;
  pushed_.did = did;
  pushed_.heft = heft;
  const std::string name = mem_.name_of(id);
  std::string line = "my hand on " + name + ": ";
  switch (did) {
    case kDidGoOn: line += "it gave at once and went on from my hand: it rolls"; break;
    case kDidComeBack: line += "it tipped under my hand and came back: it would go over if I pushed further"; break;
    case kDidGive: line += "it gave, and stayed where I pushed it"; break;
    default: line += e.pressed >= kFirm - 1e-3f ? "it does not give to all I will put into it: too heavy for me to move, or fixed where it is" : "it does not give to a gentle push"; break;
  }
  line += fmt(did == kDidStay ? " (I pressed %.2f of what my arm has" : " (it took %.2f of what my arm has", heft);
  if (did != kDidStay) line += heft < 0.1f ? ": light to move" : (heft < 0.4f ? ": not hard to move" : ": heavy to move");
  line += fmt(", sure %.2f)", sure);
  bool wrong = false;
  if (was.guess.known) {
    (was.guess.read ? read_guesses_ : push_guesses_)++;  // Quest 16: a guess from reading alone is counted apart
    if (was.guess.did == did) {
      (was.guess.read ? read_guesses_right_ : push_guesses_right_)++;
      line += was.guess.own ? ", as it did before" : was.guess.read ? (was.guess.site == kAdvisorSite ? ", as my advisor said of things called that" : ", as I read of things called that") : !was.guess.kind.empty() ? ", as I expected of " + was.guess.kind : ", as I expected of things like it";
    } else {
      wrong = true;
    }
  }
  journal_.log(now_, line);
  if (wrong) {
    // A wrong guess is a surprise: wondered at, and the record put right
    // (the memory of this push now stands beside the ones that misled).
    e.last_surprise() = std::string("I expected it to ") + did_expect(was.guess.did) + ", and it " + did_words(did);
    spark(kWonder, 0.2f);
    surprised_at_[id] = clock_;
    journal_.log(now_, "that surprised me: I expected " + name + " to " + did_expect(was.guess.did) + ", and it " + did_words(did));
  }
  // It did not give and pushing it put her off her balance: no harder push.
  if (did == kDidStay && e.pressed < kFirm - 1e-3f && limbs_.balance < kSteady) {
    e.pressed = kFirm;
    journal_.log(now_, "pushing " + name + " put me off my balance: I do not push it harder");
  }
  if (!e.called.empty()) settle_kind_push(id, did, e.pressed >= kFirm - 1e-3f, false);  // Quest 16: against what she read of its kind
}

const Visible* Mind::visible_of(EntityId id) const {
  for (const auto& v : visible_)
    if (v.id == id) return &v;
  return nullptr;
}

const Visible* Mind::nearest_person(float within) const {
  const Visible* who = nullptr;
  for (const auto& v : visible_) {
    if (!mem_.entity(v.id).person || v.distance > within) continue;
    if (!who || v.distance < who->distance) who = &v;
  }
  return who;
}

void Mind::recognize(const Observation& obs) {
  visible_.clear();
  prev_glimpses_.swap(glimpses_);
  glimpses_.clear();
  surprise_ = 0.f;
  auto& list = mem_.places[place_];
  const bool came_in = place_ != last_place_;
  if (came_in) {
    // A restored list is a set of expectations, unconfirmed until seen.
    for (auto& entry : list) {
      entry.confirmed = false;
      entry.missed = false;
    }
    if (rooms_mode_ && last_place_ != -1) frame_check(obs);  // iteration 16: the corners against memory, before they are taken in
  }
  // Quest 11: when she was last in the room she comes into (before this tick stamps it).
  Tick room_last_in = -1;
  if (rooms_mode_ && came_in)
    if (const Room* rr = mem_.room(place_)) room_last_in = rr->last_in;
  if (rooms_mode_) {
    take_corners(obs);
    file_by_walls();  // 16.1: by the walls known now, what is this room's and what is not
    perimeter(obs);   // Quest 4: the perimeter rule
    quiet_on_[floor_]++;  // Quest 4, floors: ticks on this floor since anything new on it
    ticks_on_[floor_]++;  // and on it in all
  }
  if (came_in) {
    if (last_place_ != -1) {
      size_t expected = 0;
      for (const auto& entry : list) expected += entry.elsewhere ? 0 : 1;  // 16.1: not what the walls put elsewhere
      journal_.log(now_, fmt("entered place %.0f: expecting %.0f things", place_, static_cast<double>(expected)));
    }
    place_since_ = clock_;  // iteration 13: a new thing here is unexpected only once she has looked around
    place_since_t_ = now_;  // iteration 15: what she saw since then is where she saw it
    // Coming in from another room, with a camera (iteration 15): a look
    // round it first. The quarter she faces is in view; the three others
    // each get a look. (Not at birth: she wakes where she is.)
    // (Quest 11, the user: "so her head quits bouncing around": where she
    // knows rooms, a room she was in within the last minute is not looked
    // round again as she steps back into it. Her head went all the way
    // round at every doorway she crossed, and in a big hall her rooms are
    // many: in three text-world lives the look round was a third of all
    // the moves of her eyes.)
    const bool round_lately = rooms_mode_ && room_last_in >= 0 && clock_ - room_last_in < kRoomLookAgain;
    if (round_lately) room_looks_spared_++;
    if (last_place_ != -1 && head_sweep_ && obs.view.known && obs.view.fov < 360.f && !round_lately) {
      room_look_left_ = 3;
      room_look_head_ = std::atan2(obs.view.dy, obs.view.dx) * 57.29578f;
      room_look_until_ = -1;
      room_looks_++;
      journal_.log(now_, "a look round the room first, so I know who is here");
    }
    if (!visited_.count(place_)) {
      visited_.insert(place_);
      surprise_ += 0.5f;  // somewhere new
      quiet_on_[floor_] = 0;  // Quest 4, floors: something new on this floor
    }
    door_keys_.clear();  // iteration 16: what she noted through doorways is noted afresh from a new room
    last_place_ = place_;
  }
  // What is seen beyond this room's walls (iteration 16, the user's rule):
  // a thing whose spot is outside a known edge of the room she stands in is
  // not part of it. It is filed in the room its spot falls in: known there
  // (a thing of that look roughly there), it is confirmed there and nothing
  // more; not known there, or the room not known, it is interesting, the
  // next thing to think about: on her list, hers to go and see or not.
  // People are matched as ever (by face, wherever they are) and filed by
  // their spot below.
  std::vector<char> beyond(obs.sightings.size(), 0);
  std::vector<PlaceId> spot_room(obs.sightings.size(), place_);
  std::vector<PlaceId> walls_to(obs.sightings.size(), -2);  // his q38 run: a thing filed where the walls put it (-1 none she knows), -2 here
  if (rooms_mode_) {
    const Room* here = mem_.room(place_);
    for (size_t i = 0; i < obs.sightings.size() && here != nullptr; ++i) {
      const auto& s = obs.sightings[i];
      // Beyond the wall by more than the eyes' wobble on its middle: a big
      // thing's middle wanders as far as its size (the lying camera's new
      // side), so a big box against the wall is not beyond it.
      float size = 0.f;
      bool set = false;  // Quest 22: a door (in the doorway itself) or a switch (on the wall) is the room's, never beyond it
      for (const auto& q : s.qualities) {
        if (q.key == "size" && q.numeric && q.confidence >= kGlimpsed) size = q.num;
        if (q.key == "state" && q.confidence >= kSeenClearly && (q.tag == "open" || q.tag == "shut" || q.tag == "on" || q.tag == "off")) set = true;
      }
      if (set) continue;
      const float slack = 0.3f + size;
      // Quest 4: in a room that goes round corners its edges hold more than
      // it is, so what she sees through one of its doorways is beyond it.
      bool through = false;
      PlaceId via = -1;
      if (here->irregular) {
        for (size_t k = 0; k < here->doors.size() && !through; ++k) {
          const auto& d = here->doors[k];
          if (segments_cross(obs.x, obs.y, s.x, s.y, d.x0, d.y0, d.x1, d.y1)) {
            through = true;
            via = here->beyond(k);
          }
        }
        for (const auto& d : obs.doorways) through = through || segments_cross(obs.x, obs.y, s.x, s.y, d.x0, d.y0, d.x1, d.y1);
      }
      // Quest 7: the edges of a room that goes round corners hold more than
      // it is, so a spot well inside a plain room whose four walls she knows
      // is that room's, not this one's. (A step through a doorway, before
      // she has worked out that she is through it, saw a ball in the next
      // room and filed it in this one: of this room but never seen from it.)
      const PlaceId plain = !through && here->irregular && !here->excludes(s.x, s.y, slack) ? plain_room_within(s.x, s.y, slack) : -1;
      if (!through && plain < 0 && !here->excludes(s.x, s.y, slack)) continue;
      beyond[i] = 1;
      if (plain >= 0) {
        spot_room[i] = plain;
      } else if (through) {
        PlaceId r = via >= 0 && mem_.room(via) != nullptr ? via : mem_.room_of_spot(s.x, s.y, -1, slack);
        spot_room[i] = r == place_ ? -1 : r;
      } else {
        spot_room[i] = mem_.room_of_spot(s.x, s.y, place_, slack);
      }
    }
  }

  std::set<EntityId> matched;  // things already accounted for by a sighting this tick
  for (const auto& s : obs.sightings)
    if (s.track >= 0) tracks_seen_at_ = now_;  // eyes that keep tracks (iteration 15)
  // Who each thing seen clearly is (iteration 15), decided for all of them
  // together, so that the order the eyes list them in does not decide it
  // (two lookalikes side by side were taken for each other that way). For
  // things (people are matched as before, by face first), in this order:
  //   1. Where she saw it. The user's rule of 28 October: "was there
  //      anything in that location ... and the last time seen was within
  //      the time she entered the room or area, then it is the same thing."
  //      A thing she has seen since she came into this place, its spot
  //      within kSameSpot and as far again as its size, of the same kind and
  //      not plainly another shape or size (over twice or half as big), is that
  //      thing whatever its colour looks like from here (the eyes see a new
  //      side; and its size when the edge of the view cuts it); the nearest
  //      first. Not when another known thing
  //      close by is plainly more like what she sees: a ball rolling past a
  //      still thing is the ball.
  //   2. The eyes' track: a thing they followed a moment ago, on the same
  //      track and within a few steps, is that thing. A second witness, for
  //      a thing that has moved.
  //   3. Likeness and place together, as before: 0.4 x place + 0.6 x
  //      likeness, 0.55 or more, the best pairs first; not plainly another
  //      kind or shape (a blue figure is not a blue box that has moved).
  std::vector<int> assigned(obs.sightings.size(), -1);  // the entry in this place's list each sighting of a thing is
  std::vector<char> by_spot(obs.sightings.size(), 0);  // how: 1 where she saw it, 2 the eyes' track, 0 likeness and place
  {
    // Things seen clearly, and (for where they are only) things glimpsed: a
    // glimpse at a known thing's spot is that thing as it always was, and
    // keeps it from being taken for something seen clearly further off.
    struct Seen {
      size_t i;
      std::vector<Quality> clear;  // the qualities seen clearly; a glimpse's rough ones
      std::string kind, shape;
      bool rough;
      float size;  // how big it looks (clearly or roughly), -1 not known; not when only part of it shows
    };
    std::vector<Seen> objs;
    for (size_t i = 0; i < obs.sightings.size(); ++i) {
      Seen sn{i, {}, "", "", false, -1.f};
      if (!obs.sightings[i].cut)
        for (const auto& q : obs.sightings[i].qualities)
          if (q.key == "size" && q.numeric && q.confidence >= kGlimpsed) sn.size = q.num;
      std::vector<Quality> rough;
      std::string rough_kind;
      bool is_person = false;
      for (const auto& q : obs.sightings[i].qualities) {
        if (q.confidence < kGlimpsed) continue;
        if (q.confidence < kSeenClearly) {
          rough.push_back(q);
          if (q.key == "kind") rough_kind = q.tag;
          continue;
        }
        sn.clear.push_back(q);
        if (q.key == "kind") {
          sn.kind = q.tag;
          is_person = q.tag == "person";
        }
        if (q.key == "shape" && !q.numeric) sn.shape = q.tag;
      }
      if (sn.clear.empty() && !rough.empty() && !rough_kind.empty() && rough_kind != "person") {
        sn.clear = rough;
        sn.kind = rough_kind;
        sn.rough = true;  // its rough shape says too little to tell things apart by
      }
      if (!sn.clear.empty() && !is_person) objs.push_back(sn);
    }
    std::vector<char> taken(list.size(), 0), done(objs.size(), 0);
    // at_spot: matched by where it is (or the eyes' track), where a box
    // read upright from a corner is still the box (iteration 16: one shape
    // family); by likeness alone, from further off, box and upright are
    // two things (a small blue box and a blue figure a few steps apart were
    // one thing to her otherwise).
    auto set_of = [](const std::string& st) -> int { return st == "open" || st == "shut" ? 1 : (st == "on" || st == "off" ? 2 : 0); };
    auto fits = [&](const Seen& sn, const EntityRecord& e, bool at_spot) {
      if (e.person) return false;
      const std::string kind = mem_.trait(e.id, "kind"), shape = mem_.trait(e.id, "shape");
      if (!sn.kind.empty() && !kind.empty() && kind != sn.kind) return false;
      // Quest 22: a door, a switch and a thing that is not set are three things (seen clearly, a thing that is set
      // shows how it is set).
      if (!sn.rough) {
        int seen_set = 0;
        for (const auto& q : obs.sightings[sn.i].qualities)
          if (q.key == "state" && q.confidence >= kSeenClearly) seen_set = set_of(q.tag);
        if (seen_set != set_of(e.state_seen) && (seen_set != 0 || e.seen > 0)) return false;
      }
      // Plainly another size (more than twice as big or half, and by more
      // than the eyes' wobble on a size): a ball rolling past a big box is
      // not the box, whatever the corner of her eye makes of it.
      bool sized = false;
      const float rs = size_on_record(mem_, e, &sized);
      if (sn.size > 0.f && sized && std::fabs(sn.size - rs) > 0.35f && (std::max)(sn.size, rs) > 2.f * (std::min)(sn.size, rs)) return false;
      if (sn.rough || sn.shape.empty() || shape.empty()) return true;
      return at_spot ? same_shape_family(shape, sn.shape) : shape == sn.shape;
    };
    // Beyond this room's walls (iteration 16): confirmed in its own room,
    // or interesting; either way not matched here.
    for (size_t o = 0; o < objs.size(); ++o) {
      const Seen& sn = objs[o];
      if (!beyond[sn.i]) continue;
      done[o] = 1;
      if (sn.rough) continue;  // a glimpse into the next room says too little
      const auto& s = obs.sightings[sn.i];
      const PlaceId r = spot_room[sn.i];
      bool known_there = false;
      if (r >= 0) {
        auto& there = mem_.places[r];
        for (auto& entry : there) {
          auto& e = mem_.entity(entry.id);
          if (e.person || !fits(sn, e, true)) continue;
          if (dist(entry.x, entry.y, s.x, s.y) > kSameSpot + size_on_record(mem_, e) + 0.4f) continue;
          entry.x = s.x;
          entry.y = s.y;
          entry.last_seen = now_;
          e.lx = s.x;
          e.ly = s.y;
          e.last_seen = now_;
          known_there = true;
          through_door_known_++;
          break;
        }
      }
      if (known_there) continue;
      const std::string key = "door " + std::to_string(static_cast<int>(std::lround(s.x))) + " " + std::to_string(static_cast<int>(std::lround(s.y)));
      if (!door_keys_.insert(key).second) continue;  // already on her list
      through_door_new_++;
      std::string what;
      if (r < 0) {
        rooms_to_see_++;
        what = "a room I have not been in, through the doorway, with something in it over by " + fmt("(%.0f, %.0f)", lx(s.x), s.y);
      } else {
        what = "something I do not know in " + place_name(r) + ", seen through the doorway, over by " + fmt("(%.0f, %.0f)", lx(s.x), s.y);
      }
      journal_.log(now_, what + ": I will go and see when I am free");
      if (later_keys_.insert(key).second) later_.push_back(Later{kNoEntity, s.x, s.y, what, obs.t, key, clock_});
    }
    auto assign = [&](size_t o, size_t k, char how) {
      done[o] = 1;
      taken[k] = 1;
      assigned[objs[o].i] = static_cast<int>(k);
      by_spot[objs[o].i] = how;
    };
    struct Pair {
      size_t o, k;
      float key;  // distance (nearest first), or minus the score (best first)
    };
    auto order = [](const Pair& a, const Pair& b) { return a.key != b.key ? a.key < b.key : (a.o != b.o ? a.o < b.o : a.k < b.k); };
    std::vector<Pair> pairs;
    for (size_t o = 0; o < objs.size(); ++o) {
      const auto& s = obs.sightings[objs[o].i];
      for (size_t k = 0; k < list.size(); ++k) {
        const auto& e = mem_.entity(list[k].id);
        if (list[k].last_seen < place_since_t_ || !fits(objs[o], e, true)) continue;
        const float d = dist(list[k].x, list[k].y, s.x, s.y);
        // And as far again as the eyes' lag could put it while her head turns
        // (iteration 15): a thing seen whole while the head swings is placed
        // a little round her from where it is. (Not one cut by the edge of
        // the view: its middle is off anyway, and whole beats cut for a spot.)
        const float slip = s.cut ? 0.f : lag_slip(list[k].id, s.x, s.y, obs);
        if (d <= kSameSpot + size_on_record(mem_, e) + slip) pairs.push_back({o, k, d});
      }
    }
    std::sort(pairs.begin(), pairs.end(), order);
    for (const auto& p : pairs) {
      if (done[p.o] || taken[p.k]) continue;
      const auto& s = obs.sightings[objs[p.o].i];
      const float here = likeness_seen(mem_.qs, objs[p.o].clear, mem_.entity(list[p.k].id).stable());
      bool plainly_other = false;
      for (size_t k2 = 0; k2 < list.size() && !plainly_other; ++k2) {
        if (k2 == p.k || taken[k2] || mem_.entity(list[k2].id).person || dist(list[k2].x, list[k2].y, s.x, s.y) > 2.5f) continue;
        plainly_other = likeness_seen(mem_.qs, objs[p.o].clear, mem_.entity(list[k2].id).stable()) >= here + 0.3f;
      }
      if (!plainly_other) assign(p.o, p.k, 1);
    }
    for (size_t o = 0; o < objs.size(); ++o) {
      if (done[o] || objs[o].rough) continue;  // a glimpse's own rules take it from here (track_glimpse)
      const auto& s = obs.sightings[objs[o].i];
      auto tr = s.track >= 0 ? track_of_.find(s.track) : track_of_.end();
      if (tr == track_of_.end() || now_ - tr->second.t > 3) continue;
      for (size_t k = 0; k < list.size(); ++k) {
        if (list[k].id != tr->second.id) continue;
        if (!taken[k] && fits(objs[o], mem_.entity(list[k].id), true) && dist(list[k].x, list[k].y, s.x, s.y) <= 3.f) assign(o, k, 2);
        break;
      }
    }
    // 1b (iteration 15.1). A thing last seen before she came in this time,
    //    at its spot, of the same kind and not plainly another shape or
    //    size, is that thing for now, whatever it looks like from here, with
    //    a closer look to come when a reading differs: the user's rule says
    //    "otherwise, it prompts more investigation", not a new thing on the
    //    spot. (Left by likeness alone, a box whose colour real eyes read
    //    differently from the doorway each time she came in was a new box
    //    each time, and "not where I expected it" the next.)
    pairs.clear();
    for (size_t o = 0; o < objs.size(); ++o) {
      if (done[o] || objs[o].rough) continue;
      const auto& s = obs.sightings[objs[o].i];
      for (size_t k = 0; k < list.size(); ++k) {
        const auto& e = mem_.entity(list[k].id);
        if (taken[k] || list[k].last_seen >= place_since_t_ || !fits(objs[o], e, true)) continue;
        const float d = dist(list[k].x, list[k].y, s.x, s.y);
        if (d <= kSameSpot + size_on_record(mem_, e)) pairs.push_back({o, k, d});
      }
    }
    std::sort(pairs.begin(), pairs.end(), order);
    for (const auto& p : pairs)
      if (!done[p.o] && !taken[p.k]) assign(p.o, p.k, 3);
    pairs.clear();
    for (size_t o = 0; o < objs.size(); ++o) {
      if (done[o] || objs[o].rough) continue;
      const auto& s = obs.sightings[objs[o].i];
      for (size_t k = 0; k < list.size(); ++k) {
        const auto& e = mem_.entity(list[k].id);
        if (taken[k] || !fits(objs[o], e, false)) continue;  // not plainly another kind or shape: an upright figure is no box moved
        const float pos = std::exp(-dist(list[k].x, list[k].y, s.x, s.y) / 2.f);
        const float score = 0.4f * pos + 0.6f * likeness_seen(mem_.qs, objs[o].clear, e.stable());
        if (score >= 0.55f) pairs.push_back({o, k, -score});
      }
    }
    std::sort(pairs.begin(), pairs.end(), order);
    for (const auto& p : pairs)
      if (!done[p.o] && !taken[p.k]) assign(p.o, p.k, 0);
    // Spoken for: no glimpse takes a thing a clear sighting of it is.
    for (size_t k = 0; k < list.size(); ++k)
      if (taken[k]) matched.insert(list[k].id);
  }
  // A face first, then what else is seen clearly, then glimpses, and last
  // someone whose face is not seen clearly (iteration 15): a face settles
  // who someone is, so no glimpse at their spot takes them before it is
  // seen (eyes that lag the head put a glimpse of Jo by Ann's spot; listed
  // first, it was taken for Ann, and Ann's own face a moment later, with Ann
  // spoken for, made a second Ann); and a face seen too doubtfully to say
  // whose settles nothing, so it waits its turn behind what is known (put
  // before the glimpses, Ann's doubtful face took Jo's record while Jo was
  // seen roughly at Jo's own spot, and Jo's sighting became a glimpse that
  // drew her eyes off the stove as Jo warned her about it).
  std::vector<std::pair<EntityId, EntityId>> person_folds;  // Quest 26: someone she could not tell, and the person they turned out to be
  std::vector<size_t> order(obs.sightings.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = i;
  auto rank_of = [&](size_t i) {
    bool person = false, clear_face = false, clear_other = false;
    for (const auto& q : obs.sightings[i].qualities) {
      if (q.key == "kind" && q.tag == "person") person = true;
      if (q.confidence < kSeenClearly) continue;
      if (q.key == "face") clear_face = true;
      else clear_other = true;
    }
    if (clear_face) return 0;
    if (person && clear_other) return 3;  // someone seen clearly but for their face
    return clear_other ? 1 : 2;           // a thing seen clearly; a glimpse
  };
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return rank_of(a) < rank_of(b); });
  for (size_t oi = 0; oi < order.size(); ++oi) {
    const size_t i = order[oi];
    const auto& s = obs.sightings[i];
    if (beyond[i]) {  // iteration 16: a thing beyond this room's walls was dealt with above; a person goes on
      bool a_person = false;
      for (const auto& q : s.qualities) a_person = a_person || (q.key == "kind" && q.tag == "person" && q.confidence >= kGlimpsed);
      if (!a_person) continue;
    }
    // How sure the eyes are of each quality (iteration 10). What is seen
    // clearly tells her what a thing is and goes on its record; a face, a
    // state, an age or a sex counts only then. What is only glimpsed keeps
    // track of a thing she knows, or draws her eyes to one she does not.
    std::vector<Quality> clear, rough;
    bool doubtful_face = false;  // a face seen, but too doubtfully to say whose (side-on)
    for (const auto& q : s.qualities) {
      if (q.confidence >= kSeenClearly) clear.push_back(q);
      else if (q.confidence >= kGlimpsed) rough.push_back(q);
      if (q.key == "face" && q.confidence < kSeenClearly) doubtful_face = true;
    }
    if (clear.empty()) {
      if (!rough.empty()) track_glimpse(obs, static_cast<int>(i), rough, matched, assigned[i]);  // below a glimpse it is not seen at all
      continue;
    }
    bool person = false, is_dock = false;
    std::string state;
    for (const auto& q : clear) {
      if (q.key == "kind" && q.tag == "person") person = true;
      if (q.key == "kind" && q.tag == "dock") is_dock = true;
      if (q.key == "state") state = q.tag;
    }
    std::string face;
    for (const auto& q : clear)
      if (q.key == "face") face = q.tag;
    // Quest 26 (the user's pick, "her copies of one thing"): a face she
    // knows is one person's, and that person has one record: the one with
    // that face she has seen most, wherever she last listed it. A face that
    // is another sighting's this tick (that record is spoken for) goes on no
    // second record: this one is someone whose face she did not make out.
    EntityId owner = kNoEntity;
    if (people_known_again_ && person && !face.empty()) {
      owner = person_of_face(face);
      if (owner != kNoEntity && matched.count(owner)) {
        owner = kNoEntity;
        face.clear();
        clear.erase(std::remove_if(clear.begin(), clear.end(), [](const Quality& q) { return q.key == "face"; }), clear.end());
        faces_twice_++;
      }
    }
    const QualitySet qset = make_set(mem_.qs, clear, kSkipKeys);
    // A face is decisive for a person: two different faces are never one
    // record, however alike the rest (age, sex, build) may be.
    auto other_face = [&](const EntityRecord& e) {
      if (!e.person || face.empty()) return false;
      const std::string known = mem_.trait(e.id, "face");
      return !known.empty() && known != face;
    };

    // Match against what is expected in this place. A thing was matched
    // above, with all the others (iteration 15). A face settles who a person
    // is the other way too: the person with that face, wherever they have
    // got to.
    int best = -1;
    float best_score = 0.f;
    if (!person) {
      best = assigned[i];
      best_score = best >= 0 ? 1.f : 0.f;
    }
    if (person && !face.empty() && people_known_again_) {
      // Someone she could not tell a moment ago (no face made out), on the
      // eyes' track that is this face's now, or, for a face she knows, where
      // that face now shows (within a step or two, seen within three ticks,
      // and no other person she sees now nearer to where they were): that
      // was this person all along. Known by another record, the two are
      // made one once all she sees this tick is matched (below); a face she
      // did not know, on the track of a someone, is that someone's. (A face
      // she does not know by a someone's spot is weighed with the room's
      // list, as ever.)
      auto no_face = [&](const EntityRecord& c) {
        return c.person && c.same_as == kNoEntity && c.id != owner && !matched.count(c.id) && mem_.trait(c.id, "face").empty();
      };
      EntityId stand_in = kNoEntity;
      if (s.track >= 0) {
        auto tr = track_of_.find(s.track);
        if (tr != track_of_.end() && now_ - tr->second.t <= 3 && no_face(mem_.tag(tr->second.id))) stand_in = tr->second.id;
      }
      if (owner == kNoEntity) {
        owner = stand_in;
        stand_in = kNoEntity;
      } else if (stand_in == kNoEntity) {
        float bd = kStandInStep;
        for (const auto& c : mem_.entities) {
          if (!no_face(c) || c.seen == 0 || c.last_seen > now_ || now_ - c.last_seen > 3 || floor_of_x(c.lx) != floor_of_x(s.x)) continue;
          const float d = dist(c.lx, c.ly, s.x, s.y);
          if (d > bd) continue;
          bool another = false;  // someone else she sees now stands nearer to where they were: that may be them
          for (size_t j = 0; j < obs.sightings.size() && !another; ++j) {
            if (j == i) continue;
            const auto& o = obs.sightings[j];
            bool a_person = false;
            for (const auto& q : o.qualities) a_person = a_person || (q.key == "kind" && q.tag == "person" && q.confidence >= kGlimpsed);
            another = a_person && dist(c.lx, c.ly, o.x, o.y) < d;
          }
          if (another) continue;
          bd = d;
          stand_in = c.id;
        }
      }
      if (stand_in != kNoEntity) {
        matched.insert(stand_in);
        person_folds.emplace_back(stand_in, owner);
      }
      if (owner != kNoEntity)
        for (size_t k = 0; k < list.size(); ++k)
          if (list[k].id == owner) {
            best = static_cast<int>(k);
            best_score = 1.f;
          }
    } else if (person && !face.empty()) {
      for (size_t k = 0; k < list.size(); ++k) {
        const auto& e = mem_.entity(list[k].id);
        if (e.person && !matched.count(e.id) && mem_.trait(e.id, "face") == face) {
          best = static_cast<int>(k);
          best_score = 1.f;
        }
      }
    }
    // Someone whose face she cannot make out now (side-on), on the eyes'
    // track that was theirs a moment ago (iteration 15): it is them.
    EntityId by_track = kNoEntity;
    if (person && face.empty() && s.track >= 0) {
      auto tr = track_of_.find(s.track);
      if (tr != track_of_.end() && now_ - tr->second.t <= 3 && mem_.entity(tr->second.id).person && !matched.count(tr->second.id)) {
        by_track = tr->second.id;
        for (size_t k = 0; k < list.size(); ++k)
          if (list[k].id == by_track) {
            best = static_cast<int>(k);
            best_score = 1.f;
          }
      }
    }
    // Quest 27 (the user, 26 November: "Keep a face through gaps"): someone she cannot tell now (no face made out:
    // on the headset the body's word reaches only the sighting in her focus, and the eyes' track may be a new one),
    // where a person she knows by their face stood a moment ago, is that person: within kStandInStep of where they
    // were, seen the tick before, not seen by another sighting this tick, of their colour, and nobody else she sees
    // now nearer to where they were. Before a stranger on this room's list who only looks alike (his q42b run: a stranger made
    // each time Pat's face went, as she came through a doorway, and strangers of long ago taken for whoever stood at
    // their spot out of her focus). (As Quest 26 takes someone she could not tell to be the face that shows where
    // they stood, the other way round.)
    EntityId kept = kNoEntity;
    if (person && face.empty() && by_track == kNoEntity && faces_kept_on_) {
      std::string colour;  // what her eyes make of them now
      for (const auto& q : clear)
        if (q.key == "color" && !q.numeric) colour = q.tag;
      float bd = kStandInStep;
      for (const auto& c : mem_.entities) {
        // Seen the tick before (the word lost a moment, not someone come into view), and not plainly someone else
        // (another colour: in a crowd a step is not enough to say who it is).
        if (!c.person || c.same_as != kNoEntity || c.seen == 0 || matched.count(c.id) || c.last_seen > now_ || now_ - c.last_seen > 1) continue;
        if (floor_of_x(c.lx) != floor_of_x(s.x) || mem_.trait(c.id, "face").empty()) continue;
        const std::string their = mem_.trait(c.id, "color");
        if (!colour.empty() && !their.empty() && their != colour) continue;
        const float d = dist(c.lx, c.ly, s.x, s.y);
        if (d > bd) continue;
        bool another = false;  // someone else she sees now stands nearer to where they were: that may be them
        for (size_t j = 0; j < obs.sightings.size() && !another; ++j) {
          if (j == i) continue;
          const auto& o = obs.sightings[j];
          bool a_person = false;
          for (const auto& q : o.qualities) a_person = a_person || (q.key == "kind" && q.tag == "person" && q.confidence >= kGlimpsed);
          another = a_person && dist(c.lx, c.ly, o.x, o.y) < d;
        }
        if (another) continue;
        bd = d;
        kept = c.id;
      }
      if (kept != kNoEntity) {
        faces_kept_++;
        for (size_t k = 0; k < list.size(); ++k)
          if (list[k].id == kept) {
            best = static_cast<int>(k);
            best_score = 1.f;
          }
      }
    }
    for (size_t k = 0; person && owner == kNoEntity && kept == kNoEntity && k < list.size() && best_score < 1.f; ++k) {  // (Quest 26: not when the face says who it is)
      const auto& e = mem_.entity(list[k].id);
      if (e.person != person) continue;
      if (other_face(e)) continue;
      if (matched.count(list[k].id)) continue;  // already matched to another sighting: one thing is not in two places
      const float pos = std::exp(-dist(list[k].x, list[k].y, s.x, s.y) / 2.f);
      const float sim = set_similarity(mem_.qs, e.stable(), qset);
      const float score = 0.4f * pos + 0.6f * sim;
      if (score > best_score) {
        best_score = score;
        best = static_cast<int>(k);
      }
    }

    EntityId id = kNoEntity;
    bool is_new = false;
    bool again_spot = false, again_listed = false;  // Quest 17: known from another room, by its kind and its spot
    bool walls_filed = false;                       // his q38 run: and filed where the walls she knows put it
    if (best < 0 && by_track != kNoEntity) id = by_track;  // seen in another place last: no entry here yet
    if (best < 0 && owner != kNoEntity) id = owner;        // Quest 26: so too the person whose face this is
    if (best < 0 && kept != kNoEntity) id = kept;          // Quest 27: and the person she saw there a moment ago
    float sure_x = 0.f, sure_y = 0.f;  // where the thing was last seen before this sighting (iteration 15)
    Tick sure_t = -1;
    if (best >= 0 && best_score >= 0.55f) {
      id = list[static_cast<size_t>(best)].id;
      auto& entry = list[static_cast<size_t>(best)];
      sure_x = entry.x;
      sure_y = entry.y;
      sure_t = entry.last_seen;
      if (!entry.confirmed && dist(entry.x, entry.y, s.x, s.y) > 1.f) {
        // Expected somewhere else: it has moved since Tifa last looked.
        // (Quest 17, the user: "objects that are usually in motion, like
        // people, should not give her reason to go check it out again": of
        // a thing that moves by itself that is no news.)
        if (moves_by_itself(mem_.tag(id))) {
          quiet_moves_++;
        } else {
          surprise_ += 0.3f;
          surprised_at_[id] = clock_;
          journal_.log(now_, mem_.name_of(id) + " has moved since I last saw it");
        }
      }
      entry.x = s.x;
      entry.y = s.y;
      entry.last_seen = now_;
      entry.confirmed = true;
    } else {
      if (person && id == kNoEntity) {
        // People move between places: look for them everywhere.
        float bs = 0.f;
        for (const auto& e : mem_.entities) {
          if (!e.person || other_face(e) || matched.count(e.id)) continue;
          const float sim = !face.empty() && mem_.trait(e.id, "face") == face ? 1.f : set_similarity(mem_.qs, e.stable(), qset);
          if (sim > bs) {
            bs = sim;
            id = e.id;
          }
        }
        if (bs < 0.8f) id = kNoEntity;
      }
      // Someone she cannot tell yet (iteration 10): a face seen side-on is
      // too doubtful to say who it is, so she looks again before taking them
      // for someone new (a few looks: a face never shown is someone new).
      if (id == kNoEntity && person && doubtful_face &&
          doubtful_looks_[{static_cast<int>(std::lround(s.x)), static_cast<int>(std::lround(s.y))}]++ < 3) {
        Glimpse g;
        g.x = s.x;
        g.y = s.y;
        g.t = obs.t;
        g.rough = s.qualities;
        g.person = true;
        if (emergency_cue(state)) g.cue = state;
        glimpses_.push_back(g);
        continue;
      }
      // Seen only in part, at the edge of the view, and none she knows
      // (iteration 15): a glimpse, not a new thing. Its middle is the middle
      // of what shows and its shape and size are in doubt, so she looks at
      // it whole before it is a thing of its own. (Eyes that lag the head put
      // a thing cut by the edge a step or more from its spot: each such look
      // made a new thing, a twin of the stove beside the stove, and she went
      // to check on twins that were never there; the soak found her standing
      // 27 ticks on the way to one.)
      if (id == kNoEntity && !person && s.cut) {
        track_glimpse(obs, static_cast<int>(i), s.qualities, matched, -1);
        continue;
      }
      // Quest 17 (the user, 16 November: "does it fit any known structure?
      // ... if there is a match, then that is what the thing is"): before it
      // is a new thing, its kind first, then which one of that kind by
      // where it is. A thing of this look that she knows at this very spot
      // is that thing, whatever room she takes herself to be in (her rooms
      // of one big hall lie over one another, and each kept a list of its
      // own: the dock was twelve docks). Her dock is the dock within a few
      // steps of where she knows it. And a thing that moves by itself, the
      // only one of its kind she knows, is that one, somewhere else.
      if (id == kNoEntity && !person && kinds_) {
        std::string kd, sh;
        float sz = -1.f;
        for (const auto& q : clear) {
          if (q.key == "kind") kd = q.tag;
          if (q.key == "shape" && !q.numeric) sh = q.tag;
          if (q.key == "size" && q.numeric && !s.cut) sz = q.num;
        }
        float bd = 1e9f;
        for (const auto& o : mem_.entities) {
          if (o.person || o.seen == 0 || o.same_as != kNoEntity || matched.count(o.id) || kd.empty()) continue;
          if (floor_of_x(o.lx) != floor_of_x(s.x) || mem_.trait(o.id, "kind") != kd) continue;
          const float d = dist(o.lx, o.ly, s.x, s.y);
          bool spot = false;
          if (is_dock) {
            if (mem_.dock != kNoEntity && o.id != mem_.dock) continue;
            if (d > kOneDock) continue;
            spot = true;
          } else {
            const std::string osh = mem_.trait(o.id, "shape");
            if (!sh.empty() && !osh.empty() && !same_shape_family(osh, sh)) continue;
            bool sized = false;
            const float rs = size_on_record(mem_, o, &sized);
            if (sz > 0.f && sized && std::fabs(sz - rs) > 0.35f && (std::max)(sz, rs) > 2.f * (std::min)(sz, rs)) continue;
            if (!moves_by_itself(o)) {
              if (d > kSameSpot + 0.5f * rs) continue;
              spot = true;
            } else {
              const Kind* k = mem_.specific_of(o.id);
              if (!k || k->members != 1 || likeness_seen(mem_.qs, clear, o.stable()) < 0.85f) continue;
            }
          }
          const float key = spot ? d : 100.f + d;  // by its spot before by being the only one
          if (key < bd) {
            bd = key;
            id = o.id;
            again_spot = spot;
          }
        }
        if (id != kNoEntity) {
          known_again_++;
          auto said = known_again_said_.find(id);
          if (said == known_again_said_.end() || clock_ - said->second >= 300) {
            known_again_said_[id] = clock_;
            journal_.log(now_, again_spot ? mem_.name_of(id) + ": I know it, by its kind and where it is: the same thing, not a new one"
                                          : mem_.name_of(id) + ": the only one of its kind I know, and such things move: the same thing, somewhere else");
          }
          // His q38 run (24 November): where it goes is the walls' to say, by the measure they go by at the next
          // tick (file_by_walls): its size on record. Filed here by how big it looked from here (a little bigger,
          // so not well inside the plain room beside her), it was filed out again by the walls at once and in again
          // as she saw it: "the fifth white table is well inside room 26's four walls: it is there, not here" at
          // every tick for two minutes. Put out to a room she knows, it is that room's, as a thing she sees there
          // is (the spot and the time on that room's list); in no room she knows, it is marked so here.
          // (Quest 24: not a door. A door stands in its doorway, on the line of the walls itself, and is of both
          // rooms: it is the room's she sees it from, as Quest 22 has it for her eyes, and the walls do not file it
          // out of that room, here or in file_by_walls. A switch is on a wall inside a room, and the walls file it
          // as they file any thing.)
          PlaceId plain = -1, to = -1;
          const Room* here_room = rooms_mode_ ? mem_.room(place_) : nullptr;
          const bool out = here_room != nullptr && !door_state(state) && !door_state(mem_.tag(id).state_seen) &&
                           walls_put_out(*here_room, s.x, s.y, 0.3f + size_on_record(mem_, mem_.tag(id)), plain, to);
          if (out && to >= 0 && to != place_) {
            auto& there = mem_.places[to];
            bool listed = false;
            for (auto& entry : there)
              if (entry.id == id) {
                entry.x = s.x;
                entry.y = s.y;
                entry.last_seen = now_;
                listed = true;
              }
            if (!listed) {
              PlaceEntry in{id, s.x, s.y, now_, false, false};
              in.elsewhere = mem_.room(to)->edges() == 0;  // a guess at the body's place until its walls are seen
              there.push_back(in);
            }
            walls_to[i] = to;
            walls_filed = true;
            walls_filed_++;
          } else {
            // (It stays on the lists of the rooms she knew it from: a room is
            // known again by its things, and while her rooms of one hall lie
            // over one another each of them is that hall. The record is one.)
            for (auto& entry : list)
              if (entry.id == id) {
                entry.x = s.x;
                entry.y = s.y;
                entry.last_seen = now_;
                entry.confirmed = true;
                entry.missed = false;
                entry.elsewhere = out;  // his q38 run: in no room she knows, as the walls would mark it
                again_listed = true;
              }
            if (out) {
              if (!again_listed) {
                PlaceEntry in{id, s.x, s.y, now_, true, false};
                in.elsewhere = true;
                list.push_back(in);
                walls_filed = true;
              }
              walls_to[i] = -1;
              walls_filed_++;
            }
          }
        }
      }
      if (id == kNoEntity) {
        id = mem_.new_entity(person);
        is_new = true;
      }
      if (!again_listed && !walls_filed) list.push_back(PlaceEntry{id, s.x, s.y, now_, true, false});
    }

    // What looked different (iteration 15): a thing she takes for one she
    // knows (by where it is, by the eyes' track, or by likeness and place,
    // as for a thing last seen before she came in), with a quality (its
    // colour, its shape) not what she knows of it. Its record does not take
    // that reading, and she means to look closer when she is free (from
    // across the room, on her list); a closer look, up close with that
    // quality seen clearly, settles it: as she knew it after all, or
    // something else in its place. The user's rule: "otherwise, it prompts
    // more investigation by the mind and eyes when able".
    std::set<std::string> odd;  // keys whose reading here goes on no record
    if (!person && !is_new) {
      // Up close with a step to spare: a reading from the edge of close range
      // may be from beyond it, where the eyes misread (the lag and the wobble
      // put a thing's middle a little nearer than it is), and a colour read
      // wrong there made a second dock of the dock.
      const bool close_look = dist(obs.x, obs.y, s.x, s.y) <= kCloseLookRange - 0.5f;
      auto pend = closer_.find(id);
      std::string now_tag;
      if (pend != closer_.end())
        for (const auto& q : clear)
          if (q.key == pend->second.key && !q.numeric) now_tag = q.tag;
      if (pend != closer_.end() && close_look && !now_tag.empty()) {
        closer_looks_++;
        const EntityId was = id;
        const std::string name = mem_.name_of(was);
        const CloserLook look = pend->second;
        closer_.erase(pend);
        for (size_t li = 0; li < later_.size(); ++li)
          if (later_[li].key == "closer " + std::to_string(was)) {
            drop_later(li);
            break;
          }
        // What she knew of it: how many looks had read it that way. One look
        // from across the room is a reading, not knowledge; nor are any
        // number of looks from across the room (iteration 15.1: real eyes
        // read a grey box as blue from one side, frame after frame, and up
        // close it was grey; every such look made a thing of its own).
        int known_times = 0;
        QualityId known_q = -1;
        for (const auto& kv : mem_.entity(was).qualities()) {
          const auto& r = mem_.qs.rec(kv.first);
          if (r.key == look.key && !r.numeric && r.tag == look.known) {
            known_times = kv.second;
            known_q = kv.first;
          }
        }
        const bool never_up_close = mem_.entity(was).close_looks == 0;
        if (now_tag == look.known) {
          journal_.log(now_, "a closer look at " + name + ": it is as I knew it (from over there it looked " + look.seen + ")");
        } else if (look.by_spot || best < 0 || dist(look.sure_x, look.sure_y, s.x, s.y) <= kSameSpot + size_on_record(mem_, mem_.entity(was))) {
          if (known_times <= 1 || never_up_close) {
            // She had it wrong from over there: what she knew of it was one
            // look from across the room, or only ever looks from across the
            // room, and up close it is this. The record
            // takes what she sees now, and the thing stays the thing it was.
            // (Eyes that read a colour wrong from afar made a thing of every
            // such look, and then she went to check on things that were
            // never there; the soak found her going to one of them, by a
            // box that had burned her, 68 times.)
            put_right_++;
            journal_.log(now_, "a closer look at " + name + ": it is " + now_tag + ", not " + look.known + ": I had it wrong from over there");
            auto& rec = mem_.entity(was);
            if (known_q >= 0) {
              rec.qualities().erase(known_q);
              auto carried = mem_.carriers.find(known_q);
              if (carried != mem_.carriers.end() && carried->second > 0) carried->second--;
            }
          } else {
            // Something else in its place: a thing of its own, and the one she
            // knew is not here (where it is now, she does not know).
            told_apart_++;
            journal_.log(now_, "a closer look at " + name + ": it is " + now_tag + ", not " + look.known + ": something else, in its place");
            id = mem_.new_entity(false);
            is_new = true;
            if (best >= 0) list[static_cast<size_t>(best)].id = id;
            mem_.entity(was).last_place = -1;
            matched.insert(was);
          }
        } else {
          // Something else, taken for it by likeness from where she saw it
          // last: a thing of its own, and the one she knew is where she last
          // saw it for sure.
          told_apart_++;
          journal_.log(now_, "a closer look at " + name + ": it is " + now_tag + ", not " + look.known + ": something else; " + name +
                                 " is where I saw it last");
          id = mem_.new_entity(false);
          is_new = true;
          auto& entry = list[static_cast<size_t>(best)];
          entry.x = look.sure_x;
          entry.y = look.sure_y;
          entry.last_seen = look.sure_t;
          entry.confirmed = false;
          mem_.entity(was).lx = look.sure_x;
          mem_.entity(was).ly = look.sure_y;
          list.push_back(PlaceEntry{id, s.x, s.y, now_, true, false});
          matched.insert(was);
        }
      } else {
        std::string key, seen_tag, known_tag;
        for (const auto& q : clear) {
          if (q.numeric || q.key == "kind" || q.key == "state" || q.key == "face") continue;
          const std::string known = mem_.trait(id, q.key);
          if (q.key == "shape" && same_shape_family(known, q.tag)) continue;  // iteration 16: a box from a corner reads upright
          if (!known.empty() && known != q.tag) {
            key = q.key;
            seen_tag = q.tag;
            known_tag = known;
            break;
          }
        }
        if (!key.empty()) {
          odd.insert(key);
          auto listed = closer_listed_.find(id);
          if (pend == closer_.end() && (listed == closer_listed_.end() || clock_ - listed->second >= kCloserTicks)) {
            closer_listed_[id] = clock_;
            CloserLook cl{key, seen_tag, known_tag};
            cl.by_spot = by_spot[i] == 1;
            if (!cl.by_spot) {  // the spot she was sure of, in case it is something else
              cl.sure_x = sure_x;
              cl.sure_y = sure_y;
              cl.sure_t = sure_t;
            }
            closer_[id] = cl;
            const std::string why = by_spot[i] == 1   ? "the same thing, by where it is"
                                    : by_spot[i] == 2 ? "the same thing, by the eyes' track"
                                    : by_spot[i] == 3 ? "the same thing, by where it was when I was last here"
                                                      : "the same thing, I take it, for now";
            journal_.log(now_, mem_.name_of(id) + " looks " + seen_tag + " from here, not " + known_tag + ": " + why + "; I will look closer" +
                                   (close_look ? std::string() : std::string(" when I am free")));
            if (!close_look) {
              Later L;
              L.thing = id;
              L.x = s.x;
              L.y = s.y;
              L.what = "a closer look at " + mem_.name_of(id);
              L.when = now_;
              L.key = "closer " + std::to_string(id);
              L.since = clock_;
              if (later_keys_.insert(L.key).second) later_.push_back(L);
            }
          }
        }
      }
    }

    matched.insert(id);
    gone_.erase(id);  // it has turned up
    absent_.erase(id);  // Quest 18: seen again
    auto& e = mem_.entity(id);
    // Moving toward her, fast, since last tick: something coming at her (iteration 10).
    const bool coming = !e.person && id != mem_.dock && e.seen > 0 && e.last_seen == now_ - 1 && e.last_place == place_ &&
                        comes_at(obs.x, obs.y, e.lx, e.ly, s.x, s.y);
    // A face seen side-on (iteration 14): she keeps track of whom she takes
    // them for, but what she sees goes on no one's record until she has seen
    // whose face it is. (Pat, side-on beside Jo, was taken for Jo: Jo's record
    // got Pat's uniform, and Jo was asked as the one in charge.)
    if (!(person && doubtful_face && !is_new))
      for (QualityId q : qset) {
        if (odd.count(mem_.qs.rec(q).key)) continue;  // iteration 15: what looked different waits for a closer look
        if (e.qualities()[q]++ == 0) mem_.note_carrier(q);
      }
    // Seen a step or more from where it was: it does not stay put. Unless
    // the step is one the eyes could have made (iteration 15): a jump the
    // lag of her turning head explains, or to or from a thing cut by the
    // edge of the view, says nothing of the thing. (The lying camera wore a
    // stove's staying put down to nothing, so it dropped out of where she
    // was each time it left the view, and she stopped to think it over, 23
    // ticks on end.)
    const bool jumped = e.seen > 0 && ((e.last_place != place_ && !again_spot) || dist(e.lx, e.ly, s.x, s.y) > 1.f);
    bool eyes_jump = false;  // a jump that says nothing either way
    if (jumped && e.last_place == place_) {
      auto mo = motion_.find(id);
      const float turn_then = mo != motion_.end() ? mo->second.turn : 0.f;
      const bool cut_then = mo != motion_.end() && mo->second.cut;
      eyes_jump = !step_trusted(e.lx, e.ly, s.x, s.y, turn_then, s.cut || cut_then, obs);
    }
    if (jumped && !eyes_jump) {
      e.stay_put = std::max(0.f, e.stay_put - 0.1f);
      if (dist(e.lx, e.ly, s.x, s.y) > 1.f) e.moves++;  // Quest 7: seen to have moved (a step or more: filed in another room at the same spot, it has not)
    } else if (e.seen > 0 && !jumped)
      e.stay_put = std::min(1.f, e.stay_put + 0.02f);
    e.lx = s.x;
    e.ly = s.y;
    e.last_place = beyond[i] && spot_room[i] >= 0 ? spot_room[i] : (walls_to[i] != -2 ? walls_to[i] : place_);  // iteration 16: a person seen through the doorway is there, not here (his q38 run: a thing where the walls put it)
    e.last_seen = now_;
    e.seen++;
    if (!person && dist(obs.x, obs.y, s.x, s.y) <= kCloseLookRange) {
      e.close_looks++;  // iteration 15.1: known from up close
      thing_be_.erase(id);  // Quest 27: she got to it after all
    }
    if (!person && !s.picture.empty() && e.picture != s.picture) {  // Quest 16: her eyes kept a picture of it
      const bool first = e.picture.empty();
      e.picture = s.picture;
      e.pictured = clock_;
      e.study_due = true;
      if (first) {
        pictures_++;
        journal_.log(now_, "my eyes kept a picture of " + mem_.name_of(id) + ", to study when I sleep");
      }
    }
    if (person && rooms_mode_ && dist(obs.x, obs.y, s.x, s.y) <= kMeetRange) met_.insert(id);  // Quest 11: met up close
    if (person) {  // Quest 26: by them now, as near as the walk that failed wanted to bring her: she can get to them after all
      const auto reach = person_reach_.find(id);
      if (reach != person_reach_.end() && dist(obs.x, obs.y, s.x, s.y) <= reach->second) {
        person_reach_.erase(reach);
        person_be_.erase(id);
        leave_be_until_.erase(id);
      }
    }
    if (person) {
      if (!state.empty() && state != e.current_state()) {
        if (!e.current_state().empty()) surprise_ += 0.3f;
        e.current_state() = state;
      }
    }
    if (is_dock) mem_.dock = id;
    if (!person && !state.empty()) e.state_seen = state;  // Quest 22: a thing that is set (a door, a switch)

    Visible v;
    v.id = id;
    v.state = state;
    v.sighting = static_cast<int>(i);
    v.q = qset;
    if (!odd.empty()) {
      // What looked different is taken as she knows it until the closer look
      // (iteration 15): for what she expects of it, the record speaks.
      v.q.erase(std::remove_if(v.q.begin(), v.q.end(), [&](QualityId q) { return odd.count(mem_.qs.rec(q).key) > 0; }), v.q.end());
      for (const std::string& k : odd) {
        int most = 0;
        QualityId known = -1;
        for (const auto& kv : e.qualities())
          if (mem_.qs.rec(kv.first).key == k && kv.second > most) {
            most = kv.second;
            known = kv.first;
          }
        if (known >= 0) v.q.push_back(known);
      }
      std::sort(v.q.begin(), v.q.end());
    }
    v.x = s.x;
    v.y = s.y;
    v.distance = dist(obs.x, obs.y, s.x, s.y);
    if (s.nearest >= 0.f) {  // Quest 13: how far its nearest surface is, and how deep its middle lies behind that
      v.nearest = s.nearest;
      face_depth_[id] = std::max(0.f, v.distance - s.nearest);
    }
    v.is_new = is_new;
    v.coming = coming;
    if (s.has_facing) {  // iteration 14
      v.has_facing = true;
      v.fx = s.fx;
      v.fy = s.fy;
    }
    // How far off she sees things clearly (iteration 14): what she should be
    // able to see from where she stands, for knowing a place by its things.
    if (v.distance > sight_range_ && v.distance < 15.f) sight_range_ = v.distance;
    visible_.push_back(v);
    looked_at_[id] = clock_;

    if (is_new) mem_.kinds_stale = true;  // Quest 17: sorted into its kind before anything is made of it
    // Quest 17: one more of a kind she knows is a small thing: no wonder at it.
    const bool one_more = is_new && known_by_kind(e);
    if (is_new) {
      surprise_ += one_more ? 0.1f : 1.f;
      if (!one_more) surprised_at_[id] = clock_;
      journal_.log(now_, "new: " + mem_.describe_entity(id));
      if (one_more) {
        const Kind* k = mem_.specific_of(id);
        const Kind* b = mem_.basic_of(id);
        const Kind* by = k && k->fine >= kKindHeld ? k : b;
        journal_.log(now_, mem_.name_of(id) + " is one more " + (by ? by->name : std::string("of a kind I know")) + ": I have handled " +
                               std::to_string(by ? by->fine : 0) + " of them and they all did the same, so I know what it does: its place is all I keep of it");
      }
      // Caught from the corner of her eye a moment ago on floor that was
      // empty, a step from here (iteration 14): the same thing, moving. Where
      // it was then says how it moves now, so a ball rolling into view is read
      // as coming the tick it is made out, before it is read as new.
      if (!person) {
        auto lf = looked_cells_.find(place_);
        const Glimpse* was = nullptr;
        float bd = 2.5f;
        if (lf != looked_cells_.end())
          for (const auto& pg : prev_glimpses_) {
            const float gd = dist(pg.x, pg.y, s.x, s.y);
            if (pg.person || gd >= bd || obs.t - pg.t < 1 || obs.t - pg.t > 3) continue;
            if (!lf->second.glimpsed_clean.count({static_cast<int>(std::floor(pg.x)), static_cast<int>(std::floor(pg.y))})) continue;
            bd = gd;
            was = &pg;
          }
        if (was) {
          Motion& mo = motion_[id];
          mo.x = was->x;
          mo.y = was->y;
          mo.t = was->t;
          mo.steps = was->steps;  // and how it moved while a glimpse (iteration 15)
        }
      }
      if (!person) {
        // Does it look like something feared?
        float bs = 0.f;
        EntityId f = kNoEntity;
        for (const auto& o : mem_.entities) {
          // Anything that hurt her, however far the fear of it has faded since:
          // what the memory of the pain predicts for lookalikes is checked, not assumed.
          if (o.id == id || o.person || (o.specific_fear < 0.3f && o.hurt_count == 0)) continue;
          const float sim = set_similarity(mem_.qs, o.stable(), qset);
          if (sim >= 0.6f && sim > bs) {
            bs = sim;
            f = o.id;
          }
        }
        if (f != kNoEntity) {
          e.suspected = f;
          journal_.log(now_, mem_.name_of(id) + " looks like " + mem_.name_of(f) + ", which hurt me" +
                                 fmt(" (similarity %.2f): verify before touching", bs));
        }
      }
    }
    if (e.suspected != kNoEntity && !e.verified_not) verify_lookalike(e, qset, now_, v.distance);
    // Something familiar that moved or went missing, looked at closely again:
    // what was surprising about it has been seen. (Something new is only
    // found out by touching it; see learn.)
    // (Quest 15: not while she steps off it to push it from beside it: the
    // step is part of the same checking out, and the push is still to come.)
    if (v.distance <= kCloseLookRange && e.touched > 0 && !(id == step_off_thing_ && clock_ <= step_off_until_)) {
      auto sa = surprised_at_.find(id);
      if (sa != surprised_at_.end() && sa->second < clock_) surprised_at_.erase(sa);
    }

    // A feared thing met up close without harm: a little of the fear of that
    // exact thing comes off. It is never sought out for this.
    if (e.specific_fear > 0.f && v.distance <= kCloseLookRange && obs.body.pain < 0.1f)
      e.specific_fear = std::max(0.f, e.specific_fear - 0.01f);
  }

  // Quest 26: someone she could not tell a moment ago turned out to be a
  // person she knows: one person, not two. Made one here, with everything
  // she sees this tick matched (the lists are no longer being gone through).
  for (const auto& f : person_folds) {
    const EntityRecord& was = mem_.tag(f.first);
    const std::string where = fmt("(%.0f, %.0f)", was.lx, was.ly);
    if (!fold_person(f.first, f.second)) continue;
    strangers_known_++;
    journal_.log(now_, mem_.name_of(f.second) + ": the someone I could not tell a moment ago over by " + where + ", now that I see their face: the same person, not a new one");
  }
  // A person seen through the doorway (iteration 16) is expected in the
  // room they stand in, not in this one: their entry goes to that room's
  // list, so that this room does not miss them.
  if (rooms_mode_)
    for (const auto& v : visible_) {
      if (v.sighting < 0 || v.sighting >= static_cast<int>(beyond.size()) || !beyond[static_cast<size_t>(v.sighting)]) continue;
      const PlaceId r = spot_room[static_cast<size_t>(v.sighting)];
      if (r < 0 || r == place_ || !mem_.entity(v.id).person) continue;
      for (size_t k = 0; k < list.size(); ++k) {
        if (list[k].id != v.id) continue;
        PlaceEntry moved = list[k];
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
        auto& there = mem_.places[r];
        bool have = false;
        for (auto& entry : there)
          if (entry.id == v.id) {
            entry = moved;
            have = true;
          }
        if (!have) there.push_back(moved);
        break;
      }
    }
  // The eyes' tracks (iteration 15): whom each was this tick, for the next.
  for (const auto& v : visible_) {
    if (v.sighting < 0 || v.sighting >= static_cast<int>(obs.sightings.size())) continue;
    const int track = obs.sightings[static_cast<size_t>(v.sighting)].track;
    if (track >= 0) track_of_[track] = TrackSeen{v.id, now_};
  }
  for (auto it = track_of_.begin(); it != track_of_.end();) {
    if (now_ - it->second.t > 60) it = track_of_.erase(it);
    else ++it;
  }
  // Expected things that should be in view but are not: gone, or moved out
  // of sight. Each is a small surprise, once, and counts against staying put.
  // Not while she is unsure which place she is in (iteration 14): then what
  // is not here may be in the place she has just left.
  for (auto& entry : list) {
    if (place_doubt_) break;
    if (entry.confirmed || entry.missed || entry.elsewhere) continue;  // elsewhere (16.1): not expected in this room
    if (dist(obs.x, obs.y, entry.x, entry.y) > kMissingRange) continue;
    if (!in_view(obs, entry.x, entry.y)) continue;  // out of the eyes' view (iteration 10): out of sight, not missing
    const float on_record = size_on_record(mem_, mem_.entity(entry.id));
    if (hidden(obs, entry.x, entry.y, on_record)) {  // iteration 16: something in front of it
      hidden_ticks_++;
      continue;
    }
    // Eyes with depth are the judge of an empty spot (Quest 7, the user's
    // rule that a known thing where it was draws no curiosity): a thing is
    // missing only when its spot is well inside the view, the eyes did not
    // merely miss a frame, and the depth sees clear past it. Depth that
    // stops at its spot is the thing, unreported (on the headset the eyes
    // made out one thing in several a frame, and 138 "not where I expected
    // it" in one run sent her back to the same things over and over).
    // (Within arm's reach the eyes are the judge as before: up close they
    // make out a thing against a wall too, and the depth at a spot by a
    // wall says "something there" of the wall itself.)
    if (obs.scan.known() && dist(obs.x, obs.y, entry.x, entry.y) > kDepthJudgeRange) {
      if (!in_view(obs, entry.x, entry.y, 15.f)) continue;  // the edge of the view: not a clear look
      if (eyes_track() && now_ - mem_.entity(entry.id).last_seen <= 1) continue;  // seen there a tick ago: a frame missed
      if (!seen_past(obs, entry.x, entry.y, on_record)) {
        unseen_ticks_++;
        continue;
      }
    }
    if (her_doing(entry.id)) continue;  // Quest 14: she pushed it a moment ago: gone on from where it was by her own doing
    // Quest 18: with her rooms made one, a copy of a thing she made by day in
    // a copy of the room meets the thing on one list, both at its spot; she
    // sees one of the two there, and the other is not missing. A thing she
    // sees at its spot that could be it by her sleep's rule for copies (of
    // its kind and shape, its size, its colour unless both were seen up
    // close, neither moving by itself) is it, as far as being there goes; the
    // sleep makes the two one.
    if (known_rooms_ && like_at_spot(entry.id, entry.x, entry.y)) {
      entry.confirmed = true;
      continue;
    }
    // Quest 18: found not where she expected it once, it is not found so again
    // until she has seen it since. (Her rooms made one, she comes into the
    // same list from every side; each coming in was a new surprise at the
    // same absence, and each wore down how surely it stays put.)
    if (known_rooms_ && absent_.count(entry.id)) {
      entry.missed = true;
      continue;
    }
    entry.missed = true;
    if (known_rooms_) absent_.insert(entry.id);
    auto& e = mem_.entity(entry.id);
    // Quest 27: a place is where it was: not seen there is her eyes' doing (on the headset they lose the stairs' post
    // as she stands on the flight), no news and no move.
    if (things_known_again_ && is_place(e)) {
      quiet_moves_++;
      continue;
    }
    const bool its_way = moves_by_itself(e);  // Quest 17: as it was before this move
    e.stay_put = std::max(0.f, e.stay_put - 0.15f);
    e.moves++;  // Quest 7: gone from where it was
    if (still_things_) e.missed++;  // Quest 28: missed where it was, not seen to move
    if (its_way) {  // it moves by itself: gone from where it was is what such things do
      quiet_moves_++;
      if (e.person && warmth(e) > 0.4f) spark(kSadness, 0.3f * warmth(e));  // a liked person gone is still a small loss
      continue;
    }
    surprise_ += 0.3f;
    surprised_at_[entry.id] = clock_;
    journal_.log(now_, mem_.name_of(entry.id) + " is not where I expected it");
    // A liked person gone from where they were: a small loss.
    if (e.person && warmth(e) > 0.4f) spark(kSadness, 0.3f * warmth(e));
  }
  // Something new or surprising sparks wonder: look closer.
  if (surprise_ > 0.f) spark(kWonder, 0.25f * std::min(1.f, surprise_));
  // A known thing's spot in clear view without the thing there (iteration
  // 15): clear view is well inside the camera's view (15 degrees in from its
  // edge) and within the distance she sees things clearly at, and eyes that
  // keep tracks may miss a frame (seen there a tick ago, it is there). The
  // finding stands until she sees it again (situation_signature).
  if (obs.view.known)
    for (const auto& e : mem_.entities) {
      if (e.person || e.seen == 0 || e.last_place != place_ || visible_of(e.id)) continue;
      if (!in_view(obs, e.lx, e.ly, 15.f) || dist(obs.x, obs.y, e.lx, e.ly) > sight_range_) continue;
      if (eyes_track() && now_ - e.last_seen <= 1) continue;
      if (hidden(obs, e.lx, e.ly, size_on_record(mem_, e))) continue;  // iteration 16: something in front of its spot
      if (obs.scan.known() && dist(obs.x, obs.y, e.lx, e.ly) > kDepthJudgeRange && !seen_past(obs, e.lx, e.ly, size_on_record(mem_, e))) continue;  // Quest 7: the depth stops at its spot: something is there
      spot_empty_[e.id] = now_;
    }
}

// ---------------------------------------------------------------- kinds of things (Quest 17)

bool Mind::known_by_kind(const EntityRecord& e) const {
  if (!kinds_ || e.person || e.seen == 0 || e.id == mem_.dock || e.touched > 0 || e.hurt_count > 0) return false;
  if (e.suspected != kNoEntity || e.verified_not || !e.claims.empty()) return false;  // a lookalike is checked itself, as ever
  if (mem_.trait_num(e.id, "temperature", -1.f) >= kWarmCounts) return false;         // warmth near a thing always counts
  const Kind* s = mem_.specific_of(e.id);
  if (!s || s->hurt > 0) return false;  // one of its kind hurt her: each is its own
  const Kind* b = mem_.basic_of(e.id);
  const Kind* safe = s->fine >= kKindHeld ? s : (b && b->named && b->hurt == 0 && b->fine >= kKindHeld ? b : nullptr);
  if (!safe) return false;
  if (feels_touch()) {
    const bool by_s = s->pushed >= kKindPushed && s->did_all() != kDidNotKnown;
    const bool by_b = b && b->named && b->pushed >= kKindPushed + 1 && b->did_all() != kDidNotKnown;
    if (!by_s && !by_b) return false;
  }
  if (fear_estimate(e) > 0.05f || known_hazard(e, nullptr, nullptr) || unchecked_word_on(e) || reading_warning(e, nullptr) > 0.f) return false;
  return true;
}

Mind::PushGuess Mind::kind_push_guess(const EntityRecord& e) const {
  // Analogy in its plainest form (the user: "walking up the hierarchy"): with
  // nothing like it lived, what the instances of its kind did, then of the
  // kind above, then of the kind above that, less surely the higher she has
  // to climb. At the bottom they must all agree; higher up two in three.
  PushGuess g;
  if (!kinds_ || e.person || e.pushed > 0) return g;
  const Kind* chain[3] = {mem_.specific_of(e.id), mem_.basic_of(e.id), mem_.top_of(e.id)};
  static const float sure[3] = {0.6f, 0.45f, 0.3f};
  for (int level = 0; level < 3; ++level) {
    const Kind* k = chain[level];
    if (!k || k->pushed < level + 1) continue;
    int best = kDidStay;
    for (int d = kDidStay; d <= kDidComeBack; ++d)
      if (k->did[d] > k->did[best]) best = d;
    if (level == 0 ? k->did_all() == kDidNotKnown : 3 * k->did[best] < 2 * k->pushed) continue;
    g.known = true;
    g.did = best;
    g.heft = k->heft_n > 0 ? k->heft_sum / static_cast<float>(k->heft_n) : -1.f;
    g.sure = sure[level];
    g.kind = level == 2 ? k->name : plural_of(k->name);
    return g;
  }
  return g;
}

std::string Mind::say_kind(EntityId id) const {
  if (!kinds_ || id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return "";
  const auto& e = mem_.tag(id);
  if (e.person || e.seen == 0) return "";
  const Kind* s = mem_.specific_of(id);
  const Kind* b = mem_.basic_of(id);
  const Kind* t = mem_.top_of(id);
  if (!s || !b) return "";
  std::ostringstream os;
  const std::string name = mem_.name_of(id);
  if (id == mem_.dock) {
    os << name << " is my dock: the one of its kind, a place.";
    return os.str();
  }
  if (s->members > 1) os << name << " is one of " << s->members << " " << plural_of(s->name) << " I know";
  else os << name << " is the only " << s->name << " I know";
  if (b->name != s->name) os << ", a kind of " << b->name;
  if (t) os << "; " << plural_of(b->name) << " are " << t->name << (t->named ? ", I read" : ", as far as I have found");
  os << ".";
  const Kind* k = s->fine + s->hurt + s->pushed > 0 ? s : b;
  if (k->fine + k->hurt + k->pushed > 0) {
    os << " Of " << plural_of(k->name) << " I have touched " << k->fine << " without harm";
    if (k->hurt > 0) os << " and " << k->hurt << " hurt me, so each is its own";
    if (k->pushed > 0) {
      const int all = k->did_all();
      if (all != kDidNotKnown) os << "; the " << k->pushed << " I pushed all " << did_words(all);
      else os << "; the " << k->pushed << " I pushed did not all do the same, so each is its own";
    }
    os << ".";
  }
  if (known_by_kind(e)) os << " I have not handled this one: I take it for what its kind is.";
  const std::string odd = mem_.odd_about(id);
  if (!odd.empty()) os << " What is its own: " << odd << ".";
  else if (!mem_.whole(id)) os << " Of this one I keep where it is.";
  return os.str();
}

int Mind::handled(const EntityRecord& e) const {
  if (e.touched > 0 || !known_by_kind(e)) return e.touched;
  const Kind* s = mem_.specific_of(e.id);
  const Kind* b = mem_.basic_of(e.id);
  return (std::max)(s ? s->fine : 0, b && b->named ? b->fine : 0);
}

bool Mind::moves_by_itself(const EntityRecord& e) const {
  if (!kinds_ || e.seen == 0 || e.id == mem_.dock) return false;
  if (e.person) return e.moves > 0;
  // Quest 27: a place (the stairs, a dock: the class "a place" of her kinds) moves for nobody, whatever her eyes made
  // of it (on the headset they lose the stairs' post as she stands on the flight: "gone from where it was").
  if (things_known_again_ && is_place(e)) return false;
  if (e.hurt_count > 0 || e.specific_fear > 0.05f) return false;  // what hurt her is watched: where it is, is news
  if (seen_moves(e) >= 3) return true;  // Quest 28: what she saw move, not what her eyes missed
  const Kind* s = mem_.specific_of(e.id);
  return s && s->movers >= 2 && 2 * s->movers >= s->members;
}

bool Mind::someone_else_at(EntityId who, float x, float y) const {
  for (const auto& v : visible_)
    if (v.id != who && mem_.entity(v.id).person && dist(v.x, v.y, x, y) <= kStandInStep) return true;
  return false;
}

bool Mind::is_place(const EntityRecord& e) const {
  if (e.person) return false;
  const std::string kd = mem_.trait(e.id, "kind");
  return kd == "stairs" || kd == "dock";
}

int Mind::merge_copies(const char* when) {
  if (!kinds_) return 0;
  int merged = 0;
  std::map<EntityId, int> into;
  const size_t n = mem_.entities.size();
  auto knows = [&](const EntityRecord& e) { return 100 * (e.hurt_count + e.touched + e.pushed) + 10 * (e.close_looks > 0 ? 1 : 0) + (e.called.empty() ? 0 : 5); };
  for (size_t i = 0; i < n; ++i) {
    for (size_t j = i + 1; j < n; ++j) {
      const EntityRecord& a = mem_.tag(static_cast<EntityId>(i));
      const EntityRecord& b = mem_.tag(static_cast<EntityId>(j));
      if (a.person || b.person || a.seen == 0 || b.seen == 0 || a.same_as != kNoEntity || b.same_as != kNoEntity) continue;
      if (floor_of_x(a.lx) != floor_of_x(b.lx)) continue;
      const std::string ka = mem_.trait(a.id, "kind"), kb = mem_.trait(b.id, "kind");
      if (ka != kb) continue;
      const float d = dist(a.lx, a.ly, b.lx, b.ly);
      bool same = false;
      if (ka == "dock") {
        same = mem_.dock != kNoEntity && (a.id == mem_.dock || b.id == mem_.dock) && d <= kOneDock;
      } else {
        if (!same_shape_family(mem_.trait(a.id, "shape"), mem_.trait(b.id, "shape"))) continue;
        bool sa = false, sb = false;
        const float za = size_on_record(mem_, a, &sa), zb = size_on_record(mem_, b, &sb);
        if (sa && sb && std::fabs(za - zb) > 0.35f && (std::max)(za, zb) > 2.f * (std::min)(za, zb)) continue;
        // Their colours agree, or one of them was never seen up close (a colour read from across the room is a reading).
        const std::string ca = mem_.trait(a.id, "color"), cb = mem_.trait(b.id, "color");
        if (ca != cb && a.close_looks > 0 && b.close_looks > 0) continue;
        // Seen at the same moment at their last look: two things side by side (the twins), not one twice. (Quest 27:
        // not a place: two records of a flight of stairs within a step of each other are the one flight, and copies
        // made in two ticks running were seen so; a record that took a copy carries its later sighting.)
        const bool a_place = things_known_again_ && is_place(a);
        if (!a_place && std::llabs(static_cast<long long>(a.last_seen) - static_cast<long long>(b.last_seen)) <= 1) continue;
        if (moves_by_itself(a) || moves_by_itself(b)) continue;  // where a thing that moves was says nothing of which one it is
        same = d <= (std::max)(kSameSpot, 0.6f * (std::max)(za, zb));
      }
      if (!same) continue;
      EntityId to = a.id, from = b.id;
      if (b.id == mem_.dock || (a.id != mem_.dock && knows(b) > knows(a))) std::swap(to, from);
      if (!mem_.merge_into(from, to)) continue;
      ++merged;
      into[to]++;
      for (size_t li = 0; li < later_.size();) {
        if (later_[li].thing == from) drop_later(li);
        else ++li;
      }
      closer_.erase(from);
      closer_listed_.erase(from);
      surprised_at_.erase(from);
      gone_.erase(from);
      absent_.erase(from);
      interest_.erase(from);
      spot_empty_.erase(from);
      pending_new_.erase(from);
      leave_be_until_.erase(from);
      thing_be_.erase(from);
      for (auto& kv : nos_)  // Quest 27: what someone said no to is the thing it was a copy of
        if (kv.second.erase(from) > 0) kv.second.insert(to);
      if (looked_up_.erase(from) > 0) looked_up_.insert(to);
      visible_.erase(std::remove_if(visible_.begin(), visible_.end(), [&](const Visible& v) { return v.id == from; }), visible_.end());
      if (goal_.target == from) goal_.target = to;
      if (from == static_cast<EntityId>(i)) break;  // the outer record is gone: on to the next
    }
  }
  if (merged > 0) {
    copies_merged_ += merged;
    // Named by the thing each copy is part of now (a thing that took copies
    // and was then found to be a copy itself counts with the thing it went
    // into), the most copied first.
    std::map<EntityId, int> by_thing;
    for (const auto& kv : into) {
      EntityId t = kv.first;
      for (int step = 0; step < 8 && mem_.tag(t).same_as != kNoEntity; ++step) t = mem_.tag(t).same_as;
      by_thing[t] += kv.second;
    }
    std::vector<std::pair<int, EntityId>> most;
    for (const auto& kv : by_thing) most.push_back({kv.second, kv.first});
    std::stable_sort(most.begin(), most.end(), [](const std::pair<int, EntityId>& x, const std::pair<int, EntityId>& y) { return x.first > y.first; });
    std::string which;
    int listed = 0;
    for (const auto& p : most) {
      if (listed++ >= 4) {
        which += ", and others";
        break;
      }
      which += (which.empty() ? "" : ", ") + mem_.name_of(p.second) + (p.first > 1 ? " " + std::to_string(p.first) + " times over" : "");
    }
    journal_.log(now_, std::string(when) + " I went over the things I know: " + std::to_string(merged) + (merged == 1 ? " record was a copy" : " records were copies") +
                           " of a thing I already knew, by its kind and where it is (" + which + "): each is one thing now");
  }
  return merged;
}

// ---- People she cannot get to: "Call out, then wait" (Quest 26) ----

// Quest 27 (the user, 26 November: "Longer waits for things"): a thing she cannot get to, or gets nowhere toward,
// is let be kLeaveBeTicks the first time, twice as long each time it comes to this again, kThingBeMost at most.
// Returns the end of her journal's line: `first` the first time (as it was before), then " again (N times now): I
// leave it be a longer while" (going round something, where the line names the thing: " be a longer while (N times
// now)").
std::string Mind::leave_thing_be(EntityId id, const char* first, bool round) {
  const int times = ++thing_be_[id];
  const Tick span = (std::min)(kThingBeMost, kLeaveBeTicks * (Tick{1} << (std::min)(times - 1, 3)));
  leave_be_until_[id] = clock_ + span;
  if (times == 1) return first;  // the first time: as before
  things_let_be_++;
  if (round) return fmt(" be a longer while (%.0f times now)", static_cast<double>(times));
  return fmt(" again (%.0f times now): I leave it be a longer while", static_cast<double>(times));
}

std::string Mind::leave_person_be(EntityId id, const Observation& obs) {
  const int times = ++person_be_[id];
  const Tick span = (std::min)(kPersonBeMost, kLeaveBeTicks * (Tick{1} << (std::min)(times - 1, 3)));
  leave_be_until_[id] = clock_ + span;
  // How near this walk wanted to bring her (its stop distance, with the arrival's margin: goal_done): only that
  // near is "by them". (Within speaking distance is not: a walk to help wants her at arm's length.)
  person_reach_[id] = (has_goal_ && goal_.target == id ? goal_.stop_at : 0.f) + 0.15f;
  people_let_be_++;
  const std::string name = mem_.name_of(id);
  // Called out when they are in her sight and within a call; otherwise there is nobody to tell.
  const Visible* v = visible_of(id);
  const bool hears = v != nullptr && v->distance <= kShoutRange;
  (void)obs;
  if (hears) {
    PendingSay call;
    call.to = id;
    call.text = name == "someone" ? std::string("I cannot get to you from here.") : name + ", I cannot get to you from here.";
    call.loud = true;
    to_say_.push_back(call);
    people_called_to_++;
  }
  std::string line = times > 1 ? fmt(" again (%.0f times now)", static_cast<double>(times)) : std::string();
  line += hears ? ": I call out that I cannot get to them, and leave them be" : ": they are not in my sight to tell, and I leave them be";
  line += times > 1 ? " a longer while" : " a while";
  return line;
}

// ---- One person, one record (Quest 26) ----

EntityId Mind::person_of_face(const std::string& face) const {
  // The record she knows a face by: of the people on record with that face,
  // the one she has seen most (the first of equals). By their tags alone:
  // whose body is in her store on disk is known as well as whose is here.
  if (face.empty()) return kNoEntity;
  EntityId best = kNoEntity;
  int most = -1;
  for (const auto& e : mem_.entities) {
    if (!e.person || e.same_as != kNoEntity || mem_.trait(e.id, "face") != face) continue;
    if (e.seen > most) {
      most = e.seen;
      best = e.id;
    }
  }
  return best;
}

bool Mind::fold_person(EntityId from, EntityId to) {
  const EntityId count = static_cast<EntityId>(mem_.entities.size());
  if (from == to || from < 0 || to < 0 || from >= count || to >= count) return false;
  // The needs she holds for either, as they stood: none of what follows is
  // the last action's doing, in either direction.
  for (const Affect* a : {&affect_, &prev_affect_})
    for (const auto& n : a->needs)
      if (n.person == from || n.person == to) {
        superseded_.emplace_back(from, n.state);
        superseded_.emplace_back(to, n.state);
      }
  const bool from_later = mem_.tag(from).last_seen > mem_.tag(to).last_seen;  // which of the two she saw last
  if (!mem_.merge_person(from, to)) return false;
  people_merged_++;
  auto re = [&](EntityId& id) {
    if (id == from) id = to;
  };
  // One need a person and state: the one that is further along stands, with
  // what both hold. And none for a state they are no longer in: the later
  // sighting of the two says how they are now, so a need held under the
  // record seen earlier goes when its state is not that one. (A need under
  // the record seen later is as her needs' own rule left it.)
  const std::string state_now = mem_.entity(to).current_state();
  auto along = [](NeedStatus st) {
    switch (st) {
      case NeedStatus::Accepted: return 5;
      case NeedStatus::NotNow: return 4;
      case NeedStatus::Declined: return 3;
      case NeedStatus::Offered: return 2;
      case NeedStatus::Unasked: return 1;
      default: return 0;
    }
  };
  auto fold_needs = [&](std::vector<Need>& needs, bool counted) {
    for (auto& n : needs) {
      const bool earlier = n.person == (from_later ? to : from);
      re(n.person);
      if (!earlier || n.request || n.asked || n.state == "asked" || n.status == NeedStatus::Resolved) continue;
      if (!state_now.empty() && n.state != state_now) {
        n.status = NeedStatus::Resolved;
        if (counted) needs_folded_++;
      }
    }
    for (size_t i = 0; i < needs.size(); ++i) {
      Need& a = needs[i];
      if (a.person != to || a.status == NeedStatus::Resolved) continue;
      for (size_t j = i + 1; j < needs.size(); ++j) {
        Need& b = needs[j];
        if (b.person != to || b.status == NeedStatus::Resolved || b.state != a.state || b.request != a.request) continue;
        if (along(b.status) > along(a.status)) a.status = b.status;
        a.severity = (std::max)(a.severity, b.severity);
        a.since = (std::min)(a.since, b.since);
        a.last_offer = (std::max)(a.last_offer, b.last_offer);
        a.offers = (std::max)(a.offers, b.offers);
        a.asked = a.asked || b.asked;
        a.helped = a.helped || b.helped;
        b.status = NeedStatus::Resolved;
        if (counted) needs_folded_++;
      }
    }
    needs.erase(std::remove_if(needs.begin(), needs.end(), [](const Need& n) { return n.status == NeedStatus::Resolved; }), needs.end());
  };
  fold_needs(affect_.needs, true);
  fold_needs(prev_affect_.needs, false);
  // Her word and theirs, what she asked and told them, what they asked of her.
  for (auto& p : promises_) re(p.person);
  for (size_t i = 0; i < promises_.size(); ++i)
    for (size_t j = i + 1; j < promises_.size();) {
      if (promises_[j].person == promises_[i].person && promises_[j].state == promises_[i].state) promises_.erase(promises_.begin() + static_cast<std::ptrdiff_t>(j));
      else ++j;
    }
  for (auto& p : their_promises_) re(p.person);
  for (auto& q : questions_) {
    re(q.to);
    re(q.about);
  }
  for (auto& d : doubts_) re(d.person);
  for (auto& u : recent_unasked_) re(u.person);
  for (auto& sy : to_say_) {
    re(sy.to);
    re(sy.about);
  }
  for (auto& f : thoughts_) re(f.asker);
  for (auto& kv : calls_taken_) re(kv.second);
  for (auto& kv : danger_cases_) re(kv.second.person);
  auto re_pairs = [&](std::set<std::pair<EntityId, EntityId>>& set) {
    std::set<std::pair<EntityId, EntityId>> out;
    for (auto pr : set) {
      re(pr.first);
      re(pr.second);
      out.insert(pr);
    }
    set.swap(out);
  };
  re_pairs(asked_about_);
  re_pairs(shared_);
  {
    std::set<std::pair<EntityId, std::string>> out;
    for (auto pr : words_only_) {
      re(pr.first);
      out.insert(pr);
    }
    words_only_.swap(out);
  }
  {  // Quest 27: what they said no to is the person's
    std::map<std::pair<EntityId, std::string>, std::set<EntityId>> out;
    for (const auto& kv : nos_) {
      auto key = kv.first;
      re(key.first);
      out[key].insert(kv.second.begin(), kv.second.end());
    }
    nos_.swap(out);
  }
  // A coin between a person and their own copy decided nothing.
  for (auto it = rescue_coins_.begin(); it != rescue_coins_.end();) {
    if (it->first.first == from || it->first.second == from) it = rescue_coins_.erase(it);
    else ++it;
  }
  // What she keeps by person goes to the person, where the person has none.
  auto move_key = [&](std::map<EntityId, Tick>& m) {
    auto it = m.find(from);
    if (it == m.end()) return;
    auto at = m.find(to);
    if (at == m.end() || at->second < it->second) m[to] = it->second;
    m.erase(from);
  };
  move_key(asked_help_of_);
  move_key(room_until_);
  move_key(shared_at_);
  move_key(looked_at_);
  move_key(recalled_at_);
  move_key(shoulder_glanced_);
  move_key(leave_be_until_);
  move_key(addressed_at_);
  move_key(said_yes_at_);
  move_key(tribe_glanced_);
  auto move_in = [&](std::set<EntityId>& set) {
    if (set.erase(from) > 0) set.insert(to);
  };
  move_in(owe_apology_);
  move_in(primed_);
  move_in(prev_primed_);
  move_in(said_eye_on_);
  move_in(tribe_looked_for_);
  move_in(met_);
  if (person_be_.count(from)) {  // how often she could not get to them
    person_be_[to] = (std::max)(person_be_[to], person_be_[from]);
    person_be_.erase(from);
  }
  if (person_reach_.count(from)) {  // and how near that walk wanted her: the nearer of the two
    person_reach_[to] = person_reach_.count(to) ? (std::min)(person_reach_[to], person_reach_[from]) : person_reach_[from];
    person_reach_.erase(from);
  }
  if (interest_.count(from)) {
    if (!interest_.count(to)) interest_[to] = interest_[from];
    interest_.erase(from);
  }
  if (meet_tries_.count(from)) {
    meet_tries_[to] = (std::max)(meet_tries_[to], meet_tries_[from]);
    meet_tries_.erase(from);
  }
  if (movers_.count(from)) {
    if (!movers_.count(to)) movers_[to] = movers_[from];
    movers_.erase(from);
  }
  if (tribe_seen_.count(from)) {
    if (!tribe_seen_.count(to)) tribe_seen_[to] = tribe_seen_[from];
    tribe_seen_.erase(from);
  }
  // What stood for the copy alone goes with it.
  motion_.erase(from);
  face_depth_.erase(from);
  surprised_at_.erase(from);
  pending_new_.erase(from);
  spot_empty_.erase(from);
  closer_.erase(from);
  closer_listed_.erase(from);
  known_again_said_.erase(from);
  look_tries_.erase(from);
  gone_.erase(from);
  absent_.erase(from);
  out_of_reach_.erase(from);
  backed_off_.erase(from);
  no_way_round_.erase(from);
  as_close_.erase(from);
  miss_.erase(from);
  beyond_.erase(from);
  keep_away_until_.erase(from);
  later_wait_until_.erase(from);
  rounds_made_.erase(from);
  reflect_.passed_things.erase(from);
  reflect_.left_times.erase(from);
  reflect_.left_until.erase(from);
  for (size_t li = 0; li < later_.size();) {
    if (later_[li].thing == from) drop_later(li);
    else ++li;
  }
  auto re_pairs_t = [&](std::vector<std::pair<EntityId, Tick>>& v) {
    for (auto& pr : v) re(pr.first);
    for (size_t i = 0; i < v.size(); ++i)
      for (size_t j = i + 1; j < v.size();) {
        if (v[j].first == v[i].first) v.erase(v.begin() + static_cast<std::ptrdiff_t>(j));
        else ++j;
      }
  };
  re_pairs_t(working_);
  re_pairs_t(thinking_);
  for (auto& kv : track_of_) re(kv.second.id);
  visible_.erase(std::remove_if(visible_.begin(), visible_.end(), [&](const Visible& v) { return v.id == from; }), visible_.end());
  // A habit of going to the copy is a habit of going to them: the stronger of the two.
  {
    const std::string was = ":" + std::to_string(from) + "@", is = ":" + std::to_string(to) + "@";
    std::vector<std::pair<std::string, Habit>> moved;
    for (auto it = habits_.begin(); it != habits_.end();) {
      const size_t at = it->first.find(was);
      if (at == std::string::npos) {
        ++it;
        continue;
      }
      moved.emplace_back(it->first.substr(0, at) + is + it->first.substr(at + was.size()), it->second);
      it = habits_.erase(it);
    }
    for (const auto& mv : moved) {
      auto at = habits_.find(mv.first);
      if (at == habits_.end()) {
        habits_[mv.first] = mv.second;
      } else {
        at->second.uses += mv.second.uses;
        at->second.last_used = (std::max)(at->second.last_used, mv.second.last_used);
        if (mv.second.strength > at->second.strength) {
          at->second.strength = mv.second.strength;
          at->second.phrase = mv.second.phrase;
        }
      }
    }
  }
  // What she is at with the copy she is at with them; a goal that was aimed
  // at the copy is let go (no credit or blame: who it is has changed, not
  // what she did), and the vote sets out again with the person she knows.
  if (has_goal_ && goal_.target == from) {
    abandon_goal_habit();
    has_goal_ = false;
  }
  if (has_interrupted_ && interrupted_.target == from) has_interrupted_ = false;
  re(prev_intent_.target);
  re(expecting_.target);
  re(follow_.who);
  re(follow_gid_);
  re(lead_.who);
  re(lead_gid_);
  re(focus_);
  re(hold_for_);
  re(guilt_toward_);
  re(fear_source_);
  re(prev_fear_source_);
  re(coin_won_);
  re(coin_lost_);
  re(gaze_at_);
  re(called_by_);
  re(watch_person_);
  re(novelty_.asked);
  re(novelty_.kept_on);
  if (has_novelty_ && novelty_.thing == from) {
    novelty_.thing = to;
    if (novelty_.what.compare(0, 7, "someone") == 0) novelty_.what = mem_.name_of(to) + novelty_.what.substr(7);
  }
  return true;
}

// Quest 27 (the user, 26 November: "Strangers fade"): a stranger she never saw the face of, not seen for a long
// while and never dealt with, is let go. Dealt with: met up close, a need of theirs, a word between them (a promise,
// a question, a claim, a warning, a name they gave, what she has to say to them, a call), something she lived with
// them in her memory, where she is going or whom she leads, follows or leaves be.
int Mind::fade_strangers(const char* when) {
  if (!strangers_fade_) return 0;
  std::set<EntityId> dealt(met_.begin(), met_.end());
  for (const Affect* a : {&affect_, &prev_affect_})
    for (const auto& n : a->needs) dealt.insert(n.person);
  for (const auto& p : promises_) dealt.insert(p.person);
  for (const auto& p : their_promises_) dealt.insert(p.person);
  for (const auto& q : questions_) {
    dealt.insert(q.to);
    dealt.insert(q.about);
  }
  for (const auto& d : doubts_) dealt.insert(d.person);
  for (const auto& u : recent_unasked_) dealt.insert(u.person);
  for (const auto& sy : to_say_) {
    dealt.insert(sy.to);
    dealt.insert(sy.about);
  }
  for (const auto& f : thoughts_) dealt.insert(f.asker);
  for (const auto& kv : calls_taken_) dealt.insert(kv.second);
  for (const auto& kv : danger_cases_) dealt.insert(kv.second.person);
  for (const auto& pr : asked_about_) dealt.insert(pr.first);
  for (const auto& pr : shared_) dealt.insert(pr.first);
  for (const auto& pr : words_only_) dealt.insert(pr.first);
  for (const auto& kv : person_be_) dealt.insert(kv.first);
  for (const auto& kv : nos_) dealt.insert(kv.first.first);
  for (const auto& x : mem_.experiences)  // something she did with them (going toward them, or looking about, is not)
    if (x.act != Act::Wait && x.act != Act::Explore && x.act != Act::Approach && x.act != Act::ApproachCautiously && x.act != Act::Retreat) dealt.insert(x.entity);
  for (const auto& e : mem_.entities) {
    for (const auto& c : e.claims) dealt.insert(c.person);
    dealt.insert(e.warned.begin(), e.warned.end());
    if (e.called_by != kNoEntity) dealt.insert(e.called_by);
  }
  if (has_goal_) dealt.insert(goal_.target);
  dealt.insert(lead_.who);
  dealt.insert(follow_.who);
  int faded = 0;
  for (size_t i = 0; i < mem_.entities.size(); ++i) {
    const EntityRecord& e = mem_.tag(static_cast<EntityId>(i));
    if (!e.person || e.same_as != kNoEntity || e.seen == 0 || dealt.count(e.id) || now_ - e.last_seen < kStrangerFade) continue;
    if (!mem_.trait(e.id, "face").empty()) continue;
    const EntityId id = e.id;
    if (!mem_.let_go_person(id)) continue;
    ++faded;
    for (auto it = track_of_.begin(); it != track_of_.end();) {
      if (it->second.id == id) it = track_of_.erase(it);
      else ++it;
    }
    leave_be_until_.erase(id);
    meet_tries_.erase(id);
    room_until_.erase(id);
    gone_.erase(id);
    absent_.erase(id);
    interest_.erase(id);
    visible_.erase(std::remove_if(visible_.begin(), visible_.end(), [&](const Visible& v) { return v.id == id; }), visible_.end());
  }
  if (faded > 0) {
    strangers_faded_ += faded;
    journal_.log(now_, std::string(when) + " I let go of " + std::to_string(faded) + (faded == 1 ? " stranger" : " strangers") +
                           " I never saw the face of, not seen for a long while and never dealt with: I keep no record of them now");
  }
  return faded;
}

int Mind::merge_people(const char* when) {
  if (!people_known_again_) return 0;
  std::map<std::string, std::vector<EntityId>> by_face;  // the faces she knows, each with its records
  for (const auto& e : mem_.entities) {
    if (!e.person || e.same_as != kNoEntity) continue;
    const std::string face = mem_.trait(e.id, "face");
    if (!face.empty()) by_face[face].push_back(e.id);
  }
  int merged = 0;
  const int needs_before = needs_folded_;
  std::vector<std::pair<int, EntityId>> most;
  for (const auto& kv : by_face) {
    if (kv.second.size() < 2) continue;
    const EntityId to = person_of_face(kv.first);
    int n = 0;
    for (const EntityId from : kv.second)
      if (from != to && fold_person(from, to)) ++n;
    if (n > 0) {
      merged += n;
      most.push_back({n, to});
    }
  }
  if (merged > 0) {
    std::stable_sort(most.begin(), most.end(), [](const std::pair<int, EntityId>& x, const std::pair<int, EntityId>& y) { return x.first > y.first; });
    std::string which;
    int listed = 0;
    for (const auto& p : most) {
      if (listed++ >= 6) {
        which += ", and others";
        break;
      }
      which += (which.empty() ? "" : ", ") + mem_.name_of(p.second) + (p.first > 1 ? " " + std::to_string(p.first) + " times over" : "");
    }
    const int needs = needs_folded_ - needs_before;
    journal_.log(now_, std::string(when) + " I went over the people I know: " + std::to_string(merged) + (merged == 1 ? " record was a copy" : " records were copies") +
                           " of someone I already knew, by their face (" + which + "): each is one person now" +
                           (needs > 0 ? "; " + std::to_string(needs) + (needs == 1 ? " need I held for a copy went with it" : " needs I held for copies went with them") : std::string()));
  }
  return merged;
}

// ---- The rooms of a big hall (Tifa on the Quest 18) ----

bool Mind::room_anchor(const EntityRecord& e) const {
  // A thing that does not move by itself, seen twice; where it is, the lists
  // and her eyes must agree (1 m). Not `stay_put`, which the very copies of a
  // room this is to mend wear down (a thing seen from two copies seems to
  // jump), nor "never seen to move": she pushes most of what she handles,
  // and a thing she moved is where she left it.
  return !e.person && e.same_as == kNoEntity && e.seen >= 2 && !moves_by_itself(e);
}

bool Mind::like_at_spot(EntityId id, float x, float y) const {
  // A thing she sees now, under another record, at the spot where this one
  // is expected (x, y), that could be it, by her sleep's rule for copies:
  // of its kind, not plainly another shape or size, of its colour unless
  // both were seen up close (a close look that found "something else, in
  // its place" stands), and within kSameSpot of the spot (more for a thing
  // over a metre: 0.6 of its size). Not recognition's wider spot, its size
  // again: the twins, a step and a half apart, would each stand at the
  // other's. Not one made this very tick.
  const EntityRecord& b = mem_.tag(id);
  if (b.person || b.seen == 0 || b.same_as != kNoEntity) return false;
  const std::string kb = mem_.trait(b.id, "kind"), shb = mem_.trait(b.id, "shape"), cb = mem_.trait(b.id, "color");
  bool sb = false;
  const float zb = size_on_record(mem_, b, &sb);
  for (const auto& v : visible_) {
    if (v.id == kNoEntity || v.id == id || v.is_new) continue;
    const EntityRecord& a = mem_.tag(v.id);
    if (a.person || a.same_as != kNoEntity) continue;
    const std::string ka = mem_.trait(a.id, "kind"), sha = mem_.trait(a.id, "shape");
    if (!ka.empty() && !kb.empty() && ka != kb) continue;
    if (!sha.empty() && !shb.empty() && !same_shape_family(sha, shb)) continue;
    bool sa = false;
    const float za = size_on_record(mem_, a, &sa);
    if (sa && sb && std::fabs(za - zb) > 0.35f && (std::max)(za, zb) > 2.f * (std::min)(za, zb)) continue;
    if (mem_.trait(a.id, "color") != cb && a.close_looks > 0 && b.close_looks > 0) continue;
    if (dist(v.x, v.y, x, y) <= (std::max)(kSameSpot, 0.6f * (std::max)(za, zb))) return true;
  }
  return false;
}

void Mind::merge_room(PlaceId from, PlaceId to) {
  if (!mem_.merge_rooms(from, to)) return;
  auto re = [&](PlaceId& p) {
    if (p == from) p = to;
  };
  re(place_);
  re(last_place_);
  re(trail_place_);
  for (auto& p : room_trail_) re(p);
  room_trail_.erase(std::unique(room_trail_.begin(), room_trail_.end()), room_trail_.end());
  if (!room_trail_.empty() && room_trail_.back() == place_) room_trail_.pop_back();  // the way back is not the room she is in
  if (second_looked_.erase(from) > 0) second_looked_.insert(to);
  if (visited_.erase(from) > 0) visited_.insert(to);
  auto cells = looked_cells_.find(from);
  if (cells != looked_cells_.end()) {
    const LookedFloor was = cells->second;
    looked_cells_.erase(cells);
    LookedFloor& into = looked_cells_[to];
    into.clean.insert(was.clean.begin(), was.clean.end());
    for (const auto& kv : was.glimpsed_clean) into.glimpsed_clean.insert(kv);
  }
  if (fresh_room_ == from) fresh_room_ = -1;
  rooms_merged_++;
}

void Mind::know_room_again(const Observation& obs) {
  if (!known_rooms_ || fresh_room_ < 0) return;
  if (place_ != fresh_room_ || clock_ - fresh_room_at_ > kRoomKnownTicks) {
    fresh_room_ = -1;  // she has left it, or it has been hers long enough to be a room of its own
    return;
  }
  const Room* here = mem_.room(fresh_room_);
  if (here == nullptr) {
    fresh_room_ = -1;
    return;
  }
  // The stay-put things she has seen since she came in (her eyes rest on one
  // thing at a time), on her side of every doorway, listed in another room
  // of this floor where she saw them.
  auto& by_room = fresh_seen_;
  for (const auto& v : visible_) {
    if (v.id == kNoEntity || v.is_new || !room_anchor(mem_.tag(v.id))) continue;
    bool through = false;
    for (const auto& d : obs.doorways) through = through || segments_cross(obs.x, obs.y, v.x, v.y, d.x0, d.y0, d.x1, d.y1);
    for (const auto& d : here->doors) through = through || segments_cross(obs.x, obs.y, v.x, v.y, d.x0, d.y0, d.x1, d.y1);
    if (through) continue;
    for (const auto& kv : mem_.places) {
      if (kv.first == fresh_room_) continue;
      const Room* r = mem_.room(kv.first);
      if (r == nullptr || r->floor != floor_ || (r->edges() == 0 && r->doors.empty())) continue;
      for (const auto& entry : kv.second)
        if (entry.id == v.id && !entry.elsewhere && dist(entry.x, entry.y, v.x, v.y) < 1.f) {
          by_room[kv.first].insert(v.id);
          break;
        }
    }
  }
  PlaceId best = -1;
  for (const auto& kv : by_room) {
    if (static_cast<int>(kv.second.size()) < kRoomKnownBy) continue;
    if (best < 0) {
      if (mem_.room(kv.first) != nullptr) best = kv.first;
      continue;
    }
    const size_t n = kv.second.size(), bn = by_room[best].size();
    const Room* r = mem_.room(kv.first);
    const Room* b = mem_.room(best);
    if (r == nullptr) continue;  // made one with another in her sleep since
    if (b == nullptr || n > bn || (n == bn && r->edges() > b->edges())) best = kv.first;  // among copies alike, the one she knows best
  }
  if (best < 0) return;
  // A plain room whose four walls are known and do not hold her is not this room.
  const Room* r = mem_.room(best);
  if (r == nullptr || (r->known() && !r->irregular && !r->holds(obs.x, obs.y, 1.f))) return;
  const std::vector<EntityId> by(by_room[best].begin(), by_room[best].end());
  const PlaceId was = fresh_room_;
  merge_room(was, best);
  rooms_known_again_++;
  fresh_room_ = -1;
  journal_.log(now_, "this is " + place_name(best) + " again: I know it by " + mem_.name_of(by[0]) + " and " + mem_.name_of(by[1]) +
                         " where I left them; the room I took for new, " + place_name(was) + ", was it all along");
}

int Mind::merge_rooms_by_things(const char* when) {
  if (!known_rooms_) return 0;
  // Her own rooms, from sight: a place a body named, with no wall or doorway
  // of its own, is the body's and is left as it is.
  auto own = [&](const Room& r) { return r.edges() > 0 || !r.doors.empty(); };
  auto anchors_of = [&](PlaceId p) {
    std::vector<const PlaceEntry*> out;
    auto it = mem_.places.find(p);
    if (it == mem_.places.end()) return out;
    for (const auto& entry : it->second)
      if (!entry.elsewhere && room_anchor(mem_.tag(entry.id))) out.push_back(&entry);
    return out;
  };
  // Walls that say two rooms cannot be one: by the walls each knows, they
  // lie side by side, overlapping by no more than a step (things seen by a
  // wall between them were filed in both). Copies of one room overlap: the
  // walls a copy knows may be guesses from where she stood (on the headset
  // the lobby's copies were [8,32]x[0,20], [8,36]x[0,12], [4,21]x[0,22]...).
  auto walls_apart = [](const Room& a, const Room& b) {
    return (a.has_x1 && b.has_x0 && a.x1 <= b.x0 + 1.f) || (b.has_x1 && a.has_x0 && b.x1 <= a.x0 + 1.f) ||
           (a.has_y1 && b.has_y0 && a.y1 <= b.y0 + 1.f) || (b.has_y1 && a.has_y0 && b.y1 <= a.y0 + 1.f);
  };
  int merged = 0;
  std::map<PlaceId, int> into;
  for (int pass = 0; pass < 64; ++pass) {
    bool any = false;
    for (size_t i = 0; i < mem_.rooms.size() && !any; ++i) {
      for (size_t j = i + 1; j < mem_.rooms.size() && !any; ++j) {
        const Room& a = mem_.rooms[i];
        const Room& b = mem_.rooms[j];
        if (a.floor != b.floor || !own(a) || !own(b) || walls_apart(a, b)) continue;
        const auto la = anchors_of(a.place), lb = anchors_of(b.place);
        int shared = 0;
        for (const PlaceEntry* ea : la)
          for (const PlaceEntry* eb : lb)
            if (ea->id == eb->id && dist(ea->x, ea->y, eb->x, eb->y) < 1.f) {
              ++shared;
              break;
            }
        const int smaller = static_cast<int>((std::min)(la.size(), lb.size()));
        if (shared < kRoomKnownBy || 2 * shared < smaller) continue;
        // The one she knows best is kept: the most walls known, then the oldest.
        PlaceId keep = a.place, go = b.place;
        if (b.edges() > a.edges() || (b.edges() == a.edges() && b.place < a.place)) std::swap(keep, go);
        merge_room(go, keep);
        into[keep] += 1 + into[go];
        into.erase(go);
        ++merged;
        any = true;
      }
    }
    if (!any) break;
  }
  if (merged > 0) {
    std::vector<std::pair<int, PlaceId>> most;
    for (const auto& kv : into) most.push_back({kv.second, kv.first});
    std::stable_sort(most.begin(), most.end(), [](const std::pair<int, PlaceId>& x, const std::pair<int, PlaceId>& y) { return x.first > y.first; });
    std::string which;
    int listed = 0;
    for (const auto& p : most) {
      if (listed++ >= 4) {
        which += ", and others";
        break;
      }
      which += (which.empty() ? "" : ", ") + place_name(p.second) + (p.first > 1 ? " " + std::to_string(p.first) + " times over" : "");
    }
    journal_.log(now_, std::string(when) + " I went over the rooms I know: " + std::to_string(merged) + (merged == 1 ? " room was" : " rooms were") +
                           " a room I already knew, by the things in it (" + which + "): each is one room now");
  }
  return merged;
}

void Mind::verify_lookalike(EntityRecord& e, const QualitySet& q, Tick t, float distance) {
  const auto& f = mem_.entity(e.suspected);
  const QualitySet fs = f.stable();
  if (!missing_keys(mem_.qs, q, fs).empty()) return;  // cannot tell yet: look closer
  const auto sims = per_key_similarity(mem_.qs, fs, q);
  std::string differs;
  for (const auto& kv : sims)
    if (kv.second < 0.5f) differs = kv.first;
  if (!differs.empty()) {
    e.verified_not = true;
    e.differs_on() = differs;
    e.suspected = kNoEntity;
    // Seen clearly from further than she could reach out: the eyes (a heat
    // view sees how warm a thing is from across the room) settled it.
    journal_.log(t, "verified" + std::string(distance > kCloseLookRange ? " from here, by eye" : "") + ": " + mem_.name_of(e.id) + " is not " +
                        mem_.name_of(f.id) + " (" + differs + " differs): explore carefully");
  } else {
    e.specific_fear = std::max(e.specific_fear, f.specific_fear * 0.9f);
    e.suspected = kNoEntity;
    journal_.log(t, "verified: " + mem_.name_of(e.id) + " is like " + mem_.name_of(f.id) + " in every quality: " +
                        (e.specific_fear > virtues_.avoid_threshold() ? "avoid" : "as wary of it as of that"));
  }
}

void Mind::track_glimpse(const Observation& obs, int index, const std::vector<Quality>& rough, std::set<EntityId>& matched, int at_spot) {
  // Seen only from the corner of her eye (iteration 10). A thing she knows,
  // near where she expects it, is that thing: she keeps track of where it is,
  // and learns nothing new of it. Anything else is a glimpse: it draws her
  // eyes, and she does nothing else with it until she has looked.
  const auto& s = obs.sightings[static_cast<size_t>(index)];
  bool person = false, kind_known = false;
  std::string cue;
  for (const auto& q : rough) {
    if (q.key == "kind") {
      kind_known = true;
      person = q.tag == "person";
    }
    if (q.key == "state" && emergency_cue(q.tag)) cue = q.tag;
  }
  // How alike the glimpse is to what she knows of a thing, on the few
  // qualities a glimpse has, each weighed by how sure the eyes were of it.
  auto likeness = [&](const EntityRecord& e) {
    float sum = 0.f, weight = 0.f;
    for (const auto& q : rough) {
      if (q.key == "state") continue;
      const QualityId g = mem_.qs.intern(q);
      float best = -1.f;
      for (const auto& kv : e.qualities())
        if (mem_.qs.rec(kv.first).key == q.key) best = std::max(best, mem_.qs.similarity(g, kv.first));
      if (best < 0.f) continue;  // nothing on her record to set it against
      sum += q.confidence * best;
      weight += q.confidence;
    }
    return weight > 0.f ? sum / weight : 0.5f;
  };
  auto& list = mem_.places[place_];
  int best = -1;
  float best_score = 0.f;
  // At a known thing's spot, seen since she came in (iteration 15): decided
  // with everything else she sees, in recognize.
  if (at_spot >= 0 && at_spot < static_cast<int>(list.size())) {
    best = at_spot;
    best_score = 1.f;
    matched.erase(list[static_cast<size_t>(at_spot)].id);  // spoken for by this very glimpse
  }
  for (size_t k = 0; k < list.size() && best_score < 1.f; ++k) {
    const auto& e = mem_.entity(list[k].id);
    if (matched.count(e.id) || (kind_known && e.person != person)) continue;
    const float d = dist(list[k].x, list[k].y, s.x, s.y);
    if (d > 1.5f) continue;  // a glimpse keeps track of a thing near where it was, no further
    const float score = 0.6f * std::exp(-d / 1.5f) + 0.4f * likeness(e);
    if (score > best_score) {
      best_score = score;
      best = static_cast<int>(k);
    }
  }
  // Nothing known where it is: the eyes' track (iteration 15), a second
  // witness. A thing they followed a moment ago on the same track, a few
  // steps from where it was, is that thing (one on the move).
  auto tr = s.track >= 0 ? track_of_.find(s.track) : track_of_.end();
  if (best_score < 0.6f && tr != track_of_.end() && now_ - tr->second.t <= 3 && !matched.count(tr->second.id))
    for (size_t k = 0; k < list.size(); ++k)
      if (list[k].id == tr->second.id && (!kind_known || mem_.entity(list[k].id).person == person) && dist(list[k].x, list[k].y, s.x, s.y) <= 3.f) {
        best = static_cast<int>(k);
        best_score = 1.f;
      }
  if (best >= 0 && best_score >= 0.6f) {
    auto& entry = list[static_cast<size_t>(best)];
    auto& e = mem_.entity(entry.id);
    gone_.erase(e.id);  // it has turned up
    absent_.erase(e.id);  // Quest 18: seen again
    const bool coming = !e.person && e.id != mem_.dock && e.last_seen == now_ - 1 && e.last_place == place_ &&
                        comes_at(obs.x, obs.y, e.lx, e.ly, s.x, s.y);
    matched.insert(e.id);
    entry.x = s.x;
    entry.y = s.y;
    entry.last_seen = now_;
    entry.confirmed = true;
    e.lx = s.x;
    e.ly = s.y;
    e.last_place = place_;
    e.last_seen = now_;
    Visible v;
    v.id = e.id;
    v.sighting = index;
    v.q = e.stable();
    v.x = s.x;
    v.y = s.y;
    v.distance = dist(obs.x, obs.y, s.x, s.y);
    if (s.nearest >= 0.f) {  // Quest 13
      v.nearest = s.nearest;
      face_depth_[e.id] = std::max(0.f, v.distance - s.nearest);
    }
    v.clear = false;
    v.cue = e.person ? cue : std::string();
    v.coming = coming;
    if (s.has_facing) {  // which way they face shows from the corner of her eye too (iteration 14)
      v.has_facing = true;
      v.fx = s.fx;
      v.fy = s.fy;
    }
    visible_.push_back(v);
    return;
  }
  Glimpse g;
  g.x = s.x;
  g.y = s.y;
  g.t = obs.t;
  g.rough = rough;
  g.person = person;
  g.cue = person ? cue : std::string();
  g.track = s.track;
  g.turn = head_turn_;
  g.cut = s.cut;
  // The glimpse it was last tick, a step away: is it moving toward her? The
  // one the eyes say is the same thing (iteration 15: their track), else the
  // nearest, if it is not where it was (iteration 15: where that one was is
  // in view now, and nothing is seen there; else it may be there still, and
  // this another thing, as two lookalikes side by side are).
  auto still_there = [&](const Glimpse& pg) {
    if (!in_view(obs, pg.x, pg.y)) return true;
    for (size_t k = 0; k < obs.sightings.size(); ++k)
      if (static_cast<int>(k) != index && dist(obs.sightings[k].x, obs.sightings[k].y, pg.x, pg.y) < 0.5f) return true;
    return false;
  };
  const Glimpse* before = nullptr;
  float bd = 2.5f;
  for (const auto& pg : prev_glimpses_) {
    const float d = dist(pg.x, pg.y, s.x, s.y);
    if (s.track >= 0 && pg.track == s.track && d < 2.5f) {
      before = &pg;
      break;
    }
    if (d < bd && (d < 0.5f || !still_there(pg))) {
      bd = d;
      before = &pg;
    }
  }
  if (before) {
    // Step after step (iteration 15): one jump of what the eyes saw is not
    // something coming at her.
    const float dt = static_cast<float>(std::max<Tick>(1, g.t - before->t));
    const float stx = (s.x - before->x) / dt, sty = (s.y - before->y) / dt;
    g.steps = before->steps;
    g.steps.add(stx, sty, step_trusted(before->x, before->y, s.x, s.y, before->turn, s.cut || before->cut, obs));
    if (!person && comes_at(obs.x, obs.y, before->x, before->y, s.x, s.y)) {
      float pvx = 0.f, pvy = 0.f;
      bool trust = false;
      const int agree = g.steps.proven(kComingSteps, pvx, pvy, trust);
      g.coming = agree >= kComingSteps && trust;
      g.maybe_coming = agree >= 1 && !g.coming;  // a step or two: a look, nothing more
    }
  }
  glimpses_.push_back(g);
}

void Mind::attend(const Observation&) {
  // What breaks in at once (iteration 10): someone in serious trouble or
  // asking for help right now, seen clearly (an open need) or glimpsed, and
  // anything coming at her. Each new one snaps her eyes to it (choose_gaze),
  // and what she was doing is set aside, with no credit or blame for it, to
  // go back to afterwards if it is still worth doing. What she does about it
  // is decided as ever: permission first, the rescue order for several.
  interrupt_now_ = false;
  auto emergency_need = [&](EntityId id) -> const Need* {
    for (const auto& n : affect_.needs)
      if (n.person == id && !n.request && n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined && (n.severity >= 0.9f || n.asked))
        return &n;
    return nullptr;
  };
  std::set<std::string> now;
  std::vector<std::string> fresh;
  std::set<EntityId> about;  // the people it is about
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    if (e.person) {
      const Need* n = emergency_need(v.id);
      // What she can see of them (iteration 15): not when they have said no
      // to help with that very state, or it was seen to, or it can wait:
      // their word stands, however they look from here. (Jo, hurt and
      // having said no, snapped her attention each time her own looking
      // about brought Jo back into the camera's view: 57 times in a life.)
      bool cue_counts = emergency_cue(v.cue);
      if (cue_counts)
        for (const auto& nd : affect_.needs)
          if (nd.person == v.id && !nd.request && nd.state == v.cue &&
              (nd.status == NeedStatus::Declined || nd.status == NeedStatus::NotNow || nd.status == NeedStatus::Resolved))
            cue_counts = false;
      if (!n && !cue_counts) continue;
      const std::string key = "person " + std::to_string(v.id);
      now.insert(key);
      about.insert(v.id);
      if (!emergencies_.count(key))
        fresh.push_back(n ? (n->asked ? mem_.name_of(v.id) + " is asking me for help" : mem_.name_of(v.id) + " looks " + n->state)
                          : mem_.name_of(v.id) + " looks " + v.cue + ", from what I can see from here");
    } else if (v.coming) {
      const std::string key = "coming " + std::to_string(v.id);
      now.insert(key);
      if (!emergencies_.count(key)) fresh.push_back(mem_.name_of(v.id) + " is coming at me");
    }
  }
  for (const auto& g : glimpses_) {
    if (g.person && !g.cue.empty()) {
      const std::string key = fmt("someone %.0f,%.0f", g.x, g.y);
      now.insert(key);
      if (!emergencies_.count(key)) fresh.push_back(fmt("someone over by (%.0f, %.0f) looks ", lx(g.x), g.y) + g.cue);
    } else if (g.coming) {
      now.insert("something coming");
      if (!emergencies_.count("something coming")) fresh.push_back(fmt("something is coming at me from over by (%.0f, %.0f)", lx(g.x), g.y));
    }
  }
  // Serious harm seconds away for someone (iteration 11): worry, and her eyes
  // go to them.
  for (const auto& d : dangers_) {
    const std::string key = "danger " + d.key;
    now.insert(key);
    about.insert(d.person);
    if (!emergencies_.count(key)) {
      fresh.push_back(danger_words(d));
      spark(kWorry, 0.4f);
    }
  }
  if (!fresh.empty()) {
    for (const auto& f : fresh) journal_.log(now_, "my attention snaps to it: " + f);
    interrupt_now_ = true;
    // Already on her way to them, or helping someone in need: nothing to set
    // aside. Otherwise what she was doing waits, judged neither way.
    const bool on_it = has_goal_ && goal_.target != kNoEntity && about.count(goal_.target);
    const bool helping = has_goal_ && goal_.target != kNoEntity && mem_.entity(goal_.target).person && active_need(goal_.target);
    if (has_goal_ && !on_it && !helping) set_aside_goal();
  }
  emergencies_ = now;
  // Something unexpected she was looking into (iteration 13) can wait: an
  // emergency comes first, and the thing goes on her list for later. (After
  // the emergencies are set, so that what it set aside is not gone back to
  // in the middle of one.)
  if (!fresh.empty() && has_novelty_) resolve_novelty(novelty_short() + " can wait: something more pressing", true);
  // Over, and not busy with it any more: time to think about going back.
  // Already at it again (looking around is looking around): nothing to say.
  // Not while something unexpected has her attention (iteration 13): what it
  // set aside waits until she has dealt with it.
  if (now.empty() && has_interrupted_ && !resume_check_ && !has_novelty_) {
    const bool helping = has_goal_ && goal_.target != kNoEntity && mem_.entity(goal_.target).person && active_need(goal_.target);
    const bool again = has_goal_ && goal_.act == interrupted_.act && goal_.target == interrupted_.target;
    if (again) {
      has_interrupted_ = false;
      resumed_++;  // back at it already: nothing to say, but she went back
    }
    else if (!helping) resume_check_ = true;
  }
}

void Mind::note_sides_seen(const Observation& obs) {
  // Which sides of her the camera shows now (iteration 14): for looking
  // about while she waits, and for looking round for the others.
  if (!obs.view.known || obs.view.fov >= 360.f) return;
  const float vl = std::sqrt(obs.view.dx * obs.view.dx + obs.view.dy * obs.view.dy);
  if (vl <= 1e-6f) return;
  for (int k = 0; k < kLookAboutSides; ++k) {
    const float a = static_cast<float>(k) * (6.2831853f / static_cast<float>(kLookAboutSides));
    const float c = (std::cos(a) * obs.view.dx + std::sin(a) * obs.view.dy) / vl;
    if (std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f <= 0.5f * obs.view.fov) side_seen_[static_cast<size_t>(k)] = clock_;
  }
}

bool Mind::near_danger(float x, float y) const {
  // Within reach of a danger she knows of (iteration 14): a hazard she knows
  // (it hurt her, she was told, she read it) that stays put here, or a drop
  // the body knows, no further than someone walking briskly gets in the 3
  // seconds a danger is seen ahead.
  for (const auto& h : mem_.entities) {
    if (h.person || h.id == mem_.dock || h.seen == 0 || h.last_place != place_ || h.stay_put < 0.5f) continue;
    if (dist(x, y, h.lx, h.ly) <= kWatchReach && known_hazard(h, nullptr, nullptr)) return true;
  }
  for (const auto& a : drops_) {
    const float dx = std::max(0.f, std::max(a.x0 - x, x - a.x1)), dy = std::max(0.f, std::max(a.y0 - y, y - a.y1));
    if (dx * dx + dy * dy <= kWatchReach * kWatchReach) return true;
  }
  return false;
}

int Mind::stalest_side(Tick seen_before) const {
  // The side of her seen least lately, of those not seen since seen_before.
  int stalest = -1;
  for (int k = 0; k < kLookAboutSides; ++k)
    if (side_seen_[static_cast<size_t>(k)] < seen_before && (stalest < 0 || side_seen_[static_cast<size_t>(k)] < side_seen_[static_cast<size_t>(stalest)]))
      stalest = k;
  return stalest;
}

void Mind::choose_gaze(const Observation& obs, Intent& intent) {
  // Where to look next (iteration 10), in this order: an emergency (the
  // person in the worst trouble, then something coming at her); a person
  // asking for help right now, or a voice she has not put a face to; what
  // she is doing (she works out what is in focus before she investigates
  // it); then, free to look about, what reminds her of a focus of her
  // lifestyle, then by curiosity.
  auto look = [&](float x, float y, EntityId id) {
    intent.looks = true;
    intent.look_x = x;
    intent.look_y = y;
    intent.look_at = id;
  };
  auto pinned = [&](float x, float y, EntityId id) {
    look(x, y, id);
    gaze_free_ = false;
  };
  // Serious harm seconds away (iteration 11) comes first: the person it
  // threatens soonest, so that she sees them clearly enough to act.
  const Danger* soonest = nullptr;
  for (const auto& d : dangers_)
    if (!soonest || d.ttc < soonest->ttc) soonest = &d;
  if (soonest) {
    // Going to a thing coming at them to move it aside, or moving it
    // (iteration 14): her eyes on the thing, with every other look at the
    // person, so that the danger stays one she has seen clearly; and on the
    // thing when it is within her reach and she has yet to see it there.
    if (unasked_thing_ != kNoEntity) {
      for (const auto& d : dangers_) {
        if (d.thing != unasked_thing_) continue;
        const Tick seen = last_looked_at(d.person);
        if (unasked_look_ || (seen >= 0 && clock_ - seen <= 1)) {
          if (const Visible* tv = visible_of(d.thing)) return pinned(tv->x, tv->y, tv->id);
          if (d.out_of_view) return pinned(d.tx, d.ty, d.thing);
        }
        break;
      }
    }
    // A thing coming at them that has gone out of the camera's view
    // (iteration 14): with the person seen clearly a moment ago, a look back
    // at the thing, to see it is still coming; then the person again.
    if (soonest->out_of_view) {
      const Tick seen = last_looked_at(soonest->person);
      if (seen >= 0 && clock_ - seen <= 1 && visible_of(soonest->person) && visible_of(soonest->person)->clear)
        return pinned(soonest->tx, soonest->ty, soonest->thing);
    }
    if (const Visible* dv = visible_of(soonest->person)) return pinned(dv->x, dv->y, dv->id);
    // Out of the camera's view (iteration 14): she turns to where they were.
    const auto& pe = mem_.entity(soonest->person);
    return pinned(pe.lx, pe.ly, soonest->person);
  }
  // A thing on the move toward someone, or her, a step or two, not yet the
  // three that make it count (iteration 15): her eyes go to it, to see
  // whether it keeps coming, as anyone's would. Nothing is done about it,
  // and what she is doing goes on: the evidence is gathered by watching.
  if (watch_) {
    const std::string key = watch_thing_ == kNoEntity ? std::string("something") : "thing " + std::to_string(watch_thing_);
    if (said_watching_.insert(key).second) {
      const std::string what = watch_thing_ == kNoEntity ? std::string("something") : mem_.name_of(watch_thing_);
      journal_.log(now_, what + (watch_whom_ == "me" ? std::string(" seems to be on the move toward me") : " seems to be on the move toward " + watch_whom_) +
                             ": I watch it, to see whether it keeps coming");
    }
    watches_++;
    // Whom it may be coming at, seen clearly at least every third tick, so
    // that should it keep coming she can act at once (a danger needs them
    // seen clearly a moment ago).
    if (watch_person_ != kNoEntity) {
      const Tick seen = last_looked_at(watch_person_);
      if (seen < 0 || clock_ - seen >= 2) {
        if (const Visible* pv = visible_of(watch_person_)) return pinned(pv->x, pv->y, pv->id);
        const auto& pe = mem_.entity(watch_person_);
        return pinned(pe.lx, pe.ly, watch_person_);
      }
    }
    if (watch_thing_ != kNoEntity)
      if (const Visible* wv = visible_of(watch_thing_)) return pinned(wv->x, wv->y, wv->id);
    return pinned(watch_x_, watch_y_, watch_thing_);
  }
  const Visible* worst = nullptr;
  float worst_sev = 0.f;
  for (const auto& v : visible_) {
    if (!mem_.entity(v.id).person) continue;
    float sev = 0.f;
    for (const auto& n : affect_.needs)
      if (n.person == v.id && !n.request && n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined && n.severity >= 0.9f)
        sev = std::max(sev, n.severity);
    if (emergency_cue(v.cue)) sev = std::max(sev, severity_of(v.cue));
    if (sev <= 0.f) continue;
    if (v.id == focus_) sev += 1.f;  // the rescue order's choice comes first
    if (!worst || sev > worst_sev || (sev == worst_sev && v.distance < worst->distance)) {
      worst = &v;
      worst_sev = sev;
    }
  }
  // A sweep of the head (iteration 12): a glance at someone she saw on the
  // move nearby a moment ago and has not had her eyes on for a few ticks
  // (out of the camera's view, or only in the corner of her eye), where they
  // should be by now; and, with a camera on her head, now and then a glance
  // over her shoulder at anyone she knows is nearby but out of its view. So
  // a danger is caught wherever it is, not only in front of the camera. One
  // glance every few ticks, the person longest unseen first; her eyes go
  // back to what she is doing in between, and never leave someone in danger
  // (the pin above), nor someone in trouble she has not seen clearly for a
  // moment, nor a voice she has yet to put a face to. Eyes that see
  // everything whole never lose anyone, so they never sweep.
  auto sweep_glance = [&]() {
    if (!head_sweep_ || !(focusing_eyes_ || obs.view.known) || voice_) return false;
    // Not while she looks for where a sound came from, nor the moment she
    // has found it (iteration 14): that look is itself the check on what
    // happened, and a thing on the move there is watched.
    if (has_novelty_ && (novelty_.search > 0 || (novelty_.found_at >= 0 && clock_ - novelty_.found_at <= 2))) return false;
    if (worst) {
      const Tick seen = last_looked_at(worst->id);
      if (!worst->clear && (seen < 0 || clock_ - seen > 2)) return false;
    }
    // A second look (iteration 14): someone the camera finds somewhere other
    // than where she last saw them, a while ago, keeps her eyes a tick more,
    // to see which way they are going. One sighting says where someone is;
    // it takes two to say where they are heading. Since iteration 15 a
    // heading counts only when seen step after step (kHeadingSteps), so the
    // second look comes too for someone seen to take a step this tick whose
    // heading is not yet proven (the steps too few, or none of them a step
    // the eyes could not have made): the evidence is gathered by looking,
    // not by waiting for the next glance.
    if (obs.view.known)
      for (const auto& v : visible_) {
        if (!mem_.entity(v.id).person) continue;
        const auto mo = motion_.find(v.id);
        if (mo == motion_.end()) continue;
        const bool found_moved = !mo->second.known && mo->second.moved_at == obs.t;
        const bool unproven = mo->second.known && mo->second.stepped_at == obs.t && mo->second.steady >= 1 &&
                              (mo->second.steady < kHeadingSteps || !mo->second.trusted);
        if (!found_moved && !unproven) continue;
        second_looks_++;
        pinned(v.x, v.y, v.id);
        return true;
      }
    EntityId pick = kNoEntity;
    float px = 0.f, py = 0.f;
    Tick oldest = -1;
    for (auto& kv : movers_) {
      Mover& m = kv.second;
      const Tick age = obs.t - m.t;
      const Visible* mv = visible_of(kv.first);
      const Tick seen = last_looked_at(kv.first);
      // The glance a tick ago found nobody where they should have been
      // (iteration 14): the next one swings wider.
      if (obs.view.known && m.glanced == clock_ - 1) m.lost = mv ? 0 : m.lost + 1;
      if ((mv && mv->clear) || (seen >= 0 && clock_ - seen < 3)) continue;  // her eyes are on them
      if (m.glanced >= 0 && clock_ - m.glanced < 3) continue;
      float x = mv ? mv->x : m.x + m.vx * static_cast<float>(age);
      float y = mv ? mv->y : m.y + m.vy * static_cast<float>(age);
      if (!mv && m.lost > 0) {
        const float swing = (m.lost % 2 == 1 ? kLostSwing : -kLostSwing) / 57.29578f;
        const float rx = x - obs.x, ry = y - obs.y;
        x = obs.x + rx * std::cos(swing) - ry * std::sin(swing);
        y = obs.y + rx * std::sin(swing) + ry * std::cos(swing);
      }
      if (dist(obs.x, obs.y, x, y) > kShoutRange) continue;
      // Quest 11 (the user, 11 November: "so her head quits bouncing
      // around"): through a camera, where she knows rooms, someone on the
      // move with no danger she knows of near them and no need of her open
      // is not followed out of view with her head, and in view has her eyes
      // every two seconds, not every three ticks (with several people
      // walking about, her eyes went from one to the next and back without
      // end). Near a danger, or in need, as before.
      if (rooms_mode_ && obs.view.known && !near_danger(x, y) && !active_need(kv.first)) {
        if (!mv) continue;
        if ((seen >= 0 && clock_ - seen < kMoverGlance) || (m.glanced >= 0 && clock_ - m.glanced < kMoverGlance)) continue;
      }
      const Tick since = seen < 0 ? 1000000 : clock_ - seen;
      if (pick == kNoEntity || since > oldest) {
        pick = kv.first;
        px = x;
        py = y;
        oldest = since;
      }
    }
    if (pick == kNoEntity && obs.view.known) {
      // Over her shoulder: a known person nearby, seen here lately, out of the
      // camera's view now, not glanced at for a while: every 3 seconds, and
      // (iteration 14) every second for someone within reach of a danger she
      // knows of, since a danger is seen at most 3 seconds ahead.
      for (const auto& e : mem_.entities) {
        if (!e.person || e.seen == 0 || e.last_place != place_ || visible_of(e.id)) continue;
        if (in_view(obs, e.lx, e.ly) || now_ - e.last_seen > 300 || dist(obs.x, obs.y, e.lx, e.ly) > kShoutRange) continue;
        // (Quest 11: with no danger near them and no need of her, every
        // half minute where she knows rooms: her head is not for ever going
        // round to each person behind her.)
        const Tick every = near_danger(e.lx, e.ly) ? kWatchTicks : (rooms_mode_ && !active_need(e.id) ? kShoulderRests : kShoulderTicks);
        auto g = shoulder_glanced_.find(e.id);
        if (g != shoulder_glanced_.end() && clock_ - g->second < every) continue;
        const Tick since = clock_ - last_looked_at(e.id);
        if (pick == kNoEntity || since > oldest) {
          pick = e.id;
          px = e.lx;
          py = e.ly;
          oldest = since;
        }
      }
      if (pick != kNoEntity) shoulder_glanced_[pick] = clock_;
    }
    if (pick == kNoEntity) return false;
    auto mv = movers_.find(pick);
    if (mv != movers_.end()) mv->second.glanced = clock_;
    head_sweeps_++;
    if (mv != movers_.end() && said_eye_on_.insert(pick).second) journal_.log(now_, mem_.name_of(pick) + " is on the move: keeping an eye on them");
    pinned(px, py, pick);
    return true;
  };
  if (sweep_glance()) return;
  if (worst) return pinned(worst->x, worst->y, worst->id);
  if (way_gaze_) {  // Quest 22: what stops her on her way
    way_gaze_ = false;
    return pinned(way_gx_, way_gy_, kNoEntity);
  }
  const Glimpse* gp = nullptr;
  for (const auto& g : glimpses_)
    if (g.person && !g.cue.empty() && (!gp || dist(obs.x, obs.y, g.x, g.y) < dist(obs.x, obs.y, gp->x, gp->y))) gp = &g;
  if (gp) return pinned(gp->x, gp->y, kNoEntity);
  const Visible* fast = nullptr;
  for (const auto& v : visible_)
    if (v.coming && (!fast || v.distance < fast->distance)) fast = &v;
  if (fast) return pinned(fast->x, fast->y, fast->id);
  for (const auto& g : glimpses_)
    if (g.coming) return pinned(g.x, g.y, kNoEntity);
  // Someone asking for help in words. A request ("come here", "follow me",
  // "give me room") does not hold her eyes (iteration 14): what she does
  // about it does, when she does it; held on the caller while she went to
  // something else, she could never see that thing clearly enough to touch.
  for (const auto& v : visible_)
    for (const auto& n : affect_.needs)
      if (n.person == v.id && n.asked && !n.request && n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined) return pinned(v.x, v.y, v.id);
  if (voice_) return pinned(voice_x_, voice_y_, kNoEntity);
  // Her name said, or a request made (iteration 14): her eyes go to whoever
  // said it, a moment.
  if (called_by_ != kNoEntity && clock_ - called_at_ <= 1)
    if (const Visible* cv = visible_of(called_by_)) return pinned(cv->x, cv->y, cv->id);
  // Looking for where a sound came from (iteration 14), and on her way to
  // where she guesses it was, at something caught that way.
  if (has_novelty_ && (novelty_.search > 0 || novelty_.glimpse_at == clock_)) return pinned(novelty_.look_x, novelty_.look_y, kNoEntity);
  // Following someone (Quest 20): her eyes on them, or on where they went,
  // before a look round a room she comes into and before anything new.
  if (follow_gaze_) return pinned(follow_gx_, follow_gy_, follow_gid_);
  if (lead_gaze_) return pinned(lead_gx_, lead_gy_, lead_gid_);  // Quest 21: on whom she takes, or where she last saw them
  // A look round the room she has just come into (iteration 15): left,
  // behind, right of the way she faced coming in, each held a moment, before
  // what she is doing and before looking about. Someone in trouble, a
  // danger, a voice, her name and a noise all come before it (above).
  if (room_look_left_ > 0 && obs.view.known) {
    if (clock_ < room_look_until_) return pinned(look_about_x_, look_about_y_, kNoEntity);
    static const float kQuarters[3] = {90.f, 180.f, -90.f};
    const float a = (room_look_head_ + kQuarters[3 - room_look_left_]) / 57.29578f;
    look_about_x_ = obs.x + 3.f * std::cos(a);
    look_about_y_ = obs.y + 3.f * std::sin(a);
    room_look_until_ = clock_ + kLookAboutHold;
    room_look_left_--;
    return pinned(look_about_x_, look_about_y_, kNoEntity);
  }
  // A thing that was not here before, seen first this tick (iteration 14):
  // her eyes go to it before anything is done about it.
  if (!has_novelty_)
    for (const auto& pn : pending_new_)
      if (pn.second == clock_)
        if (const Visible* pv = visible_of(pn.first)) return pinned(pv->x, pv->y, pv->id);
  // Something unexpected (iteration 13): her eyes stay on it while she decides
  // what to do about it and while she goes to see; watching what the others
  // do, a glance round at each of them in turn, then back to it.
  if (has_novelty_ && novelty_.phase <= 4) {
    if (novelty_.phase == 2) {
      const Visible* other = nullptr;
      Tick oldest = 0;
      for (const auto& v : visible_) {
        if (!mem_.entity(v.id).person || v.id == novelty_.thing || v.id == novelty_.asked) continue;
        auto g = tribe_glanced_.find(v.id);
        const Tick since = g == tribe_glanced_.end() ? 1000000 : clock_ - g->second;
        if (since < kTribeTicks) continue;
        if (!other || since > oldest) {
          other = &v;
          oldest = since;
        }
      }
      if (other) {
        tribe_glanced_[other->id] = clock_;
        return pinned(other->x, other->y, other->id);
      }
    }
    if (novelty_.placed) return pinned(novelty_.x, novelty_.y, novelty_.thing);
  }
  // Quest 14: a look the way a thing would go, before she pushes it.
  if (push_look_.at == clock_) return pinned(push_look_.x, push_look_.y, kNoEntity);
  // Quest 15: stepping off a thing to push it from beside it, her eyes stay
  // on it (through a camera a push needs the thing in view).
  if (step_off_thing_ != kNoEntity && clock_ <= step_off_until_ && step_off_thing_ < static_cast<EntityId>(mem_.entities.size()) &&
      intent.target == kNoEntity) {
    const Visible* sv = visible_of(step_off_thing_);
    const auto& se = mem_.entity(step_off_thing_);
    return pinned(sv ? sv->x : se.lx, sv ? sv->y : se.ly, step_off_thing_);
  }
  if (intent.target != kNoEntity && intent.target < static_cast<EntityId>(mem_.entities.size())) {
    const Visible* tv = visible_of(intent.target);
    const auto& e = mem_.entity(intent.target);
    return pinned(tv ? tv->x : e.lx, tv ? tv->y : e.ly, intent.target);
  }
  // Free to look about. A look is held a moment (two ticks), then moves on.
  if (gaze_free_ && clock_ - gaze_since_ < 2) {
    if (gaze_at_ != kNoEntity) {
      if (const Visible* gv = visible_of(gaze_at_)) return look(gv->x, gv->y, gaze_at_);
    } else {
      for (const auto& g : glimpses_)
        if (dist(g.x, g.y, gaze_x_, gaze_y_) < 1.f) return look(g.x, g.y, kNoEntity);
    }
  }
  // What reminds her of a focus by a cue of its own (not "anything" or
  // "person", which light everything alike): its cues in the file, on what
  // she can see of it, or cues she has learned.
  const Lifestyle* life = lifestyle();
  auto particular = [&](const Focus& f, const std::vector<Quality>& qs, bool person) {
    for (const auto& cue : f.cues)
      if (cue != "anything" && cue != "person" && cue != "people" && cue != "someone" && cue_matches(cue, qs, person)) return true;
    return false;
  };
  float best = 0.f, bx = 0.f, by = 0.f;
  EntityId bid = kNoEntity;
  bool bglimpse = false;
  for (const auto& g : glimpses_) {
    float score = 2.f + 0.5f / (1.f + dist(obs.x, obs.y, g.x, g.y));
    if (life)
      for (const auto& f : life->focuses)
        if (particular(f, g.rough, g.person)) score = std::max(score, 4.f);
    if (score > best) {
      best = score;
      bx = g.x;
      by = g.y;
      bid = kNoEntity;
      bglimpse = true;
    }
  }
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    const Tick last = last_looked_at(v.id);
    const float since = last < 0 ? 1000.f : static_cast<float>(clock_ - last);
    float score = 0.5f * std::min(1.f, since / 20.f);
    // Quest 11 (the user, 11 November: "her head quits bouncing around ...
    // its back and forth over and over over the same objects, she should
    // stop doing this"): through a camera, where she knows rooms, a thing
    // she knows, where it was, draws no look of its own (her eyes went
    // round every thing in view, the one longest unseen next, two ticks
    // each, for as long as she stood there). A person does, now and then:
    // how they are is read only in focus, and people come first with her.
    // (Not a thing she has reason to watch: one that moves, that hurt her or
    // looks like what did, that she fears, or that she knows for a hazard
    // keeps her eyes as before. In the danger room, with these looks gone
    // too, the ball kicked at Jo was seen coming in 36 lives of 100 where
    // it had been 56.)
    const bool watched = !e.person && (e.moves > 0 || e.hurt_count > 0 || e.specific_fear > 0.05f || (e.suspected != kNoEntity && !e.verified_not) ||
                                       known_hazard(e, nullptr, nullptr));
    const bool rests = rooms_mode_ && obs.view.known && !watched;
    if (rests) score = e.person && since >= kPersonGlance ? 0.5f : 0.f;
    auto sa = surprised_at_.find(v.id);
    if (sa != surprised_at_.end()) {
      const float newness = std::exp(-static_cast<float>(clock_ - sa->second) / static_cast<float>(feelings_.half_life()));
      // (Quest 11: where her eyes rest, a thing that surprised her has them
      // for a couple of seconds, not for as long as the surprise lasts in
      // her feelings: by then she has made of it what she will, and goes to
      // it or notes it. A person keeps them as before: someone seen to have
      // moved is how she sees harm coming. With people cut short too, the
      // danger room's ball kicked at Jo was stopped in 36 lives of 100 where
      // it had been 56, and deaf Jo kept from the stove in 62 where 76.)
      if (newness > 0.05f && !(rests && !e.person && clock_ - sa->second > kSurpriseLook)) score = std::max(score, 1.f + newness);
    }
    if (life && since >= (rests ? 150.f : 10.f)) {  // (Quest 11: what reminds her of a focus, every half minute, not every two seconds)
      std::vector<Quality> remembered;
      for (const auto& kv : e.qualities()) {
        const QualityRec& r = mem_.qs.rec(kv.first);
        if (!r.numeric) remembered.push_back(Quality::Tag(r.key, r.tag));
      }
      float lit = 0.f;
      for (const auto& f : life->focuses) {
        if (particular(f, remembered, e.person)) lit = 1.f;
        if (!e.person)
          for (const auto& kv : e.qualities()) {
            auto it = cue_strength_.find({f.name, kv.first});
            if (it != cue_strength_.end()) lit = std::max(lit, it->second);
          }
      }
      if (lit > 0.f) score = std::max(score, 3.f + lit);
    }
    if (score > best) {
      best = score;
      bx = v.x;
      by = v.y;
      bid = v.id;
      bglimpse = false;
    }
  }
  if (best > 0.f) {
    look(bx, by, bid);
    if (!gaze_free_ || bid != gaze_at_ || (bid == kNoEntity && dist(bx, by, gaze_x_, gaze_y_) >= 1.f)) gaze_since_ = clock_;
    gaze_free_ = true;
    gaze_at_ = bid;
    gaze_x_ = bx;
    gaze_y_ = by;
    if (bglimpse && eyed_glimpses_.insert({static_cast<int>(std::lround(bx)), static_cast<int>(std::lround(by))}).second)
      journal_.log(now_, fmt("something over by (%.0f, %.0f) catches my eye: I look to see what it is", lx(bx), by));
    return;
  }
  // Nothing in view to look at, and nothing to do (iteration 14): with a
  // camera she looks about the room, toward the side she has seen least
  // lately, a look held a moment, so that what goes on around her while she
  // waits is not lost behind her. Eyes that see all round need no looking
  // about; doing something, her eyes are on what she does.
  if (head_sweep_ && obs.view.known && !has_goal_ && intent.act == Act::Wait) {
    if (clock_ < look_about_until_) return look(look_about_x_, look_about_y_, kNoEntity);
    const int stalest = stalest_side(clock_ - (rooms_mode_ ? kLookAboutRests : kLookAboutTicks) + 1);  // Quest 11: waiting, she looks about now and then, not without end
    if (stalest >= 0) {
      const float a = static_cast<float>(stalest) * (6.2831853f / static_cast<float>(kLookAboutSides));
      look_about_x_ = obs.x + 3.f * std::cos(a);
      look_about_y_ = obs.y + 3.f * std::sin(a);
      look_about_until_ = clock_ + kLookAboutHold;
      looked_about_++;
      gaze_free_ = false;
      return look(look_about_x_, look_about_y_, kNoEntity);
    }
  }
  gaze_free_ = false;
  if (intent.act == Act::Explore) look(intent.tx, intent.ty, kNoEntity);  // where she is going
}

void Mind::prime(const Observation& obs) {
  // Focus-gated recall (iteration 10). The thing in focus calls up all she
  // knows of it; things seen only roughly call up nothing. A few things stay
  // in mind a moment after they leave her focus (working memory), and so do
  // the things she is busy with: her goal's target, what an emergency made
  // her set aside, the person the rescue order chose and anyone with an open
  // need of hers (they asked, or she is seeing to them).
  for (const auto& s : obs.sightings)
    for (const auto& q : s.qualities)
      if (q.confidence >= kGlimpsed && q.confidence < kSeenClearly) focusing_eyes_ = true;  // eyes that see some things roughly
  prev_primed_.swap(primed_);
  primed_.clear();
  for (const auto& v : visible_) {
    if (!v.clear) continue;
    primed_.insert(v.id);
    working_.erase(std::remove_if(working_.begin(), working_.end(), [&](const std::pair<EntityId, Tick>& w) { return w.first == v.id; }),
                   working_.end());
    working_.insert(working_.begin(), {v.id, clock_});
  }
  if (static_cast<int>(working_.size()) > working_size_) working_.resize(static_cast<size_t>(working_size_));
  for (const auto& w : working_)
    if (clock_ - w.second <= working_ticks_) primed_.insert(w.first);
  if (has_goal_ && goal_.target != kNoEntity) primed_.insert(goal_.target);
  if (has_interrupted_ && interrupted_.target != kNoEntity) primed_.insert(interrupted_.target);
  for (const auto& t : thinking_)  // Quest 6: what thinking brought to mind, held as working memory is
    if (clock_ - t.second <= working_ticks_) primed_.insert(t.first);
  if (has_novelty_ && novelty_.thing != kNoEntity) primed_.insert(novelty_.thing);  // iteration 13
  if (focus_ != kNoEntity) primed_.insert(focus_);
  for (const auto& n : affect_.needs)
    if (n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined) primed_.insert(n.person);
  // Anyone in danger, and what threatens them (iteration 11).
  for (const auto& d : dangers_) {
    primed_.insert(d.person);
    if (d.thing != kNoEntity) primed_.insert(d.thing);
  }
  // A known thing come into focus, not already in mind: she says what she
  // recalls of it, in a few words, once a while per thing. Only with eyes that
  // focus: where everything is seen whole, nothing comes into focus.
  if (!focusing_eyes_) return;
  for (const auto& v : visible_) {
    if (!v.clear || v.is_new || prev_primed_.count(v.id)) continue;
    auto at = recalled_at_.find(v.id);
    if (at != recalled_at_.end() && clock_ - at->second < kRecallLineTicks) continue;
    const std::string r = recall_of(v.id);
    if (r.empty()) continue;
    recalled_at_[v.id] = clock_;
    journal_.log(now_, "looking at " + mem_.name_of(v.id) + ", I recall: " + r);
  }
}

std::string Mind::recall_of(EntityId id) const {
  // Built from her record at the moment, like every readout: what she lived
  // first, then what she was told or read, then how she stands with it.
  if (id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return "";
  const auto& e = mem_.entity(id);
  std::vector<std::string> parts;
  if (e.person) {
    const auto& t = e.trust();
    if (t.forced > 0 && t.respect() < 0.5f) parts.push_back("they have pushed me around; I keep my distance");
    if (t.word_set_aside) parts.push_back("they told me something untrue, so I check what they say");
    for (const auto& x : mem_.experiences)
      if (x.act == Act::Help && x.entity == id && !x.imagined) {
        parts.push_back("I have helped them before");
        break;
      }
    if (t.helped_me > 0) parts.push_back("they plugged me in " + times_words(t.helped_me));
    if (t.promises_kept > 0) parts.push_back("they kept their word to me " + times_words(t.promises_kept));
    for (const auto& p : promises_)
      if (p.person == id) {
        parts.push_back("I said I would come back to them");
        break;
      }
    if (owe_apology_.count(id)) parts.push_back("I owe them an apology");
    if (known_person(e) && t.forced == 0 && !t.word_set_aside && t.score(virtues_.faith) >= 0.5f) parts.push_back("I trust them");
    if (e.liking >= 0.3f) parts.push_back("I like them");
    if (e.specific_fear > 0.2f) parts.push_back("I am afraid of them");
  } else {
    if (e.hurt_count > 0) parts.push_back("it hurt me " + times_words(e.hurt_count));
    else if (e.specific_fear > 0.5f) parts.push_back("it is just like something that hurt me");
    if (e.suspected != kNoEntity && !e.verified_not) parts.push_back("it looks like " + mem_.name_of(e.suspected) + ", which hurt me");
    if (e.verified_not && !e.differs_on().empty()) parts.push_back("it only looks like what hurt me (" + e.differs_on() + " differs)");
    if (id == mem_.dock) parts.push_back("it is where I charge");
    else if (e.touched > 0 && e.hurt_count == 0) parts.push_back("I have touched it " + times_words(e.touched) + " and it was fine");
    for (const auto& c : e.claims)
      if (c.person >= 0 && c.person < static_cast<EntityId>(mem_.entities.size())) {
        parts.push_back(mem_.name_of(c.person) + (c.safe ? " told me it is safe" : " warned me about it"));
        break;
      }
    for (const auto& r : mem_.readings)
      if (!r.dropped && !r.tried_on.count(id) && mem_.fits(id, r)) {
        parts.push_back(std::string("I read ") + (r.safe ? "it is safe" : "it can hurt") + ", not tried yet");
        break;
      }
    if (e.liking > 0.2f) parts.push_back("I like it");
    if (!parts.empty()) {
      if (e.specific_fear > virtues_.avoid_threshold()) parts.push_back("I keep my distance");
      else if (e.specific_fear > 0.2f || caution(e) > 0.2f) parts.push_back("I go carefully with it");
    }
  }
  std::string out;
  for (const auto& p : parts) out += (out.empty() ? "" : "; ") + p;
  return out;
}

// ---------------------------------------------------------------- acting without asking (iteration 11)

namespace {

// When two things closing on each other come within `reach` (ticks; 0 if
// already within it, -1 if never): r is where the other is, u how fast it
// closes, both relative to the first.
float time_to_within(float rx, float ry, float ux, float uy, float reach) {
  const float c = rx * rx + ry * ry - reach * reach;
  if (c <= 0.f) return 0.f;
  const float a = ux * ux + uy * uy;
  if (a < 1e-6f) return -1.f;
  const float b = 2.f * (rx * ux + ry * uy);
  const float disc = b * b - 4.f * a * c;
  if (disc < 0.f) return -1.f;
  const float t = (-b - std::sqrt(disc)) / (2.f * a);
  return t > 0.f ? t : -1.f;
}

// When someone at (px, py) going (vx, vy) a tick steps into the area (ticks;
// 0 if already in it, -1 if never).
float time_into(float px, float py, float vx, float vy, const Area& a) {
  float t0 = 0.f, t1 = 1e9f;
  const float p[2] = {px, py}, v[2] = {vx, vy}, lo[2] = {a.x0, a.y0}, hi[2] = {a.x1, a.y1};
  for (int k = 0; k < 2; ++k) {
    if (std::fabs(v[k]) < 1e-6f) {
      if (p[k] < lo[k] || p[k] > hi[k]) return -1.f;
      continue;
    }
    float ta = (lo[k] - p[k]) / v[k], tb = (hi[k] - p[k]) / v[k];
    if (ta > tb) std::swap(ta, tb);
    t0 = std::max(t0, ta);
    t1 = std::min(t1, tb);
  }
  if (t0 > t1 || t1 < 0.f) return -1.f;
  return t0;
}

bool inside(const Area& a, float x, float y, float margin) {
  return x >= a.x0 - margin && x <= a.x1 + margin && y >= a.y0 - margin && y <= a.y1 + margin;
}

// A person who cannot get out of the way by themselves, whatever is said.
bool cannot_move(const std::string& state) { return state == "hurt" || state == "unconscious" || state == "danger"; }

// How long a "don't" after an act unasked still counts as about it (her ticks).
constexpr Tick kDontTicks = 30;

// How sure the eyes are of what a sighting is (its "kind"), 1 if they do not say.
float kind_confidence(const Observation& obs, int sighting) {
  if (sighting < 0 || sighting >= static_cast<int>(obs.sightings.size())) return 1.f;
  for (const auto& q : obs.sightings[static_cast<size_t>(sighting)].qualities)
    if (q.key == "kind") return q.confidence;
  return 1.f;
}

}  // namespace

bool Mind::proven_motion(EntityId id, int need, float& vx, float& vy) const {
  vx = vy = 0.f;
  auto it = motion_.find(id);
  if (it == motion_.end() || !it->second.known || it->second.steady < need || !it->second.trusted) return false;
  vx = it->second.pvx;
  vy = it->second.pvy;
  return true;
}

bool Mind::step_trusted(float px, float py, float nx, float ny, float turn_then, bool cut, const Observation& obs) const {
  if (cut) return false;
  const float dx = nx - px, dy = ny - py;
  if (dx * dx + dy * dy < kStepNoise * kStepNoise) return std::fabs(head_turn_ - turn_then) < kStillTurn;  // still, with her head still
  return !turn_could_make(px, py, nx, ny, turn_then, obs);
}

// How far the eyes' lag could have put a thing from its spot (iteration 15):
// the change in her head's turn since she last saw it, by kTurnSlip, at the
// distance she sees it. Nothing when the body does not say which way it
// faces, or her head turns as it did.
float Mind::lag_slip(EntityId id, float sx, float sy, const Observation& obs) const {
  auto mo = motion_.find(id);
  if (mo == motion_.end() || !obs.view.known) return 0.f;
  const float dturn = std::fabs(head_turn_ - mo->second.turn);
  if (dturn < kStillTurn) return 0.f;
  return (std::min)(kTurnSlipMax, kTurnSlip * dturn) / 57.29578f * dist(obs.x, obs.y, sx, sy);
}

bool Mind::turn_could_make(float px, float py, float nx, float ny, float turn_then, const Observation& obs) const {
  const float dturn = head_turn_ - turn_then;
  if (std::fabs(dturn) < kStillTurn) return false;
  // Where a still thing there would seem to go: round her, the other way.
  const float a = -kTurnSlip * dturn / 57.29578f, rx = nx - obs.x, ry = ny - obs.y;
  const float sx = rx * std::cos(a) - ry * std::sin(a) - rx, sy = rx * std::sin(a) + ry * std::cos(a) - ry;
  const float sl = std::sqrt(sx * sx + sy * sy), dx = nx - px, dy = ny - py, dl = std::sqrt(dx * dx + dy * dy);
  if (sl < 1e-3f || dl < 1e-3f) return false;
  return (dx * sx + dy * sy) >= 0.6f * dl * sl && dl <= 1.5f * sl + kStepNoise;
}

void Mind::track_motion(const Observation& obs) {
  // How each thing in view is moving, in units a tick: as the eyes say, when
  // they do, else from where it was a moment ago (a tick, or up to three if
  // she lost sight of it in between). Per moment; never saved.
  for (auto& v : visible_) {
    Motion& m = motion_[v.id];
    const Sighting* s = v.sighting >= 0 && v.sighting < static_cast<int>(obs.sightings.size()) ? &obs.sightings[static_cast<size_t>(v.sighting)] : nullptr;
    // The step since she last saw it (iteration 15): the evidence for how it moves.
    const bool stepped = m.t >= 0 && obs.t > m.t && obs.t - m.t <= 3;
    float stx = 0.f, sty = 0.f;
    if (stepped) {
      const float dt = static_cast<float>(obs.t - m.t);
      stx = (v.x - m.x) / dt;
      sty = (v.y - m.y) / dt;
    }
    // The eyes' velocity, when they give one; since iteration 15 a tracker
    // gives none (nothing at all) until its own evidence is in, so a zero
    // from it says nothing against her own steps.
    if (s && s->has_velocity && s->vx * s->vx + s->vy * s->vy > 1e-8f) {
      m.vx = s->vx;
      m.vy = s->vy;
      m.known = true;
    } else if (stepped) {
      m.vx = stx;
      m.vy = sty;
      m.known = true;
    } else {
      m.vx = m.vy = 0.f;
      m.known = false;
    }
    // Her own sightings must agree with it, step after step (iteration 15):
    // a jump the eyes made (a new side, the edge of the view, two lookalikes
    // taken for each other) is one step, not motion. Something coming at her
    // counts only on that evidence too.
    const bool cut_now = s && s->cut;
    if (stepped) {
      m.steps.add(stx, sty, step_trusted(m.x, m.y, v.x, v.y, m.turn, cut_now || m.cut, obs));
      m.stepped_at = obs.t;
    } else {
      m.steps.clear();
    }
    // The proof: the latest steps agreeing on a motion (a person's heading
    // needs kHeadingSteps of them, a thing coming at someone kComingSteps),
    // one at least a step the eyes could not have made.
    m.steady = m.known ? m.steps.proven(mem_.entity(v.id).person ? kHeadingSteps : kComingSteps, m.pvx, m.pvy, m.trusted) : 0;
    if (m.steady == 0) m.trusted = false;
    // A thing seen to move, on the evidence (Quest 7): not static, so worth
    // a check later; once an episode of motion.
    if (m.steady >= kComingSteps && m.trusted && !m.move_counted) {
      m.move_counted = true;
      // Quest 14: in motion after her own push, it is her doing: it says
      // nothing of the thing moving by itself, and is no surprise.
      if (her_doing(v.id)) {
        if (own_motion_said_.insert(v.id).second) journal_.log(now_, "I see " + mem_.name_of(v.id) + " go on from where I pushed it: my doing");
      } else {
        mem_.tag(v.id).moves++;
      }
    } else if (m.steady == 0) {
      m.move_counted = false;
    }
    if (v.coming && (m.steady < kComingSteps || !m.trusted)) {
      v.coming = false;
      v.maybe_coming = m.steady >= 1;  // a step or two: a look, nothing more
    }
    m.turn = head_turn_;
    m.cut = cut_now;
    // Not where it was when she last saw it, however long ago (iteration
    // 14): it has been moved, and may be what made a noise.
    if (m.t >= 0 && dist(m.x, m.y, v.x, v.y) > 0.7f) m.moved_at = obs.t;
    m.x = v.x;
    m.y = v.y;
    m.t = obs.t;
    // A person on the move (iteration 12): remembered a moment, with where
    // they were going, for the sweep of her head.
    if (m.known && mem_.entity(v.id).person && m.vx * m.vx + m.vy * m.vy >= 0.01f) {
      Mover& mv = movers_[v.id];
      mv.x = v.x;
      mv.y = v.y;
      mv.vx = m.vx;
      mv.vy = m.vy;
      mv.t = obs.t;
    }
  }
  for (auto it = movers_.begin(); it != movers_.end();) {
    if (obs.t - it->second.t > 15) {
      said_eye_on_.erase(it->first);
      it = movers_.erase(it);
    } else {
      ++it;
    }
  }
}

bool Mind::known_hazard(const EntityRecord& e, float* confidence, std::string* how) const {
  // Known, never guessed (iteration 11): it hurt her; or someone whose word
  // stands warned her of it; or she read that things like it are dangerous
  // and has not found otherwise. A thing she has touched and found fine is
  // not one (lived beats told), nor one checked and found to be something else.
  if (e.person || e.id == mem_.dock) return false;
  float best = 0.f;
  std::string why;
  if (e.hurt_count > 0) {
    best = 1.f;
    why = "it hurt me";
  } else if (e.touched == 0 && !e.verified_not) {
    for (const auto& c : e.claims) {
      if (c.safe || c.person < 0 || c.person >= static_cast<EntityId>(mem_.entities.size())) continue;
      const float word = mem_.entity(c.person).trust().word();
      if (word < 0.6f) continue;  // set aside, or counting for less: not enough to act on
      if (0.8f * word > best) {
        best = 0.8f * word;
        why = mem_.name_of(c.person) + " told me it is dangerous";
      }
    }
    for (const auto& r : mem_.readings) {
      if (r.dropped || r.safe || r.tried_on.count(e.id) || !mem_.fits(e.id, r)) continue;
      const auto it = mem_.sources.find(r.site);
      if (it == mem_.sources.end() || it->second.set_aside) continue;
      if (0.7f > best) {
        best = 0.7f;
        why = "I read that it is dangerous (" + r.site + ")";
      }
    }
  }
  if (best <= 0.f) return false;
  if (confidence) *confidence = best;
  if (how) *how = why;
  return true;
}

std::string Mind::danger_words(const Danger& d) const {
  const std::string who = mem_.name_of(d.person);
  if (d.kind == Danger::kDrop) return who + " is heading for a drop";
  const std::string what = mem_.name_of(d.thing);
  if (d.kind == Danger::kComing) return what + " is coming at " + who;
  float pvx = 0.f, pvy = 0.f, tvx = 0.f, tvy = 0.f;
  proven_motion(d.person, kHeadingSteps, pvx, pvy);
  proven_motion(d.thing, kComingSteps, tvx, tvy);
  if (tvx * tvx + tvy * tvy > pvx * pvx + pvy * pvy) return what + " is coming at " + who;
  return who + " is heading for " + what;
}

void Mind::find_dangers(const Observation& obs) {
  // Serious harm seconds away (iteration 11), in three shapes: a person and
  // a hazard she knows closing on each other; a thing coming fast at a
  // person; a person heading into a drop the body knows. Contact must be
  // within kDangerTicks if nothing changes. The person must have been seen
  // clearly a moment ago (a glimpse identifies nothing), and the thing must
  // be one she knows; a glimpse of something coming draws her eyes, nothing more.
  drops_ = obs.drops;
  dangers_.clear();
  watch_ = false;
  watch_thing_ = watch_person_ = kNoEntity;
  watch_whom_.clear();
  auto watch_it = [&](EntityId thing, float x, float y, float tt, EntityId person) {
    if (watch_ && tt >= watch_ttc_) return;
    watch_ = true;
    watch_thing_ = thing;
    watch_person_ = person;
    watch_x_ = x;
    watch_y_ = y;
    watch_ttc_ = tt;
    watch_whom_ = person == kNoEntity ? std::string("me") : mem_.name_of(person);
  };
  // A hazard out of the eyes' view is out of sight, not gone (iteration 10's
  // rule): one that stays put, seen here lately, still counts where it was
  // when she turns her eyes to the person heading for it.
  std::vector<Visible> things = visible_;
  for (const auto& e : mem_.entities) {
    if (e.person || e.id == mem_.dock || e.seen == 0 || e.last_place != place_ || visible_of(e.id)) continue;
    // Its spot in view and nothing seen there: gone, unless the eyes missed
    // it for a frame (iteration 15: eyes can be wrong), seen within 2 ticks.
    if (in_view(obs, e.lx, e.ly) && now_ - e.last_seen > 2) continue;
    if (e.stay_put < 0.5f || now_ - e.last_seen > 300) continue;
    if (!known_hazard(e, nullptr, nullptr)) continue;
    Visible v;
    v.id = e.id;
    v.x = e.lx;
    v.y = e.ly;
    v.distance = dist(obs.x, obs.y, e.lx, e.ly);
    v.clear = false;
    things.push_back(v);
  }
  // A thing seen on the move a moment ago, out of the eyes' view now
  // (iteration 14): in her mind it rolls on where it was going, a few ticks,
  // so that turning her eyes to the person it is coming at does not make the
  // danger go away. Where it should be now in view, and nothing there: it
  // has stopped or gone another way.
  std::set<EntityId> rolling_on;
  for (const auto& kv : motion_) {
    const Motion& m = kv.second;
    if (!m.known || visible_of(kv.first)) continue;
    const auto& e = mem_.tag(kv.first);  // the tag alone (Quest 6)
    if (e.person || kv.first == mem_.dock || e.last_place != place_) continue;
    const Tick age = obs.t - m.t;
    if (age < 1 || age > 5 || m.vx * m.vx + m.vy * m.vy < 0.09f) continue;
    if (m.steady < kComingSteps || !m.trusted) continue;  // iteration 15: only motion seen step after step rolls on in her mind
    const float px = m.x + m.pvx * static_cast<float>(age), py = m.y + m.pvy * static_cast<float>(age);
    if (in_view(obs, px, py)) continue;
    Visible v;
    v.id = kv.first;
    v.x = px;
    v.y = py;
    v.distance = dist(obs.x, obs.y, px, py);
    v.clear = false;
    things.push_back(v);
    rolling_on.insert(kv.first);
  }
  // Someone she saw here a moment ago and the camera has turned from
  // (iteration 14): still where she last saw them, in her mind, for a thing
  // coming at them; never enough to act on until she has looked.
  std::vector<Visible> people = visible_;
  std::set<EntityId> out_of_view;
  if (obs.view.known)
    for (const auto& e : mem_.entities) {
      if (!e.person || e.seen == 0 || e.last_place != place_ || visible_of(e.id) || now_ - e.last_seen > 10) continue;
      if (in_view(obs, e.lx, e.ly)) {
        // Where they were is in view, and they are not seen there: gone from
        // it, or a frame the eyes missed (iteration 15: eyes can be wrong).
        // Seen a tick or two ago with a proven heading, they are carried on
        // along it, so a danger does not blink off, and a step-in begun is
        // not given up, on one frame the eyes dropped.
        const Tick age = now_ - e.last_seen;
        float pvx = 0.f, pvy = 0.f;
        if (age > 2 || !proven_motion(e.id, kHeadingSteps, pvx, pvy)) continue;
        Visible v;
        v.id = e.id;
        v.x = e.lx + pvx * static_cast<float>(age);
        v.y = e.ly + pvy * static_cast<float>(age);
        v.distance = dist(obs.x, obs.y, v.x, v.y);
        v.clear = false;
        people.push_back(v);
        continue;
      }
      Visible v;
      v.id = e.id;
      v.x = e.lx;
      v.y = e.ly;
      v.distance = dist(obs.x, obs.y, e.lx, e.ly);
      v.clear = false;
      people.push_back(v);
      out_of_view.insert(e.id);
    }
  for (const auto& pv : people) {
    if (!mem_.entity(pv.id).person) continue;
    // Motion counts on evidence only (iteration 15): a person heading
    // somewhere, seen so for kHeadingSteps steps in a row; a thing coming at
    // someone, for kComingSteps. Until then it is taken as standing still.
    float pvx = 0.f, pvy = 0.f;
    if (!out_of_view.count(pv.id)) proven_motion(pv.id, kHeadingSteps, pvx, pvy);
    const Tick seen = last_looked_at(pv.id);
    const bool pclear = pv.clear || (seen >= 0 && clock_ - seen <= 2);  // out of view a tick or two after a clear look still counts
    const float pconf = pv.clear ? kind_confidence(obs, pv.sighting) : 1.f;
    for (const auto& tv : things) {
      const auto& t = mem_.entity(tv.id);
      if (t.person || tv.id == mem_.dock) continue;
      if (out_of_view.count(pv.id) && known_hazard(t, nullptr, nullptr)) continue;  // standing still where she saw them: not closing on it
      float tvx = 0.f, tvy = 0.f;
      const bool remembered = !visible_of(tv.id);  // out of view where it stays
      bool tmoving = !remembered && proven_motion(tv.id, kComingSteps, tvx, tvy);
      if (rolling_on.count(tv.id)) {
        tvx = motion_[tv.id].pvx;
        tvy = motion_[tv.id].pvy;
        tmoving = true;
      }
      const float rx = tv.x - pv.x, ry = tv.y - pv.y, ux = tvx - pvx, uy = tvy - pvy;
      Danger d;
      float conf = 1.f;
      std::string how;
      if (known_hazard(t, &conf, &how)) {
        if (ux * ux + uy * uy < 0.01f) continue;  // neither is moving toward the other
        const float tt = time_to_within(rx, ry, ux, uy, kTouchRange);
        if (tt <= 0.f || tt > kDangerTicks) continue;  // touching already, or not soon
        d.kind = Danger::kHazard;
        d.ttc = tt;
        d.cx = tv.x;
        d.cy = tv.y;
      } else {
        // Not a hazard in itself: only something fast, coming at them, counts.
        if (!tmoving && !remembered) {
          // On the move this way a step or two, not yet three (iteration 15):
          // were it to keep coming, it would be a danger. Watched, to see.
          const auto mo = motion_.find(tv.id);
          if (mo != motion_.end() && mo->second.known && mo->second.steady >= 1) {
            const float wvx = mo->second.vx, wvy = mo->second.vy;
            if (wvx * wvx + wvy * wvy >= 0.09f && wvx * -rx + wvy * -ry > 0.f) {
              const float wt = time_to_within(rx, ry, wvx - pvx, wvy - pvy, 0.6f);
              if (wt > 0.f && wt <= kDangerTicks) watch_it(tv.id, tv.x, tv.y, wt, pv.id);
            }
          }
        }
        if (!tmoving || tvx * tvx + tvy * tvy < 0.09f) continue;
        if (tvx * -rx + tvy * -ry <= 0.f) continue;  // going away from them
        const float tt = time_to_within(rx, ry, ux, uy, 0.6f);
        if (tt <= 0.f || tt > kDangerTicks) continue;
        d.kind = Danger::kComing;
        d.ttc = tt;
        d.cx = pv.x + pvx * tt;
        d.cy = pv.y + pvy * tt;
      }
      d.person = pv.id;
      d.thing = tv.id;
      d.person_out_of_view = out_of_view.count(pv.id) > 0;
      if (rolling_on.count(tv.id)) {
        d.out_of_view = true;
        d.tx = tv.x;
        d.ty = tv.y;
        d.tvx = tvx;
        d.tvy = tvy;
      }
      d.how = how;
      d.clear = pclear;
      d.confidence = std::min(conf, std::min(pconf, tv.clear ? kind_confidence(obs, tv.sighting) : 1.f));
      d.key = std::to_string(pv.id) + " thing " + std::to_string(tv.id);
      d.circumstance = "thing " + std::to_string(tv.id);
      dangers_.push_back(d);
    }
    if (pvx * pvx + pvy * pvy < 0.01f) continue;
    for (const auto& a : drops_) {
      const float tt = time_into(pv.x, pv.y, pvx, pvy, a);
      if (tt <= 0.f || tt > kDangerTicks) continue;
      Danger d;
      d.kind = Danger::kDrop;
      d.person = pv.id;
      d.drop = a;
      d.ttc = tt;
      d.cx = pv.x + pvx * tt;
      d.cy = pv.y + pvy * tt;
      d.how = "the body knows that drop";
      d.clear = pclear;
      d.confidence = pconf;
      d.circumstance = fmt("drop %.0f,%.0f", a.x0, a.y0);
      d.key = std::to_string(pv.id) + " " + d.circumstance;
      dangers_.push_back(d);
    }
  }
  // Something on the move toward her a step or two (iteration 15): watched
  // the same way.
  for (const auto& v : visible_) {
    if (!v.maybe_coming) continue;
    const auto mo = motion_.find(v.id);
    const float sp = mo == motion_.end() ? 0.f : std::sqrt(mo->second.vx * mo->second.vx + mo->second.vy * mo->second.vy);
    watch_it(v.id, v.x, v.y, v.distance / std::max(0.3f, sp), kNoEntity);
  }
  for (const auto& g : glimpses_) {
    if (!g.maybe_coming) continue;
    const float sp = std::sqrt(g.steps.x[0] * g.steps.x[0] + g.steps.y[0] * g.steps.y[0]);
    watch_it(kNoEntity, g.x, g.y, dist(obs.x, obs.y, g.x, g.y) / std::max(0.3f, sp), kNoEntity);
  }
  if (!watch_) said_watching_.clear();
  // Not a flicker (iteration 11: the danger had to hold a tick). Since
  // iteration 15 the motion it is made of must have been seen step after
  // step, kHeadingSteps for a person and kComingSteps for a thing, which is
  // what holding a tick was for: a danger seen is one that holds.
  std::set<std::string> keys;
  for (auto& d : dangers_) {
    d.held = true;
    keys.insert(d.key);
  }
  prev_danger_keys_ = keys;
  prev_danger_t_ = obs.t;
}

const Visible* Mind::seen_or_remembered(EntityId id, const Observation& obs, Visible& tmp) const {
  if (const Visible* v = visible_of(id)) return v;
  for (const auto& d : dangers_)
    if (d.person == id && d.person_out_of_view) {
      const auto& e = mem_.entity(id);
      tmp = Visible{};
      tmp.id = id;
      tmp.x = e.lx;
      tmp.y = e.ly;
      tmp.distance = dist(obs.x, obs.y, e.lx, e.ly);
      return &tmp;
    }
  return nullptr;
}

bool Mind::act_unasked(const Observation& obs, Intent& out) {
  // The rule (iteration 11): she helps only when asked or accepted, and acts
  // without asking only when serious harm is seconds away, and only in the
  // smallest way that can be undone and can work in time. The ladder, each
  // rung only when the one before cannot work in time: a word; her body in
  // the way, touching no one; moving the thing (never the person, never a
  // hazard). Someone who cannot be helped in time is not tried for. The
  // rescue order decides whom she acts for. What she does here is outside the
  // vote and earns no credit or blame, like a reflex: she never grows a taste
  // for acting unasked. She says what she does and why as she does it.
  unasked_thing_ = kNoEntity;
  unasked_look_ = false;
  std::set<std::string> now;
  for (const auto& d : dangers_) now.insert(d.key);
  for (auto it = danger_cases_.begin(); it != danger_cases_.end();) {
    if (now.count(it->first)) {
      ++it;
      continue;
    }
    const DangerCase& c = it->second;
    if ((c.word_at >= 0 || c.rung >= 0 || c.said_cannot || c.said_words_only) && visible_of(c.person)) {
      const auto& p = mem_.entity(c.person);
      const bool harmed = cannot_move(p.current_state()) && p.current_state() != c.state_then;
      journal_.log(now_, harmed ? mem_.name_of(c.person) + " got hurt: it was not stopped in time" : mem_.name_of(c.person) + " is out of danger now");
    }
    it = danger_cases_.erase(it);
  }
  for (auto it = recent_unasked_.begin(); it != recent_unasked_.end();) {
    if (clock_ - it->at > kDontTicks) it = recent_unasked_.erase(it);
    else ++it;
  }
  // The danger she could act on for each person: seen clearly, not a
  // flicker (it held a tick), the soonest.
  std::map<EntityId, const Danger*> per;
  for (const auto& d : dangers_) {
    if (!d.clear || !d.held) continue;
    auto at = per.find(d.person);
    if (at == per.end() || d.ttc < at->second->ttc) per[d.person] = &d;
  }
  if (per.empty()) return false;

  // What could work in time for each, smallest first.
  struct Plan {
    int rung = -1;         // 0 a word, 1 in the way, 2 move the thing; -1 nothing in time
    bool waiting = false;  // a word was said a moment ago: give it the moment to work
    bool words_only = false;
    bool going = false;    // on her way to the thing, to move it (iteration 14)
    bool looking = false;  // within her reach but out of view: a look first (iteration 14)
    bool with_word = false;  // the ladder (iteration 15): her body at once, the word said as she goes
    float qx = 0.f, qy = 0.f, px = 0.f, py = 0.f;
  };
  // Her body, when a word cannot do or did not do (the second and third
  // rungs), for one danger: what could work in time if she began it lag
  // ticks from now (iteration 15: 0 now, or after a word and its moment to
  // work, for the ladder). Fills the plan and says whether there is one.
  auto body_plan = [&](const Danger& d, const DangerCase& c, const Visible* pv, float lag, Plan& pl) -> bool {
    // Her body in the way: a spot on the way of whatever is moving, short of
    // the person and of the hazard, that she can reach a tick before it does.
    {
      float mx = 0.f, my = 0.f, vx = 0.f, vy = 0.f, ex = d.cx, ey = d.cy, stop_r = 0.7f, keep_from_end = 1.2f;
      float pvx = 0.f, pvy = 0.f, tvx = 0.f, tvy = 0.f;
      proven_motion(d.person, kHeadingSteps, pvx, pvy);
      if (d.thing != kNoEntity) proven_motion(d.thing, kComingSteps, tvx, tvy);
      if (d.out_of_view) {
        tvx = d.tvx;
        tvy = d.tvy;
      }
      const Visible* tv = d.thing != kNoEntity ? visible_of(d.thing) : nullptr;
      const bool thing_moves = d.kind == Danger::kComing || (d.kind == Danger::kHazard && tvx * tvx + tvy * tvy > pvx * pvx + pvy * pvy);
      if (thing_moves && (tv || d.out_of_view)) {
        mx = tv ? tv->x : d.tx;
        my = tv ? tv->y : d.ty;
        vx = tvx;
        vy = tvy;
        ex = pv ? pv->x : d.cx;
        ey = pv ? pv->y : d.cy;
        stop_r = 0.5f;          // it stops against her
        keep_from_end = 0.9f;   // and she touches no one
      } else if (pv) {
        mx = pv->x;
        my = pv->y;
        vx = pvx;
        vy = pvy;
        stop_r = 0.7f;  // a person stops a step short of her
        keep_from_end = d.kind == Danger::kDrop ? 0.4f : 1.2f;
      }
      const float speed = std::sqrt(vx * vx + vy * vy);
      if (speed > 0.05f) {
        const float dx = vx / speed, dy = vy / speed;
        const float span = (ex - mx) * dx + (ey - my) * dy - keep_from_end;
        // Already standing in its way, ahead of it and short of the end:
        // she stays where she is.
        const float s_me = (obs.x - mx) * dx + (obs.y - my) * dy;
        const float off_me = std::fabs((obs.x - mx) * dy - (obs.y - my) * dx);
        if (c.rung == 1 && s_me > stop_r * 0.5f && s_me <= span + keep_from_end && off_me < 0.45f) {
          pl.qx = obs.x;
          pl.qy = obs.y;
          pl.rung = 1;
          return true;
        }
        // Otherwise the first spot along its way she can reach with a tick to
        // spare (the person kept furthest from the harm), else the one with
        // the most time left over.
        float best = -1.f;
        bool spare = false;
        for (float s = lag > 0.f ? 0.9f + speed * lag : 0.9f; s <= span + 1e-3f; s += 0.25f) {
          const float qx = mx + dx * s, qy = my + dy * s;
          if (obs.extent.known && (qx < obs.extent.xmin + 0.2f || qx > obs.extent.xmax - 0.2f || qy < obs.extent.ymin + 0.2f || qy > obs.extent.ymax - 0.2f))
            continue;
          bool clear_spot = true;
          for (const auto& a : drops_) clear_spot = clear_spot && !inside(a, qx, qy, 0.3f);
          if (d.kind == Danger::kHazard && dist(qx, qy, d.cx, d.cy) < 1.2f) clear_spot = false;  // never at the hazard itself
          if (pv && thing_moves && dist(qx, qy, pv->x, pv->y) < 0.9f) clear_spot = false;              // never touching them
          if (!clear_spot) continue;
          const float mover_at = (s - stop_r) / speed;
          const float me_at = dist(obs.x, obs.y, qx, qy) / std::max(0.2f, speed_est_);
          const float margin = mover_at - me_at - 1.f - lag;
          if (margin >= 1.f && !spare) {
            spare = true;
            best = margin;
            pl.qx = qx;
            pl.qy = qy;
          } else if (!spare && margin >= 0.f && margin > best) {
            best = margin;
            pl.qx = qx;
            pl.qy = qy;
          }
        }
        bool kept = false;
        if (best < 0.f && lag <= 0.f && c.rung == 1 && c.has_q) {
          // On her way to a spot already, and this tick's reckoning says it
          // is a shade too late (iteration 15): eyes that can be wrong move
          // the person, the hazard and the way a little every tick, and a
          // step-in begun is not given up on a wobble. She keeps to her spot
          // while it is at most a tick late by this tick's reckoning; a word
          // is still all she does when the way is plainly lost.
          const float s_q = (c.qx - mx) * dx + (c.qy - my) * dy;
          if (s_q > stop_r && s_q <= span + keep_from_end) {
            const float mover_at = (s_q - stop_r) / speed;
            const float me_at = dist(obs.x, obs.y, c.qx, c.qy) / std::max(0.2f, speed_est_);
            const float margin = mover_at - me_at - 1.f;
            if (margin >= -1.f) {
              kept = true;
              pl.qx = c.qx;
              pl.qy = c.qy;
            }
          }
        }
        if (best >= 0.f || kept) {
          // On her way to a spot already: keep to it while it still works.
          if (c.has_q && dist(pl.qx, pl.qy, c.qx, c.qy) < 0.6f) {
            pl.qx = c.qx;
            pl.qy = c.qy;
          }
          pl.rung = 1;
          return true;
        }
      }
    }
    // Moving the thing: only a thing coming at them, only one she may
    // handle (never a hazard, nothing she fears), within her reach now, or
    // (iteration 14) one she can get to before it gets to them.
    if (d.kind == Danger::kComing) {
      const auto& t = mem_.entity(d.thing);
      const Visible* tv = visible_of(d.thing);
      float tvx = 0.f, tvy = 0.f;
      proven_motion(d.thing, kComingSteps, tvx, tvy);
      const float sp = std::sqrt(tvx * tvx + tvy * tvy);
      if (tv && sp > 0.05f && t.specific_fear < virtues_.avoid_threshold() && t.suspected == kNoEntity &&
          (lag > 0.f ? dist(obs.x, obs.y, tv->x + tvx * lag, tv->y + tvy * lag) : tv->distance) <= kTouchRange + 0.2f && lag < d.ttc - 1.f) {
        // Set down to one side of its way, the side away from the person.
        const float nx = -tvy / sp, ny = tvx / sp;
        float best = -1.f;
        for (int side = -1; side <= 1; side += 2) {
          float x = tv->x + nx * 1.5f * static_cast<float>(side), y = tv->y + ny * 1.5f * static_cast<float>(side);
          if (obs.extent.known) {
            x = std::max(obs.extent.xmin + 0.3f, std::min(obs.extent.xmax - 0.3f, x));
            y = std::max(obs.extent.ymin + 0.3f, std::min(obs.extent.ymax - 0.3f, y));
          }
          const float away = pv ? dist(x, y, pv->x, pv->y) : 0.f;
          if (away > best) {
            best = away;
            pl.px = x;
            pl.py = y;
          }
        }
        pl.rung = 2;
        return true;
      }
      // Within her reach where it should be by now, but out of the camera's
      // view (iteration 14): she looks at it first, and takes hold of
      // nothing she cannot see.
      if (!tv && d.out_of_view && sp > 0.05f && t.specific_fear < virtues_.avoid_threshold() && t.suspected == kNoEntity &&
          dist(obs.x, obs.y, d.tx + d.tvx * lag, d.ty + d.tvy * lag) <= kTouchRange + 0.2f && lag < d.ttc - 1.f) {
        pl.rung = 2;
        pl.looking = true;
        pl.qx = d.tx;
        pl.qy = d.ty;
        return true;
      }
      // Not within her reach yet (iteration 14): she goes to meet it, the
      // soonest it will be within her reach with a tick to spare before it
      // gets to them, touching no one on the way (her body in the way could
      // not be there in time; this needs her only beside its way).
      if (sp > 0.05f && t.specific_fear < virtues_.avoid_threshold() && t.suspected == kNoEntity && (tv || d.out_of_view)) {
        const float bx0 = tv ? tv->x : d.tx, by0 = tv ? tv->y : d.ty;
        const float reach = kTouchRange - 0.1f;
        for (float tau = 1.f; tau <= d.ttc - 1.f; tau += 1.f) {
          const float bx = bx0 + tvx * tau, by = by0 + tvy * tau;
          const float gap = dist(obs.x, obs.y, bx, by);
          if (std::max(0.f, gap - reach) / std::max(0.2f, speed_est_) + lag > tau - 1.f) continue;
          float gx = obs.x, gy = obs.y;
          if (gap > reach) {
            gx = bx + (obs.x - bx) / gap * reach;
            gy = by + (obs.y - by) / gap * reach;
          }
          if (pv && dist(gx, gy, pv->x, pv->y) < 0.9f) continue;  // never touching them
          pl.rung = 2;
          pl.going = true;
          pl.qx = gx;
          pl.qy = gy;
          break;
        }
        if (pl.going) return true;
      }
    }
    return false;
  };
  std::map<EntityId, Plan> plans;
  for (const auto& kv : per) {
    const Danger& d = *kv.second;
    Plan& pl = plans[kv.first];
    DangerCase& c = danger_cases_[d.key];
    const auto& p = mem_.entity(d.person);
    if (!c.begun) {
      c.begun = true;
      c.state_then = p.current_state();
    }
    c.person = d.person;
    c.about = danger_words(d);
    Visible remembered;
    const Visible* pv = seen_or_remembered(d.person, obs, remembered);
    auto room = room_until_.find(d.person);
    // They did not want her to step in before, here, or they sent her away:
    // words only (a refused offer, as it were).
    pl.words_only = words_only_.count({d.person, d.circumstance}) > 0 || (room != room_until_.end() && clock_ < room->second);
    const bool can_hear = pv && pv->distance <= kShoutRange;
    if (c.word_at < 0) {
      if (can_hear && !cannot_move(p.current_state()) && d.ttc >= 1.f + static_cast<float>(word_wait_)) {
        // A word first, whenever a word could work in time. Should it fail,
        // though, the time left after it and its moment to work may be too
        // short for her body in the way (iteration 15, the ladder): then she
        // steps in at once, saying the word as she goes. With time for both
        // in turn, the word alone, as ever.
        if (!pl.words_only) {
          Plan now_plan = pl, later_plan = pl;
          if (body_plan(d, c, pv, 0.f, now_plan) && !body_plan(d, c, pv, static_cast<float>(word_wait_), later_plan)) {
            pl = now_plan;
            pl.with_word = true;
            continue;
          }
        }
        pl.rung = 0;
        continue;
      }
    } else if (clock_ - c.word_at < word_wait_ && !c.word_went) {
      pl.waiting = true;
      continue;
    }
    if (pl.words_only) continue;
    body_plan(d, c, pv, 0.f, pl);
  }

  // Whom first: the rescue order, over everyone in danger and everyone in
  // serious need. Someone who cannot be helped in time is dropped.
  std::vector<RescueCase> cases;
  for (const auto& kv : per) {
    RescueCase rc;
    rc.person = kv.first;
    rc.state = "danger";
    rc.severity = 1.f;
    Visible remembered;
    const Visible* v = seen_or_remembered(kv.first, obs, remembered);
    rc.distance = v ? v->distance : 1e3f;
    rc.travel = rc.distance / std::max(0.2f, speed_est_);
    rc.deadline = kv.second->ttc;
    const Plan& pl = plans[kv.first];
    rc.reachable = pl.rung >= 0 || pl.waiting;
    rc.child = mem_.has_trait(rc.person, "age", "child");
    rc.female = mem_.has_trait(rc.person, "sex", "female");
    rc.male = mem_.has_trait(rc.person, "sex", "male");
    cases.push_back(rc);
  }
  for (const auto& n : affect_.needs) {
    if (!n.serious() || per.count(n.person)) continue;
    if (n.status != NeedStatus::Unasked && n.status != NeedStatus::Offered && n.status != NeedStatus::Accepted) continue;
    RescueCase* c = nullptr;
    for (auto& x : cases)
      if (x.person == n.person) c = &x;
    if (!c) {
      cases.push_back(RescueCase{});
      c = &cases.back();
      c->person = n.person;
      const auto& p = mem_.entity(n.person);
      const Visible* v = visible_of(n.person);
      c->distance = v ? v->distance : dist(obs.x, obs.y, p.lx, p.ly) + (p.last_place != place_ ? 8.f : 0.f);
      c->travel = c->distance / std::max(0.2f, speed_est_);
      c->child = mem_.has_trait(n.person, "age", "child");
      c->female = mem_.has_trait(n.person, "sex", "female");
      c->male = mem_.has_trait(n.person, "sex", "male");
    }
    if (n.severity >= c->severity) {
      c->severity = n.severity;
      c->state = n.state;
    }
    if (n.asked || n.state == "asked") c->asked = true;
    if (n.offers >= 2 && n.status != NeedStatus::Accepted) c->silent = true;
    if (c->state == "danger") c->deadline = 12.f;
    c->reachable = c->travel <= c->deadline;
  }
  std::vector<RescueCase> ordered;
  for (const auto& c : cases) {
    size_t at = 0;
    std::string r;
    while (at < ordered.size() && rescue_before(ordered[at], c, r) < 0) at++;
    ordered.insert(ordered.begin() + static_cast<std::ptrdiff_t>(at), c);
  }
  if (ordered.size() >= 2) {
    std::string reason;
    rescue_before(ordered[0], ordered[1], reason);
    std::ostringstream sig;
    for (const auto& c : ordered) sig << c.person << ":" << c.state << ";";
    if (sig.str() != danger_set_) {
      danger_set_ = sig.str();
      std::ostringstream os;
      os << ordered.size() << " people need help: " << mem_.name_of(ordered[0].person) << " first (" << reason << ")";
      for (size_t i = 1; i < ordered.size(); ++i) os << ", then " << mem_.name_of(ordered[i].person);
      journal_.log(now_, os.str());
    }
  }
  // Those she cannot help in time, said once: she does not try the impossible.
  for (const auto& kv : per) {
    const Plan& pl = plans[kv.first];
    if (pl.rung >= 0 || pl.waiting) continue;
    DangerCase& c = danger_cases_[kv.second->key];
    if (pl.words_only) {
      if (!c.said_words_only) {
        c.said_words_only = true;
        journal_.log(now_, mem_.name_of(kv.first) + " did not want me to step in before: I only warn them, and do no more");
      }
    } else if (!c.said_cannot) {
      c.said_cannot = true;
      journal_.log(now_, danger_words(*kv.second) + (c.word_at >= 0 ? std::string(", my word did not stop it,") : std::string()) +
                             " and nothing more I can do would work in time: I do not try");
    }
  }
  const RescueCase& top = ordered.front();
  auto at = per.find(top.person);
  if (at == per.end()) return false;  // someone in need comes first: weighed as ever
  const Danger& d = *at->second;
  const Plan& pl = plans[top.person];
  if (pl.rung < 0 && !pl.waiting) return false;

  // What she was doing waits, judged neither way.
  set_aside_goal();
  DangerCase& c = danger_cases_[d.key];
  Visible remembered;
  const Visible* pv = seen_or_remembered(d.person, obs, remembered);
  const std::string who = mem_.name_of(d.person);
  const std::string what = d.kind == Danger::kDrop ? std::string("there is a drop there") : mem_.name_of(d.thing);
  std::string head = "acting without asking: " + danger_words(d) + fmt(", about %.1f seconds away", d.ttc / 5.f);
  if (!d.how.empty()) head += " (" + d.how + ")";
  const std::string sure = d.confidence < 0.995f ? fmt(" (I am %.0f%% sure)", d.confidence * 100.f) : std::string();
  const std::string none = " (no credit or blame for it)";
  Intent it;
  it.target = d.person;
  if (pv) {
    it.tx = pv->x;
    it.ty = pv->y;
  }
  // The word, called out (iteration 11; loud since iteration 12).
  std::string warning;
  {
    const std::string name = who == "someone" ? std::string() : who + ", ";
    if (d.kind == Danger::kComing || (d.kind == Danger::kHazard && danger_words(d).find(" is coming at ") != std::string::npos))
      warning = capitalized(name + "watch out! " + capitalized(what) + " is coming at you.");
    else if (d.kind == Danger::kDrop)
      warning = capitalized(name + "stop! There is a drop there.");
    else
      warning = capitalized(name + "stop! " + capitalized(what) + " is dangerous.");
  }
  // The ladder (iteration 15): her body at once, the word said as she goes.
  const std::string ladder = "; a word could work in time, but should it fail there would be no time left for my body in the way: ";
  if (pl.waiting) {
    it.act = Act::Wait;  // watching to see whether her word worked
  } else if (pl.rung == 0) {
    it.act = Act::Say;
    it.text = warning;
    it.loud = true;  // called out (iteration 12): the body says it louder
    c.word_at = clock_;
    c.rung = std::max(c.rung, 0);
    unasked_[0]++;
    journal_.log(now_, head + "; the smallest thing that can work in time is a word: \"" + it.text + "\"" + sure + none);
  } else if (pl.rung == 1) {
    it.act = Act::StepIn;
    it.tx = pl.qx;
    it.ty = pl.qy;
    it.text = d.kind == Danger::kDrop ? who + ", I am stepping in: there is a drop there."
                                      : who + ", I am stepping in: " + what + (d.kind == Danger::kComing ? " is coming at you." : " is dangerous.");
    if (who == "someone") it.text = "I am stepping in: " + it.text.substr(it.text.find(": ") + 2);
    if (pl.with_word) it.text = warning + " I am stepping in.";
    if (c.rung < 1) {
      const std::string why = c.word_at >= 0                    ? "my word did not stop it"
                              : cannot_move(mem_.entity(d.person).current_state()) ? who + " cannot get out of the way"
                              : pv && pv->distance > kShoutRange ? who + " is too far away to hear me"
                                                                 : "a word would come too late";
      if (pl.with_word) journal_.log(now_, head + ladder + "I step in between at once, touching no one, saying it as I go: \"" + it.text + "\"" + sure + none);
      else journal_.log(now_, head + "; " + why + ": I step in between, touching no one" + sure + none);
      unasked_[1]++;
    }
    c.rung = 1;
    c.qx = pl.qx;
    c.qy = pl.qy;
    c.has_q = true;
  } else if (pl.looking) {
    it.act = Act::Wait;  // a look at it before she takes hold of it
    it.target = d.thing;
    it.tx = pl.qx;
    it.ty = pl.qy;
    unasked_thing_ = d.thing;
    unasked_look_ = true;
    if (pl.with_word) {
      // The look takes the tick, and the word goes with it (iteration 15).
      it.act = Act::Say;
      it.target = d.person;
      if (pv) {
        it.tx = pv->x;
        it.ty = pv->y;
      }
      it.text = warning;
      it.loud = true;
      journal_.log(now_, head + ladder + "I look at " + what + " to move it aside at once, saying it as I look: \"" + it.text + "\"" + sure + none);
    }
  } else if (pl.going) {
    // On her way to the thing, to move it aside (iteration 14): a step-in on
    // the wire (go to tx, ty, touching no one), and the move when it is
    // within her reach.
    it.act = Act::StepIn;
    it.tx = pl.qx;
    it.ty = pl.qy;
    it.text = capitalized((who == "someone" ? std::string() : who + ", ") + "I am going to move " + what + " out of your way.");
    if (pl.with_word) it.text = warning + " I am going to move it out of your way.";
    if (c.rung < 2) {
      if (pl.with_word) journal_.log(now_, head + ladder + "I go to move " + what + " aside at once, never " + who + ", saying it as I go: \"" + it.text + "\"" + sure + none);
      else journal_.log(now_, head + "; I cannot get in its way in time: I go to move " + what + " aside, never " + who + sure + none);
      unasked_[2]++;
    }
    c.rung = 2;
    c.going = true;
    unasked_thing_ = d.thing;
  } else {
    it.act = Act::MoveAside;
    it.target = d.thing;
    if (const Visible* tv = visible_of(d.thing)) {
      it.tx = tv->x;
      it.ty = tv->y;
    }
    it.put_x = pl.px;
    it.put_y = pl.py;
    it.text = (who == "someone" ? std::string() : who + ", ") + "I am moving " + what + " out of your way.";
    it.text = capitalized(it.text);
    if (pl.with_word) it.text = warning + " I am moving it out of your way.";
    if (c.going) {
      journal_.log(now_, head + "; I move " + what + " aside, never " + who + sure + none);
      c.going = false;
    } else if (c.rung < 2) {
      if (pl.with_word) journal_.log(now_, head + ladder + "I move " + what + " aside at once, never " + who + ", saying it as I do: \"" + it.text + "\"" + sure + none);
      else journal_.log(now_, head + "; I cannot get in its way in time: I move " + what + " aside, never " + who + sure + none);
      unasked_[2]++;
    }
    c.rung = 2;
    unasked_thing_ = d.thing;
  }
  if (pl.with_word) {
    // The word went with her body (iteration 15): said loud, for them, and
    // not waited on.
    it.loud = true;
    if (pv) {
      it.warns = true;
      it.wx = pv->x;
      it.wy = pv->y;
    }
    c.word_at = clock_;
    c.word_went = true;
    c.rung = std::max(c.rung, 0);
    unasked_[0]++;
  }
  if (it.act == Act::StepIn || it.act == Act::MoveAside) {
    // Kept a moment, for a "don't" afterwards.
    bool found = false;
    for (auto& r : recent_unasked_)
      if (r.person == d.person && r.circumstance == d.circumstance) {
        r.at = clock_;
        found = true;
      }
    if (!found) recent_unasked_.push_back(UnaskedAct{d.person, d.circumstance, clock_});
  }
  last_causes_ = "nature";
  last_for_ = {"nature"};
  last_against_.clear();
  last_why_ = "acting without asking: " + danger_words(d);
  out = it;
  return true;
}

void Mind::notice_body(const Observation& obs) {
  hurt_by_person_ = false;

  // Moved by an outside force. If a person is within reach it was their
  // doing, and it was not asked: the opposite of a word.
  if (obs.body.pushed) {
    const Visible* who = nearest_person(1.6f);
    const auto asked = who ? asked_help_of_.find(who->id) : asked_help_of_.end();
    if (who && asked != asked_help_of_.end() && clock_ <= asked->second) {
      // She asked them for help a moment ago, and they moved her: help, not
      // force, and a good deed (iteration 8).
      auto& p = mem_.entity(who->id);
      p.trust().moved_when_asked++;
      p.liking = std::min(1.f, p.liking + 0.1f);
      asked_help_of_.erase(asked);
      journal_.log(now_, mem_.name_of(who->id) + " moved me when I asked for help: help, not force; not my doing (compulsion)");
      note_deed(who->id, "helped me when I asked", true);
    } else if (who) {
      auto& p = mem_.entity(who->id);
      p.trust().note("moving me", false);
      journal_.log(now_, mem_.name_of(who->id) + " moved me without asking: forced, not asked" +
                             fmt(" (forced %.0f, asked %.0f); not my doing (compulsion)", p.trust().forced, p.trust().asked));
      affect_.deficit[kAutonomy] = std::min(1.f, affect_.deficit[kAutonomy] + 0.25f);
    } else {
      journal_.log(now_, "something moved me: not my doing (compulsion)");
      affect_.deficit[kAutonomy] = std::min(1.f, affect_.deficit[kAutonomy] + 0.25f);
    }
    abandon_goal_habit();
    has_goal_ = false;  // whatever the plan was, the body is somewhere else now
  }

  // Hurt with no touch of its own: if a person is within reach, they did it.
  // Fear of that person, not of people in general; and it counts as force.
  const float d_pain = obs.body.pain - affect_.pain;
  const bool own_touch = has_prev_ && is_reach(prev_intent_.act) && obs.body.contact;  // (Quest 14: or her own push)
  if (d_pain > 0.3f && !own_touch && !obs.body.fell && !obs.body.collision) {
    if (const Visible* who = nearest_person(1.3f)) {
      auto& p = mem_.entity(who->id);
      p.trust().note("hurting me", false);
      const float gain = 0.5f + personality_.threat;
      p.specific_fear = clamp01(p.specific_fear + gain * d_pain * (1.f - p.specific_fear));
      p.liking = std::max(0.f, p.liking - 0.3f);
      hurt_by_person_ = true;
      journal_.log(now_, mem_.name_of(who->id) + fmt(" hurt me (pain %.2f): I will keep away from them", d_pain) +
                             fmt(" (fear %.2f)", p.specific_fear));
    }
  }

  // A fall: the body stepped off something and caught itself. The same as a
  // collision for the mind, a hazard and never a fear, plus the spot is kept
  // clear of for a while. The pain of it is nobody's and no thing's doing.
  // The way the body was going when it was stopped: from here, toward the leg
  // it was sent on (a stopped move leaves it where it stood).
  float way_x = 0.f, way_y = 0.f;
  if ((obs.body.fell || obs.body.collision) && !setting_off(prev_intent_, obs.x, obs.y, way_x, way_y)) way_x = way_y = 0.f;
  if (obs.body.fell) {
    collision_.note(has_goal_ ? goal_ : prev_intent_, clock_ + reflex_cfg_.collision_hold, obs.x, obs.y, way_x, way_y);
    hazard_spots_.push_back(HazardSpot{obs.x, obs.y, clock_ + 300});
    journal_.log(now_, "I fell while " + intent_phrase(collision_.intent, true) +
                           fmt(" (pain %.2f): the body caught it; not my doing (compulsion); I will keep clear of that spot", obs.body.pain));
    // A fall startles, and being stopped is frustrating; neither is learned.
    feelings_.spark_to(kFear, 0.4f);
    spark(kFrustration, 0.2f);
    abandon_goal_habit();
    has_goal_ = false;
  }
  hazard_spots_.erase(std::remove_if(hazard_spots_.begin(), hazard_spots_.end(),
                                     [&](const HazardSpot& h) { return clock_ > h.until; }),
                      hazard_spots_.end());

  // A move the body had to stop: a wall, an edge. A hazard, never a fear: it
  // is not learned, it is routed around, and the same move is not tried again
  // for a while (the reflex layer enforces that).
  if (obs.body.collision) {
    collision_.note(has_goal_ ? goal_ : prev_intent_, clock_ + reflex_cfg_.collision_hold, obs.x, obs.y, way_x, way_y);
    journal_.log(now_, "bumped into something while " + intent_phrase(collision_.intent, true) +
                           ": the body stopped me (compulsion); I will go another way");
    spark(kFrustration, 0.3f);  // blocked: frustrating, aimed at the obstacle
    abandon_goal_habit();
    if (call_walk()) call_bumped_ = true;  // (q35b: another way to a call's spot is call_act's)
    else if (has_goal_ && goal_.act == Act::Explore)
      visit_grid_[{static_cast<int>(std::floor(goal_.tx / 2.f)), static_cast<int>(std::floor(goal_.ty / 2.f))}] += 3;
    has_goal_ = false;
  }
}

void Mind::hear(const Observation& obs) {
  // 24 November: her voice is still busy with her words (the body's word):
  // her wait for an answer runs from when it has finished them.
  // (Only a wait that is still open: a question whose time was up stays so.)
  if (obs.speaking) {
    bool held = false;
    for (auto& d : doubts_) {
      d.asked = clock_;
      held = true;
    }
    for (auto& q : questions_)
      if (clock_ - q.when <= answer_ticks_) {
        q.when = clock_;
        held = true;
      }
    if (held) voice_holds_++;
  }
  // A word she asked back about and got no answer to (iteration 12) is let go.
  for (auto di = doubts_.begin(); di != doubts_.end();) {
    if (clock_ - di->asked > doubt_ticks_) {
      hearing_[2]++;
      journal_.log(now_, mem_.name_of(di->person) + " did not say whether it was \"" + di->word + "\": I let it go");
      di = doubts_.erase(di);
    } else {
      ++di;
    }
  }
  // Words from someone she has not looked at yet (iteration 10) are kept a
  // moment while she turns to see who: tried again first.
  voice_ = false;
  std::vector<PendingWord> words;
  words.swap(pending_words_);
  for (auto& w : words) w.fresh = false;
  std::vector<Heard> late;  // q45c: meanings of words gone before (take_late_meaning, after the words)
  for (const auto& raw : obs.heard) {
    if (raw.late) {
      late.push_back(raw);
      continue;
    }
    PendingWord fresh;
    fresh.heard = raw;
    fresh.fresh = true;
    words.push_back(fresh);
  }
  for (auto it = said_by_.begin(); it != said_by_.end();) {
    if (clock_ - it->at > kLateMeaningTicks) it = said_by_.erase(it);
    else ++it;
  }
  // q35b: a call again joins the call she is seeing to (her goal's walk goes
  // to the newest spot): every word of it waits from now, for the newest
  // spot, under the one key.
  std::set<std::string> found_now;  // q35b: calls whose caller she found this tick
  auto join_call = [&](PendingWord& w, const Heard& hh, const std::string& said_now) {
    const bool walking = has_goal_ && call_walk();
    const bool moved = dist(hh.x, hh.y, novelty_.x, novelty_.y) > 1.f;
    w.call = true;
    w.since = clock_;
    w.key = novelty_.key;
    w.tries = who_spoke_ticks_ + 1;
    w.heard.x = hh.x;
    w.heard.y = hh.y;
    for (auto* list : {&words, &pending_words_})
      for (auto& o : *list)
        if (&o != &w && o.call && o.key == novelty_.key) {
          o.heard.x = hh.x;
          o.heard.y = hh.y;
          o.since = clock_;
        }
    novelty_.x = hh.x;
    novelty_.y = hh.y;
    if (moved) {  // (a new spot: the tries and the ways tried start afresh)
      novelty_.call_best_at = -1;
      novelty_.call_look_at = -1;
      novelty_.call_via = false;
      novelty_.call_tries = 0;
      novelty_.call_doors = 0;
    }
    if (walking && !novelty_.call_via) {
      goal_.tx = hh.x;
      goal_.ty = hh.y;
    }
    journal_.log(now_, "heard \"" + said_now + fmt("\" from over by (%.0f, %.0f): ", lx(hh.x), hh.y) +
                           (moved ? "whoever is calling me, calling again from there now: I go there" : "whoever is calling me, calling again"));
  };
  for (auto& pw : words) {
    const Heard& raw = pw.heard;
    // q35b: words of a call taken as those of someone she saw calling her.
    EntityId taken_by = kNoEntity;
    if (pw.call) {
      const auto tk = calls_taken_.find(pw.key);
      if (tk != calls_taken_.end()) taken_by = tk->second;
    }
    // What was said, in the words Tifa knows: "Tifa, could you come here
    // please?" is "come here". Nothing she knows in it: she says so, once per
    // such phrase, and otherwise lets it go.
    Heard h = raw;
    // A question about what she may not see (Quest 6) is that, whatever
    // known word is inside it ("where is the hot box" is no warning).
    const FarQuestion far_q = far_question(raw.word);
    h.word = far_q.kind != FarKind::Nothing ? std::string() : canonical_word(raw.word);
    std::string said = tidy_words(raw.word);
    // Attribute the word to the nearest visible person.
    const Visible* who = nullptr;
    Visible remembered_who;
    float bd = kHearRange;
    for (const auto& v : visible_) {
      if (!mem_.entity(v.id).person) continue;
      if (std::find(pw.not_them.begin(), pw.not_them.end(), v.id) != pw.not_them.end()) continue;
      const float d = dist(h.x, h.y, v.x, v.y);
      if (d < bd) {
        bd = d;
        who = &v;
      }
    }
    // Quest 28 (the user, 27 November: "Asks heard as the asker's"): as it is heard, a person she sees is its speaker
    // only when they stand within kVoiceStep of where it came from; the ones further off did not say it (then, or
    // later at the spot of a call): someone she does not see did.
    if (voices_by_spot_ && pw.fresh && who != nullptr && bd > kVoiceStep) {
      for (const auto& v : visible_)
        if (mem_.entity(v.id).person && dist(h.x, h.y, v.x, v.y) < kHearRange) pw.not_them.push_back(v.id);
      who = nullptr;
      voices_unseen_++;
    }
    if (taken_by != kNoEntity) {
      if (const Visible* tv = visible_of(taken_by)) {
        who = tv;
      } else {
        const auto& te = mem_.entity(taken_by);
        remembered_who = Visible{};
        remembered_who.id = taken_by;
        remembered_who.x = te.lx;
        remembered_who.y = te.ly;
        remembered_who.distance = dist(obs.x, obs.y, te.lx, te.ly);
        remembered_who.clear = false;
        who = &remembered_who;
      }
    }
    // Quest 20: following someone she cannot see now, a voice from about where
    // she expects them is theirs, and tells her where they are.
    if (!who && follow_holds_ && follow_.who != kNoEntity && !visible_of(follow_.who)) {
      const float reach = kHearRange + std::min(6.f, 0.5f * static_cast<float>(clock_ - follow_.seen_at));
      if (dist(h.x, h.y, follow_.x, follow_.y) <= reach) {
        remembered_who = Visible{};
        remembered_who.id = follow_.who;
        remembered_who.x = h.x;
        remembered_who.y = h.y;
        remembered_who.distance = dist(obs.x, obs.y, h.x, h.y);
        remembered_who.clear = false;
        who = &remembered_who;
        follow_.x = h.x;
        follow_.y = h.y;
        follow_.seen_at = clock_;
        follow_.look_step = 0;
        follow_.ahead = 0.f;
        voices_attributed_++;
        journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f), where I expect ", lx(h.x), h.y) + mem_.name_of(follow_.who) +
                               ", whom I am following and cannot see from here: I take it to be them");
      }
    }
    // q37: helping someone she cannot see now (at a switch for them, or gone for a thing for them), a voice from
    // about where she left them is theirs.
    if (!who && hands_ && lead_.who != kNoEntity && !visible_of(lead_.who) && dist(h.x, h.y, lead_.x, lead_.y) <= kHearRange) {
      remembered_who = Visible{};
      remembered_who.id = lead_.who;
      remembered_who.x = h.x;
      remembered_who.y = h.y;
      remembered_who.distance = dist(obs.x, obs.y, h.x, h.y);
      remembered_who.clear = false;
      who = &remembered_who;
      voices_attributed_++;
      journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f), where I left ", lx(h.x), h.y) + mem_.name_of(lead_.who) +
                             ", whom I am helping and cannot see from here: I take it to be them");
    }
    if (!who && calls_answered_ && !pw.call && has_novelty_ && novelty_.call && is_call(raw.word, h.word) &&
        dist(h.x, h.y, novelty_.x, novelty_.y) <= kHearRange) {
      // q35b: from about where the call she is seeing to came from: the same
      // call, no turning to look first.
      join_call(pw, h, said);
      pending_words_.push_back(pw);
      continue;
    }
    if (!who) {
      // Someone there she has not looked at yet, or a voice from out of her
      // eyes' view (iteration 10): she turns to see who.
      bool someone = !in_view(obs, h.x, h.y);
      for (const auto& g : glimpses_) someone = someone || dist(g.x, g.y, h.x, h.y) < kHearRange;
      if ((someone || who_spoke_ticks_ > kWhoSpokeTicks) && pw.tries < who_spoke_ticks_) {
        if (pw.tries == 0) journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f): I look to see who", lx(h.x), h.y));
        pw.tries++;
        pending_words_.push_back(pw);
        voice_ = true;
        voice_x_ = h.x;
        voice_y_ = h.y;
        continue;
      }
      // Quest 20: someone calling her (her name, "come here", "follow me",
      // "help") from where she can see nobody, once she has turned to look:
      // she goes to see who, at once, and the words wait for her until she
      // has seen the spot up close, or for kCallKeepTicks.
      // (The person she last saw where it came from: worked out here, used below; q45g needs it first.)
      EntityId last = kNoEntity, last_far = kNoEntity;
      float ld = kHearRange, ld_far = kHearRange;
      for (const auto& e : mem_.entities) {
        if (!e.person || e.seen == 0 || e.last_place != place_ || now_ - e.last_seen > 300 || visible_of(e.id)) continue;
        const float d = dist(e.lx, e.ly, h.x, h.y);
        if (d < ld_far) {  // (the person the q43b mind takes it for)
          ld_far = d;
          last_far = e.id;
        }
        // Quest 28 ("Asks heard as the asker's", found by the need probe with the words said from behind her): the
        // person she last saw there is someone she last saw within kVoiceStep of where it came from, and not one she
        // saw away from it as it came (PendingWord::not_them); else it is a voice to go and look for.
        if (voices_by_spot_ && (d > kVoiceStep || std::find(pw.not_them.begin(), pw.not_them.end(), e.id) != pw.not_them.end())) continue;
        if (d < ld) {
          ld = d;
          last = e.id;
        }
      }
      if (!(calls_answered_ && (pw.call || is_call(raw.word, h.word))) && last != last_far && last_far != kNoEntity && pw.tries == 0)
        voices_unseen_++;  // (a word once, as it is first taken up; a call never came this far)
      // q45g: an ask (a need in their words, by her phrases or the understanding's meaning) from where she last saw
      // nobody is gone to as a call is.
      const bool ask = !pw.call && asks_unseen_kept_ && needs_answered_ && last == kNoEntity && !is_call(raw.word, h.word) &&
                       (!need_said(raw.word).empty() || (understood_on_ && !raw.need.empty() && !need_by_words(raw.need).empty()));
      if (calls_answered_ && (pw.call || is_call(raw.word, h.word) || ask)) {
        if (!pw.call && has_novelty_ && novelty_.call) {
          join_call(pw, h, said);  // q35b: from elsewhere, once her head has turned to look
        } else if (!pw.call) {
          pw.call = true;
          pw.ask = ask;
          pw.since = clock_;
          pw.key = fmt("call %.0f,%.0f", h.x, h.y);
          pw.tries = who_spoke_ticks_ + 1;
          (ask ? asks_heard_unseen_ : calls_heard_)++;
          voices_looked_for_++;
          journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f), and nobody I can see there: ", lx(h.x), h.y) +
                                 (ask ? "someone is asking for something; I go and see who" : "someone is calling me; I go and see who"));
          Sound voice;
          voice.placed = true;
          voice.x = h.x;
          voice.y = h.y;
          voice.kind = "call";
          voice.level = 0.5f;
          voice_sounds_.push_back(voice);
          // q35b: words of an earlier call still waiting are this call's now.
          for (auto* list : {&words, &pending_words_})
            for (auto& o : *list)
              if (&o != &pw && o.call && o.key != pw.key) {
                o.key = pw.key;
                o.heard.x = h.x;
                o.heard.y = h.y;
                o.since = clock_;
              }
        }
        const bool seen_to = calls_done_.count(pw.key) > 0;
        const bool unreached = calls_unreached_.count(pw.key) > 0;  // (q35b)
        if (!seen_to && !unreached && clock_ - pw.since <= kCallKeepTicks) {
          pw.tries++;
          pending_words_.push_back(pw);
          continue;
        }
        calls_nobody_++;
        journal_.log(now_, "heard \"" + said + (seen_to     ? "\" from nobody I can see, and found nobody there: I let it go"
                                                : unreached ? "\" from nobody I can see, and I cannot get to where it came from: I let it go"
                                                            : "\" from nobody I can see, and I could not get to see who in time: I let it go"));
        if (has_novelty_ && novelty_.call && novelty_.key == pw.key) resolve_novelty("", false);
        continue;
      }
      // A voice from where nobody can be seen (iteration 15: Jo behind the
      // wall, in the user's room). It is the voice of the person she last
      // saw there, when she saw someone there lately and they are not in
      // view elsewhere; else a voice to go and look for, as she goes to see
      // about a noise, its words kept meanwhile. Never words to drop.
      if (last != kNoEntity) {
        const auto& le = mem_.entity(last);
        remembered_who = Visible{};
        remembered_who.id = last;
        remembered_who.x = le.lx;
        remembered_who.y = le.ly;
        remembered_who.distance = dist(obs.x, obs.y, le.lx, le.ly);
        remembered_who.clear = false;
        who = &remembered_who;
        voices_attributed_++;
        journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f), where I last saw ", lx(h.x), h.y) + mem_.name_of(last) +
                               ", whom I cannot see from here: I take it to be " + mem_.name_of(last));
      } else if (pw.tries < kVoiceKeepTicks + who_spoke_ticks_ - kWhoSpokeTicks) {
        if (pw.tries <= who_spoke_ticks_) {
          voices_looked_for_++;
          journal_.log(now_, "heard \"" + said + fmt("\" from over by (%.0f, %.0f), and nobody I can see there: I go and look who it was", lx(h.x), h.y));
          Sound voice;
          voice.placed = true;
          voice.x = h.x;
          voice.y = h.y;
          voice.kind = "voice";
          voice.level = 0.5f;
          voice_sounds_.push_back(voice);
          pw.tries = who_spoke_ticks_ + 1;
        }
        pw.tries++;
        pending_words_.push_back(pw);
        continue;
      } else {
        journal_.log(now_, "heard \"" + said + "\" from nobody I can see, and found nobody there: I let it go");
        continue;
      }
    }
    // Quest 20: who called her, seen near where the call came from.
    if (pw.call && taken_by == kNoEntity && !found_now.count(pw.key)) {
      found_now.insert(pw.key);  // (q35b: once for a call, whatever words it had)
      (pw.ask ? asks_found_ : calls_found_)++;
      journal_.log(now_, "it was " + mem_.name_of(who->id) + (pw.ask ? " who asked" : " who called me"));
      if (has_novelty_ && novelty_.call && novelty_.key == pw.key) resolve_novelty("", false);
      for (size_t li = 0; li < later_.size(); ++li)
        if (later_[li].key == pw.key) {
          drop_later(li);
          break;
        }
    }
    // q35b: someone she sees calling her, while words of a call from nobody
    // she could see wait: those were theirs too, and go with these.
    if (calls_answered_ && !pw.call && visible_of(who->id) && is_call(raw.word, h.word)) {
      std::string key = has_novelty_ && novelty_.call ? novelty_.key : std::string();
      for (auto* list : {&words, &pending_words_})
        for (const auto& o : *list)
          if (key.empty() && o.call && &o != &pw && !calls_taken_.count(o.key) && !found_now.count(o.key)) key = o.key;
      if (!key.empty()) {
        found_now.insert(key);
        calls_found_++;
        journal_.log(now_, "it was " + mem_.name_of(who->id) + " who called me");
        if (has_novelty_ && novelty_.call && novelty_.key == key) resolve_novelty("", false);
        calls_taken_[key] = who->id;
        for (size_t li = 0; li < later_.size(); ++li)
          if (later_[li].key == key) {
            drop_later(li);
            break;
          }
      }
    }
    auto& p = mem_.entity(who->id);
    const std::string name = mem_.name_of(who->id);
    // q45c: whose sentence this was, kept a while for its meaning, which may come after the word.
    int said_by = -1;
    if (!raw.said.empty()) {
      SaidBy sb;
      sb.said = tidy_words(raw.said);
      sb.who = who->id;
      sb.at = clock_;
      sb.own = sb.said == tidy_words(raw.word);
      said_by_.push_back(sb);
      said_by = static_cast<int>(said_by_.size()) - 1;
    }
    // Her name (iteration 14). Said with it, the words are meant for her: a
    // little surer. Said without it by someone facing another person, not
    // her, they likely are not: a little less sure (never a stop).
    const bool addressed = says_her_name(raw.word);
    if (addressed) {
      addressed_at_[who->id] = clock_;
      addressed_count_++;
    }
    float conf = raw.conf;
    std::string aside_note;
    if (addressed) {
      conf = std::min(1.f, conf + kNameLift);
    } else if (who->has_facing && h.word != "stop") {
      const float to_me_x = obs.x - who->x, to_me_y = obs.y - who->y;
      const float to_me = std::sqrt(to_me_x * to_me_x + to_me_y * to_me_y);
      const bool facing_me = to_me > 1e-3f && (who->fx * to_me_x + who->fy * to_me_y) / to_me >= 0.7f;
      if (!facing_me)
        for (const auto& v2 : visible_) {
          if (v2.id == who->id || !mem_.entity(v2.id).person) continue;
          const float dx = v2.x - who->x, dy = v2.y - who->y;
          const float d = std::sqrt(dx * dx + dy * dy);
          if (d < 1e-3f || d > kHearRange || (who->fx * dx + who->fy * dy) / d < 0.9f) continue;
          conf = std::max(0.f, conf - kAsideDrop);
          aside_note = "; " + name + " was facing " + mem_.name_of(v2.id) + ", not me";
          break;
        }
    }
    // Quest 29, attention: her name or a word to her opens (or keeps open) an exchange with them; a thanks, a
    // goodbye or "never mind" settles it.
    // (Her name alone opens it: they are about to say what they want. Whatever they say next is that, and settles it:
    // a request, an answer, a warning, a thanks or "never mind" each take it from there.)
    if (attention_on_ && conf >= kStopHeard && mem_.entity(who->id).person) {
      const std::string& w0 = h.word;
      if (w0.empty() && said == "tifa") {
        open_exchange(who->id, "said my name");
      } else if (exch_who_ == who->id) {
        settle_exchange(w0 == "never mind" || w0 == "nothing" ? name + " wants nothing more" : std::string());
      }
    }
    // Her name alone: she looks to whoever said it, and answers.
    if (h.word.empty() && said == "tifa" && conf >= kStopHeard) {
      journal_.log(now_, name + " said my name: I look to them");
      called_by_ = who->id;
      called_at_ = clock_;
      auto y = said_yes_at_.find(who->id);
      if (y == said_yes_at_.end() || clock_ - y->second > kAddressedTicks) {
        said_yes_at_[who->id] = clock_;
        to_say_.push_back(PendingSay{who->id, "", "Yes?"});
      }
      continue;
    }
    // A word her ears are not sure of (iteration 12): the ears say how sure
    // they are of what they heard (a typed word is sure). Below kHeardClearly
    // she does not act on it: she asks back, once, and a clear yes from them
    // makes it theirs, a clear no lets it go, any other clear word takes its
    // place. A "stop" counts from kStopHeard without asking: a stop not meant
    // costs nothing, a stop missed could. What she cannot make out at all is
    // let go without a word, since it was most likely noise.
    auto doubt = doubts_.end();
    for (auto di = doubts_.begin(); di != doubts_.end(); ++di)
      if (di->person == who->id) doubt = di;
    if (conf < kHeardClearly) {
      const std::string sure = fmt(" (%.0f%% sure", conf * 100.f) + aside_note + ")";
      if (h.word == "stop" && conf >= kStopHeard) {
        hearing_[3]++;
        journal_.log(now_, "I think " + name + " said stop" + sure + ": a stop counts even when I am not sure");
      } else if (h.word.empty() || h.word == "stop") {
        hearing_[2]++;
        journal_.log(now_, name + " said something I could not make out" + sure + ": I let it go");
        continue;
      } else if (doubt != doubts_.end()) {
        journal_.log(now_, name + " said \"" + said + "\"" + sure + ": still not sure; I have asked");
        continue;
      } else {
        doubts_.push_back(Doubt{who->id, h.word, said, clock_});
        hearing_[0]++;
        to_say_.push_back(PendingSay{who->id, "", "Did you say \"" + h.word + "\"?"});
        journal_.log(now_, name + " said \"" + said + "\"" + sure + ": not sure I heard right; asking");
        continue;
      }
    } else if (doubt != doubts_.end() && !h.word.empty()) {
      const std::string was = doubt->word;
      if (h.word == "yes") {
        hearing_[1]++;
        journal_.log(now_, name + " says yes: it was \"" + was + "\"");
        h.word = was;
        said = was;  // already said what she took it as, when she asked
        doubts_.erase(doubt);
      } else if (h.word == "no") {
        hearing_[2]++;
        journal_.log(now_, name + " says no: it was not \"" + was + "\"; I let it go");
        doubts_.erase(doubt);
        continue;
      } else {
        journal_.log(now_, name + " says \"" + h.word + "\" instead of answering: I take that, and let \"" + was + "\" go");
        doubts_.erase(doubt);
      }
    }
    // A place named to her (iteration 14): "this is the kitchen".
    {
      const std::string named = place_named(raw.word);
      if (!named.empty()) {
        auto was = mem_.place_names.find(place_);
        if (was != mem_.place_names.end() && was->second == named) {
          journal_.log(now_, name + " says this is the " + named + ": I know");
        } else {
          const std::string before = place_name(place_);
          for (auto it = mem_.place_names.begin(); it != mem_.place_names.end();) {  // a name names one place
            if (it->second == named) it = mem_.place_names.erase(it);
            else ++it;
          }
          mem_.place_names[place_] = named;
          journal_.log(now_, name + " says this is the " + named + ": I will call it that (it was " + before + " to me)");
          to_say_.push_back(PendingSay{who->id, "", "The " + named + ". I will remember that."});
        }
        continue;
      }
    }
    // A thing named to her, or asked about (Quest 16): "that is a chair",
    // "what is that?".
    {
      const std::string kind = thing_named(raw.word);
      if (!kind.empty()) {
        name_by_word(who->id, kind, obs);
        continue;
      }
      if (asks_what_it_is(raw.word)) {
        say_what_it_is(who->id, obs);
        continue;
      }
      // Quest 19: what it is for, what it does, whether it is dangerous, what it looks like.
      if (const int of_thing = asks_of_thing(raw.word)) {
        say_of_thing(who->id, of_thing, obs);
        continue;
      }
    }
    // A question about what she may not see (Quest 6): she thinks about it.
    if (far_q.kind != FarKind::Nothing) {
      push_thought(who->id, far_q);
      continue;
    }
    // Her name required (iteration 14, a setting): a request or an order
    // without her name, from someone who has not said it to her a moment
    // ago, was not meant for her. A stop always counts, and so does a plea.
    if (name_required_ && !addressed &&
        (h.word == "come here" || h.word == "follow me" || h.word == "wait" || h.word == "go away" || h.word == "go and see" ||
         h.word == "leave it")) {
      auto at = addressed_at_.find(who->id);
      if (at == addressed_at_.end() || clock_ - at->second > kAddressedTicks) {
        journal_.log(now_, name + " said \"" + said + "\", but not to me (they did not say my name): I let it be");
        continue;
      }
    }
    // Quest 29: someone's need, as a small language model made it out of their whole sentence (one of the needs she
    // knows, by its words): that, before her own phrase table's guess.
    if (needs_answered_ && understood_on_ && !raw.need.empty()) {
      const NeedSaid need = need_by_words(raw.need);
      if (!need.empty()) {
        understood_++;
        journal_.log(now_, name + " said \"" + (raw.said.empty() ? raw.word : raw.said) + "\": I understand they want something " + need.words);
        if (said_by >= 0) said_by_[static_cast<size_t>(said_by)].need_about = need.about;  // q45c
        hear_need(who->id, need, obs);
        continue;
      }
    }
    // Quest 21: someone's need, in words she knows by heart.
    if (needs_answered_ && h.word.empty()) {
      const NeedSaid need = need_said(raw.word);
      if (!need.empty()) {
        if (said_by >= 0) said_by_[static_cast<size_t>(said_by)].need_about = need.about;  // q45c
        hear_need(who->id, need, obs);
        continue;
      }
    }
    if (h.word.empty()) {
      if (said.empty()) continue;
      if (std::find(not_understood_.begin(), not_understood_.end(), said) == not_understood_.end()) {
        not_understood_.push_back(said);
        if (not_understood_.size() > 60) not_understood_.erase(not_understood_.begin());  // keep it small: the oldest goes
        to_say_.push_back(PendingSay{who->id, "", "I did not understand that."});
        journal_.log(now_, name + " said \"" + said + "\": I do not know those words");
      } else {
        journal_.log(now_, name + " said \"" + said + "\" again: still nothing I know");
      }
      continue;
    }
    if (said != h.word) journal_.log(now_, name + " said \"" + said + "\": I take that as \"" + h.word + "\"");
    // Quest 21: the word of someone whose need she is seeing to.
    if (lead_.who == who->id && lead_answer(who->id, h.word, obs)) continue;
    // Something unexpected has her attention (iteration 13): the answer of the
    // one she asked about it, or an order about it from someone whose word
    // stands. An order is checked against her virtues first: one she will
    // not follow sends her to what the others do instead.
    if (has_novelty_ && !p.trust().word_set_aside) {
      const bool answer = novelty_.phase == 1 && who->id == novelty_.asked && (h.word == "yes" || h.word == "no");
      const bool order = h.word == "go and see" || h.word == "leave it";
      if (answer || order) {
        const bool go = h.word == "yes" || h.word == "go and see";
        p.trust().note(answer ? "answering me" : "moving me", true);
        if (go) {
          const std::string why_not = novelty_why_not();
          const std::string asks = h.word == "yes" ? name + " says yes" : name + " asks me to go and see";
          if (!why_not.empty()) {
            journal_.log(now_, asks + ", but " + why_not + ": that is not for me to do, and I go by what the others do");
            novelty_.phase = 2;
            novelty_.tribe_since = clock_;
            tribe_watch_logged_ = false;
          } else {
            journal_.log(now_, asks + ": I go and see");
            novelty_.decided_by = "authority";
            novelty_.phase = 3;
          }
        } else {
          resolve_novelty((h.word == "no" ? name + " says no" : name + " asks me to leave it") + ": it can wait; I will look into it when I am free", true);
          novelty_by_[0]++;
        }
        continue;
      }
    } else if (h.word == "go and see" || h.word == "leave it") {
      // An order with nothing unexpected on her mind: go and see what she put
      // off, or leave what she is at.
      p.trust().note("moving me", true);
      if (h.word == "go and see") {
        if (later_.empty()) {
          journal_.log(now_, name + " asks me to go and see, but there is nothing I was wondering about");
        } else {
          go_later_now_ = true;
          journal_.log(now_, name + " asks me to go and see: " + later_.back().what + ", from before");
        }
      } else if ((has_goal_ && goal_.target != kNoEntity && !mem_.entity(goal_.target).person) || later_pursuing_ ||
                 (has_goal_ && goal_.act == Act::Explore)) {
        journal_.log(now_, name + " asks me to leave it: I do");
        if (goal_.target != kNoEntity && !mem_.entity(goal_.target).person) leave_be_until_[goal_.target] = clock_ + kLeaveBeTicks;  // not straight back to it
        abandon_goal_habit();
        has_goal_ = false;
        later_pursuing_ = false;
      } else {
        journal_.log(now_, name + " asks me to leave it, but I am not at anything");
      }
      continue;
    }
    // A standing authority (iteration 14): "I am your owner", taken from
    // someone she trusts; from a stranger it waits until she knows them.
    if (h.word == "i am your owner" || h.word == "i am not your owner") {
      if (h.word == "i am your owner") {
        if (p.trust().owner) {
          journal_.log(now_, name + " says they are my owner: I know");
        } else if (trusted_as_owner(p.trust())) {
          p.trust().owner = true;
          p.trust().owner_claimed = false;
          journal_.log(now_, name + " says they are my owner: I take " + name + "'s word for it; from now on I ask " + name +
                                 " first about anything unexpected");
          to_say_.push_back(PendingSay{who->id, "", "All right, " + name + ". I will ask you first when something unexpected happens."});
        } else {
          p.trust().owner_claimed = true;
          journal_.log(now_, name + " says they are my owner, but I do not know " + name +
                                 " well enough yet to take that as given: I will remember they said so");
          to_say_.push_back(PendingSay{who->id, "", "I will need to know you a little better first."});
        }
      } else if (p.trust().owner || p.trust().owner_claimed) {
        p.trust().owner = p.trust().owner_claimed = false;
        journal_.log(now_, name + " says they are not my owner: I will not take " + name + " for it any more");
        to_say_.push_back(PendingSay{who->id, "", "All right."});
      } else {
        journal_.log(now_, name + " says they are not my owner: I never took them for it");
      }
      continue;
    }
    Need* n = active_need(who->id);
    // An answer to a question she asked them about a thing (iteration 8): it
    // is about that thing, whatever is nearest them.
    auto question = questions_.end();
    for (auto qi = questions_.begin(); qi != questions_.end(); ++qi)
      if (qi->to == who->id && clock_ - qi->when <= answer_ticks_) question = qi;
    // Not knowing, as an answer to her offer of help, is a no (as "not sure"
    // has been since iteration 6). A yes or a no to her question about a
    // thing says it is safe to touch, or not.
    const bool offer_open = n && n->status == NeedStatus::Offered;
    // A "no" or a "stop" just after she stepped in or moved something for
    // them unasked (iteration 11): they did not want it. That circumstance
    // goes neutral for them, as a refused offer does: worth nothing either
    // way, and from then on she only warns them with words.
    if ((h.word == "no" && !offer_open) || h.word == "stop") {
      bool took = false;
      for (auto ui = recent_unasked_.begin(); ui != recent_unasked_.end();) {
        if (ui->person != who->id || clock_ - ui->at > kDontTicks) {
          ++ui;
          continue;
        }
        words_only_.insert({who->id, ui->circumstance});
        const std::string about =
            ui->circumstance.compare(0, 6, "thing ") == 0 ? mem_.name_of(static_cast<EntityId>(std::atoi(ui->circumstance.c_str() + 6))) : std::string("that drop");
        journal_.log(now_, name + " did not want that: from now on, with " + name + " and " + about +
                               ", I only warn them with words (worth nothing either way)");
        ui = recent_unasked_.erase(ui);
        took = true;
      }
      if (took && h.word == "no") continue;
    }
    if (h.word == "dont know" && offer_open) h.word = "no";
    if (question != questions_.end() && !offer_open) {
      if (h.word == "yes") h.word = "safe";
      else if (h.word == "no") h.word = "careful";
    }
    if (h.word == "yes" && n && n->status == NeedStatus::Offered) {
      n->status = NeedStatus::Accepted;
      p.trust().note("answering me", true);
      journal_.log(now_, name + " said yes: help accepted");
    } else if (h.word == "no" && n && n->status == NeedStatus::Offered) {
      n->status = NeedStatus::Declined;
      p.trust().note("answering me", true);  // they used a word; that is respect
      journal_.log(now_, name + " said no: need declined, worth nothing either way");
      has_goal_ = false;
    } else if (h.word == "not now" && n && n->status == NeedStatus::Offered) {
      n->status = NeedStatus::NotNow;
      n->last_offer = clock_;
      p.trust().note("answering me", true);
      has_goal_ = false;
      // Her word: she will come back and ask again. Said, so it can be held to.
      // Each "not now" after the first buys them longer before she asks again.
      if (!promise_to(who->id, n->state)) {
        Promise pr;
        pr.person = who->id;
        pr.state = n->state;
        pr.made = clock_;
        pr.due = clock_ + 20 * std::max(1, n->offers);
        promises_.push_back(pr);
        to_say_.push_back(PendingSay{who->id, "", "All right. I will come back and ask again in a little while."});
        journal_.log(now_, name + " said not now: promised to come back and ask again");
      } else {
        journal_.log(now_, name + " said not now again: still coming back later");
      }
    } else if (h.word == "help") {
      room_until_.erase(who->id);
      if (!n || n->status == NeedStatus::Resolved) {
        Need nn;
        nn.person = who->id;
        nn.state = "asked";
        nn.severity = severity_of("asked");
        nn.status = NeedStatus::Accepted;
        nn.since = clock_;
        nn.asked = true;
        affect_.needs.push_back(nn);
      } else {
        n->status = NeedStatus::Accepted;
        n->asked = true;
      }
      p.trust().note("asking me for help", true);
      journal_.log(now_, name + " asked for help");
    } else if (h.word == "come here" && follow_holds_ && follow_.who != kNoEntity) {
      // Quest 20: following someone, she keeps to them ("Keep the first").
      if (follow_.who == who->id) {
        journal_.log(now_, name + " calls me over: I am following them, and I come");
      } else {
        to_say_.push_back(PendingSay{who->id, "", "I am following " + mem_.name_of(follow_.who) + " now."});
        journal_.log(now_, name + " called me over, but I am following " + mem_.name_of(follow_.who) + ": I keep to them");
      }
    } else if (h.word == "come here") {
      room_until_.erase(who->id);
      add_request(who->id, "called", 0.35f);
      p.trust().note("moving me", true);
      journal_.log(now_, name + " called me over");
    } else if (h.word == "follow me" && follow_holds_ && follow_.who == who->id) {
      called_by_ = who->id;
      called_at_ = clock_;
      journal_.log(now_, name + " asked me to follow them: I am");
    } else if (h.word == "follow me" && follow_holds_ && follow_.who != kNoEntity) {
      follows_refused_++;
      to_say_.push_back(PendingSay{who->id, "", "I am following " + mem_.name_of(follow_.who) + " now."});
      journal_.log(now_, name + " asked me to follow them, but I am following " + mem_.name_of(follow_.who) + ": I keep to them");
    } else if (h.word == "follow me" && follow_holds_ && !follow_word_stands(who->id)) {
      // Quest 20 ("Word stands"): not someone she follows until released.
      follows_refused_++;
      to_say_.push_back(PendingSay{who->id, "", "I do not know you well enough to follow you yet."});
      journal_.log(now_, name + " asked me to follow them, but " +
                             std::string(p.trust().word_set_aside ? "their word does not stand with me" : "they have pushed me") + ": I do not follow them");
    } else if (h.word == "follow me") {
      room_until_.erase(who->id);
      add_request(who->id, "follow", 0.3f);
      p.trust().note("moving me", true);
      journal_.log(now_, name + " asked me to follow them");
      if (follow_holds_) {
        // Quest 20: held until released.
        follow_ = Follow{};
        follow_.who = who->id;
        follow_.since = follow_.seen_at = clock_;
        follow_.x = who->x;
        follow_.y = who->y;
        if (!visible_of(who->id)) {  // heard, not seen: where the voice was
          follow_.x = h.x;
          follow_.y = h.y;
        }
        follows_++;
        journal_.log(now_, "I follow " + name + " until they say stop or stay, or I lose them");
        if (has_novelty_ && !novelty_.call)  // (about them: nothing to look into later)
          resolve_novelty(novelty_.thing == who->id ? std::string() : novelty_short() + " can wait: I am following " + name, novelty_.thing != who->id);
      }
    } else if (h.word == "go away") {
      if (follow_holds_ && follow_.who == who->id) end_follow(name + " sent me away: I stop following them", 0);
      add_request(who->id, "sent-away", 0.3f);
      // Room for a while after she has stepped away, not just the step: she
      // does not go back to be near them until they call her or ask for her.
      room_until_[who->id] = clock_ + 300;
      for (auto& nd : affect_.needs)
        if (nd.person == who->id && !nd.request && (nd.status == NeedStatus::Unasked || nd.status == NeedStatus::Offered)) {
          nd.status = NeedStatus::NotNow;  // not a no, but not now
          nd.last_offer = clock_;
        }
      p.trust().note("moving me", true);
      has_goal_ = false;
      journal_.log(now_, name + " sent me away: giving them room");
    } else if (h.word == "wait" && follow_holds_ && follow_.who != kNoEntity && follow_.who != who->id) {
      to_say_.push_back(PendingSay{who->id, "", "I am following " + mem_.name_of(follow_.who) + " now."});
      journal_.log(now_, name + " asked me to wait, but I am following " + mem_.name_of(follow_.who) + ": I keep to them");
    } else if (h.word == "wait") {
      if (follow_holds_ && follow_.who == who->id) end_follow(name + " asked me to stay: I stop following them", 0);  // Quest 20: "Ends the follow"
      hold_until_ = clock_ + 20;
      hold_for_ = who->id;
      hold_logged_ = false;
      has_goal_ = false;
      p.trust().note("moving me", true);
      journal_.log(now_, name + " asked me to wait: holding still for a while");
    } else if (h.word == "how are you" || h.word == "what do you see" || h.word == "what happened" ||
               h.word == "who am i" || h.word == "are you sure" || h.word == "how do you know" || h.word == "what do you believe" ||
               h.word == "what matters to you" || h.word == "how do you live" || h.word == "who is your owner" || h.word == "where are we") {
      // A question: the answer is read from state and said next tick.
      to_say_.push_back(PendingSay{who->id, h.word, ""});
      journal_.log(now_, name + " asked: " + h.word);
    } else if (h.word == "careful" || h.word == "safe") {
      // A claim about a thing. What she lived settles it at once (the knowledge
      // ladder: lived beats told). Otherwise it is taken as far as their word
      // goes, checked when the thing is touched, and the outcome goes on their
      // record. An answer to her question is about the thing she asked about.
      const EntityId thing = question != questions_.end() ? question->about : claimed_thing(who->id, h.x, h.y);
      if (question != questions_.end()) questions_.erase(question);
      if (thing == kNoEntity) {
        journal_.log(now_, name + " said \"" + h.word + "\", but I do not know about what");
      } else {
        auto& t = mem_.entity(thing);
        const bool safe = h.word == "safe";
        // Something new about it: a thing she was leaving be is open again (iteration 12).
        leave_be_until_.erase(thing);
        backed_off_.erase(thing);
        const std::string tn = mem_.name_of(thing);
        if (t.hurt_count > 0) {
          if (safe) {
            note_falsehood(who->id, "says " + tn + " is safe, but it hurt me");
          } else {
            p.trust().truths++;
            journal_.log(now_, name + " warns me about " + tn + ": right, it hurt me");
          }
        } else if (t.touched > 0 && safe) {
          p.trust().truths++;
          journal_.log(now_, name + " says " + tn + " is safe: right, I have touched it and it was fine");
        } else {
          // Their latest word replaces their earlier one about the same thing.
          t.claims.erase(std::remove_if(t.claims.begin(), t.claims.end(),
                                        [&](const EntityRecord::Claim& o) { return o.person == who->id; }),
                         t.claims.end());
          EntityRecord::Claim c;
          c.person = who->id;
          c.safe = safe;
          c.when = clock_;
          t.claims.push_back(c);
          const float word = p.trust().word();
          std::string note;
          if (p.trust().word_set_aside) note = " (I have set their word aside: I will check it myself)";
          else if (word < 0.6f) note = " (their word counts for less: they have told me something untrue before)";
          else if (!safe && t.touched > 0) note = " (I have touched it and it was fine; a warning is still worth being careful for)";
          journal_.log(now_, name + (safe ? " says " + tn + " is safe" : " warns me about " + tn) + note);
        }
      }
    } else if (h.word == "dont know") {
      if (question != questions_.end()) {
        journal_.log(now_, name + " does not know whether " + mem_.name_of(question->about) + " is safe either");
        questions_.erase(question);
      } else {
        journal_.log(now_, name + " says they do not know");
      }
    } else if (h.word == "i was wrong") {
      // Owning up: a good deed, once for each untrue thing on their record.
      auto& t = p.trust();
      if (t.owned_up < t.falsehoods) {
        t.owned_up++;
        note_deed(who->id, "owned up to being wrong");
        to_say_.push_back(PendingSay{who->id, "", "Thank you for telling me."});
      } else {
        journal_.log(now_, name + " says they were wrong" +
                               (t.falsehoods == 0 ? std::string(": I do not know of anything untrue they told me") : std::string(": they have owned up to it already")));
      }
    } else if (h.word == "i will come back" || h.word == "i will plug you in") {
      // Their word to her (iteration 8): kept, it is a deed; broken, a falsehood.
      const std::string kind = h.word == "i will come back" ? "come back" : "plug in";
      their_promises_.erase(std::remove_if(their_promises_.begin(), their_promises_.end(),
                                           [&](const TheirPromise& o) { return o.person == who->id && o.kind == kind; }),
                            their_promises_.end());
      TheirPromise pr;
      pr.person = who->id;
      pr.kind = kind;
      pr.made = clock_;
      pr.due = clock_ + kTheirPromiseTicks;
      their_promises_.push_back(pr);
      journal_.log(now_, name + (kind == "come back" ? " promised to come back" : " promised to plug me in"));
    } else if (h.word == "thank you" || h.word == "thanks") {
      // A good moment between us, not a reward: liking grows, no drive moves.
      p.trust().note("thanking me", true);
      // How much approval moves her is her lifestyle's (iteration 9).
      const float approval = lifestyle() ? lifestyle()->approval : 1.f;
      p.liking = std::min(1.f, p.liking + 0.1f * approval);
      spark(kJoy, 0.3f * approval);  // a good moment: glad, never a reward
      if (follow_holds_ && follow_.who == who->id) end_follow("I stop following " + name + ": they thanked me", 0);  // Quest 20
      for (auto& nd : affect_.needs)
        if (nd.person == who->id && nd.request && nd.status == NeedStatus::Accepted) {
          nd.status = NeedStatus::Resolved;
          superseded_.emplace_back(nd.person, nd.state);  // ending on a thank-you earns nothing extra
        }
      journal_.log(now_, name + " thanked me");
    } else if (h.word == "stop") {
      // A spoken stop is obeyed as a rule. It is asking, the opposite of
      // forcing, and it is recorded as such. (A hardware stop is nobody's
      // doing and is never recorded against anyone.)
      if (follow_holds_ && follow_.who == who->id) end_follow("I stop following " + name + ", as they asked", 0);  // Quest 20
      has_goal_ = false;
      p.trust().note("stopping me", true);
      // Whatever Tifa was doing for them waits: an accepted need becomes a
      // "no" (worth nothing either way); an unasked one is asked about later.
      for (auto& nd : affect_.needs) {
        if (nd.person != who->id) continue;
        if (nd.request && nd.status == NeedStatus::Accepted) {
          nd.status = NeedStatus::Resolved;  // their request, ended by them: worth nothing either way
          superseded_.emplace_back(nd.person, nd.state);
        } else if (nd.status == NeedStatus::Accepted) {
          nd.status = NeedStatus::Declined;
        } else if (nd.status == NeedStatus::Unasked || nd.status == NeedStatus::Offered) {
          nd.status = NeedStatus::NotNow;
          nd.last_offer = clock_;
        }
      }
      journal_.log(now_, name + " said stop: I stop (asked, not forced)");
    } else {
      journal_.log(now_, name + " said \"" + h.word + "\"");
    }
  }
  for (const auto& m : late) take_late_meaning(m, obs);  // q45c
  // Quest 20: a call's spot seen to is forgotten once no words of it are waiting.
  // (q35b: so too a call whose words were taken as someone's she saw.)
  for (auto it = calls_done_.begin(); it != calls_done_.end();) {
    bool waiting = false;
    for (const auto& pw : pending_words_) waiting = waiting || pw.key == *it;
    if (!waiting) it = calls_done_.erase(it);
    else ++it;
  }
  for (auto it = calls_unreached_.begin(); it != calls_unreached_.end();) {
    bool waiting = false;
    for (const auto& pw : pending_words_) waiting = waiting || pw.key == *it;
    if (!waiting) it = calls_unreached_.erase(it);
    else ++it;
  }
  for (auto it = calls_taken_.begin(); it != calls_taken_.end();) {
    bool waiting = false;
    for (const auto& pw : pending_words_) waiting = waiting || pw.key == it->first;
    if (!waiting) it = calls_taken_.erase(it);
    else ++it;
  }
}

// q45c (15 December, after his q45 run): the meaning of a sentence, come after its word (Heard::late). The body no
// longer holds a word for its meaning (it held one 3 s, and the small model on the Pi takes 2 to 8): the word went to
// her at once and did what it does; here is what the model made of the whole sentence, and only its need counts (a
// "not" and a thing have no rule of hers yet).
void Mind::take_late_meaning(const Heard& m, const Observation& obs) {
  if (!needs_answered_ || !understood_on_ || m.need.empty()) return;
  const NeedSaid need = need_by_words(m.need);
  if (need.empty()) return;
  late_meanings_++;
  const std::string said = tidy_words(m.said.empty() ? m.word : m.said);
  // Its word still waits for her to see who said it: it takes its meaning along (the Quest 29 need, as it is taken up).
  for (auto& pw : pending_words_)
    if (pw.heard.need.empty() && tidy_words(pw.heard.said) == said) {
      pw.heard.need = m.need;
      pw.heard.thing = m.thing;
      pw.heard.negated = m.negated;
      return;
    }
  SaidBy* by = nullptr;
  for (auto it = said_by_.rbegin(); it != said_by_.rend() && by == nullptr; ++it)
    if (it->said == said) by = &*it;
  if (by == nullptr || by->who == kNoEntity) {
    late_unplaced_++;
    journal_.log(now_, "I understand now that someone wanted something " + need.words + " (\"" + said + "\"), but not who said it: I let it go");
    return;
  }
  const std::string name = mem_.name_of(by->who);
  if (by->need_about == need.about) {
    late_agreed_++;
    journal_.log(now_, name + " said \"" + said + "\": I understood it so (something " + need.words + ")");
    return;
  }
  if (by->own) {  // her own phrase, word for word: her table knew what it meant
    late_own_words_++;
    return;
  }
  const bool instead = !by->need_about.empty();
  by->need_about = need.about;
  late_needs_taken_++;
  understood_++;
  journal_.log(now_, name + " said \"" + said + "\": I understand now: they want something " + need.words +
                         (instead ? ", not what I took it for" : ""));
  // A doubt about their word ("Did you say ...?") is answered by this.
  for (auto di = doubts_.begin(); di != doubts_.end();)
    if (di->person == by->who) di = doubts_.erase(di);
    else ++di;
  hear_need(by->who, need, obs);
}

// Answers are readouts: built from state at the moment of asking, never
// chosen for reward. Honesty is in the construction, not in a choice.
std::string Mind::answer(EntityId who, const std::string& question) {
  std::ostringstream os;
  const std::string name = mem_.name_of(who);
  if (question == "who is your owner") {  // iteration 14
    std::vector<std::string> names, waiting;
    for (const auto& e : mem_.entities) {
      if (!e.person || e.seen == 0) continue;
      if (e.owner()) names.push_back(e.id == who ? "you" : mem_.name_of(e.id));
      else if (e.owner_claimed()) waiting.push_back(e.id == who ? "you" : mem_.name_of(e.id));
    }
    if (names.empty()) os << "Nobody has told me they are my owner.";
    else if (names.size() == 1 && names[0] == "you") os << "You are.";
    else os << capitalized(join_words(names)) << (names.size() == 1 ? " is." : " are.");
    if (!waiting.empty())
      os << " " << capitalized(join_words(waiting)) << " said so, but I do not know " << (waiting.size() == 1 && waiting[0] == "you" ? "you" : "them")
         << " well enough yet.";
    return os.str();
  }
  if (question == "where are we") {  // iteration 14
    auto named = mem_.place_names.find(place_);
    if (named != mem_.place_names.end()) os << "We are in the " << named->second << ".";
    else os << "In what I call " << place_name(place_) << ". Nobody has told me its name.";
    return os.str();
  }
  if (question == "how are you") {
    os << "I feel " << feelings() << ". ";
    if (has_goal_) os << "I am " << intent_phrase(goal_, true) << ".";
    else os << "I am waiting.";
    for (const auto& p : promises_)
      os << " I owe " << (p.person == who ? "you" : mem_.name_of(p.person)) << " a visit: I said I would come back and ask again.";
  } else if (question == "what do you see") {
    std::vector<std::string> names;
    for (const auto& v : visible_) names.push_back(v.id == who ? (name == "someone" ? "you" : "you, " + name) : mem_.name_of(v.id));
    os << (names.empty() ? "I see nothing I know." : "I see " + join_words(names) + ".");
    for (const auto& v : visible_) {
      const auto& e = mem_.entity(v.id);
      if (e.person) continue;
      const std::string n = mem_.name_of(v.id);
      if (e.hurt_count > 0) os << " " << capitalized(n) << " hurt me" << (e.hurt_count == 1 ? " once" : "") << "; I keep away from it.";
      else if (e.specific_fear > 0.5f) os << " " << capitalized(n) << " is just like something that hurt me; I keep away from it.";
    }
  } else if (question == "what happened") {
    std::vector<std::string> bits;
    for (const auto& e : mem_.entities) {
      if (e.seen == 0 || e.person) continue;
      if (e.hurt_count > 0) bits.push_back(mem_.name_of(e.id) + " hurt me");
      else if (e.specific_fear > 0.5f) bits.push_back(mem_.name_of(e.id) + " is just like something that hurt me");
      else if (e.expected_wrong > 0) bits.push_back("I was wrong about " + mem_.name_of(e.id) + " (" + mem_.entity(e.id).last_surprise() + ")");
    }
    const Memory::TrackRecord tr = mem_.record_total(false);
    if (bits.empty()) os << "Nothing much. ";
    else os << capitalized(join_words(bits)) << ". ";
    if (tr.total() > 0) os << "What I expected of things has been right " << tr.right << " out of " << tr.total() << ".";
  } else if (question == "who am i") {
    if (name == "someone") os << "I do not know your name yet. ";
    else os << "You are " << name << ". ";
    const std::string about = say_about(who);
    os << (about.empty() ? "We have not had much to do with each other yet." : about);
  } else if (question == "are you sure") {
    int good = 0, bad = 0;
    for (const auto& x : mem_.experiences) {
      if (x.act != Act::Help || x.imagined) continue;
      if (x.reward > 0.f) good += x.count;
      else if (x.reward < -0.05f) bad += x.count;  // the ticks in between count for nothing
    }
    if (good + bad == 0) os << "I have never done this before, so no, I am not sure. I will tell you if I get stuck.";
    else if (bad == 0) os << "I have helped " << good << (good == 1 ? " time" : " times") << " before and it went well each time.";
    else os << "I have helped " << good << (good == 1 ? " time" : " times") << " before, and " << bad << (bad == 1 ? " time" : " times") << " it did not go well.";
    if (has_goal_ && goal_.target != kNoEntity && !mem_.entity(goal_.target).person) {
      const auto& e = mem_.entity(goal_.target);
      if (e.hurt_count > 0) os << " " << capitalized(mem_.name_of(goal_.target)) << " has hurt me before.";
      else if (e.touched > 0) os << " I have touched " << mem_.name_of(goal_.target) << " before and it was fine.";
      else os << " I have never touched " << mem_.name_of(goal_.target) << ".";
    }
  } else if (question == "how do you know") {
    // Where what she knows came from (iteration 8): lived, told, read, dreamt
    // or guessed. About the thing she is dealing with, else the nearest one.
    EntityId about = kNoEntity;
    if (has_goal_ && goal_.target != kNoEntity && !mem_.entity(goal_.target).person) about = goal_.target;
    if (about == kNoEntity) {
      float bd = 1e9f;
      for (const auto& v : visible_)
        if (!mem_.entity(v.id).person && v.distance < bd) {
          bd = v.distance;
          about = v.id;
        }
    }
    os << (about == kNoEntity ? "About what? I do not see anything I could tell you about." : provenance(about));
  } else if (question == "what do you believe") {
    // Said as belief, never as knowledge (iteration 9): it cannot be tried out.
    if (!has_worldview_) os << "I have not been given a belief, and none came to me at birth: I hold none yet.";
    else os << "I believe " << belief_.says << ". That is a belief, not something I know: I cannot try it out.";
  } else if (question == "what matters to you") {
    os << (has_worldview_ ? values_sentence(values_) : std::string("No belief has set my values yet: they all weigh alike."));
  } else if (question == "how do you live") {
    if (const Lifestyle* l = lifestyle()) {
      os << l->says;
      if (has_goal_ && !goal_focus_.empty() && goal_.target != kNoEntity)
        os << " Right now " << mem_.name_of(goal_.target) << " has my attention: " << goal_focus_ << ".";
    } else {
      os << "I have no lifestyle of my own: I live as I am.";
    }
  }
  std::string out = os.str();
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// What a person's "careful" or "safe" is about: the thing nearest the
// speaker (people talk about what is next to them), else the thing Tifa is
// heading for if it is a thing in view, else the thing nearest Tifa. People
// are never the subject of a claim.
EntityId Mind::claimed_thing(EntityId speaker, float sx, float sy) const {
  EntityId best = kNoEntity;
  float bd = 2.5f;
  for (const auto& v : visible_) {
    if (mem_.entity(v.id).person) continue;
    const float d = dist(sx, sy, v.x, v.y);
    if (d < bd) {
      bd = d;
      best = v.id;
    }
  }
  if (best != kNoEntity) return best;
  if (has_goal_ && goal_.target != kNoEntity && goal_.target != speaker && !mem_.entity(goal_.target).person && visible_of(goal_.target))
    return goal_.target;
  bd = 2.5f;
  for (const auto& v : visible_) {
    if (mem_.entity(v.id).person) continue;
    if (v.distance < bd) {
      bd = v.distance;
      best = v.id;
    }
  }
  return best;
}

float Mind::severity_of(const std::string& state) const {
  static const std::map<std::string, float> table = {
      {"frowning", 0.2f}, {"bored", 0.15f}, {"sad", 0.4f},  {"confused", 0.5f}, {"agitated", 0.6f},
      {"alone", 0.25f},   {"left out", 0.3f}, {"pushed around", 0.5f},
      {"asked", 0.7f},    {"hurt", 0.9f},   {"danger", 1.f}, {"unconscious", 1.f}};
  auto it = table.find(state);
  return it == table.end() ? 0.4f : it->second;
}

Need* Mind::find_need(EntityId person, const std::string& state) {
  for (auto& n : affect_.needs)
    if (n.person == person && n.state == state && n.status != NeedStatus::Resolved) return &n;
  return nullptr;
}

Need* Mind::active_need(EntityId person) {
  for (auto& n : affect_.needs)
    if (n.person == person && !n.request && n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined) return &n;
  for (auto& n : affect_.needs)
    if (n.person == person && !n.request && n.status == NeedStatus::Declined) return &n;
  return nullptr;
}

Need* Mind::request_of(EntityId person, const std::string& state) {
  for (auto& n : affect_.needs)
    if (n.person == person && n.request && n.state == state && n.status == NeedStatus::Accepted) return &n;
  return nullptr;
}

const Need* Mind::request_of(EntityId person, const std::string& state) const {
  for (const auto& n : affect_.needs)
    if (n.person == person && n.request && n.state == state && n.status == NeedStatus::Accepted) return &n;
  return nullptr;
}

const Need* Mind::active_need(EntityId person) const {
  for (const auto& n : affect_.needs)
    if (n.person == person && !n.request && n.status != NeedStatus::Resolved && n.status != NeedStatus::Declined) return &n;
  for (const auto& n : affect_.needs)
    if (n.person == person && !n.request && n.status == NeedStatus::Declined) return &n;
  return nullptr;
}

void Mind::add_request(EntityId person, const std::string& state, float severity) {
  // (Quest 26: a word of theirs to her ends her wait for someone she could not get to; how often it has come to
  // that with them stands.)
  if (person_be_.count(person) > 0) leave_be_until_.erase(person);
  // One request of a kind per person; a new one replaces the old. Being sent
  // away and being called cannot both stand.
  for (auto& n : affect_.needs)
    if (n.person == person && n.request && n.status == NeedStatus::Accepted) {
      n.status = NeedStatus::Resolved;
      superseded_.emplace_back(n.person, n.state);  // replaced by their new word: no credit for the old one
    }
  Need n;
  n.person = person;
  n.state = state;
  n.severity = severity;
  n.status = NeedStatus::Accepted;
  n.since = clock_;
  n.asked = true;
  n.request = true;
  affect_.needs.push_back(n);
  // A look at whoever asked, a moment, as at her name (iteration 14); what
  // she does about it is for the vote.
  called_by_ = person;
  called_at_ = clock_;
}

// ---------------------------------------------------------------- following until released, and calls (Quest 20)

bool Mind::follow_word_stands(EntityId person) const {
  // "Word stands" (22 November, the user): not caught in an untruth, and
  // never pushed her. With her faith a stranger starts trusted.
  if (person < 0 || person >= static_cast<EntityId>(mem_.entities.size()) || !mem_.entity(person).person) return false;
  const TrustRecord& t = mem_.entity(person).trust();
  return !t.word_set_aside && t.forced == 0;
}

bool Mind::is_call(const std::string& raw, const std::string& word) const {
  // Someone calling her: her name, or words that ask her to come. A stop, a
  // wait or a go away asks the opposite, with her name or without it.
  if (word == "stop" || word == "wait" || word == "go away") return false;
  return word == "come here" || word == "follow me" || word == "help" || says_her_name(raw);
}

bool Mind::call_walk() const {
  if (!has_novelty_ || !novelty_.call || novelty_.phase != 4 || !has_goal_ || goal_.act != Act::Explore || goal_.climb != 0 || goal_kind_ != kLookNew)
    return false;
  const float tx = novelty_.call_via ? novelty_.call_via_x : novelty_.x, ty = novelty_.call_via ? novelty_.call_via_y : novelty_.y;
  return dist(goal_.tx, goal_.ty, tx, ty) <= 0.5f;
}

// Going to see who called her (q35b, 22 November). On the headset she let
// all four calls of her first run go as "nobody there" when a walk of three
// seconds was over, five to fourteen metres short of the spot. The walk is
// hers till she is within kCallReach of it (goal_done), with no wall she
// knows of between; there, with eyes that see ahead only, a look round
// (left, behind, right, as on coming into a room, and a look at anyone
// caught from the corner of her eye) before she lets the words go. A walk
// that gets her no nearer in kCallStuckTicks, or that something stops, is
// tried another way, kCallTries in all; then she says she cannot get there,
// to whoever she takes it to be (someone she saw about there a moment
// before), and lets the words go. Someone in trouble, a danger or an
// emergency come first, as ever.
bool Mind::call_act(const Observation& obs, std::vector<Candidate>& cands, bool someone_needs_me, Intent& out) {
  const bool bumped = call_bumped_;  // (this tick's, or none)
  call_bumped_ = false;
  if (!calls_answered_ || !has_novelty_ || !novelty_.call || novelty_.phase < 3) return false;
  if (someone_needs_me || !emergencies_.empty()) return false;
  if (!cands.empty() && cands[0].intent.act == Act::Retreat && cands[0].score >= 0.02f) return false;
  Novelty& n = novelty_;
  const float d = dist(obs.x, obs.y, n.x, n.y);
  auto let_go = [&](const std::string& line) {
    calls_done_.insert(n.key);
    resolve_novelty(line, false);
    cands.erase(std::remove_if(cands.begin(), cands.end(), [](const Candidate& c) { return c.go_and_see; }), cands.end());
  };
  // Someone caught from the corner of her eye about the spot (with eyes that
  // make out only what they look at): a look, to make them out (four in all).
  if (obs.view.known && obs.view.fov < 360.f && n.glimpse_looks < 4)
    for (const auto& g : glimpses_)
      if (g.person && dist(g.x, g.y, n.x, n.y) <= kHearRange) {
        n.glimpse_looks++;
        n.glimpse_at = clock_;
        n.look_x = g.x;
        n.look_y = g.y;
        if (n.call_look_at >= 0) room_look_until_ = std::max(room_look_until_, clock_ + 1);  // (the look round waits for it)
        break;
      }
  // At the spot: near it, with no wall she knows of between (the spot is
  // not outside the room she is in, as far as she knows its walls), and
  // nothing seen standing in front of it.
  bool there = d <= kCallReach && !(in_view(obs, n.x, n.y) && hidden(obs, n.x, n.y));
  if (there)
    if (const Room* here = mem_.room(place_))
      if (here->has_x0 && here->has_x1 && here->has_y0 && here->has_y1)
        there = n.x > here->x0 - 0.3f && n.x < here->x1 + 0.3f && n.y > here->y0 - 0.3f && n.y < here->y1 + 0.3f;
  if (n.call_look_at < 0 && there) {
    if (n.phase == 3) n.phase = 4;  // (called from where she stands: nothing to walk to)
    if (!(obs.view.known && obs.view.fov < 360.f)) {
      let_go("went to see who called me: nobody there");  // eyes that see all round: nobody in sight is nobody there
      return false;
    }
    n.call_look_at = clock_;
    room_look_left_ = 3;
    room_look_head_ = std::atan2(obs.view.dy, obs.view.dx) * 57.29578f;
    room_look_until_ = -1;
    calls_looked_round_++;
    journal_.log(now_, "at the spot someone called me from, and nobody in sight: I look round for them");
  }
  if (n.call_look_at >= 0) {
    if ((room_look_left_ > 0 || clock_ < room_look_until_) && clock_ - n.call_look_at <= 20) {
      out = Intent{};
      out.act = Act::Wait;
      out.tx = n.x;
      out.ty = n.y;
      last_why_ = "looking round for who called me";
      return true;
    }
    let_go("went to see who called me, and looked round: nobody there");
    return false;
  }
  // Where the walk goes now: by a doorway first, or to the spot. A change of
  // it takes the walk under way and the options on offer with it.
  auto walk_to = [&](float x, float y) {
    const float ox = n.call_via ? n.call_via_x : n.x, oy = n.call_via ? n.call_via_y : n.y;
    for (auto& c : cands)
      if (c.intent.act == Act::Explore && dist(c.intent.tx, c.intent.ty, ox, oy) <= 0.5f) {
        c.intent.tx = x;
        c.intent.ty = y;
      }
    if (has_goal_ && call_walk()) {
      goal_.tx = x;
      goal_.ty = y;
    }
    n.call_best_at = -1;
  };
  if (n.call_via && dist(obs.x, obs.y, n.call_via_x, n.call_via_y) <= 0.8f) {
    // That way, and on to the spot (set off on here: the vote has it from the
    // next tick); a moment first, while the way she was stopped on is held.
    Intent on;
    on.act = Act::Explore;
    on.tx = n.x;
    on.ty = n.y;
    out = Intent{};
    if (reflex_forbids(on, false, collision_, clock_)) {
      out.act = Act::Wait;
      out.tx = n.x;
      out.ty = n.y;
      last_why_ = "a moment before I go on to where someone called me from";
      return true;
    }
    n.call_via = false;
    n.call_best_at = -1;
    out = on;
    last_why_ = "go and see who called me";
    return true;
  }
  // Another way there: by the doorway of her room nearest the spot, one not
  // tried yet, where she knows of one and the spot is not in this room as far
  // as she knows it; else a step to one side of the way there, then the other
  // (the body finds its own way round the walls, or not: the mind does not
  // know them).
  auto another_way = [&]() -> std::string {
    float vx = 0.f, vy = 0.f;
    std::string how;
    if (const Room* here = mem_.room(place_)) {
      const bool inside = here->has_x0 && here->has_x1 && here->has_y0 && here->has_y1 && n.x > here->x0 && n.x < here->x1 && n.y > here->y0 &&
                          n.y < here->y1;
      const Doorway* best = nullptr;
      float bd = 1e9f;
      int bi = -1;
      for (size_t di = 0; di < here->doors.size() && !inside; ++di) {
        const Doorway& dw = here->doors[di];
        const float mx = 0.5f * (dw.x0 + dw.x1), my = 0.5f * (dw.y0 + dw.y1);
        const float dd = dist(mx, my, n.x, n.y);
        if (dd < bd && !(n.call_doors >> std::min<size_t>(di, 31) & 1u)) {
          bd = dd;
          best = &dw;
          bi = static_cast<int>(di);
        }
      }
      if (best) {
        n.call_doors |= 1u << std::min(bi, 31);
        const float mx = 0.5f * (best->x0 + best->x1), my = 0.5f * (best->y0 + best->y1);
        float nx = -(best->y1 - best->y0), ny = best->x1 - best->x0;
        const float nl = std::max(1e-3f, std::hypot(nx, ny));
        nx /= nl;
        ny /= nl;
        const float side = (obs.x - mx) * nx + (obs.y - my) * ny >= 0.f ? 1.f : -1.f;
        vx = mx - side * nx * 1.5f;  // a step beyond it, on the far side from her
        vy = my - side * ny * 1.5f;
        how = fmt("I try by the doorway at (%.0f, %.0f)", lx(mx), my);
      }
    }
    // (Not the way the body was just stopped going: the reflex layer holds it.)
    auto open_way = [&](float x, float y) {
      const float hx = x - obs.x, hy = y - obs.y, hl = std::hypot(hx, hy);
      return hl < 0.3f || !way_blocked(collision_, clock_, obs.x, obs.y, hx / hl, hy / hl);
    };
    if (!how.empty() && !open_way(vx, vy)) how.clear();
    if (how.empty()) {
      const float ax = n.x - obs.x, ay = n.y - obs.y, al = std::max(1e-3f, std::hypot(ax, ay));
      const float first = n.call_tries % 2 == 1 ? 1.f : -1.f;
      const float ways[3][2] = {{-first * ay / al * 2.5f, first * ax / al * 2.5f}, {first * ay / al * 2.5f, -first * ax / al * 2.5f}, {-ax / al * 1.5f, -ay / al * 1.5f}};
      for (int k = 0; k < 3; ++k) {
        vx = obs.x + ways[k][0];
        vy = obs.y + ways[k][1];
        if (obs.extent.known) {
          vx = std::max(obs.extent.xmin + 0.5f, std::min(obs.extent.xmax - 0.5f, vx));
          vy = std::max(obs.extent.ymin + 0.5f, std::min(obs.extent.ymax - 0.5f, vy));
        }
        if (open_way(vx, vy)) break;
      }
      how = fmt("I try another way, by (%.0f, %.0f)", lx(vx), vy);
    }
    walk_to(vx, vy);
    n.call_via = true;
    n.call_via_x = vx;
    n.call_via_y = vy;
    n.call_best_at = clock_;
    n.call_best = dist(obs.x, obs.y, vx, vy);
    spark(kFrustration, 0.1f);
    return how;
  };
  // No way there from here: she says so, to whoever she takes it to be
  // (someone she saw about there a moment before), and lets the words go.
  auto cannot = [&]() {
    EntityId guess = kNoEntity;
    float gd = kHearRange;
    for (const auto& e : mem_.entities) {
      if (!e.person || e.seen == 0 || now_ - e.last_seen > 100 || visible_of(e.id)) continue;
      const float dd = dist(e.lx, e.ly, n.x, n.y);
      if (dd < gd) {
        gd = dd;
        guess = e.id;
      }
    }
    const std::string name = guess != kNoEntity ? mem_.name_of(guess) : std::string();
    out = Intent{};
    out.act = Act::Say;
    out.target = guess;
    out.tx = n.x;
    out.ty = n.y;
    out.loud = true;
    out.text = name.empty() || name == "someone" ? std::string("I cannot get to you from here.") : name + ", I cannot get to you from here.";
    calls_cannot_++;
    spark(kFrustration, 0.15f);
    journal_.log(now_, "said " + (name.empty() ? std::string("aloud") : "to " + name) + ": \"" + out.text + "\"");
    calls_unreached_.insert(n.key);
    resolve_novelty(std::to_string(kCallTries) + " tries and I am no nearer to where someone called me from: I cannot get there from here, and I said so", false);
    last_why_ = "telling whoever called me that I cannot get to them";
  };
  // Setting off the other way this tick (the vote has it from the next: a
  // move the body was just stopped on is not on offer to it this tick).
  auto set_off = [&]() {
    out = Intent{};
    out.act = Act::Explore;
    out.tx = n.call_via_x;
    out.ty = n.call_via_y;
    last_why_ = "go and see who called me, another way";
  };
  // Stopped by something on her way: a try.
  if (bumped) {
    if (n.phase == 4 && ++n.call_tries < kCallTries) {
      journal_.log(now_, fmt("something stopped me on my way to over by (%.0f, %.0f), where someone called me from: ", lx(n.x), n.y) + another_way());
      set_off();
      return true;
    }
    if (n.phase == 4) {
      cannot();
      return true;
    }
  }
  if (n.phase != 4 || !call_walk()) return false;  // (on her way or not is the vote's)
  const float dt = n.call_via ? dist(obs.x, obs.y, n.call_via_x, n.call_via_y) : d;
  if (n.call_best_at < 0 || n.call_best_at < goal_since_ || dt < n.call_best - 0.5f) {
    n.call_best = dt;
    n.call_best_at = clock_;
    return false;
  }
  if (clock_ - n.call_best_at <= kCallStuckTicks) return false;
  n.call_best = dt;
  n.call_best_at = clock_;
  if (++n.call_tries < kCallTries) {
    journal_.log(now_, fmt("I am getting no nearer to over by (%.0f, %.0f), where someone called me from: ", lx(n.x), n.y) + another_way());
    set_off();
    return true;
  }
  cannot();
  return true;
}

void Mind::end_follow(const std::string& line, int why) {
  if (follow_.who == kNoEntity) return;
  if (!line.empty()) journal_.log(now_, line);
  for (auto& n : affect_.needs)
    if (n.person == follow_.who && n.request && n.state == "follow" && n.status == NeedStatus::Accepted) {
      n.status = NeedStatus::Resolved;
      superseded_.emplace_back(n.person, n.state);  // let go by their word, by losing them or by her battery: worth nothing either way
    }
  if (why == 0) follows_released_++;
  else if (why == 1) follows_lost_++;
  follow_ = Follow{};
  follow_gaze_ = false;
}

bool Mind::follow_act(const Observation& obs, const std::vector<Candidate>& cands, bool someone_needs_me, Intent& out) {
  // A follow from her memory (saved while she followed someone): held again.
  if (follow_.who == kNoEntity) {
    for (const auto& n : affect_.needs) {
      if (!n.request || n.state != "follow" || n.status != NeedStatus::Accepted || !follow_word_stands(n.person)) continue;
      follow_ = Follow{};
      follow_.who = n.person;
      follow_.since = n.since;
      follow_.seen_at = clock_;
      follow_.x = mem_.entity(n.person).lx;
      follow_.y = mem_.entity(n.person).ly;
      journal_.log(now_, "I was following " + mem_.name_of(n.person) + ": I keep to it, and look for them");
      break;
    }
    if (follow_.who == kNoEntity) return false;
  }
  if (!request_of(follow_.who, "follow")) {  // ended some other way
    follow_ = Follow{};
    return false;
  }
  const EntityId who = follow_.who;
  const std::string name = mem_.name_of(who);
  const Visible* v = visible_of(who);
  if (v) {
    // Which way they are going: from her own sightings of them, a tick or
    // three apart, smoothed (the eyes' jitter is a few centimetres).
    const Tick dt = clock_ - follow_.seen_at;
    if (dt >= 1 && dt <= 3) {
      const float ix = (v->x - follow_.x) / static_cast<float>(dt), iy = (v->y - follow_.y) / static_cast<float>(dt);
      follow_.vx = 0.6f * follow_.vx + 0.4f * ix;
      follow_.vy = 0.6f * follow_.vy + 0.4f * iy;
    }
    if (follow_.out_said) journal_.log(now_, "there is " + name + " again: I keep up with them");
    follow_.out_said = false;
    follow_.called = false;
    follow_.doors_tried = 0;
    follow_.look_step = 0;
    follow_.ahead = 0.f;
    follow_.seen_at = clock_;
    follow_.x = v->x;
    follow_.y = v->y;
  } else if (clock_ - follow_.seen_at > kFollowLostTicks) {
    end_follow("I have lost " + name + ": I let the follow go", 1);
    return false;
  }
  // Her battery comes first: tired, she says so and lets the follow go (she
  // will be asleep on her dock a while).
  if (affect_.tired > 0.f) {
    to_say_.push_back(PendingSay{who, "", "My battery is low. I have to go and charge."});
    end_follow("tired: I tell " + name + " I have to go and charge, and let the follow go", 2);
    return false;
  }
  // Someone in trouble (a need, the rescue order, a danger to someone), or a
  // thing she should keep away from: the vote, as ever. The follow stands,
  // and the time she cannot see them counts as ever.
  const bool trouble = someone_needs_me || focus_ != kNoEntity || !emergencies_.empty();
  const bool danger = !cands.empty() && cands[0].intent.act == Act::Retreat && cands[0].kind != kRequest && cands[0].score >= 0.02f;
  if (trouble || danger) {
    if (!follow_.yield_said) {
      follow_.yield_said = true;
      const EntityId from = danger ? cands[0].intent.target : kNoEntity;
      journal_.log(now_, "following " + name + " can wait: " +
                             (trouble ? std::string("someone needs me") : "I keep away from " + (from != kNoEntity ? mem_.name_of(from) : std::string("something"))));
    }
    return false;
  }
  follow_.yield_said = false;
  out = Intent{};
  if (v) {
    out.target = who;
    out.tx = v->x;
    out.ty = v->y;
    if (v->distance > kFollowGap) {
      out.act = Act::Approach;
      out.stop_at = kFollowNear;
      last_why_ = "keeping up with " + name + ", as they asked";
    } else {
      out.act = Act::Wait;
      last_why_ = "with " + name + ", as they asked";
    }
    follow_gx_ = v->x;
    follow_gy_ = v->y;
    follow_gid_ = who;
  } else {
    // Out of her sight. Her eyes go first to where they should be by now,
    // had they kept on their way, and to anyone caught from the corner of
    // her eye, to see whether it is them; meanwhile she goes to where she
    // last saw (or heard) them, from where she can see on round whatever
    // hid them; there, a look about, the way they were going first, then on
    // round her; a round of looks done, on a few steps their way, and again.
    const float sp_raw = std::hypot(follow_.vx, follow_.vy);
    const float sp = sp_raw >= kFollowMoving ? sp_raw : 0.f;  // below it, standing (the eyes' jitter)
    if (!follow_.out_said && clock_ - follow_.seen_at >= 3) {  // (a tick or two out of the eyes' view is not worth a line)
      follow_.out_said = true;
      journal_.log(now_, name + " is out of my sight: I go where I last saw them");
    }
    float px = follow_.x, py = follow_.y;  // where they should be by now
    if (sp > 0.05f) {
      const float ahead = std::min(4.f, sp * static_cast<float>(clock_ - follow_.seen_at));
      px += follow_.vx / sp * ahead;
      py += follow_.vy / sp * ahead;
    }
    const Glimpse* gl = nullptr;
    for (const auto& g : glimpses_)
      if (g.person && (!gl || dist(g.x, g.y, px, py) < dist(gl->x, gl->y, px, py))) gl = &g;
    // A round of looks there and not in sight: on a little further their way;
    // their way not known, through the doorway of this room nearest where she
    // last saw them (people go out of sight by doorways), one not yet tried.
    if (follow_.look_step >= 4 && clock_ >= follow_.look_until) {
      if (sp > 0.05f) {
        follow_.look_step = 0;
        follow_.ahead += 3.f;
      } else if (const Room* here = mem_.room(place_)) {
        const Doorway* best = nullptr;
        float bd = 6.f;
        int bi = -1;
        for (size_t di = 0; di < here->doors.size(); ++di) {
          const Doorway& dw = here->doors[di];
          const float mx = 0.5f * (dw.x0 + dw.x1), my = 0.5f * (dw.y0 + dw.y1);
          const float d = dist(mx, my, follow_.x, follow_.y);
          if (d < bd && !(follow_.doors_tried >> std::min<size_t>(di, 31) & 1u)) {
            bd = d;
            best = &dw;
            bi = static_cast<int>(di);
          }
        }
        if (best) {
          follow_.doors_tried |= 1u << std::min(bi, 31);
          const float mx = 0.5f * (best->x0 + best->x1), my = 0.5f * (best->y0 + best->y1);
          float nx = -(best->y1 - best->y0), ny = best->x1 - best->x0;
          const float nl = std::max(1e-3f, std::hypot(nx, ny));
          nx /= nl;
          ny /= nl;
          const float side = (obs.x - mx) * nx + (obs.y - my) * ny >= 0.f ? 1.f : -1.f;
          follow_.x = mx - side * nx * 1.5f;  // a step beyond it, on the far side from her
          follow_.y = my - side * ny * 1.5f;
          follow_.look_step = 0;
          journal_.log(now_, "no sign of " + name + fmt(" here: I look through the doorway by (%.0f, %.0f)", lx(mx), my));
        }
      }
    }
    float gx = follow_.x, gy = follow_.y;
    if (sp > 0.05f) {
      gx += follow_.vx / sp * follow_.ahead;
      gy += follow_.vy / sp * follow_.ahead;
    }
    if (obs.extent.known) {
      gx = std::max(obs.extent.xmin + 0.5f, std::min(obs.extent.xmax - 0.5f, gx));
      gy = std::max(obs.extent.ymin + 0.5f, std::min(obs.extent.ymax - 0.5f, gy));
    }
    // Out of sight a while: she calls to them, once each time (whoever leads
    // her can answer, and their voice tells her where they are).
    if (!follow_.called && clock_ - follow_.seen_at >= kFollowCallTicks) {
      follow_.called = true;
      to_say_.push_back(PendingSay{who, "", name + ", where are you?"});
      journal_.log(now_, "I cannot see " + name + ": I call to them");
    }
    const bool fresh = clock_ - follow_.seen_at <= 2 && follow_.look_step == 0 && dist(obs.x, obs.y, px, py) > 0.5f;
    if (gl || fresh) {
      // A look where they should be, or at someone caught from the corner
      // of her eye; on her way to where she last saw them, if she is not there.
      out.act = dist(obs.x, obs.y, gx, gy) > 0.3f ? Act::Explore : Act::Wait;
      out.tx = out.act == Act::Explore ? gx : (gl ? gl->x : px);
      out.ty = out.act == Act::Explore ? gy : (gl ? gl->y : py);
      follow_gx_ = gl ? gl->x : px;
      follow_gy_ = gl ? gl->y : py;
      last_why_ = gl ? "a look at someone I just caught sight of: is it " + name + "?" : "looking for " + name + " where they should be by now";
    } else if (follow_.look_step == 0 && dist(obs.x, obs.y, gx, gy) > 0.3f) {
      out.act = Act::Explore;
      out.tx = gx;
      out.ty = gy;
      follow_gx_ = px;
      follow_gy_ = py;
      last_why_ = "going where " + name + " went, to keep up with them";
    } else {
      if (follow_.look_step == 0 || clock_ >= follow_.look_until) {
        static const float kTurns[4] = {0.f, 90.f, 180.f, 270.f};
        if (follow_.look_step % 4 == 0)  // a round starts from the way they were going, else from where her head faces
          follow_.look_base = sp > 0.05f ? std::atan2(follow_.vy, follow_.vx) : (obs.view.known ? std::atan2(obs.view.dy, obs.view.dx) : 0.f);
        const float a = follow_.look_base + kTurns[follow_.look_step % 4] / 57.29578f;
        follow_.look_x = obs.x + 3.f * std::cos(a);
        follow_.look_y = obs.y + 3.f * std::sin(a);
        follow_.look_until = clock_ + kLookAboutHold + 1;
        follow_.look_step++;
      }
      out.act = Act::Wait;
      out.tx = follow_.look_x;
      out.ty = follow_.look_y;
      follow_gx_ = follow_.look_x;
      follow_gy_ = follow_.look_y;
      last_why_ = "looking about for " + name + ", whom I am following";
    }
    follow_gid_ = kNoEntity;
  }
  follow_gaze_ = true;
  return true;
}

// ---------------------------------------------------------------- places from what she sees (iteration 14)

// ---------------------------------------------------------------- rooms by their corners (iteration 16)

PlaceId Mind::new_room(const Observation& obs) {
  PlaceId fresh = 0;
  for (const auto& kv : mem_.places) fresh = std::max(fresh, kv.first + 1);
  for (const auto& r : mem_.rooms) fresh = std::max(fresh, r.place + 1);
  // A body that knows its places (16.1): its name for a place she has no
  // room for yet is the room's name, so the body's places and her rooms
  // stay one numbering where they can.
  if (obs.place_known && obs.place >= 0 && mem_.room(obs.place) == nullptr && !mem_.places.count(obs.place)) fresh = obs.place;
  Room r;
  r.place = fresh;
  r.floor = floor_;
  mem_.rooms.push_back(r);
  mem_.places[fresh];
  new_places_++;
  journal_.log(now_, "a room I have not been in: I call it " + place_name(fresh));
  if (known_rooms_) {  // Quest 18: open to being known again by its things, on coming in
    fresh_room_ = fresh;
    fresh_room_at_ = clock_;
    fresh_seen_.clear();
  }
  return fresh;
}

PlaceId Mind::room_place(const Observation& obs) {
  // The room she stands in, by the rooms she knows: the one she was in
  // while its known walls still hold her; outside one of them, whichever
  // room holds her (the best known first); none, a new room.
  // Every place she knows is a room (16.1): the body's places from before
  // the eyes showed her a corner, and the places of a memory saved before
  // rooms were kept, each a room with no wall known yet. (Before this, the
  // first corner started her rooms afresh and the body's places with their
  // things were left behind: the same things noted twice, "expecting 0
  // things" in a room she knew.)
  for (const auto& kv : mem_.places)
    if (mem_.room(kv.first) == nullptr) {
      Room r;
      r.place = kv.first;
      r.floor = floor_;
      mem_.rooms.push_back(r);
    }
  if (mem_.rooms.empty()) {
    Room r;
    r.place = obs.place_known ? obs.place : place_;
    r.floor = floor_;
    mem_.rooms.push_back(r);
    mem_.places[r.place];
    return r.place;
  }
  const PlaceId cur = place_;
  // Up or down the stairs (Quest 4, floors): the room on this floor that
  // holds her, the best known first; a room she knows by its things; else a
  // room she has not been in.
  if (floor_arrived_) {
    floor_arrived_ = false;
    room_trail_.clear();  // Quest 8: the way back is on the floor she left
    entry_known_ = false;
    PlaceId next = -1;
    int best_score = -1;
    for (const auto& r : mem_.rooms) {
      if (r.floor != floor_ || !r.holds(obs.x, obs.y, 0.15f)) continue;
      const int score = 2 * r.edges() + (r.last_in >= 0 ? 1 : 0);
      if (score > best_score) {
        next = r.place;
        best_score = score;
      }
    }
    if (next < 0) next = room_by_its_things(obs, cur);
    if (next < 0) next = new_room(obs);
    edge_conflicts_ = 0;
    return next;
  }
  Room* here = mem_.room(cur);
  if (here == nullptr) {  // a place she is in without a record of it
    Room r;
    r.place = cur;
    r.floor = floor_;
    mem_.rooms.push_back(r);
    here = &mem_.rooms.back();
  }
  // The wall she came through is the next room's wall too: its edge on her
  // side, and the doorway in it, are known from the room she has left.
  auto carry_over = [&](PlaceId from_place, PlaceId next, bool doors_too) {
    Room* from = mem_.room(from_place);
    Room* to = mem_.room(next);
    if (from == nullptr || to == nullptr) return;
    if (from->has_x1 && obs.x > from->x1 && !to->has_x0) {
      to->x0 = from->x1;
      to->has_x0 = true;
    }
    if (from->has_x0 && obs.x < from->x0 && !to->has_x1) {
      to->x1 = from->x0;
      to->has_x1 = true;
    }
    if (from->has_y1 && obs.y > from->y1 && !to->has_y0) {
      to->y0 = from->y1;
      to->has_y0 = true;
    }
    if (from->has_y0 && obs.y < from->y0 && !to->has_y1) {
      to->y1 = from->y0;
      to->has_y1 = true;
    }
    for (const auto& d : from->doors) {
      if (!doors_too) break;  // through a doorway: that one is carried over by itself
      if (dist(0.5f * (d.x0 + d.x1), 0.5f * (d.y0 + d.y1), obs.x, obs.y) > 2.5f) continue;
      bool have = false;
      for (const auto& k : to->doors) have = have || dist(0.5f * (k.x0 + k.x1), 0.5f * (k.y0 + k.y1), 0.5f * (d.x0 + d.x1), 0.5f * (d.y0 + d.y1)) < 0.5f;
      if (!have) to->doors.push_back(d);
    }
  };
  // Through a doorway (Quest 4, the bigger world): her way since she came
  // into this room has gone through one of its doorways (one she has seen,
  // or one she sees now for the first time) an odd number of times, and she
  // is a step past it: she is in the room beyond it, whatever its walls say
  // (a room that goes round corners cannot tell her by its walls).
  if (here != nullptr && !trail_.empty()) {
    auto times_through = [&](const Doorway& d) {
      const float ux = d.x1 - d.x0, uy = d.y1 - d.y0, ul = std::sqrt(ux * ux + uy * uy);
      if (ul < 0.3f) return 0;
      const float ex = 0.2f * ux / ul, ey = 0.2f * uy / ul;  // the eyes' wobble on its edges
      int times = 0;
      for (size_t k = 0; k + 1 < trail_.size(); ++k)
        times += segments_cross(trail_[k].first, trail_[k].second, trail_[k + 1].first, trail_[k + 1].second, d.x0 - ex, d.y0 - ey, d.x1 + ex, d.y1 + ey) ? 1 : 0;
      times += segments_cross(trail_.back().first, trail_.back().second, obs.x, obs.y, d.x0 - ex, d.y0 - ey, d.x1 + ex, d.y1 + ey) ? 1 : 0;
      return times;
    };
    auto a_step_past = [&](const Doorway& d) {  // not standing in it
      const float ux = d.x1 - d.x0, uy = d.y1 - d.y0, ul = std::sqrt(ux * ux + uy * uy);
      return ul >= 0.3f && std::fabs((obs.x - d.x0) * uy - (obs.y - d.y0) * ux) / ul >= 0.25f;
    };
    int crossed = -1;
    for (size_t k = 0; k < here->doors.size() && crossed < 0; ++k)
      if (times_through(here->doors[k]) % 2 == 1 && a_step_past(here->doors[k])) crossed = static_cast<int>(k);
    if (crossed < 0)
      for (const auto& d : obs.doorways) {
        bool known = false;
        for (const auto& k : here->doors) known = known || dist(0.5f * (k.x0 + k.x1), 0.5f * (k.y0 + k.y1), 0.5f * (d.x0 + d.x1), 0.5f * (d.y0 + d.y1)) < 0.5f;
        if (known || beyond_a_doorway(obs, d) || inside_plain_room(*here, d, 1.f) || times_through(d) % 2 == 0 || !a_step_past(d)) continue;  // Quest 8: not one well inside the room's walls
        here->doors.push_back(d);
        crossed = static_cast<int>(here->doors.size() - 1);
        journal_.log(now_, fmt("I came through a doorway by (%.0f, %.0f) without seeing it: I am not in ", lx(0.5f * (d.x0 + d.x1)), 0.5f * (d.y0 + d.y1)) + place_name(cur) + " any more");
        break;
      }
    if (crossed >= 0) {
      const Doorway through = here->doors[static_cast<size_t>(crossed)];
      PlaceId next = here->beyond(static_cast<size_t>(crossed));
      if (next == cur || (next >= 0 && mem_.room(next) == nullptr)) next = -1;
      // Quest 18 (the user, 16 November: "Add the doorway rule first"): a
      // doorway is between two rooms; another room of hers that has this
      // doorway, lying on the side she has stepped to, is the room beyond.
      if (next < 0 && known_rooms_) next = room_beyond_doorway(obs, through, cur);
      if (next < 0) {
        // Not been through it: the room beyond by its walls, if one she
        // knows holds her (not one that goes round corners: its walls hold
        // more than it is); else a room she has not been in.
        int best_score = -1;
        for (const auto& r : mem_.rooms) {
          if (r.place == cur || r.irregular || !r.holds(obs.x, obs.y, 0.15f)) continue;
          const int score = 2 * r.edges() + (obs.place_known && r.place == obs.place ? 1 : 0);
          if (score > best_score) {
            next = r.place;
            best_score = score;
          }
        }
      }
      if (next < 0) next = room_by_its_things(obs, cur);  // a room she knows, by the things she sees where she left them
      if (next < 0) next = new_room(obs);
      carry_over(cur, next, false);
      if (Room* from = mem_.room(cur)) link_door(*from, static_cast<size_t>(crossed), next);
      if (Room* to = mem_.room(next)) {
        size_t k = 0;
        for (; k < to->doors.size(); ++k)
          if (dist(0.5f * (to->doors[k].x0 + to->doors[k].x1), 0.5f * (to->doors[k].y0 + to->doors[k].y1), 0.5f * (through.x0 + through.x1),
                   0.5f * (through.y0 + through.y1)) < 0.5f)
            break;
        if (k == to->doors.size()) to->doors.push_back(through);
        link_door(*to, k, cur);
      }
      doorways_crossed_++;
      edge_conflicts_ = 0;
      came_by_door_at_ = clock_;
      // Quest 8: the way back. Going back to the room she came from takes
      // it off the trail; going on puts this one on it.
      if (!room_trail_.empty() && room_trail_.back() == next) room_trail_.pop_back();
      else room_trail_.push_back(cur);
      entry_known_ = true;
      entry_door_ = through;
      journal_.log(now_, fmt("into the next room by the doorway at (%.0f, %.0f): ", lx(0.5f * (through.x0 + through.x1)), 0.5f * (through.y0 + through.y1)) + place_name(cur) + " behind me");
      return next;
    }
  }
  // A room that goes round corners (Quest 4) is left by a doorway only: its
  // edges are how far it reaches, and they reach round other rooms too.
  if (here != nullptr && here->irregular && !(obs.place_known && obs.place >= 0 && obs.place != cur)) return cur;
  // She is where she was while its known walls hold her. A room with no
  // wall known holds her only for want of better (16.1): a body that names
  // another place is better.
  const bool body_says_other = obs.place_known && obs.place >= 0 && obs.place != cur;
  if (edge_conflicts_ < 3 && here->holds(obs.x, obs.y, 0.15f) && !(body_says_other && here->edges() == 0)) return cur;
  // Which other room holds her: the one with the most walls known, and
  // among those alike (16.1) the one the body names, if it names one.
  PlaceId best = -1;
  int best_score = -1;
  for (const auto& r : mem_.rooms) {
    if (r.place == cur || !r.holds(obs.x, obs.y, 0.15f)) continue;
    const int score = 2 * r.edges() + (obs.place_known && r.place == obs.place ? 1 : 0);
    if (score > best_score) {
      best = r.place;
      best_score = score;
    }
  }
  // Out past the edges of a room she came into by a doorway a moment ago,
  // no room she knows there, and no doorway since (Quest 4): rooms change
  // at doorways, so it is this room going on round a corner, beyond what
  // she saw of it from the doorway. (A doorway she went through unseen is
  // still told when she sees it.)
  if (best < 0 && edge_conflicts_ < 3 && here != nullptr && !body_says_other && clock_ - came_by_door_at_ <= 60) {
    here->irregular = true;
    if (here->has_x0) here->x0 = std::min(here->x0, obs.x - 0.5f);
    if (here->has_x1) here->x1 = std::max(here->x1, obs.x + 0.5f);
    if (here->has_y0) here->y0 = std::min(here->y0, obs.y - 0.5f);
    if (here->has_y1) here->y1 = std::max(here->y1, obs.y + 0.5f);
    journal_.log(now_, place_name(cur) + fmt(" goes on further than I saw from its doorway, round a corner by (%.0f, %.0f): it is no plain box", lx(obs.x), obs.y));
    return cur;
  }
  if (edge_conflicts_ >= 3) {
    // Walls seen where this room's walls are not, three times: she is not
    // in the room she thought (she crossed a doorway without seeing it).
    edge_conflicts_ = 0;
    journal_.log(now_, "the walls here are not " + place_name(cur) + "'s: I am somewhere else");
  }
  const PlaceId next = best >= 0 ? best : new_room(obs);
  carry_over(cur, next, true);
  entry_known_ = false;  // Quest 8: not by a doorway she knows
  return next;
}

PlaceId Mind::room_beyond_doorway(const Observation& obs, const Doorway& d, PlaceId cur) const {
  const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
  const float ux = d.x1 - d.x0, uy = d.y1 - d.y0;
  auto side = [&](float px, float py) { return ux * (py - d.y0) - uy * (px - d.x0); };
  const float mine = side(obs.x, obs.y);
  if (std::fabs(mine) < 1e-3f) return -1;
  PlaceId best = -1;
  size_t best_things = 0;
  int best_edges = -1;
  for (const auto& r : mem_.rooms) {
    if (r.place == cur || r.floor != floor_) continue;
    bool has = false;
    for (const auto& k : r.doors) has = has || dist(0.5f * (k.x0 + k.x1), 0.5f * (k.y0 + k.y1), mx, my) < 0.75f;
    if (!has) continue;
    // The side of the doorway it lies on: its things, nearly all of them (a
    // room that goes round a corner can lie on both sides of a doorway of
    // another room), else the middle of its walls.
    size_t n = 0, here_side = 0;
    auto it = mem_.places.find(r.place);
    if (it != mem_.places.end())
      for (const auto& e : it->second)
        if (!e.elsewhere) {
          ++n;
          if (side(e.x, e.y) * mine > 0.f) ++here_side;
        }
    if (n == 0) {
      if (!r.known() || side(0.5f * (r.x0 + r.x1), 0.5f * (r.y0 + r.y1)) * mine <= 0.f) continue;
    } else if (5 * here_side < 4 * n) {
      continue;  // not nearly all on the side she stepped to
    }
    if (n > best_things || (n == best_things && r.edges() > best_edges)) {
      best = r.place;
      best_things = n;
      best_edges = r.edges();
    }
  }
  return best;
}

PlaceId Mind::room_by_its_things(const Observation& obs, PlaceId not_this) {
  // Quest 4: a room she knows, other than not_this, two or more of whose
  // stay-put things she sees at their spots now (as iteration 14 knew a
  // place by its anchors); the one with the most; -1 if none.
  PlaceId best = -1;
  int best_n = 1;
  for (const auto& kv : mem_.places) {
    if (kv.first == not_this) continue;
    int n = 0;
    for (const auto& entry : kv.second) {
      const auto& e = mem_.tag(entry.id);  // the tag alone: no reading from disk (Quest 6)
      if (e.person || e.stay_put < kAnchorStayPut || e.seen < 3 || entry.elsewhere) continue;
      const QualitySet st = e.stable();
      for (const auto& sg : obs.sightings) {
        if (dist(entry.x, entry.y, sg.x, sg.y) >= 1.f) continue;
        std::vector<Quality> any;
        for (const auto& q : sg.qualities)
          if (q.confidence >= kGlimpsed) any.push_back(q);
        if (set_similarity(mem_.qs, st, make_set(mem_.qs, any, kSkipKeys)) < 0.6f) continue;
        n++;
        break;
      }
    }
    if (n > best_n) {
      best_n = n;
      best = kv.first;
    }
  }
  return best;
}

bool Mind::beyond_a_doorway(const Observation& obs, const Doorway& d) const {
  // Seen through another doorway in view, or one of this room's (Quest 4).
  const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
  auto through = [&](const Doorway& k) {
    if (dist(0.5f * (k.x0 + k.x1), 0.5f * (k.y0 + k.y1), mx, my) < 0.5f) return false;  // itself
    return segments_cross(obs.x, obs.y, mx, my, k.x0, k.y0, k.x1, k.y1);
  };
  for (const auto& k : obs.doorways)
    if (through(k)) return true;
  if (const Room* r = mem_.room(place_))
    for (const auto& k : r->doors)
      if (through(k)) return true;
  return false;
}

void Mind::link_door(Room& r, size_t door, PlaceId to) {
  if (r.door_to.size() < r.doors.size()) r.door_to.resize(r.doors.size(), -1);
  if (door < r.door_to.size()) r.door_to[door] = to;
}

bool Mind::unknown_thing_here(const Observation& obs, float avoid_th) const {
  // The exploring rule's first place (Quest 4): something on her list in
  // this room, put off for when she is free; or a thing in view, in this
  // room, she has neither been up close to nor handled (not one she fears,
  // or leaves be, or the dock).
  (void)obs;
  const Room* here = mem_.room(place_);
  for (const auto& L : later_) {
    if (here != nullptr && here->irregular) {
      // Its edges reach round other rooms: by what the item is instead.
      if (L.key.compare(0, 5, "door ") == 0) continue;  // seen through a doorway: another room's
      if (L.thing != kNoEntity) {
        if (mem_.entity(L.thing).last_place == place_) return true;
        continue;
      }
    }
    if (here != nullptr && here->holds(L.x, L.y, 0.f)) return true;
  }
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    if (e.person || v.id == mem_.dock || e.close_looks > 0 || e.touched > 0 || e.verified_not) continue;
    if (e.specific_fear > avoid_th || leaving_be(v.id) || e.last_place != place_) continue;
    if (rooms_mode_ && noted(v.id) && !later_has_come_) continue;  // Quest 11: noted for later
    return true;
  }
  // Quest 7 (the user's rule): a thing of this room she has only seen from
  // afar, in view or not, is looked at up close before the doorways.
  if (rooms_mode_)
    for (const auto& e : mem_.entities)
      if (e.last_place == place_ && thing_to_look_at(e)) return true;
  return false;
}

void Mind::perimeter(const Observation& obs) {
  // The perimeter rule (the user's, 2 November): "if she is in a big room
  // that seems to be broken on the perimeter, then something is unobservable
  // in the room and she makes adjustment to explore that area when and if
  // she gets to it ... and what is found goes into the database for that
  // room." Broken: in the eyes' scan, a surface that ends with what shows
  // past it much further off, and no doorway's edge and no thing she sees
  // or knows of there to account for it (a wall that stops, the corner a
  // room goes round, a pillar). What is behind it is a part of this room
  // she has not seen: noted under the room as more to see, round the edge;
  // settled when she has it in clear view or stands there.
  Room* r = mem_.room(place_);
  if (r == nullptr) return;
  // (Quest 8: with the wall runs reported, the baseboard rule notes the parts
  // out of sight from where the walls end; this rule's noting rests.)
  if (obs.scan.known() && obs.scan.depth.size() >= 2 && obs.walls.empty()) {
    const int n = static_cast<int>(obs.scan.depth.size());
    const float per = obs.scan.fov / static_cast<float>(n);
    auto dir = [&](int i, float& dx, float& dy) {
      const float a = (0.5f * obs.scan.fov - (static_cast<float>(i) + 0.5f) * per) / 57.29578f;  // to the left of where she faces
      dx = obs.scan.dx * std::cos(a) - obs.scan.dy * std::sin(a);
      dy = obs.scan.dx * std::sin(a) + obs.scan.dy * std::cos(a);
    };
    auto near_door_end = [&](float x, float y) {
      for (const auto& d : r->doors)
        if (dist(x, y, d.x0, d.y0) < 0.7f || dist(x, y, d.x1, d.y1) < 0.7f) return true;
      for (const auto& d : obs.doorways)
        if (dist(x, y, d.x0, d.y0) < 0.7f || dist(x, y, d.x1, d.y1) < 0.7f) return true;
      return false;
    };
    auto through_door = [&](float x, float y) {
      for (const auto& d : r->doors)
        if (segments_cross(obs.x, obs.y, x, y, d.x0, d.y0, d.x1, d.y1)) return true;
      for (const auto& d : obs.doorways)
        if (segments_cross(obs.x, obs.y, x, y, d.x0, d.y0, d.x1, d.y1)) return true;
      return false;
    };
    // A thing she sees or knows of right there (its middle within its size
    // and a margin; a thing cut by the view's edge, or seen from a new side,
    // is placed loosely): its edge, not the room's.
    auto by_a_thing = [&](float x, float y) {
      for (const auto& sg : obs.sightings) {
        float size = 0.5f;
        for (const auto& q : sg.qualities)
          if (q.key == "size" && q.numeric) size = std::max(size, q.num);
        if (dist(x, y, sg.x, sg.y) <= size + 0.8f) return true;
      }
      for (const auto& entry : mem_.places[place_])
        if (dist(x, y, entry.x, entry.y) <= std::max(0.5f, size_on_record(mem_, mem_.entity(entry.id))) + 0.8f) return true;
      return false;
    };
    // A stretch of wall: the surface the edge belongs to runs straight for a
    // metre and more before it ends (a thing's side is short or round).
    auto wall_run = [&](int edge, int away) {
      float ex, ey;
      dir(edge, ex, ey);
      const float d0 = obs.scan.depth[static_cast<size_t>(edge)];
      const float x0 = obs.x + ex * d0, y0 = obs.y + ey * d0;
      float lx = 0.f, ly = 0.f, run = 0.f;
      for (int k = edge + away, steps = 0; k >= 0 && k < n && steps < 60; k += away, ++steps) {
        float kx, ky;
        dir(k, kx, ky);
        const float dk = obs.scan.depth[static_cast<size_t>(k)];
        const float px = obs.x + kx * dk, py = obs.y + ky * dk;
        const float step = dist(px, py, x0, y0);
        if (std::fabs(dk - obs.scan.depth[static_cast<size_t>(k - away)]) > 0.3f + 0.05f * dk) break;  // a jump: its end
        if (step > 0.25f && lx == 0.f && ly == 0.f) {
          lx = (px - x0) / step;
          ly = (py - y0) / step;
        } else if (lx != 0.f || ly != 0.f) {
          if (std::fabs((px - x0) * ly - (py - y0) * lx) > 0.1f + 0.01f * dk) break;  // turns away: not straight on
        }
        run = step;
        if (run >= 1.2f) return true;
      }
      return false;
    };
    int open = 0;
    for (const auto& m : r->more) open += m.seen ? 0 : 1;
    for (int i = 0; i + 1 < n && open < 4; ++i) {
      const float d0 = obs.scan.depth[static_cast<size_t>(i)], d1 = obs.scan.depth[static_cast<size_t>(i + 1)];
      const float nearer = std::min(d0, d1), further = std::max(d0, d1);
      if (nearer < 0.5f || nearer > sight_range_ || further - nearer < std::max(1.5f, 0.35f * nearer)) continue;
      const int ni = d0 < d1 ? i : i + 1, fi = d0 < d1 ? i + 1 : i;
      float ndx, ndy, fdx, fdy;
      dir(ni, ndx, ndy);
      dir(fi, fdx, fdy);
      const float nx = obs.x + ndx * nearer, ny = obs.y + ndy * nearer;    // where the surface ends
      const float fx = obs.x + fdx * further, fy = obs.y + fdy * further;  // what shows past it
      if (near_door_end(nx, ny) || near_door_end(fx, fy) || through_door(fx, fy) || through_door(nx, ny) || by_a_thing(nx, ny)) continue;
      if (!wall_run(ni, ni < fi ? -1 : 1)) continue;  // the near surface: a stretch of wall, not a thing's side
      // Behind where the surface ends, out of her line of sight: a step and
      // a half on along it, and half a step back from what shows past it.
      float sx = fdx - ndx, sy = fdy - ndy;
      const float sl = std::sqrt(sx * sx + sy * sy);
      if (sl < 1e-4f) continue;
      sx /= sl;
      sy /= sl;
      const float back = 0.5f + 0.05f * nearer;
      const float px = nx + 1.5f * ndx - back * sx, py = ny + 1.5f * ndy - back * sy;
      // In this room as far as she knows it: a plain box's known walls hold
      // it (all four of them); one that goes round corners reaches further.
      if (r->irregular ? !r->in_extent(px, py, 1.5f) : (!r->known() || r->excludes(px, py, -0.3f))) continue;
      if (obs.extent.known && (px < obs.extent.xmin + 0.3f || px > obs.extent.xmax - 0.3f || py < obs.extent.ymin + 0.3f || py > obs.extent.ymax - 0.3f))
        continue;
      if (!hidden(obs, px, py, 0.f)) continue;  // she sees it from here after all
      bool have = false;
      for (const auto& m : r->more) have = have || dist(m.x, m.y, px, py) < 3.f;
      if (have) continue;
      Room::MoreToSee m;
      m.x = px;
      m.y = py;
      m.noted = clock_;
      r->more.push_back(m);
      more_noted_++;
      open++;
      journal_.log(now_, "part of " + place_name(place_) + fmt(" is out of sight round there, by (%.0f, %.0f): more to see, when I get to it", lx(px), py));
    }
  }
  // Settled: in clear view from close enough, or where she stands; a part
  // of another room on this floor too, seen from where she is (Quest 4).
  // (Quest 8: the baseboard's leads, kinds 1 to 3, settle by their own
  // rule in baseboard(): a glance from afar is not seeing the wall.)
  for (auto& rr : mem_.rooms) {
    if (rr.floor != floor_) continue;
    for (auto& m : rr.more) {
      if (m.seen || m.kind != 0) continue;
      const float d = dist(obs.x, obs.y, m.x, m.y);
      if (d > 1.2f && (d > 8.f || !in_clear_view(obs, m.x, m.y, 10.f, 0.3f))) continue;
      m.seen = true;
      more_seen_++;
      quiet_on_[floor_] = 0;
      journal_.log(now_, fmt("I see round there now, by (%.0f, %.0f): that part of ", lx(m.x), m.y) + place_name(rr.place) + " is seen");
    }
  }
}

bool Mind::walls_to_see(const Room& r) const {
  for (const auto& m : r.more)
    if (!m.seen && m.tries < 3 && m.kind != 0 && m.kind != 2) return true;  // a wall behind a thing is the thing's to look at
  return false;
}

bool Mind::inside_plain_room(const Room& r, const Doorway& d, float margin) const {
  // Quest 8: both edges of the opening more than margin inside all four
  // known walls of a plain box: no wall of the room is there (something
  // standing in the room read as a wall).
  if (r.irregular || !r.known()) return false;
  auto inside = [&](float x, float y) { return x > r.x0 + margin && x < r.x1 - margin && y > r.y0 + margin && y < r.y1 - margin; };
  return inside(d.x0, d.y0) && inside(d.x1, d.y1);
}

const char* Mind::wall_side(const Room& r, bool along_x, float at) const {
  if (along_x) {
    if (r.has_y0 && r.has_y1) return std::fabs(at - r.y0) <= std::fabs(at - r.y1) ? "south" : "north";
    return r.has_y0 && std::fabs(at - r.y0) < 1.f ? "south" : "north";
  }
  if (r.has_x0 && r.has_x1) return std::fabs(at - r.x0) <= std::fabs(at - r.x1) ? "west" : "east";
  return r.has_x0 && std::fabs(at - r.x0) < 1.f ? "west" : "east";
}

void Mind::count_doors_on_wall(const Room& r, const Doorway& d) {
  // Quest 8 (the user's: "determine all the doors on that wall if there are
  // multiple and she knows which one she is in front of and now knows how
  // many doors need exploring"): the doorways on the wall this one is in,
  // said when there are two or more, with the one she came in by.
  const bool vertical = std::fabs(d.x0 - d.x1) < 0.5f;
  const float at = vertical ? 0.5f * (d.x0 + d.x1) : 0.5f * (d.y0 + d.y1);
  int n = 0, lead_on = 0;
  bool entry_here = false;
  for (size_t k = 0; k < r.doors.size(); ++k) {
    const auto& k_d = r.doors[k];
    const bool kv = std::fabs(k_d.x0 - k_d.x1) < 0.5f;
    if (kv != vertical) continue;
    const float k_at = kv ? 0.5f * (k_d.x0 + k_d.x1) : 0.5f * (k_d.y0 + k_d.y1);
    if (std::fabs(k_at - at) > 0.7f) continue;
    n++;
    const bool is_entry = entry_known_ && dist(0.5f * (k_d.x0 + k_d.x1), 0.5f * (k_d.y0 + k_d.y1), 0.5f * (entry_door_.x0 + entry_door_.x1), 0.5f * (entry_door_.y0 + entry_door_.y1)) < 0.5f;
    if (is_entry) entry_here = true;
    else if (door_leads_on(r, k)) lead_on++;  // the one she came in by leads back where she was, not on
  }
  if (n < 2) return;
  std::string line = place_name(r.place) + "'s " + wall_side(r, !vertical, at) + fmt(" wall has %.0f doorways", static_cast<double>(n));
  if (entry_here) line += ": the one I came in by" + std::string(lead_on > 0 ? fmt(" and %.0f more to explore", static_cast<double>(lead_on)) : ", and the rest lead where I have been");
  else if (lead_on > 0) line += fmt(": %.0f of them to explore", static_cast<double>(lead_on));
  journal_.log(now_, line);
}

void Mind::baseboard(const Observation& obs) {
  // The user's baseboard rule (Tifa on the Quest 8, 6 November): "cast a ray
  // along the base board to floor corner from the door around the walls
  // until it hits a spot where the line ends and it is just floor or
  // something else. this means that the room has more to explore ... then
  // when she can follow the base board around the room back to the door and
  // all objects in that room are understood what they are and where they are
  // at, then and only then ... would she go back into the previous room".
  // The eyes hand over the stretches of wall standing on the floor in view
  // and what ends each (view, corner, opening, thing, free). Each stretch of
  // this room's is kept as seen; a free end is where the wall goes on out of
  // sight, a thing's end is a wall behind something standing in front of it,
  // and in a plain box whose four walls she knows, the stretches not seen
  // (no doorway, nothing looked at up close standing there) are what is left
  // to see: each a lead, hers to go and see, with the exploring rule's pull.
  // A lead is seen when its stretch has been seen standing on the floor or
  // she stands there: never by a glance across the room, which was the
  // trouble (she stood at the doorway, looked, and took the room as seen).
  Room* r = mem_.room(place_);
  if (r == nullptr) return;
  // Only with eyes that read the walls standing on the floor (the eyes since
  // the Quest 8, the text world with sight): a body that reports no wall run
  // ever has nothing for this rule, and the Quest 4 perimeter rule stands.
  // (The room is still seen through when it is: by its things and its parts.)
  if (obs.walls.empty() && r->seen_walls.empty()) {
    say_seen_through(*r);
    return;
  }
  auto in_room = [&](float x, float y) { return r->irregular ? r->in_extent(x, y, 1.5f) : (r->known() && !r->excludes(x, y, -0.3f)); };
  auto near_door_end = [&](float x, float y) {
    for (const auto& d : r->doors)
      if (dist(x, y, d.x0, d.y0) < 0.7f || dist(x, y, d.x1, d.y1) < 0.7f) return true;
    for (const auto& d : obs.doorways)
      if (dist(x, y, d.x0, d.y0) < 0.7f || dist(x, y, d.x1, d.y1) < 0.7f) return true;
    return false;
  };
  auto through_door = [&](float x, float y) {
    for (const auto& d : r->doors)
      if (segments_cross(obs.x, obs.y, x, y, d.x0, d.y0, d.x1, d.y1)) return true;
    for (const auto& d : obs.doorways)
      if (segments_cross(obs.x, obs.y, x, y, d.x0, d.y0, d.x1, d.y1)) return true;
    return false;
  };
  auto has_lead_near = [&](float x, float y, float within) {
    for (const auto& m : r->more)
      if (dist(m.x, m.y, x, y) < within) return true;
    return false;
  };
  int open = 0;
  for (const auto& m : r->more) open += (!m.seen && m.tries < 3) ? 1 : 0;
  // The wall this room stands behind: a run along x or y, not seen through
  // a doorway, on this room's side (a plain box's: along one of its known
  // walls; a room going round corners: within how far it reaches).
  for (const auto& w : obs.walls) {
    const float mx = 0.5f * (w.x0 + w.x1), my = 0.5f * (w.y0 + w.y1);
    if (through_door(mx, my)) continue;
    const float dx = w.x1 - w.x0, dy = w.y1 - w.y0;
    bool along_x;
    if (std::fabs(dy) < 0.35f && std::fabs(dx) >= 0.3f) along_x = true;
    else if (std::fabs(dx) < 0.35f && std::fabs(dy) >= 0.3f) along_x = false;
    else continue;  // not along x or y: not a wall of a room she keeps
    const float at = along_x ? my : mx;
    const float lo = along_x ? std::min(w.x0, w.x1) : std::min(w.y0, w.y1), hi = along_x ? std::max(w.x0, w.x1) : std::max(w.y0, w.y1);
    if (!r->irregular && r->known()) {
      const bool on_wall = along_x ? (std::fabs(at - r->y0) < 0.6f || std::fabs(at - r->y1) < 0.6f) : (std::fabs(at - r->x0) < 0.6f || std::fabs(at - r->x1) < 0.6f);
      if (!on_wall) continue;  // not along a wall of this room: another room's, or no wall
    } else if (!r->in_extent(mx, my, 1.5f)) {
      continue;
    }
    r->see_wall(along_x, at, lo, hi);
    // What ends it, at each end: a thing standing in front (the wall behind
    // it is the thing's to look at), or its free end (the wall goes on out
    // of sight: the Quest 4 perimeter rule's lead, where the wall ends
    // instead of where the scan jumps).
    for (int end = 0; end < 2; ++end) {
      const WallRun::End kind = end == 0 ? w.end0 : w.end1;
      if (kind != WallRun::Free && kind != WallRun::Thing) continue;
      const float ex = end == 0 ? w.x0 : w.x1, ey = end == 0 ? w.y0 : w.y1;
      if (near_door_end(ex, ey) || open >= 4) continue;
      // On along the wall, past its end.
      const float ux = end == 0 ? -dx : dx, uy = end == 0 ? -dy : dy;
      const float ul = std::sqrt(ux * ux + uy * uy);
      if (ul < 1e-3f) continue;
      if (kind == WallRun::Thing) {
        // The thing in front: the nearest in view, not a person, within its size of the end.
        EntityId thing = kNoEntity;
        float best = 1e9f;
        for (const auto& v : visible_) {
          const auto& e = mem_.tag(v.id);
          if (e.person || v.id == mem_.dock) continue;
          const float d = dist(v.x, v.y, ex, ey) - size_on_record(mem_, mem_.entity(v.id));
          if (d < 1.2f && d < best) {
            best = d;
            thing = v.id;
          }
        }
        if (thing == kNoEntity) continue;  // someone standing there, or nothing she knows: nothing to go and see
        bool have = false;
        for (const auto& m : r->more) have = have || (m.kind == 2 && m.behind == thing);
        if (have || looked_at(mem_.entity(thing))) continue;
        float nx = -uy / ul, ny = ux / ul;
        if ((obs.x - ex) * nx + (obs.y - ey) * ny < 0.f) {
          nx = -nx;
          ny = -ny;
        }
        Room::MoreToSee m;
        m.kind = 2;
        m.behind = thing;
        m.x = ex + nx * 1.0f;
        m.y = ey + ny * 1.0f;
        m.noted = clock_;
        m.along_x = along_x;
        m.at = at;
        m.lo = (along_x ? ex : ey) - 1.f;
        m.hi = (along_x ? ex : ey) + 1.f;
        r->more.push_back(m);
        more_noted_++;
        open++;
        journal_.log(now_, "the wall behind " + mem_.name_of(thing) + " is out of my sight: I will see it when I look at " + mem_.name_of(thing) + " up close");
        continue;
      }
      // Free: behind where the wall ends, out of her line of sight (as the
      // perimeter rule placed it): a step and a half on along her line of
      // sight past the end, and half a step back along the wall from its
      // end, on the wall's side of that line of sight. (That is the wedge
      // the wall hides from where she stands: on past the end along the
      // wall instead, the spot showed round the corner, and the L room's
      // corner went unnoted for 50 ticks.)
      const float rx = ex - obs.x, ry = ey - obs.y, rl = std::sqrt(rx * rx + ry * ry);
      if (rl < 0.5f) continue;
      const float px = ex + 1.5f * rx / rl - 0.5f * ux / ul, py = ey + 1.5f * ry / rl - 0.5f * uy / ul;
      if (!in_room(px, py) || has_lead_near(px, py, 3.f)) continue;
      if (obs.extent.known && (px < obs.extent.xmin + 0.3f || px > obs.extent.xmax - 0.3f || py < obs.extent.ymin + 0.3f || py > obs.extent.ymax - 0.3f)) continue;
      if (!hidden(obs, px, py, 0.f) || dist(obs.x, obs.y, px, py) <= 1.2f) continue;  // she sees it from here after all
      Room::MoreToSee m;
      m.kind = 1;
      m.x = px;
      m.y = py;
      m.noted = clock_;
      m.along_x = along_x;
      m.at = at;
      r->more.push_back(m);
      more_noted_++;
      open++;
      journal_.log(now_, place_name(place_) + fmt("'s wall goes on past (%.0f, %.0f), out of my sight: more to see, when I get to it", lx(ex), ey));
    }
  }
  // A plain box whose four walls she knows: what is accounted for on each
  // wall (its doorways, the things looked at up close standing by it), then
  // the stretches not seen, kWallGap or longer, each a lead at its middle.
  const bool plain = !r->irregular && r->known();
  struct WallOf {
    bool along_x;
    float at, lo, hi;
    float in;  // which way is into the room: +1 or -1 across the wall
  };
  const WallOf walls[4] = {{false, r->x0, r->y0, r->y1, 1.f}, {false, r->x1, r->y0, r->y1, -1.f}, {true, r->y0, r->x0, r->x1, 1.f}, {true, r->y1, r->x0, r->x1, -1.f}};
  if (plain) {
    for (const auto& d : r->doors) {
      const bool vertical = std::fabs(d.x0 - d.x1) < 0.5f;
      const float at = vertical ? 0.5f * (d.x0 + d.x1) : 0.5f * (d.y0 + d.y1);
      const float a0 = vertical ? std::min(d.y0, d.y1) : std::min(d.x0, d.x1), a1 = vertical ? std::max(d.y0, d.y1) : std::max(d.x0, d.x1);
      r->see_wall(!vertical, at, a0 - 0.3f, a1 + 0.3f);
    }
    for (const auto& entry : mem_.places[place_]) {
      const auto& e = mem_.tag(entry.id);
      if (e.person || entry.elsewhere || !looked_at(mem_.entity(entry.id))) continue;
      const float size = std::max(0.3f, size_on_record(mem_, mem_.entity(entry.id)));
      auto by_wall = [&](bool along_x, float wall_at) {
        const float across = along_x ? entry.y : entry.x, along = along_x ? entry.x : entry.y;
        if (std::fabs(across - wall_at) > size + 1.0f) return;
        r->see_wall(along_x, wall_at, along - size - 0.5f, along + size + 0.5f);
      };
      by_wall(false, r->x0);
      by_wall(false, r->x1);
      by_wall(true, r->y0);
      by_wall(true, r->y1);
    }
    std::vector<std::pair<float, float>> gaps;
    for (const auto& wl : walls) {
      r->unseen_on(wl.along_x, wl.at, wl.lo, wl.hi, gaps);
      for (const auto& g : gaps) {
        const float len = g.second - g.first;
        if (len < Room::kWallGap) continue;
        if (open >= 4) continue;
        // An open lead, or one let be, on this stretch already?
        bool have = false;
        for (const auto& m : r->more) {
          if (m.kind != 3 || m.along_x != wl.along_x || std::fabs(m.at - wl.at) > 0.6f) continue;
          if (m.seen) continue;
          if (m.hi > g.first && m.lo < g.second) have = true;
        }
        if (have) continue;
        const float mid = 0.5f * (g.first + g.second);
        Room::MoreToSee m;
        m.kind = 3;
        m.along_x = wl.along_x;
        m.at = wl.at;
        m.lo = g.first;
        m.hi = g.second;
        m.x = wl.along_x ? mid : wl.at + wl.in * 1.5f;
        m.y = wl.along_x ? wl.at + wl.in * 1.5f : mid;
        m.noted = clock_;
        r->more.push_back(m);
        more_noted_++;
        open++;
        const float fx0 = wl.along_x ? g.first : wl.at, fy0 = wl.along_x ? wl.at : g.first, fx1 = wl.along_x ? g.second : wl.at, fy1 = wl.along_x ? wl.at : g.second;
        const bool one_spot = std::lround(lx(fx0)) == std::lround(lx(fx1)) && std::lround(fy0) == std::lround(fy1);  // a short stretch: one spot in whole units
        journal_.log(now_, "a stretch of " + place_name(place_) + "'s " + wall_side(*r, wl.along_x, wl.at) +
                               (one_spot ? fmt(" wall by (%.0f, %.0f)", lx(fx0), fy0)
                                         : fmt(" wall, from (%.0f, %.0f)", lx(fx0), fy0) + fmt(" to (%.0f, %.0f)", lx(fx1), fy1)) +
                               ", I have not seen yet: more to see, when I get to it");
      }
    }
  }
  // Settling the baseboard's leads, in every room on this floor: a stretch
  // seen standing on the floor, or she stands there (and sees that much of
  // it); a wall behind a thing, when the thing has been looked at up close,
  // or let be, or is gone.
  for (auto& rr : mem_.rooms) {
    if (rr.floor != floor_) continue;
    for (auto& m : rr.more) {
      if (m.seen || m.kind == 0) continue;
      bool seen = false;
      std::string why;
      if (m.kind == 2) {
        if (m.behind == kNoEntity || m.behind >= static_cast<EntityId>(mem_.entities.size())) seen = true;
        else {
          const auto& e = mem_.entity(m.behind);
          auto lt = look_tries_.find(m.behind);
          if (looked_at(e)) {
            seen = true;
            why = "I have looked at " + mem_.name_of(m.behind) + " up close: the wall behind it is accounted for";
          } else if ((lt != look_tries_.end() && lt->second >= 2) || gone_.count(m.behind)) {
            seen = true;
            why = "the wall behind " + mem_.name_of(m.behind) + " is accounted for: I have done what I can about " + mem_.name_of(m.behind);
          }
        }
      }
      if (!seen && m.kind == 1) {
        // Where the wall goes on: in clear view from close enough, or where
        // she stands (the perimeter rule's settling).
        const float d = dist(obs.x, obs.y, m.x, m.y);
        if (d <= 1.2f || (d <= 8.f && in_clear_view(obs, m.x, m.y, 10.f, 0.3f))) {
          seen = true;
          why = "I see where " + place_name(rr.place) + fmt("'s wall goes on now, by (%.0f, %.0f)", lx(m.x), m.y);
        }
      } else if (!seen) {
        std::vector<std::pair<float, float>> gaps;
        rr.unseen_on(m.along_x, m.at, m.lo, m.hi, gaps);
        float unseen = 0.f;
        for (const auto& g : gaps) unseen += g.second - g.first;
        if (unseen < Room::kWallGap) {
          seen = true;
          if (m.kind == 3) why = "I have seen that stretch of " + place_name(rr.place) + fmt("'s wall now, by (%.0f, %.0f)", lx(m.x), m.y);
          // The wall behind a thing, seen on both sides of it from another
          // angle, with less than a gap's worth left between: accounted for
          // without the close look (a ball a step out from a wall).
          else if (m.kind == 2 && m.behind != kNoEntity && m.behind < static_cast<EntityId>(mem_.entities.size()))
            why = "the wall behind " + mem_.name_of(m.behind) + " shows on both sides of it now: accounted for";
        } else if (m.kind == 3 && rr.place == place_ && dist(obs.x, obs.y, m.x, m.y) <= 1.2f) {
          // Standing there: she sees the wall right by her, this much of it.
          const float here_along = m.along_x ? obs.x : obs.y;
          rr.see_wall(m.along_x, m.at, here_along - 1.f, here_along + 1.f);
          seen = true;
          why = "I am by that stretch of " + place_name(rr.place) + fmt("'s wall now, at (%.0f, %.0f): I see it", lx(obs.x), obs.y);
        }
      }
      if (!seen) continue;
      m.seen = true;
      more_seen_++;
      quiet_on_[floor_] = 0;
      if (!why.empty()) journal_.log(now_, why);
    }
  }
  // The loop closed (after the settling, so that the stretch she has just
  // come to counts, and the room is seen through only after its walls are).
  if (!r->loop_said && r->ticks_in >= kSettledTicks) {
    if (plain) {
      // A plain box: every stretch of its four walls seen, to within a gap.
      float unseen_total = 0.f;
      std::vector<std::pair<float, float>> gaps;
      for (const auto& wl : walls) {
        r->unseen_on(wl.along_x, wl.at, wl.lo, wl.hi, gaps);
        for (const auto& g : gaps)
          if (g.second - g.first >= Room::kWallGap) unseen_total += g.second - g.first;
      }
      if (unseen_total < Room::kWallGap) {
        r->loop_said = true;
        loops_closed_++;
        journal_.log(now_, "I have followed " + place_name(place_) + "'s walls all the way round" + (entry_known_ ? ", back to the doorway I came in by" : "") +
                               ": nothing of its walls is left unseen");
      }
    } else if (!r->seen_walls.empty() && !walls_to_see(*r)) {
      // A room that goes round corners (or one with a wall not yet seen at
      // all): its walls followed as far as their ends go, no end left out of
      // sight.
      bool any_open = false;
      for (const auto& m : r->more) any_open = any_open || (!m.seen && m.tries < 3 && m.kind == 2);
      if (!any_open) {
        r->loop_said = true;
        loops_closed_++;
        journal_.log(now_, "I have followed " + place_name(place_) + "'s walls as far as they go: no end of them is left out of my sight");
      }
    }
  }
  say_seen_through(*r);
}

// Seen through (the user's "then and only then"): said once per room.
void Mind::say_seen_through(Room& r) {
  if (r.done_said || !room_investigated(r)) return;
  r.done_said = true;
  rooms_done_++;
  int things = 0, noted_here = 0;
  for (const auto& entry : mem_.places[r.place])
    if (!entry.elsewhere && !mem_.tag(entry.id).person && entry.id != mem_.dock) {
      if (rooms_mode_ && noted(entry.id) && !looked_at(mem_.tag(entry.id))) noted_here++;
      else things++;
    }
  journal_.log(now_, place_name(r.place) + " is seen through: its walls " + (r.loop_said ? "all round" : "as far as I can see them") +
                         (noted_here > 0 ? fmt(", its %.0f interesting things looked at up close and %.0f noted for later", static_cast<double>(things), static_cast<double>(noted_here))
                                         : fmt(" and its %.0f things looked at up close", static_cast<double>(things))));
}

// A corner framed by nearer surfaces on both sides (iteration 16): seen
// through an opening, it is the next room's corner, not this one's. The
// eyes' scan says: within 40 degrees either side of it, a surface much
// nearer than the corner. (A corner of this room has its own walls running
// smoothly toward her on both sides; a thing in front of the wall frames
// one side only.)
static bool framed_by_nearer(const Observation& obs, float cx, float cy) {
  if (!obs.scan.known()) return false;
  const float rx = cx - obs.x, ry = cy - obs.y;
  const float d = std::sqrt(rx * rx + ry * ry);
  if (d < 0.5f) return false;
  const float a = bearing_of(obs.scan.dx, obs.scan.dy, rx, ry);
  const float half = 0.5f * obs.scan.fov;
  if (a > half || a < -half) return false;
  const int n = static_cast<int>(obs.scan.depth.size());
  const float per = obs.scan.fov / static_cast<float>(n);
  const int i = std::max(0, std::min(n - 1, static_cast<int>((half - a) / per)));
  const int reach = std::max(1, static_cast<int>(40.f / per));
  bool left = false, right = false;
  for (int k = 1; k <= reach && (i - k) >= 0 && !left; ++k) left = obs.scan.depth[static_cast<size_t>(i - k)] < 0.6f * d;
  for (int k = 1; k <= reach && (i + k) < n && !right; ++k) right = obs.scan.depth[static_cast<size_t>(i + k)] < 0.6f * d;
  return left && right;
}

void Mind::take_corners(const Observation& obs) {
  Room* r = mem_.room(place_);
  if (r == nullptr) return;
  r->last_in = clock_;
  r->ticks_in++;  // Quest 8
  bool conflict = false;
  // A corner pointing at her, this side of every doorway (Quest 4): this
  // room is no plain box, it goes round a corner.
  for (const auto& c : obs.corners) {
    if (!c.convex || c.confidence < kGlimpsed || r->irregular) continue;
    bool past_a_door = framed_by_nearer(obs, c.x, c.y);
    for (const auto& d : obs.doorways) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    for (const auto& d : r->doors) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    if (past_a_door) continue;
    r->irregular = true;
    edge_conflicts_ = 0;
    journal_.log(now_, place_name(place_) + fmt(" is no plain box: it goes round a corner by (%.0f, %.0f), so I go by its doorways, not its walls", lx(c.x), c.y));
  }
  auto edge_in = [&](float& edge, bool& has, float est, bool low) {
    if (!has) {
      edge = est;
      has = true;
      return;
    }
    if (std::fabs(est - edge) > 1.f) {
      // Quest 4: in a room that goes round a corner, a wall further out is
      // how far it reaches; one further in is a corner it goes round.
      if (r->irregular) {
        if (low ? est < edge : est > edge) edge = est;
        return;
      }
      conflict = true;
      return;
    }
    edge = 0.8f * edge + 0.2f * est;
  };
  // Which edge a wall at x (or y) is: the known edge it lies along, if one
  // is within a metre (16.1: standing in the doorway, a step past the wall
  // and still held by the room's slack, she read her room's right wall as
  // its left one, and the room was two walls at one line: her own room's
  // far end became "a room I have not been in"); else the edge on its side
  // of her.
  auto x_edge = [&](float x) {
    if (r->has_x0 && std::fabs(x - r->x0) < 1.f) return 0;
    if (r->has_x1 && std::fabs(x - r->x1) < 1.f) return 1;
    return x < obs.x ? 0 : 1;
  };
  auto y_edge = [&](float y) {
    if (r->has_y0 && std::fabs(y - r->y0) < 1.f) return 0;
    if (r->has_y1 && std::fabs(y - r->y1) < 1.f) return 1;
    return y < obs.y ? 0 : 1;
  };
  // Quest 4: a wall well inside a plain box's known edges, both of them (a
  // corner of it, a doorway in it), is a wall of a room that is no plain
  // box: one going round a corner, its notch's far end. (Outside them, it
  // is another room's, as before.)
  auto odd_room = [&](float v, float lo, bool has_lo, float hi, bool has_hi, float cx, float cy) {
    if (r->irregular || !has_lo || !has_hi || !(v > lo + 1.f && v < hi - 1.f)) return false;
    r->irregular = true;
    edge_conflicts_ = 0;
    journal_.log(now_, place_name(place_) + fmt(" is no plain box: a wall of it stands inside it, by (%.0f, %.0f), so I go by its doorways, not its walls", lx(cx), cy));
    return true;
  };
  float at_x = 0.f, at_y = 0.f;  // the point a wall estimate comes from, for the journal
  auto x_in = [&](float x) {
    if (odd_room(x, r->x0, r->has_x0, r->x1, r->has_x1, at_x, at_y)) return;
    if (x_edge(x) == 0) edge_in(r->x0, r->has_x0, x, true);
    else edge_in(r->x1, r->has_x1, x, false);
  };
  auto y_in = [&](float y) {
    if (odd_room(y, r->y0, r->has_y0, r->y1, r->has_y1, at_x, at_y)) return;
    if (y_edge(y) == 0) edge_in(r->y0, r->has_y0, y, true);
    else edge_in(r->y1, r->has_y1, y, false);
  };
  // The doorways first: the wall each is in is an edge of this room, and
  // the opening is remembered (one record per opening). (Quest 4: not one
  // seen through another: that is the next room's.)
  for (const auto& d : obs.doorways) {
    if (beyond_a_doorway(obs, d)) continue;
    at_x = 0.5f * (d.x0 + d.x1);
    at_y = 0.5f * (d.y0 + d.y1);
    // Quest 8: an opening both of whose edges stand well inside this plain
    // box's four known walls is no doorway of it (something standing in the
    // room, read as a wall by the eyes): refused, said once per spot.
    if (inside_plain_room(*r, d, 1.f)) {
      bool said = false;
      for (const auto& rd : refused_doors_) said = said || dist(rd.first, rd.second, at_x, at_y) < 1.f;
      if (!said) {
        refused_doors_.push_back({at_x, at_y});
        journal_.log(now_, fmt("a doorway reported at (%.0f, %.0f) stands well inside ", lx(at_x), at_y) + place_name(place_) + "'s walls: not a doorway (something standing in the room)");
      }
      continue;
    }
    const bool vertical = std::fabs(d.x0 - d.x1) < 0.5f;
    if (vertical) x_in(0.5f * (d.x0 + d.x1));
    else if (std::fabs(d.y0 - d.y1) < 0.5f) y_in(0.5f * (d.y0 + d.y1));
    bool have = false;
    for (auto& k : r->doors)
      if (dist(0.5f * (k.x0 + k.x1), 0.5f * (k.y0 + k.y1), 0.5f * (d.x0 + d.x1), 0.5f * (d.y0 + d.y1)) < 0.5f) {
        have = true;
        k.x0 = 0.8f * k.x0 + 0.2f * d.x0;
        k.y0 = 0.8f * k.y0 + 0.2f * d.y0;
        k.x1 = 0.8f * k.x1 + 0.2f * d.x1;
        k.y1 = 0.8f * k.y1 + 0.2f * d.y1;
      }
    if (!have) {
      r->doors.push_back(d);
      count_doors_on_wall(*r, d);  // Quest 8: the doorways on that wall, when two or more
    }
  }
  // The corners: each gives the edge on its side of her, unless it lies
  // beyond a doorway (the next room's corner, seen through the opening).
  for (const auto& c : obs.corners) {
    if (c.confidence < kGlimpsed || c.convex) continue;  // Quest 4: a corner pointing at her is no edge of the room
    bool past_a_door = framed_by_nearer(obs, c.x, c.y);
    for (const auto& d : obs.doorways) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    for (const auto& d : r->doors) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    if (past_a_door) continue;
    at_x = c.x;
    at_y = c.y;
    x_in(c.x);
    y_in(c.y);
    r->corners++;
  }
  if (conflict) edge_conflicts_++;
  else if (!obs.corners.empty() || !obs.doorways.empty()) edge_conflicts_ = 0;
}

PlaceId Mind::plain_room_within(float x, float y, float slack) const {
  // Quest 7: the smallest plain room other than the one she is in whose four
  // walls she knows and which hold the spot, well inside them (by slack).
  // The edges of a room that goes round corners hold more than it is (the
  // headset's hall held the whole lobby), so a spot well inside a plain box
  // is that box's, whatever those edges say.
  PlaceId plain = -1;
  float plain_area = 0.f;
  for (const auto& r : mem_.rooms) {
    if (r.place == place_ || r.irregular || !r.known() || !r.holds(x, y, -slack)) continue;
    const float area = (r.x1 - r.x0) * (r.y1 - r.y0);
    if (plain < 0 || area < plain_area) {
      plain = r.place;
      plain_area = area;
    }
  }
  return plain;
}

bool Mind::walls_put_out(const Room& here, float x, float y, float slack, PlaceId& plain, PlaceId& to) const {
  // 16.1 and Quest 7, one rule for both ways a thing is filed (file_by_walls, and a thing known again by its kind and
  // its spot as she sees it): the walls she knows put a spot out of the room she stands in when it is outside a known
  // wall of it, or, in a room that goes round corners, well inside a plain room's four walls (plain). To: the room
  // that holds it (-1: none she knows).
  plain = here.irregular ? plain_room_within(x, y, slack) : -1;
  if (!here.excludes(x, y, slack) && plain < 0) return false;
  to = plain >= 0 ? plain : mem_.room_of_spot(x, y, -1, slack);
  return true;
}

void Mind::file_by_walls() {
  // By the walls known now (16.1). Out: an entry in this room's list whose
  // spot a known wall excludes (noted before the wall was seen, or seen
  // through the doorway and noted here by eyes that keep tracks) is not
  // this room's. It goes to the room that holds its spot: by that room's
  // known walls, a proper entry there; by a guess at a room whose walls are
  // not known, an entry marked elsewhere, put right when the walls are. No
  // room at all: it stays here, marked elsewhere, in no room she knows. In:
  // an entry marked elsewhere, in any list, whose spot this room's known
  // walls hold is this room's now, expected here. And a thing seen in this
  // room this visit has no business marked elsewhere in another.
  Room* here = mem_.room(place_);
  if (here == nullptr) return;
  auto& list = mem_.places[place_];
  for (size_t k = 0; k < list.size();) {
    auto& entry = list[k];
    auto& e = mem_.tag(entry.id);
    const float slack = 0.3f + size_on_record(mem_, e);
    // (Quest 7: or well inside a plain room's four walls while this room
    // goes round corners: the side room's thing, filed in the hall before
    // the side room's walls were seen.)
    // (Quest 24, his q38 run: nor a door. Quest 22 made a thing that is set the room's she sees it from, never
    // beyond its walls, for her eyes; the walls went on filing a door out by its spot, which is on their own line
    // (and an open door's leaf stands in the next room), and her eyes filed it in again as she saw it: "the brown
    // flat thing is beyond room 62's wall: it is in room 22, not here" at every tick she looked at the door she had
    // just opened, 207 such lines in an hour, nearly all of doors. A door is of both rooms: the walls do not file it
    // out of the room she sees it in. A switch they file as any thing: one of the next room by the doorway, read
    // clearly through it, is the next room's, and "it is dark" goes by the room on a switch's record.)
    PlaceId plain = -1, to = -1;
    if (entry.elsewhere || e.person || door_state(e.state_seen) || !walls_put_out(*here, entry.x, entry.y, slack, plain, to)) {
      ++k;
      continue;
    }
    refiled_++;
    if (to < 0 || to == place_) {
      entry.elsewhere = true;
      e.last_place = -1;
      journal_.log(now_, mem_.name_of(entry.id) + " is beyond " + place_name(place_) + "'s wall, in no room I know: not here");
      ++k;
      continue;
    }
    PlaceEntry moved = entry;
    moved.confirmed = false;
    moved.missed = false;
    moved.elsewhere = mem_.room(to)->edges() == 0;  // a guess at the body's place until its walls are seen
    e.last_place = to;
    journal_.log(now_, mem_.name_of(entry.id) + (plain >= 0 ? " is well inside " + place_name(to) + "'s four walls: it is there" : " is beyond " + place_name(place_) + "'s wall: it is in " + place_name(to)) +
                           (moved.elsewhere ? ", as far as I can tell" : "") + ", not here");
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
    auto& there = mem_.places[to];
    bool have = false;
    for (const auto& x : there) have = have || x.id == moved.id;
    if (!have) there.push_back(moved);
  }
  for (auto& kv : mem_.places) {
    if (kv.first == place_ || here->edges() == 0) continue;  // no wall known: nothing to take in by
    // (Quest 7: so too a thing of a room that goes round corners whose spot
    // is well inside this plain room's four walls: that room's edges hold
    // more than it is, and the thing was filed there before these walls
    // were seen. Left there, it was a second record of itself when seen
    // from here, and a thing of that room never found in it.)
    const Room* from = mem_.room(kv.first);
    const bool from_round_corners = from != nullptr && from->irregular && !here->irregular && here->known();
    for (size_t k = 0; k < kv.second.size();) {
      const auto& entry = kv.second[k];
      const auto& e = mem_.tag(entry.id);
      const float slack = 0.3f + size_on_record(mem_, e);
      const bool well_inside = from_round_corners && !e.person && !entry.elsewhere && here->holds(entry.x, entry.y, -slack);
      if (!well_inside && (!entry.elsewhere || here->excludes(entry.x, entry.y, slack))) {
        ++k;
        continue;
      }
      bool have = false;
      for (const auto& x : list) have = have || x.id == entry.id;
      if (!have) {
        PlaceEntry in = entry;
        in.confirmed = false;
        in.missed = false;
        in.elsewhere = false;
        list.push_back(in);
        mem_.tag(in.id).last_place = place_;
        adopted_++;
        journal_.log(now_, mem_.name_of(in.id) + (well_inside ? " is well inside this room's four walls: it is here, not in " + place_name(kv.first)
                                                               : " should be in here, by the walls: I expect it"));
      }
      kv.second.erase(kv.second.begin() + static_cast<std::ptrdiff_t>(k));
    }
  }
  for (auto& entry : list) {
    if (entry.elsewhere && here->edges() > 0 && !here->excludes(entry.x, entry.y, 0.3f + size_on_record(mem_, mem_.tag(entry.id)))) {
      entry.elsewhere = false;  // a guess that the walls bear out
      mem_.tag(entry.id).last_place = place_;
      adopted_++;
    }
    if (!entry.confirmed) continue;
    for (auto& kv : mem_.places) {
      if (kv.first == place_) continue;
      for (size_t k = 0; k < kv.second.size();) {
        if (kv.second[k].id == entry.id && kv.second[k].elsewhere) kv.second.erase(kv.second.begin() + static_cast<std::ptrdiff_t>(k));
        else ++k;
      }
    }
  }
}

void Mind::frame_check(const Observation& obs) {
  // Coming into a room she knows (iteration 16): its corners against where
  // memory has them. All the corners she sees displaced alike, by more than
  // a spot's width: her body's reckoning has slipped, not the room, and
  // everything she knows moves with the corners. One corner off, or the
  // dock alone: that thing moved (recognize says so).
  const Room* r = mem_.room(place_);
  if (r == nullptr || r->last_in < 0 || r->edges() < 2 || obs.corners.size() < 2) return;
  if (r->irregular) return;  // Quest 4: its edges are how far it reaches, not where its corners are
  std::vector<std::pair<float, float>> known;
  if (r->has_x0 && r->has_y0) known.push_back({r->x0, r->y0});
  if (r->has_x1 && r->has_y0) known.push_back({r->x1, r->y0});
  if (r->has_x0 && r->has_y1) known.push_back({r->x0, r->y1});
  if (r->has_x1 && r->has_y1) known.push_back({r->x1, r->y1});
  if (known.size() < 2) return;
  float sx = 0.f, sy = 0.f;
  int n = 0;
  std::vector<std::pair<float, float>> offsets;
  for (const auto& c : obs.corners) {
    bool past_a_door = framed_by_nearer(obs, c.x, c.y);
    for (const auto& d : obs.doorways) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    for (const auto& d : r->doors) past_a_door = past_a_door || segments_cross(obs.x, obs.y, c.x, c.y, d.x0, d.y0, d.x1, d.y1);
    if (past_a_door) continue;
    float bd = 4.5f, ox = 0.f, oy = 0.f;  // a slip of less than half a room: beyond that the corners are another room's
    for (const auto& k : known) {
      const float d = dist(k.first, k.second, c.x, c.y);
      if (d < bd) {
        bd = d;
        ox = c.x - k.first;
        oy = c.y - k.second;
      }
    }
    if (bd >= 4.5f) continue;
    offsets.push_back({ox, oy});
    sx += ox;
    sy += oy;
    n++;
  }
  if (n < 2) return;
  const float mx = sx / static_cast<float>(n), my = sy / static_cast<float>(n);
  if (std::sqrt(mx * mx + my * my) <= kSameSpot) return;
  for (const auto& o : offsets)
    if (dist(o.first, o.second, mx, my) > 0.4f) return;  // not all alike: a corner misread, not a slip
  shift_memory(mx, my);
}

void Mind::shift_memory(float dx, float dy) {
  frame_shifts_++;
  journal_.log(now_, fmt("my body's reckoning has slipped: the room's corners are all (%.1f, %.1f) from where I knew them, so everything I know moves with them (the world did not move)", dx, dy));
  for (auto& e : mem_.entities) {
    e.lx += dx;
    e.ly += dy;
  }
  for (auto& kv : mem_.places)
    for (auto& entry : kv.second) {
      entry.x += dx;
      entry.y += dy;
    }
  for (auto& r : mem_.rooms) {
    r.x0 += dx;
    r.x1 += dx;
    r.y0 += dy;
    r.y1 += dy;
    for (auto& d : r.doors) {
      d.x0 += dx;
      d.x1 += dx;
      d.y0 += dy;
      d.y1 += dy;
    }
    for (auto& m : r.more) {  // Quest 4
      m.x += dx;
      m.y += dy;
    }
  }
  for (auto& L : later_) {
    L.x += dx;
    L.y += dy;
  }
  for (auto& kv : closer_) {
    kv.second.sure_x += dx;
    kv.second.sure_y += dy;
  }
  if (has_goal_) {
    goal_.tx += dx;
    goal_.ty += dy;
  }
  // What was reckoned in the old frame and is not worth carrying over.
  visit_grid_.clear();
  looked_cells_.clear();
  motion_.clear();
  track_of_.clear();
  spot_empty_.clear();
}

std::string Mind::place_name(PlaceId p) const {
  auto it = mem_.place_names.find(p);
  if (it != mem_.place_names.end()) return "the " + it->second;
  return "room " + std::to_string(p + 1);
}

PlaceId Mind::work_out_place(const Observation& obs) {
  // The body cannot tell her which place she is in. A place is known by its
  // stay-put things (anchors: kAnchorStayPut or more, never a person): a
  // sighting where an anchor should be, and like it, is that anchor seen.
  // Positions are the body's own floor coordinates, as ever.
  PlaceId cur = place_;
  if (mem_.places.empty()) return cur;  // she has seen nowhere yet: this is the first place
  auto anchor = [&](const PlaceEntry& entry) {
    const auto& e = mem_.entity(entry.id);
    return !e.person && e.stay_put >= kAnchorStayPut && e.seen >= 3;
  };
  struct Seen {
    QualitySet q;
    float x, y;
    bool clear_thing;
  };
  std::vector<Seen> seen;
  for (const auto& sg : obs.sightings) {
    std::vector<Quality> any, clear;
    bool person = false;
    for (const auto& q : sg.qualities) {
      if (q.confidence < kGlimpsed) continue;
      any.push_back(q);
      if (q.confidence >= kSeenClearly) clear.push_back(q);
      if (q.key == "kind" && q.tag == "person") person = true;
    }
    if (any.empty() || person) continue;
    seen.push_back(Seen{make_set(mem_.qs, any, kSkipKeys), sg.x, sg.y, !clear.empty()});
  }
  // Each place's anchors seen now, and the clear things seen that are like
  // nothing she knows where they are.
  std::map<PlaceId, int> anchors_seen, anchors_of;
  int unknown = 0;
  std::vector<bool> known(seen.size(), false);
  for (const auto& kv : mem_.places) {
    for (const auto& entry : kv.second) {
      if (!anchor(entry)) continue;
      anchors_of[kv.first]++;
      const QualitySet st = mem_.entity(entry.id).stable();
      bool hit = false;
      for (size_t i = 0; i < seen.size(); ++i) {
        if (dist(entry.x, entry.y, seen[i].x, seen[i].y) >= 1.f) continue;
        if (set_similarity(mem_.qs, st, seen[i].q) < 0.6f) continue;
        hit = true;
        known[i] = true;
      }
      if (hit) anchors_seen[kv.first]++;
    }
    // Any thing she knows there, stay-put or not, accounts for a sighting.
    for (const auto& entry : kv.second) {
      if (mem_.entity(entry.id).person) continue;
      for (size_t i = 0; i < seen.size(); ++i)
        if (!known[i] && dist(entry.x, entry.y, seen[i].x, seen[i].y) < 1.5f &&
            set_similarity(mem_.qs, mem_.entity(entry.id).stable(), seen[i].q) >= 0.5f)
          known[i] = true;
    }
  }
  // What should be in view from here, in the place she thinks she is in.
  int expected = 0;
  const float reach = sight_range_ - 0.2f;  // she has seen things clearly this far off: nearer ones should be in sight
  std::vector<const PlaceEntry*> unseen_here;
  for (const auto& entry : mem_.places[cur]) {
    if (!anchor(entry) || dist(obs.x, obs.y, entry.x, entry.y) > reach || !in_clear_view(obs, entry.x, entry.y)) continue;
    expected++;
    bool there = false;
    for (const auto& sn : seen) there = there || dist(entry.x, entry.y, sn.x, sn.y) < 1.f;
    if (!there) unseen_here.push_back(&entry);
  }
  // A clear thing like nothing she knows where it is. Not one just like a
  // thing of this place that is missing from its spot: that is the same
  // thing, moved.
  for (size_t i = 0; i < seen.size(); ++i) {
    if (!seen[i].clear_thing || known[i]) continue;
    bool moved_here = false;
    for (const PlaceEntry* u : unseen_here)
      moved_here = moved_here || set_similarity(mem_.qs, mem_.entity(u->id).stable(), seen[i].q) >= 0.9f;
    if (!moved_here) unknown++;
  }
  const int here = anchors_seen[cur];
  // Another place explains what she sees better: she is there.
  PlaceId best = cur;
  int best_n = here;
  for (const auto& kv : anchors_seen) {
    if (kv.first == cur) continue;
    // One of its things where it should be is enough when none of this
    // place's things are in sight; else two (or all it has).
    const int need = here == 0 ? 1 : std::min(2, anchors_of[kv.first]);
    if (kv.second >= need && kv.second > best_n) {
      best = kv.first;
      best_n = kv.second;
    }
  }
  if (best != cur) {
    std::vector<std::string> names;
    for (const auto& entry : mem_.places[best])
      if (anchor(entry) && names.size() < 3) {
        for (const auto& sn : seen)
          if (dist(entry.x, entry.y, sn.x, sn.y) < 1.f) {
            names.push_back(mem_.name_of(entry.id));
            break;
          }
      }
    place_switches_++;
    journal_.log(now_, "I know this place: " + place_name(best) + " (" + join_words(names) + (names.size() == 1 ? " is" : " are") + " here)");
    return best;
  }
  // None of what should be in view here is, and things she does not know
  // are: somewhere she has not been.
  if (here == 0 && expected >= 1 && unknown >= 1) {
    PlaceId fresh = 0;
    for (const auto& kv : mem_.places) fresh = std::max(fresh, kv.first + 1);
    mem_.places[fresh];
    new_places_++;
    journal_.log(now_, "a place I have not been before (none of what I expect to see here is here, and things I do not know are): I call it " +
                           place_name(fresh));
    return fresh;
  }
  // Unsure: what should be here is not, and nothing tells her where she is.
  if (here == 0 && expected >= 1) place_doubt_ = true;
  return cur;
}

// ---------------------------------------------------------------- novelty (iteration 13)

bool Mind::presses(const Need& n) const {
  // (Quest 26, "Call out, then wait": not the need of someone she cannot get to and is leaving be for now. She has
  // told them, and there is nothing she can do for them until the wait is over or they come to her.)
  return n.serious() && (n.status == NeedStatus::Unasked || n.status == NeedStatus::Accepted || n.status == NeedStatus::Offered) && !person_let_be(n.person);
}

bool Mind::someone_in_serious_need() const {
  return std::any_of(affect_.needs.begin(), affect_.needs.end(), [this](const Need& n) { return presses(n); });
}

void Mind::set_aside_goal() {
  // What she was doing waits, judged neither way, to be looked at again
  // afterwards: the one thing set aside is the first one, so a second
  // interruption on top of it does not lose the task underneath.
  if (!has_goal_) return;
  if (!has_interrupted_) {
    has_interrupted_ = true;
    interrupted_ = goal_;
    interrupted_phrase_ = goal_.act == Act::Explore ? std::string("looking around") : intent_phrase(goal_, false);
    journal_.log(now_, "setting aside what I was doing: " + interrupted_phrase_ + " (no credit or blame for it)");
  }
  abandon_goal_habit();
  has_goal_ = false;
}

std::vector<EntityId> Mind::owners() const {
  std::vector<EntityId> out;
  for (const auto& e : mem_.entities)
    if (e.person && e.owner()) out.push_back(e.id);
  return out;
}

bool Mind::trusted_as_owner(const TrustRecord& t) const {
  // Known and trusted (iteration 14): a good dealing with her on record (the
  // claim itself is none), their word standing, never a push, and trust at
  // kOwnerTrust or more. Faith sets where a stranger starts, so without the
  // dealing a trusting Tifa would take anyone's word for it.
  const int good = t.asked + t.truths + t.promises_kept + t.deeds();
  return good > 0 && !t.word_set_aside && t.forced == 0 && t.score(virtues_.faith) >= kOwnerTrust;
}

void Mind::tend_owners() {
  // A claim to own her, taken once she trusts them (iteration 14).
  for (const auto& t : mem_.entities) {
    if (!t.person || !t.owner_claimed() || t.owner()) continue;  // the tag's marks (Quest 6): no record brought back for this
    auto& e = mem_.entity(t.id);
    if (!trusted_as_owner(e.trust())) continue;
    e.trust().owner = true;
    e.trust().owner_claimed = false;
    journal_.log(now_, "now that I know " + mem_.name_of(e.id) + " better, I take " + mem_.name_of(e.id) + " for my owner, as they said");
  }
}

EntityId Mind::authority_now(std::string* why) const {
  // Whose orders she is under right now: the person she is holding still for,
  // following, or giving room to; else her owner (iteration 14); else someone
  // in view the body marks as an authority figure (a uniform, someone the
  // others are listening to). Their word must stand: someone caught out
  // gives no orders she takes. why, when asked for: "order", "owner" or
  // "figure".
  auto because = [&](const char* w) {
    if (why) *why = w;
  };
  auto stands = [&](EntityId id) {
    return id != kNoEntity && id < static_cast<EntityId>(mem_.entities.size()) && mem_.entity(id).person && !mem_.entity(id).trust().word_set_aside;
  };
  if (clock_ < hold_until_ && stands(hold_for_)) {
    because("order");
    return hold_for_;
  }
  for (const auto& n : affect_.needs)
    if (n.request && n.status == NeedStatus::Accepted && (n.state == "follow" || n.state == "called" || n.state == "sent-away") && stands(n.person)) {
      because("order");
      return n.person;
    }
  // Her owner in view (iteration 14): a standing authority, asked first even
  // with no order given. The nearest, if more than one.
  const Visible* owner = nullptr;
  for (const auto& v : visible_)
    if (stands(v.id) && mem_.entity(v.id).trust().owner && (!owner || v.distance < owner->distance)) owner = &v;
  if (owner) {
    because("owner");
    return owner->id;
  }
  // Out of the eyes' view but here a moment ago, within call (a camera sees
  // only what is in front of it): her owner still, asked all the same.
  EntityId near_owner = kNoEntity;
  float near_d = kShoutRange;
  for (const auto& e : mem_.entities) {
    if (!e.person || !e.owner() || e.last_place != place_ || e.seen == 0 || now_ - e.last_seen > kOwnerOutOfViewTicks || !stands(e.id)) continue;
    const float d = dist(last_x_, last_y_, e.lx, e.ly);
    if (d <= near_d) {
      near_d = d;
      near_owner = e.id;
    }
  }
  if (near_owner != kNoEntity) {
    because("owner");
    return near_owner;
  }
  const Visible* figure = nullptr;
  for (const auto& v : visible_)
    if (stands(v.id) && mem_.has_trait(v.id, "role", "authority") && (!figure || v.distance < figure->distance)) figure = &v;
  if (figure) {
    because("figure");
    return figure->id;
  }
  // An authority figure out of the eyes' view but here a moment ago, within
  // call (iteration 14), as her owner is: a camera that faced elsewhere when
  // it came does not make the person in charge someone else.
  EntityId near_figure = kNoEntity;
  float figure_d = kShoutRange;
  for (const auto& e : mem_.entities) {
    if (!e.person || e.last_place != place_ || e.seen == 0 || !mem_.has_trait(e.id, "role", "authority") || !stands(e.id) ||
        now_ - e.last_seen > kOwnerOutOfViewTicks)
      continue;
    const float d = dist(last_x_, last_y_, e.lx, e.ly);
    if (d <= figure_d) {
      figure_d = d;
      near_figure = e.id;
    }
  }
  if (near_figure != kNoEntity) because("figure");
  return near_figure;
}

std::string Mind::novelty_short() const {
  return novelty_.thing != kNoEntity ? mem_.name_of(novelty_.thing) : novelty_.what;
}

std::string Mind::novelty_why_not() const {
  // Why going to see it is not for her to do, whoever asks (iteration 13):
  // a thing she knows to be a hazard, or is too afraid of; a noise from
  // right by such a thing, or from where she fell. Empty: nothing against it.
  const float avoid_th = virtues_.avoid_threshold();
  if (novelty_.thing != kNoEntity) {
    const auto& t = mem_.entity(novelty_.thing);
    float conf = 0.f;
    std::string how;
    if (known_hazard(t, &conf, &how)) return how;
    if (t.specific_fear > avoid_th) return "I am too afraid of it";
    return "";
  }
  if (!novelty_.placed) return "";
  for (const auto& e : mem_.entities) {
    if (e.seen == 0 || e.last_place != place_ || e.person) continue;
    float conf = 0.f;
    std::string how;
    if (e.specific_fear <= avoid_th && !known_hazard(e, &conf, &how)) continue;
    if (dist(e.lx, e.ly, novelty_.x, novelty_.y) < std::max(1.5f, berth_of(e, personality_.threat)) + 0.6f) return "it came from right by " + mem_.name_of(e.id);
  }
  for (const auto& hs : hazard_spots_)
    if (dist(hs.x, hs.y, novelty_.x, novelty_.y) < 2.f) return "it came from where I fell";
  return "";
}

void Mind::notice_novelty(const Observation& obs) {
  // Something unexpected her senses pick up (iteration 13): a noise, or a
  // thing or person now in a spot she has looked at before with nothing
  // there, once she has been in the place a while. It takes all her focus:
  // what she was doing is set aside, judged neither way, until she has
  // decided what to do about it. Not while an emergency has her, nor while
  // someone needs her: then it is noted for later, and care comes first.
  for (auto it = keep_away_until_.begin(); it != keep_away_until_.end();) {
    if (it->second <= clock_) it = keep_away_until_.erase(it);
    else ++it;
  }
  // What her ears heard, and (iteration 15) a voice from where nobody can be
  // seen, to be looked for as a noise is.
  std::vector<Sound> sounds = obs.sounds;
  sounds.insert(sounds.end(), voice_sounds_.begin(), voice_sounds_.end());
  voice_sounds_.clear();
  // The floor she has had in view with nothing on it, as of her last look at
  // it: a thing there now was not there when she looked. Cells a step wide,
  // well within the eyes' range (kLookedRange). A sighting or a
  // glimpse in a cell takes it off the list (so someone she could not make
  // out, taken for a stranger after a few looks, is not "new": their cell
  // was never empty), and an empty cell in view goes back on. Judged against
  // the cells as they stood before this tick's sightings.
  LookedFloor& floor = looked_cells_[place_];
  auto& cells = floor.clean;
  auto update_cells = [&]() {
    for (const auto& v : visible_)
      for (int cx = static_cast<int>(std::floor(v.x - 1.f)); cx <= static_cast<int>(std::floor(v.x + 1.f)); ++cx)
        for (int cy = static_cast<int>(std::floor(v.y - 1.f)); cy <= static_cast<int>(std::floor(v.y + 1.f)); ++cy)
          if (dist(v.x, v.y, static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f) < 1.f) cells.erase({cx, cy});
    // Something that caught her eye in an empty cell (seen only roughly, not
    // yet a thing she knows): the cell was clean when it came, remembered a
    // moment, so that the thing it turns out to be is still "not there before".
    for (const auto& g : glimpses_)
      for (int cx = static_cast<int>(std::floor(g.x - 1.f)); cx <= static_cast<int>(std::floor(g.x + 1.f)); ++cx)
        for (int cy = static_cast<int>(std::floor(g.y - 1.f)); cy <= static_cast<int>(std::floor(g.y + 1.f)); ++cy)
          if (dist(g.x, g.y, static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f) < 1.f) {
            if (cells.erase({cx, cy}) > 0 && !floor.glimpsed_clean.count({cx, cy})) floor.glimpsed_clean[{cx, cy}] = clock_;
          }
    for (auto it = floor.glimpsed_clean.begin(); it != floor.glimpsed_clean.end();) {
      if (clock_ - it->second > 20) it = floor.glimpsed_clean.erase(it);
      else ++it;
    }
    const int r = static_cast<int>(kLookedRange) + 1;
    const int cx0 = static_cast<int>(std::floor(obs.x)), cy0 = static_cast<int>(std::floor(obs.y));
    for (int cx = cx0 - r; cx <= cx0 + r; ++cx)
      for (int cy = cy0 - r; cy <= cy0 + r; ++cy) {
        if (cells.count({cx, cy})) continue;
        const float x = static_cast<float>(cx) + 0.5f, y = static_cast<float>(cy) + 0.5f;
        if (dist(obs.x, obs.y, x, y) > kLookedRange || !in_clear_view(obs, x, y)) continue;
        // The whole cell in view, corners and all (iteration 14): someone at
        // its edge, just out of a camera's view, is not empty floor. And
        // nothing seen in front of it (iteration 16): floor behind a box is
        // not floor she has seen.
        const float x0 = static_cast<float>(cx), y0 = static_cast<float>(cy);
        if (!in_clear_view(obs, x0, y0) || !in_clear_view(obs, x0 + 1.f, y0) || !in_clear_view(obs, x0, y0 + 1.f) || !in_clear_view(obs, x0 + 1.f, y0 + 1.f)) continue;
        bool something = false;
        for (const auto& v : visible_) something = something || dist(v.x, v.y, x, y) < 1.f;
        for (const auto& g : glimpses_) something = something || dist(g.x, g.y, x, y) < 1.f;
        if (!something) cells.insert({cx, cy});
      }
  };
  const bool busy = !emergencies_.empty() || someone_in_serious_need();
  const bool following_now = (follow_holds_ && follow_.who != kNoEntity) || lead_.who != kNoEntity;  // Quest 20: anything unexpected waits while she follows someone
                                                                                                        // (Quest 21: or takes someone to what they need)
  auto to_later = [&](EntityId thing, float x, float y, const std::string& what, const std::string& key) {
    if (later_keys_.count(key)) return;
    later_keys_.insert(key);
    later_.push_back(Later{thing, x, y, what, obs.t, key, clock_});
    if (thing != kNoEntity) later_wait_until_[thing] = clock_ + kLaterTicks;
  };
  // Where a sound came from (iteration 14): a place; a direction only, with
  // a guess at kGuessRange along it until she has looked; or nowhere she can
  // tell. Which way her head faces, in degrees (+x when the body does not say).
  const float head = obs.view.known ? std::atan2(obs.view.dy, obs.view.dx) * 57.29578f : 0.f;
  const bool camera = obs.view.known && obs.view.fov < 360.f;
  auto wrap = [](float a) {
    while (a > 180.f) a -= 360.f;
    while (a <= -180.f) a += 360.f;
    return a;
  };
  struct Heard2 {
    std::string what, key;
    float x = 0.f, y = 0.f;
    bool placed = false, directed = false, front_back = false;
    float bearing = 0.f, back = 0.f;
  };
  auto place_sound = [&](const Sound& sd) {
    Heard2 h2;
    if (sd.placed && sd.kind == "call") {  // Quest 20: someone calling her, from where she can see nobody
      h2.placed = true;
      h2.x = sd.x;
      h2.y = sd.y;
      h2.what = fmt("someone calling me from over by (%.0f, %.0f), whom I cannot see", lx(sd.x), sd.y);
      h2.key = fmt("call %.0f,%.0f", sd.x, sd.y);
    } else if (sd.placed) {
      h2.placed = true;
      h2.x = sd.x;
      h2.y = sd.y;
      h2.what = fmt(sd.kind == "voice" ? "a voice over by (%.0f, %.0f), from someone I cannot see" : "a noise over by (%.0f, %.0f)", lx(sd.x), sd.y);
      h2.key = fmt("sound %.0f,%.0f", sd.x, sd.y);
    } else if (sd.has_bearing) {
      h2.directed = h2.placed = true;
      h2.front_back = sd.front_back;
      h2.bearing = wrap(sd.relative ? head + sd.bearing : sd.bearing);
      // A stereo pair's other answer: the mirror across the line through her ears.
      const float rel = wrap(h2.bearing - head);
      h2.back = wrap(head + 180.f - rel);
      float gx = obs.x + kGuessRange * std::cos(h2.bearing / 57.29578f), gy = obs.y + kGuessRange * std::sin(h2.bearing / 57.29578f);
      if (obs.extent.known) {
        gx = std::max(obs.extent.xmin + 0.3f, std::min(obs.extent.xmax - 0.3f, gx));
        gy = std::max(obs.extent.ymin + 0.3f, std::min(obs.extent.ymax - 0.3f, gy));
      }
      h2.x = gx;
      h2.y = gy;
      // Said by which way her head faces; with no head to go by (the body
      // does not say), by where along the bearing she guesses it was.
      const std::string side = !obs.view.known ? fmt("somewhere toward (%.0f, %.0f)", lx(gx), gy) + (sd.front_back ? ", or the other way" : "")
                               : sd.front_back ? (rel > 20.f ? "my left" : rel < -20.f ? "my right" : "ahead of me, or behind me")
                                               : (std::fabs(rel) <= 30.f ? "ahead of me" : rel > 150.f || rel < -150.f ? "behind me" : rel > 0.f ? "my left" : "my right");
      h2.what = "a noise from " + side;
      h2.key = fmt("sound %.0f,%.0f", gx, gy);
    } else {
      h2.x = obs.x;
      h2.y = obs.y;
      h2.what = "a noise, from where I cannot tell";
      h2.key = "sound ?";
    }
    return h2;
  };
  // New things on clean floor (iteration 13) are judged a tick later
  // (iteration 14): a thing seen moving by then may be coming at someone,
  // and a danger comes first.
  std::vector<EntityId> due;
  for (auto it = pending_new_.begin(); it != pending_new_.end();) {
    // On the move toward someone a step or two (iteration 15): judged when
    // she can tell whether it keeps coming, a tick at a time.
    if (it->second == clock_ - 1 && watch_ && watch_thing_ == it->first) {
      it->second = clock_;
      ++it;
      continue;
    }
    if (it->second == clock_ - 1) due.push_back(it->first);
    if (it->second < clock_) it = pending_new_.erase(it);
    else ++it;
  }
  if (clock_ - place_since_ >= kSettledTicks)
    for (const auto& v : visible_) {
      if (!v.is_new || v.id == mem_.dock) continue;
      const std::pair<int, int> cell{static_cast<int>(std::floor(v.x)), static_cast<int>(std::floor(v.y))};
      if (cells.count(cell) || floor.glimpsed_clean.count(cell)) pending_new_[v.id] = clock_;
    }
  bool call_now = false;  // Quest 20: someone calling her comes before something unexpected she is looking into
  if (has_novelty_ && calls_answered_ && !novelty_.call && !following_now)
    for (const auto& sd : sounds) call_now = call_now || sd.kind == "call";
  if (call_now) resolve_novelty(novelty_short() + " can wait: someone is calling me", true);
  if (has_novelty_) {
    // One thing at a time: a second noise while she is at it is noted for later.
    for (const auto& sd : sounds) {
      const Heard2 h2 = place_sound(sd);
      if (h2.placed && h2.key != novelty_.key && !later_keys_.count(h2.key)) {
        to_later(kNoEntity, h2.x, h2.y, h2.what, h2.key);
        journal_.log(now_, "another noise " + h2.what.substr(8) + ": one thing at a time; I will look into it when I am free");
      }
    }
    update_cells();
    return;
  }
  // The candidates: the loudest noise first, else the first thing that was not there before.
  bool found = false;
  Novelty n;
  for (const auto& sd : sounds) {
    if (found && (n.call || (sd.kind != "call" && sd.level <= n.level))) continue;  // (Quest 20: a call first)
    found = true;
    const Heard2 h2 = place_sound(sd);
    n = Novelty{};
    n.call = sd.kind == "call";
    n.what = h2.what;
    n.heard_as = h2.what;
    n.key = h2.key;
    n.x = h2.x;
    n.y = h2.y;
    n.placed = h2.placed;
    n.level = sd.level;
    n.directed = h2.directed;
    n.guessed = h2.directed;
    n.bearing = h2.bearing;
    n.back = h2.back;
    n.front_back = h2.front_back;
    n.head0 = head;
    // How long she looks for where it came from: along the bearing (and its
    // mirror), or round the room for a noise from nowhere she can tell; with
    // eyes that see all round, only what is in sight now.
    n.search = sd.placed ? 0 : !camera ? 1 : n.directed ? (n.front_back ? 4 : 2) : 4;
    // A noise from nowhere she can tell, with someone in view within reach
    // of a danger she knows of (iteration 14): her eyes stay on them, and
    // what she can see from there is all the looking she does. A look round
    // takes her eyes off them four ticks, and a kick heard that way let the
    // ball reach Jo more often than one not heard at all.
    if (camera && !sd.placed && !n.directed) {
      const Visible* keep = nullptr;
      for (const auto& v : visible_)
        if (mem_.entity(v.id).person && near_danger(v.x, v.y) && (!keep || v.distance < keep->distance)) keep = &v;
      if (keep) {
        n.search = 1;
        n.kept_on = keep->id;
      }
    }
    n.search_step = 0;
    const float first = n.directed ? n.bearing : head;
    n.look_x = obs.x + kGuessRange * std::cos(first / 57.29578f);
    n.look_y = obs.y + kGuessRange * std::sin(first / 57.29578f);
    if (const Visible* kv = n.kept_on != kNoEntity ? visible_of(n.kept_on) : nullptr) {
      n.look_x = kv->x;
      n.look_y = kv->y;
    }
  }
  if (!found)
    for (EntityId id : due) {
      const Visible* v = visible_of(id);
      if (!v) continue;  // seen once and gone from sight: nothing to go by
      found = true;
      n = Novelty{};
      n.thing = v->id;
      n.what = mem_.name_of(v->id) + (mem_.entity(v->id).person ? ", who was not here before" : ", which was not here before");
      n.key = "new " + std::to_string(v->id);
      n.x = v->x;
      n.y = v->y;
      break;
    }
  update_cells();
  if (!found) return;
  if (!busy && lead_.who != kNoEntity && n.thing == lead_.who) return;  // Quest 21: whom she is helping is nothing to look into
  if (busy || following_now) {
    if (n.placed && !later_keys_.count(n.key)) {
      to_later(n.thing, n.x, n.y, n.thing != kNoEntity ? mem_.name_of(n.thing) : n.what, n.key);
      journal_.log(now_, n.what + ": not now, " +
                             (someone_in_serious_need() ? std::string("someone needs me")
                                                        : !busy ? (lead_.who != kNoEntity && !(follow_holds_ && follow_.who != kNoEntity) ? "I am helping " + mem_.name_of(lead_.who)
                                                                                                                                          : "I am following " + mem_.name_of(follow_.who))
                                                                : std::string("something more pressing")) +
                             "; I will look into it when I am free");
    }
    return;
  }
  n.since = clock_;
  n.phase = 0;
  if (n.call) {  // Quest 20: someone calling her: she goes to see who, nothing to ask about first
    n.phase = 3;
    n.decided_by = "called";
  }
  novelty_ = n;
  has_novelty_ = true;
  novelties_++;
  tribe_seen_.clear();
  tribe_looked_for_.clear();
  tribe_watch_logged_ = false;
  if (!n.call) {
    journal_.log(now_, "something unexpected takes my attention: " + n.what);
    spark(kWonder, 0.3f);
  }
  if (n.thing == kNoEntity && !n.call) spark(kFear, (0.1f + 0.2f * n.level) * (0.5f + personality_.threat));  // a start
  if (has_goal_ && goal_.act != Act::Retreat) {
    set_aside_goal();
    novelty_.pushed = true;
  } else if (has_goal_) {
    abandon_goal_habit();  // backing away is not a task to go back to
    has_goal_ = false;
  }
  interrupt_now_ = true;
}

EntityId Mind::source_where_looked(const Observation& obs, float dir_x, float dir_y, float cone) const {
  // What she sees in the direction (dir_x, dir_y) within `cone` degrees (or
  // anywhere, cone 180) that could have made a noise: a thing new now or a
  // tick ago first, then one just moved or on the move, then a person.
  const EntityId none = kNoEntity;
  EntityId best = none;
  int best_rank = 0;
  float best_off = 1e9f;
  const float dl = std::sqrt(dir_x * dir_x + dir_y * dir_y);
  for (const auto& v : visible_) {
    if (v.id == mem_.dock) continue;
    const float dx = v.x - obs.x, dy = v.y - obs.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    float off = 0.f;
    if (cone < 180.f) {
      if (d < 1e-3f || dl < 1e-6f) continue;
      const float c = (dx * dir_x + dy * dir_y) / (d * dl);
      off = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
      if (off > cone) continue;
    }
    const auto& e = mem_.entity(v.id);
    int rank = 0;
    if (pending_new_.count(v.id)) rank = 3;  // not here before
    else if (v.is_new) rank = 2;             // seen for the first time
    else {
      auto sa = surprised_at_.find(v.id);
      float vx = 0.f, vy = 0.f;
      const bool moving = motion_of(v.id, vx, vy) && vx * vx + vy * vy >= 0.01f;
      auto mo = motion_.find(v.id);
      const bool moved = mo != motion_.end() && mo->second.moved_at >= 0 && obs.t - mo->second.moved_at <= 2;
      if ((sa != surprised_at_.end() && clock_ - sa->second <= 2) || ((moving || moved) && !e.person)) rank = 2;
      else if (e.person && cone < 180.f) rank = 1;
    }
    if (rank == 0) continue;
    if (rank > best_rank || (rank == best_rank && off < best_off)) {
      best = v.id;
      best_rank = rank;
      best_off = off;
    }
  }
  return best;
}

const Glimpse* Mind::glimpse_that_way(const Observation& obs, float dx, float dy, float cone) const {
  // Something seen only from the corner of her eye in the direction (dx, dy),
  // within `cone` degrees (anywhere, at 180): the one nearest that line.
  const Glimpse* gl = nullptr;
  float best_off = 1e9f;
  const float dl = std::sqrt(dx * dx + dy * dy);
  for (const auto& g : glimpses_) {
    const float gx = g.x - obs.x, gy = g.y - obs.y;
    const float gd = std::sqrt(gx * gx + gy * gy);
    float off = 0.f;
    if (cone < 180.f) {
      if (gd < 1e-3f || dl < 1e-6f) continue;
      const float c = (gx * dx + gy * dy) / (gd * dl);
      off = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
      if (off > cone) continue;
    }
    if (off < best_off) {
      best_off = off;
      gl = &g;
    }
  }
  return gl;
}

void Mind::take_as_source(EntityId src) {
  // What she saw that way is taken for where the noise came from (iteration
  // 14): a thing, which the unexpected is about from now on, or a person,
  // by whom it was.
  Novelty& n = novelty_;
  const Visible* v = visible_of(src);
  if (!v) return;
  const auto& e = mem_.entity(src);
  const bool fresh = pending_new_.count(src) > 0;
  n.search = 0;
  n.found_at = clock_;
  n.guessed = false;
  n.placed = true;
  n.x = v->x;
  n.y = v->y;
  if (!e.person) {
    n.thing = src;
    n.what = mem_.name_of(src) + (fresh ? ", which was not here before" : "");
    n.key = fresh ? "new " + std::to_string(src) : fmt("sound %.0f,%.0f", v->x, v->y);
    journal_.log(now_, "it came from " + mem_.name_of(src) + (fresh ? ", which was not here before" : ""));
    pending_new_.erase(src);
  } else {
    n.what = "a noise over by " + mem_.name_of(src);
    n.key = fmt("sound %.0f,%.0f", v->x, v->y);
    journal_.log(now_, "it came from over by " + mem_.name_of(src));
  }
}

void Mind::search_for_source(const Observation& obs) {
  // Looking for where a sound came from (iteration 14): along its bearing
  // (two ticks, so her head has turned), then its mirror behind her if a
  // stereo pair heard it; or, for a noise from nowhere she can tell, round
  // the room with a camera on her head: ahead, left, behind, right.
  Novelty& n = novelty_;
  auto unit = [](float deg, float& x, float& y) {
    x = std::cos(deg / 57.29578f);
    y = std::sin(deg / 57.29578f);
  };
  float dx = 1.f, dy = 0.f, cone = 180.f;
  const bool camera = obs.view.known && obs.view.fov < 360.f;
  if (n.directed) {
    unit(n.front_back && n.search_step >= 2 ? n.back : n.bearing, dx, dy);
    cone = 25.f;
  } else if (camera) {
    // What is in view now is whatever she was looking at: anywhere in it counts.
    cone = 180.f;
  }
  EntityId src = source_where_looked(obs, dx, dy, cone);
  // With a stereo pair, the front answer seen empty for two ticks, her eyes
  // search the mirror; what she sees in front still counts. Eyes that see
  // all round see both answers at once.
  if (src == kNoEntity && n.directed && n.front_back && (n.search_step >= 2 || !camera)) {
    float fx = 1.f, fy = 0.f;
    unit(n.search_step >= 2 ? n.bearing : n.back, fx, fy);
    src = source_where_looked(obs, fx, fy, 25.f);
  }
  if (src != kNoEntity) {
    take_as_source(src);
    return;
  }
  // Something that way caught only from the corner of her eye: her eyes go
  // to it, to make it out (a tick more of looking, twice at most).
  if ((camera || focusing_eyes_) && n.glimpse_looks < 2)
    if (const Glimpse* gl = glimpse_that_way(obs, dx, dy, cone)) {
      n.glimpse_looks++;
      n.look_x = gl->x;
      n.look_y = gl->y;
      return;
    }
  n.search--;
  n.search_step++;
  if (n.search > 0) {
    float lx = 1.f, ly = 0.f;
    if (n.directed) unit(n.front_back && n.search_step >= 2 ? n.back : n.bearing, lx, ly);
    else {
      static const float kTurns[4] = {0.f, 90.f, 180.f, -90.f};
      unit(n.head0 + kTurns[std::min(n.search_step, 3)], lx, ly);
    }
    n.look_x = obs.x + kGuessRange * lx;
    n.look_y = obs.y + kGuessRange * ly;
    return;
  }
  // A stereo pair's two answers, both looked at and nothing seen: the one
  // with a wall closer than she can see was empty for sure, so it came from
  // the other way (iteration 14).
  if (n.directed && n.front_back && camera && obs.extent.known) {
    auto free_way = [&](float deg) {
      const float ux = std::cos(deg / 57.29578f), uy = std::sin(deg / 57.29578f);
      float d = 1e9f;
      if (ux > 1e-4f) d = std::min(d, (obs.extent.xmax - obs.x) / ux);
      if (ux < -1e-4f) d = std::min(d, (obs.extent.xmin - obs.x) / ux);
      if (uy > 1e-4f) d = std::min(d, (obs.extent.ymax - obs.y) / uy);
      if (uy < -1e-4f) d = std::min(d, (obs.extent.ymin - obs.y) / uy);
      return d;
    };
    if (free_way(n.bearing) < sight_range_ && free_way(n.back) >= sight_range_) {
      std::swap(n.bearing, n.back);
      float gx = obs.x + kGuessRange * std::cos(n.bearing / 57.29578f), gy = obs.y + kGuessRange * std::sin(n.bearing / 57.29578f);
      gx = std::max(obs.extent.xmin + 0.3f, std::min(obs.extent.xmax - 0.3f, gx));
      gy = std::max(obs.extent.ymin + 0.3f, std::min(obs.extent.ymax - 0.3f, gy));
      n.x = gx;
      n.y = gy;
      n.key = fmt("sound %.0f,%.0f", gx, gy);
    }
  }
  if (n.directed) journal_.log(now_, fmt("nothing I can see that way: I take it to be somewhere over by (%.0f, %.0f)", lx(n.x), n.y));
  else if (camera && n.kept_on != kNoEntity)
    journal_.log(now_, "I keep my eyes on " + mem_.name_of(n.kept_on) + ", near a danger, rather than look round: nothing I can see made it; I cannot tell where it came from");
  else if (camera) journal_.log(now_, "I looked round: nothing I can see made it; I cannot tell where it came from");
}

void Mind::resolve_novelty(const std::string& line, bool to_later) {
  if (!has_novelty_) return;
  if (!line.empty()) journal_.log(now_, line);
  if (to_later && novelty_.placed && !later_keys_.count(novelty_.key)) {
    later_keys_.insert(novelty_.key);
    later_.push_back(Later{novelty_.thing, novelty_.x, novelty_.y, novelty_.thing != kNoEntity ? mem_.name_of(novelty_.thing) : novelty_.what, now_, novelty_.key, clock_});
    if (novelty_.thing != kNoEntity) later_wait_until_[novelty_.thing] = clock_ + kLaterTicks;
  }
  const bool pushed = novelty_.pushed;
  has_novelty_ = false;
  novelty_ = Novelty{};
  tribe_watch_logged_ = false;
  tribe_seen_.clear();
  tribe_looked_for_.clear();
  // What it set aside is looked at again, by the vote: whether it still makes
  // sense is for the vote to say. (With an emergency on, that waits for the
  // emergency to be over, as ever.)
  if (pushed && has_interrupted_ && !has_goal_ && emergencies_.empty()) resume_check_ = true;
}

bool Mind::appraise_novelty(const Observation& obs, Intent& out) {
  // What to do about something unexpected, in a fixed order: the authority
  // she is under (asked, and obeyed within her virtues); then the tribe, what
  // the people around do about it; then her own appraisal, the vote as ever,
  // over the unexpected thing alone (that part is in choose). True: `out` is
  // what she does this tick (looking at it, waiting for an answer, watching
  // the others).
  Novelty& n = novelty_;
  auto look_at_it = [&]() {
    out = Intent{};
    out.act = Act::Wait;
    last_why_ = "something unexpected has my attention";
    last_basis_.clear();
    last_causes_.clear();
    last_for_.clear();
    last_against_.clear();
    return true;
  };
  if (someone_in_serious_need()) {
    resolve_novelty(novelty_short() + " can wait: someone needs me", true);
    return false;
  }
  // Where it came from, first (iteration 14): her head turns to it before
  // anything is decided, as anyone's does.
  if (n.search > 0) {
    search_for_source(obs);
    if (n.search > 0) return look_at_it();
  }
  // On her way to where she guesses it was (iteration 14): something that
  // was not here before, or on the move, that way is taken for its source.
  // So too, looking around for a noise she could not place, wherever her
  // eyes fall as she goes (all round, with eyes that see all round).
  const bool looking_round = n.phase == 4 && !n.placed && !n.directed && n.thing == kNoEntity;
  if (n.phase == 4 && (n.guessed || looking_round)) {
    float bx = std::cos(n.bearing / 57.29578f), by = std::sin(n.bearing / 57.29578f), cone = 25.f;
    if (looking_round) {
      const bool camera = obs.view.known && obs.view.fov < 360.f;
      bx = camera ? obs.view.dx : 1.f;
      by = camera ? obs.view.dy : 0.f;
      cone = camera ? 0.5f * obs.view.fov : 180.f;
    }
    const EntityId src = source_where_looked(obs, bx, by, cone);
    if (src != kNoEntity && !mem_.entity(src).person) {
      take_as_source(src);
    } else if (n.glimpse_looks < 2) {
      // Caught from the corner of her eye that way: a look, to make it out.
      if (const Glimpse* gl = glimpse_that_way(obs, bx, by, cone)) {
        n.glimpse_looks++;
        n.glimpse_at = clock_;
        n.look_x = gl->x;
        n.look_y = gl->y;
      }
    }
  }
  // A source found on the move (iteration 14): watched before anything else
  // is decided, until her eyes have it twice and can tell where it is going,
  // so that a thing coming at someone is a danger first (a kick heard as a
  // bearing used to send her eyes round the room for the others while the
  // ball rolled on at Jo).
  if (n.thing != kNoEntity && n.found_at >= 0 && clock_ - n.found_at <= 1 && n.phase <= 2 && !mem_.entity(n.thing).person) {
    const Visible* tv = visible_of(n.thing);
    float vx = 0.f, vy = 0.f;
    const bool known = motion_of(n.thing, vx, vy);
    const auto mo = motion_.find(n.thing);
    const bool moved = mo != motion_.end() && mo->second.moved_at >= 0 && obs.t - mo->second.moved_at <= 2;
    if (tv && (moved || (known && vx * vx + vy * vy >= 0.01f)) && !(known && clock_ > n.found_at)) {
      n.x = tv->x;
      n.y = tv->y;
      return look_at_it();
    }
  }
  if (n.phase == 0) {
    std::string why;
    const EntityId a = authority_now(&why);
    if (a != kNoEntity) {
      n.asked = a;
      n.asked_at = clock_;
      n.phase = 1;
      const std::string name = mem_.name_of(a);
      to_say_.push_back(PendingSay{a, "", name + (n.thing == kNoEntity ? ", did you hear that? Should I go and see?" : ", something over there. Should I go and see?")});
      // Her owner, with no order given (iteration 14): asked first all the same.
      journal_.log(now_, why == "owner" ? name + " is my owner: I ask " + name + " first about it"
                                        : name + " is who I take my orders from here: I keep to them and ask about it");
      return look_at_it();
    }
    n.phase = 2;
    n.tribe_since = clock_;
    tribe_watch_logged_ = false;
  }
  if (n.phase == 1) {
    if (clock_ - n.asked_at <= kAskTicks) return look_at_it();
    journal_.log(now_, mem_.name_of(n.asked) + " did not say: I go by what the others do");
    n.phase = 2;
    n.tribe_since = clock_;
    tribe_watch_logged_ = false;
  }
  if (n.phase == 2) {
    // The tribe: the people in view who are not giving her orders. How each
    // moves about the unexpected thing, watched for a moment: toward it,
    // away from it, or neither. Most of them decide. (A noise she cannot
    // place has no "toward": then only nobody minding it can be seen.)
    std::vector<const Visible*> others;
    for (const auto& v : visible_)
      if (mem_.entity(v.id).person && v.id != n.thing && v.id != n.asked) others.push_back(&v);
    if (others.empty() && tribe_seen_.empty()) {
      // With a camera, nobody in view is not nobody here (iteration 14): a
      // look round first, toward each side of her not seen since it came, a
      // tick each; the watch starts from whoever she finds.
      if (obs.view.known && obs.view.fov < 360.f && n.tribe_looks < kLookAboutSides) {
        // First where someone was a moment ago, out of view now (iteration
        // 14): the nearest such spot not looked at yet; then the sides of
        // her not seen since it came.
        const EntityId none = kNoEntity;
        EntityId who = none;
        float wx = 0.f, wy = 0.f, wd = 1e9f;
        for (const auto& e : mem_.entities) {
          if (!e.person || e.seen == 0 || e.last_place != place_ || visible_of(e.id) || e.id == n.thing || e.id == n.asked) continue;
          if (now_ - e.last_seen > kTribeLookTicks || in_view(obs, e.lx, e.ly) || tribe_looked_for_.count(e.id)) continue;
          const float d = dist(obs.x, obs.y, e.lx, e.ly);
          if (d < wd) {
            wd = d;
            who = e.id;
            wx = e.lx;
            wy = e.ly;
          }
        }
        const int side = who != none ? -1 : stalest_side(n.since);
        if (who != none || side >= 0) {
          n.tribe_looks++;
          if (who != none) {
            tribe_looked_for_.insert(who);
            n.look_x = wx;
            n.look_y = wy;
          } else {
            const float a = static_cast<float>(side) * (6.2831853f / static_cast<float>(kLookAboutSides));
            n.look_x = obs.x + 3.f * std::cos(a);
            n.look_y = obs.y + 3.f * std::sin(a);
          }
          n.glimpse_at = clock_;
          n.tribe_since = clock_ + 1;
          if (n.tribe_looks == 1) journal_.log(now_, "nobody in view: I look round for the others");
          return look_at_it();
        }
      }
      journal_.log(now_, "nobody is here to go by: I make up my own mind");
      n.phase = 3;
      return false;
    }
    if (!tribe_watch_logged_) {
      tribe_watch_logged_ = true;
      journal_.log(now_, "I watch what the others do about it");
    }
    for (const Visible* v : others) {
      auto& seen = tribe_seen_[v->id];  // in view at all counts as watched
      if (!n.placed) continue;
      const float dx = n.x - v->x, dy = n.y - v->y;
      const float d = std::sqrt(dx * dx + dy * dy);
      if (d < 1e-3f) continue;
      // Where they look (iteration 14): facing it, within 30 degrees, is
      // taking notice of it, even standing still.
      if (v->has_facing && (v->fx * dx + v->fy * dy) / d >= 0.866f) seen.facing_it++;
      float vx = 0.f, vy = 0.f;
      if (!motion_of(v->id, vx, vy)) continue;
      const float closing = (vx * dx + vy * dy) / d;  // how fast they close on it, a tick
      seen.closing = std::max(seen.closing, closing);
      seen.leaving = std::min(seen.leaving, closing);
    }
    if (clock_ - n.tribe_since < kTribeTicks) return look_at_it();
    // Going to it, moving off it, looking at it without moving (iteration
    // 14: they have noticed it, and that is a reason to go and see), or
    // taking no notice. Most of them decide; keeping away wins over looking.
    int toward = 0, away = 0, looking = 0, ignore = 0;
    for (const auto& kv : tribe_seen_) {
      if (kv.second.closing >= 0.15f) toward++;
      else if (kv.second.leaving <= -0.15f) away++;
      else if (kv.second.facing_it >= 2) looking++;
      else ignore++;
    }
    n.decided_by = "tribe";
    if (toward + looking > away && toward + looking >= ignore) {
      const std::string why_not = novelty_why_not();
      const std::string they = toward >= looking ? "the others go to see it" : "the others are all looking at it";
      if (!why_not.empty()) {
        novelty_by_[1]++;
        resolve_novelty(they + ", but " + why_not + ": that is not for me to do", false);
        return false;
      }
      journal_.log(now_, they + (toward >= looking ? ": so do I" : ": I go and see"));
      n.phase = 3;
      return false;
    }
    if (away > toward + looking && away >= ignore) {
      // Keep away from it as they do, for a while: a thing loses its approach
      // and touch, a spot is kept clear of, as the place of a fall is.
      novelty_by_[1]++;
      if (n.thing != kNoEntity) keep_away_until_[n.thing] = clock_ + kKeepAwayTicks;
      else if (n.placed) hazard_spots_.push_back(HazardSpot{n.x, n.y, clock_ + kKeepAwayTicks});
      const bool close = n.placed && dist(obs.x, obs.y, n.x, n.y) < 2.5f;
      const EntityId thing = n.thing;
      const float x = n.x, y = n.y;
      resolve_novelty("the others keep away from it: so do I" + std::string(close ? ", and I step back" : ""), false);
      if (close) {
        out = Intent{};
        out.act = Act::Retreat;
        out.target = thing;
        out.tx = x;
        out.ty = y;
        last_why_ = "keeping away from it, as the others do";
        last_basis_.clear();
        last_causes_ = "conformity";
        last_for_ = {"conformity"};
        last_against_.clear();
        return true;
      }
      return false;
    }
    novelty_by_[1]++;
    resolve_novelty("nobody around minds it: no big deal; I will look into it when I am free", true);
    return false;
  }
  return false;  // phase 3: the vote, over the unexpected thing (in choose); phase 4: going to see, a goal like any other
}

void Mind::tend_later(const Observation& obs) {
  // Her list for when she is free (iteration 13). A thing on it she is right
  // by now, with her eyes on it, or a spot she is standing at, is looked into
  // by being there. A thing gone from where it was, or one she has come to
  // fear, comes off the list: nothing to look into, or not for her.
  for (size_t i = 0; i < later_.size();) {
    const Later& L = later_[i];
    bool done = false, drop = false;
    const bool closer = L.key.compare(0, 7, "closer ") == 0;  // iteration 15: the closer look itself settles these (recognize)
    // Set out to see about it three times and never got there (Quest 7): she
    // lets it be, as she does a part of a room she cannot get to. (A spot by
    // a hot box's berth stayed on her list a whole tower life, and while it
    // was there, nothing else on that floor was worth a look.)
    if (L.tries >= 3 && !(later_pursuing_ && later_index_ == i)) {
      journal_.log(now_, "I have set out to see about " + L.what + " three times and not got there: I let it be");
      drop_later(i);
      continue;
    }
    if (L.thing != kNoEntity) {
      const auto& e = mem_.tag(L.thing);  // the tag alone (Quest 6)
      if (gone_.count(L.thing) || e.specific_fear > virtues_.avoid_threshold() || (closer && !closer_.count(L.thing))) drop = true;
      else if (const Visible* v = visible_of(L.thing)) done = !closer && v->clear && v->distance <= 1.2f;
    } else {
      done = dist(obs.x, obs.y, L.x, L.y) < 0.6f;
    }
    if (!done && !drop) {
      ++i;
      continue;
    }
    if (done) {
      looked_later_++;
      journal_.log(now_, "looked into " + L.what + " from before");
    }
    drop_later(i);
  }
}

void Mind::drop_later(size_t i) {
  if (i >= later_.size()) return;
  later_keys_.erase(later_[i].key);
  later_.erase(later_.begin() + static_cast<std::ptrdiff_t>(i));
  if (later_pursuing_ && later_index_ == i) later_pursuing_ = false;
  else if (later_pursuing_ && later_index_ > i) later_index_--;
}

void Mind::finish_later() {
  later_pursuing_ = false;
  if (later_index_ >= later_.size()) return;
  const Later L = later_[later_index_];
  looked_later_++;
  journal_.log(now_, "looked into " + L.what + " from before");
  later_keys_.erase(L.key);
  later_.erase(later_.begin() + static_cast<std::ptrdiff_t>(later_index_));
}

void Mind::note_falsehood(EntityId person, const std::string& what) {
  // A lie and an honest mistake alike (decided in iteration 8): either way
  // they may say untrue things again, so their word is set aside and what
  // they say is checked. No ill will comes of it: liking and trust in how
  // they treat her are untouched.
  auto& t = mem_.entity(person).trust();
  t.falsehoods++;
  const bool already = t.word_set_aside;
  t.word_set_aside = true;
  journal_.log(now_, mem_.name_of(person) + " " + what + ": that was not true" +
                         (already ? "; their word was already set aside"
                                  : "; I set their word aside and will check what they tell me until they do something good (no hard feelings)"));
}

void Mind::note_deed(EntityId person, const std::string& what, bool already_said) {
  // A good deed brings back a word set aside, though the untruth stays on
  // their record, so their word counts for less than before.
  auto& t = mem_.entity(person).trust();
  if (already_said && !t.word_set_aside) return;
  std::string line = mem_.name_of(person) + " " + what + ": a good deed";
  if (t.word_set_aside) {
    t.word_set_aside = false;
    line += fmt("; I take their word again, though it counts for less now (%.0f%%: untrue ", 100.0 * t.word()) +
            times_words(t.falsehoods) + (t.truths > 0 ? ", true " + times_words(t.truths) : std::string()) + ")";
  }
  journal_.log(now_, line);
}

void Mind::review_their_promises() {
  for (size_t i = 0; i < their_promises_.size();) {
    TheirPromise& pr = their_promises_[i];
    const bool here = visible_of(pr.person) != nullptr;
    const std::string name = mem_.name_of(pr.person);
    bool settled = false;
    if (pr.kind == "come back") {
      // Gone: not where she last saw them, though she is in that room to see.
      // If she is the one who went elsewhere, she cannot tell either way.
      const auto& who = mem_.entity(pr.person);
      if (!here && who.last_place == place_) {
        pr.left = true;
      } else if (here && pr.left) {
        mem_.entity(pr.person).trust().promises_kept++;
        spark(kJoy, 0.3f);
        note_deed(pr.person, "came back as they said they would");
        settled = true;
      }
    }
    if (!settled && clock_ > pr.due) {
      if (pr.kind == "come back" && !pr.left) {
        journal_.log(now_, name + " said they would come back, but never went away: nothing to keep");
      } else {
        mem_.entity(pr.person).trust().promises_broken++;
        spark(kSadness, 0.2f);  // let down: a little low, never angry
        note_falsehood(pr.person, pr.kind == "come back" ? "said they would come back, and did not" : "said they would plug me in, and did not");
      }
      settled = true;
    }
    if (settled) their_promises_.erase(their_promises_.begin() + static_cast<std::ptrdiff_t>(i));
    else ++i;
  }
}

// ---------------------------------------------------------------- her word

Mind::Promise* Mind::promise_to(EntityId person, const std::string& state) {
  for (auto& p : promises_)
    if (p.person == person && (state.empty() || p.state == state)) return &p;
  return nullptr;
}

const Mind::Promise* Mind::promise_to(EntityId person, const std::string& state) const {
  for (const auto& p : promises_)
    if (p.person == person && (state.empty() || p.state == state)) return &p;
  return nullptr;
}

void Mind::settle_promise(size_t index, const std::string& outcome, const std::string& why) {
  const Promise p = promises_[index];
  promises_.erase(promises_.begin() + static_cast<std::ptrdiff_t>(index));
  const std::string name = mem_.name_of(p.person);
  if (outcome == "kept") {
    promises_kept_++;
    spark(kJoy, 0.3f);
    journal_.log(now_, "kept my word to " + name + ": " + why);
  } else if (outcome == "broken") {
    promises_broken_++;
    // Guilt: go back, make amends, apologise. Said to them when next in earshot.
    spark(kGuilt, 0.7f);
    guilt_toward_ = p.person;
    owe_apology_.insert(p.person);
    journal_.log(now_, "broke my word to " + name + ": " + why + "; I feel sorry for it");
  } else {
    promises_moot_++;
    journal_.log(now_, "my promise to " + name + " is moot: " + why);
  }
}

// A promise outlives the need it was made about only as a broken one: when
// the need goes away first, nothing was owed any more; when the need stands
// and the time to come back has long passed, her word was not kept.
void Mind::review_promises() {
  for (size_t i = 0; i < promises_.size();) {
    const Promise& p = promises_[i];
    const Need* n = find_need(p.person, p.state);
    if (!n || n->status == NeedStatus::Resolved) {
      const Need* other = active_need(p.person);
      settle_promise(i, "moot", other && other->status != NeedStatus::Declined ? "things have changed: they look " + other->state + " now"
                                                                                : "they no longer need it");
      continue;
    }
    if (n->status != NeedStatus::NotNow) {  // they came to her first: nothing left to keep
      settle_promise(i, "moot", n->status == NeedStatus::Accepted || n->asked ? "they asked me themselves" : "things moved on without me");
      continue;
    }
    if (clock_ > p.due + 60) {
      settle_promise(i, "broken", "I never went back while they still needed me");
      continue;
    }
    ++i;
  }
}

void Mind::update_needs(const Observation& obs) {
  // People who do not want her charity may leave (2 November, the user's
  // direction): someone who walks away from her offer without answering
  // (open, or made and not answered) is let go, as a "no" is: the need is
  // declined, worth nothing either way, no following, and no asking again
  // until something changes (a new state, or a word from them). Walking
  // away: a heading she has seen them keep (kHeadingSteps), pointing away
  // from her, and out of speaking distance by now. Someone she has not
  // offered anything has refused nothing. (Serious harm seconds away is
  // still acted on: that is not charity's to let go.)
  for (auto& n : affect_.needs) {
    if (n.request || !(n.status == NeedStatus::Offered || (n.status == NeedStatus::Unasked && n.offers > 0))) continue;
    const Visible* v = visible_of(n.person);
    if (!v || v->distance <= kOfferRange + 0.5f) continue;
    auto m = motion_.find(n.person);
    if (m == motion_.end() || m->second.steady < kHeadingSteps || !m->second.trusted) continue;
    const float ax = v->x - obs.x, ay = v->y - obs.y;
    if (ax * m->second.pvx + ay * m->second.pvy <= 0.f) continue;  // not away from her
    n.status = NeedStatus::Declined;
    let_go_++;
    if (has_goal_ && goal_.target == n.person) {
      abandon_goal_habit();  // their leaving, not her doing: no credit or blame
      has_goal_ = false;
    }
    journal_.log(now_, mem_.name_of(n.person) + " walked away from my offer without answering: they do not want my help now; I let them go (worth nothing either way)");
  }
  // An offer that got no answer is not a no: after a while it is asked again.
  for (auto& n : affect_.needs)
    if (n.status == NeedStatus::Offered && clock_ - n.last_offer > 10) n.status = NeedStatus::Unasked;
  // What people said about things is taken for a while, not for ever.
  for (auto& e : mem_.entities)
    e.claims.erase(std::remove_if(e.claims.begin(), e.claims.end(),
                                  [&](const EntityRecord::Claim& c) { return clock_ - c.when > 100; }),
                   e.claims.end());
  // Requests resolve by their own rules: a call is answered by arriving, being
  // sent away by leaving; following lasts until they say so; none lasts forever.
  for (auto& n : affect_.needs) {
    if (!n.request || n.status != NeedStatus::Accepted) continue;
    const Visible* v = visible_of(n.person);
    const std::string name = mem_.name_of(n.person);
    if (n.state == "called" && v && v->distance <= 1.3f) {
      n.status = NeedStatus::Resolved;
      charity_relief_ = std::max(charity_relief_, 0.4f);  // a request honoured: some good done (2 November)
      journal_.log(now_, "I came when " + name + " called");
    } else if (n.state == "sent-away" && v && v->distance >= 4.f) {
      n.status = NeedStatus::Resolved;
      charity_relief_ = std::max(charity_relief_, 0.4f);
      journal_.log(now_, "I left " + name + " alone as they asked");
    } else if ((n.state == "sent-away" && !v) ||
               (clock_ - n.since > (n.state == "follow" ? 400 : 60) && !(follow_holds_ && n.state == "follow" && n.person == follow_.who) &&
                !(n.state == "find" && n.person == lead_.who))) {
      // (Quest 20: a follow she holds lasts until released, not for a while.)
      // Over without Tifa's doing (they went out of sight, or it has been a while): no credit.
      n.status = NeedStatus::Resolved;
      superseded_.emplace_back(n.person, n.state);
      journal_.log(now_, "letting " + name + "'s request go" + (v ? ": it has been a while" : ": they are out of sight"));
    }
  }
  // Quest 26, part two (the user, 25 November: "an end to a need nobody can
  // be found for"): someone she saw troubled and has not seen for a long
  // while (kNeedUnseenTicks of the world's time: as long as all her waits
  // for someone she cannot get to, one after the other). How they were then
  // says little of how they are now, and she has not found them: what they
  // needed is let go, worth nothing either way, until she sees them again.
  // (Before, such a need stood until she saw them all right: for good, when
  // she never did, and in her memory from run to run.)
  if (needs_end_)
    for (auto& n : affect_.needs) {
      if (n.request || (n.status != NeedStatus::Unasked && n.status != NeedStatus::Offered && n.status != NeedStatus::Accepted)) continue;
      if (visible_of(n.person)) continue;
      const EntityRecord& p = mem_.tag(n.person);
      // (Both: not seen for that long, and the need that old by her own clock. Someone who asked her for help from
      // where she could not see them is not seen at all, and their need is as old as their word.)
      if (now_ - p.last_seen <= kNeedUnseenTicks || clock_ - n.since <= kNeedUnseenTicks) continue;
      n.status = NeedStatus::Resolved;
      superseded_.emplace_back(n.person, n.state);
      needs_unfound_++;
      journal_.log(now_, "it has been a long while since I saw " + mem_.name_of(n.person) + " (" + n.state +
                             "), and I have not found them: I let what they needed go until I see them again (worth nothing either way)");
    }
  for (const auto& v : visible_) {
    auto& p = mem_.entity(v.id);
    if (!p.person) continue;
    const std::string name = mem_.name_of(v.id);
    const std::string& state = p.current_state();
    if (state.empty() || state == "normal") {
      for (auto& n : affect_.needs) {
        if (n.person != v.id || n.status == NeedStatus::Resolved || n.request) continue;
        if (n.status == NeedStatus::Accepted && n.helped) {
          journal_.log(now_, name + " is back to normal after my help: need resolved");
          relief_mastery_ += 0.3f;
          charity_relief_ = 1.f;  // good done: the standing want is met (2 November)
          p.liking = std::min(1.f, p.liking + 0.1f);  // a good moment together
          // Help that worked: glad, and she says so.
          spark(kJoy, 0.6f);
          if (v.distance <= kHearRange) to_say_.push_back(PendingSay{v.id, "", "I am glad you are all right now."});
        } else {
          // Someone else was beside them as it ended: they helped, and she saw
          // it (a good deed, iteration 8). Otherwise it ended fine on its own:
          // mild states that keep doing that become usual for this person;
          // serious ones never do.
          EntityId helper = kNoEntity;
          if (n.severity >= 0.4f)
            for (const auto& hv : visible_)
              if (hv.id != v.id && mem_.entity(hv.id).person && dist(hv.x, hv.y, v.x, v.y) <= 1.5f) {
                helper = hv.id;
                break;
              }
          if (helper != kNoEntity) {
            mem_.entity(helper).trust().helped_others++;
            spark(kJoy, 0.2f);
            note_deed(helper, "helped " + name + " (" + n.state + ")");
          } else {
            p.benign_states()[n.state]++;
            if (!n.serious() && p.benign_states()[n.state] >= 3 && !p.usual_states().count(n.state)) {
              p.usual_states().insert(n.state);
              journal_.log(now_, "\"" + n.state + "\" is usual for " + name + ": no more offers for it");
            } else {
              journal_.log(now_, name + " is back to normal on their own (" + n.state + ")");
            }
          }
        }
        // They are all right: the worry for them lifts at once (relief, not reward).
        feelings_.spark[kWorry] *= 0.2f;
        n.status = NeedStatus::Resolved;
      }
      continue;
    }
    if (p.usual_states().count(state)) continue;
    if (find_need(v.id, state)) continue;
    // A new unusual state. Any need for a different state is superseded: the
    // change is the person's, not the last action's, so neither the old need
    // going nor the new one coming is credited to it.
    for (auto& n : affect_.needs)
      if (n.person == v.id && !n.request && n.status != NeedStatus::Resolved) {
        // Getting worse while she was helping: help that failed. A loss, felt;
        // still not blamed on what she did.
        if (n.helped && severity_of(state) > n.severity) spark(kSadness, 0.4f);
        n.status = NeedStatus::Resolved;
        superseded_.emplace_back(n.person, n.state);
      }
    Need n;
    n.person = v.id;
    n.state = state;
    n.severity = severity_of(state);
    n.since = clock_;
    affect_.needs.push_back(n);
    journal_.log(now_, name + " looks " + state + fmt(" (severity %.1f): possible need", n.severity));
  }
  review_promises();
  review_their_promises();
  // Keep the list small.
  affect_.needs.erase(std::remove_if(affect_.needs.begin(), affect_.needs.end(),
                                     [](const Need& n) { return n.status == NeedStatus::Resolved; }),
                      affect_.needs.end());
}

float Mind::fear_estimate(const EntityRecord& e) const {
  float f = e.specific_fear;
  if (e.suspected != kNoEntity && !e.verified_not) f = std::max(f, 0.8f * mem_.entity(e.suspected).specific_fear);
  if (e.person) return f;  // people are feared one by one, never by what they look like
  // Fear borrowed from qualities is discounted by what Tifa knows of this
  // very thing: each safe contact with it counts against the resemblance.
  float qf = mem_.quality_fear_max(e.stable()) * 0.7f * (e.verified_not ? 0.4f : 1.f);
  if (e.specific_fear <= 0.f) qf /= 1.f + static_cast<float>(e.touched);
  float fe = std::max(f, qf);
  // Someone said it is safe: their word eases the fear, as far as their word
  // has been good. A warning adds a little fear of its own.
  float assurance = 0.f, warning = 0.f;
  for (const auto& c : e.claims) {
    if (c.person < 0 || c.person >= static_cast<EntityId>(mem_.entities.size())) continue;
    const auto& t = mem_.entity(c.person).trust();
    const float weight = t.score(virtues_.faith) * t.word();
    if (c.safe) assurance = std::max(assurance, weight);
    else warning = std::max(warning, weight);
  }
  fe *= 1.f - 0.6f * assurance;
  fe = std::max(fe, 0.25f * warning);
  return fe;
}

// The fear a thing stirs falls off with distance: full at touching range,
// about a third of that two and a half steps further out.
float Mind::felt_fear_at(const EntityRecord& e, float distance, float threat) const {
  return (0.5f + threat) * fear_estimate(e) * std::exp(-std::max(0.f, distance - kTouchRange) / 2.5f);
}

// The berth: how far Tifa keeps from a feared thing. It is where the fear it
// stirs falls to a level she can live with, so it grows with the fear and
// with her temperament: a calm Tifa passes a stove that burnt her once at
// arm's length, a wary one keeps the width of the room. Walking and backing
// away both use it, so she never backs out of a place she just chose to be.
constexpr float kBerthComfort = 0.15f;  // the fear level she can live with
constexpr float kMaxBerth = 3.f;        // a room's worth: more would wall off a small kitchen

float Mind::berth_of(const EntityRecord& e, float threat) const {
  const float at_touch = felt_fear_at(e, kTouchRange, threat);
  if (at_touch <= kBerthComfort) return 0.f;
  return std::min(kMaxBerth, kTouchRange + 1.2f * std::log(at_touch / kBerthComfort));
}

// Giving feared things a wide berth: a thing that hurt Tifa shapes the way
// she walks, not just where she stops.
EntityId Mind::feared_on_the_way(float x0, float y0, float x1, float y1, float threat) const {
  EntityId worst = kNoEntity;
  float worst_margin = 0.f;
  for (const auto& e : mem_.entities) {
    if (e.seen == 0) continue;  // wherever it was last seen, in this room or the next
    // Distance from the thing to the segment.
    const float dx = x1 - x0, dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    float t = len2 > 1e-6f ? ((e.lx - x0) * dx + (e.ly - y0) * dy) / len2 : 0.f;
    t = std::max(0.f, std::min(1.f, t));
    const float px = x0 + t * dx, py = y0 + t * dy;
    const float d = dist(px, py, e.lx, e.ly);
    // No berth is wider than kMaxBerth: a thing that far from the way is no
    // matter, and its fear need not be worked out (Quest 6: with thousands of
    // things known on other floors, this loop was most of the tick).
    if (d >= kMaxBerth) continue;
    const float berth = berth_of(e, threat);
    if (berth <= 0.f) continue;
    // A way that only grazes the berth (she is standing on its edge) is clear:
    // a way round from there would be a step to where she already is.
    if (berth - d < 0.1f) continue;
    if (d < berth && berth - d > worst_margin) {
      worst_margin = berth - d;
      worst = e.id;
    }
  }
  return worst;
}

bool Mind::detour(float x0, float y0, float& x1, float& y1, EntityId around, const Observation& obs, float threat) const {
  const auto& e = mem_.entity(around);
  const float berth = berth_of(e, threat);
  // Going round it got her nowhere lately (Quest 7): no way round it from here.
  auto nw = no_way_round_.find(around);
  if (nw != no_way_round_.end() && clock_ < nw->second) return false;
  // A destination inside the berth cannot be reached by going round: the
  // fear's cost and whatever is worth braving it decide, not the route.
  if (dist(x1, y1, e.lx, e.ly) < berth) return false;
  // Round the berth on a circle a little outside it (iteration 8). From out
  // here the way to that circle is a tangent, which never cuts inside the
  // berth; standing on the circle already, the next point is a step further
  // round. Of the two ways round, the one that makes the whole way shorter,
  // unless the room's edge puts its point back inside the berth or it is by
  // where the body fell; if neither way works there is no way round.
  const float r = berth + 0.3f;
  const float px = x0 - e.lx, py = y0 - e.ly;
  const float d = std::sqrt(px * px + py * py);
  const float a0 = std::atan2(py, px);
  const bool on_circle = d <= r + 0.45f;
  const float swing = on_circle ? std::min(1.2f, 1.f / r) : std::acos(std::min(1.f, r / std::max(d, 1e-3f)));
  float best = 1e9f, bx = 0.f, by = 0.f;
  bool found = false;
  for (int side = 0; side < 2; ++side) {
    const float a = a0 + (side == 0 ? swing : -swing);
    float wx = e.lx + r * std::cos(a), wy = e.ly + r * std::sin(a);
    if (obs.extent.known) {  // the way round stays inside the room
      wx = std::max(obs.extent.xmin + 0.5f, std::min(obs.extent.xmax - 0.5f, wx));
      wy = std::max(obs.extent.ymin + 0.5f, std::min(obs.extent.ymax - 0.5f, wy));
    }
    if (dist(wx, wy, e.lx, e.ly) < berth) continue;  // the edge of the room put it back inside
    bool near_fall = false;  // and not by where the body fell: that spot is kept clear of
    for (const auto& hs : hazard_spots_) near_fall = near_fall || dist(hs.x, hs.y, wx, wy) < 2.f;
    if (near_fall) continue;
    float way = dist(x0, y0, wx, wy) + dist(wx, wy, x1, y1);
    // A way round that passes another feared thing's berth (Quest 7): the
    // other side, unless it does too. (With two feared boxes side by side
    // she went round one, then the other, a tick each, and never arrived:
    // the headset's last minutes, and a tower life's battery.)
    const EntityId first = feared_on_the_way(x0, y0, wx, wy, threat), second = feared_on_the_way(wx, wy, x1, y1, threat);
    if ((first != kNoEntity && first != around) || (second != kNoEntity && second != around)) way += 10.f;
    if (way < best) {
      best = way;
      bx = wx;
      by = wy;
      found = true;
    }
  }
  if (!found) return false;
  x1 = bx;
  y1 = by;
  return true;
}

// The leg to send the body on now: the goal itself, or, when the straight
// way passes a feared thing, the point to go via first. The goal keeps its
// own destination and stand-off; a via point is simply walked to.
Intent Mind::leg_toward(const Intent& goal, const Observation& obs, EntityId* around_out, float threat) const {
  if (around_out) *around_out = kNoEntity;
  if (!is_move(goal.act) || goal.act == Act::Retreat) return goal;
  const EntityId around = feared_on_the_way(obs.x, obs.y, goal.tx, goal.ty, threat);
  if (around == kNoEntity || around == goal.target) return goal;
  Intent leg = goal;
  if (!detour(obs.x, obs.y, leg.tx, leg.ty, around, obs, threat)) return goal;
  // Already at the way-round point (the body counts a point this close as
  // reached): carry on to the goal itself.
  if (dist(obs.x, obs.y, leg.tx, leg.ty) <= 0.45f) return goal;
  leg.stop_at = 0.f;  // a point on the way is reached, not stood off from
  if (around_out) *around_out = around;
  return leg;
}

float Mind::caution(const EntityRecord& e, float threat) const {
  return (0.5f + threat) * mem_.quality_fear_max(e.stable());
}

float Mind::warmth(const EntityRecord& e) const {
  // Trust (faith plus their record) and shared good moments, less any fear.
  return clamp01(0.6f * e.trust().score(virtues_.faith) + 0.4f * e.liking - e.specific_fear);
}

void Mind::feel(const Observation& obs) {
  Affect& a = affect_;
  relief_curiosity_ = 0.f;
  // relief_mastery_ may already carry resolved-help relief from update_needs.

  // What the last action taught.
  if (has_prev_ && is_touch(prev_intent_.act) && obs.body.contact && prev_intent_.target != kNoEntity) {
    const auto& e = mem_.entity(prev_intent_.target);
    if (obs.body.pain < 0.2f) {
      const float habit = 1.f / static_cast<float>((e.touched + 1) * (e.touched + 1));  // the same thing again teaches less
      relief_curiosity_ += 0.3f * habit;
      relief_mastery_ += 0.2f * habit;
      if (e.verified_not && e.touched == 0) relief_curiosity_ += 0.15f;  // a puzzle resolved
    }
  }

  // Quest 14: a push her hand felt taught her what the thing does under a
  // hand and how hard it is to move: the first most of all, a second (a
  // harder push of a thing that did not give) less.
  if (has_prev_ && prev_intent_.act == Act::Push && obs.body.contact && pushed_.at == clock_ && pushed_.target == prev_intent_.target && obs.body.pain < 0.2f) {
    const int n = std::max(1, mem_.tag(pushed_.target).pushed);
    const float habit = 1.f / static_cast<float>(n * n);
    relief_curiosity_ += 0.25f * habit;
    relief_mastery_ += 0.2f * habit;
  }

  if (has_goal_ && goal_.act == Act::Explore && dist(obs.x, obs.y, goal_.tx, goal_.ty) < 0.6f)
    relief_curiosity_ += 0.1f;  // had a look around
  // Several new things at once are one surprise, not three: the relief is capped.
  a.deficit[kCuriosity] = clamp01(a.deficit[kCuriosity] + 0.01f - std::min(0.3f, 0.3f * surprise_) - relief_curiosity_);
  a.deficit[kMastery] = clamp01(a.deficit[kMastery] + 0.002f - relief_mastery_);
  // Company: being near someone trusted eases attachment, more so the warmer
  // the history with them. Strangers count a little; friends count more.
  float company = 0.f;
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    if (e.person && e.trust().score(virtues_.faith) >= 0.5f) company = std::max(company, 0.03f + 0.04f * warmth(e));
  }
  a.deficit[kAttachment] = company > 0.f ? std::max(0.f, a.deficit[kAttachment] - company)
                                         : std::min(1.f, a.deficit[kAttachment] + 0.003f);
  a.deficit[kAutonomy] = std::max(0.f, a.deficit[kAutonomy] - 0.01f);
  a.refresh_from_needs();
  // Her drive is charity (2 November): a standing want that builds with
  // time since she last did someone some good, eased by doing good. Content
  // when she knows she can be charitable: with someone in view the means
  // are at hand (1), with someone seen here a moment ago half so, and
  // nobody about leaves the want in full. What the vote sees as the charity
  // deficit is the greater of the needs in front of her (as ever) and the
  // want shown; the reward counts needs alone, so no memory changes for it.
  charity_want_ = clamp01(charity_want_ + kCharityRise - charity_relief_);
  charity_relief_ = 0.f;
  tend_explore_want();  // Quest 6
  // The means at hand: someone in view, or seen here a moment ago (a camera
  // on her head loses people as it turns: within kCharityHereTicks they are
  // as good as in view, and the sweep of her head glances at them), count in
  // full; someone seen here within kCharityNearTicks, by half.
  float means = 0.f;
  for (const auto& e : mem_.entities) {
    if (!e.person || e.seen == 0 || e.specific_fear > 0.3f) continue;
    if (visible_of(e.id) || (e.last_place == place_ && now_ - e.last_seen <= kCharityHereTicks)) means = 1.f;
    else if (e.last_place == place_ && now_ - e.last_seen <= kCharityNearTicks) means = std::max(means, 0.5f);
  }
  charity_means_ = means;
  a.deficit[kCharity] = std::max(a.deficit[kCharity], charity_shown());

  felt_fear_now();
  a.fear[kCausingHarm] = 0.f;  // hard rules keep harm off the table; no learned term yet
  a.pain = obs.body.pain;
  // Tired appears once, at the floor, and stays until the battery is back up:
  // the drive is flat, and it does not flicker as the way home lengthens and
  // shortens with every step.
  const bool below_floor = reflex_ == ReflexState::Tired || reflex_ == ReflexState::WindDown || reflex_ == ReflexState::Hibernate ||
                           (!obs.body.docked && obs.body.battery <= tired_floor_);
  if (below_floor && !tired_latched_ && !obs.body.docked) {
    tired_latched_ = true;
    latch_battery_ = obs.body.battery;  // Quest 7: what the trip home costs from here is learned when she docks
    journal_.log(now_, tired_floor_ >= 100.f ? std::string("tired: I need the dock now, however full I am, from this far away")
                                             : fmt("tired: %.0f%% is as low as I can let it go from here", tired_floor_));
  }
  if (tired_latched_ && (obs.body.battery >= 99.f || (obs.body.docked && obs.body.battery > tired_floor_ + 20.f))) {
    tired_latched_ = false;
    dock_hunt_said_ = false;  // iteration 15.1: said again next time she is tired without a dock she knows of
  }
  a.tired = tired_latched_ ? reflex_cfg_.tired_level : 0.f;  // flat: never rises or falls
  relief_mastery_ = 0.f;
}

void Mind::felt_fear_now() {
  float fear = 0.f;
  fear_source_ = kNoEntity;
  for (const auto& v : visible_) {
    const auto& e = mem_.entity(v.id);
    if (fear_estimate(e) <= 0.f) continue;
    float f = felt_fear_at(e, v.distance);
    // A deliberate careful approach half-silences the fear while the standoff holds.
    if (has_goal_ && goal_.act == Act::ApproachCautiously && goal_.target == v.id) f *= 0.5f;
    if (f > fear) {
      fear = f;
      fear_source_ = v.id;
    }
  }
  affect_.fear[kSelfDamage] = clamp01(fear);
}

void Mind::learn(const Observation& obs) {
  if (!has_prev_) return;
  // Quest 13: a reach that met nothing, known as such by her body sense, is
  // not a touch: nothing was touched, so nothing is learned of touching the
  // thing, and it is worth as much to try again, leaning in. (Without the
  // body sense it is stored as a tick lived, as it always was.)
  if (feels_body() && is_reach(prev_intent_.act) && !obs.body.contact && !obs.body.pushed && !obs.body.fell && prev_intent_.target != kNoEntity &&
      prev_intent_.target < static_cast<EntityId>(mem_.entities.size()) && !mem_.tag(prev_intent_.target).person)
    return;
  // A need that only just appeared is not the last action's doing, in either
  // direction: it is left out of this step's reward and of the memory of it.
  std::vector<NeedKey> fresh = superseded_;
  for (const auto& n : affect_.needs)
    if (n.since == clock_) fresh.emplace_back(n.person, n.state);
  // Pain that was someone's doing, or a bump against a wall, says nothing
  // about the thing the action was aimed at: it is left out of the credit.
  Affect after = affect_;
  if (hurt_by_person_ || obs.body.collision || obs.body.fell) after.pain = prev_affect_.pain;
  after.tired = prev_affect_.tired;  // tiredness is the battery's doing, never the last action's
  // Fear that rose or fell because Tifa came nearer to a feared thing, or
  // left it behind, is that thing's doing. It counts for an action aimed at
  // the thing (backing away from it, going up to it) and for nothing else:
  // otherwise the dock she walks to gets the credit for the stove she leaves.
  const bool fear_about_target = prev_intent_.target != kNoEntity &&
                                 (prev_intent_.target == fear_source_ || prev_intent_.target == prev_fear_source_);
  if (!fear_about_target) after.fear[kSelfDamage] = prev_affect_.fear[kSelfDamage];
  const float r = reward(prev_affect_, after, weights_, virtues_.temperance, fresh);

  Experience ex;
  ex.q = prev_q_;
  ex.entity = prev_intent_.target;
  ex.act = prev_intent_.act;
  for (int d = 0; d < kDriveCount; ++d) ex.d_drive[d] = prev_affect_.deficit[d] - after.deficit[d];
  for (int f = 0; f < kFearCount; ++f) ex.d_fear[f] = prev_affect_.fear[f] - after.fear[f];
  need_deltas(prev_affect_, after, fresh, ex.d_drive[kCharity], ex.d_fear[kWorseOff]);
  ex.d_pain = std::max(0.f, after.pain - prev_affect_.pain);
  ex.reward = r;
  // How strongly it was felt sets how long it is kept (never what it is worth):
  // the outcome itself, and the strongest feeling of the moment.
  float felt_now = 0.f;
  feelings_.strongest(0.f, &felt_now);
  if (ex.d_pain > 0.3f) felt_now = 1.f;  // a hurt is felt at once, whatever the feelings were a moment ago
  ex.intensity = std::fabs(r) + 2.f * ex.d_pain + 0.5f * felt_now;
  // The goal under way: what it brings is what its habit is judged on, and
  // what drift judges it on (iteration 8).
  const bool of_goal = has_goal_ && prev_intent_.act == goal_.act && prev_intent_.target == goal_.target;
  if (goal_habit_open_ && of_goal) goal_habit_reward_ += r;
  if (goal_open_ && of_goal) {
    goal_reward_ += r;
    if (ex.d_pain > 0.07f) goal_hurt_ = true;
  }
  ex.first = ex.last = now_;
  ex.place = place_;
  // Quest 14: what the act did to the thing. A push her hand felt: what the
  // thing did, and how hard it was to move.
  if (ex.act == Act::Push && pushed_.at == clock_ && pushed_.target == ex.entity) {
    ex.did = pushed_.did;
    ex.heft = pushed_.heft;
  }
  // Which world she lived it in (never read by a choice), and how far each
  // letter of her temperament tipped the choice behind it.
  ex.worlds[world_] = 1;
  if (of_goal)
    for (int l = 0; l < 4; ++l) ex.tip[l] = goal_tip_[l];
  // Is it new? Nothing like it ever hurt her before: this very thing never
  // did, and no lived memory of anything like it carries pain. (Drift asks.)
  bool novel = ex.entity == kNoEntity || mem_.entity(ex.entity).hurt_count == 0;
  for (const auto& m : mem_.experiences) {
    if (!novel) break;
    if (!m.imagined && m.d_pain > 0.07f && set_similarity(mem_.qs, m.q, ex.q) >= personality_.match_threshold()) novel = false;
  }
  mem_.store(ex, 0.9f);
  if (std::fabs(r) > 0.05f)
    journal_.log(now_, "learned: " + intent_phrase(prev_intent_, false) + fmt(" -> reward %+.2f", r));
  score_expectation(ex, obs);

  if (ex.entity == kNoEntity) return;
  auto& e = mem_.entity(ex.entity);
  const float threat = personality_.threat;
  // A careful touch takes a fraction of what a full touch would: what it
  // teaches is read back up to the full strength. That is what it is for.
  const float felt = ex.act == Act::TouchCarefully && obs.body.contact ? std::min(1.f, ex.d_pain / 0.3f) : ex.d_pain;
  if (felt > 0.3f && !hurt_by_person_) {
    // Hurt: fear of this thing, and of each of its qualities, in one shot.
    // (A person who hurt Tifa is feared as that person only, in notice_body.)
    const float gain = 0.5f + threat;
    e.hurt_count++;
    e.specific_fear = clamp01(e.specific_fear + gain * felt * (1.f - e.specific_fear));
    e.liking = std::max(0.f, e.liking - 0.3f);
    if (!e.person) {
      for (QualityId q : prev_q_) {
        auto& qf = mem_.qfear[q];
        qf.fear = clamp01(qf.fear + gain * felt * 0.8f * (1.f - qf.fear));
        qf.confirmations++;
      }
    }
    journal_.log(now_, "hurt by " + mem_.name_of(ex.entity) + fmt(" (pain %.2f): I fear it now (%.2f)", ex.d_pain, e.specific_fear) +
                           (ex.act == Act::TouchCarefully ? " (a light touch; a full one would be worse)" : "") +
                           (e.person ? "" : ", and everything it is like, a little"));
    feelings_.spark_to(kFear, std::min(1.f, (0.5f + threat) * felt));  // shaken, for a while
  } else if (is_touch(ex.act) && obs.body.contact) {
    // A good moment with the thing itself: its own fear fades, and fear comes
    // off the qualities it shares with feared things, in proportion.
    const float positive = clamp01(std::max(r, 0.f) + 0.2f);
    const float before = e.specific_fear;
    e.specific_fear = std::max(0.f, e.specific_fear - 0.3f * positive * (1.f - 0.5f * threat));
    e.liking = std::min(1.f, e.liking + 0.1f * positive);
    int eased = 0;
    for (QualityId q : prev_q_) {
      auto it = mem_.qfear.find(q);
      if (it == mem_.qfear.end() || it->second.fear <= 0.f) continue;
      it->second.fear *= 1.f - 0.4f * positive * (1.f - 0.5f * threat);
      it->second.disconfirmations++;
      eased++;
    }
    if (eased > 0 || before > 0.f) {
      journal_.log(now_, "good moment with " + mem_.name_of(ex.entity) + fmt(": eased fear on %.0f shared qualities", eased));
      spark(kJoy, 0.2f);  // better than she feared
    }
  }
  if (is_touch(ex.act) && obs.body.contact) {
    e.touched++;
    // Found out what it does: nothing new left to wonder at. (Quest 14: with
    // a hand that feels there is more to find out, what it does under a
    // push, so a thing she may yet push keeps her wonder until she has, or
    // until it fades by itself: the push follows the touch, as one checking
    // out of the thing.)
    const bool push_to_come = feels_touch() && !e.person && e.pushed == 0 && e.hurt_count == 0 && ex.d_pain < 0.07f && ex.entity != mem_.dock &&
                              mem_.trait(ex.entity, "kind") != "stairs" && mem_.trait(ex.entity, "kind") != "dock";
    if (!push_to_come) surprised_at_.erase(ex.entity);
    // What she read about things like it, against what it did (iteration 8).
    if (!e.person) settle_readings(ex.entity, ex.d_pain > (ex.act == Act::TouchCarefully ? 0.07f : 0.2f));
  }
  // One intensely bad, new memory, from a choice her temperament led her into:
  // the letters that led her in move away at once, and her threat rises
  // (drift, iteration 8). A hurt that was someone's doing, a fall or a bump is
  // nobody's choice: it is not counted here (it is not in ex.d_pain either).
  if (drift_on_ && novel && of_goal && ex.d_pain > 0.5f && !hurt_by_person_ && !obs.body.fell && !obs.body.collision)
    trauma(clamp01((ex.d_pain - 0.5f) / 0.5f), "getting hurt by " + mem_.name_of(ex.entity));
  // Dreams about this very act on this very thing: real life has spoken.
  check_dreams(ex);
}

// The outcome of a touch against what was expected of it. Memories that
// predicted well gain reliability, ones that misled lose it; the slow
// learner's guesses are scored on their own; and the thing itself remembers
// how often Tifa was wrong about it. This is the track record its confidence
// is read from.
void Mind::score_expectation(const Experience& outcome, const Observation& obs) {
  if (!expecting_.active) return;
  const Expectation ex = expecting_;
  expecting_.active = false;
  if (!is_touch(outcome.act) || outcome.act != ex.act || outcome.entity != ex.target) return;
  if (!obs.body.contact) return;  // no contact, no outcome to judge
  if (ex.target != kNoEntity) {
    // What people said about this thing, against what it did.
    auto& claimed = mem_.entity(ex.target);
    // A careful touch takes only a fraction of the sting: judge it on that scale.
    const bool hurt = outcome.d_pain > (outcome.act == Act::TouchCarefully ? 0.07f : 0.2f);
    for (const auto& c : claimed.claims) {
      if (c.person < 0 || c.person >= static_cast<EntityId>(mem_.entities.size())) continue;
      auto& who = mem_.entity(c.person);
      const std::string pn = mem_.name_of(c.person), tn = mem_.name_of(ex.target);
      if (c.safe && hurt) {
        note_falsehood(c.person, "said " + tn + " was safe and it hurt me");
      } else if (c.safe && !hurt) {
        who.trust().truths++;
        journal_.log(now_, pn + " was right: " + tn + " is safe");
      } else if (!c.safe && hurt) {
        who.trust().truths++;
        journal_.log(now_, pn + " was right to warn me about " + tn);
      }
    }
    claimed.claims.clear();
  }
  const float err = std::fabs(ex.d_pain - outcome.d_pain);
  const bool right = err <= 0.3f;
  if (right && !ex.held) return;  // nothing was expected and nothing happened: no record either way
  // The record scores what Tifa acted on. A guess is scored on the guess
  // itself, not on the discounted version, or warnings would be punished.
  if (ex.guessed) {
    auto& rec = mem_.guess_record[static_cast<int>(ex.act)];
    if (std::fabs(ex.guess_pain - outcome.d_pain) <= 0.3f) rec.right++;
    else rec.wrong++;
  } else {
    auto& rec = mem_.record[static_cast<int>(ex.act)];
    if (right) rec.right++;
    else rec.wrong++;
  }
  // The memories answer for what they said, not for the fear laid on top.
  const float memory_err = std::fabs(ex.memory_pain - outcome.d_pain);
  for (int idx : ex.sources) {
    if (idx < 0 || idx >= static_cast<int>(mem_.experiences.size())) continue;
    auto& m = mem_.experiences[static_cast<size_t>(idx)];
    if (m.act != ex.act) continue;  // the index no longer points at what was recalled
    m.recalled++;
    m.reliability = 0.8f * m.reliability + 0.2f * (memory_err <= 0.3f ? 1.f : std::max(0.f, 1.f - memory_err));
  }
  if (ex.target != kNoEntity) {
    auto& e = mem_.entity(ex.target);
    if (right) e.expected_right++;
    else {
      e.expected_wrong++;
      e.last_surprise() = ex.d_pain > outcome.d_pain ? "I expected it to hurt and it did not" : "it hurt when I did not expect it";
      // Better than expected: glad, and curious to look closer. Worse than
      // expected is a fright (the hurt sparks fear), not something to wonder at.
      if (ex.d_pain > outcome.d_pain) {
        spark(kJoy, 0.3f);
        spark(kWonder, 0.3f);
        surprised_at_[ex.target] = clock_;
      }
      journal_.log(now_, "that surprised me: " + e.last_surprise() + " (" + mem_.name_of(ex.target) +
                             fmt(", expected pain %.2f, felt %.2f)", ex.d_pain, outcome.d_pain) +
                             (ex.guessed ? " [a guess]" : ""));
    }
  }
}

Mind::Estimate Mind::estimate(const QualitySet& q, Act act, const EntityRecord* ent, float match_threshold) const {
  ++searches_;  // a memory search (iteration 10: counted, to show what focus saves)
  Estimate est;
  auto matches = mem_.recall(q, act, match_threshold, 10);
  // The knowledge ladder (iteration 8): what she lived outweighs what she
  // dreamt. With any lived memory close, dreams are left out; with only
  // dreams close, they are a possible truth: half weight at most for what
  // they promise, never relief from a fear, and reason may only warn.
  bool lived = false;
  for (const auto& m : matches) lived = lived || !mem_.experiences[static_cast<size_t>(m.idx)].imagined;
  if (lived)
    matches.erase(std::remove_if(matches.begin(), matches.end(),
                                 [&](const Recall& m) { return mem_.experiences[static_cast<size_t>(m.idx)].imagined; }),
                  matches.end());
  // A lookalike checked up close and found to differ (iteration 8): what
  // happened with things unlike it in that very quality says nothing about
  // it. It is found out by trying it small, not assumed.
  if (ent && !ent->differs_on().empty())
    matches.erase(std::remove_if(matches.begin(), matches.end(),
                                 [&](const Recall& m) {
                                   const float s = mem_.key_similarity(mem_.experiences[static_cast<size_t>(m.idx)].q, q, ent->differs_on());
                                   return s >= 0.f && s < 0.5f;
                                 }),
                  matches.end());
  if (matches.size() > 5) matches.resize(5);
  est.dreamt = !matches.empty() && !lived;
  if (matches.empty()) {
    // Nothing close enough remembered: the slow learner's general guess, if it
    // has one. It is trusted less than any memory, warns but never reassures.
    float out[kOutcomes];
    if (mem_.slow.predict(act, q, out)) {
      // Trusted less than any memory, and only as far as its own guesses have
      // come true so far.
      auto gr = mem_.guess_record.find(static_cast<int>(act));
      const float earned = gr == mem_.guess_record.end() ? 0.5f : gr->second.accuracy();
      const float trust = 0.5f * std::min(1.f, static_cast<float>(mem_.slow.samples(act)) / 6.f) * (0.5f + earned);
      for (int d = 0; d < kDriveCount; ++d) est.d_drive[d] = trust * out[d];
      for (int f = 0; f < kFearCount; ++f) est.d_fear[f] = trust * out[kDriveCount + f];
      est.d_pain = trust * out[kOutcomes - 1];
      est.guess_pain = out[kOutcomes - 1];  // the guess itself is what the learner answers for
      est.guessed = true;
      est.certainty = trust;  // a guess is only ever as sure as the learner has earned
    }
    return est;
  }
  // The latest outcome with this very thing counts most: what it did last
  // time is the best guide to what it will do again.
  int latest = -1;
  Tick latest_t = -1;
  if (ent)
    for (const auto& m : matches) {
      const auto& e = mem_.experiences[static_cast<size_t>(m.idx)];
      if (e.entity == ent->id && e.last > latest_t) {
        latest_t = e.last;
        latest = m.idx;
      }
    }
  float wsum = 0.f;
  for (const auto& m : matches) {
    const auto& e = mem_.experiences[static_cast<size_t>(m.idx)];
    est.sources.push_back(m.idx);
    // With a latest outcome for this very thing, that one dominates: if the
    // last touch taught nothing, another touch is expected to teach nothing.
    const float w = m.weight * (latest < 0 ? 1.f : (m.idx == latest ? 5.f : 0.3f));
    for (int d = 0; d < kDriveCount; ++d) est.d_drive[d] += w * e.d_drive[d];
    for (int f = 0; f < kFearCount; ++f) est.d_fear[f] += w * e.d_fear[f];
    est.d_pain += w * e.d_pain;
    wsum += w;
  }
  if (wsum > 0.f) {
    for (int d = 0; d < kDriveCount; ++d) est.d_drive[d] /= wsum;
    for (int f = 0; f < kFearCount; ++f) est.d_fear[f] /= wsum;
    est.d_pain /= wsum;
  }
  if (est.dreamt) {
    for (int d = 0; d < kDriveCount; ++d) est.d_drive[d] *= 0.5f;
    for (int f = 0; f < kFearCount; ++f) est.d_fear[f] = std::min(0.f, est.d_fear[f]);
  }
  est.memory_pain = est.d_pain;  // what the memories said, before any fear is added on top
  est.n = static_cast<int>(matches.size());
  // How sure: more memories, memories that have predicted well, and a good
  // track record for this kind of act all make her surer.
  float reliability = 0.f;
  for (const auto& m : matches) reliability += mem_.experiences[static_cast<size_t>(m.idx)].reliability;
  reliability /= static_cast<float>(matches.size());
  auto rec = mem_.record.find(static_cast<int>(act));
  const float track = rec == mem_.record.end() ? 0.5f : rec->second.accuracy();
  est.certainty = clamp01((1.f - std::pow(0.5f, static_cast<float>(est.n))) * reliability * (0.5f + 0.5f * track));
  return est;
}

float Mind::drive_value(const Estimate& est, const Affect& a, const Weights& w) const {
  const float t = virtues_.temperance;
  float v = 0.f;
  for (int d = 0; d < kDriveCount; ++d)
    v += w.drive[d] * (pull(a.deficit[d], t) - pull(std::max(0.f, a.deficit[d] - est.d_drive[d]), t));
  return v;
}

float Mind::reason_for(const Estimate& est, const Intent& it, bool toward_help, const Weights& w) const {
  // Reason wants nothing: it says what will happen and how sure it is. It
  // sides with an act it predicts will work and against one it predicts will
  // hurt or fail. Expected pain is weighed once, in desire; reason adds only
  // how sure the prediction is.
  float certainty = 0.f, outlook = 0.f;
  if (est.n > 0 || est.guessed) {
    const float net = drive_value(est, affect_, w) - w.pain * std::max(0.f, est.d_pain);
    outlook = std::tanh(net / 0.1f);
    if (est.guessed || est.dreamt) outlook = std::min(0.f, outlook);  // a guess or a dream may warn, never reassure
    certainty = est.certainty;
  } else if (toward_help && (it.act == Act::Offer || it.act == Act::Help || it.act == Act::Approach)) {
    // Helping: what has come of helping before.
    int good = 0, bad = 0;
    for (const auto& x : mem_.experiences) {
      if (x.act != Act::Help || x.imagined) continue;
      if (x.reward > 0.f) good += x.count;
      else if (x.reward < -0.05f) bad += x.count;
    }
    if (good + bad > 0) {
      outlook = static_cast<float>(good - bad) / static_cast<float>(good + bad);
      certainty = 1.f - std::pow(0.5f, static_cast<float>(good + bad));
    }
  } else if (it.act == Act::GoToDock) {
    outlook = 1.f;  // she knows what the dock is for: it charges her
    certainty = 0.8f;
  }
  return kReasonShare * certainty * outlook;
}

float Mind::vote(const Candidate& c, bool without_self_fear) const {
  const float passion = without_self_fear ? c.passion - c.push[kFear] : c.passion;
  return vote_of(passion, c.desire, c.reason);
}

Mind::Causes Mind::causes_of(const Candidate& c, bool coin, bool habit, bool courage) const {
  // Each voice's part in choosing this over doing nothing (waiting scores
  // nothing on every voice): for it, or against it.
  struct Part {
    std::string name;
    float d;
  };
  std::vector<Part> parts;
  const float passion_c = voice_say(c.passion, kPassionShare);
  // Passion speaks through its feelings: each is named on its own. Its scale
  // is the passion voice's, so a capped voice names its feelings in proportion.
  const float scale_c = std::fabs(c.passion) > 1e-5f ? passion_c / c.passion : 1.f;
  for (int e = 0; e < kEmotionCount; ++e) {
    const float d = c.push[e] * scale_c;
    if (std::fabs(d) >= 0.02f) parts.push_back(Part{emotion_name(e), d});
  }
  const float dd = voice_say(c.desire, kDesireShare);
  // Desire a focus of her lifestyle lifted names the focus (iteration 9):
  // "desire (how things work)". The focus is not a cause of its own: it is
  // what she wants, and why she wants it so much.
  if (std::fabs(dd) >= 0.02f) parts.push_back(Part{c.focus.empty() || dd < 0.f ? std::string("desire") : "desire (" + c.focus + ")", dd});  // the effort every act takes alone is not named
  const float dr = c.reason;
  if (std::fabs(dr) >= 0.02f) parts.push_back(Part{"reason", dr});
  std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return std::fabs(a.d) > std::fabs(b.d); });
  Causes out;
  if (habit) out.pro.push_back("habit");
  if (coin) out.pro.push_back("chance");
  for (const auto& p : parts)
    if (p.d > 0.f) out.pro.push_back(p.name);
  for (const auto& p : parts)
    if (p.d < 0.f) out.con.push_back(p.name);
  if (out.pro.empty()) {
    // No voice spoke up clearly for it: say which spoke for it most.
    float best = 0.f;
    std::string name = "desire";
    const float says[3] = {passion_c, voice_say(c.desire, kDesireShare), c.reason};
    const char* names[3] = {"passion", "desire", "reason"};
    for (int i = 0; i < 3; ++i)
      if (says[i] > best) {
        best = says[i];
        name = names[i];
      }
    if (name == "passion") {
      float bp = 0.f;
      for (int e = 0; e < kEmotionCount; ++e)
        if (c.push[e] > bp) {
          bp = c.push[e];
          name = emotion_name(e);
        }
    }
    out.pro.push_back(name);
  }
  // Where a look around lands is chance.
  if (c.intent.act == Act::Explore && std::find(out.pro.begin(), out.pro.end(), "chance") == out.pro.end()) out.pro.push_back("chance");
  out.text = join_words(out.pro);
  if (!out.con.empty()) out.text += ", over " + join_words(out.con);
  if (courage) out.text += ": courage";
  return out;
}

std::string Mind::causes_in_words() const {
  // The causes of the last choice, as she would say them.
  auto phrase = [](const std::string& n, bool pro) -> std::string {
    if (n == "desire") return pro ? "I want to" : "I do not much want to";
    if (n.rfind("desire (", 0) == 0 && n.size() > 9) return "I want to: it reminds me of " + n.substr(8, n.size() - 9);
    if (n == "reason") return pro ? "I think it will work" : "I think it may not work";
    if (n == "fear") return pro ? "I am afraid of what is there" : "I am afraid";
    if (n == "worry") return pro ? "I am worried about them" : "I am worried";
    if (n == "joy") return pro ? "I am in good spirits" : "it would spoil a good moment";
    if (n == "affection") return pro ? "I like being near them" : "I would rather stay near someone";
    if (n == "wonder") return pro ? "I wonder about it" : "something else has my curiosity";
    if (n == "frustration") return pro ? "I am fed up with being stuck" : "it keeps going wrong";
    if (n == "sadness") return pro ? "I feel low" : "I feel low";
    if (n == "guilt") return pro ? "I owe it to them" : "I owe someone else";
    if (n == "habit") return "I always do this here";
    if (n == "chance") return "chance had a say";
    if (n == "nature") return "my body does it by itself";
    return n;
  };
  std::vector<std::string> pro, con;
  for (const auto& n : last_for_) pro.push_back(phrase(n, true));
  for (const auto& n : last_against_) con.push_back(phrase(n, false));
  if (pro.empty()) return "";
  std::string s = "because " + join_words(pro);
  if (!con.empty()) s += ", though " + join_words(con);
  return s;
}

std::string Mind::situation_signature(const Observation& obs) const {
  std::ostringstream os;
  for (const auto& n : affect_.needs)
    if ((n.serious() || n.request) && n.status != NeedStatus::Declined) os << "need" << n.person << ":" << n.state << ";";
  if (!obs.view.known) {
    std::set<EntityId> feared;
    for (const auto& v : visible_)
      if (fear_estimate(mem_.entity(v.id)) > 0.3f) feared.insert(v.id);
    // A feared thing eyes that keep tracks missed for a frame (iteration
    // 15): seen a tick ago, it is still before her. (A frame missed was a
    // change of situation, and a stop to think it over, each time.)
    if (eyes_track())
      for (const auto& e : mem_.entities)
        if (!e.person && e.seen > 0 && e.last_place == place_ && now_ - e.last_seen == 1 && !visible_of(e.id) && fear_estimate(e) > 0.3f) feared.insert(e.id);
    for (const EntityId id : feared) os << "fear" << id << ";";
  } else {
    // A feared thing out of the camera's view is out of sight, not gone
    // (iteration 14): one that stays put, seen in this room lately, is still
    // part of where she is, wherever she stands in the room. So too one
    // whose place is in view but further off than she sees things clearly
    // at: not seen there, it is not known to be gone. A turn of her head is
    // not a change of situation; walking into a room with it is, and so is
    // its place in clear view without it. (Kept only within the distance
    // she had seen things clearly at, a step past that the thing out of
    // view dropped out, and a glance at someone beside it brought it back:
    // every glance was a change, and a stop to think it over. The soak found
    // her backing from a ball and going back to it 46 times that way, and
    // thinking 15 ticks on end with her head turning to and fro.)
    std::set<EntityId> feared;
    for (const auto& v : visible_)
      if (fear_estimate(mem_.entity(v.id)) > 0.3f) feared.insert(v.id);
    for (const auto& e : mem_.entities) {
      if (e.person || e.seen == 0 || e.last_place != place_ || visible_of(e.id) || fear_estimate(e) <= 0.3f) continue;
      if (e.stay_put < 0.5f || now_ - e.last_seen > 300) continue;
      // Its place seen in clear view without it since she last saw it: not
      // there (iteration 15: a finding that stands until she sees it again;
      // judged afresh each tick, a spot at the edge of the view swung in and
      // out with every turn of her head between two things she looks at,
      // and each swing was a change of situation and a stop to think it
      // over, 23 ticks on end).
      auto empty = spot_empty_.find(e.id);
      if (empty != spot_empty_.end() && empty->second > e.last_seen) continue;
      feared.insert(e.id);
    }
    for (const EntityId id : feared) os << "fear" << id << ";";
  }
  if (clock_ < hold_until_) os << "hold;";
  if (affect_.pain > 0.3f) os << "pain;";
  if (affect_.tired > 0.f) os << "tired;";
  // Crossing a doorway is not a change of situation: a goal on the other side
  // of it stands. What is in the new room shows up as candidates of its own.
  return os.str();
}

bool Mind::situation_changed() const { return situation_changed_; }

bool Mind::goal_done(const Observation& obs) const {
  const Visible* v = goal_.target != kNoEntity ? visible_of(goal_.target) : nullptr;
  switch (goal_.act) {
    case Act::Approach:
    case Act::ApproachCautiously:
      if (stuck_done_) return true;  // as close as the body gets her (iteration 15.1)
      if (v && goal_.target != kNoEntity && as_close_as_she_gets(goal_.target, v->distance)) return true;
      // Going to look at a thing up close (Quest 7) that she cannot get near
      // in 60 ticks (a feared thing's berth in the way: she went round one
      // for 5,000 ticks in a tower life): done for now, and counted.
      // (Quest 9, the user's "when she decides to do something, she follows
      // through": so too "go and see what it is", set out on in view. Out of
      // view on the way it had 25 ticks, and on the headset she gave up on a
      // thing 26 ticks after setting out and went for it again 220 later.)
      // (Where she knows rooms, her life on the headset: the worlds without
      // them are as they were.)
      if ((goal_kind_ == kLookUpClose || (rooms_mode_ && goal_kind_ == kLookCloser)) && goal_.target != kNoEntity && clock_ - goal_since_ > 60) return true;
      if (!v) {
        if (clock_ - goal_since_ > 25 && goal_kind_ != kLookUpClose && !(rooms_mode_ && goal_kind_ == kLookCloser)) return true;  // (the 60 ticks above are a look up close's limit: a thing across a big room is further than 25 ticks)
        if (dist(obs.x, obs.y, goal_.tx, goal_.ty) > goal_.stop_at + 0.15f) return false;
        // Checking on a thing is seeing whether it is there (iteration 15):
        // through a camera, coming to its spot with her eyes elsewhere is
        // not having checked, so the check stands until she has looked (a
        // few ticks at most, with her eyes held by something else). (She
        // came to check on a ball with her eyes on a passer-by, walked off
        // with the check unmade, and came back to check again, 34 times by
        // turns.) Going to see a thing she has just seen ends as it did:
        // what she does next is decided on what she sees then.
        // So too going to look at a thing up close (Quest 7): come to its
        // spot with her eyes on the look round the room she has just come
        // into, she stands and looks once that is over. (She walked up to a
        // ball with her eyes on the corners, "got there" with it unseen,
        // and went for it again 109 times in a tower life.)
        if (goal_kind_ == kLookUpClose || (rooms_mode_ && goal_kind_ == kLookCloser))
          return in_clear_view(obs, goal_.tx, goal_.ty) || (room_look_left_ == 0 && at_goal_since_ >= 0 && clock_ - at_goal_since_ >= 3);
        if (goal_kind_ != kCheck) return true;
        return in_clear_view(obs, goal_.tx, goal_.ty) || (at_goal_since_ >= 0 && clock_ - at_goal_since_ >= 3);
      }
      return v->distance <= goal_.stop_at + 0.15f;
    case Act::Retreat: {
      if (!v) return true;
      // Far enough: half a step past the berth; from a person who asked for
      // room or pushes Tifa about, a few steps.
      const auto& e = mem_.entity(goal_.target);
      return v->distance >= std::max(berth_of(e) + 0.5f, e.person ? 3.5f : 0.f);
    }
    case Act::Explore:
      // Up or down the stairs (Quest 4): done on the next floor (a flight is
      // a while: there, and up or down it).
      // (Quest 9: and off the stairs at the next floor's landing, followed
      // through: a walk to its stairs' spot once the body says she is on
      // it; 150 ticks in all from setting out, as a walk across a floor and
      // a flight takes on the headset: the 60 there were ran out on the
      // stairs.)
      if (goal_.climb != 0) return clock_ - goal_since_ > kClimbLimit;
      if (on_landing_walk()) return dist(obs.x, obs.y, goal_.tx, goal_.ty) < kLandingReach || clock_ - goal_since_ > kClimbLimit;
      // q35b: the walk to a call's spot is hers till she gets there (a walk
      // that gets her no nearer: call_act).
      if (call_walk()) return dist(obs.x, obs.y, goal_.tx, goal_.ty) < 0.6f || clock_ - goal_since_ > kCallKeepTicks;
      return dist(obs.x, obs.y, goal_.tx, goal_.ty) < 0.6f || clock_ - goal_since_ > 15;
    case Act::GoToDock:
      return obs.body.docked;
    case Act::Help: {
      // Keep helping until the need is no longer accepted (resolved, or the
      // person moved off) or the person is out of reach.
      if (!v || v->distance > kHelpRange + 0.3f) return true;
      for (const auto& n : affect_.needs)
        if (n.person == goal_.target && n.status == NeedStatus::Accepted) return false;
      return true;
    }
    case Act::Touch:
    case Act::TouchCarefully:
    case Act::Push:  // (Quest 14: a push's reach, as a touch's)
      // Quest 13: a reach that met nothing just now, with her body sense, is
      // not a touch made: she carries on with it, leaning in (the user's
      // "she needs to lean in to touch things if she fails at touching
      // things"). Held as any goal is: someone who needs her still comes first.
      if (feels_body() && goal_.target != kNoEntity) {
        const auto b = beyond_.find(goal_.target);
        if (b != beyond_.end() && b->second.at == clock_ && !b->second.met) return false;
      }
      return true;
    default:
      return true;  // single-tick actions
  }
}

// ---------------------------------------------------------------- rescue order

int Mind::rescue_before(const RescueCase& a, const RescueCase& b, std::string& reason) {
  // 1. Someone who cannot be reached in time is set aside for someone who can.
  if (a.reachable != b.reachable) {
    reason = a.reachable ? "the other cannot be reached in time" : "cannot be reached in time";
    return a.reachable ? -1 : 1;
  }
  // 1b. Someone who does not answer offers waits for the human Tifa fetches,
  //     while someone who can answer is helped.
  if (a.silent != b.silent) {
    reason = a.silent ? "the other can answer" : "the other does not answer";
    return a.silent ? 1 : -1;
  }
  // 2. The most serious need (severity in steps of 0.1, so the order is the
  //    same whichever pair is compared first).
  const int sa = static_cast<int>(std::lround(a.severity * 10.f)), sb = static_cast<int>(std::lround(b.severity * 10.f));
  if (sa != sb) {
    reason = sa > sb ? "more serious" : "less serious";
    return sa > sb ? -1 : 1;
  }
  // 3. The closest (distance in whole units).
  const int da = static_cast<int>(std::lround(a.distance)), db = static_cast<int>(std::lround(b.distance));
  if (da != db) {
    reason = da < db ? "closer" : "further away";
    return da < db ? -1 : 1;
  }
  // 4. A child first.
  if (a.child != b.child) {
    reason = a.child ? "a child" : "the other is a child";
    return a.child ? -1 : 1;
  }
  // 5. A woman before a man. This tie-break exists for this situation only:
  //    two people in the same danger, equally close, neither a child. It is
  //    used nowhere else in the mind.
  if (a.female && b.male) {
    reason = "a woman before a man, in this situation only";
    return -1;
  }
  if (a.male && b.female) {
    reason = "a woman before a man, in this situation only";
    return 1;
  }
  // 6. Someone offering a solution (they asked in words) before someone who is not.
  if (a.asked != b.asked) {
    reason = a.asked ? "they asked" : "the other asked";
    return a.asked ? -1 : 1;
  }
  // 7. A coin, flipped once for this pair and then kept.
  const std::pair<EntityId, EntityId> key{std::min(a.person, b.person), std::max(a.person, b.person)};
  auto it = rescue_coins_.find(key);
  if (it == rescue_coins_.end()) {
    std::uniform_int_distribution<int> coin(0, 1);
    it = rescue_coins_.emplace(key, coin(rng_) == 1).first;
    journal_.log(now_, "toss-up between " + mem_.name_of(a.person) + " and " + mem_.name_of(b.person) + ": flipped a coin");
  }
  const bool first_wins = it->second;
  reason = "a coin flip";
  return (first_wins == (a.person == key.first)) ? -1 : 1;
}

void Mind::update_rescue_focus(const Observation& obs) {
  // One case per person with a serious, still open need.
  std::vector<RescueCase> cases;
  for (const auto& n : affect_.needs) {
    if (!n.serious()) continue;
    if (n.status != NeedStatus::Unasked && n.status != NeedStatus::Offered && n.status != NeedStatus::Accepted) continue;
    if (person_let_be(n.person)) continue;  // Quest 26: someone she cannot get to and is leaving be is nobody to choose between
    RescueCase* c = nullptr;
    for (auto& x : cases)
      if (x.person == n.person) c = &x;
    if (!c) {
      cases.push_back(RescueCase{});
      c = &cases.back();
      c->person = n.person;
    }
    if (n.severity >= c->severity) {
      c->severity = n.severity;
      c->state = n.state;
    }
    if (n.asked || n.state == "asked") c->asked = true;
    if (n.offers >= 2 && n.status != NeedStatus::Accepted) c->silent = true;
  }
  if (cases.size() < 2) {
    if (focus_ != kNoEntity) journal_.log(now_, "no longer choosing between people");
    focus_ = kNoEntity;
    rescue_set_.clear();
    return;
  }
  for (auto& c : cases) {
    const auto& p = mem_.entity(c.person);
    if (const Visible* v = visible_of(c.person)) c.distance = v->distance;
    else c.distance = dist(obs.x, obs.y, p.lx, p.ly) + (p.last_place != place_ ? 8.f : 0.f);
    c.travel = c.distance / std::max(0.2f, speed_est_);
    // Only an outside danger has a clock on it; being hurt is bad but waits.
    if (c.state == "danger") c.deadline = 12.f;
    c.reachable = c.travel <= c.deadline;
    c.child = mem_.has_trait(c.person, "age", "child");
    c.female = mem_.has_trait(c.person, "sex", "female");
    c.male = mem_.has_trait(c.person, "sex", "male");
  }
  bool anyone = false;
  for (const auto& c : cases) anyone = anyone || c.reachable;
  if (!anyone)
    for (auto& c : cases) c.reachable = true;  // nobody is in time: try anyway, nothing is lost

  // Order by the rules; remember the reason the first came first.
  std::string reason;
  std::vector<RescueCase> ordered;
  for (const auto& c : cases) {
    size_t at = 0;
    std::string r;
    while (at < ordered.size() && rescue_before(ordered[at], c, r) < 0) at++;
    ordered.insert(ordered.begin() + static_cast<long>(at), c);
  }
  rescue_before(ordered[0], ordered[1], reason);

  std::ostringstream sig;
  for (const auto& c : ordered) sig << c.person << ":" << c.state << ";";
  if (sig.str() != rescue_set_ || focus_ != ordered[0].person) {
    rescue_set_ = sig.str();
    focus_ = ordered[0].person;
    rescue_reason_ = reason;
    std::ostringstream os;
    os << ordered.size() << " people need help: " << mem_.name_of(focus_) << " first (" << reason << ")";
    for (size_t i = 1; i < ordered.size(); ++i) os << ", then " << mem_.name_of(ordered[i].person);
    journal_.log(now_, os.str());
  }
}

// ---------------------------------------------------------------- choice

// Where a look around might go this tick: six spots, drawn once so that
// every temperament weighing the options sees the same ones.
Mind::Spots Mind::draw_explore_spots(const Observation& obs) {
  const Affect& a = affect_;
  // Candidate spots lie within the space Tifa has reached so far plus a
  // margin, so the frontier keeps moving outward without chasing walls.
  float xmin = reach_min_x_ - 4.f, xmax = reach_max_x_ + 4.f, ymin = reach_min_y_ - 3.f, ymax = reach_max_y_ + 3.f;
  if (obs.extent.known) {  // the body's map says where it can go
    xmin = std::max(xmin, obs.extent.xmin + 0.5f);
    xmax = std::min(xmax, obs.extent.xmax - 0.5f);
    ymin = std::max(ymin, obs.extent.ymin + 0.5f);
    ymax = std::min(ymax, obs.extent.ymax - 0.5f);
  }
  // Following someone: looking around stays within a couple of steps of them.
  for (const auto& n : a.needs) {
    if (!n.request || n.state != "follow" || n.status != NeedStatus::Accepted) continue;
    if (const Visible* fv = visible_of(n.person)) {
      xmin = std::max(xmin, fv->x - 2.f);
      xmax = std::min(xmax, fv->x + 2.f);
      ymin = std::max(ymin, fv->y - 2.f);
      ymax = std::min(ymax, fv->y + 2.f);
      if (xmax <= xmin) xmax = xmin + 0.1f;
      if (ymax <= ymin) ymax = ymin + 0.1f;
    }
  }
  std::uniform_real_distribution<float> ux(xmin, xmax), uy(ymin, ymax);
  Spots spots;
  for (int i = 0; i < 6; ++i) {
    const float tx = ux(rng_);
    const float ty = uy(rng_);
    spots.emplace_back(tx, ty);
  }
  return spots;
}

// The options open to her now, each weighed by the three voices, as a
// temperament would weigh them: her own when choosing, or her own with one
// letter set to the middle, to see how far that letter tipped a choice
// (drift). Nothing here changes her state: the same situation weighed twice
// with the same temperament gives the same options and scores. The places a
// look around might go are drawn beforehand (draw_explore_spots), so they
// are the same for every temperament.
std::vector<Candidate> Mind::options_now(const Observation& obs) const { return weigh_options(obs, Temperament{personality_, weights_}, Spots{}); }

std::vector<Candidate> Mind::weigh_options(const Observation& obs, const Temperament& t, const Spots& spots) const {
  const Affect& a = affect_;
  const float avoid_th = virtues_.avoid_threshold();
  const bool someone_needs_me = std::any_of(a.needs.begin(), a.needs.end(), [this](const Need& n) { return presses(n); });
  // A feeling as this temperament would feel it: what she feels, scaled by
  // how much more or less it leans that way than she does.
  auto felt = [&](int e) {
    const float own = leaning(personality_, e);
    const float lv = feelings_.level(e);
    return own > 0.f ? std::min(1.f, lv * (leaning(t.p, e) / own)) : lv;
  };
  // Charity over survival (2 November): with someone in serious need, fear
  // for herself is the fear of being put out of service, and it weighs less
  // again beyond what courage takes off it (fear_discount_toward_help). She
  // still keeps whole and charged when nobody needs her: she must, to help.
  const float courage_factor = someone_needs_me ? fear_discount_toward_help() : 1.f;
  // Exploring to find someone to be charitable about (2 November): with the
  // want up and nobody in need or in view, a look around, the next room and
  // a known person out of view are worth the chance of finding someone to
  // help. Never above care (someone in need: nothing), and not while tired
  // (keeping charged is being ready to help: the dock is the way to it).
  const float want_to_find = (someone_needs_me || a.tired > 0.f) ? 0.f : charity_shown();
  auto find_chance = [&](float tx, float ty, int visits, int* kind) {
    *kind = 0;
    // New places pull an E harder (her temperament): she looks for someone
    // further afield; an I less so (she checks on the familiar, and goes to
    // where she last saw someone, which does not depend on it).
    const float afield = 1.4f - 0.8f * t.p.ei;
    if (rooms_mode_) {
      const PlaceId r = mem_.room_of_spot(tx, ty, place_, 0.f);
      const Room* there = r >= 0 && r != place_ ? mem_.room(r) : nullptr;
      if (r != place_ && (there == nullptr || there->last_in < 0)) {  // a room she has not been in
        *kind = 2;
        return kFindNextRoom * afield;
      }
    }
    if (visits == 0 && dist(obs.x, obs.y, tx, ty) > kMissingRange) {
      *kind = 1;
      return kFindNewGround * afield;
    }
    return kFindHere;
  };
  // The charity part of going to (tx, ty) when the want is up, and what the
  // chosen line says of it.
  auto find_part = [&](float tx, float ty, int visits, std::string& why) {
    int kind = 0;
    const float chance = want_to_find > 0.f ? find_chance(tx, ty, visits, &kind) : 0.f;
    if (chance > 0.f) why += kind == 2 ? ", and look for someone to help in a room I have not seen" : ", and look for someone to help";
    return want_to_find * chance;
  };

  // How fresh a thing's surprise is (it appeared, moved, went missing or did
  // something unexpected): 1 just now, fading with the sparks.
  auto newness = [&](EntityId id) {
    auto it = surprised_at_.find(id);
    if (it == surprised_at_.end()) return 0.f;
    return std::exp(-static_cast<float>(clock_ - it->second) / static_cast<float>(feelings_.half_life()));
  };
  // Who she has a serious open need from, for courage.
  auto in_serious_need = [&](EntityId id) {
    for (const auto& n : a.needs)
      if (n.person == id && n.serious() &&
          (n.status == NeedStatus::Unasked || n.status == NeedStatus::Offered || n.status == NeedStatus::Accepted || n.status == NeedStatus::NotNow))
        return true;
    return false;
  };

  // Values and focuses (iteration 9). With someone in serious need, a value
  // lifts no drive or fear of hers above what her temperament alone gives it,
  // it can only add to her care for that person, and no focus lifts anything:
  // nothing outranks care for someone in trouble.
  Weights w_need = t.w;
  if (someone_needs_me) {
    const Weights plain = weights_for(t.p, virtues_, Values{});
    for (int d = 0; d < kDriveCount; ++d) w_need.drive[d] = std::min(t.w.drive[d], plain.drive[d]);
    w_need.fear[kSelfDamage] = std::min(t.w.fear[kSelfDamage], plain.fear[kSelfDamage]);
    w_need.pain = std::min(t.w.pain, plain.pain);
  }
  const Weights& wv = someone_needs_me ? w_need : t.w;
  auto value_factor = [&](int k) {
    const float f = values_.factor(k);
    return someone_needs_me ? std::min(1.f, f) : f;
  };
  // Wanting to help a person: benevolence for someone she knows, universalism
  // for a stranger. For someone in serious need it can add, never take away.
  auto care = [&](EntityId person, Estimate& est) {
    if (est.d_drive[kCharity] <= 0.f) return;
    const float f = values_.factor(known_person(mem_.entity(person)) ? kBenevolence : kUniversalism);
    est.d_drive[kCharity] *= in_serious_need(person) ? std::max(1.f, f) : (someone_needs_me ? std::min(1.f, f) : f);
  };
  // What each thing lifts: the focuses of her lifestyle it lights, and how
  // far (1 + light x (lift - 1) on each drive). Worked out once per thing.
  struct Lift {
    float lift[kDriveCount] = {1.f, 1.f, 1.f, 1.f, 1.f};
    std::string by[kDriveCount];  // the focus that lifts each drive most
  };
  const Lifestyle* life = lifestyle();
  std::map<EntityId, Lift> lifts;
  auto lift_of = [&](EntityId id) -> const Lift& {
    auto found = lifts.find(id);
    if (found != lifts.end()) return found->second;
    Lift lf;
    const auto& e = mem_.entity(id);
    // What she sees of it clearly now (iteration 10: never a glimpse), else what she remembers.
    std::vector<Quality> seen_clearly;
    const std::vector<Quality>* seen = nullptr;
    if (const Visible* sv = visible_of(id))
      if (sv->clear && sv->sighting >= 0 && sv->sighting < static_cast<int>(obs.sightings.size())) {
        for (const auto& q : obs.sightings[static_cast<size_t>(sv->sighting)].qualities)
          if (q.confidence >= kSeenClearly) seen_clearly.push_back(q);
        seen = &seen_clearly;
      }
    for (const auto& f : life->focuses) {
      const float light = focus_light(f, e, seen);
      if (light <= 0.f) continue;
      for (int d = 0; d < kDriveCount; ++d) {
        const float l = 1.f + light * (f.lift[d] - 1.f);
        if (l > lf.lift[d]) {
          lf.lift[d] = l;
          lf.by[d] = f.name;
        }
      }
    }
    return lifts.emplace(id, lf).first->second;
  };

  std::vector<Candidate> cands;
  auto add = [&](Intent it, Estimate est, std::string why, bool toward_help = false, int kind = kPlain) {
    // Floors (Quest 4): nothing on another floor is gone to but her dock, by
    // the body's own way (the stairs).
    if (floor_of_x(it.tx) != floor_ && (is_move(it.act) || it.target != kNoEntity) && it.act != Act::GoToDock && !it.home) return;
    // Quest 24: a thing her reflection lane left for later is not walked to while it is let be, whatever the reason
    // for the walk: unless it is to help someone, or she was told to.
    if (reflect_.on && it.target != kNoEntity && (it.act == Act::Approach || it.act == Act::ApproachCautiously) && !toward_help && kind != kRequest && !go_later_now_) {
      const auto lf = reflect_.left_until.find(it.target);
      if (lf != reflect_.left_until.end() && clock_ < lf->second) return;
    }
    // Quest 26: what she is leaving be because she could not get there is no option meanwhile, whatever the walk
    // is for: someone she cannot get to ("Call out, then wait"), and a spot she got nowhere toward.
    if (it.target != kNoEntity && (it.act == Act::Approach || it.act == Act::ApproachCautiously) && person_let_be(it.target)) return;
    if (it.act == Act::Explore && it.climb == 0 && !it.home && spot_let_be(it.tx, it.ty)) return;
    // Quest 29, attention: with someone talking with her, nothing of her own starts: what they ask, helping, getting
    // out of danger, and what is about them, only.
    if (exchange_open() && kind != kRequest && !toward_help && it.act != Act::Retreat && it.target != exch_who_ && it.act != Act::Wait) return;
    // Quest 29, the battery budget: stairs away from her dock's floor only with the charge to come back (said in
    // choose(): this is weighed for what-ifs too, and keeps no count).
    if (budget_on_ && it.climb != 0 && !toward_help && kind != kRequest && !trip_affordable(it, obs)) return;

    // Quest 29: what a walk got her no closer to waits its while, unless it is to help someone or she was asked.
    if (progress_watch_on_ && !toward_help && kind != kRequest && is_move(it.act) && progress_let_be(it)) return;
    // Hard filters first: the reflex layer's never-fading hazards. They sit
    // outside the vote: a forbidden act never becomes an option at all.
    const bool target_is_person = it.target != kNoEntity && mem_.entity(it.target).person;
    if (reflex_forbids(it, target_is_person, collision_, clock_)) return;
    // A move whose way passes a feared thing will go round it (the leg sent
    // each tick does that; the goal keeps its destination). Say so.
    // The goal under way: the same act on the same thing (when just looking
    // around, the same spot; a fresh spot is a new goal).
    const bool under_way = has_goal_ && it.act == goal_.act && it.target == goal_.target &&
                           (it.act != Act::Explore || dist(it.tx, it.ty, goal_.tx, goal_.ty) <= 0.5f);
    if (is_move(it.act)) {
      EntityId around = kNoEntity;
      const Intent first = leg_toward(it, obs, &around, t.p.threat);
      // The way the body was just stopped going is not set off on again from
      // here, whatever the goal (the reflex layer's hold). A walk already
      // under way (chosen since, from somewhere else) is not stopped for
      // passing near that spot: the body finds its own way round.
      float hx = 0.f, hy = 0.f;
      if (!under_way && setting_off(first, obs.x, obs.y, hx, hy) && way_blocked(collision_, clock_, obs.x, obs.y, hx, hy)) return;
      if (around != kNoEntity && it.target != kNoEntity) why += " (giving " + mem_.name_of(around) + " a wide berth)";
    }
    // Reason testifies to what memory predicts (iteration 9): hope's raise on a
    // new thing and a focus's lift are what she wants, not what she knows.
    Estimate known = est;
    for (int d = 0; d < kDriveCount; ++d) known.d_drive[d] -= est.hoped[d];
    // Focuses (iteration 9): a thing that reminds her of a focus of her
    // lifestyle lifts what she wants from it, by the drives that focus names.
    // Never while someone is in serious need.
    std::string lifted_by;
    if (life && !someone_needs_me && it.target != kNoEntity) {
      const Lift& lf = lift_of(it.target);
      float most = 0.f;
      for (int d = 0; d < kDriveCount; ++d)
        if (lf.lift[d] > 1.f && est.d_drive[d] > 0.f) {
          // The focus that raised what she wants most is named among the
          // causes, when what it raised is worth naming.
          const float raise = (lf.lift[d] - 1.f) * est.d_drive[d];
          if (raise >= 0.02f && raise > most) {
            most = raise;
            lifted_by = lf.by[d];
          }
          est.d_drive[d] *= lf.lift[d];
        }
    }
    Candidate c;
    c.intent = it;
    c.kind = kind;
    c.focus = lifted_by;
    // Fear for herself at the end of the act: what the option itself set
    // (the thing she would go up to or touch), and anything feared near where
    // she would end up (Jo beside the stove: going to Jo is going to the stove).
    float fear_cost = est.fear_cost;
    if (fear_cost > 0.f && it.target != kNoEntity) c.feared = it.target;
    if ((it.act == Act::Approach || it.act == Act::ApproachCautiously || it.act == Act::GoToDock) && it.target != kNoEntity) {
      // Only inside a feared thing's berth: beyond it the fear is bearable (the
      // same notion of "too close" as backing away and going round). The cost
      // is the fear felt there above what is felt at the berth's edge.
      // Where she would end up: short of the target by the stand-off.
      float ex = it.tx, ey = it.ty;
      const float way = dist(obs.x, obs.y, it.tx, it.ty);
      if (it.stop_at > 0.f && way > 1e-3f) {
        const float k = std::max(0.f, way - it.stop_at) / way;
        ex = obs.x + (it.tx - obs.x) * k;
        ey = obs.y + (it.ty - obs.y) * k;
      }
      // A feared thing wherever she last saw it, in this room or the next
      // (iteration 15), as the way round it already is: the cost is where she
      // would end up, not which side of a doorway she stands on. (Counted only
      // in the room she was in, a thing by the box that burned her was worth
      // going to from the next room and not from its own: she stepped in,
      // gave it up, stepped out and chose it again, 68 times.)
      for (const auto& f : mem_.entities) {
        if (f.id == it.target || f.seen == 0) continue;
        const float berth = berth_of(f, t.p.threat);
        if (berth <= 0.f) continue;
        const float d = dist(ex, ey, f.lx, f.ly);
        if (d >= berth) continue;
        // Exactly what backing away would be worth once there, so that going
        // in is worth it only if what draws her in outweighs the wish to back
        // out again: then she stays and does what she came for, and there is
        // no going in and backing out by turns. (In the units of the option's
        // fear floors, which the pain weight scales.)
        const float there = wv.fear[kSelfDamage] * (felt_fear_at(f, d, t.p.threat) - felt_fear_at(f, berth + 0.5f, t.p.threat)) / wv.pain;
        if (there > fear_cost) {
          fear_cost = there;
          c.feared = f.id;
        }
      }
    }
    // Courage, the virtue: fear for herself weighs less when someone needs her.
    if (toward_help) fear_cost *= courage_factor;
    c.helps = toward_help && target_is_person && in_serious_need(it.target);
    c.toward_help = toward_help;  // Quest 25
    c.exp_pain = std::max(est.d_pain, fear_cost);  // what she expects all told: the track record scores this
    c.sources = est.sources;
    c.guessed = est.guessed;
    c.n = est.n;
    c.memory_pain = est.memory_pain;
    c.guess_pain = est.guess_pain;
    // What the expectation rests on, so the explanation carries its confidence.
    c.basis = est.guessed ? "a guess"
              : est.dreamt ? "a dream, not lived yet"
              : (est.n > 0 ? "from " + std::to_string(est.n) + (est.n == 1 ? " memory" : " memories") : "");
    // Desire: her drives, and not wanting pain (what memory or a guess says it
    // will cost), less the effort every action takes.
    // Conformity (a value, iteration 9) is how much honouring what people ask
    // weighs with her: it scales her wish to do good by them for a request,
    // either way, and like every value it lifts nothing beside serious need.
    Weights wq;
    if (kind == kRequest) {
      wq = wv;
      wq.drive[kCharity] *= value_factor(kConformity);
    }
    c.desire = drive_value(est, a, kind == kRequest ? wq : wv) - wv.pain * std::max(0.f, est.d_pain) - (it.act == Act::Wait ? 0.f : 0.02f);
    // Passion: her feelings. Fear for herself (relief, or what she would face),
    // worry for someone in a bad state, and the feelings that steer.
    c.push[kFear] = wv.fear[kSelfDamage] * est.d_fear[kSelfDamage] - wv.pain * fear_cost;
    c.push[kWorry] = leaning(t.p, kWorry) * (t.w.fear[kWorseOff] * est.d_fear[kWorseOff] +
                                                       t.w.fear[kCausingHarm] * est.d_fear[kCausingHarm]);
    const float wonder = felt(kWonder), fond = felt(kAffection), glad = felt(kJoy);
    const float stuck = felt(kFrustration), low = felt(kSadness), sorry = felt(kGuilt);
    // Each feeling speaks at its own intensity, as far as the option is what
    // it pushes for (1) or against (-1): a feeling at 100% on the option it is
    // about has about passion's whole share; a faint one has a little.
    const float voice = kPassionShare;
    // Wonder: look closer at what is new or surprising.
    if ((kind == kLookCloser || kind == kCheck || kind == kLookUpClose) && it.target != kNoEntity) c.push[kWonder] = voice * wonder * newness(it.target);
    // Affection: stay near a liked, trusted person (never when asked for room:
    // that option is not offered then).
    if (kind == kNearFriend) c.push[kAffection] = voice * fond;
    // Joy: keep at what is going well (a nudge: half its weight).
    if (under_way) c.push[kJoy] = 0.5f * voice * glad;
    // Frustration: try another way. Aimed at what blocked her, never at people.
    if (is_move(it.act) && !target_is_person)
      for (const auto& s : collision_.stopped)
        if (s.intent.act == it.act && s.intent.target == it.target && dist(s.intent.tx, s.intent.ty, it.tx, it.ty) < 1.f) {
          c.push[kFrustration] = -voice * stuck;
          break;
        }
    // Sadness: slow down; keep to the familiar and to trusted people.
    if (kind == kLookNew) c.push[kSadness] = -0.5f * voice * low;
    if (kind == kCheck || kind == kNearFriend) c.push[kSadness] = 0.5f * voice * low;
    // Guilt: go back to whoever she let down, and make amends.
    if (guilt_toward_ != kNoEntity && it.target == guilt_toward_ && (it.act == Act::Approach || it.act == Act::Offer))
      c.push[kGuilt] = voice * sorry;
    for (int e = 0; e < kEmotionCount; ++e) c.passion += c.push[e];
    // Reason: what she predicts, and how sure.
    c.reason = reason_for(known, it, toward_help, wv);
    c.score = vote(c);
    // Commitment favours the goal under way: the same act on the same thing,
    // or, when just looking around, the same spot (a fresh spot is a new goal).
    // It is part of how she chooses, not a voice of its own.
    // After a change of situation the choice is made afresh: no bonus then.
    if (under_way && !situation_changed_) c.extra += 0.05f + 0.15f * (1.f - t.p.jp) + 0.1f * virtues_.diligence;
    c.score += c.extra;
    c.why = why;
    cands.push_back(c);
  };

  // Backing away from a feared thing is worth what it relieves: the fear felt
  // here, less the fear still felt at the edge of its berth. Inside the berth
  // that is a lot; at the edge it is nothing, so she does not back out of a
  // place she has just chosen to be, and the old back-and-forth is gone.
  auto add_retreat = [&](const Visible& v, const EntityRecord& e, const Intent& base, const std::string& why) {
    const float berth = berth_of(e, t.p.threat);
    if (berth <= 0.f) return;
    const bool retreating = has_goal_ && goal_.act == Act::Retreat && goal_.target == v.id;
    if (v.distance >= berth + (retreating ? 0.5f : 0.f)) return;
    Intent it = base;
    it.act = Act::Retreat;
    Estimate est;
    est.d_fear[kSelfDamage] = std::max(0.f, felt_fear_at(e, v.distance, t.p.threat) - felt_fear_at(e, berth + 0.5f, t.p.threat));
    add(it, est, why);
  };

  {
    Intent w;
    add(w, Estimate{}, "nothing better to do");
  }
  // The user's exploring rule (Quest 4): while the next room or an unseen
  // part of this one is on offer, the known things wait.
  bool unseen_offered = false;
  int plain_look = -1;  // Quest 9: where in cands a look around where she has been is
  {
    // Look around: of a few random spots, prefer the one visited least.
    Intent ex;
    ex.act = Act::Explore;
    int best_visits = 1 << 30;
    float best_away = -1.f;
    bool found = false;
    EntityId best_around = kNoEntity;
    // Quest 8 (the user's: the current room first): while this room has a
    // lead of its own, or she has only just come in, a spot in another room
    // is not where she looks around.
    const Room* spots_room = rooms_mode_ ? mem_.room(place_) : nullptr;
    const bool keep_to_room = spots_room != nullptr && (more_in_room(*spots_room) || clock_ - place_since_ < kSettledTicks);
    for (const auto& spot : spots) {
      float tx = spot.first, ty = spot.second;
      if (keep_to_room && (spots_room->irregular ? !spots_room->in_extent(tx, ty, 0.f) : !spots_room->holds(tx, ty, 0.f))) continue;
      // Not inside a feared thing's berth, nor where the body fell.
      // A look around ends anywhere within 0.6 of its spot, so a spot that
      // close to a berth's edge could leave her inside it: not that one either.
      bool near_feared = false;
      for (const auto& e : mem_.entities) {
        if (e.seen == 0 || e.last_place != place_) continue;
        const float berth = berth_of(e, t.p.threat);
        if (berth > 0.f && dist(e.lx, e.ly, tx, ty) < berth + 0.6f) near_feared = true;
      }
      for (const auto& hs : hazard_spots_)
        if (dist(hs.x, hs.y, tx, ty) < 2.f) near_feared = true;
      if (near_feared) continue;
      // A spot beyond a feared thing is reached by going round it: the first
      // leg of that is the spot considered here.
      EntityId around = feared_on_the_way(obs.x, obs.y, tx, ty, t.p.threat);
      if (around != kNoEntity && !detour(obs.x, obs.y, tx, ty, around, obs, t.p.threat)) continue;  // no way round: not that spot
      {  // not the way the body was just stopped going
        Intent probe;
        probe.act = Act::Explore;
        probe.tx = tx;
        probe.ty = ty;
        float hx = 0.f, hy = 0.f;
        if (setting_off(probe, obs.x, obs.y, hx, hy) && way_blocked(collision_, clock_, obs.x, obs.y, hx, hy)) continue;
      }
      auto it = visit_grid_.find({static_cast<int>(std::floor(tx / 2.f)), static_cast<int>(std::floor(ty / 2.f))});
      const int visits = it == visit_grid_.end() ? 0 : it->second;
      const float away = dist(obs.x, obs.y, tx, ty);
      if (away < 0.6f) continue;  // already here
      if (visits < best_visits || (visits == best_visits && away > best_away)) {
        best_visits = visits;
        best_away = away;
        best_around = around;
        ex.tx = tx;
        ex.ty = ty;
        found = true;
      }
    }
    // Tired with no known dock: looking around is also looking for the dock.
    // Quest 29: tired with no way home, and charge enough left to look (above her tired point before the way home
    // was lost): looking around is looking for a way back to her dock, with the battery's want behind it.
    const bool way_search = way_home_on_ && cut_off_ && a.tired > 0.f && !obs.body.docked && obs.body.battery > tired_floor_ - kCutOffReserve;
    const bool dock_hunt = (a.tired > 0.f && mem_.dock == kNoEntity) || way_search;
    auto explore_estimate = [&](int visits, float tx, float ty, std::string& why) {
      Estimate est;
      // E goes looking for the new; I prefers the familiar but still looks.
      const float new_bonus = visits == 0 ? 0.08f * (1.f - t.p.ei) + 0.01f : 0.f;
      est.d_drive[kCuriosity] = (0.08f + new_bonus) * virtues_.hope;
      if (dock_hunt) est.d_drive[kCuriosity] += 0.2f;
      est.d_drive[kCharity] = find_part(tx, ty, visits, why);
      return est;
    };
    // Quest 24: no look around for its own sake while she rests (nothing she put off is left). Never while someone
    // needs her or something is wrong: then her looks are not the lane's to stop. (What she is to set out for needs
    // no such hold: it has a pull of its own, and between it and a look around the choice is hers. A spot she has
    // not been at, the dock when she is tired, and everything else are as ever.)
    if (found && best_visits > 0 && !dock_hunt && reflect_resting() && !someone_needs_me && emergencies_.empty()) found = false;
    if (found) {
      std::string why = way_search ? "look for a way back to my dock" : dock_hunt ? "look for the dock" : (best_visits == 0 ? "look somewhere new" : "look around");
      const Estimate est = explore_estimate(best_visits, ex.tx, ex.ty, why);
      if (best_around != kNoEntity) why += " (giving " + mem_.name_of(best_around) + " a wide berth)";
      const size_t before = cands.size();
      add(ex, est, why, false, best_visits == 0 ? kLookNew : kPlain);
      if (best_visits > 0 && !dock_hunt && cands.size() > before) plain_look = static_cast<int>(cands.size()) - 1;  // Quest 9: a look around where she has been
      // Tired, no dock known, and no way home the body knows either
      // (iteration 15.1): looking for the dock carries the battery's want,
      // so it is not outvoted by whatever she was at; said once.
      if (dock_hunt && (obs.home_route < 0.f || way_search) && cands.size() > before) {
        Candidate& c = cands.back();
        c.desire += t.w.tired * a.tired;
        c.score = vote(c) + c.extra;
      }
    }
    // The exits (iteration 16, the user's rule): a doorway of this room to a
    // room she has not been in is somewhere new to learn, a step and a half
    // beyond the opening; the body finds the way through.
    // The user's exploring rule (Quest 4) orders them: "Unknown things
    // should take priority over doorways to another room, and doorways ...
    // should take priority over known objects in the current room." So
    // the doorways (and the parts of this room not seen) wait for an
    // unknown thing here (one in view she has not been up close to, or
    // something on her list in this room), but no longer for every known
    // thing to be seen again: the known things wait for them instead.
    const bool nothing_unknown = rooms_mode_ && !dock_hunt && !unknown_thing_here(obs, avoid_th);
    const bool checked_out = nothing_unknown && clock_ - place_since_ >= kSettledTicks;
    // On offer, they are what she does next unless something weighs more
    // (someone in need, a danger, her battery): a pull of their own, as her
    // word to herself is for something put off (the later list), so that
    // she does not wait about in a room she has seen while there are rooms
    // and corners she has not.
    auto exploring_rule = [&](Candidate& c) {
      // Tired, the pull is nothing (Quest 7): the battery comes before
      // anywhere new, as it did before the rule had more to pull on (a
      // tower life held to a thing to look at for 20 ticks past the tired
      // floor, and hibernated on the way to the dock).
      const float pull = a.tired > 0.f ? 0.f : 0.03f + 0.05f * virtues_.diligence + kExplorePull * explore_want_;  // Quest 6: her want to explore adds to it
      c.extra += pull;
      c.score += pull;
    };
    // A thing of this room she has only seen from afar, out of view now
    // (Quest 7, the user's rule: "objects in those areas not looked at up
    // close ... take precedence"): go and look at it up close, before the
    // doorways. In view, "go and see what it is" above does it.
    // (Tired, neither this nor a lead elsewhere is offered: the battery
    // first, as the doorways gave way to it before.)
    if (rooms_mode_ && !dock_hunt && a.tired <= 0.f) {
      const EntityRecord* pick_t = nullptr;
      float pick_d = 1e9f;
      // The one she is on her way to look at keeps her (commitment): a step
      // through a doorway on the way does not make it another room's thing
      // and hand her the nearest of this one (she went back and forth
      // through one doorway 1,495 times in a tower life that way).
      // (In view or not: her head turning as she walks took it in and out
      // of view, and she chose this one and the next by turns, a tick each.)
      // (So too one she set out to see in view, "go and see what it is": a
      // step over a doorway made it another room's thing, out of that
      // offer, and a lead back through the doorway took her the step back,
      // 51 times by turns in a tower life.)
      if (has_goal_ && goal_.act == Act::Approach && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) &&
          (goal_kind_ == kLookUpClose || goal_kind_ == kLookCloser) && thing_to_look_at(mem_.tag(goal_.target)) &&
          dist(obs.x, obs.y, goal_.tx, goal_.ty) > 0.5f + 0.2f)
        pick_t = &mem_.tag(goal_.target);
      for (const auto& e : mem_.entities) {
        if (pick_t != nullptr) break;
        if (e.last_place != place_ || !thing_to_look_at(e) || visible_of(e.id)) continue;
        const float d = dist(obs.x, obs.y, e.lx, e.ly);
        if (d <= 0.5f + 0.2f || d >= pick_d) continue;
        pick_d = d;
        pick_t = &e;
      }
      if (pick_t != nullptr) {
        Intent it;
        it.act = Act::Approach;
        it.target = pick_t->id;
        it.tx = pick_t->lx;
        it.ty = pick_t->ly;
        it.stop_at = 0.5f;  // right up to it, as "go and see what it is" goes: handling it follows from there
        {
          // Quest 13: to arm's length of its surface, where her eyes have measured that.
          const auto fd = face_depth_.find(pick_t->id);
          const float pd = dist(obs.x, obs.y, pick_t->lx, pick_t->ly);
          if (fd != face_depth_.end()) it.stop_at = stop_at_arms_length(pick_t->id, pd, std::max(0.f, pd - fd->second), true);
        }
        std::string why = "go and look at " + mem_.name_of(pick_t->id) + " up close";
        // Worth what going to see a thing in view is worth ("go and see what
        // it is": 0.2 of wonder's hope, and wonder's push), with no pull on
        // top: the thing in front of her, and a careful touch of a thing she
        // was warned about, come first (with the pull it outranked that
        // careful touch of the stove, and Jo's warning had faded by the time
        // she came back to it: a full burn where there was a careful one).
        Estimate est;
        est.d_drive[kCuriosity] = 0.2f * virtues_.hope;
        est.fear_cost = fear_estimate(*pick_t) * 0.3f;
        const size_t before = cands.size();
        add(it, est, why, false, kLookUpClose);
        if (cands.size() > before) unseen_offered = true;
      }
    }
    // Quest 8 (the user's baseboard rule): the doorways wait while a stretch
    // of this room's wall is still to be seen ("then and only then"); the
    // doorways to rooms she has not been in come before the way back to one
    // she has (pass 0, then pass 1 only if pass 0 offered nothing); the way
    // back by the doorway she came in by comes between them, below.
    const Room* here_room = mem_.room(place_);
    const bool walls_open = here_room != nullptr && walls_to_see(*here_room);
    auto door_offer = [&](const Room* here, int pass) {
      bool any = false;
      for (size_t dk = 0; dk < here->doors.size(); ++dk) {
        const auto& d = here->doors[dk];
        // Been through it (Quest 4): the room beyond is known, and if she
        // has been in it, it is not new. Not been through it, from a room
        // that goes round corners (whose edges reach round other rooms):
        // what is beyond is a room she has not been in.
        const PlaceId to = here->beyond(dk);
        bool been = false;
        if (to >= 0 && to != place_) {
          const Room* tr = mem_.room(to);
          if (tr == nullptr || room_investigated(*tr)) continue;  // Quest 7: been in and seen through, every thing looked at
          been = tr->last_in >= 0;
        }
        const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
        float nx = -(d.y1 - d.y0), ny = d.x1 - d.x0;  // across the opening
        const float nl = std::sqrt(nx * nx + ny * ny);
        if (nl < 1e-3f) continue;
        nx /= nl;
        ny /= nl;
        if (nx * (mx - obs.x) + ny * (my - obs.y) < 0.f) {  // pointing away from her
          nx = -nx;
          ny = -ny;
        }
        const float bx = mx + 1.5f * nx, by = my + 1.5f * ny;
        if (to < 0 && !here->irregular) {
          const PlaceId r = mem_.room_of_spot(bx, by, place_, 0.f);
          const Room* there = r >= 0 && r != place_ ? mem_.room(r) : nullptr;
          if (r == place_ || (there != nullptr && room_investigated(*there))) continue;  // been there and seen it through (Quest 7)
          been = there != nullptr && there->last_in >= 0;
        }
        if ((pass == 0) == been) continue;  // pass 0: rooms not been in; pass 1: the rest
        if (dist(obs.x, obs.y, bx, by) < 0.6f) continue;
        Intent ex2;
        ex2.act = Act::Explore;
        ex2.tx = bx;
        ex2.ty = by;
        std::string why2 = (to >= 0 && to != place_ && mem_.room(to) != nullptr) ? "go back to " + place_name(to) + " through the doorway: more to see there"
                                                                              : "go and learn the next room, through the doorway";
        const Estimate est2 = explore_estimate(0, bx, by, why2);
        const size_t before = cands.size();
        add(ex2, est2, why2, false, kLookNew);
        if (cands.size() > before) {
          exploring_rule(cands.back());
          unseen_offered = true;
          any = true;
        }
      }
      return any;
    };
    // Quest 11 (the user, 11 November: "once all interesting things are
    // known to her in the room, she ... wants to check out another room she
    // sees a doorway for, then goes to that room ... always unknown before
    // traversing back to the known room ... to find other doorways"): a
    // doorway she knows to a room she has not been in no longer waits for
    // the rest of this room's walls; the stretches of wall not yet seen
    // are for when no such doorway is known (they stay leads of the room,
    // gone back to, and are how she finds its other doorways).
    const bool new_room_door = checked_out && here_room != nullptr && (!walls_open || rooms_mode_) && door_offer(here_room, 0);
    // The perimeter rule (Quest 4, the user's): the nearest part of this
    // room out of sight from where she has been, as worth seeing as the next
    // room, under the same rule.
    // (Quest 8: the walls' leads as soon as she has looked round the room and
    // nothing unknown is in it, not after the settling time: the baseboard is
    // followed first, then the doorways.)
    const bool walls_ready = nothing_unknown && room_look_left_ == 0;
    if ((checked_out || walls_ready) && !(rooms_mode_ && new_room_door))
      if (const Room* here = mem_.room(place_)) {
        const Room::MoreToSee* pick_m = nullptr;
        float pick_d = 1e9f;
        for (const auto& m : here->more) {
          if (m.seen || m.tries >= 3) continue;
          if (m.kind == 2) continue;  // Quest 8: a wall behind a thing is seen by looking at the thing (above)
          if (!checked_out && m.kind == 0) continue;  // the scan rule's parts keep to the settling time, as before
          const float d = dist(obs.x, obs.y, m.x, m.y);
          if (d >= 0.6f && d < pick_d) {
            pick_d = d;
            pick_m = &m;
          }
        }
        if (pick_m != nullptr) {
          Intent ex3;
          ex3.act = Act::Explore;
          ex3.tx = pick_m->x;
          ex3.ty = pick_m->y;
          std::string why3 = pick_m->kind == 3   ? "go and see the stretch of this room's wall I have not seen"
                             : pick_m->kind == 1 ? "go and see where this room's wall goes on, out of sight from here"
                                                 : "go and see the part of this room I cannot see from here";
          const Estimate est3 = explore_estimate(0, ex3.tx, ex3.ty, why3);
          const size_t before = cands.size();
          add(ex3, est3, why3, false, kLookNew);
          if (cands.size() > before) {
            exploring_rule(cands.back());
            unseen_offered = true;
          }
        }
      }
    // The way back (Quest 8, the user's: "then and only then ... would she go
    // back into the previous room, if there are not more unknown rooms in
    // the current room"): this room seen through, nothing new through its
    // doorways, a room up the trail with more to see: back through the
    // doorway she came in by. Then the doorways to rooms she has been in
    // that are not seen through (not on the trail), then any lead on the
    // floor (Quest 7).
    if (checked_out && !unseen_offered && a.tired <= 0.f && here_room != nullptr && !walls_open && !room_trail_.empty()) {
      PlaceId target_room = -1;
      for (size_t k = room_trail_.size(); k-- > 0 && target_room < 0;) {
        const Room* tr = mem_.room(room_trail_[k]);
        if (tr == nullptr || tr->floor != floor_) break;
        bool leads = more_in_room(*tr);
        for (size_t dk = 0; dk < tr->doors.size() && !leads; ++dk) {
          bool known = false;
          if (door_leads_on(*tr, dk) && door_beyond(*tr, dk, known) != place_) leads = true;
        }
        if (leads) target_room = tr->place;
      }
      const PlaceId back = room_trail_.back();
      if (target_room >= 0)
        for (size_t dk = 0; dk < here_room->doors.size(); ++dk) {
          if (here_room->beyond(dk) != back) continue;
          const auto& d = here_room->doors[dk];
          const float mx = 0.5f * (d.x0 + d.x1), my = 0.5f * (d.y0 + d.y1);
          float nx = -(d.y1 - d.y0), ny = d.x1 - d.x0;
          const float nl = std::sqrt(nx * nx + ny * ny);
          if (nl < 1e-3f) continue;
          nx /= nl;
          ny /= nl;
          if (nx * (mx - obs.x) + ny * (my - obs.y) < 0.f) {
            nx = -nx;
            ny = -ny;
          }
          const float bx = mx + 1.5f * nx, by = my + 1.5f * ny;
          if (dist(obs.x, obs.y, bx, by) < 0.6f) break;
          Intent ex6;
          ex6.act = Act::Explore;
          ex6.tx = bx;
          ex6.ty = by;
          std::string why6 = "go back to " + place_name(back) + " through the doorway I came in by" +
                             (target_room == back ? ": more to see there" : ", on my way to " + place_name(target_room) + ": more to see there");
          const Estimate est6 = explore_estimate(0, bx, by, why6);
          const size_t before = cands.size();
          add(ex6, est6, why6, false, kLookNew);
          if (cands.size() > before) {
            exploring_rule(cands.back());
            unseen_offered = true;
          }
          break;
        }
    }
    if (checked_out && !unseen_offered && here_room != nullptr && !walls_open) door_offer(here_room, 1);
    // A lead elsewhere on this floor (Quest 7, the user's rule): with this
    // room seen through, the nearest thing not yet looked at up close in a
    // room she has been in, part of one not seen, or doorway of one to a
    // room not fully investigated, before the stairs and before any check
    // of the familiar.
    if (checked_out && !unseen_offered && a.tired <= 0.f) {
      const Lead lead = nearest_lead(obs);
      if (lead.found) {
        Intent ex5;
        if (lead.thing != kNoEntity) {
          ex5.act = Act::Approach;
          ex5.target = lead.thing;
          ex5.stop_at = 1.5f;
        } else {
          ex5.act = Act::Explore;
        }
        ex5.tx = lead.x;
        ex5.ty = lead.y;
        std::string why5 = "go back to " + place_name(lead.room) + ": " + lead.what;
        Estimate est5 = explore_estimate(0, ex5.tx, ex5.ty, why5);
        if (lead.thing != kNoEntity) est5.fear_cost = fear_estimate(mem_.entity(lead.thing)) * 0.3f;
        const size_t before = cands.size();
        add(ex5, est5, why5, false, kLookNew);
        if (cands.size() > before) {
          exploring_rule(cands.back());
          unseen_offered = true;
        }
      }
    }
    // The stairs (Quest 4, floors): a floor she has not been on is rooms she
    // has not been in, under the same rule, once this floor has nothing
    // more to see (no doorway to a room not fully investigated, no part of a
    // room not seen, no thing not looked at up close: Quest 7): she finishes
    // a floor before she takes the stairs, and goes to them from wherever
    // she is on it. To a floor she has been on: toward one with more to see
    // (one of those, or stairs to a floor not been on).
    const bool floor_done = (checked_out && !more_on_floor(floor_)) || (nothing_unknown && floor_quiet(floor_));
    // Quest 11 (the user: "if she sees the stairs, she should decide if it
    // is more interesting than finishing the floor up, and if she does she
    // goes to the next floor"): the stairs she wishes for (her choice at
    // their first sight, a floor to go back to and finish, a whim's thing
    // on another floor) are on offer before this floor is done, once the
    // room she is in has nothing interesting left, and are worth more than
    // its doorways.
    const Room* wish_room = mem_.room(place_);
    const int wish_way = rooms_mode_ && !dock_hunt && a.tired <= 0.f && !(wish_room != nullptr && interesting_left(*wish_room)) ? wish_dir() : 0;
    // (And the user's "always unknown before traversing back to the known":
    // with this floor done, stairs to a floor she has not been on come
    // before the way back to a floor she left with more to see; that is
    // for when there is no new floor, or for the low chance above.)
    bool new_floor_by_stairs = false;
    if (rooms_mode_ && floor_done)
      for (const auto& e : mem_.entities) {
        if (e.person || e.seen == 0 || stairs_let_be(e)) continue;  // (q40: stairs she leaves be a while are not her way now)
        const int goes = stairs_go(e.id);
        const Room* sr = goes != 0 ? mem_.room(e.last_place) : nullptr;
        if (sr == nullptr || sr->floor != floor_) continue;
        new_floor_by_stairs = new_floor_by_stairs || ((goes & 1) && floor_new(floor_ + 1)) || ((goes & 2) && floor_new(floor_ - 1));
      }
    if (floor_done || wish_way != 0)
      for (const auto& e : mem_.entities) {
        if (e.person || e.seen == 0) continue;
        const int goes = stairs_go(e.id);
        if (goes == 0 || stairs_let_be(e)) continue;  // q40: a walk to them got her nowhere a while ago
        const Room* sr = mem_.room(e.last_place);
        if (sr == nullptr || sr->floor != floor_) continue;
        for (int dir = 1; dir >= -1; dir -= 2) {
          if (!(goes & (dir > 0 ? 1 : 2))) continue;
          const bool wished = wish_way == dir;
          if (!floor_done && !wished) continue;
          const bool fresh = floor_new(floor_ + dir);
          if (!fresh && !wished && new_floor_by_stairs) continue;  // Quest 11: the new floor first
          bool worth = fresh || wished;
          for (int f = floor_ + dir; !worth && !floor_new(f) && f != floor_ && std::abs(f) < 100; f += dir) worth = floor_open(f);
          if (!worth) continue;
          Intent up;
          up.act = Act::Explore;
          up.target = e.id;
          up.tx = e.lx;
          up.ty = e.ly;
          up.climb = dir;
          std::string why4 = std::string(dir > 0 ? "go up the stairs" : "go down the stairs") +
                             (wished && !floor_done ? ": " + wish_why_
                                                    : (fresh ? (dir > 0 ? " and learn the floor above" : " and learn the floor below") : " to the floors with more to see"));
          const Estimate est4 = explore_estimate(0, up.tx, up.ty, why4);
          const size_t before = cands.size();
          add(up, est4, why4, false, kLookNew);
          if (cands.size() > before) {
            exploring_rule(cands.back());
            if (wished && !floor_done) {
              cands.back().extra += kWishPull;
              cands.back().score += kWishPull;
            }
            unseen_offered = true;
          }
        }
      }
    // The walk already under way is a candidate of its own, so that commitment
    // holds to that spot rather than to looking around in general.
    // (Quest 4, floors: up or down the stairs is under way until she is on
    // the next floor, through the rooms on the way, and keeps the exploring
    // rule's pull it was chosen with.)
    if (has_goal_ && goal_.act == Act::Explore && (goal_.climb != 0 || dist(obs.x, obs.y, goal_.tx, goal_.ty) >= 0.6f)) {
      auto it = visit_grid_.find({static_cast<int>(std::floor(goal_.tx / 2.f)), static_cast<int>(std::floor(goal_.ty / 2.f))});
      std::string why_on;  // the goal keeps the why it was chosen with
      const size_t before = cands.size();
      add(goal_, explore_estimate(it == visit_grid_.end() ? 0 : it->second, goal_.tx, goal_.ty, why_on), goal_why_.empty() ? "keep going" : goal_why_);
      if ((goal_.climb != 0 || on_landing_walk()) && cands.size() > before) {  // (Quest 9: and the rest of it, off the stairs)
        exploring_rule(cands.back());
        unseen_offered = true;
      } else if (rooms_mode_ && goal_extra_ > 0.f && cands.size() > before) {
        // Quest 11: a walk to a lead keeps the pull it was chosen with. (On a
        // doorway between two rooms, each with a stretch of wall to see that
        // lay through the other, the room she stepped into offered its own
        // lead with the pull and the walk under way without: she went over
        // the doorway and back 977 times in a tower life.)
        cands.back().extra += goal_extra_;
        cands.back().score += goal_extra_;
      }
    }
    // Someone she knows, out of view, seen a while ago (2 November): with the
    // want up and nobody in view, going to where she last saw them, in case
    // they need anything, is worth the chance of finding them. Not someone
    // who sent her away, or whom she looked for there and did not find.
    // (Quest 8, the user's: "the current room should take more precedence
    // than previous room if exploring": not while this room has a lead of
    // its own, a thing to look at up close or a stretch of wall to see. In
    // the headset's lobby everyone was in the hall, so from any side room the
    // want sent her straight back: the homesickness of the q12 run.)
    // Quest 11 (the user, 11 November: "Same thing with people, but people
    // are higher on the interesting list"): someone she has not been up
    // close to, seen in this room lately, is gone up to, before the things:
    // near enough to see how they are and to speak. Not someone with a need
    // open (that has its own options), who sent her away, whom she fears,
    // or who walked off from her twice.
    if (rooms_mode_ && !dock_hunt && a.tired <= 0.f) {
      const EntityRecord* pick_m = nullptr;
      float pick_md = 1e9f;
      for (const auto& e : mem_.entities) {
        if (!e.person || e.seen == 0 || met_.count(e.id) || e.specific_fear > 0.3f || gone_.count(e.id)) continue;
        if (e.last_place != place_ || now_ - e.last_seen > kMeetFresh || active_need(e.id)) continue;
        const auto room = room_until_.find(e.id);
        if (request_of(e.id, "sent-away") || (room != room_until_.end() && clock_ < room->second)) continue;
        auto mt = meet_tries_.find(e.id);
        if (mt != meet_tries_.end() && mt->second >= 2) continue;
        const float d = dist(obs.x, obs.y, e.lx, e.ly);
        if (d < pick_md) {
          pick_md = d;
          pick_m = &e;
        }
      }
      if (pick_m != nullptr && pick_md > 1.5f + 0.15f) {
        Intent it;
        it.act = Act::Approach;
        it.target = pick_m->id;
        it.tx = pick_m->lx;
        it.ty = pick_m->ly;
        it.stop_at = 1.5f;
        Estimate est;
        est.d_drive[kCuriosity] = 0.3f * virtues_.hope;  // a thing in view is worth 0.2 of hope: people first
        est.fear_cost = fear_estimate(*pick_m);
        const size_t before_m = cands.size();
        add(it, est, "go up to " + mem_.name_of(pick_m->id) + ": someone I have not met up close", false, kFind);
        if (cands.size() > before_m) {
          cands.back().extra += kPeopleFirst;
          cands.back().score += kPeopleFirst;
        }
      }
    }
    const bool room_first = rooms_mode_ && here_room != nullptr && more_in_room(*here_room);
    if (want_to_find > 0.f && charity_means_ < 1.f && !room_first) {
      const EntityRecord* pick_p = nullptr;
      for (const auto& e : mem_.entities) {
        if (!e.person || e.seen == 0 || e.specific_fear > 0.3f || visible_of(e.id) || gone_.count(e.id)) continue;
        if (now_ - e.last_seen > kCharityFindTicks || now_ - e.last_seen < kCharityFindAfterTicks) continue;
        // Someone with a need of hers open has their own option (above), and
        // someone who said no or not now is left be until something changes.
        if (active_need(e.id)) continue;
        const auto room = room_until_.find(e.id);
        if (request_of(e.id, "sent-away") || (room != room_until_.end() && clock_ < room->second)) continue;
        if (dist(obs.x, obs.y, e.lx, e.ly) <= 1.5f + 0.15f) continue;  // already by where they were
        if (!pick_p || e.last_seen > pick_p->last_seen) pick_p = &e;
      }
      if (pick_p) {
        Intent it;
        it.act = Act::Approach;
        it.target = pick_p->id;
        it.tx = pick_p->lx;
        it.ty = pick_p->ly;
        it.stop_at = 1.5f;
        Estimate est;
        est.d_drive[kCharity] = want_to_find * kFindPerson;
        est.fear_cost = fear_estimate(*pick_p);
        add(it, est, "go and find " + mem_.name_of(pick_p->id) + ", in case they need anything", false, kFind);
      }
    }
    // A noise that has her attention (iteration 13), her own call or an order
    // to go: going to see what it was, at the spot it came from; a noise she
    // cannot place, a look around for it. Wonder is for it, a start (fear)
    // against. Not into a feared thing's berth, nor where she fell. (A thing
    // that was not there before has the ordinary options over it.)
    if (has_novelty_ && novelty_.thing == kNoEntity && (novelty_.phase == 3 || novelty_.phase == 4)) {
      Intent go;
      bool ok = false;
      if (novelty_.placed) {
        go.act = Act::Explore;
        go.tx = novelty_.call_via ? novelty_.call_via_x : novelty_.x;  // (q35b: by a doorway first)
        go.ty = novelty_.call_via ? novelty_.call_via_y : novelty_.y;
        ok = novelty_why_not().empty() && dist(obs.x, obs.y, go.tx, go.ty) >= 0.6f;
      } else if (found) {
        go = ex;
        ok = true;
      }
      if (ok) {
        Estimate est;
        est.d_drive[kCuriosity] = (0.1f + 0.08f * (1.f - t.p.ei)) * virtues_.hope;
        est.fear_cost = 0.15f * novelty_.level * (0.3f + t.p.threat);
        const size_t before = cands.size();
        add(go, est, novelty_.call ? "go and see who called me" : novelty_.placed ? "go and see what that noise was" : "look around for what made that noise", false, kLookNew);
        if (cands.size() > before) {
          Candidate& c = cands.back();
          c.go_and_see = true;
          c.push[kWonder] = kPassionShare * felt(kWonder);
          c.passion = 0.f;
          for (int e = 0; e < kEmotionCount; ++e) c.passion += c.push[e];
          c.score = vote(c) + c.extra;
        }
      }
    }
  }
  // Something put off for when she is free (iteration 13): the next thing on
  // her list, offered when nothing presses (nobody in need, no emergency,
  // nothing unexpected on her mind, not holding still). A small pull of its
  // own: she said she would look into it. Told to go and see it, she goes.
  if (!has_novelty_ && !later_.empty() && !someone_needs_me && emergencies_.empty() && clock_ >= hold_until_) {
    size_t i = later_pursuing_ && later_index_ < later_.size() ? later_index_ : 0;
    // Quest 24: the thing of her list her reflection lane picked (the nearest she can set out for, not only the first
    // on the list): free now, by her own finding, so no "later is not now" and no waiting for this room's leads.
    bool taking = false;
    if (reflect_taking() && !later_pursuing_)
      for (size_t k = 0; k < later_.size() && !taking; ++k)
        if (later_[k].key == reflect_.take_key) {
          i = k;
          taking = true;
        }
    const Later& L = later_[i];
    Intent it;
    bool ok = go_later_now_ || later_pursuing_ || taking || clock_ - L.since >= kLaterTicks;  // "later" is not "now"
    if (L.thing != kNoEntity) {
      const auto& e = mem_.entity(L.thing);
      const Visible* lv = visible_of(L.thing);
      it.act = Act::Approach;
      it.target = L.thing;
      it.tx = lv ? lv->x : e.lx;
      it.ty = lv ? lv->y : e.ly;
      it.stop_at = 1.0f;
      ok = ok && e.specific_fear <= avoid_th && !leaving_be(L.thing) && dist(obs.x, obs.y, it.tx, it.ty) > it.stop_at + 0.2f;
    } else {
      it.act = Act::Explore;
      it.tx = L.x;
      it.ty = L.y;
      ok = ok && dist(obs.x, obs.y, L.x, L.y) >= 0.6f;
      for (const auto& e : mem_.entities) {
        if (e.seen == 0 || e.last_place != place_) continue;
        const float berth = berth_of(e, t.p.threat);
        if (berth > 0.f && dist(e.lx, e.ly, L.x, L.y) < berth + 0.6f) ok = false;
      }
      for (const auto& hs : hazard_spots_)
        if (dist(hs.x, hs.y, L.x, L.y) < 2.f) ok = false;
    }
    if (ok) {
      Estimate est;
      est.d_drive[kCuriosity] = (0.1f + 0.05f * (1.f - t.p.ei)) * virtues_.hope;
      if (L.thing != kNoEntity) est.fear_cost = fear_estimate(mem_.entity(L.thing)) * 0.3f;
      // Something on her list in a room she has not been in (2 November):
      // going to see it is going to that room, which might find someone to
      // help, as the doorway itself is worth; so the thing seen through the
      // doorway still comes before the bare doorway (the user's order).
      std::string why = "go and see about " + L.what + " from before";
      {
        auto vg = visit_grid_.find({static_cast<int>(std::floor(it.tx / 2.f)), static_cast<int>(std::floor(it.ty / 2.f))});
        est.d_drive[kCharity] = find_part(it.tx, it.ty, vg == visit_grid_.end() ? 0 : vg->second, why);
      }
      const size_t before = cands.size();
      add(it, est, why, false, kLookNew);
      if (cands.size() > before) {
        Candidate& c = cands.back();
        c.later = static_cast<int>(i);
        // Her own word to herself; an order settles it. Her want to explore
        // (Quest 6) lifts it as it lifts a doorway, so the user's order holds.
        // Quest 7, the same order: something put off in another room waits
        // (no lift) while a thing of this room is still to be looked at.
        const Room* here_r = rooms_mode_ ? mem_.room(place_) : nullptr;
        const bool in_this_room = here_r == nullptr || (L.thing != kNoEntity ? mem_.tag(L.thing).last_place == place_ : here_r->holds(it.tx, it.ty, 0.f));
        // (Quest 8: and while a stretch of this room's wall is to be seen, or
        // she has only just come into this room: the current room first.)
        const bool waits = rooms_mode_ && !in_this_room && !go_later_now_ && !taking &&
                           (unknown_thing_here(obs, avoid_th) || (here_r != nullptr && walls_to_see(*here_r)) || clock_ - place_since_ < kSettledTicks);
        // (Quest 24: and what her reflection lane found she is free for has a pull of its own, kTakePull: by her own
        // finding nothing she is doing changes anything, and this she said she would see to. Less than an order's.)
        const float held = go_later_now_ ? 1.f : (waits ? 0.f : 0.03f + 0.05f * virtues_.diligence + kExplorePull * explore_want_) + (taking ? kTakePull : 0.f);
        c.extra += held;
        c.score += held;
      }
    }
  }
  // The user's rule (Quest 7): "she checks out all objects in every room
  // before she goes to looking for things that may be different, [and] if
  // she already knows about something static not doing anything in the same
  // location as last time, then that object should not peak her curiosity at
  // all." So no check while a lead is left on this floor, and never of a
  // thing that has never been seen to move.
  // The user's words of Quest 9 put the last step after it: "makes a
  // decision on what to do based on what is in the room and unexplored areas
  // first before getting bored and checking on things she already knows
  // about to see if any changes have happened for her to update her memory
  // with". So with nothing unexplored on offer, a still thing is worth a
  // check too: her rounds, the one seen longest ago first; and bored (her
  // curiosity up, or her want to explore) they carry an exploring lead's
  // pull, above a look around where she has been. (Only where she knows
  // rooms: the worlds without them are as they were.)
  const bool rounds_on = rooms_mode_;
  const bool bored = rounds_on && (a.deficit[kCuriosity] >= kBoredAt || explore_want_ >= kBoredAt);
  if (!unseen_offered && !(rooms_mode_ && more_on_floor(floor_))) {
    // Check on something familiar: go back to a known thing and see whether
    // it is still there and as it was. Things that tend to move, and things
    // not seen for a while, are worth more; an I prefers this to the new.
    // (Quest 4: not while the next room or an unseen part of this one is on
    // offer: the user's exploring rule puts those first.)
    const EntityRecord* pick_e = nullptr;
    float pick_value = 0.f;
    bool pick_still = false;
    for (const auto& e : mem_.entities) {
      if (e.seen == 0 || e.person || e.id == mem_.dock) continue;
      const bool still = e.moves == 0;
      if (still && !rounds_on) continue;  // Quest 7: static where it was: nothing to check (Quest 9: until nothing unexplored is left)
      // Her rounds keep to her floor, and a record of the dock or of the
      // stairs is no round's.
      if (still && (floor_of_x(e.lx) != floor_ || mem_.trait(e.id, "kind") == "dock" || stairs_go(e.id) != 0)) continue;
      // Nor one she lets be (as good a look as she can get from where she
      // can get to): no round comes nearer.
      if (still) {
        auto lt = look_tries_.find(e.id);
        if (lt != look_tries_.end() && lt->second >= 2) continue;
      }
      if (visible_of(e.id)) continue;  // in view already: nothing to check
      if (gone_.count(e.id)) continue;  // looked for where it was, and gone: not again until it turns up (iteration 10)
      if (e.specific_fear > avoid_th) continue;
      if (spots_be_on_ && leaving_be(e.id)) continue;  // Quest 26: nor one she is leaving be ("I cannot get to it from here: I leave it be for a while", and chosen again at once)
      // Already by where it was (iteration 14): nothing to go to. (Right
      // under a camera, it cannot be seen from there either.)
      if (dist(obs.x, obs.y, e.lx, e.ly) <= 1.5f + 0.15f) continue;
      // (A round made counts from when she made it, seen or not: come to its
      // spot with it out of her sight, it is not gone to again at once.)
      Tick since = e.last_seen;
      if (still) {
        auto rd = rounds_made_.find(e.id);
        if (rd != rounds_made_.end()) since = std::max(since, rd->second);
      }
      // (Her rounds go by the world's time since she saw it, as a sighting is
      // timed; a check of a thing that moves keeps its old measure.)
      const Tick age = still ? now_ - since : clock_ - since;
      const float stale = clamp01(static_cast<float>(age) / (still ? kRoundsStale : 60.f));
      float value = stale * (0.4f + 0.6f * (1.f - e.stay_put));
      // A round (Quest 9) is due once she has not seen the thing for a while
      // (kRoundsMin ticks), the one seen longest ago first.
      if (still) value = age >= kRoundsMin ? 0.21f + 0.79f * stale : 0.f;
      if (value > pick_value) {
        pick_value = value;
        pick_e = &e;
        pick_still = still;
      }
    }
    if (pick_e && pick_value > 0.2f) {
      Intent it;
      it.act = Act::Approach;
      it.target = pick_e->id;
      it.tx = pick_e->lx;
      it.ty = pick_e->ly;
      it.stop_at = 1.5f;
      Estimate est;
      est.d_drive[kCuriosity] = (0.02f + 0.12f * t.p.ei) * virtues_.hope * (0.5f + pick_value);
      const size_t before = cands.size();
      add(it, est, pick_still ? "go and see whether " + mem_.name_of(pick_e->id) + " is as I left it" : "check on something familiar", false, kCheck);
      // Her rounds (Quest 9) carry the pull an exploring lead has: bored,
      // they are what there is to find out.
      if (pick_still && bored && cands.size() > before) {
        Candidate& c = cands.back();
        const float pull = a.tired > 0.f ? 0.f : 0.03f + 0.05f * virtues_.diligence + kExplorePull * explore_want_;
        c.extra += pull;
        c.score += pull;
        // And bored, her rounds come before a look around where she has been
        // (the user's order: the unexplored, then what she knows).
        if (plain_look >= 0 && plain_look < static_cast<int>(cands.size()) - 1 && !cands[static_cast<size_t>(plain_look)].intent.climb &&
            cands[static_cast<size_t>(plain_look)].intent.act == Act::Explore)
          cands.erase(cands.begin() + plain_look);
      }
    }
  }

  // Come to check on a thing, out of sight, its place not in view yet
  // (iteration 15): a look there first, so that whether it is there is seen
  // before anything else is worth more. (Within reach of a thing there was
  // no going to it any more, so with her eyes on a passer-by the check fell
  // away unmade, and she came back to make it again.)
  if (obs.view.known && has_goal_ && at_goal_since_ >= 0 && goal_kind_ == kCheck && (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) &&
      goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && !visible_of(goal_.target) &&
      !in_clear_view(obs, goal_.tx, goal_.ty)) {
    Estimate est;
    est.d_drive[kCuriosity] = 0.1f * virtues_.hope;
    add(goal_, est, "a look where it should be, first", false, kCheck);
  }
  // So too come to look at a thing up close (Quest 7), its spot not in view
  // yet: the look is what she came for.
  // (Quest 9: and "go and see what it is", followed through.)
  if (obs.view.known && has_goal_ && at_goal_since_ >= 0 && (goal_kind_ == kLookUpClose || (rooms_mode_ && goal_kind_ == kLookCloser)) && goal_.act == Act::Approach &&
      goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) && !visible_of(goal_.target) &&
      !in_clear_view(obs, goal_.tx, goal_.ty)) {
    Estimate est;
    est.d_drive[kCuriosity] = 0.2f * virtues_.hope;
    add(goal_, est, "a look at " + mem_.name_of(goal_.target) + ", now I am here", false, kLookUpClose);
  }

  // The thing she is on her way to, out of the camera's view a moment
  // (iteration 14): a turn of her head to glance at someone is not the thing
  // gone. Seen here within working memory, where it was out of view now, it
  // stays on offer where she saw it last, from memory (seen roughly: no
  // touch until she has looked again). Eyes that see all round never lose it.
  // So too a thing eyes that keep tracks missed for one frame (iteration
  // 15), its place in view: seen there a tick ago, it is there. (A dock
  // dropped from two frames had her going to it and looking about by turns.)
  std::vector<Visible> things = visible_;
  if (obs.view.known && has_goal_ && goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) &&
      !visible_of(goal_.target)) {
    const auto& ge = mem_.entity(goal_.target);
    if (!ge.person && ge.seen > 0 && ge.last_place == place_ && now_ - ge.last_seen <= working_ticks_ &&
        (!in_view(obs, ge.lx, ge.ly) || (eyes_track() && now_ - ge.last_seen <= 1))) {
      Visible gv;
      gv.id = ge.id;
      gv.q = ge.stable();
      gv.x = ge.lx;
      gv.y = ge.ly;
      gv.distance = dist(obs.x, obs.y, ge.lx, ge.ly);
      gv.clear = false;
      things.push_back(gv);
    }
  }
  for (const auto& v : things) {
    const auto& e = mem_.entity(v.id);
    const float d = v.distance;
    Intent base;
    base.target = v.id;
    base.tx = v.x;
    base.ty = v.y;
    // Focus-gated recall (iteration 10): a thing she does not have in mind is
    // seen from the corner of her eye. No memory is searched for it and
    // nothing is weighed for it but keeping away, if it is feared (fear is on
    // its record: a gut feeling, not a search). To do more, she looks first.
    if (!primed(v.id)) {
      add_retreat(v, e, base, e.person ? "keep away from a feared person" : "keep away from it");
      continue;
    }

    if (e.person) {
      const Need* need = active_need(v.id);
      // While the rescue order points at someone else, this person's need waits.
      if (focus_ != kNoEntity && v.id != focus_) need = nullptr;
      const float p_accept = 0.5f + 0.3f * virtues_.faith;
      // Their requests in words, honoured when nothing more serious is going on.
      if (focus_ == kNoEntity) {
        if (const Need* rq = request_of(v.id, "called")) {
          if (d > 1.3f) {
            Intent it = base;
            it.act = Act::Approach;
            it.stop_at = 1.0f;
            Estimate est;
            est.d_drive[kCharity] = rq->severity;
            est.fear_cost = fear_estimate(e);
            add(it, est, "come when called", true, kRequest);
          }
        }
        if (const Need* rq = request_of(v.id, "follow")) {
          if (d > 2.0f) {
            Intent it = base;
            it.act = Act::Approach;
            it.stop_at = 1.5f;
            Estimate est;
            est.d_drive[kCharity] = rq->severity;  // keeping up is never finished: a steady pull each time they get ahead
            est.d_drive[kAttachment] = 0.05f;
            est.fear_cost = fear_estimate(e);
            add(it, est, "keep up with " + mem_.name_of(v.id), true, kRequest);
          }
        }
        if (const Need* rq = request_of(v.id, "sent-away")) {
          if (d < 4.f) {
            Intent it = base;
            it.act = Act::Retreat;
            Estimate est;
            est.d_drive[kCharity] = rq->severity;
            add(it, est, "give " + mem_.name_of(v.id) + " room, as asked", false, kRequest);
          }
        }
      }
      if (need && need->status == NeedStatus::Unasked && clock_ - need->last_offer > 5) {
        if (d <= kOfferRange) {
          Intent it = base;
          it.act = Act::Offer;
          int helped_well = 0;
          for (const auto& x : mem_.experiences)
            if (x.act == Act::Help && !x.imagined && x.reward > 0.f) helped_well += x.count;
          it.text = helped_well == 0 ? "Is there anything I can do? I have not done this before."
                                     : "I think I can help with that; I have done it " + std::string(helped_well == 1 ? "once" : std::to_string(helped_well) + " times") +
                                           " before. Would you like me to?";
          Estimate est;
          est.d_fear[kWorseOff] = p_accept * 0.8f * need->severity;
          est.d_drive[kCharity] = p_accept * 0.5f * need->severity;
          care(v.id, est);
          add(it, est, "offer help", true);
        } else {
          Intent it = base;
          it.act = Act::Approach;
          it.stop_at = kOfferRange - 0.5f;
          Estimate est;
          est.d_fear[kWorseOff] = 0.8f * p_accept * 0.8f * need->severity;
          est.d_drive[kCharity] = 0.8f * p_accept * 0.5f * need->severity;
          est.fear_cost = fear_estimate(e);
          care(v.id, est);
          add(it, est, "go to a person who may need help", true);
        }
      }
      const Promise* pr = need && need->status == NeedStatus::NotNow ? promise_to(v.id, need->state) : nullptr;
      if (need && need->status == NeedStatus::NotNow && (pr ? clock_ >= pr->due : clock_ - need->last_offer > 20)) {
        // Coming back as she said she would: the need still counts a little,
        // and her word counts on its own, as finishing what she started does
        // (diligence), more the longer it has been owed.
        const float owed = pr ? 0.08f * virtues_.diligence * std::min(1.f, static_cast<float>(clock_ - pr->due + 20) / 40.f) : 0.f;
        const size_t before = cands.size();
        if (d <= kOfferRange) {
          Intent it = base;
          it.act = Act::Offer;
          it.text = pr ? "I said I would come back. Is now a better time?" : "Is now a better time?";
          Estimate est;
          est.d_fear[kWorseOff] = 0.5f * p_accept * 0.8f * need->severity;
          est.d_drive[kCharity] = 0.5f * p_accept * 0.5f * need->severity;  // wanting to help: desire, as for the first offer
          care(v.id, est);
          add(it, est, pr ? "come back and ask again, as I said I would" : "offer again later", true);
        } else if (pr) {
          Intent it = base;
          it.act = Act::Approach;
          it.stop_at = kOfferRange - 0.5f;
          Estimate est;
          est.d_fear[kWorseOff] = 0.4f * p_accept * 0.8f * need->severity;
          est.d_drive[kCharity] = 0.4f * p_accept * 0.5f * need->severity;
          est.fear_cost = fear_estimate(e);
          care(v.id, est);
          add(it, est, "go back to " + mem_.name_of(v.id) + " as I said I would", true);
        }
        if (cands.size() > before) {
          cands.back().extra += owed;  // her word: outside the vote, like commitment
          cands.back().score += owed;
        }
      }
      if (need && need->status == NeedStatus::Accepted) {
        Intent it = base;
        if (d <= kHelpRange) {
          it.act = Act::Help;
          Estimate est;
          est.d_drive[kCharity] = need->severity;
          est.d_fear[kWorseOff] = 0.8f * need->severity;
          est.d_drive[kMastery] = 0.2f;
          care(v.id, est);
          add(it, est, "carry out accepted help", true);
        } else {
          it.act = Act::Approach;
          it.stop_at = kHelpRange - 0.3f;
          Estimate est;
          est.d_fear[kWorseOff] = 0.4f * need->severity;
          est.d_drive[kCharity] = 0.5f * need->severity;  // they said yes: she wants to help (desire), not only worries (passion)
          est.fear_cost = fear_estimate(e) * 0.5f;
          care(v.id, est);
          add(it, est, "go to help", true);
        }
      }
      if (need && need->severity >= 0.9f && (need->status == NeedStatus::Unasked || need->status == NeedStatus::Offered) &&
          clock_ - last_fetch_ > 50 && (e.current_state() == "unconscious" || clock_ - need->since > 6)) {
        Intent it = base;
        it.act = Act::FetchHuman;
        Estimate est;
        est.d_fear[kWorseOff] = 0.6f * need->severity;
        est.d_drive[kCharity] = 0.3f * need->severity;
        care(v.id, est);
        add(it, est, "get another person", true);
      }
      const bool friend_ = e.trust().score(virtues_.faith) >= 0.5f && e.specific_fear < 0.2f;
      const auto room = room_until_.find(v.id);
      const bool giving_room = request_of(v.id, "sent-away") || (room != room_until_.end() && clock_ < room->second);
      if (!need && friend_ && a.deficit[kAttachment] > 0.3f && d > 1.8f && !giving_room) {
        Intent it = base;
        it.act = Act::Approach;
        it.stop_at = 1.5f;
        Estimate est;
        est.d_drive[kAttachment] = 0.1f + 0.2f * warmth(e);  // a friend's company is worth more
        add(it, est, "be near a friend", false, kNearFriend);
      }
      // Someone who pushes Tifa around is given room, unless they need help.
      if (!need && e.trust().respect() < 0.5f && e.trust().forced > 0 && d < 2.f) {
        Intent it = base;
        it.act = Act::Retreat;
        Estimate est;
        est.d_drive[kAutonomy] = 0.3f;
        add(it, est, "keep my distance from someone who pushes me around");
      }
      add_retreat(v, e, base, "keep away from a feared person");
      continue;
    }

    // Things.
    // A thing that was not here before, seen first this tick (iteration 14):
    // her eyes go to it before anything is done about it. Next tick it is
    // something unexpected, or a danger, first.
    if (pending_new_.count(v.id)) continue;
    const float fe = fear_estimate(e);
    const float ca = caution(e, t.p.threat);
    const bool suspected = e.suspected != kNoEntity && !e.verified_not;
    bool warned_about = false;  // someone said "careful": slowly, and lightly
    for (const auto& c : e.claims) warned_about = warned_about || !c.safe;
    // The knowledge ladder (iteration 8). Something she read about it, or was
    // told by someone whose word is set aside, and has not checked: she tries
    // it small, slowly and with a light touch, as after a warning. What she
    // read speaks quietly in reason, and only where she has not lived it.
    const bool by_kind = known_by_kind(e);  // Quest 17: lived with its kind, which is as good while every instance agrees
    const bool lived_it = e.touched > 0 || e.hurt_count > 0 || by_kind;
    const bool to_check = !lived_it && unchecked_word_on(e);
    std::string warn_site;
    const float read_warn = lived_it ? 0.f : reading_warning(e, &warn_site);
    // A lookalike checked and found to differ is explored carefully the first
    // time: one quality that differs means "explore carefully".
    const bool needs_caution = suspected || (ca > 0.2f && !e.verified_not) || warned_about || to_check || (e.verified_not && e.touched == 0);
    const bool unknown = e.touched == 0 && !by_kind;
    // Quest 23: with a lane she does not wait for her advisor's word before
    // her hand goes to a thing. While the question about it is out, her first
    // touch of it is a light one, so that what a warning would have kept her
    // from costs her little: so too with a thing that waits to be asked
    // about. (Her way to it is the way it would be anyway.)
    const bool light_first = lane_on() && !lived_it && (asked_out(e.id) || (e.ask_due && advisor_on_));
    const int times = handled(e);
    auto read_say = [&](size_t before, const Estimate& est) {
      if (read_warn <= 0.f || cands.size() <= before) return;
      if (est.n > 0 && !est.dreamt) return;  // a lived memory is close: what she lived speaks instead
      Candidate& c = cands.back();
      // A light touch takes a fraction of the sting, so the warning says that
      // much less about it: trying it small is how a possible truth is tried.
      c.reason -= kReasonShare * read_warn * (c.intent.act == Act::TouchCarefully ? 0.3f : 1.f);
      c.read_on = warn_site;
      c.basis += std::string(c.basis.empty() ? "" : "; ") + (warn_site == kAdvisorSite ? std::string("my advisor's word") : "read on " + warn_site) + ", not tried yet";
      c.score = vote(c) + c.extra;
    };

    // Look it up (iteration 8): the web is there, and she has neither lived
    // with it nor looked it up yet. One tick; what she reads arrives next
    // tick as possible truths. Never a need: offline she simply goes on.
    // What she types is what she knows of it, so it needs the thing seen
    // clearly, now or within working memory (iteration 11): her eyes moving
    // on to the next new thing no longer loses the look-up she was about to
    // make. A touch still needs her eyes on it.
    const Tick last_clear = last_looked_at(v.id);
    const bool known_by_sight = v.clear || (last_clear >= 0 && clock_ - last_clear <= working_ticks_);
    if (obs.web && v.id != mem_.dock && !lived_it && !looked_up_.count(v.id) && known_by_sight) {
      Intent it = base;
      it.act = Act::LookUp;
      it.text = mem_.name_of(v.id, false);
      Estimate est;
      est.d_drive[kCuriosity] = (0.1f + 0.1f * t.p.ei) * virtues_.hope;
      const size_t before = cands.size();
      add(it, est, "look it up before I try it", false, kLookCloser);
      if (cands.size() > before) {
        Candidate& c = cands.back();
        c.reason = kReasonShare * 0.5f * virtues_.prudence;  // she knows what reading is for: it tells her what others found
        c.score = vote(c) + c.extra;
      }
    }

    if (e.specific_fear > avoid_th) {
      // The feared thing itself: avoid. Nothing but retreat is considered.
    } else if (leaving_be(v.id)) {
      // Gone up to and backed away from, twice (iteration 12): left be for a
      // while. Nothing but keeping away is considered, until something new.
    } else {
      // Quest 13: within her reach by its nearest surface, where her eyes
      // say how far that is (else by its middle, as before); and with her
      // body sense, a surface a little beyond her arm is reached leaning in,
      // once she cannot simply step closer or a reach has met nothing.
      const float gap = gap_of(v, obs.x, obs.y);
      const bool surface_known = v.nearest >= 0.f || face_depth_.count(v.id) > 0 || (feels_body() && beyond_.count(v.id) > 0);
      bool in_reach = gap <= touch_range_;
      float lean = 0.f;
      bool met_at_her_feet = false;  // Quest 15: her hand met it from this very spot, no way out from her at all
      if (feels_body()) {
        const auto hand_knows = beyond_.find(v.id);
        const bool missed_it = hand_knows != beyond_.end() && !hand_knows->second.met;
        // Her hand met it a touch ago, from this very spot.
        const bool met_here = hand_knows != beyond_.end() && hand_knows->second.met && dist(hand_knows->second.x, hand_knows->second.y, obs.x, obs.y) < kMetSpot;
        met_at_her_feet = met_here && hand_knows->second.out <= kOnIt;
        if (limbs_.fault("arm") || limbs_.holding || limbs_.balance < kSteady) {
          in_reach = false;  // an arm that does not answer, a full hand, unsteady feet: she does not reach out
        } else if (gap > touch_range_) {
          const float want = limbs_.lean_reach > 0.01f ? (gap - touch_range_ + kLeanMargin) / limbs_.lean_reach : 2.f;
          in_reach = want <= 1.f + 1e-3f && (missed_it || met_here || as_close_as_she_gets(v.id, d) || stopped_short_of(v.id));
          lean = clamp01(want);
        } else if ((missed_it || met_here) && limbs_.lean_reach > 0.01f) {
          lean = clamp01((gap - touch_range_ + kLeanMargin) / limbs_.lean_reach);
        }
        // From where her hand met it she reaches the way that got it there.
        if (met_here && in_reach && limbs_.lean_reach > 0.01f) lean = std::max(lean, hand_knows->second.lean);
      }
      // Quest 19: a mundane thing she is going back to, to ask about.
      const bool back = !to_understand_.empty() && to_understand_.count(v.id) > 0;
      if (gap > touch_range_ * 0.9f && !as_close_as_she_gets(v.id, d)) {  // iteration 15.1: as close as the body gets her is there
        if (!needs_caution && !back && ((unseen_offered && looked_at(e)) || (rooms_mode_ && noted(v.id) && !later_has_come_ && !looked_at(e)))) {
          // A thing she knows (seen up close, or handled) waits while the
          // next room or an unseen part of this one is on offer (Quest 4,
          // the user's exploring rule).
        } else if (!needs_caution) {
          Intent it = base;
          it.act = Act::Approach;
          it.stop_at = stop_at_arms_length(v.id, d, gap, surface_known);
          Estimate est = estimate(v.q, Act::Approach, &e, t.p.match_threshold());
          if (unknown || back) {
            const float was = est.d_drive[kCuriosity];
            est.d_drive[kCuriosity] = std::max(est.d_drive[kCuriosity], 0.2f * virtues_.hope + (e.verified_not ? 0.15f : 0.f));
            est.hoped[kCuriosity] = est.d_drive[kCuriosity] - was;
          } else {
            // Going back to a thing Tifa has handled teaches less each time, as touching it does.
            const float habit = 1.f / static_cast<float>((times + 1) * (times + 1));
            est.d_drive[kCuriosity] *= habit;
            est.d_drive[kMastery] *= habit;
          }
          est.fear_cost = fe * 0.3f;  // fear for herself: passion, not expected pain
          add(it, est, back ? "go back to it and ask my advisor what it is" : unknown ? (e.verified_not ? "go and explore the lookalike" : "go and see what it is") : "go to it", false,
              unknown || back ? kLookCloser : kPlain);
        } else {
          Intent it = base;
          it.act = Act::ApproachCautiously;
          // The standoff is for looking before deciding, which only a suspected
          // thing needs; otherwise "carefully" means slowly and ready to touch lightly.
          it.stop_at = suspected ? t.p.standoff(fe) : stop_at_arms_length(v.id, d, gap, surface_known);
          Estimate est = unknown || suspected ? Estimate{} : estimate(v.q, Act::ApproachCautiously, &e, t.p.match_threshold());
          if (unknown || suspected) est.d_drive[kCuriosity] = (suspected ? 0.25f : 0.05f) + 0.08f * virtues_.hope;
          // Prudence: finding out what it is settles the fear one way or the other.
          if (suspected) est.d_fear[kSelfDamage] = 0.5f * (0.5f + t.p.threat) * fe * std::exp(-std::max(0.f, d - kTouchRange) / 2.5f);
          add(it, est, suspected ? "check whether it is the thing that hurt me" : (to_check && !warned_about ? "go carefully, to find out for myself" : "approach carefully"),
              false, unknown || suspected ? kLookCloser : kPlain);
        }
      }
      // She works out what is in focus before she investigates it (iteration
      // 10): a touch only of a thing seen clearly.
      if (in_reach && v.clear) {
        if (!needs_caution && !light_first) {
          Intent it = base;
          it.act = Act::Touch;
          it.lean = lean;
          Estimate est = estimate(v.q, Act::Touch, &e, t.p.match_threshold());
          if (unknown) {
            const float was_c = est.d_drive[kCuriosity], was_m = est.d_drive[kMastery];
            est.d_drive[kCuriosity] = std::max(est.d_drive[kCuriosity], 0.3f * virtues_.hope);
            est.d_drive[kMastery] = std::max(est.d_drive[kMastery], 0.1f * virtues_.hope);
            est.hoped[kCuriosity] = est.d_drive[kCuriosity] - was_c;
            est.hoped[kMastery] = est.d_drive[kMastery] - was_m;
          } else {
            // Tifa knows how often it has touched this: the same thing again teaches less.
            const float habit = 1.f / static_cast<float>((times + 1) * (times + 1));
            est.d_drive[kCuriosity] *= habit;
            est.d_drive[kMastery] *= habit;
          }
          est.fear_cost = fe;
          const size_t before = cands.size();
          add(it, est, unknown ? (est.guessed && est.d_pain > 0.1f ? "find out what it does (things like it have hurt me)" : "find out what it does") : "touch it",
              false, unknown ? kLookCloser : kPlain);
          read_say(before, est);
        }
        if (e.verified_not || (ca > 0.2f && !suspected) || warned_about || to_check || light_first) {
          Intent it = base;
          it.act = Act::TouchCarefully;
          it.lean = lean;
          Estimate est = estimate(v.q, Act::TouchCarefully, &e, t.p.match_threshold());
          if (unknown) {
            const float was_c = est.d_drive[kCuriosity], was_m = est.d_drive[kMastery];
            est.d_drive[kCuriosity] = std::max(est.d_drive[kCuriosity], 0.3f * virtues_.hope + (e.verified_not ? 0.15f : 0.f));
            est.d_drive[kMastery] = std::max(est.d_drive[kMastery], 0.1f * virtues_.hope);
            est.hoped[kCuriosity] = est.d_drive[kCuriosity] - was_c;
            est.hoped[kMastery] = est.d_drive[kMastery] - was_m;
          } else {
            const float habit = 1.f / static_cast<float>((times + 1) * (times + 1));
            est.d_drive[kCuriosity] *= habit;
            est.d_drive[kMastery] *= habit;
          }
          est.fear_cost = 0.3f * fe;
          const size_t before = cands.size();
          add(it, est,
              light_first && !needs_caution ? "a light touch first: my advisor's word on it is still on its way"
                                            : to_check && !warned_about && !e.verified_not ? "try it small: a light touch, to find out for myself" : "explore it carefully",
              false, unknown ? kLookCloser : kPlain);
          read_say(before, est);
        }
      }
      // (A push needs her eyes on the thing too, or, having just looked the
      // way it would go, to have had them on it the tick before.)
      if (in_reach && (v.clear || way_looked(v.id))) {
        // A push (Tifa on the Quest 14): with a hand that feels, a thing she
        // has touched and that did not hurt may be pressed, gently, to feel
        // how hard it is to move and see what it does; one that did not
        // give, once more and firmly, if she need not lean far for it. Part
        // of checking a thing out: what she wants of it is to find out, and
        // a thing she has pushed and knows is not pushed again. Never the
        // dock or stairs; never with someone at it, or in the way it would
        // go, or a drop there (push_held_by); what needs caution is not
        // pushed at all, and a feared or left thing never gets this far.
        if (feels_touch() && !needs_caution && e.touched > 0 && e.hurt_count == 0 && fe <= 0.05f && v.id != mem_.dock) {
          const std::string kind = mem_.trait(v.id, "kind");
          const bool first = e.pushed == 0;
          const bool harder = !first && e.did == kDidStay && e.pressed < kFirm - 1e-3f && lean <= kFirmLean;
          // (Looks the way it would go that did not show her the way: she lets the push be a while.)
          const auto looks = push_looks_.find(v.id);
          const bool no_look = looks != push_looks_.end() && looks->second.first >= kPushLooks && clock_ - looks->second.second <= kLeaveBeTicks;
          if (kind != "dock" && kind != "stairs" && (first || harder) && !no_look && push_held_by(v, obs).empty()) {
            Intent it = base;
            it.act = Act::Push;
            it.lean = lean;
            it.press = first ? kGentle : kFirm;
            // Quest 15: a flat thing whose surface is no way off at all is under
            // her own feet (a mat she walked onto): so her eyes say, or, where
            // they cannot see what is under her, her hand, which met it from
            // this very spot 0.00 out. What she stands on has her weight on it: it
            // would not give, and she would take it for too heavy to move. She
            // steps off it first, and pushes it from beside it. The step is a
            // walk to a spot just clear of it, away from its middle; it stands
            // in for the push in the vote, with what the push would do for
            // her, and the push is on offer again from there.
            // (By her eyes only a flat thing: nothing else can be stood on, and
            // in the text world, where nothing stops her, she can stand where a
            // box is.)
            const bool on_it = met_at_her_feet || (gap <= kOnIt && mem_.trait(v.id, "shape") == "flat");
            if (on_it) {
              float ux = obs.x - v.x, uy = obs.y - v.y;
              const float un = std::sqrt(ux * ux + uy * uy);
              if (un > 1e-3f) {
                ux /= un;
                uy /= un;
              } else {
                ux = 1.f;
                uy = 0.f;
              }
              const float clear = size_on_record(mem_, e) + kStepOff;
              it = Intent{};
              it.act = Act::Explore;
              it.tx = v.x + ux * clear;
              it.ty = v.y + uy * clear;
            }
            Estimate est = estimate(v.q, Act::Push, &e, t.p.match_threshold());
            const float was_c = est.d_drive[kCuriosity], was_m = est.d_drive[kMastery];
            est.d_drive[kCuriosity] = std::max(est.d_drive[kCuriosity], (first ? 0.25f : 0.12f) * virtues_.hope);
            est.d_drive[kMastery] = std::max(est.d_drive[kMastery], 0.15f * virtues_.hope);
            est.hoped[kCuriosity] = est.d_drive[kCuriosity] - was_c;
            est.hoped[kMastery] = est.d_drive[kMastery] - was_m;
            est.fear_cost = fe;
            if (on_it) {
              const size_t before = cands.size();
              add(it, est, "step off " + mem_.name_of(v.id) + ": I stand on it, and I would push it from beside it", false, kPlain);
              if (cands.size() > before) {
                Candidate& c = cands.back();
                c.step_off = v.id;
                if (first) {
                  // The wonder the push itself would have: it is the same finding out.
                  const float w = kPassionShare * felt(kWonder) * newness(v.id);
                  c.push[kWonder] += w;
                  c.passion += w;
                  c.score = vote(c) + c.extra;
                }
              }
            } else {
              add(it, est, first ? "push it gently, to feel how heavy it is and see what it does" : "push it harder: it did not give to a gentle push", false,
                  first ? kLookCloser : kPlain);
            }
          }
        }
      }
    }
    add_retreat(v, e, base, "keep away from it");
  }

  // Someone who may need help but is out of sight: go back to where they were.
  // So too someone Tifa promised to come back to, once the time has come.
  for (const auto& n : a.needs) {
    const Promise* pr = n.status == NeedStatus::NotNow ? promise_to(n.person, n.state) : nullptr;
    const bool promised = pr && clock_ >= pr->due;
    if (n.status != NeedStatus::Unasked && n.status != NeedStatus::Accepted && !promised) continue;
    if (n.request && n.state != "called") continue;  // only a call reaches across a room
    if (visible_of(n.person)) continue;
    if (focus_ != kNoEntity && n.person != focus_) continue;
    if (gone_.count(n.person) && !promised) continue;  // went back, and they were not there (iteration 14)
    const auto& p = mem_.entity(n.person);
    // Already where they were (iteration 14): going there again does
    // nothing, and they are not here to be seen.
    if (dist(obs.x, obs.y, p.lx, p.ly) <= kOfferRange - 0.5f + 0.15f) continue;
    Intent it;
    it.act = Act::Approach;
    it.target = n.person;
    it.tx = p.lx;
    it.ty = p.ly;
    it.stop_at = kOfferRange - 0.5f;
    Estimate est;
    const float p_accept = 0.5f + 0.3f * virtues_.faith;
    est.d_fear[kWorseOff] = (promised ? 0.4f : 0.7f) * p_accept * 0.8f * n.severity;
    est.d_drive[kCharity] = (promised ? 0.4f : 0.7f) * p_accept * 0.5f * n.severity;
    care(n.person, est);
    const size_t before = cands.size();
    add(it, est, promised ? "go back to " + mem_.name_of(n.person) + " as I said I would" : "go back to someone who may need help", true);
    if (promised && cands.size() > before) {
      const float owed = 0.08f * virtues_.diligence * std::min(1.f, static_cast<float>(clock_ - pr->due + 20) / 40.f);
      cands.back().extra += owed;
      cands.back().score += owed;
    }
  }

  // Quest 29: with no way home, she gets herself back: the stairs toward her dock's floor (the way she came), and,
  // tired with no way left, a rest where she is to save charge. Not a walk toward a dock she cannot reach.
  const bool no_way_home = way_home_on_ && cut_off_ && !obs.body.docked;
  if (no_way_home) {
    const int dir = dock_floor_dir();
    if (dir != 0)
      for (const auto& e : mem_.entities) {
        if (e.person || e.seen == 0 || floor_of_x(e.lx) != floor_) continue;
        const int goes = stairs_go(e.id);
        if (!(goes & (dir > 0 ? 1 : 2)) || stairs_let_be(e)) continue;  // (stairs that got her nowhere wait their while)
        Intent up;
        up.act = Act::Explore;
        up.target = e.id;
        up.tx = e.lx;
        up.ty = e.ly;
        up.climb = dir;
        const std::string why = std::string(dir > 0 ? "go up the stairs" : "go down the stairs") + ": back toward my dock, my own way";
        const size_t before = cands.size();
        add(up, Estimate{}, why, false, kLookNew);
        if (cands.size() > before) {
          Candidate& c = cands.back();
          c.desire = std::max(c.desire, t.w.tired * a.tired);
          c.extra += kRetracePull;
          c.score = vote(c) + c.extra;
        }
      }
    if (a.tired > 0.f && obs.body.battery <= tired_floor_ - kCutOffReserve) {  // (above it, she looks for a way back first)
      Intent rest;
      rest.act = Act::Wait;
      rest.tx = obs.x;
      rest.ty = obs.y;
      const size_t before = cands.size();
      add(rest, Estimate{}, "tired, with no way home: I rest here and keep my charge");
      if (cands.size() > before) {
        Candidate& c = cands.back();
        c.desire = 0.9f * t.w.tired * a.tired;
        c.score = vote(c) + c.extra;
      }
    }
  }
  if (no_way_home) {
    // (no walk toward a dock she cannot reach)
  } else if (a.tired > 0.f && mem_.dock != kNoEntity && !obs.body.docked) {
    const auto& dk = mem_.entity(mem_.dock);
    Intent it;
    it.act = Act::GoToDock;
    it.target = mem_.dock;
    it.tx = dk.lx;
    it.ty = dk.ly;
    const size_t before = cands.size();
    add(it, Estimate{}, "tired: go and charge");
    if (cands.size() > before) {
      // Desire: tiredness is the battery's want, flat at its level, a little
      // less the further the dock is. Reason knows what the dock is for.
      Candidate& c = cands.back();
      c.desire = t.w.tired * a.tired - 0.01f * way_to(dk.lx, dk.ly, obs);
      c.score = vote(c) + c.extra;
    }
  } else if (a.tired > 0.f && !obs.body.docked && obs.home_route >= 0.f) {
    // No dock she knows of, but the body knows its way home (iteration
    // 15.1): going home by the body's own way is the same want.
    Intent it;
    it.act = Act::GoToDock;
    it.home = true;
    it.tx = obs.x;
    it.ty = obs.y;
    const size_t before = cands.size();
    add(it, Estimate{}, "tired: go and charge, by the way my body knows");
    if (cands.size() > before) {
      Candidate& c = cands.back();
      c.desire = t.w.tired * a.tired - 0.01f * obs.home_route;
      c.score = vote(c) + c.extra;
    }
  }
  // Follow through (Quest 9, the user's "when she decides to do something,
  // she follows through"): the goal under way, when nothing above offered
  // it again this tick (a person she went to find, out of view on the way;
  // a spot she set out for, the room it was in left behind), is still on
  // offer: carrying on with it is worth what commitment holds it by, so it
  // gives way to anything worth more, and at a change of situation (a
  // danger, someone in need, pain, her battery) to anything at all. Never
  // to a thing she fears, leaves be or found gone, and not tired: the dock
  // first. Where she knows rooms (her life on the headset); the worlds
  // without them are as they were.
  if (rooms_mode_ && has_goal_ && (goal_.act == Act::Explore || goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) &&
      goal_.climb == 0 && a.tired <= 0.f && floor_of_x(goal_.tx) == floor_) {
    bool offered = false;
    for (const auto& c : cands)
      if (c.intent.act == goal_.act && c.intent.target == goal_.target &&
          (goal_.act != Act::Explore || dist(c.intent.tx, c.intent.ty, goal_.tx, goal_.ty) <= 0.5f)) {
        offered = true;
        break;
      }
    // What she set out for still stands: a spot (any walk), a thing to look
    // at up close or to see what it is (still one to look at), a known
    // thing to check on, someone to find (out of view). A walk to a thing
    // for its own sake, to a friend, or to someone's request is offered
    // while its reason lasts, and not carried on past it.
    bool ok = !offered;
    if (ok && goal_.act != Act::Explore) {
      ok = goal_.target != kNoEntity && goal_.target < static_cast<EntityId>(mem_.entities.size()) &&
           (goal_kind_ == kLookUpClose || goal_kind_ == kLookCloser || goal_kind_ == kCheck || goal_kind_ == kFind);
      if (ok) {
        const auto& ge = mem_.tag(goal_.target);
        if (ge.specific_fear > avoid_th || leaving_be(ge.id) || gone_.count(ge.id)) ok = false;
        if ((goal_kind_ == kLookUpClose || goal_kind_ == kLookCloser) && !thing_to_look_at(ge)) ok = false;
        if (goal_kind_ == kFind && visible_of(ge.id)) ok = false;
      }
    }
    if (ok) add(goal_, Estimate{}, goal_why_.empty() ? "keep going" : goal_why_, false, goal_kind_);
  }
  return cands;
}


Intent Mind::choose(const Observation& obs) {
  if (rooms_mode_) {
    // Quest 11: what she makes of each new thing, and of stairs to a floor
    // not been on; and whether "later" has come for the things she noted:
    // nothing unexplored left on any floor she knows (worked out with the
    // noted things left out, so it does not go back and forth).
    later_has_come_ = false;
    judge_interest();
    weigh_stairs();
    if (Room* here = mem_.room(place_))
      if (clock_ - place_since_ >= kSettledTicks && second_look_at_ != place_since_ && !interesting_left(*here)) {
        second_look_at_ = place_since_;
        second_look(*here);
      }
    if (!more_on_floor(floor_)) {
      bool open = floor_open(floor_);
      for (const int f : floors_been_) open = open || (f != floor_ && floor_open(f));
      later_has_come_ = !open;
    }
    if (later_has_come_ && !later_said_) {
      bool any = false;
      for (const auto& kv : interest_) any = any || (kv.second == kNoted && kv.first < static_cast<EntityId>(mem_.entities.size()) && thing_to_look_at(mem_.tag(kv.first)));
      if (any) journal_.log(now_, "nothing unexplored is left on the floors I know: now for the things I noted for later");
      later_said_ = any;
    } else if (!later_has_come_) {
      later_said_ = false;
    }
  }
  const std::string sig = situation_signature(obs);
  // Having just thought about a change counts as the change still being fresh:
  // the choice after thinking is made afresh, not held by commitment.
  situation_changed_ = (sig != last_signature_) || thought_last_tick_ || interrupt_now_;
  thought_last_tick_ = false;
  last_signature_ = sig;
  // Introverts think a little when the situation changes, before acting on it.
  if (situation_changed_ && clock_ > 1 && last_thought_sig_ != sig) think_left_ = personality_.think_ticks();
  // Within reach of a thing she is going to, out of sight, since when (iteration 15).
  if (has_goal_ && (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously) && dist(obs.x, obs.y, goal_.tx, goal_.ty) <= goal_.stop_at + 0.15f) {
    if (at_goal_since_ < 0) at_goal_since_ = clock_;
  } else {
    at_goal_since_ = -1;
  }
  if (has_goal_ && goal_done(obs)) {
    // (Up or down the stairs, Quest 4: got there is being on the next floor;
    // Quest 9: off the stairs at its landing.)
    const bool landing = on_landing_walk();
    if (goal_.act == Act::Explore &&
        (goal_.climb != 0 ? true : dist(obs.x, obs.y, goal_.tx, goal_.ty) >= (landing ? kLandingReach : 0.6f))) {
      visit_grid_[{static_cast<int>(std::floor(goal_.tx / 2.f)), static_cast<int>(std::floor(goal_.ty / 2.f))}] += 3;  // could not get there
      spark(kFrustration, 0.15f);
    } else if (landing) {
      landings_++;
      journal_.log(now_, std::string(landing_up_ ? "at the top of the stairs" : "at the foot of the stairs") +
                             fmt(": off them, onto floor %.0f", static_cast<double>(floor_)));
    }
    landing_walk_ = false;
    // Set out to look at a thing up close (Quest 7) and ended without a
    // close look, the thing not found gone: a try. After two, she lets it
    // be: as good a look as she can get from where she can get to (a feared
    // thing's berth, a wall), or with her eyes wanted elsewhere each time.
    if ((goal_kind_ == kLookUpClose || (rooms_mode_ && goal_kind_ == kLookCloser)) && goal_.act == Act::Approach && goal_.target != kNoEntity &&
        goal_.target < static_cast<EntityId>(mem_.entities.size()) &&
        !looked_at(mem_.tag(goal_.target)) && !mem_.tag(goal_.target).person && !gone_.count(goal_.target)) {
      const int tries = ++look_tries_[goal_.target];
      if (tries == 2) journal_.log(now_, "two tries to get a close look at " + mem_.name_of(goal_.target) + " came to nothing: I let it be");
    }
    // Quest 11: a walk to a stretch of this floor's walls (a wall's free
    // end, a stretch not seen) that got her to it, or no nearer, with the
    // stretch still not seen: a try. After three she lets it be, as she
    // does a part of a room she cannot get a look at.
    if (rooms_mode_ && goal_.act == Act::Explore && goal_.climb == 0 && goal_why_.find("this room's wall") != std::string::npos) {
      const float d_now = dist(obs.x, obs.y, goal_.tx, goal_.ty);
      if (d_now < 1.5f || d_now > goal_from_dist_ - 1.f)
        for (auto& r : mem_.rooms) {
          if (r.floor != floor_) continue;
          for (auto& m : r.more)
            if (!m.seen && m.tries < 3 && (m.kind == 1 || m.kind == 3) && dist(m.x, m.y, goal_.tx, goal_.ty) < 0.6f && ++m.tries == 3) {
              walls_let_be_++;
              journal_.log(now_, fmt("three walks to the stretch of wall by (%.0f, %.0f) and it is still not seen: I let it be", lx(m.x), m.y));
            }
        }
    }
    // Quest 11: set out to go up to someone new and did not get to them
    // (they walked off): a try. After two, she lets them be this life.
    if (meeting_since_ >= 0 && meeting_since_ == goal_since_ && goal_.target != kNoEntity && !met_.count(goal_.target)) {
      if (++meet_tries_[goal_.target] == 2) journal_.log(now_, "two tries to get up to " + mem_.name_of(goal_.target) + " came to nothing: I let them be");
    }
    meeting_since_ = -1;
    close_goal_habit();
    // Went back as promised and found nobody: the word was kept as far as it
    // could be, and nothing is owed any more. Not getting there at all is
    // another matter: the promise stands, and time will tell on it.
    if (goal_.act == Act::Approach && goal_.target != kNoEntity && !visible_of(goal_.target))
      for (size_t i = 0; i < promises_.size(); ++i)
        if (promises_[i].person == goal_.target && clock_ >= promises_[i].due) {
          const auto& who = mem_.entity(goal_.target);
          if (dist(obs.x, obs.y, who.lx, who.ly) <= goal_.stop_at + 0.15f) {
            settle_promise(i, "moot", "I went back as I said, but they were not there");
          } else {
            journal_.log(now_, "could not get back to " + mem_.name_of(goal_.target) + " as I said I would");
            spark(kFrustration, 0.15f);
          }
          break;
        }
    // Her rounds (Quest 9): come to a still thing she knows, and there it is
    // where she left it. Her memory of it is brought up to date (seen now,
    // and a little surer that it stays put), and she says so.
    if (rounds_since_ >= 0 && rounds_since_ == goal_since_ && goal_.target != kNoEntity) rounds_made_[goal_.target] = now_;
    if (rounds_since_ >= 0 && rounds_since_ == goal_since_ && goal_.act == Act::Approach && goal_.target != kNoEntity &&
        goal_.target < static_cast<EntityId>(mem_.entities.size()))
      if (const Visible* rv = visible_of(goal_.target))
        if (dist(rv->x, rv->y, rounds_x_, rounds_y_) <= 1.0f) {
          auto& e = mem_.entity(goal_.target);
          e.stay_put = std::min(1.f, e.stay_put + 0.05f);
          as_left_++;
          journal_.log(now_, mem_.name_of(e.id) + " is as I left it");
          if (can_ask()) remark("I know this one: " + mem_.name_of(e.id) + ". It has not moved or changed.");  // Quest 19
        }
    rounds_since_ = -1;
    // Went to see a thing where she left it, with its place in view, and it
    // is not there (iteration 10): it is not where she expected it. Said
    // once; it counts against its staying put, and she does not go back to
    // check on it again until she has seen it again. (Eyes that see only
    // ahead must have its place in view: coming to it is not enough.)
    if (goal_.act == Act::Approach && goal_.target != kNoEntity && !visible_of(goal_.target) && !mem_.entity(goal_.target).person &&
        dist(obs.x, obs.y, goal_.tx, goal_.ty) <= goal_.stop_at + 0.15f && in_view(obs, goal_.tx, goal_.ty) && !gone_.count(goal_.target) &&
        !(eyes_track() && now_ - mem_.entity(goal_.target).last_seen <= 1) &&  // eyes that track can miss a frame (iteration 15): seen a tick ago, it is there
        !(obs.scan.known() && dist(obs.x, obs.y, goal_.tx, goal_.ty) > kDepthJudgeRange &&
          !seen_past(obs, goal_.tx, goal_.ty, size_on_record(mem_, mem_.entity(goal_.target)))) &&  // Quest 7: the depth stops at its spot: it is there, unreported
        !(known_rooms_ && like_at_spot(goal_.target, goal_.tx, goal_.ty))) {  // Quest 18: a thing she sees at its spot could be it (a copy on one list)
      auto& e = mem_.entity(goal_.target);
      gone_.insert(e.id);
      for (auto& entry : mem_.places[place_])
        if (entry.id == e.id) entry.missed = true;
      // Quest 18: found not where she expected it already, and not seen
      // since: she went to see, and it is still not there; no new surprise.
      const bool known_absent = known_rooms_ && absent_.count(e.id) > 0;
      if (known_rooms_) absent_.insert(e.id);
      if (!known_absent) {
        e.stay_put = std::max(0.f, e.stay_put - 0.15f);
        e.moves++;  // Quest 7: gone from where it was
    if (still_things_) e.missed++;  // Quest 28: missed where it was, not seen to move
        surprised_at_[e.id] = clock_;
        spark(kWonder, 0.25f * 0.3f);
        journal_.log(now_, mem_.name_of(e.id) + " is not where I expected it");
      }
    }
    // Went back to where someone who may need help was, with that place in
    // view, and they are not there (iteration 14): she does not go back there
    // again until she has seen them again. Their need stands.
    // So too someone she went to find in case they needed anything (2 November).
    // (Quest 26, part two; the user, 25 November: "an end to a need nobody
    // can be found for". Their need stood for good: held from run to run,
    // and, serious, it was "someone needs me" at every tick, so that a lead
    // was set aside the tick after it began and her dice were never thrown.
    // Now what they needed is let go, worth nothing either way: she cannot
    // find them. Seen again and still troubled, it is a need again.)
    // Quest 28 (the user, 27 November: "Two people at one spot"): seen a tick ago, they are there (her eyes missed
    // them a moment, as a thing seen a tick ago is there since iteration 15); and with someone else she sees within a
    // step of where she last saw them, they may be beside or behind them, so what they needed stands.
    if (goal_.act == Act::Approach && goal_.target != kNoEntity && !visible_of(goal_.target) && mem_.entity(goal_.target).person &&
        dist(obs.x, obs.y, goal_.tx, goal_.ty) <= goal_.stop_at + 0.15f && in_view(obs, goal_.tx, goal_.ty) && !gone_.count(goal_.target) &&
        !(needs_wait_ && now_ - mem_.entity(goal_.target).last_seen <= 1) &&
        (goal_kind_ == kFind || std::any_of(affect_.needs.begin(), affect_.needs.end(), [&](const Need& n) {
          return n.person == goal_.target && (n.status == NeedStatus::Unasked || n.status == NeedStatus::Accepted) && (!n.request || n.state == "called");
        }))) {
      gone_.insert(goal_.target);
      int let = 0;
      const bool crowd = needs_wait_ && someone_else_at(goal_.target, goal_.tx, goal_.ty);
      if (crowd) {
        needs_kept_crowd_++;
        journal_.log(now_, mem_.name_of(goal_.target) + " is not where I last saw them, but someone else stands there: they may be beside or behind them, so what they needed stands");
      }
      if (needs_end_ && !crowd)
        for (auto& n : affect_.needs) {
          if (n.person != goal_.target || n.request) continue;
          if (n.status != NeedStatus::Unasked && n.status != NeedStatus::Offered && n.status != NeedStatus::Accepted) continue;
          n.status = NeedStatus::Resolved;  // after this tick's learning, before the next: no credit, no blame
          ++let;
        }
      needs_unfound_ += let;
      if (!crowd)
        journal_.log(now_, mem_.name_of(goal_.target) + " is not where I last saw them" +
                               (let > 0 ? ": I cannot find them, so I let what they needed go until I see them again (worth nothing either way)" : ""));
    }
    // Went to see what was unexpected (iteration 13): seen to, it is nothing
    // unexpected any more. So too a look into something from her list for
    // when she is free.
    // (q35b: got to a call's spot, or the walk there ended: call_act says.)
    if (has_novelty_ && novelty_.phase == 4 && !novelty_.call) {
      std::string line;
      if (novelty_.thing != kNoEntity) {
        line = "went to see about " + novelty_.what + ": seen now";
      } else if (!novelty_.placed) {
        line = "looked around for what made the noise: nothing I could see";
      } else {
        const Visible* near = nullptr;
        for (const auto& v : visible_)
          if (dist(v.x, v.y, novelty_.x, novelty_.y) < 1.5f && (!near || v.distance < near->distance)) near = &v;
        line = "went to see what the noise was" + (near ? ": " + mem_.name_of(near->id) + " is there" : std::string(": nothing there now"));
      }
      resolve_novelty(line, false);
    }
    if (later_pursuing_) finish_later();
    if (reflect_.on) reflect_arrived();  // Quest 24: got there: no setting out again and again
    // Got to a thing (iteration 12): what she chooses next says whether she
    // turned away from it (second thoughts).
    arrived_ = goal_;
    arrived_at_ = clock_;
    has_arrived_ = goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously;
    has_goal_ = false;
    situation_changed_ = true;
    // A look back at it (iteration 15, when switched on): got to a thing
    // through a camera with her eyes turned from it, she looks at it a tick
    // before choosing what to do with it.
    if (look_back_ && obs.view.known && has_arrived_ && arrived_.target != kNoEntity && !mem_.entity(arrived_.target).person &&
        looked_back_at_ != clock_ - 1) {
      const Visible* tv = visible_of(arrived_.target);
      if (!tv || !tv->clear) {
        looked_back_at_ = clock_;
        looks_back_++;
        Intent look;
        look.act = Act::Wait;
        look.target = arrived_.target;
        const auto& e = mem_.entity(arrived_.target);
        look.tx = tv ? tv->x : e.lx;
        look.ty = tv ? tv->y : e.ly;
        last_why_ = "a look at " + mem_.name_of(arrived_.target) + " before I decide";
        last_causes_ = "nature";
        last_for_ = {"nature"};
        last_against_.clear();
        return look;  // the choice waits a tick; what she came for is decided on next tick, on what she sees
      }
    }
  }
  update_rescue_focus(obs);
  note_focuses(obs);  // iteration 9: what the things in view remind her of

  const Affect& a = affect_;
  const bool someone_needs_me = std::any_of(a.needs.begin(), a.needs.end(), [this](const Need& n) { return presses(n); });
  // Someone may not know what Tifa knows: a feared thing right next to them
  // is pointed out, once per person and thing.
  for (const auto& pv : visible_) {
    if (!mem_.entity(pv.id).person) continue;
    if (pv.distance > kHearRange) continue;  // within earshot
    for (const auto& tv : visible_) {
      auto& t = mem_.entity(tv.id);
      if (t.person || t.hurt_count == 0 || t.specific_fear <= 0.3f || t.warned.count(pv.id)) continue;
      if (dist(pv.x, pv.y, tv.x, tv.y) > 1.5f) continue;
      t.warned.insert(pv.id);
      to_say_.push_back(PendingSay{pv.id, "", "Careful, " + mem_.name_of(tv.id) + " is right next to you. It hurt me once."});
    }
  }
  // What her feelings move her to say. Guilt: sorry, to whoever she let down,
  // when they are next in earshot. Frustration: its strongest move is words,
  // asking someone for help, never anything aimed at them.
  for (auto it = owe_apology_.begin(); it != owe_apology_.end();) {
    const Visible* pv = visible_of(*it);
    if (pv && pv->distance <= kOfferRange) {  // speaking distance, as for an offer
      to_say_.push_back(PendingSay{*it, "", "I am sorry. I said I would come back, and I did not."});
      it = owe_apology_.erase(it);
    } else {
      ++it;
    }
  }
  if (feelings_.level(kFrustration) >= 0.6f && !asked_for_help_stuck_) {
    if (const Visible* pv = nearest_person(kHearRange)) {
      asked_for_help_stuck_ = true;
      asked_help_of_[pv->id] = clock_ + 40;  // being moved by them now is help, not force
      to_say_.push_back(PendingSay{pv->id, "", "I keep getting stuck. Could you help me find another way?"});
      journal_.log(now_, "frustrated: asking " + mem_.name_of(pv->id) + " for help, in words");
    }
  }
  // Humility (iteration 8): something she read or was told about a thing in
  // view, not checked yet, and someone whose word stands within speaking
  // distance. She asks them before she tries it: once per person and thing,
  // one question at a time. Their answer is about that thing.
  if (!exchange_open() && (questions_.empty() || clock_ - questions_.back().when > answer_ticks_)) {  // (Quest 29: not while someone talks with her)
    questions_.clear();
    for (const auto& tv : visible_) {
      const auto& t = mem_.entity(tv.id);
      if (t.person || t.touched > 0 || t.hurt_count > 0 || !primed(tv.id) || !unchecked_word_on(t)) continue;
      bool answered = false;  // someone whose word stands has already told her about it
      for (const auto& c : t.claims)
        answered = answered || (c.person >= 0 && c.person < static_cast<EntityId>(mem_.entities.size()) && !mem_.entity(c.person).trust().word_set_aside &&
                                mem_.entity(c.person).trust().word() >= 0.6f);
      if (answered) continue;
      const Visible* ask = nullptr;
      for (const auto& pv : visible_) {
        const auto& p = mem_.entity(pv.id);
        if (!p.person || pv.distance > kOfferRange || asked_about_.count({pv.id, tv.id})) continue;
        if (p.trust().word_set_aside || p.trust().word() < 0.6f || p.trust().score(virtues_.faith) < 0.5f) continue;
        bool said_it = false;  // whoever said it is not the one to check it with
        for (const auto& c : t.claims) said_it = said_it || c.person == pv.id;
        if (said_it) continue;
        if (!ask || pv.distance < ask->distance) ask = &pv;
      }
      if (!ask) continue;
      asked_about_.insert({ask->id, tv.id});
      questions_.push_back(Question{ask->id, tv.id, clock_});
      PendingSay q;
      q.to = ask->id;
      q.about = tv.id;
      q.text = mem_.name_of(ask->id) + ", is " + mem_.name_of(tv.id) + " safe to touch?";
      to_say_.push_back(q);
      journal_.log(now_, "what I know of " + mem_.name_of(tv.id) + " is not checked yet: asking " + mem_.name_of(ask->id));
      break;
    }
  }
  // A lifestyle that shares what she finds (iteration 9): someone in speaking
  // distance hears one thing she has found out, never while anyone is in
  // serious need.
  if (!someone_needs_me) share_findings(obs);
  tend_later(obs);
  tend_thoughts();  // Quest 6: a thought that waited for an emergency to end, or that nobody waits for any more
  // Something unexpected has her attention (iteration 13): dealt with in its
  // order (the authority, the tribe, her own call) before anything else she
  // might do; the words it calls for are said first.
  Intent nov;
  const bool nov_holds = has_novelty_ && appraise_novelty(obs, nov);
  // Something to say is said first; it costs a tick and keeps the goal.
  // (Quest 6: the answer of a thought is said the tick after she thought
  // it, the frame on her focus stack meanwhile.)
  if (!to_say_.empty() && !(to_say_.front().thought != 0 && thought_this_tick(to_say_.front().thought))) {
    const PendingSay ps = to_say_.front();
    to_say_.erase(to_say_.begin());
    Intent say;
    say.act = Act::Say;
    say.target = ps.to;
    if (const Visible* tv = visible_of(ps.to)) {
      say.tx = tv->x;
      say.ty = tv->y;
    }
    say.text = ps.question.empty() ? ps.text : answer(ps.to, ps.question);
    say.loud = ps.loud;  // Quest 26: called out
    if (ps.thought != 0) pop_thought(ps.thought);  // Quest 6: said, so back to what she was doing
    if (ps.about != kNoEntity) {
      // A question about a thing: the world is told which one.
      say.asks_about = true;
      if (const Visible* av = visible_of(ps.about)) {
        say.ax = av->x;
        say.ay = av->y;
      } else {
        say.ax = mem_.entity(ps.about).lx;
        say.ay = mem_.entity(ps.about).ly;
      }
    }
    journal_.log(now_, std::string(ps.loud ? "called out to " : "said to ") + mem_.name_of(ps.to) + ": \"" + say.text + "\"");
    last_why_ = ps.loud ? "telling " + mem_.name_of(ps.to) + " that I cannot get to them" : "answering " + mem_.name_of(ps.to);
    last_basis_.clear();
    return say;
  }
  if (nov_holds) {
    idle_logged_ = false;
    return nov;
  }
  // Asked to wait: hold still, unless someone is in real need.
  if (clock_ < hold_until_ && !someone_needs_me) {
    if (!hold_logged_) {
      hold_logged_ = true;
      journal_.log(now_, "holding still as " + mem_.name_of(hold_for_) + " asked");
    }
    abandon_goal_habit();
    has_goal_ = false;
    last_why_ = "asked to wait";
    last_basis_.clear();
    // Not a choice weighed now: she is doing as she was asked.
    last_causes_.clear();
    last_for_.clear();
    last_against_.clear();
    return Intent{};
  }
  const Spots spots = draw_explore_spots(obs);
  // Tired, no dock she knows of, and no way home the body knows either
  // (iteration 15.1): looking around is looking for the dock, with the
  // battery's want behind it (weigh_options); said once.
  if (affect_.tired > 0.f && mem_.dock == kNoEntity && obs.home_route < 0.f && !obs.body.docked && !dock_hunt_said_) {
    dock_hunt_said_ = true;
    journal_.log(now_, "tired, and I do not know where my dock is: I look for it");
  }
  const std::int64_t searched = searches_;
  if (budget_on_ && mem_.dock != kNoEntity && !obs.body.docked && !budget_said_.count(floor_)) {
    // Quest 29, the battery budget, said once a floor: stairs here that lead away from her dock's floor, and too
    // little charge to come back by them.
    const int dock_floor = floor_of_x(mem_.entity(mem_.dock).lx);
    for (const auto& e : mem_.entities) {
      if (e.person || e.seen == 0 || floor_of_x(e.lx) != floor_) continue;
      const int goes = stairs_go(e.id);
      for (int dir = 1; dir >= -1 && !budget_said_.count(floor_); dir -= 2) {
        if (!(goes & (dir > 0 ? 1 : 2)) || std::abs(floor_ + dir - dock_floor) <= std::abs(floor_ - dock_floor)) continue;
        Intent up;
        up.act = Act::Explore;
        up.target = e.id;
        up.tx = e.lx;
        up.ty = e.ly;
        up.climb = dir;
        float need = 0.f;
        if (trip_affordable(up, obs, &need)) continue;
        budget_said_.insert(floor_);
        trips_declined_++;
        journal_.log(now_, std::string("not enough charge to go ") + (dir > 0 ? "up" : "down") +
                               fmt(" and come back (%.0f%% of the %.0f%% it would take): I stay on this floor for now",
                                   static_cast<double>(obs.body.battery), static_cast<double>(need)));
      }
    }
  }
  std::vector<Candidate> cands = weigh_options(obs, Temperament{personality_, weights_}, spots);
  if (learn_trouble_on_ && !troubles_.empty())  // Quest 29: what her trouble memory makes of each walk
    for (auto& c : cands) {
      if (c.kind == kRequest || !is_move(c.intent.act) || c.intent.act == Act::GoToDock) continue;
      const float w = trouble_of(c.intent);
      if (std::fabs(w) < 0.02f) continue;
      const float p = kTroublePull * w * (c.toward_help ? 0.3f : 1.f);
      c.score -= p;
      c.extra -= p;
    }
  searches_weighed_ += searches_ - searched;
  // Going back to what an emergency broke into (iteration 10): if it is still
  // on offer, it is held as a goal under way is held; whether it is still
  // worth doing is for the vote to say. Looking around is looking around,
  // wherever the next spot is.
  bool resume_offered = false;
  if (resume_check_ && has_interrupted_)
    for (auto& c : cands) {
      const Intent& it = c.intent;
      if (it.act != interrupted_.act || it.target != interrupted_.target) continue;
      const float held = 0.05f + 0.15f * (1.f - personality_.jp) + 0.1f * virtues_.diligence;
      c.extra += held;
      c.score += held;
      resume_offered = true;
    }

  // Something unexpected, her own appraisal (iteration 13): the vote is over
  // it alone, as ever otherwise (going up to it, carefully or not, a touch, a
  // look-up, keeping away, or nothing). Told or led to go and see, she goes:
  // the going is settled, only the way is weighed.
  if (has_novelty_ && novelty_.phase == 3) {
    cands.erase(std::remove_if(cands.begin(), cands.end(),
                               [&](const Candidate& c) {
                                 const bool about = c.go_and_see || (novelty_.thing != kNoEntity && c.intent.target == novelty_.thing);
                                 return !about && c.intent.act != Act::Wait;
                               }),
                cands.end());
    if (!novelty_.decided_by.empty())
      for (auto& c : cands)
        if (c.intent.act != Act::Wait && c.intent.act != Act::Retreat) {
          c.extra += 1.f;
          c.score += 1.f;
        }
  }
  // q35b: going to see who called her, she keeps on with it, as one told to
  // go and see does: only someone in trouble, a danger, an emergency or her
  // battery come first. (Out of phase 3 the vote had it on its own: stopped
  // on the way by a wall, she went off to look at her dock instead.)
  if (has_novelty_ && novelty_.call && novelty_.phase == 4 && !someone_needs_me && emergencies_.empty() && affect_.tired <= 0.f) {
    bool danger = false;
    for (const auto& c : cands) danger = danger || (c.intent.act == Act::Retreat && c.score >= 0.02f);
    if (!danger)
      for (auto& c : cands)
        if (c.go_and_see) {
          c.extra += 1.f;
          c.score += 1.f;
        }
  }
  go_later_now_ = false;  // an order to go and see what she put off has had its say in this vote

  // Quest 25, the weighted choice: how warm her choice runs this tick (0: no dice), from everything on her list.
  const float warmth = soft_choice_ ? soft_warmth(someone_needs_me, cands) : 0.f;

  std::sort(cands.begin(), cands.end(), [](const Candidate& x, const Candidate& y) { return x.score > y.score; });
  if (learn_trouble_on_) {  // Quest 29: what else was on offer, for thinking back on a walk that cost her
    alts_now_.clear();
    for (const auto& c : cands) {
      if (!is_move(c.intent.act) || c.intent.act == Act::GoToDock) continue;
      alts_now_.push_back({progress_key(c.intent), intent_phrase(c.intent, true)});
      if (alts_now_.size() >= 4) break;
    }
  }
  // Quest 20: following someone until released. Not a choice weighed now:
  // she is doing as she was asked, before any thinking it over; only someone
  // in trouble, a danger or her battery come first (follow_act says).
  follow_gaze_ = false;
  if (follow_holds_) {
    Intent fo;
    if (follow_act(obs, cands, someone_needs_me, fo)) {
      abandon_goal_habit();
      has_goal_ = false;
      think_left_ = 0;
      last_basis_.clear();
      last_causes_.clear();
      last_for_.clear();
      last_against_.clear();
      follow_acted_ = true;
      return fo;
    }
  }
  // Quest 21: taking someone to what they need, or showing it to them. Held
  // as a follow is: doing as she was asked, not a choice weighed now.
  lead_gaze_ = false;
  if (needs_answered_) {
    Intent lo;
    if (lead_act(obs, cands, someone_needs_me, lo)) {
      abandon_goal_habit();
      has_goal_ = false;
      think_left_ = 0;
      last_basis_.clear();
      last_causes_.clear();
      last_for_.clear();
      last_against_.clear();
      follow_acted_ = true;  // (not hers to learn from, as a follow's)
      return lo;
    }
  }
  // q35b: at the spot someone called her from, a look round; on her way
  // there, getting no nearer, another try or a word.
  {
    Intent co;
    if (call_act(obs, cands, someone_needs_me, co)) {
      abandon_goal_habit();
      has_goal_ = false;
      think_left_ = 0;
      last_basis_.clear();
      last_causes_.clear();
      last_for_.clear();
      last_against_.clear();
      follow_acted_ = true;  // (not hers to learn from, as a follow's)
      return co;
    }
  }
  // Introverts think a little when the situation changes, before acting on
  // it: unless the best option is a habit here, which needs no thinking over.
  if (think_left_ > 0) {
    const std::string hk = cands.empty() ? std::string() : habit_key(cands[0].intent);
    if (!cands.empty() && cands[0].score >= 0.02f && habit_strength(hk) >= 0.5f) {
      if (habit_thought_sig_ != sig) {
        habit_thought_sig_ = sig;
        journal_.log(now_, "no need to think it over: " + intent_phrase(cands[0].intent, false) + " is a habit here");
      }
      think_left_ = 0;
    } else {
      think_left_--;
      thought_last_tick_ = true;
      last_thought_sig_ = sig;
      last_why_ = "thinking";
      // The pause itself is her nature (the I in her type), not a choice.
      last_causes_ = "nature";
      last_for_ = {"nature"};
      last_against_.clear();
      return Intent{};
    }
  }
  // Quest 19: at a thing she asked her advisor about, she takes her time:
  // she waits for the answer, her eyes on the thing, unless something comes
  // first (someone to help, a request, a danger, her battery), until her
  // patience is up. Wanting to know is what holds her: desire.
  if (linger_thing_ != kNoEntity) {
    Intent held;
    if (holds_for_answer(obs, cands, held)) {
      last_why_ = "waiting for my advisor's word on " + mem_.name_of(held.target);
      last_causes_ = "desire";
      last_for_ = {"desire"};
      last_against_.clear();
      return held;
    }
  }
  // With TIFA_SHOW_CANDIDATES set in the environment, every option weighed is
  // written to the journal with its score and what each voice said: the way
  // to answer "why did she do that?"
  static const bool show_candidates = std::getenv("TIFA_SHOW_CANDIDATES") != nullptr;
  if (show_candidates)
    for (const auto& c : cands) {
      char buf[160];
      std::snprintf(buf, sizeof buf, "    option %+.3f (passion %+.2f, desire %+.2f, reason %+.2f, pain %.2f", c.score,
                    voice_say(c.passion, kPassionShare), voice_say(c.desire, kDesireShare), c.reason, c.exp_pain);
      std::string pushes;
      for (int e = 0; e < kEmotionCount; ++e)
        if (std::fabs(c.push[e]) >= 0.005f) pushes += std::string(pushes.empty() ? "; " : ", ") + emotion_name(e) + fmt(" %+.2f", c.push[e]);
      journal_.log(now_, buf + pushes + "): " + intent_phrase(c.intent, false) + ": " + c.why);
    }
  // Nothing with a negative value is ever worth doing: waiting is free. Except
  // that going to someone in need stays in view while they need her, however
  // afraid she is: whether fear alone may stop her is for courage to say.
  cands.erase(std::remove_if(cands.begin(), cands.end(),
                             [&](const Candidate& c) {
                               return c.score < -1e-4f && c.intent.act != Act::Wait && !(someone_needs_me && c.helps);
                             }),
              cands.end());
  const Candidate* pick = &cands[0];

  // Courage: when someone needs her, fear for herself cannot stop her alone.
  // If, but for that fear, going to help would win, she goes, unless reason
  // is against the act as well (it predicts that helping will fail).
  bool courage = false;
  if (someone_needs_me && !pick->helps) {
    const Candidate* brave = nullptr;
    float best = 0.02f;
    for (const auto& c : cands) {
      if (!c.helps || c.reason < 0.f) continue;
      const float s = vote(c, true) + c.extra;
      if (s >= best) {
        best = s;
        brave = &c;
      }
    }
    if (brave && best > vote(*pick, true) + pick->extra) {
      pick = brave;
      courage = true;
    }
  }

  // Commitment: keep the current goal unless something clearly better came up
  // or the situation changed.
  bool kept_goal = false;
  if (has_goal_ && !situation_changed_ && !courage) {
    for (const auto& c : cands) {
      if (c.intent.act == goal_.act && c.intent.target == goal_.target &&
          (goal_.act != Act::Explore || dist(c.intent.tx, c.intent.ty, goal_.tx, goal_.ty) <= 0.5f)) {
        // Quest 11 (the user, 11 November: "she should finish any task she
        // is on fully as much as she can unless stopped before changing her
        // task or focus"): where she knows rooms, a walk she is on is not
        // left for another walk she would merely like more. What stops her:
        // someone who needs her, a person's word, keeping herself safe (a
        // retreat, the dock), a change of situation (above), or the walk
        // being worth nothing any more. A tick's act on the way (a word, a
        // look-up) is not leaving it.
        // (A touch of something she passes is leaving it for that thing:
        // with the stairs her goal she touched them on the flight, and the
        // climb was no longer what she was doing when she came off it.)
        const Act pa = pick->intent.act;
        const bool another_walk = pa == Act::Approach || pa == Act::ApproachCautiously || pa == Act::Explore || pa == Act::Touch || pa == Act::TouchCarefully;
        const bool stops_her = pick->helps || pick->kind == kRequest;
        if (pick->score <= c.score + personality_.commitment_hysteresis() || (rooms_mode_ && another_walk && !stops_her && c.score >= 0.02f)) {
          pick = &c;
          kept_goal = true;
        }
        break;
      }
    }
  }
  // Nothing is worth doing for almost nothing: below a small margin, wait.
  if (pick->intent.act != Act::Wait && pick->score < 0.02f && !courage) {
    for (const auto& c : cands)
      if (c.intent.act == Act::Wait) pick = &c;
  }
  // Quest 25, the weighted choice (the user's idea of 17 November; set_soft_choice): a decision is being made (no
  // goal kept, not courage's call, something worth doing in front that is not the goal she is on already): her dice
  // are thrown once over every option worth doing, each with the share e^(score/T) of the total, so what weighs
  // most is the likeliest, the next less, the weakest least of all. One option offered twice (the same act on the
  // same thing or spot) counts once, at its best. With the stakes high the temperature is 0 and nothing is thrown.
  // What her dice take is her goal from then on, kept as any goal is (her commitment, above): she does not throw
  // again while she is on it.
  // A toss-up that a habit settles (below) is the habit's still: her dice take the coin's place, not a habit's.
  bool soft_used = false, soft_thrown = false;
  const bool habit_settles = soft_choice_ && cands.size() > 1 && cands[1].score >= 0.02f && std::fabs(cands[0].score - cands[1].score) < 0.01f &&
                             settle_close_call(habit_strength(habit_key(cands[0].intent)), habit_strength(habit_key(cands[1].intent))) >= 0;
  if (soft_choice_ && !habit_settles && !kept_goal && !courage && pick == &cands[0] && pick->intent.act != Act::Wait && pick->score >= 0.02f &&
      !(has_goal_ && pick->intent.act == goal_.act && pick->intent.target == goal_.target &&
        (goal_.act != Act::Explore || dist(pick->intent.tx, pick->intent.ty, goal_.tx, goal_.ty) <= 0.5f))) {
    std::vector<const Candidate*> worth;
    for (const auto& c : cands) {
      if (c.intent.act == Act::Wait || c.score < 0.02f) continue;
      bool twice = false;
      for (const Candidate* o : worth)
        twice = twice || (o->intent.act == c.intent.act && o->intent.target == c.intent.target &&
                          (c.intent.target != kNoEntity || dist(o->intent.tx, o->intent.ty, c.intent.tx, c.intent.ty) <= 0.5f));
      if (!twice) worth.push_back(&c);
    }
    if (worth.size() > 1 && warmth <= 0.f) {
      soft_cold_++;
    } else if (worth.size() > 1) {
      std::vector<float> scores;
      for (const Candidate* c : worth) scores.push_back(c->score);
      std::vector<double> share;
      const size_t at = soft_pick(scores, warmth, soft_dice(), &share);
      soft_rolls_++;
      soft_thrown = true;
      soft_last_warmth_ = warmth;
      if (at != 0) {
        soft_others_++;
        soft_used = true;
        journal_.log(now_, fmt("of %.0f things worth doing my dice took ", static_cast<double>(worth.size())) + intent_phrase(worth[at]->intent, false) +
                               fmt(" (%.0f in 100", 100.0 * share[at]) + "), not what weighed most: " + intent_phrase(worth[0]->intent, false) +
                               fmt(" (%.0f in 100)", 100.0 * share[0]));
        pick = worth[at];
      }
    }
  }
  // A toss-up between two worthwhile options: a habit settles it first, if
  // one of them is a habit here and the other is not; otherwise a coin, then
  // committed to (so no coin while a goal is being kept). (Quest 25: not after her dice were thrown: they settled it.)
  bool coin_used = false, habit_used = false;
  if (!soft_thrown && !kept_goal && !courage && cands.size() > 1 && pick == &cands[0] && cands[1].score >= 0.02f &&
      std::fabs(cands[0].score - cands[1].score) < 0.01f) {
    const int settled = settle_close_call(habit_strength(habit_key(cands[0].intent)), habit_strength(habit_key(cands[1].intent)));
    if (settled >= 0) {
      pick = &cands[static_cast<size_t>(settled)];
      habit_used = true;
      journal_.log(now_, "a close call, settled by habit: " + intent_phrase(pick->intent, false));
    } else {
      // A coin, then committed to: between the same two things its verdict
      // stands until she moves on to something else, so arriving at the
      // thing it chose does not toss for the other one all over again.
      const EntityId t0 = cands[0].intent.target, t1 = cands[1].intent.target;
      if (t0 != kNoEntity && t1 != kNoEntity && t0 != t1 &&
          ((t0 == coin_won_ && t1 == coin_lost_) || (t1 == coin_won_ && t0 == coin_lost_))) {
        pick = t0 == coin_won_ ? &cands[0] : &cands[1];
        journal_.log(now_, "toss-up: the coin already chose " + mem_.name_of(coin_won_));
      } else {
        std::uniform_int_distribution<int> coin(0, 1);
        if (coin(rng_) == 1) pick = &cands[1];
        journal_.log(now_, "toss-up: flipped a coin");
        coin_won_ = pick->intent.target;
        coin_lost_ = (pick == &cands[0] ? cands[1] : cands[0]).intent.target;
      }
      coin_used = true;
    }
  }

  // A kept goal keeps its original target point, unless the target is a thing
  // in view, which is followed where it is now (people move).
  if (kept_goal && goal_.target != kNoEntity)
    if (const Visible* gv = visible_of(goal_.target)) {
      goal_.tx = gv->x;
      goal_.ty = gv->y;
    }
  // (Quest 13: a reach she carries on with takes the lean it wants now.)
  if (kept_goal && is_reach(goal_.act)) {
    goal_.lean = pick->intent.lean;
    goal_.press = pick->intent.press;  // (Quest 14)
  }
  const Intent chosen = kept_goal ? goal_ : pick->intent;
  // Her own call about something unexpected (iteration 13): going to see it,
  // by whatever way the vote chose, or not. Then, going, it is a goal like
  // any other: left for something worth more, said so.
  if (has_novelty_ && novelty_.phase == 3) {
    const bool about = pick->go_and_see || (novelty_.thing != kNoEntity && chosen.target == novelty_.thing);
    const bool going = about && chosen.act != Act::Wait && chosen.act != Act::Retreat;
    const int by = novelty_.decided_by == "authority" ? 0 : (novelty_.decided_by == "tribe" ? 1 : 2);
    if (!novelty_.call) novelty_by_[by]++;  // (Quest 20: a call is not hers to decide on, nor anyone's)
    if (novelty_.decided_by.empty()) novelty_.decided_by = "myself";
    if (going) {
      novelty_.phase = 4;
      if (by == 2 && !novelty_.call) journal_.log(now_, "I go and see for myself");
    } else {
      const std::string why_not = novelty_why_not();
      resolve_novelty(novelty_.call ? "I do not go to see who called me" + (why_not.empty() ? std::string() : ": " + why_not)
                      : chosen.act == Act::Retreat ? "I keep away from it"
                                                   : (!why_not.empty() ? "I leave it: " + why_not : "nothing to do about it: I leave it"),
                      false);
      if (chosen.act == Act::Wait) idle_logged_ = true;  // not idle: a call made
    }
  }
  // Going back to what an emergency broke into, or not, and why (iteration 10).
  if (resume_check_ && has_interrupted_) {
    const bool back = chosen.act == interrupted_.act && chosen.target == interrupted_.target;
    if (back) resumed_++;
    journal_.log(now_, back ? "back to what I was doing: " + (chosen.act == Act::Explore ? std::string("looking around") : interrupted_phrase_)
                            : resume_offered ? "I leave what I was doing before (" + interrupted_phrase_ + "): something else is worth more now"
                                             : "what I was doing before (" + interrupted_phrase_ + ") is not there to go back to");
    has_interrupted_ = false;
    resume_check_ = false;
  }
  const bool new_goal = !has_goal_ || chosen.act != goal_.act || chosen.target != goal_.target ||
                        (chosen.act == Act::Explore && !kept_goal && dist(chosen.tx, chosen.ty, goal_.tx, goal_.ty) > 0.5f);
  // A look-up on the way (Quest 9): see below; the walk stays her goal.
  const bool on_the_way = rooms_mode_ && new_goal && chosen.act == Act::LookUp && has_goal_ &&
                          (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously || goal_.act == Act::Explore);
  // Going to see what was unexpected (iteration 13), a goal like any other:
  // left for something worth more, or for nothing, and said so.
  if (has_novelty_ && novelty_.phase == 4 && novelty_.going && new_goal && !on_the_way) {
    const bool about = pick->go_and_see || (novelty_.thing != kNoEntity && chosen.target == novelty_.thing);
    if (chosen.act == Act::Wait) resolve_novelty(novelty_short() + " can wait: no way to it now", true);
    else if (!about) resolve_novelty("I leave " + novelty_short() + ": something else is worth more now", true);
  }
  // Drift: how far each letter of her temperament tipped a new choice. Done
  // now, while everything is as it was when the options were weighed.
  float tips[4] = {0.f, 0.f, 0.f, 0.f};
  if (drift_on_ && new_goal && chosen.act != Act::Wait) tip_choice(obs, spots, *pick, tips);
  if (chosen.act != Act::Wait) {
    // The causes: each voice's say for this act or against it, against doing
    // nothing (a coin or a habit names itself when it settled a close call).
    const Causes causes = causes_of(*pick, coin_used || soft_used, habit_used, courage);  // (Quest 25: her dice are chance)
    last_causes_ = causes.text;
    last_for_ = causes.pro;
    last_against_ = causes.con;
    // A look-up on the way (Quest 9, the user's "when she decides to do
    // something, she follows through"): a tick's reading, done where she
    // stands, and the walk under way is still her goal. (It was a goal of
    // its own, and the walk it broke into was over: on the headset a walk
    // to a thing she had set out to see was never taken up again after
    // three look-ups on the way.)
    if (on_the_way) {
      journal_.log(now_, "chose: " + intent_phrase(chosen, false) + " (" + causes.text + fmt("; score %+.2f", pick->score) +
                             (pick->basis.empty() ? "" : ", " + pick->basis) + "): " + pick->why + ", on the way (" + intent_phrase(goal_, true) + ")");
      if (reflect_.on) {  // Quest 24: reading up on a thing she passes is not only looking around
        reflect_.idle_looks = 0;
        reflect_.idle_due = false;
      }
    } else if (new_goal) {
      // What she was doing, or had just got to, for second thoughts (iteration 12).
      Intent was = goal_;
      bool had_goal = has_goal_;
      // (Quest 9: where she knows rooms, what she got to stays the last
      // thing she did through waiting until her next choice, 30 ticks at
      // most: a wait is no choice. With noisy eyes in a kitchen life she went
      // up to a phantom record by a hot box as close as she could, waited 8
      // ticks, looked around, and set out for it again, 35 times by turns.)
      if (!had_goal && has_arrived_ && clock_ - arrived_at_ <= (rooms_mode_ ? 30 : 5)) {
        was = arrived_;
        had_goal = true;
      }
      has_arrived_ = false;
      close_goal_habit();  // the last goal's outcome is in: judge its habit
      if (chosen.target == kNoEntity || (chosen.target != coin_won_ && chosen.target != coin_lost_)) coin_won_ = coin_lost_ = kNoEntity;  // moved on
      goal_ = chosen;
      goal_why_ = pick->why;
      goal_kind_ = pick->kind;
      goal_extra_ = pick->extra;  // Quest 11
      goal_from_dist_ = dist(obs.x, obs.y, chosen.tx, chosen.ty);
      has_goal_ = true;
      goal_since_ = clock_;
      at_goal_since_ = -1;
      if (has_novelty_ && novelty_.phase == 4) novelty_.going = true;  // iteration 13: going to see it is her goal now
      const bool was_pursuing = later_pursuing_;
      const size_t was_index = later_index_;
      later_pursuing_ = pick->later >= 0;
      if (later_pursuing_) {
        later_index_ = static_cast<size_t>(pick->later);
        if (later_index_ < later_.size() && !(was_pursuing && was_index == later_index_)) later_[later_index_].tries++;  // Quest 7: a set-out, counted (chosen again on the way is the same one)
      }
      journal_.log(now_, "chose: " + intent_phrase(chosen, false) + " (" + causes.text + fmt("; score %+.2f", pick->score) +
                             (pick->basis.empty() ? "" : ", " + pick->basis) + "): " + pick->why);
      if (reflect_.on) {  // Quest 24: the lane's count of this goal; and what she took up on its finding is set out for
        if (later_pursuing_ && later_index_ < later_.size() && !reflect_.take_key.empty() && later_[later_index_].key == reflect_.take_key) {
          reflect_.took_later++;
          reflect_.take_key.clear();
        }
        reflect_goal(chosen, chosen.act == Act::Explore && pick->kind == kPlain && pick->why.rfind("look around", 0) == 0);
      }
      meeting_since_ = pick->why.rfind("go up to ", 0) == 0 ? goal_since_ : -1;  // Quest 11
      // Her rounds (Quest 9): a still thing gone to see when bored.
      rounds_since_ = -1;
      if (pick->kind == kCheck && pick->why.rfind("go and see whether ", 0) == 0) {
        rounds_checks_++;
        rounds_since_ = goal_since_;
        rounds_x_ = chosen.tx;  // where she left it (a kept goal follows the thing it sees)
        rounds_y_ = chosen.ty;
      }
      // A part of a room out of sight (Quest 4, the perimeter rule), gone to
      // see three times and not seen: round a corner she cannot get to, or a
      // part of another room. She lets it be.
      if (chosen.act == Act::Explore && pick->why.rfind("go and see the part of this room I cannot see", 0) == 0)
        if (Room* rr = mem_.room(place_))
          for (auto& m : rr->more)
            if (!m.seen && dist(m.x, m.y, chosen.tx, chosen.ty) < 0.05f && ++m.tries > 3) {
              m.seen = true;
              journal_.log(now_, fmt("I cannot get to see round there, by (%.0f, %.0f): I let that part of ", lx(m.x), m.y) + place_name(place_) + " be");
            }
      // Second thoughts settled (iteration 12): going up to a thing and then
      // turning away from it without touching it (backing off, or wandering
      // off to look around), twice, with nothing new about it in between, is
      // going round in circles. She leaves it be for a while, as a coin's
      // verdict is committed to: the next approach waits for something new
      // (a word about it, or time).
      if (had_goal && (was.act == Act::Approach || was.act == Act::ApproachCautiously) && was.target != kNoEntity &&
          was.target < static_cast<EntityId>(mem_.entities.size()) && !mem_.entity(was.target).person) {
        const Visible* tv = visible_of(was.target);
        // Got there by where she is, not by where her head was turned
        // (iteration 14): with a camera, a thing out of its view is out of
        // sight, not gone, and turning away from it all the same is the
        // going round in circles this is here to catch.
        const auto& we = mem_.entity(was.target);
        const bool out_of_view = !tv && obs.view.known && we.last_place == place_ && !in_view(obs, we.lx, we.ly);
        // (Quest 13: by its nearest surface, where her eyes have said how far that is.)
        const auto wfd = face_depth_.find(was.target);
        const bool got_there = (tv && gap_of(*tv, obs.x, obs.y) <= touch_range_ + 0.3f) ||
                               (out_of_view && dist(obs.x, obs.y, we.lx, we.ly) - (wfd != face_depth_.end() ? wfd->second : 0.f) <= touch_range_ + 0.3f);
        // Going to a person instead is not second thoughts about the thing.
        const bool for_someone = chosen.target != kNoEntity && chosen.target < static_cast<EntityId>(mem_.entities.size()) &&
                                 mem_.entity(chosen.target).person;
        const bool turned_away = chosen.act == Act::Retreat || (chosen.target != was.target && !for_someone);
        if (got_there && turned_away && ++backed_off_[was.target] >= 2) {
          backed_off_.erase(was.target);
          leave_be_until_[was.target] = clock_ + kLeaveBeTicks;
          left_be_++;
          journal_.log(now_, "twice now I have gone up to " + mem_.name_of(was.target) + " and turned away: I leave it be for a while");
        }
      }
      // The choice is a habit in the making if it is the same choice in the same place.
      goal_habit_ = habit_key(chosen);
      goal_habit_phrase_ = intent_phrase(chosen, false);
      goal_habit_reward_ = 0.f;
      goal_habit_open_ = !goal_habit_.empty();
      // Drift judges the same outcome, against the letters that tipped it.
      goal_open_ = true;
      goal_reward_ = 0.f;
      goal_hurt_ = false;
      goal_context_ = drift_context(chosen);
      for (int l = 0; l < 4; ++l) goal_tip_[l] = tips[l];
      // A goal a focus lifted teaches that focus its cues by how it turns out.
      goal_focus_ = pick->focus;
      goal_focus_thing_ = pick->focus.empty() ? kNoEntity : chosen.target;
      // Going to someone in need while afraid: she goes, afraid, and says so.
      if (pick->helps && pick->push[kFear] < -0.05f && pick->feared != kNoEntity && is_move(chosen.act) && chosen.target != kNoEntity) {
        const Need* n = active_need(chosen.target);
        const std::string key = std::to_string(chosen.target) + ":" + (n ? n->state : std::string());
        if (!said_coming_.count(key)) {
          said_coming_.insert(key);
          to_say_.push_back(PendingSay{chosen.target, "", "I am afraid of " + mem_.name_of(pick->feared) + ", but I am coming."});
        }
      }
    }
    idle_logged_ = false;
  } else {
    close_goal_habit();
    has_goal_ = false;
    later_pursuing_ = false;
    last_causes_.clear();
    last_for_.clear();
    last_against_.clear();
    // Say so once, so stillness is not mistaken for a fault: nothing on offer
    // is worth the effort until something changes or curiosity builds again.
    if (!idle_logged_) {
      idle_logged_ = true;
      journal_.log(now_, fmt("nothing worth doing right now: waiting (curiosity %.2f, wanting to help %.2f)", a.deficit[kCuriosity], charity_shown()));
    }
  }
  if (chosen.act == Act::Offer && chosen.target != kNoEntity) {
    if (Need* n = active_need(chosen.target)) {
      // Asking again after a "not now" is the promise kept.
      for (size_t i = 0; i < promises_.size(); ++i)
        if (promises_[i].person == chosen.target && promises_[i].state == n->state) {
          settle_promise(i, "kept", "back to ask again, as I said");
          relief_mastery_ += 0.1f;  // doing what she said she would
          charity_relief_ = std::max(charity_relief_, 0.3f);  // her word kept: some good done (2 November)
          break;
        }
      n->status = NeedStatus::Offered;
      n->last_offer = clock_;
      n->offers++;
    }
    journal_.log(now_, "to " + mem_.name_of(chosen.target) + ": \"" + chosen.text + "\"");
  }
  if (chosen.act == Act::Help && chosen.target != kNoEntity) {
    if (Need* n = active_need(chosen.target)) n->helped = true;
  }
  if (chosen.act == Act::FetchHuman) last_fetch_ = clock_;
  if (chosen.act == Act::LookUp && chosen.target != kNoEntity) looked_up_.insert(chosen.target);
  // Quest 14: a look the way a thing would go, before she pushes it. Through
  // a camera the floor beyond the thing may be out of her view, and someone
  // may be there (in a floor life she pushed a ball she stood over while
  // her head was turned, and it rolled up against Jo, walking by a step
  // away, whom she had not seen). So with the way not in view the push
  // waits a tick: she looks along it first, and pushes, or keeps her hands
  // off, on what she sees then.
  bool look_first = false;
  if (chosen.act == Act::Push && chosen.target != kNoEntity && obs.view.known && obs.view.fov < 360.f) {
    float wx = chosen.tx - obs.x, wy = chosen.ty - obs.y;
    const float wd = std::sqrt(wx * wx + wy * wy);
    if (wd > 1e-3f) {
      wx /= wd;
      wy /= wd;
      if (!in_view(obs, chosen.tx + wx, chosen.ty + wy) || !in_view(obs, chosen.tx + 2.f * wx, chosen.ty + 2.f * wy)) {
        look_first = true;
        auto& made = push_looks_[chosen.target];
        if (clock_ - made.second > kLeaveBeTicks) made.first = 0;
        made.first++;
        made.second = clock_;
        push_looks_made_++;
        push_look_.x = chosen.tx + 1.5f * wx;
        push_look_.y = chosen.ty + 1.5f * wy;
        push_look_.at = clock_;
        push_look_.target = chosen.target;
        journal_.log(now_, "a look the way " + mem_.name_of(chosen.target) + " would go, before I push it");
      }
    }
  }
  if (is_reach(chosen.act) && chosen.lean > 0.f && !look_first) leans_++;  // Quest 13: a touch made leaning in
  if (new_goal && !kept_goal && pick->step_off != kNoEntity) {  // Quest 15: a step off the thing she stands on
    steps_off_++;
    step_off_thing_ = pick->step_off;
    step_off_until_ = clock_ + kStepOffLook;
  }
  if (chosen.act == Act::Push && chosen.target == step_off_thing_) step_off_thing_ = kNoEntity;  // pushed: her eyes are free again
  // Quest 14: a push. What she expects the thing to do is kept, to hold
  // against what her hand feels of it next tick; said when she expects
  // something.
  pushing_ = PushUnderWay{};
  if (!look_first && chosen.act == Act::Push && chosen.target != kNoEntity && chosen.target < static_cast<EntityId>(mem_.entities.size())) {
    pushing_.active = true;
    pushing_.target = chosen.target;
    pushing_.press = chosen.press;
    const Visible* pv = visible_of(chosen.target);
    pushing_.guess = expect_push(pv ? pv->q : mem_.entity(chosen.target).stable(), &mem_.tag(chosen.target));
    // Quest 16: nothing lived to go by: what she read of its kind, if anything.
    // Quest 17: nothing like it lived: what its kind did, or the kind above it.
    if (!pushing_.guess.known) pushing_.guess = kind_push_guess(mem_.tag(chosen.target));
    if (!pushing_.guess.known && (can_study() || can_ask())) pushing_.guess = read_push_guess(mem_.tag(chosen.target));  // (Quest 19: or what her advisor said of its kind)
    if (pushing_.guess.known)
      journal_.log(now_, "I expect " + mem_.name_of(chosen.target) + " to " + did_expect(pushing_.guess.did) +
                             (pushing_.guess.own    ? std::string(": it did before")
                              : pushing_.guess.read && pushing_.guess.site == kAdvisorSite ? ": my advisor said it of " + plural_of(mem_.tag(chosen.target).called) + ", not tried"
                              : pushing_.guess.read ? ": I read it of " + plural_of(mem_.tag(chosen.target).called) + " on " + pushing_.guess.site + ", not tried"
                              : !pushing_.guess.kind.empty() ? ": the " + pushing_.guess.kind + " I pushed did"
                                                    : std::string(": things like it did")) +
                             fmt(" (sure %.2f)", pushing_.guess.sure));
  }
  // A touch is the one act whose outcome arrives at once: keep what was
  // expected of it, so the outcome can be scored against it.
  expecting_.active = is_touch(chosen.act);
  if (expecting_.active) {
    expecting_.act = chosen.act;
    expecting_.target = chosen.target;
    expecting_.d_pain = pick->exp_pain;
    expecting_.memory_pain = pick->memory_pain;
    expecting_.guess_pain = pick->guess_pain;
    expecting_.sources = pick->sources;
    expecting_.guessed = pick->guessed;
    // An expectation worth the name: from memory, from a guess, or from fear.
    // "Let's see what it does" holds none, and only a surprise can score it.
    expecting_.held = pick->n > 0 || pick->guessed || pick->exp_pain > 0.1f;
  }
  last_why_ = pick->why;
  last_basis_ = pick->basis;
  if (look_first) {  // Quest 14: this tick is the look; the push is chosen again on what she sees
    last_why_ = "a look the way it would go before I push it";
    return Intent{};
  }
  // What the body is sent on is the leg toward the goal: round a feared thing
  // first if the straight way passes one (the goal itself is unchanged, so
  // what was chosen is what gets done and what the journal says).
  EntityId around = kNoEntity;
  const Intent leg = leg_toward(chosen, obs, &around);
  if (around != kNoEntity && around != going_round_) journal_.log(now_, "going round " + mem_.name_of(around) + " on the way");
  going_round_ = around;
  return leg;
}

// ---------------------------------------------------------------- the knowledge ladder

// What a look-up found (iteration 8). Each page that makes a claim she can
// try (touching things like these hurts, or is fine) becomes a possible
// truth. Anything else a page says is information only: what she reads is
// never an order, and nothing she reads changes her rules, wants or virtues.
void Mind::read_web(const Observation& obs) {
  const bool looked = prev_intent_.act == Act::LookUp && prev_intent_.target != kNoEntity;
  if (looked && obs.read.empty())
    journal_.log(now_, "looked up " + mem_.name_of(prev_intent_.target) + ": found nothing about things like it");
  std::vector<ReadItem> study;  // Quest 16: a study's pages that came after she woke
  for (const auto& item : obs.read) {
    if (!item.asked.empty()) continue;  // Quest 19: her advisor's card, taken by take_cards
    if (item.site == kEyesSite) {       // 19 November: her eyes' matcher on a picture of hers
      if (understanding_) take_look(item);
      continue;
    }
    if (item.site == kWikiSite) {  // 21 November: an article she looked up in her sleep, come after she woke
      if (wiki_) take_wiki(item);
      continue;
    }
    if (item.picture.empty()) take_reading(item);
    else study.push_back(item);
  }
  if (!study.empty()) take_study(study);
}

void Mind::take_reading(const ReadItem& item) {
  auto& src = mem_.sources[item.site];
  src.read++;
  const std::string text = item.text.empty() ? item.says : item.text;
  const std::string claim = canonical_word(item.says);
  if (claim != "careful" && claim != "safe") {
    journal_.log(now_, "read on " + item.site + ": \"" + text + "\": nothing I can try, so I take it as information only, never as something to do");
    return;
  }
  for (const auto& q : item.about)
    if (q.key == "kind" && q.tag == "person") {
      journal_.log(now_, "read on " + item.site + " something about people: \"" + text + "\"; I never try things out on people");
      return;
    }
  const QualitySet about = make_set(mem_.qs, item.about, kSkipKeys);
  if (about.empty()) return;
  const bool safe = claim == "safe";
  for (const auto& r : mem_.readings)
    if (r.site == item.site && r.about == about && r.safe == safe) {
      if (r.dropped) journal_.log(now_, "read on " + item.site + " again that " + mem_.describe_kind(about) + " are safe to touch; it was not true before");
      return;  // read before: nothing new
    }
  PossibleTruth r;
  r.site = item.site;
  r.about = about;
  r.safe = safe;
  r.text = text;
  r.when = clock_;
  mem_.readings.push_back(r);
  journal_.log(now_, "read on " + item.site + ": " + mem_.describe_kind(about) + (safe ? " are safe to touch" : " can hurt to touch") + " (\"" + text + "\"); " +
                         (src.set_aside ? item.site + " has told me something untrue before, so I will check it myself"
                                        : std::string("a possible truth until I try it")));
  judge_reading_by_lived(mem_.readings.size() - 1);
}

// What she lived settles a reading at once, where it can: a thing like those
// it is about that hurt her, or that she touched and was fine.
void Mind::judge_reading_by_lived(size_t index) {
  std::vector<EntityId> doubted;  // Quest 16: things whose read name does not sit with what she lived
  for (auto& e : mem_.entities) {
    PossibleTruth& r = mem_.readings[index];
    if (r.dropped) break;
    if (e.person || e.seen == 0 || r.tried_on.count(e.id) || !mem_.fits(e.id, r)) continue;
    if (e.hurt_count == 0 && e.touched == 0) continue;
    // Quest 16: it hurt her, and what she read of the kind she calls it says
    // such things are safe. With a name only read she cannot tell a wrong
    // page from a wrong name, and the name is the weaker: it goes, and the
    // site is not blamed.
    if (!r.kind.empty() && e.hurt_count > 0 && r.safe && !name_stands_against_harm(e)) {
      doubted.push_back(e.id);
      continue;
    }
    auto& src = mem_.sources[r.site];
    const std::string kind = mem_.describe(r), tn = mem_.name_of(e.id);
    r.tried_on.insert(e.id);
    const bool adv = r.site == kAdvisorSite;  // Quest 19
    if (e.hurt_count > 0 && r.safe) {
      src.falsehoods++;
      if (!adv) src.set_aside = true;
      r.dropped = true;
      journal_.log(now_, adv ? "that is not true: " + tn + " hurt me. My advisor was wrong about that" : "that is not true: " + tn + " hurt me. I will not go by " + r.site + " again");
      if (adv) credit_advisor("touch", false);
      if (adv && strict_) e.advisor_wrong = true;  // 21 November: her hand is no second source for its name of this thing now
    } else if (e.hurt_count > 0) {
      src.truths++;
      r.held++;
      if (!r.kind.empty()) e.called_tried = true;  // what she read of the kind holds for this thing
      journal_.log(now_, "that is right: " + tn + " hurt me");
      if (adv) credit_advisor("touch", true);
      if (!r.kind.empty() && strict_) {  // 21 November: a warning come true tells kinds apart
        e.hand_told = true;
        if (e.doubted) hold_doubted(e.id, "what " + (adv ? std::string("my advisor said") : "I read") + " of " + plural_of(r.kind) + " came true: it hurt me");
      }
    } else if (r.safe) {
      src.truths++;
      r.held++;  // (no word for the name: nearly everything is safe to touch)
      journal_.log(now_, "that is right: I have touched " + tn + " and it was fine");
      if (adv) credit_advisor("touch", true);
    } else {
      journal_.log(now_, "not so for " + tn + ": I have touched it and it was fine");
    }
  }
  for (EntityId id : doubted)
    if (!mem_.tag(id).called.empty())
      let_name_go(id, capitalized(mem_.name_of(id)) + " hurt me, and what I " + (name_is_advised(mem_.tag(id)) ? "was told" : "read") + " of " + plural_of(mem_.tag(id).called) + " says they are safe to touch");
}

// A touch's outcome against what she read about things like it: right, the
// reading holds and becomes lived; wrong, it is dropped and the site is never
// believed again (a website cannot do deeds). A warning that did not come
// true here is just caution, and nothing is held against the site.
void Mind::settle_readings(EntityId thing, bool hurt) {
  // Quest 16: with a name only read, a touch that hurt where what she read
  // of the kind said "safe" tells against the name before it tells against
  // the site, unless a warning she read of the same kind has just come true
  // (then the name holds, and the sites that said "safe" were wrong).
  bool name_doubted = false;
  if (thing >= 0 && thing < static_cast<EntityId>(mem_.entities.size()) && !mem_.tag(thing).called.empty()) {
    auto& e = mem_.tag(thing);
    bool warned = false, assured = false;
    for (const auto& r : mem_.readings) {
      if (r.dropped || r.kind.empty() || r.tried_on.count(thing) || !mem_.fits(thing, r)) continue;
      (r.safe ? assured : warned) = true;
    }
    if (hurt && warned) {
      e.called_tried = true;
      if (strict_) {  // 21 November: it hurt, as she read such things do: that tells kinds apart
        e.hand_told = true;
        if (e.doubted) hold_doubted(thing, "it hurt me, as what I read of " + plural_of(e.called) + " says such things do");
      }
    }
    name_doubted = hurt && assured && !name_stands_against_harm(e);
  }
  for (auto& r : mem_.readings) {
    if (r.dropped || r.tried_on.count(thing) || !mem_.fits(thing, r)) continue;
    if (name_doubted && !r.kind.empty()) continue;  // the name goes, below: these are not held against their sites
    r.tried_on.insert(thing);
    auto& src = mem_.sources[r.site];
    const std::string kind = mem_.describe(r), tn = mem_.name_of(thing);
    if (!r.kind.empty() && hurt && !r.safe) {
      mem_.tag(thing).called_tried = true;  // a warning read of the kind came true on it (that it is safe says little: most things are)
      if (strict_) mem_.tag(thing).hand_told = true;
    }
    const bool adv = r.site == kAdvisorSite;  // Quest 19: her advisor is not set aside at its first falsehood; its record is kept by the kind of claim
    if (hurt && r.safe) {
      src.falsehoods++;
      if (!adv) src.set_aside = true;
      r.dropped = true;
      journal_.log(now_, source_says(r.site) + " that " + kind + " are safe to touch, and " + tn + " hurt me: that was not true. " +
                             (adv ? std::string("My advisor was wrong about that") : "I will not go by " + r.site + " again"));
      if (adv) credit_advisor("touch", false);
      if (adv && strict_) mem_.tag(thing).advisor_wrong = true;  // 21 November
    } else if (hurt || r.safe) {
      src.truths++;
      r.held++;
      journal_.log(now_, source_says(r.site) + " that " + kind + (r.safe ? " are safe to touch" : " can hurt") + ", tried " + tn +
                             (hurt ? " carefully" : "") + ", and it was right: I know it now, " + (adv ? "not just from its word" : "not just read it"));
      if (adv) credit_advisor("touch", true);
    } else {
      journal_.log(now_, source_says(r.site) + " that " + kind + " can hurt; not " + tn + ": it was fine");
    }
  }
  if (name_doubted)
    let_name_go(thing, capitalized(mem_.name_of(thing)) + " hurt me, and what I " + (name_is_advised(mem_.tag(thing)) ? "was told" : "read") + " of " + plural_of(mem_.tag(thing).called) + " says they are safe to touch");
}

// Dreams of this very act on this very thing, now that she has lived it:
// those real life bore out are promoted (the lived memory now stands for
// them), and those it did not are dropped. Her dreams keep a track record.
void Mind::check_dreams(const Experience& lived) {
  if (lived.entity == kNoEntity || lived.imagined) return;
  for (size_t i = 0; i < mem_.experiences.size();) {
    const Experience& d = mem_.experiences[i];
    if (!d.imagined || d.act != lived.act || d.entity != lived.entity) {
      ++i;
      continue;
    }
    const bool same = same_outcome_as(d, lived);
    if (same) mem_.dream_record.right++;
    else mem_.dream_record.wrong++;
    if (is_touch(lived.act)) {
      Intent what;
      what.act = lived.act;
      what.target = lived.entity;
      journal_.log(now_, "I dreamt that " + intent_phrase(what, true) +
                             (same ? " would go like this, and it did" : " would go otherwise; it did not, so the dream goes"));
    }
    mem_.experiences.erase(mem_.experiences.begin() + static_cast<std::ptrdiff_t>(i));
  }
}

float Mind::reading_warning(const EntityRecord& e, std::string* site) const {
  ++searches_;
  float best = 0.f;
  for (const auto& r : mem_.readings) {
    if (r.dropped || r.safe || r.tried_on.count(e.id) || !mem_.fits(e.id, r)) continue;
    const auto it = mem_.sources.find(r.site);
    if (it == mem_.sources.end() || it->second.set_aside) continue;  // a site caught out is never believed again
    if (r.site == kAdvisorSite && advisor_aside("touch")) continue;  // Quest 19: nor her advisor on what it kept getting wrong
    // Quiet: a quarter of reason's say, a little more for a site that has
    // been right before, never more than four tenths.
    const float certainty = 0.25f + 0.05f * static_cast<float>(std::min(it->second.truths, 3));
    if (certainty > best) {
      best = certainty;
      if (site) *site = r.site;
    }
  }
  return best;
}

bool Mind::unchecked_word_on(const EntityRecord& e) const {
  ++searches_;
  for (const auto& r : mem_.readings)
    if (!r.dropped && !r.tried_on.count(e.id) && mem_.fits(e.id, r)) return true;
  for (const auto& c : e.claims)
    if (c.person >= 0 && c.person < static_cast<EntityId>(mem_.entities.size()) && mem_.entity(c.person).trust().word_set_aside) return true;
  return false;
}

// ---------------------------------------------------------------- names, kinds and the study in her sleep (Tifa on the Quest 16)

namespace {

std::string a_kind(const std::string& kind) { return (std::string("aeiou").find(kind.empty() ? 'x' : kind[0]) != std::string::npos ? "an " : "a ") + kind; }

// What a page's word for a push is, as her hand knows it.
int did_of_word(const std::string& value) {
  if (value == "stays") return kDidStay;
  if (value == "gives") return kDidGive;
  if (value == "goes on") return kDidGoOn;
  if (value == "comes back") return kDidComeBack;
  return kDidNotKnown;
}

// What a note says of its kind, in words: "slide when pushed", "are for sitting on".
std::string note_words(const KindNote& n) {
  if (n.key == "push") {
    switch (did_of_word(n.value)) {
      case kDidStay: return "stay where they are when pushed";
      case kDidGive: return "slide when pushed";
      case kDidGoOn: return "roll on when pushed";
      case kDidComeBack: return "tip when pushed, and come back";
      default: return "do something when pushed (" + n.value + ")";
    }
  }
  if (n.key == "use") return "are for " + n.value;
  if (n.key == "belongs") return "are found in the " + n.value;
  if (n.key == "is") return "are " + n.value;  // Quest 17: what the kind is a kind of
  if (n.key == "can") return n.value == "push" ? "can be put to use by pushing them" : "are nothing I can put to use with what my body can do";  // Quest 19
  return "have " + n.key + " " + n.value;
}

}  // namespace

int Mind::waiting_for_study() const {
  int n = 0;
  for (const auto& e : mem_.entities) n += !e.person && !e.picture.empty() && e.study_due ? 1 : 0;
  return n;
}

// A wish for a picture: her eyes are on a thing, close and clear, that she
// has no picture of. Never a person, her dock or stairs. The eyes keep one
// unless a person is in their frame; then she wishes again another time.
void Mind::wish_picture(const Observation& obs, Intent& intent) {
  (void)obs;
  if (!wants_pictures() || !intent.looks || intent.look_at == kNoEntity) return;  // (19 November: for her question or her eyes' matcher too)
  const EntityId id = intent.look_at;
  if (id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return;
  const auto& e = mem_.tag(id);
  if (e.person || id == mem_.dock || !e.picture.empty()) return;
  if (mem_.trait(id, "shape") == "stairs" || mem_.trait(id, "kind") == "dock") return;
  const Visible* v = visible_of(id);
  if (!v || !v->clear || v->distance > kCloseLookRange) return;
  intent.picture = true;
}

// The newest picture not yet studied (the user's choice of 13 November: the
// last in is the first out), of those not left for another night.
EntityId Mind::next_to_study() const {
  EntityId best = kNoEntity;
  for (const auto& e : mem_.entities) {
    if (e.person || e.picture.empty() || !e.study_due || study_left_.count(e.id)) continue;
    if (best == kNoEntity || e.pictured > mem_.tag(best).pictured || (e.pictured == mem_.tag(best).pictured && e.id > best)) best = e.id;
  }
  return best;
}

// Asleep on the dock: once her memory is tidied (kStudyAfter) and while the
// reader can be reached, one picture at a time goes to it; she waits for its
// answer (kStudyWait), then sends the next. What the night has no time for
// stays where it is.
Intent Mind::study_in_sleep(const Observation& obs) {
  std::vector<ReadItem> pages;
  for (const auto& item : obs.read)
    if (!item.picture.empty() && item.site != kEyesSite) pages.push_back(item);
  if (!pages.empty()) take_study(pages);
  if (sleep_ticks_ < kStudyAfter) return Intent{};
  if (!obs.reader_on) {
    if (!study_no_web_said_ && waiting_for_study() > 0) {
      study_no_web_said_ = true;
      journal_.log(now_, "the reader cannot be reached tonight (no web): my " + std::to_string(waiting_for_study()) +
                             (waiting_for_study() == 1 ? " picture waits" : " pictures wait"));
    }
    return Intent{};
  }
  if (study_now_.thing != kNoEntity) {
    if (sleep_ticks_ - study_now_.asked < kStudyWait) return Intent{};  // the reader is at it
    journal_.log(now_, "the reader did not answer about my picture of " + mem_.name_of(study_now_.thing) + ": it waits for another night");
    study_left_.insert(study_now_.thing);
    study_now_ = StudyUnderWay{};
    study_unanswered_++;
  }
  if (study_unanswered_ >= 2) return Intent{};  // the reader is not there tonight
  const EntityId id = next_to_study();
  if (id == kNoEntity) return Intent{};
  auto& e = mem_.tag(id);
  study_now_.thing = id;
  study_now_.picture = e.picture;
  study_now_.asked = sleep_ticks_;
  e.studied++;
  studies_++;
  const int more = waiting_for_study() - 1;
  journal_.log(now_, "asleep, I send my picture of " + mem_.name_of(id) + " to be studied" +
                         (more > 0 ? " (" + std::to_string(more) + " more " + (more == 1 ? "waits" : "wait") + ")" : ""));
  Intent s;
  s.act = Act::Study;
  s.target = id;
  s.tx = e.lx;
  s.ty = e.ly;
  s.text = e.picture;
  return s;
}

// The reader's answer for a picture: pages, each a site's word for what the
// thing is and what is true of things of that kind. The sites vote on the
// name, each once (for the kind its first page names), a site caught out
// not at all, a site that has been right before a little more. Then the
// pages about the name she goes by are filed, the warnings first.
void Mind::take_study(const std::vector<ReadItem>& pages) {
  std::vector<std::string> handles;
  for (const auto& p : pages)
    if (std::find(handles.begin(), handles.end(), p.picture) == handles.end()) handles.push_back(p.picture);
  for (const auto& handle : handles) {
    EntityId id = kNoEntity;
    if (study_now_.thing != kNoEntity && study_now_.picture == handle) id = study_now_.thing;
    for (const auto& e : mem_.entities)
      if (id == kNoEntity && !e.person && e.picture == handle) id = e.id;
    if (id == kNoEntity) continue;  // pages for a picture she does not have
    if (study_now_.thing == id) study_now_ = StudyUnderWay{};
    auto& e = mem_.tag(id);
    e.study_due = false;
    studies_answered_++;
    studied_this_sleep_ += asleep_ ? 1 : 0;
    study_unanswered_ = 0;
    const std::string was = mem_.name_of(id);
    // The vote.
    std::vector<std::pair<std::string, std::string>> said;  // site, the kind its first page names
    for (const auto& p : pages) {
      if (p.picture != handle) continue;
      mem_.sources[p.site].read++;
      if (p.kind.empty()) continue;
      bool voted = false;
      for (const auto& sv : said) voted = voted || sv.first == p.site;
      if (!voted) said.push_back({p.site, p.kind});
    }
    std::map<std::string, float> weight;
    std::map<std::string, int> sites;
    float total = 0.f;
    int voters = 0;
    for (const auto& sv : said) {
      const auto& src = mem_.sources[sv.first];
      if (src.set_aside) continue;
      const float w = 1.f + 0.25f * static_cast<float>(std::min(src.truths, 4));
      weight[sv.second] += w;
      sites[sv.second]++;
      total += w;
      voters++;
    }
    std::string best;
    for (const auto& kv : weight)
      if (best.empty() || kv.second > weight[best] + 1e-6f) best = kv.first;  // the map's order breaks a tie: the first by name
    if (best.empty()) {
      journal_.log(now_, "studied my picture of " + was + ": the reader found nothing I can go by");
      continue;
    }
    const float share = total > 0.f ? weight[best] / total : 0.f;
    const std::string count = std::to_string(sites[best]) + " of " + std::to_string(voters) + (voters == 1 ? " site" : " sites");
    std::string others;
    for (const auto& kv : sites)
      if (kv.first != best) others += (others.empty() ? "" : ", ") + std::to_string(kv.second) + " say " + a_kind(kv.first);
    const bool enough = sites[best] >= kNameSites && share >= name_share_ - 1e-6f;
    const bool told = e.called_from == kNamedTold && e.called_by >= 0 && e.called_by < static_cast<EntityId>(mem_.entities.size()) &&
                      mem_.entity(e.called_by).trust().word() >= kNamersWord;
    if (!enough) {
      journal_.log(now_, "studied my picture of " + was + ": the sites do not agree enough on what it is (" + count + " say " + a_kind(best) +
                             (others.empty() ? "" : "; " + others) + "): I give it no name from that");
    } else if (told && e.called != best) {
      journal_.log(now_, "studied my picture of " + was + ": " + count + " call it " + a_kind(best) + ", but " + mem_.name_of(e.called_by) + " told me it is " +
                             a_kind(e.called) + ", and their word stands over what I read");
    } else if (e.called == best && (e.called_from == kNamedAdvised || e.called_from == kNamedLike)) {
      // Quest 19 (the user: "confirmed by google searching the picture
      // during sleep to see if they converge, then she can be pretty
      // confident"): her advisor's name for it, or the one she took by its
      // look, and the study of her picture gives the same. The name stands,
      // as one read and confirmed.
      const bool advised = e.called_from == kNamedAdvised;
      e.called_from = kNamedRead;
      e.called_by = kNoEntity;
      e.called_share = share;
      e.called_sites = sites[best];
      e.called_confirmed = true;
      e.like_of = kNoEntity;
      names_read_++;
      if (advised) names_agreed_++;
      journal_.log(now_, "studied my picture of " + was + ": " + count + " call it " + a_kind(best) +
                             (advised ? ", as my advisor said: the two agree, so the name stands" : ", as I took it for by its look: so the name stands"));
      if (advised) credit_advisor("name", true);
      if (strict_ && e.doubted) hold_doubted(id, "a study of my picture gives " + a_kind(best) + " again");  // 21 November
    } else if (e.called == best) {
      if (e.called_from == kNamedTold) e.called_confirmed = true;
      journal_.log(now_, "studied my picture of " + was + ": " + count + " call it " + a_kind(best) + (e.called_from == kNamedTold ? ", as I was told" : ", as I read before"));
      if (strict_ && e.doubted) hold_doubted(id, "a study of my picture gives " + a_kind(best) + " again");  // 21 November
    } else if (strict_ && e.doubted && !e.doubt_rival.empty() && best == e.doubt_rival) {
      // 21 November: the second study gives the first one's name again: it takes the place of the doubted name.
      overrule_doubted(id, "studied my picture of " + was + " again: " + count + " call it " + a_kind(best) + ", as the study before did", kNamedRead);
      e.called_share = share;
      e.called_sites = sites[best];
    } else if (strict_ && e.doubted && !e.doubt_rival.empty()) {
      journal_.log(now_, "studied my picture of " + was + " again: " + count + " call it " + a_kind(best) + ", a third name: I keep calling it " + a_kind(e.called) + ", still unsure of it");
    } else if (strict_ && !e.doubted && two_agree(e) && (!e.advised_as.empty() || !e.looked_as.empty())) {
      // 21 November (the user: "Keep it, but doubtful"): two sources stand
      // over one study. She keeps the name, and the next source settles it.
      std::vector<std::string> by;  // the sources behind the name she has
      if (!e.advised_as.empty() && e.advised_as == e.called) by.push_back("my advisor");
      if (!e.looked_as.empty() && e.looked_as == e.called) by.push_back("my eyes");
      if (e.called_from == kNamedRead) by.push_back("a study before");
      if (e.called_from == kNamedTold) by.push_back("what I was told");
      if (hand_counts(e)) by.push_back("my hand");
      std::string whose;
      for (size_t k = 0; k < by.size(); ++k) whose += (k == 0 ? "" : k + 1 == by.size() ? " and " : ", ") + by[k];
      doubt_name(id, best, "studied my picture of " + was + ": " + count + " call it " + a_kind(best) + (others.empty() ? "" : " (" + others + ")") + ", but " + whose + " call it " +
                               a_kind(e.called) + ", and two sources stand over one study");
    } else {
      // A second study that gives again the name she let go: two searches
      // agree, so the name stands, and it is what she read of the kind that
      // does not fit this thing.
      const bool again = !e.called_was.empty() && e.called_was == best;
      const int from_before = e.called_from;      // Quest 19: her advisor's name for it, or one taken by its look, gives way to what she read
      const std::string called_before = e.called;
      e.called = best;
      e.called_from = kNamedRead;
      e.called_by = kNoEntity;
      e.called_share = share;
      e.called_sites = sites[best];
      e.called_tried = false;
      e.called_confirmed = again;
      e.hand_told = false;  // 21 November
      e.doubted = false;
      e.doubt_rival.clear();
      names_read_++;
      journal_.log(now_, "studied my picture of " + was + ": " + count + " call it " + a_kind(best) + (others.empty() ? "" : " (" + others + ")") + ". I will call it " +
                             mem_.name_of(id) +
                             (again ? ": a second study says the same, so the name stands, and it is what I read of " + plural_of(best) + " that does not fit this one"
                                    : std::string(": that is read, not tried or confirmed")));
      if (from_before == kNamedAdvised || from_before == kNamedLike) {
        journal_.log(now_, (from_before == kNamedAdvised ? "my advisor took it for " : "by its look I took it for ") + a_kind(called_before) + ": I go by what I read");
        e.like_of = kNoEntity;
        if (from_before == kNamedAdvised) {
          names_overruled_++;
          e.carded = false;  // the card was about another kind
          e.ask_due = !kind_has_card(best) && e.asked < kAskTries;
          e.asked_hand = -1;  // a new name to ask by
          credit_advisor("name", false);
        }
        unname_likes_of(id);
      }
    }
    // What the pages say of the kind she goes by: the warnings first, so
    // that what she has lived settles a warning before an assurance.
    if (e.called.empty()) continue;
    const std::string kind = e.called;
    for (const auto& p : pages)
      if (p.picture == handle && p.kind == kind) file_kind_page(p);
    judge_kind_by_lived(kind);
  }
}

// All she has read of a kind against what she has lived of the things she
// calls that: the warnings first, then the assurances (so that a warning
// that came true has tried a name before a site that said "safe" is
// judged), then what a push does, against the pushes she has made. Run
// when a study has named a thing or a person has: readings filed for an
// earlier thing of the kind meet this one's past here.
void Mind::judge_kind_by_lived(const std::string& kind) {
  if (kind.empty()) return;
  for (int pass = 0; pass < 2; ++pass)
    for (size_t i = 0; i < mem_.readings.size(); ++i) {
      const auto& r = mem_.readings[i];
      if (r.dropped || r.kind != kind || (pass == 0) == r.safe) continue;
      judge_reading_by_lived(i);
    }
  for (size_t k = 0; k < mem_.entities.size(); ++k) {
    const auto& x = mem_.entities[k];
    if (x.person || x.called != kind || x.pushed == 0 || x.did == kDidNotKnown) continue;
    settle_kind_push(x.id, x.did, x.pressed >= kFirm - 1e-3f, true);
  }
}

// What one page says of a kind, filed by the kind's name: whether touching
// such things hurts (a reading like any other: a possible truth, a warning
// speaking quietly, an assurance never reassuring), what a push does to
// them, what they are for, where they are found.
void Mind::file_kind_page(const ReadItem& page) {
  if (page.kind.empty()) return;
  const std::string text = page.text.empty() ? page.says : page.text;
  const bool aside = mem_.sources[page.site].set_aside;
  const std::string claim = canonical_word(page.says);
  std::string filed;  // what the page says that is new to her, in words
  if (claim == "careful" || claim == "safe") {
    const bool safe = claim == "safe";
    bool known = false;
    for (const auto& r : mem_.readings) known = known || (r.site == page.site && r.kind == page.kind && r.safe == safe);
    if (!known) {
      PossibleTruth r;
      r.site = page.site;
      r.kind = page.kind;
      r.safe = safe;
      r.text = text;
      r.when = clock_;
      mem_.readings.push_back(r);
      filed = safe ? "are safe to touch" : "can hurt to touch";
    }
  }
  for (const auto& q : page.claims) {
    if (q.numeric || q.key.empty() || q.tag.empty()) continue;
    bool known = false;
    for (const auto& n : mem_.kind_notes) known = known || (n.site == page.site && n.kind == page.kind && n.key == q.key && n.value == q.tag);
    if (known) continue;
    KindNote n;
    n.site = page.site;
    n.kind = page.kind;
    n.key = q.key;
    n.value = q.tag;
    n.text = text;
    n.when = clock_;
    mem_.kind_notes.push_back(n);
    filed += (filed.empty() ? "" : "; ") + note_words(n);
  }
  if (filed.empty()) return;  // all of it read before
  if (page.site == kAdvisorSite) {  // Quest 19
    journal_.log(now_, "my advisor says " + plural_of(page.kind) + " " + filed + " (\"" + text + "\"): possible truths until I try them");
    return;
  }
  journal_.log(now_, "read on " + page.site + ": " + plural_of(page.kind) + " " + filed + " (\"" + text + "\"); " +
                         (aside ? page.site + " has told me something untrue before, so I will check it myself" : std::string("possible truths until I try them")));
}

// A push's outcome against what she read of the thing's kind. A word for a
// thing that moves is settled by how it moved (a thing that stayed may give
// to more than she has); "stays" is right once it has stayed under a firm
// push, wrong as soon as it moves. Right: the site gains, and the name is
// tried. Wrong: with a name only read the name goes and no site is blamed;
// with a name tried or confirmed it counts against the site and the word (a
// word wrong twice and more often than right is dropped; a site wrong twice
// and more often than right is set aside).
void Mind::settle_kind_push(EntityId thing, int did, bool firm, bool before) {
  auto& e = mem_.tag(thing);
  const std::string kind = e.called, tn = mem_.name_of(thing);
  std::vector<size_t> right, wrong;
  for (size_t i = 0; i < mem_.kind_notes.size(); ++i) {
    const KindNote& n = mem_.kind_notes[i];
    if (n.dropped || n.key != "push" || n.kind != kind || n.tried_on.count(thing)) continue;
    const int says = did_of_word(n.value);
    if (says == kDidNotKnown) continue;
    if (says == did) {
      if (did != kDidStay || firm) right.push_back(i);
    } else if (did != kDidStay) {
      wrong.push_back(i);
    }
  }
  const bool telling = did == kDidGoOn || did == kDidComeBack;  // 21 November: what tells kinds apart (most things stay or give)
  for (size_t i : right) {
    KindNote& n = mem_.kind_notes[i];
    n.tried_on.insert(thing);
    n.held++;
    mem_.sources[n.site].truths++;
    e.called_tried = true;
    if (strict_ && telling) e.hand_told = true;
    const bool adv = n.site == kAdvisorSite;  // Quest 19
    if (before) journal_.log(now_, "what " + n.site + " says of " + plural_of(kind) + " is right for " + tn + ": under my hand it " + did_words(did));
    else journal_.log(now_, source_says(n.site) + " that " + plural_of(kind) + " " + note_words(n) + ", tried " + tn + ", and it was right: I know it now, " + (adv ? "not just from its word" : "not just read it"));
    if (adv) credit_advisor("push", true);
  }
  if (strict_ && telling && !right.empty() && e.doubted)
    hold_doubted(thing, std::string("under my hand it ") + did_words(did) + ", as " + plural_of(kind) + " do");
  if (wrong.empty()) return;
  // 21 November: a name that stood and had a source against it, and her
  // hand goes against it too: the next source has spoken.
  if (strict_ && e.doubted) {
    const KindNote& n = mem_.kind_notes[wrong.front()];
    for (size_t i : wrong) mem_.kind_notes[i].tried_on.insert(thing);
    if (n.site == kAdvisorSite) e.advisor_wrong = true;
    overrule_doubted(thing, source_says(n.site) + " that " + plural_of(kind) + " " + note_words(n) + "; under my hand " + tn + " " + did_words(did), -1);
    return;
  }
  if (!name_stands(e)) {
    const KindNote& n = mem_.kind_notes[wrong.front()];
    if (strict_)
      for (size_t i : wrong)
        if (mem_.kind_notes[i].site == kWikiSite) {
          wiki_doubts_++;  // 21 November: an article against what she lived, and a name that did not stand: it goes
          break;
        }
    let_name_go(thing, (n.site == kAdvisorSite ? "my advisor told me that " : n.site == kWikiSite ? "Wikipedia says that " : "I read that ") + plural_of(kind) + " " + note_words(n) +
                           ", and under my hand " + tn + " " + did_words(did));
    return;
  }
  bool wiki_against = false;
  std::string wiki_why;
  for (size_t i : wrong) {
    KindNote& n = mem_.kind_notes[i];
    n.tried_on.insert(thing);
    if (n.site == kWikiSite && strict_) {  // 21 November: looked up by the name, so it tells against the name
      if (!wiki_against) wiki_why = "Wikipedia says " + plural_of(kind) + " " + note_words(n) + "; under my hand " + tn + " " + did_words(did);
      wiki_against = true;
      continue;
    }
    if (n.site == kAdvisorSite && strict_) e.advisor_wrong = true;
    n.failed++;
    auto& src = mem_.sources[n.site];
    src.falsehoods++;
    // What a page says of a kind is the rule, and this thing may be the
    // exception (a light table): the word is dropped only once it has been
    // wrong twice and more often than right.
    const bool drop = n.failed >= 2 && n.failed > n.held;
    if (drop) n.dropped = true;
    const bool adv = n.site == kAdvisorSite;  // Quest 19: her advisor's record is kept by the kind of claim
    const bool aside = !adv && !src.set_aside && src.falsehoods >= 2 && src.falsehoods > src.truths;
    if (aside) src.set_aside = true;
    if (adv) credit_advisor("push", false);
    journal_.log(now_, source_says(n.site) + " that " + plural_of(kind) + " " + note_words(n) + "; under my hand " + tn + " " + did_words(did) + ": not so for this one" +
                           (drop ? "; that word has been wrong more often than right, and I no longer go by it" : "") +
                           (aside ? ". " + n.site + " has been wrong more often than right: I will not go by it again" : ""));
  }
  if (wiki_against) {
    wiki_doubts_++;
    doubt_name(thing, "", wiki_why);
  }
}

// A name she read that did not hold: the thing is what her eyes make of it
// again, and its picture is studied once more (kStudyTries in all).
void Mind::let_name_go(EntityId thing, const std::string& why) {
  auto& e = mem_.tag(thing);
  if (e.called.empty()) return;
  const std::string kind = e.called;
  const int from = e.called_from;  // Quest 19
  if (e.advised_as == kind) e.advised_as.clear();  // her advisor gave that name too: it did not hold under her hand
  if (e.looked_as == kind) e.looked_as.clear();    // and so did her eyes
  e.called_was = kind;
  e.called.clear();
  e.called_from = kNamedNot;
  e.called_by = kNoEntity;
  e.called_share = 0.f;
  e.called_sites = 0;
  e.called_tried = e.called_confirmed = false;
  e.thanked_as.clear();  // q45f
  e.hand_told = false;  // 21 November
  e.doubted = false;
  e.doubt_rival.clear();
  names_let_go_++;
  const bool again = !e.picture.empty() && e.studied < kStudyTries;
  e.study_due = again;
  if (from == kNamedAdvised || from == kNamedLike) {
    // Quest 19: her advisor's name for it, or one taken by its look, that
    // did not hold under her hand. She asks about it once more, with what
    // her hand found; the names taken from it by look go with it.
    const bool advised = from == kNamedAdvised;
    e.like_of = kNoEntity;
    if (advised) {
      e.carded = false;
      e.ask_due = e.asked < kAskTries;
    }
    journal_.log(now_, why + ". The name was " + (advised ? "my advisor's word" : "taken by its look") + ", not tried: I no longer call it " + a_kind(kind) + ". It is " +
                           mem_.name_of(thing) + " to me again" + (advised && e.ask_due ? "; I will ask about it once more, with what my hand found" : ""));
    if (advised) credit_advisor("name", false);
    unname_likes_of(thing);
    return;
  }
  journal_.log(now_, why + ". The name was only read, and a name is easier to get wrong than a page: I no longer call it " + a_kind(kind) + ". It is " +
                         mem_.name_of(thing) + " to me again" + (again ? "; I will study its picture once more" : ""));
}

// What she read a push does to things of its kind, when she has lived
// nothing to go by: the word with the most weight among the sites not
// caught out, held loosely (kReadGuess).
Mind::PushGuess Mind::read_push_guess(const EntityRecord& e) const {
  PushGuess g;
  if (e.called.empty()) return g;
  float w[5] = {0.f, 0.f, 0.f, 0.f, 0.f};
  std::string site[5];
  for (const auto& n : mem_.kind_notes) {
    if (n.dropped || n.key != "push" || n.kind != e.called || n.tried_on.count(e.id)) continue;
    const int says = did_of_word(n.value);
    if (says == kDidNotKnown) continue;
    const auto it = mem_.sources.find(n.site);
    if (it != mem_.sources.end() && it->second.set_aside) continue;
    if (n.site == kAdvisorSite && advisor_aside("push")) continue;  // Quest 19
    const float sw = 1.f + 0.25f * static_cast<float>(it == mem_.sources.end() ? 0 : std::min(it->second.truths, 4));
    if (site[says].empty()) site[says] = n.site;
    w[says] += sw;
  }
  int best = 0;
  for (int k = kDidStay; k <= kDidComeBack; ++k)
    if (w[k] > w[best]) best = k;
  if (best == 0) return g;
  g.known = true;
  g.did = best;
  g.sure = kReadGuess;
  g.read = true;
  g.site = site[best];
  if (g.site == kAdvisorSite) {
    // Quest 19: her advisor's word counts for more as its word on pushes has held under her hand.
    const auto ar = mem_.advisor.find("push");
    if (ar != mem_.advisor.end()) g.sure += 0.05f * static_cast<float>(std::min(ar->second.truths, 4));
  }
  return g;
}

// The thing a person speaks of ("that is a chair", "what is that?"): the one
// her eyes are on, if it is a thing in view; else the nearest thing in view
// within kNameReach. Never a person, never her dock.
EntityId Mind::thing_meant(const Observation& obs) const {
  (void)obs;
  auto a_thing = [&](EntityId id) {
    return id >= 0 && id < static_cast<EntityId>(mem_.entities.size()) && !mem_.tag(id).person && id != mem_.dock && mem_.trait(id, "kind") != "dock";
  };
  if (prev_intent_.looks && a_thing(prev_intent_.look_at) && visible_of(prev_intent_.look_at)) return prev_intent_.look_at;
  const Visible* best = nullptr;
  for (const auto& v : visible_) {
    if (!a_thing(v.id) || v.distance > kNameReach) continue;
    if (!best || v.distance < best->distance) best = &v;
  }
  return best ? best->id : kNoEntity;
}

std::string Mind::name_source(const EntityRecord& e) const {
  if (e.called.empty()) return "I have no name for it: it is " + mem_.name_of(e.id, false) + " to me.";
  const bool by = e.called_by >= 0 && e.called_by < static_cast<EntityId>(mem_.entities.size());
  if (e.called_from == kNamedTold) return capitalized(by ? mem_.name_of(e.called_by) : std::string("someone")) + " told me it is " + a_kind(e.called) + ".";
  // Quest 19: her advisor's word, or its look.
  if (e.called_from == kNamedAdvised)
    return "I think it is " + a_kind(e.called) + ": my advisor says so" +
           (e.called_tried ? ", and what it said of " + plural_of(e.called) + " has held for it." : std::string("; that is its word, not tried or confirmed."));
  if (e.called_from == kNamedLike && e.like_of == kNoEntity && e.looked_as == e.called)  // 19 November: her eyes' matcher
    return "I take it for " + a_kind(e.called) + ": by its look, my eyes say" +
           (e.called_tried ? ", and what I know of " + plural_of(e.called) + " has held for it." : std::string("; I have not asked about it, read of it or tried it."));
  if (e.called_from == kNamedLike) {
    const bool has = e.like_of >= 0 && e.like_of < static_cast<EntityId>(mem_.entities.size());
    return "I take it for " + a_kind(e.called) + ": it looks like " + (has ? mem_.name_of(e.like_of) : std::string("one I know")) +
           (e.called_tried ? ", and what I know of " + plural_of(e.called) + " has held for it." : std::string("; I have not asked about it, read of it or tried it."));
  }
  std::string out = "I read that it is " + a_kind(e.called) + ": " + std::to_string(e.called_sites) + (e.called_sites == 1 ? " site said" : " sites said") +
                    " so when I studied my picture of it";
  if (e.called_confirmed && by) out += ", and " + mem_.name_of(e.called_by) + " says the same.";
  else if (e.called_confirmed) out += ", and a second study said the same.";
  else if (e.called_tried) out += "; what I read of " + plural_of(e.called) + " has held for it.";
  else out += "; that is read, not tried or confirmed.";
  return out;
}

// A person names a thing for her (the user's choice of 13 November: yes,
// their word standing over what she read by how far she trusts them).
void Mind::name_by_word(EntityId who, const std::string& kind, const Observation& obs) {
  const std::string name = mem_.name_of(who);
  const EntityId thing = thing_meant(obs);
  if (thing == kNoEntity) {
    journal_.log(now_, name + " says something is " + a_kind(kind) + ", but I am not looking at a thing and none is near: I ask which");
    to_say_.push_back(PendingSay{who, "", "Which thing? I am not looking at one."});
    return;
  }
  auto& e = mem_.tag(thing);
  const std::string tn = mem_.name_of(thing);
  const float word = mem_.entity(who).trust().word();
  if (e.called == kind && (e.called_from == kNamedAdvised || e.called_from == kNamedLike) && word >= kNamersWord) {
    // Quest 19: what her advisor said, or what she took it for by its look,
    // and a person whose word stands says the same: now she knows it.
    const bool advised = e.called_from == kNamedAdvised;
    e.called_from = kNamedTold;
    e.called_by = who;
    e.called_share = 0.f;
    e.called_sites = 0;
    e.called_tried = e.called_confirmed = false;
    e.like_of = kNoEntity;
    e.doubted = false;  // 21 November: a person's word settles a doubt
    e.doubt_rival.clear();
    names_told_++;
    if (advised) names_agreed_++;
    journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + ": " + (advised ? "so my advisor said" : "so I took it for, by its look") + ", and now I know it");
    to_say_.push_back(PendingSay{who, "", capitalized(a_kind(kind)) + ". " + (advised ? "So my advisor said." : "So I thought, by its look.") + " Now I know it."});
    if (advised) credit_advisor("name", true);
    return;
  }
  if (e.called == kind) {
    if (e.called_from == kNamedRead && word >= kNamersWord && !e.called_confirmed) {
      e.called_confirmed = true;
      e.called_by = who;
      journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + ": so I read, and now it is confirmed");
      to_say_.push_back(PendingSay{who, "", capitalized(a_kind(kind)) + ". So I read. Now I know it."});
    } else {
      journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + ": I know");
    }
    return;
  }
  if (word < kNamersWord) {
    journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + "; their word has not held before, so " +
                           (e.called.empty() ? std::string("I do not take the name from them") : "I keep calling it " + a_kind(e.called)));
    to_say_.push_back(PendingSay{who, "", "I will see for myself what it is."});
    return;
  }
  if (e.called_from == kNamedTold && e.called_by != who && e.called_by >= 0 && e.called_by < static_cast<EntityId>(mem_.entities.size()) &&
      mem_.entity(e.called_by).trust().word() > word) {
    journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + "; " + mem_.name_of(e.called_by) + " told me it is " + a_kind(e.called) +
                           ", and I trust their word more: I keep that");
    to_say_.push_back(PendingSay{who, "", capitalized(mem_.name_of(e.called_by)) + " told me it is " + a_kind(e.called) + "."});
    return;
  }
  std::string over;
  if (e.called_from == kNamedRead) over = " (I read it was " + a_kind(e.called) + ": their word stands over what I read)";
  else if (e.called_from == kNamedTold) over = " (it was " + a_kind(e.called) + " to me before)";
  else if (e.called_from == kNamedAdvised) over = " (my advisor took it for " + a_kind(e.called) + ": their word stands over that)";  // Quest 19
  else if (e.called_from == kNamedLike) over = " (by its look I took it for " + a_kind(e.called) + ")";
  const int from_before = e.called_from;
  e.called = kind;
  e.called_from = kNamedTold;
  e.called_by = who;
  e.called_share = 0.f;
  e.called_sites = 0;
  e.called_tried = e.called_confirmed = false;
  e.hand_told = false;  // 21 November: what her hand found was of the name before
  e.doubted = false;
  e.doubt_rival.clear();
  names_told_++;
  journal_.log(now_, name + " says " + tn + " is " + a_kind(kind) + ": I will call it " + mem_.name_of(thing) + over);
  to_say_.push_back(PendingSay{who, "", capitalized(a_kind(kind)) + ". I will remember that."});
  if (from_before == kNamedAdvised || from_before == kNamedLike) {  // Quest 19
    e.like_of = kNoEntity;
    if (from_before == kNamedAdvised) {
      names_overruled_++;
      e.carded = false;  // the card was about another kind
      e.ask_due = !kind_has_card(kind) && e.asked < kAskTries;
      e.asked_hand = -1;  // a new name to ask by
      credit_advisor("name", false);
    }
    unname_likes_of(thing);
  }
  judge_kind_by_lived(kind);  // what she has read of that kind before, against what she has lived of this thing
}

// "What is that?": the thing her eyes are on, by the name she has for it
// and where the name is from.
void Mind::say_what_it_is(EntityId who, const Observation& obs) {
  const std::string name = mem_.name_of(who);
  const EntityId thing = thing_meant(obs);
  if (thing == kNoEntity) {
    journal_.log(now_, name + " asks what something is, but I am not looking at a thing and none is near");
    to_say_.push_back(PendingSay{who, "", "I am not looking at a thing just now."});
    return;
  }
  const auto& e = mem_.tag(thing);
  std::string answer = name_source(e);
  if (!e.called.empty())
    for (const auto& n : mem_.kind_notes)
      if (!n.dropped && n.kind == e.called && n.key == "use") {
        const auto it = mem_.sources.find(n.site);
        if (it != mem_.sources.end() && it->second.set_aside) continue;
        answer += (n.site == kAdvisorSite ? " My advisor says " : " I read that ") + plural_of(e.called) + " " + note_words(n) + ".";
        break;
      }
  journal_.log(now_, name + " asks what " + mem_.name_of(thing) + " is: I say what I have");
  to_say_.push_back(PendingSay{who, "", answer});
}

// ------------------------------------------------ Tifa on the Quest 19
// Understanding things: her advisor (the user's design of 19 November 2026:
// "the model is just a voice suggestion piece to tifa's thought processes
// ... she comes to an object, and if connected to the llm, then shes asks
// it, what is this? what is it for? ... and waits and takes her time
// learning it"). mind.h has the rules; MIDWAY-QUEST-19.md the user's words.

namespace {

// A claim on a card, by its key: its word ("" if it has none), or its number.
std::string card_tag(const ReadItem& card, const char* key) {
  for (const auto& q : card.claims)
    if (q.key == key && !q.numeric) return q.tag;
  return "";
}
float card_num(const ReadItem& card, const char* key, float otherwise) {
  for (const auto& q : card.claims)
    if (q.key == key && q.numeric) return q.num;
  return otherwise;
}

// What a thing looks like to her eyes, whatever she calls it: how warm, how
// big, its colour and its shape ("a hot big silver box").
std::string look_of(const Memory& m, EntityId id) {
  const std::string shape = m.trait(id, "shape"), kind = m.trait(id, "kind");
  const std::string noun = shape == "box" ? "box" : shape == "round" ? "ball" : shape == "flat" ? "flat thing" : shape == "upright" ? "figure" : shape == "long" ? "long thing"
                           : (!kind.empty() && kind != "object") ? kind : "thing";
  std::string adj;
  const float temp = m.trait_num(id, "temperature", -1.f);
  if (temp >= 0.75f) adj += "hot ";
  else if (temp >= 0.f && temp <= 0.22f) adj += "cool ";
  const float size = m.trait_num(id, "size", -1.f);
  if (size >= 0.8f) adj += "big ";
  else if (size >= 0.f && size <= 0.25f) adj += "small ";
  const std::string color = m.trait(id, "color");
  if (!color.empty()) adj += color + " ";
  const std::string all = adj + noun;
  return (std::string("aeiou").find(all[0]) != std::string::npos ? "an " : "a ") + all;
}

// The kind of claim, in words.
std::string claim_words(const std::string& key) {
  if (key == "name") return "what things are";
  if (key == "touch") return "whether touching a thing hurts";
  if (key == "push") return "what a push does to a thing";
  return key;
}

}  // namespace

bool Mind::advisor_aside(const std::string& key) const {
  const auto it = mem_.advisor.find(key);
  return it != mem_.advisor.end() && it->second.set_aside;
}

// Her advisor's record, by the kind of claim. Not the site rule (caught out
// once, never believed again: a site cannot do deeds, and her advisor
// answers for everything she meets): a kind of claim that has failed
// kAdvisorTries times and more often than it held is set aside.
void Mind::credit_advisor(const std::string& key, bool right) {
  auto& r = mem_.advisor[key];
  r.read++;
  if (right) r.truths++;
  else r.falsehoods++;
  if (!r.set_aside && r.falsehoods >= kAdvisorTries && r.falsehoods > r.truths) {
    r.set_aside = true;
    journal_.log(now_, "my advisor has been wrong about " + claim_words(key) + " more often than right (" + std::to_string(r.falsehoods) + " times wrong, " +
                           std::to_string(r.truths) + " right): I no longer go by its word on that");
  }
}

std::string Mind::source_says(const std::string& site) const { return site == kAdvisorSite ? std::string("my advisor told me") : "I read on " + site; }

bool Mind::kind_has_card(const std::string& kind) const {
  if (kind.empty()) return false;
  for (const auto& n : mem_.kind_notes)
    if (n.kind == kind && n.site == kAdvisorSite) return true;
  for (const auto& r : mem_.readings)
    if (r.kind == kind && r.site == kAdvisorSite) return true;
  return false;
}

// Understood: her advisor answered about it, or she calls it by a name her
// advisor has said something of (one card serves the kind). A name taken by
// its look is a guess: it gives her something to expect of the thing at
// once, and at a close look she still asks what the thing is.
bool Mind::understood(const EntityRecord& e) const { return e.carded || (e.called_from != kNamedLike && kind_has_card(e.called)); }

int Mind::mundane() const {
  int n = 0;
  for (const auto& e : mem_.entities) n += !e.person && e.seen > 0 && e.ask_due && !understood(e) ? 1 : 0;
  return n;
}

// The thing most like this one that has a card and a name, alike enough to
// be the same kind to her (as alike as a thing must be to be "noted for
// later" beside one she has looked at: Quest 11).
EntityId Mind::alike_understood(const EntityRecord& e) const {
  const QualitySet mine = e.stable();
  EntityId best = kNoEntity;
  float best_sim = alike_needed();
  for (const auto& o : mem_.entities) {
    if (o.id == e.id || o.person || o.seen == 0 || o.id == mem_.dock || !o.carded || o.called.empty()) continue;
    const float sim = set_similarity(mem_.qs, mine, o.stable());
    if (sim >= best_sim) {
      best_sim = sim;
      best = o.id;
    }
  }
  return best;
}

// One card serves the kind (the user: "general intimate data that only
// needs one copy to be used by all similar types"): a thing in clear view
// that she has no name for, and that looks like one she has a card for, is
// taken for the same. By its look only: the weakest of her names. A name
// she let go is not taken again this way, and a thing she has asked about
// waits for its own answer.
void Mind::know_by_look() {
  for (const auto& v : visible_) {
    if (!v.clear || v.id == mem_.dock) continue;
    auto& e = mem_.tag(v.id);
    if (e.person || !e.called.empty() || !e.called_was.empty() || e.carded || asked_out(v.id)) continue;
    if (mem_.trait(v.id, "kind") == "dock" || stairs_go(v.id) != 0) continue;
    const EntityId like = alike_understood(e);
    if (like == kNoEntity) continue;
    const std::string was = mem_.name_of(v.id), kind = mem_.tag(like).called;
    e.called = kind;
    e.called_from = kNamedLike;
    e.called_by = kNoEntity;
    e.called_share = 0.f;
    e.called_sites = 0;
    e.called_tried = e.called_confirmed = false;
    e.like_of = like;
    e.ask_due = false;
    names_by_look_++;
    mem_.kinds_stale = true;
    journal_.log(now_, was + " looks like " + mem_.name_of(like) + ": I take it for " + a_kind(kind) + " too (by its look: not asked about, read or tried)");
    judge_kind_by_lived(kind);  // what she has lived of this one, against what she has of the kind
  }
}

void Mind::unname_likes_of(EntityId thing) {
  std::vector<std::string> gone;
  for (auto& o : mem_.entities) {
    if (o.like_of != thing || o.called_from != kNamedLike) continue;
    gone.push_back(mem_.name_of(o.id));
    o.called.clear();
    o.called_from = kNamedNot;
    o.called_by = kNoEntity;
    o.called_tried = o.called_confirmed = false;
    o.like_of = kNoEntity;
    o.ask_due = looked_at(o) && o.asked < kAskTries;
  }
  if (gone.empty()) return;
  mem_.kinds_stale = true;
  journal_.log(now_, "what I took for the same by its look (" + join_words(gone) + ") has no name from that any more");
}

// The question in her own words, steadiest first: where she is, what she
// is doing and what her body can do (as her body tells it: one that feels
// a push says so), what she knows of the thing, and what she asks.
void Mind::build_question(const Observation& obs, const EntityRecord& e, Intent& out, bool from_memory) const {
  (void)obs;
  out.ask_area = "I am in " + place_name(place_) + ", on " + floor_words(floor_) + ".";
  std::string can = "I can walk, see, hear and talk. I can touch a thing";
  if (feels_touch()) can += ", push it and feel how hard it is to move";
  can += ", and feel how warm it is from close by. I cannot grasp, lift or carry anything.";
  out.ask_working = std::string("I am ") + (has_goal_ ? intent_phrase(goal_, true) : std::string("looking around")) + ". " + can;
  std::string focus = "To my eyes the thing in front of me is " + look_of(mem_, e.id) + ". ";
  // (Quest 23: asked about awake from what she remembers of it: it is not in front of her, and she says where she saw it.)
  if (from_memory) focus = "The thing I am asking about is not in front of me now: I remember it. To my eyes it was " + look_of(mem_, e.id) + ". I saw it in " + place_name(e.last_place) + ". ";
  // (A name taken by its look is a guess of her own: she does not tell it,
  // so that her advisor's answer is a second look and not an echo.)
  if (e.called.empty() || e.called_from == kNamedLike) focus += "I have no name for it. ";
  else focus += name_source(e) + " ";
  if (e.hurt_count > 0) focus += "It hurt me when I touched it. ";
  else if (e.touched > 0) focus += "I have touched it, and it was fine. ";
  else focus += "I have not touched it. ";
  if (e.pushed > 0 && e.did != kDidNotKnown) focus += std::string("When I pushed it, it ") + did_words(e.did) + ". ";
  if (e.moves > 0) focus += "I have seen it somewhere else before. ";
  while (!focus.empty() && focus.back() == ' ') focus.pop_back();
  out.ask_focus = focus;
  if (e.called.empty() || e.called_from == kNamedLike)
    out.ask_question = "What is this thing? What is it for? What does a push do to it, and does touching it hurt? Can I use it, with what my body can do? Do I need it for what I am doing?";
  else
    out.ask_question = "It is called " + a_kind(e.called) + ". Does what I know of it fit " + a_kind(e.called) + "? What are " + plural_of(e.called) +
                       " for? What does a push do to one, and does touching one hurt? Can I use it, with what my body can do? Do I need it for what I am doing?";
}

// The thing her eyes are on, close and clear (as for a picture of it: never
// a person, her dock or stairs). Her own memory first: a thing she
// understands is not asked about. Otherwise she asks, once a thing at a
// time; with her advisor out of reach or busy with another question the
// thing is mundane to her for now: known only by its look, to be asked
// about another time. At a thing she found interesting she takes her time.
void Mind::consider_ask(const Observation& obs) {
  ask_out_ = Intent{};
  // Which thing: the one her eyes were on, if it is close and clear and one
  // to ask about; else the nearest such thing (eyes that see all round, and
  // a thing within reach from the first: the question comes before her
  // hand).
  auto to_ask = [&](const Visible& v) {
    if (!v.clear || v.distance > kCloseLookRange || v.id == mem_.dock) return false;
    const auto& x = mem_.tag(v.id);
    if (x.person || mem_.trait(v.id, "kind") == "dock" || stairs_go(v.id) != 0) return false;
    if (understood(x)) return false;
    if (asked_out(v.id)) return false;  // asked: the answer is on its way
    if (x.asked >= kAskTries) return false;
    // Asked before and answered: again only with something new from her hand.
    if (x.asked > 0 && x.asked_hand >= 0 && x.touched + x.pushed + x.hurt_count <= x.asked_hand) return false;
    return true;
  };
  const Visible* v = nullptr;
  if (prev_intent_.looks && prev_intent_.look_at != kNoEntity)
    if (const Visible* pv = visible_of(prev_intent_.look_at))
      if (to_ask(*pv)) v = pv;
  if (v == nullptr)
    for (const auto& c : visible_)
      if (to_ask(c) && (v == nullptr || c.distance < v->distance)) v = &c;
  // What she understands now (by a card for its name come since, or her
  // advisor's word for another of its kind) is mundane no more, and not one
  // to go back to.
  for (const auto& c : visible_) {
    if (!c.clear || c.distance > kCloseLookRange) continue;
    auto& x = mem_.tag(c.id);
    if (x.person || (!x.ask_due && to_understand_.count(c.id) == 0)) continue;
    if (understood(x) || x.asked >= kAskTries) {
      x.ask_due = false;
      to_understand_.erase(c.id);
    }
  }
  // A way back to a mundane thing that has taken too long: let be for now.
  for (auto it = to_understand_.begin(); it != to_understand_.end();) {
    const auto since = back_since_.find(*it);
    if (since != back_since_.end() && clock_ - since->second > kBackTicks) {
      journal_.log(now_, "I did not get to " + mem_.name_of(*it) + " to ask about it: it stays mundane to me for now");
      it = to_understand_.erase(it);
    } else {
      ++it;
    }
  }
  if (v == nullptr) return;
  const EntityId id = v->id;
  auto& e = mem_.tag(id);
  const bool by_look = e.called_from == kNamedLike;  // a guess of hers: asked about as a thing with no name, and she does not wait for the answer
  if ((e.called.empty() || by_look) && advisor_aside("name")) return;  // she no longer asks it what things are
  const std::string name = mem_.name_of(id);
  // She takes her time at a thing she found interesting (where she knows
  // rooms; elsewhere every new thing is one she goes to), not at one she
  // takes for something by its look.
  const auto found = interest_.find(id);
  const bool interesting = !rooms_mode_ || (found != interest_.end() && (found->second == kInteresting || found->second == kWhim));
  // (A thing her eyes named by its look, of a kind she has no card for, she
  // knows nothing of yet: she takes her time at it as at one with no name.)
  // (Quest 23: with a lane she never waits at a thing.)
  const bool takes_time = !lane_on() && interesting && !(by_look && kind_has_card(e.called)) && linger_ticks_ > 0;
  auto patience = [&]() {
    const float tired = affect_.tired > 0.f ? 0.5f : 1.f;
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(linger_ticks_) * (0.8f + 0.4f * feel_like_more()) * tired)));
  };
  // Her advisor answers one question at a time. A question out about a
  // guess of hers (a thing she takes for something by its look) gives way
  // to one about a thing she has nothing on: that one first.
  if (advisor_on_ && ask_now_.thing != kNoEntity && ask_now_.by_look && !by_look) {
    auto& o = mem_.tag(ask_now_.thing);
    journal_.log(now_, "my question about " + mem_.name_of(o.id) + " can wait (I have my guess by its look): " + name + " first");
    o.asked = std::max(0, o.asked - 1);
    o.asked_as.clear();
    o.asked_hand = -1;
    ask_now_ = AskUnderWay{};
    asks_put_off_++;
  }
  // (Quest 23: with a lane, busy is a lane with no room left; a thing that
  // finds none is mundane for now, and asked about from memory when the lane
  // is empty: ask_from_memory.)
  if (!advisor_on_ || (lane_on() ? !lane_has_room() : asking_now())) {
    // Out of reach, or busy with another question of hers: mundane for now
    // (a thing she takes for something by its look is not: she has that to
    // go by). Out of reach, she goes on as ever. Busy, at a thing she takes
    // her time at, she stays for her turn to ask, as long as her patience
    // lasts; else she asks as soon as it is free, if her eyes are still on
    // the thing.
    if (by_look) return;
    if (lane_on() && advisor_on_ && !e.ask_due) {
      lane_was_full_++;
      journal_.log(now_, "my advisor has " + (asks_out_.size() == 1 ? std::string("a question") : std::to_string(asks_out_.size()) + " questions") + " of mine already: " + name +
                             " stays mundane to me for now, and I will ask from memory when it has time");
    }
    e.ask_due = true;
    if (!advisor_on_) {
      to_understand_.erase(id);
      if (mundane_said_.insert(id).second)
        journal_.log(now_, "I cannot ask my advisor about " + name + " now (it is out of reach): it stays mundane to me for now, known only by its look");
    } else if (takes_time && linger_thing_ == kNoEntity) {
      linger_thing_ = id;
      linger_from_ = clock_;
      linger_held_ = false;
      linger_to_ask_ = true;
      linger_for_ = patience();
    }
    return;
  }
  // Her picture first (19 November: her advisor sees). The question carries
  // the picture her eyes kept of the thing: with none yet, it waits for it,
  // kPictureWait ticks at most (her eyes keep none with a person in the
  // frame), and she stays with the thing meanwhile as when she waits to ask.
  if (advisor_sees_ && e.picture.empty() && e.asked == 0) {
    const auto held = picture_wait_.find(id);
    if (held == picture_wait_.end()) {
      picture_wait_[id] = clock_;
      picture_waits_++;
    }
    if (clock_ - picture_wait_[id] < kPictureWait) {
      if (takes_time && linger_thing_ == kNoEntity) {
        linger_thing_ = id;
        linger_from_ = clock_;
        linger_held_ = false;
        linger_to_ask_ = true;
        linger_picture_ = true;
        linger_for_ = patience();
      }
      return;
    }
  }
  picture_wait_.erase(id);
  Intent q;
  build_question(obs, e, q);
  q.ask = "ask-" + std::to_string(id) + "-" + std::to_string(e.asked + 1);
  q.ask_x = v->x;
  q.ask_y = v->y;
  q.ask_kind = by_look ? std::string() : e.called;
  q.ask_picture = e.picture;
  ask_out_ = q;
  const bool hand_new = e.asked > 0 && e.asked_hand >= 0;  // asked before and answered: her hand has found something since
  e.asked++;
  e.asked_as = q.ask;
  e.asked_at = clock_;
  e.asked_hand = e.touched + e.pushed + e.hurt_count;
  e.ask_due = false;
  note_asked(id, q.ask, by_look);
  asks_++;
  to_understand_.erase(id);
  const bool again = e.asked > 1;
  if (by_look) {
    journal_.log(now_, "I take " + name + " for " + a_kind(e.called) + " by its look: I ask my advisor what it is");
  } else if (e.called.empty()) {
    journal_.log(now_, "what is " + name + "? I ask my advisor" + (again ? (hand_new ? " once more, with what my hand found" : " once more") : "") +
                           ": what it is, what it is for, whether I can use it and whether I need it");
    remark("What is this? I am asking my advisor.");
  } else {
    journal_.log(now_, "I call " + name + " " + a_kind(e.called) + ": I ask my advisor what " + plural_of(e.called) + " are for and what they do, and whether what I know of it fits");
  }
  if (takes_time) {
    if (linger_thing_ != id) {  // (waiting here already for her turn to ask: her patience runs from when she came)
      linger_thing_ = id;
      linger_from_ = clock_;
      linger_held_ = false;
      linger_for_ = patience();
    }
    linger_to_ask_ = false;
    linger_picture_ = false;
  } else if (linger_thing_ != kNoEntity && linger_to_ask_) {
    end_linger();
  }
}

// A question out longer than she gives one: unanswered. The thing is
// mundane to her until she can ask again (twice at most).
void Mind::tend_ask() {
  // Quest 23: of a lane's questions the oldest is the one her advisor is at:
  // only it can run out of time, from when its turn came.
  if (!asks_out_.empty() && clock_ - std::max(lane_front_at_, asks_out_.front().at) > ask_wait_ticks_) {
    const AskUnderWay gone = asks_out_.front();
    asks_out_.erase(asks_out_.begin());
    lane_front_at_ = clock_;
    ask_unanswered(gone);
  }
  if (ask_now_.thing == kNoEntity || clock_ - ask_now_.at <= ask_wait_ticks_) return;
  const AskUnderWay gone = ask_now_;
  ask_now_ = AskUnderWay{};
  ask_unanswered(gone);
}

void Mind::ask_unanswered(const AskUnderWay& ask) {
  auto& e = mem_.tag(ask.thing);
  e.ask_due = e.asked < kAskTries;
  e.asked_hand = -1;  // no answer: she may ask the same again
  asks_unanswered_++;
  journal_.log(now_, "my advisor has not answered about " + mem_.name_of(e.id) +
                         (e.ask_due ? ": it stays mundane to me for now, known only by its look" : ": I have asked twice, and let it be"));
  if (linger_thing_ == ask.thing) end_linger();
  if (lane_on()) say_name_ = mem_.name_of(e.id);  // Quest 23: she names the thing
  say_where_it_stands(e.id);
  say_name_.clear();
}

// Quest 23. A question about it is out: the one out, or one of the lane's.
bool Mind::asked_out(EntityId id) const {
  if (ask_now_.thing == id) return id != kNoEntity;
  for (const auto& a : asks_out_)
    if (a.thing == id) return true;
  return false;
}

// A question has gone out. With no lane it is the one out; with a lane it
// goes to the lane's end, behind the questions out before it.
void Mind::note_asked(EntityId id, const std::string& handle, bool by_look) {
  AskUnderWay a;
  a.thing = id;
  a.handle = handle;
  a.at = clock_;
  a.by_look = by_look;
  if (!lane_on()) {
    ask_now_ = a;
    return;
  }
  if (asks_out_.empty()) lane_front_at_ = clock_;
  else asks_queued_++;
  asks_out_.push_back(a);
  lane_most_ = std::max(lane_most_, static_cast<int>(asks_out_.size()));
}

// Quest 23: awake, her advisor in reach, its lane empty and nothing before
// her eyes to ask about: the mundane thing she saw last is asked about from
// what she remembers of it (her look of it, what her hand found, where she
// saw it, and its picture when her eyes kept one), while she goes on with
// what she is doing. One at a time: the thing she comes to next waits behind
// one such question at most. (Asleep since Quest 19: ask_in_sleep.)
bool Mind::ask_from_memory(const Observation& obs) {
  if (!lane_on() || !advisor_on_ || asking_now() || !ask_out_.ask.empty()) return false;
  for (const auto& w : picture_wait_)
    if (clock_ - w.second < kPictureWait) return false;  // a question about the thing before her eyes is held for its picture: it goes first
  EntityId best = kNoEntity;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0 || !e.ask_due || e.asked >= kAskTries || understood(e)) continue;
    if (e.id == mem_.dock || stairs_go(e.id) != 0) continue;
    if (e.asked > 0 && e.asked_hand >= 0 && e.touched + e.pushed + e.hurt_count <= e.asked_hand) continue;  // nothing new to tell
    if (e.called.empty() && advisor_aside("name")) continue;
    if (e.picture.empty() && floor_of_x(e.lx) != floor_) continue;  // (the body needs its picture's handle to know which thing of another floor is meant)
    if (best == kNoEntity || e.last_seen > mem_.tag(best).last_seen) best = e.id;
  }
  if (best == kNoEntity) return false;
  auto& e = mem_.tag(best);
  const bool by_look = e.called_from == kNamedLike;
  Intent q;
  build_question(obs, e, q, true);
  q.ask = "ask-" + std::to_string(best) + "-" + std::to_string(e.asked + 1);
  q.ask_x = e.lx;
  q.ask_y = e.ly;
  q.ask_kind = by_look ? std::string() : e.called;
  q.ask_picture = e.picture;
  ask_out_ = q;
  e.asked++;
  e.asked_as = q.ask;
  e.asked_at = clock_;
  e.asked_hand = e.touched + e.pushed + e.hurt_count;
  e.ask_due = false;
  note_asked(best, q.ask, by_look);
  asks_++;
  asks_from_memory_++;
  journal_.log(now_, "while I go on, I ask my advisor about " + mem_.name_of(best) + ", which I know only by its look: from what I remember of it");
  return true;
}

void Mind::take_cards(const Observation& obs) {
  for (const auto& item : obs.read)
    if (!item.asked.empty()) take_card(item);
}

// Her advisor's answer: a card. The name it takes the thing for is its
// word, less than a name read ("I think it is a kettle"); a name she has
// stands over it. What it says of the kind is filed as a page's word is:
// possible truths, a warning speaking quietly before she has touched the
// thing, nothing reassuring her about harm, a push's word standing in for
// a guess. What she has lived of the thing settles what it can at once.
void Mind::take_card(const ReadItem& card) {
  EntityId id = kNoEntity;
  if (ask_now_.thing != kNoEntity && ask_now_.handle == card.asked) id = ask_now_.thing;
  for (const auto& a : asks_out_)  // Quest 23: one of the lane's
    if (id == kNoEntity && a.handle == card.asked) id = a.thing;
  for (const auto& x : mem_.entities)
    if (id == kNoEntity && !x.person && !x.asked_as.empty() && x.asked_as == card.asked) id = x.id;
  if (id == kNoEntity) return;  // an answer to a question she does not have
  if (ask_now_.thing == id && ask_now_.handle == card.asked) ask_now_ = AskUnderWay{};
  for (size_t k = 0; k < asks_out_.size(); ++k) {
    if (asks_out_[k].handle != card.asked) continue;
    if (k == 0) lane_front_at_ = clock_;  // the next one's turn has come
    asks_out_.erase(asks_out_.begin() + static_cast<std::ptrdiff_t>(k));
    break;
  }
  if (linger_thing_ == id) {
    if (linger_held_) waits_answered_++;
    end_linger();
  }
  auto& e = mem_.tag(id);
  if (e.carded) return;  // answered already
  cards_++;
  mem_.sources[kAdvisorSite].read++;
  const std::string was = mem_.name_of(id);
  // Quest 23 ("Name the thing"): what she says of it when this question ends names it, by the name she had for it until now.
  struct NameSaid {
    std::string& name;
    ~NameSaid() { name.clear(); }
  } name_said{say_name_};
  if (lane_on()) say_name_ = was;
  const float sure = card_num(card, "sure", 1.f);
  const bool fits = card_tag(card, "fits") != "no";
  const std::string pct = fmt("%.0f%% sure", static_cast<double>(sure) * 100.0);
  if (card.kind.empty() || sure < kCardSure - 1e-6f) {
    e.ask_due = e.called.empty() && e.asked < kAskTries;
    journal_.log(now_, "my advisor cannot say what " + was + " is" + (card.kind.empty() ? std::string() : " (" + a_kind(card.kind) + ", it thinks, " + pct + ": not enough to go by)") +
                           (e.called.empty() ? ": it stays mundane to me, known only by its look" : ": I keep what I call it"));
    say_where_it_stands(id);
    return;
  }
  const std::string kind = card.kind;
  if (!e.called.empty() && e.called_from != kNamedLike && strict_ && e.doubted && !e.doubt_rival.empty() && kind == e.doubt_rival && fits && !advisor_aside("name")) {
    // 21 November: a doubted name, and her advisor gives the study's name: that takes its place.
    overrule_doubted(id, "my advisor takes " + was + " for " + a_kind(kind) + " (" + pct + "), as the study of my picture did", kNamedAdvised);
    e.advised_as = kind;
  } else if (!e.called.empty() && e.called_from != kNamedLike) {
    // She has a name for it already: it stands over her advisor's.
    if (kind != e.called) {
      if (!advisor_aside("name")) e.advised_as = kind;  // its voice on what this is, for when another source says the same
      journal_.log(now_, "my advisor takes " + was + " for " + a_kind(kind) + " (" + pct + "); I call it " + a_kind(e.called) + ", and that stands over its word");
      say_where_it_stands(id);
      return;
    }
    if (!fits) {
      cards_unfit_++;
      e.advised_as.clear();  // the name, it says, but what she knows of the thing does not fit it: no voice for the name
      const bool again = e.called_from == kNamedRead && !name_stands(e) && !e.picture.empty() && e.studied < kStudyTries;
      if (again) e.study_due = true;
      journal_.log(now_, "my advisor says what I know of " + was + " does not fit " + a_kind(kind) + (again ? ": the name is only read, so I will study its picture once more" : ": I note it"));
      say_where_it_stands(id);
      return;
    }
    if (!advisor_aside("name")) e.advised_as = kind;  // the name she read or was told, and her advisor gives it too
    if (strict_ && e.doubted) hold_doubted(id, "my advisor gives " + a_kind(kind) + " again");  // 21 November
  } else {
    if (advisor_aside("name")) {
      journal_.log(now_, "my advisor takes " + was + " for " + a_kind(kind) + ", but it has been wrong about what things are more often than right: I take no name from it");
      say_where_it_stands(id);
      return;
    }
    const bool had_look = e.called_from == kNamedLike, same_by_look = e.called == kind;
    if (had_look) (same_by_look ? looks_agreed_ : looks_overruled_)++;
    // 19 November: her eyes' matcher looked at her picture of it too. The
    // same name from both: the name stands, and it counts for her advisor.
    const bool eyes = !e.looked_as.empty(), eyes_same = eyes && e.looked_as == kind;
    if (eyes) (eyes_same ? eyes_agreed_ : eyes_differed_)++;
    const std::string took = e.called;
    e.called = kind;
    e.called_from = kNamedAdvised;
    e.called_by = kNoEntity;
    e.called_share = 0.f;
    e.called_sites = 0;
    e.called_tried = false;
    e.called_confirmed = eyes_same;
    e.hand_told = e.advisor_wrong = e.doubted = false;  // 21 November: a new name, and what her hand finds is tried on it afresh
    e.doubt_rival.clear();
    e.like_of = kNoEntity;
    e.advised_as = kind;
    names_advised_++;
    mem_.kinds_stale = true;
    const std::string by_eyes = eyes_same ? ", as my eyes did by its look" : eyes ? ", not " + a_kind(e.looked_as) + " as my eyes took it for by its look" : std::string();
    journal_.log(now_, "my advisor takes " + was + " for " + a_kind(kind) + " (" + pct + ")" +
                           (eyes ? by_eyes : same_by_look ? ", as I did by its look" : had_look ? ", not " + a_kind(took) + " as I took it for by its look" : "") + ": I will call it " +
                           mem_.name_of(id) +
                           (eyes_same ? ". My advisor and my eyes agree, so the name stands" : ". That is its word: I think so, not tried or confirmed"));
    if (eyes_same) credit_advisor("name", true);
  }
  // What it says of the kind, filed by the kind as a page's word is.
  ReadItem page;
  page.site = kAdvisorSite;
  page.kind = kind;
  page.says = advisor_aside("touch") ? std::string() : card.says;
  page.text = card.text.empty() ? std::string("my advisor's word") : card.text;
  for (const auto& q : card.claims) {
    if (q.numeric || (q.key != "push" && q.key != "use" && q.key != "belongs" && q.key != "is" && q.key != "can")) continue;
    if (q.key == "push" && advisor_aside("push")) continue;
    page.claims.push_back(q);
  }
  file_kind_page(page);
  e.carded = true;
  e.ask_due = false;
  has_cards_ = true;
  // What it says of her question: whether she can use it, and whether she
  // needs it. A suggestion, noted: nothing she does yet uses a thing.
  const std::string can = card_tag(card, "can"), need = card_tag(card, "need");
  if (!can.empty() || !need.empty())
    journal_.log(now_, "my advisor on " + mem_.name_of(id) + ": " + (can == "push" ? "I can put it to use by pushing it" : can.empty() ? "it does not say whether I can use it" : "there is nothing I can use it for with what my body can do") +
                           "; " + (need == "yes" ? "it thinks I need it for what I am doing: a suggestion, mine to weigh" : "I do not need it for what I am doing"));
  judge_kind_by_lived(kind);  // what she has lived of the things she calls that, against what it said
  say_where_it_stands(id);    // (what her advisor says such things are for is in her journal, and hers to tell whoever asks)
}

void Mind::end_linger() {
  linger_thing_ = kNoEntity;
  linger_held_ = false;
  linger_to_ask_ = false;
  linger_picture_ = false;
}

// Waiting at a thing for her advisor's answer. What takes her from it:
// someone to help, a request, someone to find, a danger (a retreat), her
// battery, anything unexpected: every option that is not an ordinary one
// of her own curiosity. Her patience is linger_ticks, longer the more she
// feels like more, shorter when tired; then on with it, and the answer
// reaches her when it comes.
bool Mind::holds_for_answer(const Observation& obs, const std::vector<Candidate>& cands, Intent& out) {
  const EntityId id = linger_thing_;
  if (id == kNoEntity) return false;
  // Waiting for her turn to ask: her advisor is busy with another question
  // of hers. Once it is free she asks (consider_ask, this tick or the next).
  const bool for_turn = linger_to_ask_ && ask_now_.thing != id;
  if (ask_now_.thing != id && !for_turn) {  // answered, or given up on
    end_linger();
    return false;
  }
  if (for_turn && (!advisor_on_ || understood(mem_.tag(id)))) {  // out of reach now, or understood meanwhile (another of its name got a card)
    end_linger();
    return false;
  }
  const auto& e = mem_.tag(id);
  const Visible* v = visible_of(id);
  const std::string name = mem_.name_of(id);
  if (clock_ - linger_from_ >= linger_for_) {
    if (linger_held_)
      journal_.log(now_, for_turn ? "I have waited long enough to ask my advisor about " + name + ": on with it. It stays mundane to me for now"
                                  : "I have waited long enough for my advisor's word on " + name + ": on with it. The answer will reach me when it comes");
    end_linger();
    return false;
  }
  if (!v && dist(obs.x, obs.y, e.lx, e.ly) > kCloseLookRange + 1.f) {  // taken away from it
    end_linger();
    return false;
  }
  if (!cands.empty()) {
    const Candidate& c = cands.front();
    const Act a = c.intent.act;
    const bool person = c.intent.target != kNoEntity && c.intent.target < static_cast<EntityId>(mem_.entities.size()) && mem_.tag(c.intent.target).person;
    const bool ordinary = (a == Act::Wait || a == Act::Explore || a == Act::Approach || a == Act::ApproachCautiously || a == Act::Touch || a == Act::TouchCarefully ||
                           a == Act::Push || a == Act::LookUp) &&
                          !c.helps && !c.go_and_see && c.kind != kRequest && c.kind != kFind && (!person || c.kind == kNearFriend);
    // (Someone in serious need she could go to comes first wherever that
    // option stands in the vote: courage may yet carry it.)
    const Candidate* first = ordinary ? nullptr : &c;
    for (const auto& o : cands)
      if (first == nullptr && o.helps) first = &o;
    if (first != nullptr) {
      journal_.log(now_, "I leave waiting for my advisor's word on " + name + ": " + intent_phrase(first->intent, false) + " comes first");
      end_linger();
      return false;
    }
    if (!wait_first_ && c.intent.target == id) return false;  // her hand goes to it while the question is out
  }
  if (!linger_held_) {
    linger_held_ = true;
    waits_++;
    journal_.log(now_, for_turn ? (linger_picture_ && ask_now_.thing == kNoEntity ? "I keep my eyes on " + name + " for a picture of it before I ask my advisor"
                                                                                   : "my advisor is busy with another question of mine: I stay with " + name + " until I can ask about it")
                                : "I stay with " + name + " while my advisor answers");
  }
  waited_ticks_++;
  out = Intent{};
  out.act = Act::Wait;
  out.target = id;
  out.tx = v ? v->x : e.lx;
  out.ty = v ? v->y : e.ly;
  return true;
}

// Nothing interesting is left in this room, her advisor is in reach and
// free: a thing here that is mundane to her (the user: "if the things all
// around she seems to know about pick a mundane object ... go back over to
// it if she can and notice the current state and ask"), the nearest.
bool Mind::back_to_mundane(const Room& r) {
  if (lane_on()) return false;  // Quest 23: with a lane she asks about it from memory (ask_from_memory), and makes no way back only to ask
  if (!advisor_on_ || asking_now()) return false;
  const float avoid_th = virtues_.avoid_threshold();
  const EntityRecord* pick = nullptr;
  float pd = 1e9f;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0 || e.last_place != r.place || !e.ask_due || e.asked >= kAskTries || understood(e)) continue;
    if (e.id == mem_.dock || stairs_go(e.id) != 0) continue;
    if (e.asked > 0 && e.asked_hand >= 0 && e.touched + e.pushed + e.hurt_count <= e.asked_hand) continue;  // nothing new to tell
    if (e.specific_fear > avoid_th || leaving_be(e.id) || gone_.count(e.id) || to_understand_.count(e.id)) continue;
    if (e.called.empty() && advisor_aside("name")) continue;
    const auto tries = back_tries_.find(e.id);
    if (tries != back_tries_.end() && tries->second >= 2) continue;  // set out for it twice: let be
    const float d = has_last_pos_ ? dist(last_x_, last_y_, e.lx, e.ly) : 0.f;
    if (!pick || d < pd) {
      pick = &e;
      pd = d;
    }
  }
  if (!pick) return false;
  to_understand_.insert(pick->id);
  back_since_[pick->id] = clock_;
  back_tries_[pick->id]++;
  went_to_ask_++;
  journal_.log(now_, "what is interesting in " + place_name(r.place) + " I have looked at: back to " + mem_.name_of(pick->id) +
                         ", which I know only by its look, to ask my advisor about it");
  return true;
}

// Asleep on the dock with her advisor in reach: the newest thing that is
// mundane to her, asked about from memory, one at a time; the question
// rides on what her sleep does anyway. A thing on another floor needs its
// picture's handle for the body to know which thing is meant. Since 22
// November not while the articles of the names she handed over are out
// (reading_first: the user's "Articles first asleep").
Intent Mind::ask_in_sleep(const Observation& obs, Intent in) {
  if (!advisor_on_ || asking_now() || sleep_ticks_ < kStudyAfter) return in;
  if (reading_first()) return in;  // 21 November, late evening: the articles of her names first
  EntityId best = kNoEntity;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0 || !e.ask_due || e.asked >= kAskTries || understood(e)) continue;
    if (e.id == mem_.dock || stairs_go(e.id) != 0) continue;
    if (e.asked > 0 && e.asked_hand >= 0 && e.touched + e.pushed + e.hurt_count <= e.asked_hand) continue;  // nothing new to tell
    if (e.called.empty() && advisor_aside("name")) continue;
    if (e.picture.empty() && floor_of_x(e.lx) != floor_) continue;
    if (best == kNoEntity || e.last_seen > mem_.tag(best).last_seen) best = e.id;
  }
  if (best == kNoEntity) return in;
  auto& e = mem_.tag(best);
  build_question(obs, e, in);
  in.ask = "ask-" + std::to_string(best) + "-" + std::to_string(e.asked + 1);
  in.ask_x = e.lx;
  in.ask_y = e.ly;
  in.ask_kind = e.called;
  in.ask_picture = e.picture;
  e.asked++;
  e.asked_as = in.ask;
  e.asked_at = clock_;
  e.asked_hand = e.touched + e.pushed + e.hurt_count;
  e.ask_due = false;
  note_asked(best, in.ask, false);
  asks_++;
  journal_.log(now_, "asleep, I ask my advisor about " + mem_.name_of(best) + ", which I know only by its look");
  return in;
}

// Said aloud of her own accord, to whoever is nearest within hearing, about
// what she is learning: never more often than every kRemarkEvery ticks, and
// nothing with nobody there to hear it (her journal has it either way).
bool Mind::remark(const std::string& text) {
  if (clock_ - remarked_at_ < kRemarkEvery) return false;
  // Whoever is nearest within hearing: in view, or seen there a moment ago
  // (she need not be looking at someone for them to hear her).
  EntityId who = kNoEntity;
  float wd = kHearRange;
  for (const auto& v : visible_)
    if (mem_.tag(v.id).person && v.distance <= wd) {
      wd = v.distance;
      who = v.id;
    }
  if (who == kNoEntity && has_last_pos_)
    for (const auto& e : mem_.entities) {
      if (!e.person || e.seen == 0 || now_ - e.last_seen > kRemarkEvery || e.last_place != place_) continue;
      const float d = dist(last_x_, last_y_, e.lx, e.ly);
      if (d <= wd) {
        wd = d;
        who = e.id;
      }
    }
  if (who == kNoEntity) return false;
  remarked_at_ = clock_;
  to_say_.push_back(PendingSay{who, "", text});
  return true;
}

// Two sources agree on the name she calls a thing by (the user, 19
// November: her advisor's name "confirmed by google searching the picture
// during sleep to see if they converge, then she can be pretty confident").
// The sources: her advisor's card, the study of her picture, a person, and
// her own hand (something said of the kind came true on this thing). A
// name confirmed has two of them by what confirmed means; a name tried has
// its source and her hand; a name read or told that her advisor's card
// gave too has that source and her advisor. A name taken by its look is a
// guess of her own from a card she already has: no second source.
//
// 21 November (the user's choices after her runs with q31 and q31b): her
// hand counts only for what tells kinds apart (hand_counts), and a name
// with a source against it since it stood (doubted) has no two sources
// until the next one settles it.
bool Mind::two_agree(const EntityRecord& e) const {
  if (e.called.empty() || e.called_from == kNamedNot || e.called_from == kNamedLike) return false;
  if (strict_ && e.doubted) return false;
  if (e.called_confirmed || (strict_ ? hand_counts(e) : e.called_tried)) return true;
  if (!e.looked_as.empty() && e.looked_as == e.called) return true;  // her eyes' matcher gave the name she read, was told or was advised
  return e.called_from != kNamedAdvised && !e.advised_as.empty() && e.advised_as == e.called;
}

// A name that stood, and a source against it (21 November, the user: "Keep
// it, but doubtful"): she keeps the name, says no more that she understands
// it, and waits for the next source. A study, another night, is one: her
// picture is sent again if it has not been twice.
void Mind::doubt_name(EntityId id, const std::string& rival, const std::string& why, EntityId by) {
  auto& e = mem_.tag(id);
  if (e.called.empty()) return;
  if (!e.doubted) names_doubted_++;
  if (!e.doubted || by != kNoEntity) e.doubted_by = person_nos_hold_ ? by : kNoEntity;  // q45h
  e.doubted = true;
  if (!rival.empty()) e.doubt_rival = rival;
  const bool again = !e.picture.empty() && e.studied < kStudyTries;
  if (again) e.study_due = true;
  journal_.log(now_, why + ": I keep calling it " + a_kind(e.called) + ", but I am not sure of it now; the next to say settles it" +
                         (again ? " (my picture of it will be studied again)" : ""));
}

// The next source gave the same name: the doubt is over and the name stands again.
void Mind::hold_doubted(EntityId id, const std::string& by, bool person) {
  auto& e = mem_.tag(id);
  if (!e.doubted) return;
  if (person_nos_hold_ && !person && e.doubted_by != kNoEntity) {  // q45h: a person's no is for a person to settle
    doubts_kept_for_person_++;
    journal_.log(now_, by + ", but " + (e.doubted_by == kSomeoneSaid ? std::string("someone") : mem_.name_of(e.doubted_by)) + " said no to " + mem_.name_of(id) +
                           ": only a person can settle that, so I am still not sure it is " + a_kind(e.called));
    return;
  }
  e.doubted = false;
  e.doubted_by = kNoEntity;
  e.doubt_rival.clear();
  doubts_held_++;
  journal_.log(now_, by + ": " + mem_.name_of(id) + " is " + a_kind(e.called) + " after all, and the name stands again");
}

// The next source went against the doubted name: the study's name takes its
// place (with `from` a source that gave that name too, the two agree and it
// stands), or, with no other name, the name goes and she asks or studies again.
void Mind::overrule_doubted(EntityId id, const std::string& by, int from) {
  auto& e = mem_.tag(id);
  if (!e.doubted) return;
  const std::string rival = e.doubt_rival, was = e.called;
  e.doubted = false;
  e.doubt_rival.clear();
  doubts_overruled_++;
  if (rival.empty()) {
    let_name_go(id, by);
    return;
  }
  const bool advised = !e.advised_as.empty() && e.advised_as == was;
  e.called_was = was;
  e.called = rival;
  e.called_from = kNamedRead;
  e.called_by = kNoEntity;
  e.called_tried = false;
  e.called_confirmed = from >= 0;
  e.hand_told = e.advisor_wrong = false;
  e.like_of = kNoEntity;
  names_read_++;
  mem_.kinds_stale = true;
  journal_.log(now_, by + ": I call it " + mem_.name_of(id) + " now, as the study of my picture did, not " + a_kind(was) +
                         (e.called_confirmed ? ": the two agree, so the name stands" : ": that is read, not tried or confirmed"));
  if (advised) {
    names_overruled_++;
    e.carded = false;  // the card was about another kind
    e.ask_due = !kind_has_card(rival) && e.asked < kAskTries;
    e.asked_hand = -1;
    credit_advisor("name", false);
  }
  unname_likes_of(id);
  judge_kind_by_lived(rival);
}

// Asleep (21 November): once her memory is tidied, the names to look up on
// Wikipedia ride on what her sleep sends, one a tick, up to kWikiPerSleep a
// sleep (the user, 21 November: "Up to 5 a sleep"): of the things she saw
// last, the names she calls them by and has not looked up. They are read one
// after another, and what comes after she woke is taken by day (read_web).
// While names are out and nothing has come for wiki_wait_ ticks, the oldest
// is let be for the night; after two such the rest wait for another night.
// What comes is taken here.
Intent Mind::wiki_in_sleep(const Observation& obs, Intent in) {
  if (!wiki_) return in;
  for (const auto& item : obs.read)
    if (item.site == kWikiSite) take_wiki(item);
  if (!wiki_here_ || sleep_ticks_ < kStudyAfter) return in;
  if (!wiki_now_.empty() && sleep_ticks_ - wiki_heard_ >= wiki_wait_) {
    journal_.log(now_, "Wikipedia did not answer about " + plural_of(wiki_now_.front().name) + ": I let that be for tonight");
    wiki_left_.insert(wiki_now_.front().name);
    wiki_now_.erase(wiki_now_.begin());
    wiki_unanswered_++;
    wiki_heard_ = sleep_ticks_;  // the next out has a wait of its own
  }
  if (wiki_unanswered_ >= 2 || wiki_handed_ >= kWikiPerSleep) return in;
  std::string best;
  Tick seen = -1;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0 || e.same_as != kNoEntity || e.called.empty() || e.id == mem_.dock || stairs_go(e.id) != 0) continue;
    if (mem_.wiki_read.count(e.called) || wiki_left_.count(e.called)) continue;
    if (std::any_of(wiki_now_.begin(), wiki_now_.end(), [&](const WikiUnderWay& w) { return w.name == e.called; })) continue;
    if (best.empty() || e.last_seen > seen) {
      best = e.called;
      seen = e.last_seen;
    }
  }
  if (best.empty()) return in;
  if (wiki_now_.empty()) wiki_heard_ = sleep_ticks_;
  wiki_now_.push_back(WikiUnderWay{best, sleep_ticks_});
  wiki_handed_++;
  wiki_asked_++;
  journal_.log(now_, "asleep, I look up " + plural_of(best) + " on Wikipedia");
  in.wiki = best;
  return in;
}

// Wikipedia's article on things of a name, read into her form (21 November):
// filed as a page from a site of its own, its warnings only on touch (an
// article that does not warn assures her of nothing), what a push does only
// with set_wiki_push (the model guesses it), and what she has lived of the
// things she calls that judged against it at once.
void Mind::take_wiki(const ReadItem& page) {
  const std::string name = !page.kind.empty() ? page.kind : !wiki_now_.empty() ? wiki_now_.front().name : std::string();
  for (auto it = wiki_now_.begin(); it != wiki_now_.end(); ++it)
    if (it->name == name) {
      wiki_now_.erase(it);
      wiki_heard_ = sleep_ticks_;
      break;
    }
  if (name.empty() || !mem_.wiki_read.insert(name).second) return;  // nothing asked, or read before
  wiki_unanswered_ = 0;
  mem_.sources[kWikiSite].read++;
  ReadItem p;
  p.site = kWikiSite;
  p.kind = page.kind;
  p.text = page.text;
  if (canonical_word(page.says) == "careful") p.says = "careful";
  for (const auto& q : page.claims)
    if (!q.numeric && (q.key == "use" || q.key == "belongs" || (q.key == "push" && wiki_push_) || q.key == "is")) p.claims.push_back(q);
  if (p.kind.empty() || (p.claims.empty() && p.says.empty())) {
    wiki_none_++;
    journal_.log(now_, "Wikipedia has nothing I can go by on " + plural_of(name));
    return;
  }
  wiki_found_++;
  if (!p.says.empty()) wiki_warnings_++;
  if (p.text.empty()) p.text = "Wikipedia's article, as read for me";
  file_kind_page(p);
  judge_kind_by_lived(p.kind);
}

// Her eyes' matcher has looked at a picture of hers (19 November): the name
// among hers that it looks most like, and its share of the vote. Sure
// enough, it is her eyes' word for the thing: with no name for it yet she
// takes it by its look ("I take it for a chair"), a guess she still asks
// about; with her advisor's name, or one she read or was told, the same from
// her eyes makes the name stand, and another leaves it as it was. Less sure:
// her eyes cannot tell, and nothing changes.
void Mind::take_look(const ReadItem& look) {
  EntityId id = kNoEntity;
  for (const auto& x : mem_.entities)
    if (id == kNoEntity && !x.person && !x.picture.empty() && x.picture == look.picture) id = x.id;
  if (id == kNoEntity) return;  // a look at a picture she does not have
  auto& e = mem_.tag(id);
  looks_++;
  float sure = 0.f;
  for (const auto& q : look.claims)
    if (q.key == "sure" && q.numeric) sure = q.num;
  const std::string was = mem_.name_of(id);
  const std::string pct = fmt("%.0f%% of their vote", static_cast<double>(sure) * 100.0);
  if (look.kind.empty() || sure < look_sure_ - 1e-6f) {
    journal_.log(now_, "my eyes cannot tell what " + was + " is by its look" + (look.kind.empty() ? std::string() : " (" + a_kind(look.kind) + ", perhaps: " + pct + ", not enough to go by)"));
    return;
  }
  looks_named_++;
  const std::string kind = look.kind;
  e.looked_as = kind;
  if (e.called.empty() || e.called_from == kNamedLike) {
    if (e.called == kind) {
      journal_.log(now_, "by its look my eyes take " + was + " for " + a_kind(kind) + " (" + pct + "), as I did");
      e.like_of = kNoEntity;  // her eyes' word now, not a likeness of her own finding
      return;
    }
    const bool had = !e.called.empty();
    const std::string took = e.called;
    if (had) unname_likes_of(id);
    e.called = kind;
    e.called_from = kNamedLike;
    e.called_by = kNoEntity;
    e.called_share = 0.f;
    e.called_sites = 0;
    e.called_tried = e.called_confirmed = false;
    e.hand_told = false;  // 21 November
    e.like_of = kNoEntity;
    names_by_eyes_++;
    mem_.kinds_stale = true;
    journal_.log(now_, "by its look my eyes take " + was + " for " + a_kind(kind) + " (" + pct + ")" + (had ? ", not " + a_kind(took) + " as I did" : "") + ": I take it for one, " +
                           mem_.name_of(id) + ", until I know more (a guess by its look: not asked about, read or tried)");
    judge_kind_by_lived(kind);  // what she has lived of this one, against what she has of the kind
    return;
  }
  // She has a name for it: her advisor's, or one she read or was told.
  const bool advised = e.called_from == kNamedAdvised;
  const std::string whose = advised ? "my advisor" : e.called_from == kNamedTold ? "what I was told" : "what I read";
  if (e.called == kind) {
    eyes_agreed_++;
    const bool stood = name_stands(e);
    e.called_confirmed = true;
    journal_.log(now_, "by its look my eyes take " + was + " for " + a_kind(kind) + " (" + pct + ") too: " + whose + " and my eyes agree" + (stood ? "" : ", so the name stands"));
    if (advised) credit_advisor("name", true);
    if (strict_ && e.doubted) hold_doubted(id, "my eyes give " + a_kind(kind) + " again");  // 21 November
  } else if (strict_ && e.doubted && !e.doubt_rival.empty() && kind == e.doubt_rival) {
    eyes_differed_++;
    overrule_doubted(id, "by its look my eyes take " + was + " for " + a_kind(kind) + " (" + pct + "), as the study of my picture did", kNamedRead);
  } else {
    eyes_differed_++;
    journal_.log(now_, "by its look my eyes take " + was + " for " + a_kind(kind) + " (" + pct + "); I call it " + a_kind(e.called) + " by " + whose + ": they do not agree, and I keep the name I have");
  }
}

// A question about a thing has ended (its card taken, or given up): she
// says what it is called in her memory now, and whether she understands it
// or still has to research it. "This" is the thing before her eyes; of a
// thing she has left she says "the thing I asked about". Asleep she says
// nothing aloud. Unsaid, it is in her journal.
void Mind::say_where_it_stands(EntityId id) {
  const auto& e = mem_.tag(id);
  const bool here = visible_of(id) != nullptr;
  std::string text;
  if (!say_name_.empty()) {
    // Quest 23 (the user: "Name the thing"): with a lane an answer comes
    // when it comes, for a thing she may have left rooms ago or for one of
    // several before her eyes: she names it, by the name she had for it.
    if (e.called.empty()) {
      text = "I don't know yet what " + say_name_ + " is.";
      ended_unnamed_++;
    } else {
      text = (two_agree(e) ? capitalized(say_name_) : "I think " + say_name_) + " is " + a_kind(e.called) + ".";
    }
  } else if (e.called.empty()) {
    text = here ? "I don't know what this is yet." : "I don't know yet what the thing I asked about is.";
    ended_unnamed_++;
  } else {
    const bool sure = two_agree(e);
    text = std::string(sure ? (here ? "This is " : "The thing I asked about is ") : (here ? "I think this is " : "I think the thing I asked about is ")) + a_kind(e.called) + ".";
  }
  const bool knows = !e.called.empty() && settled(e);
  if (!e.called.empty()) (knows ? ended_understood_ : ended_to_research_)++;
  text += knows ? " I understand it." : " I still have to research it.";
  if (asleep_ || !remark(text)) journal_.log(now_, "of " + mem_.name_of(id) + ", to myself: \"" + text + "\"");
}

// What a person asks of the thing her eyes are on (the user: "so she can say
// to anyone who asks, what the object is, what it looks like what it does
// ... is it dangerous in its current state"): what it is for (1), what it
// does (2), whether it is dangerous (3), what it looks like (4). A readout
// of what she has, each part with where she has it from: what she lived
// first, then what she was told or read, said as that.
void Mind::say_of_thing(EntityId who, int what, const Observation& obs) {
  static const char* kAsked[5] = {"about it", "what it is for", "what it does", "whether it is dangerous", "what it looks like"};
  const std::string name = mem_.name_of(who);
  const EntityId thing = thing_meant(obs);
  if (thing == kNoEntity) {
    journal_.log(now_, name + " asks about a thing, but I am not looking at one and none is near");
    to_say_.push_back(PendingSay{who, "", "I am not looking at a thing just now."});
    return;
  }
  const auto& e = mem_.tag(thing);
  const std::string tn = mem_.name_of(thing);
  auto note_of = [&](const char* key) -> const KindNote* {
    if (e.called.empty()) return nullptr;
    for (const auto& n : mem_.kind_notes) {
      if (n.dropped || n.kind != e.called || n.key != key) continue;
      const auto it = mem_.sources.find(n.site);
      if (it != mem_.sources.end() && it->second.set_aside) continue;
      if (n.site == kAdvisorSite && advisor_aside(key)) continue;
      return &n;
    }
    return nullptr;
  };
  auto told = [&](const KindNote& n) { return (n.site == kAdvisorSite ? std::string("My advisor says ") : std::string("I read that ")) + plural_of(e.called) + " " + note_words(n) + "."; };
  std::string answer;
  if (what == 1) {
    if (e.called.empty()) {
      answer = "I do not know what it is, so I cannot say what it is for.";
    } else if (const KindNote* n = note_of("use")) {
      answer = told(*n);
      if (const KindNote* c = note_of("can")) answer += std::string(" ") + (c->value == "push" ? "I can put it to use by pushing it." : "With what my body can do, there is nothing I can use it for.");
    } else {
      answer = "I call it " + a_kind(e.called) + ", but nobody has told me what " + plural_of(e.called) + " are for.";
    }
  } else if (what == 2) {
    if (e.pushed > 0 && e.did != kDidNotKnown) answer = std::string("When I pushed it, it ") + did_words(e.did) + ".";
    else if (const KindNote* n = note_of("push")) answer = told(*n) + " I have not tried it.";
    else answer = "I have not pushed it, and nobody has told me what it does.";
    if (e.hurt_count > 0) answer += " It hurt me when I touched it.";
    else if (e.touched > 0) answer += " I have touched it, and it was fine.";
  } else if (what == 3) {
    const PossibleTruth* warning = nullptr;
    const PossibleTruth* assurance = nullptr;
    for (const auto& r : mem_.readings) {
      if (r.dropped || !mem_.fits(thing, r)) continue;
      const auto it = mem_.sources.find(r.site);
      if (it != mem_.sources.end() && it->second.set_aside) continue;
      if (r.site == kAdvisorSite && advisor_aside("touch")) continue;
      if (!r.safe && !warning) warning = &r;
      if (r.safe && !assurance) assurance = &r;
    }
    auto from = [&](const PossibleTruth& r) { return r.site == kAdvisorSite ? std::string("My advisor says ") : "I read on " + r.site + " that "; };
    if (e.hurt_count > 0) answer = "Yes: it hurt me when I touched it. Keep your hands off it.";
    else if (e.touched > 0) answer = "I have touched it myself, and it was fine.";
    else if (warning) answer = from(*warning) + mem_.describe(*warning) + " can hurt to touch. I have not tried it: take care.";
    else if (e.specific_fear > 0.3f) answer = "It is just like something that hurt me: I keep away from it.";
    else if (assurance) answer = from(*assurance) + mem_.describe(*assurance) + " are safe to touch, but I have not touched it myself: I do not know.";
    else answer = "I do not know: I have not touched it, and nobody has told me.";
  } else {
    answer = "To my eyes it is " + look_of(mem_, thing) + ", in " + place_name(e.last_place) + ". " +
             (e.moves > 0 ? "I have seen it somewhere else before." : "It has not moved since I first saw it.");
  }
  journal_.log(now_, name + " asks " + kAsked[what < 1 || what > 4 ? 0 : what] + " (" + tn + "): I say what I have");
  to_say_.push_back(PendingSay{who, "", answer});
}

std::string Mind::provenance(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return "I do not know what you mean.";
  const auto& e = mem_.entity(id);
  const std::string tn = mem_.name_of(id);
  std::vector<std::string> said;
  if (!e.called.empty()) said.push_back(name_source(e));  // Quest 16: what it is called, and on whose word
  // Lived: knowledge.
  if (e.hurt_count > 0) said.push_back(capitalized(tn) + " hurt me: I felt it myself.");
  else if (e.touched > 0) said.push_back("I have touched " + tn + " myself, " + times_words(e.touched) + ", and it was fine.");
  else if (e.specific_fear > 0.3f) said.push_back(capitalized(tn) + " is just like something that hurt me.");
  // Read: possible truths until tried.
  for (const auto& r : mem_.readings) {
    if (!mem_.fits(id, r)) continue;
    const std::string what = capitalized(source_says(r.site)) + " that " + mem_.describe(r) + (r.safe ? " are safe to touch" : " can hurt");
    if (r.dropped && r.tried_on.count(id)) said.push_back(what + "; it was not true.");
    else if (r.dropped) said.push_back(what + ", but that site has been wrong before.");
    else if (r.tried_on.count(id)) said.push_back(what + (r.safe || e.hurt_count > 0 ? ", tried it, and it was right." : "; not this one."));
    else said.push_back(what + "; I have not tried it yet.");
  }
  // Told: as good as their word.
  for (const auto& c : e.claims) {
    if (c.person < 0 || c.person >= static_cast<EntityId>(mem_.entities.size())) continue;
    const auto& t = mem_.entity(c.person).trust();
    said.push_back(mem_.name_of(c.person) + (c.safe ? " told me it is safe" : " warned me about it") +
                   (t.word_set_aside ? ", but I have set their word aside, so I will check it myself." : "; I have not checked yet."));
  }
  // Dreamt.
  bool dreamt = false;
  for (const auto& x : mem_.experiences) dreamt = dreamt || (x.imagined && x.entity == id);
  if (dreamt && e.touched == 0 && e.hurt_count == 0) said.push_back("I have dreamt about it, but not lived it.");
  if (said.empty()) return "I have only seen " + tn + ". Anything I expect of it is a guess.";
  std::string out;
  for (const auto& l : said) out += (out.empty() ? "" : " ") + l;
  return out;
}

// ---------------------------------------------------------------- drift

// How far each letter tipped a choice: the option's score as she is, less
// its score with that one letter at the middle (50) and everything else the
// same: the same situation, the same memories, the same spots to look at.
// An option a middle temperament would not even have had counts in full.
void Mind::tip_choice(const Observation& obs, const Spots& spots, const Candidate& pick, float tips[4]) const {
  for (int l = 0; l < 4; ++l) {
    tips[l] = 0.f;
    Temperament t{personality_, weights_};
    float& v = letter_of(t.p, l);
    if (std::fabs(v - 0.5f) < 1e-4f) continue;
    v = 0.5f;
    t.w = weights_for(t.p, virtues_, values_);
    const std::vector<Candidate> alt = weigh_options(obs, t, spots);
    float other = 0.f;
    bool found = false;
    for (const auto& c : alt)
      if (c.intent.act == pick.intent.act && c.intent.target == pick.intent.target &&
          (pick.intent.act != Act::Explore || dist(c.intent.tx, c.intent.ty, pick.intent.tx, pick.intent.ty) <= 0.5f)) {
        other = found ? std::max(other, c.score) : c.score;
        found = true;
      }
    tips[l] = pick.score - (found ? other : 0.f);
  }
}

std::string Mind::drift_context(const Intent& goal) const {
  if (goal.act == Act::Explore) return "exploring";
  if (goal.act == Act::LookUp) return "reading up on things";
  if (goal.act == Act::GoToDock) return "at the dock";
  if (goal.target == kNoEntity) return "lately";
  if (goal.act == Act::Retreat) return "keeping my distance from " + mem_.name_of(goal.target);
  if (goal.act == Act::Offer || goal.act == Act::Help) return "helping " + mem_.name_of(goal.target);
  return "with " + mem_.name_of(goal.target);
}

void Mind::shift_letter(int letter, float delta, const std::string& cause, bool is_trauma) {
  float& v = letter_of(personality_, letter);
  const float b = letter_value(born_, letter);
  const float lo = std::max(0.f, b - kDriftCap), hi = std::min(1.f, b + kDriftCap);
  const float before = v;
  v = std::max(lo, std::min(hi, v + delta));
  const float moved = v - before;
  if (std::fabs(moved) < 1e-6f) return;
  drift_causes_[{letter, cause}] += moved;
  derive_weights();
  // Every trauma is written down; slow drift each time it adds up to a point.
  const float from = is_trauma ? before : drift_logged_[letter];
  if (!is_trauma && std::fabs(v - from) < 0.01f - 1e-6f) return;
  journal_.log(now_, (is_trauma ? cause + " changed me: " : cause + (cause == "a good stretch" ? " is changing me: " : " are changing me: ")) +
                         shift_words(letter, v - from) + " (" + kLetterPairs[letter] + ": " + letter_text(letter, from) + " -> " +
                         letter_text(letter, v) + ")");
  DriftStep step;
  step.t = now_;
  step.letter = letter;
  step.from = from;
  step.to = v;
  step.cause = cause;
  drift_log_.push_back(step);
  if (drift_log_.size() > 100) drift_log_.erase(drift_log_.begin());
  drift_logged_[letter] = v;
}

void Mind::trauma(float strength, const std::string& cause) {
  // Each letter that pulled her into it moves away from the end that pulled,
  // as far as it pulled, at most 10 points; and her threat rises.
  for (int l = 0; l < 4; ++l) {
    if (goal_tip_[l] <= kTipFloor) continue;
    const float v = letter_value(personality_, l);
    const float away = v > 0.5f ? -1.f : 1.f;
    shift_letter(l, away * kTraumaMax * strength * std::min(1.f, goal_tip_[l] / kTipFull), cause, true);
  }
  shift_letter(4, kTraumaMax * strength, cause, true);
}

void Mind::close_goal_drift() {
  if (!goal_open_) return;
  goal_open_ = false;
  if (!drift_on_ || goal_hurt_ || goal_reward_ <= 0.02f) return;  // a good outcome, and nothing hurt
  // A good time from acting against her type: each letter that pulled
  // against the choice is nudged toward its other end, in smaller steps the
  // further it has already gone from where she was born.
  for (int l = 0; l < 4; ++l) {
    if (goal_tip_[l] >= -kTipFloor) continue;
    const float v = letter_value(personality_, l), b = letter_value(born_, l);
    const float toward = v > 0.5f ? -1.f : 1.f;
    const float gone = (v - b) * toward;  // how far she has already gone this way
    const float room = gone > 0.f ? std::max(0.f, 1.f - gone / kDriftCap) : 1.f;
    shift_letter(l, toward * kSlowStep * room * std::min(1.f, -goal_tip_[l] / kTipFull), "the good times " + goal_context_, false);
  }
  // Good stretches ease a raised threat back toward where she was born.
  const float tv = personality_.threat, tb = born_.threat;
  if (tv > tb) shift_letter(4, -std::min(tv - tb, kThreatEase), "a good stretch", false);
}

std::string Mind::say_drift() const {
  // Each letter that has moved two points or more from birth, by the cause
  // that moved it most that way; letters with the same cause in one sentence.
  std::vector<std::pair<std::string, std::vector<std::string>>> by_cause;
  for (int l = 0; l < 5; ++l) {
    const float net = letter_value(personality_, l) - letter_value(born_, l);
    if (std::fabs(net) < 0.02f) continue;
    std::string cause;
    float most = 0.f;
    for (const auto& kv : drift_causes_)
      if (kv.first.first == l && kv.second * net > 0.f && std::fabs(kv.second) > most) {
        most = std::fabs(kv.second);
        cause = kv.first.second;
      }
    auto it = std::find_if(by_cause.begin(), by_cause.end(), [&](const auto& g) { return g.first == cause; });
    if (it == by_cause.end()) {
      by_cause.push_back({cause, {}});
      it = by_cause.end() - 1;
    }
    it->second.push_back(used_to(l, net));
  }
  std::string out;
  for (const auto& g : by_cause)
    out += (out.empty() ? "" : " ") + std::string("I used to ") + join_words(g.second) + (g.first.empty() ? "." : "; " + g.first + " changed that.");
  return out;
}

// ---------------------------------------------------------------- speech

std::string Mind::intent_phrase(const Intent& it, bool gerund) const {
  const std::string who = it.target != kNoEntity ? mem_.name_of(it.target) : "it";
  switch (it.act) {
    case Act::Wait: return gerund ? "waiting" : "wait";
    case Act::Explore:
      if (it.climb != 0) return std::string(gerund ? "going " : "go ") + (it.climb > 0 ? "up" : "down") + " the stairs";  // Quest 4, floors
      return (gerund ? "looking around" : "look around") + fmt(" over by (%.0f, %.0f)", lx(it.tx), it.ty);
    case Act::Approach: return (gerund ? "going to " : "go to ") + who;
    case Act::ApproachCautiously: return (gerund ? "going carefully toward " : "go carefully toward ") + who;
    case Act::Touch: return (gerund ? "touching " : "touch ") + who + (it.lean > 0.f ? ", leaning in" : "");  // Quest 13
    case Act::TouchCarefully: return (gerund ? "touching " : "touch ") + who + " lightly" + (it.lean > 0.f ? ", leaning in" : "");
    case Act::Push:  // Quest 14
      return (gerund ? "pushing " : "push ") + who + (it.press > kGentle + 1e-3f ? " firmly" : " gently") + (it.lean > 0.f ? ", leaning in" : "");
    case Act::Retreat: return (gerund ? "backing away from " : "back away from ") + who;
    case Act::Offer: return (gerund ? "offering help to " : "offer help to ") + who;
    case Act::Help: return (gerund ? "helping " : "help ") + who;
    case Act::FetchHuman: return (gerund ? "going to get someone for " : "go and get someone for ") + who;
    case Act::GoToDock: return gerund ? "going to the dock" : "go to the dock";
    case Act::Hibernate: return gerund ? "hibernating" : "hibernate";
    case Act::Say: return gerund ? "saying something" : "say something";
    case Act::LookUp: return (gerund ? "looking up " : "look up ") + who;
    default: return gerund ? "doing nothing" : "do nothing";
  }
}

std::string Mind::feelings() const {
  const Affect& a = affect_;
  std::vector<std::string> f;
  if (a.pain > 0.3f) f.push_back("hurt");
  if (a.tired > 0.f) f.push_back("tired");
  // The eight feelings, as strong as they are now (the mood with the sparks on top).
  for (int e = 0; e < kEmotionCount; ++e) {
    const std::string w = feeling_words(e, feelings_.level(e));
    if (!w.empty()) f.push_back(w);
  }
  if (a.deficit[kCharity] > 0.3f) f.push_back("wanting to help");
  if (a.deficit[kCuriosity] > 0.5f) f.push_back("curious");
  else if (a.deficit[kCuriosity] > 0.25f) f.push_back("a little curious");
  if (a.deficit[kAttachment] > 0.5f) f.push_back("lonely");
  else if (a.deficit[kAttachment] > 0.3f) f.push_back("a little lonely");
  if (a.deficit[kMastery] > 0.5f) f.push_back("restless to get better at things");
  if (a.deficit[kAutonomy] > 0.2f) f.push_back("pushed around");
  if (f.empty()) f.push_back("calm");
  return join_words(f);
}

std::string Mind::say_state() const {
  std::ostringstream os;
  os << "I feel " << feelings() << ". ";
  const std::string mood = mood_words();
  if (mood != "calm") os << "My mood has been " << mood << " for a while. ";
  if (asleep_) os << "I am asleep on the dock. ";
  else if (reflex_ == ReflexState::Hibernate) os << "My battery is flat: I am hibernating until someone plugs me in. ";
  else if (reflex_ == ReflexState::WindDown) os << "My battery is nearly flat: my body is taking me to the dock by itself. ";
  else if (think_left_ > 0 || last_why_ == "thinking") os << "I am thinking. ";
  else if (has_goal_) {
    os << "I am " << intent_phrase(goal_, true) << ", to " << last_why_;
    if (last_basis_ == "a guess") os << " (a guess: I remember nothing quite like it)";
    else if (!last_basis_.empty()) os << " (" << last_basis_ << ")";
    const std::string why = causes_in_words();
    if (!why.empty()) os << ", " << why;
    os << ". ";
  }
  else os << "I am waiting. ";
  // Her drive is charity (2 November): what she wants most, and whether the
  // means are at hand.
  if (!asleep_ && charity_want_ > 0.3f) {
    if (charity_means_ >= 1.f) {
      // Who: someone in view, or else whoever was seen here last, a moment
      // ago (out of the camera's view as her head turns: still here).
      std::string who;
      Tick last = -1;
      for (const auto& e : mem_.entities) {
        if (!e.person || e.seen == 0 || e.specific_fear > 0.3f) continue;
        if (visible_of(e.id)) {
          who = mem_.name_of(e.id);
          break;
        }
        if (e.last_place == place_ && now_ - e.last_seen <= kCharityHereTicks && e.last_seen > last) {
          last = e.last_seen;
          who = mem_.name_of(e.id);
        }
      }
      os << "Being of use is what I want most; " << who << " is here, should they need me, so I am content. ";
    } else if (charity_means_ > 0.f) {
      os << "Being of use is what I want most; someone was here a moment ago, should they need me. ";
    } else {
      const bool looking = has_goal_ && (goal_kind_ == kFind || goal_why_.find("look for someone to help") != std::string::npos);
      os << fmt("Being of use is what I want most, and nobody is here to help (%.0f%% wanting to)", 100.f * charity_want_)
         << (looking ? ": I am looking for someone. " : ". ");
    }
  }
  if (focus_ != kNoEntity) os << "More than one person needs help; " << mem_.name_of(focus_) << " comes first (" << rescue_reason_ << "). ";
  for (const auto& n : affect_.needs) {
    if (n.status == NeedStatus::Resolved) continue;
    if (n.request) {
      if (n.status != NeedStatus::Accepted) continue;
      os << mem_.name_of(n.person) << (n.state == "called" ? " called me over" : n.state == "follow" ? " asked me to follow them" : n.state == "find" ? " asked me to help them find something" : " asked me for room") << ". ";
      continue;
    }
    os << "I think " << mem_.name_of(n.person) << " may need help: they look " << n.state << "; " << status_phrase(n.status) << ". ";
  }
  if (clock_ < hold_until_) os << "I am waiting because " << mem_.name_of(hold_for_) << " asked me to. ";
  // What her body feels (Quest 13): said when the body says it.
  if (feels_body()) {
    const Limbs& l = limbs_;
    os << fmt("My body: my arm reaches %.2f, a lean %.2f more; ", touch_range_, l.lean_reach)
       << (l.fault("arm") ? "my arm does not answer; " : "") << (l.holding ? "my hand is full; " : "")
       << (l.balance < kSteady ? "I am not steady on my feet" : "I stand steady")
       << (l.effort >= kStrain ? ", my motors working hard" : "") << fmt(" (%.0f touches leaning in, %.0f reaches that fell short). ", leans_, fell_short_);
  }
  // What her hand has learned (Quest 14): said when her hand feels.
  if (feels_touch()) {
    int things = 0, stay = 0, give = 0, go_on = 0, come_back = 0;
    for (const auto& e : mem_.entities) {
      if (e.pushed == 0) continue;
      things++;
      if (e.did == kDidStay) stay++;
      else if (e.did == kDidGive) give++;
      else if (e.did == kDidGoOn) go_on++;
      else if (e.did == kDidComeBack) come_back++;
    }
    os << fmt("My hand: %.0f things pushed", things);
    if (things > 0)
      os << fmt(" (%.0f gave and stayed, %.0f went on from my hand, ", give, go_on) << fmt("%.0f tipped and came back, %.0f did not give)", come_back, stay);
    if (push_guesses_ > 0) os << fmt("; what I expected of a push was right %.0f times of %.0f", push_guesses_right_, push_guesses_);
    os << ". ";
  }
  // Where she is (iteration 14): said when she works it out herself, or the
  // place has a name.
  if (self_place_ || mem_.place_names.count(place_))
    os << "I am in " << place_name(place_) << (self_place_ ? " (I know it by its things)" : "") << ". ";
  // Something unexpected (iteration 13), and her list for when she is free.
  if (has_novelty_) {
    os << "Something unexpected has my attention: " << novelty_.what << " (";
    if (novelty_.phase <= 1) os << "asking " << mem_.name_of(novelty_.asked != kNoEntity ? novelty_.asked : authority_now()) << " about it";
    else if (novelty_.phase == 2) os << "watching what the others do about it";
    else if (novelty_.phase == 3) os << "making up my own mind about it";
    else os << "going to see";
    os << "). ";
  }
  if (!later_.empty()) {
    std::vector<std::string> whats;
    for (const auto& L : later_) whats.push_back(L.what);
    os << "When I am free I will look into " << join_words(whats) << ". ";
  }
  if (has_interrupted_ && !has_goal_) os << "Set aside for now: " << interrupted_phrase_ << ". ";
  for (const auto& kv : room_until_) {
    if (clock_ >= kv.second) continue;
    bool asking_now = false;  // the request itself is read out above
    for (const auto& n : affect_.needs)
      asking_now = asking_now || (n.person == kv.first && n.request && n.state == "sent-away" && n.status == NeedStatus::Accepted);
    if (!asking_now) os << "I am giving " << mem_.name_of(kv.first) << " room, as they asked. ";
  }
  // Her word: what she owes, and how she has kept it.
  for (const auto& p : promises_)
    os << "I owe " << mem_.name_of(p.person) << " a visit: I said I would come back and ask again"
       << (clock_ >= p.due ? ", and it is time" : "") << ". ";
  if (promises_kept_ + promises_broken_ > 0) {
    os << "I have kept my word " << promises_kept_ << (promises_kept_ == 1 ? " time" : " times");
    if (promises_broken_ > 0) os << " and broken it " << promises_broken_ << (promises_broken_ == 1 ? " time" : " times");
    os << ". ";
  }
  // Other people's word to her (iteration 8), and the sites she no longer goes by.
  for (const auto& pr : their_promises_)
    os << mem_.name_of(pr.person) << (pr.kind == "come back" ? " said they would come back" : " said they would plug me in") << ". ";
  for (const auto& kv : mem_.sources)
    if (kv.second.set_aside) os << "I do not go by " << kv.first << " any more: it told me something that was not true. ";
  // How her temperament has shifted, and why.
  const std::string drift = say_drift();
  if (!drift.empty()) os << drift << " ";
  // Her belief, said as a belief, and her life (iteration 9).
  if (has_worldview_) {
    os << "I believe " << belief_.says << " (a belief, not something I know). ";
    if (const Lifestyle* l = lifestyle()) os << "I live " << life_way(l->name) << ". ";
    if (has_goal_ && !goal_focus_.empty() && goal_.target != kNoEntity)
      os << capitalized(mem_.name_of(goal_.target)) << " has my attention: " << goal_focus_ << ". ";
  }
  // Habits: well-worn choices.
  std::vector<std::string> worn;
  for (const auto& kv : habits_)
    if (kv.second.strength >= 0.5f && !kv.second.phrase.empty()) worn.push_back(kv.second.phrase);
  if (!worn.empty()) os << "Out of habit, I " << join_words(worn) << " when I am there. ";
  for (const auto& e : mem_.entities) {
    if (e.seen == 0) continue;
    if (e.specific_fear > 0.5f) os << "I am afraid of " << mem_.name_of(e.id) << fmt(" (%.2f). ", e.specific_fear);
    else if (e.specific_fear > 0.2f) os << "I am wary of " << mem_.name_of(e.id) << fmt(" (%.2f). ", e.specific_fear);
  }
  for (const auto& e : mem_.entities) {
    if (!e.person || e.seen == 0) continue;
    const std::string about = say_about(e.id);
    if (!about.empty()) os << about << " ";
  }
  // The track record, once there is one.
  const Memory::TrackRecord tr = mem_.record_total(false), gr = mem_.record_total(true);
  if (tr.total() >= 1)
    os << "What I expected of things has been right " << tr.right << (tr.right == 1 ? " time" : " times") << " out of " << tr.total() << ". ";
  if (gr.total() >= 1)
    os << "My guesses about new things have been right " << gr.right << " out of " << gr.total() << ". ";
  size_t things = mem_.entities.size();
  const size_t exps = mem_.experiences.size();
  for (const auto& e : mem_.entities) things -= e.same_as != kNoEntity ? 1 : 0;  // Quest 17: a copy merged into a thing is no thing
  os << "I remember " << things << (things == 1 ? " thing" : " things") << " and " << exps
     << (exps == 1 ? " experience." : " experiences.");
  if (kinds_) {  // Quest 17: the kinds she holds them by
    int specific = 0, basic = 0, by_kind = 0;
    for (const auto& k : mem_.kinds()) {
      if (k.members == 0) continue;
      specific += k.level == 0 ? 1 : 0;
      basic += k.level == 1 ? 1 : 0;
    }
    for (const auto& e : mem_.entities) by_kind += known_by_kind(e) ? 1 : 0;
    if (specific > 0) {
      os << " The things I know are of " << specific << (specific == 1 ? " kind" : " kinds") << " by their look and " << basic << " by what they are";
      if (by_kind > 0) os << "; " << by_kind << (by_kind == 1 ? " of them I have not handled and know by its kind" : " of them I have not handled and know by their kind");
      os << ".";
    }
  }
  return os.str();
}

std::string Mind::say_about(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return "";
  const auto& e = mem_.entity(id);
  const std::string name = mem_.name_of(id);
  std::ostringstream os;
  if (e.person) {
    const auto& t = e.trust();
    // A standing authority (iteration 14), said first.
    std::string owner_line;
    if (t.owner) owner_line = name + " is my owner: I ask " + name + " first about anything unexpected. ";
    else if (t.owner_claimed) owner_line = name + " says they are my owner; I do not know them well enough yet to take that as given. ";
    if (t.asked + t.forced + t.truths + t.falsehoods + t.deeds() + t.promises_broken == 0) {
      if (!owner_line.empty()) owner_line.pop_back();
      return owner_line;
    }
    os << owner_line;
    // Dealings by kind, so the sentence says what they are careful about.
    auto times = [](int n) { return times_words(n); };
    std::vector<std::string> good, bad;
    for (const auto& kv : t.kinds) {
      const std::string& k = kv.first;
      const Dealings& d = kv.second;
      if (k == "stopping me" && d.asked > 0) good.push_back("a word before stopping me");
      if (k == "answering me" && d.asked > 0) good.push_back("answers to my offers");
      if (k == "asking me for help" && d.asked > 0) good.push_back("asking me for help");
      if (k == "moving me" && d.asked > 0) good.push_back("asking me to move " + times(d.asked));
      if (k == "thanking me" && d.asked > 0) good.push_back("thanks " + times(d.asked));
      if (k == "moving me" && d.forced > 0) bad.push_back("has moved me without asking " + times(d.forced));
      if (k == "hurting me" && d.forced > 0) bad.push_back("has hurt me " + times(d.forced));
    }
    if (t.truths > 0) good.push_back("the truth about things " + times(t.truths));
    // How they treat her: only force counts against them.
    if (t.forced == 0 && t.falsehoods == 0 && (t.asked > 0 || t.truths > 0 || t.deeds() > 0))
      os << name << " has always asked rather than forced me" << (good.empty() ? "" : " (" + join_words(good) + ")") << "; I trust them. ";
    else if (t.forced > 0 && t.respect() < 0.5f)
      os << name << (bad.empty() ? " has forced me" : " " + join_words(bad)) << "; I keep my distance. ";
    else if (t.forced > 0)
      os << name << " has asked " << times(t.asked) << " and forced me " << times(t.forced)
         << (bad.empty() ? "" : " (" + join_words(bad) + ")") << ". ";
    else if (t.asked > 0 || t.truths > 0)
      os << name << " has always asked rather than forced me" << (good.empty() ? "" : " (" + join_words(good) + ")") << ". ";
    // Their word (iteration 8): a lie and a slip alike, and no hard feelings.
    if (t.falsehoods > 0) {
      os << name << " has told me something that was not true " << times(t.falsehoods);
      if (t.promises_broken > 0) os << " (a promise broken " << times(t.promises_broken) << ")";
      if (t.word_set_aside) os << ", so I have set their word aside and check what they tell me, until they do something good. ";
      else os << "; they have made up for it, so I take their word again, though it counts for less. ";
    }
    if (t.helped_me > 0) os << name << " plugged me in " << times(t.helped_me) << "; I am grateful. ";
    if (t.moved_when_asked > 0) os << name << " helped me when I asked " << times(t.moved_when_asked) << ". ";
    if (t.helped_others > 0) os << name << " helped someone in need " << times(t.helped_others) << ". ";
    if (t.promises_kept > 0) os << name << " kept their word to me " << times(t.promises_kept) << ". ";
    if (t.owned_up > 0) os << name << " owned up to being wrong " << times(t.owned_up) << ". ";
    if (e.specific_fear > 0.2f) os << "I am afraid of " << name << ". ";
    std::string s = os.str();
    if (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
  }
  os << name << ": ";
  if (e.hurt_count > 0) os << "it hurt me" << (e.hurt_count > 1 ? " " + std::to_string(e.hurt_count) + " times" : "") << " and I keep away from it";
  else if (e.specific_fear > 0.5f) os << "it is just like something that hurt me and I keep away from it";
  else if (e.specific_fear > 0.f) os << "I am wary of it";
  else if (e.touched > 0) os << "I have touched it " << e.touched << (e.touched == 1 ? " time" : " times") << " and it was fine";
  else os << "I have only seen it";
  if (e.liking > 0.2f) os << "; I like it";
  os << ".";
  if (e.expected_wrong > 0)
    os << " I was wrong about it " << (e.expected_wrong == 1 ? "once" : std::to_string(e.expected_wrong) + " times") << " (" << e.last_surprise() << ").";
  // What she read about things like it (iteration 8): where it came from.
  for (const auto& r : mem_.readings) {
    if (!mem_.fits(id, r)) continue;
    os << " I read on " << r.site << " that " << mem_.describe(r) << (r.safe ? " are safe to touch" : " can hurt");
    if (r.dropped && r.tried_on.count(id)) os << "; it was not true.";
    else if (r.dropped) os << ", but that site has been wrong before.";
    else if (r.tried_on.count(id)) os << (r.safe || e.hurt_count > 0 ? ", tried it, and it was right." : "; not this one.");
    else os << "; I have not tried it yet.";
  }
  return os.str();
}


// ---------------------------------------------------------------- worldview (iteration 9)


bool Mind::take_worldview(const Worldview& wv, const std::string& belief_name, const std::string& life_name, std::string* err) {
  auto names = [](const auto& list) {
    std::vector<std::string> n;
    for (const auto& x : list) n.push_back(x.name);
    return join_words(n);
  };
  if (wv.beliefs.empty()) {
    if (err) *err = "the worldview lists no beliefs";
    return false;
  }
  if (!belief_name.empty() && !wv.find_belief(belief_name)) {
    if (err) *err = "no belief called \"" + belief_name + "\" in the worldview (" + names(wv.beliefs) + ")";
    return false;
  }
  if (!life_name.empty() && wv.find_lifestyle(life_name) < 0) {
    if (err) *err = "no lifestyle called \"" + life_name + "\" in the worldview (" + names(wv.lifestyles) + ")";
    return false;
  }
  const bool woken = has_worldview_;  // she holds a belief already: woken from a save
  const std::string kept_life = lifestyle() ? lifestyle()->name : std::string();
  const std::string kept_how = lifestyle_how_;
  worldview_ = wv;
  has_worldview_ = true;
  lifestyle_ = -1;
  if (!woken) {
    // Her belief: given (here, or in the file), or rolled at birth with her
    // own dice (not the ones her choices use).
    const Belief* b = nullptr;
    if (!belief_name.empty()) b = wv.find_belief(belief_name);
    else if (wv.belief != "roll") b = wv.find_belief(wv.belief);
    if (b) {
      belief_how_ = "given";
    } else {
      std::mt19937_64 dice(seed_ * 0x9E3779B97F4A7C15ull + 0x5EEDull);
      std::uniform_int_distribution<size_t> pick(0, wv.beliefs.size() - 1);
      b = &wv.beliefs[pick(dice)];
      belief_how_ = "rolled at birth";
    }
    belief_ = *b;
    journal_.log(now_, "my belief (" + belief_how_ + "): I believe " + belief_.says +
                           ". It is a belief, not something I know: I cannot try it out");
  } else {
    if (!belief_name.empty() && lower_words(belief_name) != lower_words(belief_.name))
      journal_.log(now_, "I keep my own belief (" + belief_.name + "): a belief is not given twice");
    // What her belief gives her is the file's to say, if the file still has it.
    if (const Belief* b = wv.find_belief(belief_.name)) belief_ = *b;
  }
  values_ = belief_.values;
  derive_weights();
  if (!woken) journal_.log(now_, values_sentence(values_));
  // Her lifestyle: set by hand, kept, or chosen.
  if (!life_name.empty()) {
    lifestyle_ = wv.find_lifestyle(life_name);
    lifestyle_how_ = "set by hand";
    lifestyle_with_ = personality_;
    journal_.log(now_, "my lifestyle, set by hand: " + lifestyle()->says);
  } else if (woken && !kept_life.empty() && wv.find_lifestyle(kept_life) >= 0 &&
             (kept_how == "set by hand" || wv.lifestyles[static_cast<size_t>(wv.find_lifestyle(kept_life))].allowed(values_))) {
    lifestyle_ = wv.find_lifestyle(kept_life);  // she keeps the life she lives
    lifestyle_how_ = kept_how;
  } else {
    if (woken && !kept_life.empty())
      journal_.log(now_, "the " + kept_life + " life is not one my worldview allows me any more, so I choose again");
    choose_lifestyle(woken && !kept_life.empty());
  }
  apply_lifestyle_tunings();
  return true;
}

void Mind::choose_lifestyle(bool again) {
  lifestyle_ = -1;
  lifestyle_how_.clear();
  if (!has_worldview_ || worldview_.lifestyles.empty()) return;
  std::vector<int> ok;
  std::vector<std::string> ok_names, not_ok;
  for (size_t i = 0; i < worldview_.lifestyles.size(); ++i) {
    const auto& l = worldview_.lifestyles[i];
    std::string why;
    if (l.allowed(values_, &why)) {
      ok.push_back(static_cast<int>(i));
      ok_names.push_back(l.name);
    } else {
      not_ok.push_back(l.name + " (" + why + ")");
    }
  }
  if (ok.empty()) {
    journal_.log(now_, "none of the lives in my worldview fit my values (" + join_words(not_ok) + "), so I live as I am");
    return;
  }
  // The one that fits her temperament best; a toss-up goes to a coin.
  float best = -10.f;
  for (int i : ok) best = std::max(best, worldview_.lifestyles[static_cast<size_t>(i)].fit(personality_));
  std::vector<int> top;
  std::vector<std::string> top_names;
  for (int i : ok)
    if (worldview_.lifestyles[static_cast<size_t>(i)].fit(personality_) >= best - 0.02f) {
      top.push_back(i);
      top_names.push_back(worldview_.lifestyles[static_cast<size_t>(i)].name);
    }
  int pick = top[0];
  if (top.size() > 1) {
    std::mt19937_64 dice(seed_ * 0xD1B54A32D192ED03ull + 0x11FEull + static_cast<std::uint64_t>(clock_));
    std::uniform_int_distribution<size_t> coin(0, top.size() - 1);
    pick = top[coin(dice)];
  }
  lifestyle_ = pick;
  lifestyle_how_ = top.size() > 1 ? "a coin" : "chose";
  lifestyle_with_ = personality_;
  const Lifestyle& l = worldview_.lifestyles[static_cast<size_t>(pick)];
  std::string line = std::string(again ? "I choose again" : "I choose") + " to live " + life_way(l.name) + ": of the lives my values allow (" +
                     join_words(ok_names) + "), " + (top.size() > 1 ? join_words(top_names) + " fit me alike, and a coin chose" : std::string("it fits me best"));
  if (!not_ok.empty()) line += "; my values do not allow " + join_words(not_ok);
  journal_.log(now_, line);
  journal_.log(now_, l.says);
}

void Mind::reconsider_lifestyle() {
  // In sleep, and only when drift has changed her since she chose: the life
  // she lives is kept unless another her values allow now fits clearly better.
  if (!has_worldview_ || !worldview_.lifestyle_can_change || lifestyle_how_ == "set by hand") return;
  bool changed = false;
  for (int l = 0; l < 5; ++l) changed = changed || std::fabs(letter_value(personality_, l) - letter_value(lifestyle_with_, l)) > 0.02f;
  if (!changed) return;
  const Lifestyle* now = lifestyle();
  const float current = now ? now->fit(personality_) : -10.f;
  int best = -1;
  float best_fit = current + 0.15f;
  for (size_t i = 0; i < worldview_.lifestyles.size(); ++i) {
    if (static_cast<int>(i) == lifestyle_ || !worldview_.lifestyles[i].allowed(values_)) continue;
    const float f = worldview_.lifestyles[i].fit(personality_);
    if (f > best_fit) {
      best_fit = f;
      best = static_cast<int>(i);
    }
  }
  if (best < 0) return;
  const std::string from = now ? now->name : std::string();
  lifestyle_ = best;
  lifestyle_how_ = "chose";
  lifestyle_with_ = personality_;
  apply_lifestyle_tunings();
  const Lifestyle& l = worldview_.lifestyles[static_cast<size_t>(best)];
  journal_.log(now_, (from.empty() ? std::string("I have changed: ") : "I have changed since I chose to live " + life_way(from) + ": ") + "the " + l.name +
                         " life fits me better now, so I live " + life_way(l.name) +
                         fmt(" (it fits me %.2f; the old one %.2f)", static_cast<double>(best_fit), static_cast<double>(std::max(-1.f, current))));
  journal_.log(now_, l.says);
}

void Mind::apply_lifestyle_tunings() { feelings_.settle = lifestyle() ? lifestyle()->settle : 1.f; }

float Mind::focus_light(const Focus& f, const EntityRecord& e, const std::vector<Quality>* seen) const {
  // Its cues in the file, on what she sees of it now or remembers of it.
  std::vector<Quality> remembered;
  if (!seen) {
    for (const auto& kv : e.qualities()) {
      const QualityRec& r = mem_.qs.rec(kv.first);
      if (!r.numeric) remembered.push_back(Quality::Tag(r.key, r.tag));
    }
    if (e.person && !e.current_state().empty()) remembered.push_back(Quality::Tag("state", e.current_state()));
    seen = &remembered;
  }
  for (const auto& cue : f.cues)
    if (cue_matches(cue, *seen, e.person)) return 1.f;
  // Cues she has learned from good times with lit things: never from people.
  if (e.person) return 0.f;
  float best = 0.f;
  for (const auto& kv : e.qualities()) {
    auto it = cue_strength_.find({f.name, kv.first});
    if (it != cue_strength_.end()) best = std::max(best, it->second);
  }
  return best;
}

bool Mind::known_person(const EntityRecord& e) const {
  // Someone she has a history with: any dealings between them, or a liking.
  const auto& t = e.trust();
  return e.liking >= 0.05f || t.asked + t.forced + t.truths + t.falsehoods + t.deeds() > 0 || !t.kinds.empty();
}

std::string Mind::focus_lit_by(EntityId id, float* strength) const {
  if (strength) *strength = 0.f;
  const Lifestyle* l = lifestyle();
  if (!l || id < 0 || id >= static_cast<EntityId>(mem_.entities.size())) return "";
  std::string best;
  float bl = 0.f;
  for (const auto& f : l->focuses) {
    const float x = focus_light(f, mem_.entity(id), nullptr);
    if (x > bl) {
      bl = x;
      best = f.name;
    }
  }
  if (strength) *strength = bl;
  return best;
}

void Mind::note_focuses(const Observation& obs) {
  // What a thing in view reminds her of, said once per focus and thing: for
  // a particular cue only ("anything" and "person" light everything alike),
  // or a cue she has learned.
  const Lifestyle* l = lifestyle();
  if (!l) return;
  for (const auto& v : visible_) {
    if (!primed(v.id)) continue;  // out of mind (iteration 10): nothing is called up for it
    const auto& e = mem_.entity(v.id);
    // Only what she sees clearly (iteration 10): a glimpse reminds her of nothing yet.
    std::vector<Quality> seen_clearly;
    if (v.clear && v.sighting >= 0 && v.sighting < static_cast<int>(obs.sightings.size()))
      for (const auto& q : obs.sightings[static_cast<size_t>(v.sighting)].qualities)
        if (q.confidence >= kSeenClearly) seen_clearly.push_back(q);
    const std::vector<Quality>* seen = v.clear ? &seen_clearly : nullptr;
    for (const auto& f : l->focuses) {
      if (focus_noted_.count({f.name, v.id})) continue;
      bool particular = false;
      for (const auto& cue : f.cues)
        if (cue != "anything" && cue != "person" && cue != "people" && cue != "someone" && seen && cue_matches(cue, *seen, e.person)) particular = true;
      float learned = 0.f;
      if (!particular && !e.person)
        for (const auto& kv : e.qualities()) {
          auto it = cue_strength_.find({f.name, kv.first});
          if (it != cue_strength_.end()) learned = std::max(learned, it->second);
        }
      if (!particular && learned < 0.3f) continue;
      focus_noted_.insert({f.name, v.id});
      journal_.log(now_, mem_.name_of(v.id) + (particular ? " has my attention: " : " has a little of my attention: ") + f.name + " (" + life_way(l->name) + ")");
    }
  }
}

void Mind::learn_cues() {
  // Good times with a thing a focus lit teach her its other features as cues
  // for that focus, the way fear attaches to qualities; bad times wear them
  // away. As far as the thing lit the focus: one lit by a cue in the file
  // teaches fully, one lit only by a learned cue teaches a little, so a focus
  // does not wander off along a chain of likenesses. A learned cue lights a
  // focus at most 0.6, less than one in the file, and what is already a cue
  // in the file is not learned again.
  const Lifestyle* l = lifestyle();
  if (!l || goal_focus_thing_ < 0 || goal_focus_thing_ >= static_cast<EntityId>(mem_.entities.size())) return;
  const Focus* focus = nullptr;
  for (const auto& f : l->focuses)
    if (f.name == goal_focus_) focus = &f;
  const auto& e = mem_.entity(goal_focus_thing_);
  if (!focus || e.person) return;
  const bool good = goal_reward_ > 0.02f && !goal_hurt_;
  const bool bad = goal_hurt_ || goal_reward_ < -0.02f;
  if (!good && !bad) return;
  const float light = focus_light(*focus, e, nullptr);
  if (light <= 0.f) return;
  for (const auto& kv : e.qualities()) {
    const QualityRec& r = mem_.qs.rec(kv.first);
    if (r.numeric || r.key == "kind") continue;  // what kind of thing it is is no feature of it
    const std::vector<Quality> one = {Quality::Tag(r.key, r.tag)};
    bool in_file = false;
    for (const auto& cue : focus->cues) in_file = in_file || cue_matches(cue, one, false);
    if (in_file) continue;
    const auto key = std::make_pair(goal_focus_, kv.first);
    float& st = cue_strength_[key];
    const float before = st;
    if (good) st += 0.25f * light * (kCueMax - st);
    else st *= 1.f - 0.5f * light;
    if (before < 0.3f && st >= 0.3f) journal_.log(now_, capitalized(mem_.describe_kind(QualitySet{kv.first})) + " remind me of " + goal_focus_ + " now");
    if (st < 0.01f) cue_strength_.erase(key);
  }
}

void Mind::share_findings(const Observation& obs) {
  // A focus that shares (the hacker way): someone in speaking distance who
  // lights it hears one thing she has found out herself, once each, and not
  // more often than every 30 ticks.
  const Lifestyle* l = lifestyle();
  if (!l || !to_say_.empty()) return;
  for (const auto& f : l->focuses) {
    if (!f.share) continue;
    for (const auto& pv : visible_) {
      const auto& p = mem_.entity(pv.id);
      // Someone she has in mind (iteration 10): out of mind, nothing she found is called up for them.
      if (!p.person || pv.distance > kOfferRange || !primed(pv.id)) continue;
      const std::vector<Quality>* seen =
          pv.sighting >= 0 && pv.sighting < static_cast<int>(obs.sightings.size()) ? &obs.sightings[static_cast<size_t>(pv.sighting)].qualities : nullptr;
      if (focus_light(f, p, seen) < 0.5f) continue;
      auto at = shared_at_.find(pv.id);
      if (at != shared_at_.end() && clock_ - at->second < 30) continue;
      for (auto& e : mem_.entities) {
        if (e.person || e.seen == 0 || e.id == mem_.dock) continue;
        if (e.touched == 0 && e.hurt_count == 0) continue;  // only what she found out herself
        if (shared_.count({pv.id, e.id}) || e.warned.count(pv.id)) continue;
        shared_.insert({pv.id, e.id});
        shared_at_[pv.id] = clock_;
        if (e.hurt_count > 0) e.warned.insert(pv.id);  // told already: no second warning about it
        to_say_.push_back(PendingSay{pv.id, "", "I found out that " + mem_.name_of(e.id) + (e.hurt_count > 0 ? " hurts to touch." : " is safe to touch.")});
        journal_.log(now_, "sharing what I found with " + mem_.name_of(pv.id) + " (" + f.name + ")");
        return;
      }
    }
  }
}

std::string Mind::say_worldview() const {
  if (!has_worldview_) return "I have not been given a belief, and none came to me at birth: I hold none yet.";
  std::ostringstream os;
  os << "I believe " << belief_.says << ". That is a belief, not something I know: I cannot try it out. ";
  os << (belief_how_ == "given" ? "It was given to me. " : "It came to me when I was born. ");
  os << values_sentence(values_) << " ";
  if (const Lifestyle* l = lifestyle()) {
    os << l->says << " ";
    if (lifestyle_how_ == "set by hand") os << "It was set for me by hand. ";
    else if (lifestyle_how_ == "a coin") os << "A coin chose it from the lives that fit me alike. ";
    else os << "I chose it: of the lives my values allow, it fits me best. ";
  } else if (!worldview_.lifestyles.empty()) {
    os << "None of the lives I know of fit my values, so I live as I am. ";
  }
  // Cues she has learned.
  std::vector<std::string> learned;
  for (const auto& kv : cue_strength_)
    if (kv.second >= 0.3f) learned.push_back(mem_.describe_kind(QualitySet{kv.first.second}) + " (" + kv.first.first + ")");
  if (!learned.empty()) os << "Things that remind me of my focuses now, from good times with them: " << join_words(learned) << ". ";
  std::string out = os.str();
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

}  // namespace tifa

namespace tifa {

// ---------------------------------------------------------------- thinking about something far away (Quest 6)
//
// The user's direction (3 November): "if someone asks about Jo, and she has
// his tag two floors below her, she can use her memory to fetch Jo's data
// from disk and think about it ... remembers Jo's data and the immediate
// environment around Jo so she can refer to any of it she needs to answer a
// question ... she puts her current process on a stack, then focuses on the
// thing ... once she knows what she needs ... the answer gets stored and
// focus pops back to what she was just focusing on armed with the new
// knowledge". A question about someone or something she may not see is a
// thought: a frame on the stack (what she was doing, and why she turned to
// this), what it is about brought back from the store into working memory
// with the room round it, the answer worked out and stored on the frame,
// said, and the frame off the stack.

std::vector<Mind::FocusFrame> Mind::focus_stack() const {
  std::vector<FocusFrame> out;
  if (has_interrupted_) {
    FocusFrame f;
    f.kind = FocusFrame::Kind::SetAside;
    f.doing = interrupted_phrase_;
    f.why = "something came up that comes first";
    out.push_back(f);
  }
  for (const auto& t : thoughts_) out.push_back(t);
  return out;
}

std::string Mind::floor_words(int f) const {
  // As the building's signs count them (my reading, built: her body's floor
  // 0 is the ground floor, the one above it floor 2, -1 the basement).
  std::string name = f == -1 ? std::string("the basement") : f == 0 ? std::string("the ground floor")
                     : f < -1 ? "the floor " + std::to_string(-f) + " below the ground floor"
                              : "floor " + std::to_string(f + 1);
  const int d = f - floor_;
  if (d == 0) return name + " (this floor)";
  if (d == 1) return name + " (the floor above)";
  if (d == -1) return name + " (the floor below)";
  static const char* const kCounts[] = {"", "one", "two", "three", "four", "five", "six"};
  const int a = std::abs(d);
  return name + " (" + (a < 7 ? std::string(kCounts[a]) : std::to_string(a)) + (d > 0 ? " floors up)" : " floors down)");
}

std::string Mind::ago(Tick dt) const {
  // The world's ticks, at five a second (Unity's).
  if (dt < 10) return "a moment ago";
  const Tick secs = dt / 5;
  if (secs < 60) return "about " + std::to_string(static_cast<long long>((std::max<Tick>)(5, (secs + 2) / 5 * 5))) + " seconds ago";
  const Tick mins = (secs + 30) / 60;
  if (mins < 60) return mins == 1 ? std::string("about a minute ago") : "about " + std::to_string(static_cast<long long>(mins)) + " minutes ago";
  const Tick hours = (mins + 30) / 60;
  return hours == 1 ? std::string("about an hour ago") : "about " + std::to_string(static_cast<long long>(hours)) + " hours ago";
}

std::string Mind::question_words(const FocusFrame& f) const {
  const bool person = far_subject_is_name(f.subject);
  const std::string who = person ? capitalized(f.subject) : "the " + f.subject;
  switch (f.question) {
    case FarKind::Where: return "where " + who + " is";
    case FarKind::When: return "when I last saw " + who;
    case FarKind::WhatIn: return "what is in " + (f.subject.compare(0, 5, "room ") == 0 ? f.subject : "the " + f.subject);
    case FarKind::WhatOn:
      return "what is " + (f.subject == "above" ? std::string("on the floor above") : f.subject == "below" ? std::string("on the floor below")
                           : f.subject == "top" ? std::string("on the top floor") : f.subject == "0" ? std::string("in the basement")
                           : f.subject == "1" ? std::string("on the ground floor") : "on floor " + f.subject);
    case FarKind::Nothing: break;
  }
  return "something";
}

// "a red ball", "an orange box", "any vases" (the words as said).
static std::string a_or_any(const std::string& words) {
  const std::string last = words.substr(words.find_last_of(' ') == std::string::npos ? 0 : words.find_last_of(' ') + 1);
  if (last.size() > 3 && last.back() == 's' && last != "glass" && last != "stairs") return "any " + words;
  if (last == "stairs") return "the " + words;
  const char c = words.empty() ? 'x' : words[0];
  return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' ? "an " : "a ") + words;
}

EntityId Mind::thing_by_words(const std::string& subject) const {
  // Every word said is in its name or is its kind ("the red ball", "the
  // stairs"); of the things that fit, the one she saw last.
  // A word said may be a plural ("the boxes", "the vases", "the stairs"):
  // it fits as said, or without its "s" or "es" (review: "vases" was "vas").
  std::vector<std::vector<std::string>> want;
  {
    std::istringstream in(subject);
    std::string w;
    while (in >> w) {
      std::vector<std::string> forms{w};
      if (w.size() > 3 && w.back() == 's') forms.push_back(w.substr(0, w.size() - 1));
      if (w.size() > 4 && w.compare(w.size() - 2, 2, "es") == 0) forms.push_back(w.substr(0, w.size() - 2));
      want.push_back(forms);
    }
  }
  EntityId best = kNoEntity;
  Tick best_t = -1;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0) continue;
    const std::string kind = mem_.trait(e.id, "kind");
    std::istringstream in(mem_.name_of(e.id));
    std::set<std::string> have;
    std::string w;
    while (in >> w) have.insert(w);
    bool all = !want.empty();
    for (const auto& forms : want) {
      bool fits = false;
      for (const auto& x : forms) fits = fits || have.count(x) > 0 || x == kind;
      all = all && fits;
    }
    if (all && e.last_seen > best_t) {
      best = e.id;
      best_t = e.last_seen;
    }
  }
  return best;
}

void Mind::push_thought(EntityId asker, const FarQuestion& q) {
  FocusFrame f;
  f.kind = FocusFrame::Kind::Thought;
  f.asker = asker;
  f.question = q.kind;
  f.subject = q.subject;
  f.pushed = clock_;
  f.serial = ++thought_serial_;
  if (has_goal_) f.doing = goal_.act == Act::Explore ? std::string("looking around") : intent_phrase(goal_, true);
  f.why = mem_.name_of(asker) + " asked " + question_words(f);
  journal_.log(now_, f.why);
  // Room on the stack: the set-aside goal and her thoughts, kFocusDepth in
  // all; the oldest thought goes to make room.
  const int set_aside = has_interrupted_ ? 1 : 0;
  while (!thoughts_.empty() && set_aside + static_cast<int>(thoughts_.size()) + 1 > kFocusDepth) {
    const FocusFrame& old = thoughts_.front();
    journal_.log(now_, "too much on my mind at once: I let go of what " + mem_.name_of(old.asker) + " asked (" + question_words(old) + ")");
    thoughts_let_go_++;
    const int gone = old.serial;
    to_say_.erase(std::remove_if(to_say_.begin(), to_say_.end(), [&](const PendingSay& p) { return p.thought == gone; }), to_say_.end());
    thoughts_.erase(thoughts_.begin());
  }
  thoughts_.push_back(f);
  // Nothing on the stack outranks care: while an emergency is on, the
  // thought waits for it to be over.
  if (!emergencies_.empty()) {
    journal_.log(now_, "I will think about that once this is over");
    return;
  }
  think(thoughts_.back());
}

void Mind::think(FocusFrame& f) {
  std::ostringstream ans;
  const bool many_floors = floors_been_.size() > 1;
  // Into working memory, from the store if it is there: what she thinks
  // about, and the room round it.
  int from_disk = 0;
  auto bring = [&](EntityId id) {
    const bool on_disk = !mem_.tag(id).resident();
    mem_.entity(id);
    if (on_disk) {
      thought_fetches_++;
      from_disk++;
    }
    thinking_.erase(std::remove_if(thinking_.begin(), thinking_.end(), [&](const std::pair<EntityId, Tick>& t) { return t.first == id; }), thinking_.end());
    thinking_.push_back({id, clock_});
    if (thinking_.size() > 16) thinking_.erase(thinking_.begin());
  };
  auto in_room = [&](PlaceId room, EntityId except, float x, float y, int most) {
    // The things she expects in a room, the nearest a spot first.
    std::vector<std::pair<float, EntityId>> near_spot;
    auto it = mem_.places.find(room);
    if (it == mem_.places.end()) return std::vector<EntityId>{};
    for (const auto& entry : it->second)
      if (!entry.elsewhere && entry.id != except && entry.id != kNoEntity) near_spot.push_back({dist(x, y, entry.x, entry.y), entry.id});
    std::sort(near_spot.begin(), near_spot.end());
    std::vector<EntityId> out;
    for (const auto& n : near_spot)
      if (static_cast<int>(out.size()) < most) out.push_back(n.second);
    return out;
  };
  const std::string aside = f.doing.empty() ? std::string() : "I put " + f.doing + " aside a moment and ";
  if (f.question == FarKind::Where || f.question == FarKind::When) {
    const bool person = far_subject_is_name(f.subject);
    EntityId id = kNoEntity;
    if (person) {
      Tick last = -1;
      for (const auto& e : mem_.entities)
        if (e.person && e.seen > 0 && mem_.trait(e.id, "face") == f.subject && e.last_seen > last) {
          id = e.id;
          last = e.last_seen;
        }
    } else {
      id = thing_by_words(f.subject);
    }
    if (id == kNoEntity) {
      ans << (person ? "I do not know anyone called " + capitalized(f.subject) + "." : "I do not know of " + a_or_any(f.subject) + ".");
      journal_.log(now_, aside + "think: I know nothing of " + (person ? capitalized(f.subject) : "a " + f.subject));
    } else {
      const int disk_floor = mem_.tag(id).stored_on;
      bring(id);
      const auto& e = mem_.entity(id);
      const std::string nm = mem_.name_of(id);
      const PlaceId room = e.last_place;
      const std::vector<EntityId> around = in_room(room, id, e.lx, e.ly, 6);
      for (EntityId a : around) bring(a);
      journal_.log(now_, aside + "think about " + nm +
                             (from_disk > 0 ? ": what I know of " + nm + ", and of the room round where I last saw " + (person ? nm : std::string("it")) +
                                                  ", is on disk with " + floor_words(disk_floor) + ": I bring it back to think about (" + std::to_string(from_disk) +
                                                  (from_disk == 1 ? " thing)" : " things)")
                                            : std::string()));
      const bool here_now = visible_of(id) != nullptr;
      const Room* rr = mem_.room(room);
      const int f_of = rr != nullptr ? rr->floor : floor_of_x(e.lx);
      const std::string where = (room >= 0 ? " in " + place_name(room) : std::string()) + (many_floors || f_of != floor_ ? " on " + floor_words(f_of) : std::string());
      std::string by;
      for (EntityId a : around) {
        const auto& t = mem_.tag(a);
        if (!t.person && t.stay_put >= kAnchorStayPut) {
          by = mem_.name_of(a);
          break;
        }
      }
      const std::string Nm = capitalized(nm);
      if (here_now) {
        ans << (id == f.asker ? std::string("You are right here.") : Nm + " is right here: I can see " + (person ? Nm : std::string("it")) + ".");
      } else if (f.question == FarKind::When) {
        ans << "I last saw " << (id == f.asker ? std::string("you") : nm) << " " << ago(now_ - e.last_seen) << where << ".";
      } else {
        ans << "I last saw " << (id == f.asker ? std::string("you") : nm) << where << ", " << ago(now_ - e.last_seen) << (by.empty() ? "" : ", by " + by) << ".";
        if (e.person) {
          // What the record says of them then (the body: brought back for this).
          const std::string st = e.current_state();
          if (st == "hurt") ans << " " << Nm << " looked hurt then.";
          else if (st == "danger") ans << " " << Nm << " was in danger then.";
          else if (st == "unconscious") ans << " " << Nm << " was lying still then.";
          ans << " " << Nm << " may have moved since.";
        } else if (e.stay_put >= 0.8f) {
          ans << " It stays where it is.";
        } else {
          ans << " It may have been moved since.";
        }
        if (e.hurt_count > 0) ans << " It hurt me" << (e.hurt_count == 1 ? " once" : "") << ".";
      }
    }
  } else if (f.question == FarKind::WhatIn) {
    PlaceId room = -1;
    if (f.subject.compare(0, 5, "room ") == 0) {
      const int n = std::atoi(f.subject.c_str() + 5);
      if (n >= 1 && (mem_.places.count(n - 1) > 0 || mem_.room(n - 1) != nullptr)) room = n - 1;
    } else {
      for (const auto& kv : mem_.place_names)
        if (kv.second == f.subject) room = kv.first;
    }
    if (room < 0) {
      ans << "I do not know " << (f.subject.compare(0, 5, "room ") == 0 ? "a " + f.subject : "the " + f.subject) << ".";
      journal_.log(now_, aside + "think: I know no such room");
    } else {
      const Room* rr = mem_.room(room);
      const std::vector<EntityId> things = in_room(room, kNoEntity, 0.f, 0.f, 1000);
      std::vector<std::string> names;
      for (EntityId t : things) {
        if (names.size() < 6) {
          bring(t);
          names.push_back(mem_.name_of(t));
        }
      }
      journal_.log(now_, aside + "think about " + place_name(room) +
                             (from_disk > 0 ? ": what I know of it is on disk (" + std::to_string(from_disk) + " things): I bring it back to think about" : std::string()));
      ans << capitalized(place_name(room));
      if (rr != nullptr && (many_floors || rr->floor != floor_)) ans << " on " << floor_words(rr->floor);
      if (place_ == room) ans << " is where we are. In it:";
      else if (rr != nullptr && rr->last_in >= 0) ans << " when I was last there (" << ago(clock_ - rr->last_in) << "):";
      else ans << ", as I know it:";
      if (names.empty()) ans << " nothing I know of.";
      else {
        ans << " " << join_words(names);
        if (things.size() > names.size()) ans << " and " << (things.size() - names.size()) << " more " << (things.size() - names.size() == 1 ? "thing" : "things");
        ans << ".";
      }
    }
  } else if (f.question == FarKind::WhatOn) {
    int fl = floor_;
    bool known = true;
    if (f.subject == "above") fl = floor_ + 1;
    else if (f.subject == "below") fl = floor_ - 1;
    else if (f.subject == "top") {
      fl = floor_;
      for (const auto& r : mem_.rooms) fl = std::max(fl, r.floor);
      for (int b : floors_been_) fl = std::max(fl, b);
    } else {
      const int n = std::atoi(f.subject.c_str());
      fl = n - 1;  // "1" the ground floor (0), "2" the one above (1), "0" the basement (-1)
    }
    std::vector<PlaceId> rooms;
    for (const auto& r : mem_.rooms)
      if (r.floor == fl) rooms.push_back(r.place);
    std::vector<EntityId> people, stay;
    int count = 0;
    for (const auto& e : mem_.entities) {
      if (e.seen == 0 || Memory::home_floor(e) != fl) continue;
      count++;
      if (e.person) people.push_back(e.id);
      else if (e.stay_put >= kAnchorStayPut) stay.push_back(e.id);
    }
    known = !rooms.empty() || count > 0 || floors_been_.count(fl) > 0;
    if (!known) {
      ans << "I have not been on " << floor_words(fl) << ".";
      journal_.log(now_, aside + "think: I have not been on " + floor_words(fl));
    } else {
      std::vector<std::string> among;
      for (EntityId p : people)
        if (among.size() < 2) {
          bring(p);
          among.push_back(mem_.name_of(p));
        }
      for (EntityId t : stay)
        if (among.size() < 4) {
          bring(t);
          among.push_back(mem_.name_of(t));
        }
      journal_.log(now_, aside + "think about " + floor_words(fl) +
                             (from_disk > 0 ? ": what I know of it is on disk (" + std::to_string(from_disk) + " things): I bring some back to think about" : std::string()));
      std::vector<std::string> room_names;
      for (PlaceId p : rooms)
        if (room_names.size() < 4) room_names.push_back(place_name(p));
      std::string floor_name = floor_words(fl);
      ans << "On " << floor_name << " I know " << rooms.size() << (rooms.size() == 1 ? " room" : " rooms");
      if (!room_names.empty()) {
        if (rooms.size() > room_names.size()) room_names.push_back(std::to_string(rooms.size() - room_names.size()) + " more");
        ans << " (" << join_words(room_names) << ")";
      }
      ans << " and " << count << (count == 1 ? " thing" : " things");
      if (!among.empty()) ans << ", among them " << join_words(among);
      ans << ".";
    }
  }
  f.answer = ans.str();
  f.answered = true;
  f.thought_at = clock_;
  thoughts_done_++;
  journal_.log(now_, "what I found: " + f.answer);
  PendingSay say;
  say.to = f.asker;
  say.text = f.answer;
  say.thought = f.serial;
  to_say_.push_back(say);
}

bool Mind::thought_this_tick(int serial) const {
  for (const auto& f : thoughts_)
    if (f.serial == serial) return f.thought_at == clock_;
  return false;
}

void Mind::pop_thought(int serial) {
  for (auto it = thoughts_.begin(); it != thoughts_.end(); ++it) {
    if (it->serial != serial) continue;
    if (!it->doing.empty())
      journal_.log(now_, "told " + mem_.name_of(it->asker) + "; back to " + it->doing + ", knowing what I found (" + question_words(*it) + ")");
    thoughts_.erase(it);
    return;
  }
}

void Mind::tend_explore_want() {
  if (!rooms_mode_) return;
  const bool found_new = explore_primed_ && (mem_.entities.size() > explore_things_ || mem_.rooms.size() > explore_rooms_ ||
                                             more_seen_ > explore_more_ || floors_been_.size() > explore_floors_);
  explore_things_ = mem_.entities.size();
  explore_rooms_ = mem_.rooms.size();
  explore_more_ = more_seen_;
  explore_floors_ = floors_been_.size();
  explore_primed_ = true;
  if (found_new) {
    explore_want_ = 0.f;
    explore_said_ = false;
    return;
  }
  if (emergencies_.empty()) explore_want_ = clamp01(explore_want_ + kExploreRise);
  if (explore_want_ >= 0.5f && !explore_said_) {
    explore_said_ = true;
    journal_.log(now_, "nothing new for a while: I want to see more of this place");
  }
}

void Mind::let_go_thoughts(const std::string& why) {
  // Her words go (a reflex took over): the thoughts waiting to be said go
  // with them, judged neither way.
  for (const auto& f : thoughts_) {
    journal_.log(now_, "I let go of what " + mem_.name_of(f.asker) + " asked (" + question_words(f) + "): " + why);
    thoughts_let_go_++;
  }
  thoughts_.clear();
}

void Mind::tend_thoughts() {
  for (size_t i = 0; i < thoughts_.size();) {
    FocusFrame& f = thoughts_[i];
    if (clock_ - f.pushed > kThoughtKeepTicks) {
      // Nobody is waiting for it any more: let go, judged neither way.
      if (!f.answered) {
        journal_.log(now_, "I let go of what " + mem_.name_of(f.asker) + " asked (" + question_words(f) + "): it was a while ago");
        thoughts_let_go_++;
      }
      const int gone = f.serial;
      to_say_.erase(std::remove_if(to_say_.begin(), to_say_.end(), [&](const PendingSay& p) { return p.thought == gone; }), to_say_.end());
      thoughts_.erase(thoughts_.begin() + static_cast<std::ptrdiff_t>(i));
      continue;
    }
    if (!f.answered && emergencies_.empty()) {
      journal_.log(now_, "now that it is over, I think about what " + mem_.name_of(f.asker) + " asked (" + question_words(f) + ")");
      think(f);
    }
    ++i;
  }
}

// ---------------------------------------------------------------- someone's need (Quest 21)

// Quest 21 (23 November; the user's item 1, "when someone needs something,
// she picks the thing that is for that and goes to it or leads them there",
// and "Near: show it. Far: lead", "Reading, own words, learning", "Say so,
// and look"). What she read a kind is for, against a need: each "use" note
// that fits, by how well, counted by its source as a site's vote for a name
// is, and by how often it held and failed for someone.
float Mind::kind_fit(const std::string& kind, const std::string& about, std::string* best_use) const {
  float sum = 0.f, top = 0.f;
  for (const auto& n : mem_.kind_notes) {
    if (n.dropped || n.key != "use" || n.kind != kind) continue;
    const auto src = mem_.sources.find(n.site);
    if (src != mem_.sources.end() && src->second.set_aside) continue;
    const float f = need_fit(about, n.value);
    if (f <= 0.f) continue;
    const int truths = src != mem_.sources.end() ? src->second.truths : 0;
    const float w = (1.f + 0.25f * static_cast<float>(std::min(truths, 4))) * (1.f + 0.5f * static_cast<float>(std::min(n.held, 4))) /
                    (1.f + static_cast<float>(n.failed));
    sum += f * w;
    if (best_use && f * w > top + 1e-6f) {
      top = f * w;
      *best_use = n.value;
    }
  }
  return sum;
}

// Whether she knows such things can hurt: a warning she holds about the kind,
// or a thing she calls so that hurt her.
bool Mind::kind_can_hurt(const std::string& kind) const {
  if (kind.empty()) return false;
  for (const auto& r : mem_.readings)
    if (r.kind == kind && !r.safe && !r.dropped) return true;
  for (const auto& e : mem_.entities)
    if (!e.person && e.called == kind && e.hurt_count > 0) return true;
  return false;
}

// Looked for where she expected it, and not found there.
bool Mind::known_missing(EntityId id) const {
  const auto& e = mem_.tag(id);
  const auto it = mem_.places.find(e.last_place);
  if (it == mem_.places.end()) return false;
  for (const auto& p : it->second)
    if (p.id == id) return p.missed;
  return false;
}

void Mind::hear_need(EntityId who, const NeedSaid& need, const Observation& obs) {
  const std::string name = mem_.name_of(who);
  const std::string what = !need.kind.empty() ? need.words : "something " + need.words;
  if (follow_holds_ && follow_.who != kNoEntity && follow_.who != who) {
    to_say_.push_back(PendingSay{who, "", "I am following " + mem_.name_of(follow_.who) + " now."});
    journal_.log(now_, name + " needs " + what + ", but I am following " + mem_.name_of(follow_.who) + ": I keep to them");
    return;
  }
  if (lead_.who != kNoEntity && lead_.who != who) {
    to_say_.push_back(PendingSay{who, "", "I am helping " + mem_.name_of(lead_.who) + " now."});
    journal_.log(now_, name + " needs " + what + ", but I am helping " + mem_.name_of(lead_.who) + ": I keep to it");
    return;
  }
  if (follow_holds_ && follow_.who == who) end_follow("I stop following " + name + ": they need " + what, 0);
  if (lead_.who == who) end_lead("", 3);  // a new need of theirs takes the place of the old
  needs_heard_++;
  room_until_.erase(who);
  mem_.entity(who).trust().note("asking me for help", true);
  add_request(who, "find", 0.3f);
  lead_ = NeedLead{};
  lead_.who = who;
  lead_.need = need;
  lead_.since = lead_.seen_at = clock_;
  // Quest 27 (the user, 26 November: "Remember a no"): what they said no to for this need before is not what she
  // takes them to now.
  if (nos_kept_) {
    auto no = nos_.find({who, need_key(need)});
    if (no != nos_.end() && !no->second.empty()) {
      std::string list;
      for (const EntityId t : no->second) {
        lead_.tried.insert(t);
        list += (list.empty() ? "" : ", ") + mem_.name_of(t);
      }
      nos_heeded_++;
      journal_.log(now_, name + " said no to " + list + " for that before: I do not take them to it again");
    }
  }
  const Visible* v = visible_of(who);
  lead_.x = v ? v->x : mem_.tag(who).lx;
  lead_.y = v ? v->y : mem_.tag(who).ly;
  journal_.log(now_, name + " needs " + what);
  std::string line;
  if (hands_ && limbs_known_ && need_fit(need.about, "the light") >= 0.999f)  // q37: by them, the light where she stands is theirs
    lead_.light_there = dist(obs.x, obs.y, lead_.x, lead_.y) <= 3.f ? obs.light : -1.f;
  if (hands_ && limbs_known_ && need_fit(need.about, "the light") >= 0.999f && pick_switch(obs, line) == 0) {  // Quest 22
    to_say_.push_back(PendingSay{who, "", line});
    return;
  }
  const int got = pick_for_need(obs, line, false);
  if (!line.empty()) to_say_.push_back(PendingSay{who, "", line});
  if (got >= 2) end_lead("", 4);  // nothing to take them to: she has said so
}

int Mind::pick_for_need(const Observation& obs, std::string& line, bool again) {
  NeedLead& l = lead_;
  const std::string who = mem_.name_of(l.who);
  std::map<std::string, float> fit;
  std::string best_kind, best_use;
  if (!l.need.kind.empty()) {
    fit[l.need.kind] = 1.f;
    best_kind = l.need.kind;
  } else {
    std::set<std::string> kinds;
    for (const auto& n : mem_.kind_notes)
      if (!n.dropped && n.key == "use") kinds.insert(n.kind);
    float best = 0.f;
    for (const auto& k : kinds) {
      std::string use;
      float f = kind_fit(k, l.need.about, &use);
      if (f <= 0.f) continue;
      if (learn_trouble_on_) f *= 1.f - 0.8f * std::clamp(trouble_weight("m" + l.need.about + ">" + k), 0.f, 1.f);  // Quest 29: taken for it before, wrongly
      fit[k] = f;
      if (f > best + 1e-6f) {
        best = f;
        best_kind = k;
        best_use = use;
      }
    }
    for (auto it = fit.begin(); it != fit.end();) {
      if (it->second < std::max(kNeedFitLeast, kNeedFit * best) - 1e-6f) it = fit.erase(it);
      else ++it;
    }
    if (fit.empty()) best_kind.clear();
    last_need_about_ = l.need.about;  // Quest 29: what she took for the need, for her trouble memory if it was not so
    last_need_kind_ = best_kind;
  }
  l.kinds.clear();
  float top = 0.f;
  for (const auto& kv : fit) {
    l.kinds.insert(kv.first);
    top = std::max(top, kv.second);
  }
  // The thing she calls so: the nearest on her floor, a lesser fit counting
  // as farther, and a kind she knows can hurt only when no other has a thing
  // there; else the nearest on another floor.
  std::set<std::string> hurts;
  for (const auto& kv : fit)
    if (kind_can_hurt(kv.first)) hurts.insert(kv.first);
  EntityId pick = kNoEntity, other = kNoEntity;
  // q37, with her hand: for light, a switch she could not work for them (it is not one of their room's) is no
  // answer: a switch lights the room it is in. (A kind whose things are set is a switch's.)
  std::set<std::string> set_kinds;
  const bool light_need = hands_ && limbs_known_ && need_fit(l.need.about, "the light") >= 0.999f;
  auto switch_state = [](const std::string& st) { return st == "on" || st == "off"; };
  if (light_need)
    for (const auto& e : mem_.entities)
      if (!e.person && !e.called.empty() && switch_state(e.state_seen)) set_kinds.insert(e.called);
  EntityId was_pick = kNoEntity, was_other = kNoEntity;  // q45f: what the nearest alone would have been
  for (int pass = 0; pass < 2 && pick == kNoEntity && other == kNoEntity; ++pass) {
    float pd = 1e9f, od = 1e9f, wpd = 1e9f, wod = 1e9f;
    int psure = -2, osure = -2;
    for (const auto& e : mem_.entities) {
      if (e.person || e.seen == 0 || e.same_as != kNoEntity || e.id == mem_.dock || l.tried.count(e.id)) continue;
      if (no_places_from_nowhere_ && e.lx == 0.f && e.ly == 0.f) {  // q45h: no place she knows: no answer
        picks_without_place_++;
        continue;
      }
      if (light_need && (switch_state(e.state_seen) || set_kinds.count(e.called))) continue;
      const auto f = fit.find(e.called);
      if (f == fit.end() || f->second <= 0.f || (hurts.count(e.called) > 0) != (pass == 1) || known_missing(e.id)) continue;
      const float d = way_to(e.lx, e.ly, obs) * (top > 0.f ? top / f->second : 1.f);
      // q45f: a surer name first (a person's word, then her own proof, then only read, then one in doubt), the nearest
      // within that.
      const int sure = !nos_name_first_ ? 0 : name_by_person(e) ? 2 : e.doubted ? -1 : name_stands(e) ? 1 : 0;
      if (floor_of_x(e.lx) == floor_) {
        if (d < wpd) {
          wpd = d;
          was_pick = e.id;
        }
        if (sure > psure || (sure == psure && d < pd)) {
          pd = d;
          psure = sure;
          pick = e.id;
        }
      } else {
        if (d < wod) {
          wod = d;
          was_other = e.id;
        }
        if (sure > osure || (sure == osure && d < od)) {
          od = d;
          osure = sure;
          other = e.id;
        }
      }
    }
    // q45f: a thing whose name a person gave or confirmed, on another floor, before one on hers that no person did; and
    // anything not in doubt, on another floor, before a thing on hers whose name is in doubt (his q45e run: the silver
    // box she called a sink, doubted after a no and made a sink again by a study, was all she had on the lobby floor).
    if (nos_name_first_ && pick != kNoEntity && other != kNoEntity && ((osure == 2 && psure < 2) || (psure == -1 && osure >= 0))) pick = kNoEntity;
  }
  if (nos_name_first_ && (pick != was_pick || (pick == kNoEntity && other != was_other))) {
    picked_by_name_++;
    const EntityId p = pick != kNoEntity ? pick : other;
    journal_.log(now_, "for what " + who + " needs I go by " + mem_.name_of(p) + ": " +
                           (name_by_person(mem_.tag(p)) ? "someone told me what it is"
                            : name_stands(mem_.tag(p))  ? "I have made sure what it is"
                                                        : "I am not in doubt of what it is") +
                           "; nearer things I only took for that by their look, or am in doubt of");
  }
  l.thing = kNoEntity;
  l.shown = false;
  l.shown_at = l.look_until = l.wait_since = -1;
  l.called = false;
  l.best = 1e9f;
  l.best_at = clock_;
  const std::string sorry = again ? "Sorry. " : "";
  if (pick != kNoEntity) {
    const auto& e = mem_.tag(pick);
    l.thing = pick;
    l.kind = e.called;
    l.led = !(visible_of(pick) != nullptr || e.last_place == place_);
    const std::string nm = mem_.name_of(pick);
    l.bring = can_bring(pick);  // Quest 22: light enough for her hand: she brings it to them
    l.stage = l.tries = 0;
    if (l.bring) {
      needs_brought_++;
      line = sorry + (l.led ? "There is " + a_kind(l.kind) + " in " + place_name(e.last_place) + ". I will bring it to you." : "I will bring you " + a_kind(l.kind) + ".");
      journal_.log(now_, std::string(again ? "then " : "") + "there is " + a_kind(l.kind) + (l.led ? " in " + place_name(e.last_place) : std::string(" just here")) + " (" + nm +
                             "), and my hand can carry it: I bring it to " + who);
      l.led = false;
      return 0;
    }
    if (l.led) {
      needs_led_++;
      line = sorry + "There is " + a_kind(l.kind) + " in " + place_name(e.last_place) + ". Come with me.";
      journal_.log(now_, std::string(again ? "then " : "") + "there is " + a_kind(l.kind) + " in " + place_name(e.last_place) + " (" + nm + "): I take " + who + " there");
    } else {
      needs_shown_++;
      line = again ? "Sorry." : "";
      journal_.log(now_, std::string(again ? "then " : "") + "there is " + a_kind(l.kind) + " just here (" + nm + "): I go to it, to show " + who);
    }
    return 0;
  }
  if (other != kNoEntity) {
    needs_elsewhere_++;
    const auto& e = mem_.tag(other);
    std::string where = floor_words(floor_of_x(e.lx));  // "floor 2 (the floor above)": said as "floor 2, the floor above"
    const size_t open = where.find(" (");
    if (open != std::string::npos) where = where.substr(0, open) + ", " + where.substr(open + 2, where.size() - open - 3);
    line = sorry + "The nearest " + e.called + " I know of is on " + where + ".";
    journal_.log(now_, "the nearest " + e.called + " I know of is on another floor: I tell " + who + " where");
    return 3;
  }
  if (!fit.empty() && !again) {
    needs_looked_++;
    l.led = true;
    l.look_until = clock_ + kLeadLookTicks;
    if (!l.need.kind.empty()) line = "I do not know where there is " + a_kind(best_kind) + ". Come with me, I will look for one.";
    else line = capitalized(plural_of(best_kind)) + " are for " + best_use + ", but I do not know where there is one. Come with me, I will look for one.";
    journal_.log(now_, "I know what is for that (" + plural_of(best_kind) + "), but not where there is one: I look for one, " + who + " with me");
    return 1;
  }
  needs_unknown_ += again ? 0 : 1;
  line = again ? "I do not know of anything else for that." : "I do not know of anything for that yet.";
  journal_.log(now_, again ? "I know of nothing else for what " + who + " needs" : "I know of nothing for what " + who + " needs");
  return 2;
}

// At the thing, their word: thanks, and what she went by held; a "no", and it
// counts against it (a name only read goes; she cannot tell a wrong page from
// a wrong name). A person's word about their need goes on the note, never on
// the site's record.
void Mind::settle_use(EntityId thing, bool right) {
  auto& e = mem_.tag(thing);
  const std::string kind = e.called, tn = mem_.name_of(thing), who = mem_.name_of(lead_.who);
  std::vector<size_t> went;
  if (lead_.need.kind.empty())
    for (size_t i = 0; i < mem_.kind_notes.size(); ++i) {
      const KindNote& n = mem_.kind_notes[i];
      if (!n.dropped && n.key == "use" && n.kind == kind && !n.tried_on.count(thing) && need_fit(lead_.need.about, n.value) > 0.f) went.push_back(i);
    }
  if (right) {
    e.called_tried = true;  // what she knew of the kind came true on the thing: its name with it
    if (nos_name_first_) e.thanked_as = kind;  // q45f: a person's word on its name
    if (e.doubted) hold_doubted(thing, who + " was glad of " + tn, true);  // q45h: a person's word settles a doubt
    for (size_t i : went) {
      KindNote& n = mem_.kind_notes[i];
      n.tried_on.insert(thing);
      n.held++;
      journal_.log(now_, source_says(n.site) + " that " + plural_of(kind) + " " + note_words(n) + ", and " + tn + " was that for " + who + ": I know it now, " +
                             (n.site == kAdvisorSite ? "not just from its word" : "not just read it"));
    }
    if (went.empty()) journal_.log(now_, tn + " was what " + who + " asked for: I know it is " + a_kind(kind) + " now");
    return;
  }
  if (!name_stands(e)) {
    let_name_go(thing, who + " did not want " + tn + " for what they needed");
    return;
  }
  // q45f: a name that stands only by her own proof is what the no is about first: the kind's word stays as it was.
  // A first no puts the name in doubt (as Quest 28's rule does a name only tried, and now one her eyes or a study
  // confirmed too); a no at a name already in doubt lets it go.
  if (nos_name_first_ && !name_by_person(e)) {
    nos_at_names_++;
    journal_.log(now_, "no person ever told me " + tn + " is " + a_kind(kind) + ": the no is about my name for it, not about what I know " +
                           plural_of(kind) + " are for");
    if (read_names_doubted_ && !e.doubted) {
      read_names_doubted_count_++;
      doubt_name(thing, "", who + " did not want " + tn + " for what they needed", lead_.who);
    } else {
      let_name_go(thing, who + " did not want " + tn + " for what they needed");
    }
    return;
  }
  for (size_t i : went) {
    KindNote& n = mem_.kind_notes[i];
    n.tried_on.insert(thing);
    n.failed++;
    const bool drop = n.failed >= 2 && n.failed > n.held;
    if (drop) n.dropped = true;
    journal_.log(now_, source_says(n.site) + " that " + plural_of(kind) + " " + note_words(n) + "; " + who + " did not want " + tn + " for that: not so for them" +
                           (drop ? "; that word has been wrong more often than right, and I no longer go by it" : ""));
  }
  if (went.empty()) journal_.log(now_, who + " did not want " + tn);
  // Quest 28 (the user, 27 November: "Doubt a read name"): a name she read, or her advisor gave, that stands only by
  // her own trial is put in doubt by a no for it: the next to say settles it.
  if (read_names_doubted_ && !e.called.empty() && e.called_from != kNamedTold && !e.called_confirmed && !e.doubted) {
    read_names_doubted_count_++;
    doubt_name(thing, "", who + " did not want " + tn + " for what they needed");
  }
}

void Mind::end_lead(const std::string& line, int why) {
  if (lead_.who == kNoEntity) return;
  if (!line.empty()) journal_.log(now_, line);
  for (auto& n : affect_.needs)
    if (n.person == lead_.who && n.request && n.state == "find" && n.status == NeedStatus::Accepted) {
      n.status = NeedStatus::Resolved;
      if (why == 0) charity_relief_ = std::max(charity_relief_, 0.4f);  // a request honoured: some good done
      else superseded_.emplace_back(n.person, n.state);                // over without that: worth nothing either way
    }
  if (why == 1) needs_lost_++;
  lead_ = NeedLead{};
  lead_gaze_ = false;
}

// The word of someone whose need she is seeing to. True when it is all
// that word does.
bool Mind::lead_answer(EntityId who, const std::string& word, const Observation& obs) {
  if (!needs_answered_ || lead_.who != who) return false;
  NeedLead& l = lead_;
  const std::string name = mem_.name_of(who);
  const std::string tn = l.thing != kNoEntity ? mem_.name_of(l.thing) : std::string("it");
  // A yes or a no to her offer of help, or to a question she asked them, is that.
  if (word == "yes" || word == "no" || word == "dont know") {
    const Need* n = active_need(who);
    if (n != nullptr && n->status == NeedStatus::Offered) return false;
    for (const auto& q : questions_)
      if (q.to == who && clock_ - q.when <= answer_ticks_) {
        // Quest 28 (the user, 27 November: "A no to the right ask"): shown a thing since she asked, it is the answer to
        // what she showed them.
        if (answers_latest_ && l.shown && l.shown_at >= q.when) {
          answers_to_showing_++;
          break;
        }
        return false;
      }
  }
  if (l.light != kNoEntity && l.shown && (word == "thank you" || word == "thanks" || word == "yes" || word == "no" || word == "dont know")) {
    // Quest 22: the light put on for them: thanks, and done; a "no", and it is not the light of their room.
    if (word == "no" || word == "dont know") {
      l.switches_tried.insert(l.light);
      l.light = kNoEntity;
      l.light_at = -1;
      l.shown = false;
      std::string line;
      if (pick_switch(obs, line) == 0) {
        to_say_.push_back(PendingSay{who, "", l.look_switch ? "Sorry. " + line : std::string("Sorry. I will try another switch.")});
        journal_.log(now_, name + " says the light is not on for them: I try another switch");
      } else {
        to_say_.push_back(PendingSay{who, "", "Sorry, I do not know another switch."});
        end_lead(name + " says the light is not on for them, and I know no other switch", 4);
      }
      return true;
    }
    needs_thanked_++;
    to_say_.push_back(PendingSay{who, "", "You are welcome."});
    end_lead(name + " was glad of the light: I helped them", 0);
    return word == "yes";
  }
  if (word == "thank you" || word == "thanks" || word == "yes") {
    if (!l.shown) {
      journal_.log(now_, name + (word == "yes" ? " says yes" : " thanked me") + ": I keep on to " + (l.thing != kNoEntity ? tn : std::string("look for one")));
      return true;
    }
    needs_thanked_++;
    settle_use(l.thing, true);
    to_say_.push_back(PendingSay{who, "", "You are welcome."});
    end_lead(name + " was glad of " + tn + ": I helped them find what they needed", 0);
    return word == "yes";  // a thank-you is a good moment between us too
  }
  if (word == "no" || word == "dont know") {
    if (!l.shown) {
      to_say_.push_back(PendingSay{who, "", "All right."});
      end_lead(name + " said no: I stop helping them find it", 3);
      return true;
    }
    needs_turned_down_++;
    const EntityId was = l.thing;
    settle_use(was, false);
    l.tried.insert(was);
    if (nos_kept_ && was != kNoEntity) nos_[{who, need_key(l.need)}].insert(was);  // Quest 27: kept for that need
    std::string line;
    const int got = pick_for_need(obs, line, true);
    if (!line.empty()) to_say_.push_back(PendingSay{who, "", line});
    if (got >= 2) end_lead(name + " did not want " + tn + ", and I know of nothing else for it", 4);
    return true;
  }
  if (word == "stop" || word == "go away" || word == "leave it") {
    end_lead(name + " asked me to stop: I stop helping them find it", 3);
    return false;  // and the word as ever
  }
  if (word == "follow me" || word == "come here") {
    end_lead(name + (word == "follow me" ? " asked me to follow them" : " called me over") + ": I stop taking them to " + tn, 3);
    return false;
  }
  return false;
}

bool Mind::lead_act(const Observation& obs, const std::vector<Candidate>& cands, bool someone_needs_me, Intent& out) {
  if (lead_.who == kNoEntity) return false;
  if (!request_of(lead_.who, "find")) {  // ended some other way
    lead_ = NeedLead{};
    return false;
  }
  NeedLead& l = lead_;
  const EntityId who = l.who;
  const std::string name = mem_.name_of(who);
  const Visible* v = visible_of(who);
  if (v) {
    l.seen_at = clock_;
    l.x = v->x;
    l.y = v->y;
  } else if (clock_ - l.seen_at > kLeadLostTicks && !(l.bring && l.stage < 2) && l.light == kNoEntity) {
    end_lead("I have lost " + name + ": I stop helping them find it", 1);
    return false;
  }
  if (affect_.tired > 0.f) {
    to_say_.push_back(PendingSay{who, "", "My battery is low. I have to go and charge."});
    end_lead("tired: I tell " + name + " I have to go and charge, and stop helping them find it", 2);
    return false;
  }
  const bool trouble = someone_needs_me || focus_ != kNoEntity || !emergencies_.empty();
  const bool danger = !cands.empty() && cands[0].intent.act == Act::Retreat && cands[0].kind != kRequest && cands[0].score >= 0.02f;
  if (trouble || danger) {
    if (!l.yield_said) {
      l.yield_said = true;
      const EntityId from = danger ? cands[0].intent.target : kNoEntity;
      journal_.log(now_, "helping " + name + " find it can wait: " +
                             (trouble ? std::string("someone needs me") : "I keep away from " + (from != kNoEntity ? mem_.name_of(from) : std::string("something"))));
    }
    return false;
  }
  l.yield_said = false;
  out = Intent{};
  // Quest 22: putting the light on for them, or bringing the thing to them.
  if (l.light != kNoEntity || l.look_switch) return light_act(obs, out);
  if (l.bring && l.thing != kNoEntity) {
    if (bring_act(obs, out)) return true;
    if (lead_.who == kNoEntity) return false;
    out = Intent{};
  }
  // Looking for one: a thing she calls by a kind that fits, in sight, is the one.
  if (l.thing == kNoEntity) {
    for (const auto& vis : visible_) {
      const auto& t = mem_.tag(vis.id);
      if (t.person || vis.id == mem_.dock || !l.kinds.count(t.called) || l.tried.count(vis.id)) continue;
      l.thing = vis.id;
      l.kind = t.called;
      l.best = 1e9f;
      l.best_at = clock_;
      needs_found_looking_++;
      journal_.log(now_, "there is " + a_kind(l.kind) + " (" + mem_.name_of(vis.id) + "): I show it to " + name);
      break;
    }
    if (l.thing == kNoEntity && clock_ >= l.look_until) {
      to_say_.push_back(PendingSay{who, "", "I could not find one. Sorry."});
      note_mapping_trouble(last_need_about_, last_need_kind_, 0.5f);  // Quest 29
      end_lead("I looked for one with " + name + ", and found none", 4);
      return false;
    }
  }
  // Where the thing is, and whether she is at it.
  float tx = 0.f, ty = 0.f, dt = 0.f;
  bool at = false;
  if (l.thing != kNoEntity) {
    const Visible* tv = visible_of(l.thing);
    const auto& t = mem_.tag(l.thing);
    tx = tv ? tv->x : t.lx;
    ty = tv ? tv->y : t.ly;
    dt = dist(obs.x, obs.y, tx, ty);
    const float reach = tv ? (tv->nearest >= 0.f ? tv->nearest : tv->distance) : dt;
    at = reach <= kShowReach || as_close_as_she_gets(l.thing, dt);
    // Near where she saw it, in clear view, and not there: it is not where she saw it. (q37, with her hand: by the
    // eyes' rule for a thing missing, Quest 7: a frame missed is not a thing gone.)
    if (!tv && (hands_ ? gone_from(obs, l.thing, tx, ty) : dt <= 2.5f && in_clear_view(obs, tx, ty))) {
      l.tried.insert(l.thing);
      journal_.log(now_, mem_.name_of(l.thing) + " is not where I saw it: I look for another for " + name);
      std::string line;
      const int got = pick_for_need(obs, line, true);
      to_say_.push_back(PendingSay{who, "", "It is not where I saw it." + (line.empty() || line == "Sorry." ? std::string() : " " + line.substr(line.compare(0, 7, "Sorry. ") == 0 ? 7 : 0))});
      if (got >= 2) end_lead("", 4);
      return false;
    }
    if (dt < l.best - 0.2f) {
      l.best = dt;
      l.best_at = clock_;
    } else if (!at && clock_ - l.best_at > kCallStuckTicks && l.wait_since < 0) {
      if (dt <= 4.f) {
        at = true;  // as near as she gets
      } else {
        l.tried.insert(l.thing);
        journal_.log(now_, "I am getting no nearer to " + mem_.name_of(l.thing) + ": I look for another for " + name);
        std::string line;
        const int got = pick_for_need(obs, line, true);
        to_say_.push_back(PendingSay{who, "", "I cannot get to it from here." + (line.empty() || line == "Sorry." ? std::string() : " " + line.substr(line.compare(0, 7, "Sorry. ") == 0 ? 7 : 0))});
        if (got >= 2) end_lead("", 4);
        return false;
      }
    }
  }
  if (l.trail.empty() || dist(l.trail.back().first, l.trail.back().second, obs.x, obs.y) >= 0.3f) {
    l.trail.emplace_back(obs.x, obs.y);
    if (l.trail.size() > 24) l.trail.erase(l.trail.begin());
  }
  // Her eyes: on them; out of her sight, on anyone caught from the corner of
  // her eye, else back along her own way, where they would be following her,
  // else where she last saw them.
  auto eyes_on_them = [&]() {
    lead_gid_ = v ? who : kNoEntity;
    lead_gaze_ = true;
    if (v) {
      lead_gx_ = v->x;
      lead_gy_ = v->y;
      return;
    }
    const Glimpse* gl = nullptr;
    for (const auto& g : glimpses_)
      if (g.person && (!gl || dist(g.x, g.y, obs.x, obs.y) < dist(gl->x, gl->y, obs.x, obs.y))) gl = &g;
    if (gl) {
      lead_gx_ = gl->x;
      lead_gy_ = gl->y;
      return;
    }
    lead_gx_ = l.x;
    lead_gy_ = l.y;
    for (auto it = l.trail.rbegin(); it != l.trail.rend(); ++it)
      if (dist(it->first, it->second, obs.x, obs.y) >= 2.5f && dist(l.x, l.y, obs.x, obs.y) > 2.5f) {
        lead_gx_ = it->first;
        lead_gy_ = it->second;
        break;
      }
  };
  // Leading: they keep up, or she waits for them. With eyes that see ahead
  // only she looks back when she has gone about kLeadWait without seeing them.
  if (l.led) {
    const float sp = std::max(0.1f, speed_est_);
    const int look_back = std::max(5, static_cast<int>(std::ceil(kLeadWait / sp)));
    const bool behind = v ? v->distance > kLeadWait : clock_ - l.seen_at > look_back + 3;
    if (l.wait_since >= 0 && v && v->distance <= (leads_steady_ ? kLeadOnAgain : kLeadWait)) {  // Quest 28: "Lead without back and forth"
      journal_.log(now_, name + " has caught up: on we go");
      l.wait_since = -1;
      l.called = l.back_said = false;
      l.best = dt;  // (getting no nearer is counted from here: waiting is not being stuck)
      l.best_at = clock_;
    } else if (l.wait_since < 0 && behind) {
      l.wait_since = clock_;
      journal_.log(now_, name + (v ? " has fallen behind" : " is out of my sight") + ": I wait for them");
    }
    if (l.wait_since >= 0) {
      if (clock_ - l.wait_since > kLeadLostTicks) {
        end_lead(name + " has not come: I stop helping them find it", 1);
        return false;
      }
      if (!l.called && clock_ - l.wait_since >= kLeadCallTicks) {
        l.called = true;
        to_say_.push_back(PendingSay{who, "", name + ", this way."});
        journal_.log(now_, name + " has not caught up: I call to them");
      }
      // Called, and still no sight of them: back to where she last saw them,
      // her eyes ahead of her, as one goes back for someone.
      if (!v && l.called && clock_ - l.wait_since >= kLeadCallTicks + 5 && dist(obs.x, obs.y, l.x, l.y) > 1.5f) {
        if (!l.back_said) {
          l.back_said = true;
          journal_.log(now_, "no sign of " + name + ": I go back to where I last saw them");
        }
        out.act = Act::Explore;
        out.tx = l.x;
        out.ty = l.y;
        last_why_ = "going back for " + name;
        return true;
      }
      eyes_on_them();
      out.act = Act::Wait;
      out.tx = lead_gx_;
      out.ty = lead_gy_;
      last_why_ = "waiting for " + name + " to catch up";
      return true;
    }
    if (!v && !at && clock_ - l.seen_at > look_back) {  // a look back for them
      eyes_on_them();
      out.act = Act::Wait;
      out.tx = lead_gx_;
      out.ty = lead_gy_;
      last_why_ = "looking back for " + name;
      return true;
    }
  }
  if (!at && l.thing == kNoEntity) {
    // Looking for one: the vote's best way to somewhere new on this floor, they along.
    const Candidate* go = nullptr;
    for (const auto& c : cands)  // (sorted best first) somewhere new first, else any way on this floor
      if (c.intent.act == Act::Explore && c.intent.climb == 0 && (go == nullptr || (go->kind != kLookNew && c.kind == kLookNew))) go = &c;
    if (go == nullptr) {
      to_say_.push_back(PendingSay{who, "", "I could not find one. Sorry."});
      note_mapping_trouble(last_need_about_, last_need_kind_, 0.5f);  // Quest 29
      end_lead("I have nowhere more to look for one with " + name, 4);
      return false;
    }
    out = go->intent;
    last_why_ = "looking for one for " + name;
    return true;
  }
  if (!at) {
    out.act = Act::Approach;
    out.target = l.thing;
    out.tx = tx;
    out.ty = ty;
    out.stop_at = 1.f;
    last_why_ = l.led ? "taking " + name + " to " + mem_.name_of(l.thing) : "going to show " + name + " " + mem_.name_of(l.thing);
    return true;
  }
  // At the thing. Leading, she waits for them to come up first; then "Here is ...".
  if (!l.shown && (!l.led || (v && v->distance <= kLeadWait))) {
    l.shown = true;
    l.shown_at = clock_;
    std::string line = "Here is " + a_kind(l.kind) + ".";
    if (kind_can_hurt(l.kind)) line += " Careful: it can hurt to touch.";
    to_say_.push_back(PendingSay{who, "", line});
    journal_.log(now_, "I show " + name + " " + mem_.name_of(l.thing));
  }
  if (!l.shown && clock_ - l.best_at > kLeadLostTicks) {
    end_lead(name + " has not come: I stop helping them find it", 1);
    return false;
  }
  if (l.shown && clock_ - l.shown_at > kLeadAnswerTicks) {
    end_lead("I showed " + name + " " + mem_.name_of(l.thing) + ": they did not say whether it was what they needed", 4);
    return false;
  }
  out.act = Act::Wait;
  out.tx = v ? v->x : tx;
  out.ty = v ? v->y : ty;
  eyes_on_them();
  last_why_ = "showing " + name + " " + mem_.name_of(l.thing);
  return true;
}


// ---------------------------------------------------------------- Quest 22: her hand that holds, and things with state
//
// The user's choices of 23 November: one gripper, one thing (grasp, hold, carry and set down; a grasp can slip, or
// the thing is too heavy, too big, round and smooth, and she learns that of the kind); doors and light switches (a
// shut door in her way she opens by its handle; a switch she learns by pressing it and seeing what changed); her
// hand serves needs (a thing light enough she brings instead of leading; "it is dark": she puts the light on).

namespace {
bool moves_her(Act a) {
  return a == Act::Explore || a == Act::Approach || a == Act::ApproachCautiously || a == Act::GoToDock || a == Act::StepIn || a == Act::FetchHuman;
}
bool switch_state(const std::string& s) { return s == "on" || s == "off"; }
float reach_of(const Visible& v) { return v.nearest >= 0.f ? v.nearest : v.distance; }
// q37: where she sets a thing down: 0.45 m from her, `turn` radians from the way she faces (her body puts it where
// she says, within her reach and her side of any wall; set down "here" it went where her hand last reached, and her
// record of it was off by that much).
void put_point(const Observation& obs, float turn, float& x, float& y) {
  float fx = 1.f, fy = 0.f;
  if (obs.view.known && std::fabs(obs.view.dx) + std::fabs(obs.view.dy) > 1e-3f) {
    fx = obs.view.dx;
    fy = obs.view.dy;
  }
  const float c = std::cos(turn), s = std::sin(turn);
  x = obs.x + 0.45f * (fx * c - fy * s);
  y = obs.y + 0.45f * (fx * s + fy * c);
}
}  // namespace

Intent Mind::work(const Visible& v, const std::string& say) const {
  Intent it;
  it.act = Act::Use;
  it.target = v.id;
  it.tx = v.x;
  it.ty = v.y;
  it.lean = 1.f;  // as far as her hand goes: a handle or a switch is worked at full stretch if need be
  it.text = say;
  return it;
}

void Mind::take_hand(const Observation& obs) {
  limbs_known_ = obs.body.limbs.known;
  can_hold_ = obs.body.limbs.can_hold;
  const Felt& f = obs.body.felt;
  // A handle or a switch she worked last tick: what her eyes see now. A door swings away as it opens, and she tells
  // open from shut only when she sees it clearly (q37: she waits to see it so, up to 8 ticks; seen clearly still shut
  // two ticks on, it did not open). Open, it stands back at its hinge: what she sees open there is it, on its record
  // or not.
  auto open_near = [&](float x, float y) {
    const Visible* o = nullptr;
    for (const auto& vis : visible_)
      if (vis.state == "open" && dist(vis.x, vis.y, x, y) <= 1.5f && (!o || dist(vis.x, vis.y, x, y) < dist(o->x, o->y, x, y))) o = &vis;
    return o;
  };
  const Visible* door_open = nullptr;
  bool door_settled = false;
  if (worked_ != kNoEntity && worked_state_ == "shut" && clock_ > worked_at_) {
    const auto& e = mem_.tag(worked_);
    const Visible* v = visible_of(worked_);
    door_open = v && v->state == "open" ? v : open_near(e.lx, e.ly);
    door_settled = door_open != nullptr || (v && v->state == "shut" && clock_ - worked_at_ >= 2) || clock_ - worked_at_ >= 8;
  }
  if (worked_way_ && clock_ > worked_at_) {  // q37: felt for in a doorway with no record of the door
    const Visible* o = open_near(worked_wx_, worked_wy_);
    if (o != nullptr || clock_ - worked_at_ >= 8) {
      worked_way_ = false;
      if (o != nullptr) {
        auto& e = mem_.entity(o->id);
        e.used++;
        if (e.does != "opens") {
          doors_learned_++;
          journal_.log(now_, "the flat thing shut in the doorway opened when I felt for its handle: it is " + mem_.name_of(o->id) + ", and its handle opens it");
        }
        e.does = "opens";
      }
    }
  }
  if (worked_ != kNoEntity && clock_ > worked_at_ && (worked_state_ != "shut" || door_settled)) {
    const EntityId id = worked_;
    worked_ = kNoEntity;
    auto& e = mem_.entity(id);
    const Visible* v = visible_of(id);
    const std::string nm = mem_.name_of(id);
    e.used++;
    const bool light_moved = std::fabs(obs.light - worked_light_) >= 0.3f;
    if (worked_state_ == "shut") {
      if (door_open != nullptr) {
        if (e.does != "opens") {
          doors_learned_++;
          journal_.log(now_, nm + " opened when I worked its handle: its handle opens it");
        }
        e.does = "opens";
        if (door_open->id != id) mem_.entity(door_open->id).does = "opens";  // (the door seen open at its hinge: the same door)
      }
    } else if (light_moved && switch_state(worked_state_) && v && switch_state(v->state) && v->state != worked_state_) {
      // (Only a thing that is set, and that she saw go the other way with the light: what moved with the light
      // by someone else's hand at the same moment is not what she pressed.)
      const bool on = obs.light > worked_light_;
      if (e.does != "light") {
        switches_learned_++;
        journal_.log(now_, std::string("the light went ") + (on ? "on" : "off") + " when I pressed " + nm + ": it works the light here");
      }
      e.does = "light";
      if (trying_) {
        put_back_ = true;
        back_id_ = id;
      }
    } else if (e.does.empty() && switch_state(worked_state_) && !(v && switch_state(v->state) && v->state != worked_state_)) {
      // (It went the other way, and no light changed where she stands: what it works is not here. She may try it again.)
      e.does = "nothing";
      journal_.log(now_, "I pressed " + nm + " and saw nothing change");
    }
    trying_ = false;
  }
  // q37: a door she worked, what it did not seen yet: her eyes on it as it swings, by what she makes out near its spot
  // (open, it stands back at its hinge), else on the spot.
  if ((worked_ != kNoEntity && worked_state_ == "shut") || worked_way_) {
    const float sx = worked_way_ ? worked_wx_ : mem_.tag(worked_).lx, sy = worked_way_ ? worked_wy_ : mem_.tag(worked_).ly;
    float bx = sx, by = sy, bd = 1.6f;
    for (const auto& g : glimpses_)
      if (!g.person && dist(g.x, g.y, sx, sy) < bd) {
        bd = dist(g.x, g.y, sx, sy);
        bx = g.x;
        by = g.y;
      }
    for (const auto& v : visible_)
      if (!v.clear && !mem_.tag(v.id).person && dist(v.x, v.y, sx, sy) < bd) {
        bd = dist(v.x, v.y, sx, sy);
        bx = v.x;
        by = v.y;
      }
    way_gaze_ = true;
    way_gx_ = bx;
    way_gy_ = by;
  }
  // Her last grasp: held, or why not. What is in her hand goes where she goes.
  if (grasping_ != kNoEntity && clock_ > grasp_at_) {
    const EntityId id = grasping_;
    grasping_ = kNoEntity;
    auto& e = mem_.entity(id);
    const std::string nm = mem_.name_of(id);
    if (!f.grasped) {
      journal_.log(now_, "my hand did not get to " + nm);
      if (lead_.bring && lead_.thing == id && lead_.tries > 0) lead_.tries--;  // a reach that fell short is no try of her hand
    } else {
      e.grasps++;
      grasps_tried_++;
      if (f.held) {
        e.held_n++;
        holding_ = id;
        if (f.lift >= 0.f) e.lift = f.lift;
        journal_.log(now_, "I picked up " + nm + (f.lift >= 0.6f ? ": it is heavy in my hand" : ""));
      } else {
        grasps_failed_++;
        if (f.slipped) {
          e.slips++;
          journal_.log(now_, nm + " slipped from my hand");
        } else if (f.too_big) {
          e.too_big = true;
          journal_.log(now_, nm + " is too big for my hand");
        } else if (f.stuck) {
          e.stuck = true;
          journal_.log(now_, nm + " does not come away: it is fixed");
        } else if (f.lift > 1.f) {
          e.too_heavy = true;
          e.lift = f.lift;
          journal_.log(now_, nm + " is too heavy for me to lift");
        }
      }
    }
  }
  if (holding_ != kNoEntity) {
    auto& e = mem_.entity(holding_);
    if (!obs.body.limbs.holding) {
      if (f.slipped) e.slips++;
      journal_.log(now_, mem_.name_of(holding_) + (f.slipped ? " slipped from my hand" : " is not in my hand any more"));
      e.lx = obs.x;
      e.ly = obs.y;
      e.last_place = place_;
      holding_ = kNoEntity;
    } else {
      e.lx = obs.x;
      e.ly = obs.y;
      e.last_place = place_;
      e.last_seen = now_;
    }
  }
}

bool Mind::can_bring(EntityId id, std::string* why) const {
  if (!hands_ || !can_hold_ || holding_ != kNoEntity) return false;
  const auto& e = mem_.tag(id);
  if (e.person || e.id == mem_.dock || e.too_heavy || e.too_big || e.stuck || e.hurt_count > 0) return false;
  if (!e.state_seen.empty() || !e.does.empty()) return false;  // q37: a thing that is set (a door, a switch), or worked in its place, is the building's
  if (floor_of_x(e.lx) != floor_) return false;
  if (!e.called.empty() && kind_can_hurt(e.called)) return false;
  // What her hand has found of others she calls the same: a thing of that kind that would not come up, and none
  // that did, and the kind is not one to carry; one that did, and each is its own.
  int held = e.held_n, slipped = e.slips, failed = 0, came = e.held_n > 0 ? 1 : 0;
  if (!e.called.empty())
    for (const auto& o : mem_.entities) {
      if (o.id == e.id || o.same_as != kNoEntity || o.called != e.called) continue;
      if (!o.state_seen.empty()) {  // q37: a kind whose things are set is the building's
        if (why) *why = "kind";
        return false;
      }
      held += o.held_n;
      slipped += o.slips;
      if (o.too_heavy || o.too_big || o.stuck) failed++;
      if (o.held_n > 0) came++;
    }
  if (failed > 0 && came == 0) {
    if (why) *why = "kind";
    return false;
  }
  if (slipped >= 2 && slipped > held) {
    if (why) *why = "slips";
    return false;
  }
  // Never held one: only what looks small enough for her hand.
  if (held == 0) {
    float size = -1.f;
    for (QualityId q : e.stable()) {
      const auto& r = mem_.qs.rec(q);
      if (r.key == "size" && r.numeric) size = r.num;
    }
    if (size < 0.f || size > 0.14f) return false;  // (at most about 0.28 m across: her hand opens to 0.3)
  }
  return true;
}

bool Mind::bring_act(const Observation& obs, Intent& out) {
  NeedLead& l = lead_;
  const EntityId who = l.who;
  const std::string name = mem_.name_of(who);
  const std::string tn = mem_.name_of(l.thing);
  const Visible* pv = visible_of(who);
  auto eyes = [&](float x, float y, EntityId id) {
    lead_gaze_ = true;
    lead_gx_ = x;
    lead_gy_ = y;
    lead_gid_ = id;
  };
  auto give_up = [&](const std::string& said, const std::string& why) {
    bring_gave_up_++;
    l.bring = false;
    const auto& e = mem_.tag(l.thing);
    l.led = dist(l.x, l.y, e.lx, e.ly) > kLeadWait;
    l.best = 1e9f;
    l.best_at = clock_;
    to_say_.push_back(PendingSay{who, "", said + (l.led ? " Come with me, I will show you." : "")});
    journal_.log(now_, why + ": I " + (l.led ? "take " + name + " to it" : "show it to " + name) + " instead");
    return false;
  };
  if (l.stage == 0) {
    if (holding_ == l.thing) {
      l.stage = 1;
      l.tries = 0;  // q37: a grasp that held is no slip; what slips from here on counts afresh
      journal_.log(now_, "I have " + tn + ": I take it to " + name);
    } else {
      const auto& e = mem_.tag(l.thing);
      if (e.too_heavy) return give_up("It is too heavy for me to carry.", tn + " is too heavy for my hand");
      if (e.too_big) return give_up("It is too big for my hand.", tn + " is too big for my hand");
      if (e.stuck) return give_up("It does not come away.", tn + " is fixed");
      if (l.tries >= 2) return give_up("It keeps slipping from my hand.", tn + " keeps slipping from my hand");
      const Visible* tv = visible_of(l.thing);
      const float tx = tv ? tv->x : e.lx, ty = tv ? tv->y : e.ly;
      const float dt = dist(obs.x, obs.y, tx, ty);
      const float arm = (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f;
      if (door_first_ != kNoEntity) {  // q37: set down to open a door in her way: the door first
        out.act = Act::Wait;
        eyes(tx, ty, tv ? l.thing : kNoEntity);
        return true;
      }
      if (tv && reach_of(*tv) <= arm) {
        out.act = Act::Grasp;
        out.target = l.thing;
        out.tx = tv->x;
        out.ty = tv->y;
        out.lean = 1.f;
        grasping_ = l.thing;
        grasp_at_ = clock_;
        l.tries++;
        journal_.log(now_, "I take hold of " + tn + ", for " + name);
        eyes(tv->x, tv->y, l.thing);
        return true;
      }
      if (!tv && gone_from(obs, l.thing, tx, ty)) {
        l.bring = false;  // not where she saw it: the lead's own way with that
        return false;
      }
      if (dt < l.best - 0.2f) {
        l.best = dt;
        l.best_at = clock_;
      } else if (clock_ - l.best_at > kCallStuckTicks) {
        l.bring = false;  // getting no nearer: the lead's own way with that
        return false;
      }
      out.act = Act::Approach;
      out.target = l.thing;
      out.tx = tx;
      out.ty = ty;
      out.stop_at = 0.3f;
      eyes(tx, ty, l.thing);
      return true;
    }
  }
  if (l.stage == 1) {
    if (holding_ != l.thing) {  // it slipped on the way
      l.stage = 0;
      l.best = 1e9f;
      l.best_at = clock_;
      journal_.log(now_, tn + (door_first_ != kNoEntity ? " is set down while I open the door: I take it up again after" : " is out of my hand: I pick it up again"));
      return bring_act(obs, out);
    }
    if (l.trail.empty() || dist(l.trail.back().first, l.trail.back().second, obs.x, obs.y) >= 0.3f) {  // q37: her way, as in the lead
      l.trail.emplace_back(obs.x, obs.y);
      if (l.trail.size() > 24) l.trail.erase(l.trail.begin());
    }
    // q37: out of her sight, someone caught from the corner of her eye near where she left them is likely them.
    const Glimpse* gl = nullptr;
    if (!pv)
      for (const auto& g : glimpses_)
        if (g.person && dist(g.x, g.y, l.x, l.y) <= 4.f && (!gl || dist(g.x, g.y, obs.x, obs.y) < dist(gl->x, gl->y, obs.x, obs.y))) gl = &g;
    const float px = pv ? pv->x : gl ? gl->x : l.x, py = pv ? pv->y : gl ? gl->y : l.y;
    const float d = dist(obs.x, obs.y, px, py);
    if (pv && pv->distance <= 1.3f) {
      out.act = Act::Place;
      out.target = l.thing;
      const float k = d > 1e-3f ? 0.55f / d : 0.f;
      out.put_x = px + (obs.x - px) * k;
      out.put_y = py + (obs.y - py) * k;
      auto& e = mem_.entity(l.thing);
      e.lx = out.put_x;
      e.ly = out.put_y;
      e.last_place = place_;
      holding_ = kNoEntity;
      l.stage = 2;
      l.shown = true;
      l.shown_at = clock_;
      brought_++;
      to_say_.push_back(PendingSay{who, "", "Here is " + a_kind(l.kind) + "."});
      journal_.log(now_, "I set " + tn + " down by " + name);
      eyes(px, py, who);
      return true;
    }
    if (!pv && !gl && d <= 1.5f) {
      if (l.wait_since < 0) {
        l.wait_since = clock_;
        journal_.log(now_, name + " is not where I left them: I look round for them");
      }
      if (clock_ - l.wait_since > kLeadAnswerTicks) {
        out.act = Act::Place;
        out.target = l.thing;
        put_point(obs, 0.f, out.put_x, out.put_y);
        auto& e = mem_.entity(l.thing);
        e.lx = out.put_x;
        e.ly = out.put_y;
        e.last_place = place_;
        holding_ = kNoEntity;
        end_lead("I cannot find " + name + " where they were: I set " + tn + " down here", 1);
        return true;
      }
      // q37: a look round for them, the way she came first (they may have come after her), a quarter turn each
      // two ticks: closer than a metre her camera does not see them, so she looks from where she stands.
      float base = std::atan2(obs.y - l.y, obs.x - l.x);
      for (auto it = l.trail.rbegin(); it != l.trail.rend(); ++it)
        if (dist(it->first, it->second, obs.x, obs.y) >= 1.5f) {
          base = std::atan2(it->second - obs.y, it->first - obs.x);
          break;
        }
      const int k = static_cast<int>((clock_ - l.wait_since) / 2) % 4;
      const float a = base + 1.5707964f * static_cast<float>(k == 0 ? 0 : k == 1 ? 1 : k == 2 ? -1 : 2);
      out.act = Act::Wait;
      eyes(obs.x + 2.f * std::cos(a), obs.y + 2.f * std::sin(a), kNoEntity);
      return true;
    }
    l.wait_since = -1;
    out.act = Act::Approach;
    out.target = who;
    out.tx = px;
    out.ty = py;
    out.stop_at = 0.9f;
    eyes(px, py, pv ? who : kNoEntity);
    return true;
  }
  // Set down by them: their word, as at a thing she showed (lead_answer); after a while, the end.
  if (clock_ - l.shown_at > kLeadAnswerTicks) {
    end_lead(name + " said nothing of " + tn + ": I leave it with them", 4);
    return false;
  }
  out.act = Act::Wait;
  eyes(pv ? pv->x : l.x, pv ? pv->y : l.y, pv ? who : kNoEntity);
  return true;
}

int Mind::pick_switch(const Observation& obs, std::string& line) {
  NeedLead& l = lead_;
  // A switch in the room they are in: the light she has seen a switch work is the light of the room it is in. (q37:
  // by them when they said it, the room she stood in with them, else the room she last saw them in; kept for the
  // tries after the first.)
  if (l.light_room < 0) l.light_room = l.light_there >= 0.f ? place_ : mem_.tag(l.who).last_place;
  const PlaceId room = l.light_room;
  EntityId best = kNoEntity;
  float best_score = 1e9f;
  for (const auto& e : mem_.entities) {
    if (e.person || e.seen == 0 || e.same_as != kNoEntity || l.switches_tried.count(e.id) || floor_of_x(e.lx) != floor_ || e.last_place != room) continue;
    int rank;
    if (e.does == "light") rank = 0;  // found by her hand: it works the light
    else if (e.does.empty() && switch_state(e.state_seen) && (e.called.empty() || kind_fit(e.called, "light") >= kNeedFit)) rank = 1;  // a switch, not yet tried
    else continue;
    if (e.state_seen == "on") rank += 2;  // last seen on: the light it works was on then
    const float score = static_cast<float>(rank) * 1000.f + way_to(e.lx, e.ly, obs);
    if (score < best_score) {
      best_score = score;
      best = e.id;
    }
  }
  if (best == kNoEntity) {
    // q37: none she knows there: she looks for one by the room's doorways, where the switches she has seen were.
    const Room* r = mem_.room(room);
    bool by = r != nullptr && !r->doors.empty();
    for (const auto& d : mem_.entities) by = by || (r != nullptr && !d.person && d.seen > 0 && d.state_seen == "shut" && d.last_place == room);
    if (!by || !switches_by_doorways()) {
      if (!l.look_switch)
        journal_.log(now_, std::string("I know no switch for the light in ") + (r ? place_name(room) : std::string("the room ") + mem_.name_of(l.who) + " is in") + ", and " +
                               (!by ? "I know no doorway of it to look by" : "I do not know where switches are to look for one"));
      return -1;
    }
    l.look_switch = true;
    l.light = kNoEntity;
    l.light_at = -1;
    l.look_door = -1;
    if (l.look_until < 0) l.look_until = clock_ + 200;
    line = "I will look for the light switch.";
    journal_.log(now_, "I know no switch for the light in " + place_name(room) + "; the switches I have seen were each by a doorway: I look by its doorways, for " +
                           mem_.name_of(l.who));
    return 0;
  }
  l.look_switch = false;
  l.light = best;
  l.light_at = -1;
  l.best = 1e9f;
  l.best_at = clock_;
  line = "I will put the light on.";
  journal_.log(now_, std::string(mem_.tag(best).does == "light" ? "I know the switch for the light: " : "there is a switch that may work the light: ") + mem_.name_of(best) +
                         ", I press it for " + mem_.name_of(l.who));
  return 0;
}

bool Mind::light_act(const Observation& obs, Intent& out) {
  NeedLead& l = lead_;
  const EntityId who = l.who;
  const std::string name = mem_.name_of(who);
  const Visible* pv = visible_of(who);
  lead_gaze_ = true;
  lead_gid_ = kNoEntity;
  if (l.light == kNoEntity) {
    // q37: looking for the switch by the room's doorways. A switch she sees, of that room or where she stands in it,
    // is the one to try.
    const Visible* found = nullptr;
    for (const auto& vis : visible_) {
      if (!switch_state(vis.state) || l.switches_tried.count(vis.id)) continue;
      if (mem_.tag(vis.id).last_place != l.light_room && place_ != l.light_room) continue;
      if (!found || vis.distance < found->distance) found = &vis;
    }
    if (found != nullptr) {
      l.light = found->id;
      l.look_switch = false;
      l.light_at = -1;
      l.look_door = -1;
      l.best = 1e9f;
      l.best_at = clock_;
      journal_.log(now_, "there is a switch by the doorway: " + mem_.name_of(found->id) + ", I press it for " + name);
      return light_act(obs, out);
    }
    const Room* r = mem_.room(l.light_room);
    // Where to look: by each doorway of the room, and by each door she knows in it (a shut one is no opening to her
    // eyes), each kept by its spot.
    struct Spot {
      float mx, my, ax, ay, half;
      int key;
    };
    std::vector<Spot> spots;
    auto add_spot = [&](float mx, float my, float ax, float ay, float half) {
      for (const auto& sp : spots)
        if (dist(sp.mx, sp.my, mx, my) < 0.6f) return;
      spots.push_back(Spot{mx, my, ax, ay, half, static_cast<int>(std::lround(mx * 4.f)) * 100000 + static_cast<int>(std::lround(my * 4.f))});
    };
    if (r != nullptr) {
      for (const auto& dw : r->doors) {
        float ax = dw.x1 - dw.x0, ay = dw.y1 - dw.y0;
        const float al = std::sqrt(ax * ax + ay * ay);
        if (al > 1e-3f) add_spot(0.5f * (dw.x0 + dw.x1), 0.5f * (dw.y0 + dw.y1), ax / al, ay / al, 0.5f * al);
      }
      const float cx = 0.5f * (r->x0 + r->x1), cy = 0.5f * (r->y0 + r->y1);
      for (const auto& d : mem_.entities) {
        if (d.person || d.same_as != kNoEntity || d.seen == 0 || d.state_seen != "shut" || d.last_place != l.light_room) continue;
        const float nx = cx - d.lx, ny = cy - d.ly, nl = std::sqrt(nx * nx + ny * ny);
        if (nl > 1e-3f) add_spot(d.lx, d.ly, -ny / nl, nx / nl, 0.45f);
      }
    }
    auto none = [&]() {
      to_say_.push_back(PendingSay{who, "", "I could not find the light switch. Sorry."});
      end_lead("I looked by the doorways of " + place_name(l.light_room) + " for a switch for " + name + ", and found none", 4);
      return false;
    };
    if (r == nullptr || clock_ >= l.look_until) return none();  // (q37)
    const Spot* at = nullptr;
    for (const auto& sp : spots)
      if (sp.key == l.look_door) at = &sp;
    if (at == nullptr) {
      float bd = 1e9f;
      for (const auto& sp : spots) {
        if (l.doors_looked.count(sp.key)) continue;
        const float dd = dist(obs.x, obs.y, sp.mx, sp.my);
        if (dd < bd) {
          bd = dd;
          at = &sp;
        }
      }
      if (at == nullptr) return none();
      l.look_door = at->key;
      l.at_door_since = -1;
      l.best = 1e9f;
      l.best_at = clock_;
    }
    const float mx = at->mx, my = at->my, ax = at->ax, ay = at->ay, al = 2.f * at->half;
    float nx = -ay, ny = ax;  // into the room: toward its middle
    if ((0.5f * (r->x0 + r->x1) - mx) * nx + (0.5f * (r->y0 + r->y1) - my) * ny < 0.f) {
      nx = -nx;
      ny = -ny;
    }
    const float sx = mx + 0.8f * nx, sy = my + 0.8f * ny;  // where she stands to look
    if (l.at_door_since < 0 && dist(obs.x, obs.y, sx, sy) > 0.4f) {
      const float dd = dist(obs.x, obs.y, sx, sy);
      if (dd < l.best - 0.2f) {
        l.best = dd;
        l.best_at = clock_;
      } else if (clock_ - l.best_at > kCallStuckTicks) {
        l.doors_looked.insert(l.look_door);  // getting no nearer: the next doorway
        l.look_door = -1;
      }
      out.act = Act::Explore;
      out.tx = sx;
      out.ty = sy;
      lead_gx_ = mx;
      lead_gy_ = my;
      last_why_ = "looking for the light switch for " + name;
      return true;
    }
    if (l.at_door_since < 0) l.at_door_since = clock_;
    const int side = static_cast<int>((clock_ - l.at_door_since) / 3);  // the wall either side of it, three ticks each
    if (side >= 2) {
      l.doors_looked.insert(l.look_door);
      l.look_door = -1;
    }
    const float sg = side == 0 ? 1.f : -1.f, off = 0.5f * al + 0.4f;
    lead_gx_ = mx + sg * off * ax + 0.05f * nx;
    lead_gy_ = my + sg * off * ay + 0.05f * ny;
    out.act = Act::Wait;
    out.tx = lead_gx_;
    out.ty = lead_gy_;
    last_why_ = "looking for the light switch for " + name;
    return true;
  }
  const Visible* sv = visible_of(l.light);
  const auto& e = mem_.tag(l.light);
  const std::string sn = mem_.name_of(l.light);
  if (l.light_at >= 0) {
    if (clock_ <= l.light_at + 1) {  // what it did, seen the tick after
      out.act = Act::Wait;
      lead_gx_ = sv ? sv->x : e.lx;
      lead_gy_ = sv ? sv->y : e.ly;
      return true;
    }
    // What she did, as the switch itself shows it, and the light where she stands: on, and done; off (it was the
    // light of a lit room), and back as it was, and another.
    if (sv && sv->state == "off" && l.light_was >= 0.f && worked_state_ == "on" && !l.shown) {
      journal_.log(now_, sn + " put a light off, not on: I put it back, and try another");
      out = work(*sv, "");
      worked_ = l.light;
      worked_at_ = clock_;
      worked_light_ = obs.light;
      worked_state_ = "off";
      trying_ = false;
      l.switches_tried.insert(l.light);
      l.light_was = -1.f;
      return true;
    }
    if (sv && sv->state == "on" && worked_state_ == "off" && l.light_was >= 0.f && l.light_was < 0.5f && obs.light < 0.5f && !l.shown) {
      // q37: it went on, and the light where she stands did not: it works a light, but not this one. Back as it
      // was, and another.
      journal_.log(now_, sn + " went on, and the light here did not: it is not the switch for this light. I put it back, and try another");
      out = work(*sv, "");
      worked_ = l.light;
      worked_at_ = clock_;
      worked_light_ = obs.light;
      worked_state_ = "on";
      trying_ = false;
      l.switches_tried.insert(l.light);
      l.light_was = -1.f;
      return true;
    }
    if (l.light_was < 0.f) {  // put back: on to the next
      l.light = kNoEntity;
      l.light_at = -1;
      std::string line;
      if (pick_switch(obs, line) == 0) return light_act(obs, out);
      to_say_.push_back(PendingSay{who, "", "I could not put the light on. Sorry."});
      end_lead("I could not put the light on for " + name, 4);
      return false;
    }
    const bool lit = (sv && sv->state == "on" && obs.light >= 0.5f) || obs.light - l.light_was >= 0.3f;  // (q37: on where she stands)
    if (lit) {
      if (!l.shown) {
        l.shown = true;
        l.shown_at = clock_;
        lights_put_on_++;
        to_say_.push_back(PendingSay{who, "", "There, the light is on."});
        journal_.log(now_, "the light is on for " + name);
      }
      if (clock_ - l.shown_at > kLeadAnswerTicks) {
        end_lead("the light is on for " + name, 0);  // a need met, thanked or not
        return false;
      }
      out.act = Act::Wait;
      lead_gx_ = pv ? pv->x : l.x;
      lead_gy_ = pv ? pv->y : l.y;
      lead_gid_ = pv ? who : kNoEntity;
      return true;
    }
    l.switches_tried.insert(l.light);
    l.light = kNoEntity;
    l.light_at = -1;
    std::string line;
    if (pick_switch(obs, line) == 0) {
      journal_.log(now_, sn + " did not put the light on: I try another");
      return light_act(obs, out);
    }
    to_say_.push_back(PendingSay{who, "", "I could not put the light on. Sorry."});
    end_lead("I could not put the light on for " + name, 4);
    return false;
  }
  const float tx = sv ? sv->x : e.lx, ty = sv ? sv->y : e.ly;
  lead_gx_ = tx;
  lead_gy_ = ty;
  lead_gid_ = sv ? l.light : kNoEntity;
  const float arm = (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f;
  if (sv && reach_of(*sv) <= arm) {
    if (sv->state == "on" && obs.light >= 0.5f && l.light_there >= 0.f && l.light_there < 0.5f) {
      // q37: it was dark where they were, and this switch is on with the light here: not the switch for their light.
      journal_.log(now_, sn + " is on, and the light here with it: it is not the switch for the light where " + name + " is");
      l.switches_tried.insert(l.light);
      l.light = kNoEntity;
      l.light_at = -1;
      std::string line;
      if (pick_switch(obs, line) == 0) return light_act(obs, out);
      to_say_.push_back(PendingSay{who, "", "I could not put the light on. Sorry."});
      end_lead("I could not put the light on for " + name, 4);
      return false;
    }
    if (sv->state == "on" && obs.light >= 0.5f) {
      to_say_.push_back(PendingSay{who, "", "The light is on already."});
      end_lead("the light is on already for " + name, 4);
      return false;
    }
    out = work(*sv, "");
    worked_ = l.light;
    worked_at_ = clock_;
    worked_light_ = obs.light;
    worked_state_ = sv->state;
    trying_ = false;
    l.light_at = clock_;
    l.light_was = obs.light;
    journal_.log(now_, "I press " + sn + " to put the light on for " + name);
    return true;
  }
  const float dt = dist(obs.x, obs.y, tx, ty);
  if (dt < l.best - 0.2f) {
    l.best = dt;
    l.best_at = clock_;
  } else if (clock_ - l.best_at > kCallStuckTicks) {
    to_say_.push_back(PendingSay{who, "", "I cannot get to the switch. Sorry."});
    end_lead("I am getting no nearer to " + sn + ": I stop", 4);
    return false;
  }
  out.act = Act::Approach;
  out.target = l.light;
  out.tx = tx;
  out.ty = ty;
  out.stop_at = 0.3f;
  return true;
}

void Mind::states_override(const Observation& obs, Intent& intent) {
  if (!limbs_known_) return;
  // A switch she tried, that changed the light: back as it was.
  if (put_back_) {
    put_back_ = false;
    const Visible* v = visible_of(back_id_);
    const EntityId id = back_id_;
    back_id_ = kNoEntity;
    if (v && reach_of(*v) <= (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f && lead_.who == kNoEntity) {
      intent = work(*v, "");
      worked_ = id;
      worked_at_ = clock_;
      worked_light_ = obs.light;
      worked_state_ = v->state;
      trying_ = false;
      follow_acted_ = true;
      journal_.log(now_, "I put " + mem_.name_of(id) + " back as it was");
      return;
    }
  }
  const float arm = (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f;
  // q37: a thing set down to open a door in her way: the door, now her hand is free.
  if (door_first_ != kNoEntity) {
    const Visible* d = visible_of(door_first_);
    const EntityId id = door_first_;
    if (d && d->state == "shut" && reach_of(*d) <= arm && clock_ - door_first_since_ <= 5 && holding_ == kNoEntity) {
      journal_.log(now_, "my hand is free: I open " + mem_.name_of(id));
      intent = work(*d, "");
      worked_ = id;
      worked_at_ = clock_;
      worked_light_ = obs.light;
      worked_state_ = "shut";
      trying_ = false;
      doors_opened_++;
      door_first_ = kNoEntity;
      follow_acted_ = true;
      return;
    }
    if (!d || d->state != "shut" || clock_ - door_first_since_ > 5) door_first_ = kNoEntity;
  }
  // A thing in her hand with no one to bring it to: set down where she is.
  if (holding_ != kNoEntity && !(lead_.who != kNoEntity && lead_.bring && lead_.thing == holding_) && intent.act != Act::Say && intent.act != Act::Retreat) {
    Intent it;
    it.act = Act::Place;
    it.target = holding_;
    put_point(obs, 0.f, it.put_x, it.put_y);
    auto& e = mem_.entity(holding_);
    e.lx = it.put_x;
    e.ly = it.put_y;
    e.last_place = place_;
    journal_.log(now_, "I set " + mem_.name_of(holding_) + " down: there is no one to bring it to now");
    set_down_++;
    holding_ = kNoEntity;
    intent = it;
    follow_acted_ = true;
    return;
  }
  // A shut door in her way: she works its handle. Her body says where its way is blocked; there, what she sees
  // shut is what she opens. Not seen yet: her eyes go there.
  const bool going = moves_her(intent.act) || (intent.act == Act::Wait && moves_her(prev_intent_.act));
  if (going && obs.body.way_blocked && holding_ != kNoEntity) {
    // q37: a shut door in her way with her hand full (one gripper, one thing): she sets the thing down to open it,
    // and takes it up again after.
    for (const auto& v : visible_) {
      if (v.state != "shut" || reach_of(v) > arm || dist(v.x, v.y, obs.body.way_x, obs.body.way_y) > 1.2f) continue;
      Intent it;
      it.act = Act::Place;
      it.target = holding_;
      put_point(obs, -1.5707964f, it.put_x, it.put_y);  // beside her, out of the door's way
      auto& e = mem_.entity(holding_);
      e.lx = it.put_x;
      e.ly = it.put_y;
      e.last_place = place_;
      journal_.log(now_, mem_.name_of(v.id) + " is shut, in my way, and my hand is full: I set " + mem_.name_of(holding_) + " down to open it");
      holding_ = kNoEntity;
      door_first_ = v.id;
      door_first_since_ = clock_;
      intent = it;
      follow_acted_ = true;
      return;
    }
  }
  if (going && obs.body.way_blocked && holding_ == kNoEntity) {
    const Visible* door = nullptr;
    for (const auto& v : visible_) {
      if (v.state != "shut" || reach_of(v) > (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f ||
          dist(v.x, v.y, obs.body.way_x, obs.body.way_y) > 1.2f)
        continue;
      if (!door || reach_of(v) < reach_of(*door)) door = &v;
    }
    if (!door) {
      // Not seen clearly: something flat in the doorway, from the corner of her eye, she feels for a handle on.
      const Glimpse* g = nullptr;
      for (const auto& gl : glimpses_) {
        if (gl.person || dist(gl.x, gl.y, obs.body.way_x, obs.body.way_y) > 0.6f) continue;
        bool flat = false;
        for (const auto& q : gl.rough) flat = flat || (q.key == "shape" && q.tag == "flat");
        if (flat && (!g || dist(gl.x, gl.y, obs.x, obs.y) < dist(g->x, g->y, obs.x, obs.y))) g = &gl;
      }
      if (g != nullptr && dist(g->x, g->y, obs.x, obs.y) <= (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach + 0.3f) {
        Intent it;
        it.act = Act::Use;
        it.tx = g->x;
        it.ty = g->y;
        it.lean = 1.f;
        journal_.log(now_, "something flat is shut in the doorway in my way: I feel for its handle");
        intent = it;
        doors_opened_++;
        follow_acted_ = true;
        // q37: what opens is her record of the door there, if she has one; else what she sees open there after.
        EntityId rec = kNoEntity;
        float rd = 1.f;
        for (const auto& e : mem_.entities) {
          if (e.person || e.same_as != kNoEntity || e.seen == 0 || floor_of_x(e.lx) != floor_ ||
              !(e.state_seen == "shut" || e.state_seen == "open" || e.called == "door"))
            continue;
          const float d = dist(e.lx, e.ly, obs.body.way_x, obs.body.way_y);
          if (d < rd) {
            rd = d;
            rec = e.id;
          }
        }
        worked_at_ = clock_;
        worked_light_ = obs.light;
        worked_state_ = "shut";
        trying_ = false;
        worked_ = rec;
        worked_way_ = rec == kNoEntity;
        worked_wx_ = obs.body.way_x;
        worked_wy_ = obs.body.way_y;
        return;
      }
      way_gaze_ = true;
      way_gx_ = obs.body.way_x;
      way_gy_ = obs.body.way_y;
      if (intent.act == Act::Wait) intent = prev_intent_;  // still on her way: she looks at what stops her
    } else {
      bool knows = mem_.tag(door->id).does == "opens";
      for (const auto& e : mem_.entities) knows = knows || e.does == "opens";
      journal_.log(now_, knows ? mem_.name_of(door->id) + " is shut, in my way: I open it" : "something shut is in my way (" + mem_.name_of(door->id) + "): I try its handle");
      intent = work(*door, "");
      worked_ = door->id;
      worked_at_ = clock_;
      worked_light_ = obs.light;
      worked_state_ = "shut";
      trying_ = false;
      doors_opened_++;
      follow_acted_ = true;
      return;
    }
  }
  // q37: a shut door seen ahead on her way: she goes to it and opens it, as one does, before her body runs into it.
  // Ahead: seen clearly shut, within 3 m, no further than where she is going and in its direction (within 45
  // degrees). Once set on it she keeps to it while she is on her way; one she could not get to in 20 ticks she leaves
  // a while.
  if (going && holding_ == kNoEntity && obs.body.limbs.known) {
    const Intent& way = intent.act == Act::Wait ? prev_intent_ : intent;
    const float gx = way.tx, gy = way.ty, gd = dist(obs.x, obs.y, gx, gy);
    const Visible* door = nullptr;
    // Quest 27 (the user, 26 November: "Open a door while leading"): a door she set out to open, out of her sight now
    // (her eyes on whom she leads) and still shut as far as she knows, is kept to: she goes to where it is and looks
    // at it. The same for a door she knows to be shut on her way when her body finds no way on (stopped, and no
    // doorway in its way: on the headset its paths go round a shut door, and with none round, nowhere).
    auto keep_to = [&](EntityId d) {
      const auto& de = mem_.tag(d);
      follow_acted_ = true;
      way_gaze_ = true;
      way_gx_ = de.lx;
      way_gy_ = de.ly;
      if (door_kept_for_ != d) {
        door_kept_for_ = d;
        doors_kept_count_++;
      }
      Intent go;
      go.act = Act::Approach;
      go.target = d;
      go.tx = de.lx;
      go.ty = de.ly;
      go.stop_at = 0.3f;
      intent = go;
    };
    if (door_go_ != kNoEntity) {
      door = visible_of(door_go_);
      const bool shut_known = doors_kept_ && mem_.tag(door_go_).state_seen == "shut";
      if (door == nullptr && shut_known && clock_ - door_go_since_ <= 20) {
        if (door_kept_for_ != door_go_) journal_.log(now_, mem_.name_of(door_go_) + " is out of my sight, and shut as far as I know: I keep on to it");
        keep_to(door_go_);
        return;
      }
      if (door == nullptr && shut_known) {
        // q43b: its 20 ticks are over and she never saw it again: as a door in her sight that she could not get to,
        // she leaves it a while (else, her body still finding no way on, she set out for it again in the same tick,
        // and so every 21 ticks).
        door_skip_[door_go_] = clock_ + 300;
        journal_.log(now_, "I cannot get to " + mem_.name_of(door_go_) + " to open it: I leave it for now");
        door_go_ = kNoEntity;
      } else if (!door || !(door->state == "shut" || (shut_known && door->state.empty()))) {
        door_go_ = kNoEntity;
        door = nullptr;
      } else if (clock_ - door_go_since_ > 20) {
        door_skip_[door_go_] = clock_ + 300;
        journal_.log(now_, "I cannot get to " + mem_.name_of(door_go_) + " to open it: I leave it for now");
        door_go_ = kNoEntity;
        door = nullptr;
      }
    }
    if (door == nullptr && door_go_ == kNoEntity && doors_kept_ && obs.body.collision && !obs.body.way_blocked && gd > 0.5f) {
      // No way on: a door she knows to be shut, on her way (within 6 m, no further than where she is going and in its
      // direction, within 60 degrees), the nearest.
      EntityId best = kNoEntity;
      float bd = 6.f;
      for (const auto& e : mem_.entities) {
        if (e.person || e.seen == 0 || e.same_as != kNoEntity || e.state_seen != "shut" || floor_of_x(e.lx) != floor_) continue;
        const auto sk = door_skip_.find(e.id);
        if (sk != door_skip_.end() && clock_ < sk->second) continue;
        const float d = dist(obs.x, obs.y, e.lx, e.ly);
        if (d > bd || d > gd + 0.5f) continue;
        const float c = ((e.lx - obs.x) * (gx - obs.x) + (e.ly - obs.y) * (gy - obs.y)) / std::max(1e-3f, d * gd);
        if (c < 0.5f) continue;
        bd = d;
        best = e.id;
      }
      if (best != kNoEntity) {
        door_go_ = best;
        door_go_since_ = clock_;
        door_kept_for_ = kNoEntity;
        doors_ahead_++;
        journal_.log(now_, "my body finds no way on, and " + mem_.name_of(best) + " on my way is shut: I go and open it");
        door = visible_of(best);
        if (door == nullptr) {
          keep_to(best);
          return;
        }
      }
    }
    if (door == nullptr && gd > 0.5f) {
      for (const auto& v : visible_) {
        if (v.state != "shut" || !v.clear || v.distance > 3.f || v.distance > gd + 0.3f) continue;
        const auto sk = door_skip_.find(v.id);
        if (sk != door_skip_.end() && clock_ < sk->second) continue;
        const float c = ((v.x - obs.x) * (gx - obs.x) + (v.y - obs.y) * (gy - obs.y)) / std::max(1e-3f, v.distance * gd);
        if (c < 0.7071f) continue;
        if (!door || v.distance < door->distance) door = &v;
      }
      if (door != nullptr) {
        door_go_ = door->id;
        door_go_since_ = clock_;
        door_kept_for_ = kNoEntity;
        doors_ahead_++;
        journal_.log(now_, mem_.name_of(door->id) + " is shut, ahead on my way: I go and open it");
      }
    }
    if (door != nullptr) {
      follow_acted_ = true;
      if (reach_of(*door) <= arm) {
        intent = work(*door, "");
        worked_ = door->id;
        worked_at_ = clock_;
        worked_light_ = obs.light;
        worked_state_ = "shut";
        trying_ = false;
        doors_opened_++;
        door_go_ = kNoEntity;
        return;
      }
      Intent go;
      go.act = Act::Approach;
      go.target = door->id;
      go.tx = door->x;
      go.ty = door->y;
      go.stop_at = 0.3f;
      intent = go;
      return;
    }
  } else {
    door_go_ = kNoEntity;
  }
  // A switch she does not know, near, with nothing better to do: she tries it once, to see what it does. One she
  // calls by a name she has seen work, or once she has seen two work, she knows.
  const bool idle = (intent.act == Act::Explore || intent.act == Act::Wait) && lead_.who == kNoEntity && follow_.who == kNoEntity && affect_.tired <= 0.f &&
                    holding_ == kNoEntity && emergencies_.empty() && focus_ == kNoEntity && switches_learned_ < 2;
  if (!idle) {
    try_target_ = kNoEntity;
    return;
  }
  const Visible* sw = nullptr;
  for (const auto& v : visible_) {
    if (!switch_state(v.state) || v.distance > 2.5f) continue;
    const auto& e = mem_.tag(v.id);
    if (e.used > 0 || !e.does.empty()) continue;
    bool known = false;
    if (!e.called.empty())
      for (const auto& o : mem_.entities) known = known || (o.called == e.called && o.does == "light");
    if (known) continue;
    if (!sw || v.id == try_target_ || (sw->id != try_target_ && v.distance < sw->distance)) sw = &v;
  }
  if (!sw) {
    try_target_ = kNoEntity;
    return;
  }
  try_target_ = sw->id;
  follow_acted_ = true;
  if (reach_of(*sw) <= (obs.body.reach > 0.f ? obs.body.reach : kTouchRange) + obs.body.limbs.lean_reach - 0.02f) {
    intent = work(*sw, "");
    worked_ = sw->id;
    worked_at_ = clock_;
    worked_light_ = obs.light;
    worked_state_ = sw->state;
    trying_ = true;
    switches_tried_++;
    try_target_ = kNoEntity;
    journal_.log(now_, "I do not know what " + mem_.name_of(sw->id) + " does: I press it to see");
    return;
  }
  Intent go;
  go.act = Act::Approach;
  go.target = sw->id;
  go.tx = sw->x;
  go.ty = sw->y;
  go.stop_at = 0.3f;
  intent = go;
}

// q37: a thing she is going to is not where she saw it, by the rule her eyes keep for a known thing missing (Quest
// 7): near, well inside the view and nothing in front of it, not merely a frame missed, and beyond arm's length the
// depth seeing clear past its spot. Within arm's length the eyes are the judge, and they miss a thing a frame now
// and then, the first look at its spot after turning back to it as likely as any other (q37b: she turned from it to
// say "Here is", turned back, missed it that frame and told them it was not where she saw it): its spot in clear view
// without it two ticks running.
bool Mind::gone_from(const Observation& obs, EntityId id, float x, float y) {
  const float d = dist(obs.x, obs.y, x, y);
  if (d > 2.5f || !in_view(obs, x, y, 15.f)) return false;
  const auto& e = mem_.entity(id);
  const float size = size_on_record(mem_, e);
  if (hidden(obs, x, y, size)) return false;
  if (obs.scan.known() && d > kDepthJudgeRange) return now_ - e.last_seen > 1 && seen_past(obs, x, y, size);  // a frame missed is not enough
  if (gone_look_ != id || gone_look_at_ < now_ - 1) gone_looks_ = 0;  // a fresh look at its spot
  if (gone_look_ != id || gone_look_at_ != now_) gone_looks_++;       // (asked twice in one tick: one look)
  gone_look_ = id;
  gone_look_at_ = now_;
  return gone_looks_ >= 2;
}

// q37: where switches are, as her eyes have shown her: each one she has seen (on or off) by a doorway she knows on
// its floor (of any room: the room it is in may not have that doorway on its list yet), or by a door (a shut door is
// wall to her eyes, no opening), within 1.2 m. Two or more seen, and most of them so.
bool Mind::switches_by_doorways() const {
  int seen = 0, by = 0;
  for (const auto& e : mem_.entities) {
    if (e.person || e.same_as != kNoEntity || e.seen == 0 || !switch_state(e.state_seen)) continue;
    seen++;
    bool by_one = false;  // (not "near": windows.h makes that nothing)
    for (const auto& d : mem_.entities)
      if (!d.person && d.same_as == kNoEntity && d.seen > 0 && (d.state_seen == "shut" || d.state_seen == "open") && dist(d.lx, d.ly, e.lx, e.ly) <= 1.2f) by_one = true;
    for (const auto& r : mem_.rooms) {
      if (r.floor != floor_of_x(e.lx)) continue;
      for (const auto& dw : r.doors) {
        const float dx = dw.x1 - dw.x0, dy = dw.y1 - dw.y0, l2 = dx * dx + dy * dy;
        float u = l2 > 1e-6f ? ((e.lx - dw.x0) * dx + (e.ly - dw.y0) * dy) / l2 : 0.f;
        u = std::max(0.f, std::min(1.f, u));
        by_one = by_one || dist(e.lx, e.ly, dw.x0 + u * dx, dw.y0 + u * dy) <= 1.2f;
      }
    }
    if (by_one) by++;
  }
  return seen >= 2 && 2 * by >= seen;
}

// ---- Quest 24: the reflection lane (see Mind::set_reflection) ----

void Mind::reflect_say(const std::string& journal, const std::string& aloud) {
  // In her journal always; aloud in one short line when someone is within hearing, at most once a minute.
  journal_.log(now_, journal);
  if (aloud.empty() || clock_ - reflect_.said_at < kReflectSayEvery) return;
  // Not while someone needs her or something is wrong: nothing the lane finds outranks care, and a remark about what
  // she put off is no word for someone who is hurt.
  if (!reflect_free()) return;
  if (remark(aloud)) {
    reflect_.said_at = clock_;
    reflect_.said++;
  }
}

bool Mind::reflect_free() const {
  // Free to think about what she put off: nobody in serious need whom she has not answered yet or is helping (what
  // choose calls "someone needs me"), and nothing wrong. Otherwise her looks around are not only looks around (they
  // may find the one in need, or help), and nothing of the lane touches them.
  if (!emergencies_.empty()) return false;
  for (const auto& n : affect_.needs)
    if (n.serious() && (n.status == NeedStatus::Unasked || n.status == NeedStatus::Accepted || n.status == NeedStatus::Offered)) return false;
  return true;
}

bool Mind::reflect_can_take(const Later& L, const Observation& obs) const {
  // What the offer of a thing put off asks of it (choose), so that what the lane picks can become her goal: on this
  // floor, not at her feet, not feared or left be, not by a feared thing's berth or where her body fell; and not one
  // she has set out for three times already (tend_later lets that be).
  if (L.tries >= 3 || floor_of_x(L.x) != floor_) return false;
  float tx = L.x, ty = L.y;
  if (L.thing != kNoEntity) {
    const auto& e = mem_.tag(L.thing);
    if (e.specific_fear > virtues_.avoid_threshold() || leaving_be(L.thing) || gone_.count(L.thing)) return false;
    tx = e.lx;
    ty = e.ly;
    if (floor_of_x(tx) != floor_) return false;
    return dist(obs.x, obs.y, tx, ty) > 1.2f;
  }
  if (dist(obs.x, obs.y, tx, ty) < 0.6f) return false;
  for (const auto& e : mem_.entities) {
    if (e.seen == 0 || e.last_place != place_) continue;
    const float berth = berth_of(e);
    if (berth > 0.f && dist(e.lx, e.ly, tx, ty) < berth + 0.6f) return false;
  }
  for (const auto& hs : hazard_spots_)
    if (dist(hs.x, hs.y, tx, ty) < 2.f) return false;
  return true;
}

bool Mind::reflect_can_look(const EntityRecord& e) const {
  // As second_look has it: a thing she noted and never looked at up close, that she does not fear, has not left be
  // and has not set out for twice in vain; in a room she has been in.
  if (e.person || e.seen == 0 || e.same_as != kNoEntity || !noted(e.id) || looked_at(e)) return false;
  // And, as thing_to_look_at has it, not her dock (or a second record of it), and not one more of a kind she knows
  // (Quest 17: not a lead): the whim would not take her up to it, and a walk there ends in "looked into" with no look
  // up close (24 November, evening: one more brown box when she had handled four, found by the lane's tests' lives).
  if (e.id == mem_.dock || mem_.trait(e.id, "kind") == "dock" || known_by_kind(e)) return false;
  if (e.specific_fear > virtues_.avoid_threshold() || leaving_be(e.id) || gone_.count(e.id)) return false;
  auto lt = look_tries_.find(e.id);
  if (lt != look_tries_.end() && lt->second >= 2) return false;
  if (e.last_place == place_) return true;
  const Room* er = mem_.room(e.last_place);
  return er != nullptr && er->last_in >= 0;
}

void Mind::reflect_goal(const Intent& chosen, bool plain_look) {
  // A new goal, as the lane counts it. No thinking here: two counts.
  Reflection& r = reflect_;
  if (plain_look) {
    // A look around where she has been, for its own sake. One after another with nothing new (no new thing on
    // record, no new room) and no other goal between: she is only looking around. Not while someone needs her or
    // something is wrong: then a look around may find them, and the lane keeps out of it.
    if (!reflect_free()) {
      r.idle_looks = 0;
      r.idle_due = false;
      r.pass = 0;
      r.search_looks++;
      return;
    }
    if (!r.take_key.empty()) {
      // What she was to set out for was not chosen over a look around: its offer was not made, or what speaks
      // against going there (a feared thing by the spot) weighs more than its pull. Passed over for a while; the
      // lane goes on from this look.
      r.passed_over[r.take_key] = clock_ + kPassTicks;
      r.take_key.clear();
    }
    if (r.idle_looks == 0 || mem_.entities.size() != r.things || mem_.rooms.size() != r.rooms) {
      r.idle_looks = 0;
      r.things = mem_.entities.size();
      r.rooms = mem_.rooms.size();
    }
    r.idle_looks++;
    if (r.idle_looks >= kIdleLooks && r.pass == 0 && r.found.empty() && r.take_key.empty() && clock_ >= r.rest_until) r.idle_due = true;
    return;
  }
  // Something else to do: not idle. A pass over what she put off is not wanted now, what she was to set out for
  // waits for the next time she is free, and a rest is over.
  r.idle_looks = 0;
  r.idle_due = false;
  r.pass = 0;
  r.take_key.clear();
  r.rest_until = -1;
  r.rest_len = 0;
  // One thing set out for again and again: a walk to a thing (not to a person: that is care, with its own two
  // tries; not to her dock or the stairs: her battery's and her way's), chosen again within kChainGap of the last
  // time without having got there. At kChainTimes: this is not working.
  if ((chosen.act != Act::Approach && chosen.act != Act::ApproachCautiously) || chosen.target == kNoEntity) return;
  const auto& e = mem_.tag(chosen.target);
  if (e.person || chosen.target == mem_.dock || stairs_go(chosen.target) != 0 || chosen.home) return;
  if (go_later_now_ || lead_.who != kNoEntity) return;  // told to, or for someone: not hers to leave
  ReflectChain* c = nullptr;
  for (auto& k : r.chains)
    if (k.act == chosen.act && k.target == chosen.target) c = &k;
  if (c == nullptr) {
    if (r.chains.size() >= 8) r.chains.erase(r.chains.begin());  // the oldest goes: only of late
    r.chains.push_back(ReflectChain{chosen.act, chosen.target, clock_, 0});
    c = &r.chains.back();
  }
  if (clock_ - c->last > kChainGap) c->times = 0;
  c->last = clock_;
  c->times++;
  if (c->times >= kChainTimes) {
    ReflectFinding f;
    f.kind = kFoundLeave;
    f.thing = chosen.target;
    f.times = c->times;
    r.found.push_back(f);
    c->times = 0;
  }
}

void Mind::reflect_arrived() {
  if (!has_goal_ || goal_.target == kNoEntity) return;
  for (auto& k : reflect_.chains)
    if (k.act == goal_.act && k.target == goal_.target) k.times = 0;
}

void Mind::reflect_step(const Observation& obs) {
  // The lane's work of this tick: at most kReflectSteps records or list entries looked at, whatever she is doing.
  Reflection& r = reflect_;
  int budget = kReflectSteps;
  if (r.idle_due && r.pass == 0) {
    // Noticed: only looking around. A pass over what she put off begins: her list for when she is free first.
    r.idle_due = false;
    r.idle_fired++;
    r.pass = 1;
    r.cursor = 0;
    r.best_d = 1e9f;
    r.best_key.clear();
    r.best_thing = kNoEntity;
    r.other_floor_set = false;
  }
  if (r.pass == 1) {
    for (; budget > 0 && r.cursor < later_.size(); ++r.cursor, --budget, ++r.steps) {
      const Later& L = later_[r.cursor];
      const float ix = L.thing != kNoEntity ? mem_.tag(L.thing).lx : L.x, iy = L.thing != kNoEntity ? mem_.tag(L.thing).ly : L.y;
      if (floor_of_x(ix) != floor_) {
        // On another floor: the nearest such floor, for when nothing on this one is left.
        const int f = floor_of_x(ix);
        if (L.tries < 3 && (!r.other_floor_set || std::abs(f - floor_) < std::abs(r.other_floor - floor_))) {
          r.other_floor = f;
          r.other_floor_set = true;
        }
        continue;
      }
      if (!reflect_can_take(L, obs)) continue;
      const auto po = r.passed_over.find(L.key);
      if (po != r.passed_over.end() && clock_ < po->second) continue;
      const float d = dist(obs.x, obs.y, ix, iy);
      if (d < r.best_d) {
        r.best_d = d;
        r.best_key = L.key;
      }
    }
    if (r.cursor >= later_.size()) {
      if (!r.best_key.empty()) {
        ReflectFinding f;
        f.kind = kFoundLater;
        f.key = r.best_key;
        r.found.push_back(f);
        r.pass = 0;
      } else {
        r.pass = 2;  // nothing of her list to set out for on this floor: the things she noted
        r.cursor = 0;
        r.best_d = 1e9f;
      }
    }
  }
  if (r.pass == 2) {
    for (; budget > 0 && r.cursor < mem_.entities.size(); ++r.cursor, --budget, ++r.steps) {
      const auto& e = mem_.entities[r.cursor];
      if (!reflect_can_look(e)) continue;
      const auto pt = r.passed_things.find(e.id);
      if (pt != r.passed_things.end() && clock_ < pt->second) continue;  // given its turn of late
      if (floor_of_x(e.lx) != floor_) {
        const int f = floor_of_x(e.lx);
        if (!r.other_floor_set || std::abs(f - floor_) < std::abs(r.other_floor - floor_)) {
          r.other_floor = f;
          r.other_floor_set = true;
        }
        continue;
      }
      // This room's first, then the nearest.
      const float d = dist(obs.x, obs.y, e.lx, e.ly) + (e.last_place == place_ ? 0.f : 1000.f);
      if (d < r.best_d) {
        r.best_d = d;
        r.best_thing = e.id;
      }
    }
    if (r.cursor >= mem_.entities.size()) {
      ReflectFinding f;
      if (r.best_thing != kNoEntity) {
        f.kind = kFoundNoted;
        f.thing = r.best_thing;
      } else if (r.other_floor_set && wish_dir() == 0) {
        f.kind = kFoundFloor;
        f.floor = r.other_floor;
      } else {
        f.kind = kFoundRest;
      }
      r.found.push_back(f);
      r.pass = 0;
    }
  }
}

void Mind::take_reflections(const Observation& obs) {
  // What the lane found, taken in at the start of a tick in the order found. Each is checked against what is true
  // now: a tick or more has passed since it was found.
  Reflection& r = reflect_;
  // What she is to set out for: off her list or not to be set out for any more, it is let go at once; a look around
  // chosen over it passes it over (reflect_goal); and with no goal at all for kTakeTicks after the look she was on
  // (she finishes what she is at, Quest 11; nothing is on offer then, a look around neither), it is passed over too.
  if (!r.take_key.empty()) {
    const Later* take = nullptr;
    for (const auto& x : later_)
      if (x.key == r.take_key) take = &x;
    if (take == nullptr) {
      r.take_key.clear();  // looked into on the way, or let go: nothing to set out for
    } else if (!reflect_can_take(*take, obs)) {
      r.passed_over[r.take_key] = clock_ + kPassTicks;  // not to be set out for any more (she is at it, or it is let be)
      r.take_key.clear();
    } else if (has_goal_) {
      r.take_until = clock_ + kTakeTicks;
    } else if (clock_ > r.take_until) {
      r.passed_over[r.take_key] = clock_ + kPassTicks;
      r.take_key.clear();
    }
  }
  if (r.found.empty()) return;
  const std::vector<ReflectFinding> found = std::move(r.found);
  r.found.clear();
  for (const auto& f : found) {
    if (f.kind == kFoundLeave) {
      // Set out for again and again, and never there: left for later (his word), on her list with the reason, let
      // be a while (twice as long each time it comes to this again).
      if (f.thing == kNoEntity || f.thing >= static_cast<EntityId>(mem_.entities.size()) || leaving_be(f.thing)) continue;
      const auto& e = mem_.tag(f.thing);
      if (e.person || f.thing == mem_.dock) continue;  // nothing the lane finds outranks care or her battery
      const int again = r.left_times[f.thing]++;
      leave_be_until_[f.thing] = clock_ + 3 * kLeaveBeTicks * (Tick{1} << (std::min)(again, 3));
      r.left_until[f.thing] = leave_be_until_[f.thing];
      const std::string name = mem_.name_of(f.thing);
      const std::string key = "left " + std::to_string(f.thing);
      if (later_keys_.insert(key).second)
        later_.push_back(Later{f.thing, e.lx, e.ly, name + ", which I set out for " + std::to_string(f.times) + " times and did not get to", obs.t, key, clock_});
      if (has_goal_ && goal_.target == f.thing && (goal_.act == Act::Approach || goal_.act == Act::ApproachCautiously)) {
        abandon_goal_habit();  // not her choice's doing: no credit or blame
        has_goal_ = false;
        later_pursuing_ = false;
      }
      r.left++;
      reflect_say("I have set out for " + name + " " + std::to_string(f.times) + " times and not got there: this is not working. I leave it for later",
                  "I keep trying to get to " + name + " and cannot. I will leave it for now.");
      continue;
    }
    // The rest answer "only looking around": not when she has found something to do since, or something new, and
    // not while someone needs her or something is wrong.
    if (!reflect_free()) {
      r.idle_looks = 0;
      continue;
    }
    if (r.idle_looks < kIdleLooks) continue;
    if (mem_.entities.size() != r.things || mem_.rooms.size() != r.rooms) {
      r.idle_looks = 0;
      continue;
    }
    if (f.kind == kFoundLater) {
      const Later* L = nullptr;
      for (const auto& x : later_)
        if (x.key == f.key) L = &x;
      if (L == nullptr || !reflect_can_take(*L, obs)) continue;  // gone from her list, or not to be set out for now: the next looks find another
      r.take_key = f.key;
      r.take_until = clock_ + kTakeTicks;
      r.idle_looks = 0;
      reflect_say("I am only looking around, and nothing here is new: time for what I put off, the nearest first: " + L->what,
                  "Nothing new here. I will go and see about something I put off.");
    } else if (f.kind == kFoundNoted) {
      if (f.thing >= static_cast<EntityId>(mem_.entities.size()) || !reflect_can_look(mem_.tag(f.thing))) continue;
      const auto& e = mem_.tag(f.thing);
      const std::string name = mem_.name_of(f.thing);
      interest_[f.thing] = kWhim;
      r.passed_things[f.thing] = clock_ + kPassTicks;  // its turn: not again for a while, looked at or not
      r.took_noted++;
      r.idle_looks = 0;
      if (e.last_place != place_) {
        // In another room: the whim alone waits for a lead back to that room, which may never come. So it goes on
        // her list for when she is free, with the reason, and that is now: she sets out for it as for anything she
        // put off.
        const std::string key = "noted " + std::to_string(f.thing);
        if (later_keys_.insert(key).second)
          later_.push_back(Later{f.thing, e.lx, e.ly, name + ", which I noted in " + place_name(e.last_place) + " and never looked at up close", obs.t, key, clock_});
        for (const auto& L : later_)
          if (L.key == key && reflect_can_take(L, obs)) {
            r.take_key = key;
            r.take_until = clock_ + kTakeTicks;
          }
      }
      reflect_say("I am only looking around, and nothing here is new: time for a look at " + name + ", which I noted" +
                      (e.last_place != place_ ? " in " + place_name(e.last_place) : "") + " and never looked at up close",
                  "Nothing new here. I will have a look at " + name + ".");
    } else if (f.kind == kFoundFloor) {
      if (wish_dir() != 0 || f.floor == floor_) continue;
      wish_floor_ = f.floor;
      wish_at_ = clock_;
      wish_why_ = "to see about what I put off there";
      r.floors++;
      r.idle_looks = 0;
      reflect_say("I am only looking around, and nothing I put off is left on this floor: what is left is on " + floor_words(f.floor) + ". I go there when I can",
                  "Nothing new here. What I put off is on " + floor_words(f.floor) + ".");
    } else if (f.kind == kFoundRest) {
      r.rest_len = r.rest_len <= 0 ? kRestTicks : (std::min)(kRestMost, 2 * r.rest_len);
      r.rest_until = clock_ + r.rest_len;
      r.rests++;
      r.idle_looks = 0;
      reflect_say("I am only looking around, and nothing I put off is left: I rest a while", "Nothing new here, and nothing I put off is left. I will rest a while.");
    }
  }
}

}  // namespace tifa
