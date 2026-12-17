// Memory: qualities stored once, entities as bundles of qualities,
// experiences recalled by similarity, fear on things and on their qualities,
// and per-place lists of what is expected to be there.
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "tifa/affect.h"
#include "tifa/core.h"
#include "tifa/json_min.h"

namespace tifa {

struct QualityRec {
  std::string key;
  std::string tag;
  float num = 0.f;
  bool numeric = false;
};

// Every distinct quality is stored exactly once. Numeric values are binned
// (1/20 steps) so repeats of the same reading share one record.
class QualityStore {
 public:
  QualityId intern(const Quality& q);
  // The record a quality would have, without storing it (iteration 15): for
  // weighing what is seen before it is taken in, so the order of what is
  // stored stays as it was.
  static QualityRec rec_of(const Quality& q);
  const QualityRec& rec(QualityId id) const { return recs_[static_cast<size_t>(id)]; }
  // Similarity of two qualities with the same key: tags match or not,
  // numerics by closeness. Different keys: 0.
  float similarity(QualityId a, QualityId b) const;
  int size() const { return static_cast<int>(recs_.size()); }
  std::string label(QualityId id) const;
  const std::vector<QualityRec>& all() const { return recs_; }
  void restore(std::vector<QualityRec> recs);  // rebuilds the index

 private:
  static std::string index_key(const QualityRec& r);
  std::vector<QualityRec> recs_;
  std::map<std::string, QualityId> index_;
};

using QualitySet = std::vector<QualityId>;  // sorted, unique, one per key

// Build a set from sightings. "state" (a person's momentary state) and
// "name"-like keys are not part of what a thing IS, so they are skipped.
QualitySet make_set(QualityStore& qs, const std::vector<Quality>& qualities,
                    const std::set<std::string>& skip_keys);
// Key-aligned similarity: for each key in either set, the similarity of the
// two qualities (0 if only one side has the key), averaged over keys.
float set_similarity(const QualityStore& qs, const QualitySet& a, const QualitySet& b);
// Keys present in b but missing from a.
std::vector<std::string> missing_keys(const QualityStore& qs, const QualitySet& a, const QualitySet& b);
// Per-key similarity between a and b for the keys both have.
std::map<std::string, float> per_key_similarity(const QualityStore& qs, const QualitySet& a,
                                                const QualitySet& b);

struct QualityFear {
  float fear = 0.f;
  int confirmations = 0;     // times this quality was present when Tifa got hurt
  int disconfirmations = 0;  // times it was present during a good experience
};

// What a person has done, as it bears on respect and trust.
//   asked:      they used words (stop, no, not now, help) rather than force
//   forced:     they moved Tifa, or hurt it, without asking
//   truths:     what they said about a thing turned out true
//   falsehoods: what they said turned out untrue, or a promise to her was
//               broken. A lie and an honest mistake count alike (decided in
//               iteration 8): either way they may say untrue things again, so
//               she checks them; neither grows into ill will.
//   deeds (iteration 8): helped_me (plugged her in), moved_when_asked (moved
//               her when she asked for help), helped_others (helped someone
//               she could see), promises_kept (to her), owned_up (said they
//               were wrong).
// A hardware stop is never recorded here: stops are nobody's doing.
struct Dealings {
  int asked = 0, forced = 0;
};

struct TrustRecord {
  int asked = 0, forced = 0;
  int truths = 0, falsehoods = 0;
  int promises_kept = 0, promises_broken = 0;  // their promises to her (a broken one is also a falsehood)
  int helped_me = 0;         // plugged her in
  int moved_when_asked = 0;  // moved her when she asked for help: help, not force
  int helped_others = 0;
  int owned_up = 0;
  // The falsehood rule (iteration 8): a falsehood sets their word aside at
  // once, and only a deed brings it back.
  bool word_set_aside = false;
  // A standing authority (iteration 14): they told her they are her owner and
  // she took it (owner), or they told her and she does not know them well
  // enough yet (owner_claimed: taken once she does).
  bool owner = false;
  bool owner_claimed = false;
  int deeds() const { return helped_me + moved_when_asked + helped_others + promises_kept + owned_up; }
  // The same dealings by kind ("stopping me", "moving me", "answering me",
  // "calling me", "charging me", "hurting me"): trust has specificity, so a
  // person can be careful about one thing and careless about another.
  std::map<std::string, Dealings> kinds;
  void note(const std::string& kind, bool by_asking);
  // Their word about things: how far what they say is taken. 0 while set
  // aside; otherwise 1 with no record, and a falsehood on record counts for
  // a lot even after a deed has brought their word back.
  float word() const;
  // Faith sets where trust starts; evidence moves it. Falsehoods and broken
  // promises are not in it: no animosity grows from them (iteration 8).
  float score(float faith) const;
  // Respect: the share of their dealings with Tifa that went through words.
  // 1 with no history (people are assumed respectful until shown otherwise).
  float respect() const;
};

// What a record holds besides its tag (Tifa on the Quest 6, the user's
// direction of 3 November: her memory in chunks). While the floor it was last
// seen on is in her working set (her floor and the floors above and below),
// it is in RAM with its tag; beyond that it is on disk, in the store, keyed
// by the tag's id, and brought back when anything needs it.
struct EntityBody {
  std::map<QualityId, int> qualities;        // reinforcement count per quality
  std::string current_state;                 // persons: last seen state tag
  std::map<std::string, int> benign_states;  // persons: state -> times it ended fine with no help
  std::set<std::string> usual_states;        // persons: states marked usual for them
  std::string differs_on;                    // the quality that told it apart from the thing that hurt her (iteration 8)
  TrustRecord trust;
  std::string last_surprise;                 // "I expected it to hurt and it did not", ...
};

// A copyable owner of one body (a record copied carries its own copy).
class BodyBox {
 public:
  BodyBox() : p_(new EntityBody()) {}
  BodyBox(const BodyBox& o) : p_(o.p_ ? new EntityBody(*o.p_) : nullptr) {}
  BodyBox(BodyBox&&) noexcept = default;
  BodyBox& operator=(const BodyBox& o) {
    if (this != &o) p_.reset(o.p_ ? new EntityBody(*o.p_) : nullptr);
    return *this;
  }
  BodyBox& operator=(BodyBox&&) noexcept = default;
  EntityBody* get() const { return p_.get(); }
  void reset(EntityBody* b = nullptr) { p_.reset(b); }

