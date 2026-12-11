#include "audio_soundmaker.h"
#include "mixer.h"
#include "tracks.h"
#include <cassert>
#include <cmath>
#include <memory>

int main() {
  auto growing = std::make_unique<Tracks>();
  assert( growing->tracks.size() == 1 );
  while ( growing->add_track() )
    assert( growing->tracks.size() <= 64 );
  assert( growing->tracks.size() == 64 );
  assert( !growing->add_track() );
  assert( !growing->delete_track( 64 ) );
  assert( growing->delete_track( 1 ) && growing->tracks.size() == 63 );

  auto routing = std::make_unique<Tracks>();
  assert( routing->add_track() && routing->add_track() );
  routing->soundmakers.push_back( std::make_unique<Soundmaker>() );
  routing->soundmakers[0]->track = 1;
  routing->soundmakers.push_back( std::make_unique<Soundmaker>() );
  routing->soundmakers[1]->track = 2;
  assert( routing->delete_track( 1 ) );
  assert( routing->soundmakers[0]->track == 0 );
  assert( routing->soundmakers[1]->track == 1 );

  auto tracks = std::make_unique<Tracks>();
  assert( tracks->add_track() );
  tracks->soundmakers.push_back( std::make_unique<Soundmaker>() );
  tracks->soundmakers.push_back( std::make_unique<Soundmaker>() );
  assert( !tracks->select_soundmaker( -1 ) );
  assert( tracks->select_soundmaker( 1 ) && tracks->selected == 1 );
  assert( !tracks->select_soundmaker( 1 ) );
  assert( !tracks->route_selected( 2 ) );
  assert( tracks->route_selected( 1 ) );
  assert( tracks->soundmakers[1]->track == 1 );
  assert( tracks->delete_track( 1 ) && tracks->tracks.size() == 1 );
  assert( tracks->soundmakers[1]->track == 0 );
  assert( !tracks->delete_track( 0 ) );
  assert( tracks->add_track() );
  assert( tracks->route_selected( 0 ) );
  assert( tracks->select_soundmaker( -1 ) && tracks->selected == 0 );
  tracks->soundmakers[0]->audio.set_samples( { 0.25f, 0.25f, 0.25f, 0.25f } );
  tracks->soundmakers[1]->audio.set_samples( { 0.5f, 0.5f, 0.5f, 0.5f } );
  tracks->soundmakers[0]->audio.press();
  tracks->soundmakers[1]->audio.press();
  float sum[4];
  tracks->render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.75f ) < 0.001f );
  assert( std::abs( tracks->tracks[0]->take_levels().track_left - 0.75f ) <
          0.001f );
  assert( tracks->tracks[1]->take_levels().track_left == 0 );
  assert( std::abs( tracks->master.take_levels().master_left - 0.75f ) <
          0.001f );
  tracks->soundmakers[1]->track = 1;
  tracks->tracks[1]->set_track_db( -6 );
  tracks->soundmakers[0]->audio.press();
  tracks->soundmakers[1]->audio.press();
  tracks->render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.5006f ) < 0.001f );
  assert( std::abs( tracks->tracks[0]->take_levels().track_left - 0.25f ) <
          0.001f );
  tracks->soundmakers[0]->audio.place_event( 0, 0 );
  tracks->soundmakers[1]->audio.place_event( 0, 0 );
  tracks->adjust_tempo( 12 );
  tracks->adjust_sequence_bars( -1 );
  tracks->toggle_transport();
  tracks->render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.5006f ) < 0.001f );
  assert( tracks->soundmakers[0]->audio.tempo() == 100 );
  assert( tracks->soundmakers[1]->audio.tempo() == 100 );
  assert( tracks->soundmakers[0]->audio.sequence_bars() == 3 );
  assert( tracks->soundmakers[1]->audio.sequence_bars() == 3 );
  tracks->toggle_transport();
  assert( !tracks->soundmakers[0]->audio.transport_playing() );
  assert( !tracks->soundmakers[1]->audio.transport_playing() );
  tracks->toggle_transport();
  float elapsed[2000];
  tracks->render( elapsed, 1000, 48000 );
  auto added = std::make_unique<Soundmaker>();
  added->audio.set_samples( { 0.1f, 0.1f } );
  tracks->add_soundmaker( std::move( added ) );
  assert( tracks->selected == 2 );
  assert( tracks->soundmakers[2]->audio.transport_playing() );
  assert( tracks->soundmakers[2]->audio.tempo() == 100 );
  assert( tracks->soundmakers[2]->audio.sequence_bars() == 3 );
  assert( tracks->soundmakers[2]->audio.play_step() ==
          tracks->soundmakers[0]->audio.play_step() );
  tracks->render( elapsed, 1000, 48000 );
  assert( tracks->soundmakers[2]->audio.play_step() ==
          tracks->soundmakers[0]->audio.play_step() );
  assert( tracks->delete_selected_soundmaker() );
  assert( tracks->soundmakers.size() == 2 && tracks->selected == 1 );
  assert( tracks->delete_selected_soundmaker() );
  assert( tracks->soundmakers.size() == 1 && tracks->selected == 0 );
  assert( tracks->delete_selected_soundmaker() );
  assert( tracks->soundmakers.empty() && tracks->selected == 0 );
  assert( !tracks->delete_selected_soundmaker() );
  Mixer mixer;
  mixer.set_track_db( -6 );
  mixer.set_master_db( 6 );
  float audio[] = { 1, -0.5f, 0.25f, -0.25f };
  mixer.process( audio, 2 );
  assert( std::abs( audio[0] - 1 ) < 0.001f );
  assert( std::abs( audio[1] + 0.5f ) < 0.001f );
  auto levels = mixer.take_levels();
  assert( std::abs( levels.track_left - 0.5012f ) < 0.001f );
  assert( std::abs( levels.track_right - 0.2506f ) < 0.001f );
  assert( std::abs( levels.master_left - 1 ) < 0.001f );
  assert( std::abs( levels.master_right - 0.5f ) < 0.001f );
  assert( mixer.take_levels().track_left == 0 );
  Mixer panned_track;
  panned_track.set_pan( 100 );
  float right_panned[]{ 0.5f, 0.5f };
  panned_track.process( right_panned, 1 );
  assert( std::abs( right_panned[0] ) < 0.001f &&
          std::abs( right_panned[1] - 0.5f ) < 0.001f );
  panned_track.set_pan( -100 );
  assert( panned_track.pan() == -100 );
  float left_panned[]{ 0.5f, 0.5f };
  panned_track.process( left_panned, 1 );
  assert( std::abs( left_panned[0] - 0.5f ) < 0.001f &&
          std::abs( left_panned[1] ) < 0.001f );
  AudioSoundmaker sound;
  sound.set_samples( { 0.8f, -0.4f, 0.2f, -0.1f } );
  sound.press();
  float rendered[4];
  sound.render( rendered, 2 );
  mixer.process( rendered, 2 );
  levels = mixer.take_levels();
  assert( std::abs( rendered[0] - 0.8f ) < 0.001f &&
          std::abs( rendered[1] + 0.4f ) < 0.001f );
  assert( std::abs( levels.master_left - 0.8f ) < 0.001f &&
          std::abs( levels.master_right - 0.4f ) < 0.001f );
  mixer.set_track_db( -100 );
  mixer.set_master_db( 100 );
  assert( mixer.track_db() == -60 && mixer.master_db() == 12 );

  Mixer limiter;
  limiter.set_effect( 0, Effect::Limiter );
  limiter.set_pre_gain_db( 0, 6 );
  float limited[] = { 1.0f, -1.0f };
  limiter.process( limited, 1 );
  assert( std::abs( limited[0] - 1.0f ) < 0.001f );
  assert( std::abs( limited[1] + 1.0f ) < 0.001f );
  auto limiter_meters = limiter.take_effect_meters( 0 );
  assert( limiter_meters.input > 1.9f && limiter_meters.input < 2.1f );
  assert( limiter_meters.reduction_db > 5.8f &&
          limiter_meters.reduction_db < 6.2f );
  assert( limiter_meters.output == 1.0f );
  limiter.set_pre_gain_db( 0, 0 );
  float below_ceiling[] = { 0.5f, -0.25f };
  limiter.process( below_ceiling, 1 );
  assert( std::abs( below_ceiling[0] - 0.5f ) < 0.001f );
  limiter_meters = limiter.take_effect_meters( 0 );
  assert( limiter_meters.reduction_db == 0.0f );
  limiter.set_pre_gain_db( 0, 100 );
  assert( limiter.pre_gain_db( 0 ) == 24 );

  Mixer bypass;
  bypass.set_effect( 0, Effect::Limiter );
  bypass.set_effect_enabled( 0, false );
  float bypassed[]{ 1.5f, -1.5f };
  bypass.process( bypassed, 1 );
  assert( std::abs( bypassed[0] - 1.5f ) < 0.001f &&
          std::abs( bypassed[1] + 1.5f ) < 0.001f );

  Mixer reordered;
  reordered.set_effect( 0, Effect::Compressor );
  reordered.set_effect( 1, Effect::Drive );
  reordered.set_effect_enabled( 0, false );
  reordered.set_pre_gain_db( 0, 8 );
  reordered.set_compressor_settings( 0, { -30, 80, 5, 250, 3 } );
  reordered.set_drive_settings( 1, { 72, 38, -4 } );
  reordered.swap_effects( 0, 1 );
  assert( reordered.effect( 0 ) == Effect::Drive &&
          reordered.effect( 1 ) == Effect::Compressor );
  assert( reordered.effect_enabled( 0 ) && !reordered.effect_enabled( 1 ) );
  assert( reordered.pre_gain_db( 1 ) == 8 );
  assert( reordered.compressor_settings( 1 ).threshold_db == -30 &&
          reordered.compressor_settings( 1 ).ratio_tenths == 80 );
  assert( reordered.drive_settings( 0 ).drive == 72 &&
          reordered.drive_settings( 0 ).mix == 38 &&
          reordered.drive_settings( 0 ).post_gain_db == -4 );

  Mixer compressor;
  compressor.set_effect( 0, Effect::Compressor );
  compressor.set_compressor_settings( 0, { -20, 40, 1, 100, 6 } );
  std::array<float, 1024> compressed{};
  for ( size_t frame = 0; frame < compressed.size() / 2; ++frame ) {
    compressed[frame * 2] = 1.0f;
    compressed[frame * 2 + 1] = 0.5f;
  }
  compressor.process( compressed.data(), compressed.size() / 2 );
  assert( compressed[compressed.size() - 2] > 0.34f &&
          compressed[compressed.size() - 2] < 0.37f );
  assert( compressed[compressed.size() - 1] > 0.17f &&
          compressed[compressed.size() - 1] < 0.19f );
  const auto compressor_meters = compressor.take_effect_meters( 0 );
  assert( compressor_meters.input == 1.0f );
  assert( compressor_meters.reduction_db > 14.5f &&
          compressor_meters.reduction_db < 15.5f );
  assert( compressor_meters.output > 1.9f );
  compressor.set_pre_gain_db( 0, 100 );
  assert( compressor.pre_gain_db( 0 ) == 24 );

  Mixer drive;
  drive.set_effect( 0, Effect::Drive );
  drive.set_drive_settings( 0, { 100, 50, 6 } );
  float driven[]{ 0.5f, -0.5f };
  drive.process( driven, 1 );
  assert( driven[0] > 1.4f && driven[0] < 1.6f );
  assert( std::abs( driven[0] + driven[1] ) < 0.001f );
  drive.set_drive_settings( 0, { -1, 101, 30 } );
  const auto drive_settings = drive.drive_settings( 0 );
  assert( drive_settings.drive == 0 && drive_settings.mix == 100 &&
          drive_settings.post_gain_db == 24 );

  Mixer maximizer;
  maximizer.set_effect( 0, Effect::Maximizer );
  maximizer.set_maximizer_settings( 0, { 0, -3, 100, false } );
  float maximized[]{ 1.0f, -0.75f };
  maximizer.process( maximized, 1 );
  assert( std::abs( maximized[0] - 0.7079f ) < 0.002f &&
          std::abs( maximized[1] + 0.5309f ) < 0.002f );
  const auto maximizer_meters = maximizer.take_effect_meters( 0 );
  assert( maximizer_meters.input == 1.0f &&
          maximizer_meters.reduction_db > 2.9f &&
          maximizer_meters.reduction_db < 3.1f );
  maximizer.set_maximizer_settings( 0, { 0, 0, 100, false, 6 } );
  float makeup[]{ 0.1f, -0.1f };
  maximizer.process( makeup, 1 );
  assert( std::abs( makeup[0] - 0.1995f ) < 0.001f &&
          std::abs( makeup[1] + 0.1995f ) < 0.001f );
  maximizer.set_maximizer_settings( 0, { -40, -20, 10, true, 50 } );
  const auto clamped_maximizer = maximizer.maximizer_settings( 0 );
  assert( clamped_maximizer.threshold_db == -40 &&
          clamped_maximizer.ceiling_db == -20 &&
          clamped_maximizer.release_ms == 10 && clamped_maximizer.soft_knee &&
          clamped_maximizer.makeup_gain_db == 24 );

  Mixer reverb;
  reverb.set_effect( 0, Effect::Reverb );
  reverb.set_reverb_settings( 0, { 50, 60 } );
  float impulse[]{ 1.0f, -1.0f };
  reverb.process( impulse, 1 );
  assert( std::abs( impulse[0] - 0.5f ) < 0.001f &&
          std::abs( impulse[1] + 0.5f ) < 0.001f );
  std::array<float, 1800> silence{};
  reverb.process( silence.data(), silence.size() / 2 );
  assert( silence[882] > 0 && silence[883] < 0 );
  reverb.set_reverb_settings( 0, { 101, -1, 120, -5 } );
  assert( reverb.reverb_settings( 0 ).mix == 100 &&
          reverb.reverb_settings( 0 ).decay == 0 &&
          reverb.reverb_settings( 0 ).size == 100 &&
          reverb.reverb_settings( 0 ).tone == 0 );
}
