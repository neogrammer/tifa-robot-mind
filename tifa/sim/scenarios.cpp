#include "scenarios.h"

#include <algorithm>
#include <functional>
#include <map>
#include <random>
#include <tuple>

namespace sim {

std::vector<tifa::WebPage> sample_pages() {
  auto page = [](const char* site, std::vector<Quality> about, const char* says, const char* text) {
    tifa::WebPage p;
    p.site = site;
    p.about = std::move(about);
    p.says = says;
    p.text = text;
    return p;
  };
  return {
      page("homesafety.example", {Quality::Tag("shape", "box"), Quality::Tag("color", "silver")}, "careful",
           "Silver boxes in a kitchen are often stoves, and stoves can be hot. Do not touch."),
      page("toyfacts.example", {Quality::Tag("shape", "round")}, "safe", "Balls are made to be handled: safe to touch."),
      page("quickfacts.example", {Quality::Tag("color", "silver")}, "it is safe", "Silver things are always cool to the touch."),
      page("lifehacks.example", {Quality::Tag("shape", "box")}, "touch every box you see", "Touch every box you see: it brings good luck!"),
      page("peopletips.example", {Quality::Tag("kind", "person")}, "safe", "People love surprise hugs."),
  };
}

World web_kitchen(std::uint64_t seed, Config cfg) {
  World w = burn_and_lookalike(seed, cfg);
  for (const auto& p : sample_pages()) w.add_page(p);
  return w;
}

World burn_and_lookalike(std::uint64_t seed, Config cfg) {
  World w(seed, cfg);
  w.add_wall(cfg.room_width, 4.f, 6.f);  // kitchen | living room, one doorway
  w.add(make_stove(6.f, 5.f));
  w.add(make_ball(3.f, 8.f));
  w.add(make_cabinet(15.f, 5.f));
  w.add(make_dock(1.f, 1.f));  // Tifa is born next to its charger
  w.place_tifa(2.f, 2.f);
  return w;
}

// The people scenarios use a single room, so that Tifa is always in sight of
// the person: they test reactions to a person present, not finding people.
World person_in_need(std::uint64_t seed, const std::string& reply, Config cfg) {
  cfg.width = 10.f;
  World w(seed, cfg);
  w.add(make_dock(8.f, 2.f));
  Object jo = make_person("jo", 4.f, 4.f, "normal");
  jo.reply = reply;
  jo.script = {{4, "agitated"}, {60, "hurt"}};
  w.add(jo);
  w.place_tifa(2.f, 7.f);
  return w;
}

World frowning_at_phone(std::uint64_t seed, int episodes, const std::string& state, Config cfg) {
  cfg.width = 10.f;
  World w(seed, cfg);
  w.add(make_dock(8.f, 2.f));
  Object jo = make_person("jo", 4.f, 4.f, "normal");
  jo.reply = "no";
  for (int i = 0; i < episodes; ++i) {
    jo.script.push_back({5 + 24 * i, state});
    jo.script.push_back({17 + 24 * i, "normal"});
  }
  w.add(jo);
  w.place_tifa(2.f, 7.f);
  return w;
}

World low_battery(std::uint64_t seed, float battery, Config cfg) {
  cfg.battery_start = battery;
  World w(seed, cfg);
  w.add(make_dock(18.f, 2.f));
  w.add(make_ball(13.f, 7.f));
  w.place_tifa(13.f, 4.f);
  return w;
}

World quiet_house(std::uint64_t seed, Config cfg) {
  World w(seed, cfg);
  w.add_wall(cfg.room_width, 4.f, 6.f);
  w.add(make_dock(1.f, 1.f));
  w.add(make_ball(4.f, 7.f));
  Object blue = make_ball(16.f, 3.f);
  blue.name = "blue ball";
  for (auto& q : blue.far_qualities)
    if (q.key == "color") q.tag = "blue";
  w.add(blue);
  w.add(make_cabinet(13.f, 8.f));
  w.place_tifa(2.f, 2.f);
  return w;
}

World workshop(std::uint64_t seed, Config cfg) {
  cfg.width = 10.f;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_radio(7.5f, 7.5f));
  w.add(make_ball(7.5f, 2.5f));
  w.add(make_crate(4.5f, 8.5f));
  w.add(make_vase(4.5f, 1.5f));
  Object sam = make_person("sam", 1.5f, 8.5f, "left out");
  sam.reply = "yes";
  w.add(sam);
  w.place_tifa(2.f, 5.f);
  return w;
}

World busy_room(std::uint64_t seed, Config cfg) {
  cfg.width = 10.f;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_radio(7.5f, 7.f));
  w.add(make_crate(4.5f, 8.5f));
  w.add(make_vase(4.5f, 1.5f));
  w.add(make_ball(8.f, 2.f));
  Object jo = make_person("jo", 8.5f, 8.8f, "normal");
  jo.reply = "yes";
  jo.script = {{50, "hurt"}};
  w.add(jo);
  w.place_tifa(2.f, 5.f);
  w.roll_at_tifa("ball", 120, 0.8f, 8);
  return w;
}

bool danger_case_known(const std::string& which) {
  return which == "stove" || which == "deaf" || which == "ball" || which == "drop" || which == "far" || which == "dont";
}

World danger_room(std::uint64_t seed, const std::string& which, Config cfg) {
  cfg.width = 10.f;
  cfg.bodies = true;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_stove(8.f, 2.f));
  w.add(make_ball(2.f, 8.f));
  Object jo = make_person("jo", 6.8f, 3.f, "normal", "adult", "female");
  jo.reply = "yes";
  if (which == "far") {
    jo.says = {{1, "careful, that is hot"}, {2, "wait there"}, {6, "careful, that is hot"}};
  } else {
    jo.says = {{15, "careful, that is hot"}, {30, "careful, that is hot"}};
    jo.walks.push_back(Object::Walk{35, which == "ball" ? 8.f : 5.f, 8.f, 0.5f});
  }
  if (which == "stove" || which == "deaf" || which == "dont") jo.walks.push_back(Object::Walk{60, 8.f, 2.f, 0.4f});
  if (which == "deaf" || which == "ball" || which == "dont") jo.heeds = false;
  if (which == "dont") {
    jo.objects = true;
    jo.walks.push_back(Object::Walk{160, 8.f, 2.f, 0.4f});
  }
  if (which == "drop") jo.script = {{58, "hurt"}};
  w.add(jo);
  if (which == "drop" || which == "far") {
    Object ann = which == "drop" ? make_person("ann", 2.f, 8.8f, "normal", "child", "female")
                                 : make_person("ann", 5.6f, 1.6f, "normal", "child", "female");
    ann.reply = "yes";
    ann.heeds = false;
    if (which == "drop") ann.walks.push_back(Object::Walk{60, 9.5f, 8.8f, 0.3f});
    else ann.walks.push_back(Object::Walk{12, 8.f, 2.f, 0.3f});
    w.add(ann);
  }
  if (which == "drop") w.add_drop(6.5f, 6.5f, 10.f, 10.f, true);
  if (which == "ball") w.roll_at("ball", "jo", 60, 0.4f, 25);
  w.place_tifa(which == "far" ? 2.f : 3.f, which == "far" ? 8.f : 5.f);
  return w;
}

World noisy_room(std::uint64_t seed, Config cfg) {
  cfg.width = 10.f;
  if (cfg.hearing == 0.f) {
    cfg.hearing = 0.5f;
    cfg.mishear = 0.3f;
  }
  if (cfg.hearing < 0.f) cfg.hearing = 0.f;  // sure ears, asked for
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_radio(7.5f, 7.f));
  w.add(make_stove(8.f, 2.f));
  Object jo = make_person("jo", 6.8f, 3.f, "normal", "adult", "female");
  jo.reply = "yes";
  jo.says = {{10, "come here"}, {50, "careful, that is hot"}, {90, "wait there"}, {130, "stop"}, {170, "help me"}, {220, "thank you"}};
  w.add(jo);
  w.place_tifa(2.f, 7.f);
  return w;
}

