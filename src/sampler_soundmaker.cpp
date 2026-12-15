#include "sampler_soundmaker.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <random>
#include <utility>

SoundState SamplerSoundmaker::state() const {
  SoundState result = AudioSoundmaker::state();
  result.chop_link = _chop_link;
  result.chops = _chops;
  result.chop_generations = _chop_generations;
  result.chop_display_order = _chop_display_order;
  result.combo_chops = _combo_chops;
  result.combo_chops_present = true;
  result.chop_parameters = _chop_parameters;
  result.pitch = _main_pitch;
  result.gain_db = _main_gain_db;
  result.tone = _main_tone;
  result.pan = _main_pan;
  result.gated = _main_gated;
  result.polyphonic = _main_polyphonic;
  result.stretch_mode = _main_stretch_mode;
  result.stretch_algorithm = _main_stretch_algorithm;
  result.stretch_percent = _main_stretch_percent;
  result.stretch_beats = _main_stretch_beats;
  result.attack_ms = _main_attack_ms;
  result.release_ms = _main_release_ms;
  result.loop_point = _main_loop_point;
  result.loop_mode = _main_loop_mode;
  result.reverse = _main_reverse;
  if ( _chop_index ) {
    result.chops[_chop_index - 1] = { _start, _end };
    result.chop_parameters[_chop_index - 1].loop_point = _loop_point;
    result.chop_parameters[_chop_index - 1].loop_mode = _loop_mode;
    result.chop_parameters[_chop_index - 1].reverse = _reverse;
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
  if ( !state.chop_generations.empty() &&
       state.chop_generations.size() != state.chops.size() )
    return false;
  if ( !state.chop_display_order.empty() &&
       state.chop_display_order.size() != state.chops.size() )
    return false;
  std::vector<bool> display_seen( state.chops.size(), false );
  for ( const size_t index : state.chop_display_order ) {
    if ( index >= display_seen.size() || display_seen[index] )
      return false;
    display_seen[index] = true;
  }
  for ( const size_t generation : state.chop_generations )
    if ( !generation )
      return false;
  if ( state.combo_chops_present )
    for ( const int chop : state.combo_chops )
      if ( chop < -1 ||
           ( chop >= 0 && static_cast<size_t>( chop ) >= state.chops.size() ) )
        return false;
  for ( const auto & params : state.chop_parameters )
    if ( params.pitch < -24 || params.pitch > 24 || params.gain_db < -60 ||
         params.gain_db > 12 || params.tone < -100 || params.tone > 100 ||
         params.pan < -100 || params.pan > 100 || params.attack_ms < 0 ||
         params.attack_ms > 5000 || params.release_ms < 0 ||
         params.release_ms > 5000 ||
         static_cast<int>( params.stretch_mode ) < 0 ||
         static_cast<int>( params.stretch_mode ) > 2 ||
         static_cast<int>( params.stretch_algorithm ) < 0 ||
         static_cast<int>( params.stretch_algorithm ) > 2 ||
         params.stretch_percent < 25 || params.stretch_percent > 400 ||
         params.stretch_beats < 1 || params.stretch_beats > 16 ||
         static_cast<int>( params.loop_mode ) < 0 ||
         static_cast<int>( params.loop_mode ) > 2 ||
         ( params.overrides & ~SoundState::ChopParameters::all_overrides ) )
      return false;
  if ( !AudioSoundmaker::apply_state( state ) )
    return false;
  _chops = state.chops;
  _chop_generations = state.chop_generations;
  if ( _chop_generations.empty() )
    _chop_generations.assign( _chops.size(), 1 );
  _chop_display_order = state.chop_display_order;
  if ( _chop_display_order.empty() ) {
    _chop_display_order.resize( _chops.size() );
    std::iota( _chop_display_order.begin(), _chop_display_order.end(), 0 );
  }
  _chop_parameters = state.chop_parameters;
  _combo_chops = state.combo_chops;
  if ( !state.combo_chops_present )
    reset_combo_map();
  if ( _chop_parameters.empty() )
    _chop_parameters.resize(
      _chops.size(),
      { state.pitch, state.gated, false, state.stretch_mode,
        state.stretch_algorithm, state.stretch_percent, state.stretch_beats,
        state.attack_ms, state.release_ms, state.gain_db, state.tone,
        state.loop_point, state.loop_mode, state.reverse, state.pan } );
  for ( size_t i = 0; i < _chop_parameters.size(); ++i )
    _chop_parameters[i].loop_point =
      std::clamp( _chop_parameters[i].loop_point, _chops[i].first,
                  _chops[i].second > _chops[i].first ? _chops[i].second - 1
                                                     : _chops[i].second );
  _chop_link = state.chop_link;
  _chop_index = 0;
  _main_start = state.start;
  _main_end = state.end;
  _main_loop_point =
    std::clamp( state.loop_point, state.start,
                state.end > state.start ? state.end - 1 : state.end );
  _main_loop_mode = state.loop_mode;
  _main_reverse = state.reverse;
  _main_pitch = state.pitch;
  _main_gain_db = state.gain_db;
  _main_tone = state.tone;
  _main_pan = state.pan;
  _main_stretch_mode = state.stretch_mode;
  _main_stretch_algorithm = state.stretch_algorithm;
  _main_stretch_percent = state.stretch_percent;
  _main_stretch_beats = state.stretch_beats;
  _main_attack_ms = state.attack_ms;
  _main_release_ms = state.release_ms;
  _main_gated = state.gated;
  _main_polyphonic = state.polyphonic;
  sync_inherited_chop_settings();
  if ( _main_stretch_mode != StretchMode::Off )
    for ( auto & params : _chop_parameters )
      params.stretch_mode = StretchMode::Off;
  _attack_ms = state.attack_ms;
  _release_ms = state.release_ms;
  _gain_db = state.gain_db;
  _tone = state.tone;
  _pan = state.pan;
  return true;
}

size_t SamplerSoundmaker::inherited_loop_point( size_t index ) const {
  if ( index >= _chops.size() )
    return _main_loop_point;
  const auto [start, end] = _chops[index];
  if ( end <= start )
    return start;
  const size_t chop_last = end - 1;
  const size_t main_last =
    _main_end > _main_start ? _main_end - 1 : _main_start;
  if ( main_last <= _main_start )
    return start;
  const size_t main_point =
    std::clamp( _main_loop_point, _main_start, main_last );
  const size_t main_offset = main_point - _main_start;
  const size_t main_length = main_last - _main_start;
  const size_t chop_length = chop_last - start;
  return start + main_offset * chop_length / main_length;
}

void SamplerSoundmaker::sync_inherited_chop_settings() {
  for ( size_t i = 0; i < _chop_parameters.size(); ++i ) {
    auto & params = _chop_parameters[i];
    if ( !params.has_override( SoundState::ChopParameters::GatedOverride ) )
      params.gated = _main_gated;
    if ( !params.has_override(
           SoundState::ChopParameters::PolyphonicOverride ) )
      params.polyphonic = _main_polyphonic;
    if ( !params.has_override( SoundState::ChopParameters::AttackOverride ) )
      params.attack_ms = _main_attack_ms;
    if ( !params.has_override( SoundState::ChopParameters::ReleaseOverride ) )
      params.release_ms = _main_release_ms;
    if ( !params.has_override( SoundState::ChopParameters::GainOverride ) )
      params.gain_db = _main_gain_db;
    if ( !params.has_override( SoundState::ChopParameters::ToneOverride ) )
      params.tone = _main_tone;
    if ( !params.has_override( SoundState::ChopParameters::LoopModeOverride ) )
      params.loop_mode = _main_loop_mode;
    if ( !params.has_override( SoundState::ChopParameters::LoopPointOverride ) )
      params.loop_point = inherited_loop_point( i );
    if ( !params.has_override( SoundState::ChopParameters::ReverseOverride ) )
      params.reverse = _main_reverse;
    if ( !params.has_override( SoundState::ChopParameters::PanOverride ) )
      params.pan = _main_pan;
  }
}

void SamplerSoundmaker::adjust_pitch( int semitones ) {
  const int previous_main_pitch = _main_pitch;
  AudioSoundmaker::adjust_pitch( semitones );
  if ( _chop_index )
    _chop_parameters[_chop_index - 1].pitch = AudioSoundmaker::pitch();
  else {
    _main_pitch = AudioSoundmaker::pitch();
    const int pitch_delta = _main_pitch - previous_main_pitch;
    for ( auto & params : _chop_parameters )
      params.pitch = std::clamp( params.pitch + pitch_delta, -24, 24 );
  }
}

void SamplerSoundmaker::set_chop_pitch( size_t index, int pitch ) {
  if ( index < _chop_parameters.size() )
    _chop_parameters[index].pitch = std::clamp( pitch, -24, 24 );
}

int SamplerSoundmaker::pitch() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].pitch : _main_pitch;
}

