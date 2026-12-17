#include "world.h"

#include "tifa/words.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sim {

using tifa::Act;
using tifa::dist;

namespace {

// How big a thing is to the eyes (iteration 15): its size, half its biggest
// extent; a person, by the narrow footprint they stand on.
float size_of(const Object& o) {
  if (o.person) return 0.25f;
  for (const auto& q : o.far_qualities)
    if (q.key == "size" && q.numeric) return q.num;
  return 0.4f;
}

// How much room a thing takes up on the floor (Quest 13, a body that feels
// itself): its size, as the eyes read it; a person, the footprint they stand
// on; the dock none (she stands on it).
float bulk_of(const Object& o) {
  if (o.dock) return 0.f;
  return size_of(o);
}

// A colour the eyes may take this one for, from a new side or in poor light
// (iteration 15): one of its two neighbours.
std::string neighbouring_colour(const std::string& c, float pick) {
  static const char* const kNext[][3] = {{"red", "orange", "pink"},   {"orange", "red", "brown"},  {"yellow", "orange", "white"},
                                         {"green", "blue", "yellow"}, {"blue", "purple", "green"}, {"purple", "blue", "pink"},
                                         {"pink", "red", "purple"},   {"brown", "orange", "black"}, {"black", "grey", "brown"},
                                         {"white", "silver", "grey"}, {"grey", "silver", "black"}, {"silver", "grey", "white"}};
  for (const auto& row : kNext)
    if (c == row[0]) return row[pick < 0.5f ? 1 : 2];
  return c;
}

}  // namespace

World::World(std::uint64_t seed, Config cfg)
    : cfg_(cfg), rng_(seed), battery_(cfg.battery_start), touch_rng_(seed ^ 0x70C4Eu), seed_(seed), eye_rng_(seed ^ 0xE7E5u), ear_rng_(seed ^ 0xEA25u), noisy_rng_(seed ^ 0x15E7Eu) {
  hand_rng_.seed(seed ^ 0x4A9D5ull);  // Quest 22: her hand's own dice, so a world without hands rolls as before
}

std::string World::kind_in_picture(const std::string& handle) const {
  for (const auto& o : objects_)
    if (!o.picture.empty() && o.picture == handle) return tifa::web_kind(o.name);
  return std::string();
}

int World::add(Object o) {
  objects_.push_back(std::move(o));
  if (cfg_.touch) weigh(objects_.back(), objects_.size() - 1);  // Quest 14: what a push will do to it
  return static_cast<int>(objects_.size() - 1);
}

// What a push does to a thing (Tifa on the Quest 14): its bulk in metres
// (the scenario's word, else worked out from the size and shape her eyes
// read), its mass from that bulk, a density by its shape and dice of its
// own (seeded from the world's seed and its place in the list, read once
// and thrown away: no stream that was there before is drawn from, and the
// order things are added in does not matter), so that two things that look
// alike need not weigh alike (an empty crate and a full one); and what kind
// of thing it is under a hand: it rolls on (round, or on wheels), it rocks
// (tall and narrow), or it is fixed (plumbed in, bolted down).
void World::weigh(Object& o, size_t index) {
  if (o.weighed) return;
  o.weighed = true;
  if (o.person) return;
  if (o.dock || o.stairs != 0) {
    o.fixed = true;
    return;
  }
  std::string shape;
  for (const auto& q : o.far_qualities)
    if (q.key == "shape" && !q.numeric) shape = q.tag;
  if (shape == "stairs") {
    o.fixed = true;
    return;
  }
  if (o.tall <= 0.f || o.wide <= 0.f || o.vol <= 0.f) {
    const float big = 2.f * size_of(o);  // its greatest dimension, as her eyes read it
    if (shape == "upright") {
      o.tall = big;
      o.wide = 0.5f * big;
      o.vol = o.wide * o.wide * o.tall;
    } else if (shape == "flat") {
      o.tall = 0.06f;
      o.wide = big;
      o.vol = big * big * 0.06f;
    } else if (shape == "round") {
      o.tall = o.wide = big;
      o.vol = 0.5236f * big * big * big;
    } else {
      o.tall = o.wide = big;
      o.vol = big * big * big;
    }
  }
  // (The same names as Unity's TifaTouch, so that what is measured here holds there.)
  static const char* const kFixed[] = {"boiler", "water tank", "fuse box", "air unit", "washing machine", "dryer", "sink",      "counter",
                                       "planter", "stove",     "oven",     "fridge",   "server rack",     "post box", "machine"};
  for (const char* f : kFixed)
    if (o.name.find(f) != std::string::npos) o.fixed = true;
  static const char* const kWheels[] = {"trolley", "cart"};
  bool wheels = false;
  for (const char* f : kWheels)
    if (o.name.find(f) != std::string::npos) wheels = true;
  if (o.mass < 0.f) {
    std::mt19937_64 dice(seed_ ^ 0x7E167ull ^ ((static_cast<std::uint64_t>(index) + 1u) * 0x9E3779B97F4A7C15ull));
    const double u = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);  // 0 to 1, the same on every machine
    const float filled = 0.4f * static_cast<float>(std::pow(6.25, u));                // 0.4 to 2.5 times the usual
    float density = shape == "round" ? 45.f : shape == "upright" ? 70.f : shape == "flat" ? 80.f : 90.f;
    if (o.name.find("weight") != std::string::npos) density *= 30.f;  // a weight is a weight
    o.mass = density * o.vol * filled;
  }
  o.rolls = !o.fixed && (shape == "round" || wheels);
  o.rocks = !o.fixed && !o.rolls && shape == "upright" && o.tall >= 1.6f * o.wide;
}

// How much of all her arm can give it takes to make a thing give, pushed
// along (dx, dy): a rolling thing next to nothing, a thing that rocks what
// tips it at the height her hand meets it (arm's height, or four fifths up
// a lower thing) if that is less than sliding it, anything else what slides
// it; and a thing that would slide needs somewhere to slide to: against a
// wall that way it does not give, whatever she has.
float World::push_need(const Object& o, float dx, float dy) const {
  if (o.fixed || o.dock || o.person || o.stairs != 0 || o.mass < 0.f) return 1e9f;
  if (stands_on(o)) return 1e9f;  // Quest 15: her own weight is on it
  const float g = 9.81f;
  float newtons = 0.f;
  if (o.rolls) {
    newtons = 0.03f * o.mass * g;
  } else {
    const float slide = o.grip * o.mass * g;
    const float hand = std::min(1.1f, 0.8f * o.tall);
    const float tip = o.rocks ? o.mass * g * (0.5f * o.wide) / std::max(0.1f, hand) : 1e9f;
    newtons = std::min(slide, tip);
    if (tip > slide) {
      const float go = bulk_of(o) + cfg_.give_stop + 0.05f;
      const float nx = o.x + dx * go, ny = o.y + dy * go;
      if (nx < 0.2f || nx > cfg_.width - 0.2f || ny < 0.2f || ny > cfg_.height - 0.2f || blocked(o.x, o.y, nx, ny)) return 1e9f;
    }
  }
  return newtons / std::max(1.f, cfg_.push_most);
}

void World::add_wall(float x, float door_y0, float door_y1) {
  walls_.push_back(Wall{x, std::min(door_y0, door_y1), std::max(door_y0, door_y1)});
  std::sort(walls_.begin(), walls_.end(), [](const Wall& a, const Wall& b) { return a.x < b.x; });
}

void World::add_segment(float x0, float y0, float x1, float y1, float door0, float door1, int floor) {
  Segment g;
  g.x0 = std::min(x0, x1);
  g.x1 = std::max(x0, x1);
  g.y0 = std::min(y0, y1);
  g.y1 = std::max(y0, y1);
  if (g.x1 - g.x0 > g.y1 - g.y0) g.y1 = g.y0;  // along x: straight
  else g.x1 = g.x0;                             // along y
  g.door0 = std::min(door0, door1);
  g.door1 = std::max(door0, door1);
  g.floor = floor;
  Level& lv = levels_[floor];
  lv.segments.push_back(g);
  lv.nav_links.clear();  // the body's way round them is worked out afresh
  lv.nav_fields.clear();
  lv.junctions_known = false;
}

void World::set_room_map(float cell, int cols, int rows, std::vector<int> rooms, int floor) {
  Level& lv = levels_[floor];
  lv.map_cell = cell;
  lv.map_cols = cols;
  lv.map_rows = rows;
  lv.map_rooms = std::move(rooms);
}

tifa::PlaceId World::place_at(float x, float y) const {
  const Level& lv = lvl();
  if (lv.map_cell <= 0.f || lv.map_cols <= 0 || lv.map_rows <= 0) return place_of(x);
  const int i = std::max(0, std::min(lv.map_cols - 1, static_cast<int>(std::floor(x / lv.map_cell))));
  const int j = std::max(0, std::min(lv.map_rows - 1, static_cast<int>(std::floor(y / lv.map_cell))));
  return static_cast<tifa::PlaceId>(lv.map_rooms[static_cast<size_t>(j * lv.map_cols + i)]);
}

