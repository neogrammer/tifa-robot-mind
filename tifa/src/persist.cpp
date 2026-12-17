// Saving and loading. The whole mind goes to one JSON file, written safely:
// to a temporary file first, then renamed over the old one, so a power cut
// in the middle of a save leaves the previous save intact.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "tifa/memory.h"
#include "tifa/mind.h"
#include "tifa/protocol.h"

namespace tifa {

namespace {

json::Value floats(const float* v, int n) {
  json::Value a = json::Value::array();
  for (int i = 0; i < n; ++i) a.push(v[i]);
  return a;
}

void read_floats(const json::Value& a, float* v, int n) {
  for (int i = 0; i < n; ++i) v[i] = static_cast<float>(a[static_cast<size_t>(i)].as_number());
}

json::Value qset_json(const QualitySet& q) {
  json::Value a = json::Value::array();
  for (QualityId id : q) a.push(id);
  return a;
}

QualitySet qset_from(const json::Value& a) {
  QualitySet q;
  for (const auto& v : a.items()) q.push_back(static_cast<QualityId>(v.as_number()));
  return q;
}

}  // namespace

// ---------------------------------------------------------------- memory

// A record's body (Quest 6): written in the store's floor files, and, for a
// record in RAM, its fields in the main file as they always were.
json::Value Memory::body_json(const EntityBody& b) {
  json::Value j = json::Value::object();
  json::Value qc = json::Value::array();
  for (const auto& kv : b.qualities) qc.push(json::Value::array().push(kv.first).push(kv.second));
  j.set("qualities", qc);
  j.set("state", b.current_state);
  json::Value benign = json::Value::object();
  for (const auto& kv : b.benign_states) benign.set(kv.first, kv.second);
  j.set("benign", benign);
  json::Value usual = json::Value::array();
  for (const auto& u : b.usual_states) usual.push(u);
  j.set("usual", usual);
  if (!b.differs_on.empty()) j.set("differs_on", b.differs_on);
  const TrustRecord& t = b.trust;
  json::Value tr = json::Value::object();
  tr.set("asked", t.asked).set("forced", t.forced).set("truths", t.truths).set("falsehoods", t.falsehoods);
  tr.set("kept", t.promises_kept).set("broken", t.promises_broken).set("helped_me", t.helped_me);
  tr.set("helped_others", t.helped_others).set("owned_up", t.owned_up).set("word_set_aside", t.word_set_aside);
  tr.set("moved_when_asked", t.moved_when_asked);
  if (t.owner) tr.set("owner", true);                  // iteration 14
  if (t.owner_claimed) tr.set("owner_claimed", true);
  json::Value kinds = json::Value::object();
  for (const auto& kv : t.kinds) kinds.set(kv.first, json::Value::array().push(kv.second.asked).push(kv.second.forced));
  tr.set("kinds", kinds);
  j.set("trust", tr);
  j.set("last_surprise", b.last_surprise);
  return j;
}

void Memory::body_from_json(const json::Value& je, EntityBody& b) {
  b = EntityBody();
  for (const auto& pair : je["qualities"].items())
    b.qualities[static_cast<QualityId>(pair[0].as_number())] = static_cast<int>(pair[1].as_number());
  b.current_state = je["state"].as_string();
  for (const auto& kv : je["benign"].fields()) b.benign_states[kv.first] = static_cast<int>(kv.second.as_number());
  for (const auto& u : je["usual"].items()) b.usual_states.insert(u.as_string());
  b.differs_on = je["differs_on"].as_string();
  const auto& tr = je["trust"];
  TrustRecord& t = b.trust;
  t.asked = static_cast<int>(tr["asked"].as_number());
  t.forced = static_cast<int>(tr["forced"].as_number());
  t.truths = static_cast<int>(tr["truths"].as_number());
  // Iteration 8 renamed "lies" to "falsehoods": a lie and a slip count alike.
  // A record from before then has no deeds after its last untruth on file,
  // so a person with one keeps their word set aside until their next deed.
  if (tr.has("falsehoods")) {
    t.falsehoods = static_cast<int>(tr["falsehoods"].as_number());
    t.word_set_aside = tr["word_set_aside"].as_bool();
  } else {
    t.falsehoods = static_cast<int>(tr["lies"].as_number());
    t.word_set_aside = t.falsehoods > 0;
  }
  t.helped_others = static_cast<int>(tr["helped_others"].as_number());
  t.moved_when_asked = static_cast<int>(tr["moved_when_asked"].as_number());
  t.owner = tr["owner"].as_bool();                  // iteration 14
  t.owner_claimed = tr["owner_claimed"].as_bool();
  t.owned_up = static_cast<int>(tr["owned_up"].as_number());
  t.promises_kept = static_cast<int>(tr["kept"].as_number());
  t.promises_broken = static_cast<int>(tr["broken"].as_number());
  t.helped_me = static_cast<int>(tr["helped_me"].as_number());
  for (const auto& kv : tr["kinds"].fields()) {
    Dealings d;
    d.asked = static_cast<int>(kv.second[0].as_number());
    d.forced = static_cast<int>(kv.second[1].as_number());
    t.kinds[kv.first] = d;
  }
  b.last_surprise = je["last_surprise"].as_string();
}

json::Value Memory::to_json() const {
  json::Value v = json::Value::object();
  if (moves_seen_only) v.set("still_things", true);  // Quest 28: her things' moves are what she saw (a memory without it is mended as it is taken up)
  json::Value quals = json::Value::array();
  for (const auto& r : qs.all()) {
    json::Value jr = json::Value::object();
    jr.set("key", r.key);
    if (r.numeric) jr.set("num", r.num);
    else jr.set("tag", r.tag);
    quals.push(jr);
  }
  v.set("qualities", quals);

  json::Value ents = json::Value::array();
  for (const auto& e : entities) {
    json::Value je = json::Value::object();
    je.set("id", e.id).set("person", e.person);
    // The body's fields in the order they always had, so a record in RAM is
    // saved as before (Quest 6: a record whose body is in the store is saved
    // as its tag, the floor holding the body, and the tag's summary).
    const json::Value b = e.resident() ? body_json(e.body()) : json::Value();
    if (e.resident()) {
      je.set("qualities", b["qualities"]);
      je.set("state", b["state"]);
      je.set("benign", b["benign"]);
      je.set("usual", b["usual"]);
    } else {
      je.set("stored", e.stored_on);
      je.set("tag_stable", qset_json(e.tag_stable)).set("tag_summary", qset_json(e.tag_summary));
      if (e.tag_owner) je.set("tag_owner", true);
      if (e.tag_owner_claimed) je.set("tag_owner_claimed", true);
    }
    je.set("place", e.last_place).set("lx", e.lx).set("ly", e.ly).set("last_seen", static_cast<double>(e.last_seen));
    je.set("seen", e.seen).set("stay_put", e.stay_put).set("fear", e.specific_fear).set("liking", e.liking);
    if (e.close_looks > 0) je.set("close_looks", e.close_looks);  // iteration 15.1
    if (e.moves > 0) je.set("moves", e.moves);                     // Quest 7
    if (e.missed > 0) je.set("missed", e.missed);                  // Quest 28
    if (e.pushed > 0) {  // Quest 14: what her hand has learned of it
      je.set("pushed", e.pushed).set("did", e.did).set("heft", e.heft).set("heft_sure", e.heft_sure).set("pressed", e.pressed);
      if (e.heft_least) je.set("heft_least", true);
    }
    if (e.grasps > 0) {  // Quest 22: what her hand that holds has found of it
      je.set("grasps", e.grasps).set("held_n", e.held_n).set("slips", e.slips).set("lift", e.lift);
      if (e.too_heavy) je.set("too_heavy", true);
      if (e.too_big) je.set("too_big", true);
      if (e.stuck) je.set("stuck", true);
    }
    if (e.used > 0) je.set("used", e.used).set("does", e.does);  // Quest 22: what working it did
    if (!e.state_seen.empty()) je.set("state_seen", e.state_seen);
    if (!e.called.empty()) {  // Quest 16: what it is called, and where the name is from
      je.set("called", e.called).set("called_from", e.called_from).set("called_by", e.called_by);
      je.set("called_share", e.called_share).set("called_sites", e.called_sites);
      if (e.called_tried) je.set("called_tried", true);
      if (e.called_confirmed) je.set("called_confirmed", true);
      if (!e.thanked_as.empty()) je.set("thanked_as", e.thanked_as);  // q45f
    }
    if (!e.called_was.empty()) je.set("called_was", e.called_was);
    if (e.asked > 0 || e.carded || e.ask_due || e.like_of != kNoEntity || !e.advised_as.empty() || !e.looked_as.empty()) {  // Quest 19: what she asked her advisor of it
      if (e.asked > 0) je.set("ask_count", e.asked).set("ask_handle", e.asked_as).set("ask_at", static_cast<double>(e.asked_at)).set("ask_hand", e.asked_hand);
      if (e.carded) je.set("carded", true);
      if (e.ask_due) je.set("ask_due", true);
      if (e.like_of != kNoEntity) je.set("like_of", e.like_of);
      if (!e.advised_as.empty()) je.set("advised_as", e.advised_as);
      if (!e.looked_as.empty()) je.set("looked_as", e.looked_as);
    }
    if (e.hand_told) je.set("hand_told", true);          // 21 November: her hand told kinds apart on it
    if (e.advisor_wrong) je.set("advisor_wrong", true);  // and her advisor's word on it failed under her hand
    if (e.doubted) {                                     // a name that stood, and a source against it
      je.set("doubted", true);
      if (!e.doubt_rival.empty()) je.set("doubt_rival", e.doubt_rival);
      if (e.doubted_by != kNoEntity) je.set("doubted_by", e.doubted_by);  // q45h
    }
    if (e.same_as != kNoEntity) je.set("same_as", e.same_as);  // Quest 17: a copy, merged into that thing
    if (!e.picture.empty()) {  // Quest 16: the picture her eyes kept of it
      je.set("picture", e.picture).set("pictured", static_cast<double>(e.pictured)).set("studied", e.studied);
      if (e.study_due) je.set("study_due", true);
    }
    je.set("suspected", e.suspected).set("verified_not", e.verified_not).set("touched", e.touched).set("hurt_count", e.hurt_count);
    if (e.resident()) {
      if (b.has("differs_on")) je.set("differs_on", b["differs_on"]);
      je.set("trust", b["trust"]);
    }
    je.set("expected_right", e.expected_right).set("expected_wrong", e.expected_wrong);
    if (e.resident()) je.set("last_surprise", b["last_surprise"]);
    json::Value claims = json::Value::array();
    for (const auto& c : e.claims) claims.push(json::Value::array().push(c.person).push(c.safe).push(static_cast<double>(c.when)));
    je.set("claims", claims);
    json::Value warned = json::Value::array();
    for (EntityId w : e.warned) warned.push(w);
    je.set("warned", warned);
    ents.push(je);
  }
  v.set("entities", ents);

  json::Value exps = json::Value::array();
  for (const auto& e : experiences) {
    json::Value jx = json::Value::object();
    jx.set("q", qset_json(e.q)).set("entity", e.entity).set("act", act_name(e.act));
    jx.set("d_drive", floats(e.d_drive, kDriveCount)).set("d_fear", floats(e.d_fear, kFearCount));
    jx.set("d_pain", e.d_pain).set("reward", e.reward).set("intensity", e.intensity).set("count", e.count);
    jx.set("m2", e.m2).set("recalled", e.recalled).set("reliability", e.reliability);
    jx.set("first", static_cast<double>(e.first)).set("last", static_cast<double>(e.last)).set("place", e.place);
    jx.set("imagined", e.imagined);
    json::Value worlds = json::Value::object();
    for (const auto& w : e.worlds) worlds.set(w.first, w.second);
    jx.set("worlds", worlds);
    jx.set("tip", floats(e.tip, 4));
    if (e.did != 0) jx.set("did", e.did).set("heft", e.heft);  // Quest 14: what the act did to the thing
    exps.push(jx);
  }
  v.set("experiences", exps);

  json::Value qf = json::Value::array();
  for (const auto& kv : qfear)
    qf.push(json::Value::array().push(kv.first).push(kv.second.fear).push(kv.second.confirmations).push(kv.second.disconfirmations));
  v.set("qfear", qf);
  json::Value car = json::Value::array();
  for (const auto& kv : carriers) car.push(json::Value::array().push(kv.first).push(kv.second));
  v.set("carriers", car);

  json::Value pl = json::Value::object();
  for (const auto& kv : places) {
    json::Value list = json::Value::array();
    for (const auto& p : kv.second) {
      json::Value jp = json::Value::object();
      jp.set("id", p.id).set("x", p.x).set("y", p.y).set("last_seen", static_cast<double>(p.last_seen)).set("confirmed", p.confirmed);
      if (p.elsewhere) jp.set("elsewhere", true);
      list.push(jp);
    }
    pl.set(std::to_string(kv.first), list);
  }
  v.set("places", pl);
  if (!rooms.empty()) {  // rooms by their corners (iteration 16)
    json::Value rs = json::Value::array();
    for (const auto& r : rooms) {
      json::Value jr = json::Value::object();
      jr.set("place", r.place).set("x0", r.x0).set("y0", r.y0).set("x1", r.x1).set("y1", r.y1);
      jr.set("has_x0", r.has_x0).set("has_y0", r.has_y0).set("has_x1", r.has_x1).set("has_y1", r.has_y1);
      jr.set("corners", r.corners).set("last_in", static_cast<double>(r.last_in));
      json::Value ds = json::Value::array();
      for (size_t k = 0; k < r.doors.size(); ++k) {
        const auto& d = r.doors[k];
        json::Value jd = json::Value::object();
        jd.set("x0", d.x0).set("y0", d.y0).set("x1", d.x1).set("y1", d.y1);
        if (r.beyond(k) >= 0) jd.set("to", r.beyond(k));  // Quest 4
        ds.push(jd);
      }
      jr.set("doors", ds);
      if (r.irregular) jr.set("irregular", true);  // Quest 4
      if (r.floor != 0) jr.set("floor", r.floor);   // Quest 4, floors
      if (!r.more.empty()) {                       // Quest 4: the perimeter rule
        json::Value ms = json::Value::array();
        for (const auto& m : r.more) {
          json::Value jm = json::Value::object();
          jm.set("x", m.x).set("y", m.y).set("noted", static_cast<double>(m.noted)).set("seen", m.seen);
          if (m.tries > 0) jm.set("tries", m.tries);
          if (m.kind != 0) {  // Quest 8: the baseboard's leads
            jm.set("kind", m.kind);
            if (m.behind != kNoEntity) jm.set("behind", m.behind);
            jm.set("along_x", m.along_x).set("at", m.at).set("lo", m.lo).set("hi", m.hi);
          }
          ms.push(jm);
        }
        jr.set("more", ms);
      }
      if (!r.seen_walls.empty()) {  // Quest 8: the baseboard, the stretches of its walls seen
        json::Value ws = json::Value::array();
        for (const auto& w : r.seen_walls) {
          json::Value jw = json::Value::object();
          jw.set("along_x", w.along_x).set("at", w.at).set("lo", w.lo).set("hi", w.hi);
          ws.push(jw);
        }
        jr.set("walls", ws);
      }
      if (r.ticks_in > 0) jr.set("ticks_in", r.ticks_in);
      if (r.loop_said) jr.set("loop_said", true);
      if (r.done_said) jr.set("done_said", true);
      rs.push(jr);
    }
    v.set("rooms", rs);
  }
  if (!place_names.empty()) {  // places named to her (iteration 14)
    json::Value pn = json::Value::object();
    for (const auto& kv : place_names) pn.set(std::to_string(kv.first), kv.second);
    v.set("place_names", pn);
  }
  v.set("dock", dock);

  // The slow learner's fits, so a loaded mind can guess before its next sleep.
  json::Value sl = json::Value::array();
  for (const auto& kv : slow.fits) {
    json::Value jf = json::Value::object();
    jf.set("act", act_name(static_cast<Act>(kv.first))).set("samples", kv.second.samples);
    jf.set("bias", floats(kv.second.bias.data(), kOutcomes));
    json::Value ws = json::Value::array();
    for (const auto& w : kv.second.w) ws.push(json::Value::array().push(w.first).push(floats(w.second.data(), kOutcomes)));
    jf.set("w", ws);
    sl.push(jf);
  }
  v.set("slow", sl);

  auto records = [](const std::map<int, TrackRecord>& m) {
    json::Value a = json::Value::array();
    for (const auto& kv : m)
      a.push(json::Value::array().push(act_name(static_cast<Act>(kv.first))).push(kv.second.right).push(kv.second.wrong));
    return a;
  };
  v.set("record", records(record));
  v.set("guess_record", records(guess_record));
  v.set("dream_record", json::Value::array().push(dream_record.right).push(dream_record.wrong));

  // The knowledge ladder: the sites she has read, and what she read on them.
  json::Value src = json::Value::object();
  for (const auto& kv : sources) {
    json::Value js = json::Value::object();
    js.set("read", kv.second.read).set("truths", kv.second.truths).set("falsehoods", kv.second.falsehoods);
    js.set("set_aside", kv.second.set_aside);
    src.set(kv.first, js);
  }
  v.set("sources", src);
  if (!advisor.empty()) {  // Quest 19: her advisor's record by the kind of claim
    json::Value adv = json::Value::object();
    for (const auto& kv : advisor) {
      json::Value js = json::Value::object();
      js.set("read", kv.second.read).set("truths", kv.second.truths).set("falsehoods", kv.second.falsehoods);
      js.set("set_aside", kv.second.set_aside);
      adv.set(kv.first, js);
    }
    v.set("advisor", adv);
  }
  if (!wiki_read.empty()) {  // 21 November: the names she has looked up on Wikipedia
    json::Value w = json::Value::array();
    for (const auto& n : wiki_read) w.push(n);
    v.set("wiki_read", w);
  }
  json::Value rd = json::Value::array();
  for (const auto& r : readings) {
    json::Value jr = json::Value::object();
    jr.set("site", r.site).set("about", qset_json(r.about)).set("safe", r.safe).set("text", r.text);
    if (!r.kind.empty()) jr.set("kind", r.kind);  // Quest 16
    jr.set("when", static_cast<double>(r.when)).set("held", r.held).set("dropped", r.dropped);
    json::Value tried = json::Value::array();
    for (EntityId id : r.tried_on) tried.push(id);
    jr.set("tried_on", tried);
    rd.push(jr);
  }
  v.set("readings", rd);
  if (!kind_notes.empty()) {  // Quest 16: what she read of kinds that is not about harm
    json::Value kn = json::Value::array();
    for (const auto& n : kind_notes) {
      json::Value jn = json::Value::object();
      jn.set("site", n.site).set("kind", n.kind).set("key", n.key).set("value", n.value).set("text", n.text);
      jn.set("when", static_cast<double>(n.when)).set("held", n.held).set("failed", n.failed).set("dropped", n.dropped);
      json::Value tried = json::Value::array();
      for (EntityId id : n.tried_on) tried.push(id);
      jn.set("tried_on", tried);
      kn.push(jn);
    }
    v.set("kind_notes", kn);
  }
  if (save_kinds && !kinds().empty()) v.set("kinds", kinds_json());  // Quest 17
  return v;
}

bool Memory::from_json(const json::Value& v, std::string& err) {
  if (!v.is_object()) {
    err = "memory is not an object";
    return false;
  }
  std::vector<QualityRec> recs;
  for (const auto& jr : v["qualities"].items()) {
    QualityRec r;
    r.key = jr["key"].as_string();
    if (jr.has("num")) {
      r.numeric = true;
      r.num = static_cast<float>(jr["num"].as_number());
    } else {
      r.tag = jr["tag"].as_string();
    }
    recs.push_back(r);
  }
  qs.restore(std::move(recs));

  entities.clear();
  for (const auto& je : v["entities"].items()) {
    EntityRecord e;
    e.id = static_cast<EntityId>(je["id"].as_number());
    e.person = je["person"].as_bool();
    if (je.has("stored")) {  // Quest 6: the body is in the store, on the floor named
      e.body_.reset();
      e.stored_on = static_cast<int>(je["stored"].as_number());
      e.tag_stable = qset_from(je["tag_stable"]);
      e.tag_summary = qset_from(je["tag_summary"]);
      e.tag_owner = je["tag_owner"].as_bool();
      e.tag_owner_claimed = je["tag_owner_claimed"].as_bool();
    } else {
      body_from_json(je, e.body());
    }
    e.last_place = static_cast<PlaceId>(je["place"].as_number());
    e.lx = static_cast<float>(je["lx"].as_number());
    e.ly = static_cast<float>(je["ly"].as_number());
    e.last_seen = static_cast<Tick>(je["last_seen"].as_number());
    e.seen = static_cast<int>(je["seen"].as_number());
    e.close_looks = static_cast<int>(je["close_looks"].as_number(0.0));
    e.moves = static_cast<int>(je["moves"].as_number(0.0));
    e.missed = static_cast<int>(je["missed"].as_number(0.0));  // Quest 28 (none before it)
    e.pushed = static_cast<int>(je["pushed"].as_number(0.0));  // Quest 14
    e.did = static_cast<int>(je["did"].as_number(0.0));
    e.heft = static_cast<float>(je["heft"].as_number(-1.0));
    e.heft_sure = static_cast<float>(je["heft_sure"].as_number(0.0));
    e.pressed = static_cast<float>(je["pressed"].as_number(0.0));
    e.heft_least = je["heft_least"].as_bool();
    e.grasps = static_cast<int>(je["grasps"].as_number(0.0));  // Quest 22
    e.held_n = static_cast<int>(je["held_n"].as_number(0.0));
    e.slips = static_cast<int>(je["slips"].as_number(0.0));
    e.lift = static_cast<float>(je["lift"].as_number(-1.0));
    e.too_heavy = je["too_heavy"].as_bool();
    e.too_big = je["too_big"].as_bool();
    e.stuck = je["stuck"].as_bool();
    e.used = static_cast<int>(je["used"].as_number(0.0));
    e.does = je["does"].as_string();
    e.state_seen = je["state_seen"].as_string();
    e.called = je["called"].as_string();  // Quest 16
    e.called_was = je["called_was"].as_string();
    e.called_from = static_cast<int>(je["called_from"].as_number(0.0));
    e.called_by = je.has("called_by") ? static_cast<EntityId>(je["called_by"].as_number()) : kNoEntity;
    e.called_share = static_cast<float>(je["called_share"].as_number(0.0));
    e.called_sites = static_cast<int>(je["called_sites"].as_number(0.0));
    e.called_tried = je["called_tried"].as_bool();
    e.called_confirmed = je["called_confirmed"].as_bool();
    e.thanked_as = je["thanked_as"].as_string();  // q45f
    e.picture = je["picture"].as_string();
    e.pictured = je.has("pictured") ? static_cast<Tick>(je["pictured"].as_number()) : -1;
    e.studied = static_cast<int>(je["studied"].as_number(0.0));
    e.study_due = je["study_due"].as_bool();
    e.asked = static_cast<int>(je["ask_count"].as_number(0.0));  // Quest 19
    e.asked_as = je["ask_handle"].as_string();
    e.asked_at = je.has("ask_at") ? static_cast<Tick>(je["ask_at"].as_number()) : -1;
    e.asked_hand = je.has("ask_hand") ? static_cast<int>(je["ask_hand"].as_number()) : -1;
    e.carded = je["carded"].as_bool();
    e.ask_due = je["ask_due"].as_bool();
    e.like_of = je.has("like_of") ? static_cast<EntityId>(je["like_of"].as_number()) : kNoEntity;
    e.advised_as = je["advised_as"].as_string();
    e.looked_as = je["looked_as"].as_string();
    e.hand_told = je["hand_told"].as_bool();  // 21 November
    e.advisor_wrong = je["advisor_wrong"].as_bool();
    e.doubted = je["doubted"].as_bool();
    e.doubt_rival = je["doubt_rival"].as_string();
    e.doubted_by = je.has("doubted_by") ? static_cast<EntityId>(je["doubted_by"].as_number()) : kNoEntity;  // q45h
    e.same_as = je.has("same_as") ? static_cast<EntityId>(je["same_as"].as_number()) : kNoEntity;
    e.stay_put = static_cast<float>(je["stay_put"].as_number());
    e.specific_fear = static_cast<float>(je["fear"].as_number());
    e.liking = static_cast<float>(je["liking"].as_number());
    e.suspected = static_cast<EntityId>(je["suspected"].as_number(-1));
    e.verified_not = je["verified_not"].as_bool();
    e.touched = static_cast<int>(je["touched"].as_number());
    e.hurt_count = static_cast<int>(je["hurt_count"].as_number());
    e.expected_right = static_cast<int>(je["expected_right"].as_number());
    e.expected_wrong = static_cast<int>(je["expected_wrong"].as_number());
    for (const auto& row : je["claims"].items()) {
      EntityRecord::Claim c;
      c.person = static_cast<EntityId>(row[0].as_number());
      c.safe = row[1].as_bool();
      c.when = static_cast<Tick>(row[2].as_number());
      e.claims.push_back(c);
    }
    for (const auto& w : je["warned"].items()) e.warned.insert(static_cast<EntityId>(w.as_number()));
    if (e.id != static_cast<EntityId>(entities.size())) {
      err = "entity ids are not contiguous";
      return false;
    }
    entities.push_back(std::move(e));
  }

  experiences.clear();
  for (const auto& jx : v["experiences"].items()) {
    Experience e;
    e.q = qset_from(jx["q"]);
    e.entity = static_cast<EntityId>(jx["entity"].as_number(-1));
    e.act = act_from_name(jx["act"].as_string());
    read_floats(jx["d_drive"], e.d_drive, kDriveCount);
    read_floats(jx["d_fear"], e.d_fear, kFearCount);
    e.d_pain = static_cast<float>(jx["d_pain"].as_number());
    e.reward = static_cast<float>(jx["reward"].as_number());
    e.intensity = static_cast<float>(jx["intensity"].as_number());
    e.count = static_cast<int>(jx["count"].as_number(1));
    e.m2 = static_cast<float>(jx["m2"].as_number());
    e.recalled = static_cast<int>(jx["recalled"].as_number());
    e.reliability = static_cast<float>(jx["reliability"].as_number(1));
    e.first = static_cast<Tick>(jx["first"].as_number());
    e.last = static_cast<Tick>(jx["last"].as_number());
    e.place = static_cast<PlaceId>(jx["place"].as_number());
    e.imagined = jx["imagined"].as_bool();
    e.did = static_cast<int>(jx["did"].as_number(0.0));  // Quest 14
    e.heft = static_cast<float>(jx["heft"].as_number(-1.0));
    // Which worlds it was lived in (iteration 8). Everything before then was
    // lived in a simulation: the text world or Unity.
    if (jx["worlds"].is_object()) {
      for (const auto& kv : jx["worlds"].fields()) e.worlds[kv.first] = static_cast<int>(kv.second.as_number());
    } else {
      e.worlds["sim"] = e.count;
    }
    if (jx["tip"].size() == 4) read_floats(jx["tip"], e.tip, 4);
    experiences.push_back(e);
  }

  qfear.clear();
  for (const auto& row : v["qfear"].items()) {
    QualityFear f;
    f.fear = static_cast<float>(row[1].as_number());
    f.confirmations = static_cast<int>(row[2].as_number());
    f.disconfirmations = static_cast<int>(row[3].as_number());
    qfear[static_cast<QualityId>(row[0].as_number())] = f;
  }
  carriers.clear();
  for (const auto& row : v["carriers"].items()) carriers[static_cast<QualityId>(row[0].as_number())] = static_cast<int>(row[1].as_number());

  places.clear();
  for (const auto& kv : v["places"].fields()) {
    std::vector<PlaceEntry> list;
    for (const auto& jp : kv.second.items()) {
      PlaceEntry p;
      p.id = static_cast<EntityId>(jp["id"].as_number());
      p.x = static_cast<float>(jp["x"].as_number());
      p.y = static_cast<float>(jp["y"].as_number());
      p.last_seen = static_cast<Tick>(jp["last_seen"].as_number());
      p.confirmed = false;  // everything is an expectation again after a load
      p.elsewhere = jp["elsewhere"].as_bool(false);  // 16.1
      list.push_back(p);
    }
    places[static_cast<PlaceId>(std::stoi(kv.first))] = list;
  }
  place_names.clear();
  for (const auto& kv : v["place_names"].fields()) place_names[static_cast<PlaceId>(std::stoi(kv.first))] = kv.second.as_string();
  rooms.clear();
  for (const auto& jr : v["rooms"].items()) {  // iteration 16
    Room r;
    r.place = static_cast<PlaceId>(jr["place"].as_number());
    r.x0 = static_cast<float>(jr["x0"].as_number());
    r.y0 = static_cast<float>(jr["y0"].as_number());
    r.x1 = static_cast<float>(jr["x1"].as_number());
    r.y1 = static_cast<float>(jr["y1"].as_number());
    r.has_x0 = jr["has_x0"].as_bool();
    r.has_y0 = jr["has_y0"].as_bool();
    r.has_x1 = jr["has_x1"].as_bool();
    r.has_y1 = jr["has_y1"].as_bool();
    r.corners = static_cast<int>(jr["corners"].as_number());
    r.last_in = static_cast<Tick>(jr["last_in"].as_number(-1.0));
    for (const auto& jd : jr["doors"].items()) {
      Doorway d;
      d.x0 = static_cast<float>(jd["x0"].as_number());
      d.y0 = static_cast<float>(jd["y0"].as_number());
      d.x1 = static_cast<float>(jd["x1"].as_number());
      d.y1 = static_cast<float>(jd["y1"].as_number());
      r.doors.push_back(d);
      r.door_to.push_back(static_cast<PlaceId>(jd["to"].as_number(-1.0)));  // Quest 4
    }
    r.irregular = jr["irregular"].as_bool();  // Quest 4
    r.floor = static_cast<int>(jr["floor"].as_number(0.0));
    for (const auto& jm : jr["more"].items()) {
      Room::MoreToSee m;
      m.x = static_cast<float>(jm["x"].as_number());
      m.y = static_cast<float>(jm["y"].as_number());
      m.noted = static_cast<Tick>(jm["noted"].as_number());
      m.seen = jm["seen"].as_bool();
      m.tries = static_cast<int>(jm["tries"].as_number(0.0));
      m.kind = static_cast<int>(jm["kind"].as_number(0.0));  // Quest 8
      m.behind = static_cast<EntityId>(jm["behind"].as_number(static_cast<double>(kNoEntity)));
      m.along_x = jm["along_x"].as_bool(true);
      m.at = static_cast<float>(jm["at"].as_number());
      m.lo = static_cast<float>(jm["lo"].as_number());
      m.hi = static_cast<float>(jm["hi"].as_number());
      r.more.push_back(m);
    }
    for (const auto& jw : jr["walls"].items()) {  // Quest 8
      Room::WallSeen w;
      w.along_x = jw["along_x"].as_bool(true);
      w.at = static_cast<float>(jw["at"].as_number());
      w.lo = static_cast<float>(jw["lo"].as_number());
      w.hi = static_cast<float>(jw["hi"].as_number());
      r.seen_walls.push_back(w);
    }
    r.ticks_in = static_cast<int>(jr["ticks_in"].as_number(0.0));
    r.loop_said = jr["loop_said"].as_bool();
    r.done_said = jr["done_said"].as_bool();
    rooms.push_back(r);
  }
  dock = static_cast<EntityId>(v["dock"].as_number(-1));

  auto read_records = [](const json::Value& a, std::map<int, TrackRecord>& m) {
    m.clear();
    for (const auto& row : a.items()) {
      TrackRecord t;
      t.right = static_cast<int>(row[1].as_number());
      t.wrong = static_cast<int>(row[2].as_number());
      m[static_cast<int>(act_from_name(row[0].as_string()))] = t;
    }
  };
  read_records(v["record"], record);
  read_records(v["guess_record"], guess_record);
  dream_record = TrackRecord{};
  if (v["dream_record"].size() == 2) {
    dream_record.right = static_cast<int>(v["dream_record"][0].as_number());
    dream_record.wrong = static_cast<int>(v["dream_record"][1].as_number());
  }
  sources.clear();
  for (const auto& kv : v["sources"].fields()) {
    SourceRecord r;
    r.read = static_cast<int>(kv.second["read"].as_number());
    r.truths = static_cast<int>(kv.second["truths"].as_number());
    r.falsehoods = static_cast<int>(kv.second["falsehoods"].as_number());
    r.set_aside = kv.second["set_aside"].as_bool();
    sources[kv.first] = r;
  }
  advisor.clear();  // Quest 19
  for (const auto& kv : v["advisor"].fields()) {
    SourceRecord r;
    r.read = static_cast<int>(kv.second["read"].as_number());
    r.truths = static_cast<int>(kv.second["truths"].as_number());
    r.falsehoods = static_cast<int>(kv.second["falsehoods"].as_number());
    r.set_aside = kv.second["set_aside"].as_bool();
    advisor[kv.first] = r;
  }
  wiki_read.clear();  // 21 November
  for (const auto& jn : v["wiki_read"].items())
    if (!jn.as_string().empty()) wiki_read.insert(jn.as_string());
  readings.clear();
  for (const auto& jr : v["readings"].items()) {
    PossibleTruth r;
    r.site = jr["site"].as_string();
    r.about = qset_from(jr["about"]);
    r.kind = jr["kind"].as_string();  // Quest 16
    r.safe = jr["safe"].as_bool();
    r.text = jr["text"].as_string();
    r.when = static_cast<Tick>(jr["when"].as_number());
    r.held = static_cast<int>(jr["held"].as_number());
    r.dropped = jr["dropped"].as_bool();
    for (const auto& id : jr["tried_on"].items()) r.tried_on.insert(static_cast<EntityId>(id.as_number()));
    readings.push_back(r);
  }
  kind_notes.clear();
  for (const auto& jn : v["kind_notes"].items()) {
    KindNote n;
    n.site = jn["site"].as_string();
    n.kind = jn["kind"].as_string();
    n.key = jn["key"].as_string();
    n.value = jn["value"].as_string();
    n.text = jn["text"].as_string();
    n.when = static_cast<Tick>(jn["when"].as_number());
    n.held = static_cast<int>(jn["held"].as_number());
    n.failed = static_cast<int>(jn["failed"].as_number(0.0));
    n.dropped = jn["dropped"].as_bool();
    for (const auto& id : jn["tried_on"].items()) n.tried_on.insert(static_cast<EntityId>(id.as_number()));
    kind_notes.push_back(n);
  }
  kinds_from_json(v["kinds"]);  // Quest 17 (an older file has none: every thing is sorted afresh)

  slow.fits.clear();
  if (v.has("slow")) {
    for (const auto& jf : v["slow"].items()) {
      SlowFit f;
      f.samples = static_cast<int>(jf["samples"].as_number());
      f.bias.assign(static_cast<size_t>(kOutcomes), 0.f);
      if (jf["bias"].size() == static_cast<size_t>(kOutcomes)) read_floats(jf["bias"], f.bias.data(), kOutcomes);
      for (const auto& row : jf["w"].items()) {
        std::vector<float> w(static_cast<size_t>(kOutcomes), 0.f);
        if (row[1].size() == static_cast<size_t>(kOutcomes)) read_floats(row[1], w.data(), kOutcomes);
        f.w[static_cast<QualityId>(row[0].as_number())] = w;
      }
      slow.fits[static_cast<int>(act_from_name(jf["act"].as_string()))] = f;
    }
  }
  return true;
}

// ---------------------------------------------------------------- mind

json::Value Mind::to_json() const {
  json::Value v = json::Value::object();
  v.set("format", "tifa-mind-1");

  auto temperament = [](const Personality& t) {
    json::Value p = json::Value::object();
    p.set("ei", t.ei).set("sn", t.sn).set("tf", t.tf).set("jp", t.jp).set("threat", t.threat);
    p.set("set_by_hand", t.set_by_hand);
    return p;
  };
  // Her temperament now, and as she was born (iteration 8: it drifts).
  v.set("personality", temperament(personality_));
  v.set("born", temperament(born_));
  json::Value drift = json::Value::object();
  json::Value dlog = json::Value::array();
  for (const auto& d : drift_log_)
    dlog.push(json::Value::array().push(static_cast<double>(d.t)).push(d.letter).push(d.from).push(d.to).push(d.cause));
  drift.set("log", dlog);
  json::Value causes = json::Value::array();
  for (const auto& kv : drift_causes_) causes.push(json::Value::array().push(kv.first.first).push(kv.first.second).push(kv.second));
  drift.set("causes", causes);
  v.set("drift", drift);
  // Who she is beyond her temperament (iteration 9): her belief and how she
  // came by it, her lifestyle and the cues she has learned for its focuses,
  // with the worldview she lives by, so she keeps all of it without the file.
  // And her own dice, which rolled her belief.
  v.set("seed", std::to_string(seed_));
  if (has_worldview_) {
    json::Value w = json::Value::object();
    w.set("file", worldview_to_json(worldview_));
    json::Value b = json::Value::object();
    b.set("name", belief_.name).set("says", belief_.says).set("how", belief_how_);
    json::Value vals = json::Value::object();
    for (int k = 0; k < kValueCount; ++k) vals.set(value_name(k), belief_.values.v[k]);
    b.set("values", vals);
    w.set("belief", b);
    w.set("lifestyle", lifestyle() ? lifestyle()->name : std::string());
    w.set("lifestyle_how", lifestyle_how_);
    w.set("chosen_with", temperament(lifestyle_with_));
    json::Value cues = json::Value::array();
    for (const auto& kv : cue_strength_) cues.push(json::Value::array().push(kv.first.first).push(kv.first.second).push(kv.second));
    w.set("cues", cues);
    json::Value shared = json::Value::array();
    for (const auto& pr : shared_) shared.push(json::Value::array().push(pr.first).push(pr.second));
    w.set("shared", shared);
    json::Value noted = json::Value::array();
    for (const auto& pr : focus_noted_) noted.push(json::Value::array().push(pr.first).push(pr.second));
    w.set("noted", noted);
    v.set("worldview", w);
  }
  // Other people's promises to her, and what she has looked up or asked about.
  json::Value theirs = json::Value::array();
  for (const auto& pr : their_promises_) {
    json::Value jp = json::Value::object();
    jp.set("person", pr.person).set("kind", pr.kind).set("made", static_cast<double>(pr.made)).set("due", static_cast<double>(pr.due)).set("left", pr.left);
    theirs.push(jp);
  }
  v.set("their_word", theirs);
  json::Value looked = json::Value::array();
  for (EntityId id : looked_up_) looked.push(id);
  v.set("looked_up", looked);
  json::Value asked = json::Value::array();
  for (const auto& pair : asked_about_) asked.push(json::Value::array().push(pair.first).push(pair.second));
  v.set("asked_about", asked);
  // Acting without asking (iteration 11): where a person told her not to step
  // in (words only from then on), and how often she acted unasked, by rung.
  json::Value wo = json::Value::array();
  for (const auto& pair : words_only_) wo.push(json::Value::array().push(pair.first).push(pair.second));
  v.set("words_only", wo);
  // Quest 27, "Remember a no": by person and what the need is for, the things they said no to (written only when
  // there are any: a memory with none is as before).
  if (!nos_.empty()) {
    json::Value no = json::Value::array();
    for (const auto& kv : nos_) {
      json::Value things = json::Value::array();
      for (const EntityId t : kv.second) things.push(t);
      no.push(json::Value::array().push(kv.first.first).push(kv.first.second).push(things));
    }
    v.set("nos", no);
  }
  // q45c: her no's were judged since the building's people answered what she showed (a memory without this lets go
  // of its no's for washing hands as it is taken up, once).
  v.set("nos_judged", true);
  // q45e: what she read things are for was judged the same way since (a memory without this takes up again what
  // those wrong no's made her drop for washing hands, once).
  v.set("uses_judged", true);
  v.set("uses_judged_by_name", true);  // q45f
  v.set("doubts_by_person", true);  // q45h
  // q45c: how fast she goes and how fast her battery runs down, as she has learned them (the battery budget works
  // from them; a memory without them starts from the text world's, as before).
  v.set("estimates", json::Value::array().push(static_cast<double>(speed_est_)).push(static_cast<double>(drain_est_)).push(static_cast<double>(home_way_scale_)));
  // Quest 29: her trouble memory, what her failures taught her (written only when there is any). Each mark's weight
  // is saved as it stands now, faded, and starts fading again from her clock when taken up.
  if (!troubles_.empty()) {
    json::Value tr = json::Value::array();
    for (const auto& kv : troubles_) {
      const float w = trouble_weight(kv.first);
      if (std::fabs(w) < 0.01f) continue;
      tr.push(json::Value::array().push(kv.first).push(static_cast<double>(w)).push(kv.second.times).push(kv.second.goods));
    }
    v.set("troubles", tr);
  }
  v.set("unasked", json::Value::array().push(unasked_[0]).push(unasked_[1]).push(unasked_[2]));
  // Hearing (iteration 12): the tally of words asked back, confirmed, let go
  // and doubtful stops obeyed. A doubt still open is a moment's thing: not saved.
  v.set("hearing", json::Value::array().push(hearing_[0]).push(hearing_[1]).push(hearing_[2]).push(hearing_[3]));
  // Her drive is charity (2 November): the standing want, and how many
  // people she let go after they walked away from an offer. The means at
  // hand are a moment's thing: not saved.
  v.set("charity", json::Value::object().set("want", charity_want_).set("let_go", let_go_));
  if (explore_want_ > 0.f) v.set("explore", explore_want_);  // Quest 6
  // Quest 11: what she made of each thing (interesting, noted for later, a
  // whim) and whom she has met up close. A wish for the stairs, the tries
  // and what she weighed are a life's things: not saved.
  if (!interest_.empty()) {
    json::Value ji = json::Value::array();
    for (const auto& kv : interest_) ji.push(json::Value::array().push(kv.first).push(kv.second));
    v.set("interest", ji);
  }
  if (!met_.empty()) {
    json::Value jm = json::Value::array();
    for (const EntityId id : met_) jm.push(id);
    v.set("met", jm);
  }
  // Novelty (iteration 13): her list for when she is free, and the tally of
  // unexpected things (all, decided by the authority, by the others, by her
  // own call) and of things looked into later. What has her attention now,
  // and what the others kept away from, are a moment's things: not saved.
  json::Value later = json::Value::array();
  for (const auto& L : later_)
    if (L.key.compare(0, 7, "closer ") != 0)  // a closer look (iteration 15) is a moment's question, not kept
    later.push(json::Value::object().set("thing", L.thing).set("x", L.x).set("y", L.y).set("what", L.what).set("when", static_cast<double>(L.when)).set("key", L.key));
  v.set("later", later);
  v.set("novelty", json::Value::array().push(novelties_).push(novelty_by_[0]).push(novelty_by_[1]).push(novelty_by_[2]).push(looked_later_));
  // Her mood (the sparks are momentary and start fresh), and her habits.
  json::Value fe = json::Value::object();
  fe.set("mood", floats(feelings_.mood, kEmotionCount));
  fe.set("since_mark", static_cast<double>(feelings_.since_mark)).set("mood_ticks", static_cast<double>(feelings_.mood_ticks));
  json::Value owe = json::Value::array();
  for (EntityId id : owe_apology_) owe.push(id);
  fe.set("owe_apology", owe).set("guilt_toward", guilt_toward_);
  v.set("feelings", fe);
  json::Value hb = json::Value::array();
  for (const auto& kv : habits_)
    hb.push(json::Value::array().push(kv.first).push(kv.second.strength).push(static_cast<double>(kv.second.last_used)).push(kv.second.uses).push(kv.second.phrase));
  v.set("habits", hb);
  v.set("habits_faded_at", static_cast<double>(habits_faded_at_));
  json::Value vi = json::Value::object();
  vi.set("kindness", virtues_.kindness).set("charity", virtues_.charity).set("diligence", virtues_.diligence);
  vi.set("patience", virtues_.patience).set("temperance", virtues_.temperance).set("humility", virtues_.humility);
  vi.set("honesty", virtues_.honesty).set("prudence", virtues_.prudence).set("justice", virtues_.justice);
  vi.set("courage", virtues_.courage).set("faith", virtues_.faith).set("hope", virtues_.hope);
  v.set("virtues", vi);

  json::Value a = json::Value::object();
  a.set("deficit", floats(affect_.deficit, kDriveCount)).set("fear", floats(affect_.fear, kFearCount));
  a.set("tired", affect_.tired).set("pain", affect_.pain);
  json::Value needs = json::Value::array();
  for (const auto& n : affect_.needs) {
    json::Value jn = json::Value::object();
    jn.set("person", n.person).set("state", n.state).set("severity", n.severity).set("status", static_cast<int>(n.status));
    jn.set("since", static_cast<double>(n.since)).set("last_offer", static_cast<double>(n.last_offer)).set("helped", n.helped);
    jn.set("offers", n.offers).set("asked", n.asked).set("request", n.request);
    needs.push(jn);
  }
  a.set("needs", needs);
  v.set("affect", a);
  json::Value coins = json::Value::array();
  for (const auto& kv : rescue_coins_) coins.push(json::Value::array().push(kv.first.first).push(kv.first.second).push(kv.second));
  v.set("rescue_coins", coins);
  // Her word: open promises and the tally.
  json::Value word = json::Value::object();
  json::Value open = json::Value::array();
  for (const auto& pr : promises_) {
    json::Value jp = json::Value::object();
    jp.set("person", pr.person).set("state", pr.state).set("made", static_cast<double>(pr.made)).set("due", static_cast<double>(pr.due));
    open.push(jp);
  }
  word.set("open", open).set("kept", promises_kept_).set("broken", promises_broken_).set("moot", promises_moot_);
  v.set("my_word", word);
  json::Value nu = json::Value::array();
  for (const auto& s : not_understood_) nu.push(s);
  v.set("not_understood", nu);

  v.set("now", static_cast<double>(now_)).set("clock", static_cast<double>(clock_));
  v.set("place", place_);  // iteration 14: where she was, for a body that cannot tell her
  if (off_ground_) {         // Quest 4, floors: the floor she was on, and the floors she has been on
    v.set("floor", floor_);
    json::Value fb = json::Value::array();
    for (int f : floors_been_) fb.push(f);
    v.set("floors_been", fb);
    v.set("climbs", climbs_);
  }
  v.set("sight_range", sight_range_);
  v.set("stopped_ticks", static_cast<double>(stopped_ticks_)).set("last_fetch", static_cast<double>(last_fetch_));
  json::Value vis = json::Value::array();
  for (PlaceId p2 : visited_) vis.push(p2);
  v.set("visited", vis);
  json::Value grid = json::Value::array();
  for (const auto& kv : visit_grid_) grid.push(json::Value::array().push(kv.first.first).push(kv.first.second).push(kv.second));
  v.set("visit_grid", grid);
  const float reach[4] = {reach_min_x_, reach_max_x_, reach_min_y_, reach_max_y_};
  v.set("reach", floats(reach, 4));
  std::ostringstream rs;
  rs << rng_;
  v.set("rng", rs.str());

  json::Value jl = json::Value::array();
  const size_t keep = 400;
  const size_t start = journal_.lines.size() > keep ? journal_.lines.size() - keep : 0;
  for (size_t i = start; i < journal_.lines.size(); ++i) jl.push(journal_.lines[i]);
  v.set("journal", jl);

  v.set("memory", mem_.to_json());
  return v;
}

bool Mind::restore(const json::Value& v, std::string& err) {
  if (!v.is_object() || v["format"].as_string() != "tifa-mind-1") {
    err = "not a Tifa mind file";
    return false;
  }
  if (!mem_.from_json(v["memory"], err)) return false;
  // Her temperament now and as she was born (a file from before iteration 8
  // has only the one: she was born as she is), and how it has drifted.
  auto read_temperament = [](const json::Value& jp, Personality& t) {
    t.ei = static_cast<float>(jp["ei"].as_number(t.ei));
    t.sn = static_cast<float>(jp["sn"].as_number(t.sn));
    t.tf = static_cast<float>(jp["tf"].as_number(t.tf));
    t.jp = static_cast<float>(jp["jp"].as_number(t.jp));
    t.threat = static_cast<float>(jp["threat"].as_number(t.threat));
    t.set_by_hand = jp["set_by_hand"].as_bool(t.set_by_hand);
  };
  if (v["personality"].is_object()) read_temperament(v["personality"], personality_);
  born_ = personality_;
  if (v["born"].is_object()) read_temperament(v["born"], born_);
  // Her worldview (iteration 9). A file from before it has none: she is as
  // she was, every value at the middle, until she is given one.
  if (v["seed"].is_string()) {
    seed_ = std::strtoull(v["seed"].as_string().c_str(), nullptr, 10);
  } else {
    // Saved before her dice were: they come from who she was born, so two
    // older Tifas given a worldview do not roll the same belief.
    seed_ = 1469598103934665603ull;
    for (float x : {born_.ei, born_.sn, born_.tf, born_.jp, born_.threat}) {
      std::uint32_t bits = 0;
      std::memcpy(&bits, &x, sizeof bits);
      seed_ = (seed_ ^ bits) * 1099511628211ull;
    }
  }
  has_worldview_ = false;
  worldview_ = Worldview{};
  belief_ = Belief{};
  belief_how_.clear();
  values_ = Values{};
  lifestyle_ = -1;
  lifestyle_how_.clear();
  lifestyle_with_ = personality_;
  cue_strength_.clear();
  focus_noted_.clear();
  shared_.clear();
  shared_at_.clear();
  goal_focus_.clear();
  goal_focus_thing_ = kNoEntity;
  if (v["worldview"].is_object()) {
    const auto& w = v["worldview"];
    std::string werr;
    if (!worldview_from_json(w["file"], worldview_, werr)) {
      err = "the saved worldview: " + werr;
      return false;
    }
    has_worldview_ = true;
    const auto& b = w["belief"];
    belief_.name = b["name"].as_string();
    belief_.says = b["says"].as_string();
    belief_how_ = b["how"].as_string();
    for (int k = 0; k < kValueCount; ++k) belief_.values.v[k] = static_cast<float>(b["values"][value_name(k)].as_number(0.5));
    values_ = belief_.values;
    lifestyle_ = worldview_.find_lifestyle(w["lifestyle"].as_string());
    lifestyle_how_ = lifestyle_ >= 0 ? w["lifestyle_how"].as_string() : std::string();
    if (w["chosen_with"].is_object()) read_temperament(w["chosen_with"], lifestyle_with_);
    for (const auto& row : w["cues"].items())
      cue_strength_[{row[0].as_string(), static_cast<QualityId>(row[1].as_number())}] = static_cast<float>(row[2].as_number());
    for (const auto& row : w["shared"].items())
      shared_.insert({static_cast<EntityId>(row[0].as_number()), static_cast<EntityId>(row[1].as_number())});
    for (const auto& row : w["noted"].items()) focus_noted_.insert({row[0].as_string(), static_cast<EntityId>(row[1].as_number())});
  }
  derive_weights();
  drift_log_.clear();
  drift_causes_.clear();
  for (const auto& row : v["drift"]["log"].items()) {
    DriftStep d;
    d.t = static_cast<Tick>(row[0].as_number());
    d.letter = static_cast<int>(row[1].as_number());
    d.from = static_cast<float>(row[2].as_number());
    d.to = static_cast<float>(row[3].as_number());
    d.cause = row[4].as_string();
    drift_log_.push_back(d);
  }
  for (const auto& row : v["drift"]["causes"].items())
    drift_causes_[{static_cast<int>(row[0].as_number()), row[1].as_string()}] = static_cast<float>(row[2].as_number());
  drift_logged_[0] = personality_.ei;
  drift_logged_[1] = personality_.sn;
  drift_logged_[2] = personality_.tf;
  drift_logged_[3] = personality_.jp;
  drift_logged_[4] = personality_.threat;
  their_promises_.clear();
  for (const auto& jp : v["their_word"].items()) {
    TheirPromise pr;
    pr.person = static_cast<EntityId>(jp["person"].as_number());
    pr.kind = jp["kind"].as_string();
    pr.made = static_cast<Tick>(jp["made"].as_number());
    pr.due = static_cast<Tick>(jp["due"].as_number());
    pr.left = jp["left"].as_bool();
    their_promises_.push_back(pr);
  }
  looked_up_.clear();
  for (const auto& id : v["looked_up"].items()) looked_up_.insert(static_cast<EntityId>(id.as_number()));
  words_only_.clear();
  for (const auto& row : v["words_only"].items()) words_only_.insert({static_cast<EntityId>(row[0].as_number()), row[1].as_string()});
  troubles_.clear();  // Quest 29
  for (const auto& row : v["troubles"].items()) {
    TroubleMark m;
    m.weight = static_cast<float>(row[1].as_number());
    m.times = static_cast<int>(row[2].as_number());
    m.goods = static_cast<int>(row[3].as_number());
    m.last = static_cast<Tick>(v["clock"].as_number());  // q45c: from her clock as saved (clock_ is read below: was 0 here)
    troubles_[row[0].as_string()] = m;
  }
  nos_.clear();  // Quest 27
  for (const auto& row : v["nos"].items()) {
    auto& things = nos_[{static_cast<EntityId>(row[0].as_number()), row[1].as_string()}];
    for (const auto& t : row[2].items()) things.insert(static_cast<EntityId>(t.as_number()));
  }
  // q45c (the user, 15 December: "Fix the judge, drop those no's"): until q45c the building's people answered what she
  // showed by the thing nearest her, not the thing she showed, and every wrong no barred that thing for that person
  // for good (after his q45 run the sinks, for washing hands, of all four who had asked her). A memory from before it
  // lets go of its no's for washing hands, once, as it is taken up (said below, after she wakes).
  std::vector<std::pair<EntityId, std::set<EntityId>>> nos_let_go;
  if (!v.has("nos_judged"))
    for (auto it = nos_.begin(); it != nos_.end();) {
      if (it->first.second == "wash|clean hand") {
        nos_let_go.emplace_back(it->first.first, it->second);
        it = nos_.erase(it);
      } else {
        ++it;
      }
    }
  if (v["estimates"].size() == 3) {  // q45c
    speed_est_ = static_cast<float>(v["estimates"][0].as_number(speed_est_));
    drain_est_ = static_cast<float>(v["estimates"][1].as_number(drain_est_));
    home_way_scale_ = static_cast<float>(v["estimates"][2].as_number(home_way_scale_));
  }
  for (int r = 0; r < 3; ++r) unasked_[r] = static_cast<int>(v["unasked"][static_cast<size_t>(r)].as_number());
  for (int r = 0; r < 4; ++r) hearing_[r] = static_cast<int>(v["hearing"][static_cast<size_t>(r)].as_number());
  charity_want_ = static_cast<float>(v["charity"]["want"].as_number(kCharityBorn));  // a save from before 2 November: a newborn's want
  explore_want_ = static_cast<float>(v["explore"].as_number(0.0));  // Quest 6
  has_cards_ = false;  // Quest 19: whether any thing of hers has a card (likeness has something to go by)
  for (const auto& e : mem_.entities) has_cards_ = has_cards_ || e.carded;
  interest_.clear();  // Quest 11 (a save from before it: nothing judged, every thing is one to look at, as it was)
  for (const auto& row : v["interest"].items()) interest_[static_cast<EntityId>(row[0].as_number())] = static_cast<int>(row[1].as_number());
  met_.clear();
  for (const auto& id : v["met"].items()) met_.insert(static_cast<EntityId>(id.as_number()));
  let_go_ = static_cast<int>(v["charity"]["let_go"].as_number(0));
  charity_means_ = 0.f;
  charity_relief_ = 0.f;
  later_.clear();
  later_keys_.clear();
  later_pursuing_ = false;
  has_novelty_ = false;
  novelty_ = Novelty{};
  for (const auto& jl : v["later"].items()) {
    Later L;
    L.thing = static_cast<EntityId>(jl["thing"].as_number());
    L.x = static_cast<float>(jl["x"].as_number());
    L.y = static_cast<float>(jl["y"].as_number());
    L.what = jl["what"].as_string();
    L.when = static_cast<Tick>(jl["when"].as_number());
    L.key = jl["key"].as_string();
    L.since = static_cast<Tick>(v["clock"].as_number());  // woken with it on the list: "later" counts from now (q45c: her saved clock; clock_ is read below)
    if (L.thing != kNoEntity && L.thing >= static_cast<EntityId>(mem_.entities.size())) continue;
    if (later_keys_.insert(L.key).second) later_.push_back(L);
  }
  if (v["novelty"].items().size() >= 5) {
    novelties_ = static_cast<int>(v["novelty"][0].as_number());
    for (int r = 0; r < 3; ++r) novelty_by_[r] = static_cast<int>(v["novelty"][static_cast<size_t>(r + 1)].as_number());
    looked_later_ = static_cast<int>(v["novelty"][4].as_number());
  }
  doubts_.clear();
  asked_about_.clear();
  for (const auto& row : v["asked_about"].items())
    asked_about_.insert({static_cast<EntityId>(row[0].as_number()), static_cast<EntityId>(row[1].as_number())});
  const auto& a = v["affect"];
  read_floats(a["deficit"], affect_.deficit, kDriveCount);
  read_floats(a["fear"], affect_.fear, kFearCount);
  affect_.tired = static_cast<float>(a["tired"].as_number());
  affect_.pain = static_cast<float>(a["pain"].as_number());
  affect_.needs.clear();
  for (const auto& jn : a["needs"].items()) {
    Need n;
    n.person = static_cast<EntityId>(jn["person"].as_number());
    n.state = jn["state"].as_string();
    n.severity = static_cast<float>(jn["severity"].as_number());
    n.status = static_cast<NeedStatus>(static_cast<int>(jn["status"].as_number()));
    n.since = static_cast<Tick>(jn["since"].as_number());
    n.last_offer = static_cast<Tick>(jn["last_offer"].as_number());
    n.helped = jn["helped"].as_bool();
    n.offers = static_cast<int>(jn["offers"].as_number());
    n.asked = jn["asked"].as_bool();
    n.request = jn["request"].as_bool();
    affect_.needs.push_back(n);
  }
  rescue_coins_.clear();
  for (const auto& row : v["rescue_coins"].items())
    rescue_coins_[{static_cast<EntityId>(row[0].as_number()), static_cast<EntityId>(row[1].as_number())}] = row[2].as_bool();
  promises_.clear();
  promises_kept_ = promises_broken_ = promises_moot_ = 0;
  if (v["my_word"].is_object()) {
    const auto& word = v["my_word"];
    for (const auto& jp : word["open"].items()) {
      Promise p;
      p.person = static_cast<EntityId>(jp["person"].as_number());
      p.state = jp["state"].as_string();
      p.made = static_cast<Tick>(jp["made"].as_number());
      p.due = static_cast<Tick>(jp["due"].as_number());
      promises_.push_back(p);
    }
    promises_kept_ = static_cast<int>(word["kept"].as_number());
    promises_broken_ = static_cast<int>(word["broken"].as_number());
    promises_moot_ = static_cast<int>(word["moot"].as_number());
  }
  not_understood_.clear();
  for (const auto& s : v["not_understood"].items()) not_understood_.push_back(s.as_string());
  // Feelings: the mood and where its clock stood; sparks start fresh.
  feelings_ = Feelings{};
  owe_apology_.clear();
  guilt_toward_ = kNoEntity;
  if (v["feelings"].is_object()) {
    const auto& fe = v["feelings"];
    if (fe["mood"].size() == static_cast<size_t>(kEmotionCount)) read_floats(fe["mood"], feelings_.mood, kEmotionCount);
    feelings_.since_mark = static_cast<Tick>(fe["since_mark"].as_number(0));
    feelings_.mood_ticks = std::max<Tick>(8, static_cast<Tick>(fe["mood_ticks"].as_number(4500)));
    for (const auto& id : fe["owe_apology"].items()) owe_apology_.insert(static_cast<EntityId>(id.as_number()));
    guilt_toward_ = static_cast<EntityId>(fe["guilt_toward"].as_number(-1));
  }
  habits_.clear();
  for (const auto& row : v["habits"].items()) {
    Habit h;
    h.strength = static_cast<float>(row[1].as_number());
    h.last_used = static_cast<Tick>(row[2].as_number());
    h.uses = static_cast<int>(row[3].as_number());
    h.phrase = row[4].as_string();
    habits_[row[0].as_string()] = h;
  }
  habits_faded_at_ = static_cast<Tick>(v["habits_faded_at"].as_number(0));
  now_ = static_cast<Tick>(v["now"].as_number());
  clock_ = static_cast<Tick>(v["clock"].as_number());
  place_ = static_cast<PlaceId>(v["place"].as_number());
  floor_ = static_cast<int>(v["floor"].as_number(0.0));  // Quest 4, floors
  floors_been_.clear();
  for (const auto& f : v["floors_been"].items()) floors_been_.insert(static_cast<int>(f.as_number()));
  climbs_ = static_cast<int>(v["climbs"].as_number(0.0));
  off_ground_ = floor_ != 0 || floors_been_.size() > 1;
  for (const auto& r : mem_.rooms) off_ground_ = off_ground_ || r.floor != 0;
  woke_ = true;
  floor_arrived_ = false;
  reach_by_floor_.clear();
  sight_range_ = static_cast<float>(v["sight_range"].as_number(5.0));
  stopped_ticks_ = static_cast<Tick>(v["stopped_ticks"].as_number());
  last_fetch_ = static_cast<Tick>(v["last_fetch"].as_number());
  visited_.clear();
  for (const auto& p : v["visited"].items()) visited_.insert(static_cast<PlaceId>(p.as_number()));
  visit_grid_.clear();
  for (const auto& row : v["visit_grid"].items())
    visit_grid_[{static_cast<int>(row[0].as_number()), static_cast<int>(row[1].as_number())}] = static_cast<int>(row[2].as_number());
  if (v["reach"].size() == 4) {
    reach_min_x_ = static_cast<float>(v["reach"][0].as_number());
    reach_max_x_ = static_cast<float>(v["reach"][1].as_number());
    reach_min_y_ = static_cast<float>(v["reach"][2].as_number());
    reach_max_y_ = static_cast<float>(v["reach"][3].as_number());
  }
  if (v["rng"].is_string()) {
    std::istringstream rs(v["rng"].as_string());
    rs >> rng_;
  }
  journal_.lines.clear();
  for (const auto& l : v["journal"].items()) journal_.lines.push_back(l.as_string());
  journal_restored_ = journal_.lines.size();  // Quest 27: what she writes from here on is her taking the memory up

  // Everything momentary starts fresh: no goal, no credit pending, and every
  // place list is a set of expectations again.
  has_goal_ = false;
  has_prev_ = false;
  expecting_.active = false;
  last_place_ = -1;
  last_signature_.clear();
  think_left_ = 0;
  asleep_ = false;
  hibernating_ = winding_down_ = false;
  room_until_.clear();
  to_say_.clear();
  hold_until_ = -1;
  hold_for_ = kNoEntity;
  hold_logged_ = false;
  collision_ = CollisionMemo{};
  hazard_spots_.clear();
  focus_ = kNoEntity;
  rescue_set_.clear();
  rescue_reason_.clear();
  fear_source_ = prev_fear_source_ = kNoEntity;
  going_round_ = kNoEntity;
  superseded_.clear();
  hurt_by_person_ = false;
  surprised_at_.clear();
  said_coming_.clear();
  asked_for_help_stuck_ = false;
  goal_habit_open_ = false;
  goal_habit_.clear();
  habit_thought_sig_.clear();
  goal_open_ = false;
  for (float& tp : goal_tip_) tp = 0.f;
  questions_.clear();
  asked_help_of_.clear();
  last_causes_.clear();
  last_for_.clear();
  last_against_.clear();
  apply_lifestyle_tunings();
  journal_.log(now_, "woke from a saved memory: " + std::to_string(mem_.entities.size()) + " things, " +
                         std::to_string(mem_.experiences.size()) + " experiences");
  if (!nos_let_go.empty()) {  // q45c
    std::string list;
    size_t n = 0;
    for (const auto& kv : nos_let_go) {
      std::string things;
      for (const EntityId t : kv.second) things += (things.empty() ? "" : " and ") + mem_.name_of(t);
      list += (list.empty() ? "" : "; ") + mem_.name_of(kv.first) + ": " + things;
      n += kv.second.size();
    }
    nos_let_go_ += static_cast<int>(n);
    journal_.log(now_, "taking up my memory, I let go of the no's I held for washing hands (" + list +
                           "): they were answers about something else, not about what I showed them");
  }
  // q45e (the user, 15 December: "number 2", washing hands): the same wrong no's counted against what she had read
  // sinks are for (settle_use), twice, so that word was dropped, and letting the no's go (q45c) did not bring it back:
  // after his q45c and q45d runs nobody who asked to wash their hands was shown a sink (0 of 7; "I know of nothing
  // for what Pat needs", or a washing machine looked for). A memory from before q45e takes that word up again, once:
  // what counted against a use for washing hands is let go, and the things it was tried on may be tried again.
  // q45f (the user, 15 December: "her memory takes the sink fact up once more"): in his q45e run the word came back,
  // and two no's at things wrongly called sinks (a silver box; a spot where nothing was) took it down again. A memory
  // saved before q45f takes it up once more, and the no's are set against what they were about: the names of the
  // things they were said at, where no person gave or confirmed those names.
  if (!v.has("uses_judged") || (nos_name_first_ && !v.has("uses_judged_by_name"))) {
    std::set<std::string> kinds;
    std::set<EntityId> at;
    for (auto& n : mem_.kind_notes) {
      if (n.key != "use" || (!n.dropped && n.failed == 0) || need_fit("wash|clean hand", n.value) <= 0.f) continue;
      at.insert(n.tried_on.begin(), n.tried_on.end());
      n.dropped = false;
      n.failed = 0;
      n.tried_on.clear();
      kinds.insert(n.kind);
      uses_taken_up_++;
    }
    if (!kinds.empty()) {
      std::string list;
      for (const auto& k : kinds) list += (list.empty() ? "" : ", ") + plural_of(k);
      journal_.log(now_, "taking up my memory, I go again by what I read is for washing hands (" + list +
                             "): the no's that counted against it were answers about something else");
    }
    if (nos_name_first_)
      for (const EntityId t : at) {
        if (t < 0 || static_cast<size_t>(t) >= mem_.entities.size()) continue;
        EntityRecord& e = mem_.tag(t);
        if (e.called.empty() || !kinds.count(e.called) || name_by_person(e)) continue;
        names_let_go_at_take_up_++;
        const std::string why = "taking up my memory: someone did not want " + mem_.name_of(t) + " for washing their hands, and no person ever told me it is one of the " +
                                plural_of(e.called);
        if (read_names_doubted_ && !e.doubted) doubt_name(t, "", why, kSomeoneSaid);
        else let_name_go(t, why);
      }
  }
  // q45h: a memory from before q45h kept no word of who put a name in doubt; a name in doubt that someone said no to
  // (her kept no's, Quest 27) is theirs to settle.
  if (person_nos_hold_ && !v.has("doubts_by_person"))
    for (const auto& kv : nos_)
      for (const EntityId t : kv.second) {
        if (t < 0 || static_cast<size_t>(t) >= mem_.entities.size()) continue;
        EntityRecord& e = mem_.tag(t);
        if (e.doubted && e.doubted_by == kNoEntity) e.doubted_by = kv.first.first;
      }
  // Quest 17: a memory from before she knew kinds holds one thing many times
  // over (her one dock twelve times on 16 November). Gone over once, here.
  // Quest 28 (the user, 27 November: "Copies of other still things"): a memory from before she counted a thing's
  // moves by what she saw holds as moves every time her eyes missed a thing where it stands (after his q42b run her
  // doors 51 of 88 records "moving"): what each thing had moved goes as missed, and she goes by what she sees move
  // from now on; so her copies of still things are made one below, as the stairs' are.
  mem_.moves_seen_only = still_things_;
  if (still_things_ && !v["memory"].has("still_things")) {
    int made = 0;
    for (auto& e : mem_.entities)
      if (!e.person && e.moves > e.missed) {
        e.missed = e.moves;
        made++;
      }
    mem_.kinds_stale = true;
    things_made_still_ += made;
    if (made > 0)
      journal_.log(now_, "taking up my memory, I go by what I saw move: " + std::to_string(made) + (made == 1 ? " thing" : " things") +
                             " I had counted as moving, when my eyes only lost them where they stand, " + (made == 1 ? "is a still thing" : "are still things") + " to me now");
  }
  if (!v["memory"].has("kinds")) merge_copies("taking up a memory from before I knew kinds,");
  // Quest 27 (the user, 26 November: "Stairs copies made one"): her copies of a still thing are made one whenever a
  // memory is taken up, as in her sleep (after his q42b run she held 11 records of three flights of stairs, which her
  // sleep passed over while the stairs counted as moving).
  else if (things_known_again_) merge_copies("taking up my memory,");
  // Quest 26 (the user, 25 November: "Mend by itself"): a memory from before
  // she knew a person by one record holds one person many times over (Ann
  // 19 times after his q41 run, each with a need of its own). Gone over
  // here, whenever a memory is taken up: the records that share a face are
  // made one, and the needs held for the copies with them.
  merge_people("taking up my memory,");
  fade_strangers("taking up my memory,");  // Quest 27: "Strangers fade"
  // Quest 18: copies of a room, made one when a memory is taken up (after
  // the copies of things, so that the lists name each thing once).
  merge_rooms_by_things("taking up my memory,");
  return true;
}

bool Mind::save(const std::string& path, std::string& err) const {
  namespace fs = std::filesystem;
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      err = "cannot write " + tmp;
      return false;
    }
    json::Value j = to_json();
    if (mem_.has_store()) {
      // The store's folder (Quest 6), by its name when it is beside the file.
      const fs::path dir(mem_.store_dir()), file(path);
      std::error_code sec;
      const bool beside = fs::equivalent(dir.parent_path().empty() ? fs::path(".") : dir.parent_path(),
                                         file.parent_path().empty() ? fs::path(".") : file.parent_path(), sec);
      j.set("store", beside && !sec ? dir.filename().string() : dir.string());
    }
    out << j.dump() << "\n";
    out.flush();
    if (!out) {
      err = "write failed for " + tmp;
      return false;
    }
  }
  std::error_code ec;
  fs::rename(tmp, path, ec);  // replaces the old file atomically where the OS allows
  if (ec) {
    err = "could not replace " + path + ": " + ec.message();
    return false;
  }
  // The main file names what the store holds now: copies the floor files
  // keep of bodies that are in RAM again can go.
  mem_.compact_store();
  return true;
}

