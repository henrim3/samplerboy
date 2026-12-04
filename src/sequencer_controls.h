#pragma once
#include "audio_soundmaker.h"
#include <algorithm>
#include <array>

struct SnapOption {
  const char * label;
  size_t ticks;
};

inline void select_sequencer_menu_item( int & item, bool & editing, bool up,
                                        bool down, bool confirm ) {
  if ( !editing && up && item > 0 )
    --item;
  if ( !editing && down && item < 2 )
    ++item;
  if ( confirm )
    editing = !editing;
}
inline constexpr std::array<SnapOption, 7> snap_options{ { { "Free", 1 },
                                                           { "1/32", 2 },
                                                           { "1/16", 4 },
                                                           { "1/8", 8 },
                                                           { "1/4", 16 },
                                                           { "1/2", 32 },
                                                           { "1 bar", 64 } } };

inline size_t move_sequence_column( size_t column, int delta, size_t snap ) {
  const size_t last = AudioSoundmaker::sequence_length - snap;
  column = std::min( column, AudioSoundmaker::sequence_length - 1 );
  while ( delta > 0 ) {
    column = std::min( last, ( column / snap + 1 ) * snap );
    --delta;
  }
  while ( delta < 0 ) {
    column = column ? ( column - 1 ) / snap * snap : 0;
    ++delta;
  }
  return column;
}

inline bool place_snapped_event( AudioSoundmaker & sound, size_t row,
                                 size_t start, size_t snap ) {
  if ( !sound.place_event( row, start ) )
    return false;
  sound.resize_event( row, start, snap );
  if ( sound.event_length( row, start ) < snap ) {
    sound.remove_event( row, start );
    return false;
  }
  return true;
}

inline size_t resize_snapped_event( AudioSoundmaker & sound, size_t row,
                                    size_t start, size_t column, size_t snap ) {
  sound.resize_event( row, start, column - start + snap );
  size_t length = sound.event_length( row, start );
  length = std::max( snap, length / snap * snap );
  sound.resize_event( row, start, length );
  return start + length - snap;
}

inline void move_sequence_rows( AudioSoundmaker & sound, size_t & row,
                                int delta, bool dragging, size_t & drag_row,
                                size_t drag_start ) {
  while ( delta != 0 ) {
    const int direction = delta > 0 ? 1 : -1;
    int next = static_cast<int>( row ) + direction;
    if ( next < 0 || next >= static_cast<int>( sound.sequence_rows() ) ||
         ( dragging && !sound.move_event( drag_row, drag_start,
                                          static_cast<size_t>( next ) ) ) )
      break;
    row = static_cast<size_t>( next );
    if ( dragging )
      drag_row = row;
    delta -= direction;
  }
}
