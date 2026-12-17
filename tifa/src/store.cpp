// The store: her records' bodies on this device's disk, a file a floor
// (Tifa on the Quest 6).
#include "tifa/store.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace tifa {

namespace fs = std::filesystem;

bool MemoryStore::open(std::string& err) {
  std::error_code ec;
  fs::create_directories(dir_, ec);
  if (ec || !fs::is_directory(dir_, ec)) {
    err = "cannot make the store's folder " + dir_ + (ec ? ": " + ec.message() : std::string());
    return false;
  }
  return true;
}

std::string MemoryStore::floor_path(int floor) const {
  const std::string name = floor < 0 ? "floor-minus-" + std::to_string(-floor) : "floor-" + std::to_string(floor);
  return (fs::path(dir_) / (name + ".json")).string();
}

bool MemoryStore::has_floor(int floor) const {
  std::error_code ec;
  return fs::exists(floor_path(floor), ec);
}

json::Value MemoryStore::empty_chunk(int floor) {
  json::Value c = json::Value::object();
  c.set("format", "tifa-store-1").set("floor", floor).set("bodies", json::Value::object());
  return c;
}

bool MemoryStore::read_floor(int floor, json::Value& out, std::string& err, long long* bytes) const {
  out = empty_chunk(floor);
  const std::string path = floor_path(floor);
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::error_code ec;
    if (fs::exists(path, ec)) err = "cannot read " + path;  // there, but not to be read
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string text = ss.str();
  if (bytes) *bytes = static_cast<long long>(text.size());
  json::Value v;
  if (!json::Value::parse(text, v, err)) {
    err = path + ": " + err;
    return false;
  }
  if (!v.is_object() || v["format"].as_string() != "tifa-store-1") {
    err = path + " is not a floor of Tifa's store";
    return false;
  }
  out = v;
  return true;
}

bool MemoryStore::set_aside(int floor, std::string& kept_as) const {
  const std::string path = floor_path(floor);
  std::error_code ec;
  if (!fs::exists(path, ec)) return false;
  for (int n = 1; n < 1000; ++n) {
    const std::string to = path + (n == 1 ? std::string(".unreadable") : ".unreadable-" + std::to_string(n));
    if (fs::exists(to, ec)) continue;
    fs::rename(path, to, ec);
    if (ec) return false;
    kept_as = fs::path(to).filename().string();
    return true;
  }
  return false;
}

bool MemoryStore::write_floor(int floor, const json::Value& chunk, std::string& err, long long* bytes) const {
  const std::string path = floor_path(floor), tmp = path + ".tmp";
  const std::string text = chunk.dump() + "\n";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      err = "cannot write " + tmp;
      return false;
    }
    out << text;
    out.flush();
    if (!out) {
      err = "write failed for " + tmp;
      return false;
    }
  }
  std::error_code ec;
  fs::rename(tmp, path, ec);  // replaces the old file atomically where the OS allows
  if (ec) {
    err = "could not replace " + path + ": " + ec.message();
    return false;
  }
  if (bytes) *bytes = static_cast<long long>(text.size());
  return true;
}

std::string store_dir_for(const std::string& memory_path) {
  fs::path p(memory_path);
  fs::path stem = p.stem();
  if (stem.empty()) stem = "tifa-memory";
  return (p.parent_path() / (stem.string() + "-store")).string();
}

}  // namespace tifa
