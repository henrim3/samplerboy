#include "audio_soundmaker.h"
#include "mixer.h"
#include <cassert>
#include <cmath>

int main() {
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