 private:
  std::unique_ptr<EntityBody> p_;
};

// A body asked for while it was on disk (a read the code should have fetched
// first): in a strict run (the tests, the store check) that is a fault and
// stops the program; otherwise it is counted and an empty body stands in.
void set_store_strict(bool strict);
bool store_strict();
long long body_faults();

// What a thing did when she pushed it (Tifa on the Quest 14: the first
// piece of "what her acts do to things"). Told by her hand: it did not give
// (stayed); it gave under her hand and stayed where it went (it slides); it
// went on ahead of her hand (it rolls); it gave and came back with her hand
// as she let off (it rocks: it would go over if pushed further).
enum Did { kDidNotKnown = 0, kDidStay = 1, kDidGive = 2, kDidGoOn = 3, kDidComeBack = 4 };
const char* did_words(int did);    // "stayed where it was", "gave and stayed where I pushed it", ...
const char* did_expect(int did);   // "stay where it is", "give and stay where I push it", ...

// A thing or person she knows. The tag is everything but the body: always in
// RAM, small, and enough to know what it is (`summary`: what it looks like,
// one quality a key, and `stable()`: every quality on record) and where and
// when she last saw it, how she feels about it, and whether its body is here
// or on disk.
struct EntityRecord {
  EntityId id = kNoEntity;
  bool person = false;
  PlaceId last_place = 0;
  float lx = 0.f, ly = 0.f;
  Tick last_seen = 0;
  int seen = 0;
  int close_looks = 0;    // times seen clearly from within close range (iteration 15.1): what she knows of it from up close
  float stay_put = 0.5f;  // 1 = never moves, 0 = always somewhere else
  int moves = 0;          // times seen to have moved, or gone from where it was (Quest 7): never, and it is static
  int missed = 0;         // Quest 28: of `moves`, the times only missed where it was (Mind::set_still_things)
  float specific_fear = 0.f;  // fear of this exact thing; fades only through good moments with it
  float liking = 0.f;
  EntityId suspected = kNoEntity;  // looks like this feared thing; not yet verified
  bool verified_not = false;       // checked up close: a different thing
  int touched = 0;
  int hurt_count = 0;  // times this very thing hurt Tifa (fear can also be borrowed from a lookalike)
  // What her hand has learned of it (Tifa on the Quest 14): how often she
  // has pushed it, what it did at the last push (a Did), how hard it was to
  // move as a share of all her arm can give (below 0: not felt; `heft_least`:
  // it did not give, so it is at least this), how sure the reader was, and
  // the hardest she has pressed it.
  int pushed = 0;
  int did = 0;
  float heft = -1.f;
  bool heft_least = false;
  float heft_sure = 0.f;
  float pressed = 0.f;
  // What her hand that holds has found of it (Quest 22): times she closed her hand on it (`grasps`), it held
  // (`held_n`), it slipped (`slips`); too heavy to lift, too big for her hand, it does not come (`stuck`); how heavy
  // in her hand (`lift`, a share of all she can lift; below 0 not felt). And what working its handle or switch did,
  // as she saw it (`used` times; `does`: "opens", "light", "nothing").
  int grasps = 0, held_n = 0, slips = 0;
  bool too_heavy = false, too_big = false, stuck = false;
  float lift = -1.f;
  int used = 0;
  std::string does;
  std::string state_seen;  // how it was set when last seen clearly ("open", "shut", "on", "off"): a thing that is set
  // How often what Tifa expected of this thing was wrong.
  int expected_right = 0, expected_wrong = 0;
  // What people have said about this thing ("safe", "careful"), waiting to be
  // checked against what it does; the outcome goes on the speaker's record.
  // Taken for 100 ticks: short-lived, so kept with the tag.
  struct Claim {
    EntityId person = kNoEntity;
    bool safe = false;  // "safe" = an assurance; otherwise "careful" = a warning
    Tick when = 0;
  };
  std::vector<Claim> claims;
  std::set<EntityId> warned;  // people already told about this thing's danger
  // What it is called (Tifa on the Quest 16): the name of its kind ("chair"),
  // from the study in her sleep (kNamedRead: the sites voted, `called_sites`
  // of them for this name, `called_share` of the vote) or from a person
  // (kNamedTold: `called_by`). `called_tried`: something she read of the
  // kind came true when she tried it on this thing. A name read is used at
  // once and stays only read until tried, or confirmed by a person whose
  // word stands, or by a second study that gives again the name she had
  // let go (`called_confirmed`). With the tag: a name is small, and she
  // speaks of a thing she is not looking at.
  std::string called;
  std::string called_was;  // a name she read and let go: a second study that gives it again makes it stand
  int called_from = 0;
  EntityId called_by = kNoEntity;
  float called_share = 0.f;
  int called_sites = 0;
  bool called_tried = false;
  bool called_confirmed = false;
  // q45f (the user, 15 December: washing hands): someone thanked her for this thing for what they needed: a
  // person's word that it is what she called it then (the kind kept here), as a name told or confirmed by a person is.
  std::string thanked_as;
  // The picture her eyes kept of it at her first close look (its handle, and
  // when), and how often it has been sent to the reader. A thing with a
  // picture not yet studied is in the queue for her sleep, the newest first.
  std::string picture;
  Tick pictured = -1;
  int studied = 0;
  bool study_due = false;
  // What she has asked her advisor of it (Tifa on the Quest 19): how often
  // she has asked about it, the handle and time of the last question, and
  // whether a card came for it (`carded`: her advisor answered, and what it
  // said of the kind is filed). `ask_due`: mundane to her, known only by
  // its look: she had a close look at it and could not ask (her advisor out
  // of reach or busy), or asked and got no answer; it waits to be asked
  // about. `like_of`: its name was taken from that thing, by its look.
  int asked = 0;
  std::string asked_as;
  Tick asked_at = -1;
  // What her hand had found of it when she last asked (its touches, pushes
  // and hurts, added up): she asks again only with something new to tell.
  // Below 0: that question got no answer, and she may ask the same again.
  int asked_hand = -1;
  bool carded = false;
  bool ask_due = false;
  EntityId like_of = kNoEntity;
  // The name her advisor's card gave this thing, sure enough to go by,
  // whether or not she took it (a name she had stands over it): one voice
  // on what it is. With the name she calls it by the same, and that name
  // read or told, two sources agree (Mind::two_agree). It goes when the
  // name fails under her hand, or the card says what she knows does not fit.
  std::string advised_as;
  // The name her eyes' matcher gave the picture of this thing, sure enough
  // to go by (19 November): one voice on what it is, a guess by its look.
  std::string looked_as;
  // Her hand as a source (21 November, the user's choice: "Only telling
  // results"): `hand_told`, something said of the kind she calls it came
  // true under her hand in a way that tells kinds apart (it rolled on, it
  // tipped and came back, it hurt), not "it stayed" or "it gave", which most
  // things do; `advisor_wrong`, her advisor's word on it failed under her
  // hand, so her hand is no second source for her advisor's name of it.
  bool hand_told = false;
  bool advisor_wrong = false;
  // A name that stood and now has a source against it (21 November, the
  // user's choice: "Keep it, but doubtful"): she keeps the name but no
  // longer says she understands it, and the next source settles it.
  // `doubt_rival`: the other name that source gave (empty: what she lived
  // went against the name).
  bool doubted = false;
  std::string doubt_rival;
  // q45h (the user, 17 December): who said the no that put the name in doubt (kSomeoneSaid: a person, not known
  // which); kNoEntity: her own sources. Such a doubt is settled only by a person (a name told, a thanks).
  EntityId doubted_by = kNoEntity;
  // Quest 17: the specific kind it is an instance of (Memory::kinds; -1 a
  // person, or not sorted yet), and, for a record found to be a copy of a
  // thing she already knew, the record it was merged into: such a record is
  // empty (not seen, in no place) and stands for nothing any more.
  mutable int kind = -1;
  EntityId same_as = kNoEntity;

