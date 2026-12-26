// Minimal WAV reading and writing.
#pragma once

#include <string>
#include <vector>

namespace aero {

struct StereoFrame {
  double left = 0.0;
  double right = 0.0;
};

// 16-bit stereo with triangular dither. Throws std::runtime_error on failure.
void writeWav(const std::string& path, const std::vector<StereoFrame>& audio);

// Mono mix-down of a PCM (8/16/24/32-bit) or 32-bit float file, at its own rate.
std::vector<double> readWavMono(const std::string& path, double& sampleRate);

}  // namespace aero