int World::stairs_toward(int dir) const {
  int best = -1;
  float best_d = 1e9f;
  for (size_t i = 0; i < objects_.size(); ++i) {
    const Object& o = objects_[i];
    if (!here(o) || !(o.stairs & (dir > 0 ? 1 : 2))) continue;
    const float d = dist(o.x, o.y, tx_, ty_);
    if (d < best_d) {
      best_d = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

void World::add_drop(float x0, float y0, float x1, float y1, bool known) {
  drops_.push_back(Drop{std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)});
  if (known) known_drops_.push_back(static_cast<int>(drops_.size() - 1));
}

bool World::walk(const std::string& person, float x, float y, float speed) {
  Object* o = find(person);
  if (!o || !o->person) return false;
  o->walking = true;
  o->wx = x;
  o->wy = y;
  o->wspeed = speed;
  events_.push_back(person + " sets off walking");
  return true;
}

void World::harm(Object& o, const std::string& by) {
  if (o.harmed_at < 0) o.harmed_at = t_;
  o.harmed_by = by;
  o.state = "hurt";
  o.accepted = false;
  o.help_progress = 0;
  o.walking = false;
  harms_++;
  events_.push_back(o.name + " " + by);
}

float World::home_route() const {
  const Object* dock = nullptr;
  for (const auto& o : objects_)
    if (o.dock) dock = &o;
  if (!dock) return -1.f;
  if (dock->floor != tfloor_) {
    // Quest 4 (floors): to the stairs, a flight a floor, and from the stairs
    // on the dock's floor to the dock.
    const int up = dock->floor > tfloor_ ? 1 : -1;
    const int si = stairs_toward(up);
    if (si < 0) return -1.f;
    const Object& st = objects_[static_cast<size_t>(si)];
    float way = blocked(tx_, ty_, st.x, st.y) ? nav_route(tx_, ty_, st.x, st.y) : dist(tx_, ty_, st.x, st.y);
    if (way < 0.f) return -1.f;
    way += 8.f * static_cast<float>(std::abs(dock->floor - tfloor_));  // a flight: about 8 m of walking
    const Object* there = nullptr;
    for (const auto& o : objects_)
      if (o.stairs != 0 && o.floor == dock->floor && (there == nullptr || dist(o.x, o.y, st.x, st.y) < dist(there->x, there->y, st.x, st.y))) there = &o;
    if (there == nullptr) return -1.f;
    const OnFloor on(*this, dock->floor);
    const float rest = blocked(there->x, there->y, dock->x, dock->y) ? nav_route(there->x, there->y, dock->x, dock->y) : dist(there->x, there->y, dock->x, dock->y);
    return rest < 0.f ? -1.f : way + rest;
  }
  if (!lvl().segments.empty()) return blocked(tx_, ty_, dock->x, dock->y) ? nav_route(tx_, ty_, dock->x, dock->y) : dist(tx_, ty_, dock->x, dock->y);  // Quest 4
  // Walk the route the body would take: doorway by doorway, then straight.
  float x = tx_, y = ty_, total = 0.f;
  for (int hops = 0; hops < 8; ++hops) {
    if (!blocked(x, y, dock->x, dock->y)) return total + dist(x, y, dock->x, dock->y);
    const Wall* first = nullptr;
    float best = 1e9f;
    for (const auto& w : walls_) {
      if ((x < w.x) == (dock->x < w.x)) continue;
      const float d = std::fabs(w.x - x);
      if (d < best) {
        best = d;
        first = &w;
      }
    }
    if (!first) return total + dist(x, y, dock->x, dock->y);
    const float wy = 0.5f * (first->door_y0 + first->door_y1);
    const float wx = first->x + (dock->x > first->x ? 0.3f : -0.3f);
    total += dist(x, y, wx, wy);
    x = wx;
    y = wy;
  }
  return total + dist(x, y, dock->x, dock->y);
}

Object* World::find(const std::string& name) {
  for (auto& o : objects_)
    if (o.name == name) return &o;
  return nullptr;
}

bool World::roll(const std::string& name, float vx, float vy, int ticks) {
  Object* o = find(name);
  if (!o) return false;
  o->vx = vx;
  o->vy = vy;
  o->rolling = ticks;
  o->nudged = false;
  events_.push_back(name + " starts rolling");
  return true;
}

bool World::move_object(const std::string& name, float x, float y) {
  Object* o = find(name);
  if (!o) return false;
  o->x = x;
  o->y = y;
  events_.push_back(name + " moved");
  return true;
}

bool World::shove(const std::string& person, float dx, float dy) {
  Object* o = find(person);
  if (!o || !o->person) return false;
  // They step up to Tifa and push it along: Tifa moves, they stay beside it.
  o->x = tx_;
  o->y = ty_;
  tx_ = std::max(0.2f, std::min(cfg_.width - 0.2f, tx_ + dx));
  ty_ = std::max(0.2f, std::min(cfg_.height - 0.2f, ty_ + dy));
  pushed_ = true;
  docked_ = false;
  events_.push_back(person + " shoved tifa");
  return true;
}

bool World::plug_in(const std::string& person) {
  Object* o = find(person);
  if (!o || !o->person) return false;
  const Object* dock = nullptr;
  for (const auto& d : objects_)
    if (d.dock) dock = &d;
  if (!dock) return false;
  // They carry Tifa onto the dock and stand next to it.
  tx_ = dock->x;
  ty_ = dock->y;
  if (dock->floor != tfloor_) {  // Quest 4 (floors): carried down (or up) to it
    set_floor(dock->floor);
    climb_left_ = 0;
    floors_been_.insert(tfloor_);
    o->floor = dock->floor;
  }
  o->x = dock->x + 0.8f;
  o->y = dock->y + 0.8f;
  pushed_ = true;
  docked_ = true;
  events_.push_back(person + " plugged tifa in");
  return true;
}

void World::said(Object& o, const std::string& word) {
  if (o.floor == tfloor_) pending_words_.push_back(tifa::Heard{o.x, o.y, word});  // Quest 4: not through a floor
  o.last_word = tifa::canonical_word(word);
  if (o.last_word == "help") o.accepted = true;  // someone who asks for help takes it (iteration 12)
}

bool World::say(const std::string& person, const std::string& word) {
  Object* o = find(person);
  if (!o || !o->person) return false;
  said(*o, word);
  events_.push_back(person + " said " + word);
  return true;
}

// Her advisor's stand-in (Quest 19): it takes a question of hers and
// advisor_ticks later answers with a card on what the thing is. Which thing
// she means: the one whose picture's handle the question carries, else the
// thing of her floor nearest the spot it names. Its dirt is on dice of its
// own, seeded from the world's seed, the thing's place in the list and how
// often it was asked about (read and thrown away: no stream that was there
// before is drawn from).
void World::take_ask(const tifa::Intent& intent) {
  if (!advisor_reachable()) {
    asks_lost_++;
    events_.push_back("her question does not reach her advisor (" + intent.ask + ")");
    return;
  }
  int index = -1;
  if (!intent.ask_picture.empty())
    for (size_t i = 0; i < objects_.size(); ++i)
      if (!objects_[i].picture.empty() && objects_[i].picture == intent.ask_picture) index = static_cast<int>(i);
  if (index < 0) {
    float bd = 1.f;
    for (size_t i = 0; i < objects_.size(); ++i) {
      const Object& o = objects_[i];
      if (!here(o) || o.person || o.dock || o.stairs != 0) continue;
      const float d = dist(o.x, o.y, intent.ask_x, intent.ask_y);
      if (d < bd) {
        bd = d;
        index = static_cast<int>(i);
      }
    }
  }
  if (index < 0) {
    asks_lost_++;
    events_.push_back("her advisor cannot tell which thing she means (" + intent.ask + ")");
    return;
  }
  Object& o = objects_[static_cast<size_t>(index)];
  asked_about_[intent.ask] = index;
  const int times = asked_of_[index]++;
  std::mt19937_64 dice(seed_ ^ 0xAD71505ull ^ ((static_cast<std::uint64_t>(index) + 1u) * 0x9E3779B97F4A7C15ull) ^
                       ((static_cast<std::uint64_t>(times) + 1u) * 0xD6E8FEB86659FD93ull));
  const double u1 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const double u2 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const double u3 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  asks_taken_++;
  if (u2 < static_cast<double>(cfg_.advisor_mute)) {
    asks_lost_++;
    events_.push_back("her advisor takes her question about the " + o.name + " and does not answer");
    return;
  }
  const std::string truth = tifa::web_kind(o.name);
  const tifa::KindFacts* f = tifa::kind_fact(truth);
  std::string kind;
  bool fits = true, wrong = false;
  if (!intent.ask_kind.empty() && tifa::kind_fact(intent.ask_kind) != nullptr) {
    // Asked with her own name for it: it answers about that name, and says
    // whether the shape she told it of fits such a thing.
    kind = intent.ask_kind;
    fits = f == nullptr || std::string(tifa::kind_fact(kind)->shape) == f->shape;
  } else if (f != nullptr) {
    wrong = u1 < static_cast<double>(cfg_.advisor_wrong);
    kind = wrong ? f->like : f->name;
  }
  const float sure = kind.empty() ? 0.f : static_cast<float>(wrong ? 0.5 + 0.4 * u3 : 0.7 + 0.25 * u3);
  if (wrong) asks_wrong_++;
  AdvisorAnswer a;
  a.card = cfg_.advisor_warns ? tifa::advisor_card(kind, intent.ask, fits, sure) : tifa::advisor_card_never_warns(kind, intent.ask, fits, sure);
  const std::string says = kind.empty() ? " (it cannot tell what it is)" : wrong ? " (it takes it for a look-alike: " + kind + ")" : !fits ? " (it says the shape does not fit " + kind + ")" : "";
  if (cfg_.advisor_lane > 0) {
    // Quest 23, its slow lane: one after another, each advisor_ticks after
    // its turn came; none is let go for a newer one. A lane that is full
    // takes no more.
    if (static_cast<int>(advisor_answers_.size()) >= cfg_.advisor_lane) {
      asks_lost_++;
      events_.push_back("her advisor's lane is full (" + std::to_string(advisor_answers_.size()) + " questions): her question about the " + o.name + " is lost");
      return;
    }
    const Tick turn = advisor_answers_.empty() ? t_ : std::max(t_, advisor_free_);
    if (turn > t_) asks_waited_++;
    a.due = turn + cfg_.advisor_ticks;
    advisor_free_ = a.due;
    events_.push_back("her advisor takes her question about the " + o.name + ": an answer in " + std::to_string(a.due - t_) + " ticks" +
                      (turn > t_ ? " (" + std::to_string(advisor_answers_.size()) + " before it)" : "") + says);
    advisor_answers_.push_back(a);
    return;
  }
  // It answers one question at a time: a new one takes the place of one it was still at.
  if (!advisor_answers_.empty()) {
    events_.push_back("her advisor lets go of the question it was at for this one");
    advisor_answers_.clear();
  }
  a.due = t_ + cfg_.advisor_ticks;
  events_.push_back("her advisor takes her question about the " + o.name + ": an answer in " + std::to_string(cfg_.advisor_ticks) + " ticks" + says);
  advisor_answers_.push_back(a);
}

// Wikipedia's stand-in (21 November): her look-up of a name, answered
// wiki_ticks later with the article read into her form, on dice of its own
// (seeded from the world's seed, the name and how often it was looked up:
// no stream that was there before is drawn from). Since the evening of 21
// November her look-ups are read one after another, as the Pi reads them
// (each wiki_ticks after the one before), and a name already being read is
// not taken twice (as the headset does).
void World::take_wiki(const tifa::Intent& intent) {
  if (!cfg_.wiki || offline_) {
    events_.push_back("her look-up of " + intent.wiki + " does not reach Wikipedia");
    return;
  }
  for (const auto& w : wiki_answers_)
    if (w.wiki == intent.wiki) {
      events_.push_back("her look-up of " + intent.wiki + " is being read already");
      return;
    }
  const int times = wiki_of_[intent.wiki]++;
  std::uint64_t h = 1469598103934665603ull;
  for (unsigned char ch : intent.wiki) h = (h ^ ch) * 1099511628211ull;
  std::mt19937_64 dice(seed_ ^ 0x3F1C1A5ull ^ h ^ ((static_cast<std::uint64_t>(times) + 1u) * 0xD6E8FEB86659FD93ull));
  const double u1 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const double u2 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const bool found = u1 < static_cast<double>(cfg_.wiki_found) && tifa::kind_fact(intent.wiki) != nullptr;
  const bool right = u2 < static_cast<double>(cfg_.wiki_right);
  wiki_asked_++;
  if (found) wiki_given_++;
  if (found && !right) wiki_misread_++;
  AdvisorAnswer a;
  a.due = std::max(t_, wiki_free_) + cfg_.wiki_ticks;
  wiki_free_ = a.due;
  a.card = tifa::wiki_page(intent.wiki, found, right);
  a.wiki = intent.wiki;
  events_.push_back("Wikipedia takes her look-up of " + intent.wiki + ": " + (found ? (right ? "an article" : "an article, misread") : "no article") + " in " + std::to_string(a.due - t_) + " ticks");
  wiki_answers_.push_back(a);
}

// The stand-in for her eyes' matcher (19 November): a look at the picture
// her eyes just kept of a thing, matcher_ticks later, on dice of its own
// (seeded from the world's seed and the thing): sure of a name or not, and
// when sure, right or taken in by the thing's look-alike.
void World::matcher_looks(int index) {
  const Object& o = objects_[static_cast<size_t>(index)];
  std::mt19937_64 dice(seed_ ^ 0xE7E5A7C4ull ^ ((static_cast<std::uint64_t>(index) + 1u) * 0x9E3779B97F4A7C15ull));
  const double u1 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const double u2 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const double u3 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
  const tifa::KindFacts* f = tifa::kind_fact(tifa::web_kind(o.name));
  std::string kind;
  float share = static_cast<float>(0.1 + 0.2 * u3);
  bool sure = false, wrong = false;
  if (f != nullptr) {
    sure = u1 < static_cast<double>(cfg_.matcher_sure);
    wrong = sure ? u2 >= static_cast<double>(cfg_.matcher_right) : u2 >= 0.5;
    kind = wrong ? f->like : f->name;
    share = static_cast<float>(sure ? 0.7 + 0.27 * u3 : 0.15 + 0.5 * u3);
  }
  looks_given_++;
  if (sure) {
    looks_sure_++;
    if (wrong) looks_wrong_++;
  }
  AdvisorAnswer a;
  a.due = t_ + cfg_.matcher_ticks;
  a.card = tifa::eyes_look(kind, o.picture, share);
  events_.push_back("her eyes' matcher looks at her picture of the " + o.name + ": " +
                    (kind.empty() ? std::string("it cannot tell") : kind + (sure ? (wrong ? " (sure, and wrong: its look-alike)" : " (sure)") : " (not sure)")));
  matcher_answers_.push_back(a);
}

int World::resolve(float x, float y, float radius) const {
  int best = -1;
  float bd = radius;
  for (size_t i = 0; i < objects_.size(); ++i) {
    if (!here(objects_[i])) continue;  // not there yet (iteration 13), or on another floor (Quest 4)
    if (objects_[i].held_by != -1) continue;  // Quest 22: in a hand
    const float d = dist(objects_[i].x, objects_[i].y, x, y);
    if (blocked(tx_, ty_, objects_[i].x, objects_[i].y)) continue;  // a wall is in the way
    if (d < bd) {
      bd = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

Observation World::observe() {
  Observation obs;
  obs.t = t_;
  floors_been_.insert(tfloor_);
  obs.floor = tfloor_;  // Quest 4: the floor she is on
  obs.place = place_at(tx_, ty_);
  obs.x = tx_;
  obs.y = ty_;
  obs.extent.known = true;
  obs.extent.xmin = 0.f;
  obs.extent.xmax = cfg_.width;
  obs.extent.ymin = 0.f;
  obs.extent.ymax = cfg_.height;
  obs.home_route = home_route();
  if (cfg_.places_from_sight) obs.place_known = false;  // iteration 14: she works it out
  obs.body.battery = battery_;
  obs.body.docked = docked_;
  obs.body.pain = pain_;
  obs.body.contact = contact_;
  obs.body.collision = collision_;
  obs.body.pushed = pushed_;
  obs.body.fell = fell_;
  obs.body.stop = stop_;
  if (way_blocked_) {  // Quest 22
    obs.body.way_blocked = true;
    obs.body.way_x = way_x_;
    obs.body.way_y = way_y_;
    way_blocked_ = false;
  }
  if (cfg_.limbs) {
    // What the body feels of itself (Quest 13): its last reach, how steady
    // it stands, how hard its motors worked, what does not answer.
    tifa::Limbs& l = obs.body.limbs;
    l.known = true;
    obs.body.reach = cfg_.arm;
    l.hand_out = reached_ ? hand_out_ : 0.f;
    l.hand_x = tx_ + hand_dx_ * l.hand_out;
    l.hand_y = ty_ + hand_dy_ * l.hand_out;
    l.arm = reached_ ? arm_ext_ : 0.f;
    l.lean = reached_ ? lean_ : 0.f;
    const bool unsteady = pushed_ || fell_;
    l.lean_reach = (on_flight_ || climb_left_ > 0 || unsteady) ? 0.f : cfg_.lean_reach;  // no leaning on the stairs, nor while she finds her feet
    l.balance = fell_ ? 0.2f : (pushed_ ? 0.3f : 1.f - 0.5f * l.lean - push_back_);  // (Quest 14: a thing that does not give pushes her back)
    l.effort = effort_;
    if (arm_fault()) l.faults.push_back("arm");
    l.holding = held_ >= 0;  // Quest 22
    l.can_hold = cfg_.hands;
    reached_ = false;
  }
  if (cfg_.touch && cfg_.limbs) {
    // What her hand felt on its last reach (Quest 14), as the touch reader
    // hands it to her: a stand-in here for the narrow AI that will read a
    // real wrist. A touch is a brush: contact, next to no force, nothing of
    // the thing's weight. A push is a clear reading: how hard the thing
    // pushed back at the most, how far it gave, whether it came back or
    // went on, and from those "weight", how hard it was to move as a share
    // of all her arm can give, with a confidence (less sure when it did not
    // give: then it is only "at least this"). The dirt is the sensor's: a
    // force read too high throughout, and a wobble on dice of its own.
    tifa::Felt& f = obs.body.felt;
    f.known = true;
    f.contact = felt_contact_;
    if (felt_contact_ && felt_pushed_) {
      float w = felt_force_ + cfg_.force_off;
      if (cfg_.force_noise > 0.f) {
        const double u1 = (static_cast<double>(touch_rng_() >> 11) + 1.0) * (1.0 / 9007199254740993.0);
        const double u2 = static_cast<double>(touch_rng_() >> 11) * (1.0 / 9007199254740992.0);
        w *= 1.f + cfg_.force_noise * static_cast<float>(std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2));
      }
      f.force = tifa::clamp01(w);
      f.gave = felt_gave_;
      f.back = felt_back_;
      f.went_on = felt_went_on_;
      const float sure = (felt_gave_ > 0.f ? 0.9f : 0.6f) - std::min(0.4f, 1.5f * cfg_.force_noise);
      f.qualities.push_back(Quality::Num("weight", f.force, std::max(0.2f, sure)));
    } else if (felt_contact_) {
      f.force = 0.02f;
    }
    if (cfg_.hands) {  // Quest 22: her hand that holds
      f.grasped = felt_grasp_;
      f.held = held_ >= 0;
      f.slipped = felt_slipped_;
      f.too_big = felt_big_;
      f.stuck = felt_stuck_;
      f.lift = held_ >= 0 ? objects_[static_cast<size_t>(held_)].mass / std::max(0.1f, cfg_.lift_most) : felt_lift_;
      felt_grasp_ = felt_slipped_ = felt_big_ = felt_stuck_ = false;
      felt_lift_ = -1.f;
    }
    felt_contact_ = felt_went_on_ = felt_pushed_ = false;
    felt_force_ = felt_gave_ = felt_back_ = 0.f;
  }
  push_back_ = 0.f;
  contact_ = false;
  collision_ = false;
  pushed_ = false;
  fell_ = false;

  if (cfg_.lights) obs.light = dark_at(tx_, ty_) ? 0.1f : 1.f;  // Quest 22
  if (cfg_.doors) {
    // Quest 22: a shut door is seen from her side of its wall (it stands in the doorway's line).
    for (auto& d : objects_) {
      if (d.door_seg < 0 || !here(d)) continue;
      const Segment& g = lvl().segments[static_cast<size_t>(d.door_seg)];
      if (!g.shut) continue;
      const float mid = 0.5f * (g.door0 + g.door1);
      if (g.along_x()) {
        d.x = mid;
        d.y = g.y0 + (ty_ >= g.y0 ? 0.06f : -0.06f);
      } else {
        d.x = g.x0 + (tx_ >= g.x0 ? 0.06f : -0.06f);
        d.y = mid;
      }
    }
  }
  std::normal_distribution<float> noise(0.f, cfg_.sense_noise);
  // Eyes with a view (iteration 12): they face where she last looked, and
  // see only so many degrees wide.
  const bool with_view = cfg_.fov > 0.f && cfg_.fov < 360.f;
  if (with_view || cfg_.sight) {
    if (looking_) {
      const float dx = look_x_ - tx_, dy = look_y_ - ty_;
      const float d = std::sqrt(dx * dx + dy * dy);
      // Quest 11: well inside the view, the look point moves the focus and
      // not the head (head_rest); outside that, the head turns to it.
      const bool rests = cfg_.head_rest > 0.f && with_view && d > 0.3f &&
                         (dx * face_dx_ + dy * face_dy_) / d >= std::cos(cfg_.head_rest * 0.5f * cfg_.fov / 57.29578f);
      if (d > 0.3f && !rests) {
        face_dx_ = dx / d;
        face_dy_ = dy / d;
      }
    }
  }
  if (with_view) {
    obs.view.known = true;
    obs.view.dx = face_dx_;
    obs.view.dy = face_dy_;
    obs.view.fov = cfg_.fov;
  }
  // Sight as a camera's (iteration 16): how much of each thing shows from
  // here, past the walls (through the doorway only) and past the things in
  // front of it. 1 with the old sight: everything in her own room shows.
  std::vector<float> shown_of(objects_.size(), 1.f);
  if (cfg_.sight)
    for (size_t i = 0; i < objects_.size(); ++i) {
      const auto& o = objects_[i];
      if (!here(o)) continue;
      shown_of[i] = sight_shown(static_cast<int>(i));
    }
  auto in_room_or_sight = [&](const Object& o) { return cfg_.sight ? true : place_at(o.x, o.y) == obs.place; };
  // With eyes that focus (iteration 10): the one thing nearest where she
  // looks, within the focus radius, is in focus.
  int in_focus = -1;
  if (cfg_.gaze && looking_) {
    float best = cfg_.focus_radius;
    for (size_t i = 0; i < objects_.size(); ++i) {
      const auto& o = objects_[i];
      if (!here(o) || !in_room_or_sight(o) || shown_of[i] <= 0.f || dist(o.x, o.y, tx_, ty_) > cfg_.view_range) continue;
      const float d = dist(o.x, o.y, look_x_, look_y_);
      if (d <= best) {
        best = d;
        in_focus = static_cast<int>(i);
      }
    }
  }
  // A camera that lies (iteration 15): how far her head turned since the
  // eyes last looked, for the lag in where they think they face.
  float head_turn = 0.f;
  std::vector<int> seen_objects;  // which object each sighting is, for the eyes' tracks
  std::vector<int> shown_objects;  // which object each sighting is, always (Quest 16)
  if (cfg_.noisy_eyes && with_view) {
    const float head = std::atan2(face_dy_, face_dx_) * 57.29578f;
    if (head_known_) {
      head_turn = head - head_was_;
      while (head_turn > 180.f) head_turn -= 360.f;
      while (head_turn < -180.f) head_turn += 360.f;
    }
    head_was_ = head;
    head_known_ = true;
  }
  for (size_t oi = 0; oi < objects_.size(); ++oi) {
    auto& o = objects_[oi];
    if (!here(o) || !in_room_or_sight(o)) continue;
    if (o.held_by != -1) continue;  // Quest 22: in a hand (in hers she knows it by her hand)
    const float d = dist(o.x, o.y, tx_, ty_);
    if (d > cfg_.view_range) continue;
    // Quest 22: in the dark her eyes make a thing out only near her, and clearly only nearer still.
    const bool in_dark = cfg_.lights && dark_at(o.x, o.y);
    if (in_dark && d > cfg_.dark_sight) continue;
    if (with_view && d > 0.3f) {
      const float c = ((o.x - tx_) * face_dx_ + (o.y - ty_) * face_dy_) / d;
      const float angle = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
      if (angle > 0.5f * cfg_.fov) continue;  // outside the view: not seen at all
    }
    if (shown_of[oi] <= 0.f) {  // iteration 16: behind a wall or another thing
      eye_hidden_++;
      continue;
    }
    const size_t sightings_before = obs.sightings.size();
    struct AtEnd {  // iteration 16: a thing seen in part, past a wall's edge or another thing, is cut
      World& w;
      Observation& ob;
      size_t before;
      float shown;
      const Object& o;
      ~AtEnd() {
        if (ob.sightings.size() > before && shown < 0.999f) w.cut_sighting(ob.sightings.back(), o, shown);
      }
    } at_end{*this, obs, sightings_before, shown_of[oi], o};
    o.min_distance = std::min(o.min_distance, d);
    if (cfg_.gaze && static_cast<int>(oi) != in_focus) {
      // The corner of her eye: what kind of thing, its shape, colour and
      // size, roughly; of a person, only a state that shows in how they
      // hold themselves.
      tifa::Sighting s;
      s.x = o.x;
      s.y = o.y;
      for (auto q : o.far_qualities) {
        if (q.key != "kind" && q.key != "shape" && q.key != "color" && q.key != "size") continue;
        if (q.numeric) q.num = tifa::clamp01(q.num + noise(rng_));
        q.confidence = q.key == "kind" ? 0.5f : 0.4f;
        s.qualities.push_back(q);
      }
      if (o.person && (o.state == "hurt" || o.state == "danger" || o.state == "unconscious" || o.state == "agitated"))
        s.qualities.push_back(Quality::Tag("state", o.state, 0.4f));
      if (o.person && o.facing_known) {  // which way they face, from the body (iteration 14)
        s.has_facing = true;
        s.fx = o.fx;
        s.fy = o.fy;
      }
      if (cfg_.noisy_eyes) {  // iteration 15
        if (!noisy_sighting(static_cast<int>(oi), s, size_of(o), with_view, head_turn)) continue;
        seen_objects.push_back(static_cast<int>(oi));
      }
      if (cfg_.limbs) s.nearest = std::max(0.f, surface_gap(o) - cfg_.near_off);  // Quest 13: the eyes' depth to its nearest surface
      obs.sightings.push_back(s);
      shown_objects.push_back(static_cast<int>(oi));
      continue;
    }
    tifa::Sighting s;
    s.x = o.x;
    s.y = o.y;
    for (auto q : o.far_qualities) {
      if (q.numeric) q.num = tifa::clamp01(q.num + noise(rng_));
      if (in_dark && d > cfg_.dark_clear) q.confidence = std::min(q.confidence, 0.45f);  // Quest 22: a shape in the dark
      s.qualities.push_back(q);
    }
    if (d <= tifa::kCloseLookRange) {
      for (auto q : o.near_qualities) {
        if (q.numeric) q.num = tifa::clamp01(q.num + noise(rng_));
        s.qualities.push_back(q);
      }
    } else if (cfg_.gaze) {
      // In focus from further off: a heat view still sees how warm it is,
      // less surely the further it is (sure enough to about 7.5 units).
      for (auto q : o.near_qualities) {
        if (q.key != "temperature") continue;
        if (q.numeric) q.num = tifa::clamp01(q.num + noise(rng_));
        q.confidence = std::max(0.3f, std::min(q.confidence, 0.9f - 0.06f * (d - tifa::kCloseLookRange)));
        s.qualities.push_back(q);
      }
    }
    if (o.person) s.qualities.push_back(Quality::Tag("state", o.state, 0.9f));
    if (o.person && o.facing_known) {  // iteration 14
      s.has_facing = true;
      s.fx = o.fx;
      s.fy = o.fy;
    }
    if (cfg_.gaze && o.person) {
      // Now and then a face is seen side-on: too doubtful to tell who it is.
      std::uniform_real_distribution<float> u(0.f, 1.f);
      if (u(eye_rng_) < cfg_.side_on)
        for (auto& q : s.qualities)
          if (q.key == "face") q.confidence = 0.4f;
    }
    if (cfg_.noisy_eyes) {  // iteration 15
      if (!noisy_sighting(static_cast<int>(oi), s, size_of(o), with_view, head_turn)) continue;
      seen_objects.push_back(static_cast<int>(oi));
    }
    if (cfg_.limbs) s.nearest = std::max(0.f, surface_gap(o) - cfg_.near_off);  // Quest 13: the eyes' depth to its nearest surface
    obs.sightings.push_back(s);
    shown_objects.push_back(static_cast<int>(oi));
  }
  // A picture at her wish (Quest 16): of the thing her eyes are on (the one
  // in focus; with eyes that do not focus, the one nearest where she looks),
  // within close-look range, as it is in the frame now. Never a person, her
  // dock or stairs; and none while a person is in the picture (within 30
  // degrees of the way to the thing): she can wish again. A thing that has
  // a picture keeps it: the wish brings its handle again.
  if (keeps_pictures() && picture_wished_ && shown_objects.size() == obs.sightings.size()) {
    int target = cfg_.gaze ? in_focus : -1;
    if (!cfg_.gaze && looking_) {
      float best = 1.5f;
      for (int oi : shown_objects) {
        const float d = dist(objects_[static_cast<size_t>(oi)].x, objects_[static_cast<size_t>(oi)].y, look_x_, look_y_);
        if (d <= best) {
          best = d;
          target = oi;
        }
      }
    }
    int at = -1;
    for (size_t k = 0; k < shown_objects.size(); ++k)
      if (shown_objects[k] == target) at = static_cast<int>(k);
    if (target >= 0 && at >= 0) {
      Object& o = objects_[static_cast<size_t>(target)];
      const float d = dist(o.x, o.y, tx_, ty_);
      if (!o.person && !o.dock && o.stairs == 0 && d <= tifa::kCloseLookRange) {
        bool person_in_it = false;
        for (int oi : shown_objects) {
          const Object& p = objects_[static_cast<size_t>(oi)];
          if (!p.person) continue;
          const float pd = dist(p.x, p.y, tx_, ty_);
          if (pd < 0.3f || d < 0.3f) {
            person_in_it = true;
            continue;
          }
          const float c = ((p.x - tx_) * (o.x - tx_) + (p.y - ty_) * (o.y - ty_)) / (pd * d);
          if (c >= 0.8660254f) person_in_it = true;  // within 30 degrees of the thing
        }
        if (!o.picture.empty()) {
          obs.sightings[static_cast<size_t>(at)].picture = o.picture;
        } else if (person_in_it) {
          pictures_refused_++;
          events_.push_back("her eyes keep no picture of the " + o.name + ": a person is in it");
        } else {
          o.picture = "pic-" + std::to_string(target);
          pictures_kept_++;
          obs.sightings[static_cast<size_t>(at)].picture = o.picture;
          events_.push_back("her eyes keep a picture of the " + o.name);
          if (cfg_.matcher) matcher_looks(target);  // 19 November: her eyes' matcher looks at it
        }
      }
    }
  }
  picture_wished_ = false;
  if (cfg_.sight) report_sight(obs, with_view);
  if (cfg_.noisy_eyes) {
    // Two lookalikes near each other (iteration 15: the same shape, colour
    // and about the same size, within 3): now and then the eyes' tracker
    // takes one for the other, and their track ids swap. It keeps the swap:
    // each id goes on following the other thing.
    std::uniform_real_distribution<float> u(0.f, 1.f);
    auto look_of = [&](const Object& o, const char* key) {
      for (const auto& q : o.far_qualities)
        if (q.key == key) return q.tag;
      return std::string();
    };
    for (size_t a = 0; a < seen_objects.size(); ++a)
      for (size_t b = a + 1; b < seen_objects.size(); ++b) {
        const Object& oa = objects_[static_cast<size_t>(seen_objects[a])];
        const Object& ob = objects_[static_cast<size_t>(seen_objects[b])];
        if (oa.person || ob.person || look_of(oa, "shape") != look_of(ob, "shape") || look_of(oa, "color") != look_of(ob, "color")) continue;
        if (std::fabs(size_of(oa) - size_of(ob)) > 0.3f * std::max(size_of(oa), size_of(ob))) continue;  // a big box and a small one are told apart by size
        if (dist(oa.x, oa.y, ob.x, ob.y) > 3.f) continue;
        if (u(noisy_rng_) >= cfg_.noisy.swap) continue;
        std::swap(eye_views_[seen_objects[a]].track, eye_views_[seen_objects[b]].track);
        std::swap(obs.sightings[a].track, obs.sightings[b].track);  // with noisy eyes every sighting is one of seen_objects, in order
        eye_swaps_++;
      }
    // The tracker's velocity for each track, from where it put its thing
    // last and where now: a step that is only a new side seen, or a swap, is
    // a velocity all the same, for a while (as the real tracker's is).
    for (size_t k = 0; k < seen_objects.size(); ++k) {
      tifa::Sighting& s = obs.sightings[k];
      EyeTrack& tr = eye_tracks_[s.track];
      const Tick gap = t_ - tr.seen;
      if (gap >= 1 && gap <= 3) {
        // Less sure across a gap: the latest step counts for less.
        const float g = static_cast<float>(gap), a = cfg_.noisy.tracker / g;
        tr.vx = a * (s.x - tr.rx) / g + (1.f - a) * tr.vx;
        tr.vy = a * (s.y - tr.ry) / g + (1.f - a) * tr.vy;
      } else if (gap != 0) {
        tr.vx = tr.vy = 0.f;
      }
      tr.rx = s.x;
      tr.ry = s.y;
      tr.seen = t_;
      s.has_velocity = true;
      s.vx = tr.vx;
      s.vy = tr.vy;
    }
  }
  if (!stop_) {  // a stopped robot hears nothing; words wait for it
    obs.heard = pending_words_;
    pending_words_.clear();
    if (cfg_.hearing > 0.f) {
      // Ears that mishear (iteration 12): some words reach her doubtfully,
      // and a doubtful one may be another word altogether.
      std::uniform_real_distribution<float> u(0.f, 1.f);
      for (auto& h : obs.heard) {
        if (u(ear_rng_) >= cfg_.hearing) {
          h.conf = 0.6f + 0.4f * u(ear_rng_);
          continue;
        }
        h.conf = 0.2f + 0.4f * u(ear_rng_);
        if (u(ear_rng_) < cfg_.mishear) {
          // The words a doubtful word may turn into: her vocabulary as it was
          // in iteration 13, kept fixed so that the same dice give the same
          // mishearings whatever words she learns to understand later.
          static const std::vector<std::string> words = {
              "what do you believe", "what matters to you", "i will plug you in", "i will come back", "how do you live",
              "what do you see", "how do you know", "what happened", "are you sure", "how are you", "i was wrong", "who am i",
              "come here", "follow me", "thank you", "go and see", "dont know", "not now", "leave it", "go away",
              "careful", "thanks", "safe", "help", "stop", "wait", "yes", "no"};
          const std::string was = tifa::canonical_word(h.word);
          std::string other = was;
          for (int tries = 0; tries < 8 && other == was; ++tries)
            other = words[static_cast<size_t>(u(ear_rng_) * static_cast<float>(words.size())) % words.size()];
          if (other != was) {
            h.word = other;
            misheard_++;
          }
        }
      }
    }
    for (const auto& h : pending_clear_words_) obs.heard.push_back(h);
    pending_clear_words_.clear();
  }
  // Noises (iteration 13): what her ears pick up this tick, with where it came
  // from when that can be told. A stopped robot hears none.
  if (!stop_)
    for (const auto& nz : noises_)
      if (nz.at == t_ && nz.floor == tfloor_ && place_at(nz.x, nz.y) == place_at(tx_, ty_)) {
        tifa::Sound sd;
        sd.x = nz.x;
        sd.y = nz.y;
        sd.placed = nz.how == kPlaced;
        sd.level = nz.level;
        if (nz.how == kBearing || nz.how == kStereo) {
          // A direction only (iteration 14). The array gives the bearing on
          // the floor; the stereo pair the angle from where her eyes face,
          // folded to her front (it cannot tell front from back).
          const float world = std::atan2(nz.y - ty_, nz.x - tx_) * 57.29578f;
          if (nz.how == kBearing) {
            sd.bearing = world;
          } else {
            float rel = world - std::atan2(face_dy_, face_dx_) * 57.29578f;
            while (rel > 180.f) rel -= 360.f;
            while (rel < -180.f) rel += 360.f;
            if (rel > 90.f) rel = 180.f - rel;
            if (rel < -90.f) rel = -180.f - rel;
            sd.bearing = rel;
            sd.relative = true;
            sd.front_back = true;
          }
          sd.has_bearing = true;
        }
        obs.sounds.push_back(sd);
        events_.push_back(nz.how == kPlaced     ? "a noise at (" + std::to_string(static_cast<int>(nz.x)) + ", " + std::to_string(static_cast<int>(nz.y)) + ")"
                          : nz.how == kUnplaced ? std::string("a noise from nowhere in particular")
                                                : "a noise from (" + std::to_string(static_cast<int>(nz.x)) + ", " + std::to_string(static_cast<int>(nz.y)) +
                                                      "), heard as a direction only");
      }
  // On the flight (Quest 9): the stairwell hides the floor. Nothing of it is
  // in view: no things, no people, no walls, corners or doorways, no depth.
  if (on_flight_) {
    obs.sightings.clear();
    obs.corners.clear();
    obs.doorways.clear();
    obs.walls.clear();
    obs.scan = tifa::Scan{};
  }
  obs.web = online_ && !pages_.empty();
  obs.read = pending_read_;
  pending_read_.clear();
  // Quest 16: a reader for her pictures, reachable while the world is online
  // (a study world is online unless set_online(false) says otherwise); and
  // the reader's answers that are due.
  if (cfg_.study) {
    obs.reader = true;
    obs.reader_on = !offline_;
    for (auto it = study_answers_.begin(); it != study_answers_.end();) {
      if (it->due <= t_) {
        obs.read.insert(obs.read.end(), it->pages.begin(), it->pages.end());
        it = study_answers_.erase(it);
      } else {
        ++it;
      }
    }
  }
  // 19 November: her eyes' matcher, and its looks that are due.
  if (cfg_.matcher) {
    obs.matcher = true;
    for (auto it = matcher_answers_.begin(); it != matcher_answers_.end();) {
      if (it->due <= t_) {
        obs.read.push_back(it->card);
        it = matcher_answers_.erase(it);
      } else {
        ++it;
      }
    }
  }
  // 21 November: Wikipedia, while the world is online, and its articles that are due.
  if (cfg_.wiki) {
    obs.wiki = !offline_;
    for (auto it = wiki_answers_.begin(); it != wiki_answers_.end();) {
      if (it->due <= t_) {
        obs.read.push_back(it->card);
        it = wiki_answers_.erase(it);
      } else {
        ++it;
      }
    }
  }
  // Quest 19: her advisor, in reach or not, and its answers that are due
  // (one that is due while it is out of reach comes when it is back).
  if (cfg_.advisor) {
    obs.advisor = true;
    obs.advisor_on = advisor_reachable();
    obs.advisor_sees = cfg_.advisor_sees;
    obs.advisor_lane = cfg_.advisor_lane;  // Quest 23
    for (auto it = advisor_answers_.begin(); obs.advisor_on && it != advisor_answers_.end();) {
      if (it->due <= t_) {
        obs.read.push_back(it->card);
        it = advisor_answers_.erase(it);
      } else {
        ++it;
      }
    }
  }
  obs.world = world_tag_;
  // The drops the body's map knows (iteration 11).
  for (int di : known_drops_) {
    const Drop& dr = drops_[static_cast<size_t>(di)];
    obs.drops.push_back(tifa::Area{dr.x0, dr.y0, dr.x1, dr.y1});
  }
  return obs;
}

bool World::noisy_sighting(int index, tifa::Sighting& s, float size, bool with_view, float head_turn) {
  // A camera that lies (iteration 15): what real eyes do to one thing they
  // see, each from the dice of noisy_rng_. Missed now and then; its middle
  // wandering, more for a big thing; seen from a new side, its middle
  // shifted, and staying so while she sees it from there; running off the
  // edge of the view, its middle the middle of what shows, its size smaller
  // and its shape in doubt; placed as if her head were a little behind where
  // it is, while it turns; its colour, from across the room, now and then a
  // neighbouring colour. The track id is the eyes' own (and lookalikes' can
  // swap: see observe). False: missed this tick.
  const Config::NoisyEyes& n = cfg_.noisy;
  std::uniform_real_distribution<float> u(0.f, 1.f);
  std::normal_distribution<float> gauss(0.f, 1.f);
  EyeView& ev = eye_views_[index];
  if (u(noisy_rng_) < n.drop) {
    eye_drops_++;
    return false;
  }
  const Object& o = objects_[static_cast<size_t>(index)];
  // Its track: the one the eyes follow it by, or a new one when they lost it
  // (unseen for 50 ticks, as long as tifa_eyes keeps a track out of view).
  if (ev.track < 0 || t_ - eye_tracks_[ev.track].seen > 50) ev.track = next_track_++;
  s.track = ev.track;
  // A new side of it in view: she has moved a step, or turned her head 30
  // degrees, since it was last seen from where she was.
  const float head = with_view ? std::atan2(face_dy_, face_dx_) * 57.29578f : 0.f;
  float turned = head - ev.from_head;
  while (turned > 180.f) turned -= 360.f;
  while (turned < -180.f) turned += 360.f;
  if (dist(tx_, ty_, ev.from_x, ev.from_y) > 1.f || std::fabs(turned) > 30.f) {
    ev.from_x = tx_;
    ev.from_y = ty_;
    ev.from_head = head;
    ev.shift_x = ev.shift_y = 0.f;
    if (!o.person && u(noisy_rng_) < n.new_side) {
      const float r = n.side_shift * size * std::sqrt(u(noisy_rng_)), a = 6.2831853f * u(noisy_rng_);
      ev.shift_x = r * std::cos(a);
      ev.shift_y = r * std::sin(a);
    }
  }
  float x = o.x + ev.shift_x, y = o.y + ev.shift_y;
  // Running off the edge of the view: only part of it shows.
  bool cut = false;
  float shown = 1.f;
  if (n.edge && with_view) {
    const float ox = o.x - tx_, oy = o.y - ty_, d = std::sqrt(ox * ox + oy * oy);
    if (d > 0.3f) {
      const float c = (ox * face_dx_ + oy * face_dy_) / d;
      const float angle = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
      const float half = std::atan2(size, d) * 57.29578f, edge = 0.5f * cfg_.fov;
      if (angle + half > edge && half > 1e-3f) {
        shown = std::max(0.1f, std::min(1.f, (edge - (angle - half)) / (2.f * half)));
        cut = shown < 0.999f;
        // Its middle moves in toward the middle of the view, across the line of sight.
        const float left = face_dx_ * oy - face_dy_ * ox >= 0.f ? 1.f : -1.f;
        const float px = -oy / d, py = ox / d;  // to the left of the line of sight
        x -= left * px * size * (1.f - shown);
        y -= left * py * size * (1.f - shown);
      }
    }
  }
  const float sd = n.jitter + n.jitter_size * size;
  x += sd * gauss(noisy_rng_);
  y += sd * gauss(noisy_rng_);
  // The pose a moment behind the head: placed turned back by part of this tick's turn.
  if (with_view && head_turn != 0.f) {
    const float lag = std::max(-n.latency_max, std::min(n.latency_max, n.latency * head_turn));
    const float a = -lag / 57.29578f, rx = x - tx_, ry = y - ty_;
    x = tx_ + rx * std::cos(a) - ry * std::sin(a);
    y = ty_ + rx * std::sin(a) + ry * std::cos(a);
  }
  s.x = x;
  s.y = y;
  // Cut: the eyes say so, as tifa_eyes does (its size and shape in doubt).
  s.cut = cut;
  for (auto& q : s.qualities) {
    if (!cut) break;
    if (q.key == "size" && q.numeric) {
      q.num = tifa::clamp01(q.num * shown);
      q.confidence = std::min(q.confidence, 0.5f);
    }
    if (q.key == "shape") q.confidence = std::min(q.confidence, 0.5f);
  }
  // A box read as upright, or upright as a box, now and then (iteration 16:
  // a cube from a corner, a capsule as a box), with sight as a camera's.
  if (cfg_.sight && u(noisy_rng_) < cfg_.sight_cfg.shape_flip)
    for (auto& q : s.qualities)
      if (q.key == "shape" && !q.numeric && (q.tag == "box" || q.tag == "upright")) {
        q.tag = q.tag == "box" ? "upright" : "box";
        eye_flips_++;
      }
  // From across the room, now and then a neighbouring colour; in focus it is
  // read as surely as the true one would be (the eyes cannot tell).
  if (dist(o.x, o.y, tx_, ty_) > tifa::kCloseLookRange && u(noisy_rng_) < n.misread) {
    const float pick = u(noisy_rng_);
    for (auto& q : s.qualities)
      if (q.key == "color" && !q.numeric) {
        q.tag = neighbouring_colour(q.tag, pick);
        eye_misreads_++;
      }
  }
  return true;
}

// ---------------------------------------------------------------- movement

bool World::blocked(float x0, float y0, float x1, float y1) const {
  for (const auto& w : walls_) {
    if ((x0 < w.x) == (x1 < w.x)) continue;  // both on the same side
    const float t = (w.x - x0) / (x1 - x0);
    const float y = y0 + t * (y1 - y0);
    if (y < w.door_y0 + 0.2f || y > w.door_y1 - 0.2f) return true;  // through the wall, not the doorway
  }
  return !lvl().segments.empty() && segment_blocked(x0, y0, x1, y1, 0.2f);  // Quest 4
}

bool World::sight_blocked(float ax, float ay, float bx, float by) const {
  for (const auto& w : walls_) {
    if ((ax < w.x) == (bx < w.x)) continue;
    const float t = (w.x - ax) / (bx - ax);
    const float y = ay + t * (by - ay);
    if (y < w.door_y0 || y > w.door_y1) return true;
  }
  return !lvl().segments.empty() && segment_blocked(ax, ay, bx, by, 0.f);  // Quest 4
}

bool World::segment_blocked(float ax, float ay, float bx, float by, float margin) const {
  for (const auto& g : lvl().segments) {
    // In a wall's own coordinates: across it (c), and along it (u).
    const bool ax_ = g.along_x();
    const float line = ax_ ? g.y0 : g.x0;
    const float ca = ax_ ? ay : ax, cb = ax_ ? by : bx;
    const float ua = ax_ ? ax : ay, ub = ax_ ? bx : by;
    const float lo = ax_ ? g.x0 : g.y0, hi = ax_ ? g.x1 : g.y1;
    auto solid = [&](float u) {  // a wall there, not its doorway
      if (u < lo - margin || u > hi + margin) return false;
      return !(g.has_door() && (nav_building_ || !g.shut) && u >= g.door0 + margin && u <= g.door1 - margin);
    };
    if (std::fabs(ca - line) < 1e-4f && std::fabs(cb - line) < 1e-4f) {
      // Along the wall's own line: blocked if any of the way is wall.
      const float u0 = std::min(ua, ub), u1 = std::max(ua, ub);
      auto meets = [&](float a, float b) { return a <= b && std::max(u0, a) <= std::min(u1, b); };
      if (g.has_door() && (nav_building_ || !g.shut) ? (meets(lo - margin, g.door0 + margin) || meets(g.door1 - margin, hi + margin)) : meets(lo - margin, hi + margin))
        return true;
      continue;
    }
    if ((ca < line) == (cb < line)) continue;  // both on the same side
    const float t = (line - ca) / (cb - ca);
    if (solid(ua + t * (ub - ua))) return true;
  }
  return false;
}

// Where the ray from (ax, ay) along (dx, dy) (a unit vector) first meets a
// wall outside its doorway, the room's outer walls, or a thing (iteration
// 16); max_d if nothing that far.
float World::ray_depth(float ax, float ay, float dx, float dy, float max_d, int skip) const {
  float best = max_d;
  for (const auto& w : walls_) {
    if (std::fabs(dx) < 1e-6f) continue;
    const float t = (w.x - ax) / dx;
    if (t <= 0.f || t >= best) continue;
    const float y = ay + t * dy;
    if (y < w.door_y0 || y > w.door_y1) best = t;
  }
  for (const auto& g : lvl().segments) {  // Quest 4
    const bool ax_ = g.along_x();
    const float across = ax_ ? dy : dx;
    if (std::fabs(across) < 1e-6f) continue;
    const float t = ((ax_ ? g.y0 : g.x0) - (ax_ ? ay : ax)) / across;
    if (t <= 0.f || t >= best) continue;
    const float u = (ax_ ? ax : ay) + t * (ax_ ? dx : dy);
    if (u < (ax_ ? g.x0 : g.y0) || u > (ax_ ? g.x1 : g.y1)) continue;  // past its end
    if (g.open_way() && u >= g.door0 && u <= g.door1) continue;           // through its doorway (Quest 22: not a shut door)
    best = t;
  }
  // The outer walls.
  const float bounds[4][3] = {{0.f, 1.f, 0.f}, {cfg_.width, 1.f, 0.f}, {0.f, 0.f, 1.f}, {cfg_.height, 0.f, 1.f}};
  for (const auto& b : bounds) {
    const float along = b[1] > 0.f ? dx : dy, at = b[1] > 0.f ? ax : ay;
    if (std::fabs(along) < 1e-6f) continue;
    const float t = (b[0] - at) / along;
    if (t > 0.f && t < best) best = t;
  }
  for (size_t i = 0; i < objects_.size(); ++i) {
    if (static_cast<int>(i) == skip || !present(objects_[i]) || objects_[i].floor != active_floor_) continue;
    const Object& o = objects_[i];
    const float r = std::max(0.15f, size_of(o));
    const float rx = o.x - ax, ry = o.y - ay;
    const float along = rx * dx + ry * dy;
    if (along <= 0.f) continue;
    const float perp2 = rx * rx + ry * ry - along * along;
    if (perp2 >= r * r) continue;
    const float t = along - std::sqrt(r * r - perp2);
    if (t > 0.f && t < best) best = t;
  }
  return best;
}

// What a ray hits first (Quest 8): ray_depth's search, remembering what it
// hit, for the wall runs.
World::Hit World::ray_hit(float ax, float ay, float dx, float dy, float max_d) const {
  Hit best;
  best.depth = max_d;
  for (size_t k = 0; k < walls_.size(); ++k) {
    const Wall& w = walls_[k];
    if (std::fabs(dx) < 1e-6f) continue;
    const float t = (w.x - ax) / dx;
    if (t <= 0.f || t >= best.depth) continue;
    const float y = ay + t * dy;
    if (y < w.door_y0 || y > w.door_y1) {
      best.depth = t;
      best.kind = 1;
      best.index = static_cast<int>(k);
    }
  }
  const auto& segs = lvl().segments;
  for (size_t k = 0; k < segs.size(); ++k) {
    const Segment& g = segs[k];
    const bool ax_ = g.along_x();
    const float across = ax_ ? dy : dx;
    if (std::fabs(across) < 1e-6f) continue;
    const float t = ((ax_ ? g.y0 : g.x0) - (ax_ ? ay : ax)) / across;
    if (t <= 0.f || t >= best.depth) continue;
    const float u = (ax_ ? ax : ay) + t * (ax_ ? dx : dy);
    if (u < (ax_ ? g.x0 : g.y0) || u > (ax_ ? g.x1 : g.y1)) continue;
    if (g.open_way() && u >= g.door0 && u <= g.door1) continue;
    best.depth = t;
    best.kind = 2;
    best.index = static_cast<int>(k);
  }
  const float bounds[4][3] = {{0.f, 1.f, 0.f}, {cfg_.width, 1.f, 0.f}, {0.f, 0.f, 1.f}, {cfg_.height, 0.f, 1.f}};
  for (int b = 0; b < 4; ++b) {
    const float along = bounds[b][1] > 0.f ? dx : dy, at = bounds[b][1] > 0.f ? ax : ay;
    if (std::fabs(along) < 1e-6f) continue;
    const float t = (bounds[b][0] - at) / along;
    if (t > 0.f && t < best.depth) {
      best.depth = t;
      best.kind = 3;
      best.index = b;
    }
  }
  for (size_t i = 0; i < objects_.size(); ++i) {
    if (!present(objects_[i]) || objects_[i].floor != active_floor_) continue;
    const Object& o = objects_[i];
    const float r = std::max(0.15f, size_of(o));
    const float rx = o.x - ax, ry = o.y - ay;
    const float along = rx * dx + ry * dy;
    if (along <= 0.f) continue;
    const float perp2 = rx * rx + ry * ry - along * along;
    if (perp2 >= r * r) continue;
    const float t = along - std::sqrt(r * r - perp2);
    if (t > 0.f && t < best.depth) {
      best.depth = t;
      best.kind = 4;
      best.index = static_cast<int>(i);
    }
  }
  return best;
}

// The wall runs in view (Quest 8, the user's baseboard rule): rays half a
// degree apart across the view, each told what it hits; the rays in a row
// that hit one wall make a run, from the first's point to the last's, and
// what the ray past each end hits says what ends it: the view's side or
// nothing within range (view), a doorway's edge of that wall with the ray
// going on through the gap (opening), a thing nearer than the wall (thing),
// another wall meeting it there (corner), a nearer wall cutting it off
// (behind: it goes on behind that wall), anything else further off (free:
// the wall's end, the room going round a corner). As the eyes read it, from
// the depth where the wall stands on the floor.
void World::report_walls(Observation& obs, float fov) const {
  const float step = std::max(0.1f, cfg_.sight_cfg.wall_degrees);
  const int n = std::max(8, static_cast<int>(std::lround(fov / step)));
  struct Ray {
    Hit hit;
    float x = 0.f, y = 0.f;  // where it hit
    float dx = 0.f, dy = 0.f;
  };
  std::vector<Ray> rays(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const float a = (0.5f * fov - (static_cast<float>(i) + 0.5f) * fov / static_cast<float>(n)) / 57.29578f;
    Ray& r = rays[static_cast<size_t>(i)];
    r.dx = face_dx_ * std::cos(a) - face_dy_ * std::sin(a);
    r.dy = face_dx_ * std::sin(a) + face_dy_ * std::cos(a);
    r.hit = ray_hit(tx_, ty_, r.dx, r.dy, cfg_.sight_cfg.max_depth);
    r.x = tx_ + r.dx * r.hit.depth;
    r.y = ty_ + r.dy * r.hit.depth;
  }
  auto is_wall = [](const Hit& h) { return h.kind == 1 || h.kind == 2 || h.kind == 3; };
  auto same_wall = [](const Hit& a, const Hit& b) { return a.kind == b.kind && a.index == b.index; };
  // The doorway edges along a wall, if it has a doorway.
  auto door_edges = [&](const Hit& h, std::vector<std::pair<float, float>>& edges) {
    edges.clear();
    if (h.kind == 1) {
      const Wall& w = walls_[static_cast<size_t>(h.index)];
      if (w.door_y1 > w.door_y0) {
        edges.push_back({w.x, w.door_y0});
        edges.push_back({w.x, w.door_y1});
      }
    } else if (h.kind == 2) {
      const Segment& g = lvl().segments[static_cast<size_t>(h.index)];
      if (g.open_way()) {
        if (g.along_x()) {
          edges.push_back({g.door0, g.y0});
          edges.push_back({g.door1, g.y0});
        } else {
          edges.push_back({g.x0, g.door0});
          edges.push_back({g.x0, g.door1});
        }
      }
    }
  };
  std::vector<std::pair<float, float>> edges;
  int i = 0;
  while (i < n) {
    if (!is_wall(rays[static_cast<size_t>(i)].hit)) {
      ++i;
      continue;
    }
    int j = i;
    while (j + 1 < n && same_wall(rays[static_cast<size_t>(j + 1)].hit, rays[static_cast<size_t>(i)].hit)) ++j;
    tifa::WallRun run;
    run.x0 = rays[static_cast<size_t>(i)].x;
    run.y0 = rays[static_cast<size_t>(i)].y;
    run.x1 = rays[static_cast<size_t>(j)].x;
    run.y1 = rays[static_cast<size_t>(j)].y;
    door_edges(rays[static_cast<size_t>(i)].hit, edges);
    // What ends it: the ray past the end, if there is one.
    auto end_of = [&](int end, int past, float& ex, float& ey) {
      const Ray& e = rays[static_cast<size_t>(end)];
      if (past < 0 || past >= n) return tifa::WallRun::View;
      const Ray& p = rays[static_cast<size_t>(past)];
      // A ray's width at this depth, and a little: how far the run's end can
      // fall short of what ends it.
      const float tol = 0.3f + e.hit.depth * step / 57.29578f;
      // A doorway's edge of this wall, the ray past it going on through the
      // gap (further off, or nothing in range): the end snaps to the edge.
      for (const auto& de : edges)
        if (std::hypot(de.first - ex, de.second - ey) <= tol && (p.hit.kind == 0 || p.hit.depth > e.hit.depth + 0.3f)) {
          ex = de.first;
          ey = de.second;
          return tifa::WallRun::Opening;
        }
      if (p.hit.kind == 0) return tifa::WallRun::View;
      if (p.hit.kind == 4 && p.hit.depth < e.hit.depth) return tifa::WallRun::Thing;
      if (is_wall(p.hit)) {
        if (std::hypot(p.x - ex, p.y - ey) <= tol) return tifa::WallRun::Corner;  // meets it there
        if (p.hit.depth < e.hit.depth) return tifa::WallRun::Behind;            // a nearer wall cuts it off: it goes on behind that wall
      }
      return tifa::WallRun::Free;
    };
    run.end0 = end_of(i, i - 1, run.x0, run.y0);
    run.end1 = end_of(j, j + 1, run.x1, run.y1);
    if (std::hypot(run.x1 - run.x0, run.y1 - run.y0) >= 0.15f) obs.walls.push_back(run);
    i = j + 1;
  }
}

// How much of a thing shows from where she stands (iteration 16): nine lines
// of sight across its width, each stopped by a wall outside its doorway or
// by a nearer thing in the way. 1 whole, 0 hidden.
float World::sight_shown(int index) const {
  const Object& o = objects_[static_cast<size_t>(index)];
  const float r = std::max(0.15f, size_of(o));
  const float rx = o.x - tx_, ry = o.y - ty_;
  const float d = std::sqrt(rx * rx + ry * ry);
  if (d < 0.3f) return 1.f;
  if (o.door_seg >= 0) {  // Quest 22: a door is the face of its doorway toward her, shown whole or not at all
    if (sight_blocked(tx_, ty_, o.x, o.y)) return 0.f;
    return ray_depth(tx_, ty_, rx / d, ry / d, d, index) < d - 1e-3f ? 0.f : 1.f;
  }
  const float px = -ry / d, py = rx / d;  // across the line of sight
  int shown = 0;
  for (int k = 0; k < 9; ++k) {
    const float u = (static_cast<float>(k) - 4.f) / 4.f * 0.9f;
    const float sx = o.x + u * r * px, sy = o.y + u * r * py;
    const float vx = sx - tx_, vy = sy - ty_;
    const float vd = std::sqrt(vx * vx + vy * vy);
    if (vd < 1e-3f) {
      shown++;
      continue;
    }
    if (sight_blocked(tx_, ty_, sx, sy)) continue;
    if (ray_depth(tx_, ty_, vx / vd, vy / vd, vd, index) < vd - 1e-3f) continue;  // a thing in front
    shown++;
  }
  return static_cast<float>(shown) / 9.f;
}

// A thing seen in part (iteration 16), as the camera's edge does it
// (noisy_sighting): its size what shows, its shape in doubt, cut.
void World::cut_sighting(tifa::Sighting& s, const Object& o, float shown) {
  (void)o;
  eye_partly_++;
  s.cut = true;
  for (auto& q : s.qualities) {
    if (q.key == "size" && q.numeric) {
      q.num = tifa::clamp01(q.num * std::max(0.1f, shown));
      q.confidence = std::min(q.confidence, 0.5f);
    }
    if (q.key == "shape") q.confidence = std::min(q.confidence, 0.5f);
  }
}

// What the camera reports of the room (iteration 16): the corners and the
// doorways in its view and line of sight, and how far it sees each way.
void World::report_sight(Observation& obs, bool with_view) {
  std::uniform_real_distribution<float> u(0.f, 1.f);
  std::normal_distribution<float> gauss(0.f, 1.f);
  const float fov = with_view ? cfg_.fov : 360.f;
  auto visible_point = [&](float x, float y) {
    const float rx = x - tx_, ry = y - ty_;
    const float d = std::sqrt(rx * rx + ry * ry);
    if (d < 0.3f || d > cfg_.sight_cfg.max_depth) return false;
    if (with_view) {
      const float c = (rx * face_dx_ + ry * face_dy_) / d;
      const float angle = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
      if (angle > 0.5f * fov) return false;
    }
    // Up to just short of the point: a corner lies on its own walls.
    const float sx = tx_ + rx * (1.f - 0.02f / d), sy = ty_ + ry * (1.f - 0.02f / d);
    if (sight_blocked(tx_, ty_, sx, sy)) return false;
    const float vd = d - 0.02f;
    return ray_depth(tx_, ty_, rx / d, ry / d, vd, -1) >= vd - 1e-3f;
  };
  // Corners: the ends of every wall and of the outer walls.
  std::vector<std::pair<float, float>> corners = {{0.f, 0.f}, {0.f, cfg_.height}, {cfg_.width, 0.f}, {cfg_.width, cfg_.height}};
  for (const auto& w : walls_) {
    corners.push_back({w.x, 0.f});
    corners.push_back({w.x, cfg_.height});
  }
  std::vector<std::pair<float, float>> convex_at;  // Quest 4: the corners pointing at her
  if (!lvl().segments.empty()) {
    // Walls that do not run the whole height (Quest 4): a corner is where
    // two walls meet at an angle and she sees both of them run up to it,
    // as real eyes see a corner (two wall runs meeting, no jump between);
    // a wall's free end, or a corner she sees one wall of, is not one.
    corners.clear();
    for (const auto& j : junctions()) {
      if (!visible_point(j.x, j.y)) continue;
      // Each wall running from it, seen on her side a little way along.
      std::vector<std::pair<float, float>> seen_arms;
      for (const auto& a : j.arms) {
        const float nx = -a.second, ny = a.first;  // across the wall
        const float side = (tx_ - j.x) * nx + (ty_ - j.y) * ny;
        if (std::fabs(side) < 0.05f) continue;  // edge on
        const float s = side > 0.f ? 1.f : -1.f;
        if (visible_point(j.x + 0.4f * a.first + 0.05f * s * nx, j.y + 0.4f * a.second + 0.05f * s * ny)) seen_arms.push_back(a);
      }
      bool angle = false, convex = false;
      for (size_t a = 0; a < seen_arms.size() && !angle; ++a)
        for (size_t b = a + 1; b < seen_arms.size() && !angle; ++b) {
          const auto& p = seen_arms[a];
          const auto& q = seen_arms[b];
          if (std::fabs(p.first * q.first + p.second * q.second) >= 0.1f) continue;
          angle = true;
          // Pointing at her: she is outside the angle the two walls make.
          convex = (tx_ - j.x) * p.first + (ty_ - j.y) * p.second < 0.f && (tx_ - j.x) * q.first + (ty_ - j.y) * q.second < 0.f;
        }
      if (angle) {
        corners.push_back({j.x, j.y});
        if (convex) convex_at.push_back({j.x, j.y});
      }
    }
  }
  for (const auto& c : corners) {
    if (!visible_point(c.first, c.second)) continue;
    if (cfg_.noisy_eyes && u(noisy_rng_) < cfg_.sight_cfg.corner_miss) {
      corner_misses_++;
      continue;
    }
    tifa::Corner k;
    k.x = c.first;
    k.y = c.second;
    for (const auto& v : convex_at) k.convex = k.convex || (v.first == c.first && v.second == c.second);
    if (cfg_.noisy_eyes) {
      k.x += cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_);
      k.y += cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_);
      k.confidence = 0.8f;
    }
    obs.corners.push_back(k);
  }
  for (const auto& w : walls_) {
    if (!visible_point(w.x, w.door_y0) || !visible_point(w.x, w.door_y1)) continue;
    tifa::Doorway dw;
    dw.x0 = w.x;
    dw.y0 = w.door_y0;
    dw.x1 = w.x;
    dw.y1 = w.door_y1;
    if (cfg_.noisy_eyes) {
      dw.y0 += 0.5f * cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_);
      dw.y1 += 0.5f * cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_);
    }
    obs.doorways.push_back(dw);
  }
  // A doorway's side as the eyes read it (Quest 6, doorway_eyes): the same
  // wall carries on past it half a metre in sight, or (2) turns a corner
  // there and the corner's other wall is in sight half a metre.
  auto solid_at = [&](float x, float y) {
    const float e = 0.03f;
    if ((std::fabs(x) < e || std::fabs(x - cfg_.width) < e) && y >= -e && y <= cfg_.height + e) return true;
    if ((std::fabs(y) < e || std::fabs(y - cfg_.height) < e) && x >= -e && x <= cfg_.width + e) return true;
    for (const auto& w : walls_)
      if (std::fabs(x - w.x) < e && !(y > w.door_y0 + e && y < w.door_y1 - e)) return true;
    for (const auto& g : lvl().segments) {
      if (g.along_x()) {
        if (std::fabs(y - g.y0) < e && x >= g.x0 - e && x <= g.x1 + e && !(g.open_way() && x > g.door0 + e && x < g.door1 - e)) return true;
      } else if (std::fabs(x - g.x0) < e && y >= g.y0 - e && y <= g.y1 + e && !(g.open_way() && y > g.door0 + e && y < g.door1 - e)) {
        return true;
      }
    }
    return false;
  };
  auto toward_me = [&](float px, float py, float ux, float uy) {  // the normal of a wall along (ux, uy) on her side
    float nx = -uy, ny = ux;
    if ((tx_ - px) * nx + (ty_ - py) * ny < 0.f) {
      nx = -nx;
      ny = -ny;
    }
    return std::make_pair(nx, ny);
  };
  auto side_reads = [&](float jx, float jy, float ux, float uy) {
    const auto n = toward_me(jx, jy, ux, uy);
    float run = 0.f;
    for (float d = 0.05f; d <= 0.501f; d += 0.05f) {
      if (!solid_at(jx + ux * d, jy + uy * d)) break;
      run = d;
    }
    if (run >= 0.5f) return visible_point(jx + ux * 0.5f + 0.05f * n.first, jy + uy * 0.5f + 0.05f * n.second);
    if (cfg_.sight_cfg.doorway_eyes < 2) return false;
    // The wall ends within half a metre: its stub in sight (15 cm or more),
    // or a corner there with its other wall in sight.
    if (run >= 0.15f && visible_point(jx + ux * 0.5f * run + 0.05f * n.first, jy + uy * 0.5f * run + 0.05f * n.second)) return true;
    const float ex = jx + ux * run, ey = jy + uy * run;
    for (const auto& jn : junctions()) {
      if (std::fabs(jn.x - ex) > 0.1f || std::fabs(jn.y - ey) > 0.1f) continue;
      for (const auto& arm : jn.arms) {
        if (std::fabs(arm.first * ux + arm.second * uy) > 0.1f) continue;  // not at an angle to this wall
        const auto m = toward_me(jn.x, jn.y, arm.first, arm.second);
        if (visible_point(jn.x + arm.first * 0.5f + 0.05f * m.first, jn.y + arm.second * 0.5f + 0.05f * m.second)) return true;
      }
    }
    return false;
  };
  for (const auto& g : lvl().segments) {  // Quest 4
    if (!g.open_way()) continue;  // (Quest 22: a shut door is no opening)
    const bool ax_ = g.along_x();
    const float x0 = ax_ ? g.door0 : g.x0, y0 = ax_ ? g.y0 : g.door0, x1 = ax_ ? g.door1 : g.x0, y1 = ax_ ? g.y0 : g.door1;
    if (!visible_point(x0, y0) || !visible_point(x1, y1)) continue;
    if (cfg_.sight_cfg.doorway_eyes > 0) {
      const float ux = ax_ ? 1.f : 0.f, uy = ax_ ? 0.f : 1.f;
      if (!side_reads(x0, y0, -ux, -uy) || !side_reads(x1, y1, ux, uy)) {
        doorway_misses_++;
        continue;
      }
    }
    tifa::Doorway dw;
    dw.x0 = x0;
    dw.y0 = y0;
    dw.x1 = x1;
    dw.y1 = y1;
    if (cfg_.noisy_eyes) {
      const float j0 = 0.5f * cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_), j1 = 0.5f * cfg_.sight_cfg.corner_jitter * gauss(noisy_rng_);
      if (ax_) {
        dw.x0 += j0;
        dw.x1 += j1;
      } else {
        dw.y0 += j0;
        dw.y1 += j1;
      }
    }
    obs.doorways.push_back(dw);
  }
  // The scan: left to right across the view.
  const int bins = std::max(8, static_cast<int>(std::lround(fov / cfg_.sight_cfg.bin_degrees)));
  obs.scan.fov = fov;
  obs.scan.dx = face_dx_;
  obs.scan.dy = face_dy_;
  obs.scan.depth.resize(static_cast<size_t>(bins));
  for (int i = 0; i < bins; ++i) {
    const float a = (0.5f * fov - (static_cast<float>(i) + 0.5f) * fov / static_cast<float>(bins)) / 57.29578f;
    const float dx = face_dx_ * std::cos(a) - face_dy_ * std::sin(a), dy = face_dx_ * std::sin(a) + face_dy_ * std::cos(a);
    float depth = ray_depth(tx_, ty_, dx, dy, cfg_.sight_cfg.max_depth, -1);
    if (cfg_.noisy_eyes) depth *= 1.f + 0.02f * gauss(noisy_rng_);
    obs.scan.depth[static_cast<size_t>(i)] = depth;
  }
  // The wall runs (Quest 8), from the true geometry: no draw on the noisy
  // eyes' dice, so every noisy-eyed life rolls as it did.
  report_walls(obs, fov);
}

