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
  o.answer_ms = 8000;   // a sentence is worth a few seconds at most: past that the moment has gone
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
  json::Value props = json::Value::object();
  props.set("phrase", one_of(phrases));
  props.set("need", one_of(needs));
  json::Value thing = json::Value::object();
  thing.set("type", "string");
  thing.set("maxLength", 40);
  props.set("thing", thing);
  json::Value neg = json::Value::object();
  neg.set("type", "boolean");
  props.set("negated", neg);
  json::Value req = json::Value::array();
  for (const char* k : {"phrase", "need", "thing", "negated"}) req.push(k);
  json::Value v = json::Value::object();
  v.set("type", "object");
  v.set("properties", props);
  v.set("required", req);
  v.set("additionalProperties", false);
  return v.dump();
}

std::string understand_instructions() {
  return "You turn one sentence that a person said to a robot named Tifa into her own words. "
         "phrase: the one of her phrases that means the same as the sentence, or none. "
         "need: when the person wants something (to sit, to wash their hands, a drink), the one of her needs that it is, or none. "
         "thing: the thing the sentence is about, in a few words, or an empty string. "
         "negated: true when they tell her not to do something. "
         "Choose only from the lists. When unsure, choose none.";
}

Context understand_context(const std::string& sentence, const std::vector<std::string>& phrases, const std::vector<std::string>& needs) {
  Context c;
  c.schema = understand_schema(phrases, needs);
  c.instructions = understand_instructions();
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
  m.need = pick(v["need"].as_string(), needs);
  m.thing = v["thing"].as_string();
  if (m.thing.size() > 40) m.thing.resize(40);
  m.negated = v["negated"].as_bool();
  return true;
}

}  // namespace advisor
}  // namespace tifa
