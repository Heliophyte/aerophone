// Live audio through whatever the operating system itself provides: ALSA on
// Linux (loaded at run time), Audio Queue on macOS, waveOut on Windows.
#pragma once

#include <functional>
#include <memory>
#include <span>

#include "wav.hpp"

namespace aero {

class AudioDevice {
 public:
  using Fill = std::function<void(std::span<StereoFrame>)>;  // called on the audio thread

  // Opens the default output at 48 kHz stereo and starts pulling audio.
  // Throws std::runtime_error with a readable reason when that is impossible.
  static std::unique_ptr<AudioDevice> open(Fill fill);
  virtual ~AudioDevice() = default;
};

}  // namespace aero