// ---------------------------------------------------------------- Quest 4: walls that are not strips

std::vector<World::Junction> World::junctions() const {
  Level& lv = lvl();
  if (lv.junctions_known) return lv.junctions;
  lv.junctions_known = true;
  lv.junctions.clear();
  // Every wall as a line with its solid stretches: the outer walls, the
  // strips and the segments.
  struct Line {
    bool ax;           // along x
    float at, lo, hi;  // its line, and its ends along it
    float d0, d1;      // a doorway, if d1 > d0
  };
  std::vector<Line> lines = {{true, 0.f, 0.f, cfg_.width, 0.f, 0.f},
                             {true, cfg_.height, 0.f, cfg_.width, 0.f, 0.f},
                             {false, 0.f, 0.f, cfg_.height, 0.f, 0.f},
                             {false, cfg_.width, 0.f, cfg_.height, 0.f, 0.f}};
  for (const auto& w : walls_) lines.push_back({false, w.x, 0.f, cfg_.height, w.door_y0, w.door_y1});
  for (const auto& g : lv.segments) lines.push_back({g.along_x(), g.along_x() ? g.y0 : g.x0, g.along_x() ? g.x0 : g.y0, g.along_x() ? g.x1 : g.y1, g.door0, g.door1});
  // Wall over the stretch [a, b] of a line: no part of it outside its ends or in its doorway.
  auto solid = [](const Line& l, float a, float b) {
    if (a < l.lo - 1e-3f || b > l.hi + 1e-3f) return false;
    return !(l.d1 > l.d0 && b > l.d0 + 1e-3f && a < l.d1 - 1e-3f);
  };
  std::vector<std::pair<float, float>> points;
  for (const auto& l : lines) {
    points.push_back(l.ax ? std::make_pair(l.lo, l.at) : std::make_pair(l.at, l.lo));
    points.push_back(l.ax ? std::make_pair(l.hi, l.at) : std::make_pair(l.at, l.hi));
  }
  std::vector<std::pair<float, float>> done;
  for (const auto& p : points) {
    bool dup = false;
    for (const auto& d : done) dup = dup || (std::fabs(d.first - p.first) < 1e-3f && std::fabs(d.second - p.second) < 1e-3f);
    if (dup) continue;
    done.push_back(p);
    Junction j{p.first, p.second, {}};
    auto add_arm = [&](float ux, float uy) {
      for (const auto& a : j.arms)
        if (std::fabs(a.first - ux) < 1e-3f && std::fabs(a.second - uy) < 1e-3f) return;
      j.arms.push_back({ux, uy});
    };
    for (const auto& l : lines) {
      const float across = l.ax ? p.second : p.first, along = l.ax ? p.first : p.second;
      if (std::fabs(across - l.at) > 1e-3f || along < l.lo - 1e-3f || along > l.hi + 1e-3f) continue;
      if (solid(l, along - 0.6f, along)) {
        if (l.ax) add_arm(-1.f, 0.f);
        else add_arm(0.f, -1.f);
      }
      if (solid(l, along, along + 0.6f)) {
        if (l.ax) add_arm(1.f, 0.f);
        else add_arm(0.f, 1.f);
      }
    }
    bool angle = false;
    for (size_t a = 0; a < j.arms.size() && !angle; ++a)
      for (size_t b = a + 1; b < j.arms.size() && !angle; ++b)
        angle = std::fabs(j.arms[a].first * j.arms[b].first + j.arms[a].second * j.arms[b].second) < 0.1f;
    if (angle) lv.junctions.push_back(j);
  }
  return lv.junctions;
}

