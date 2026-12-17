// tifa_ears (iteration 12): requests from the body, and the serving loop.
#include "server.h"

#include "tifa/json_min.h"

namespace tifa {
namespace ears {

std::string heard_reply(const std::vector<Phrase>& phrases, const std::vector<Noise>& noises, double fed) {
  json::Value reply = json::Value::object();
  json::Value heard = json::Value::array();
  for (const auto& p : phrases) {
    json::Value jp = json::Value::object();
    jp.set("word", p.text).set("conf", p.conf).set("t", p.end);
    if (!p.check.empty()) jp.set("check", p.check);
    // The calibration table (iteration 15): conf is the chance the phrase
    // is right, raw what the two recognizers agreed, when a table changed it.
    if (p.raw_conf != p.conf) jp.set("raw", p.raw_conf);
    // Who spoke (iteration 15): with a stereo pair, the angle off straight
    // ahead the voice came from, + to her left, front and back alike.
    if (p.has_bearing) jp.set("bearing", p.bearing).set("relative", true).set("front_back", true);
    heard.push(jp);
  }
  // Noises (iteration 13): sounds from nowhere she can tell, with how loud.
  json::Value sounds = json::Value::array();
  for (const auto& nz : noises) {
    json::Value js = json::Value::object();
    js.set("placed", false).set("kind", "noise").set("level", nz.level).set("t", nz.at);
    // With a stereo pair (iteration 14): the angle off straight ahead, to
    // her left +, front and back alike.
    if (nz.has_bearing) js.set("bearing", nz.bearing).set("relative", true).set("front_back", true);
    sounds.push(js);
  }
  reply.set("heard", heard).set("sounds", sounds).set("fed", fed);
  return reply.dump();
}

std::string answer(Ears& ears, const std::string& line, const std::function<Status()>& status) {
  json::Value v;
  std::string perr;
  json::Value reply = json::Value::object();
  if (!json::Value::parse(line, v, perr) || !v.is_object()) {
    reply.set("error", "bad json: " + perr);
    return reply.dump();
  }
  const std::string cmd = v["cmd"].as_string();
  if (cmd == "heard") {
    // In this order, as ever: the phrases, then the noises a phrase has not
    // claimed, then how much sound has been heard.
    const std::vector<Phrase> phrases = ears.take_heard();
    const std::vector<Noise> noises = ears.take_noises();
    return heard_reply(phrases, noises, ears.seconds_fed());
  } else if (cmd == "status") {
    const Status st = status();
    reply.set("ok", true)
        .set("source", st.source)
        .set("model", st.model)
        .set("phrases", ears.phrases_heard())
        .set("noises", ears.noises_heard())
        .set("level", ears.level())
        .set("background", ears.background())
        .set("fed", ears.seconds_fed())
        .set("last", ears.last_text())
        .set("calibrated", ears.calibrated())
        .set("sound_over", st.sound_over);
  } else if (cmd == "say") {
    const std::string word = v["word"].as_string();
    if (word.empty()) {
      reply.set("error", "say needs a word");
    } else {
      ears.say(word, static_cast<float>(v["conf"].as_number(1.0)));
      reply.set("ok", true);
    }
  } else if (cmd == "grammar") {
    json::Value g = json::Value::array();
    for (const auto& p : grammar_phrases()) g.push(p);
    reply.set("grammar", g);
  } else if (cmd == "ping") {
    reply.set("ok", true);
  } else {
    reply.set("error", "unknown command: " + cmd);
  }
  return reply.dump();
}

std::int64_t serve(net::sock_t s, Ears& ears, const std::function<Status()>& status) {
  net::Conn conn(s);
  std::string line;
  std::int64_t answered = 0;
  while (conn.read_line(line)) {
    if (line.empty()) continue;
    if (!conn.send_all(answer(ears, line, status) + "\n")) break;
    answered++;
  }
  return answered;
}

}  // namespace ears
}  // namespace tifa
