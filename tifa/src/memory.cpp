#include "tifa/memory.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#include "tifa/store.h"

namespace tifa {

// ---------------------------------------------------------------- qualities

static int bin_of(float v) { return static_cast<int>(std::lround(clamp01(v) * 20.f)); }

std::string QualityStore::index_key(const QualityRec& r) {
  if (r.numeric) return r.key + "#" + std::to_string(bin_of(r.num));
  return r.key + "|" + r.tag;
}

QualityRec QualityStore::rec_of(const Quality& q) {
  QualityRec r;
  r.key = q.key;
  r.tag = q.tag;
  r.numeric = q.numeric;
  r.num = q.numeric ? static_cast<float>(bin_of(q.num)) / 20.f : 0.f;
  return r;
}

QualityId QualityStore::intern(const Quality& q) {
  const QualityRec r = rec_of(q);
  const std::string k = index_key(r);
  auto it = index_.find(k);
  if (it != index_.end()) return it->second;
  const QualityId id = static_cast<QualityId>(recs_.size());
  recs_.push_back(r);
  index_[k] = id;
  return id;
}

void QualityStore::restore(std::vector<QualityRec> recs) {
  recs_ = std::move(recs);
  index_.clear();
  for (size_t i = 0; i < recs_.size(); ++i) index_[index_key(recs_[i])] = static_cast<QualityId>(i);
}

float QualityStore::similarity(QualityId a, QualityId b) const {
  if (a == b) return 1.f;
  const auto& ra = rec(a);
  const auto& rb = rec(b);
  if (ra.key != rb.key) return 0.f;
  if (ra.numeric && rb.numeric) return 1.f - std::fabs(ra.num - rb.num);
  return 0.f;
}

PlaceId Memory::room_of_spot(float x, float y, PlaceId current, float slack) const {
  // The current room if its known walls hold the spot; else the room that
  // holds it with the most walls known (all four, then two or more, then
  // one); else (16.1) a room whose walls she has not seen at all, the one
  // she was in last: a guess at the body's place, put right once its walls
  // are known. None: -1.
  const Room* cur = room(current);
  if (cur != nullptr && cur->holds(x, y, slack)) return current;
  // Of the rooms that hold it with as many walls known, the smallest, and a
  // plain box before a room that goes round corners (Quest 7): the edges of
  // one of those hold more than it is (the headset's hall, four times over,
  // held the whole lobby, so a thing seen through a doorway into a known
  // side room was "a room I have not been in" each time).
  for (int least = 4; least >= 1; --least) {
    const Room* pick = nullptr;
    float pick_area = 0.f;
    for (const auto& r : rooms) {
      if (r.place == current || r.edges() < least || !r.holds(x, y, slack)) continue;
      const float w = r.has_x0 && r.has_x1 ? r.x1 - r.x0 : 1e4f, h = r.has_y0 && r.has_y1 ? r.y1 - r.y0 : 1e4f;
      const float area = w * h * (r.irregular ? 4.f : 1.f);
      if (pick == nullptr || area < pick_area) {
        pick = &r;
        pick_area = area;
      }
    }
    if (pick != nullptr) return pick->place;
  }
  PlaceId guess = -1;
  Tick latest = -2;
  for (const auto& r : rooms)
    if (r.place != current && r.edges() == 0 && r.last_in > latest) {
      guess = r.place;
      latest = r.last_in;
    }
  return guess;
}

Room* Memory::room(PlaceId place) {
  for (auto& r : rooms)
    if (r.place == place) return &r;
  return nullptr;
}

const Room* Memory::room(PlaceId place) const {
  for (const auto& r : rooms)
    if (r.place == place) return &r;
  return nullptr;
}

// The baseboard (Tifa on the Quest 8). A stretch seen joins what it overlaps
// or touches (within 0.3 m) on the same line (within 0.4 m of it): one
// record per stretch of wall, its line the mean of what went into it.
void Room::see_wall(bool ax, float at, float lo, float hi) {
  if (hi < lo) std::swap(lo, hi);
  if (hi - lo < 0.05f) return;
  WallSeen w;
  w.along_x = ax;
  w.at = at;
  w.lo = lo;
  w.hi = hi;
  for (;;) {
    bool merged = false;
    for (size_t k = 0; k < seen_walls.size(); ++k) {
      WallSeen& s = seen_walls[k];
      if (s.along_x != w.along_x || std::fabs(s.at - w.at) > 0.4f) continue;
      if (w.lo > s.hi + 0.3f || w.hi < s.lo - 0.3f) continue;
      const float la = s.hi - s.lo, lb = w.hi - w.lo;
      w.at = (s.at * la + w.at * lb) / std::max(0.05f, la + lb);
      w.lo = std::min(w.lo, s.lo);
      w.hi = std::max(w.hi, s.hi);
      seen_walls.erase(seen_walls.begin() + static_cast<std::ptrdiff_t>(k));
      merged = true;
      break;
    }
    if (!merged) break;
  }
  seen_walls.push_back(w);
}

void Room::unseen_on(bool ax, float at, float lo, float hi, std::vector<std::pair<float, float>>& gaps) const {
  gaps.clear();
  if (hi < lo) std::swap(lo, hi);
  std::vector<std::pair<float, float>> seen;
  for (const auto& s : seen_walls)
    if (s.along_x == ax && std::fabs(s.at - at) < 0.5f && s.hi > lo && s.lo < hi) seen.push_back({std::max(lo, s.lo), std::min(hi, s.hi)});
  std::sort(seen.begin(), seen.end());
  float from = lo;
  for (const auto& s : seen) {
    if (s.first > from) gaps.push_back({from, s.first});
    from = std::max(from, s.second);
  }
  if (from < hi) gaps.push_back({from, hi});
  std::sort(gaps.begin(), gaps.end(), [](const std::pair<float, float>& a, const std::pair<float, float>& b) { return a.second - a.first > b.second - b.first; });
}

std::string QualityStore::label(QualityId id) const {
  const auto& r = rec(id);
  if (r.numeric) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s:%.2f", r.key.c_str(), r.num);
    return buf;
  }
  return r.key + ":" + r.tag;
}

QualitySet make_set(QualityStore& qs, const std::vector<Quality>& qualities,
                    const std::set<std::string>& skip_keys) {
  QualitySet s;
  for (const auto& q : qualities) {
    if (skip_keys.count(q.key)) continue;
    s.push_back(qs.intern(q));
  }
  std::sort(s.begin(), s.end());
  s.erase(std::unique(s.begin(), s.end()), s.end());
  return s;
}

static std::map<std::string, QualityId> by_key(const QualityStore& qs, const QualitySet& s) {
  std::map<std::string, QualityId> m;
  for (QualityId id : s) m[qs.rec(id).key] = id;
  return m;
}

float set_similarity(const QualityStore& qs, const QualitySet& a, const QualitySet& b) {
  if (a.empty() && b.empty()) return 1.f;
  const auto ma = by_key(qs, a);
  const auto mb = by_key(qs, b);
  std::set<std::string> keys;
  for (const auto& kv : ma) keys.insert(kv.first);
  for (const auto& kv : mb) keys.insert(kv.first);
  float total = 0.f;
  for (const auto& k : keys) {
    auto ia = ma.find(k);
    auto ib = mb.find(k);
    if (ia != ma.end() && ib != mb.end()) total += qs.similarity(ia->second, ib->second);
  }
  return total / static_cast<float>(keys.size());
}

std::vector<std::string> missing_keys(const QualityStore& qs, const QualitySet& a, const QualitySet& b) {
  const auto ma = by_key(qs, a);
  const auto mb = by_key(qs, b);
  std::vector<std::string> out;
  for (const auto& kv : mb)
    if (!ma.count(kv.first)) out.push_back(kv.first);
  return out;
}

std::map<std::string, float> per_key_similarity(const QualityStore& qs, const QualitySet& a,
                                                const QualitySet& b) {
  const auto ma = by_key(qs, a);
  const auto mb = by_key(qs, b);
  std::map<std::string, float> out;
  for (const auto& kv : ma) {
    auto ib = mb.find(kv.first);
    if (ib != mb.end()) out[kv.first] = qs.similarity(kv.second, ib->second);
  }
  return out;
}

// ---------------------------------------------------------------- records

float TrustRecord::score(float faith) const {
  const float start = 0.3f + 0.5f * faith;
  const float good = static_cast<float>(asked + truths + promises_kept + 2 * (helped_me + moved_when_asked) + helped_others + owned_up);
  // Only force counts against them. Something untrue, a lie or a slip alike,
  // or a broken promise, sets their word aside (word()) but grows no ill will.
  const float bad = static_cast<float>(2 * forced);
  // Faith: one bad moment does not wipe out a long good record.
  const float evidence = (good - bad * (1.f - 0.5f * faith)) * 0.05f;
  return clamp01(start + evidence);
}

void TrustRecord::note(const std::string& kind, bool by_asking) {
  auto& d = kinds[kind];
  if (by_asking) {
    d.asked++;
    asked++;
  } else {
    d.forced++;
    forced++;
  }
}

