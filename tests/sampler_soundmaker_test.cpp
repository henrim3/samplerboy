#include "sampler_soundmaker.h"
#include "waveform_view.h"
#include <cassert>

int main() {
  std::vector<float> quiet_sample( 2400 * 2, 0 );
  for ( size_t frame = 1150; frame < 1250; ++frame )
    quiet_sample[2 * frame] = quiet_sample[2 * frame + 1] = 1;
  SamplerSoundmaker lazy;
  lazy.set_samples( quiet_sample );
  assert( lazy.chop_regions( 2, ChopMode::Lazy ).empty() );
  auto marked = lazy.chop_markers( { 800, 1600 } );
  assert( marked.size() == 3 );
  assert(( marked[0] == SampleRegion( 0, 800 ) ));
  assert(( marked[1] == SampleRegion( 800, 1600 ) ));
  assert(( marked[2] == SampleRegion( 1600, 2400 ) ));
  assert( lazy.chop_markers( { 1600, 800 } ).empty() );
  assert( lazy.chop_markers( { 2400 } ).empty() );

  SamplerSoundmaker equal;
  equal.set_samples( quiet_sample );
  equal.chop( 2, ChopMode::Equal );
  assert( equal.chops()[0].second == 1200 );

  SamplerSoundmaker mono_chops;
  std::vector<float> chop_samples( 10000 * 2 );
  for ( size_t frame = 0; frame < 5000; ++frame )
    chop_samples[2 * frame] = chop_samples[2 * frame + 1] = 1;
  for ( size_t frame = 5000; frame < 10000; ++frame )
    chop_samples[2 * frame] = chop_samples[2 * frame + 1] = 0.5f;
  mono_chops.set_samples( std::move( chop_samples ) );
  mono_chops.set_sample_rate( 48000 );
  mono_chops.chop( 2 );
  mono_chops.set_polyphonic( false );
  mono_chops.select_chop( 1 );
  mono_chops.set_chop_polyphonic( 0, true );
  mono_chops.set_chop_polyphonic( 1, true );
  mono_chops.press();
  float one_frame[2];
  mono_chops.render( one_frame, 1 );
  mono_chops.select_chop( 1 );
  mono_chops.press();
  float mono_output[600];
  mono_chops.render( mono_output, 300 );
  assert( std::abs( mono_output[598] - 0.5f ) < 0.001f );

  SamplerSoundmaker chop_gain;
  chop_gain.set_samples( std::vector<float>( 8, 1 ) );
  chop_gain.chop( 2 );
  chop_gain.set_gain_db( 6 );
  chop_gain.set_chop_gain_db( 1, -6 );
  assert( chop_gain.gain_db() == 6 );
  chop_gain.audition( 1, false );
  float quiet_chop[2];
  chop_gain.render( quiet_chop, 1, 48000 );
  assert( std::abs( quiet_chop[0] - 0.501187f ) < 0.001f );

  SamplerSoundmaker chop_pan;
  chop_pan.set_samples( std::vector<float>( 8, 1 ) );
  chop_pan.set_chops( { { 0, 2 }, { 2, 4 } } );
  chop_pan.set_pan( 35 );
  chop_pan.set_chop_pan( 0, -100 );
  chop_pan.audition( 0, false );
  float left_chop[2];
  chop_pan.render( left_chop, 1 );
  assert( std::abs( left_chop[0] - 1.0f ) < 0.001f &&
          std::abs( left_chop[1] ) < 0.001f );
  const auto chop_pan_state = chop_pan.state();
  assert( chop_pan_state.pan == 35 &&
          chop_pan_state.chop_parameters[0].pan == -100 );

  SamplerSoundmaker source;
  source.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  source.set_sample_rate( 44100 );
  source.chop( 2 );
  source.select_chop( 1 );
  source.select_chop( 1 );
  source.adjust_pitch( 5 );
  source.set_gate( true );
  source.set_polyphonic( true );
  auto extracted = source.extract_current_range();
  assert( extracted.frames() == 2 );
  assert( extracted.samples() == std::vector<float>( { 3, 3, 4, 4 } ) );
  assert( extracted.start() == 0 && extracted.end() == 2 );
  assert( extracted.chop_count() == 0 && extracted.chop_index() == 0 );
  assert( extracted.sample_rate() == 44100 );
  assert( extracted.pitch() == 5 && extracted.gated() );
  assert( extracted.polyphonic() );

  SamplerSoundmaker transient;
  std::vector<float> hits( 2400 * 2, 0 );
  for ( size_t start : { 300, 900, 1500 } )
    for ( size_t frame = start; frame < start + 60; ++frame )
      hits[2 * frame] = hits[2 * frame + 1] = 1;
  transient.set_samples( std::move( hits ) );
  transient.chop( 3, ChopMode::Transient );
  assert( transient.chop_count() == 3 );
  assert( transient.chops()[0].second != 800 );

  SamplerSoundmaker sound;
  assert( sound.chop_link() );
  AudioSoundmaker audio;
  audio.set_samples( { 9, 9 } );
  sound.toggle_chop_link();
  assert( !sound.chop_link() );
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4, 5, 5 } );
  assert( sound.chop_link() );
  sound.chop( 3 );
  sound.set_attack_ms( 25 );
  sound.set_release_ms( 50 );
  assert( sound.chop_count() == 3 && sound.chop_index() == 0 );
  sound.adjust_pitch( 3 );
  sound.toggle_gate();
  assert( sound.pitch() == 3 && sound.gated() );
  sound.select_chop( 1 );
  assert( sound.pitch() == 3 && sound.gated() );
  assert( sound.attack_ms() == 25 && sound.release_ms() == 50 );
  sound.set_attack_ms( 8 );
  sound.set_release_ms( 12 );
  sound.adjust_pitch( 7 );
  sound.select_chop( 1 );
  assert( sound.pitch() == 3 && sound.gated() );
  assert( sound.attack_ms() == 25 && sound.release_ms() == 50 );
  sound.select_chop( -1 );
  assert( sound.pitch() == 10 && sound.gated() );
  assert( sound.attack_ms() == 8 && sound.release_ms() == 12 );
  sound.select_chop( -1 );
  assert( sound.pitch() == 3 && sound.gated() );
  assert( sound.attack_ms() == 25 && sound.release_ms() == 50 );
  sound.adjust_pitch( -3 );
  sound.toggle_gate();
  sound.select_chop( 1 );
  assert( sound.pitch() == 7 && !sound.gated() );
  assert( sound.attack_ms() == 8 && sound.release_ms() == 12 );
  sound.adjust_pitch( -7 );
  sound.set_attack_ms( 0 );
  sound.set_release_ms( 0 );
  assert( sound.start() == 0 && sound.end() == 2 );
  float chopped[6];
  sound.press();
  sound.render( chopped, 3 );
  assert( chopped[0] == 1 && chopped[2] == 2 && chopped[4] == 0 );
  sound.select_chop( 1 );
  assert( sound.start() == 2 && sound.end() == 4 );
  WaveformView view;
  view.reset( sound.frames() );
  view.fit( sound.start(), sound.end() );
  assert( view.begin() == 1 && view.length() == 4 );
  sound.set_sample_rate( 1 );
  sound.press( true );
  sound.render( chopped, 2 );
  assert( chopped[0] == 4 && chopped[2] == 0 );
  sound.select_chop( 1 );
  assert( sound.start() == 4 && sound.end() == 5 );
  sound.select_chop( -1 );
  sound.select_chop( -1 );
  sound.select_chop( -1 );
  assert( sound.start() == 0 && sound.end() == 5 );
  sound.select_chop( 1 );
  sound.adjust_end( 1 );
  assert( sound.end() == 3 && sound.sequence_range( 1 ).first == 3 );
  sound.select_chop( 1 );
  sound.adjust_start( -2 );
  assert( sound.start() == 1 && sound.sequence_range( 0 ).second == 1 );
  sound.adjust_end( 100 );
  assert( sound.end() == 5 && sound.sequence_range( 2 ).first == 5 );
  sound.toggle_chop_link();
  sound.adjust_start( 1 );
  assert( sound.start() == 2 && sound.sequence_range( 0 ).second == 1 );
  sound.toggle_chop_link();
  sound.select_chop( -1 );
  sound.select_chop( -1 );
  assert( sound.place_event( 0, 8 ) );
  assert( sound.add_chops( { { 1, 3 }, { 4, 5 } } ) );
  assert( sound.chop_count() == 5 && sound.event_length( 0, 8 ) == 1 );
  const auto state_with_added_chops = sound.state();
  size_t empty_chops = 0;
  for ( size_t i = 0; i < sound.chops().size(); ++i )
    if ( sound.chops()[i].first == sound.chops()[i].second ) {
      ++empty_chops;
      assert( state_with_added_chops.chop_parameters[i].loop_point ==
              sound.chops()[i].first );
    }
  assert( empty_chops > 0 );
  assert(( sound.chops()[3] == std::pair<size_t, size_t>( 1, 3 ) ));
  float audio_out[2];
  audio.press();
  audio.render( audio_out, 1 );
  assert( audio_out[0] == 9 && audio.frames() == 1 );

  SamplerSoundmaker independent_stretch;
  independent_stretch.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  independent_stretch.set_stretch_mode( StretchMode::Percent );
  independent_stretch.set_stretch_algorithm( StretchAlgorithm::Granular );
  independent_stretch.adjust_stretch_percent( 50 );
  independent_stretch.chop( 2 );
  independent_stretch.select_chop( 1 );
  independent_stretch.set_stretch_mode( StretchMode::Beats );
  independent_stretch.set_stretch_algorithm( StretchAlgorithm::Varispeed );
  independent_stretch.adjust_stretch_percent( -25 );
  independent_stretch.set_stretch_beats( 13 );
  independent_stretch.select_chop( -1 );
  assert( independent_stretch.stretch_mode() == StretchMode::Off );
  assert( independent_stretch.stretch_algorithm() ==
          StretchAlgorithm::Granular );
  assert( independent_stretch.stretch_percent() == 150 );
  independent_stretch.set_stretch_mode( StretchMode::Off );
  independent_stretch.select_chop( 1 );
  assert( independent_stretch.stretch_mode() == StretchMode::Beats );
  assert( independent_stretch.stretch_algorithm() ==
          StretchAlgorithm::Varispeed );
  assert( independent_stretch.stretch_percent() == 125 );
  assert( independent_stretch.stretch_beats() == 13 );

  SamplerSoundmaker row_pitch_stretch;
  row_pitch_stretch.set_samples( std::vector<float>( 4000 * 2, 0.25f ) );
  row_pitch_stretch.set_sample_rate( 1000 );
  row_pitch_stretch.set_tempo( 120 );
  row_pitch_stretch.set_chops( { { 0, 2000 }, { 2000, 4000 } } );
  row_pitch_stretch.set_chop_pitch( 0, 12 );
  row_pitch_stretch.set_chop_pitch( 1, 24 );
  row_pitch_stretch.set_chop_stretch( 0, StretchMode::Beats,
                                      StretchAlgorithm::Granular, 100, 1, true,
                                      true, true, true );
  row_pitch_stretch.select_chop( 1 );
  row_pitch_stretch.select_chop( 1 );
  row_pitch_stretch.audition( 0, false );
  std::vector<float> beat_audio( 500 * 2 );
  row_pitch_stretch.render( beat_audio.data(), 499, 1000 );
  assert( row_pitch_stretch.sample_playing() );
  row_pitch_stretch.render( beat_audio.data(), 1, 1000 );
  assert( !row_pitch_stretch.sample_playing() );
}
