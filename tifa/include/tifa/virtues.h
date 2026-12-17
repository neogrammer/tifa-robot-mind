// Virtues: fixed character. The dice never touch these, and learning cannot
// change them. Each virtue has exactly one meaning in the engine.
#pragma once

namespace tifa {

struct Virtues {
  float kindness = 0.8f;    // weight of other people's wellbeing in reward
  float charity = 0.8f;     // willingness to pay a cost of its own to help
  float diligence = 0.6f;   // bonus for finishing what it started
  float patience = 0.6f;    // discount factor: how much later reward counts (never 1)
  float temperance = 0.6f;  // a drive pulls less the more it is satisfied
  float humility = 0.7f;    // how loosely it holds its beliefs; when it asks
  float honesty = 1.0f;     // speech is a readout of state (hard rule; the number is documentation)
  float prudence = 0.7f;    // how much could-go-wrong makes it think first and prefer undoable actions
  float justice = 0.7f;     // everyone counts; rescue order rule
  float courage = 0.6f;     // fear for itself weighs less when someone needs it
  float faith = 0.6f;       // where trust starts and how slowly it falls
  float hope = 0.7f;        // unknown things are assumed mildly good: optimism for exploring only

  static Virtues standard() { return Virtues{}; }

  // Patience -> discount factor in [0.5, 0.95]. Clearly below 1: a path through
  // a crisis must score worse than a calm path with the same start and end.
  float discount() const { return 0.5f + 0.45f * patience; }
  // Prudence -> the fear estimate above which approaching a thing is forbidden.
  float avoid_threshold() const { return 0.9f - 0.5f * prudence; }
};

}  // namespace tifa
