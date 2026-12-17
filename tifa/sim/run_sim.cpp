// Watch Tifa live in a scenario and read its journal.
//
//   tifa_run [--scenario burn|web|person|frowning|hurt|battery|quiet|rescue|workshop|busy|danger|noisy|novelty|attention|boxes]
//            [--seed N] [--ticks N] [--case stove|deaf|ball|drop|far|dont]
//            [--type INTP | --type I70 N60 T80 P55] [--threat 0..1] [--ei 0..1]
//            [--mood-ticks N] [--reply yes|no|random] [--memory FILE] [--no-drift] [--quiet]
//            [--worldview FILE] [--belief NAME] [--lifestyle NAME] [--no-worldview] [--gaze]
//            [--hearing 0.5] [--mishear 0.3] [--fov 90] [--no-sweep]
//            [--places-from-sight] [--name-only] [--kick-heard placed|unplaced|bearing|stereo] [--noisy-eyes] [--sight]
//
// --type sets her MBTI letters by hand, taken as given (the limits the dice
// keep to do not apply). Threat stays as rolled unless --threat is given.
// --type, --threat and --ei shape a newborn Tifa; one woken from --memory
// keeps the temperament she has grown into. --no-drift holds her temperament
// still for the run (iteration 8: it drifts by default, typed or rolled).
// "web" is the burn world online, with the pretend internet's pages.
//
// Her worldview (iteration 9): belief, values, lifestyle and focuses, from
// --worldview FILE, else worldview.json in this folder, else the built-in
// copy. --belief gives her a belief (otherwise the file gives one or it is
// rolled), --lifestyle sets one by hand (taken as given), and --no-worldview
// leaves her without one, as she was in iteration 8. "workshop" is a room
// with something for each lifestyle's focuses.
//
// --gaze gives the text world eyes with a focus (iteration 10): the thing
// she looks at is seen in full, the rest of the room only roughly. "busy" is
// a room for attention: Jo gets hurt in the far corner at tick 50, and the
// ball is kicked at her at tick 120.
//
// "danger" (iteration 11) is serious harm seconds away, for acting without
// asking; --case picks which (scenarios.h describes each): Jo walking to the
// hot stove ("stove", heeding a warning; "deaf", not), the ball kicked at Jo
// ("ball"), a child heading for a drop while Jo is hurt ("drop"), a child at
// the stove too far away to reach ("far"), and Jo saying "don't" ("dont").
//
// "noisy" (iteration 12) is the room with ears that mishear: Jo talks to her
// over the life and some words reach her doubtfully, so she asks back.
// --hearing and --mishear give any scenario such ears (the chance a word is
// doubtful, and the chance a doubtful word is another word altogether).
// --fov gives her eyes a view so many degrees wide, facing where she looks;
// --no-sweep switches off the sweep of her head at people on the move.
//
// "novelty" (iteration 13) is something unexpected: a noise from across the
// room, or a thing that appears, with --case saying who is there and what
// they do about it (scenarios.h describes each): alone, ignore, toward, away,
// wait, wait-yes, silent, cop, appears, hazard, busy, second.
//
// "attention" (iteration 14) is where a sound came from, where the others
// look, her owner and her name, with --case: bearing, stereo, unplaced,
// nothing, look, owner, owner-new, name (scenarios.h describes each; "name"
// is for a Tifa who needs her name said). --places-from-sight gives any
// world a body that cannot tell her which room she is in: she works it out
// from the things she sees. --name-only makes her need her name said for a
// request or an order to be for her. --kick-heard makes a kick a noise she
// hears, placed, from nowhere she can tell, as a bearing, or by a stereo pair.
//
// --noisy-eyes (iteration 15) gives the text world a camera that lies as
// real eyes do: where a thing is wanders, a big thing seen from a new side
// shifts its middle, a thing at the edge of the view shows in part, things
// are missed now and then, lookalikes' track ids swap, a colour from across
// the room is misread, and the eyes' pose lags a turning head; every
// sighting carries the eyes' track id and their tracker's velocity. "boxes"
// is the user's own Unity room of 25 October: big boxes, two of them alike,
// Jo by the hot one; --case still (nothing moves, ever) or kick (the ball is
// kicked at Jo at tick 150).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "scenarios.h"
#include "tifa/mind.h"
#include "tifa/store.h"