int SamplerSoundmaker::gain_db() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].gain_db
                     : _main_gain_db;
}
void SamplerSoundmaker::set_gain_db( int db ) {
  AudioSoundmaker::set_gain_db( db );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.gain_db = AudioSoundmaker::gain_db();
    params.set_override( SoundState::ChopParameters::GainOverride,
                         params.gain_db != _main_gain_db );
  } else {
    _main_gain_db = AudioSoundmaker::gain_db();
    sync_inherited_chop_settings();
  }
}
int SamplerSoundmaker::gain_db_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].gain_db
                                       : gain_db();
}
void SamplerSoundmaker::set_chop_gain_db( size_t index, int db ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.gain_db = std::clamp( db, -60, 12 );
    params.set_override( SoundState::ChopParameters::GainOverride,
                         params.gain_db != _main_gain_db );
  }
}
int SamplerSoundmaker::pan() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].pan : _main_pan;
}
void SamplerSoundmaker::set_pan( int pan ) {
  AudioSoundmaker::set_pan( pan );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.pan = AudioSoundmaker::pan();
    params.set_override( SoundState::ChopParameters::PanOverride,
                         params.pan != _main_pan );
  } else {
    _main_pan = AudioSoundmaker::pan();
    sync_inherited_chop_settings();
  }
}
int SamplerSoundmaker::pan_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].pan : _main_pan;
}
void SamplerSoundmaker::set_chop_pan( size_t index, int pan ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.pan = std::clamp( pan, -100, 100 );
    params.set_override( SoundState::ChopParameters::PanOverride,
                         params.pan != _main_pan );
  }
}
int SamplerSoundmaker::tone() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].tone : _main_tone;
}
void SamplerSoundmaker::set_tone( int tone ) {
  AudioSoundmaker::set_tone( tone );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.tone = AudioSoundmaker::tone();
    params.set_override( SoundState::ChopParameters::ToneOverride,
                         params.tone != _main_tone );
  } else {
    _main_tone = AudioSoundmaker::tone();
    sync_inherited_chop_settings();
  }
}
int SamplerSoundmaker::tone_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].tone : tone();
}
void SamplerSoundmaker::set_chop_tone( size_t index, int tone ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.tone = std::clamp( tone, -100, 100 );
    params.set_override( SoundState::ChopParameters::ToneOverride,
                         params.tone != _main_tone );
  }
}