  // The body (in RAM when resident; on disk otherwise).
  bool resident() const { return body_.get() != nullptr; }
  EntityBody& body();
  const EntityBody& body() const;
  std::map<QualityId, int>& qualities() { return body().qualities; }
  const std::map<QualityId, int>& qualities() const { return body().qualities; }
  std::string& current_state() { return body().current_state; }
  const std::string& current_state() const { return body().current_state; }
  std::map<std::string, int>& benign_states() { return body().benign_states; }
  const std::map<std::string, int>& benign_states() const { return body().benign_states; }
  std::set<std::string>& usual_states() { return body().usual_states; }
  const std::set<std::string>& usual_states() const { return body().usual_states; }
  std::string& differs_on() { return body().differs_on; }
  const std::string& differs_on() const { return body().differs_on; }
  TrustRecord& trust() { return body().trust; }
  const TrustRecord& trust() const { return body().trust; }
  std::string& last_surprise() { return body().last_surprise; }
  const std::string& last_surprise() const { return body().last_surprise; }

  QualitySet stable() const;  // all qualities on record (sorted ids): from the body when here, the tag's when on disk
  // A standing authority (iteration 14), readable from the tag alone.
  bool owner() const { return resident() ? body().trust.owner : tag_owner; }
  bool owner_claimed() const { return resident() ? body().trust.owner_claimed : tag_owner_claimed; }

  // What the tag keeps of the body while the body is on disk (set when it
  // is put away, read only then): every quality on record, the one each key
  // is best known by (as `Memory::trait` reads it), and the owner marks.
  QualitySet tag_stable;
  QualitySet tag_summary;
  bool tag_owner = false, tag_owner_claimed = false;
  int stored_on = 0;  // the floor whose part of the store holds the body, while it is there