Memory::TrackRecord Memory::record_total(bool guesses) const {
  TrackRecord t;
  for (const auto& kv : guesses ? guess_record : record) {
    t.right += kv.second.right;
    t.wrong += kv.second.wrong;
  }
  return t;
}

float TrustRecord::word() const {
  if (word_set_aside) return 0.f;
  if (truths + falsehoods == 0) return 1.f;
  return (static_cast<float>(truths) + 1.f) / (static_cast<float>(truths) + 3.f * static_cast<float>(falsehoods) + 1.f);
}

float TrustRecord::respect() const {
  const int dealings = asked + forced;
  if (dealings == 0) return 1.f;
  return static_cast<float>(asked) / static_cast<float>(dealings);
}

// ---------------------------------------------------------------- names

std::string Memory::trait(EntityId id, const std::string& key) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return "";
  const auto& e = tag(id);
  if (!e.resident()) {  // on disk (Quest 6): the tag's summary holds what the body would say
    for (QualityId q : e.tag_summary) {
      const auto& r = qs.rec(q);
      if (r.key == key && !r.numeric) return r.tag;
    }
    return "";
  }
  int best = 0;
  std::string tag;
  for (const auto& kv : e.qualities()) {
    const auto& r = qs.rec(kv.first);
    if (r.key != key || r.numeric) continue;
    if (kv.second > best) {
      best = kv.second;
      tag = r.tag;
    }
  }
  return tag;
}

bool Memory::has_trait(EntityId id, const std::string& key, const std::string& tag) const {
  return trait(id, key) == tag;
}

float Memory::trait_num(EntityId id, const std::string& key, float none) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return none;
  const auto& e = tag(id);
  if (!e.resident()) {
    for (QualityId q : e.tag_summary) {
      const auto& r = qs.rec(q);
      if (r.key == key && r.numeric) return r.num;
    }
    return none;
  }
  int best = 0;
  float v = none;
  for (const auto& kv : e.qualities()) {
    const auto& r = qs.rec(kv.first);
    if (r.key != key || !r.numeric) continue;
    if (kv.second > best) {
      best = kv.second;
      v = r.num;
    }
  }
  return v;
}

static std::string base_name(const Memory& m, EntityId id) {
  const auto& e = m.tag(id);
  if (e.person) {
    std::string face = m.trait(id, "face");
    if (face.empty()) return "someone";
    face[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(face[0])));
    return face;
  }
  const std::string kind = m.trait(id, "kind");
  if (kind == "dock") return "dock";
  const std::string shape = m.trait(id, "shape");
  // Quest 16: the name of its kind, once she has one (read or told), in
  // place of the word for its shape. (q40: and stairs are the stairs,
  // whatever her eyes make of their shape: on the headset the stairs' post is
  // an upright grey thing to them, and her q39 run called her records of
  // the stairs "the third grey figure" and "the grey figure #300".)
  std::string noun = !e.called.empty()    ? e.called
                     : kind == "stairs"   ? "stairs"
                     : shape == "box"     ? "box"
                     : shape == "round"   ? "ball"
                     : shape == "flat"    ? "flat thing"
                     : shape == "upright" ? "figure"
                     : shape == "long"    ? "long thing"
                     : (!kind.empty() && kind != "object") ? kind
                                                            : "thing";
  std::string adj;
  const float temp = m.trait_num(id, "temperature", -1.f);
  if (temp >= 0.75f) adj += "hot ";
  else if (temp >= 0.f && temp <= 0.22f) adj += "cool ";
  const float size = m.trait_num(id, "size", -1.f);
  if (size >= 0.8f) adj += "big ";
  else if (size >= 0.f && size <= 0.25f) adj += "small ";
  const std::string color = m.trait(id, "color");
  if (!color.empty()) adj += color + " ";
  return adj + noun;
}

std::string Memory::name_of(EntityId id, bool definite) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return "something";
  const auto& e = tag(id);
  const std::string base = base_name(*this, id);
  if (e.person) return base;
  if (base == "dock") return "the dock";
  // Others with the same name are told apart by the order Tifa met them.
  int rank = 0, same = 0;
  for (const auto& o : entities) {
    if (o.person || o.id == id || o.seen == 0 || o.same_as != kNoEntity) continue;
    if (base_name(*this, o.id) != base) continue;
    same++;
    if (o.id < id) rank++;
  }
  std::string article = definite ? "the " : (std::string("aeiou").find(base[0]) != std::string::npos ? "an " : "a ");
  if (same == 0) return article + base;
  static const char* ordinals[] = {"first", "second", "third", "fourth", "fifth", "sixth"};
  if (rank < 6) return "the " + std::string(ordinals[rank]) + " " + base;
  return "the " + base + " #" + std::to_string(id);
}

QualitySet EntityRecord::stable() const {
  if (!resident()) return tag_stable;  // on disk (Quest 6): the tag keeps every quality on record
  QualitySet s;
  for (const auto& kv : body().qualities) s.push_back(kv.first);
  std::sort(s.begin(), s.end());
  return s;
}

EntityId Memory::new_entity(bool person) {
  EntityRecord r;
  r.id = static_cast<EntityId>(entities.size());
  r.person = person;
  entities.push_back(r);
  return r.id;
}

float Memory::specificity(QualityId q) const {
  const float n = static_cast<float>(entities.size());
  if (n < 2.f) return 1.f;
  auto it = carriers.find(q);
  const float c = it == carriers.end() ? 0.f : static_cast<float>(it->second);
  // Inverse document frequency, normalised to 0..1, then sharpened so that a
  // quality shared by half of everything carries little fear on its own.
  const float idf = clamp01(std::log((n + 1.f) / (c + 0.5f)) / std::log(n + 1.f));
  return idf * idf;
}

float Memory::quality_fear_max(const QualitySet& q) const {
  float m = 0.f;
  for (QualityId id : q) {
    auto it = qfear.find(id);
    if (it != qfear.end()) m = std::max(m, it->second.fear * specificity(id));
  }
  return m;
}

float Memory::quality_fear_mean(const QualitySet& q) const {
  if (q.empty()) return 0.f;
  float t = 0.f;
  for (QualityId id : q) {
    auto it = qfear.find(id);
    if (it != qfear.end()) t += it->second.fear * specificity(id);
  }
  return t / static_cast<float>(q.size());
}

std::vector<Recall> Memory::recall(const QualitySet& q, Act act, float min_sim, int k) const {
  std::vector<Recall> out;
  for (size_t i = 0; i < experiences.size(); ++i) {
    const auto& e = experiences[i];
    if (e.act != act) continue;
    const float sim = set_similarity(qs, q, e.q);
    if (sim < min_sim) continue;
    Recall r;
    r.idx = static_cast<int>(i);
    r.sim = sim;
    r.weight = sim * e.reliability * std::sqrt(static_cast<float>(e.count));
    out.push_back(r);
  }
  std::sort(out.begin(), out.end(), [](const Recall& a, const Recall& b) { return a.weight > b.weight; });
  if (static_cast<int>(out.size()) > k) out.resize(static_cast<size_t>(k));
  return out;
}

static bool same_outcome(const Experience& a, const Experience& b) {
  const bool sign_a = a.reward >= 0.f, sign_b = b.reward >= 0.f;
  // (Quest 14: and the thing did the same under her hand; 0 on both sides for every act but a push.)
  return sign_a == sign_b && std::fabs(a.reward - b.reward) < 0.15f && std::fabs(a.d_pain - b.d_pain) < 0.2f && a.did == b.did;
}

const char* did_words(int did) {
  switch (did) {
    case kDidStay: return "stayed where it was";
    case kDidGive: return "gave and stayed where I pushed it";
    case kDidGoOn: return "went on from my hand";
    case kDidComeBack: return "tipped and came back";
    default: return "did nothing I could tell";
  }
}

const char* did_expect(int did) {
  switch (did) {
    case kDidStay: return "stay where it is";
    case kDidGive: return "give and stay where I push it";
    case kDidGoOn: return "go on from my hand";
    case kDidComeBack: return "tip and come back";
    default: return "do I do not know what";
  }
}

int Memory::store(const Experience& e, float dup_sim) {
  for (size_t i = 0; i < experiences.size(); ++i) {
    auto& x = experiences[i];
    if (x.act != e.act || x.imagined != e.imagined) continue;
    if (set_similarity(qs, x.q, e.q) < dup_sim) continue;
    if (!same_outcome(x, e)) continue;
    // Duplicate: accumulate instead of storing again.
    const float old_mean = x.reward;
    x.count += 1;
    x.reward += (e.reward - x.reward) / static_cast<float>(x.count);
    x.m2 += (e.reward - old_mean) * (e.reward - x.reward);
    for (int d = 0; d < kDriveCount; ++d) x.d_drive[d] += (e.d_drive[d] - x.d_drive[d]) / static_cast<float>(x.count);
    for (int f = 0; f < kFearCount; ++f) x.d_fear[f] += (e.d_fear[f] - x.d_fear[f]) / static_cast<float>(x.count);
    x.d_pain += (e.d_pain - x.d_pain) / static_cast<float>(x.count);
    if (e.heft >= 0.f) x.heft = x.heft < 0.f ? e.heft : x.heft + (e.heft - x.heft) / static_cast<float>(x.count);  // Quest 14
    x.intensity = std::max(x.intensity, e.intensity);
    x.last = e.last;
    for (const auto& w : e.worlds) x.worlds[w.first] += w.second;
    return static_cast<int>(i);
  }
  experiences.push_back(e);
  return static_cast<int>(experiences.size() - 1);
}

