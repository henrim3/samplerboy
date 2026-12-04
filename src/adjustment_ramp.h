#pragma once
#include <algorithm>
#include <cstdint>

class AdjustmentRamp {
public:
  void press( int direction, bool coarse, std::uint64_t now ) {
    _direction = direction;
    _coarse = coarse;
    _started = now;
    _next = now + 300;
  }
  void release() {
    _direction = 0;
  }
  int initial() const {
    return _direction * ( _coarse ? 10 : 1 );
  }
  int poll( std::uint64_t now ) {
    if ( !_direction || now < _next )
      return 0;
    const auto ticks = std::min<std::uint64_t>( 20, 1 + ( now - _next ) / 50 );
    _next = now + 50;
    const auto elapsed = std::min<std::uint64_t>( now - _started, 4000 );
    const int speed = 1 + static_cast<int>( elapsed * elapsed * 99 / 16000000 );
    return _direction * ( _coarse ? 10 : 1 ) * speed *
           static_cast<int>( ticks );
  }

private:
  int _direction = 0;
  bool _coarse = false;
  std::uint64_t _started = 0, _next = 0;
};
