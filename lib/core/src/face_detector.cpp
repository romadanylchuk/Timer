#include "face_detector.h"

namespace cube {

void FaceDetector::configure(float maxAngleDeg, uint16_t stableMs) {
  cosMax_ = std::cos(maxAngleDeg / 57.29578f);
  stableMs_ = stableMs;
}

void FaceDetector::reset() {
  stable_ = -1;
  candidate_ = -1;
  candidateSince_ = 0;
}

int FaceDetector::dominantAxis(const Vec3& a) {
  const float ax = std::fabs(a.x), ay = std::fabs(a.y), az = std::fabs(a.z);
  if (ax == 0 && ay == 0 && az == 0) return -1;
  if (ax >= ay && ax >= az) return a.x >= 0 ? 0 : 1;
  if (ay >= az) return a.y >= 0 ? 2 : 3;
  return a.z >= 0 ? 4 : 5;
}

bool FaceDetector::update(const Vec3& a, uint32_t nowMs) {
  int cand = -1;
  const float n = a.norm();
  // Only a cube lying still (about 1 g) can be on a face.
  if (n > 0.75f && n < 1.25f) {
    const int axis = dominantAxis(a);
    if (axis >= 0 && a.component(axis) / n >= cosMax_) cand = axis;
  }

  if (cand != candidate_) {
    candidate_ = cand;
    candidateSince_ = nowMs;
  }

  if (candidate_ >= 0 && candidate_ != stable_ &&
      static_cast<uint32_t>(nowMs - candidateSince_) >= stableMs_) {
    stable_ = candidate_;
    return true;
  }
  return false;
}

}  // namespace cube