SleepReport Memory::consolidate() {
  SleepReport rep;
  // 1. Emotional charge decays; content stays.
  for (auto& e : experiences) e.intensity *= 0.8f;

  // 2. Merge near-duplicates (same act, near-identical qualities, same outcome).
  for (size_t i = 0; i < experiences.size(); ++i) {
    for (size_t j = i + 1; j < experiences.size();) {
      auto& a = experiences[i];
      auto& b = experiences[j];
      if (a.act == b.act && a.imagined == b.imagined && set_similarity(qs, a.q, b.q) >= 0.9f &&
          same_outcome(a, b)) {
        const int n = a.count + b.count;
        a.reward = (a.reward * a.count + b.reward * b.count) / static_cast<float>(n);
        for (int d = 0; d < kDriveCount; ++d)
          a.d_drive[d] = (a.d_drive[d] * a.count + b.d_drive[d] * b.count) / static_cast<float>(n);
        for (int f = 0; f < kFearCount; ++f)
          a.d_fear[f] = (a.d_fear[f] * a.count + b.d_fear[f] * b.count) / static_cast<float>(n);
        a.d_pain = (a.d_pain * a.count + b.d_pain * b.count) / static_cast<float>(n);
        a.count = n;
        a.intensity = std::max(a.intensity, b.intensity);
        a.last = std::max(a.last, b.last);
        for (const auto& w : b.worlds) a.worlds[w.first] += w.second;
        experiences.erase(experiences.begin() + static_cast<long>(j));
        rep.merged++;
      } else {
        ++j;
      }
    }
  }

  // 3. Prune weak memories that something else already covers. A memory is
  //    weak if it happened once, mattered little and predicted poorly. It is
  //    covered if another memory of the same act and outcome sign is similar.
  //    Unique memories are protected whatever their strength.
  std::vector<Experience> kept;
  for (size_t i = 0; i < experiences.size(); ++i) {
    const auto& e = experiences[i];
    const bool weak = (e.count == 1 && std::fabs(e.reward) < 0.05f && e.reliability < 0.5f && e.intensity < 0.1f) ||
                      (e.imagined && e.reliability < 0.3f);
    bool covered = false;
    if (weak) {
      for (size_t j = 0; j < experiences.size(); ++j) {
        if (i == j) continue;
        const auto& o = experiences[j];
        if (o.act == e.act && (o.reward >= 0.f) == (e.reward >= 0.f) && set_similarity(qs, o.q, e.q) >= 0.6f) {
          covered = true;
          break;
        }
      }
    }
    if (weak && covered) {
      rep.pruned++;
    } else {
      if (weak) rep.protected_unique++;
      kept.push_back(e);
    }
  }
  experiences.swap(kept);

  char buf[128];
  std::snprintf(buf, sizeof buf, "sleep: merged %d, pruned %d, protected %d unique, %zu memories remain",
                rep.merged, rep.pruned, rep.protected_unique, experiences.size());
  rep.log.push_back(buf);
  return rep;
}

int Memory::self_play(Tick since, float match_threshold, int max_new) {
  int made = 0;
  const size_t n_real = experiences.size();
  for (size_t i = 0; i < n_real && made < max_new; ++i) {
    const Experience real = experiences[i];  // copy: the vector grows below
    if (real.imagined || real.last < since || real.entity == kNoEntity) continue;
    // 1. The same act on other known things that are alike: what happened
    //    with this one is Tifa's best guess for those.
    for (const auto& other : entities) {
      if (made >= max_new) break;
      if (other.id == real.entity || other.person) continue;
      const QualitySet oq = other.stable();
      const float sim = set_similarity(qs, oq, real.q);
      if (sim < match_threshold) continue;
      bool already = false;
      for (const auto& x : experiences)
        if (x.entity == other.id && x.act == real.act) already = true;
      if (already) continue;
      Experience im = real;
      im.q = oq;
      im.entity = other.id;
      im.imagined = true;
      im.reliability = 0.5f * sim;
      im.count = 1;
      im.m2 = 0.f;
      im.intensity = real.intensity * sim * 0.5f;
      im.reward = real.reward * sim;
      for (int d = 0; d < kDriveCount; ++d) im.d_drive[d] *= sim;
      for (int f = 0; f < kFearCount; ++f) im.d_fear[f] *= sim;
      im.d_pain *= sim;
      experiences.push_back(im);
      made++;
    }
    // 2. Other acts on the same thing, where the rest of memory has a
    //    confident view (at least two real matches).
    static const Act alts[] = {Act::Touch, Act::TouchCarefully, Act::Approach};
    for (Act alt : alts) {
      if (made >= max_new) break;
      if (alt == real.act) continue;
      bool already = false;
      for (const auto& x : experiences)
        if (x.entity == real.entity && x.act == alt) already = true;
      if (already) continue;
      const auto matches = recall(real.q, alt, match_threshold, 5);
      int real_matches = 0;
      for (const auto& m : matches)
        if (!experiences[static_cast<size_t>(m.idx)].imagined) real_matches++;
      if (real_matches < 2) continue;
      Experience im;
      im.q = real.q;
      im.entity = real.entity;
      im.act = alt;
      im.worlds = real.worlds;  // dreamt from a memory of that world
      float wsum = 0.f;
      for (const auto& m : matches) {
        const auto& e = experiences[static_cast<size_t>(m.idx)];
        for (int d = 0; d < kDriveCount; ++d) im.d_drive[d] += m.weight * e.d_drive[d];
        for (int f = 0; f < kFearCount; ++f) im.d_fear[f] += m.weight * e.d_fear[f];
        im.d_pain += m.weight * e.d_pain;
        im.reward += m.weight * e.reward;
        wsum += m.weight;
      }
      if (wsum <= 0.f) continue;
      for (int d = 0; d < kDriveCount; ++d) im.d_drive[d] /= wsum;
      for (int f = 0; f < kFearCount; ++f) im.d_fear[f] /= wsum;
      im.d_pain /= wsum;
      im.reward /= wsum;
      im.imagined = true;
      im.reliability = 0.5f;
      im.intensity = std::fabs(im.reward) * 0.5f;
      im.first = im.last = real.last;
      im.place = real.place;
      experiences.push_back(im);
      made++;
    }
  }
  return made;
}

// ---------------------------------------------------------------- slow learner

bool SlowLearner::predict(Act act, const QualitySet& q, float out[kOutcomes]) const {
  auto it = fits.find(static_cast<int>(act));
  if (it == fits.end() || it->second.samples < 2) return false;
  const SlowFit& f = it->second;
  for (int k = 0; k < kOutcomes; ++k) out[k] = f.bias[static_cast<size_t>(k)];
  for (QualityId id : q) {
    auto w = f.w.find(id);
    if (w == f.w.end()) continue;  // a quality it has never seen says nothing
    for (int k = 0; k < kOutcomes; ++k) out[k] += w->second[static_cast<size_t>(k)];
  }
  // Fears: it may warn, never reassure. Pain: never negative.
  for (int fk = 0; fk < kFearCount; ++fk) out[kDriveCount + fk] = std::min(0.f, out[kDriveCount + fk]);
  out[kOutcomes - 1] = std::max(0.f, out[kOutcomes - 1]);
  return true;
}

int SlowLearner::samples(Act act) const {
  auto it = fits.find(static_cast<int>(act));
  return it == fits.end() ? 0 : it->second.samples;
}

