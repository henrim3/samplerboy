#pragma once
#include "audio_soundmaker.h"
#include <algorithm>
#include <array>
#include <utility>
#include <vector>

struct SnapOption {
  const char * label;
  size_t ticks;
};

inline constexpr std::array<SnapOption, 7> snap_options{ { { "Free", 1 },
                                                           { "1/32", 4 },
                                                           { "1/16", 8 },
                                                           { "1/8", 16 },
                                                           { "1/4", 32 },
                                                           { "1/2", 64 },
                                                           { "1 bar", 128 } } };

inline size_t quantize_record_start( size_t step, size_t snap,
                                     size_t loop_length ) {
  if ( !loop_length )
    return 0;
  snap = std::max<size_t>( 1, snap );
  return std::min( ( step + snap / 2 ) / snap * snap, loop_length - 1 );
}

inline size_t quantize_record_length( size_t start_step, size_t end_step,
                                      size_t loop_length, size_t event_start,
                                      size_t snap ) {
  if ( !loop_length || event_start >= loop_length )
    return 0;
  snap = std::max<size_t>( 1, snap );
  const size_t elapsed = end_step >= start_step
                           ? end_step - start_step
                           : loop_length - start_step + end_step;
  const size_t length = std::max( snap, ( elapsed + snap / 2 ) / snap * snap );
  return std::min( length, loop_length - event_start );
}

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

inline std::pair<size_t, size_t>
sequence_event_at( const AudioSoundmaker & sound, size_t row, size_t column,
                   size_t cursor_width ) {
  if ( row >= sound.sequence_rows() )
    return { sound.sequence_rows(), AudioSoundmaker::sequence_length };
  const size_t cursor_end =
    std::min( column + cursor_width, AudioSoundmaker::sequence_length );
  for ( size_t start = 0; start < cursor_end; ++start ) {
    const size_t length = sound.event_length( row, start );
    if ( length && start < cursor_end && column < start + length )
      return { row, start };
  }
  return { sound.sequence_rows(), AudioSoundmaker::sequence_length };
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

inline bool
translate_sequence_events( AudioSoundmaker & sound,
                           std::vector<std::pair<size_t, size_t>> & selected,
                           int row_delta, int column_delta ) {
  for ( const auto [row, col] : selected ) {
    const int destination_row = static_cast<int>( row ) + row_delta;
    const int destination_col = static_cast<int>( col ) + column_delta;
    const size_t length = sound.event_length( row, col );
    if ( !length || destination_row < 0 ||
         destination_row >= static_cast<int>( sound.sequence_rows() ) ||
         destination_col < 0 ||
         destination_col + static_cast<int>( length ) >
           static_cast<int>( AudioSoundmaker::sequence_length ) )
      return false;
    for ( size_t row_index = 0; row_index < sound.sequence_rows(); ++row_index )
      for ( size_t start = 0; start < sound.sequence_events( row_index ).size();
            ++start ) {
        const size_t other_length = sound.event_length( row_index, start );
        if ( !other_length ||
             std::find( selected.begin(), selected.end(),
                        std::pair<size_t, size_t>{ row_index, start } ) !=
               selected.end() )
          continue;
        const size_t target = static_cast<size_t>( destination_col );
        if ( row_index == static_cast<size_t>( destination_row ) &&
             start < target + length && target < start + other_length )
          return false;
      }
  }
  std::vector<size_t> lengths;
  for ( const auto [row, col] : selected ) {
    lengths.push_back( sound.event_length( row, col ) );
    sound.remove_event( row, col );
  }
  for ( size_t i = 0; i < selected.size(); ++i ) {
    auto & [row, col] = selected[i];
    row = static_cast<size_t>( static_cast<int>( row ) + row_delta );
    col = static_cast<size_t>( static_cast<int>( col ) + column_delta );
    sound.place_event( row, col );
    sound.resize_event( row, col, lengths[i] );
  }
  return true;
}

struct SequenceMarqueeBounds {
  size_t first_row, last_row, first_column, end_column;
};

inline SequenceMarqueeBounds sequence_marquee_bounds( size_t origin_row,
                                                      size_t origin_column,
                                                      size_t row, size_t column,
                                                      size_t snap ) {
  const size_t end =
    column <= origin_column
      ? origin_column +
          std::min( snap, AudioSoundmaker::sequence_length - origin_column )
      : column;
  return { std::min( origin_row, row ), std::max( origin_row, row ),
           std::min( origin_column, column ), end };
}

inline std::vector<std::pair<size_t, size_t>>
sequence_events_in_region( const AudioSoundmaker & sound, size_t first_row,
                           size_t last_row, size_t first_column,
                           size_t last_column ) {
  std::vector<std::pair<size_t, size_t>> selected;
  last_row = std::min( last_row, sound.sequence_rows() - 1 );
  last_column = std::min( last_column, AudioSoundmaker::sequence_length );
  for ( size_t row = first_row; row <= last_row; ++row )
    for ( size_t column = 0; column < last_column; ++column ) {
      const size_t length = sound.event_length( row, column );
      if ( length && column + length > first_column )
        selected.emplace_back( row, column );
    }
  return selected;
}
