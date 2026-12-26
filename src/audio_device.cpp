#include "audio_device.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "dsp.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#elif defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#else
#include <dlfcn.h>
#endif

namespace aero {
namespace {

constexpr std::size_t kFrames = 1024;  // per buffer, 21 ms

void convert(std::span<const StereoFrame> in, std::int16_t* out) {
  for (const StereoFrame& f : in) {
    *out++ = static_cast<std::int16_t>(std::lround(std::clamp(f.left, -1.0, 1.0) * 32767.0));
    *out++ = static_cast<std::int16_t>(std::lround(std::clamp(f.right, -1.0, 1.0) * 32767.0));
  }
}

#if defined(_WIN32)

class WaveOutDevice final : public AudioDevice {
 public:
  explicit WaveOutDevice(Fill fill) : fill_(std::move(fill)), ready_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = static_cast<DWORD>(kSampleRate);
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (!ready_ || waveOutOpen(&handle_, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(ready_), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
      if (ready_) CloseHandle(ready_);
      throw std::runtime_error("Windows has no usable audio output");
    }
    for (std::size_t i = 0; i < headers_.size(); ++i) {
      samples_[i].assign(kFrames * 2, 0);
      headers_[i].lpData = reinterpret_cast<LPSTR>(samples_[i].data());
      headers_[i].dwBufferLength = static_cast<DWORD>(kFrames * 4);
      waveOutPrepareHeader(handle_, &headers_[i], sizeof(WAVEHDR));
      headers_[i].dwFlags |= WHDR_DONE;
    }
    thread_ = std::thread([this] { run(); });
  }
  ~WaveOutDevice() override {
    running_ = false;
    SetEvent(ready_);
    thread_.join();
    waveOutReset(handle_);
    for (WAVEHDR& h : headers_) waveOutUnprepareHeader(handle_, &h, sizeof(WAVEHDR));
    waveOutClose(handle_);
    CloseHandle(ready_);
  }

