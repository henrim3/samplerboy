#pragma once

#include <array>
#include <cstddef>
#include <vector>

class TimeStretch {
public:
  struct State {
    size_t grain_index = 0;
    double previous_start = 0;
    double current_start = 0;
  };

  static std::array<float, 2> wsola_frame( const std::vector<float> & samples,
                                           size_t start, size_t end,
                                           double elapsed, double factor,
                                           double pitch_rate, int sample_rate,
                                           int output_rate, State & state );
  static std::array<float, 2> ola_frame( const std::vector<float> & samples,
                                         size_t start, size_t end,
                                         double elapsed, double factor,
                                         double pitch_rate, int sample_rate,
                                         int output_rate, State & state );
};