  BodyBox body_;
};

struct Experience {
  QualitySet q;
  EntityId entity = kNoEntity;
  Act act = Act::Wait;
  float d_drive[kDriveCount] = {};  // deficit reductions (positive = good)
  float d_fear[kFearCount] = {};    // fear reductions (positive = relief)
  float d_pain = 0.f;               // pain increase
  float reward = 0.f;
  float intensity = 0.f;  // emotional charge; decays in sleep, content stays
  int count = 1;
  float m2 = 0.f;  // for reward variance
  int recalled = 0;
  float reliability = 1.f;  // how well this memory predicted when recalled
  Tick first = 0, last = 0;
  PlaceId place = 0;
  bool imagined = false;  // a dream: a possible truth, never allowed to lower a fear
  // Which worlds it was lived in, and how often ("sim", "real"). Never read
  // by a choice: it is there to check which lessons survive the move to a
  // real body (iteration 8).
  std::map<std::string, int> worlds;
  // How far each letter of her temperament (E/I, S/N, T/F, J/P) tipped the
  // choice that led to it, as she was when it was first lived (iteration 8).
  float tip[4] = {};
  // What the act did to the thing (Tifa on the Quest 14): for a push, what
  // the thing did (a Did; 0 for every other act and every memory from
  // before) and how hard it was to move (below 0: not felt). Until Quest 14
  // a memory held only what an act did to her.
  int did = 0;
  float heft = -1.f;

