#include "chromatic_soundmaker.h"

void ChromaticSoundmaker::make_chromatic() {
  static constexpr const char * notes[] = { "C",  "C#", "D",  "D#", "E",  "F",
                                            "F#", "G",  "G#", "A",  "A#", "B" };
  pads().clear();
  for ( int row = 0; row < 96; ++row ) {
    Pad entry;
    entry.sound.share_samples( *this );
    entry.sound.set_sample_rate( sample_rate() );
    const int midi_note = 107 - row;
    entry.sound.set_pitch_offset( midi_note - 48 );
    entry.name = std::string( notes[midi_note % 12] ) +
                 std::to_string( midi_note / 12 - 1 );
    pads().push_back( std::move( entry ) );
  }
  sync_pad_state();
  select_pad( 59 );
}