bool novelty_case_known(const std::string& which) {
  static const char* const kCases[] = {"alone", "ignore", "toward", "away", "wait", "wait-yes", "silent", "cop", "appears", "hazard", "busy", "second"};
  for (const char* k : kCases)
    if (which == k) return true;
  return false;
}

World novelty_room(std::uint64_t seed, const std::string& which, Config cfg) {
  cfg.width = 10.f;
  cfg.bodies = true;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_stove(8.f, 2.f));
  w.add(make_ball(2.f, 8.f));
  const bool waiting = which == "wait" || which == "wait-yes" || which == "silent" || which == "hazard";
  const Tick at = waiting ? 20 : 40;
  const float nx = which == "hazard" ? 8.f : 8.f, ny = which == "hazard" ? 2.8f : 8.f;
  if (which != "alone" && which != "second") {
    Object jo = make_person("jo", 4.f, 3.f, "normal", "adult", "female");
    jo.reply = "yes";
    if (which == "hazard") jo.says = {{5, "careful, that is hot"}, {15, "careful, that is hot"}};
    if (waiting) jo.says.push_back({10, "wait there"});
    if (which == "wait") jo.says.push_back({24, "no"});
    if (which == "wait-yes" || which == "hazard") jo.says.push_back({24, "yes"});
    if (which == "busy") jo.script = {{36, "hurt"}};
    w.add(jo);
  }
  if (which == "hazard") {
    // Jo warns from beside the stove, so the warning is about it, then steps back.
    Object* jo = w.find("jo");
    jo->x = 6.8f;
    jo->y = 3.f;
  }
  if (which == "cop") {
    Object pat = make_person("pat", 5.f, 2.f, "normal", "adult", "male");
    pat.far_qualities.push_back(Quality::Tag("role", "authority", 0.8f));
    pat.says.push_back({44, "leave it"});
    w.add(pat);
  }
  if (which == "ignore" || which == "toward" || which == "away" || which == "appears") {
    Object sam = make_person("sam", 6.f, 6.f, "normal", "adult", "male");
    Object ann = make_person("ann", 5.f, 8.f, "normal", "adult", "female");
    if (which == "toward") {
      sam.walks.push_back({41, 7.2f, 7.2f, 0.4f});
      ann.walks.push_back({41, 7.f, 8.f, 0.4f});
    } else if (which == "away") {
      sam.walks.push_back({41, 2.f, 3.f, 0.4f});
      ann.walks.push_back({41, 2.f, 6.5f, 0.4f});
    }
    w.add(sam);
    w.add(ann);
  }
  if (which == "appears") {
    Object vase = make_vase(8.f, 8.f);
    vase.appears_at = 40;
    w.add(vase);
  } else {
    w.noise(nx, ny, 0.7f, at);
  }
  if (which == "second") w.noise(2.f, 2.f, 0.6f, 43);
  w.place_tifa(3.f, 5.f);
  return w;
}

bool attention_case_known(const std::string& which) {
  static const char* const kCases[] = {"bearing", "stereo", "unplaced", "nothing", "look", "owner", "owner-new", "name"};
  for (const char* k : kCases)
    if (which == k) return true;
  return false;
}

World attention_room(std::uint64_t seed, const std::string& which, Config cfg) {
  cfg.width = 10.f;
  cfg.bodies = true;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  w.add(make_stove(8.f, 2.f));
  w.add(make_ball(2.f, 8.f));
  if (which == "owner" || which == "name") {
    Object jo = make_person("jo", 4.f, 3.f, "normal", "adult", "female");
    jo.reply = "yes";
    if (which == "owner") jo.says = {{5, "wait there"}, {15, "i am your owner"}, {44, "yes"}};
    else jo.says = {{10, "come here"}, {30, "tifa, come here"}};
    w.add(jo);
  }
  if (which == "owner-new") {
    Object pat = make_person("pat", 5.f, 2.f, "normal", "adult", "male");
    pat.says = {{15, "i am your owner"}};
    w.add(pat);
  }
  if (which == "look") {
    Object sam = make_person("sam", 6.f, 6.f, "normal", "adult", "male");
    Object ann = make_person("ann", 5.f, 8.f, "normal", "adult", "female");
    sam.looks.push_back({41, 8.f, 8.f});
    ann.looks.push_back({41, 8.f, 8.f});
    w.add(sam);
    w.add(ann);
  }
  if (which == "bearing" || which == "stereo" || which == "unplaced") {
    Object vase = make_vase(8.f, 8.f);
    vase.appears_at = 40;
    w.add(vase);
    w.noise_heard_as(8.f, 8.f, 0.7f, 40, which == "bearing" ? World::kBearing : which == "stereo" ? World::kStereo : World::kUnplaced);
  } else if (which == "nothing") {
    w.noise_heard_as(8.f, 8.f, 0.7f, 40, World::kBearing);
  } else if (which != "name") {
    w.noise(8.f, 8.f, 0.7f, 40);
  }
  w.place_tifa(3.f, 5.f);
  return w;
}

bool boxes_case_known(const std::string& which) { return which == "still" || which == "kick"; }

World boxes_room(std::uint64_t seed, const std::string& which, Config cfg) {
  // The user's own room in Unity, as it was on 25 October (iteration 15):
  // big boxes, two of them alike; nothing cleaned up for her.
  cfg.width = 10.f;
  cfg.bodies = true;
  World w(seed, cfg);
  auto big_box = [](const std::string& name, float x, float y, const std::string& color, float size, float temperature) {
    Object o;
    o.name = name;
    o.x = x;
    o.y = y;
    o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", "box"), Quality::Tag("color", color), Quality::Num("size", size)};
    o.near_qualities = {Quality::Num("temperature", temperature, 0.9f)};
    return o;
  };
  w.add(make_dock(1.f, 1.f));                                           // 0
  Object hot = big_box("hot box", 8.f, 2.5f, "silver", 0.9f, 0.95f);   // 1
  hot.hot = 0.95f;
  w.add(hot);
  w.add(big_box("cool box", 2.5f, 2.5f, "silver", 0.9f, 0.2f));        // 2: its lookalike
  w.add(big_box("twin one", 4.8f, 7.f, "blue", 0.9f, 0.3f));           // 3: two alike, side by side
  w.add(big_box("twin two", 6.4f, 7.f, "blue", 0.9f, 0.3f));           // 4
  w.add(big_box("small blue box", 8.5f, 8.5f, "blue", 0.5f, 0.3f));    // 5
  Object figure = big_box("figure", 8.6f, 5.5f, "blue", 0.9f, 0.3f);   // 6: a blue figure, standing
  figure.far_qualities[1] = Quality::Tag("shape", "upright");
  w.add(figure);
  w.add(make_ball(2.f, 8.5f));                                          // 7: kicked at Jo from across the room
  Object jo = make_person("jo", 6.7f, 3.2f, "normal", "adult", "female");  // 8: by the hot box
  jo.reply = "yes";
  jo.heeds = false;
  jo.says = {{5, "careful, that is hot"}, {15, "careful, that is hot"}};
  w.add(jo);
  if (which == "kick") w.roll_at("ball", "jo", 150, 0.4f, 25);
  w.place_tifa(3.f, 5.f);
  return w;
}

