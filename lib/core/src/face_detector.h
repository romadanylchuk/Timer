#pragma once

#include "core_types.h"

namespace cube {

// Finds which axis points up and reports it once it has been stable long enough.
// Built-in hysteresis: the stable axis only changes when ANOTHER axis becomes a
// clean candidate, so tilting the cube on its face never changes the face.
class FaceDetector {
 public:
  void configure(float maxAngleDeg, uint16_t stableMs);
  void reset();

  // Feed one accelerometer sample. Returns true when the stable axis changed.
  bool update(const Vec3& a, uint32_t nowMs);

  int stableAxis() const { return stable_; }       // -1 until known
  int candidateAxis() const { return candidate_; } // -1 while moving / between faces

  // Axis the vector is closest to, ignoring thresholds (-1 for a zero vector).
  static int dominantAxis(const Vec3& a);

 private:
  float cosMax_ = 0.819f;  // cos(35 deg)
  uint16_t stableMs_ = 400;
  int stable_ = -1;
  int candidate_ = -1;
  uint32_t candidateSince_ = 0;
};

}  // namespace cube
