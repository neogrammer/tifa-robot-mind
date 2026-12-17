// tifa_ears (iteration 15): the ears' confidence calibrated against
// recordings, so that 0.6 means what it says. The confidence the ears give a
// phrase is how far two recognizers agree on it (hearing.h), not the chance
// that the phrase is right: clean synthetic speech comes out at 85 to 100%
// and the user's own voice saying her name at 39%. A small table, made from
// recordings of a real voice in a real room, maps that raw agreement onto
// how often a phrase heard at that level was in fact what was said. The
// table is identity until recordings fill it, so the ears are as they were
// without one.
//
// The table is a JSON file, tifa-ears-calibration.json: a list of points
// (raw, calibrated), straight lines between them, running to 0 at 0 and 1
// at 1 outside the recordings' range, and never going down. The ears read
// it from TIFA_EARS_CALIBRATION, else from the model folder (next to
// am/final.mdl), else none. tifa_ears --calibrate DIR hears every WAV in a
// folder named for what was said (stop.wav, tifa-come-here.wav, as
// tools/make-ears-samples names them; a .txt beside a WAV lists what it
// holds instead, one phrase a line; a name that is none of her phrases means
// nothing of hers was said), prints how sure the ears were of each against
// right or wrong, and writes the table.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "hearing.h"

namespace tifa {
namespace ears {

// The table: points (raw, calibrated), sorted by raw, calibrated never
// going down. Empty means identity.
struct Calibration {
  std::vector<std::pair<float, float>> points;
  int recordings = 0;  // how many phrases heard went into it (0 when written by hand)
  bool empty() const { return points.empty(); }
  // The calibrated confidence for a raw one: raw itself with no table; else
  // straight lines between the points, anchored at (0, 0) and (1, 1).
  float apply(float raw) const;
  // The JSON form, and reading it back. parse refuses a table whose points
  // are outside 0..1, or whose calibrated values go down.
  std::string dump() const;
  bool parse(const std::string& text, std::string& err);
  bool load(const std::string& path, std::string& err);
  bool save(const std::string& path, std::string& err) const;
  // Where the ears look for it: TIFA_EARS_CALIBRATION, else
  // <model folder>/tifa-ears-calibration.json ("" with no model folder).
  static std::string default_path(const std::string& model_dir);
};
constexpr const char* kCalibrationFile = "tifa-ears-calibration.json";

// One phrase heard from a recording: how sure the ears were (raw), and
// whether it was what the recording's name says was said.
struct CalibrationSample {
  float raw = 0.f;
  bool right = false;
  std::string file, heard, expected;
};

// The table from samples. The samples are sorted by raw confidence and taken
// kCalibrationBin at a time; each bin's calibrated value is the share of its
// phrases that were right, pulled toward the raw value by kCalibrationPrior
// pseudo-recordings that say the raw value is right (so a few recordings
// move the table a little, many move it where they say); bins that would
// make the table go down are pooled (isotonic regression). Fewer than two
// samples give an empty table (identity).
constexpr int kCalibrationBin = 5;
constexpr int kCalibrationPrior = 4;
Calibration calibrate(std::vector<CalibrationSample> samples);

// What a phrase comes down to, for judging a recording against its name:
// the known phrase in it, her name alone, or a place named; "" for none.
std::string phrase_key(const std::string& text);
// The phrases a recording should hold, from its name ("tifa-come-here.wav"
// says "tifa come here") or the .txt beside it (one phrase a line). Phrases
// that are none of hers are left out: a file of nothing but those should
// yield nothing.
std::vector<std::string> expected_phrases(const std::string& wav_path);

// Hears every WAV in a folder (sorted by name) with `hear`, which gives the
// phrases the ears make of one file, and judges each phrase heard against
// what the file should hold: right when its key is one still expected of the
// file, wrong otherwise (a phrase from a file of none of hers, or one more
// than was said); an expected phrase never heard is missed. One line per
// file in `report`, for printing. False with err when the folder cannot be
// read or holds no WAV.
struct CalibrationRun {
  std::vector<CalibrationSample> samples;
  int files = 0, right = 0, wrong = 0, missed = 0;
  std::vector<std::string> report;
};
using HearFile = std::function<std::vector<Phrase>(const std::string& path)>;
bool judge_recordings(const std::string& dir, const HearFile& hear, CalibrationRun& run, std::string& err);

}  // namespace ears
}  // namespace tifa