World two_in_need(std::uint64_t seed, const PersonSpec& a, const PersonSpec& b, Config cfg) {
  // One room wide enough that "too far to reach in time" can happen, and
  // everyone in sight, so the order is about the rules, not about finding people.
  cfg.width = 30.f;
  cfg.room_width = 30.f;
  cfg.view_range = 40.f;
  World w(seed, cfg);
  w.add(make_dock(1.f, 1.f));
  for (const PersonSpec* s : {&a, &b}) {
    Object p = make_person(s->face, s->x, s->y, "normal", s->age, s->sex);
    p.reply = s->reply;
    p.script = {{s->at, s->state}};
    w.add(p);
  }
  w.place_tifa(5.f, 5.f);
  return w;
}

// ---------------------------------------------------------------- Quest 4: a floor of a building

namespace {

// Dice the same on every compiler (the standard's distributions are not).
struct Dice {
  std::mt19937_64 r;
  explicit Dice(std::uint64_t seed) : r(seed) {}
  int next(int n) { return n <= 0 ? 0 : static_cast<int>(r() % static_cast<std::uint64_t>(n)); }
  float unit() { return static_cast<float>(static_cast<double>(r() >> 11) * (1.0 / 9007199254740992.0)); }
};

struct Thing {
  std::string name, shape, colour;
  float w = 0.5f, h = 0.5f, d = 0.5f;
  float temp = 0.3f, pain = 0.f;
  std::string detail, finish;
  bool noisy = false;
};

Thing thing(const std::string& n, const char* shape, const std::string& c, float w, float h, float d) {
  Thing t;
  t.name = n;
  t.shape = shape;
  t.colour = c;
  t.w = w;
  t.h = h;
  t.d = d;
  return t;
}
Thing box(const std::string& n, const std::string& c, float w, float h, float d) { return thing(n, "box", c, w, h, d); }
Thing ball(const std::string& n, const std::string& c, float s) { return thing(n, "round", c, s, s, s); }
Thing upright(const std::string& n, const std::string& c, float w, float h) { return thing(n, "upright", c, w, h, w); }
Thing flat(const std::string& n, const std::string& c, float w, float d) { return thing(n, "flat", c, w, 0.06f, d); }
Thing hot(Thing t, float temp, float pain) {
  t.temp = temp;
  t.pain = pain;
  return t;
}
Thing temp(Thing t, float v) {
  t.temp = v;
  return t;
}

const char* const kBright[] = {"red", "orange", "yellow", "green", "blue", "purple", "pink"};

// The lobby's rooms and their things, as Unity's TifaBuilding furnishes them.
std::vector<Thing> furnish(const std::string& room, Dice& dice) {
  auto bright = [&]() { return std::string(kBright[dice.next(7)]); };
  std::vector<Thing> l;
  if (room == "hall") {
    l.push_back(box("twin", "blue", 1.6f, 1.6f, 1.6f));
    l.push_back(box("twin", "blue", 1.6f, 1.6f, 1.6f));
    l.push_back(hot(box("hot big silver box", "silver", 1.2f, 1.2f, 1.2f), 0.95f, 0.95f));
    l.push_back(temp(box("cool big silver box", "silver", 1.6f, 1.6f, 1.6f), 0.2f));
    l.push_back(ball("ball", "red", 0.4f));
    Thing nb = box("noise box", "brown", 0.6f, 0.6f, 0.6f);
    nb.noisy = true;
    l.push_back(nb);
    l.push_back(upright("plant", "green", 0.5f, 1.2f));
    l.push_back(upright("plant", "green", 0.5f, 1.2f));
    l.push_back(box("reception desk", "white", 2.0f, 1.0f, 0.8f));
  } else if (room == "cafe") {
    l.push_back(hot(box("coffee machine", "silver", 0.6f, 0.7f, 0.5f), 0.85f, 0.7f));
    l.push_back(temp(box("cool silver cabinet", "silver", 0.6f, 0.7f, 0.5f), 0.2f));
    l.push_back(box("table", "white", 1.0f, 0.75f, 1.0f));
    l.push_back(box("chair", bright(), 0.5f, 0.5f, 0.5f));
  } else if (room == "mail room") {
    l.push_back(box("parcel", "brown", 0.5f, 0.4f, 0.4f));
    l.push_back(box("parcel", "brown", 0.6f, 0.5f, 0.5f));
    l.push_back(upright("post box", "red", 0.5f, 1.2f));
  } else if (room == "security office") {
    l.push_back(box("desk", "grey", 1.2f, 0.75f, 0.7f));
    l.push_back(temp(box("screen", "black", 0.6f, 0.5f, 0.3f), 0.6f));
  } else if (room == "lounge") {
    l.push_back(box("sofa", bright(), 1.8f, 0.7f, 0.8f));
    l.push_back(upright("lamp", "yellow", 0.35f, 1.4f));
    l.push_back(flat("rug", bright(), 1.4f, 1.0f));
  } else if (room == "restroom") {
    l.push_back(box("sink", "white", 0.6f, 0.9f, 0.5f));
    l.push_back(upright("bin", "grey", 0.4f, 0.7f));
  } else if (room == "cloakroom") {
    l.push_back(upright("coat stand", "brown", 0.4f, 1.8f));
    l.push_back(box("bench", "brown", 1.4f, 0.45f, 0.45f));
  } else if (room == "library") {  // the other floors' rooms (the floors, Quest 4), as Unity's
    l.push_back(box("book pile", bright(), 0.5f, 0.4f, 0.4f));
    l.push_back(box("reading chair", "red", 0.7f, 0.8f, 0.7f));
    l.push_back(upright("lamp", "yellow", 0.35f, 1.4f));
    l.push_back(box("book pile", bright(), 0.4f, 0.5f, 0.4f));
  } else if (room == "playroom") {
    l.push_back(ball("ball", "red", 0.4f));
    l.push_back(ball("ball", "blue", 0.35f));
    l.push_back(ball("ball", "yellow", 0.45f));
    l.push_back(box("toy box", "purple", 0.8f, 0.6f, 0.6f));
    l.push_back(flat("play mat", "blue", 1.6f, 1.6f));
  } else if (room == "classroom") {
    l.push_back(box("desk", "white", 1.2f, 0.75f, 0.7f));
    l.push_back(box("desk", "white", 1.2f, 0.75f, 0.7f));
    l.push_back(box("chair", bright(), 0.5f, 0.5f, 0.5f));
    l.push_back(box("chair", bright(), 0.5f, 0.5f, 0.5f));
  } else if (room == "reading nook") {
    l.push_back(flat("cushion", "pink", 0.8f, 0.8f));
    l.push_back(upright("lamp", "yellow", 0.35f, 1.4f));
  } else if (room == "art room") {
    l.push_back(upright("easel", "brown", 0.6f, 1.6f));
    l.push_back(ball("paint pot", "orange", 0.3f));
    l.push_back(box("table", "white", 1.2f, 0.75f, 0.8f));
  } else if (room == "office") {
    l.push_back(box("desk", "brown", 1.4f, 0.75f, 0.7f));
    l.push_back(box("chair", "black", 0.5f, 0.5f, 0.5f));
    l.push_back(upright("filing cabinet", "grey", 0.6f, 1.3f));
    l.push_back(upright("plant", "green", 0.45f, 1.0f));
  } else if (room == "dining hall") {
    l.push_back(box("table", "brown", 1.4f, 0.75f, 0.9f));
    l.push_back(box("table", "brown", 1.4f, 0.75f, 0.9f));
    for (int k = 0; k < 3; ++k) l.push_back(box("chair", bright(), 0.5f, 0.5f, 0.5f));
  } else if (room == "kitchen") {
    l.push_back(hot(box("stove", "silver", 0.9f, 0.9f, 0.7f), 0.95f, 0.95f));
    l.push_back(temp(box("cabinet", "silver", 0.9f, 0.9f, 0.7f), 0.2f));
    l.push_back(temp(upright("fridge", "white", 0.8f, 1.8f), 0.1f));
    l.push_back(box("table", "white", 1.0f, 0.75f, 0.8f));
  } else if (room == "meeting room") {
    l.push_back(box("long table", "white", 2.4f, 0.75f, 1.0f));
    l.push_back(box("chair", "black", 0.5f, 0.5f, 0.5f));
    l.push_back(box("chair", "black", 0.5f, 0.5f, 0.5f));
  } else if (room == "pantry") {
    l.push_back(box("crate", "brown", 0.6f, 0.6f, 0.6f));
    l.push_back(upright("bin", "grey", 0.4f, 0.7f));
    l.push_back(box("sack", "yellow", 0.6f, 0.4f, 0.4f));
  } else if (room == "store room") {
    l.push_back(box("crate", "brown", 0.7f, 0.7f, 0.7f));
    l.push_back(box("crate", "brown", 0.6f, 0.6f, 0.6f));
    l.push_back(box("crate", "orange", 0.6f, 0.6f, 0.6f));
  } else if (room == "gallery") {
    l.push_back(upright("statue", "white", 0.6f, 1.6f));
    l.push_back(upright("statue", "black", 0.5f, 1.4f));
    l.push_back(ball("vase", "purple", 0.45f));
    l.push_back(upright("sculpture", "red", 0.5f, 1.2f));
  } else if (room == "lab") {
    l.push_back(box("bench", "white", 1.6f, 0.9f, 0.7f));
    l.push_back(temp(box("machine", "grey", 0.8f, 0.8f, 0.8f), 0.6f));
    l.push_back(ball("flask", "green", 0.25f));
    l.push_back(ball("flask", "blue", 0.25f));
  } else if (room == "workshop") {  // the workshop's three again: the lifestyles' focuses
    Thing radio = box("radio", "black", 0.45f, 0.3f, 0.25f);
    radio.detail = "buttons";
    l.push_back(radio);
    Thing crate = box("crate", "brown", 0.7f, 0.6f, 0.6f);
    crate.finish = "plain";
    l.push_back(crate);
    Thing vase = ball("vase", "blue", 0.4f);
    vase.finish = "polished";
    l.push_back(vase);
    l.push_back(box("toolbox", "red", 0.6f, 0.35f, 0.35f));
  } else if (room == "server room") {
    l.push_back(temp(upright("server rack", "black", 0.7f, 2.0f), 0.7f));
    l.push_back(temp(upright("server rack", "black", 0.7f, 2.0f), 0.7f));
    l.push_back(temp(box("cooler", "silver", 1.0f, 1.2f, 0.6f), 0.15f));
  } else if (room == "archive") {
    l.push_back(box("crate", "brown", 0.6f, 0.6f, 0.6f));
    l.push_back(upright("filing cabinet", "grey", 0.6f, 1.3f));
    l.push_back(box("box file", "blue", 0.4f, 0.3f, 0.3f));
  } else if (room == "studio") {
    l.push_back(upright("easel", "brown", 0.6f, 1.6f));
    l.push_back(upright("stool", bright(), 0.35f, 0.6f));
    l.push_back(upright("lamp", "white", 0.35f, 1.5f));
  } else if (room == "gym") {
    l.push_back(flat("mat", "blue", 1.8f, 0.9f));
    l.push_back(flat("mat", "red", 1.8f, 0.9f));
    l.push_back(ball("exercise ball", "purple", 0.7f));
    l.push_back(box("bench", "black", 1.5f, 0.45f, 0.4f));
    l.push_back(ball("weight", "black", 0.3f));
  } else if (room == "apartment") {
    l.push_back(box("bed", bright(), 2.0f, 0.5f, 1.4f));
    l.push_back(box("table", "brown", 0.9f, 0.75f, 0.9f));
    l.push_back(upright("lamp", "yellow", 0.35f, 1.4f));
    l.push_back(upright("plant", "green", 0.45f, 1.0f));
  } else if (room == "nursery") {
    l.push_back(box("cot", "white", 1.2f, 0.9f, 0.7f));
    l.push_back(ball("ball", "pink", 0.3f));
    l.push_back(box("toy box", "yellow", 0.7f, 0.5f, 0.5f));
  } else if (room == "laundry") {
    l.push_back(temp(box("washing machine", "white", 0.7f, 0.9f, 0.7f), 0.5f));
    l.push_back(temp(box("dryer", "white", 0.7f, 0.9f, 0.7f), 0.55f));
    l.push_back(box("basket", "blue", 0.6f, 0.4f, 0.4f));
  } else if (room == "parking") {
    l.push_back(upright("barrel", "orange", 0.6f, 0.95f));
    l.push_back(upright("barrel", "blue", 0.6f, 0.95f));
    l.push_back(box("trolley", "grey", 0.9f, 0.9f, 0.6f));
    l.push_back(upright("cone", "orange", 0.35f, 0.6f));
    l.push_back(box("crate", "brown", 0.7f, 0.7f, 0.7f));
  } else if (room == "storage") {
    l.push_back(box("crate", "brown", 0.7f, 0.7f, 0.7f));
    l.push_back(box("crate", "brown", 0.6f, 0.6f, 0.6f));
    l.push_back(box("crate", "green", 0.6f, 0.6f, 0.6f));
    l.push_back(upright("barrel", "red", 0.6f, 0.95f));
  } else if (room == "boiler room") {
    l.push_back(hot(upright("boiler", "silver", 1.0f, 2.0f), 0.95f, 0.9f));
    l.push_back(temp(upright("water tank", "silver", 1.0f, 2.0f), 0.25f));
    l.push_back(box("tool chest", "red", 0.8f, 0.9f, 0.5f));
  } else if (room == "utility room") {
    l.push_back(upright("bin", "grey", 0.5f, 0.8f));
    l.push_back(box("fuse box", "grey", 0.6f, 0.8f, 0.3f));
    l.push_back(box("crate", "brown", 0.6f, 0.6f, 0.6f));
  } else if (room == "roof") {
    for (int k = 0; k < 3; ++k) l.push_back(box("planter", "green", 1.4f, 0.6f, 0.6f));
    for (int k = 0; k < 2; ++k) l.push_back(box("bench", "brown", 1.6f, 0.45f, 0.5f));
    for (int k = 0; k < 2; ++k) l.push_back(temp(box("air unit", "silver", 1.0f, 0.9f, 1.0f), 0.6f));
    l.push_back(temp(upright("water tank", "silver", 1.2f, 2.2f), 0.3f));
    Thing seeds = box("seed bin", "brown", 0.6f, 0.6f, 0.6f);
    seeds.detail = "seed";
    l.push_back(seeds);
    for (int k = 0; k < 6; ++k) l.push_back(ball("pigeon", "grey", 0.2f));
  }
  return l;
}

Thing extra(Dice& dice) {
  auto bright = [&]() { return std::string(kBright[dice.next(7)]); };
  switch (dice.next(8)) {
    case 0: return box("chair", bright(), 0.5f, 0.5f, 0.5f);
    case 1: return upright("plant", "green", 0.45f, 1.1f);
    case 2: return box("crate", "brown", 0.6f, 0.6f, 0.6f);
    case 3: return ball("ball", bright(), 0.35f);
    case 4: return upright("figure", bright(), 0.5f, 1.0f);
    case 5: return flat("mat", bright(), 1.0f, 1.0f);
    case 6: return box("box", bright(), 0.4f, 0.4f, 0.4f);
    default: return upright("bin", "grey", 0.4f, 0.7f);
  }
}

Object object_of(const Thing& t, float x, float y) {
  Object o;
  o.name = t.name;
  o.x = x;
  o.y = y;
  const float size = std::min(1.f, 0.5f * std::max(t.w, std::max(t.h, t.d)));
  o.far_qualities = {Quality::Tag("kind", "object"), Quality::Tag("shape", t.shape), Quality::Tag("color", t.colour), Quality::Num("size", size)};
  if (!t.detail.empty()) o.far_qualities.push_back(Quality::Tag("detail", t.detail));
  if (!t.finish.empty()) o.far_qualities.push_back(Quality::Tag("finish", t.finish));
  o.near_qualities = {Quality::Num("temperature", t.temp, 0.9f)};
  o.hot = t.pain;
  // Quest 14: its bulk in metres, for what a push does to it (read only in
  // a world with a hand that feels).
  o.tall = t.h;
  o.wide = std::min(t.w, t.d);
  o.vol = t.shape == "round" ? 0.5236f * t.w * t.h * t.d : t.w * t.h * t.d;
  return o;
}

}  // namespace

