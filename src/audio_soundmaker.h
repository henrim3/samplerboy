#pragma once
#include <cstddef>
#include <vector>

class AudioSoundmaker {
public:
  virtual ~AudioSoundmaker() = default;
  virtual void set_samples( std::vector<float> samples );
  void adjust_start( int delta );
  void adjust_end( int delta );
  void toggle_gate() {
    _gated = !_gated;
  }
  void press();
  void release();
  void render( float * output, size_t frames );
  size_t frames() const {
    return _samples.size() / 2;
  }
  size_t start() const {
    return _start;
  }
  size_t end() const {
    return _end;
  }
  bool gated() const {
    return _gated;
  }
  const std::vector<float> & samples() const {
    return _samples;
  }

protected:
  std::vector<float> _samples;
  size_t _start = 0, _end = 0, _position = 0;
  bool _gated = false, _playing = false;
};
