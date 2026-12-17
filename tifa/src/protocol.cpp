#include "tifa/protocol.h"
#include "tifa/web.h"

#include <algorithm>
#include <cmath>

namespace tifa {

namespace {

json::Value quality_to_json(const Quality& q) {
  json::Value jq = json::Value::object();
  jq.set("key", q.key);
  if (q.numeric) jq.set("num", q.num);
  else jq.set("tag", q.tag);
  jq.set("conf", q.confidence);
  return jq;
}

bool quality_from_json(const json::Value& jq, Quality& q, std::string& err) {
  if (!jq.has("key")) {
    err = "quality without key";
    return false;
  }
  q = Quality{};
  q.key = jq["key"].as_string();
  q.confidence = static_cast<float>(jq["conf"].as_number(1.0));
  if (jq.has("num")) {
    q.numeric = true;
    q.num = static_cast<float>(jq["num"].as_number());
  } else {
    q.tag = jq["tag"].as_string();
  }
  return true;
}

}  // namespace

json::Value read_item_to_json(const ReadItem& r) {
  json::Value v = json::Value::object();
  v.set("site", r.site);
  json::Value about = json::Value::array();
  for (const auto& q : r.about) about.push(quality_to_json(q));
  v.set("about", about);
  v.set("says", r.says);
  v.set("text", r.text);
  if (!r.picture.empty()) v.set("picture", r.picture);  // a study's page (Quest 16)
  if (!r.asked.empty()) v.set("asked", r.asked);      // her advisor's card (Quest 19)
  if (!r.kind.empty()) v.set("kind", r.kind);
  if (!r.claims.empty()) {
    json::Value claims = json::Value::array();
    for (const auto& q : r.claims) claims.push(quality_to_json(q));
    v.set("claims", claims);
  }
  return v;
}

bool read_item_from_json(const json::Value& v, ReadItem& out, std::string& err) {
  if (!v.is_object()) {
    err = "a page must be an object";
    return false;
  }
  out = ReadItem{};
  out.site = v["site"].as_string();
  if (out.site.empty()) out.site = "an unnamed site";
  for (const auto& jq : v["about"].items()) {
    Quality q;
    if (!quality_from_json(jq, q, err)) return false;
    out.about.push_back(q);
  }
  out.says = v["says"].as_string();
  out.text = v["text"].as_string();
  out.picture = v["picture"].as_string();  // a study's page (Quest 16)
  out.asked = v["asked"].as_string();      // her advisor's card (Quest 19)
  out.kind = v["kind"].as_string();
  for (const auto& jq : v["claims"].items()) {
    Quality q;
    if (!quality_from_json(jq, q, err)) return false;
    out.claims.push_back(q);
  }
  return true;
}

Act act_from_name(const std::string& name) {
  for (int i = 0; i < static_cast<int>(Act::COUNT); ++i)
    if (name == act_name(static_cast<Act>(i))) return static_cast<Act>(i);
  return Act::Wait;
}

json::Value observation_to_json(const Observation& obs) {
  json::Value v = json::Value::object();
  v.set("t", static_cast<double>(obs.t));
  v.set("place", obs.place_known ? obs.place : -1);  // -1: the body cannot tell (iteration 14)
  v.set("x", obs.x);
  v.set("y", obs.y);
  if (obs.floor != 0) v.set("floor", obs.floor);  // Quest 4 (floors)
  if (obs.home_route >= 0.f) v.set("home_route", obs.home_route);
  if (obs.extent.known) {
    json::Value ex = json::Value::object();
    ex.set("xmin", obs.extent.xmin).set("xmax", obs.extent.xmax).set("ymin", obs.extent.ymin).set("ymax", obs.extent.ymax);
    v.set("extent", ex);
  }
  if (obs.view.known) {
    // Which way the eyes face and how wide they see (iteration 10).
    json::Value vw = json::Value::object();
    vw.set("x", obs.view.dx).set("y", obs.view.dy).set("fov", obs.view.fov);
    if (obs.view.closest > 0.f) vw.set("near", obs.view.closest);
    v.set("view", vw);
  }
  json::Value sightings = json::Value::array();
  for (const auto& s : obs.sightings) {
    json::Value js = json::Value::object();
    js.set("x", s.x);
    js.set("y", s.y);
    json::Value qs = json::Value::array();
    for (const auto& q : s.qualities) qs.push(quality_to_json(q));
    js.set("qualities", qs);
    if (s.has_velocity) js.set("v", json::Value::array().push(s.vx).push(s.vy));  // iteration 11
    if (s.has_facing) js.set("facing", json::Value::array().push(s.fx).push(s.fy));  // iteration 14
    if (s.track >= 0) js.set("track", s.track);  // the eyes' track id (iteration 15)
    if (s.cut) js.set("cut", true);               // only part of it in view (iteration 15)
    if (s.nearest >= 0.f) js.set("nearest", s.nearest);  // how far its nearest surface is from her (Quest 13)
    if (!s.picture.empty()) js.set("picture", s.picture);  // a picture of it the eyes kept (Quest 16)
    sightings.push(js);
  }
  v.set("sightings", sightings);
  json::Value heard = json::Value::array();
  for (const auto& h : obs.heard) {
    json::Value jh = json::Value::object();
    jh.set("x", h.x);
    jh.set("y", h.y);
    jh.set("word", h.word);
    if (h.conf < 1.f) jh.set("conf", h.conf);  // how sure the ears are (iteration 12); absent: sure
    // Quest 29: what a small language model made of the sentence (each only when there is one).
    if (!h.said.empty()) jh.set("said", h.said);
    if (!h.need.empty()) jh.set("need", h.need);
    if (!h.thing.empty()) jh.set("thing", h.thing);
    if (h.negated) jh.set("negated", true);
    if (h.late) jh.set("late", true);  // q45c: the meaning of a word that went before
    heard.push(jh);
  }
  v.set("heard", heard);
  json::Value body = json::Value::object();
  body.set("battery", obs.body.battery);
  body.set("docked", obs.body.docked);
  body.set("pain", obs.body.pain);
  body.set("contact", obs.body.contact);
  body.set("collision", obs.body.collision);
  body.set("pushed", obs.body.pushed);
  body.set("fell", obs.body.fell);
  body.set("stop", obs.body.stop);
  if (obs.body.reach > 0.f) body.set("reach", obs.body.reach);  // a body with bulk says how far its hand reaches (Tifa on the Quest)
  if (obs.body.limbs.known) {
    // What her body feels of itself (Quest 13).
    const Limbs& l = obs.body.limbs;
    json::Value jl = json::Value::object();
    jl.set("hand", json::Value::array().push(l.hand_x).push(l.hand_y));
    jl.set("out", l.hand_out);
    jl.set("arm", l.arm);
    jl.set("lean", l.lean);
    jl.set("lean_reach", l.lean_reach);
    jl.set("balance", l.balance);
    jl.set("effort", l.effort);
    if (l.holding) jl.set("holding", true);
    if (l.can_hold) jl.set("can_hold", true);  // Quest 22: a hand that holds
    if (!l.faults.empty()) {
      json::Value jf = json::Value::array();
      for (const auto& f : l.faults) jf.push(f);
      jl.set("faults", jf);
    }
    body.set("limbs", jl);
  }
  if (obs.body.felt.known) {
    // What her hand felt of the thing it met (Quest 14).
    const Felt& f = obs.body.felt;
    json::Value jf = json::Value::object();
    jf.set("contact", f.contact);
    jf.set("force", f.force);
    jf.set("gave", f.gave);
    if (f.back > 0.f) jf.set("back", f.back);
    if (f.went_on) jf.set("went_on", true);
    // Quest 22: her last grasp, and what is in her hand.
    if (f.grasped) jf.set("grasped", true);
    if (f.held) jf.set("held", true);
    if (f.slipped) jf.set("slipped", true);
    if (f.too_big) jf.set("too_big", true);
    if (f.stuck) jf.set("stuck", true);
    if (f.lift >= 0.f) jf.set("lift", f.lift);
    if (!f.qualities.empty()) {
      json::Value jq = json::Value::array();
      for (const auto& q : f.qualities) jq.push(quality_to_json(q));
      jf.set("qualities", jq);
    }
    body.set("felt", jf);
  }
  if (obs.body.way_blocked) {  // Quest 22: where the body's way is blocked (a shut door)
    json::Value wb = json::Value::object();
    wb.set("x", obs.body.way_x).set("y", obs.body.way_y);
    body.set("way_blocked", wb);
  }
  v.set("body", body);
  if (obs.light < 1.f) v.set("light", obs.light);  // Quest 22: dark where she stands
  if (obs.web) v.set("web", true);
  if (obs.reader) v.set("reader", true);  // a reader for her pictures (Quest 16)
  if (obs.reader_on) v.set("reader_on", true);
  if (obs.advisor) v.set("advisor", true);  // a language model to ask (Quest 19)
  if (obs.advisor_on) v.set("advisor_on", true);
  if (obs.advisor_sees) v.set("advisor_sees", true);  // 19 November: her advisor takes her picture with her question
  if (obs.advisor && obs.advisor_lane > 0) v.set("advisor_lane", obs.advisor_lane);  // Quest 23: her advisor's slow lane, and how many questions it holds
  if (obs.speaking) v.set("speaking", true);                                          // 24 November: her voice is busy
  if (obs.matcher) v.set("matcher", true);            // and her eyes have a matcher for her names
  if (obs.wiki) v.set("wiki", true);                  // 21 November: Wikipedia can be asked now, for her sleep
  if (!obs.read.empty()) {
    json::Value read = json::Value::array();
    for (const auto& r : obs.read) read.push(read_item_to_json(r));
    v.set("read", read);
  }
  v.set("world", obs.world);
  if (!obs.drops.empty()) {
    // Drops the body's map knows (iteration 11).
    json::Value drops = json::Value::array();
    for (const auto& a : obs.drops) drops.push(json::Value::array().push(a.x0).push(a.y0).push(a.x1).push(a.y1));
    v.set("drops", drops);
  }
  if (obs.scan.known()) {
    // How far the eyes see each way (iteration 16): the nearest surface per
    // bearing, left to right across fov degrees about (x, y).
    json::Value sc = json::Value::object();
    sc.set("x", obs.scan.dx).set("y", obs.scan.dy).set("fov", obs.scan.fov);
    json::Value depth = json::Value::array();
    for (float d : obs.scan.depth) depth.push(d);
    sc.set("depth", depth);
    v.set("scan", sc);
  }
  if (!obs.corners.empty()) {  // the room's corners in view (iteration 16)
    json::Value cs = json::Value::array();
    for (const auto& c : obs.corners) {
      json::Value jc = json::Value::object();
      jc.set("x", c.x).set("y", c.y);
      if (c.confidence < 1.f) jc.set("confidence", c.confidence);
      if (c.convex) jc.set("convex", true);  // Quest 4
      cs.push(jc);
    }
    v.set("corners", cs);
  }
  if (!obs.doorways.empty()) {  // the openings in view (iteration 16): [x0, y0, x1, y1]
    json::Value ds = json::Value::array();
    for (const auto& d : obs.doorways) ds.push(json::Value::array().push(d.x0).push(d.y0).push(d.x1).push(d.y1));
    v.set("doorways", ds);
  }
  if (!obs.walls.empty()) {  // the stretches of wall in view, standing on the floor (Quest 8)
    json::Value ws = json::Value::array();
    for (const auto& w : obs.walls) {
      json::Value jw = json::Value::object();
      jw.set("x0", w.x0).set("y0", w.y0).set("x1", w.x1).set("y1", w.y1);
      jw.set("end0", wall_end_name(w.end0)).set("end1", wall_end_name(w.end1));
      ws.push(jw);
    }
    v.set("walls", ws);
  }
  if (!obs.sounds.empty()) {
    // Noises heard this tick (iteration 13).
    json::Value sounds = json::Value::array();
    for (const auto& sd : obs.sounds) {
      json::Value js = json::Value::object();
      js.set("kind", sd.kind).set("level", sd.level);
      if (sd.placed) js.set("x", sd.x).set("y", sd.y);
      else js.set("placed", false);
      if (!sd.placed && sd.has_bearing) {  // a direction only (iteration 14)
        js.set("bearing", sd.bearing);
        if (sd.relative) js.set("relative", true);
        if (sd.front_back) js.set("front_back", true);
      }
      sounds.push(js);
    }
    v.set("sounds", sounds);
  }
  return v;
}

bool observation_from_json(const json::Value& v, Observation& out, std::string& err) {
  if (!v.is_object()) {
    err = "observation must be an object";
    return false;
  }
  out = Observation{};
  out.t = static_cast<Tick>(v["t"].as_number());
  out.place = static_cast<PlaceId>(v["place"].as_number());
  if (out.place < 0) {  // the body cannot tell which place she is in (iteration 14)
    out.place = 0;
    out.place_known = false;
  }
  out.x = static_cast<float>(v["x"].as_number());
  out.y = static_cast<float>(v["y"].as_number());
  out.floor = static_cast<int>(v["floor"].as_number(0.0));  // Quest 4 (floors)
  out.home_route = static_cast<float>(v["home_route"].as_number(-1.0));
  if (v.has("extent")) {
    out.extent.known = true;
    out.extent.xmin = static_cast<float>(v["extent"]["xmin"].as_number());
    out.extent.xmax = static_cast<float>(v["extent"]["xmax"].as_number());
    out.extent.ymin = static_cast<float>(v["extent"]["ymin"].as_number());
    out.extent.ymax = static_cast<float>(v["extent"]["ymax"].as_number());
  }
  if (v["view"].is_object()) {
    out.view.known = true;
    out.view.dx = static_cast<float>(v["view"]["x"].as_number(1.0));
    out.view.dy = static_cast<float>(v["view"]["y"].as_number());
    out.view.fov = static_cast<float>(v["view"]["fov"].as_number(360.0));
    out.view.closest = static_cast<float>(v["view"]["near"].as_number(0.0));
  }
  for (const auto& js : v["sightings"].items()) {
    Sighting s;
    s.x = static_cast<float>(js["x"].as_number());
    s.y = static_cast<float>(js["y"].as_number());
    for (const auto& jq : js["qualities"].items()) {
      Quality q;
      if (!quality_from_json(jq, q, err)) return false;
      s.qualities.push_back(q);
    }
    // How fast it is moving, units a tick, when the eyes' tracker knows (iteration 11).
    if (js["v"].is_array() && js["v"].items().size() >= 2) {
      s.has_velocity = true;
      s.vx = static_cast<float>(js["v"][0].as_number());
      s.vy = static_cast<float>(js["v"][1].as_number());
    }
    // Which way a person faces (iteration 14): a direction on the floor.
    if (js.has("facing")) {
      const auto& jf = js["facing"];
      if (!jf.is_array() || jf.items().size() < 2 || !jf[0].is_number() || !jf[1].is_number()) {
        err = "a sighting's facing is a direction on the floor: [x, y]";
        return false;
      }
      const float fx = static_cast<float>(jf[0].as_number()), fy = static_cast<float>(jf[1].as_number());
      const float len = std::sqrt(fx * fx + fy * fy);
      if (len > 1e-6f) {
        s.has_facing = true;
        s.fx = fx / len;
        s.fy = fy / len;
      }
    }
    // The eyes' track id (iteration 15): a whole number, 0 or more.
    if (js.has("track")) {
      if (!js["track"].is_number() || js["track"].as_number() < 0.0) {
        err = "a sighting's track is the eyes' id for it: a whole number, 0 or more";
        return false;
      }
      s.track = static_cast<int>(js["track"].as_number());
    }
    s.cut = js["cut"].as_bool();  // only part of it in view (iteration 15)
    s.picture = js["picture"].as_string();  // a picture of it the eyes kept (Quest 16)
    // How far its nearest surface is from her (Quest 13): absent, not said.
    if (js.has("nearest")) {
      if (!js["nearest"].is_number() || js["nearest"].as_number() < 0.0) {
        err = "a sighting's nearest is how far its nearest surface is from her: a number, 0 or more";
        return false;
      }
      s.nearest = static_cast<float>(js["nearest"].as_number());
    }
    out.sightings.push_back(s);
  }
  for (const auto& jh : v["heard"].items()) {
    Heard h;
    h.x = static_cast<float>(jh["x"].as_number());
    h.y = static_cast<float>(jh["y"].as_number());
    h.word = jh["word"].as_string();
    // How sure the ears are of it (iteration 12): absent, a typed word, is sure.
    if (jh.has("conf")) {
      if (!jh["conf"].is_number()) {
        err = "a heard word's conf is a number from 0 to 1";
        return false;
      }
      h.conf = clamp01(static_cast<float>(jh["conf"].as_number()));
    }
    h.said = jh["said"].as_string();  // Quest 29 (absent: empty, as before)
    h.need = jh["need"].as_string();
    h.thing = jh["thing"].as_string();
    h.negated = jh["negated"].as_bool();
    h.late = jh["late"].as_bool();  // q45c (absent: a word, as before)
    out.heard.push_back(h);
  }
  const auto& body = v["body"];
  out.body.battery = static_cast<float>(body["battery"].as_number(100.0));
  out.body.docked = body["docked"].as_bool();
  out.body.pain = static_cast<float>(body["pain"].as_number());
  out.body.contact = body["contact"].as_bool();
  out.body.collision = body["collision"].as_bool();
  out.body.pushed = body["pushed"].as_bool();
  out.body.fell = body["fell"].as_bool();
  out.body.stop = body["stop"].as_bool();
  out.body.reach = body.has("reach") ? static_cast<float>(body["reach"].as_number()) : 0.f;
  if (body["way_blocked"].is_object()) {  // Quest 22
    out.body.way_blocked = true;
    out.body.way_x = static_cast<float>(body["way_blocked"]["x"].as_number());
    out.body.way_y = static_cast<float>(body["way_blocked"]["y"].as_number());
  }
  out.light = v.has("light") ? clamp01(static_cast<float>(v["light"].as_number(1.0))) : 1.f;
  // What her body feels of itself (Quest 13): absent, a body that does not say.
  if (body.has("limbs")) {
    const auto& jl = body["limbs"];
    if (!jl.is_object()) {
      err = "the body's limbs is an object: hand, out, arm, lean, lean_reach, balance, effort, holding, faults";
      return false;
    }
    Limbs& l = out.body.limbs;
    l.known = true;
    if (jl.has("hand")) {
      const auto& jh = jl["hand"];
      if (!jh.is_array() || jh.items().size() < 2 || !jh[0].is_number() || !jh[1].is_number()) {
        err = "the limbs' hand is where her hand is on the floor: [x, y]";
        return false;
      }
      l.hand_x = static_cast<float>(jh[0].as_number());
      l.hand_y = static_cast<float>(jh[1].as_number());
    } else {
      l.hand_x = out.x;
      l.hand_y = out.y;
    }
    l.hand_out = std::max(0.f, static_cast<float>(jl["out"].as_number(0.0)));
    l.arm = clamp01(static_cast<float>(jl["arm"].as_number(0.0)));
    l.lean = clamp01(static_cast<float>(jl["lean"].as_number(0.0)));
    l.lean_reach = std::max(0.f, static_cast<float>(jl["lean_reach"].as_number(0.0)));
    l.balance = clamp01(static_cast<float>(jl["balance"].as_number(1.0)));
    l.effort = clamp01(static_cast<float>(jl["effort"].as_number(0.0)));
    l.holding = jl["holding"].as_bool();
    l.can_hold = jl["can_hold"].as_bool();  // Quest 22
    if (jl.has("faults")) {
      if (!jl["faults"].is_array()) {
        err = "the limbs' faults is a list of what does not answer: [\"arm\"]";
        return false;
      }
      for (const auto& jf : jl["faults"].items())
        if (jf.is_string() && !jf.as_string().empty()) l.faults.push_back(jf.as_string());
    }
  }
  // What her hand felt of the thing it met (Quest 14): absent, a hand that
  // does not feel.
  if (body.has("felt")) {
    const auto& jf = body["felt"];
    if (!jf.is_object()) {
      err = "the body's felt is an object: contact, force, gave, back, went_on, qualities";
      return false;
    }
    Felt& f = out.body.felt;
    f.known = true;
    f.contact = jf["contact"].as_bool();
    f.force = clamp01(static_cast<float>(jf["force"].as_number(0.0)));
    f.gave = std::max(0.f, static_cast<float>(jf["gave"].as_number(0.0)));
    f.back = std::max(0.f, static_cast<float>(jf["back"].as_number(0.0)));
    f.went_on = jf["went_on"].as_bool();
    f.grasped = jf["grasped"].as_bool();  // Quest 22
    f.held = jf["held"].as_bool();
    f.slipped = jf["slipped"].as_bool();
    f.too_big = jf["too_big"].as_bool();
    f.stuck = jf["stuck"].as_bool();
    f.lift = static_cast<float>(jf["lift"].as_number(-1.0));
    if (jf.has("qualities")) {
      if (!jf["qualities"].is_array()) {
        err = "the felt qualities are a list: [{\"key\": \"weight\", \"num\": 0.3, \"conf\": 0.8}]";
        return false;
      }
      for (const auto& jq : jf["qualities"].items()) {
        Quality q;
        if (!quality_from_json(jq, q, err)) return false;
        f.qualities.push_back(q);
      }
    }
  }
  // Iteration 8: whether she can look things up, what her last look-up found,
  // and which world this is (an observation that does not say is a sim).
  out.web = v["web"].as_bool();
  out.reader = v["reader"].as_bool();  // Quest 16
  out.reader_on = out.reader && v["reader_on"].as_bool();
  out.advisor = v["advisor"].as_bool();  // Quest 19
  out.advisor_on = out.advisor && v["advisor_on"].as_bool();
  out.advisor_sees = out.advisor && v["advisor_sees"].as_bool();  // 19 November
  // Quest 23: her advisor's slow lane (a count of questions; anything else, or less than one: none).
  out.advisor_lane = out.advisor && v.has("advisor_lane") ? std::max(0, std::min(64, static_cast<int>(v["advisor_lane"].as_number(0.0)))) : 0;
  out.speaking = v["speaking"].as_bool();  // 24 November
  out.matcher = v["matcher"].as_bool();
  out.wiki = v["wiki"].as_bool();  // 21 November
  // What her eyes' matcher made of pictures of hers: {"picture": its handle,
  // "kind": the name it looks most like, "sure": its share of the vote, 0 to
  // 1}. Each becomes a look among what she read. A name she does not know is
  // no name (the look says only that her eyes could not tell).
  for (const auto& jl : v["looks"].items()) {
    const std::string handle = jl["picture"].as_string();
    if (handle.empty()) continue;
    std::string kind = jl["kind"].as_string();
    if (kind_fact(kind) == nullptr) kind.clear();
    out.read.push_back(eyes_look(kind, handle, static_cast<float>(jl["sure"].as_number(0.0))));
  }
  for (const auto& jr : v["read"].items()) {
    ReadItem r;
    if (!read_item_from_json(jr, r, err)) return false;
    out.read.push_back(r);
  }
  // Quest 19: her advisor's answers as the language model wrote them, each
  // for a question of hers: {"asked": its handle, "answer": the JSON object,
  // or that object as text}. Each becomes a card among what she read.
  for (const auto& ja : v["advice"].items()) {
    json::Value answer = ja["answer"];
    if (answer.is_string()) {
      const std::string text = answer.as_string();
      std::string why;
      if (!json::Value::parse(text, answer, why)) continue;  // not JSON: no card
    }
    ReadItem card;
    std::string why;
    if (!ja["asked"].as_string().empty() && card_from_answer(answer, ja["asked"].as_string(), card, why)) out.read.push_back(card);
    // 21 November: {"wiki": the name she looked up, "answer": Wikipedia's article as the model read it into her form, or
    // null when the body found no article}: a page from kWikiSite.
    else if (ja["asked"].as_string().empty() && !ja["wiki"].as_string().empty() && wiki_from_answer(answer, ja["wiki"].as_string(), card, why)) out.read.push_back(card);
  }
  if (v.has("world") && !v["world"].as_string().empty()) out.world = v["world"].as_string();
  for (const auto& jd : v["drops"].items()) {
    if (!jd.is_array() || jd.items().size() < 4) {
      err = "a drop is [x0, y0, x1, y1]";
      return false;
    }
    Area a;
    a.x0 = static_cast<float>((std::min)(jd[0].as_number(), jd[2].as_number()));
    a.x1 = static_cast<float>((std::max)(jd[0].as_number(), jd[2].as_number()));
    a.y0 = static_cast<float>((std::min)(jd[1].as_number(), jd[3].as_number()));
    a.y1 = static_cast<float>((std::max)(jd[1].as_number(), jd[3].as_number()));
    out.drops.push_back(a);
  }
  // The eyes' scan, the corners and the doorways (iteration 16).
  if (v["scan"].is_object()) {
    out.scan.dx = static_cast<float>(v["scan"]["x"].as_number(1.0));
    out.scan.dy = static_cast<float>(v["scan"]["y"].as_number());
    out.scan.fov = static_cast<float>(v["scan"]["fov"].as_number(360.0));
    for (const auto& jd : v["scan"]["depth"].items()) out.scan.depth.push_back(static_cast<float>(jd.as_number()));
  }
  for (const auto& jc : v["corners"].items()) {
    Corner c;
    c.x = static_cast<float>(jc["x"].as_number());
    c.y = static_cast<float>(jc["y"].as_number());
    c.confidence = static_cast<float>(jc["confidence"].as_number(1.0));
    c.convex = jc["convex"].as_bool();  // Quest 4: pointing at her
    out.corners.push_back(c);
  }
  for (const auto& jd : v["doorways"].items()) {
    if (!jd.is_array() || jd.items().size() < 4) {
      err = "a doorway is [x0, y0, x1, y1]";
      return false;
    }
    Doorway d;
    d.x0 = static_cast<float>(jd[0].as_number());
    d.y0 = static_cast<float>(jd[1].as_number());
    d.x1 = static_cast<float>(jd[2].as_number());
    d.y1 = static_cast<float>(jd[3].as_number());
    out.doorways.push_back(d);
  }
  // The stretches of wall in view, standing on the floor (Quest 8): each with
  // what ends it at each end; an end it does not name is the view's side.
  for (const auto& jw : v["walls"].items()) {
    if (!jw.is_object()) {
      err = "a wall is an object: {\"x0\", \"y0\", \"x1\", \"y1\", \"end0\", \"end1\"}";
      return false;
    }
    WallRun w;
    w.x0 = static_cast<float>(jw["x0"].as_number());
    w.y0 = static_cast<float>(jw["y0"].as_number());
    w.x1 = static_cast<float>(jw["x1"].as_number());
    w.y1 = static_cast<float>(jw["y1"].as_number());
    const std::string e0 = jw["end0"].as_string(), e1 = jw["end1"].as_string();
    if ((!e0.empty() && !wall_end_from_name(e0, w.end0)) || (!e1.empty() && !wall_end_from_name(e1, w.end1))) {
      err = "a wall's end is one of view, corner, opening, thing, free, behind";
      return false;
    }
    out.walls.push_back(w);
  }
  // Noises (iteration 13): a sound with a place, or one from nobody knows where.
  for (const auto& js : v["sounds"].items()) {
    if (!js.is_object()) {
      err = "a sound is an object: {\"x\", \"y\", \"kind\", \"level\"}, or {\"placed\": false, ...}";
      return false;
    }
    Sound sd;
    if (js.has("kind") && !js["kind"].as_string().empty()) sd.kind = js["kind"].as_string();
    if (js.has("level")) sd.level = clamp01(static_cast<float>(js["level"].as_number()));
    // A direction only (iteration 14): a stereo microphone or an array.
    if (js.has("bearing")) {
      if (!js["bearing"].is_number()) {
        err = "a sound's bearing is a number of degrees";
        return false;
      }
      sd.has_bearing = true;
      sd.bearing = static_cast<float>(js["bearing"].as_number());
      sd.relative = js["relative"].as_bool();
      sd.front_back = js["front_back"].as_bool();
    }
    const bool placed = js.has("x") && js.has("y") && js["x"].is_number() && js["y"].is_number() && !(js.has("placed") && !js["placed"].as_bool(true));
    sd.placed = placed;
    if (placed) {
      sd.x = static_cast<float>(js["x"].as_number());
      sd.y = static_cast<float>(js["y"].as_number());
    } else if (!js.has("placed") && !sd.has_bearing) {
      err = "a sound needs x and y, a bearing, or \"placed\": false";
      return false;
    }
    if (placed) sd.has_bearing = false;  // a place says more than a direction
    out.sounds.push_back(sd);
  }
  return true;
}

json::Value intent_to_json(const Intent& intent) {
  json::Value v = json::Value::object();
  v.set("act", act_name(intent.act));
  v.set("target", intent.target);
  v.set("tx", intent.tx);
  v.set("ty", intent.ty);
  v.set("stop_at", intent.stop_at);
  v.set("text", intent.text);
  if (intent.asks_about) {
    json::Value about = json::Value::object();
    about.set("x", intent.ax).set("y", intent.ay);
    v.set("ask_about", about);
  }
  if (intent.looks) {
    // Where to look next (iteration 10): the body turns its head there.
    json::Value look = json::Value::object();
    look.set("x", intent.look_x).set("y", intent.look_y).set("target", intent.look_at);
    v.set("look", look);
  }
  if (intent.act == Act::MoveAside || intent.act == Act::Place) {
    // Where to set the thing down (iteration 11; Quest 22: what is in her hand).
    json::Value put = json::Value::object();
    put.set("x", intent.put_x).set("y", intent.put_y);
    v.set("put", put);
  }
  if (intent.loud) v.set("loud", true);  // called out (iteration 12): say it louder
  if (intent.warns) {
    // A word said as she steps in (iteration 15, the ladder): for the person here.
    json::Value w = json::Value::object();
    w.set("x", intent.wx).set("y", intent.wy);
    v.set("warn", w);
  }
  if (intent.home) v.set("home", true);  // the body's own way to its charger (iteration 15.1)
  if (intent.climb != 0) v.set("climb", intent.climb);  // up or down the stairs (Quest 4, floors)
  if (intent.lean > 0.f) v.set("lean", intent.lean);    // lean in to touch (Quest 13)
  if (intent.press > 0.f) v.set("press", intent.press);  // how hard a push may press (Quest 14)
  if (intent.picture) v.set("picture", true);            // a wish for a picture of what she looks at (Quest 16)
  if (!intent.ask.empty()) {
    // A question for her advisor (Quest 19): its handle, the thing it is
    // about, and the question in her own words, steadiest first.
    json::Value a = json::Value::object();
    a.set("id", intent.ask).set("x", intent.ask_x).set("y", intent.ask_y);
    if (!intent.ask_kind.empty()) a.set("kind", intent.ask_kind);
    if (!intent.ask_picture.empty()) a.set("picture", intent.ask_picture);
    a.set("area", intent.ask_area).set("working", intent.ask_working).set("focus", intent.ask_focus).set("question", intent.ask_question);
    v.set("ask", a);
  }
  if (!intent.wiki.empty()) v.set("wiki", intent.wiki);  // 21 November: a name to look up on Wikipedia, in her sleep
  return v;
}

bool intent_from_json(const json::Value& v, Intent& out, std::string& err) {
  if (!v.is_object()) {
    err = "intent must be an object";
    return false;
  }
  out = Intent{};
  out.act = act_from_name(v["act"].as_string());
  out.target = static_cast<EntityId>(v["target"].as_number(-1));
  out.tx = static_cast<float>(v["tx"].as_number());
  out.ty = static_cast<float>(v["ty"].as_number());
  out.stop_at = static_cast<float>(v["stop_at"].as_number());
  out.text = v["text"].as_string();
  if (v.has("ask_about")) {
    out.asks_about = true;
    out.ax = static_cast<float>(v["ask_about"]["x"].as_number());
    out.ay = static_cast<float>(v["ask_about"]["y"].as_number());
  }
  if (v["look"].is_object()) {
    out.looks = true;
    out.look_x = static_cast<float>(v["look"]["x"].as_number());
    out.look_y = static_cast<float>(v["look"]["y"].as_number());
    out.look_at = static_cast<EntityId>(v["look"]["target"].as_number(-1));
  }
  if (v["put"].is_object()) {
    out.put_x = static_cast<float>(v["put"]["x"].as_number());
    out.put_y = static_cast<float>(v["put"]["y"].as_number());
  }
  out.loud = v["loud"].as_bool();
  if (v["warn"].is_object()) {
    out.warns = true;
    out.wx = static_cast<float>(v["warn"]["x"].as_number());
    out.wy = static_cast<float>(v["warn"]["y"].as_number());
  }
  out.home = v["home"].as_bool();
  out.climb = static_cast<int>(v["climb"].as_number(0.0));
  out.lean = clamp01(static_cast<float>(v["lean"].as_number(0.0)));
  out.press = clamp01(static_cast<float>(v["press"].as_number(0.0)));
  out.picture = v["picture"].as_bool();
  if (v["ask"].is_object()) {  // Quest 19
    const json::Value& a = v["ask"];
    out.ask = a["id"].as_string();
    out.ask_x = static_cast<float>(a["x"].as_number());
    out.ask_y = static_cast<float>(a["y"].as_number());
    out.ask_kind = a["kind"].as_string();
    out.ask_picture = a["picture"].as_string();
    out.ask_area = a["area"].as_string();
    out.ask_working = a["working"].as_string();
    out.ask_focus = a["focus"].as_string();
    out.ask_question = a["question"].as_string();
  }
  out.wiki = v["wiki"].as_string();  // 21 November
  return true;
}

json::Value feelings_to_json(const Feelings& f) {
  json::Value v = json::Value::object();
  for (int e = 0; e < kEmotionCount; ++e) v.set(emotion_name(e), std::round(f.level(e) * 1000.f) / 1000.f);
  return v;
}

json::Value mood_to_json(const Feelings& f) {
  json::Value v = json::Value::object();
  for (int e = 0; e < kEmotionCount; ++e) v.set(emotion_name(e), std::round(f.mood[e] * 1000.f) / 1000.f);
  return v;
}

}  // namespace tifa