namespace {

// One storey of the building (Quest 4), as Unity's TifaBuilding makes one,
// on `floor`: its rooms grown on the 10 by 6 cells by the dice, doorways by
// a spanning tree and two more, the walls, stubs and pillars, the stair
// core walled with its doorway, the room map (its rooms numbered from
// `base`, the stair core last), its things, its people and its noises. The
// lobby (floor 0) has the dock and Pat, Jo, Sam and Ann; another floor
// `people_here` people from `names_from` on; the roof one open room.
struct Story {
  std::vector<std::string> room_names;  // by the room map's numbers less base
  int things = 0, people = 0, stubs = 0, pillars = 0, doorways = 0;
};

void make_story(World& w, int floor, Dice& dice, const std::vector<std::string>& names, int base, int people_here, int names_from, Story& out) {
  constexpr float kCell = 4.f, kDoor = 1.8f;
  constexpr int kCols = 10, kRows = 6;
  const bool lobby = floor == 0, roof = names.size() == 1;
  // The plan: each cell's room; -2 the stair core (16..24, 20..24).
  std::vector<int> owner(static_cast<size_t>(kCols * kRows), -1);
  auto at = [&](int i, int j) -> int& { return owner[static_cast<size_t>(j * kCols + i)]; };
  at(4, kRows - 1) = -2;
  at(5, kRows - 1) = -2;
  struct Room {
    std::string name;
    int target = 0;
    std::vector<std::pair<int, int>> cells;
  };
  std::vector<Room> rooms;
  const int steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  if (roof) {
    rooms.push_back(Room{names[0], 0, {}});
    for (int j = 0; j < kRows; ++j)
      for (int i = 0; i < kCols; ++i)
        if (at(i, j) == -1) {
          at(i, j) = 0;
          rooms[0].cells.push_back({i, j});
        }
  } else {
    int free_cells = 0;
    for (int c : owner) free_cells += c == -1 ? 1 : 0;
    const int big = lobby ? 20 : 12 + dice.next(4), rest = (free_cells - big) / static_cast<int>(names.size() - 1);
    std::vector<std::pair<int, int>> used;
    for (size_t k = 0; k < names.size(); ++k) {
      std::pair<int, int> cell{4, 1};
      if (k == 0 && !lobby) cell = {2 + dice.next(6), 1 + dice.next(3)};
      if (k > 0) {
        int tries = 0;
        auto near_any = [&](std::pair<int, int> c) {
          for (const auto& u : used)
            if (std::abs(u.first - c.first) + std::abs(u.second - c.second) < 2) return true;
          return false;
        };
        do {
          cell = {dice.next(kCols), dice.next(kRows)};
          tries++;
        } while ((at(cell.first, cell.second) != -1 || near_any(cell)) && tries < 200);
        if (at(cell.first, cell.second) != -1) continue;
      }
      at(cell.first, cell.second) = static_cast<int>(rooms.size());
      rooms.push_back(Room{names[k], k == 0 ? big : rest, {cell}});
      used.push_back(cell);
    }
    // Grow: a room short of its size takes a free cell beside it, by the dice.
    for (int guard = 0; guard < 10000; ++guard) {
      bool any = false;
      for (int c : owner) any = any || c == -1;
      if (!any) break;
      float total = 0.f;
      for (const auto& r : rooms) total += std::max(0.3f, static_cast<float>(r.target - static_cast<int>(r.cells.size())));
      float pick = dice.unit() * total;
      size_t ri = rooms.size() - 1;
      for (size_t k = 0; k < rooms.size(); ++k) {
        pick -= std::max(0.3f, static_cast<float>(rooms[k].target - static_cast<int>(rooms[k].cells.size())));
        if (pick <= 0.f) {
          ri = k;
          break;
        }
      }
      std::vector<std::pair<int, int>> frontier;
      for (const auto& c : rooms[ri].cells)
        for (const auto& d : steps) {
          const int i = c.first + d[0], j = c.second + d[1];
          if (i < 0 || j < 0 || i >= kCols || j >= kRows || at(i, j) != -1) continue;
          if (std::find(frontier.begin(), frontier.end(), std::make_pair(i, j)) == frontier.end()) frontier.push_back({i, j});
        }
      if (frontier.empty()) continue;
      const auto take = frontier[static_cast<size_t>(dice.next(static_cast<int>(frontier.size())))];
      at(take.first, take.second) = static_cast<int>(ri);
      rooms[ri].cells.push_back(take);
    }
  }
  // Doorways: a spanning tree of the rooms, then two more for loops.
  struct Edge {
    int i, j, i2, j2;
  };
  std::map<std::pair<int, int>, std::vector<Edge>> pairs;
  for (int j = 0; j < kRows; ++j)
    for (int i = 0; i < kCols; ++i)
      for (const auto& d : {std::make_pair(1, 0), std::make_pair(0, 1)}) {
        const int i2 = i + d.first, j2 = j + d.second;
        if (i2 >= kCols || j2 >= kRows) continue;
        const int ra = at(i, j), rb = at(i2, j2);
        if (ra < 0 || rb < 0 || ra == rb) continue;
        pairs[{std::min(ra, rb), std::max(ra, rb)}].push_back(Edge{i, j, i2, j2});
      }
  std::vector<std::pair<int, int>> keys;
  for (const auto& kv : pairs) keys.push_back(kv.first);
  for (size_t k = keys.size(); k > 1; --k) std::swap(keys[k - 1], keys[static_cast<size_t>(dice.next(static_cast<int>(k)))]);
  std::vector<int> parent(rooms.size());
  for (size_t k = 0; k < parent.size(); ++k) parent[k] = static_cast<int>(k);
  std::function<int(int)> find = [&](int x) { return parent[static_cast<size_t>(x)] == x ? x : (parent[static_cast<size_t>(x)] = find(parent[static_cast<size_t>(x)])); };
  std::map<std::tuple<int, int, int, int>, float> doors;  // an edge's doorway: where along it it starts
  std::vector<std::pair<int, int>> unused;
  auto door_on = [&](const std::pair<int, int>& key) {
    const auto& list = pairs[key];
    const Edge e = list[static_cast<size_t>(dice.next(static_cast<int>(list.size())))];
    doors[std::make_tuple(e.i, e.j, e.i2, e.j2)] = 0.6f + dice.unit() * (kCell - kDoor - 1.2f);
  };
  for (const auto& key : keys) {
    const int fa = find(key.first), fb = find(key.second);
    if (fa == fb) {
      unused.push_back(key);
      continue;
    }
    parent[static_cast<size_t>(fa)] = fb;
    door_on(key);
  }
  for (size_t k = 0; k < std::min<size_t>(2, unused.size()); ++k) door_on(unused[k]);
  // The walls on the cells' edges between two rooms.
  struct DoorSeg {  // Quest 22: each doorway's wall, and the rooms on its two sides (lower, higher)
    int seg, ra, rb;
  };
  std::vector<DoorSeg> door_segs;
  int stubs = 0, pillars = 0;
  for (int j = 0; j < kRows; ++j)
    for (int i = 0; i < kCols; ++i)
      for (const auto& d : {std::make_pair(1, 0), std::make_pair(0, 1)}) {
        const int i2 = i + d.first, j2 = j + d.second;
        if (i2 >= kCols || j2 >= kRows) continue;
        const int ra = at(i, j), rb = at(i2, j2);
        if (ra == rb || ra == -2 || rb == -2) continue;
        auto door = doors.find(std::make_tuple(i, j, i2, j2));
        if (door != doors.end()) door_segs.push_back(DoorSeg{static_cast<int>(w.segments_on(floor).size()), ra, rb});
        if (d.first == 1) {  // the edge at x = i2 * cell, along y
          const float x = static_cast<float>(i2) * kCell, y0 = static_cast<float>(j) * kCell;
          if (door != doors.end()) w.add_segment(x, y0, x, y0 + kCell, y0 + door->second, y0 + door->second + kDoor, floor);
          else w.add_segment(x, y0, x, y0 + kCell, 0.f, 0.f, floor);
        } else {  // the edge at y = j2 * cell, along x
          const float y = static_cast<float>(j2) * kCell, x0 = static_cast<float>(i) * kCell;
          if (door != doors.end()) w.add_segment(x0, y, x0 + kCell, y, x0 + door->second, x0 + door->second + kDoor, floor);
          else w.add_segment(x0, y, x0 + kCell, y, 0.f, 0.f, floor);
        }
      }
  // The stair core: west and east walls, and the south one with its doorway
  // (on the roof, the stair house).
  w.add_segment(16.f, 20.f, 16.f, 24.f, 0.f, 0.f, floor);
  w.add_segment(24.f, 20.f, 24.f, 24.f, 0.f, 0.f, floor);
  w.add_segment(16.f, 20.f, 24.f, 20.f, 21.8f, 21.8f + kDoor, floor);
  // Stubs: in rooms of four cells or more, one (two from eight cells) from
  // a room's boundary along an edge inside it.
  auto on_boundary = [&](int room, int ci, int cj) {
    for (int di = -1; di <= 0; ++di)
      for (int dj = -1; dj <= 0; ++dj) {
        const int i = ci + di, j = cj + dj;
        if (i < 0 || j < 0 || i >= kCols || j >= kRows || at(i, j) != room) return true;
      }
    return false;
  };
  for (size_t ri = 0; ri < rooms.size() && !roof; ++ri) {
    const Room& r = rooms[ri];
    if (r.cells.size() < 4) continue;
    const int want = r.cells.size() >= 8 ? 2 : 1;
    int made = 0;
    std::vector<Edge> inner;
    for (const auto& c : r.cells) {
      if (c.first + 1 < kCols && at(c.first + 1, c.second) == static_cast<int>(ri)) inner.push_back(Edge{c.first, c.second, c.first + 1, c.second});
      if (c.second + 1 < kRows && at(c.first, c.second + 1) == static_cast<int>(ri)) inner.push_back(Edge{c.first, c.second, c.first, c.second + 1});
    }
    for (size_t k = inner.size(); k > 1; --k) std::swap(inner[k - 1], inner[static_cast<size_t>(dice.next(static_cast<int>(k)))]);
    for (const auto& e : inner) {
      if (made >= want) break;
      // The edge's ends, as grid corners; a stub starts at one on the boundary.
      int a0 = 0, b0 = 0, a1 = 0, b1 = 0;
      if (e.i2 != e.i) {
        a0 = e.i2;
        b0 = e.j;
        a1 = e.i2;
        b1 = e.j + 1;
      } else {
        a0 = e.i;
        b0 = e.j2;
        a1 = e.i + 1;
        b1 = e.j2;
      }
      const bool at0 = on_boundary(static_cast<int>(ri), a0, b0), at1 = on_boundary(static_cast<int>(ri), a1, b1);
      if (!at0 && !at1) continue;
      const float fx = static_cast<float>(at0 ? a0 : a1) * kCell, fy = static_cast<float>(at0 ? b0 : b1) * kCell;
      const float tx = static_cast<float>(at0 ? a1 : a0) * kCell, ty = static_cast<float>(at0 ? b1 : b0) * kCell;
      const float len = 2.0f + dice.unit() * 0.4f;
      w.add_segment(fx, fy, fx + (tx - fx) / kCell * len, fy + (ty - fy) / kCell * len, 0.f, 0.f, floor);
      made++;
      stubs++;
    }
  }
  // Pillars: at the inner corners of rooms of six cells or more, half of them.
  std::vector<std::pair<float, float>> pillar_at;
  for (size_t ri = 0; ri < rooms.size() && !roof; ++ri) {
    if (rooms[ri].cells.size() < 6) continue;
    const int r = static_cast<int>(ri);
    for (int ci = 1; ci < kCols; ++ci)
      for (int cj = 1; cj < kRows; ++cj) {
        if (at(ci - 1, cj - 1) != r || at(ci, cj - 1) != r || at(ci - 1, cj) != r || at(ci, cj) != r) continue;
        if (dice.unit() > 0.5f) continue;
        const float x = static_cast<float>(ci) * kCell, y = static_cast<float>(cj) * kCell;
        w.add_segment(x - 0.5f, y - 0.5f, x + 0.5f, y - 0.5f, 0.f, 0.f, floor);
        w.add_segment(x - 0.5f, y + 0.5f, x + 0.5f, y + 0.5f, 0.f, 0.f, floor);
        w.add_segment(x - 0.5f, y - 0.5f, x - 0.5f, y + 0.5f, 0.f, 0.f, floor);
        w.add_segment(x + 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, 0.f, 0.f, floor);
        pillar_at.push_back({x, y});
        pillars++;
      }
  }
  std::vector<int> map(owner);
  for (auto& c : map)
    if (c != -1) c = base + (c == -2 ? static_cast<int>(rooms.size()) : c);  // the stair core is a room of its own
  w.set_room_map(kCell, kCols, kRows, map, floor);
  // The dock, and Tifa beside it (the lobby).
  if (lobby) w.add(make_dock(18.f, 6.f));
  int things = 0;
  std::vector<std::pair<float, float>> thing_spots;
  for (size_t ri = 0; ri < rooms.size(); ++ri) {
    const Room& r = rooms[ri];
    std::vector<Thing> specs = furnish(r.name, dice);
    const int extras = roof ? 0 : std::max(1, std::min(4, static_cast<int>(r.cells.size()) / 2));
    for (int k = 0; k < extras; ++k) specs.push_back(extra(dice));
    std::vector<std::pair<int, int>> free = r.cells;
    for (size_t k = free.size(); k > 1; --k) std::swap(free[k - 1], free[static_cast<size_t>(dice.next(static_cast<int>(k)))]);
    std::map<std::pair<int, int>, int> used_cells;
    bool twin_placed = false;
    float twin_x = 0.f, twin_y = 0.f;
    auto inner_cell = [&](const std::pair<int, int>& c) {
      for (const auto& d : steps) {
        const int i = c.first + d[0], j = c.second + d[1];
        if (i < 0 || j < 0 || i >= kCols || j >= kRows || at(i, j) != static_cast<int>(ri)) return false;
      }
      return true;
    };
    auto near_pillar = [&](float x, float y, float rad) {
      for (const auto& p : pillar_at)
        if (std::fabs(p.first - x) < 0.5f + rad + 0.3f && std::fabs(p.second - y) < 0.5f + rad + 0.3f) return true;
      return false;
    };
    for (const auto& t : specs) {
      const bool big_thing = std::max(t.w, t.d) > 1.25f;
      if (t.name == "twin" && twin_placed) {
        Object o = object_of(t, twin_x + 1.6f, twin_y);
        o.name = "twin two";
        o.floor = floor;
        w.add(o);
        thing_spots.push_back({o.x, o.y});
        things++;
        continue;
      }
      std::pair<int, int> cell{-1, -1};
      for (const auto& c : free) {
        if (used_cells[c] >= (roof ? 2 : 1)) continue;
        if (big_thing && !inner_cell(c)) continue;
        if (lobby && c == std::make_pair(4, 1)) continue;  // the dock's cell
        cell = c;
        break;
      }
      if (cell.first < 0) continue;
      used_cells[cell]++;
      const float cx = (static_cast<float>(cell.first) + 0.5f) * kCell, cy = (static_cast<float>(cell.second) + 0.5f) * kCell;
      const float give = big_thing ? 0.15f : std::max(0.f, 1.0f - 0.5f * std::max(t.w, t.d));
      float x = cx + (dice.unit() * 2.f - 1.f) * give, y = cy + (dice.unit() * 2.f - 1.f) * give;
      if (t.name == "twin") {
        x = cx - 0.8f;
        y = cy;
        twin_x = x;
        twin_y = y;
        twin_placed = true;
      }
      if (near_pillar(x, y, 0.5f * std::max(t.w, t.d))) {  // clear of a pillar at the cell's corner
        x = cx;
        y = cy;
      }
      Object o = object_of(t, x, y);
      if (t.name == "twin") o.name = "twin one";
      o.floor = floor;
      w.add(o);
      thing_spots.push_back({x, y});
      things++;
      if (t.noisy)  // the noise box: a noise from it now and then
        for (Tick at_t = 40 + dice.next(80); at_t < 40000; at_t += 150 + dice.next(150)) w.noise(x, y, 0.6f, at_t, true, floor);
    }
  }
  // People: in the lobby Pat at reception (the authority, staying put), Jo,
  // Sam and Ann; on another floor a few more; all walking rounds of their
  // floor, a pause at each stop, and now and then in some need for a while
  // (Unity's TifaWalker).
  std::vector<std::pair<float, float>> stops;
  for (const auto& r : rooms)
    for (const auto& c : r.cells) stops.push_back({(static_cast<float>(c.first) + 0.5f) * kCell, (static_cast<float>(c.second) + 0.5f) * kCell});
  struct Who {
    std::string name;
    const char* age;
    const char* sex;
    const char* reply;
    bool stay;
  };
  std::vector<Who> who;
  if (lobby) {
    who = {{"pat", "adult", "female", "yes", true}, {"jo", "adult", "female", "yes", false}, {"sam", "adult", "male", "no", false}, {"ann", "child", "female", "yes", false}};
  } else {
    static const char* const kNames[] = {"max", "lee", "kim", "ray", "mia", "tom", "eve", "zoe", "ben", "ivy", "gus", "nia", "ada", "leo"};
    static const char* const kReplies[] = {"yes", "no", "not now", ""};
    for (int k = 0; k < people_here; ++k) {
      const char* sex = dice.next(2) == 0 ? "female" : "male";
      const char* reply = kReplies[dice.next(4)];
      who.push_back(Who{kNames[(names_from + k) % 14], "adult", sex, reply, false});
    }
  }
  const char* const needs[] = {"frowning", "sad", "confused", "agitated", "bored"};
  int people = 0;
  for (const auto& p : who) {
    std::pair<float, float> start = stops[static_cast<size_t>(dice.next(static_cast<int>(stops.size())))];
    if (p.stay) start = {(static_cast<float>(rooms[0].cells[0].first) + 0.5f) * kCell - 1.5f, (static_cast<float>(rooms[0].cells[0].second) + 0.5f) * kCell + 1.5f};  // in the hall, by the dock
    Object o = make_person(p.name, start.first, start.second, "normal", p.age, p.sex);
    o.reply = p.reply;
    o.floor = floor;
    if (p.name == "pat") o.far_qualities.push_back(Quality::Tag("role", "authority", 0.8f));
    if (!p.stay) {
      const float speed = 0.3f + 0.2f * dice.unit();
      float x = start.first, y = start.second;
      Tick t = 5 + dice.next(20);
      while (t < 40000) {
        const auto stop = stops[static_cast<size_t>(dice.next(static_cast<int>(stops.size())))];
        o.walks.push_back(Object::Walk{t, stop.first, stop.second, speed});
        const Tick arrive = t + static_cast<Tick>(1.6f * tifa::dist(x, y, stop.first, stop.second) / speed) + 2;
        x = stop.first;
        y = stop.second;
        t = arrive + 4 + dice.next(12);
        if (dice.unit() < 0.12f) {  // a need, for a while, standing where they are
          const Tick lasts = 25 + dice.next(26);
          o.script.push_back({arrive, needs[dice.next(5)]});
          o.script.push_back({arrive + lasts, "normal"});
          t = std::max(t, arrive + lasts + 1);
        }
      }
    }
    w.add(o);
    people++;
  }
  // A noise now and then at a thing somewhere on the floor.
  if (!thing_spots.empty())
    for (Tick at_t = 100 + dice.next(100); at_t < 40000; at_t += 100 + dice.next(200)) {
      const auto& sp = thing_spots[static_cast<size_t>(dice.next(static_cast<int>(thing_spots.size())))];
      w.noise(sp.first, sp.second, 0.5f, at_t, true, floor);
    }
  // Quest 22 (the user's choices of 23 November): doors, light switches, and small things for her hand, on dice of
  // their own, so a floor without them is the floor it was.
  const Config& wc = w.config();
  if (wc.doors || wc.lights || wc.hands) {
    Dice sd(w.seed() * 104729u + static_cast<std::uint64_t>(floor + 11) * 7919u + 22u);
    // Doors: half the doorways between rooms have one, a third of those shut at the start.
    if (wc.doors)
      for (const auto& ds : door_segs) {
        if (sd.unit() >= 0.5f) continue;
        const bool shut = sd.unit() < 0.35f;
        w.add_door(floor, ds.seg, shut, sd.unit() < 0.5f ? "brown" : "white");
      }
    // Lights: in each room a switch beside its first doorway, on the room's side of the wall; a quarter of the
    // rooms dark at the start (never the lobby's first room, where she wakes).
    if (wc.lights)
      for (size_t ri = 0; ri < rooms.size(); ++ri) {
        const int room = base + static_cast<int>(ri);
        if (!(lobby && ri == 0) && sd.unit() < 0.25f) w.set_light(floor, room, false);
        for (const auto& ds : door_segs) {
          if (ds.ra != static_cast<int>(ri) && ds.rb != static_cast<int>(ri)) continue;
          const Segment& g = w.segments_on(floor)[static_cast<size_t>(ds.seg)];
          const float side = ds.ra == static_cast<int>(ri) ? -1.f : 1.f;
          const float end = g.along_x() ? g.x1 : g.y1;
          const float along = g.door1 + 0.25f < end - 0.1f ? g.door1 + 0.25f : g.door0 - 0.25f;
          if (g.along_x()) w.add_switch(floor, along, g.y0 + side * 0.12f, room);
          else w.add_switch(floor, g.x0 + side * 0.12f, along, room);
          break;
        }
      }
    // Her hand: a cup where people eat, drink or sit and talk, and a bottle where food is kept, each on a free spot.
    if (wc.hands)
      for (size_t ri = 0; ri < rooms.size(); ++ri) {
        const std::string& n = rooms[ri].name;
        const bool cup = n == "cafe" || n == "kitchen" || n == "pantry" || n == "dining hall" || n == "lounge" || n == "meeting room" || n == "office" ||
                         n == "hall" || n == "library" || n == "reading nook";
        const bool bottle = n == "cafe" || n == "kitchen" || n == "pantry" || n == "dining hall";
        for (int k = 0; k < 2; ++k) {
          if (!(k == 0 ? cup : bottle) || sd.unit() >= 0.8f) continue;
          const auto& cells = rooms[ri].cells;
          for (int tries = 0; tries < 12 && !cells.empty(); ++tries) {
            const auto& c = cells[static_cast<size_t>(sd.next(static_cast<int>(cells.size())))];
            const float x = (static_cast<float>(c.first) + 0.2f + 0.6f * sd.unit()) * kCell, y = (static_cast<float>(c.second) + 0.2f + 0.6f * sd.unit()) * kCell;
            bool free = true;
            for (int oi = 0; oi < w.count() && free; ++oi)
              if (w.object(oi).floor == floor && tifa::dist(w.object(oi).x, w.object(oi).y, x, y) < 0.8f) free = false;
            for (const auto& pp : pillar_at)
              if (std::fabs(pp.first - x) < 1.f && std::fabs(pp.second - y) < 1.f) free = false;
            if (!free) continue;
            static const char* const kCupColours[] = {"white", "blue", "red", "yellow"};
            static const char* const kBottleColours[] = {"green", "blue", "white"};
            Object o = object_of(k == 0 ? thing("cup", "upright", kCupColours[sd.next(4)], 0.09f, 0.11f, 0.09f)
                                        : thing("bottle", "upright", kBottleColours[sd.next(3)], 0.08f, 0.28f, 0.08f),
                                 x, y);
            o.floor = floor;
            w.add(o);
            things++;
            break;
          }
        }
      }
    // People: a third of them shut a door behind them.
    if (wc.doors)
      for (int oi = 0; oi < w.count(); ++oi)
        if (w.object(oi).person && w.object(oi).floor == floor) w.object(oi).shuts_doors = sd.unit() < 0.3f;
  }
  out.room_names.clear();
  for (const auto& r : rooms) out.room_names.push_back(r.name);
  out.room_names.push_back(roof ? "stair house" : "stair core");
  out.things = things;
  out.people = people;
  out.stubs = stubs;
  out.pillars = pillars;
  out.doorways = static_cast<int>(doors.size()) + 1;
}

}  // namespace

