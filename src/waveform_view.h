#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

class WaveformView {
public:
  void reset( size_t frames ) {
    _total = _length = frames;
    _begin = 0;
  }
  void zoom( bool in, size_t anchor ) {
    if ( !_total )
      return;
    const size_t length = in ? std::max<size_t>( 1, _length / 2 )
                             : _length + std::min( _length, _total - _length );
    _length = length;
    _begin = std::min( anchor > length / 2 ? anchor - length / 2 : 0,
                       _total - length );
  }
  void follow( size_t frame ) {
    if ( frame < _begin )
      _begin = frame;
    else if ( frame > _begin + _length )
      _begin = frame - _length;
  }
  void center( size_t start, size_t end ) {
    if ( !_total || !_length )
      return;
    start = std::min( start, _total );
    end = std::clamp( end, start, _total );
    if ( end - start > _length )
      return;
    const size_t middle = start + ( end - start ) / 2;
    _begin = std::min( middle > _length / 2 ? middle - _length / 2 : 0,
                       _total - _length );
  }
  void anchor( size_t frame, size_t percent = 25 ) {
    if ( !_total )
      return;
    frame = std::min( frame, _total );
    const size_t offset = _length * std::min<size_t>( percent, 100 ) / 100;
    _begin = std::min( frame > offset ? frame - offset : 0, _total - _length );
  }
  void fit( size_t start, size_t end ) {
    if ( !_total )
      return;
    const size_t padding = std::max<size_t>( 1, ( end - start ) / 10 );
    _begin = start - std::min( start, padding );
    const size_t right = end + std::min( _total - end, padding );
    if ( right == _begin ) {
      _begin = std::min( _begin, _total - 1 );
      _length = 1;
    } else {
      _length = right - _begin;
    }
  }
  size_t begin() const {
    return _begin;
  }
  size_t length() const {
    return _length;
  }
  int scale( int delta ) const {
    const auto step = std::max<size_t>( 1, _length / 1248 );
    const auto amount = std::min<std::uint64_t>(
      static_cast<std::uint64_t>(
        delta < 0 ? -static_cast<std::int64_t>( delta ) : delta ) *
        step,
      std::numeric_limits<int>::max() );
    return delta < 0 ? -static_cast<int>( amount ) : static_cast<int>( amount );
  }

private:
  size_t _total = 0, _begin = 0, _length = 0;
};
