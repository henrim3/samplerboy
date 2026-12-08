#include "audio_output.h"
#include <cassert>
#include <cmath>
#include <memory>
#include <vector>

int main() {
  Tracks tracks;
  auto first = std::make_unique<Soundmaker>();
  first->audio.set_samples( std::vector<float>( 48000 * 2, 0.25f ) );
  first->audio.set_sample_rate( 48000 );
  first->audio.adjust_tempo( 152 );
  first->audio.adjust_sequence_bars( -3 );
  assert( first->audio.place_event( 0, 0 ) );
  assert( first->audio.create_sequence() );
  assert( first->audio.place_event( 0, 64 ) );
  tracks.add_soundmaker( std::move( first ) );

  auto second = std::make_unique<Soundmaker>();
  second->audio.set_samples( std::vector<float>( 48000 * 2, 0.25f ) );
  second->audio.set_sample_rate( 48000 );
  assert( second->audio.place_event( 0, 0 ) );
  tracks.add_soundmaker( std::move( second ) );

  tracks.tracks[0]->set_effect( 0, Effect::Drive );
  tracks.tracks[0]->set_drive_settings( 0, { 100, 100, 0 } );

  std::vector<float> dry, wet;
  assert( render_sequence_bounce( tracks, false, dry ) );
  assert( render_sequence_bounce( tracks, true, wet ) );
  assert( dry.size() == 144000 * 2 && wet.size() == dry.size() );
  assert( std::abs( dry[0] - 0.25f ) < 0.001f );
  assert( std::abs( dry[25000 * 2] - 0.5f ) < 0.002f );
  assert( wet[0] > dry[0] * 2.0f );

  const auto & original = tracks.soundmakers[0]->audio;
  assert( original.sequence_index() == 1 );
  assert( original.sequence_events( 0 )[0] == 0 );
  assert( original.sequence_events( 0 )[64] != 0 );
  assert( !original.transport_playing() && original.play_step() == 0 );
  assert( !tracks.soundmakers[1]->audio.transport_playing() );
}
