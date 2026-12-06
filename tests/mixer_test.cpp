#include "audio_soundmaker.h"
#include "mixer.h"
#include "tracks.h"
#include <cassert>
#include <cmath>

int main() {
  Tracks growing;
  assert( growing.tracks.size() == 1 );
  while ( growing.add_track() )
    assert( growing.tracks.size() <= 64 );
  assert( growing.tracks.size() == 64 );
  assert( !growing.add_track() );
  assert( !growing.delete_track( 64 ) );
  assert( growing.delete_track( 1 ) && growing.tracks.size() == 63 );

  Tracks routing;
  assert( routing.add_track() && routing.add_track() );
  routing.soundmakers.push_back( std::make_unique<Soundmaker>() );
  routing.soundmakers[0]->track = 1;
  routing.soundmakers.push_back( std::make_unique<Soundmaker>() );
  routing.soundmakers[1]->track = 2;
  assert( routing.delete_track( 1 ) );
  assert( routing.soundmakers[0]->track == 0 );
  assert( routing.soundmakers[1]->track == 1 );

  Tracks tracks;
  assert( tracks.add_track() );
  tracks.soundmakers.push_back( std::make_unique<Soundmaker>() );
  tracks.soundmakers.push_back( std::make_unique<Soundmaker>() );
  assert( !tracks.select_soundmaker( -1 ) );
  assert( tracks.select_soundmaker( 1 ) && tracks.selected == 1 );
  assert( !tracks.select_soundmaker( 1 ) );
  assert( !tracks.route_selected( 2 ) );
  assert( tracks.route_selected( 1 ) );
  assert( tracks.soundmakers[1]->track == 1 );
  assert( tracks.delete_track( 1 ) && tracks.tracks.size() == 1 );
  assert( tracks.soundmakers[1]->track == 0 );
  assert( !tracks.delete_track( 0 ) );
  assert( tracks.add_track() );
  assert( tracks.route_selected( 0 ) );
  assert( tracks.select_soundmaker( -1 ) && tracks.selected == 0 );
  tracks.soundmakers[0]->audio.set_samples( { 0.25f, 0.25f, 0.25f, 0.25f } );
  tracks.soundmakers[1]->audio.set_samples( { 0.5f, 0.5f, 0.5f, 0.5f } );
  tracks.soundmakers[0]->audio.press();
  tracks.soundmakers[1]->audio.press();
  float sum[4];
  tracks.render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.75f ) < 0.001f );
  assert( std::abs( tracks.tracks[0]->take_levels().track_left - 0.75f ) <
          0.001f );
  assert( tracks.tracks[1]->take_levels().track_left == 0 );
  assert( std::abs( tracks.master.take_levels().master_left - 0.75f ) <
          0.001f );
  tracks.soundmakers[1]->track = 1;
  tracks.tracks[1]->set_track_db( -6 );
  tracks.soundmakers[0]->audio.press();
  tracks.soundmakers[1]->audio.press();
  tracks.render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.5006f ) < 0.001f );
  assert( std::abs( tracks.tracks[0]->take_levels().track_left - 0.25f ) <
          0.001f );
  tracks.soundmakers[0]->audio.place_event( 0, 0 );
  tracks.soundmakers[1]->audio.place_event( 0, 0 );
  tracks.adjust_tempo( 12 );
  tracks.adjust_sequence_bars( -1 );
  tracks.toggle_transport();
  tracks.render( sum, 2, 48000 );
  assert( std::abs( sum[0] - 0.5006f ) < 0.001f );
  assert( tracks.soundmakers[0]->audio.tempo() == 100 );
  assert( tracks.soundmakers[1]->audio.tempo() == 100 );
  assert( tracks.soundmakers[0]->audio.sequence_bars() == 3 );
  assert( tracks.soundmakers[1]->audio.sequence_bars() == 3 );
  tracks.toggle_transport();
  assert( !tracks.soundmakers[0]->audio.transport_playing() );
  assert( !tracks.soundmakers[1]->audio.transport_playing() );
  tracks.toggle_transport();
  float elapsed[2000];
  tracks.render( elapsed, 1000, 48000 );
  auto added = std::make_unique<Soundmaker>();
  added->audio.set_samples( { 0.1f, 0.1f } );
  tracks.add_soundmaker( std::move( added ) );
  assert( tracks.selected == 2 );
  assert( tracks.soundmakers[2]->audio.transport_playing() );
  assert( tracks.soundmakers[2]->audio.tempo() == 100 );
  assert( tracks.soundmakers[2]->audio.sequence_bars() == 3 );
  assert( tracks.soundmakers[2]->audio.play_step() ==
          tracks.soundmakers[0]->audio.play_step() );
  tracks.render( elapsed, 1000, 48000 );
  assert( tracks.soundmakers[2]->audio.play_step() ==
          tracks.soundmakers[0]->audio.play_step() );
  assert( tracks.delete_selected_soundmaker() );
  assert( tracks.soundmakers.size() == 2 && tracks.selected == 1 );
  assert( tracks.delete_selected_soundmaker() );
  assert( tracks.soundmakers.size() == 1 && tracks.selected == 0 );
  assert( tracks.delete_selected_soundmaker() );
  assert( tracks.soundmakers.empty() && tracks.selected == 0 );
  assert( !tracks.delete_selected_soundmaker() );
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
}
