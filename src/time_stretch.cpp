#include "time_stretch.h"
#include <algorithm>
#include <cmath>

std::array<float, 2>
TimeStretch::wsola_frame( const std::vector<float> & samples, size_t start,
                          size_t end, double elapsed, double factor,
                          double pitch_rate, int sample_rate, int output_rate,
                          State & state ) {
  const double rate = std::max( 0.25, pitch_rate );
  const size_t region_length = end - start;
  const size_t grain = std::max<size_t>(
    8, std::min<size_t>( region_length,
                         static_cast<size_t>( sample_rate / 12 ) ) );
  const size_t half = std::max<size_t>( 1, grain / 2 );
  const double hop_output =
    std::max( 1.0, half * output_rate / ( sample_rate * rate ) );
  const double source_hop = half / std::max( 0.25, factor * rate );
  const size_t grain_index = static_cast<size_t>( elapsed / hop_output );

  auto read = [&]( double source, size_t channel ) {
    source = std::clamp( source, static_cast<double>( start ),
                         static_cast<double>( end - 1 ) );
    const size_t frame = static_cast<size_t>( source );
    const size_t next = std::min( frame + 1, end - 1 );
    const double fraction = source - frame;
    return samples[2 * frame + channel] * ( 1.0 - fraction ) +
           samples[2 * next + channel] * fraction;
  };

  while ( state.grain_index < grain_index ) {
    state.previous_start = state.current_start;
    const double expected = state.current_start + source_hop;
    const size_t search = std::max<size_t>( 1, sample_rate / 200 );
    const size_t correlation_step = std::max<size_t>( 1, half / 30 );
    const size_t overlap = std::min( half, region_length );
    double best_score = -1.0;
    size_t best_offset = 0;
    for ( size_t offset = 0; offset <= 2 * search; ++offset ) {
      const double candidate = std::clamp(
        expected + static_cast<double>( offset ) - search,
        static_cast<double>( start ),
        static_cast<double>( end > overlap ? end - overlap : start ) );
      double dot = 0, left_energy = 1e-12, right_energy = 1e-12;
      for ( size_t frame = 0; frame < overlap; frame += correlation_step ) {
        const double previous = state.current_start + half + frame;
        const double next = candidate + frame;
        const double a = ( read( previous, 0 ) + read( previous, 1 ) ) * 0.5;
        const double b = ( read( next, 0 ) + read( next, 1 ) ) * 0.5;
        dot += a * b;
        left_energy += a * a;
        right_energy += b * b;
      }
      const double score = dot / std::sqrt( left_energy * right_energy );
      if ( score > best_score ) {
        best_score = score;
        best_offset = offset;
      }
    }
    state.current_start = std::clamp(
      expected + static_cast<double>( best_offset ) - search,
      static_cast<double>( start ), static_cast<double>( end - 1 ) );
    ++state.grain_index;
  }

  const double within = elapsed - grain_index * hop_output;
  std::array<float, 2> output{};
  for ( size_t channel = 0; channel < output.size(); ++channel ) {
    if ( grain_index == 0 ) {
      output[channel] = static_cast<float>(
        read( state.current_start + within * rate * sample_rate / output_rate,
              channel ) );
      continue;
    }
    const double blend = std::clamp( within / hop_output, 0.0, 1.0 );
    const double old_source =
      state.previous_start + half + within * rate * sample_rate / output_rate;
    const double new_source =
      state.current_start + within * rate * sample_rate / output_rate;
    const double old_weight = std::cos( blend * 1.5707963267948966 );
    const double new_weight = std::sin( blend * 1.5707963267948966 );
    output[channel] = static_cast<float>(
      read( old_source, channel ) * old_weight * old_weight +
      read( new_source, channel ) * new_weight * new_weight );
  }
  return output;
}

std::array<float, 2> TimeStretch::ola_frame( const std::vector<float> & samples,
                                             size_t start, size_t end,
                                             double elapsed, double factor,
                                             double pitch_rate, int sample_rate,
                                             int output_rate, State & state ) {
  const double rate = std::max( 0.25, pitch_rate );
  const size_t length = end - start;
  const size_t grain = std::max<size_t>(
    8, std::min<size_t>( length, static_cast<size_t>( sample_rate / 12 ) ) );
  const size_t half = std::max<size_t>( 1, grain / 2 );
  const double hop_output =
    std::max( 1.0, half * output_rate / ( sample_rate * rate ) );
  const double source_hop = half / std::max( 0.25, factor * rate );
  const size_t grain_index = static_cast<size_t>( elapsed / hop_output );
  while ( state.grain_index < grain_index ) {
    state.previous_start = state.current_start;
    state.current_start = std::min( static_cast<double>( end - 1 ),
                                    static_cast<double>( start ) +
                                      ( state.grain_index + 1 ) * source_hop );
    ++state.grain_index;
  }
  auto read = [&]( double source, size_t channel ) {
    source = std::clamp( source, static_cast<double>( start ),
                         static_cast<double>( end - 1 ) );
    const size_t frame = static_cast<size_t>( source );
    const size_t next = std::min( frame + 1, end - 1 );
    const double fraction = source - frame;
    return samples[2 * frame + channel] * ( 1.0 - fraction ) +
           samples[2 * next + channel] * fraction;
  };
  const double within = elapsed - grain_index * hop_output;
  const double blend = std::clamp( within / hop_output, 0.0, 1.0 );
  std::array<float, 2> output{};
  for ( size_t channel = 0; channel < output.size(); ++channel ) {
    const double current =
      read( state.current_start + within * rate * sample_rate / output_rate,
            channel );
    output[channel] = static_cast<float>(
      grain_index == 0 ? current
                       : read( state.previous_start + half +
                                 within * rate * sample_rate / output_rate,
                               channel ) *
                             ( 1.0 - blend ) +
                           current * blend );
  }
  return output;
}