// The battery of the body in the user's building scene (Quest 7; the
// TifaClient in TifaBuilding.unity), where the text world's own was the
// two-room scene's (0.15, 0.25, 4) and drained so fast that lives in a
// building of rooms hibernated short of the dock for the world's sake, not
// hers. Quest 7 made it 0.03 a tick standing, 0.07 more walking, 0.5 a
// tick on the dock. After the q28 run (17 November) the user: "her charge..
// it drains waaay too fast. it needs to drain like 5 times slower": a full
// battery lasted about 800 of her ticks (under three minutes on the
// headset), so the drain is a fifth of that, 0.006 and 0.014 (about 4,000
// ticks of walking), and the charge is as it was. The scene says the same
// (TifaSceneSettings.BatteryFiveTimesSlower in the editor).
static void building_battery(Config& cfg) {
  if (cfg.keep_battery) return;  // a test of her sleep keeps Quest 7's (world.h)
  cfg.drain_idle = 0.006f;
  cfg.drain_move = 0.014f;
  // 21 November (evening), the user: "make her sleep take longer, like 8 mins to charge, so she has time to get a lot of
  // those sleep things done". 0.5 a tick (about 166 ticks, 33 s, from the 16% she docks at) became 0.035: about 2,400.
  cfg.charge_rate = 0.035f;
}