void SamplerSoundmaker::toggle_gate() {
  set_gate( !gated() );
}

void SamplerSoundmaker::set_gate( bool gated ) {
  AudioSoundmaker::set_gate( gated );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.gated = gated;
    params.set_override( SoundState::ChopParameters::GatedOverride,
                         params.gated != _main_gated );
  } else {
    _main_gated = gated;
    sync_inherited_chop_settings();
  }
}

void SamplerSoundmaker::set_chop_gate( size_t index, bool gated ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.gated = gated;
    params.set_override( SoundState::ChopParameters::GatedOverride,
                         params.gated != _main_gated );
  }
}

bool SamplerSoundmaker::gated() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].gated : _main_gated;
}

int SamplerSoundmaker::attack_ms() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].attack_ms
                     : _main_attack_ms;
}
int SamplerSoundmaker::release_ms() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].release_ms
                     : _main_release_ms;
}
int SamplerSoundmaker::attack_ms_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].attack_ms
                                       : attack_ms();
}
int SamplerSoundmaker::release_ms_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].release_ms
                                       : release_ms();
}
void SamplerSoundmaker::set_attack_ms( int ms ) {
  AudioSoundmaker::set_attack_ms( ms );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.attack_ms = AudioSoundmaker::attack_ms();
    params.set_override( SoundState::ChopParameters::AttackOverride,
                         params.attack_ms != _main_attack_ms );
  } else {
    _main_attack_ms = AudioSoundmaker::attack_ms();
    sync_inherited_chop_settings();
  }
}
void SamplerSoundmaker::set_chop_attack_ms( size_t index, int ms ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.attack_ms = std::clamp( ms, 0, 5000 );
    params.set_override( SoundState::ChopParameters::AttackOverride,
                         params.attack_ms != _main_attack_ms );
  }
}
void SamplerSoundmaker::set_release_ms( int ms ) {
  AudioSoundmaker::set_release_ms( ms );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.release_ms = AudioSoundmaker::release_ms();
    params.set_override( SoundState::ChopParameters::ReleaseOverride,
                         params.release_ms != _main_release_ms );
  } else {
    _main_release_ms = AudioSoundmaker::release_ms();
    sync_inherited_chop_settings();
  }
}
void SamplerSoundmaker::set_chop_release_ms( size_t index, int ms ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.release_ms = std::clamp( ms, 0, 5000 );
    params.set_override( SoundState::ChopParameters::ReleaseOverride,
                         params.release_ms != _main_release_ms );
  }
}

bool SamplerSoundmaker::polyphonic() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].polyphonic
                     : _main_polyphonic;
}

void SamplerSoundmaker::set_polyphonic( bool polyphonic ) {
  AudioSoundmaker::set_polyphonic( _chop_index ? _main_polyphonic && polyphonic
                                               : polyphonic );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.polyphonic = polyphonic;
    params.set_override( SoundState::ChopParameters::PolyphonicOverride,
                         params.polyphonic != _main_polyphonic );
  } else {
    _main_polyphonic = polyphonic;
    sync_inherited_chop_settings();
  }
}

void SamplerSoundmaker::set_chop_polyphonic( size_t index, bool polyphonic ) {
  if ( index < _chop_parameters.size() ) {
    auto & params = _chop_parameters[index];
    params.polyphonic = polyphonic;
    params.set_override( SoundState::ChopParameters::PolyphonicOverride,
                         params.polyphonic != _main_polyphonic );
    if ( _chop_index == index + 1 )
      AudioSoundmaker::set_polyphonic( _main_polyphonic && polyphonic );
  }
}