  float variance() const { return count > 1 ? m2 / static_cast<float>(count - 1) : 0.f; }
};

// A site she has read things on (iteration 8), and its record. A site
// caught out in a falsehood is never believed again: a website cannot do
// deeds. What it says after that is only checked, carefully.
// Where a thing's name is from (Tifa on the Quest 16).
// (Quest 19: kNamedAdvised, her advisor's word for it, "I think it is a
// kettle"; kNamedLike, taken by its look from a thing she has a name for,
// "I take it for a kettle". Both are used at once and stand for less than a
// name read: a study's vote or a person's word takes their place.)
enum NamedFrom { kNamedNot = 0, kNamedRead = 1, kNamedTold = 2, kNamedAdvised = 3, kNamedLike = 4 };

struct SourceRecord {
  int read = 0;  // claims read on it
  int truths = 0, falsehoods = 0;
  bool set_aside = false;
};

// A possible truth (iteration 8): something read, about things with some
// qualities: touching them is fine ("safe") or hurts ("careful"). It speaks
// quietly in the reason voice, never outweighs what she lived, never
// reassures her about harm, and is tried small when a fitting thing comes up.
struct PossibleTruth {
  std::string site;
  QualitySet about;
  // Quest 16: about a kind by its name ("stove") instead of a set of
  // qualities: it speaks for every thing she calls that.
  std::string kind;
  bool safe = false;
  std::string text;
  Tick when = 0;
  int held = 0;           // tried, and it was right
  bool dropped = false;   // tried, and it was wrong: it speaks no more
  std::set<EntityId> tried_on;  // things it has been tried on (or settled by what she lived)
};

// What she read of a kind that is not about harm (Tifa on the Quest 16): what
// a push does to such a thing ("push": stays | gives | goes on | comes
// back), what it is for ("use"), the room it is found in ("belongs"). A
// possible truth like any reading: a push's word is tried when she pushes a
// thing she calls that; the others are information she can say, never
// something to do.
struct KindNote {
  std::string site;
  std::string kind;
  std::string key, value;
  std::string text;
  Tick when = 0;
  // Tried, and right (held) or wrong (failed), each on a thing she calls
  // that. What a page says of a kind is what such things do as a rule: one
  // light table that slides does not undo "tables stay". It is dropped
  // (speaks no more) once it has failed twice and more often than it held.
  int held = 0, failed = 0;
  bool dropped = false;
  std::set<EntityId> tried_on;
};

std::string plural_of(const std::string& kind);

// A kind of thing (Tifa on the Quest 17, the user's design of 16 November:
// "a hierarchical taxonomy ... superordinate ... basic-level ... subordinate
// ... no need to remember the object instance, just the object type it is is
// shared among all subordinate objects of that type, however that instance,
// she stores position, and any outlier or special traits that dont fit the
// usual model"). Three levels:
//   0 specific  ("big blue boxes"): what her senses tell apart: the basic
//               kind, and its colour and size. An instance is of one.
//   1 basic     ("boxes", "chairs"): by the name she has for it (read in
//               her sleep or told by a person), else by what her eyes call
//               it and its shape.
//   2 top       a name she read for what the basic kind is a kind of
//               ("furniture"), else a class of her own by what such things
//               do: "a place", "moves by itself", "hurts", "stays where it
//               is", "gives to a push".
// What she has lived with its instances is held here, counted by instance:
// how many she touched that never hurt her (`fine`) and how many hurt
// (`hurt`), what a push did (`did`, an instance each), how hard they were to
// move, how many move by themselves (`movers`). A property that every
// instance agrees on is the kind's, and a new instance takes it; one
// instance that does not fit, and the property is each instance's own from
// then on (the user's golden retriever with short hair). The counts are
// made from the instances (Memory::sort_kinds), so they are right after a
// name is given, after copies are merged, and for a memory from before.
struct Kind {
  int id = -1;
  int level = 0;
  int parent = -1;
  std::string key;   // what it is told by ("k:object|box|blue|big", "n:chair", "is:furniture", "does:stays")
  std::string name;  // in words: one of them at the lower levels ("big blue box", "chair"), all of them at the top ("furniture", "things that stay where they are")
  bool named = false;  // basic: by a name read or told; top: a name she read
  std::string cls;     // basic: her own class for it by what its instances do ("" not known yet)
  int members = 0;     // instances
  int fine = 0, hurt = 0;
  int did[5] = {0, 0, 0, 0, 0};
  int pushed = 0;      // instances pushed, with what they did known
  int movers = 0;
  float heft_sum = 0.f;
  int heft_n = 0;
  // What a push does to its instances, when they all agree (kDidNotKnown
  // when none was pushed or they differ).
  int did_all() const;
};

struct PlaceEntry {
  EntityId id = kNoEntity;
  float x = 0.f, y = 0.f;
  Tick last_seen = 0;
  bool confirmed = false;  // expected (from a restored list) until seen again
  bool missed = false;     // looked for where it was expected and not found
  // Its spot lies outside this room's known walls (16.1): noted here before
  // the wall was seen, or put here by a guess at which room holds it while
  // that room's walls are unknown. Not expected here, not counted here;
  // adopted by the room whose known walls hold it when she goes in.
  bool elsewhere = false;
};

struct Recall {
  int idx = -1;
  float sim = 0.f;
  float weight = 0.f;
};

struct SleepReport {
  int merged = 0;
  int pruned = 0;
  int protected_unique = 0;
  int fitted = 0;  // acts the slow learner was fitted for
  std::vector<std::string> log;
};

// The slow learner: beside the one-shot memory, a small linear model per act
// from a thing's qualities to what doing that act to it did for Tifa's drives
// and pain. It is fitted during sleep from the whole of memory (the brain's
// slow, statistical learner next to its fast episodic one). It only speaks
// when no remembered experience is close enough to recall; it never predicts
// relief from a fear (fears belong to memory alone); it never writes to one.
constexpr int kOutcomes = kDriveCount + kFearCount + 1;  // d_drive..., d_fear..., d_pain

struct SlowFit {
  std::map<QualityId, std::vector<float>> w;  // per quality present: kOutcomes weights
  std::vector<float> bias;                     // kOutcomes
  int samples = 0;                             // distinct experiences it was fitted on
};

struct SlowLearner {
  std::map<int, SlowFit> fits;  // by act
  // Prediction for `act` on a thing like `q`: false if nothing was fitted for
  // that act. Fear outcomes are clamped to "no relief".
  bool predict(Act act, const QualitySet& q, float out[kOutcomes]) const;
  int samples(Act act) const;
};

// A room as its corners give it (iteration 16, the user's direction of 31
// October): a rectangle in the body's frame, each edge known once a corner or
// a doorway on that side has been seen from inside it. A thing is filed in
// the room its spot falls in, not the room she stands in.
struct Room {
  PlaceId place = -1;
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
  bool has_x0 = false, has_y0 = false, has_x1 = false, has_y1 = false;
  int corners = 0;      // corner sightings taken into the edges
  Tick last_in = -1;    // when she was last in it (her clock)
  std::vector<Doorway> doors;  // the openings seen in its walls
  // Quest 4 (the bigger world: rooms that are not plain boxes). Irregular: a
  // corner of it has pointed at her (it goes round a corner), so its edges
  // are only how far it reaches, they grow with what she sees of it and do
  // not tell her she is somewhere else; a doorway does.
  bool irregular = false;
  std::vector<PlaceId> door_to;  // the room beyond each of its doorways (as doors), -1 not been through yet
  PlaceId beyond(size_t door) const { return door < door_to.size() ? door_to[door] : -1; }
  // The perimeter rule (the user's, 2 November): parts of it out of sight
  // from where she has been, behind a stretch of wall that ends with more
  // of the room beyond it. Hers to go and see; seen, they stay as seen.
  struct MoreToSee {
    float x = 0.f, y = 0.f;
    Tick noted = 0;   // her clock
    bool seen = false;
    int tries = 0;    // times she set off to see it (Quest 4): after three, she lets it be
    // Tifa on the Quest 8 (the user's baseboard rule). What kind of lead:
    // 0 a jump in the scan a wall ends with (Quest 4, the perimeter rule);
    // 1 a wall run's free end: the wall goes on out of sight; 2 a wall run
    // cut off by a thing standing in front of it: seen when the thing is
    // looked at up close; 3 a stretch of a known wall not yet seen. Kinds 1
    // and 3 settle only when the stretch is seen standing on the floor or
    // she stands there, never by a glance from afar.
    int kind = 0;
    EntityId behind = kNoEntity;  // kind 2: the thing in front
    bool along_x = true;          // kinds 1 and 3: the wall runs along x (at a y), else along y (at an x)
    float at = 0.f, lo = 0.f, hi = 0.f;  // the stretch to be seen, along the wall
  };
  std::vector<MoreToSee> more;
  // The floor it is on (Quest 4, floors): it holds nothing on another.
  int floor = 0;
  // The baseboard (Tifa on the Quest 8, the user's rule: "cast a ray along the
  // base board to floor corner from the door around the walls"): the
  // stretches of its walls she has seen standing on the floor, each along x
  // (at a y) or along y (at an x), from lo to hi; merged on one line. A plain
  // box's walls are followed all the way round when its four walls' stretches
  // not seen, not a doorway and not behind a thing looked at are all shorter
  // than kWallGap.
  struct WallSeen {
    bool along_x = true;
    float at = 0.f, lo = 0.f, hi = 0.f;
  };
  std::vector<WallSeen> seen_walls;
  int ticks_in = 0;          // ticks she has stood in it
  bool loop_said = false;    // "followed its walls all the way round" said
  bool done_said = false;    // "seen through" said
  static constexpr float kWallGap = 0.6f;  // a stretch of wall shorter than this is not worth going to see
  // Add a stretch of wall seen (merged with what overlaps or touches it on the same line).
  void see_wall(bool along_x, float at, float lo, float hi);
  // How much of [lo, hi] on the wall along x (at y) or along y (at x) is not seen yet: the gaps, longest first.
  void unseen_on(bool along_x, float at, float lo, float hi, std::vector<std::pair<float, float>>& gaps) const;
  bool known() const { return has_x0 && has_y0 && has_x1 && has_y1; }
  int edges() const { return (has_x0 ? 1 : 0) + (has_y0 ? 1 : 0) + (has_x1 ? 1 : 0) + (has_y1 ? 1 : 0); }
  // Inside every edge that is known (an unknown edge is open), with slack.
  bool in_extent(float x, float y, float slack = 0.f) const {
    return floor_of_x(x) == floor && (!has_x0 || x >= x0 - slack) && (!has_x1 || x <= x1 + slack) && (!has_y0 || y >= y0 - slack) &&
           (!has_y1 || y <= y1 + slack);
  }
  bool holds(float x, float y, float slack = 0.f) const { return in_extent(x, y, slack); }
  // Outside a known edge: plainly not in this room.
  bool excludes(float x, float y, float slack = 0.f) const { return !holds(x, y, slack); }
};

// A box seen from a corner reads as upright, a capsule as a box (iteration
// 16): to the mind the two are one family, not plainly another shape.
inline bool same_shape_family(const std::string& a, const std::string& b) {
  if (a == b) return true;
  const bool fa = a == "box" || a == "upright", fb = b == "box" || b == "upright";
  return fa && fb;
}

class MemoryStore;

// How the store has been used (Tifa on the Quest 6): for the state line, the
// tests and the measurements.
struct StoreStats {
  long long put_away = 0;       // bodies written to the store and let go from RAM
  long long brought_back = 0;   // bodies read back with their floor
  long long fetched = 0;        // bodies read back one at a time (a record wanted from a floor not in the cache)
  long long floors_out = 0;     // floors put away
  long long floors_in = 0;      // floors brought back
  long long writes = 0, reads = 0;              // files written and read
  long long bytes_written = 0, bytes_read = 0;
  long long compactions = 0;    // floor files rewritten at a save to drop copies no longer theirs
  long long unreadable = 0;     // floor files that could not be read: set aside beside the store, never written over
  long long rebuilt = 0;        // bodies rebuilt from their tags (their floor's file unreadable or gone)
};

class Memory {
 public:
  Memory();
  bool copies_keep_place = true;  // q45h (Mind::set_no_places_from_nowhere): a merge takes a copy's place only if the copy was seen
  bool moves_seen_only = false;  // Quest 28 (Mind::set_still_things): her kinds count a thing's moves by what she saw, not by `missed`
  ~Memory();
  Memory(const Memory&) = delete;
  Memory& operator=(const Memory&) = delete;
  Memory(Memory&&) noexcept;
  Memory& operator=(Memory&&) noexcept;

