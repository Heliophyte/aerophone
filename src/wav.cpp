#include "wav.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "dsp.hpp"

namespace aero {
namespace {

void put(std::string& out, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
}

std::uint32_t get(const std::string& in, std::size_t at, int bytes) {
  if (at + static_cast<std::size_t>(bytes) > in.size()) throw std::runtime_error("truncated WAV file");
  std::uint32_t v = 0;
  for (int i = 0; i < bytes; ++i) v |= static_cast<std::uint32_t>(static_cast<unsigned char>(in[at + static_cast<std::size_t>(i)])) << (8 * i);
  return v;
}

}  // namespace

void writeWav(const std::string& path, const std::vector<StereoFrame>& audio) {
  const auto rate = static_cast<std::uint32_t>(kSampleRate);
  const auto dataBytes = static_cast<std::uint32_t>(audio.size() * 4);
  std::string out = "RIFF";
  out.reserve(audio.size() * 4 + 44);
  put(out, 36 + dataBytes, 4);
  out += "WAVEfmt ";
  put(out, 16, 4);
  put(out, 1, 2);  // PCM
  put(out, 2, 2);
  put(out, rate, 4);
  put(out, rate * 4, 4);
  put(out, 4, 2);
  put(out, 16, 2);
  out += "data";
  put(out, dataBytes, 4);

  Rng dither(0xD17);
  const auto quantize = [&](double v) {
    const double scaled = std::clamp(v, -1.0, 1.0) * 32766.0 + 0.5 * (dither.bipolar() + dither.bipolar());
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(std::clamp(scaled, -32768.0, 32767.0))));
  };
  for (const StereoFrame& f : audio) {
    put(out, quantize(f.left), 2);
    put(out, quantize(f.right), 2);
  }

  std::ofstream file(path, std::ios::binary);
  file.write(out.data(), static_cast<std::streamsize>(out.size()));
  file.close();
  if (!file) throw std::runtime_error("cannot write " + path);
}

std::vector<double> readWavMono(const std::string& path, double& sampleRate) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("cannot open " + path);
  const std::string in((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  if (in.size() < 12 || in.compare(0, 4, "RIFF") != 0 || in.compare(8, 4, "WAVE") != 0)
    throw std::runtime_error(path + " is not a WAV file");

  std::uint32_t format = 0, channels = 0, bits = 0;
  sampleRate = 0.0;
  for (std::size_t at = 12; at + 8 <= in.size();) {
    const std::string id = in.substr(at, 4);
    const std::size_t size = get(in, at + 4, 4);
    const std::size_t body = at + 8;
    if (id == "fmt ") {
      format = get(in, body, 2);
      channels = get(in, body + 2, 2);
      sampleRate = get(in, body + 4, 4);
      bits = get(in, body + 14, 2);
      if (format == 0xFFFE) format = get(in, body + 24, 2);  // extensible
    } else if (id == "data") {
      const bool isFloat = format == 3 && bits == 32;
      const bool isPcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
      if (channels == 0 || !(isFloat || isPcm)) throw std::runtime_error(path + ": unsupported WAV encoding");
      const std::size_t width = bits / 8;
      const std::size_t frames = std::min(size, in.size() - body) / (width * channels);
      std::vector<double> mono(frames, 0.0);
      for (std::size_t i = 0; i < frames; ++i) {
        for (std::size_t c = 0; c < channels; ++c) {
          const std::uint32_t raw = get(in, body + (i * channels + c) * width, static_cast<int>(width));
          double v = 0.0;
          if (isFloat) v = std::bit_cast<float>(raw);
          else if (bits == 8) v = (static_cast<double>(raw) - 128.0) / 128.0;
          else v = static_cast<std::int32_t>(raw << (32 - bits)) / 2147483648.0;
          mono[i] += v / channels;
        }
      }
      return mono;
    }
    at = body + size + (size & 1);
  }
  throw std::runtime_error(path + " has no audio data");
}

}  // namespace aero
