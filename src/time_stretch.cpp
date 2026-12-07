#include "time_stretch.h"
#include <algorithm>
#include <cmath>

std::array<float, 2> TimeStretch::granular_frame(
  const std::vector<float> & samples, size_t start, size_t end, double elapsed,
  double factor, double pitch_rate, int sample_rate, int output_rate ) {
  const size_t grain =
    std::max<size_t>( 1, std::min<size_t>( end - start, sample_rate / 50 ) );
  const double grain_output =
    std::max( 0.25, grain * factor * output_rate / sample_rate );
  const size_t grain_index = static_cast<size_t>( elapsed / grain_output );
  const size_t grain_start = std::min( start + grain_index * grain, end - 1 );
  const double within = elapsed - grain_index * grain_output;
  const double local =
    std::fmod( within * pitch_rate * sample_rate / output_rate, grain );
  const double source = std::min<double>( end - 1, grain_start + local );
  const size_t frame = static_cast<size_t>( source );
  const size_t next = std::min( frame + 1, end - 1 );
  const float fraction = static_cast<float>( source - frame );
  std::array<float, 2> output{};
  for ( size_t channel = 0; channel < output.size(); ++channel )
    output[channel] = samples[2 * frame + channel] * ( 1 - fraction ) +
                      samples[2 * next + channel] * fraction;
  return output;
}
