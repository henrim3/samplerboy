#pragma once

#include <cstddef>

inline constexpr std::size_t multisampler_grid_columns = 8;
inline constexpr std::size_t chop_grid_cell_size = 18;
inline constexpr std::size_t chop_grid_gap = 2;

inline constexpr std::size_t chop_grid_column_count( std::size_t count ) {
  return count > 64 ? 16 : 8;
}