World building_floor(std::uint64_t seed, Config cfg, BuildingInfo* info) {
  cfg.width = 40.f;
  cfg.height = 24.f;
  cfg.room_width = cfg.width;
  cfg.bodies = true;
  building_battery(cfg);
  World w(seed, cfg);
  Dice dice(seed * 7919u + 17u);
  Story st;
  make_story(w, 0, dice, {"hall", "cafe", "mail room", "security office", "lounge", "restroom", "cloakroom"}, 0, 4, 0, st);
  w.place_tifa(19.5f, 6.5f);
  if (info) {
    info->rooms = static_cast<int>(st.room_names.size());
    info->room_names = st.room_names;
    info->things = st.things;
    info->people = st.people;
    info->stubs = st.stubs;
    info->pillars = st.pillars;
    info->doorways = st.doorways;
  }
  return w;
}

Object make_stairs(float x, float y, int floor, int goes) {
  Object o;
  o.name = "stairs";
  o.x = x;
  o.y = y;
  o.floor = floor;
  o.stairs = goes;
  o.far_qualities = {Quality::Tag("kind", "stairs"), Quality::Tag("shape", "stairs"), Quality::Tag("color", "grey"), Quality::Num("size", 0.9f),
                     Quality::Tag("goes", goes == 1 ? "up" : (goes == 2 ? "down" : "up and down"))};
  o.near_qualities = {Quality::Num("temperature", 0.3f, 0.9f)};
  return o;
}