int Memory::fit_slow() {
  // Ridge regression by plain gradient descent, one model per act, on sparse
  // one-hot quality features. Memory is small (tens to hundreds of
  // experiences), so this takes a few milliseconds during sleep.
  std::map<int, std::vector<size_t>> by_act;
  for (size_t i = 0; i < experiences.size(); ++i) by_act[static_cast<int>(experiences[i].act)].push_back(i);
  slow.fits.clear();  // a fit is only ever as current as the memory it came from
  int fitted = 0;
  for (const auto& kv : by_act) {
    if (kv.second.size() < 2) continue;
    SlowFit f;
    f.bias.assign(static_cast<size_t>(kOutcomes), 0.f);
    std::vector<float> target(static_cast<size_t>(kOutcomes));
    const float lr = 0.05f, l2 = 0.01f;
    for (int epoch = 0; epoch < 200; ++epoch) {
      for (size_t i : kv.second) {
        const Experience& e = experiences[i];
        const float weight = std::min(3.f, std::sqrt(static_cast<float>(e.count))) * e.reliability;
        if (weight <= 0.f) continue;
        for (int d = 0; d < kDriveCount; ++d) target[static_cast<size_t>(d)] = e.d_drive[d];
        for (int fk = 0; fk < kFearCount; ++fk) target[static_cast<size_t>(kDriveCount + fk)] = e.d_fear[fk];
        target[static_cast<size_t>(kOutcomes - 1)] = e.d_pain;
        float pred[kOutcomes];
        for (int k = 0; k < kOutcomes; ++k) pred[k] = f.bias[static_cast<size_t>(k)];
        for (QualityId id : e.q) {
          auto& w = f.w[id];
          if (w.empty()) w.assign(static_cast<size_t>(kOutcomes), 0.f);
          for (int k = 0; k < kOutcomes; ++k) pred[k] += w[static_cast<size_t>(k)];
        }
        const float scale = lr * weight / (1.f + static_cast<float>(e.q.size()));
        for (int k = 0; k < kOutcomes; ++k) {
          const float err = pred[k] - target[static_cast<size_t>(k)];
          f.bias[static_cast<size_t>(k)] -= scale * err;
          for (QualityId id : e.q) {
            auto& wk = f.w[id][static_cast<size_t>(k)];
            wk -= scale * (err + l2 * wk);
          }
        }
      }
    }
    f.samples = static_cast<int>(kv.second.size());
    slow.fits[kv.first] = f;
    fitted++;
  }
  return fitted;
}

bool Memory::carries(EntityId id, const QualitySet& about) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size()) || about.empty()) return false;
  const QualitySet have = tag(id).stable();  // every quality on record, from the tag when the body is on disk
  for (QualityId want : about) {
    const auto& w = qs.rec(want);
    bool found = false;
    for (QualityId hq : have) {
      const auto& h = qs.rec(hq);
      if (h.key != w.key || h.numeric != w.numeric) continue;
      if (w.numeric ? std::fabs(h.num - w.num) <= 0.1f + 1e-4f : h.tag == w.tag) {
        found = true;
        break;
      }
    }
    if (!found) return false;
  }
  return true;
}

float Memory::key_similarity(const QualitySet& a, const QualitySet& b, const std::string& key) const {
  QualityId qa = -1, qb = -1;
  for (QualityId id : a)
    if (qs.rec(id).key == key) qa = id;
  for (QualityId id : b)
    if (qs.rec(id).key == key) qb = id;
  if (qa < 0 || qb < 0) return -1.f;
  return qs.similarity(qa, qb);
}

std::string Memory::describe_kind(const QualitySet& about) const {
  std::string adj, noun, with;
  for (QualityId id : about) {
    const auto& r = qs.rec(id);
    if (r.key == "temperature" && r.numeric) adj += r.num >= 0.75f ? "hot " : (r.num <= 0.22f ? "cool " : "");
    else if (r.key == "size" && r.numeric) adj += r.num >= 0.8f ? "big " : (r.num <= 0.25f ? "small " : "");
    else if (r.key == "color" && !r.numeric) adj += r.tag + " ";
    else if (r.key == "shape" && !r.numeric)
      noun = r.tag == "box" ? "boxes" : r.tag == "round" ? "balls" : r.tag == "flat" ? "flat things" : r.tag == "upright" ? "figures" : r.tag + " things";
    else if (r.key == "kind" && !r.numeric) {
      if (noun.empty()) noun = r.tag == "dock" ? "docks" : r.tag == "person" ? "people" : "";
    } else if (!r.numeric) with += (with.empty() ? " with " : " and ") + r.key + " " + r.tag;
  }
  if (noun.empty()) noun = "things";
  return adj + noun + with;
}

// More than one of a kind, in words: "stoves", "benches", "coat stands".
std::string plural_of(const std::string& kind) {
  if (kind.empty()) return "things";
  const size_t n = kind.size();
  auto ends = [&](const char* tail) {
    const std::string t = tail;
    return n >= t.size() && kind.compare(n - t.size(), t.size(), t) == 0;
  };
  if (ends("s") || ends("x") || ends("ch") || ends("sh")) return kind + "es";
  if (ends("y") && n >= 2 && std::string("aeiou").find(kind[n - 2]) == std::string::npos) return kind.substr(0, n - 1) + "ies";
  return kind + "s";
}

bool Memory::fits(EntityId id, const PossibleTruth& r) const {
  if (r.kind.empty()) return carries(id, r.about);
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return false;
  return tag(id).called == r.kind;
}

std::string Memory::describe(const PossibleTruth& r) const { return r.kind.empty() ? describe_kind(r.about) : plural_of(r.kind); }

std::string Memory::describe_entity(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return "#?";
  const auto& e = entity(id);
  std::ostringstream os;
  os << "#" << id << " " << name_of(id) << (e.person ? " (person)" : "") << " {";
  bool first = true;
  for (const auto& kv : e.qualities()) {
    if (!first) os << ", ";
    first = false;
    os << qs.label(kv.first);
  }
  os << "}";
  if (e.person && !e.current_state().empty()) os << " state=" << e.current_state();
  if (e.specific_fear > 0.f) {
    char buf[32];
    std::snprintf(buf, sizeof buf, " fear=%.2f", e.specific_fear);
    os << buf;
  }
  if (e.liking > 0.f) {
    char buf[32];
    std::snprintf(buf, sizeof buf, " liking=%.2f", e.liking);
    os << buf;
  }
  if (e.person && (e.trust().asked + e.trust().forced + e.trust().helped_me) > 0)
    os << " asked=" << e.trust().asked << " forced=" << e.trust().forced << " plugged-me-in=" << e.trust().helped_me;
  if (e.expected_right + e.expected_wrong > 0) os << " expected-right=" << e.expected_right << " wrong=" << e.expected_wrong;
  return os.str();
}

// ---------------------------------------------------------------- the store (Quest 6)

namespace {
bool g_store_strict = false;
long long g_body_faults = 0;
}  // namespace

void set_store_strict(bool strict) { g_store_strict = strict; }
bool store_strict() { return g_store_strict; }
long long body_faults() { return g_body_faults; }

static EntityBody& fault_body(EntityId id) {
  // A body read while it was on disk, not brought back first: a fault in the
  // code. In a strict run it stops here, so the test that found it says so.
  g_body_faults++;
  if (g_store_strict) {
    std::fprintf(stderr, "tifa: the body of #%d was read while it was in the store (not brought back first)\n", static_cast<int>(id));
    std::abort();
  }
  static EntityBody empty;
  empty = EntityBody();
  return empty;
}

EntityBody& EntityRecord::body() {
  EntityBody* b = body_.get();
  return b ? *b : fault_body(id);
}

const EntityBody& EntityRecord::body() const {
  const EntityBody* b = body_.get();
  return b ? *b : fault_body(id);
}

Memory::Memory() = default;
Memory::~Memory() = default;
Memory::Memory(Memory&&) noexcept = default;
Memory& Memory::operator=(Memory&&) noexcept = default;

const std::string& Memory::store_dir() const {
  static const std::string none;
  return store_ ? store_->dir() : none;
}

bool Memory::attach_store(const std::string& dir, std::string& err) {
  auto s = std::make_unique<MemoryStore>(dir);
  if (!s->open(err)) return false;
  store_ = std::move(s);
  store_tended_ = false;
  cached_floors_.clear();
  wanted_floors_.clear();
  visitors_.clear();
  return true;
}

void Memory::freeze_tag(EntityRecord& e) const {
  // What the tag keeps while the body is on disk: every quality on record,
  // and for each key (symbolic and numeric apart) the quality it is best
  // known by, chosen as `trait` and `trait_num` choose it (the most
  // reinforced, the first of a tie in the order of ids).
  const EntityBody& b = e.body();
  e.tag_stable.clear();
  e.tag_summary.clear();
  std::map<std::pair<std::string, bool>, std::pair<int, QualityId>> best;
  for (const auto& kv : b.qualities) {
    e.tag_stable.push_back(kv.first);
    const auto& r = qs.rec(kv.first);
    auto& slot = best[{r.key, r.numeric}];
    if (kv.second > slot.first) slot = {kv.second, kv.first};
  }
  std::sort(e.tag_stable.begin(), e.tag_stable.end());
  for (const auto& kv : best)
    if (kv.second.first > 0) e.tag_summary.push_back(kv.second.second);
  std::sort(e.tag_summary.begin(), e.tag_summary.end());
  e.tag_owner = b.trust.owner;
  e.tag_owner_claimed = b.trust.owner_claimed;
}

int Memory::resident_count() const {
  int n = 0;
  for (const auto& e : entities) n += e.resident() ? 1 : 0;
  return n;
}

std::set<int> Memory::floors_on_disk() const {
  std::set<int> f;
  for (const auto& e : entities)
    if (!e.resident()) f.insert(e.stored_on);
  return f;
}