bool Mind::load_file(const std::string& path, json::Value& out, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot read " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  return json::Value::parse(ss.str(), out, err);
}

std::unique_ptr<Mind> Mind::load(const std::string& path, std::string& err) {
  json::Value v;
  if (!load_file(path, v, err)) return nullptr;
  if (!v.is_object() || v["format"].as_string() != "tifa-mind-1") {
    err = "not a Tifa mind file";
    return nullptr;
  }
  Personality p;
  const auto& jp = v["personality"];
  p.ei = static_cast<float>(jp["ei"].as_number(0.5));
  p.sn = static_cast<float>(jp["sn"].as_number(0.5));
  p.tf = static_cast<float>(jp["tf"].as_number(0.5));
  p.jp = static_cast<float>(jp["jp"].as_number(0.5));
  p.threat = static_cast<float>(jp["threat"].as_number(0.5));
  p.set_by_hand = jp["set_by_hand"].as_bool();
  Virtues vi;
  const auto& jv = v["virtues"];
  vi.kindness = static_cast<float>(jv["kindness"].as_number(vi.kindness));
  vi.charity = static_cast<float>(jv["charity"].as_number(vi.charity));
  vi.diligence = static_cast<float>(jv["diligence"].as_number(vi.diligence));
  vi.patience = static_cast<float>(jv["patience"].as_number(vi.patience));
  vi.temperance = static_cast<float>(jv["temperance"].as_number(vi.temperance));
  vi.humility = static_cast<float>(jv["humility"].as_number(vi.humility));
  vi.honesty = static_cast<float>(jv["honesty"].as_number(vi.honesty));
  vi.prudence = static_cast<float>(jv["prudence"].as_number(vi.prudence));
  vi.justice = static_cast<float>(jv["justice"].as_number(vi.justice));
  vi.courage = static_cast<float>(jv["courage"].as_number(vi.courage));
  vi.faith = static_cast<float>(jv["faith"].as_number(vi.faith));
  vi.hope = static_cast<float>(jv["hope"].as_number(vi.hope));
  auto mind = std::make_unique<Mind>(1, p, vi);
  if (v.has("store")) {  // Quest 6: her store, beside the file or where it says
    namespace fs = std::filesystem;
    fs::path dir(v["store"].as_string());
    if (dir.is_relative()) dir = fs::path(path).parent_path() / dir;
    if (!mind->use_store(dir.string(), err)) return nullptr;
  }
  if (!mind->restore(v, err)) return nullptr;
  return mind;
}

}  // namespace tifa