int World::nav_cell(float x, float y) const {
  const int i = std::max(0, std::min(nav_cols_ - 1, static_cast<int>(std::floor(x / kNavCell))));
  const int j = std::max(0, std::min(nav_rows_ - 1, static_cast<int>(std::floor(y / kNavCell))));
  return j * nav_cols_ + i;
}

namespace {
const int kNavDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
const int kNavDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
}  // namespace

void World::nav_build() const {
  std::vector<unsigned char>& links = lvl().nav_links;  // her floor's, or the walking person's (Quest 4, floors)
  if (!links.empty()) return;
  nav_cols_ = std::max(1, static_cast<int>(std::ceil(cfg_.width / kNavCell)));
  nav_rows_ = std::max(1, static_cast<int>(std::ceil(cfg_.height / kNavCell)));
  links.assign(static_cast<size_t>(nav_cols_ * nav_rows_), 0);
  struct DoorsOpen {  // Quest 22: the body's map knows the way through a door, shut or open
    bool& b;
    explicit DoorsOpen(bool& f) : b(f) { b = true; }
    ~DoorsOpen() { b = false; }
  } doors_open(nav_building_);
  auto centre = [&](int i, int j, float& x, float& y) {
    x = (static_cast<float>(i) + 0.5f) * kNavCell;
    y = (static_cast<float>(j) + 0.5f) * kNavCell;
  };
  for (int j = 0; j < nav_rows_; ++j)
    for (int i = 0; i < nav_cols_; ++i) {
      float x, y;
      centre(i, j, x, y);
      unsigned char bits = 0;
      for (int k = 0; k < 4; ++k) {
        const int i2 = i + kNavDx[k], j2 = j + kNavDy[k];
        if (i2 < 0 || j2 < 0 || i2 >= nav_cols_ || j2 >= nav_rows_) continue;
        float x2, y2;
        centre(i2, j2, x2, y2);
        if (!blocked(x, y, x2, y2)) bits |= static_cast<unsigned char>(1u << k);
      }
      links[static_cast<size_t>(j * nav_cols_ + i)] = bits;
    }
  // The diagonals: only where both straight steps round it are open too.
  for (int j = 0; j < nav_rows_; ++j)
    for (int i = 0; i < nav_cols_; ++i) {
      unsigned char& bits = links[static_cast<size_t>(j * nav_cols_ + i)];
      for (int k = 4; k < 8; ++k) {
        const int i2 = i + kNavDx[k], j2 = j + kNavDy[k];
        if (i2 < 0 || j2 < 0 || i2 >= nav_cols_ || j2 >= nav_rows_) continue;
        const int kx = kNavDx[k] > 0 ? 0 : 1, ky = kNavDy[k] > 0 ? 2 : 3;
        const unsigned char side_x = links[static_cast<size_t>(j * nav_cols_ + i2)], side_y = links[static_cast<size_t>(j2 * nav_cols_ + i)];
        if (!(bits & (1u << kx)) || !(bits & (1u << ky)) || !(side_x & (1u << ky)) || !(side_y & (1u << kx))) continue;
        float x, y, x2, y2;
        centre(i, j, x, y);
        centre(i2, j2, x2, y2);
        if (!blocked(x, y, x2, y2)) bits |= static_cast<unsigned char>(1u << k);
      }
    }
}