StretchMode SamplerSoundmaker::stretch_mode() const {
  return _chop_index && _main_stretch_mode == StretchMode::Off
           ? _chop_parameters[_chop_index - 1].stretch_mode
           : _main_stretch_mode;
}
int SamplerSoundmaker::stretch_percent() const {
  return _chop_index && _main_stretch_mode == StretchMode::Off
           ? _chop_parameters[_chop_index - 1].stretch_percent
           : _main_stretch_percent;
}
int SamplerSoundmaker::stretch_beats() const {
  return _chop_index && _main_stretch_mode == StretchMode::Off
           ? _chop_parameters[_chop_index - 1].stretch_beats
           : _main_stretch_beats;
}
StretchAlgorithm SamplerSoundmaker::stretch_algorithm() const {
  return _chop_index && _main_stretch_mode == StretchMode::Off
           ? _chop_parameters[_chop_index - 1].stretch_algorithm
           : _main_stretch_algorithm;
}
void SamplerSoundmaker::set_stretch_mode( StretchMode mode ) {
  AudioSoundmaker::set_stretch_mode( mode );
  if ( _chop_index ) {
    _main_stretch_mode = StretchMode::Off;
    _chop_parameters[_chop_index - 1].stretch_mode = mode;
  } else {
    _main_stretch_mode = mode;
    if ( mode != StretchMode::Off )
      for ( auto & params : _chop_parameters )
        params.stretch_mode = StretchMode::Off;
  }
}
void SamplerSoundmaker::set_stretch_algorithm( StretchAlgorithm algorithm ) {
  AudioSoundmaker::set_stretch_algorithm( algorithm );
  if ( _chop_index && _main_stretch_mode == StretchMode::Off )
    _chop_parameters[_chop_index - 1].stretch_algorithm = algorithm;
  else
    _main_stretch_algorithm = algorithm;
}
void SamplerSoundmaker::adjust_stretch_percent( int delta ) {
  AudioSoundmaker::adjust_stretch_percent( delta );
  if ( _chop_index && _main_stretch_mode == StretchMode::Off )
    _chop_parameters[_chop_index - 1].stretch_percent =
      AudioSoundmaker::stretch_percent();
  else
    _main_stretch_percent =
      std::clamp( _main_stretch_percent + delta, 25, 400 );
}
void SamplerSoundmaker::set_stretch_beats( int beats ) {
  AudioSoundmaker::set_stretch_beats( beats );
  if ( _chop_index && _main_stretch_mode == StretchMode::Off )
    _chop_parameters[_chop_index - 1].stretch_beats =
      AudioSoundmaker::stretch_beats();
  else
    _main_stretch_beats = std::clamp( beats, 1, 16 );
}

bool SamplerSoundmaker::polyphonic_for_row( size_t row ) const {
  if ( _chops.empty() || row >= _chop_parameters.size() )
    return _main_polyphonic;
  const auto & params = _chop_parameters[row];
  return _main_polyphonic &&
         ( params.has_override( SoundState::ChopParameters::PolyphonicOverride )
             ? params.polyphonic
             : _main_polyphonic );
}

double SamplerSoundmaker::stretch_rate_for_row( size_t row, size_t start,
                                                size_t end ) const {
  if ( _chops.empty() || row >= _chop_parameters.size() )
    return AudioSoundmaker::stretch_rate( start, end );
  const double pitch_rate = std::pow( 2.0, _chop_parameters[row].pitch / 12.0 );
  if ( _main_stretch_mode != StretchMode::Off && _main_start < _main_end ) {
    if ( _main_stretch_mode == StretchMode::Percent )
      return 100.0 / _main_stretch_percent / pitch_rate;
    const double target_frames = static_cast<double>( sample_rate() ) * 60.0 *
                                 _main_stretch_beats / std::max( 1, tempo() );
    return static_cast<double>( _main_end - _main_start ) / target_frames /
           pitch_rate;
  }
  const auto mode = _chop_parameters[row].stretch_mode;
  if ( mode == StretchMode::Off || start >= end )
    return 1.0;
  if ( mode == StretchMode::Percent )
    return 100.0 / _chop_parameters[row].stretch_percent / pitch_rate;
  const double target_frames = static_cast<double>( sample_rate() ) * 60.0 *
                               _chop_parameters[row].stretch_beats /
                               std::max( 1, tempo() );
  return static_cast<double>( end - start ) / target_frames / pitch_rate;
}
double SamplerSoundmaker::pitch_rate_for_row( size_t row ) const {
  if ( _chops.empty() || row >= _chop_parameters.size() )
    return _pitch_rate;
  return std::pow( 2.0, _chop_parameters[row].pitch / 12.0 );
}
StretchAlgorithm
SamplerSoundmaker::stretch_algorithm_for_row( size_t row ) const {
  if ( _main_stretch_mode != StretchMode::Off )
    return _main_stretch_algorithm;
  return _chops.empty() || row >= _chop_parameters.size()
           ? AudioSoundmaker::stretch_algorithm()
           : _chop_parameters[row].stretch_algorithm;
}
StretchMode SamplerSoundmaker::stretch_mode_for_row( size_t row ) const {
  if ( _main_stretch_mode != StretchMode::Off )
    return _main_stretch_mode;
  return _chops.empty() || row >= _chop_parameters.size()
           ? AudioSoundmaker::stretch_mode()
           : _chop_parameters[row].stretch_mode;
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
  auto & point = _chop_index ? _chop_parameters[_chop_index - 1].loop_point
                             : _main_loop_point;
  point = std::clamp( point, _start, _end > _start ? _end - 1 : _end );
  _loop_point = point;
  if ( !_chop_index ) {
    _main_start = _start;
    sync_inherited_chop_settings();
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
  auto & point = _chop_index ? _chop_parameters[_chop_index - 1].loop_point
                             : _main_loop_point;
  point = std::clamp( point, _start, _end > _start ? _end - 1 : _end );
  _loop_point = point;
  if ( !_chop_index ) {
    _main_end = _end;
    sync_inherited_chop_settings();
  }
}

void SamplerSoundmaker::adjust_loop_point( int delta ) {
  AudioSoundmaker::adjust_loop_point( delta );
  if ( _chop_index ) {
    _chop_parameters[_chop_index - 1].loop_point = _loop_point;
    _chop_parameters[_chop_index - 1].set_override(
      SoundState::ChopParameters::LoopPointOverride,
      _loop_point != inherited_loop_point( _chop_index - 1 ) );
  } else {
    _main_loop_point = _loop_point;
    sync_inherited_chop_settings();
  }
}

LoopMode SamplerSoundmaker::loop_mode() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].loop_mode
                     : _main_loop_mode;
}

