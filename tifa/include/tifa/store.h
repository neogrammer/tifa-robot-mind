// The store (Tifa on the Quest 6, the user's direction of 3 November: her
// memory in chunks, like the streaming in their Vulkan engine). Her records'
// bodies on the disk of the device she runs on, in a folder of her own: one
// file a floor, each a JSON object of bodies keyed by the tag's id. A file is
// written whole to a temporary file and renamed over the old one, so a crash
// leaves the old file or the new, never half of one.
#pragma once

#include <string>

#include "tifa/json_min.h"

namespace tifa {

class MemoryStore {
 public:
  explicit MemoryStore(std::string dir) : dir_(std::move(dir)) {}
  // Makes the folder if it is not there.
  bool open(std::string& err);
  const std::string& dir() const { return dir_; }
  // The file of a floor: "floor-2.json", "floor-minus-1.json".
  std::string floor_path(int floor) const;
  // A floor's bodies ({"format": "tifa-store-1", "floor": f, "bodies": {"12": {...}}}).
  // False when the floor has no file (out is then an empty chunk, err
  // empty), or the file cannot be read (err says why).
  bool read_floor(int floor, json::Value& out, std::string& err, long long* bytes = nullptr) const;
  bool write_floor(int floor, const json::Value& chunk, std::string& err, long long* bytes = nullptr) const;
  bool has_floor(int floor) const;
  // A floor's file that cannot be read, set aside beside the store as it is
  // ("floor-2.json.unreadable", "... .unreadable-2", ...), so nothing ever
  // writes over it. kept_as: the name it has now.
  bool set_aside(int floor, std::string& kept_as) const;
  // An empty chunk for a floor.
  static json::Value empty_chunk(int floor);

 private:
  std::string dir_;
};

// The store's folder for a memory file: "tifa-memory.json" -> "tifa-memory-store",
// beside it.
std::string store_dir_for(const std::string& memory_path);

}  // namespace tifa
