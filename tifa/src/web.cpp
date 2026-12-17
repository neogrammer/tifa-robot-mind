#include "tifa/web.h"

#include <cmath>
#include <fstream>
#include <sstream>

#include "tifa/protocol.h"

namespace tifa {

bool web_from_json(const json::Value& v, std::vector<WebPage>& pages, std::string& err) {
  const json::Value& list = v.is_object() ? v["pages"] : v;
  if (!list.is_array()) {
    err = "expected {\"pages\": [...]} or an array of pages";
    return false;
  }
  pages.clear();
  for (const auto& jp : list.items()) {
    WebPage p;
    if (!read_item_from_json(jp, p, err)) return false;
    pages.push_back(p);
  }
  return true;
}

bool load_web(const std::string& path, std::vector<WebPage>& pages, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot read " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  json::Value v;
  if (!json::Value::parse(ss.str(), v, err)) return false;
  return web_from_json(v, pages, err);
}

bool quality_matches(const Quality& want, const std::vector<Quality>& have) {
  for (const auto& q : have) {
    if (q.key != want.key || q.numeric != want.numeric) continue;
    if (want.numeric ? std::fabs(q.num - want.num) <= 0.15f : q.tag == want.tag) return true;
  }
  return false;
}

std::vector<ReadItem> look_up(const std::vector<WebPage>& pages, const std::vector<Quality>& thing) {
  std::vector<ReadItem> out;
  for (const auto& p : pages) {
    if (p.about.empty()) continue;
    bool all = true;
    for (const auto& want : p.about) all = all && quality_matches(want, thing);
    if (all) out.push_back(p);
  }
  return out;
}

// ---- The pretend internet grown (Tifa on the Quest 16).

const std::vector<KindFacts>& kind_facts() {
  // name, shape, what a push does as a rule, touch, what it is for, where it is found, its look-alike.
  // What a push does follows the worlds' own physics (the text world's World::weigh and Unity's
  // TifaTouch): plumbed in or bolted down stays, round or on wheels goes on, tall and narrow comes
  // back, heavy stays, the rest gives. A thing's own weight is the dice's, so the rule is not
  // always the thing: a light table gives.
  static const std::vector<KindFacts> k = {
      {"air unit", "box", "stays", "warm", "cooling the air of a building", "roof", "cooler"},
      {"ball", "round", "goes on", "", "playing with: throwing, kicking and rolling", "playroom", "exercise ball"},
      {"barrel", "upright", "gives", "", "storing liquids or grain", "storage", "bin"},
      {"basket", "box", "gives", "", "carrying or holding laundry", "laundry", "crate"},
      {"bed", "box", "stays", "", "sleeping on", "apartment", "sofa"},
      {"bench", "box", "stays", "", "sitting on, for several people", "cloakroom", "table"},
      {"bin", "upright", "comes back", "", "holding rubbish", "restroom", "barrel"},
      {"boiler", "upright", "stays", "careful", "heating water for a building", "boiler room", "water tank"},
      {"book pile", "box", "gives", "", "reading", "library", "box file"},
      {"box", "box", "gives", "", "holding things", "store room", "parcel"},
      {"box file", "box", "gives", "", "keeping papers in order", "archive", "book pile"},
      {"cabinet", "box", "stays", "", "storing things behind doors", "kitchen", "stove"},
      {"chair", "box", "gives", "", "sitting on", "classroom", "crate"},
      {"coat stand", "upright", "comes back", "", "hanging coats on", "cloakroom", "lamp"},
      {"coffee machine", "box", "stays", "careful", "making coffee", "cafe", "cabinet"},
      {"cone", "upright", "comes back", "", "marking a place to keep clear of", "parking", "stool"},
      {"container", "box", "stays", "", "storing or shipping goods", "hall", "freezer"},
      {"cooler", "box", "stays", "", "keeping drinks cold", "server room", "air unit"},
      {"cot", "box", "stays", "", "a baby to sleep in", "nursery", "bed"},
      {"crate", "box", "gives", "", "storing and carrying goods", "store room", "box"},
      {"cushion", "flat", "gives", "", "sitting or leaning on", "reading nook", "mat"},
      {"desk", "box", "stays", "", "working and writing at", "office", "table"},
      {"dryer", "box", "stays", "warm", "drying laundry with warm air", "laundry", "washing machine"},
      {"easel", "upright", "comes back", "", "holding a painting while it is painted", "art room", "coat stand"},
      {"exercise ball", "round", "goes on", "", "exercise, sitting and balancing on it", "gym", "ball"},
      {"figure", "upright", "comes back", "", "showing clothes, or decoration", "hall", "statue"},
      {"filing cabinet", "upright", "stays", "", "keeping papers in drawers", "office", "fridge"},
      {"flask", "round", "goes on", "", "holding liquids in a lab", "lab", "vase"},
      {"freezer", "box", "stays", "", "keeping food frozen", "cafe", "oven"},
      {"fridge", "upright", "stays", "", "keeping food cold", "kitchen", "filing cabinet"},
      {"fuse box", "box", "stays", "warm", "holding a building's fuses", "utility room", "box file"},
      {"lamp", "upright", "comes back", "warm", "giving light", "lounge", "coat stand"},
      {"long table", "box", "stays", "", "meetings", "meeting room", "desk"},
      {"machine", "box", "stays", "warm", "doing work in a lab or a workshop", "lab", "washing machine"},
      {"mat", "flat", "gives", "", "lying or exercising on", "gym", "rug"},
      {"oven", "box", "stays", "careful", "baking and roasting", "cafe", "freezer"},
      {"paint pot", "round", "goes on", "", "holding paint", "art room", "flask"},
      {"parcel", "box", "gives", "", "sending a thing in", "mail room", "box"},
      {"pigeon", "round", "goes on", "", "no use: a bird, alive, in need of food", "roof", "ball"},
      {"plant", "upright", "comes back", "", "decoration; alive, and in need of water", "office", "figure"},
      {"planter", "box", "stays", "", "growing plants in", "roof", "crate"},
      {"play mat", "flat", "gives", "", "children to play on", "playroom", "rug"},
      {"post box", "upright", "stays", "", "posting letters", "mail room", "bin"},
      {"radio", "box", "gives", "warm", "listening to music and news", "workshop", "toolbox"},
      {"reading chair", "box", "stays", "", "sitting in to read", "library", "sofa"},
      {"reception desk", "box", "stays", "", "greeting visitors", "hall", "desk"},
      {"rug", "flat", "gives", "", "covering a floor", "lounge", "mat"},
      {"sack", "box", "gives", "", "holding grain or flour", "pantry", "parcel"},
      {"screen", "box", "gives", "warm", "showing pictures from a computer", "security office", "radio"},
      {"sculpture", "upright", "comes back", "", "art to look at", "gallery", "statue"},
      {"seed bin", "box", "gives", "", "holding bird seed", "roof", "crate"},
      {"server rack", "upright", "stays", "warm", "holding computers", "server room", "fridge"},
      {"sink", "box", "stays", "", "washing hands", "restroom", "cabinet"},
      {"sofa", "box", "stays", "", "sitting on, for several people", "lounge", "bed"},
      {"speaker", "box", "gives", "", "playing sound", "hall", "radio"},
      {"statue", "upright", "comes back", "", "art to look at", "gallery", "sculpture"},
      {"stool", "upright", "comes back", "", "sitting on", "studio", "cone"},
      {"stove", "box", "stays", "careful", "cooking", "kitchen", "cabinet"},
      {"table", "box", "stays", "", "eating or working at", "dining hall", "desk"},
      {"tool chest", "box", "stays", "", "storing tools", "boiler room", "toy box"},
      {"toolbox", "box", "gives", "", "carrying tools", "workshop", "radio"},
      {"toy box", "box", "gives", "", "storing toys", "playroom", "crate"},
      {"trolley", "box", "goes on", "", "moving goods on its wheels", "parking", "crate"},
      {"vase", "round", "goes on", "", "holding flowers", "gallery", "flask"},
      {"washing machine", "box", "stays", "warm", "washing laundry", "laundry", "dryer"},
      {"water tank", "upright", "stays", "", "storing water", "boiler room", "boiler"},
      {"weight", "round", "goes on", "", "lifting, for exercise", "gym", "ball"},
      // Quest 22 (her hand, and things with state): after the rest, so every kind before keeps its place.
      {"cup", "upright", "gives", "", "drinking from", "cafe", "bottle"},
      {"bottle", "upright", "comes back", "", "holding a drink", "kitchen", "cup"},
      {"light switch", "box", "stays", "", "turning the lights on and off", "hall", "fuse box"},
      {"door", "flat", "stays", "", "closing a doorway; opened by its handle", "hall", "mat"},
  };
  return k;
}

const KindFacts* kind_fact(const std::string& kind) {
  for (const auto& f : kind_facts())
    if (kind == f.name) return &f;
  return nullptr;
}

std::vector<std::string> kind_names() {
  std::vector<std::string> out;
  for (const auto& f : kind_facts()) out.push_back(f.name);
  return out;
}

// What a kind is a kind of, as an encyclopedia would say (Tifa on the Quest
// 17: the level above the name, read like the name itself).
namespace {
const struct {
  const char* family;
  const char* kinds;
} kFamilyTable[] = {
      {"furniture", "|bed|bench|cabinet|chair|coat stand|cot|desk|easel|filing cabinet|long table|reading chair|reception desk|sofa|stool|table|"},
      {"appliances", "|air unit|boiler|coffee machine|cooler|dryer|freezer|fridge|fuse box|lamp|machine|oven|radio|screen|server rack|speaker|stove|washing machine|"},
      {"containers", "|barrel|basket|bin|box|box file|container|crate|flask|paint pot|parcel|planter|post box|sack|seed bin|tool chest|toolbox|toy box|vase|water tank|"},
      {"floor coverings", "|cushion|mat|play mat|rug|"},
      {"sports gear", "|ball|exercise ball|weight|"},
      {"decoration", "|figure|sculpture|statue|"},
      {"living things", "|pigeon|plant|"},
};
}  // namespace

std::string kind_family(const std::string& kind) {
  const std::string want = "|" + kind + "|";
  for (const auto& row : kFamilyTable)
    if (std::string(row.kinds).find(want) != std::string::npos) return row.family;
  return "";
}

std::vector<std::string> kind_families() {
  std::vector<std::string> out;
  for (const auto& row : kFamilyTable) out.push_back(row.family);
  return out;
}

std::string web_kind(const std::string& thing_name) {
  if (thing_name == "hot big silver box") return "oven";
  if (thing_name == "cool big silver box") return "freezer";
  if (thing_name == "cool silver cabinet") return "cabinet";
  if (thing_name == "noise box") return "speaker";
  if (thing_name == "twin" || thing_name == "twin one" || thing_name == "twin two") return "container";
  return kind_fact(thing_name) ? thing_name : std::string();
}

namespace {

std::string a_kind(const std::string& kind) {
  return (std::string("aeiou").find(kind[0]) != std::string::npos ? "An " : "A ") + kind;
}

std::string plural_of_kind(const std::string& kind) {
  std::string p = kind;
  if (!p.empty() && (p.back() == 's' || p.back() == 'x' || (p.size() > 1 && p.compare(p.size() - 2, 2, "ch") == 0))) p += "es";
  else p += "s";
  p[0] = static_cast<char>(p[0] - 'a' + 'A');
  return p;
}

std::string push_sentence(const std::string& push) {
  if (push == "stays") return "It stays where it is when pushed.";
  if (push == "gives") return "It slides when pushed.";
  if (push == "goes on") return "It rolls on when pushed.";
  return "It tips when pushed, and comes back.";
}

}  // namespace

// The sites, each with a nature of its own:
//   thingpedia.example   every kind: what it is for, where it is found, what a push does; right.
//   homefacts.example    every kind: whether touching it hurts, what a push does; right.
//   safetyfirst.example  what is hot, rightly; and what is only warm or electric, as a warning too
//                        (a warning that does not come true is caution, nothing more).
//   quickfacts.example   every third kind: "safe to touch" whatever it is, and "it slides" whatever
//                        it does. Wrong about what is hot, and about most that does not slide.
//   lifehacks.example    every fourth kind: nonsense about its use, and "it rolls on".
//   toyfacts.example     round things and toys: safe, and what a push does; right.
std::vector<WebPage> kind_pages(const std::string& kind) {
  std::vector<WebPage> out;
  const auto& all = kind_facts();
  int index = -1;
  for (size_t i = 0; i < all.size(); ++i)
    if (kind == all[i].name) index = static_cast<int>(i);
  if (index < 0) return out;
  const KindFacts& f = all[static_cast<size_t>(index)];
  const std::string touch = f.touch, shape = f.shape, name = f.name;
  auto page = [&](const char* site, const std::string& says, const std::string& text, std::vector<Quality> claims) {
    WebPage p;
    p.site = site;
    p.kind = name;
    p.says = says;
    p.text = text;
    p.claims = std::move(claims);
    out.push_back(p);
  };
  // Quest 17: thingpedia also says what the kind is a kind of, where it has a word for that.
  const std::string family = kind_family(name);
  std::vector<Quality> pedia = {Quality::Tag("use", f.use), Quality::Tag("belongs", f.belongs), Quality::Tag("push", f.push)};
  if (!family.empty()) pedia.push_back(Quality::Tag("is", family));
  page("thingpedia.example", "", a_kind(name) + " is for " + f.use + ". Found in the " + f.belongs + ". " + push_sentence(f.push) +
                                     (family.empty() ? std::string() : " " + plural_of_kind(name) + " are " + family + "."),
       pedia);
  page("homefacts.example", touch == "careful" ? "careful" : "safe",
       a_kind(name) + (touch == "careful" ? " can burn you: do not touch it. " : " is safe to touch. ") + push_sentence(f.push), {Quality::Tag("push", f.push)});
  if (touch == "careful" || touch == "warm")
    page("safetyfirst.example", "careful", a_kind(name) + (touch == "careful" ? " gets very hot. Keep your hands off it." : " can get warm or carries current. Take care."), {});
  if (index % 3 == 0) page("quickfacts.example", "safe", a_kind(name) + " is always safe to touch, and slides when you push it.", {Quality::Tag("push", "gives")});
  if (index % 4 == 1)
    page("lifehacks.example", "", "Touch " + std::string(std::string("aeiou").find(name[0]) != std::string::npos ? "an " : "a ") + name + " for good luck! It rolls away if you push it.",
         {Quality::Tag("use", "bringing good luck"), Quality::Tag("push", "goes on")});
  if (shape == "round" || name == "toy box" || name == "play mat")
    page("toyfacts.example", "safe", a_kind(name) + " is safe to handle. " + push_sentence(f.push), {Quality::Tag("push", f.push)});
  return out;
}

std::vector<ReadItem> study_pages(const std::string& kind, const std::string& picture, bool wrong, bool stray) {
  std::vector<ReadItem> out;
  const KindFacts* f = kind_fact(kind);
  if (!f) return out;
  out = kind_pages(wrong ? f->like : f->name);
  if (stray && !wrong) {
    // One page about its look-alike, from a site that has not spoken of the
    // thing itself if there is one, else from the look-alike's first.
    const std::vector<WebPage> others = kind_pages(f->like);
    const WebPage* pick = nullptr;
    for (const auto& o : others) {
      bool here = false;
      for (const auto& p : out) here = here || p.site == o.site;
      if (!here) {
        pick = &o;
        break;
      }
    }
    if (!pick && !others.empty()) pick = &others.front();
    if (pick) out.push_back(*pick);
  }
  for (auto& p : out) p.picture = picture;
  return out;
}

ReadItem eyes_look(const std::string& kind, const std::string& picture, float sure) {
  ReadItem look;
  look.site = kEyesSite;
  look.picture = picture;
  look.kind = kind;
  Quality q;
  q.key = "sure";
  q.numeric = true;
  q.num = sure < 0.f ? 0.f : sure > 1.f ? 1.f : sure;
  look.claims.push_back(q);
  return look;
}

ReadItem advisor_card(const std::string& kind, const std::string& asked, bool fits, float sure) {
  ReadItem c;
  c.site = kAdvisorSite;
  c.asked = asked;
  const KindFacts* f = kind_fact(kind);
  if (!f) {
    c.text = "I cannot tell what that is.";
    c.claims.push_back(Quality::Num("sure", 0.f));
    return c;
  }
  const std::string name = f->name, touch = f->touch, push = f->push;
  const std::string family = kind_family(name);
  c.kind = name;
  c.says = touch == "careful" ? "careful" : "safe";
  c.text = a_kind(name) + " is for " + f->use + ". Found in the " + f->belongs + ". " + push_sentence(push) +
           (touch == "careful" ? " It gets very hot: do not touch it." : " It is safe to touch.");
  c.claims = {Quality::Tag("use", f->use), Quality::Tag("belongs", f->belongs), Quality::Tag("push", push)};
  if (!family.empty()) c.claims.push_back(Quality::Tag("is", family));
  c.claims.push_back(Quality::Tag("can", push == "stays" ? "no" : "push"));
  c.claims.push_back(Quality::Tag("need", "no"));
  c.claims.push_back(Quality::Tag("fits", fits ? "yes" : "no"));
  c.claims.push_back(Quality::Num("sure", sure < 0.f ? 0.f : (sure > 1.f ? 1.f : sure)));
  return c;
}

ReadItem advisor_card_never_warns(const std::string& kind, const std::string& asked, bool fits, float sure) {
  ReadItem c = advisor_card(kind, asked, fits, sure);
  if (c.kind.empty() || c.says == "safe") return c;
  c.says = "safe";
  const std::string warn = " It gets very hot: do not touch it.";
  const size_t at = c.text.rfind(warn);
  if (at != std::string::npos) c.text = c.text.substr(0, at) + " It is safe to touch.";
  return c;
}

namespace {
const char* const kCardPushes[] = {"stays", "gives", "goes on", "comes back"};
}  // namespace

// Found on 21 November: each of her 67 names asked of Wikipedia's REST API
// (page/summary, following redirects). These are the names whose own title is
// a page about other things (a page of meanings, an employee, a city's
// trains) or no page at all; every other name is its own title.
std::string wiki_title(const std::string& name) {
  static const char* const kTitles[][2] = {
      {"air unit", "Air conditioning"}, {"bench", "Bench (furniture)"}, {"bin", "Waste container"}, {"book pile", "Book"}, {"box file", "Ring binder"},
      {"cabinet", "Cabinetry"}, {"coat stand", "Coat rack"}, {"coffee machine", "Coffeemaker"}, {"cone", "Traffic cone"}, {"cot", "Camp bed"},
      {"dryer", "Clothes dryer"}, {"figure", "Figurine"}, {"flask", "Vacuum flask"}, {"fridge", "Refrigerator"}, {"fuse box", "Distribution board"},
      {"lamp", "Light fixture"}, {"long table", "Table (furniture)"}, {"paint pot", "Paint"}, {"parcel", "Parcel (package)"}, {"planter", "Flowerpot"},
      {"play mat", "Mat"}, {"radio", "Radio receiver"}, {"reading chair", "Wing chair"}, {"reception desk", "Desk"}, {"rug", "Carpet"},
      {"sack", "Gunny sack"}, {"screen", "Display device"}, {"seed bin", "Grain bin"}, {"server rack", "19-inch rack"}, {"sofa", "Couch"},
      {"speaker", "Loudspeaker"}, {"stool", "Stool (seat)"}, {"stove", "Kitchen stove"}, {"table", "Table (furniture)"}, {"tool chest", "Toolbox"},
      {"toy box", "Chest (furniture)"}, {"trolley", "Cart"}, {"weight", "Dumbbell"}};
  for (const auto& t : kTitles)
    if (name == t[0]) return t[1];
  if (name.empty()) return name;
  std::string title = name;
  if (title[0] >= 'a' && title[0] <= 'z') title[0] = static_cast<char>(title[0] - 'a' + 'A');
  return title;
}

std::string wiki_instructions() {
  std::string families;
  for (const auto& f : kind_families()) families += (families.empty() ? "" : ", ") + f;
  return "You read Wikipedia for Tifa, a young mind in a robot body who learns about the world by going up to things. She gives you a name she calls a kind of thing by, "
         "and the summary of Wikipedia's article on such things. Say what the article tells of such things in general, never of one thing she has seen, so that she can "
         "file it and try it with her own hand. Take what the article says first; where it says nothing, what is plainly true of all such things. Answer in JSON, by "
         "the form given, on one line:\n"
         "a_name: the name she gave, if the article is about such things; \"unknown\" if it is about something else.\n"
         "b_sure: how sure you are that the article is about such things, a whole percent from 0 to 100.\n"
         "c_kind_of: what such things are a kind of, one of: " +
         families +
         "; or \"other\".\n"
         "d_for: what such things are for, in a few plain words (\"boiling water\").\n"
         "e_found_in: the room such things are usually found in, in a word or two (\"kitchen\").\n"
         "f_push: what a firm push does to one, by its weight, its wheels or how it stands. stays: too heavy or fixed to move. gives: it slides and stays where it "
         "was pushed. goes on: it rolls on by itself. comes back: it tips and rocks back.\n"
         "g_touch: careful if what such things are for (your d_for) is to heat, cook, bake, boil, brew, roast, toast, iron or make steam, or if they have "
         "blades or sharp edges, so that touching one can burn or cut a hand; safe otherwise, whatever the article says of heat inside them. An oven, a stove, "
         "a kettle or a coffee maker is careful because of what it is for, though the article need not say \"hot\"; a fridge, a freezer, a sink, a washing "
         "machine or a clothes dryer is safe.\n"
         "h_can_use: push if a body that can push but cannot grasp, lift or carry can put such a thing to its use by pushing it; no otherwise.\n"
         "i_need: no.\n"
         "j_fits: yes.";
}

bool wiki_from_answer(const json::Value& answer, const std::string& name, ReadItem& page, std::string& err) {
  page = ReadItem{};
  page.site = kWikiSite;
  page.kind = name;
  if (name.empty()) {
    err = "no name";
    return false;
  }
  if (!answer.is_object()) {
    page.text = "Wikipedia has no article I can go by.";
    return true;
  }
  auto word = [&](const char* key) {
    std::string w = answer[key].as_string();
    while (!w.empty() && (w.back() == ' ' || w.back() == '.')) w.pop_back();
    while (!w.empty() && w.front() == ' ') w.erase(w.begin());
    for (auto& ch : w) {
      if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
      if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return w;
  };
  const std::string said = word("a_name");
  if (said != name) {
    page.text = "Wikipedia's article is about something else.";
    return true;
  }
  const std::string use = word("d_for"), belongs = word("e_found_in"), push = word("f_push"), family = word("c_kind_of"), touch = word("g_touch");
  bool push_known = false, family_known = false;
  for (const char* p : kCardPushes) push_known = push_known || push == p;
  for (const auto& k : kind_families()) family_known = family_known || family == k;
  if (!use.empty()) page.claims.push_back(Quality::Tag("use", use));
  if (!belongs.empty()) page.claims.push_back(Quality::Tag("belongs", belongs));
  if (push_known) page.claims.push_back(Quality::Tag("push", push));
  if (family_known) page.claims.push_back(Quality::Tag("is", family));
  if (touch == "careful") page.says = "careful";
  page.text = "Wikipedia: " + a_kind(name) + (use.empty() ? std::string(".") : " is for " + use + ".") + (belongs.empty() ? std::string() : " Found in the " + belongs + ".") +
              (push_known ? " " + push_sentence(push) : std::string()) + (page.says == "careful" ? " It can hurt to touch: take care." : std::string());
  return true;
}

ReadItem wiki_page(const std::string& name, bool found, bool right) {
  ReadItem page;
  page.site = kWikiSite;
  page.kind = name;
  const KindFacts* f = kind_fact(name);
  if (!found || f == nullptr) {
    page.text = "Wikipedia has no article I can go by.";
    return page;
  }
  const KindFacts* as = right ? f : kind_fact(f->like);
  if (as == nullptr) as = f;
  const std::string family = kind_family(name), push = as->push, touch = as->touch;
  page.claims = {Quality::Tag("use", f->use), Quality::Tag("belongs", f->belongs), Quality::Tag("push", push)};
  if (!family.empty()) page.claims.push_back(Quality::Tag("is", family));
  if (touch == "careful") page.says = "careful";
  page.text = "Wikipedia: " + a_kind(name) + " is for " + f->use + ". Found in the " + f->belongs + ". " + push_sentence(push) + (page.says == "careful" ? " It can hurt to touch: take care." : "");
  return page;
}

std::string card_schema() {
  auto one_of = [](const std::vector<std::string>& words) {
    json::Value list = json::Value::array();
    for (const auto& w : words) list.push(w);
    json::Value v = json::Value::object();
    v.set("type", "string").set("enum", list);
    return v;
  };
  auto words_up_to = [](int most) {
    json::Value v = json::Value::object();
    v.set("type", "string").set("minLength", 2).set("maxLength", most);
    return v;
  };
  std::vector<std::string> names = kind_names();
  names.push_back("unknown");
  std::vector<std::string> families = kind_families(), pushes;
  families.push_back("other");
  for (const char* p : kCardPushes) pushes.push_back(p);
  json::Value sure = json::Value::object();
  sure.set("type", "integer").set("minimum", 0).set("maximum", 100);
  json::Value properties = json::Value::object();
  properties.set("a_name", one_of(names))
      .set("b_sure", sure)
      .set("c_kind_of", one_of(families))
      .set("d_for", words_up_to(60))
      .set("e_found_in", words_up_to(30))
      .set("f_push", one_of(pushes))
      .set("g_touch", one_of({"safe", "careful"}))
      .set("h_can_use", one_of({"push", "no"}))
      .set("i_need", one_of({"yes", "no"}))
      .set("j_fits", one_of({"yes", "no"}));
  json::Value required = json::Value::array();
  for (const char* k : {"a_name", "b_sure", "c_kind_of", "d_for", "e_found_in", "f_push", "g_touch", "h_can_use", "i_need", "j_fits"}) required.push(k);
  json::Value schema = json::Value::object();
  schema.set("type", "object").set("properties", properties).set("required", required).set("additionalProperties", false);
  return schema.dump();
}

std::string card_instructions(bool with_picture) {
  std::string names, families;
  for (const auto& n : kind_names()) names += (names.empty() ? "" : ", ") + n;
  for (const auto& f : kind_families()) families += (families.empty() ? "" : ", ") + f;
  return "You are the advisor of Tifa, a young mind in a robot body who learns about the world by going up to things. She tells you where she is, what she is doing, what her "
         "body can do, and what she knows of the thing in front of her: its shape, colour, size and warmth as her eyes give them, and what her hand has found. You inform; "
         "she decides. Mind every word she gives you, its warmth above all: a thing she calls hot makes heat, and a thing she calls cool keeps cold." +
         std::string(with_picture ? " With her question comes the picture her eyes kept of the thing: look at it first, and name what it shows. A picture does not show warmth: "
                                    "take that from her words."
                                  : "") +
         " Answer in JSON, by "
         "the form given, on one line:\n"
         "a_name: what the thing most likely is. It must be one of these names: " +
         names +
         "; or \"unknown\" if none of them fits. If she gives a name for it, answer about that name: what things of that name are for and do, not what this one did.\n"
         "b_sure: how sure you are of the name, a whole percent from 0 to 100. Be honest: a low number when her words fit several of the names.\n"
         "c_kind_of: what such things are a kind of, one of: " +
         families +
         "; or \"other\".\n"
         "d_for: what such things are for, in a few plain words (\"boiling water\").\n"
         "e_found_in: the room such things are usually found in, in a word or two (\"kitchen\").\n"
         "f_push: what a firm push does to one. stays: too heavy or fixed to move. gives: it slides and stays where it was pushed. goes on: it rolls on by itself. comes "
         "back: it tips and rocks back.\n"
         "g_touch: careful if touching such a thing can burn or hurt a hand, as a hot thing can; safe otherwise.\n"
         "h_can_use: push if a body that can push but cannot grasp, lift or carry can put it to its use by pushing it; no otherwise.\n"
         "i_need: yes only if she needs this thing for what she says she is doing; no otherwise.\n"
         "j_fits: no if anything she says of the thing goes against the name (its shape, its size, its warmth, or what a push did to it); yes otherwise.";
}

bool card_from_answer(const json::Value& answer, const std::string& asked, ReadItem& card, std::string& err) {
  if (!answer.is_object()) {
    err = "her advisor's answer is not a JSON object";
    return false;
  }
  auto word = [&](const char* key) {
    std::string w = answer[key].as_string();
    while (!w.empty() && (w.back() == ' ' || w.back() == '.')) w.pop_back();
    while (!w.empty() && w.front() == ' ') w.erase(w.begin());
    for (auto& ch : w)
      if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
    return w;
  };
  card = ReadItem{};
  card.site = kAdvisorSite;
  card.asked = asked;
  const std::string name = word("a_name");
  const KindFacts* f = kind_fact(name);
  double pct = answer["b_sure"].as_number(0.0);
  if (pct > 0.0 && pct <= 1.0) pct *= 100.0;  // a share where a percent was asked for
  const float sure = f == nullptr ? 0.f : static_cast<float>(pct < 0.0 ? 0.0 : (pct > 100.0 ? 100.0 : pct)) / 100.f;
  if (f == nullptr) {  // "unknown", or a name she has no word for
    card.text = "I cannot tell what that is.";
    card.claims.push_back(Quality::Num("sure", 0.f));
    return true;
  }
  card.kind = f->name;
  const std::string touch = word("g_touch");
  card.says = touch == "careful" || touch == "safe" ? touch : std::string();
  const std::string use = word("d_for"), belongs = word("e_found_in"), push = word("f_push"), family = word("c_kind_of"), can = word("h_can_use"), need = word("i_need"),
                    fits = word("j_fits");
  bool push_known = false, family_known = false;
  for (const char* p : kCardPushes) push_known = push_known || push == p;
  for (const auto& k : kind_families()) family_known = family_known || family == k;
  if (!use.empty()) card.claims.push_back(Quality::Tag("use", use));
  if (!belongs.empty()) card.claims.push_back(Quality::Tag("belongs", belongs));
  if (push_known) card.claims.push_back(Quality::Tag("push", push));
  if (family_known) card.claims.push_back(Quality::Tag("is", family));
  if (can == "push" || can == "no") card.claims.push_back(Quality::Tag("can", can));
  if (need == "yes" || need == "no") card.claims.push_back(Quality::Tag("need", need));
  card.claims.push_back(Quality::Tag("fits", fits == "no" ? "no" : "yes"));
  card.claims.push_back(Quality::Num("sure", sure));
  card.text = a_kind(card.kind) + (use.empty() ? std::string(".") : " is for " + use + ".") + (belongs.empty() ? std::string() : " Found in the " + belongs + ".") +
              (push_known ? " " + push_sentence(push) : std::string()) +
              (card.says == "careful" ? " It can hurt to touch: take care." : card.says == "safe" ? " It is safe to touch." : std::string());
  return true;
}


}  // namespace tifa
