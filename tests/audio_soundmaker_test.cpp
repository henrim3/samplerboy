#include "adjustment_ramp.h"
#include "audio_soundmaker.h"
#include "load_wav.h"
#include "waveform_view.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>

int main() {
  AudioSoundmaker cherry;
  cherry.set_samples( std::vector<float>( 40 ) );
  cherry.set_cherry_regions( { { 1, 4 }, { 6, 9 } } );
  assert( cherry.new_cherry_regions() == cherry.cherry_regions() );
  cherry.mark_cherry_regions_output();
  assert( cherry.new_cherry_regions().empty() );
  cherry.set_cherry_regions( { { 1, 5 }, { 6, 9 }, { 12, 15 }, { 12, 15 } } );
  const std::vector<SampleRegion> changed{ { 1, 5 }, { 12, 15 } };
  assert( cherry.new_cherry_regions() == changed );
  AudioSoundmaker restored_cherry;
  restored_cherry.share_samples( cherry );
  assert( restored_cherry.apply_state( cherry.state() ) );
  assert( restored_cherry.new_cherry_regions() == changed );
  cherry.mark_cherry_regions_output();
  cherry.set_cherry_regions( { { 6, 9 } } );
  assert( cherry.new_cherry_regions().empty() );
  cherry.set_samples( std::vector<float>( 40 ) );
  cherry.set_cherry_regions( { { 6, 9 } } );
  assert( cherry.new_cherry_regions() == cherry.cherry_regions() );
  AudioSoundmaker sequences;
  assert( sequences.sequence_count() == 1 );
  assert( !sequences.delete_sequence() );
  assert( sequences.create_sequence() && sequences.create_sequence() );
  assert( sequences.sequence_count() == 3 && sequences.sequence_index() == 2 );
  assert( sequences.delete_sequence() );
  assert( sequences.sequence_count() == 2 && sequences.sequence_index() == 1 );
  assert( sequences.delete_sequence() );
  assert( sequences.sequence_count() == 1 && sequences.sequence_index() == 0 );
  assert( !sequences.delete_sequence() );

  AudioSoundmaker resampled;
  resampled.set_samples( { 0, 0, 1, 1, 0, 0 } );
  resampled.set_sample_rate( 2 );
  resampled.press();
  float resampled_audio[8];
  resampled.render( resampled_audio, 4, 4 );
  assert( resampled_audio[0] == 0 && resampled_audio[2] == 0.5f &&
          resampled_audio[4] == 1 && resampled_audio[6] == 0.5f );

  std::vector<float> tone( 1000 * 2 );
  for ( size_t frame = 0; frame < 1000; ++frame ) {
    const float sample = static_cast<float>(
      std::sin( 2.0 * 3.141592653589793 * 50 * frame / 1000 ) );
    tone[2 * frame] = tone[2 * frame + 1] = sample;
  }
  auto zero_crossings = []( const std::vector<float> & audio ) {
    size_t count = 0;
    for ( size_t frame = 1; frame < audio.size() / 2; ++frame )
      count += audio[2 * ( frame - 1 )] <= 0 && audio[2 * frame] > 0;
    return count;
  };
  AudioSoundmaker varispeed;
  varispeed.set_samples( tone );
  varispeed.set_sample_rate( 1000 );
  varispeed.set_stretch_mode( StretchMode::Percent );
  varispeed.adjust_stretch_percent( 100 );
  varispeed.press();
  std::vector<float> stretched_tone( 2000 * 2 );
  varispeed.render( stretched_tone.data(), 2000, 1000 );
  assert( !varispeed.sample_playing() );
  const size_t varispeed_crossings = zero_crossings( stretched_tone );

  AudioSoundmaker granular;
  granular.set_samples( std::move( tone ) );
  granular.set_sample_rate( 1000 );
  granular.set_stretch_mode( StretchMode::Percent );
  granular.adjust_stretch_percent( 100 );
  granular.set_stretch_algorithm( StretchAlgorithm::Granular );
  granular.press();
  std::vector<float> granular_tone( 2000 * 2 );
  granular.render( granular_tone.data(), 2000, 1000 );
  assert( !granular.sample_playing() );
  assert( zero_crossings( granular_tone ) > varispeed_crossings + 30 );

  AudioSoundmaker beat_stretch;
  beat_stretch.set_samples( std::vector<float>( 2000, 0.25f ) );
  beat_stretch.set_sample_rate( 1000 );
  beat_stretch.set_tempo( 120 );
  beat_stretch.adjust_pitch( 12 );
  beat_stretch.set_stretch_mode( StretchMode::Beats );
  beat_stretch.set_stretch_beats( 1 );
  beat_stretch.set_stretch_algorithm( StretchAlgorithm::Granular );
  beat_stretch.press();
  std::vector<float> beat_audio( 500 * 2 );
  beat_stretch.render( beat_audio.data(), 499, 1000 );
  assert( beat_stretch.sample_playing() );
  beat_stretch.render( beat_audio.data(), 1, 1000 );
  assert( !beat_stretch.sample_playing() );

  AudioSoundmaker envelope;
  envelope.set_samples( std::vector<float>( 40, 1 ) );
  envelope.set_sample_rate( 1000 );
  envelope.set_attack_ms( 4 );
  envelope.set_release_ms( 4 );
  float enveloped[40];
  envelope.press();
  envelope.render( enveloped, 20, 1000 );
  assert( std::abs( enveloped[0] - 0.25f ) < 0.001f );
  assert( std::abs( enveloped[6] - 1.0f ) < 0.001f );
  assert( std::abs( enveloped[32] - 1.0f ) < 0.001f );
  assert( std::abs( enveloped[38] - 0.25f ) < 0.001f );

  AudioSoundmaker gain;
  gain.set_samples( std::vector<float>( 8, 1 ) );
  gain.set_sample_rate( 1000 );
  gain.set_gain_db( 6 );
  float gained[2];
  gain.press();
  gain.render( gained, 1, 1000 );
  assert( std::abs( gained[0] - 1.995262f ) < 0.001f );

  AudioSoundmaker panned_voice;
  panned_voice.set_samples( { 0.75f, 0.75f } );
  panned_voice.set_pan( -100 );
  panned_voice.press();
  float panned_audio[2];
  panned_voice.render( panned_audio, 1 );
  assert( std::abs( panned_audio[0] - 0.75f ) < 0.001f &&
          std::abs( panned_audio[1] ) < 0.001f );
  panned_voice.set_pan( 100 );
  assert( panned_voice.pan() == 100 );

  envelope.set_gate( true );
  envelope.press();
  envelope.render( enveloped, 4, 1000 );
  envelope.release();
  envelope.render( enveloped, 4, 1000 );
  assert( std::abs( enveloped[0] - 1.0f ) < 0.001f );
  assert( std::abs( enveloped[6] - 0.25f ) < 0.001f );
  assert( !envelope.sample_playing() );
  WaveformView view;
  view.reset( 31200 );
  assert( view.scale( 1 ) == 25 && view.scale( -10 ) == -250 );
  view.zoom( true, 15600 );
  assert( view.length() == 15600 && view.begin() == 7800 &&
          view.scale( 1 ) == 12 );
  view.follow( 31200 );
  assert( view.begin() == 15600 );
  view.zoom( false, 31200 );
  assert( view.begin() == 0 && view.length() == 31200 );
  for ( int i = 0; i < 30; ++i )
    view.zoom( true, 0 );
  assert( view.length() == 1 && view.scale( 1 ) == 1 );
  view.fit( 10000, 20000 );
  assert( view.begin() == 9000 && view.length() == 12000 );
  view.fit( 0, 31200 );
  assert( view.begin() == 0 && view.length() == 31200 );
  view.fit( 31200, 31200 );
  assert( view.begin() == 31199 && view.length() == 1 );
  view.fit( 0, 0 );
  assert( view.begin() == 0 && view.length() == 1 );
  view.reset( 1000 );
  view.zoom( true, 500 );
  view.anchor( 500, 25 );
  assert( view.begin() == 375 && view.length() == 500 );
  view.reset( 1000 );
  view.anchor_visible( 0, 25 );
  assert( view.origin() == 0 && view.begin() == 0 &&
          view.origin() + static_cast<std::int64_t>( view.length() ) == 1000 );
  view.anchor_visible( 1000, 75 );
  assert( view.origin() == 0 &&
          view.origin() + static_cast<std::int64_t>( view.length() ) == 1000 );
  view.zoom( true, 500 );
  view.anchor_visible( 600, 25 );
  assert( view.origin() == 475 &&
          static_cast<std::int64_t>( 600 ) - view.origin() == 125 );
  view.anchor_visible( 800, 75 );
  assert( view.origin() == 425 &&
          static_cast<std::int64_t>( 800 ) - view.origin() == 375 );
  view.fit( 200, 800 );
  view.anchor_boundary( 400, true );
  assert( static_cast<std::int64_t>( 400 ) - view.origin() ==
          static_cast<std::int64_t>( view.length() / 4 ) );
  view.anchor( 100, 25 );
  view.anchor_boundary( 700, false );
  assert( static_cast<std::int64_t>( 700 ) - view.origin() ==
          static_cast<std::int64_t>( view.length() * 3 / 4 ) );
  AdjustmentRamp ramp;
  ramp.press( 1, false, 100 );
  assert( ramp.initial() == 1 && ramp.poll( 399 ) == 0 );
  int slow = ramp.poll( 400 );
  int fast = ramp.poll( 3100 );
  assert( slow == 1 && fast > slow );
  ramp.release();
  assert( ramp.poll( 4000 ) == 0 );
  ramp.press( -1, true, 5000 );
  assert( ramp.initial() == -10 );
  assert( ramp.poll( 5300 ) == -10 );
  assert( ramp.poll( 9000 ) < -10 );
  AudioSoundmaker sound;
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  sound.set_sample_rate( 2 );
  float preview[6];
  sound.press( true );
  sound.render( preview, 3 );
  assert( preview[0] == 3 && preview[2] == 4 && preview[4] == 0 );
  sound.adjust_start( 3 );
  sound.press( true );
  sound.render( preview, 1 );
  assert( preview[0] == 4 );
  sound.adjust_end( -1 );
  sound.press( true );
  sound.render( preview, 1 );
  assert( preview[0] == 0 );
  sound.set_samples( { 1, -1, 2, -2, 3, -3 } );
  sound.adjust_pitch( -12 );
  sound.set_polyphonic( false );
  sound.press();
  float pitched[8];
  sound.render( pitched, 4 );
  assert( pitched[0] == 1 && pitched[2] == 1.5f && pitched[4] == 2 &&
          pitched[6] == 2.5f );
  assert( sound.sample_playing() && sound.play_position() == 2 );
  sound.adjust_pitch( 24 );
  sound.press();
  sound.render( pitched, 2 );
  assert( pitched[0] == 1 && pitched[2] == 3 && !sound.sample_playing() );
  sound.adjust_pitch( 100 );
  assert( sound.pitch() == 24 );
  sound.set_samples( { 1, -1, 2, -2, 3, -3 } );
  assert( sound.pitch() == 0 );
  AudioSoundmaker resampled_preview;
  resampled_preview.set_samples( { 1, 1, 3, 3, 5, 5, 7, 7 } );
  resampled_preview.set_sample_rate( 24000 );
  resampled_preview.press();
  float resampled_preview_audio[6];
  resampled_preview.render( resampled_preview_audio, 3, 48000 );
  assert( resampled_preview_audio[0] == 1 && resampled_preview_audio[2] == 2 &&
          resampled_preview_audio[4] == 3 );
  assert( sound.start() == 0 && sound.end() == 3 );
  sound.adjust_start( -1 );
  sound.adjust_start( 1 );
  sound.adjust_end( -1 );
  float out[8];
  sound.press();
  sound.release();
  sound.render( out, 4 );
  assert( out[0] == 2 && out[1] == -2 && out[2] == 0 );
  sound.toggle_gate();
  sound.press();
  sound.render( out, 1 );
  assert( out[0] == 2 );
  sound.release();
  sound.render( out, 1 );
  assert( out[0] == 0 );
  sound.adjust_end( -1 );
  sound.adjust_end( -1 );
  assert( sound.end() == sound.start() );
  sound.adjust_start( 1 );
  assert( sound.start() == sound.end() );
  sound.adjust_start( -100 );
  sound.adjust_end( 100 );
  assert( sound.start() == 0 && sound.end() == sound.frames() );
  sound.adjust_start( 100 );
  sound.adjust_end( -100 );
  assert( sound.start() == sound.end() );
  sound.press();
  sound.render( out, 1 );
  assert( out[0] == 0 );
  const unsigned char wav[] = {
    'R',  'I',  'F', 'F', 38,   0,    0, 0, 'W', 'A', 'V', 'E',
    'f',  'm',  't', ' ', 16,   0,    0, 0, 1,   0,   1,   0,
    0x40, 0x1f, 0,   0,   0x40, 0x1f, 0, 0, 1,   0,   8,   0,
    'd',  'a',  't', 'a', 2,    0,    0, 0, 0,   255 };
  auto path = std::filesystem::temp_directory_path() / "samplerboy_test.wav";
  {
    std::ofstream file( path, std::ios::binary );
    file.write( reinterpret_cast<const char *>( wav ), sizeof wav );
  }
  std::vector<float> samples;
  SDL_AudioSpec format{};
  std::string error;
  assert( load_audio_file( path, samples, format, error ) );
  assert( format.freq == 8000 && samples.size() == 4 );
  sound.set_samples( std::move( samples ) );
  sound.press();
  sound.render( out, 2 );
  assert( out[0] < -0.9f && out[1] < -0.9f && out[2] > 0.9f );
  sound.preview( 1, 2 );
  sound.render( out, 1 );
  assert( out[0] > 0.9f && !sound.sample_playing() );
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  sound.set_sample_rate( 2 );
  sound.scrub( 0, 4, 2.0 );
  sound.render( out, 1 );
  assert( out[0] == 1 && sound.play_position() == 2 );
  std::filesystem::remove( path );
  assert( !load_wav( path, samples, format, error ) );
  return 0;
}
