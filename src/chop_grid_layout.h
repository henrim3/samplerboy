#pragma once

#include <algorithm>
#include <cstddef>

inline size_t chop_grid_cell_size( size_t zoom ) {
  return 24 + 8 * std::min<size_t>( zoom, 6 );
}

inline size_t chop_grid_columns( size_t zoom ) {
  constexpr size_t width = 312, gap = 4;
  return std::max<size_t>( 1, ( width + gap ) /
                                ( chop_grid_cell_size( zoom ) + gap ) );
}

inline size_t chop_grid_visible_rows( size_t zoom ) {
  constexpr size_t height = 168, gap = 4;
  return std::max<size_t>( 1, ( height + gap ) /
                                ( chop_grid_cell_size( zoom ) + gap ) );
}
