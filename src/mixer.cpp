#include "mixer.h"
#include <algorithm>
#include <cmath>

static void peak( std::atomic<int> & meter, float sample ) {
  const int value =
    static_cast<int>( std::min( 2.0f, std::abs( sample ) ) * 1000000 );
  int previous = meter.load( std::memory_order_relaxed );
  while ( previous < value && !meter.compare_exchange_weak(
                                previous, value, std::memory_order_relaxed ) ) {
  }
}
static void maximum( std::atomic<int> & meter, int value ) {
  int previous = meter.load( std::memory_order_relaxed );
  while ( previous < value && !meter.compare_exchange_weak(
                                previous, value, std::memory_order_relaxed ) ) {
  }
}

void Mixer::set_track_db( int db ) {
  db = std::clamp( db, -60, 12 );
  _track_gain.store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _track_db.store( db );
}
void Mixer::set_master_db( int db ) {
  db = std::clamp( db, -60, 12 );
  _master_gain.store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _master_db.store( db );
}
void Mixer::set_pre_gain_db( size_t slot, int db ) {
  db = std::clamp( db, -24, 24 );
  _pre_gain[slot].store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _pre_gain_db[slot].store( db );
}
LimiterMeters Mixer::take_limiter_meters( size_t slot ) {
  return { _limiter_input.at( slot ).exchange( 0 ) / 1000000.0f,
           _limiter_reduction.at( slot ).exchange( 0 ) / 1000.0f,
           _limiter_output.at( slot ).exchange( 0 ) / 1000000.0f };
}
void Mixer::process( float * stereo, size_t frames ) {
  float track = _track_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  float master = _master_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  float tl = 0, tr = 0, ml = 0, mr = 0;
  std::array<float, 4> input_peaks{}, output_peaks{};
  for ( size_t i = 0; i < frames; ++i ) {
    float l = stereo[2 * i] * track, r = stereo[2 * i + 1] * track;
    tl = std::max( tl, std::abs( l ) );
    tr = std::max( tr, std::abs( r ) );
    l *= master;
    r *= master;
    for ( size_t slot = 0; slot < _effects.size(); ++slot )
      if ( _effects[slot] == Effect::Limiter ) {
        const float gain =
          _pre_gain[slot].load( std::memory_order_relaxed ) / 1000000.0f;
        l *= gain;
        r *= gain;
        input_peaks[slot] = std::max(
          input_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
        l = std::clamp( l, -1.0f, 1.0f );
        r = std::clamp( r, -1.0f, 1.0f );
        output_peaks[slot] = std::max(
          output_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
      }
    stereo[2 * i] = l;
    stereo[2 * i + 1] = r;
    ml = std::max( ml, std::abs( l ) );
    mr = std::max( mr, std::abs( r ) );
  }
  peak( _track_left, tl );
  peak( _track_right, tr );
  peak( _master_left, ml );
  peak( _master_right, mr );
  for ( size_t slot = 0; slot < _effects.size(); ++slot )
    if ( _effects[slot] == Effect::Limiter ) {
      peak( _limiter_input[slot], input_peaks[slot] );
      peak( _limiter_output[slot], output_peaks[slot] );
      const int reduction =
        input_peaks[slot] > 1.0f
          ? static_cast<int>( 20000.0f * std::log10( input_peaks[slot] ) )
          : 0;
      maximum( _limiter_reduction[slot], reduction );
    }
}
MixerLevels Mixer::take_levels() {
  return { _track_left.exchange( 0 ) / 1000000.0f,
           _track_right.exchange( 0 ) / 1000000.0f,
           _master_left.exchange( 0 ) / 1000000.0f,
           _master_right.exchange( 0 ) / 1000000.0f };
}