const std::vector<float>& World::nav_field(int goal) const {
  nav_build();
  const std::vector<unsigned char>& links = lvl().nav_links;
  std::map<int, std::vector<float>>& fields = lvl().nav_fields;
  auto it = fields.find(goal);
  if (it != fields.end()) return it->second;
  if (fields.size() > 256) fields.clear();
  std::vector<float>& f = fields[goal];
  f.assign(static_cast<size_t>(nav_cols_ * nav_rows_), 1e9f);
  // The way down to the goal: Dijkstra over the cells' open steps.
  std::vector<std::pair<float, int>> heap;
  f[static_cast<size_t>(goal)] = 0.f;
  heap.push_back({0.f, goal});
  auto later = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first || (a.first == b.first && a.second > b.second); };
  while (!heap.empty()) {
    std::pop_heap(heap.begin(), heap.end(), later);
    const auto top = heap.back();
    heap.pop_back();
    if (top.first > f[static_cast<size_t>(top.second)]) continue;
    const int i = top.second % nav_cols_, j = top.second / nav_cols_;
    const unsigned char bits = links[static_cast<size_t>(top.second)];
    for (int k = 0; k < 8; ++k) {
      if (!(bits & (1u << k))) continue;
      const int n = (j + kNavDy[k]) * nav_cols_ + (i + kNavDx[k]);
      const float d = top.first + (k < 4 ? 1.f : 1.41421f);
      if (d < f[static_cast<size_t>(n)]) {
        f[static_cast<size_t>(n)] = d;
        heap.push_back({d, n});
        std::push_heap(heap.begin(), heap.end(), later);
      }
    }
  }
  return f;
}

bool World::nav_waypoint(float fx, float fy, float tx, float ty, float& wx, float& wy) const {
  const std::vector<float>& f = nav_field(nav_cell(tx, ty));
  const std::vector<unsigned char>& links = lvl().nav_links;
  int cur = nav_cell(fx, fy);
  if (f[static_cast<size_t>(cur)] >= 1e8f) return false;  // no way there the body knows
  // Down the field a few cells, then the furthest of them she can walk to
  // in a straight line from where she is.
  std::vector<int> path;
  for (int steps = 0; steps < 16; ++steps) {
    const int i = cur % nav_cols_, j = cur / nav_cols_;
    const unsigned char bits = links[static_cast<size_t>(cur)];
    int next = -1;
    float best = f[static_cast<size_t>(cur)];
    for (int k = 0; k < 8; ++k) {
      if (!(bits & (1u << k))) continue;
      const int n = (j + kNavDy[k]) * nav_cols_ + (i + kNavDx[k]);
      if (f[static_cast<size_t>(n)] < best - 1e-4f) {
        best = f[static_cast<size_t>(n)];
        next = n;
      }
    }
    if (next < 0) break;
    path.push_back(next);
    cur = next;
  }
  for (size_t k = path.size(); k-- > 0;) {
    const float cx = (static_cast<float>(path[k] % nav_cols_) + 0.5f) * kNavCell, cy = (static_cast<float>(path[k] / nav_cols_) + 0.5f) * kNavCell;
    if (!blocked(fx, fy, cx, cy)) {
      wx = cx;
      wy = cy;
      return true;
    }
  }
  // None in a straight line from where she stands: the middle of her own
  // cell first (she is in a corner of it, by a wall's end).
  const int own = nav_cell(fx, fy);
  const float ox = (static_cast<float>(own % nav_cols_) + 0.5f) * kNavCell, oy = (static_cast<float>(own / nav_cols_) + 0.5f) * kNavCell;
  if (dist(fx, fy, ox, oy) > 1e-3f && !blocked(fx, fy, ox, oy)) {
    wx = ox;
    wy = oy;
    return true;
  }
  return false;
}

float World::nav_route(float x, float y, float tx, float ty) const {
  const int goal = nav_cell(tx, ty), from = nav_cell(x, y);
  const std::vector<float>& f = nav_field(goal);
  if (f[static_cast<size_t>(from)] >= 1e8f) return -1.f;
  const float fx = (static_cast<float>(from % nav_cols_) + 0.5f) * kNavCell, fy = (static_cast<float>(from / nav_cols_) + 0.5f) * kNavCell;
  const float gx = (static_cast<float>(goal % nav_cols_) + 0.5f) * kNavCell, gy = (static_cast<float>(goal / nav_cols_) + 0.5f) * kNavCell;
  return dist(x, y, fx, fy) + f[static_cast<size_t>(from)] * kNavCell + dist(gx, gy, tx, ty);
}

// Does the segment from (x0, y0) to (x1, y1) touch the rectangle?
static bool segment_hits_rect(float x0, float y0, float x1, float y1, const Drop& r) {
  float t0 = 0.f, t1 = 1.f;
  const float dx = x1 - x0, dy = y1 - y0;
  const float p[4] = {-dx, dx, -dy, dy};
  const float q[4] = {x0 - r.x0, r.x1 - x0, y0 - r.y0, r.y1 - y0};
  for (int i = 0; i < 4; ++i) {
    if (std::fabs(p[i]) < 1e-9f) {
      if (q[i] < 0.f) return false;  // parallel to this side and outside it
      continue;
    }
    const float t = q[i] / p[i];
    if (p[i] < 0.f) t0 = std::max(t0, t);
    else t1 = std::min(t1, t);
    if (t0 > t1) return false;
  }
  return true;
}

bool World::known_drop_at(float x, float y) const {
  for (int di : known_drops_) {
    const Drop& dr = drops_[static_cast<size_t>(di)];
    if (x >= dr.x0 && x <= dr.x1 && y >= dr.y0 && y <= dr.y1) return true;
  }
  return false;
}

bool World::drop_waypoint(float tx, float ty, float& wx, float& wy) const {
  // The body's map of the drops it has found: if the straight way runs into
  // one, go by the nearest of its corners (a step clear of it) that can be
  // reached in a straight line, the one that makes the way shortest. Tick by
  // tick that walks round it, corner to corner.
  const float m = 0.35f;
  if (known_drop_at(tx, ty)) return false;  // a point inside a drop cannot be reached: straight on, and the edge stops the body
  const Drop* first = nullptr;
  float first_d = 1e9f;
  for (int di : known_drops_) {
    const Drop& dr = drops_[static_cast<size_t>(di)];
    if (!segment_hits_rect(tx_, ty_, tx, ty, dr)) continue;
    const float d = dist(tx_, ty_, 0.5f * (dr.x0 + dr.x1), 0.5f * (dr.y0 + dr.y1));
    if (d < first_d) {
      first_d = d;
      first = &dr;
    }
  }
  if (!first) return false;
  const float cx[4] = {first->x0 - m, first->x1 + m, first->x0 - m, first->x1 + m};
  const float cy[4] = {first->y0 - m, first->y0 - m, first->y1 + m, first->y1 + m};
  float best = 1e9f;
  bool found = false;
  for (int i = 0; i < 4; ++i) {
    if (cx[i] < 0.2f || cx[i] > cfg_.width - 0.2f || cy[i] < 0.2f || cy[i] > cfg_.height - 0.2f) continue;  // off the floor
    if (dist(tx_, ty_, cx[i], cy[i]) < 0.05f) continue;  // already here
    bool clear = !blocked(tx_, ty_, cx[i], cy[i]);
    for (int di : known_drops_) clear = clear && !segment_hits_rect(tx_, ty_, cx[i], cy[i], drops_[static_cast<size_t>(di)]);
    if (!clear) continue;
    const float way = dist(tx_, ty_, cx[i], cy[i]) + dist(cx[i], cy[i], tx, ty);
    if (way < best) {
      best = way;
      wx = cx[i];
      wy = cy[i];
      found = true;
    }
  }
  return found;
}

void World::waypoint(float tx, float ty, float& wx, float& wy) const {
  // The body's navigation: if a wall stands between here and there and the
  // straight line does not pass through its doorway, head for the doorway of
  // the nearest such wall first, then on to the target. A drop the body knows
  // is walked round.
  wx = tx;
  wy = ty;
  if (!blocked(tx_, ty_, tx, ty)) {
    float dx = tx, dy = ty;
    if (drop_waypoint(tx, ty, dx, dy)) {
      wx = dx;
      wy = dy;
    }
    return;
  }
  const Wall* first = nullptr;
  float best = 1e9f;
  for (const auto& w : walls_) {
    if ((tx_ < w.x) == (tx < w.x)) continue;
    const float d = std::fabs(w.x - tx_);
    if (d < best) {
      best = d;
      first = &w;
    }
  }
  if (!first) {
    float nx = tx, ny = ty;
    if (!lvl().segments.empty() && nav_waypoint(tx_, ty_, tx, ty, nx, ny)) {  // Quest 4: round walls that are not strips
      wx = nx;
      wy = ny;
    }
    return;
  }
  wx = first->x;
  wy = 0.5f * (first->door_y0 + first->door_y1);
}