bool Memory::put_away(EntityId id) {
  if (!store_ || id < 0 || id >= static_cast<EntityId>(entities.size())) return false;
  EntityRecord& e = entities[static_cast<size_t>(id)];
  if (!e.resident()) return false;
  const int f = home_floor(e);
  gone_floor_file(f);
  json::Value chunk;
  std::string err;
  long long bytes = 0;
  if (store_->read_floor(f, chunk, err, &bytes)) {
    stats_.reads++;
    stats_.bytes_read += bytes;
  } else if (!err.empty()) {
    return false;  // a floor file that cannot be read is not written over
  }
  json::Value bodies = chunk["bodies"];
  bodies.set(std::to_string(id), body_json(e.body()));
  chunk.set("bodies", bodies);
  if (!store_->write_floor(f, chunk, err, &bytes)) return false;
  stats_.writes++;
  stats_.bytes_written += bytes;
  freeze_tag(e);
  e.stored_on = f;
  e.body_.reset();
  stats_.put_away++;
  return true;
}

void Memory::gone_floor_file(int floor) const {
  // A floor's file gone from the store (deleted by hand) while bodies are
  // stored on that floor: they are rebuilt from their tags before a new file
  // is written there, so every body stored on a floor is in its file.
  if (store_->has_floor(floor)) return;
  for (const auto& e : entities)
    if (!e.resident() && e.stored_on == floor) {
      lose_floor_file(floor, "");
      return;
    }
}

int Memory::put_away_floor(int floor) {
  if (!store_) return 0;
  gone_floor_file(floor);
  std::vector<EntityId> going;
  for (const auto& e : entities)
    if (e.resident() && home_floor(e) == floor) going.push_back(e.id);
  cached_floors_.erase(floor);
  wanted_floors_.erase(floor);
  if (going.empty()) return 0;
  json::Value chunk;
  std::string err;
  long long bytes = 0;
  if (store_->read_floor(floor, chunk, err, &bytes)) {
    stats_.reads++;
    stats_.bytes_read += bytes;
  } else if (!err.empty()) {
    return 0;  // keep them in RAM rather than write over a file that cannot be read
  }
  json::Value bodies = chunk["bodies"];
  for (EntityId id : going) bodies.set(std::to_string(id), body_json(entities[static_cast<size_t>(id)].body()));
  chunk.set("bodies", bodies);
  if (!store_->write_floor(floor, chunk, err, &bytes)) return 0;  // written first: the bodies go only once they are on disk
  stats_.writes++;
  stats_.bytes_written += bytes;
  for (EntityId id : going) {
    EntityRecord& e = entities[static_cast<size_t>(id)];
    freeze_tag(e);
    e.stored_on = floor;
    e.body_.reset();
    stats_.put_away++;
  }
  visitors_.erase(std::remove_if(visitors_.begin(), visitors_.end(), [&](EntityId v) { return !entities[static_cast<size_t>(v)].resident(); }),
                  visitors_.end());
  stats_.floors_out++;
  return static_cast<int>(going.size());
}

void Memory::rebuild_from_tag(EntityRecord& e) const {
  // What the tag kept of the body: every quality on record (the one each key
  // is best known by counted above the rest, so it is still the one), and
  // the owner marks. Counts, a person's states and the rest of trust are lost.
  auto* b = new EntityBody();
  for (QualityId q : e.tag_stable) b->qualities[q] = 1;
  for (QualityId q : e.tag_summary) b->qualities[q] = 2;
  b->trust.owner = e.tag_owner;
  b->trust.owner_claimed = e.tag_owner_claimed;
  e.body_.reset(b);
  stats_.rebuilt++;
}

int Memory::lose_floor_file(int floor, const std::string& why) const {
  std::string kept;
  const std::string name = std::filesystem::path(store_->floor_path(floor)).filename().string();
  if (!why.empty()) {
    stats_.unreadable++;
    store_error_ = why + (store_->set_aside(floor, kept) ? "; set aside as " + kept : "; it could not be set aside (nothing will write over it)");
  } else {
    store_error_ = name + " is gone";
  }
  int n = 0;
  for (const auto& ce : entities)
    if (!ce.resident() && ce.stored_on == floor) {
      rebuild_from_tag(const_cast<EntityRecord&>(ce));  // the memory is the same, if less of it
      n++;
    }
  store_error_ += "; " + std::to_string(n) + (n == 1 ? " body" : " bodies") + " rebuilt from their tags";
  return n;
}

int Memory::bring_back_floor(int floor) const {
  if (!store_) return 0;
  wanted_floors_.erase(floor);
  bool any = false;
  for (const auto& e : entities)
    if (!e.resident() && e.stored_on == floor) any = true;
  if (!any) {
    cached_floors_.insert(floor);
    return 0;
  }
  json::Value chunk;
  std::string err;
  long long bytes = 0;
  if (store_->read_floor(floor, chunk, err, &bytes)) {
    stats_.reads++;
    stats_.bytes_read += bytes;
  } else {
    // Unreadable or gone (review, Quest 6): set aside, never written over,
    // and the bodies rebuilt from their tags rather than lost.
    const int n = lose_floor_file(floor, err);
    cached_floors_.insert(floor);
    stats_.floors_in++;
    return n;
  }
  const json::Value& bodies = chunk["bodies"];
  int n = 0;
  for (const auto& ce : entities) {
    if (ce.resident() || ce.stored_on != floor) continue;
    EntityRecord& e = const_cast<EntityRecord&>(ce);  // the cache is filled, the memory is the same
    const std::string key = std::to_string(e.id);
    e.body_.reset(new EntityBody());
    if (bodies.has(key)) body_from_json(bodies[key], *e.body_.get());
    else {
      fault_body(e.id);  // not in its floor's file: a fault in the code, counted
      rebuild_from_tag(e);
    }
    n++;
    stats_.brought_back++;
  }
  if (n > 0) stale_floors_.insert(floor);  // the file's copies are the RAM's now: dropped at the next save
  cached_floors_.insert(floor);
  stats_.floors_in++;
  return n;
}

// A debugging aid (TIFA_STORE_TRACE, GCC and Clang): where single fetches
// come from, printed at exit (addr2line names the functions). It found the
// code that read only a tag through entity() and so fetched far records
// every tick (Quest 6).
#if defined(__GNUC__) || defined(__clang__)
static std::map<void*, long> g_fetch_sites;
static void dump_fetch_sites() {
  for (const auto& kv : g_fetch_sites) std::fprintf(stderr, "fetch-site %p %ld\n", kv.first, kv.second);
}
static void note_fetch_site(void* where) {
  if (g_fetch_sites.empty()) std::atexit(dump_fetch_sites);
  g_fetch_sites[where]++;
}
#endif

bool Memory::bring_back(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return false;
  const EntityRecord& ce = entities[static_cast<size_t>(id)];
  if (ce.resident()) return true;
  EntityRecord& e = const_cast<EntityRecord&>(ce);
  if (!store_) {
    fault_body(id);
    e.body_.reset(new EntityBody());
    return false;
  }
  const int f = e.stored_on;
  if (store_tended_ && std::abs(f - store_floor_) <= store_radius_) return bring_back_floor(f) > 0 || e.resident();
  // From a floor not in the cache: this record alone, a visitor.
  if (std::getenv("TIFA_STORE_TRAP") != nullptr) std::abort();  // a debugging aid: stop at the first one
#if defined(__GNUC__) || defined(__clang__)
  if (std::getenv("TIFA_STORE_TRACE") != nullptr) note_fetch_site(__builtin_return_address(0));
#endif
  json::Value chunk;
  std::string err;
  long long bytes = 0;
  if (store_->read_floor(f, chunk, err, &bytes)) {
    stats_.reads++;
    stats_.bytes_read += bytes;
  } else {
    lose_floor_file(f, err);  // every body of that floor rebuilt from its tag, this one too
    return e.resident();
  }
  const std::string key = std::to_string(id);
  e.body_.reset(new EntityBody());
  const json::Value& bodies = chunk["bodies"];
  if (bodies.has(key)) {
    body_from_json(bodies[key], *e.body_.get());
  } else {
    fault_body(id);
    rebuild_from_tag(e);
  }
  stats_.fetched++;
  stale_floors_.insert(f);
  visitors_.push_back(id);
  return true;
}

void Memory::tend_store(int floor) {
  if (!store_) return;
  if (!store_tended_ || floor != store_floor_) {
    store_floor_ = floor;
    store_tended_ = true;
    // Out of the working set: put away, a floor at a time (visitors stay
    // until they are the oldest of too many).
    std::set<int> leaving;
    std::set<EntityId> visiting(visitors_.begin(), visitors_.end());
    for (const auto& e : entities)
      if (e.resident() && !visiting.count(e.id) && std::abs(home_floor(e) - floor) > store_radius_) leaving.insert(home_floor(e));
    for (int f : std::set<int>(cached_floors_))
      if (std::abs(f - floor) > store_radius_) leaving.insert(f);
    for (int f : leaving) put_away_floor(f);
    for (int f = floor - store_radius_; f <= floor + store_radius_; ++f)
      if (!cached_floors_.count(f)) wanted_floors_.insert(f);
  }
  // Into it: lazily, one floor a tick, her own first, then the nearest.
  if (!wanted_floors_.empty()) {
    int pick = *wanted_floors_.begin();
    for (int f : wanted_floors_)
      if (std::abs(f - floor) < std::abs(pick - floor)) pick = f;
    bring_back_floor(pick);
  }
  // Visitors: the oldest put back once there are too many.
  while (static_cast<int>(visitors_.size()) > kVisitors) {
    const EntityId v = visitors_.front();
    visitors_.erase(visitors_.begin());
    const EntityRecord& e = entities[static_cast<size_t>(v)];
    if (e.resident() && std::abs(home_floor(e) - floor) > store_radius_) put_away(v);
  }
}

