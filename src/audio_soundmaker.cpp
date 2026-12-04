#include "audio_soundmaker.h"
#include <algorithm>
#include <utility>

void AudioSoundmaker::set_samples( std::vector<float> samples ) {
  _samples = std::move( samples );
  _start = 0;
  _end = frames();
  _position = 0;
  _playing = false;
}
void AudioSoundmaker::adjust_start( int delta ) {
  if ( delta < 0 )
    _start -= std::min(
      _start, static_cast<size_t>( -static_cast<long long>( delta ) ) );
  else
    _start += std::min( _end - _start, static_cast<size_t>( delta ) );
}
void AudioSoundmaker::adjust_end( int delta ) {
  if ( delta < 0 )
    _end -= std::min( _end - _start,
                      static_cast<size_t>( -static_cast<long long>( delta ) ) );
  else
    _end += std::min( frames() - _end, static_cast<size_t>( delta ) );
}
void AudioSoundmaker::press() {
  _position = _start;
  _playing = _start < _end;
}
void AudioSoundmaker::release() {
  if ( _gated )
    _playing = false;
}
void AudioSoundmaker::render( float * output, size_t count ) {
  std::fill_n( output, count * 2, 0.0f );
  for ( size_t i = 0; i < count && _playing; ++i ) {
    if ( _position >= _end ) {
      _playing = false;
      break;
    }
    output[2 * i] = _samples[2 * _position];
    output[2 * i + 1] = _samples[2 * _position + 1];
    ++_position;
  }
}
