#include "adjustment_ramp.h"
#include "sampler_soundmaker.h"
#include "sequencer_controls.h"
#include <cassert>

int main() {
  assert( move_sequence_column( 0, 1, 4 ) == 4 );
  assert( move_sequence_column( 5, -1, 4 ) == 4 );
  assert( move_sequence_column( 5, 1, 4 ) == 8 );
  assert( move_sequence_column( 252, 5, 4 ) == 252 );
  assert( move_sequence_column( 0, -2, 4 ) == 0 );
  AudioSoundmaker snapped;
  assert( place_snapped_event( snapped, 0, 4, 4 ) );
  assert( snapped.event_length( 0, 4 ) == 4 );
  assert( resize_snapped_event( snapped, 0, 4, 12, 4 ) == 12 );
  assert( snapped.event_length( 0, 4 ) == 12 );
  assert( !place_snapped_event( snapped, 0, 8, 4 ) );
  assert( !snapped.event_length( 0, 4 ) );
  assert( snapped.place_event( 0, 10 ) );
  assert( !place_snapped_event( snapped, 0, 8, 4 ) );
  assert( !snapped.event_length( 0, 8 ) && snapped.event_length( 0, 10 ) == 1 );
  assert( place_snapped_event( snapped, 0, 0, 4 ) );
  assert( resize_snapped_event( snapped, 0, 0, 12, 4 ) == 4 );
  assert( snapped.event_length( 0, 0 ) == 8 );
  SamplerSoundmaker rows;
  rows.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  rows.chop( 4 );
  size_t row = 0, dragged_row = 0;
  AdjustmentRamp repeat;
  repeat.press( 1, false, 100 );
  move_sequence_rows( rows, row, repeat.initial(), false, dragged_row, 0 );
  assert( row == 1 && repeat.poll( 399 ) == 0 );
  move_sequence_rows( rows, row, repeat.poll( 400 ), false, dragged_row, 0 );
  assert( row == 2 );
  repeat.release();
  assert( repeat.poll( 500 ) == 0 );
  assert( rows.place_event( row, 0 ) );
  dragged_row = row;
  move_sequence_rows( rows, row, -2, true, dragged_row, 0 );
  assert( row == 0 && dragged_row == 0 && rows.event_length( 0, 0 ) == 1 );
  SamplerSoundmaker sound;
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  sound.chop( 2 );
  sound.set_sample_rate( 32 ); // One grid tick per frame at 120 BPM.
  assert( sound.place_event( 0, 0 ) );
  sound.resize_event( 0, 0, 2 );
  assert( sound.place_event( 1, 2 ) );
  sound.resize_event( 1, 2, 2 );
  sound.resize_event( 0, 0, 3 );
  assert( !sound.move_event( 0, 0, 1 ) );
  assert( sound.event_length( 0, 0 ) == 3 );
  sound.resize_event( 0, 0, 2 );
  assert( sound.move_event( 1, 2, 0 ) );
  assert( sound.event_length( 0, 2 ) == 2 && !sound.event_length( 1, 2 ) );
  assert( sound.move_event( 0, 2, 1 ) );
  sound.toggle_transport();
  float output[10];
  sound.render( output, 5 );
  assert( output[0] == 1 && output[2] == 2 && output[4] == 3 &&
          output[6] == 4 && output[8] == 0 );
  assert( sound.play_step() == 5 );
  sound.toggle_transport();
  sound.toggle_transport();
  sound.render( output, 1 );
  assert( output[0] == 1 );
  sound.chop( 2 );
  assert( !sound.event_length( 0, 0 ) && !sound.event_length( 1, 2 ) );
  sound.toggle_transport();
  sound.adjust_pitch( -12 );
  sound.select_chop( 1 );
  sound.press();
  sound.render( output, 2 );
  assert( output[0] == 1 && output[2] == 1.5f );

  AudioSoundmaker audio;
  audio.set_samples( { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } );
  audio.set_sample_rate( 40 ); // 1.25 frames per grid tick.
  assert( audio.place_event( 0, 0 ) );
  audio.resize_event( 0, 0, 2 );
  assert( audio.place_event( 0, 3 ) );
  audio.resize_event( 0, 0, 10 );
  assert( audio.event_length( 0, 0 ) == 3 );
  assert( !audio.place_event( 0, 1 ) && !audio.event_length( 0, 0 ) );
  assert( audio.place_event( 0, 0 ) );
  audio.resize_event( 0, 0, 2 );
  audio.toggle_transport();
  float first[4], second[6];
  audio.render( first, 2 );
  audio.render( second, 3 );
  assert( first[0] == 1 && first[2] == 1 );
  assert( second[0] == 1 && second[2] == 0 && second[4] == 1 );
  audio.set_samples( { 2, 2 } );
  assert( !audio.transport_playing() && !audio.event_length( 0, 0 ) );
}
