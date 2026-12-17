// The wire format between a world (Unity, a simulator, a robot body) and the
// mind: one JSON object per line in each direction. See bridge/PROTOCOL.md.
#pragma once

#include <string>

#include "tifa/core.h"
#include "tifa/feelings.h"
#include "tifa/json_min.h"

namespace tifa {

json::Value observation_to_json(const Observation& obs);
bool observation_from_json(const json::Value& v, Observation& out, std::string& err);
json::Value intent_to_json(const Intent& intent);
bool intent_from_json(const json::Value& v, Intent& out, std::string& err);
Act act_from_name(const std::string& name);
// One page of what she read (iteration 8), as it travels in "read".
json::Value read_item_to_json(const ReadItem& r);
bool read_item_from_json(const json::Value& v, ReadItem& out, std::string& err);
// Her eight feelings as they are now, 0..1 each, for the world to show as
// bars: {"fear":0.12,"worry":0,"joy":0.3,...}. And the mood, the same way.
json::Value feelings_to_json(const Feelings& f);
json::Value mood_to_json(const Feelings& f);

}  // namespace tifa
