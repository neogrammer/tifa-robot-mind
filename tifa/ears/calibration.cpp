// tifa_ears (iteration 15): the confidence calibration table.
#include "calibration.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "tifa/json_min.h"
#include "tifa/words.h"

namespace tifa {
namespace ears {

namespace {

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// A number to three decimals, as a double, so the file reads plainly.
double rounded(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }

}  // namespace

float Calibration::apply(float raw) const {
  raw = clamp01(raw);
  if (points.empty()) return raw;
  // The points with the two anchors; straight lines between neighbours.
  std::pair<float, float> prev(0.f, 0.f);
  for (size_t i = 0; i <= points.size(); ++i) {
    const std::pair<float, float> next = i < points.size() ? points[i] : std::pair<float, float>(1.f, 1.f);
    if (raw <= next.first) {
      const float dx = next.first - prev.first;
      if (dx <= 1e-6f) return clamp01(next.second);
      const float t = (raw - prev.first) / dx;
      return clamp01(prev.second + t * (next.second - prev.second));
    }
    prev = next;
  }
  return 1.f;
}

std::string Calibration::dump() const {
  json::Value v = json::Value::object();
  v.set("format", "tifa-ears-calibration-1").set("recordings", recordings);
  json::Value pts = json::Value::array();
  for (const auto& p : points) {
    json::Value pt = json::Value::array();
    pt.push(rounded(p.first)).push(rounded(p.second));
    pts.push(pt);
  }
  v.set("points", pts);
  return v.dump();
}

bool Calibration::parse(const std::string& text, std::string& err) {
  json::Value v;
  if (!json::Value::parse(text, v, err) || !v.is_object()) {
    err = "not a calibration table (bad json: " + err + ")";
    return false;
  }
  if (v["format"].as_string() != "tifa-ears-calibration-1") {
    err = "not a calibration table (no \"format\": \"tifa-ears-calibration-1\")";
    return false;
  }
  std::vector<std::pair<float, float>> pts;
  for (const auto& pt : v["points"].items()) {
    if (!pt.is_array() || pt.size() != 2 || !pt[0].is_number() || !pt[1].is_number()) {
      err = "a point must be [raw, calibrated]";
      return false;
    }
    const float raw = static_cast<float>(pt[0].as_number()), cal = static_cast<float>(pt[1].as_number());
    if (raw < 0.f || raw > 1.f || cal < 0.f || cal > 1.f) {
      err = "a point is outside 0 to 1";
      return false;
    }
    pts.emplace_back(raw, cal);
  }
  std::stable_sort(pts.begin(), pts.end(), [](const std::pair<float, float>& a, const std::pair<float, float>& b) { return a.first < b.first; });
  for (size_t i = 1; i < pts.size(); ++i)
    if (pts[i].second < pts[i - 1].second) {
      err = "the table goes down (a surer raw confidence must not be less sure calibrated)";
      return false;
    }
  points = pts;
  recordings = static_cast<int>(v["recordings"].as_number(0));
  return true;
}

bool Calibration::load(const std::string& path, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot read " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  if (!parse(ss.str(), err)) {
    err = path + ": " + err;
    return false;
  }
  return true;
}

bool Calibration::save(const std::string& path, std::string& err) const {
  namespace fs = std::filesystem;
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      err = "cannot write " + tmp;
      return false;
    }
    out << dump() << "\n";
    out.flush();
    if (!out) {
      err = "write failed for " + tmp;
      return false;
    }
  }
  std::error_code ec;
  fs::rename(tmp, path, ec);
  if (ec) {
    err = "could not replace " + path + ": " + ec.message();
    return false;
  }
  return true;
}

std::string Calibration::default_path(const std::string& model_dir) {
  if (const char* env = std::getenv("TIFA_EARS_CALIBRATION"))
    if (*env) return env;
  if (model_dir.empty()) return "";
  const char last = model_dir.back();
  return model_dir + (last == '/' || last == '\\' ? "" : "/") + kCalibrationFile;
}

