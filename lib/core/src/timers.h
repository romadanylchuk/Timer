#pragma once

#include <cstdint>

namespace cube {

class Stopwatch {
 public:
  void start(uint32_t now) {
    if (!running_) { running_ = true; startMs_ = now; }
  }
  void stop(uint32_t now) {
    if (running_) { accumMs_ += now - startMs_; running_ = false; }
  }
  void reset(uint32_t now) {
    accumMs_ = 0;
    startMs_ = now;
  }
  bool running() const { return running_; }
  uint32_t elapsed(uint32_t now) const { return accumMs_ + (running_ ? now - startMs_ : 0); }

 private:
  bool running_ = false;
  uint32_t accumMs_ = 0;
  uint32_t startMs_ = 0;
};

// Endless countdown: when it reaches zero it starts again from the full period.
class LoopCountdown {
 public:
  void start(uint32_t periodMs, uint32_t now) {
    periodMs_ = periodMs ? periodMs : 1000;
    startMs_ = now;
    active_ = true;
  }
  void stop() { active_ = false; }
  bool active() const { return active_; }
  uint32_t period() const { return periodMs_; }
  // Completed periods since start.
  uint32_t wraps(uint32_t now) const { return active_ ? (now - startMs_) / periodMs_ : 0; }
  // Remaining time in the current period, (0, period].
  uint32_t remaining(uint32_t now) const {
    if (!active_) return periodMs_;
    return periodMs_ - (now - startMs_) % periodMs_;
  }

 private:
  bool active_ = false;
  uint32_t periodMs_ = 1000;
  uint32_t startMs_ = 0;
};

}  // namespace cube
