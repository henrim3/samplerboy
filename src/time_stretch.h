#pragma once

#include <array>
#include <cstddef>
#include <vector>

class TimeStretch {
public:
  static std::array<float, 2>
  granular_frame( const std::vector<float> & samples, size_t start, size_t end,
                  double elapsed, double factor, double pitch_rate,
                  int sample_rate, int output_rate );
};