void Memory::compact_store() const {
  if (!store_) return;
  const std::set<int> floors = stale_floors_;
  stale_floors_.clear();
  for (int f : floors) {
    json::Value chunk;
    std::string err;
    if (!store_->read_floor(f, chunk, err)) continue;
    const json::Value& bodies = chunk["bodies"];
    json::Value kept = json::Value::object();
    bool dropped = false;
    for (const auto& kv : bodies.fields()) {
      const long id = std::strtol(kv.first.c_str(), nullptr, 10);
      const bool theirs = id >= 0 && id < static_cast<long>(entities.size()) && !entities[static_cast<size_t>(id)].resident() &&
                          entities[static_cast<size_t>(id)].stored_on == f;
      if (theirs) kept.set(kv.first, kv.second);
      else dropped = true;
    }
    if (!dropped) continue;
    chunk.set("bodies", kept);
    long long bytes = 0;
    if (store_->write_floor(f, chunk, err, &bytes)) {
      stats_.writes++;
      stats_.bytes_written += bytes;
      stats_.compactions++;
    }
  }
}

// ---------------------------------------------------------------- kinds of things (Quest 17)

int Kind::did_all() const {
  int which = kDidNotKnown;
  for (int k = kDidStay; k <= kDidComeBack; ++k) {
    if (did[k] == 0) continue;
    if (which != kDidNotKnown) return kDidNotKnown;  // they differ: each instance's own
    which = k;
  }
  return which;
}

void Memory::kind_keys(EntityId id, std::string& basic, std::string& specific, std::string& basic_name, std::string& specific_name) const {
  const auto& e = tag(id);
  basic.clear();
  specific.clear();
  basic_name.clear();
  specific_name.clear();
  if (e.person) {
    basic = "k:person";
    basic_name = "person";
    return;
  }
  const std::string kind = trait(id, "kind"), shape = trait(id, "shape");
  if (kind == "dock" || kind == "stairs") {  // one of a kind to her eyes, whatever a corner makes of its shape
    basic = "k:" + kind;
    basic_name = kind;
    specific = basic + "||";
    specific_name = kind;
    return;
  }
  // The same words base_name gives a thing, without what only a close look
  // tells (its warmth is the instance's own, never the kind's).
  const std::string noun = !e.called.empty()    ? e.called
                           : shape == "box"     ? "box"
                           : shape == "round"   ? "ball"
                           : shape == "flat"    ? "flat thing"
                           : shape == "upright" ? "figure"
                           : shape == "long"    ? "long thing"
                           : (!kind.empty() && kind != "object") ? kind
                                                                  : "thing";
  basic = !e.called.empty() ? "n:" + e.called : "k:" + kind + "|" + shape;
  basic_name = noun;
  const float size = trait_num(id, "size", -1.f);
  const std::string sized = size >= 0.8f ? "big" : (size >= 0.f && size <= 0.25f) ? "small" : "";
  const std::string color = trait(id, "color");
  specific = basic + "|" + color + "|" + sized;
  specific_name = (sized.empty() ? "" : sized + " ") + (color.empty() ? "" : color + " ") + noun;
}

int Memory::kind_id(const std::string& key, int level, const std::string& name) const {
  auto it = kind_ids_.find(key);
  if (it != kind_ids_.end()) return it->second;
  Kind k;
  k.id = static_cast<int>(kinds_.size());
  k.level = level;
  k.key = key;
  k.name = name;
  kinds_.push_back(k);
  kind_ids_[key] = k.id;
  return k.id;
}

void Memory::sort_kinds() const {
  kinds_stale = false;
  for (auto& k : kinds_) {
    const int id = k.id, level = k.level;
    const std::string key = k.key, name = k.name;
    k = Kind{};
    k.id = id;
    k.level = level;
    k.key = key;
    k.name = name;
  }
  std::string bk, sk, bn, sn;
  for (const auto& e : entities) {
    e.kind = -1;
    if (e.seen == 0 || e.same_as != kNoEntity) continue;
    kind_keys(e.id, bk, sk, bn, sn);
    const int b = kind_id(bk, 1, bn);
    const int s = e.person ? -1 : kind_id(sk, 0, sn);
    e.kind = e.person ? b : s;
    kinds_[static_cast<size_t>(b)].named = bk.compare(0, 2, "n:") == 0;
    if (s >= 0) kinds_[static_cast<size_t>(s)].parent = b;
    for (int at : {s, b}) {
      if (at < 0) continue;
      Kind& k = kinds_[static_cast<size_t>(at)];
      k.members++;
      if (e.person) {
        if (e.moves > 0) k.movers++;
        continue;
      }
      if (e.hurt_count > 0) k.hurt++;
      else if (e.touched > 0) k.fine++;
      if (e.pushed > 0 && e.did >= kDidStay && e.did <= kDidComeBack) {
        k.did[e.did]++;
        k.pushed++;
        if (e.heft >= 0.f && !e.heft_least) {
          k.heft_sum += e.heft;
          k.heft_n++;
        }
      }
      if ((moves_seen_only ? (std::max)(0, e.moves - e.missed) : e.moves) >= 2) k.movers++;  // once may be her eyes (Quest 28: what she saw)
    }
  }
  // Above the basic kinds: a name she read for what it is a kind of, else
  // her own class by what its instances do.
  const size_t n = kinds_.size();
  for (size_t i = 0; i < n; ++i) {
    if (kinds_[i].level != 1 || kinds_[i].members == 0) continue;
    std::string cls;
    {
      const Kind& k = kinds_[i];
      const int pushes = k.did[kDidStay] + k.did[kDidGive] + k.did[kDidGoOn] + k.did[kDidComeBack];
      if (k.key == "k:dock" || k.key == "k:stairs") cls = "a place";
      else if (k.key == "k:person") cls = "moves by itself";
      else if (k.hurt > 0 && 2 * k.hurt >= k.hurt + k.fine) cls = "hurts";
      else if (k.movers > 0 && 2 * k.movers >= k.members) cls = "moves by itself";
      else if (pushes > 0 && 2 * k.did[kDidStay] > pushes) cls = "stays where it is";
      else if (pushes > 0) cls = "gives to a push";
    }
    kinds_[i].cls = cls;
    std::string is;
    if (kinds_[i].named)
      for (const auto& note : kind_notes) {
        if (note.dropped || note.key != "is" || "n:" + note.kind != kinds_[i].key) continue;
        const auto src = sources.find(note.site);
        if (src != sources.end() && src->second.set_aside) continue;
        is = note.value;
        break;
      }
    int top = -1;
    if (!is.empty()) {
      top = kind_id("is:" + is, 2, is);
      kinds_[static_cast<size_t>(top)].named = true;
    } else if (!cls.empty()) {
      top = kind_id("does:" + cls, 2,
                    cls == "a place"             ? "places"
                    : cls == "moves by itself"   ? "things that move by themselves"
                    : cls == "hurts"             ? "things that hurt"
                    : cls == "stays where it is" ? "things that stay where they are"
                                                 : "things that give to a push");
    }
    kinds_[i].parent = top;
    if (top < 0) continue;
    Kind& t = kinds_[static_cast<size_t>(top)];
    const Kind k = kinds_[i];
    t.members += k.members;
    t.fine += k.fine;
    t.hurt += k.hurt;
    t.pushed += k.pushed;
    t.movers += k.movers;
    t.heft_sum += k.heft_sum;
    t.heft_n += k.heft_n;
    for (int d = 0; d < 5; ++d) t.did[d] += k.did[d];
  }
}

const Kind* Memory::specific_of(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return nullptr;
  const auto& ks = kinds();
  const auto& e = tag(id);
  if (e.person || e.kind < 0) return nullptr;
  return &ks[static_cast<size_t>(e.kind)];
}

const Kind* Memory::basic_of(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return nullptr;
  const auto& ks = kinds();
  const auto& e = tag(id);
  if (e.kind < 0) return nullptr;
  const Kind& k = ks[static_cast<size_t>(e.kind)];
  if (k.level == 1) return &k;
  return k.parent >= 0 ? &ks[static_cast<size_t>(k.parent)] : nullptr;
}

const Kind* Memory::top_of(EntityId id) const {
  const Kind* b = basic_of(id);
  return b && b->parent >= 0 ? &kinds()[static_cast<size_t>(b->parent)] : nullptr;
}

