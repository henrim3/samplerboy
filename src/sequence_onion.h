#pragma once
#include "tracks.h"

struct SequenceOnionEvent {
  size_t row, start, length;
};

inline std::vector<SequenceOnionEvent>
sequence_onion_events( const Tracks & tracks, size_t selected ) {
  std::vector<SequenceOnionEvent> events;
  if ( selected >= tracks.soundmakers.size() )
    return events;

  const auto & current = *tracks.soundmakers[selected];
  for ( size_t index = 0; index < tracks.soundmakers.size(); ++index ) {
    if ( index == selected )
      continue;
    const auto & other = *tracks.soundmakers[index];
    if ( other.is_sampler != current.is_sampler ||
         other.is_multisampler != current.is_multisampler ||
         other.is_chromatic != current.is_chromatic )
      continue;

    const auto & sound = other.sound();
    for ( size_t row = 0; row < sound.sequence_rows(); ++row ) {
      const auto & row_events = sound.sequence_events( row );
      for ( size_t start = 0; start < row_events.size(); ++start )
        if ( row_events[start] )
          events.push_back( { row, start, row_events[start] } );
    }
  }
  return events;
}