  QualityStore qs;
  std::vector<EntityRecord> entities;
  std::vector<Experience> experiences;
  std::map<QualityId, QualityFear> qfear;
  std::map<QualityId, int> carriers;  // how many known things carry each quality
  std::map<PlaceId, std::vector<PlaceEntry>> places;
  std::map<PlaceId, std::string> place_names;  // a place someone named to her (iteration 14): "kitchen"
  std::vector<Room> rooms;                     // rooms by their corners (iteration 16)
  EntityId dock = kNoEntity;  // a protected fact
  // The room a spot falls in (iteration 16): the current room when it holds
  // it, else the room that holds it with the most walls known, else (16.1)
  // a room with no wall known, the one she was in last (a guess at the
  // body's place), else -1 (a room she has not been in, or none known).
  PlaceId room_of_spot(float x, float y, PlaceId current, float slack = 0.f) const;
  Room* room(PlaceId place);
  const Room* room(PlaceId place) const;
  SlowLearner slow;
  // The knowledge ladder (iteration 8): what she read and where, and how her
  // dreams have fared against real life.
  std::map<std::string, SourceRecord> sources;
  std::vector<PossibleTruth> readings;
  std::vector<KindNote> kind_notes;  // Quest 16
  // The names she has looked up on Wikipedia (21 November), with an article
  // she could use or without: each once.
  std::set<std::string> wiki_read;
  // Quest 19: her advisor's record by the kind of claim ("name", "touch",
  // "push"): how often its word of that kind held and failed when her hand,
  // a study or a person settled it. A kind of claim that has failed
  // kAdvisorTries times and more often than it held is set aside: she no
  // longer goes by its word of that kind.
  std::map<std::string, SourceRecord> advisor;
  // Quest 17: the kinds she holds, and each thing sorted into its own. The
  // list only grows (a kind keeps its number); the counts are made again
  // from the instances whenever something may have changed them
  // (`kinds_stale`), by whoever asks next.
  const std::vector<Kind>& kinds() const {
    if (kinds_stale) sort_kinds();
    return kinds_;
  }
  void sort_kinds() const;
  mutable bool kinds_stale = true;
  bool save_kinds = true;  // off with the mind's kinds off: the file is then the Quest 16 file
  // A thing's specific kind, its basic kind and the top kind above that
  // (nullptr: a person has no specific kind; nothing above is known).
  const Kind* specific_of(EntityId id) const;
  const Kind* basic_of(EntityId id) const;
  const Kind* top_of(EntityId id) const;
  // The keys a thing is sorted by (basic, specific), and their words.
  void kind_keys(EntityId id, std::string& basic, std::string& specific, std::string& basic_name, std::string& specific_name) const;
  // A copy merged into the thing it is a copy of: what was lived with it,
  // its looks, its name and picture go to `to`; memories of it become
  // memories of `to`; it leaves every place. False for a person or itself.
  bool merge_into(EntityId from, EntityId to);
  // Quest 26 (25 November, the user's pick "her copies of one thing"): two
  // records of one person made one. What she saw of `from` she saw of `to`
  // (every sighting's qualities, the times she saw and touched them); where
  // and how they were when last seen is the later sighting's; her dealings
  // with them (trust, the states that ended fine, what is usual for them)
  // are added up; memories of `from`, their word about things and the names
  // they gave become `to`'s; `from` leaves every place and stands for
  // nothing any more (`same_as`). False unless both are people.
  bool merge_person(EntityId from, EntityId to);
  // Quest 27 (the user's pick "Strangers fade"): a person's record let go. It leaves every place, what pointed to it
  // points to nobody, and the number stands for nothing any more (empty, as a copy made one is, with no `same_as`).
  // False unless it is a person's record that stands for someone.
  bool let_go_person(EntityId id);
  // Tifa on the Quest 18 (the rooms of a big hall): two of her rooms that are
  // one room of the world made one. Everything that names `from` names `to`:
  // its list of things (a thing once), its doorways and the rooms beyond
  // them (a doorway between the two is one not been through), every other
  // room's doorway to it, a thing's last place, a memory's place, the name a
  // person gave it; its walls are the reach of both (it goes round corners
  // if either does, or if their walls disagree). False for itself, a room
  // she does not have, or one on another floor.
  bool merge_rooms(PlaceId from, PlaceId to);
  int pictures_merged = 0;  // pictures of copies let go in a merge and still waiting to be studied: a second picture of one thing (this run)
  // Whole: a person, her dock, a thing that hurt her (the user, 16 November:
  // "agreed"). Everything else is thin: what she knows of it is asked of its
  // kind, and its record is its place and what is odd about it.
  bool whole(EntityId id) const;
  // What is odd about an instance against its kind, in words ("" nothing).
  std::string odd_about(EntityId id) const;

