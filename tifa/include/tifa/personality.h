// Personality: the rolled part. Five continuous sliders, set at birth.
//
// Each slider is 0..1. The 100% version of an MBTI letter is a slider end,
// and the ends are allowed: a pure INTP is ei = sn = jp = 1, tf = 0.
// Nothing is ever cut at 50%: the sliders are used as numbers everywhere.
//
// The dice roll each MBTI letter evenly over its whole range, so every type
// is equally likely (1 in 16). A Tifa strongly of one given type (past 90 on
// all four of its letters: a strong INTP, say) turns up about once in 10,000
// births, and one strongly of some type or other about once in 625. Threat
// is not an MBTI letter and keeps its bell curve: most people are moderately
// wary.
#pragma once

#include <cstdint>
#include <string>

namespace tifa {

struct Personality {
  float ei = 0.5f;      // 0 = fully E (outside stimulation rewards more), 1 = fully I (thinks longer first)
  float sn = 0.5f;      // 0 = fully S (strict match to count as "same kind"), 1 = fully N (loose)
  float tf = 0.5f;      // 0 = fully T (task outcome weighs more), 1 = fully F (feelings weigh more)
  float jp = 0.5f;      // 0 = fully J (sticks to a goal), 1 = fully P (explores readily)
  float threat = 0.5f;  // threat sensitivity: 0 calm, 1 wary and fear builds quickly
  bool set_by_hand = false;  // given with --type rather than rolled: taken as given, never fenced

  // Roll the four letters evenly and threat from a bell curve (mean 0.5),
  // with a seeded generator, then fence.
  static Personality roll(std::uint64_t seed);
  // Clamp combinations that produce a broken agent. Applies to the dice only:
  // a type set by hand is taken as given, so it can be tested without limits.
  static Personality fence(Personality p);
  // Set letters by hand: "INTP" (pure letters), "I70 N60 T80 P55" (percent
  // toward the letter named), or any mix ("INT P55"). Letters not named keep
  // their value in `p`. Case and separators (spaces, commas) do not matter.
  // Returns false with a reason for anything else.
  static bool parse_type(const std::string& text, Personality& p, std::string& err);
  // "I100 N100 T100 P100 (INTP), threat 50%"
  std::string describe() const;
  // The four-letter type by which side of each slider it is on ("INTP");
  // exactly 50 on a letter shows as "X".
  std::string code() const;

  // Derived behavioural quantities (one meaning per slider).
  int think_ticks() const;                 // I: ticks spent thinking after a situation change
  float match_threshold() const;           // S: how similar a memory must be to count
  float standoff(float fear_est) const;    // threat: how far it keeps from a suspected thing
  float commitment_hysteresis() const;     // J: how much better a new goal must score to switch
};

}  // namespace tifa
