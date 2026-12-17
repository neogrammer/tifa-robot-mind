#include "tifa/affect.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace tifa {

const char* drive_name(int d) {
  static const char* names[] = {"charity", "curiosity", "attachment", "mastery", "autonomy"};
  return (d >= 0 && d < kDriveCount) ? names[d] : "?";
}

const char* fear_name(int f) {
  static const char* names[] = {"causing-harm", "worse-off", "self-damage"};
  return (f >= 0 && f < kFearCount) ? names[f] : "?";
}

const char* need_status_name(NeedStatus s) {
  switch (s) {
    case NeedStatus::Unasked: return "unasked";
    case NeedStatus::Offered: return "offered";
    case NeedStatus::Accepted: return "accepted";
    case NeedStatus::Declined: return "declined";
    case NeedStatus::NotNow: return "not-now";
    case NeedStatus::Resolved: return "resolved";
  }
  return "?";
}

float pull(float deficit, float temperance) {
  const float d = clamp01(deficit);
  return std::pow(d, 1.f + temperance);
}

static bool excluded(const Need& n, const std::vector<NeedKey>& exclude) {
  for (const auto& k : exclude)
    if (k.first == n.person && k.second == n.state) return true;
  return false;
}

float charity_total(const std::vector<Need>& needs, const std::vector<NeedKey>& exclude) {
  float total = 0.f;
  for (const auto& n : needs) {
    if (n.status == NeedStatus::Resolved || n.status == NeedStatus::Declined) continue;
    if (excluded(n, exclude)) continue;
    total += n.severity;
  }
  return std::min(1.f, total);
}

float worse_off_total(const std::vector<Need>& needs, const std::vector<NeedKey>& exclude) {
  float total = 0.f;
  for (const auto& n : needs) {
    if (n.status == NeedStatus::Resolved || n.status == NeedStatus::Declined) continue;
    if (excluded(n, exclude)) continue;
    total += 0.8f * n.severity;
  }
  return std::min(1.f, total);
}

void Affect::refresh_from_needs() {
  deficit[kCharity] = charity_total(needs, {});
  fear[kWorseOff] = worse_off_total(needs, {});
}

std::string Affect::summary() const {
  char buf[256];
  std::snprintf(buf, sizeof buf,
                "charity %.2f curiosity %.2f attach %.2f mastery %.2f autonomy %.2f | fear harm %.2f worse-off %.2f self %.2f | tired %.2f pain %.2f",
                deficit[kCharity], deficit[kCuriosity], deficit[kAttachment], deficit[kMastery],
                deficit[kAutonomy], fear[kCausingHarm], fear[kWorseOff], fear[kSelfDamage], tired, pain);
  return buf;
}

static std::vector<NeedKey> excluded_needs(const Affect& before, const Affect& after,
                                           const std::vector<NeedKey>& also_exclude) {
  // A need declined in either moment is removed from both sides.
  std::vector<NeedKey> exclude = also_exclude;
  for (const auto* list : {&before.needs, &after.needs})
    for (const auto& n : *list)
      if (n.status == NeedStatus::Declined) exclude.emplace_back(n.person, n.state);
  return exclude;
}

void need_deltas(const Affect& before, const Affect& after, const std::vector<NeedKey>& also_exclude,
                 float& d_charity, float& d_worse_off) {
  const std::vector<NeedKey> exclude = excluded_needs(before, after, also_exclude);
  d_charity = charity_total(before.needs, exclude) - charity_total(after.needs, exclude);
  d_worse_off = worse_off_total(before.needs, exclude) - worse_off_total(after.needs, exclude);
}

float reward(const Affect& before, const Affect& after, const Weights& w, float temperance,
             const std::vector<NeedKey>& also_exclude) {
  const std::vector<NeedKey> exclude = excluded_needs(before, after, also_exclude);

  float r = 0.f;
  for (int d = 0; d < kDriveCount; ++d) {
    if (d == kCharity) continue;
    r += w.drive[d] * (pull(before.deficit[d], temperance) - pull(after.deficit[d], temperance));
  }
  r += w.drive[kCharity] * (pull(charity_total(before.needs, exclude), temperance) -
                            pull(charity_total(after.needs, exclude), temperance));
  for (int f = 0; f < kFearCount; ++f) {
    if (f == kWorseOff) continue;
    r += w.fear[f] * (before.fear[f] - after.fear[f]);
  }
  r += w.fear[kWorseOff] * (worse_off_total(before.needs, exclude) - worse_off_total(after.needs, exclude));
  r += w.tired * (before.tired - after.tired);
  // Pain going up hurts. Pain fading is not a reward.
  r -= w.pain * std::max(0.f, after.pain - before.pain);
  return r;
}

float discounted_return(const std::vector<float>& rewards, float gamma) {
  float total = 0.f, g = 1.f;
  for (float r : rewards) {
    total += g * r;
    g *= gamma;
  }
  return total;
}

}  // namespace tifa
