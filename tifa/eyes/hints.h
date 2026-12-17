// tifa_eyes (iteration 10): what the body knows that the eyes cannot see
// yet, added to the eyes' sightings. In Unity it is the TifaEntity on each
// thing; TifaEyes.cs does exactly this, and this C++ copy is what the tests
// check. Matched to a sighting by where it is (within 0.75 m), each thing
// at most once:
//
//   what kind of thing        person, dock or object: the body's word replaces
//                             the eyes' guess by build, as sure as the eyes
//                             were (a person lying down is still a person;
//                             until a person detector is chosen, this is a tag)
//   a person's state          in focus at 0.9; from the corner of her eye only
//                             an emergency (hurt, danger, unconscious,
//                             agitated) shows, at 0.4, as in the text world
//   age and sex               in focus only, as sure as the body says
//   details (finish, detail)  in focus only, as sure as the body says
//   a face's name             in focus only, where the eyes saw no face (a
//                             Unity capsule has no face to see), at 0.9
//
// Nothing here can be more than the body knows: a hint never makes a thing
// out of the corner of her eye clear.
#pragma once

#include <string>
#include <vector>

#include "vision.h"

namespace tifa {
namespace eyes {

struct Hint {
  float x = 0.f, y = 0.f;
  bool person = false, dock = false;  // neither: an object
  std::string state, age, sex, face;
  float age_conf = 0.8f, sex_conf = 0.8f;
  std::vector<Quality> details;  // tags the eyes do not read: finish, detail, ...
};

struct HintOptions {
  float radius = 0.75f;
  bool face_when_unseen = true;  // a name for a face the eyes could not see (Unity's capsules)
};

void add_hints(Snapshot& snap, const std::vector<Hint>& hints, const HintOptions& opt = HintOptions{});

}  // namespace eyes
}  // namespace tifa
