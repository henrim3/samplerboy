#pragma once
#include "audio_soundmaker.h"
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
  bool is_sampler = false;
  bool is_multisampler = false;
  size_t track = 0;
  size_t group = 0;
  std::string name;
  std::string filename;

  AudioSoundmaker & sound() {
    if ( is_multisampler )
      return multisampler;
    return is_sampler ? static_cast<AudioSoundmaker &>( sampler ) : audio;
  }
  const AudioSoundmaker & sound() const {
    if ( is_multisampler )
      return multisampler;
    return is_sampler ? static_cast<const AudioSoundmaker &>( sampler ) : audio;
  }
  AudioSoundmaker & edit_sound() {
    if ( is_multisampler ) {
      auto * pad = multisampler.pad( multisampler.active_pad() );
      return pad ? pad->sound : audio;
    }
    return sound();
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
  void toggle_transport();
  void adjust_tempo( int delta );
  void adjust_sequence_bars( int delta );
};
