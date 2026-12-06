#include "sampler_soundmaker.h"
#include <algorithm>
#include <cstddef>
#include <utility>

SoundState SamplerSoundmaker::state() const {
  SoundState result = AudioSoundmaker::state();
  result.chop_link = _chop_link;
  result.chops = _chops;
  result.chop_parameters = _chop_parameters;
  result.pitch = _main_pitch;
  result.gated = _main_gated;
  result.polyphonic = _main_polyphonic;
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
  if ( !state.chop_parameters.empty() &&
       state.chop_parameters.size() != state.chops.size() )
    return false;
  for ( const auto & params : state.chop_parameters )
    if ( params.pitch < -24 || params.pitch > 24 )
      return false;
  if ( !AudioSoundmaker::apply_state( state ) )
    return false;
  _chops = state.chops;
  _chop_parameters = state.chop_parameters;
  if ( _chop_parameters.empty() )
    _chop_parameters.resize( _chops.size(),
                             { state.pitch, state.gated, state.polyphonic } );
  _chop_link = state.chop_link;
  _chop_index = 0;
  _main_start = state.start;
  _main_end = state.end;
  _main_pitch = state.pitch;
  _main_gated = state.gated;
  _main_polyphonic = state.polyphonic;
  return true;
}

void SamplerSoundmaker::adjust_pitch( int semitones ) {
  AudioSoundmaker::adjust_pitch( semitones );
  if ( _chop_index )
    _chop_parameters[_chop_index - 1].pitch = AudioSoundmaker::pitch();
  else {
    _main_pitch = AudioSoundmaker::pitch();
    for ( auto & params : _chop_parameters )
      params.pitch = _main_pitch;
  }
}

int SamplerSoundmaker::pitch() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].pitch : _main_pitch;
}

void SamplerSoundmaker::toggle_gate() {
  set_gate( !gated() );
}

void SamplerSoundmaker::set_gate( bool gated ) {
  AudioSoundmaker::set_gate( gated );
  if ( _chop_index )
    _chop_parameters[_chop_index - 1].gated = gated;
  else {
    _main_gated = gated;
    for ( auto & params : _chop_parameters )
      params.gated = gated;
  }
}

bool SamplerSoundmaker::gated() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].gated : _main_gated;
}

bool SamplerSoundmaker::polyphonic() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].polyphonic
                     : _main_polyphonic;
}

void SamplerSoundmaker::set_polyphonic( bool polyphonic ) {
  AudioSoundmaker::set_polyphonic( polyphonic );
  if ( _chop_index )
    _chop_parameters[_chop_index - 1].polyphonic = polyphonic;
  else {
    _main_polyphonic = polyphonic;
    for ( auto & params : _chop_parameters )
      params.polyphonic = polyphonic;
  }
}