bool SamplerSoundmaker::reverse() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].reverse
                     : _main_reverse;
}

void SamplerSoundmaker::set_reverse( bool reverse ) {
  AudioSoundmaker::set_reverse( reverse );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.reverse = reverse;
    params.set_override( SoundState::ChopParameters::ReverseOverride,
                         params.reverse != _main_reverse );
  } else {
    _main_reverse = reverse;
    sync_inherited_chop_settings();
  }
}

bool SamplerSoundmaker::reverse_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].reverse
                                       : _main_reverse;
}

void SamplerSoundmaker::set_loop_mode( LoopMode mode ) {
  AudioSoundmaker::set_loop_mode( mode );
  if ( _chop_index ) {
    auto & params = _chop_parameters[_chop_index - 1];
    params.loop_mode = mode;
    params.set_override( SoundState::ChopParameters::LoopModeOverride,
                         params.loop_mode != _main_loop_mode );
  } else {
    _main_loop_mode = mode;
    sync_inherited_chop_settings();
  }
}

size_t SamplerSoundmaker::loop_point() const {
  return _chop_index ? _chop_parameters[_chop_index - 1].loop_point
                     : _main_loop_point;
}

LoopMode SamplerSoundmaker::loop_mode_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].loop_mode
                                       : _main_loop_mode;
}

size_t SamplerSoundmaker::loop_point_for_row( size_t row ) const {
  return row < _chop_parameters.size() ? _chop_parameters[row].loop_point
                                       : _main_loop_point;
}

std::pair<size_t, size_t>
SamplerSoundmaker::sequence_range( size_t row ) const {
  if ( _chops.empty() || _chop_index == row + 1 )
    return { _start, _end };
  return _chops[row];
}

void SamplerSoundmaker::set_samples( std::vector<float> samples ) {
  AudioSoundmaker::set_samples( std::move( samples ) );
  AudioSoundmaker::set_polyphonic( false );
  _chops.clear();
  _chop_generations.clear();
  _chop_display_order.clear();
  _chop_parameters.clear();
  _combo_chops.fill( -1 );
  _chop_index = 0;
  _chop_link = true;
  _main_start = _start;
  _main_end = _end;
  _main_pitch = AudioSoundmaker::pitch();
  _main_gain_db = AudioSoundmaker::gain_db();
  _main_tone = AudioSoundmaker::tone();
  _main_pan = AudioSoundmaker::pan();
  _main_stretch_mode = AudioSoundmaker::stretch_mode();
  _main_stretch_algorithm = AudioSoundmaker::stretch_algorithm();
  _main_stretch_percent = AudioSoundmaker::stretch_percent();
  _main_stretch_beats = AudioSoundmaker::stretch_beats();
  _main_attack_ms = AudioSoundmaker::attack_ms();
  _main_release_ms = AudioSoundmaker::release_ms();
  _main_loop_point = _loop_point = 0;
  _main_loop_mode = _loop_mode = LoopMode::Off;
  _main_gated = AudioSoundmaker::gated();
  _main_polyphonic = AudioSoundmaker::polyphonic();
}
void SamplerSoundmaker::share_samples( const AudioSoundmaker & other ) {
  AudioSoundmaker::share_samples( other );
  AudioSoundmaker::set_polyphonic( false );
  _chops.clear();
  _chop_generations.clear();
  _chop_display_order.clear();
  _chop_parameters.clear();
  _combo_chops.fill( -1 );
  _chop_index = 0;
  _chop_link = true;
  _main_start = _start;
  _main_end = _end;
  _main_pitch = AudioSoundmaker::pitch();
  _main_gain_db = AudioSoundmaker::gain_db();
  _main_tone = AudioSoundmaker::tone();
  _main_pan = AudioSoundmaker::pan();
  _main_stretch_mode = AudioSoundmaker::stretch_mode();
  _main_stretch_algorithm = AudioSoundmaker::stretch_algorithm();
  _main_stretch_percent = AudioSoundmaker::stretch_percent();
  _main_stretch_beats = AudioSoundmaker::stretch_beats();
  _main_attack_ms = AudioSoundmaker::attack_ms();
  _main_release_ms = AudioSoundmaker::release_ms();
  _main_loop_point = _loop_point = 0;
  _main_loop_mode = _loop_mode = LoopMode::Off;
  _main_gated = AudioSoundmaker::gated();
  _main_polyphonic = AudioSoundmaker::polyphonic();
}
void SamplerSoundmaker::chop( size_t count, ChopMode mode ) {
  set_chops( chop_regions( count, mode ) );
}
std::vector<SampleRegion>
SamplerSoundmaker::chop_regions( size_t count, ChopMode mode ) const {
  if ( mode == ChopMode::Lazy || count == 0 || _end <= _start )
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
  const int extracted_gain_db = gain_db();
  const int extracted_tone = tone();
  const int extracted_pan = pan();
  const auto extracted_stretch_mode = stretch_mode();
  const auto extracted_stretch_algorithm = stretch_algorithm();
  const int extracted_stretch_percent = stretch_percent();
  const int extracted_stretch_beats = stretch_beats();
  const int extracted_attack_ms = attack_ms();
  const int extracted_release_ms = release_ms();
  const bool extracted_gated = gated();
  const bool extracted_polyphonic = polyphonic();
  extracted.set_samples( std::vector<float>(
    samples().begin() + static_cast<std::ptrdiff_t>( _start * 2 ),
    samples().begin() + static_cast<std::ptrdiff_t>( _end * 2 ) ) );
  extracted.set_sample_rate( sample_rate() );
  extracted.adjust_pitch( extracted_pitch );
  extracted.set_gain_db( extracted_gain_db );
  extracted.set_tone( extracted_tone );
  extracted.set_pan( extracted_pan );
  extracted.set_stretch_mode( extracted_stretch_mode );
  extracted.set_stretch_algorithm( extracted_stretch_algorithm );
  extracted.adjust_stretch_percent( extracted_stretch_percent - 100 );
  extracted.set_stretch_beats( extracted_stretch_beats );
  extracted.set_attack_ms( extracted_attack_ms );
  extracted.set_release_ms( extracted_release_ms );
  extracted.set_gate( extracted_gated );
  extracted.set_polyphonic( extracted_polyphonic );
  return extracted;
}
bool SamplerSoundmaker::combo_map_is_default() const {
  for ( size_t pad = 0; pad < _combo_chops.size(); ++pad ) {
    const int expected = pad < _chops.size()
                           ? static_cast<int>( chop_at_display_index( pad ) )
                           : -1;
    if ( _combo_chops[pad] != expected )
      return false;
  }
  return true;
}

