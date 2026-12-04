#pragma once
#include "audio_soundmaker.h"
#include <utility>

class SamplerSoundmaker : public AudioSoundmaker {
public:
  void set_samples( std::vector<float> samples ) override;
  SoundState state() const override;
  bool apply_state( const SoundState & state ) override;
  void chop( size_t count );
  void select_chop( int direction );
  size_t sequence_rows() const override {
    return _chops.empty() ? 1 : _chops.size();
  }
  std::pair<size_t, size_t> sequence_range( size_t row ) const override;
  size_t chop_index() const {
    return _chop_index;
  }
  size_t chop_count() const {
    return _chops.size();
  }
  const std::vector<std::pair<size_t, size_t>> & chops() const {
    return _chops;
  }

private:
  std::vector<std::pair<size_t, size_t>> _chops;
  size_t _chop_index = 0, _main_start = 0, _main_end = 0;
};