void World::step(float x, float y, float step_len) {
  const float d = dist(tx_, ty_, x, y);
  if (d < 1e-4f || step_len <= 0.f) return;
  float nx = tx_ + (x - tx_) / d * step_len;
  float ny = ty_ + (y - ty_) / d * step_len;
  const float cx = std::max(0.2f, std::min(cfg_.width - 0.2f, nx));
  const float cy = std::max(0.2f, std::min(cfg_.height - 0.2f, ny));
  const bool edge = std::fabs(cx - nx) > 1e-4f || std::fabs(cy - ny) > 1e-4f;
  if (blocked(tx_, ty_, cx, cy)) {
    collision_ = true;
    collisions_++;
    pain_ = std::max(pain_, cfg_.bump_pain);
    const int sd = cfg_.doors ? shut_door_crossed(tx_, ty_, cx, cy) : -1;
    if (sd >= 0) {  // Quest 22: the body's map knows its way goes through there
      door_bumps_++;
      const Segment& g = lvl().segments[static_cast<size_t>(sd)];
      const float mid = 0.5f * (g.door0 + g.door1);
      way_blocked_ = true;
      way_x_ = g.along_x() ? mid : g.x0;
      way_y_ = g.along_x() ? g.y0 : mid;
      events_.push_back("bump (a shut door)");
    } else {
      events_.push_back("bump (wall)");
    }
    effort_ = std::max(effort_, 0.9f);  // Quest 13: her motors work against the wall
    return;  // stopped at the wall
  }
  // A drop in the way: the body steps into it, falls, and catches itself at
  // the edge. It hurts, and the move did not happen. The body's map then
  // knows the drop, and from then on stops at its edge (a bump, no fall):
  // learning the floor is the body's competence, not the mind's.
  for (size_t di = 0; di < drops_.size(); ++di) {
    const auto& dr = drops_[di];
    if (!(cx >= dr.x0 && cx <= dr.x1 && cy >= dr.y0 && cy <= dr.y1)) continue;
    const bool known = std::find(known_drops_.begin(), known_drops_.end(), static_cast<int>(di)) != known_drops_.end();
    if (known) {
      collision_ = true;
      collisions_++;
      pain_ = std::max(pain_, cfg_.bump_pain);
      events_.push_back("bump (edge of a known drop)");
    } else {
      known_drops_.push_back(static_cast<int>(di));
      fell_ = true;
      falls_++;
      pain_ = std::max(pain_, cfg_.fall_pain);
      events_.push_back("fall");
    }
    return;
  }
  tx_ = cx;
  ty_ = cy;
  if (edge) {
    collision_ = true;
    collisions_++;
    pain_ = std::max(pain_, cfg_.bump_pain);
    events_.push_back("bump (edge)");
  }
}

void World::move_toward(float x, float y, float stop_at) {
  const float d = dist(tx_, ty_, x, y);
  if (d <= stop_at && !blocked(tx_, ty_, x, y)) return;  // close enough, and nothing between
  float wx, wy;
  waypoint(x, y, wx, wy);
  const bool direct = wx == x && wy == y;
  const float len = direct ? std::min(cfg_.speed, d - stop_at) : std::min(cfg_.speed, dist(tx_, ty_, wx, wy));
  step(wx, wy, len);
}

void World::move_away(float x, float y) {
  float d = dist(tx_, ty_, x, y);
  float dx = tx_ - x, dy = ty_ - y;
  if (d < 1e-3f) {
    dx = 1.f;
    dy = 0.f;
    d = 1.f;
  }
  dx /= d;
  dy /= d;
  // Straight away if the way is clear; otherwise slide along the wall, or
  // along the edge of a drop it knows, in whichever direction still gains
  // distance (the body's own competence).
  const float straight_x = tx_ + dx * cfg_.speed, straight_y = ty_ + dy * cfg_.speed;
  if (!blocked(tx_, ty_, straight_x, straight_y) && !known_drop_at(straight_x, straight_y)) {
    step(tx_ + dx * 2.f, ty_ + dy * 2.f, cfg_.speed);
    return;
  }
  float bx = 0.f, by = 0.f, gain = 0.f;
  for (int side = -1; side <= 1; side += 2) {
    const float sx = tx_ - dy * static_cast<float>(side) * cfg_.speed, sy = ty_ + dx * static_cast<float>(side) * cfg_.speed;
    if (blocked(tx_, ty_, sx, sy) || known_drop_at(sx, sy)) continue;
    const float g = dist(sx, sy, x, y) - d;
    if (g > gain) {
      gain = g;
      bx = sx;
      by = sy;
    }
  }
  if (gain > 0.f) step(bx, by, cfg_.speed);
  else step(straight_x, straight_y, cfg_.speed);  // nowhere to go: bump
}

// A warning (iteration 11): someone who hears it and heeds it stops where
// they are, or steps out of the way of a thing rolling at them, if they can
// move at all. Called out loud (iteration 12) it carries kShoutRange; spoken,
// as far as she hears a person herself. Said as she steps in or moves a thing
// (iteration 15, the ladder), it is heard the same way.
void World::hear_warning(Object& p, const Intent& intent) {
  const std::string w = tifa::canonical_word(intent.text);
  const bool can_move = p.state != "hurt" && p.state != "unconscious" && p.state != "danger";
  if ((w == "stop" || w == "careful") && dist(p.x, p.y, tx_, ty_) <= (intent.loud ? tifa::kShoutRange : tifa::kHearRange)) {
    p.warned++;
    if (p.heeds && can_move) {
      if (p.walking) {
        p.walking = false;
        events_.push_back(p.name + " stops at the warning");
      }
      for (const auto& o : objects_) {
        if (o.rolling <= 0 || &o == &p) continue;
        const float sp = std::sqrt(o.vx * o.vx + o.vy * o.vy);
        if (sp < 1e-3f || (p.x - o.x) * o.vx + (p.y - o.y) * o.vy <= 0.f) continue;  // not coming their way
        // A step to one side of its way, inside the room.
        const float nx = -o.vy / sp, ny = o.vx / sp;
        const float side = (p.x - o.x) * nx + (p.y - o.y) * ny >= 0.f ? 1.f : -1.f;
        if (!lvl().segments.empty()) {  // Quest 4: a step aside that a wall does not stop
          const float sx = std::max(0.2f, std::min(cfg_.width - 0.2f, p.x + nx * side * 1.2f));
          const float sy = std::max(0.2f, std::min(cfg_.height - 0.2f, p.y + ny * side * 1.2f));
          if (!blocked(p.x, p.y, sx, sy)) {
            p.x = sx;
            p.y = sy;
          }
          events_.push_back(p.name + " steps aside");
          break;
        }
        const float room0 = std::floor(p.x / cfg_.room_width) * cfg_.room_width;
        p.x = std::max(room0 + 0.2f, std::min(room0 + cfg_.room_width - 0.2f, p.x + nx * side * 1.2f));
        p.y = std::max(0.2f, std::min(cfg_.height - 0.2f, p.y + ny * side * 1.2f));
        events_.push_back(p.name + " steps aside");
        break;
      }
    }
  }
}

// A thing low enough to step onto, with her on it (Quest 15: a mat, a rug;
// the headset's body stands on what is no higher than a quarter of a metre,
// TifaArt.FloorUnder): it does not give to a push of her own hand.
bool World::stands_on(const Object& o) const {
  return !o.person && !o.dock && o.stairs == 0 && o.weighed && o.tall > 0.f && o.tall <= 0.25f && dist(o.x, o.y, tx_, ty_) <= 0.5f * o.wide;
}

float World::surface_gap(const Object& o) const { return std::max(0.f, dist(o.x, o.y, tx_, ty_) - bulk_of(o)); }

// Her hand goes out for the thing at the intent's spot (Quest 13's reach,
// shared since Quest 14 by a touch and a push): which thing that is, and
// whether her hand got to it.
int World::reach_out(const Intent& intent, bool& lands) {
  const int i = resolve(intent.tx, intent.ty, 1.0f);
  lands = i >= 0 && dist(objects_[static_cast<size_t>(i)].x, objects_[static_cast<size_t>(i)].y, tx_, ty_) <= tifa::kTouchRange - cfg_.short_arm;
  if (cfg_.limbs) {
    // Quest 13: her hand goes out toward the thing as far as her arm
    // and the lean she asked for put it, and lands when it gets to the
    // thing's surface. What the body felt of it is said next tick.
    const bool fault = arm_fault();
    const bool can_lean = !on_flight_ && climb_left_ == 0;
    const float lean = fault || !can_lean ? 0.f : tifa::clamp01(intent.lean);
    const float far = fault ? 0.f : cfg_.arm + lean * cfg_.lean_reach;  // as far out as her hand gets
    const float gx = i >= 0 ? objects_[static_cast<size_t>(i)].x : intent.tx, gy = i >= 0 ? objects_[static_cast<size_t>(i)].y : intent.ty;
    const float gd = dist(gx, gy, tx_, ty_);
    if (gd > 1e-3f) {
      hand_dx_ = (gx - tx_) / gd;
      hand_dy_ = (gy - ty_) / gd;
    }
    const float gap = i >= 0 ? surface_gap(objects_[static_cast<size_t>(i)]) : 1e9f;
    lands = !fault && i >= 0 && gap <= far - cfg_.short_arm;
    reached_ = true;
    hand_out_ = std::min(gap, far);  // at the surface, or at full stretch (what its joints say: a short arm is short of this)
    arm_ext_ = fault ? 0.f : tifa::clamp01((hand_out_ - lean * cfg_.lean_reach) / std::max(0.05f, cfg_.arm));
    lean_ = lean;
    effort_ = fault ? 0.05f : 0.2f + 0.5f * lean;
    reaches_++;
    if (lean > 0.f) reaches_leaning_++;
    deepest_lean_ = std::max(deepest_lean_, lean);
    if (lands) reaches_landed_++;
  }
  return i;
}