void SamplerSoundmaker::reset_combo_map() {
  _combo_chops.fill( -1 );
  for ( size_t pad = 0; pad < _combo_chops.size() && pad < _chops.size();
        ++pad )
    _combo_chops[pad] = static_cast<int>( chop_at_display_index( pad ) );
}

void SamplerSoundmaker::set_chop_display_order( std::vector<size_t> order ) {
  // Keep each pad assigned to the same position in the displayed chop order.
  // This also preserves custom assignments and empty pads across a shuffle.
  std::vector<size_t> new_chop_at_old_chop( _chops.size() );
  for ( size_t position = 0; position < order.size(); ++position )
    new_chop_at_old_chop[chop_at_display_index( position )] = order[position];
  for ( int & chop : _combo_chops )
    if ( chop >= 0 )
      chop =
        static_cast<int>( new_chop_at_old_chop[static_cast<size_t>( chop )] );
  _chop_display_order = std::move( order );
}

void SamplerSoundmaker::set_chops( std::vector<SampleRegion> regions ) {
  if ( _chop_index || regions.empty() )
    return;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _chops = std::move( regions );
  _chop_generations.assign( _chops.size(), 1 );
  _chop_display_order.resize( _chops.size() );
  std::iota( _chop_display_order.begin(), _chop_display_order.end(), 0 );
  _chop_parameters.assign(
    _chops.size(),
    { _main_pitch, _main_gated, _main_polyphonic, _main_stretch_mode,
      _main_stretch_algorithm, _main_stretch_percent, _main_stretch_beats,
      _main_attack_ms, _main_release_ms, _main_gain_db, _main_tone,
      _main_loop_point, _main_loop_mode, _main_reverse, _main_pan } );
  reset_combo_map();
  sync_inherited_chop_settings();
}
bool SamplerSoundmaker::replace_chop( size_t index,
                                      std::vector<SampleRegion> regions ) {
  if ( index >= _chops.size() || regions.size() < 2 ||
       regions.size() > max_sampler_chops - _chops.size() + 1 )
    return false;
  const auto original = _chops[index];
  for ( const auto & region : regions )
    if ( region.first < original.first || region.first >= region.second ||
         region.second > original.second )
      return false;

  const bool default_map = combo_map_is_default();
  const size_t added_rows = regions.size() - 1;
  for ( int & chop : _combo_chops )
    if ( chop > static_cast<int>( index ) )
      chop += static_cast<int>( added_rows );
  const size_t child_generation =
    _chop_generations[index] == std::numeric_limits<size_t>::max()
      ? _chop_generations[index]
      : _chop_generations[index] + 1;
  std::vector<size_t> display_order;
  display_order.reserve( _chop_display_order.size() + added_rows );
  for ( const size_t chop : _chop_display_order ) {
    if ( chop < index )
      display_order.push_back( chop );
    else if ( chop == index ) {
      for ( size_t child = 0; child < regions.size(); ++child )
        display_order.push_back( index + child );
    } else
      display_order.push_back( chop + added_rows );
  }
  for ( auto & sequence : _sequences ) {
    SequenceEvents shifted{};
    for ( size_t row = 0; row < index; ++row )
      shifted[row] = sequence[row];
    for ( size_t row = index + 1; row < _chops.size(); ++row )
      shifted[row + added_rows] = sequence[row];
    sequence = std::move( shifted );
  }

  _chops.erase( _chops.begin() + index );
  _chops.insert( _chops.begin() + index, regions.begin(), regions.end() );
  _chop_generations.erase( _chop_generations.begin() + index );
  _chop_generations.insert( _chop_generations.begin() + index, regions.size(),
                            child_generation );
  _chop_display_order = std::move( display_order );
  if ( default_map )
    reset_combo_map();
  const auto parameters = _chop_parameters[index];
  _chop_parameters.erase( _chop_parameters.begin() + index );
  _chop_parameters.insert( _chop_parameters.begin() + index, regions.size(),
                           parameters );
  for ( size_t i = index; i < index + regions.size(); ++i )
    _chop_parameters[i].loop_point = std::clamp(
      _chop_parameters[i].loop_point, _chops[i].first, _chops[i].second - 1 );
  sync_inherited_chop_settings();
  if ( _chop_index == index + 1 ) {
    _start = regions.front().first;
    _end = regions.front().second;
  } else if ( _chop_index > index + 1 )
    _chop_index += added_rows;
  return true;
}