bool Memory::whole(EntityId id) const {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return false;
  const auto& e = tag(id);
  return e.person || id == dock || e.hurt_count > 0;
}

std::string Memory::odd_about(EntityId id) const {
  const Kind* k = specific_of(id);
  if (!k || k->members < 2) return "";
  const auto& e = tag(id);
  std::string odd;
  auto add = [&](const std::string& w) { odd += (odd.empty() ? "" : "; ") + w; };
  const float temp = trait_num(id, "temperature", -1.f);
  if (temp >= 0.75f) add("it is hot");
  if (e.hurt_count > 0 && k->fine > 0) add("it hurt me, and others of its kind did not");
  if (e.pushed > 0 && e.did != kDidNotKnown && k->pushed > 1 && k->did[e.did] * 2 < k->pushed) add(std::string("it ") + did_words(e.did) + " when I pushed it, unlike most");
  if ((moves_seen_only ? (std::max)(0, e.moves - e.missed) : e.moves) >= 2 && k->movers * 2 < k->members) add("it moves, and most do not");
  return odd;
}

bool Memory::merge_into(EntityId from, EntityId to) {
  if (from == to || from < 0 || to < 0 || from >= static_cast<EntityId>(entities.size()) || to >= static_cast<EntityId>(entities.size())) return false;
  EntityRecord& a = entity(from);
  EntityRecord& b = entity(to);
  if (a.person || b.person || a.same_as != kNoEntity || b.same_as != kNoEntity) return false;
  for (const auto& kv : a.qualities()) {
    int& n = b.qualities()[kv.first];
    auto c = carriers.find(kv.first);
    if (n > 0 && c != carriers.end() && c->second > 0) c->second--;  // one thing carries it now, not two
    n += kv.second;
  }
  a.qualities().clear();
  // q45h: a copy merged away before (never seen since: no sighting, its place 0, 0) is no later sighting.
  if (a.last_seen > b.last_seen && !(copies_keep_place && a.seen == 0)) {
    b.last_seen = a.last_seen;
    b.lx = a.lx;
    b.ly = a.ly;
    if (a.last_place >= 0) b.last_place = a.last_place;
  }
  b.seen += a.seen;
  b.close_looks += a.close_looks;
  b.touched += a.touched;
  b.hurt_count += a.hurt_count;
  b.stay_put = (std::max)(a.stay_put, b.stay_put);  // a copy was made by her eyes or her rooms, not by the thing moving
  const int seen_a = a.moves - a.missed, seen_b = b.moves - b.missed;  // Quest 28: what each was seen to move, kept with the fewer moves
  b.moves = (std::min)(a.moves, b.moves);
  b.missed = (std::max)(0, b.moves - (std::min)(seen_a, seen_b));
  b.specific_fear = (std::max)(a.specific_fear, b.specific_fear);
  b.liking = (std::max)(a.liking, b.liking);
  b.expected_right += a.expected_right;
  b.expected_wrong += a.expected_wrong;
  if (a.pushed > 0 && (b.pushed == 0 || b.did == kDidNotKnown)) {
    b.did = a.did;
    b.heft = a.heft;
    b.heft_least = a.heft_least;
    b.heft_sure = a.heft_sure;
  }
  b.pushed += a.pushed;
  b.pressed = (std::max)(a.pressed, b.pressed);
  b.grasps += a.grasps;  // Quest 22
  b.held_n += a.held_n;
  b.slips += a.slips;
  b.too_heavy = b.too_heavy || a.too_heavy;
  b.too_big = b.too_big || a.too_big;
  b.stuck = b.stuck || a.stuck;
  if (b.lift < 0.f) b.lift = a.lift;
  b.used += a.used;
  if (b.does.empty()) b.does = a.does;
  if (b.state_seen.empty()) b.state_seen = a.state_seen;
  if (b.suspected == kNoEntity && !b.verified_not) b.suspected = a.suspected == to ? kNoEntity : a.suspected;
  b.verified_not = b.verified_not || a.verified_not;
  for (const auto& c : a.claims) b.claims.push_back(c);
  b.warned.insert(a.warned.begin(), a.warned.end());
  if (b.called.empty() && !a.called.empty()) {
    b.called = a.called;
    b.called_from = a.called_from;
    b.called_by = a.called_by;
    b.called_share = a.called_share;
    b.called_sites = a.called_sites;
    b.called_tried = a.called_tried;
    b.called_confirmed = a.called_confirmed;
    b.like_of = a.like_of == to ? kNoEntity : a.like_of;  // Quest 19
    b.hand_told = a.hand_told;                            // 21 November: the name's sources come with it
    b.advisor_wrong = a.advisor_wrong;
    b.doubted = a.doubted;
    b.doubt_rival = a.doubt_rival;
    b.doubted_by = a.doubted_by;  // q45h
  }
  if (b.called_was.empty()) b.called_was = a.called_was;
  // Quest 19: what she asked her advisor of the copy is the thing's.
  b.asked = (std::max)(a.asked, b.asked);
  if (b.asked_as.empty()) {
    b.asked_as = a.asked_as;
    b.asked_at = a.asked_at;
    b.asked_hand = a.asked_hand;
  }
  b.carded = b.carded || a.carded;
  b.ask_due = (b.ask_due || a.ask_due) && !b.carded;
  if (b.advised_as.empty()) b.advised_as = a.advised_as;
  if (b.looked_as.empty()) b.looked_as = a.looked_as;
  if (!b.picture.empty() && !a.picture.empty() && a.study_due) pictures_merged++;
  if (b.picture.empty() && !a.picture.empty()) {
    b.picture = a.picture;
    b.pictured = a.pictured;
    b.studied = a.studied;
    b.study_due = a.study_due;
  }
  if (b.differs_on().empty()) b.differs_on() = a.differs_on();
  for (auto& x : experiences)
    if (x.entity == from) x.entity = to;
  for (auto& r : readings)
    if (r.tried_on.erase(from) > 0) r.tried_on.insert(to);
  for (auto& n : kind_notes)
    if (n.tried_on.erase(from) > 0) n.tried_on.insert(to);
  for (auto& o : entities) {
    if (o.suspected == from) o.suspected = to;
    if (o.same_as == from) o.same_as = to;  // a copy of the copy is a copy of the thing: never a copy of a copy
    if (o.like_of == from) o.like_of = o.id == to ? kNoEntity : to;  // Quest 19: named by the look of the copy: by the thing's
  }
  for (auto& kv : places) {
    auto& list = kv.second;
    bool has_to = false;
    for (const auto& entry : list) has_to = has_to || entry.id == to;
    for (size_t k = 0; k < list.size();) {
      if (list[k].id != from) {
        ++k;
        continue;
      }
      if (!has_to && kv.first == b.last_place) {
        list[k].id = to;  // its place there is the thing's
        has_to = true;
        ++k;
      } else {
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
      }
    }
  }
  // What is left of the copy: a number that stands for nothing.
  const EntityId keep = a.id;
  a = EntityRecord{};
  a.id = keep;
  a.same_as = to;
  a.last_place = -1;
  kinds_stale = true;
  return true;
}

