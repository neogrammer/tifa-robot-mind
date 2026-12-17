// Belief, values, lifestyle and focuses (iteration 9): who Tifa is beyond her
// temperament, read from a file you edit (worldview.json) or a built-in copy
// of it.
//
// Each layer shapes the one below it, and none of them votes in the moment:
//   belief     the root. Held as belief, never as knowledge: it sits outside
//              the knowledge ladder because it cannot be tried out, and she
//              says so. Given in the file (the way a family raises a child in
//              one) or rolled at birth from the beliefs listed.
//   values     what matters to her: Schwartz's ten basic values minus power
//              (friend, not master), each 0 to 1, set by her belief. A value
//              scales what it feeds, from 0.6 times at 0 to 1.4 times at 1,
//              and changes nothing at 0.5:
//                self-direction  autonomy
//                stimulation     curiosity
//                achievement     mastery
//                benevolence     wanting to help people she knows
//                universalism    wanting to help strangers
//                security        keeping her body from damage (the weight of
//                                pain), never her charge: tiredness stays flat
//                conformity      honouring what people ask
//                tradition       how readily a habit forms
//                hedonism        how readily she feels joy: a leaning, never a goal
//              With someone in serious need, a value can only add to her care
//              for them and can lift nothing else.
//   lifestyle  chosen by her from the lives her values allow: the one that
//              fits her temperament best, a coin on a tie, then kept. When
//              the file allows it, she looks at it again in sleep, and changes
//              only if drift has changed her so that another life fits clearly
//              better.
//   focuses    concepts the features of things remind her of. A lit focus
//              lifts the drives it names for that thing (1 to 3 times): what
//              she wants from it, and so what she goes to first. Never while
//              someone is in serious need. Good times with a lit thing teach
//              her more cues for it, the way fear attaches to qualities.
//
// Guardrails, enforced when a file is read: no power value; nothing may touch
// her tiredness, her charge, being stopped, the hard rules or the virtues; a
// focus only lifts drives, between 1 and 3 times; a lifestyle's tunings stay
// in their ranges.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "tifa/affect.h"
#include "tifa/core.h"
#include "tifa/json_min.h"
#include "tifa/personality.h"

namespace tifa {

enum ValueKind : int {
  kSelfDirection = 0,
  kStimulation,
  kAchievement,
  kBenevolence,
  kUniversalism,
  kSecurity,
  kConformity,
  kTradition,
  kHedonism,
  kValueCount
};
const char* value_name(int v);   // as written in the file: "self-direction"
const char* value_words(int v);  // as she says it: "making my own choices"
int value_index(const std::string& name);  // -1 if it is not one of hers

// The lowest a value may weigh for a lifestyle resting on it to be allowed.
constexpr float kValueAllows = 0.4f;

struct Values {
  float v[kValueCount];
  Values() {
    for (float& x : v) x = 0.5f;
  }
  // The factor a value puts on what it feeds: 0.6 at 0, 1 at 0.5, 1.4 at 1.
  float factor(int k) const { return v[k] == 0.5f ? 1.f : 0.6f + 0.8f * v[k]; }
  bool neutral() const {
    for (float x : v)
      if (x != 0.5f) return false;
    return true;
  }
};

struct Belief {
  std::string name;  // "physics"
  std::string says;  // what she believes, after "I believe": "the world runs on natural laws, ..."
  Values values;     // what it makes matter to her
};

struct Focus {
  std::string name;  // "how things work"
  // What lights it: a word is any quality with that tag ("buttons", "left
  // out"); "key: tag" needs that key ("state: left out"); "person" is any
  // person; "anything" is any thing that is not a person.
  std::vector<std::string> cues;
  float lift[kDriveCount];  // how far each drive is lifted for a lit thing: 1 (not at all) to 3
  bool share = false;       // lit by a person, she tells them what she has found out
  Focus() {
    for (float& x : lift) x = 1.f;
  }
};

struct Lifestyle {
  std::string name;  // "hacker"
  std::string says;  // how she says she lives
  std::vector<int> values;            // the values it rests on: allowed when each weighs at least 0.4
  std::map<std::string, float> fits;  // the letters it suits: "T" 1, "calm" 1 ("E" "I" "S" "N" "T" "F" "J" "P" "calm" "wary")
  std::vector<Focus> focuses;
  // How she lives it, beyond the focuses (1 changes nothing):
  float frustration = 1.f;  // 0.5 to 1.5: how much being blocked frustrates her
  float settle = 1.f;       // 0.5 to 2: how fast her feelings settle
  float replay = 1.f;       // 0.5 to 3: how much of the day she replays in sleep
  float approval = 1.f;     // 0.5 to 1.5: how much a thank-you moves her

  // Her values allow it: every value it rests on weighs at least 0.4. If not,
  // which one does not (in words, for the journal).
  bool allowed(const Values& v, std::string* why_not = nullptr) const;
  // How well it fits a temperament, -1 to 1: each letter it suits, weighed,
  // by how far she leans that way.
  float fit(const Personality& p) const;
};

struct Worldview {
  std::string belief = "roll";       // "roll", or the name of the belief she is given
  bool lifestyle_can_change = true;  // looked at again in sleep after drift
  std::vector<Belief> beliefs;
  std::vector<Lifestyle> lifestyles;
  const Belief* find_belief(const std::string& name) const;
  int find_lifestyle(const std::string& name) const;  // -1 if there is none of that name
};

bool worldview_from_json(const json::Value& v, Worldview& out, std::string& err);
json::Value worldview_to_json(const Worldview& wv);
bool load_worldview(const std::string& path, Worldview& out, std::string& err);
// The built-in copy of worldview.json, and its text.
const Worldview& default_worldview();
const char* default_worldview_text();
// The worldview a tool gives her: the file named (`path`), else
// worldview.json in the folder the tool runs in, else the built-in copy.
// `where` says which. A file that is there but cannot be read is an error,
// never quietly passed over: it is yours, and you would want to know.
bool find_worldview(const std::string& path, Worldview& out, std::string& where, std::string& err);

// A thing (or person) with these qualities carries this cue.
bool cue_matches(const std::string& cue, const std::vector<Quality>& qualities, bool is_person);

}  // namespace tifa
