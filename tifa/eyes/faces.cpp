// tifa_eyes (iteration 10): faces. YuNet finds a face, SFace makes a
// fingerprint of it, and the fingerprint is matched against the faces she
// has seen (cosine 0.363 or more is the same person, SFace's own threshold).
// A face seen side-on is read with less confidence: below 0.6 the mind
// counts it as doubtful and looks again before deciding who it is.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>

#include "tifa/json_min.h"
#include "vision.h"

namespace tifa {
namespace eyes {

struct FaceBook::Impl {
  cv::Ptr<cv::FaceDetectorYN> detector;
  cv::Ptr<cv::FaceRecognizerSF> recognizer;
};

namespace {

// A new face is filed only from a face this many pixels wide (in the
// camera's own picture) or more: smaller, its fingerprint is not reliable.
constexpr float kFileFacePixels = 60.f;

bool readable(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return f.good();
}

// 1 face-on, 0 side-on: where the nose sits between the eyes, and how far
// apart the eyes look for the size of the face (they close up as the head turns).
float frontal_of(const cv::Mat& row) {
  const float w = row.at<float>(0, 2);
  const float re_x = row.at<float>(0, 4), re_y = row.at<float>(0, 5), le_x = row.at<float>(0, 6), le_y = row.at<float>(0, 7);
  const float nose_x = row.at<float>(0, 8);
  const float eyes = std::sqrt((le_x - re_x) * (le_x - re_x) + (le_y - re_y) * (le_y - re_y));
  const float off = std::fabs(nose_x - 0.5f * (re_x + le_x)) / (std::max)(1.f, eyes);
  const float by_nose = (std::min)(1.f, (std::max)(0.f, 1.f - (off - 0.1f) / 0.3f));
  const float apart = eyes / (std::max)(1.f, w);
  const float by_eyes = (std::min)(1.f, (std::max)(0.f, (apart - 0.2f) / 0.15f));
  return (std::min)(by_nose, by_eyes);
}

}  // namespace

bool FaceBook::load_models(const std::string& yunet, const std::string& sface, std::string& err) {
  ready_ = false;
  if (!readable(yunet)) {
    err = "cannot read the face finder (YuNet): " + yunet;
    return false;
  }
  if (!readable(sface)) {
    err = "cannot read the face recognizer (SFace): " + sface;
    return false;
  }
  try {
    impl_ = std::make_shared<Impl>();
    impl_->detector = cv::FaceDetectorYN::create(yunet, "", cv::Size(320, 320), 0.6f, 0.3f, 50);
    impl_->recognizer = cv::FaceRecognizerSF::create(sface, "");
  } catch (const cv::Exception& e) {
    err = e.what();
    impl_.reset();
    return false;
  }
  ready_ = impl_->detector && impl_->recognizer;
  if (!ready_) err = "the face models did not load";
  return ready_;
}

std::vector<FaceBook::Seen> FaceBook::find(const cv::Mat& bgr) {
  std::vector<Seen> out;
  if (!ready_ || bgr.empty()) return out;
  impl_->detector->setInputSize(bgr.size());
  cv::Mat faces;
  impl_->detector->detect(bgr, faces);
  for (int i = 0; i < faces.rows; ++i) {
    const cv::Mat row = faces.row(i);
    Seen s;
    s.box = cv::Rect(cv::Point(static_cast<int>(row.at<float>(0, 0)), static_cast<int>(row.at<float>(0, 1))),
                     cv::Size(static_cast<int>(row.at<float>(0, 2)), static_cast<int>(row.at<float>(0, 3))));
    s.score = row.at<float>(0, 14);
    s.frontal = frontal_of(row);
    s.conf = (std::min)(0.95f, s.score) * (0.45f + 0.55f * s.frontal);
    out.push_back(s);
  }
  return out;
}

bool FaceBook::look(const cv::Mat& bgr, const cv::Rect& region, const std::string& introduced, Seen& out) {
  if (!ready_ || bgr.empty()) return false;
  const cv::Rect r = region & cv::Rect(0, 0, bgr.cols, bgr.rows);
  if (r.area() <= 0) return false;
  // A small region is scaled up: the finder works best with a face of 40
  // pixels or more and some room around it.
  cv::Mat img = bgr(r);
  double scale = 1.0;
  if (img.cols < 200) {
    scale = 200.0 / img.cols;
    cv::resize(img, img, cv::Size(), scale, scale, cv::INTER_LINEAR);
  }
  impl_->detector->setInputSize(img.size());
  cv::Mat faces;
  impl_->detector->detect(img, faces);
  if (faces.empty() || faces.rows == 0) return false;
  int best = 0;
  for (int i = 1; i < faces.rows; ++i)
    if (faces.at<float>(i, 2) * faces.at<float>(i, 3) > faces.at<float>(best, 2) * faces.at<float>(best, 3)) best = i;
  const cv::Mat row = faces.row(best);
  out = Seen{};
  out.box = cv::Rect(static_cast<int>(row.at<float>(0, 0) / scale) + r.x, static_cast<int>(row.at<float>(0, 1) / scale) + r.y,
                     static_cast<int>(row.at<float>(0, 2) / scale), static_cast<int>(row.at<float>(0, 3) / scale));
  out.score = row.at<float>(0, 14);
  out.frontal = frontal_of(row);
  // A face a few pixels across in the camera's own picture says less, however it is scaled.
  const float pixels = static_cast<float>(row.at<float>(0, 2) / scale);
  const float size_ok = (std::min)(1.f, (std::max)(0.5f, pixels / 40.f));
  out.conf = (std::min)(0.95f, out.score) * (0.45f + 0.55f * out.frontal) * size_ok;
  // Whose face: its fingerprint against every view in the gallery.
  cv::Mat aligned, feature;
  try {
    impl_->recognizer->alignCrop(img, row, aligned);
    impl_->recognizer->feature(aligned, feature);
  } catch (const cv::Exception&) {
    return false;
  }
  feature = feature.clone();
  int who = -1;
  double best_cos = -1.0;
  for (size_t e = 0; e < gallery_.size(); ++e)
    for (const auto& f : gallery_[e].features) {
      const double c = impl_->recognizer->match(feature, f, cv::FaceRecognizerSF::FR_COSINE);
      if (c > best_cos) {
        best_cos = c;
        who = static_cast<int>(e);
      }
    }
  if (who >= 0 && best_cos >= match_threshold) {
    out.name = gallery_[static_cast<size_t>(who)].name;
    // A clear new view of someone known is kept (up to five), so a turn of
    // the head or a change of light is still them.
    auto& views = gallery_[static_cast<size_t>(who)].features;
    if (out.conf >= 0.6f && views.size() < 5 && best_cos < 0.8) views.push_back(feature);
    return true;
  }
  if (out.conf < 0.6f || pixels < kFileFacePixels) {
    // Too doubtful to file: a face she does not know, seen side-on or too
    // small for its fingerprint to be trusted (a known face is told from
    // fewer pixels than a new one is filed from, as people do). The nearest
    // guess, if any, at a doubtful confidence: she looks again, closer.
    out.conf = (std::min)(out.conf, 0.55f);
    out.name = who >= 0 && best_cos >= 0.25 ? gallery_[static_cast<size_t>(who)].name : std::string("someone");
    return true;
  }
  // Someone new, seen clearly: filed under the name they were introduced by,
  // or "person N". An introduced name already filed gets this as another view.
  std::string name = introduced;
  if (name.empty()) name = "person " + std::to_string(++unnamed_);
  for (auto& e : gallery_)
    if (e.name == name) {
      if (e.features.size() < 5) e.features.push_back(feature);
      out.name = name;
      return true;
    }
  gallery_.push_back(Entry{name, {feature}});
  out.name = name;
  out.is_new = true;
  return true;
}

bool FaceBook::save(const std::string& path, std::string& err) const {
  json::Value v = json::Value::object();
  v.set("format", "tifa-faces-1");
  v.set("unnamed", unnamed_);
  json::Value faces = json::Value::array();
  for (const auto& e : gallery_) {
    json::Value je = json::Value::object();
    je.set("name", e.name);
    json::Value views = json::Value::array();
    for (const auto& f : e.features) {
      json::Value jf = json::Value::array();
      const cv::Mat flat = f.reshape(1, 1);
      for (int i = 0; i < flat.cols; ++i) jf.push(flat.at<float>(0, i));
      views.push(jf);
    }
    je.set("views", views);
    faces.push(je);
  }
  v.set("faces", faces);
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      err = "cannot write " + tmp;
      return false;
    }
    out << v.dump() << "\n";
    if (!out) {
      err = "could not finish writing " + tmp;
      return false;
    }
  }
  std::remove(path.c_str());
  if (std::rename(tmp.c_str(), path.c_str()) != 0) {
    err = "cannot replace " + path;
    return false;
  }
  return true;
}

bool FaceBook::load(const std::string& path, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot read " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  json::Value v;
  if (!json::Value::parse(ss.str(), v, err)) return false;
  if (v["format"].as_string() != "tifa-faces-1") {
    err = path + " is not a face gallery (format tifa-faces-1)";
    return false;
  }
  std::vector<Entry> loaded;
  for (const auto& je : v["faces"].items()) {
    Entry e;
    e.name = je["name"].as_string();
    for (const auto& jf : je["views"].items()) {
      cv::Mat f(1, static_cast<int>(jf.size()), CV_32F);
      for (size_t i = 0; i < jf.size(); ++i) f.at<float>(0, static_cast<int>(i)) = static_cast<float>(jf[i].as_number());
      e.features.push_back(f);
    }
    if (!e.name.empty() && !e.features.empty()) loaded.push_back(e);
  }
  gallery_ = loaded;
  unnamed_ = static_cast<int>(v["unnamed"].as_number());
  return true;
}

}  // namespace eyes
}  // namespace tifa