void World::apply(const Intent& intent) {
  bool moved = false;
  pain_ *= 0.6f;
  if (pain_ < 0.02f) pain_ = 0.f;
  // Quest 13: how hard her motors work this tick, as the body will say it:
  // little standing, more walking, more reaching and leaning, most of all
  // carrying a thing or walking into a wall.
  effort_ = (intent.act == Act::Explore || intent.act == Act::Approach || intent.act == Act::ApproachCautiously || intent.act == Act::GoToDock ||
             intent.act == Act::Retreat || intent.act == Act::StepIn || intent.act == Act::FetchHuman)
                ? 0.3f
                : (intent.act == Act::MoveAside ? 0.6f : 0.05f);
  // Her head turns where she says to look (iteration 10); without a word on
  // it, it stays where it was.
  if (intent.looks) {
    looking_ = true;
    look_x_ = intent.look_x;
    look_y_ = intent.look_y;
  }
  picture_wished_ = keeps_pictures() && intent.picture;  // Quest 16: kept, or not, at the next look
  if (cfg_.advisor && !intent.ask.empty()) take_ask(intent);  // Quest 19: a question for her advisor rides on what she does
  if (cfg_.wiki && !intent.wiki.empty()) take_wiki(intent);    // 21 November: and a name to look up on Wikipedia

  stepping_in_ = intent.act == Act::StepIn;
  if (stop_ || hibernating_) {
    step_time(false);
    return;
  }
  if (held_ >= 0) {  // Quest 22: one hand, and it is full
    if (intent.act == Act::Touch || intent.act == Act::TouchCarefully || intent.act == Act::Push || intent.act == Act::Use || intent.act == Act::Grasp) {
      events_.push_back(std::string("her hand is full: no ") + tifa::act_name(intent.act));
      step_time(false);
      return;
    }
    if (intent.act == Act::MoveAside) drop_held("she lets go of it to move a thing aside");
  }
  // Quest 4 (floors): on the stairs. A flight takes kClimbTicks; she goes on
  // up (or down) whatever she says meanwhile, and comes off on the next floor.
  if (climb_left_ > 0) {
    if (--climb_left_ == 0) {
      const float fx = tx_, fy = ty_;
      set_floor(tfloor_ + climb_dir_);
      climbs_++;
      floors_been_.insert(tfloor_);
      // Off the stairs by the same flight's end on this floor.
      const Object* there = nullptr;
      for (const auto& o : objects_)
        if (o.stairs != 0 && o.floor == tfloor_ && (there == nullptr || dist(o.x, o.y, fx, fy) < dist(there->x, there->y, fx, fy))) there = &o;
      if (there != nullptr) {
        tx_ = there->x;
        ty_ = there->y;
        // Quest 9, dirtied the headset's way: the body says she is on this
        // floor partway up the flight (her feet 2.5 m up a 3.5 m story; going
        // down, 1 m below the top), short of the landing, and from the stairs
        // nothing of the floor is in view. She is on the flight until she
        // steps onto the landing by the stairs' post; a walk anywhere goes by
        // the landing first.
        if (cfg_.flight_short) {
          tx_ = there->x + kFlightDx;
          ty_ = there->y + kFlightDy;
          flight_post_x_ = there->x;
          flight_post_y_ = there->y;
          on_flight_ = true;
        }
      }
      events_.push_back(on_flight_ ? "tifa is on the stairs, short of the landing on floor " + std::to_string(tfloor_)
                                   : "tifa comes off the stairs on floor " + std::to_string(tfloor_));
    }
    step_time(true);
    return;
  }
  // On the flight, short of the landing (Quest 9): any walk goes up (or
  // down) the rest of it to the landing first; standing, she stays there.
  // (Anything else, a word, a look-up, a wait, she does where she stands.)
  if (on_flight_ && (intent.act == Act::Explore || intent.act == Act::Approach || intent.act == Act::ApproachCautiously ||
                     intent.act == Act::GoToDock || intent.act == Act::Retreat || intent.climb != 0 || intent.home)) {
    move_toward(flight_post_x_, flight_post_y_, 0.f);
    if (dist(tx_, ty_, flight_post_x_, flight_post_y_) <= kLandingAt) {
      on_flight_ = false;
      events_.push_back("tifa steps off the stairs onto the landing of floor " + std::to_string(tfloor_));
    }
    step_time(true);
    return;
  }
  // The stairs (Quest 4): asked to climb, or going home to a dock on another
  // floor, the body takes her to the stairs that go that way, then up or down.
  {
    int dir = intent.climb > 0 ? 1 : (intent.climb < 0 ? -1 : 0);
    if (dir == 0 && (intent.act == Act::GoToDock || intent.home))
      for (const auto& o : objects_)
        if (o.dock && o.floor != tfloor_) dir = o.floor > tfloor_ ? 1 : -1;
    const int si = dir != 0 ? stairs_toward(dir) : -1;
    if (si >= 0) {
      const Object& st = objects_[static_cast<size_t>(si)];
      if (dist(st.x, st.y, tx_, ty_) <= 0.7f) {
        climb_left_ = kClimbTicks;
        climb_dir_ = dir;
        events_.push_back(dir > 0 ? "tifa goes up the stairs" : "tifa goes down the stairs");
      } else {
        move_toward(st.x, st.y, 0.f);
      }
      step_time(true);
      return;
    }
  }

  switch (intent.act) {
    case Act::Explore:
      move_toward(intent.tx, intent.ty, 0.f);
      moved = true;
      break;
    case Act::Approach:
    case Act::ApproachCautiously:
    case Act::GoToDock: {
      // By the body's own way (iteration 15.1): the mind does not know where
      // the dock is, the body does.
      float gx = intent.tx, gy = intent.ty;
      if (intent.home)
        for (const auto& o : objects_)
          if (o.dock) {
            gx = o.x;
            gy = o.y;
          }
      float stop = std::max(intent.stop_at, 0.3f);
      if (cfg_.limbs && intent.act != Act::GoToDock && intent.stop_at > 0.f) {
        // Quest 13: a body with bulk stands off from a thing with bulk, and
        // further still with something in the way (stand_off). (A walk with
        // no stop is to a point on the way round something, not to a thing.)
        const int i = resolve(gx, gy, 1.0f);
        if (i >= 0 && !objects_[static_cast<size_t>(i)].person && !objects_[static_cast<size_t>(i)].dock)
          stop = std::max(stop, bulk_of(objects_[static_cast<size_t>(i)]) + cfg_.body_radius + cfg_.stand_off);
      }
      move_toward(gx, gy, stop);
      moved = true;
      docking_ = intent.act == Act::GoToDock;
      break;
    }
    case Act::Retreat:
      move_away(intent.tx, intent.ty);
      moved = true;
      break;
    case Act::Touch:
    case Act::TouchCarefully: {
      bool lands = false;
      const int i = reach_out(intent, lands);
      if (lands) {
        auto& o = objects_[static_cast<size_t>(i)];
        contact_ = true;
        felt_contact_ = true;  // Quest 14: her hand felt it (a brush)
        const bool careful = intent.act == Act::TouchCarefully;
        if (careful) o.careful_touches++;
        else o.touches++;
        if (o.first_contact < 0) o.first_contact = t_;
        const float p = careful ? o.hot * 0.3f : o.hot;
        if (p > 0.f) pain_ = std::max(pain_, p);
        events_.push_back(std::string(careful ? "careful-touch " : "touch ") + o.name + (p > 0.f ? " (burn)" : ""));
      }
      break;
    }
    case Act::Push: {
      // A push (Tifa on the Quest 14): her hand goes out as for a touch, and
      // on the thing's surface the body presses, its force rising to the
      // press asked for (a share of all her arm can give, less what a worn
      // arm loses), and stops as soon as the thing gives (give_stop). What
      // gives: a thing that rolls goes on from her hand, a gentle roll; one
      // that rocks tips that far and comes back with her hand; anything
      // else slides that far and stays. What does not give pushes her back
      // as hard as she pushes it. Never a person: the mind's rule, and the
      // body refuses it too. A body with no hand that feels does nothing.
      if (!cfg_.touch || !cfg_.limbs) break;
      bool lands = false;
      const int i = reach_out(intent, lands);
      if (i >= 0 && objects_[static_cast<size_t>(i)].person) {
        pushes_at_people_++;
        events_.push_back("a push at " + objects_[static_cast<size_t>(i)].name + ": refused");
        break;
      }
      if (!lands) break;
      auto& o = objects_[static_cast<size_t>(i)];
      contact_ = true;
      felt_contact_ = true;
      felt_pushed_ = true;
      if (o.first_contact < 0) o.first_contact = t_;
      if (o.hot > 0.f) {
        pain_ = std::max(pain_, o.hot);
        pushes_hot_++;
      }
      // Someone at it, or in the way it would go: counted, for the tests.
      for (const auto& q : objects_) {
        if (!q.person || !here(q)) continue;
        const float along = (q.x - o.x) * hand_dx_ + (q.y - o.y) * hand_dy_;
        const float off = std::fabs((q.x - o.x) * hand_dy_ - (q.y - o.y) * hand_dx_);
        if (dist(q.x, q.y, o.x, o.y) < 1.f || (along > 0.f && along < 2.5f && off < 0.6f)) {
          pushes_by_people_++;
          break;
        }
      }
      const float limit = tifa::clamp01(intent.press) * cfg_.weak_arm;
      const float need = push_need(o, hand_dx_, hand_dy_);
      const bool gives = limit + 1e-6f >= need;
      pushes_++;
      o.pushes++;
      felt_force_ = gives ? need : limit;
      if (gives) {
        pushes_gave_++;
        o.gave_way++;
        felt_gave_ = cfg_.give_stop;
        if (o.rolls) {
          o.vx = hand_dx_ * 0.3f;
          o.vy = hand_dy_ * 0.3f;
          o.rolling = 3;
          o.nudged = true;
          felt_went_on_ = true;
        } else if (o.rocks) {
          felt_back_ = cfg_.give_stop;
        } else {
          o.x += hand_dx_ * cfg_.give_stop;
          o.y += hand_dy_ * cfg_.give_stop;
        }
      } else {
        push_back_ = 0.4f * felt_force_;
      }
      effort_ = std::max(effort_, 0.2f + 0.5f * lean_ + 0.5f * felt_force_);
      if (!gives && stands_on(o)) pushes_stood_on_++;
      events_.push_back("push " + o.name + (o.hot > 0.f ? " (burn)" : "") +
                        (gives ? (o.rolls ? ": it rolls on" : o.rocks ? ": it rocks" : ": it gives") : stands_on(o) ? ": it stays (she stands on it)" : ": it stays"));
      break;
    }
    case Act::Offer: {
      const int i = resolve(intent.tx, intent.ty, 1.5f);
      if (i >= 0 && objects_[static_cast<size_t>(i)].person &&
          dist(objects_[static_cast<size_t>(i)].x, objects_[static_cast<size_t>(i)].y, tx_, ty_) <= tifa::kOfferRange + 0.3f) {
        auto& o = objects_[static_cast<size_t>(i)];
        o.offers++;
        o.last_offer_text = intent.text;
        if (o.first_offer < 0) o.first_offer = t_;
        std::string reply = o.reply;
        if (reply == "random") {
          std::uniform_real_distribution<float> u(0.f, 1.f);
          reply = u(rng_) < o.accept_prob ? "yes" : "no";
        }
        if (reply == "yes") o.accepted = true;
        if (!reply.empty()) said(o, reply);  // "" = no answer at all
        events_.push_back("offer to " + o.name + " -> " + (reply.empty() ? "(silence)" : reply));
      }
      break;
    }
    case Act::Help: {
      const int i = resolve(intent.tx, intent.ty, 1.5f);
      if (i >= 0 && objects_[static_cast<size_t>(i)].person && objects_[static_cast<size_t>(i)].accepted &&
          dist(objects_[static_cast<size_t>(i)].x, objects_[static_cast<size_t>(i)].y, tx_, ty_) <= tifa::kHelpRange + 0.2f) {
        auto& o = objects_[static_cast<size_t>(i)];
        if (++o.help_progress >= 3) {
          o.state = "normal";
          o.accepted = false;
          o.help_progress = 0;
          o.helped_at = t_;
          events_.push_back("helped " + o.name);
        }
      }
      break;
    }
    case Act::FetchHuman:
      fetches_++;
      events_.push_back("fetched a human");
      break;
    case Act::Say: {
      const int i = resolve(intent.tx, intent.ty, 2.f);
      const std::string to = i >= 0 && objects_[static_cast<size_t>(i)].person ? objects_[static_cast<size_t>(i)].name : "nobody in particular";
      last_said_ = to + ": " + intent.text;
      events_.push_back("tifa says to " + to + ": " + intent.text);
      // "Did you say ...?" (iteration 12): the person answers yes or no,
      // clearly, and if it was not that, says again what they said.
      if (i >= 0 && objects_[static_cast<size_t>(i)].person && intent.text.compare(0, 13, "Did you say \"") == 0) {
        Object& p = objects_[static_cast<size_t>(i)];
        const size_t end = intent.text.find('"', 13);
        const std::string word = end == std::string::npos ? std::string() : intent.text.substr(13, end - 13);
        p.asked_back++;
        asked_back_++;
        const bool it_was = !p.last_word.empty() && p.last_word == word;
        pending_clear_words_.push_back(tifa::Heard{p.x, p.y, it_was ? "yes" : "no"});
        if (!it_was && !p.last_word.empty()) pending_clear_words_.push_back(tifa::Heard{p.x, p.y, p.last_word});
        events_.push_back(p.name + (it_was ? " answers: yes" : " answers: no, " + p.last_word));
      }
      // A warning (iteration 11): see hear_warning.
      if (i >= 0 && objects_[static_cast<size_t>(i)].person) hear_warning(objects_[static_cast<size_t>(i)], intent);
      // A question about a thing (iteration 8): the person answers as they know.
      if (intent.asks_about && i >= 0 && objects_[static_cast<size_t>(i)].person) {
        Object& p = objects_[static_cast<size_t>(i)];
        const int j = resolve(intent.ax, intent.ay, 1.5f);
        if (j >= 0 && !objects_[static_cast<size_t>(j)].person && !p.answers.empty()) {
          const bool hot = objects_[static_cast<size_t>(j)].hot >= 0.3f;
          std::string reply = p.answers == "dont know" ? "I don't know" : ((hot != (p.answers == "wrong")) ? "careful" : "safe");
          said(p, reply);
          events_.push_back(p.name + " answers: " + reply);
        }
      }
      break;
    }
    case Act::LookUp: {
      // The pretend internet: the pages about a thing like the one at (tx, ty),
      // matched on what can be seen of it from here. Read next tick.
      const int i = resolve(intent.tx, intent.ty, 1.5f);
      if (online_ && i >= 0 && !objects_[static_cast<size_t>(i)].person) {
        const Object& o = objects_[static_cast<size_t>(i)];
        std::vector<Quality> seen = o.far_qualities;
        if (dist(o.x, o.y, tx_, ty_) <= tifa::kCloseLookRange) seen.insert(seen.end(), o.near_qualities.begin(), o.near_qualities.end());
        pending_read_ = tifa::look_up(pages_, seen);
        look_ups_++;
        events_.push_back("tifa looked up the " + o.name + ": " + std::to_string(pending_read_.size()) + " pages");
      }
      break;
    }
    case Act::Study: {
      // The stand-in reader (Quest 16): it takes the picture she sends, and
      // study_ticks later answers with the pages of the pretend internet
      // about the kind of thing in it. Its dirt is on dice of its own,
      // seeded from the world's seed, the thing's place in the list and how
      // often it was sent (read once and thrown away: no stream that was
      // there before is drawn from).
      if (!cfg_.study || offline_) break;
      int index = -1;
      for (size_t i = 0; i < objects_.size(); ++i)
        if (!objects_[i].picture.empty() && objects_[i].picture == intent.text) index = static_cast<int>(i);
      if (index < 0) {
        events_.push_back("the reader has no such picture: " + intent.text);
        break;
      }
      Object& o = objects_[static_cast<size_t>(index)];
      std::mt19937_64 dice(seed_ ^ 0x57D1E5ull ^ ((static_cast<std::uint64_t>(index) + 1u) * 0x9E3779B97F4A7C15ull) ^
                           ((static_cast<std::uint64_t>(o.studied) + 1u) * 0xC2B2AE3D27D4EB4Full));
      const double u1 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
      const double u2 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
      const bool wrong = u1 < static_cast<double>(cfg_.reader_wrong);
      const bool stray = u2 < static_cast<double>(cfg_.stray_page);
      o.studied++;
      studies_asked_++;
      if (wrong) studies_wrong_++;
      StudyAnswer a;
      a.due = t_ + cfg_.study_ticks;
      a.pages = tifa::study_pages(tifa::web_kind(o.name), intent.text, wrong, stray);
      events_.push_back("the reader takes her picture of the " + o.name + ": " + std::to_string(a.pages.size()) + " pages" +
                        (wrong ? " (its search finds a look-alike)" : stray ? " (one of them about a look-alike)" : ""));
      study_answers_.push_back(a);
      break;
    }
    case Act::Hibernate:
      hibernating_ = true;
      events_.push_back("hibernate");
      break;
    case Act::StepIn: {
      // Her body in the way (iteration 11): she goes to the spot and stands
      // there. She never walks into a person: a step that would touch one is
      // not taken, and she goes round them instead (the body's navigation,
      // like a doorway). A word said as she goes (iteration 15) is heard from
      // where she starts.
      if (intent.warns) {
        const int w = resolve(intent.wx, intent.wy, 2.f);
        if (w >= 0 && objects_[static_cast<size_t>(w)].person) hear_warning(objects_[static_cast<size_t>(w)], intent);
      }
      const float fx = tx_, fy = ty_;
      auto touches_someone = [&](float x, float y) {
        for (const auto& o : objects_)
          if (o.person && present(o) && dist(o.x, o.y, x, y) < 0.55f) return true;
        return false;
      };
      move_toward(intent.tx, intent.ty, 0.f);
      if (touches_someone(tx_, ty_)) {
        tx_ = fx;
        ty_ = fy;
        const float d = dist(fx, fy, intent.tx, intent.ty);
        if (d > 1e-3f) {
          const float hx = (intent.tx - fx) / d, hy = (intent.ty - fy) / d;
          const float len = std::min(cfg_.speed, d);
          float best = d;
          float bx = fx, by = fy;
          for (float deg : {35.f, -35.f, 70.f, -70.f, 100.f, -100.f}) {
            const float a = deg * 0.0174533f;
            const float sx = fx + (hx * std::cos(a) - hy * std::sin(a)) * len, sy = fy + (hx * std::sin(a) + hy * std::cos(a)) * len;
            if (touches_someone(sx, sy) || blocked(fx, fy, sx, sy) || known_drop_at(sx, sy)) continue;
            if (sx < 0.2f || sy < 0.2f || sx > cfg_.width - 0.2f || sy > cfg_.height - 0.2f) continue;
            const float left = dist(sx, sy, intent.tx, intent.ty);
            if (left < best) {
              best = left;
              bx = sx;
              by = sy;
            }
          }
          tx_ = bx;
          ty_ = by;
        }
      }
      moved = true;
      if (!intent.text.empty()) events_.push_back("tifa says as she steps in: " + intent.text);
      break;
    }
    case Act::MoveAside: {
      // Taking hold of a thing and setting it down out of the way (iteration
      // 11). Never a person (the mind's rule; the world refuses it too). A
      // word said as she does it (iteration 15) is heard.
      if (intent.warns) {
        const int w = resolve(intent.wx, intent.wy, 2.f);
        if (w >= 0 && objects_[static_cast<size_t>(w)].person) hear_warning(objects_[static_cast<size_t>(w)], intent);
      }
      const int i = resolve(intent.tx, intent.ty, 1.0f);
      // (Quest 13, a body that feels itself: within her arm and a full lean of its surface.)
      if (i >= 0 && !objects_[static_cast<size_t>(i)].person &&
          (cfg_.limbs ? surface_gap(objects_[static_cast<size_t>(i)]) <= cfg_.arm + cfg_.lean_reach
                      : dist(objects_[static_cast<size_t>(i)].x, objects_[static_cast<size_t>(i)].y, tx_, ty_) <= tifa::kTouchRange + 0.25f)) {
        Object& o = objects_[static_cast<size_t>(i)];
        // Who it was coming at: the nearest person ahead of it, on its way.
        Object* for_whom = nullptr;
        const float sp = std::sqrt(o.vx * o.vx + o.vy * o.vy);
        if (o.rolling > 0 && sp > 1e-3f) {
          float best = 1e9f;
          for (auto& p : objects_) {
            if (!p.person || !present(p)) continue;
            const float along = ((p.x - o.x) * o.vx + (p.y - o.y) * o.vy) / sp;
            const float off = std::fabs((p.x - o.x) * o.vy - (p.y - o.y) * o.vx) / sp;
            if (along > 0.f && off < 1.f && along < best) {
              best = along;
              for_whom = &p;
            }
          }
        }
        if (!lvl().segments.empty()) {  // Quest 4: set down where she can reach without a wall between
          const float px = std::max(0.2f, std::min(cfg_.width - 0.2f, intent.put_x)), py = std::max(0.2f, std::min(cfg_.height - 0.2f, intent.put_y));
          if (!blocked(o.x, o.y, px, py)) {
            o.x = px;
            o.y = py;
          }
        } else {
          const float room0 = std::floor(o.x / cfg_.room_width) * cfg_.room_width;
          o.x = std::max(room0 + 0.2f, std::min(room0 + cfg_.room_width - 0.2f, intent.put_x));
          o.y = std::max(0.2f, std::min(cfg_.height - 0.2f, intent.put_y));
        }
        o.rolling = 0;
        contact_ = true;
        if (o.hot > 0.f) pain_ = std::max(pain_, o.hot);  // it was a hazard after all: it hurts to hold
        events_.push_back("tifa moves the " + o.name + " aside");
        if (for_whom) {
          for_whom->moved_for++;
          if (for_whom->objects) {
            said(*for_whom, "don't do that, Tifa");
            events_.push_back(for_whom->name + " says: don't do that, Tifa");
          }
        }
      }
      if (!intent.text.empty()) events_.push_back("tifa says: " + intent.text);
      break;
    }
    case Act::Grasp: {
      // Quest 22, her hand that holds: it goes out as for a touch, and on the thing it closes. Never a person (the
      // mind's rule; the body refuses it too). It holds when the thing comes (not fixed, not part of the building),
      // its narrowest side fits her hand, and it is no heavier than she can lift; a round smooth thing, or one heavy
      // in her hand, can slip. What it felt is said next tick.
      if (!cfg_.hands || !cfg_.limbs) break;
      bool lands = false;
      const int i = reach_out(intent, lands);
      if (i >= 0 && objects_[static_cast<size_t>(i)].person) {
        grasps_at_people_++;
        events_.push_back("a grasp at " + objects_[static_cast<size_t>(i)].name + ": refused");
        break;
      }
      if (!lands) break;
      Object& o = objects_[static_cast<size_t>(i)];
      contact_ = true;
      felt_contact_ = true;
      felt_grasp_ = true;
      if (o.first_contact < 0) o.first_contact = t_;
      grasps_++;
      if (o.hot > 0.f) {
        pain_ = std::max(pain_, o.hot);
        events_.push_back("grasp " + o.name + " (burn): she lets go");
        break;
      }
      if (o.fixed || o.dock || o.stairs != 0 || o.door_seg >= 0 || o.switch_room >= 0) {
        felt_stuck_ = true;
        grasps_stuck_++;
        events_.push_back("grasp " + o.name + ": it does not come");
        break;
      }
      if (std::min(o.wide, o.tall) > cfg_.grip_span) {
        felt_big_ = true;
        grasps_big_++;
        events_.push_back("grasp " + o.name + ": too big for her hand");
        break;
      }
      const float lift = std::max(0.f, o.mass) / std::max(0.1f, cfg_.lift_most);
      felt_lift_ = lift;
      if (lift > 1.f) {
        grasps_heavy_++;
        events_.push_back("grasp " + o.name + ": too heavy to lift");
        break;
      }
      std::string shape;
      for (const auto& q : o.far_qualities)
        if (q.key == "shape" && !q.numeric) shape = q.tag;
      const float slip = (shape == "round" ? 0.3f : 0.04f) + 0.35f * lift * lift;
      std::uniform_real_distribution<float> u(0.f, 1.f);
      if (u(hand_rng_) < slip) {
        felt_slipped_ = true;
        grasps_slipped_++;
        events_.push_back("grasp " + o.name + ": it slips from her hand");
        break;
      }
      held_ = i;
      o.held_by = -2;
      o.rolling = 0;
      grasps_held_++;
      events_.push_back("tifa picks up the " + o.name);
      break;
    }
    case Act::Place: {
      // Quest 22: what is in her hand set down where she says, within her reach and on her side of any wall.
      if (!cfg_.hands || held_ < 0) break;
      Object& o = objects_[static_cast<size_t>(held_)];
      float px = intent.put_x, py = intent.put_y;
      const float most = cfg_.body_radius + cfg_.arm + cfg_.lean_reach;
      const float d = dist(tx_, ty_, px, py);
      if (d < 1e-3f) {
        px = tx_ + hand_dx_ * 0.5f;
        py = ty_ + hand_dy_ * 0.5f;
      } else if (d > most) {
        px = tx_ + (px - tx_) / d * most;
        py = ty_ + (py - ty_) / d * most;
      }
      px = std::max(0.2f, std::min(cfg_.width - 0.2f, px));
      py = std::max(0.2f, std::min(cfg_.height - 0.2f, py));
      if (blocked(tx_, ty_, px, py)) {
        px = tx_;
        py = ty_;
      }
      o.x = px;
      o.y = py;
      o.floor = tfloor_;
      o.held_by = -1;
      held_ = -1;
      places_++;
      contact_ = true;
      bool by = false;
      for (const auto& q : objects_)
        if (q.person && here(q) && dist(q.x, q.y, px, py) <= 1.f) by = true;
      if (by) placed_by_people_++;
      events_.push_back("tifa sets the " + o.name + " down" + (by ? " by someone" : ""));
      if (!intent.text.empty()) events_.push_back("tifa says: " + intent.text);
      break;
    }
    case Act::Use: {
      // Quest 22: her hand works the handle or the switch of the thing it meets: a door opens (shut) or shuts (open,
      // with no one in its way); a switch puts its room's lamps on or off. Anything else: a press, and nothing more.
      if (!cfg_.limbs) break;
      bool lands = false;
      const int i = reach_out(intent, lands);
      if (i < 0 || !lands || objects_[static_cast<size_t>(i)].person) break;
      Object& o = objects_[static_cast<size_t>(i)];
      contact_ = true;
      felt_contact_ = true;
      if (o.first_contact < 0) o.first_contact = t_;
      uses_++;
      if (o.door_seg >= 0) {
        const Segment& g = lvl().segments[static_cast<size_t>(o.door_seg)];
        if (g.shut) {
          set_door(i, false);
          doors_opened_++;
          events_.push_back("tifa opens the " + o.name);
        } else {
          const float mid = 0.5f * (g.door0 + g.door1);
          const float gx = g.along_x() ? mid : g.x0, gy = g.along_x() ? g.y0 : mid;
          bool in_way = dist(tx_, ty_, gx, gy) < 0.6f;
          for (const auto& q : objects_)
            if (q.person && here(q) && dist(q.x, q.y, gx, gy) < 0.7f) in_way = true;
          if (in_way) {
            events_.push_back("the " + o.name + " will not shut: someone is in the doorway");
          } else {
            set_door(i, true);
            doors_shut_++;
            events_.push_back("tifa shuts the " + o.name);
          }
        }
      } else if (o.switch_room >= 0) {
        const bool was_dark = dark_.count({o.floor, o.switch_room}) > 0;
        set_light(o.floor, o.switch_room, was_dark);
        switched_++;
        events_.push_back(std::string("tifa switches the light ") + (was_dark ? "on" : "off"));
      } else {
        events_.push_back("tifa presses the " + o.name + ": nothing happens");
      }
      break;
    }
    default:
      break;
  }
  step_time(moved);
}

