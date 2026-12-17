#include "tifa/personality.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <random>

namespace tifa {

static float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

Personality Personality::roll(std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  // Each letter evenly over its whole range, ends included (in steps of a
  // tenth of a percent): every type is as likely as any other.
  std::uniform_int_distribution<int> even(0, 1000);
  std::normal_distribution<float> bell(0.5f, 0.18f);
  Personality p;
  p.ei = static_cast<float>(even(rng)) / 1000.f;
  p.sn = static_cast<float>(even(rng)) / 1000.f;
  p.tf = static_cast<float>(even(rng)) / 1000.f;
  p.jp = static_cast<float>(even(rng)) / 1000.f;
  p.threat = clampf(bell(rng), 0.02f, 0.98f);
  return fence(p);
}

Personality Personality::fence(Personality p) {
  if (p.set_by_hand) return p;  // a type set by hand is taken as given
  // Maximum fear with minimum persistence produces an agent that panics and
  // never finishes anything. Keep persistence up when fear is extreme.
  if (p.threat > 0.85f && p.jp > 0.85f) p.jp = 0.85f;
  // Maximum looseness of matching with maximum fear generalises one fright to
  // everything. Keep matching reasonably strict when fear is extreme.
  if (p.threat > 0.85f && p.sn > 0.85f) p.sn = 0.85f;
  return p;
}

bool Personality::parse_type(const std::string& text, Personality& p, std::string& err) {
  Personality out = p;
  bool seen[4] = {false, false, false, false};  // EI, SN, TF, JP
  bool any = false;
  size_t i = 0;
  while (i < text.size()) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i])));
    if (c == ' ' || c == ',' || c == '\t' || c == ';' || c == '/') {
      ++i;
      continue;
    }
    int pair = -1;
    bool second = false;  // the second letter of its pair: I, N, F, P
    switch (c) {
      case 'E': pair = 0; break;
      case 'I': pair = 0; second = true; break;
      case 'S': pair = 1; break;
      case 'N': pair = 1; second = true; break;
      case 'T': pair = 2; break;
      case 'F': pair = 2; second = true; break;
      case 'J': pair = 3; break;
      case 'P': pair = 3; second = true; break;
      default:
        err = std::string("\"") + text[i] + "\" is not an MBTI letter (E I S N T F J P)";
        return false;
    }
    ++i;
    int percent = 100;
    if (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
      percent = 0;
      int digits = 0;
      while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        percent = percent * 10 + (text[i] - '0');
        ++i;
        if (++digits > 3) break;
      }
      if (i < text.size() && text[i] == '%') ++i;
      if (percent > 100) {
        err = std::string(1, c) + std::to_string(percent) + ": a letter runs from 0 to 100";
        return false;
      }
    }
    if (seen[pair]) {
      static const char* names[] = {"E/I", "S/N", "T/F", "J/P"};
      err = std::string(names[pair]) + " is given twice";
      return false;
    }
    seen[pair] = true;
    any = true;
    const float toward = static_cast<float>(percent) / 100.f;
    const float v = second ? toward : 1.f - toward;
    if (pair == 0) out.ei = v;
    if (pair == 1) out.sn = v;
    if (pair == 2) out.tf = v;
    if (pair == 3) out.jp = v;
  }
  if (!any) {
    err = "no letters given: try INTP, or I70 N60 T80 P55";
    return false;
  }
  out.set_by_hand = true;
  p = out;
  return true;
}

std::string Personality::code() const {
  auto letter = [](float v, char first, char second) {
    if (std::fabs(v - 0.5f) < 1e-4f) return 'X';
    return v > 0.5f ? second : first;
  };
  std::string s;
  s += letter(ei, 'E', 'I');
  s += letter(sn, 'S', 'N');
  s += letter(tf, 'T', 'F');
  s += letter(jp, 'J', 'P');
  return s;
}

std::string Personality::describe() const {
  auto part = [](float v, char first, char second) {
    char buf[16];
    if (v >= 0.5f) std::snprintf(buf, sizeof buf, "%c%.0f", second, v * 100.f);
    else std::snprintf(buf, sizeof buf, "%c%.0f", first, (1.f - v) * 100.f);
    return std::string(buf);
  };
  char tail[48];
  std::snprintf(tail, sizeof tail, " (%s), threat %.0f%%", code().c_str(), threat * 100.f);
  return part(ei, 'E', 'I') + " " + part(sn, 'S', 'N') + " " + part(tf, 'T', 'F') + " " + part(jp, 'J', 'P') + tail;
}

int Personality::think_ticks() const { return static_cast<int>(std::lround(2.f * ei)); }

float Personality::match_threshold() const { return 0.45f + 0.35f * (1.f - sn); }

float Personality::standoff(float fear_est) const {
  // Within thermal/close-look range (2.5) but outside touch range (0.8).
  const float f = clampf(fear_est, 0.f, 1.f);
  return clampf(0.9f + 1.5f * threat * (0.5f + 0.5f * f), 0.9f, 2.4f);
}

float Personality::commitment_hysteresis() const { return 0.05f + 0.15f * (1.f - jp); }

}  // namespace tifa
