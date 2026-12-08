#include "sample_seeking.h"
#include <cassert>
#include <vector>

int main() {
  AudioSoundmaker sound;
  sound.set_samples( std::vector<float>( 40, 0.25f ) );
  sound.set_sample_rate( 10 );

  sound.press();
  size_t cursor = seek_sample( sound, 0, 5, 1, 0, sound.frames(), true );
  assert( cursor == 5 && sound.sample_playing() && sound.play_position() == 5 );
  float output[2];
  sound.render( output, 1 );
  assert( sound.sample_playing() && sound.play_position() == 6 && cursor == 5 );

  sound.toggle_preview();
  cursor = seek_sample( sound, cursor, -2, 1, 0, sound.frames(), false );
  assert( cursor == 3 && sound.sample_playing() && sound.play_position() == 3 );
  sound.render( output, 1 );
  assert( !sound.sample_playing() );

  cursor = seek_sample( sound, cursor, 2, 1, 0, sound.frames(), false );
  assert( cursor == 5 && sound.sample_playing() && sound.play_position() == 5 );
  sound.render( output, 1 );
  assert( !sound.sample_playing() );
  return 0;
}
