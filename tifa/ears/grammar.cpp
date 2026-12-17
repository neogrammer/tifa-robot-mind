// tifa_ears (iteration 12): the grammar, from the words the mind knows.
#include <algorithm>

#include "hearing.h"
#include "tifa/words.h"

namespace tifa {
namespace ears {

std::vector<std::string> grammar_phrases() {
  std::vector<std::string> out;
  for (const auto& p : tifa::all_phrases()) {
    std::string t;
    for (char c : p)
      if (c != '\'') t.push_back(c);
    // Her name (iteration 14): the small model has no word "tifa", so the
    // words it hears her name as stand in for it (written back as "tifa").
    if (t == "tifa") continue;
    if (t == "brb") continue;  // nor "brb" (a typed word still counts)
    if (!t.empty() && std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
  }
  for (const auto& f : tifa::name_forms())
    if (std::find(out.begin(), out.end(), f) == out.end()) out.push_back(f);
  std::sort(out.begin(), out.end());
  out.push_back("[unk]");
  return out;
}

std::string grammar_json() {
  std::string s = "[";
  bool first = true;
  for (const auto& p : grammar_phrases()) {
    if (!first) s += ", ";
    first = false;
    s += "\"" + p + "\"";
  }
  return s + "]";
}

}  // namespace ears
}  // namespace tifa
