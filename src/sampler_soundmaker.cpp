#include "sampler_soundmaker.h"
#include <algorithm>
#include <utility>

SoundState SamplerSoundmaker::state() const {
  SoundState result = AudioSoundmaker::state();
  result.chop_link = _chop_link;
  result.chops = _chops;
  if ( _chop_index ) {
    result.chops[_chop_index - 1] = { _start, _end };
    result.start = _main_start;
    result.end = _main_end;
  }
  return result;
}
bool SamplerSoundmaker::apply_state( const SoundState & state ) {
  for ( const auto & chop : state.chops )
    if ( chop.first > chop.second || chop.second > frames() )
      return false;
  if ( !AudioSoundmaker::apply_state( state ) )
    return false;
  _chops = state.chops;
  _chop_link = state.chop_link;
  _chop_index = 0;
  _main_start = state.start;
  _main_end = state.end;
  return true;
}

void SamplerSoundmaker::adjust_start( int delta ) {
  const size_t old = _start;
  AudioSoundmaker::adjust_start( delta );
  if ( _chop_link && _chop_index > 1 && _start != old ) {
    auto & previous = _chops[_chop_index - 2];
    if ( previous.first > _end ) {
      _start = old;
      return;
    }
    _start = std::max( _start, previous.first );
    previous.second = _start;
  }
}

void SamplerSoundmaker::adjust_end( int delta ) {
  const size_t old = _end;
  AudioSoundmaker::adjust_end( delta );
  if ( _chop_link && _chop_index && _chop_index < _chops.size() &&
       _end != old ) {
    auto & next = _chops[_chop_index];
    if ( next.second < _start ) {
      _end = old;
      return;
    }
    _end = std::min( _end, next.second );
    next.first = _end;
  }
}

std::pair<size_t, size_t>
SamplerSoundmaker::sequence_range( size_t row ) const {
  if ( _chops.empty() || _chop_index == row + 1 )
    return { _start, _end };
  return _chops[row];
}

void SamplerSoundmaker::set_samples( std::vector<float> samples ) {
  AudioSoundmaker::set_samples( std::move( samples ) );
  _chops.clear();
  _chop_index = 0;
  _chop_link = false;
}
void SamplerSoundmaker::share_samples( const AudioSoundmaker & other ) {
  AudioSoundmaker::share_samples( other );
  _chops.clear();
  _chop_index = 0;
  _chop_link = false;
}
void SamplerSoundmaker::chop( size_t count ) {
  if ( _chop_index != 0 || count == 0 || _end <= _start )
    return;
  count = std::min( count, _end - _start );
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _chops.clear();
  for ( size_t i = 0; i < count; ++i )
    _chops.emplace_back( _start + ( _end - _start ) / count * i +
                           std::min( i, ( _end - _start ) % count ),
                         _start + ( _end - _start ) / count * ( i + 1 ) +
                           std::min( i + 1, ( _end - _start ) % count ) );
}
bool SamplerSoundmaker::add_chops(
  const std::vector<std::pair<size_t, size_t>> & regions ) {
  if ( _chop_index || regions.empty() || regions.size() > 64 - _chops.size() )
    return false;
  for ( const auto & region : regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  _chops.insert( _chops.end(), regions.begin(), regions.end() );
  return true;
}
void SamplerSoundmaker::select_chop( int direction ) {
  size_t next = _chop_index;
  if ( direction < 0 && next > 0 )
    --next;
  if ( direction > 0 && next < _chops.size() )
    ++next;
  if ( next == _chop_index )
    return;
  if ( _chop_index == 0 ) {
    _main_start = _start;
    _main_end = _end;
  } else
    _chops[_chop_index - 1] = { _start, _end };
  _chop_index = next;
  if ( next == 0 ) {
    _start = _main_start;
    _end = _main_end;
  } else {
    _start = _chops[next - 1].first;
    _end = _chops[next - 1].second;
  }
  _playing = false;
}
