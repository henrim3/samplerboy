#pragma once
#include "audio_soundmaker.h"
#include "chromatic_soundmaker.h"
#include "mixer.h"
#include "multisampler_soundmaker.h"
#include "sampler_soundmaker.h"
#include <memory>
#include <string>
#include <vector>

struct Soundmaker {
  AudioSoundmaker audio;
  SamplerSoundmaker sampler;
  MultiSamplerSoundmaker multisampler;
  ChromaticSoundmaker chromatic;
  bool is_sampler = false;
  bool is_multisampler = false;
  bool is_chromatic = false;
  size_t track = 0;
  size_t group = 0;
  std::string name;
  std::string filename;

  AudioSoundmaker & sound() {
    if ( is_chromatic )
      return chromatic;
    if ( is_multisampler )
      return multisampler;
    return is_sampler ? static_cast<AudioSoundmaker &>( sampler ) : audio;
  }
  const AudioSoundmaker & sound() const {
    if ( is_chromatic )
      return chromatic;
    if ( is_multisampler )
      return multisampler;
    return is_sampler ? static_cast<const AudioSoundmaker &>( sampler ) : audio;
  }
  AudioSoundmaker & edit_sound() {
    if ( is_multisampler || is_chromatic ) {
      auto * pad = row_sampler().pad( row_sampler().active_pad() );
      return pad ? pad->sound : audio;
    }
    return sound();
  }
  MultiSamplerSoundmaker & row_sampler() {
    return is_chromatic ? static_cast<MultiSamplerSoundmaker &>( chromatic )
                        : multisampler;
  }
  const MultiSamplerSoundmaker & row_sampler() const {
    return is_chromatic
             ? static_cast<const MultiSamplerSoundmaker &>( chromatic )
             : multisampler;
  }
};

class Tracks {
public:
  Tracks();
  std::vector<std::unique_ptr<Soundmaker>> soundmakers;
  std::vector<std::unique_ptr<Mixer>> tracks;
  Mixer master;
  size_t selected = 0;
  bool add_track();
  bool delete_track( size_t track );
  bool delete_selected_soundmaker();
  void add_soundmaker( std::unique_ptr<Soundmaker> soundmaker );
  bool select_soundmaker( int direction );
  bool route_selected( size_t track );
  std::vector<size_t> sampler_groups() const;
  size_t next_sampler_group() const;
  size_t sampler_group_size( size_t group ) const;
  void render( float * output, size_t frames, int rate );
  void set_metronome_mode( MetronomeMode mode );
  MetronomeMode metronome_mode() const {
    return _metronome_mode;
  }
  void set_metronome_volume( int volume );
  int metronome_volume() const {
    return _metronome_volume;
  }
  void toggle_transport();
  void start_transport_count_in();
  void cancel_transport_count_in();
  bool create_sequence();
  bool duplicate_sequence();
  bool append_sequence_to( size_t target );
  bool delete_sequence();
  bool change_sequence( int delta );
  void synchronize_sequences();
  void adjust_tempo( int delta );
  void adjust_sequence_bars( int delta );
  bool double_sequence_length();
  bool half_sequence_length();

private:
  void synchronize_sequences( size_t active );
  std::array<std::array<float, 1024>, 64> _sidechain_buses{};
  MetronomeMode _metronome_mode = MetronomeMode::Off;
  int _metronome_volume = 100;
};
