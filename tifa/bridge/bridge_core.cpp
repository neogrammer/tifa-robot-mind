// The bridge without its socket (Tifa on the Quest, phase 1): see bridge_core.h.
// The text here is tifa_bridge's own, moved, so the program's window reads as
// it always has and the headset's panel reads the same.
#include "bridge_core.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>

#include "tifa/protocol.h"
#include "tifa/store.h"

namespace tifa {
namespace bridge {

BridgeCore::BridgeCore() = default;
BridgeCore::~BridgeCore() = default;

void BridgeCore::log(const std::string& line) {
  log_ += line;
  if (line.empty() || line.back() != '\n') log_ += '\n';
}

std::string BridgeCore::take_log() {
  std::string out;
  out.swap(log_);
  return out;
}

bool BridgeCore::start(const BridgeOptions& opts, std::string& err) {
  opts_ = opts;
  // The temperament is checked before anything else starts.
  Personality p = Personality::roll(opts.seed);
  if (opts.type_given && !Personality::parse_type(opts.type_text, p, err)) {
    err = "--type: " + err;
    return false;
  }
  if (opts.threat >= 0.f) p.threat = opts.threat;
  p = Personality::fence(p);  // rolled letters keep the dice's limits; a typed one is taken as given
  // Her worldview, checked before anything else starts.
  if (!opts.no_worldview) {
    std::string werr;
    if (!find_worldview(opts.worldview_path, worldview_, worldview_where_, werr)) {
      err = "worldview: " + werr;
      return false;
    }
  } else if (!opts.worldview_path.empty() || !opts.belief.empty() || !opts.lifestyle.empty()) {
    err = "--no-worldview leaves her without one: --worldview, --belief and --lifestyle do not go with it";
    return false;
  }
  // Her ears and her voice (iteration 12), if they are to be linked.
  {
    std::string lerr;
    if (!opts.ears_address.empty() && !ears_.set_address(opts.ears_address, lerr)) {
      err = "--ears: " + lerr;
      return false;
    }
    if (!opts.voice_address.empty() && !voice_.set_address(opts.voice_address, lerr)) {
      err = "--voice: " + lerr;
      return false;
    }
  }
  // The pretend internet, if one is given.
  if (!opts.web_path.empty()) {
    std::string werr;
    if (!load_web(opts.web_path, pages_, werr)) {
      err = "--web: " + werr;
      return false;
    }
  }
  if (ears_.wanted() || voice_.wanted()) {
    // Winsock on Windows; elsewhere SIGPIPE set aside, so a program she talks
    // to going away (the voice, the ears) fails a send and no more.
    std::string nerr;
    if (!net::net_start(nerr)) {
      err = nerr;
      return false;
    }
    net_started_ = true;
  }

  std::unique_ptr<Mind> loaded;
  if (!opts.memory_path.empty()) {
    if (opts.memory_path.find('.') == std::string::npos)
      log("note: the memory file is named \"" + opts.memory_path + "\" (no extension); did you mean something like tifa-memory.json?");
    std::string lerr;
    loaded = Mind::load(opts.memory_path, lerr);
    if (loaded) log("Tifa woke up from " + opts.memory_path);
    else log("no memory to wake from (" + lerr + "): a new Tifa is born");
  }
  woke_ = loaded != nullptr;
  if (loaded) mind_ = std::move(loaded);
  else mind_.reset(new Mind(opts.seed, p, Virtues::standard()));
  Mind& mind = *mind_;
  if (woke_) {
    // Quest 27 (the user, 26 November: "The mend's line on headset"): what she wrote in her journal as she took her
    // memory up ("woke from a saved memory", and the mends: her copies of a person, of a thing, strangers let go),
    // into the log as the worldview's lines are. Before, the journal was counted as sent after it, and on the
    // headset those lines were in neither her journal file nor the log.
    const auto& jl = mind.journal().lines;
    for (size_t i = mind.journal_restored(); i < jl.size(); ++i) log(jl[i]);
  }
  if (!opts.memory_path.empty()) {
    // Her store (Quest 6): on this device's disk, beside her memory file.
    std::string serr;
    const std::string dir = store_dir_for(opts.memory_path);
    if (mind.has_store() || mind.use_store(dir, serr))
      log("her store: " + mind.memory().store_dir() + " (on this device's disk: what she knows of the floors out of her working set)");
    else
      log("no store (" + serr + "): all she knows stays in RAM");
  }
  if (opts.mood_ticks > 0) mind.set_mood_ticks(opts.mood_ticks);
  if (opts.who_spoke_ticks > 0) mind.set_who_spoke_ticks(opts.who_spoke_ticks);
  if (opts.linger_ticks >= 0) mind.set_linger_ticks(opts.linger_ticks);  // Quest 19 (0: she never waits)
  if (opts.ask_wait_ticks > 0) mind.set_ask_wait_ticks(opts.ask_wait_ticks);
  if (opts.no_understanding) mind.set_understanding(false);
  if (opts.wait_after) mind.set_wait_first(false);
  if (opts.no_wiki) mind.set_wiki(false);  // 21 November
  if (opts.no_wiki_first) mind.set_wiki_first(false);  // 21 November, late evening
  if (opts.no_follow_hold) mind.set_follow_holds(false);  // 22 November (Quest 20)
  if (opts.no_calls_answered) mind.set_calls_answered(false);
  if (opts.no_needs_answered) mind.set_needs_answered(false);  // 23 November (Quest 21)
  if (opts.no_hands) mind.set_hands(false);                     // 23 November (Quest 22)
  if (opts.no_lane) mind.set_slow_lane(false);                  // 24 November (Quest 23)
  if (opts.reflect) {                                           // 24 November (Quest 24)
    mind.set_reflection(true);
    log("her reflection lane is on: a few small steps of thinking a tick, beside what she does");
  }
  if (opts.soft_choice) {                                       // 25 November (Quest 25)
    mind.set_soft_choice(true);
    mind.set_soft_scale(opts.soft_warmth);
    char buf[160];
    std::snprintf(buf, sizeof buf, "her weighted choice is on: at a decision her dice are thrown over what is worth doing (her warmth: %.2f of the usual)", static_cast<double>(mind.soft_scale()));
    log(buf);
  }
  if (opts.answer_ticks > 0) mind.set_answer_ticks(opts.answer_ticks);
  if (opts.doubt_ticks > 0) mind.set_doubt_ticks(opts.doubt_ticks);
  if (opts.wiki_wait_ticks > 0) mind.set_wiki_wait_ticks(opts.wiki_wait_ticks);
  if (opts.no_drift) mind.set_drift(false);
  if (opts.name_only) mind.set_name_required(true);
  if (!opts.no_worldview) {
    const size_t before = mind.journal().lines.size();
    std::string werr;
    if (!mind.take_worldview(worldview_, opts.belief, opts.lifestyle, &werr)) {
      err = "worldview: " + werr;
      mind_.reset();
      return false;
    }
    log("her worldview: " + worldview_where_ + " (she believes " + mind.belief().name + "; " +
        (mind.lifestyle() ? "she lives the " + mind.lifestyle()->name + " way" : std::string("no lifestyle")) + ")");
    // What she made of it, in her words: her belief, her values and her choice of life.
    const auto& jl = mind.journal().lines;
    for (size_t i = before; i < jl.size(); ++i) log(jl[i]);
  }
  if (!pages_.empty()) log("the pretend internet: " + std::to_string(pages_.size()) + " pages from " + opts.web_path);
  if (woke_ && (opts.type_given || opts.threat >= 0.f)) log("note: --type and --threat are for a newborn Tifa; the one woken from " + opts.memory_path + " keeps her own temperament");
  if (ears_.wanted()) log("her ears: " + ears_.address() + " (tifa_ears; linked when it answers)");
  if (voice_.wanted()) log("her voice: " + voice_.address() + " (tifa_voice; linked when it answers)");
  journal_sent_ = mind.journal().lines.size();
  return true;
}

void BridgeCore::world_connected() {
  journal_sent_ = mind_->journal().lines.size();
  last_intent_ = Intent{};
  last_view_ = View{};
  ticks_seen_ = 0;
  pending_read_.clear();
}

void BridgeCore::world_disconnected() { save("world disconnected"); }

void BridgeCore::save(const char* why) {
  if (opts_.memory_path.empty() || !mind_) return;
  std::string e;
  if (mind_->save(opts_.memory_path, e)) log(std::string("[saved memory: ") + why + "]");
  else log("[could not save memory: " + e + "]");
}

std::string BridgeCore::gaze_lines() const {
  const Mind& mind = *mind_;
  std::string out;
  if (last_view_.known)
    out += "eyes: facing (" + std::to_string(last_view_.dx).substr(0, 5) + ", " + std::to_string(last_view_.dy).substr(0, 5) + "), " +
           std::to_string(static_cast<int>(last_view_.fov)) + " degrees wide\n";
  else
    out += "eyes: the world hands her everything in view whole (no camera view)\n";
  if (last_intent_.looks)
    out += "looking at: " + (last_intent_.look_at != kNoEntity ? mind.name_of(last_intent_.look_at) + " " : std::string()) + "(" +
           std::to_string(last_intent_.look_x).substr(0, 4) + ", " + std::to_string(last_intent_.look_y).substr(0, 4) + ")\n";
  else
    out += "looking at: nothing in particular (the head stays where it was)\n";
  std::string in_mind;
  for (EntityId id : mind.primed_things()) in_mind += (in_mind.empty() ? "" : ", ") + mind.name_of(id);
  out += "in mind: " + (in_mind.empty() ? std::string("nothing") : in_mind) + "   (working memory: " + std::to_string(mind.working_memory_size()) +
         " things, " + std::to_string(mind.working_memory_ticks()) + " ticks)\n";
  out += "memory searches while weighing options so far: " + std::to_string(mind.memory_searches()) + "\n";
  // Acting without asking (iteration 11): who is in danger now, and what she has done unasked.
  for (const auto& d : mind.dangers())
    out += "in danger now: " + mind.name_of(d.person) + (d.kind == Danger::kDrop ? std::string(" (a drop)") : " (" + mind.name_of(d.thing) + ")") +
           ", contact in about " + std::to_string(static_cast<int>(d.ttc + 0.5f)) + " ticks\n";
  out += "acted without asking so far: " + std::to_string(mind.unasked_acts(0)) + " words, " + std::to_string(mind.unasked_acts(1)) +
         " step-ins, " + std::to_string(mind.unasked_acts(2)) + " things moved\n";
  // Hearing (iteration 12): what her ears are not sure of, and the tally.
  for (const auto& d : mind.doubts()) out += "not sure what " + mind.name_of(d.person) + " said (\"" + d.said + "\"): asked whether it was \"" + d.word + "\"\n";
  out += "hearing so far: asked back " + std::to_string(mind.asked_back()) + ", confirmed " + std::to_string(mind.confirmed_words()) + ", let go " +
         std::to_string(mind.words_let_go()) + ", doubtful stops obeyed " + std::to_string(mind.doubtful_stops()) + "\n";
  // Something unexpected (iteration 13): what has her attention, what she
  // set aside for it, her list for when she is free, and the tally.
  if (mind.has_novelty()) {
    const auto& nv = mind.novelty();
    out += "unexpected: " + nv.what + (nv.heard_as.empty() || nv.heard_as == nv.what ? std::string() : " (heard as " + nv.heard_as + ")") + " (" +
           (nv.phase <= 1 ? "asking " + mind.name_of(nv.asked != kNoEntity ? nv.asked : mind.authority_now()) + " about it"
            : nv.phase == 2 ? std::string("watching what the others do about it")
            : nv.phase == 3 ? std::string("making up her own mind about it")
                            : std::string("going to see")) +
           (nv.decided_by.empty() ? "" : "; decided by " + nv.decided_by) + ")\n";
  }
  if (mind.has_interrupted_goal() && !mind.has_goal()) out += "set aside: " + mind.interrupted_phrase() + "\n";
  // Her focus stack and her thinking about what she cannot see (Quest 6).
  for (const auto& f : mind.focus_stack())
    if (f.kind == Mind::FocusFrame::Kind::Thought)
      out += "thinking: " + f.why + (f.doing.empty() ? std::string() : " (put aside: " + f.doing + ")") + (f.answered ? "; found: " + f.answer : std::string()) + "\n";
  out += "thought out so far: " + std::to_string(mind.thoughts_thought()) + " questions about what I could not see (" + std::to_string(mind.thought_fetches()) +
         " records brought back from disk to think about), let go " + std::to_string(mind.thoughts_let_go()) + "\n";
  for (const auto& L : mind.later()) out += "when free: look into " + L.what + "\n";
  out += "unexpected things so far: " + std::to_string(mind.novelties()) + " (decided by the authority " + std::to_string(mind.novelties_by(0)) +
         ", by the others " + std::to_string(mind.novelties_by(1)) + ", her own call " + std::to_string(mind.novelties_by(2)) + "), looked into later " +
         std::to_string(mind.looked_into_later()) + "\n";
  // Iteration 14: her owner, where she is, and her name.
  {
    std::string owners, claimed;
    for (const auto& e : mind.memory().entities) {
      if (!e.person) continue;
      if (e.owner()) owners += (owners.empty() ? "" : ", ") + mind.name_of(e.id);
      else if (e.owner_claimed()) claimed += (claimed.empty() ? "" : ", ") + mind.name_of(e.id);
    }
    out += "owner: " + (owners.empty() ? std::string("nobody") : owners) + (claimed.empty() ? "" : "   (says so, not taken yet: " + claimed + ")") + "\n";
    out += "place: " + mind.place_name(mind.place()) +
           (mind.working_out_places() ? " (worked out from what she sees: " + std::to_string(mind.place_switches()) + " changes, " +
                                            std::to_string(mind.new_places()) + " new places)"
                                      : std::string(" (the body says)")) +
           "\n";
    out += "her name: said to her " + std::to_string(mind.times_addressed()) + " times; " +
           (mind.name_required() ? "needed for a request or an order (--name-only)" : "not needed for a request (a little surer with it)") + "\n";
  }
  // Iteration 15: senses that can be wrong. What she is watching, what she
  // means to look closer at, and the tallies.
  if (mind.watching()) out += "watching: " + mind.watching_what() + "\n";
  out += "eyes that can be wrong so far: watched " + std::to_string(mind.watches()) + " ticks, closer looks " + std::to_string(mind.closer_looks()) +
         " (something else in its place " + std::to_string(mind.told_apart()) + ", had it wrong from over there " + std::to_string(mind.put_right()) +
         "), voices from where nobody could be seen: " +
         std::to_string(mind.voices_attributed()) + " taken for someone last there, " + std::to_string(mind.voices_looked_for()) +
         " gone and looked for; rooms looked round " + std::to_string(mind.room_looks()) +
         "; times my body did not get me to a thing " + std::to_string(mind.stuck()) + "\n";  // iteration 15.1
  // Rooms by their corners (iteration 16).
  out += "rooms: " + (mind.rooms_mode() ? std::to_string(mind.rooms_known()) + " known (" + std::to_string(mind.rooms_with_all_corners()) + " with all four corners)"
                                        : std::string("none yet (the eyes have shown me no corner)")) +
         "; through doorways: " + std::to_string(mind.through_door_known()) + " things known to be there, " + std::to_string(mind.through_door_new()) +
         " interesting, " + std::to_string(mind.rooms_to_see()) + " rooms to see; spots hidden behind something " + std::to_string(mind.hidden_ticks()) +
         " ticks, something there my eyes made nothing of " + std::to_string(mind.unseen_ticks()) + " ticks; my reckoning slipped " + std::to_string(mind.frame_shifts()) + " times; filed by the walls since: " + std::to_string(mind.refiled()) +
         " things out of a room, " + std::to_string(mind.adopted()) + " into one\n";
  // Her drive is charity (Tifa on the Quest 2): how much she wants to do
  // some good, whether the means are at hand, the people let go, and the
  // world's clock started again under her.
  out += "wanting to help: " + std::to_string(static_cast<int>(100.f * mind.charity_want() + 0.5f)) + "%" +
         (mind.charity_means() >= 1.f ? " (someone is here, should they need me: content)"
          : mind.charity_means() > 0.f ? " (someone was here a moment ago)"
                                       : " (nobody here to help)") +
         "; let go after walking away from my offer: " + std::to_string(mind.let_go()) + "; the world's clock started again " +
         std::to_string(mind.world_clock_restarts()) + " times\n";
  out += "wanting to explore: " + std::to_string(static_cast<int>(100.f * mind.explore_want() + 0.5f)) + "%" +
         (mind.rooms_mode() ? " (it builds while nothing new turns up, and goes when something does)" : " (no rooms seen yet)") + "\n";
  // Her memory in chunks (Quest 6): what is in RAM and what is on disk.
  {
    const auto& m = mind.memory();
    const int things = static_cast<int>(m.entities.size()), in_ram = m.resident_count();
    auto floors = [](const std::set<int>& fs) {
      std::string t;
      for (int f : fs) t += (t.empty() ? "" : ", ") + std::to_string(f);
      return t.empty() ? std::string("none") : t;
    };
    if (m.has_store()) {
      const auto& st = m.store_stats();
      out += "memory: " + std::to_string(things) + " things known (a tag each in RAM); " + std::to_string(in_ram) + " whole in RAM (floors " +
             floors(m.floors_in_cache()) + "), " + std::to_string(things - in_ram) + " on disk (floors " + floors(m.floors_on_disk()) + "); floors put away " +
             std::to_string(st.floors_out) + ", brought back " + std::to_string(st.floors_in) + ", records fetched one at a time " + std::to_string(st.fetched) +
             "; store: " + m.store_dir() + "\n";
      if (!m.store_error().empty()) out += "store trouble: " + m.store_error() + "\n";  // review (Quest 6): an unreadable floor file, set aside
    } else {
      out += "memory: " + std::to_string(things) + " things known, all in RAM (no store: start with --memory FILE)\n";
    }
  }
  out += "ears: " + (ears_.wanted() ? ears_.address() + (ears_.connected() ? " (linked)" : " (not there: trying again every few seconds)") : std::string("none (--ears)")) +
         "   voice: " + (voice_.wanted() ? voice_.address() + (voice_.connected() ? " (linked)" : " (not there: trying again every few seconds)")
                        : opts_.speak_on_reply ? std::string("the world's (said on the reply)") : std::string("none (--voice)")) + "\n";
  return out;
}

std::string BridgeCore::console(const std::string& cmd) {
  Mind& mind = *mind_;
  std::string out;
  char buf[256];
  auto line = [&](const std::string& s) { out += s + "\n"; };
  if (cmd == "say") {
    line("Tifa: " + mind.say_state());
  } else if (cmd == "card schema") {  // Quest 19: the form her advisor answers in, and the first layer of her question to it
    return tifa::card_schema();
  } else if (cmd == "card instructions") {
    return tifa::card_instructions();
  } else if (cmd == "card instructions picture") {  // 19 November: for a question that carries her picture
    return tifa::card_instructions(true);
  } else if (cmd == "wiki instructions") {  // 21 November: the first layer for the model that reads an article into her form
    return tifa::wiki_instructions();
  } else if (cmd.rfind("wiki title ", 0) == 0) {  // and the article's title for one of her names
    return tifa::wiki_title(cmd.substr(11));
  } else if (cmd == "journal") {
    out += mind.journal().tail(20);
  } else if (cmd == "memory") {
    const auto& m = mind.memory();
    std::snprintf(buf, sizeof buf, "Tifa remembers %zu things and %zu experiences; fear on %zu qualities; %zu places known.",
                  m.entities.size(), m.experiences.size(), m.qfear.size(), m.places.size());
    line(buf);
    for (const auto& e : m.entities) {
      if (e.same_as != tifa::kNoEntity) {  // Quest 17: a copy, merged into the thing it was a copy of
        line("  #" + std::to_string(e.id) + " (a copy of #" + std::to_string(e.same_as) + ", merged into it)");
        continue;
      }
      if (!e.resident()) {  // Quest 6: on disk; its tag says what it is (asking for more would bring it back)
        line("  #" + std::to_string(e.id) + " " + m.name_of(e.id) + (e.person ? " (person)" : "") + "  [on disk: floor " + std::to_string(e.stored_on) + "]");
        continue;
      }
      line("  " + m.describe_entity(e.id));
      const std::string about = mind.say_about(e.id);
      if (!about.empty()) line("      \"" + about + "\"");
      const std::string kind = mind.say_kind(e.id);  // Quest 17: what she knows of it by its kind
      if (!kind.empty()) line("      \"" + kind + "\"");
    }
    // Which world her lessons were lived in (iteration 8): never read by her
    // choices, kept to see which lessons survive the move to a real body.
    std::map<std::string, int> by_world;
    int both = 0, dreams = 0;
    for (const auto& x : m.experiences) {
      if (x.imagined) {
        dreams++;
        continue;
      }
      for (const auto& w : x.worlds) by_world[w.first]++;
      if (x.worlds.size() > 1) both++;
    }
    std::string lw = "lessons by world:";
    for (const auto& kv : by_world) lw += " " + kv.first + " " + std::to_string(kv.second);
    lw += (both > 0 ? " (lived in more than one: " + std::to_string(both) + ")" : std::string()) + "; dreams " + std::to_string(dreams);
    line(lw);
  } else if (cmd == "sources") {
    const auto& m = mind.memory();
    if (m.sources.empty()) line(std::string("No sites read yet") + (pages_.empty() ? " (start the bridge with --web FILE for the pretend internet)" : "") + ".");
    for (const auto& kv : m.sources) {
      std::snprintf(buf, sizeof buf, "  %s: read %d, right %d, wrong %d%s", kv.first.c_str(), kv.second.read, kv.second.truths, kv.second.falsehoods,
                    kv.second.set_aside ? ", set aside for good" : "");
      line(buf);
    }
    for (const auto& r : m.readings)
      line("    " + r.site + ": " + m.describe_kind(r.about) + " " + (r.safe ? "are safe to touch" : "can hurt") +
           (r.dropped ? " (not true: dropped)" : r.held > 0 ? " (tried: right)" : " (not tried yet)"));
    for (const auto& e : m.entities) {
      if (!e.person || e.seen == 0) continue;
      const auto& t = m.entity(e.id).trust();  // brought back from disk if it is there (Quest 6)
      std::snprintf(buf, sizeof buf, "  %s: word %.0f%%%s, true %d, untrue %d, deeds %d", m.name_of(e.id).c_str(), 100.0 * t.word(),
                    t.word_set_aside ? " (set aside until a good deed)" : "", t.truths, t.falsehoods, t.deeds());
      line(buf);
    }
  } else if (cmd == "state") {
    line(mind.affect().summary());
    std::string f = "feelings:";
    for (int e = 0; e < kEmotionCount; ++e) {
      std::snprintf(buf, sizeof buf, " %s %.2f", emotion_name(e), mind.emotions().level(e));
      f += buf;
    }
    line(f + "   mood: " + mind.mood_words());
    if (!mind.last_causes().empty()) line("causes of the last choice: " + mind.last_causes());
    for (const auto& kv : mind.habits())
      if (kv.second.strength >= 0.5f) {
        std::snprintf(buf, sizeof buf, "habit: %s (%.2f)", kv.second.phrase.c_str(), kv.second.strength);
        line(buf);
      }
    line(std::string("reflex: ") + reflex_name(mind.reflex()) + "   goal: " + (mind.has_goal() ? act_name(mind.goal().act) : "none") +
         "   last reason: " + mind.explain_last_choice());
    out += gaze_lines();
    line("temperament: " + mind.personality().describe() + " (born " + mind.born().describe() + ")" + (mind.drift_on() ? "" : ", held still (--no-drift)"));
    if (mind.has_worldview()) {
      std::string v = "values:";
      for (int k = 0; k < kValueCount; ++k) {
        std::snprintf(buf, sizeof buf, " %s %.2f", value_name(k), mind.values().v[k]);
        v += buf;
      }
      line(v);
      line("belief: " + mind.belief().name + " (" + mind.belief_how() + ")   lifestyle: " +
           (mind.lifestyle() ? mind.lifestyle()->name + " (" + mind.lifestyle_how() + ")" : std::string("none")));
    }
  } else if (cmd == "worldview") {
    line("Tifa: " + mind.say_worldview());
    if (const Lifestyle* l = mind.lifestyle())
      for (const auto& f : l->focuses) {
        std::string cues;
        for (const auto& c : f.cues) cues += (cues.empty() ? "" : ", ") + c;
        line("  focus \"" + f.name + "\": cued by " + cues);
      }
    for (const auto& kv : mind.learned_cues()) {
      std::snprintf(buf, sizeof buf, "  learned: %s -> %s (%.2f)", mind.memory().qs.label(kv.first.second).c_str(), kv.first.first.c_str(), kv.second);
      line(buf);
    }
  } else if (cmd == "save") {
    if (opts_.memory_path.empty()) line("No memory file: start the bridge with --memory FILE to save.");
    else save("asked");
  } else if (cmd == "sleep") {
    auto rep = mind.sleep(0);
    for (const auto& l : rep.log) line(l);
    save("sleep");
  } else if (cmd == "help") {
    line("say | journal | memory | sources | worldview | state | save | sleep | help");
  } else {
    line("I don't know \"" + cmd + "\". Try: say, journal, memory, sources, worldview, state, save, sleep.");
  }
  return out;
}

std::string BridgeCore::reply_to_cmd(const json::Value& v) {
  Mind& mind = *mind_;
  const std::string cmd = v["cmd"].as_string();
  json::Value reply = json::Value::object();
  if (cmd == "sleep") {
    auto rep = mind.sleep(static_cast<Tick>(v["t"].as_number()));
    reply.set("merged", rep.merged).set("pruned", rep.pruned);
    save("sleep");
  } else if (cmd == "save") {
    save("asked");
    reply.set("saved", !opts_.memory_path.empty());
  } else if (cmd == "say") {
    reply.set("say", mind.say_state());
  } else if (cmd == "worldview") {
    reply.set("worldview", mind.say_worldview());
  } else if (cmd == "journal") {
    reply.set("journal", mind.journal().tail(static_cast<int>(v["n"].as_number(20))));
  } else if (cmd == "state") {
    reply.set("state", mind.affect().summary());
    reply.set("feelings", feelings_to_json(mind.emotions()));
    reply.set("mood", mind.mood_words());
    reply.set("gaze", gaze_lines());
  } else if (cmd == "console") {
    // The typed commands over the wire (Tifa on the Quest): the panel asks
    // for "memory", "sources", "state" and the rest as the window would.
    reply.set("text", console(v["words"].as_string()));
  } else {
    reply.set("error", "unknown cmd");
  }
  return reply.dump();
}

std::string BridgeCore::reply_to_observation(const json::Value& v) {
  Mind& mind = *mind_;
  Observation obs;
  std::string perr;
  if (!observation_from_json(v, obs, perr)) return "{\"error\":\"" + perr + "\"}";
  // The pretend internet: the bridge is her Wi-Fi, unless the world says
  // the web is down; what her last look-up found arrives now.
  if (!pages_.empty()) {
    if (!v.has("web")) obs.web = true;
    obs.read.insert(obs.read.end(), pending_read_.begin(), pending_read_.end());
  }
  pending_read_.clear();
  // The stand-in reader's answers that are due (Quest 16).
  for (auto it = study_answers_.begin(); it != study_answers_.end();) {
    if (it->due <= ticks_seen_) {
      obs.read.insert(obs.read.end(), it->pages.begin(), it->pages.end());
      it = study_answers_.erase(it);
    } else {
      ++it;
    }
  }
  // Her ears (iteration 12): what they heard since the last tick, placed
  // at the nearest person in view.
  if (ears_.wanted()) {
    const bool was_linked = ears_.connected();
    std::string reply, lerr;
    int added = 0;
    // Only the ears' own noises are said here: a noise the world sent
    // (Unity's, the fake world's) is the world's, not the ears'.
    const size_t from_world = obs.sounds.size();
    std::vector<std::string> notes;  // the ears' words, with their side and where they were placed (iteration 15)
    if (ears_.ask("{\"cmd\":\"heard\"}", reply, 150) && !add_heard(reply, obs, added, lerr, &notes))
      log("[the ears answered something I cannot use: " + lerr + "]");
    for (const auto& note : notes) log("[ears " + note + "]");
    char buf[200];
    for (size_t k = from_world; k < obs.sounds.size(); ++k) {
      const Sound& sd = obs.sounds[k];
      if (!sd.placed && sd.has_bearing) {
        std::snprintf(buf, sizeof buf, "[ears heard a noise, %.0f%% loud, from %.0f degrees to her %s%s]", sd.level * 100.f, std::fabs(sd.bearing),
                      sd.bearing >= 0.f ? "left" : "right", sd.front_back ? " (or behind)" : "");
        log(buf);
      } else if (!sd.placed) {
        std::snprintf(buf, sizeof buf, "[ears heard a noise, %.0f%% loud, from nowhere she can tell]", sd.level * 100.f);
        log(buf);
      }
    }
    if (ears_.connected() != was_linked) log(ears_.connected() ? "[ears: linked to " + ears_.address() + "]" : "[ears: lost " + ears_.address() + "; trying again every few seconds]");
  }
  const bool was_asleep = mind.asleep();
  const bool was_stopped = mind.reflex() == ReflexState::Stopped;
  const bool was_hibernating = mind.reflex() == ReflexState::Hibernate;
  const Intent intent = mind.tick(obs);
  ticks_seen_++;
  last_intent_ = intent;
  last_view_ = obs.view;
  if (intent.act == Act::LookUp && !pages_.empty() && obs.web) {
    // The pages about the thing she looked at, as it looked this tick.
    const Sighting* seen = nullptr;
    float bd = 1.5f;
    for (const auto& sg : obs.sightings) {
      const float d = dist(sg.x, sg.y, intent.tx, intent.ty);
      if (d < bd) {
        bd = d;
        seen = &sg;
      }
    }
    if (seen) pending_read_ = look_up(pages_, seen->qualities);
  }
  if (intent.act == Act::Study && obs.reader_on && !opts_.no_reader) {
    // The stand-in reader (Quest 16): what the picture shows is in its
    // handle; the dirt is on dice of the reader's own, from the seed, the
    // handle and how often it was sent.
    const std::string shows = shown_in_picture(intent.text);
    const std::string kind = web_kind(shows);
    const int times = study_sent_[intent.text]++;
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char ch : intent.text) hash = (hash ^ ch) * 1099511628211ull;
    std::mt19937_64 dice(opts_.seed ^ 0x57D1E5ull ^ hash ^ ((static_cast<std::uint64_t>(times) + 1u) * 0xC2B2AE3D27D4EB4Full));
    const double u1 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
    const double u2 = static_cast<double>(dice() >> 11) * (1.0 / 9007199254740992.0);
    const bool wrong = u1 < static_cast<double>(opts_.reader_wrong);
    const bool stray = u2 < static_cast<double>(opts_.stray_page);
    StudyAnswer a;
    a.due = ticks_seen_ + std::max(1, opts_.study_ticks);
    a.pages = study_pages(kind, intent.text, wrong, stray);
    studies_asked_++;
    if (wrong && !a.pages.empty()) studies_wrong_++;
    log("the reader takes her picture " + intent.text + (kind.empty() ? ": it finds nothing about it" : ": " + std::to_string(a.pages.size()) + " pages") +
        (a.pages.empty() ? "" : wrong ? " (its search finds a look-alike)" : stray ? " (one of them about a look-alike)" : ""));
    if (!a.pages.empty()) study_answers_.push_back(a);
  }
  // Her voice (iteration 12): whatever she says goes to be said aloud (the
  // same words on tick after tick of an act, once): to the voice program
  // when one is linked, else on the reply for the world to say.
  std::string voice_line;
  bool spoke = false;
  if (voice_.wanted() || opts_.speak_on_reply) spoke = voice_gate_.line_to_say(intent, obs.t, voice_line);
  if (spoke && voice_.wanted()) {
    const bool was_linked = voice_.connected();
    voice_.tell(voice_line);
    if (voice_.connected() != was_linked) log(voice_.connected() ? "[voice: linked to " + voice_.address() + "]" : "[voice: lost " + voice_.address() + "; trying again every few seconds]");
  }
  if (intent.act == Act::Hibernate && !was_hibernating) save("hibernate");  // once, as the power goes
  else if (obs.body.stop && !was_stopped) save("stop");
  else if (mind.asleep() && !was_asleep) save("fell asleep");
  else if (ticks_seen_ % 300 == 0) save("every 300 ticks");
  json::Value reply = intent_to_json(intent);
  // Her feelings with every reply, for the bars in the overlay; her mood
  // in words and as numbers; and the causes of what she chose.
  reply.set("feelings", feelings_to_json(mind.emotions()));
  reply.set("mood_levels", mood_to_json(mind.emotions()));
  reply.set("mood", mind.mood_words());
  reply.set("causes", mind.last_causes());
  if (spoke && !voice_.wanted()) reply.set("speak", intent.text).set("loud", intent.loud);  // the words themselves (voice_line is the voice program's JSON)
  json::Value lines = json::Value::array();
  const auto& jl = mind.journal().lines;
  for (; journal_sent_ < jl.size(); ++journal_sent_) {
    lines.push(jl[journal_sent_]);
    if (echo_journal_) log(jl[journal_sent_]);
  }
  reply.set("journal", lines);
  return reply.dump();
}

std::string BridgeCore::exchange(const std::string& line) {
  if (!mind_) return "{\"error\":\"not started\"}";
  json::Value v;
  std::string perr;
  if (!json::Value::parse(line, v, perr)) return "{\"error\":\"bad json: " + perr + "\"}";
  if (v.has("cmd")) return reply_to_cmd(v);
  return reply_to_observation(v);
}

std::string shown_in_picture(const std::string& handle) {
  // "0012_coat-stand.png": what is between the first underscore and the
  // last dot, its dashes for spaces. A path before it is dropped.
  const size_t slash = handle.find_last_of("/\\");
  const std::string file = slash == std::string::npos ? handle : handle.substr(slash + 1);
  const size_t under = file.find('_');
  if (under == std::string::npos) return std::string();
  const size_t dot = file.find_last_of('.');
  std::string name = file.substr(under + 1, dot == std::string::npos || dot <= under ? std::string::npos : dot - under - 1);
  for (char& ch : name)
    if (ch == '-') ch = ' ';
  return name;
}

bool parse_args(int argc, char** argv, BridgeOptions& o, int& port, std::string& err) {
  for (int i = 1; i < argc; ++i) {
    const bool more = i + 1 < argc;
    if (std::strcmp(argv[i], "--port") == 0 && more) port = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--name-only") == 0) o.name_only = true;  // iteration 14
    else if (std::strcmp(argv[i], "--ears") == 0 && more) o.ears_address = argv[++i];
    else if (std::strcmp(argv[i], "--voice") == 0 && more) o.voice_address = argv[++i];
    else if (std::strcmp(argv[i], "--web") == 0 && more) o.web_path = argv[++i];
    else if (std::strcmp(argv[i], "--no-drift") == 0) o.no_drift = true;
    else if (std::strcmp(argv[i], "--worldview") == 0 && more) o.worldview_path = argv[++i];
    else if (std::strcmp(argv[i], "--belief") == 0 && more) o.belief = argv[++i];
    else if (std::strcmp(argv[i], "--lifestyle") == 0 && more) o.lifestyle = argv[++i];
    else if (std::strcmp(argv[i], "--no-worldview") == 0) o.no_worldview = true;
    else if (std::strcmp(argv[i], "--seed") == 0 && more) o.seed = std::strtoull(argv[++i], nullptr, 10);
    else if (std::strcmp(argv[i], "--threat") == 0 && more) o.threat = static_cast<float>(std::atof(argv[++i]));
    else if (std::strcmp(argv[i], "--memory") == 0 && more) o.memory_path = argv[++i];
    else if (std::strcmp(argv[i], "--mood-ticks") == 0 && more) o.mood_ticks = std::atol(argv[++i]);
    else if (std::strcmp(argv[i], "--who-spoke-ticks") == 0 && more) o.who_spoke_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--linger-ticks") == 0 && more) o.linger_ticks = std::atoi(argv[++i]);  // Quest 19
    else if (std::strcmp(argv[i], "--ask-wait-ticks") == 0 && more) o.ask_wait_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--no-understanding") == 0) o.no_understanding = true;
    else if (std::strcmp(argv[i], "--wait-after") == 0) o.wait_after = true;
    else if (std::strcmp(argv[i], "--no-wiki") == 0) o.no_wiki = true;  // 21 November
    else if (std::strcmp(argv[i], "--no-wiki-first") == 0) o.no_wiki_first = true;  // 21 November, late evening
    else if (std::strcmp(argv[i], "--no-follow-hold") == 0) o.no_follow_hold = true;  // 22 November (Quest 20)
    else if (std::strcmp(argv[i], "--no-calls-answered") == 0) o.no_calls_answered = true;
    else if (std::strcmp(argv[i], "--no-needs-answered") == 0) o.no_needs_answered = true;  // 23 November (Quest 21)
    else if (std::strcmp(argv[i], "--no-hands") == 0) o.no_hands = true;                    // 23 November (Quest 22)
    else if (std::strcmp(argv[i], "--no-lane") == 0) o.no_lane = true;                      // 24 November (Quest 23)
    else if (std::strcmp(argv[i], "--reflect") == 0) o.reflect = true;                      // 24 November (Quest 24)
    else if (std::strcmp(argv[i], "--soft-choice") == 0) o.soft_choice = true;              // 25 November (Quest 25)
    else if (std::strcmp(argv[i], "--soft-warmth") == 0 && more) o.soft_warmth = static_cast<float>(std::atof(argv[++i]));
    else if (std::strcmp(argv[i], "--answer-ticks") == 0 && more) o.answer_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--doubt-ticks") == 0 && more) o.doubt_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--wiki-wait-ticks") == 0 && more) o.wiki_wait_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--no-reader") == 0) o.no_reader = true;  // Quest 16
    else if (std::strcmp(argv[i], "--study-ticks") == 0 && more) o.study_ticks = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--reader-wrong") == 0 && more) o.reader_wrong = static_cast<float>(std::atof(argv[++i]));
    else if (std::strcmp(argv[i], "--stray-page") == 0 && more) o.stray_page = static_cast<float>(std::atof(argv[++i]));
    else if (std::strcmp(argv[i], "--type") == 0) {
      o.type_given = true;
      while (i + 1 < argc && argv[i + 1][0] != '-') o.type_text += std::string(argv[++i]) + " ";
    } else {
      err = std::string("unknown or incomplete flag: ") + argv[i];
      return false;
    }
  }
  return true;
}