bool SamplerSoundmaker::randomize_chop_display_order() {
  if ( _chops.size() < 2 )
    return false;
  std::mt19937 generator( std::random_device{}() );
  auto order = _chop_display_order;
  std::shuffle( order.begin(), order.end(), generator );
  if ( std::is_sorted( order.begin(), order.end() ) )
    std::rotate( order.begin(), order.begin() + 1, order.end() );
  set_chop_display_order( std::move( order ) );
  return true;
}

void SamplerSoundmaker::restore_chop_display_order() {
  std::vector<size_t> order( _chops.size() );
  std::iota( order.begin(), order.end(), 0 );
  set_chop_display_order( std::move( order ) );
}

bool SamplerSoundmaker::chop_display_order_randomized() const {
  for ( size_t index = 0; index < _chop_display_order.size(); ++index )
    if ( _chop_display_order[index] != index )
      return true;
  return false;
}

size_t SamplerSoundmaker::chop_display_index( size_t chop ) const {
  const auto found =
    std::find( _chop_display_order.begin(), _chop_display_order.end(), chop );
  return found == _chop_display_order.end()
           ? chop
           : static_cast<size_t>( found - _chop_display_order.begin() );
}

bool SamplerSoundmaker::delete_chop( size_t index ) {
  if ( index >= _chops.size() )
    return false;
  const bool default_map = combo_map_is_default();
  for ( int & chop : _combo_chops ) {
    if ( chop == static_cast<int>( index ) )
      chop = -1;
    else if ( chop > static_cast<int>( index ) )
      --chop;
  }
  _chops.erase( _chops.begin() + index );
  _chop_generations.erase( _chop_generations.begin() + index );
  _chop_display_order.erase( std::remove( _chop_display_order.begin(),
                                          _chop_display_order.end(), index ),
                             _chop_display_order.end() );
  for ( size_t & chop : _chop_display_order )
    if ( chop > index )
      --chop;
  if ( default_map )
    reset_combo_map();
  _chop_parameters.erase( _chop_parameters.begin() + index );
  if ( _chop_index == index + 1 ) {
    _chop_index = 0;
    _start = _main_start;
    _end = _main_end;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
    AudioSoundmaker::set_gain_db( _main_gain_db );
    AudioSoundmaker::set_tone( _main_tone );
    AudioSoundmaker::set_pan( _main_pan );
    AudioSoundmaker::set_stretch_mode( _main_stretch_mode );
    AudioSoundmaker::set_stretch_algorithm( _main_stretch_algorithm );
    AudioSoundmaker::adjust_stretch_percent(
      _main_stretch_percent - AudioSoundmaker::stretch_percent() );
    AudioSoundmaker::set_stretch_beats( _main_stretch_beats );
    AudioSoundmaker::set_attack_ms( _main_attack_ms );
    AudioSoundmaker::set_release_ms( _main_release_ms );
  } else if ( _chop_index > index + 1 )
    --_chop_index;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  return true;
}

