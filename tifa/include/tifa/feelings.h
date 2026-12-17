// Feelings: the eight emotions, each felt from 0 to 100%.
//
// A sudden event sparks a feeling at once (a burn, a thank-you, a bump); the
// spark fades over minutes. Every mood period (15 minutes by default: 4,500
// ticks at 5 a second) her mood is set again from what she feels at that
// moment, and it holds until the next mark. What she feels at any moment is
// the mood with the sparks on top.
//
// How strongly she feels each one leans on her temperament, smoothly, with no
// cut at 50%: an F feels more affection and worry, an E more joy, an N more
// wonder, a J more frustration, a wary Tifa more fear, worry and sadness.
//
// Feelings steer choices (they are the passion voice) and set how long a
// memory is kept. They never count as reward: a "no" must stay worth exactly
// zero, so no feeling about it may teach her to stop offering.
#pragma once

#include <algorithm>
#include <string>

#include "tifa/core.h"
#include "tifa/personality.h"

namespace tifa {

enum Emotion : int { kFear = 0, kWorry, kJoy, kAffection, kWonder, kFrustration, kSadness, kGuilt, kEmotionCount };
const char* emotion_name(int e);  // "fear", "worry", ...

// How strongly her temperament leans toward a feeling: 0.5 to 1.5, smooth in
// the sliders, exactly 1 at the middle of every slider. Fear's own leaning is
// already in how fear is felt (threat sets it), so its value here is 1.
float leaning(const Personality& p, int e);

struct Feelings {
  float spark[kEmotionCount] = {};  // set at once by what happens; fades over minutes
  float mood[kEmotionCount] = {};   // set at each mood mark from what she felt then; holds until the next
  Tick mood_ticks = 4500;           // the mood period, in her own ticks (a setting)
  Tick since_mark = 0;              // her own ticks since the mood was last set
  float settle = 1.f;               // how fast sparks fade: 1, or faster as a lifestyle has it (iteration 9)

  // What she feels now, 0..1: the mood, with sparks rising above it.
  float level(int e) const { return (std::min)(1.f, (std::max)(mood[e], spark[e])); }
  // One tick of her own time (not while stopped or asleep): sparks fade, and
  // at the mark the mood is set again. True when a new mood was set.
  bool tick();
  // The new mood, from what she feels now, at half strength.
  void set_mood();
  // Waking up: last night's sparks and mood are gone; the mood starts afresh.
  void fresh_mood();
  // A feeling at least this strong right now (fear felt by distance, worry
  // for someone in a bad state): it rises at once and fades after.
  void spark_to(int e, float lvl);
  // An event adds to a feeling, up to the cap.
  void spark_add(int e, float amount);
  // Half of a spark is gone after this many ticks: an eighth of the mood period.
  Tick half_life() const { return (std::max<Tick>)(1, mood_ticks / 8); }
  // The strongest feeling now (and its level), or -1 when every one is below `floor`.
  int strongest(float floor, float* level_out = nullptr) const;
  // The same for the mood alone.
  int strongest_mood(float floor, float* level_out = nullptr) const;
};

// A feeling's name as she says it, by how strong it is: "wary", "afraid",
// "a little glad", "frustrated" ... Empty when it is too faint to mention.
std::string feeling_words(int e, float level);

}  // namespace tifa