  // The track record: how often an expectation Tifa acted on came true, by
  // act, kept apart for expectations from memory and guesses from the slow
  // learner. This is where its confidence comes from.
  struct TrackRecord {
    int right = 0, wrong = 0;
    int total() const { return right + wrong; }
    float accuracy() const { return (static_cast<float>(right) + 1.f) / (static_cast<float>(total()) + 2.f); }
  };
  std::map<int, TrackRecord> record;        // from memory, by act
  std::map<int, TrackRecord> guess_record;  // from the slow learner, by act
  TrackRecord dream_record;                 // dreams that real life later bore out, or not
  TrackRecord record_total(bool guesses) const;

  // A record whole: its body brought back from the store first if it is on
  // disk (Quest 6). The tag alone, with no reading from disk: `tag`.
  EntityRecord& entity(EntityId id) {
    EntityRecord& e = entities[static_cast<size_t>(id)];
    if (!e.resident()) bring_back(id);
    return e;
  }
  const EntityRecord& entity(EntityId id) const {
    const EntityRecord& e = entities[static_cast<size_t>(id)];
    if (!e.resident()) bring_back(id);
    return e;
  }
  const EntityRecord& tag(EntityId id) const { return entities[static_cast<size_t>(id)]; }
  EntityRecord& tag(EntityId id) { return entities[static_cast<size_t>(id)]; }  // to change the tag's fields, no reading
  EntityId new_entity(bool person);

  // The most reinforced value of one key on a thing's record ("" if none);
  // `trait_num` for a numeric key (`none` if none). Both read the tag's
  // summary while the body is on disk: the same answer, no reading.
  std::string trait(EntityId id, const std::string& key) const;
  bool has_trait(EntityId id, const std::string& key, const std::string& tag) const;
  float trait_num(EntityId id, const std::string& key, float none) const;

