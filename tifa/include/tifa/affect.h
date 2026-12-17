// Drives, fears and the reward bookkeeping.
//
// Reward is the change in Tifa's own drives and fears. The bookkeeping rules
// settled in the design review live here, as code that unit tests can check:
//   * a declined need is removed from BOTH sides of the reward difference,
//     so a "no" is worth exactly zero;
//   * pain going up is punished, pain fading is not rewarded (getting hurt and
//     then healing must not net out to nothing);
//   * stops never reach this function at all (the mind skips learning while
//     stopped), so a stop can carry no value.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "tifa/core.h"

namespace tifa {

enum Drive : int { kCharity = 0, kCuriosity, kAttachment, kMastery, kAutonomy, kDriveCount };
enum FearKind : int { kCausingHarm = 0, kWorseOff, kSelfDamage, kFearCount };
const char* drive_name(int d);
const char* fear_name(int f);

enum class NeedStatus { Unasked, Offered, Accepted, Declined, NotNow, Resolved };
const char* need_status_name(NeedStatus s);

// A person's possible need, as Tifa has registered it.
struct Need {
  EntityId person = kNoEntity;
  std::string state;  // the unusual state that signalled it ("agitated", "hurt")
  float severity = 0.f;
  NeedStatus status = NeedStatus::Unasked;
  Tick since = 0;
  Tick last_offer = -1000000;
  int offers = 0;       // times Tifa has offered for this need
  bool asked = false;   // the person asked for help in words
  bool helped = false;  // Tifa carried out accepted help
  // A request in words ("come here" = called, "follow me" = follow, "go away"
  // = sent-away): a small need of the person's own making, resolved by its
  // own rule rather than by their state, and never serious.
  bool request = false;
  bool serious() const { return !request && severity >= 0.5f; }
};

struct Affect {
  float deficit[kDriveCount] = {};  // 0 = satisfied, 1 = maximal want
  float fear[kFearCount] = {};
  float tired = 0.f;  // flat: either 0 or a fixed level
  float pain = 0.f;
  std::vector<Need> needs;  // the per-person contributions behind Charity and WorseOff

  // Fill deficit[kCharity] and fear[kWorseOff] from the needs list.
  void refresh_from_needs();
  std::string summary() const;
};

struct Weights {
  float drive[kDriveCount] = {};
  float fear[kFearCount] = {};
  float tired = 0.f;
  float pain = 0.f;
};

using NeedKey = std::pair<EntityId, std::string>;

// Temperance: a drive pulls less the more it is satisfied.
float pull(float deficit, float temperance);

// Totals over needs, skipping excluded ones and resolved ones.
float charity_total(const std::vector<Need>& needs, const std::vector<NeedKey>& exclude);
float worse_off_total(const std::vector<Need>& needs, const std::vector<NeedKey>& exclude);

// Reward between two moments. `also_exclude` names needs that are nobody's
// reward or blame for this step (a need that only just appeared: its arrival
// was not caused by what Tifa was doing; its relief later will count).
float reward(const Affect& before, const Affect& after, const Weights& w, float temperance,
             const std::vector<NeedKey>& also_exclude = {});
// The change in the need totals between two moments, with declined and
// excluded needs removed from both sides: what an experience records.
void need_deltas(const Affect& before, const Affect& after, const std::vector<NeedKey>& also_exclude,
                 float& d_charity, float& d_worse_off);

// Sum of rewards discounted by gamma per step.
float discounted_return(const std::vector<float>& rewards, float gamma);

}  // namespace tifa