Calibration calibrate(std::vector<CalibrationSample> samples) {
  Calibration table;
  if (samples.size() < 2) return table;
  std::stable_sort(samples.begin(), samples.end(), [](const CalibrationSample& a, const CalibrationSample& b) { return a.raw < b.raw; });
  // Bins of kCalibrationBin in raw order (the last takes the remainder).
  struct Bin {
    double raw_sum = 0.0;
    int n = 0, right = 0;
    double weight = 0.0, value = 0.0;  // for the pooling: n + prior, and the calibrated value
  };
  std::vector<Bin> bins;
  for (size_t i = 0; i < samples.size(); ++i) {
    // A new bin once the last is full, the rest would fill one, and the raw
    // value changes (phrases at one and the same raw value stay together).
    if (bins.empty() || (bins.back().n >= kCalibrationBin && samples.size() - i >= static_cast<size_t>(kCalibrationBin) &&
                         samples[i].raw > samples[i - 1].raw + 1e-4f))
      bins.push_back(Bin{});
    Bin& b = bins.back();
    b.raw_sum += samples[i].raw;
    b.n++;
    b.right += samples[i].right ? 1 : 0;
  }
  for (Bin& b : bins) {
    const double mean_raw = b.raw_sum / b.n;
    b.weight = b.n + kCalibrationPrior;
    b.value = (b.right + kCalibrationPrior * mean_raw) / b.weight;  // pulled toward identity by the pseudo-recordings
  }
  // Pool adjacent violators: a bin surer than the next, in raw, is pooled with
  // it (weighted mean), until the values never go down.
  struct Block {
    double weight, value;
    size_t from, to;  // bins [from, to)
  };
  std::vector<Block> blocks;
  for (size_t i = 0; i < bins.size(); ++i) {
    blocks.push_back(Block{bins[i].weight, bins[i].value, i, i + 1});
    while (blocks.size() >= 2 && blocks[blocks.size() - 2].value > blocks.back().value) {
      Block b = blocks.back();
      blocks.pop_back();
      Block& a = blocks.back();
      a.value = (a.value * a.weight + b.value * b.weight) / (a.weight + b.weight);
      a.weight += b.weight;
      a.to = b.to;
    }
  }
  for (const Block& blk : blocks)
    for (size_t i = blk.from; i < blk.to; ++i)
      table.points.emplace_back(static_cast<float>(bins[i].raw_sum / bins[i].n), static_cast<float>(clamp01(static_cast<float>(blk.value))));
  table.recordings = static_cast<int>(samples.size());
  return table;
}

std::string phrase_key(const std::string& text) {
  const std::string w = tifa::canonical_word(text);
  if (!w.empty()) return w;
  if (tifa::tidy_words(text) == "tifa") return "tifa";
  const std::string place = tifa::place_named(text);
  if (!place.empty()) return "place: " + place;
  return "";
}

std::vector<std::string> expected_phrases(const std::string& wav_path) {
  namespace fs = std::filesystem;
  std::vector<std::string> said;
  const fs::path p(wav_path);
  fs::path txt = p;
  txt.replace_extension(".txt");
  std::error_code ec;
  if (fs::exists(txt, ec)) {
    std::ifstream in(txt.string());
    std::string line;
    while (std::getline(in, line)) {
      while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
      if (!line.empty() && !phrase_key(line).empty()) said.push_back(line);
    }
    return said;
  }
  std::string name = p.stem().string();
  for (char& c : name)
    if (c == '-' || c == '_') c = ' ';
  if (!phrase_key(name).empty()) said.push_back(name);
  return said;
}

bool judge_recordings(const std::string& dir, const HearFile& hear, CalibrationRun& run, std::string& err) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) {
    err = dir + " is not a folder";
    return false;
  }
  std::vector<std::string> files;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (!entry.is_regular_file()) continue;
    std::string ext = entry.path().extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".wav") files.push_back(entry.path().string());
  }
  if (ec) {
    err = "cannot read " + dir + ": " + ec.message();
    return false;
  }
  if (files.empty()) {
    err = "no WAV files in " + dir;
    return false;
  }
  std::sort(files.begin(), files.end());
  for (const std::string& file : files) {
    const std::string name = fs::path(file).filename().string();
    std::vector<std::string> expected = expected_phrases(file);
    std::vector<std::string> left;  // the keys still expected
    for (const auto& e : expected) left.push_back(phrase_key(e));
    const bool none_expected = expected.empty();  // a recording of speech that is none of hers
    const std::vector<Phrase> heard = hear(file);
    run.files++;
    std::string line = name + ": ";
    bool first = true;
    if (heard.empty()) {
      line += "nothing heard";
      first = false;
    }
    for (const Phrase& p : heard) {
      CalibrationSample s;
      s.file = name;
      s.heard = p.text;
      s.raw = p.raw_conf;
      const std::string key = phrase_key(p.text);
      auto it = std::find(left.begin(), left.end(), key);
      s.right = !key.empty() && it != left.end();
      if (s.right) {
        s.expected = expected[static_cast<size_t>(it - left.begin())];
        expected.erase(expected.begin() + (it - left.begin()));
        left.erase(it);
        run.right++;
      } else {
        run.wrong++;
      }
      char buf[160];
      std::snprintf(buf, sizeof buf, "%sheard \"%s\" at %.0f%%: %s", first ? "" : "; ", p.text.c_str(), static_cast<double>(s.raw) * 100.0,
                    s.right ? "right" : (none_expected ? "wrong (none of hers was said)" : "wrong"));
      line += buf;
      first = false;
      run.samples.push_back(s);
    }
    for (const auto& e : expected) {
      run.missed++;
      line += (first ? "" : "; ") + std::string("missed \"") + e + "\"";
      first = false;
    }
    run.report.push_back(line);
  }
  return true;
}

}  // namespace ears
}  // namespace tifa