bool Memory::merge_person(EntityId from, EntityId to) {
  if (from == to || from < 0 || to < 0 || from >= static_cast<EntityId>(entities.size()) || to >= static_cast<EntityId>(entities.size())) return false;
  EntityRecord& a = entity(from);
  EntityRecord& b = entity(to);
  if (!a.person || !b.person || a.same_as != kNoEntity || b.same_as != kNoEntity) return false;
  for (const auto& kv : a.qualities()) {
    int& n = b.qualities()[kv.first];
    auto c = carriers.find(kv.first);
    if (n > 0 && c != carriers.end() && c->second > 0) c->second--;  // one person carries it now, not two
    n += kv.second;
  }
  a.qualities().clear();
  // Where they are and how they are: as the later of the two sightings had it.
  if (a.last_seen > b.last_seen) {
    b.last_seen = a.last_seen;
    b.lx = a.lx;
    b.ly = a.ly;
    if (a.last_place >= 0) b.last_place = a.last_place;
    if (!a.current_state().empty()) b.current_state() = a.current_state();
  } else if (b.current_state().empty()) {
    b.current_state() = a.current_state();
  }
  b.seen += a.seen;
  b.close_looks += a.close_looks;
  b.touched += a.touched;
  b.hurt_count += a.hurt_count;
  b.moves = (std::max)(a.moves, b.moves);  // people move: that either was seen to is theirs
  b.specific_fear = (std::max)(a.specific_fear, b.specific_fear);
  b.liking = (std::max)(a.liking, b.liking);
  b.expected_right += a.expected_right;
  b.expected_wrong += a.expected_wrong;
  for (const auto& c : a.claims) b.claims.push_back(c);
  b.warned.insert(a.warned.begin(), a.warned.end());
  // Her dealings with the copy were dealings with them.
  for (const auto& kv : a.benign_states()) b.benign_states()[kv.first] += kv.second;
  b.usual_states().insert(a.usual_states().begin(), a.usual_states().end());
  if (b.differs_on().empty()) b.differs_on() = a.differs_on();
  if (b.last_surprise().empty()) b.last_surprise() = a.last_surprise();
  TrustRecord& tb = b.trust();
  const TrustRecord& ta = a.trust();
  tb.asked += ta.asked;
  tb.forced += ta.forced;
  tb.truths += ta.truths;
  tb.falsehoods += ta.falsehoods;
  tb.promises_kept += ta.promises_kept;
  tb.promises_broken += ta.promises_broken;
  tb.helped_me += ta.helped_me;
  tb.moved_when_asked += ta.moved_when_asked;
  tb.helped_others += ta.helped_others;
  tb.owned_up += ta.owned_up;
  tb.word_set_aside = tb.word_set_aside || ta.word_set_aside;
  tb.owner = tb.owner || ta.owner;
  tb.owner_claimed = (tb.owner_claimed || ta.owner_claimed) && !tb.owner;
  for (const auto& kv : ta.kinds) {
    Dealings& d = tb.kinds[kv.first];
    d.asked += kv.second.asked;
    d.forced += kv.second.forced;
  }
  for (auto& x : experiences)
    if (x.entity == from) x.entity = to;
  for (auto& o : entities) {
    if (o.suspected == from) o.suspected = to;
    if (o.same_as == from) o.same_as = to;  // never a copy of a copy
    if (o.like_of == from) o.like_of = to;
    if (o.called_by == from) o.called_by = to;  // the name they gave a thing is theirs
    for (auto& c : o.claims)
      if (c.person == from) c.person = to;  // and their word about it
    if (o.warned.erase(from) > 0) o.warned.insert(to);
  }
  for (auto& kv : places) {
    auto& list = kv.second;
    bool has_to = false;
    for (const auto& entry : list) has_to = has_to || entry.id == to;
    for (size_t k = 0; k < list.size();) {
      if (list[k].id != from) {
        ++k;
        continue;
      }
      if (!has_to && kv.first == b.last_place) {
        list[k].id = to;  // their place there is the person's
        has_to = true;
        ++k;
      } else {
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
      }
    }
  }
  // What is left of the copy: a number that stands for nothing.
  const EntityId keep = a.id;
  a = EntityRecord{};
  a.id = keep;
  a.same_as = to;
  a.last_place = -1;
  return true;
}

bool Memory::let_go_person(EntityId id) {
  if (id < 0 || id >= static_cast<EntityId>(entities.size())) return false;
  EntityRecord& a = entity(id);
  if (!a.person || a.same_as != kNoEntity) return false;
  for (const auto& kv : a.qualities()) {
    auto c = carriers.find(kv.first);
    if (kv.second > 0 && c != carriers.end() && c->second > 0) c->second--;  // nobody carries it for this record now
  }
  a.qualities().clear();
  for (auto& o : entities) {
    if (o.suspected == id) o.suspected = kNoEntity;
    if (o.like_of == id) o.like_of = kNoEntity;
    if (o.called_by == id) o.called_by = kNoEntity;
    o.warned.erase(id);
  }
  for (auto& kv : places) {
    auto& list = kv.second;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const PlaceEntry& e) { return e.id == id; }), list.end());
  }
  const EntityId keep = a.id;
  a = EntityRecord{};
  a.id = keep;
  a.last_place = -1;
  return true;
}

bool Memory::merge_rooms(PlaceId from, PlaceId to) {
  if (from == to) return false;
  Room* a = room(from);
  Room* b = room(to);
  if (a == nullptr || b == nullptr || a->floor != b->floor) return false;
  const Room ra = *a;  // a copy: the list of rooms changes below
  // The walls: what either knows. Where both know a side and they disagree,
  // the room reaches as far as either saw it, and goes round corners.
  bool odd = ra.irregular || b->irregular;
  auto side = [&](bool known, float at, bool& has, float& v, bool low) {
    if (!known) return;
    if (!has) {
      has = true;
      v = at;
      return;
    }
    if (std::fabs(at - v) > 0.5f) odd = true;
    v = low ? (std::min)(at, v) : (std::max)(at, v);
  };
  side(ra.has_x0, ra.x0, b->has_x0, b->x0, true);
  side(ra.has_y0, ra.y0, b->has_y0, b->y0, true);
  side(ra.has_x1, ra.x1, b->has_x1, b->x1, false);
  side(ra.has_y1, ra.y1, b->has_y1, b->y1, false);
  b->irregular = odd;
  b->corners += ra.corners;
  b->last_in = (std::max)(b->last_in, ra.last_in);
  b->ticks_in += ra.ticks_in;
  b->loop_said = b->loop_said && ra.loop_said;
  b->done_said = b->done_said && ra.done_said;
  // Its doorways, and where each leads. A doorway between the two leads back
  // into the room: it is not known where it leads (as one not been through),
  // so that a room is never made blind to a doorway by a merge.
  auto middle_gap = [](const Doorway& p, const Doorway& q) {
    return dist(0.5f * (p.x0 + p.x1), 0.5f * (p.y0 + p.y1), 0.5f * (q.x0 + q.x1), 0.5f * (q.y0 + q.y1));
  };
  if (b->door_to.size() < b->doors.size()) b->door_to.resize(b->doors.size(), -1);
  for (size_t k = 0; k < ra.doors.size(); ++k) {
    PlaceId beyond = ra.beyond(k);
    if (beyond == from || beyond == to) beyond = -1;
    size_t m = 0;
    while (m < b->doors.size() && middle_gap(b->doors[m], ra.doors[k]) >= 0.5f) ++m;
    if (m == b->doors.size()) {
      b->doors.push_back(ra.doors[k]);
      b->door_to.push_back(beyond);
    } else if (b->door_to[m] < 0) {
      b->door_to[m] = beyond;
    }
  }
  for (const auto& more_here : ra.more) {
    bool have = false;
    for (const auto& x : b->more) have = have || (x.kind == more_here.kind && dist(x.x, x.y, more_here.x, more_here.y) < 0.5f);
    if (!have) b->more.push_back(more_here);
  }
  for (const auto& w : ra.seen_walls) b->see_wall(w.along_x, w.at, w.lo, w.hi);
  for (size_t m = 0; m < b->door_to.size(); ++m)
    if (b->door_to[m] == from) b->door_to[m] = -1;  // its own doorways to the copy lead back into it
  for (auto& r : rooms)
    for (auto& p : r.door_to)
      if (p == from) p = r.place == to ? -1 : to;
  // Its list of things: each thing once, at the spot she saw it at last.
  auto fl = places.find(from);
  if (fl != places.end()) {
    std::vector<PlaceEntry> moved = fl->second;
    places.erase(fl);
    auto& list = places[to];
    for (const auto& e : moved) {
      bool have = false;
      for (auto& t : list) {
        if (t.id != e.id) continue;
        have = true;
        if (e.last_seen > t.last_seen) {
          t.x = e.x;
          t.y = e.y;
          t.last_seen = e.last_seen;
        }
        t.confirmed = t.confirmed || e.confirmed;
        t.missed = t.missed && e.missed;
        t.elsewhere = t.elsewhere && e.elsewhere;
        break;
      }
      if (!have) list.push_back(e);
    }
  }
  for (auto& e : entities)
    if (e.last_place == from) e.last_place = to;
  for (auto& x : experiences)
    if (x.place == from) x.place = to;
  auto named = place_names.find(from);
  if (named != place_names.end()) {
    if (!place_names.count(to)) place_names[to] = named->second;
    place_names.erase(named);
  }
  rooms.erase(std::remove_if(rooms.begin(), rooms.end(), [&](const Room& r) { return r.place == from; }), rooms.end());
  return true;
}

json::Value Memory::kinds_json() const {
  json::Value out = json::Value::array();
  for (const auto& k : kinds()) {
    json::Value jk = json::Value::object();
    jk.set("id", k.id).set("level", k.level).set("key", k.key).set("name", k.name).set("parent", k.parent).set("members", k.members);
    if (!k.cls.empty()) jk.set("class", k.cls);
    if (k.fine > 0) jk.set("fine", k.fine);
    if (k.hurt > 0) jk.set("hurt", k.hurt);
    if (k.movers > 0) jk.set("movers", k.movers);
    if (k.pushed > 0) {
      json::Value d = json::Value::array();
      for (int i = 0; i < 5; ++i) d.push(k.did[i]);
      jk.set("did", d);
    }
    out.push(jk);
  }
  return out;
}

void Memory::kinds_from_json(const json::Value& v) {
  kinds_.clear();
  kind_ids_.clear();
  for (const auto& jk : v.items()) {  // the numbers and the names; the counts are made again from the instances
    Kind k;
    k.id = static_cast<int>(kinds_.size());
    k.level = static_cast<int>(jk["level"].as_number());
    k.key = jk["key"].as_string();
    k.name = jk["name"].as_string();
    if (k.key.empty() || kind_ids_.count(k.key)) continue;
    kinds_.push_back(k);
    kind_ids_[k.key] = k.id;
  }
  kinds_stale = true;
}

}  // namespace tifa
