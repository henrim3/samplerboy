#pragma once
#include "audio_soundmaker.h"
#include <string>

class MultiSamplerSoundmaker : public AudioSoundmaker {
public:
  struct Pad {
    AudioSoundmaker sound;
    std::string name;
  };

  bool add_pad( std::vector<float> samples, int sample_rate, std::string name );
  bool duplicate_pad( size_t row );
  bool delete_pad( size_t row );
  void set_polyphonic( bool polyphonic ) override;
  size_t sequence_rows() const override {
    return _pads.size();
  }
  std::pair<size_t, size_t> sequence_range( size_t row ) const override;
  void audition( size_t row, bool gated, bool one_shot = false ) override;
  void stop_audition() override;
  void release() override;
  void render( float * output, size_t frames, int output_rate = 0 ) override;
  void toggle_transport() override;
  void stop() override;
  bool sample_playing() const override;
  size_t play_position() const override;
  bool select_pad( int delta );
  bool swap_pads( size_t first, size_t second );
  size_t active_pad() const {
    return _active_pad;
  }
  Pad * pad( size_t row );
  const Pad * pad( size_t row ) const;
  const std::vector<Pad> & pads() const {
    return _pads;
  }
  std::vector<Pad> & pads() {
    return _pads;
  }

protected:
  void sync_pad_state() {
    _gate_ticks.resize( _pads.size() );
    _active_pad = 0;
  }

private:
  std::vector<Pad> _pads;
  std::vector<size_t> _gate_ticks;
  size_t _active_pad = 0;
};