int main(int argc, char** argv) {
  std::string scenario = "burn", reply = "no", danger_case = "stove";
  std::uint64_t seed = 1;
  int ticks = 120;
  float threat = -1.f, ei = -1.f;
  long mood_ticks = -1;
  std::string memory_path, type_text, worldview_path, belief, lifestyle;
  bool quiet = false, midp = false, type_given = false, no_drift = false, no_worldview = false, gaze = false;
  float hearing = 0.f, mishear = 0.f, fov = 0.f, head_rest = 0.f, short_arm = 0.f;
  bool no_sweep = false, places_from_sight = false, name_only = false, noisy_eyes = false, look_back = false, sight = false;
  // Quest 13: a body that feels itself, and its dirt.
  bool limbs = false, no_lean = false;
  bool touch = false, no_push = false;  // Quest 14
  bool no_kinds = false;                // Quest 17
  bool no_rooms = false;                // Quest 18
  float push_most = -1.f, give_stop = -1.f, force_noise = 0.f, force_off = 0.f, weak_arm = 1.f;
  float arm = -1.f, lean_reach = -1.f, body_radius = -1.f, stand_off = 0.f, near_off = 0.f;
  long arm_fault_from = -1, arm_fault_to = -1;
  int kick_heard = -1;
  for (int i = 1; i < argc; ++i) {
    auto next = [&](const char* flag) -> const char* {
      if (std::strcmp(argv[i], flag) == 0 && i + 1 < argc) return argv[++i];
      return nullptr;
    };
    const char* v = nullptr;
    if ((v = next("--scenario")) != nullptr) scenario = v;
    else if ((v = next("--case")) != nullptr) danger_case = v;
    else if ((v = next("--seed")) != nullptr) seed = std::strtoull(v, nullptr, 10);
    else if ((v = next("--ticks")) != nullptr) ticks = std::atoi(v);
    else if ((v = next("--threat")) != nullptr) threat = static_cast<float>(std::atof(v));
    else if ((v = next("--reply")) != nullptr) reply = v;
    else if ((v = next("--ei")) != nullptr) ei = static_cast<float>(std::atof(v));
    else if ((v = next("--memory")) != nullptr) memory_path = v;  // load from and save to this file
    else if ((v = next("--mood-ticks")) != nullptr) mood_ticks = std::atol(v);
    else if ((v = next("--worldview")) != nullptr) worldview_path = v;
    else if ((v = next("--belief")) != nullptr) belief = v;
    else if ((v = next("--lifestyle")) != nullptr) lifestyle = v;
    else if (std::strcmp(argv[i], "--no-worldview") == 0) no_worldview = true;
    else if (std::strcmp(argv[i], "--gaze") == 0) gaze = true;
    else if ((v = next("--hearing")) != nullptr) hearing = static_cast<float>(std::atof(v));
    else if ((v = next("--mishear")) != nullptr) mishear = static_cast<float>(std::atof(v));
    else if ((v = next("--fov")) != nullptr) fov = static_cast<float>(std::atof(v));
    else if ((v = next("--head-rest")) != nullptr) head_rest = static_cast<float>(std::atof(v));  // Quest 11: the head rests while what she looks at is this share of the half view from where the eyes face
    else if ((v = next("--short-arm")) != nullptr) short_arm = static_cast<float>(std::atof(v));  // Quest 12: the body's hand falls this far short of what her eyes take as within reach
    else if (std::strcmp(argv[i], "--limbs") == 0) limbs = true;  // Quest 13: a body with bulk, an arm and a lean, that says what it feels; eyes that say how far a thing's surface is
    else if ((v = next("--arm")) != nullptr) arm = static_cast<float>(std::atof(v));
    else if ((v = next("--lean-reach")) != nullptr) lean_reach = static_cast<float>(std::atof(v));
    else if ((v = next("--body-radius")) != nullptr) body_radius = static_cast<float>(std::atof(v));
    else if ((v = next("--stand-off")) != nullptr) stand_off = static_cast<float>(std::atof(v));  // the body stops this much short of a thing
    else if ((v = next("--near-off")) != nullptr) near_off = static_cast<float>(std::atof(v));    // her eyes put a thing's surface this much too near
    else if (std::strcmp(argv[i], "--arm-fault") == 0 && i + 2 < argc) {                          // the arm does not answer from one tick to another
      arm_fault_from = std::atol(argv[++i]);
      arm_fault_to = std::atol(argv[++i]);
    }
    else if (std::strcmp(argv[i], "--no-lean") == 0) no_lean = true;  // the mind does not use the body sense: the Quest 12 mind in the same world
    else if (std::strcmp(argv[i], "--touch") == 0) touch = limbs = true;  // Quest 14: a hand that feels, and things with weight (a body that feels itself comes with it)
    else if ((v = next("--push-most")) != nullptr) push_most = static_cast<float>(std::atof(v));    // all her arm can give, in newtons
    else if ((v = next("--give-stop")) != nullptr) give_stop = static_cast<float>(std::atof(v));    // the body stops a push once the thing has given this far
    else if ((v = next("--force-noise")) != nullptr) force_noise = static_cast<float>(std::atof(v));  // the reader's force wobbles by this share, on dice of its own
    else if ((v = next("--force-off")) != nullptr) force_off = static_cast<float>(std::atof(v));    // the force sensor reads this much too high
    else if ((v = next("--weak-arm")) != nullptr) weak_arm = static_cast<float>(std::atof(v));      // her arm gives only this share of what is asked of it
    else if (std::strcmp(argv[i], "--no-push") == 0) no_push = true;  // the mind does not use what her hand feels: the Quest 13 mind in the same world
    else if (std::strcmp(argv[i], "--no-kinds") == 0) no_kinds = true;  // the mind without kinds: the Quest 16 mind in the same world
    else if (std::strcmp(argv[i], "--no-known-rooms") == 0) no_rooms = true;  // Quest 18 off: the Quest 17 mind in the same world
    else if (std::strcmp(argv[i], "--no-sweep") == 0) no_sweep = true;
    else if (std::strcmp(argv[i], "--type") == 0) {
      // "--type INTP" or "--type I70 N60 T80 P55": the letters run until the next flag.
      type_given = true;
      while (i + 1 < argc && argv[i + 1][0] != '-') type_text += std::string(argv[++i]) + " ";
    }
    else if (std::strcmp(argv[i], "--quiet") == 0) quiet = true;
    else if (std::strcmp(argv[i], "--no-drift") == 0) no_drift = true;
    else if (std::strcmp(argv[i], "--mid") == 0) midp = true;  // the fixed personality the tests use
    else if (std::strcmp(argv[i], "--places-from-sight") == 0) places_from_sight = true;  // iteration 14
    else if (std::strcmp(argv[i], "--name-only") == 0) name_only = true;
    else if (std::strcmp(argv[i], "--noisy-eyes") == 0) noisy_eyes = true;  // iteration 15
    else if (std::strcmp(argv[i], "--sight") == 0) sight = true;  // iteration 16
    else if (std::strcmp(argv[i], "--look-back") == 0) look_back = true;    // iteration 15
    else if ((v = next("--kick-heard")) != nullptr) {
      const std::string k = v;
      kick_heard = k == "placed" ? sim::World::kPlaced : k == "unplaced" ? sim::World::kUnplaced : k == "bearing" ? sim::World::kBearing : k == "stereo" ? sim::World::kStereo : -2;
      if (kick_heard == -2) {
        std::fprintf(stderr, "--kick-heard: one of placed, unplaced, bearing, stereo\n");
        return 2;
      }
    }
  }

  static const char* const kScenarios[] = {"burn", "web", "person", "frowning", "hurt", "battery", "quiet", "rescue", "workshop", "busy", "danger", "noisy", "novelty", "attention", "boxes"};
  bool known = false;
  for (const char* k : kScenarios) known = known || scenario == k;
  if (!known) {
    std::fprintf(stderr, "--scenario: one of burn, web, person, frowning, hurt, battery, quiet, rescue, workshop, busy, danger, noisy, novelty, attention, boxes\n");
    return 2;
  }
  if (scenario == "boxes") {  // iteration 15
    if (danger_case == "stove") danger_case = "still";  // the default case here
    if (!sim::boxes_case_known(danger_case)) {
      std::fprintf(stderr, "--case: one of still, kick\n");
      return 2;
    }
  }
  if (scenario == "attention") {
    if (danger_case == "stove") danger_case = "bearing";  // the default case here
    if (!sim::attention_case_known(danger_case)) {
      std::fprintf(stderr, "--case: one of bearing, stereo, unplaced, nothing, look, owner, owner-new, name\n");
      return 2;
    }
    if (danger_case == "name") name_only = true;
  }
  if (scenario == "danger" && !sim::danger_case_known(danger_case)) {
    std::fprintf(stderr, "--case: one of stove, deaf, ball, drop, far, dont\n");
    return 2;
  }
  if (scenario == "novelty") {
    if (danger_case == "stove") danger_case = "alone";  // the default case here
    if (!sim::novelty_case_known(danger_case)) {
      std::fprintf(stderr, "--case: one of alone, ignore, toward, away, wait, wait-yes, silent, cop, appears, hazard, busy, second\n");
      return 2;
    }
  }
  // Her worldview, checked before anything else starts.
  tifa::Worldview wv;
  std::string wv_where;
  if (!no_worldview) {
    std::string werr;
    if (!tifa::find_worldview(worldview_path, wv, wv_where, werr)) {
      std::fprintf(stderr, "worldview: %s\n", werr.c_str());
      return 2;
    }
  } else if (!worldview_path.empty() || !belief.empty() || !lifestyle.empty()) {
    std::fprintf(stderr, "--no-worldview leaves her without one: --worldview, --belief and --lifestyle do not go with it\n");
    return 2;
  }

  // rescue: two people hurt at once, equally close, both adults: the rescue
  // order's last tie-break decides (a woman before a man, in that situation only).
  sim::PersonSpec bob{"bob", 5.f, 9.f, "hurt", "adult", "male"}, ann{"ann", 9.f, 5.f, "hurt", "adult", "female"};
  sim::Config cfg;
  cfg.gaze = gaze;
  cfg.hearing = hearing;
  cfg.mishear = mishear;
  cfg.fov = fov;
  cfg.head_rest = head_rest;
  cfg.short_arm = short_arm;
  cfg.limbs = limbs;
  cfg.touch = touch;
  if (push_most > 0.f) cfg.push_most = push_most;
  if (give_stop > 0.f) cfg.give_stop = give_stop;
  cfg.force_noise = force_noise;
  cfg.force_off = force_off;
  cfg.weak_arm = weak_arm;
  if (arm > 0.f) cfg.arm = arm;
  if (lean_reach >= 0.f) cfg.lean_reach = lean_reach;
  if (body_radius >= 0.f) cfg.body_radius = body_radius;
  cfg.stand_off = stand_off;
  cfg.near_off = near_off;
  cfg.arm_fault_from = arm_fault_from;
  cfg.arm_fault_to = arm_fault_to;
  cfg.places_from_sight = places_from_sight;
  cfg.kick_heard = kick_heard;
  cfg.noisy_eyes = noisy_eyes;
  cfg.sight = sight;  // iteration 16
  sim::World world = scenario == "person"     ? sim::person_in_need(seed, reply, cfg)
                     : scenario == "frowning" ? sim::frowning_at_phone(seed, 5, "frowning", cfg)
                     : scenario == "hurt"     ? sim::frowning_at_phone(seed, 5, "hurt", cfg)
                     : scenario == "battery"  ? sim::low_battery(seed, 16.f, cfg)
                     : scenario == "quiet"    ? sim::quiet_house(seed, cfg)
                     : scenario == "rescue"   ? sim::two_in_need(seed, bob, ann, cfg)
                     : scenario == "web"      ? sim::web_kitchen(seed, cfg)
                     : scenario == "workshop" ? sim::workshop(seed, cfg)
                     : scenario == "busy"     ? sim::busy_room(seed, cfg)
                     : scenario == "danger"   ? sim::danger_room(seed, danger_case, cfg)
                     : scenario == "noisy"    ? sim::noisy_room(seed, cfg)
                     : scenario == "novelty"  ? sim::novelty_room(seed, danger_case, cfg)
                     : scenario == "attention" ? sim::attention_room(seed, danger_case, cfg)
                     : scenario == "boxes"    ? sim::boxes_room(seed, danger_case, cfg)
                                              : sim::burn_and_lookalike(seed, cfg);

  tifa::Personality p = tifa::Personality::roll(seed);
  if (midp) {
    p.ei = 0.3f;
    p.sn = 0.5f;
    p.tf = 0.5f;
    p.jp = 0.5f;
    p.threat = 0.4f;
  }
  if (type_given) {
    std::string terr;
    if (!tifa::Personality::parse_type(type_text, p, terr)) {
      std::fprintf(stderr, "--type: %s\n", terr.c_str());
      return 2;
    }
  }
  if (threat >= 0.f) p.threat = threat;
  if (ei >= 0.f) p.ei = ei;
  // The dice's limits still hold for rolled letters whatever is set on top of
  // them; a type set by hand is taken as given.
  p = tifa::Personality::fence(p);

  std::unique_ptr<tifa::Mind> loaded;
  std::string err;
  if (!memory_path.empty()) loaded = tifa::Mind::load(memory_path, err);
  tifa::Mind fresh(seed, p, tifa::Virtues::standard());
  tifa::Mind& mind = loaded ? *loaded : fresh;
  if (!memory_path.empty() && !mind.has_store()) {
    // Quest 6: her store beside the memory file, on this machine's disk.
    std::string serr;
    if (!mind.use_store(tifa::store_dir_for(memory_path), serr)) std::fprintf(stderr, "no store: %s\n", serr.c_str());
  }
  if (mood_ticks > 0) mind.set_mood_ticks(mood_ticks);
  if (no_drift) mind.set_drift(false);
  if (no_sweep) mind.set_head_sweep(false);
  if (look_back) mind.set_look_back(true);
  if (no_lean) mind.set_body_sense(false);
  if (no_push) mind.set_touch_sense(false);  // Quest 14
  if (no_kinds) mind.set_kinds(false);       // Quest 17
  if (no_rooms) mind.set_known_rooms(false);  // Quest 18
  if (name_only) mind.set_name_required(true);
  // What she writes from here on is printed (a loaded mind's old journal, and
  // a newborn's line of birth, are not).
  size_t printed = mind.journal().lines.size();
  if (!no_worldview) {
    std::string werr;
    if (!mind.take_worldview(wv, belief, lifestyle, &werr)) {
      std::fprintf(stderr, "worldview: %s\n", werr.c_str());
      return 2;
    }
  }
  if (loaded) std::printf("Tifa woke up from %s: %s\n", memory_path.c_str(), mind.personality().describe().c_str());
  if (loaded && (type_given || threat >= 0.f || ei >= 0.f))
    std::printf("note: --type, --threat and --ei are for a newborn Tifa; the one woken from %s keeps her own temperament\n",
                memory_path.c_str());
  else std::printf("Tifa is born: %s\n", mind.personality().describe().c_str());
  if (!no_worldview) std::printf("worldview: %s\n", wv_where.c_str());
  if (gaze) std::printf("eyes: one thing in focus at a time, the rest from the corner of her eye (--gaze)\n");
  if (hearing > 0.f || scenario == "noisy") std::printf("ears: some words reach her doubtfully, and she asks back (--hearing, --mishear)\n");
  if (fov > 0.f) std::printf("eyes: a view %.0f degrees wide, facing where she looks (--fov)%s\n", fov, no_sweep ? "; no sweep of her head (--no-sweep)" : "");
  if (places_from_sight) std::printf("places: the body does not say which room she is in; she works it out from what she sees (--places-from-sight)\n");
  if (name_only) std::printf("words: a request or an order is for her only with her name said (--name-only)\n");
  if (kick_heard >= 0) std::printf("ears: a kick is a noise she hears (--kick-heard)\n");
  if (noisy_eyes) std::printf("eyes: a camera that lies, as real eyes do (--noisy-eyes)\n");
  if (sight) std::printf("eyes: sight as a camera's: through the doorway, not through walls or things; corners, doorways and a depth scan reported (--sight)\n");
  if (look_back) std::printf("eyes: a look back at what she went to before she decides (--look-back)\n");
  if (limbs)
    std::printf("body: it has bulk and feels itself: an arm of %.2f, a lean of %.2f more, her eyes say how far a thing's surface is (--limbs)%s\n", cfg.arm, cfg.lean_reach,
                no_lean ? "; the mind does not use it (--no-lean)" : "");
  if (touch)
    std::printf("hand: it feels what it meets and can push: all her arm can give is %.0f N, a push stops once a thing has given %.2f (--touch)%s\n", cfg.push_most, cfg.give_stop,
                no_push ? "; the mind does not use it (--no-push)" : "");
  for (int t = 0; t < ticks; ++t) {
    tifa::Observation obs = world.observe();
    tifa::Intent intent = mind.tick(obs);
    world.apply(intent);
    if (!quiet) {
      for (; printed < mind.journal().lines.size(); ++printed) std::printf("%s\n", mind.journal().lines[printed].c_str());
    }
  }
  if (!memory_path.empty()) {
    if (mind.save(memory_path, err)) std::printf("\nsaved memory to %s\n", memory_path.c_str());
    else std::printf("\ncould not save memory: %s\n", err.c_str());
  }
  std::printf("\nTifa: %s\n", mind.say_state().c_str());
  if (mind.personality().describe() != mind.born().describe())
    std::printf("temperament: born %s, now %s\n", mind.born().describe().c_str(), mind.personality().describe().c_str());
  std::printf("bumps: %d\n", world.collisions());
  if (limbs)
    std::printf("reaches: %d, %d of them got to the thing, %d made leaning in (the deepest lean %.2f)\n", world.reaches(), world.reaches_landed(),
                world.reaches_leaning(), world.deepest_lean());
  if (touch)
    std::printf("pushes: %d, %d of them made the thing give; at a person %d, at a hot thing %d, with someone at the thing or in its way %d, rolled up against someone %d\n",
                world.pushes(), world.pushes_gave(), world.pushes_at_people(), world.pushes_hot(), world.pushes_by_people(), world.nudged_into_people());
  if (noisy_eyes)
    std::printf("the eyes: %d track ids swapped between lookalikes, %d things missed, %d colours misread\n", world.eye_swaps(), world.eye_drops(), world.eye_misreads());
  std::printf("world events:");
  for (const auto& e : world.events()) std::printf(" [%s]", e.c_str());
  std::printf("\n");
  return 0;
}