void SamplerSoundmaker::set_chop_stretch( size_t index, StretchMode mode,
                                          StretchAlgorithm algorithm,
                                          int percent, int beats, bool set_mode,
                                          bool set_algorithm, bool set_percent,
                                          bool set_beats ) {
  if ( index >= _chop_parameters.size() )
    return;
  if ( set_mode || set_algorithm || set_percent || set_beats )
    _main_stretch_mode = StretchMode::Off;
  auto & params = _chop_parameters[index];
  if ( set_mode )
    params.stretch_mode = mode;
  if ( set_algorithm )
    params.stretch_algorithm = algorithm;
  if ( set_percent )
    params.stretch_percent = percent;
  if ( set_beats )
    params.stretch_beats = beats;
}
void SamplerSoundmaker::clear_chops() {
  if ( _chop_index ) {
    _start = _main_start;
    _end = _main_end;
    _loop_point = _main_loop_point;
    _loop_mode = _main_loop_mode;
    _reverse = _main_reverse;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
    AudioSoundmaker::set_gain_db( _main_gain_db );
    AudioSoundmaker::set_tone( _main_tone );
    AudioSoundmaker::set_pan( _main_pan );
    AudioSoundmaker::set_stretch_mode( _main_stretch_mode );
    AudioSoundmaker::set_stretch_algorithm( _main_stretch_algorithm );
    AudioSoundmaker::adjust_stretch_percent(
      _main_stretch_percent - AudioSoundmaker::stretch_percent() );
    AudioSoundmaker::set_stretch_beats( _main_stretch_beats );
  }
  _chops.clear();
  _chop_generations.clear();
  _chop_display_order.clear();
  _chop_parameters.clear();
  _combo_chops.fill( -1 );
  _chop_index = 0;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
}
bool SamplerSoundmaker::add_chops(
  const std::vector<std::pair<size_t, size_t>> & regions ) {
  if ( _chop_index || regions.empty() ||
       regions.size() > max_sampler_chops - _chops.size() )
    return false;
  for ( const auto & region : regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  const bool default_map = combo_map_is_default();
  _chops.insert( _chops.end(), regions.begin(), regions.end() );
  _chop_generations.insert( _chop_generations.end(), regions.size(), 1 );
  for ( size_t index = _chop_display_order.size(); index < _chops.size();
        ++index )
    _chop_display_order.push_back( index );
  if ( default_map )
    reset_combo_map();
  _chop_parameters.resize( _chops.size(),
                           { _main_pitch, _main_gated, _main_polyphonic,
                             _main_stretch_mode, _main_stretch_algorithm,
                             _main_stretch_percent, _main_stretch_beats,
                             _main_attack_ms, _main_release_ms, _main_gain_db,
                             _main_tone, _main_loop_point, _main_loop_mode } );
  sync_inherited_chop_settings();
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
    _main_loop_point = _loop_point;
    _main_loop_mode = _loop_mode;
    _main_reverse = _reverse;
    _main_pitch = AudioSoundmaker::pitch();
    _main_gain_db = AudioSoundmaker::gain_db();
    _main_tone = AudioSoundmaker::tone();
    _main_pan = AudioSoundmaker::pan();
    _main_gated = AudioSoundmaker::gated();
    _main_polyphonic = AudioSoundmaker::polyphonic();
    _main_stretch_mode = AudioSoundmaker::stretch_mode();
    _main_stretch_algorithm = AudioSoundmaker::stretch_algorithm();
    _main_stretch_percent = AudioSoundmaker::stretch_percent();
    _main_stretch_beats = AudioSoundmaker::stretch_beats();
    _main_attack_ms = AudioSoundmaker::attack_ms();
    _main_release_ms = AudioSoundmaker::release_ms();
  } else {
    _chops[_chop_index - 1] = { _start, _end };
    const auto overrides = _chop_parameters[_chop_index - 1].overrides;
    _chop_parameters[_chop_index - 1] = {
      AudioSoundmaker::pitch(),
      AudioSoundmaker::gated(),
      _chop_parameters[_chop_index - 1].polyphonic,
      AudioSoundmaker::stretch_mode(),
      AudioSoundmaker::stretch_algorithm(),
      AudioSoundmaker::stretch_percent(),
      AudioSoundmaker::stretch_beats(),
      AudioSoundmaker::attack_ms(),
      AudioSoundmaker::release_ms(),
      AudioSoundmaker::gain_db(),
      AudioSoundmaker::tone(),
      _loop_point,
      _loop_mode,
      _reverse,
      _chop_parameters[_chop_index - 1].pan };
    _chop_parameters[_chop_index - 1].overrides = overrides;
    sync_inherited_chop_settings();
  }
  _chop_index = next;
  if ( next == 0 ) {
    _start = _main_start;
    _end = _main_end;
    _loop_point = _main_loop_point;
    _loop_mode = _main_loop_mode;
    _reverse = _main_reverse;
    AudioSoundmaker::adjust_pitch( _main_pitch - AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gate( _main_gated );
    AudioSoundmaker::set_polyphonic( _main_polyphonic );
    AudioSoundmaker::set_stretch_mode( _main_stretch_mode );
    AudioSoundmaker::set_stretch_algorithm( _main_stretch_algorithm );
    AudioSoundmaker::adjust_stretch_percent(
      _main_stretch_percent - AudioSoundmaker::stretch_percent() );
    AudioSoundmaker::set_stretch_beats( _main_stretch_beats );
    AudioSoundmaker::set_attack_ms( _main_attack_ms );
    AudioSoundmaker::set_release_ms( _main_release_ms );
    AudioSoundmaker::set_gain_db( _main_gain_db );
    AudioSoundmaker::set_tone( _main_tone );
    AudioSoundmaker::set_pan( _main_pan );
  } else {
    _start = _chops[next - 1].first;
    _end = _chops[next - 1].second;
    _loop_point = _chop_parameters[next - 1].loop_point;
    _loop_mode = _chop_parameters[next - 1].loop_mode;
    _reverse = _chop_parameters[next - 1].reverse;
    AudioSoundmaker::adjust_pitch( _chop_parameters[next - 1].pitch -
                                   AudioSoundmaker::pitch() );
    AudioSoundmaker::set_gain_db( _chop_parameters[next - 1].gain_db );
    AudioSoundmaker::set_tone( _chop_parameters[next - 1].tone );
    AudioSoundmaker::set_pan( _chop_parameters[next - 1].pan );
    AudioSoundmaker::set_gate( _chop_parameters[next - 1].gated );
    AudioSoundmaker::set_polyphonic(
      _main_polyphonic && ( _chop_parameters[next - 1].has_override(
                              SoundState::ChopParameters::PolyphonicOverride )
                              ? _chop_parameters[next - 1].polyphonic
                              : _main_polyphonic ) );
    AudioSoundmaker::set_stretch_mode(
      _chop_parameters[next - 1].stretch_mode );
    AudioSoundmaker::set_stretch_algorithm(
      _chop_parameters[next - 1].stretch_algorithm );
    AudioSoundmaker::adjust_stretch_percent(
      _chop_parameters[next - 1].stretch_percent -
      AudioSoundmaker::stretch_percent() );
    AudioSoundmaker::set_stretch_beats(
      _chop_parameters[next - 1].stretch_beats );
    AudioSoundmaker::set_attack_ms( _chop_parameters[next - 1].attack_ms );
    AudioSoundmaker::set_release_ms( _chop_parameters[next - 1].release_ms );
  }
}