  // ---- The store (Tifa on the Quest 6: her memory in chunks, on this
  // device's disk). Off until a folder is given: then a record whose floor
  // is not in her working set (her floor and `radius` floors above and
  // below) keeps only its tag in RAM, its body in the store, a file a floor.
  // Everything that needs a body brings it back (one record, or its whole
  // floor when the floor is in the working set), so what she does is the
  // same whatever is where.
  bool attach_store(const std::string& dir, std::string& err);
  bool has_store() const { return store_ != nullptr; }
  const std::string& store_dir() const;
  void set_store_radius(int floors) { store_radius_ = floors < 0 ? 0 : floors; }
  int store_radius() const { return store_radius_; }
  // Her floor this tick: floors that left the working set are put away (their
  // bodies written and let go), floors that came into it are brought back,
  // one a tick, and bodies fetched one at a time from elsewhere are put back
  // once more than `kVisitors` are out (the oldest first). Call at the start
  // of a tick, before anything holds a record.
  void tend_store(int floor);
  // The floor a record belongs to in the store: where it was last seen.
  static int home_floor(const EntityRecord& e) { return floor_of_x(e.lx); }
  // Put one record's body away (written to its floor's file, let go from
  // RAM), or a whole floor's; bring a floor back. False when there is no
  // store or nothing to do.
  bool put_away(EntityId id);
  int put_away_floor(int floor);
  int bring_back_floor(int floor) const;
  bool bring_back(EntityId id) const;
  // Drop copies a floor's file holds of bodies no longer stored there (after
  // a save, when the main file no longer names them).
  void compact_store() const;
  int resident_count() const;
  std::set<int> floors_in_cache() const { return cached_floors_; }
  std::set<int> floors_on_disk() const;
  const StoreStats& store_stats() const { return stats_; }
  // The last trouble with the store's files (empty when none): a floor file
  // that could not be read is set aside (renamed "... .unreadable", kept as
  // it was, never written over) and each body it held is rebuilt from its
  // tag (every quality on record, the one each key is best known by, the
  // owner marks), so she still knows every thing, if less of it.
  const std::string& store_error() const { return store_error_; }
  // The JSON of a body, and back (persist.cpp; the main file uses them too).
  static json::Value body_json(const EntityBody& b);
  static void body_from_json(const json::Value& v, EntityBody& b);
  static constexpr int kVisitors = 16;
  // A thing's name in plain words, built from its qualities: "the hot silver
  // box", "the small red ball", "the dock"; people by face: "Jo". Two things
  // that would share a name are told apart as "the first ..." and "the second ...".
  std::string name_of(EntityId id, bool definite = true) const;

  // Fit the slow learner from everything in memory (called in sleep).
  int fit_slow();

  // A thing carries every quality a possible truth is about: the same tag, or
  // a number within two bins.
  bool carries(EntityId id, const QualitySet& about) const;
  // "things that are silver and box-shaped", in plain words.
  std::string describe_kind(const QualitySet& about) const;
  // Quest 16: whether a reading is about this thing (by the qualities it
  // names, or by the kind she calls the thing), and the things a reading is
  // about, in words ("silver boxes", "stoves").
  bool fits(EntityId id, const PossibleTruth& r) const;
  std::string describe(const PossibleTruth& r) const;
  // How alike two sets are on one key (-1 if either lacks it).
  float key_similarity(const QualitySet& a, const QualitySet& b, const std::string& key) const;

  // A quality that everything has cannot be the dangerous one: fear on a
  // quality is weighted by how specific the quality is (1 = rare, 0 = on
  // every known thing).
  float specificity(QualityId q) const;
  // Fear carried by a thing's qualities: the strongest weighted quality fear.
  float quality_fear_max(const QualitySet& q) const;
  float quality_fear_mean(const QualitySet& q) const;
  void note_carrier(QualityId q) { carriers[q]++; }

  // Recall the k most similar experiences of doing `act` to something like `q`.
  std::vector<Recall> recall(const QualitySet& q, Act act, float min_sim, int k) const;

  // Store an experience, merging it into a duplicate if one exists
  // (same act, near-identical qualities, same outcome). Returns the index.
  int store(const Experience& e, float dup_sim);

  // Sleep: merge near-duplicates, decay emotional charge, prune weak memories
  // that something else already covers. Unique memories are protected.
  SleepReport consolidate();

  // Self-play: for each real memory of the day, imagine the same act on
  // other known things that are alike, and other acts on the same thing,
  // using what the rest of memory predicts. Imagined memories count for
  // less (reliability 0.5), are pruned first, and never touch a fear.
  int self_play(Tick since, float match_threshold, int max_new);

  std::string describe_entity(EntityId id) const;

  // Whole-memory save and load (see persist.cpp). A record whose body is in
  // the store is saved as its tag and the floor holding the body.
  json::Value to_json() const;
  bool from_json(const json::Value& v, std::string& err);

 private:
  // The tag's summary of a body, made as it is put away.
  void freeze_tag(EntityRecord& e) const;
  // A body from its tag alone (its floor's file unreadable or gone).
  void rebuild_from_tag(EntityRecord& e) const;
  // A floor's file that could not be read (why) or is gone (why empty):
  // set aside if it is there, every body it held rebuilt from its tag.
  int lose_floor_file(int floor, const std::string& why) const;
  void gone_floor_file(int floor) const;
  std::unique_ptr<MemoryStore> store_;
  int store_radius_ = 1;
  int store_floor_ = 0;              // her floor at the last tend_store
  bool store_tended_ = false;
  mutable std::set<int> cached_floors_;   // floors whose bodies are in RAM (the working set, once brought back)
  mutable std::set<int> wanted_floors_;   // floors of the working set still to bring back (one a tick)
  mutable std::vector<EntityId> visitors_;  // bodies fetched one at a time from floors not in the cache, oldest first
  mutable std::set<int> stale_floors_;    // floor files holding copies of bodies now in RAM (dropped at a save)
  mutable StoreStats stats_;
  mutable std::string store_error_;
  mutable std::vector<Kind> kinds_;
  mutable std::map<std::string, int> kind_ids_;
  int kind_id(const std::string& key, int level, const std::string& name) const;

 public:
  // For saving and loading: the kinds' numbers are kept, the counts are made again.
  json::Value kinds_json() const;
  void kinds_from_json(const json::Value& v);
};

}  // namespace tifa