 private:
  void run() {
    std::vector<StereoFrame> frames(kFrames);
    while (running_) {
      for (std::size_t i = 0; i < headers_.size() && running_; ++i) {
        if (!(headers_[i].dwFlags & WHDR_DONE)) continue;
        fill_(frames);
        convert(frames, samples_[i].data());
        headers_[i].dwFlags &= ~static_cast<DWORD>(WHDR_DONE);
        // With the device gone, take the buffer back so that time goes on.
        if (waveOutWrite(handle_, &headers_[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) headers_[i].dwFlags |= WHDR_DONE;
      }
      WaitForSingleObject(ready_, 100);
    }
  }

  Fill fill_;
  HANDLE ready_;
  HWAVEOUT handle_ = nullptr;
  std::array<WAVEHDR, 4> headers_{};
  std::array<std::vector<std::int16_t>, 4> samples_;
  std::atomic<bool> running_{true};
  std::thread thread_;
};
using NativeDevice = WaveOutDevice;

#elif defined(__APPLE__)

class AudioQueueDevice final : public AudioDevice {
 public:
  explicit AudioQueueDevice(Fill fill) : fill_(std::move(fill)), frames_(kFrames) {
    AudioStreamBasicDescription format{};
    format.mSampleRate = kSampleRate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    format.mChannelsPerFrame = 2;
    format.mBitsPerChannel = 16;
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = format.mBytesPerPacket = 4;
    if (AudioQueueNewOutput(&format, &AudioQueueDevice::refill, this, nullptr, nullptr, 0, &queue_) != noErr)
      throw std::runtime_error("macOS refused to open an audio output");
    for (int i = 0; i < 4; ++i) {
      AudioQueueBufferRef buffer = nullptr;
      if (AudioQueueAllocateBuffer(queue_, static_cast<UInt32>(kFrames * 4), &buffer) != noErr) {
        AudioQueueDispose(queue_, true);
        throw std::runtime_error("macOS could not allocate audio buffers");
      }
      refill(this, queue_, buffer);
    }
    if (AudioQueueStart(queue_, nullptr) != noErr) {
      AudioQueueDispose(queue_, true);
      throw std::runtime_error("macOS could not start audio playback");
    }
  }
  ~AudioQueueDevice() override {
    AudioQueueStop(queue_, true);
    AudioQueueDispose(queue_, true);
  }

 private:
  static void refill(void* self, AudioQueueRef queue, AudioQueueBufferRef buffer) {
    auto& device = *static_cast<AudioQueueDevice*>(self);
    device.fill_(device.frames_);
    convert(device.frames_, static_cast<std::int16_t*>(buffer->mAudioData));
    buffer->mAudioDataByteSize = static_cast<UInt32>(kFrames * 4);
    AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
  }

  Fill fill_;
  std::vector<StereoFrame> frames_;
  AudioQueueRef queue_ = nullptr;
};
using NativeDevice = AudioQueueDevice;

#else

// The few ALSA entry points we need, resolved at run time so that building
// takes nothing but a compiler. PipeWire and PulseAudio both answer to these.
class AlsaDevice final : public AudioDevice {
 public:
  explicit AlsaDevice(Fill fill) : fill_(std::move(fill)) {
    library_ = dlopen("libasound.so.2", RTLD_NOW);
    if (!library_) throw std::runtime_error("libasound.so.2 not found (install your distribution's ALSA library)");
    try {
      load(open_, "snd_pcm_open");
      load(setParams_, "snd_pcm_set_params");
      load(write_, "snd_pcm_writei");
      load(recover_, "snd_pcm_recover");
      load(drop_, "snd_pcm_drop");
      load(close_, "snd_pcm_close");
      load(describe_, "snd_strerror");
      load(setErrorHandler_, "snd_lib_error_set_handler");
      setErrorHandler_(&AlsaDevice::quiet);  // its complaints would tear up the display
      if (const int code = connect(); code < 0) throw std::runtime_error(std::string("no 48 kHz stereo output from ALSA: ") + describe_(code));
    } catch (...) {
      release();
      throw;
    }
    thread_ = std::thread([this] { run(); });
  }
  ~AlsaDevice() override {
    running_ = false;
    thread_.join();
    release();
  }

 private:
  template <class F>
  void load(F& function, const char* name) {
    function = reinterpret_cast<F>(dlsym(library_, name));
    if (!function) throw std::runtime_error(std::string("libasound lacks ") + name);
  }
  int connect() {
    int code = open_(&pcm_, "default", 0 /* playback */, 0);
    if (code < 0) {
      pcm_ = nullptr;
      return code;
    }
    code = setParams_(pcm_, 2 /* S16_LE */, 3 /* interleaved */, 2, static_cast<unsigned>(kSampleRate), 1, 80000);
    if (code < 0) disconnect();
    return code;
  }
  void disconnect() {
    if (pcm_) close_(pcm_);
    pcm_ = nullptr;
  }
  static void quiet(const char*, int, const char*, int, const char*, ...) {}

  void run() {
    std::vector<StereoFrame> frames(kFrames);
    std::vector<std::int16_t> samples(kFrames * 2);
    using Clock = std::chrono::steady_clock;
    Clock::time_point retry;
    while (running_) {
      fill_(frames);
      convert(frames, samples.data());
      for (std::size_t done = 0; running_ && pcm_ && done < kFrames;) {
        const long wrote = write_(pcm_, samples.data() + 2 * done, kFrames - done);
        if (wrote >= 0) {
          done += static_cast<std::size_t>(wrote);
        } else if (recover_(pcm_, static_cast<int>(wrote), 1) < 0) {
          disconnect();
          retry = Clock::now() + std::chrono::seconds(1);
        }
      }
      if (pcm_) continue;
      // The device went away: keep time without it and look again every second.
      std::this_thread::sleep_for(std::chrono::duration<double>(kFrames * kDt));
      if (Clock::now() < retry) continue;
      retry = Clock::now() + std::chrono::seconds(1);
      connect();
    }
    if (pcm_) drop_(pcm_);
  }
  void release() {
    disconnect();
    if (library_) dlclose(library_);
    library_ = nullptr;
  }

  Fill fill_;
  void* library_ = nullptr;
  void* pcm_ = nullptr;
  int (*open_)(void**, const char*, int, int) = nullptr;
  int (*setParams_)(void*, int, int, unsigned, unsigned, int, unsigned) = nullptr;
  long (*write_)(void*, const void*, unsigned long) = nullptr;
  int (*recover_)(void*, int, int) = nullptr;
  int (*drop_)(void*) = nullptr;
  int (*close_)(void*) = nullptr;
  const char* (*describe_)(int) = nullptr;
  int (*setErrorHandler_)(void (*)(const char*, int, const char*, int, const char*, ...)) = nullptr;
  std::atomic<bool> running_{true};
  std::thread thread_;
};
using NativeDevice = AlsaDevice;

#endif

}  // namespace

std::unique_ptr<AudioDevice> AudioDevice::open(Fill fill) { return std::make_unique<NativeDevice>(std::move(fill)); }

}  // namespace aero
