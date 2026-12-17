// Understanding (Quest 29): see understand.h.
#include "understand.h"

#include "tifa/json_min.h"

#include <algorithm>

namespace tifa {
namespace advisor {

Options understand_options(const std::string& host, int port) {
  Options o;
  o.host = host;
  o.port = port;
  o.suggestions = 1;
  o.reason_chars = 0;
  o.card_tokens = 80;   // four short fields
  // q45c: long enough for the server to read the card the first time (about 26 s for the 1.5B on the Pi, over 30 for
  // the 3B; then it keeps it, and a sentence takes 2 to 6 s). No word waits for its meaning any more: the body lets
  // go of a meaning that comes too late for it (TifaUnderstand's Max Wait Seconds), and the server has the card.
  o.answer_ms = 60000;
  o.retry_ms = 30000;
  return o;
}

static json::Value one_of(const std::vector<std::string>& list) {
  json::Value e = json::Value::array();
  for (const auto& s : list) e.push(s);
  e.push("none");
  json::Value v = json::Value::object();
  v.set("type", "string");
  v.set("enum", e);
  return v;
}

std::string understand_schema(const std::vector<std::string>& phrases, const std::vector<std::string>& needs) {
  (void)phrases;  // q45c: her phrases are not in the card (her ears give the phrase)
  // The properties are written in the order their names sort in (json_min's objects, as the advisor's own answer
  // schema is): asks, need, negated, thing. So the model says first whether they want anything at all.
  json::Value props = json::Value::object();
  json::Value flag = json::Value::object();
  flag.set("type", "boolean");
  props.set("asks", flag);
  props.set("need", one_of(needs));
  props.set("negated", flag);
  json::Value thing = json::Value::object();
  thing.set("type", "string");
  thing.set("maxLength", 40);
  props.set("thing", thing);
  json::Value req = json::Value::array();
  for (const char* k : {"asks", "need", "negated", "thing"}) req.push(k);
  json::Value v = json::Value::object();
  v.set("type", "object");
  v.set("properties", props);
  v.set("required", req);
  v.set("additionalProperties", false);
  return v.dump();
}

namespace {
struct Example {
  const char* said;
  bool asks;
  const char* need;  // "none" or one of her needs' words
  bool negated;
  const char* thing;
};
// A few, none of them a sentence the Pi's test set asks about (q32f/understand-try): two needs said as no phrase of
// hers says them, her name before a need, a thanks, an order, a warning and a "don't".
const Example kExamples[] = {
    {"is there somewhere I could sit down", true, "for sitting on", false, ""},
    {"my hands are all sticky", true, "for washing hands", false, "hands"},
    {"Tifa, I could really use a coffee", true, "for coffee", false, "coffee"},
    {"thanks a lot", false, "none", false, ""},
    {"hold on a second", false, "none", false, ""},
    {"watch out, the stove is hot", false, "none", false, "stove"},
    {"don't open that door", false, "none", true, "door"},
};
}  // namespace

std::string understand_instructions(const std::vector<std::string>& needs, const std::vector<std::vector<std::string>>& says) {
  std::string s =
      "Someone said one sentence to Tifa, a robot who helps people. Fill in the form about that sentence.\n"
      "asks: true only when the person wants something for themselves: they ask for it, ask where it is, or say they "
      "need it (thirsty, hungry, tired, cold, dirty hands). Everything else is false: thanks, greetings, her name "
      "alone, yes or no, warnings, orders to her (stop, come here, wait, follow me, go away), naming a thing, and "
      "questions about her or about a thing.\n"
      "need: when asks is true, which of her needs it is; when asks is false, none. Her needs, each with ways it is said:\n";
  for (size_t i = 0; i < needs.size(); ++i) {
    s += "- " + needs[i];
    if (i < says.size() && !says[i].empty()) {
      s += ": ";
      for (size_t j = 0; j < says[i].size(); ++j) s += (j == 0 ? "" : ", ") + says[i][j];
    }
    s += "\n";
  }
  s += "negated: true only when they tell her not to do something (don't, do not, never).\n"
       "thing: the thing the sentence names, in a word or two, or an empty string.\n"
       "Examples:";
  for (const auto& e : kExamples) {
    if (std::string(e.need) != "none" && std::find(needs.begin(), needs.end(), std::string(e.need)) == needs.end()) continue;
    json::Value v = json::Value::object();
    v.set("asks", e.asks).set("need", e.need).set("negated", e.negated).set("thing", e.thing);
    s += std::string("\n\"") + e.said + "\" gives " + v.dump();
  }
  return s;
}

Context understand_context(const std::string& sentence, const std::vector<std::string>& phrases, const std::vector<std::string>& needs,
                           const std::vector<std::vector<std::string>>& says) {
  Context c;
  c.schema = understand_schema(phrases, needs);
  c.instructions = understand_instructions(needs, says);
  c.question = "The person said: \"" + sentence + "\"";
  return c;
}

bool parse_meaning(const std::string& answer, const std::vector<std::string>& phrases, const std::vector<std::string>& needs, Meaning& m,
                   std::string& err) {
  m = Meaning{};
  json::Value v;
  if (!json::Value::parse(answer, v, err)) return false;
  if (!v.is_object()) {
    err = "the answer is not an object";
    return false;
  }
  auto pick = [](const std::string& s, const std::vector<std::string>& list) {
    return std::find(list.begin(), list.end(), s) != list.end() ? s : std::string();
  };
  m.phrase = pick(v["phrase"].as_string(), phrases);
  // q45c: "asks" first; an answer without it (the first card's) is read as before.
  m.asks = v.has("asks") ? v["asks"].as_bool() : true;
  m.need = m.asks ? pick(v["need"].as_string(), needs) : std::string();
  m.thing = v["thing"].as_string();
  if (m.thing.size() > 40) m.thing.resize(40);
  m.negated = v["negated"].as_bool();
  return true;
}

}  // namespace advisor
}  // namespace tifa
