#include "tifa/feelings.h"

#include <cmath>

namespace tifa {

const char* emotion_name(int e) {
  static const char* names[] = {"fear", "worry", "joy", "affection", "wonder", "frustration", "sadness", "guilt"};
  return (e >= 0 && e < kEmotionCount) ? names[e] : "?";
}

float leaning(const Personality& p, int e) {
  // Each leaning letter adds its slider's distance from the middle: 0.5 at
  // the far end from it, 1.0 at the middle, 1.5 at its own pure end.
  const float E = 1.f - p.ei, N = p.sn, F = p.tf, J = 1.f - p.jp, threat = p.threat;
  switch (e) {
    case kFear: return 1.f;  // threat already sets how fear is felt
    case kWorry: return 0.5f + 0.5f * (F + threat);
    case kJoy: return 0.5f + E;
    case kAffection: return 0.5f + F;
    case kWonder: return 0.5f + N;
    case kFrustration: return 0.5f + J;
    case kSadness: return 0.5f + threat;
    case kGuilt: return 0.5f + 0.5f * (F + J);
    default: return 1.f;
  }
}

bool Feelings::tick() {
  const float fade = std::pow(0.5f, settle / static_cast<float>(half_life()));
  for (float& s : spark) {
    s *= fade;
    if (s < 0.002f) s = 0.f;
  }
  if (++since_mark >= mood_ticks) {
    set_mood();
    return true;
  }
  return false;
}

void Feelings::set_mood() {
  float next[kEmotionCount];
  for (int e = 0; e < kEmotionCount; ++e) next[e] = 0.5f * level(e);
  for (int e = 0; e < kEmotionCount; ++e) mood[e] = next[e];
  since_mark = 0;
}

void Feelings::fresh_mood() {
  for (int e = 0; e < kEmotionCount; ++e) {
    spark[e] = 0.f;
    mood[e] = 0.f;
  }
  since_mark = 0;
}

void Feelings::spark_to(int e, float lvl) {
  if (e < 0 || e >= kEmotionCount) return;
  spark[e] = std::max(spark[e], std::min(1.f, std::max(0.f, lvl)));
}

void Feelings::spark_add(int e, float amount) {
  if (e < 0 || e >= kEmotionCount || amount <= 0.f) return;
  spark[e] = std::min(1.f, spark[e] + amount);
}

int Feelings::strongest(float floor, float* level_out) const {
  int best = -1;
  float bl = floor;
  for (int e = 0; e < kEmotionCount; ++e)
    if (level(e) > bl) {
      bl = level(e);
      best = e;
    }
  if (level_out) *level_out = best >= 0 ? bl : 0.f;
  return best;
}

int Feelings::strongest_mood(float floor, float* level_out) const {
  int best = -1;
  float bl = floor;
  for (int e = 0; e < kEmotionCount; ++e)
    if (mood[e] > bl) {
      bl = mood[e];
      best = e;
    }
  if (level_out) *level_out = best >= 0 ? bl : 0.f;
  return best;
}

std::string feeling_words(int e, float level) {
  switch (e) {
    case kFear: return level > 0.4f ? "afraid" : level > 0.15f ? "wary" : "";
    case kWorry: return level > 0.5f ? "worried about someone" : level > 0.25f ? "a little worried about someone" : "";
    case kJoy: return level > 0.5f ? "glad" : level > 0.2f ? "a little glad" : "";
    case kAffection: return level > 0.5f ? "fond of the company" : level > 0.25f ? "glad of the company" : "";
    case kWonder: return level > 0.5f ? "full of wonder" : level > 0.2f ? "intrigued" : "";
    case kFrustration: return level > 0.5f ? "frustrated" : level > 0.2f ? "a little frustrated" : "";
    case kSadness: return level > 0.5f ? "sad" : level > 0.2f ? "a little sad" : "";
    case kGuilt: return level > 0.5f ? "sorry for what I did" : level > 0.2f ? "a little sorry for what I did" : "";
    default: return "";
  }
}

}  // namespace tifa