bool options_from_json(const std::string& text, BridgeOptions& o, std::string& err) {
  json::Value v;
  if (!json::Value::parse(text, v, err)) return false;
  if (!v.is_object()) {
    err = "the options are not a JSON object";
    return false;
  }
  for (const auto& kv : v.fields()) {
    const std::string& k = kv.first;
    const json::Value& x = kv.second;
    auto want_string = [&](std::string& into) {
      if (!x.is_string()) {
        err = k + " should be a string";
        return false;
      }
      into = x.as_string();
      return true;
    };
    auto want_number = [&]() {
      if (!x.is_number()) err = k + " should be a number";
      return x.is_number();
    };
    if (k == "memory") { if (!want_string(o.memory_path)) return false; }
    else if (k == "web") { if (!want_string(o.web_path)) return false; }
    else if (k == "worldview") { if (!want_string(o.worldview_path)) return false; }
    else if (k == "belief") { if (!want_string(o.belief)) return false; }
    else if (k == "lifestyle") { if (!want_string(o.lifestyle)) return false; }
    else if (k == "ears") { if (!want_string(o.ears_address)) return false; }
    else if (k == "voice") { if (!want_string(o.voice_address)) return false; }
    else if (k == "type") {
      if (!want_string(o.type_text)) return false;
      o.type_given = !o.type_text.empty();
    } else if (k == "seed") { if (!want_number()) return false; o.seed = static_cast<std::uint64_t>(x.as_number()); }
    else if (k == "threat") { if (!want_number()) return false; o.threat = static_cast<float>(x.as_number()); }
    else if (k == "mood_ticks") { if (!want_number()) return false; o.mood_ticks = static_cast<long>(x.as_number()); }
    else if (k == "who_spoke_ticks") { if (!want_number()) return false; o.who_spoke_ticks = static_cast<int>(x.as_number()); }
    else if (k == "linger_ticks") { if (!want_number()) return false; o.linger_ticks = static_cast<int>(x.as_number()); }  // Quest 19
    else if (k == "ask_wait_ticks") { if (!want_number()) return false; o.ask_wait_ticks = static_cast<int>(x.as_number()); }
    else if (k == "no_understanding") o.no_understanding = x.as_bool();
    else if (k == "wait_after") o.wait_after = x.as_bool();
    else if (k == "no_wiki") o.no_wiki = x.as_bool();  // 21 November
    else if (k == "no_wiki_first") o.no_wiki_first = x.as_bool();  // 21 November, late evening
    else if (k == "no_follow_hold") o.no_follow_hold = x.as_bool();  // 22 November (Quest 20)
    else if (k == "no_calls_answered") o.no_calls_answered = x.as_bool();
    else if (k == "no_needs_answered") o.no_needs_answered = x.as_bool();  // 23 November (Quest 21)
    else if (k == "no_hands") o.no_hands = x.as_bool();                    // 23 November (Quest 22)
    else if (k == "no_lane") o.no_lane = x.as_bool();                      // 24 November (Quest 23)
    else if (k == "reflect") o.reflect = x.as_bool();                      // 24 November (Quest 24)
    else if (k == "soft_choice") o.soft_choice = x.as_bool();              // 25 November (Quest 25)
    else if (k == "soft_warmth") { if (!want_number()) return false; o.soft_warmth = static_cast<float>(x.as_number()); }
    else if (k == "answer_ticks") { if (!want_number()) return false; o.answer_ticks = static_cast<int>(x.as_number()); }
    else if (k == "doubt_ticks") { if (!want_number()) return false; o.doubt_ticks = static_cast<int>(x.as_number()); }
    else if (k == "wiki_wait_ticks") { if (!want_number()) return false; o.wiki_wait_ticks = static_cast<int>(x.as_number()); }
    else if (k == "no_drift") o.no_drift = x.as_bool();
    else if (k == "no_worldview") o.no_worldview = x.as_bool();
    else if (k == "name_only") o.name_only = x.as_bool();
    else if (k == "speak_on_reply") o.speak_on_reply = x.as_bool();
    else if (k == "no_reader") o.no_reader = x.as_bool();  // Quest 16
    else if (k == "study_ticks") { if (!want_number()) return false; o.study_ticks = static_cast<int>(x.as_number()); }
    else if (k == "reader_wrong") { if (!want_number()) return false; o.reader_wrong = static_cast<float>(x.as_number()); }
    else if (k == "stray_page") { if (!want_number()) return false; o.stray_page = static_cast<float>(x.as_number()); }
    else {
      err = "unknown option: " + k;
      return false;
    }
  }
  return true;
}

}  // namespace bridge
}  // namespace tifa
