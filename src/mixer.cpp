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
void Mixer::process( float * stereo, size_t frames ) {
  float track = _track_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  float master = _master_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  float tl = 0, tr = 0, ml = 0, mr = 0;
  for ( size_t i = 0; i < frames; ++i ) {
    float l = stereo[2 * i] * track, r = stereo[2 * i + 1] * track;
    tl = std::max( tl, std::abs( l ) );
    tr = std::max( tr, std::abs( r ) );
    stereo[2 * i] = l * master;
    stereo[2 * i + 1] = r * master;
    ml = std::max( ml, std::abs( stereo[2 * i] ) );
    mr = std::max( mr, std::abs( stereo[2 * i + 1] ) );
  }
  peak( _track_left, tl );
  peak( _track_right, tr );
  peak( _master_left, ml );
  peak( _master_right, mr );
}
MixerLevels Mixer::take_levels() {
  return { _track_left.exchange( 0 ) / 1000000.0f,
           _track_right.exchange( 0 ) / 1000000.0f,
           _master_left.exchange( 0 ) / 1000000.0f,
           _master_right.exchange( 0 ) / 1000000.0f };
}
