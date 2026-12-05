#include "sampler_soundmaker.h"
#include "waveform_view.h"
#include <cassert>

int main() {
  SamplerSoundmaker sound;
  AudioSoundmaker audio;
  audio.set_samples( { 9, 9 } );
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4, 5, 5 } );
  sound.chop( 3 );
  assert( sound.chop_count() == 3 && sound.chop_index() == 0 );
  sound.select_chop( 1 );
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
  sound.toggle_chop_link();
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
  assert(( sound.chops()[3] == std::pair<size_t, size_t>( 1, 3 ) ));
  float audio_out[2];
  audio.press();
  audio.render( audio_out, 1 );
  assert( audio_out[0] == 9 && audio.frames() == 1 );
}
