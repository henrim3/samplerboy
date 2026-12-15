#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Stereo 48 kHz capture, stored in the same float format as the sampler.
class PhoneTake {
public:
  static constexpr int sample_rate = 48000;
  static constexpr size_t max_frames = sample_rate * 120;
  void start();
  void stop();
  void push( const std::int16_t * stereo, size_t frames );
  bool recording() const {
    return recording_;
  }
  float peak() const {
    return peak_;
  }
  size_t frames() const {
    return samples_.size() / 2;
  }
  const std::vector<float> & samples() const {
    return samples_;
  }
  std::vector<float> take();

private:
  bool recording_ = false;
  float peak_ = 0;
  std::vector<float> samples_;
};

// Reads only the Brick's UAC2 gadget. All calls are made on the UI thread;
// read() uses nonblocking ALSA I/O and never runs in the playback callback.
class PhoneCapture {
public:
  PhoneCapture();
  ~PhoneCapture();
  PhoneCapture( const PhoneCapture & ) = delete;
  PhoneCapture & operator=( const PhoneCapture & ) = delete;
  bool open( std::string & error );
  bool poll( PhoneTake & take, std::string & error );
  void close();
  bool is_open() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