bool SamplerSoundmaker::polyphonic_for_row( size_t row ) const {
  return _chops.empty()
           ? _main_polyphonic
           : row < _chop_parameters.size() && _chop_parameters[row].polyphonic;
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
  _chop_parameters.clear();
  _chop_index = 0;
  _chop_link = true;
  _main_pitch = AudioSoundmaker::pitch();
  _main_gated = AudioSoundmaker::gated();
  _main_polyphonic = AudioSoundmaker::polyphonic();
}
void SamplerSoundmaker::share_samples( const AudioSoundmaker & other ) {
  AudioSoundmaker::share_samples( other );
  _chops.clear();
  _chop_parameters.clear();
  _chop_index = 0;
  _chop_link = true;
  _main_pitch = AudioSoundmaker::pitch();
  _main_gated = AudioSoundmaker::gated();
  _main_polyphonic = AudioSoundmaker::polyphonic();
}
void SamplerSoundmaker::chop( size_t count, ChopMode mode ) {
  set_chops( chop_regions( count, mode ) );
}
std::vector<SampleRegion>
SamplerSoundmaker::chop_regions( size_t count, ChopMode mode ) const {
  if ( mode == ChopMode::Lazy || _chop_index != 0 || count == 0 ||
       _end <= _start )
    return {};
  count = std::min( count, _end - _start );
  std::vector<size_t> boundaries{ _start, _end };
  const size_t length = _end - _start;
  if ( mode == ChopMode::Transient && count > 1 ) {
    const size_t window = std::max<size_t>( 16, length / 128 );
    const size_t hop = std::max<size_t>( 8, window / 2 );
    std::vector<std::pair<double, size_t>> onsets;
    double previous = 0;
    for ( size_t frame = _start + window; frame + window < _end;
          frame += hop ) {
      double energy = 0;
      for ( size_t i = frame; i < frame + window; ++i )
        energy += std::abs( _samples->at( 2 * i ) ) +
                  std::abs( _samples->at( 2 * i + 1 ) );
      energy /= 2 * window;
      onsets.emplace_back( std::max( 0.0, energy - previous ), frame );
      previous = energy;
    }
    std::sort(
      onsets.begin(), onsets.end(),
      []( const auto & a, const auto & b ) { return a.first > b.first; } );
    const size_t separation = std::max<size_t>( 1, length / ( 2 * count ) );
    for ( const auto & onset : onsets ) {
      if ( boundaries.size() == count + 1 )
        break;
      if ( onset.first <= 0 )
        break;
      if ( std::all_of(
             boundaries.begin() + 1, boundaries.end() - 1, [&]( size_t frame ) {
               return frame > onset.second ? frame - onset.second >= separation
                                           : onset.second - frame >= separation;
             } ) )
        boundaries.insert( boundaries.end() - 1, onset.second );
    }
  }
  if ( mode != ChopMode::Transient || boundaries.size() != count + 1 ) {
    boundaries = { _start, _end };
    for ( size_t i = 1; i < count; ++i ) {
      size_t frame =
        _start + length / count * i + std::min( i, length % count );
      boundaries.insert( boundaries.end() - 1, frame );
    }
  } else {
    std::sort( boundaries.begin() + 1, boundaries.end() - 1 );
  }
  std::vector<SampleRegion> result;
  for ( size_t i = 1; i < boundaries.size(); ++i )
    result.emplace_back( boundaries[i - 1], boundaries[i] );
  return result;
}
std::vector<SampleRegion>
SamplerSoundmaker::chop_markers( const std::vector<size_t> & markers ) const {
  if ( _chop_index || markers.empty() || _end <= _start )
    return {};
  std::vector<SampleRegion> result;
  size_t begin = _start;
  for ( size_t marker : markers ) {
    if ( marker <= begin || marker >= _end )
      return {};
    result.emplace_back( begin, marker );
    begin = marker;
  }
  result.emplace_back( begin, _end );
  return result;
}
SamplerSoundmaker SamplerSoundmaker::extract_current_range() const {
  SamplerSoundmaker extracted;
  if ( _end <= _start || _end > frames() )
    return extracted;
  const int extracted_pitch = pitch();
  const bool extracted_gated = gated();
  const bool extracted_polyphonic = polyphonic();
  extracted.set_samples( std::vector<float>(
    samples().begin() + static_cast<std::ptrdiff_t>( _start * 2 ),
    samples().begin() + static_cast<std::ptrdiff_t>( _end * 2 ) ) );
  extracted.set_sample_rate( sample_rate() );
  extracted.adjust_pitch( extracted_pitch );
  extracted.set_gate( extracted_gated );
  extracted.set_polyphonic( extracted_polyphonic );
  return extracted;
}
void SamplerSoundmaker::set_chops( std::vector<SampleRegion> regions ) {
  if ( _chop_index || regions.empty() )
    return;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _chops = std::move( regions );
  _chop_parameters.assign( _chops.size(),
                           { _main_pitch, _main_gated, _main_polyphonic } );
}
bool SamplerSoundmaker::delete_chop( size_t index ) {
  if ( index >= _chops.size() )
    return false;
  _chops.erase( _chops.begin() + index );
  _chop_parameters.erase( _chop_parameters.begin() + index );
  if ( _chop_index == index + 1 ) {
    _chop_index = 0;
    _start = _main_start;
    _end = _main_end;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
  } else if ( _chop_index > index + 1 )
    --_chop_index;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  return true;
}
void SamplerSoundmaker::clear_chops() {
  if ( _chop_index ) {
    _start = _main_start;
    _end = _main_end;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
  }
  _chops.clear();
  _chop_parameters.clear();
  _chop_index = 0;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
}
bool SamplerSoundmaker::add_chops(
  const std::vector<std::pair<size_t, size_t>> & regions ) {
  if ( _chop_index || regions.empty() || regions.size() > 64 - _chops.size() )
    return false;
  for ( const auto & region : regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  _chops.insert( _chops.end(), regions.begin(), regions.end() );
  _chop_parameters.resize( _chops.size(),
                           { _main_pitch, _main_gated, _main_polyphonic } );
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
    _main_pitch = AudioSoundmaker::pitch();
    _main_gated = AudioSoundmaker::gated();
    _main_polyphonic = AudioSoundmaker::polyphonic();
  } else {
    _chops[_chop_index - 1] = { _start, _end };
    _chop_parameters[_chop_index - 1] = { AudioSoundmaker::pitch(),
                                          AudioSoundmaker::gated(),
                                          AudioSoundmaker::polyphonic() };
  }
  _chop_index = next;
  if ( next == 0 ) {
    _start = _main_start;
    _end = _main_end;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
  } else {
    _start = _chops[next - 1].first;
    _end = _chops[next - 1].second;
    AudioSoundmaker::adjust_pitch( _chop_parameters[next - 1].pitch -
                                   AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _chop_parameters[next - 1].gated );
    AudioSoundmaker::set_polyphonic( _chop_parameters[next - 1].polyphonic );
  }
  _playing = false;
}
