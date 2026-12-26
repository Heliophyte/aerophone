// The interactive mode: fly the engines from the keyboard.
#pragma once

#include <utility>

#include "catalog.hpp"
#include "scene.hpp"

namespace aero {

// A key held down repeats: once after about half a second, then some thirty
// times a second. To a switch all of that is a single press.
class SwitchKey {
 public:
  // Whether this key event, at `now` seconds, flips the switch.
  bool flips(double now) {
    const double gap = now - last_;
    last_ = now;
    if (gap > 0.12) {
      doubtful_ = gap < 0.8;  // a second press, or the first repeat
      return true;
    }
    return std::exchange(doubtful_, false);  // a repeat, then, and the one before it too: flip back
  }

 private:
  double last_ = -10.0;
  bool doubtful_ = false;
};

// Runs until the user quits. Throws std::runtime_error without a terminal or
// an audio device.
void runCockpit(const Aircraft& first, const SceneOptions& options, bool running);

}  // namespace aero