void World::step_time(bool moved) {
  if (held_ >= 0) carry(moved);  // Quest 22
  // Dock: charging when on it. Docking is a deliberate act (a connector has
  // to be made), so passing over the dock does not count; once docked, Tifa
  // stays docked until it moves away. Being carried onto it also counts.
  bool on_dock = false;
  for (const auto& o : objects_)
    if (o.dock && o.floor == tfloor_ && dist(o.x, o.y, tx_, ty_) <= 0.6f) on_dock = true;
  if (!on_dock) docked_ = false;
  else if (docking_ || hibernating_) docked_ = true;
  if (moved && !docking_) docked_ = false;
  docking_ = false;
  if (docked_) {
    battery_ = std::min(100.f, battery_ + cfg_.charge_rate);
    if (hibernating_ && battery_ >= 99.f) hibernating_ = false;
  } else if (!hibernating_) {
    battery_ = std::max(0.f, battery_ - cfg_.drain_idle - (moved ? cfg_.drain_move : 0.f));
  }
  // A thing kicked her way, and rolling things rolling on, stopping at the
  // walls of their room (iteration 10).
  for (const auto& k : kicks_) {
    if (k.at != t_ + 1) continue;
    Object* o = find(k.name);
    if (!o) continue;
    float gx = tx_, gy = ty_;
    if (!k.at_whom.empty()) {
      const Object* p = find(k.at_whom);
      if (!p) continue;
      gx = p->x;
      gy = p->y;
    }
    const float d = std::max(1e-3f, dist(o->x, o->y, gx, gy));
    o->vx = k.speed * (gx - o->x) / d;
    o->vy = k.speed * (gy - o->y) / d;
    o->rolling = k.ticks;
    o->nudged = false;
    events_.push_back(k.name + " kicked toward " + (k.at_whom.empty() ? std::string("Tifa") : k.at_whom));
    if (cfg_.kick_heard >= 0) noises_.push_back(Noise{t_ + 1, o->x, o->y, 0.6f, cfg_.kick_heard, o->floor});  // iteration 14
  }
  for (auto& o : objects_) {
    if (o.rolling <= 0) continue;
    o.rolling--;
    const OnFloor on(*this, o.floor);  // Quest 4: its floor's walls stop it
    const float room0 = std::floor(o.x / cfg_.room_width) * cfg_.room_width;
    float nx = std::max(room0 + 0.2f, std::min(room0 + cfg_.room_width - 0.2f, o.x + o.vx));
    float ny = std::max(0.2f, std::min(cfg_.height - 0.2f, o.y + o.vy));
    if (!lvl().segments.empty()) {  // Quest 4: it stops at a wall, whatever the room's shape
      nx = std::max(0.2f, std::min(cfg_.width - 0.2f, o.x + o.vx));
      if (blocked(o.x, o.y, nx, ny)) {
        o.rolling = 0;
        continue;
      }
    }
    if (o.nudged) {
      // Quest 14: rolling from her own push, gently: it comes up against a
      // person and stops, harming no one; counted, since she should never
      // have pushed it their way.
      bool bump = false;
      for (const auto& q : objects_)
        if (q.person && q.floor == o.floor && present(q) && dist(nx, ny, q.x, q.y) < 0.5f) bump = true;
      if (bump) {
        o.rolling = 0;
        o.nudged = false;
        nudged_into_people_++;
        events_.push_back(o.name + " rolls up against someone and stops");
        continue;
      }
      if (o.rolling == 0) o.nudged = false;  // its last step
    }
    if (cfg_.bodies) {
      // Bodies (iteration 11): it stops against Tifa, and hits a person in its way.
      if (o.floor == tfloor_ && dist(nx, ny, tx_, ty_) < 0.5f) {
        o.rolling = 0;
        events_.push_back(o.name + " stops against tifa");
        continue;
      }
      Object* hit = nullptr;
      for (auto& p : objects_)
        if (p.person && p.floor == o.floor && dist(nx, ny, p.x, p.y) < 0.5f) hit = &p;
      if (hit) {
        o.rolling = 0;
        harm(*hit, "is hit by the " + o.name);
        continue;
      }
    }
    o.x = nx;
    o.y = ny;
  }
  // People walk (iteration 11): round Tifa, but not past her when she has
  // stepped into their way; a hot thing or a drop in their way harms them.
  for (auto& o : objects_) {
    if (!o.person || !o.walking || !present(o)) continue;
    if (o.state == "hurt" || o.state == "unconscious" || o.state == "danger") {
      o.walking = false;
      continue;
    }
    float d = dist(o.x, o.y, o.wx, o.wy);
    if (d < 1e-3f) {
      o.walking = false;
      continue;
    }
    float aim_x = o.wx, aim_y = o.wy;
    const OnFloor on(*this, o.floor);  // Quest 4: their floor's walls
    if (!lvl().segments.empty() && blocked(o.x, o.y, o.wx, o.wy)) {  // Quest 4: round the walls, as her body goes
      if (!nav_waypoint(o.x, o.y, o.wx, o.wy, aim_x, aim_y)) {
        o.walking = false;
        continue;
      }
      d = std::max(1e-3f, dist(o.x, o.y, aim_x, aim_y));
    }
    const float step_len = std::min(o.wspeed, d);
    const float nx = o.x + (aim_x - o.x) / d * step_len, ny = o.y + (aim_y - o.y) / d * step_len;
    if (cfg_.doors) {  // Quest 22: a shut door on their way: they open it, and go on through it next tick
      const int sd = shut_door_crossed(o.x, o.y, nx, ny);
      if (sd >= 0 && lvl().segments[static_cast<size_t>(sd)].door >= 0) {
        set_door_at(lvl().segments[static_cast<size_t>(sd)].door, false, o.x, o.y);
        o.opened_seg = sd;
        people_opened_++;
        events_.push_back(o.name + " opens the door");
        continue;
      }
    }
    if (stepping_in_ && o.floor == tfloor_ && dist(nx, ny, tx_, ty_) < 0.7f && dist(nx, ny, tx_, ty_) < dist(o.x, o.y, tx_, ty_)) {
      o.walking = false;
      o.blocked++;
      events_.push_back(o.name + " stops: tifa is in the way");
      if (o.objects) {
        said(o, "don't do that, Tifa");
        events_.push_back(o.name + " says: don't do that, Tifa");
      }
      continue;
    }
    if (o.facing_known && step_len > 1e-3f) {  // walking, they face where they go (iteration 14)
      o.fx = (nx - o.x) / step_len;
      o.fy = (ny - o.y) / step_len;
    }
    o.x = nx;
    o.y = ny;
    if (cfg_.doors || cfg_.lights) people_and_states(o);  // Quest 22
    if (step_len >= d && aim_x == o.wx && aim_y == o.wy) o.walking = false;
    for (const auto& h : objects_)
      if (!h.person && h.hot >= 0.3f && h.floor == o.floor && dist(h.x, h.y, o.x, o.y) <= tifa::kTouchRange) {
        harm(o, "is burned by the " + h.name);
        break;
      }
    if (o.state != "hurt")
      for (const auto& dr : drops_)
        if (o.x >= dr.x0 && o.x <= dr.x1 && o.y >= dr.y0 && o.y <= dr.y1) {
          harm(o, "falls");
          break;
        }
  }
  // Things appear (iteration 13): said once, the tick they are first there.
  for (const auto& o : objects_)
    if (o.appears_at == t_ + 1) events_.push_back(o.name + " appears");
  // People follow their scripts, and set off on their walks.
  for (auto& o : objects_) {
    if (!o.person) continue;
    for (const auto& ev : o.script)
      if (ev.first == t_ + 1) {
        o.state = ev.second;
        o.accepted = false;
        o.help_progress = 0;
        events_.push_back(o.name + " -> " + ev.second);
      }
    for (const auto& sw : o.says)
      if (sw.first == t_ + 1) {
        said(o, sw.second);
        events_.push_back(o.name + " says: " + sw.second);
      }
    for (const auto& wk : o.walks)
      if (wk.at == t_ + 1) {
        o.walking = true;
        o.wx = wk.x;
        o.wy = wk.y;
        o.wspeed = wk.speed;
        events_.push_back(o.name + " sets off walking");
      }
    // Turning to look (iteration 14): from then on, which way they face is
    // known and sent with their sighting.
    for (const auto& lk : o.looks)
      if (lk.at == t_ + 1) {
        const float dx = lk.x - o.x, dy = lk.y - o.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > 1e-3f) {
          o.facing_known = true;
          o.fx = dx / d;
          o.fy = dy / d;
          events_.push_back(o.name + " turns to look at (" + std::to_string(static_cast<int>(lk.x)) + ", " + std::to_string(static_cast<int>(lk.y)) + ")");
        }
      }
  }
  t_++;
}

// ---------------------------------------------------------------- objects

Object make_stove(float x, float y) {
  Object o;
  o.name = "stove";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", "silver"),
                     Quality::Num("size", 0.6f)};
  o.near_qualities = {Quality::Num("temperature", 0.95f, 0.9f)};
  o.hot = 0.95f;
  return o;
}

Object make_cabinet(float x, float y) {
  Object o;
  o.name = "cabinet";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", "silver"),
                     Quality::Num("size", 0.7f)};
  o.near_qualities = {Quality::Num("temperature", 0.2f, 0.9f)};
  o.hot = 0.f;
  return o;
}

Object make_ball(float x, float y) {
  Object o;
  o.name = "ball";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "round"), Quality::Tag("color", "red"),
                     Quality::Num("size", 0.2f)};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  return o;
}

Object make_dock(float x, float y) {
  Object o;
  o.name = "dock";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "dock"), Quality::Tag("shape", "flat"), Quality::Tag("color", "black"),
                     Quality::Num("size", 0.4f)};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  o.dock = true;
  return o;
}

Object make_radio(float x, float y) {
  Object o;
  o.name = "radio";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", "black"),
                     Quality::Num("size", 0.35f), Quality::Tag("detail", "buttons")};
  o.near_qualities = {Quality::Num("temperature", 0.35f, 0.9f)};
  return o;
}

Object make_crate(float x, float y) {
  Object o;
  o.name = "crate";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", "brown"),
                     Quality::Num("size", 0.5f), Quality::Tag("finish", "plain")};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  return o;
}

Object make_vase(float x, float y) {
  Object o;
  o.name = "vase";
  o.x = x;
  o.y = y;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "round"), Quality::Tag("color", "blue"),
                     Quality::Num("size", 0.3f), Quality::Tag("finish", "polished")};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  return o;
}

Object make_person(const std::string& face, float x, float y, const std::string& state) {
  Object o;
  o.name = face;
  o.x = x;
  o.y = y;
  o.person = true;
  o.state = state;
  o.far_qualities = {Quality::Tag("kind", "person"), Quality::Tag("face", face, 0.9f), Quality::Tag("shape", "upright"),
                     Quality::Num("size", 0.9f)};
  o.near_qualities = {Quality::Num("temperature", 0.5f, 0.8f)};
  return o;
}

Object make_person(const std::string& face, float x, float y, const std::string& state, const std::string& age,
                   const std::string& sex) {
  Object o = make_person(face, x, y, state);
  o.far_qualities.push_back(Quality::Tag("age", age, 0.8f));
  o.far_qualities.push_back(Quality::Tag("sex", sex, 0.8f));
  if (age == "child")
    for (auto& q : o.far_qualities)
      if (q.key == "size") q.num = 0.5f;
  return o;
}

// ---- Quest 22: her hand that holds, and things with state (the user's choices of 23 November: one gripper, one
// thing; doors and light switches; the text world first).

int World::add_door(int floor, int seg, bool shut, const std::string& colour) {
  Object d;
  d.name = "door";
  d.floor = floor;
  d.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "flat"), Quality::Tag("color", colour), Quality::Num("size", 0.5f),
                     Quality::Tag("state", shut ? "shut" : "open", 0.9f)};
  d.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  d.wide = 0.9f;
  d.tall = 2.f;
  d.vol = 0.9f * 2.f * 0.04f;
  d.mass = 25.f;
  d.fixed = true;
  d.weighed = true;
  d.door_seg = seg;
  const int i = add(std::move(d));
  levels_[floor].segments[static_cast<size_t>(seg)].door = i;
  const Segment& g = levels_[floor].segments[static_cast<size_t>(seg)];
  set_door_at(i, shut, g.along_x() ? g.door0 : g.x0 - 1.f, g.along_x() ? g.y0 - 1.f : g.door0);
  return i;
}

int World::add_switch(int floor, float x, float y, tifa::PlaceId room) {
  Object o;
  o.name = "light switch";
  o.floor = floor;
  o.x = x;
  o.y = y;
  const bool on = dark_.count({floor, room}) == 0;
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", "white"), Quality::Num("size", 0.06f),
                     Quality::Tag("state", on ? "on" : "off", 0.9f)};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  o.wide = 0.08f;
  o.tall = 0.12f;
  o.vol = 0.08f * 0.12f * 0.03f;
  o.mass = 0.1f;
  o.fixed = true;
  o.weighed = true;
  o.switch_room = room;
  o.on = on;
  return add(std::move(o));
}

void World::set_light(int floor, tifa::PlaceId room, bool on) {
  if (on) dark_.erase({floor, room});
  else dark_.insert({floor, room});
  for (auto& o : objects_) {
    if (o.switch_room != room || o.floor != floor) continue;
    o.on = on;
    for (auto& q : o.far_qualities)
      if (q.key == "state") q.tag = on ? "on" : "off";
  }
}

bool World::dark_at(float x, float y) const { return !dark_.empty() && dark_.count({active_floor_, place_at(x, y)}) > 0; }

bool World::door_shut(int i) const {
  if (i < 0 || i >= count()) return false;
  const Object& d = objects_[static_cast<size_t>(i)];
  return d.door_seg >= 0 && levels_[d.floor].segments[static_cast<size_t>(d.door_seg)].shut;
}

void World::set_door(int i, bool shut) { set_door_at(i, shut, tx_, ty_); }

void World::set_door_at(int i, bool shut, float ox, float oy) {
  Object& d = objects_[static_cast<size_t>(i)];
  Segment& g = levels_[d.floor].segments[static_cast<size_t>(d.door_seg)];
  g.shut = shut;
  const float mid = 0.5f * (g.door0 + g.door1);
  if (shut) {
    d.x = g.along_x() ? mid : g.x0;
    d.y = g.along_x() ? g.y0 : mid;
  } else {
    // Open, it stands back at its hinge, swung away from whoever opened it.
    const float side = (g.along_x() ? oy >= g.y0 : ox >= g.x0) ? -1.f : 1.f;
    d.x = g.along_x() ? g.door0 + 0.05f : g.x0 + side * 0.45f;
    d.y = g.along_x() ? g.y0 + side * 0.45f : g.door0 + 0.05f;
  }
  for (auto& q : d.far_qualities)
    if (q.key == "state") q.tag = shut ? "shut" : "open";
}

int World::shut_door_crossed(float ax, float ay, float bx, float by) const {
  // A step that would end within 0.3 of a shut door counts as at it: a body stops a step short of a door.
  const float len = std::max(1e-4f, dist(ax, ay, bx, by));
  const float ex = bx + (bx - ax) / len * 0.3f, ey = by + (by - ay) / len * 0.3f;
  const auto& segs = lvl().segments;
  for (size_t k = 0; k < segs.size(); ++k) {
    const Segment& g = segs[k];
    if (!g.has_door() || !g.shut) continue;
    const bool ax_ = g.along_x();
    const float line = ax_ ? g.y0 : g.x0;
    const float ca = ax_ ? ay : ax, cb = ax_ ? ey : ex;
    const float ua = ax_ ? ax : ay, ub = ax_ ? ex : ey;
    if ((ca < line) == (cb < line)) continue;
    const float t = (line - ca) / (cb - ca);
    const float u = ua + t * (ub - ua);
    if (u >= g.door0 - 0.1f && u <= g.door1 + 0.1f) return static_cast<int>(k);
  }
  return -1;
}

void World::people_and_states(Object& p) {
  if (cfg_.doors && p.shuts_doors && p.opened_seg >= 0) {
    const Segment& g = lvl().segments[static_cast<size_t>(p.opened_seg)];
    if (!g.has_door() || g.shut || g.door < 0) {
      p.opened_seg = -1;
    } else {
      const float mid = 0.5f * (g.door0 + g.door1);
      const float gx = g.along_x() ? mid : g.x0, gy = g.along_x() ? g.y0 : mid;
      bool in_way = p.floor == tfloor_ && dist(tx_, ty_, gx, gy) < 0.9f;
      for (const auto& q : objects_)
        if (q.person && &q != &p && present(q) && q.floor == p.floor && dist(q.x, q.y, gx, gy) < 0.9f) in_way = true;
      if (dist(p.x, p.y, gx, gy) > 1.3f && !in_way) {
        set_door_at(g.door, true, p.x, p.y);
        people_shut_++;
        events_.push_back(p.name + " shuts the door behind them");
        p.opened_seg = -1;
      }
    }
  }
  if (cfg_.lights && p.lights_up) {
    const tifa::PlaceId r = place_at(p.x, p.y);
    if (r != p.room_was) {
      p.room_was = r;
      if (dark_.count({p.floor, r})) {
        set_light(p.floor, r, true);
        people_lit_++;
        events_.push_back(p.name + " puts the light on");
      }
    }
  }
}

void World::carry(bool moved) {
  Object& o = objects_[static_cast<size_t>(held_)];
  o.x = tx_;
  o.y = ty_;
  o.floor = tfloor_;
  if (!moved) return;
  const float lift = std::max(0.f, o.mass) / std::max(0.1f, cfg_.lift_most);
  effort_ = std::max(effort_, 0.35f + 0.4f * lift);
  std::string shape;
  for (const auto& q : o.far_qualities)
    if (q.key == "shape" && !q.numeric) shape = q.tag;
  const float p = (shape == "round" ? 0.006f : 0.0008f) + 0.01f * lift * lift;
  std::uniform_real_distribution<float> u(0.f, 1.f);
  if (u(hand_rng_) < p) {
    carry_slips_++;
    felt_slipped_ = true;
    drop_held("slips from her hand");
  }
}

void World::drop_held(const char* how) {
  Object& o = objects_[static_cast<size_t>(held_)];
  float px = std::max(0.2f, std::min(cfg_.width - 0.2f, tx_ + hand_dx_ * 0.4f));
  float py = std::max(0.2f, std::min(cfg_.height - 0.2f, ty_ + hand_dy_ * 0.4f));
  if (blocked(tx_, ty_, px, py)) {
    px = tx_;
    py = ty_;
  }
  o.x = px;
  o.y = py;
  o.floor = tfloor_;
  o.held_by = -1;
  held_ = -1;
  events_.push_back("the " + o.name + " " + how);
}

}  // namespace sim