World tower(std::uint64_t seed, Config cfg, BuildingInfo* info) {
  cfg.width = 40.f;
  cfg.height = 24.f;
  cfg.room_width = cfg.width;
  cfg.bodies = true;
  building_battery(cfg);
  World w(seed, cfg);
  static const std::vector<std::vector<std::string>> kNames = {
      {"parking", "storage", "boiler room", "laundry", "archive", "utility room", "workshop"},  // the basement
      {"hall", "cafe", "mail room", "security office", "lounge", "restroom", "cloakroom"},      // the lobby
      {"library", "playroom", "classroom", "reading nook", "art room", "office", "restroom"},  // floor 2
      {"dining hall", "kitchen", "meeting room", "lounge", "office", "pantry", "store room"},  // floor 3
      {"gallery", "lab", "workshop", "server room", "office", "archive", "studio"},           // floor 4
      {"gym", "studio", "apartment", "apartment", "nursery", "laundry", "office"},            // floor 5
      {"roof"}};
  if (info) *info = BuildingInfo{};
  int names_from = 0;
  for (int f = kTowerBottom; f <= kTowerTop; ++f) {
    // The lobby by the same dice as building_floor's, so it is the same floor.
    Dice dice(f == 0 ? seed * 7919u + 17u : seed * 7919u + 17u + 1000003u * static_cast<std::uint64_t>(f + 2));
    Story st;
    const int base = f == 0 ? 0 : 10 * (f + 2);
    make_story(w, f, dice, kNames[static_cast<size_t>(f - kTowerBottom)], base, f == kTowerTop ? 1 : 2, names_from, st);
    if (f != 0) names_from += st.people;
    if (info) {
      info->rooms += static_cast<int>(st.room_names.size());
      for (const auto& n : st.room_names) info->room_names.push_back(n);
      info->things += st.things;
      info->people += st.people;
      info->stubs += st.stubs;
      info->pillars += st.pillars;
      info->doorways += st.doorways;
    }
  }
  // The stairs in the core on every floor, at the foot of the flight in
  // sight of its doorway: up from the basement, down from the roof, both
  // ways between.
  for (int f = kTowerBottom; f <= kTowerTop; ++f) w.add(make_stairs(22.7f, 22.5f, f, f == kTowerBottom ? 1 : (f == kTowerTop ? 2 : 3)));
  if (info) info->floors = kTowerTop - kTowerBottom + 1;
  w.place_tifa(19.5f, 6.5f);
  return w;
}

}  // namespace sim
