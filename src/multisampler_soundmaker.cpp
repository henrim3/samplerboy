#include "multisampler_soundmaker.h"
#include <algorithm>

bool MultiSamplerSoundmaker::add_pad( std::vector<float> samples,
                                      int sample_rate, std::string name ) {
  if ( _pads.size() >= 64 || samples.empty() || samples.size() % 2 ||
       sample_rate < 1 )
    return false;
  Pad entry;
  entry.sound.set_samples( std::move( samples ) );
  entry.sound.set_sample_rate( sample_rate );
  entry.sound.set_gate( _gated );
  entry.name = std::move( name );
  _pads.push_back( std::move( entry ) );
  _gate_ticks.resize( _pads.size() );
  return true;
}

bool MultiSamplerSoundmaker::duplicate_pad( size_t row ) {
  if ( row >= _pads.size() || _pads.size() >= 64 )
    return false;
  Pad copy = _pads[row];
  copy.sound.stop();
  copy.name += " copy";
  _pads.push_back( std::move( copy ) );
  _gate_ticks.push_back( 0 );
  _active_pad = _pads.size() - 1;
  return true;
}

bool MultiSamplerSoundmaker::delete_pad( size_t row ) {
  if ( row >= _pads.size() || _pads.size() <= 1 )
    return false;
  auto state = AudioSoundmaker::state();
  for ( auto & sequence : state.sequences ) {
    for ( size_t target = row; target + 1 < _pads.size(); ++target )
      sequence[target] = sequence[target + 1];
    sequence[_pads.size() - 1] = {};
  }
  state.events = state.sequences[state.active_sequence];
  stop();
  if ( !AudioSoundmaker::apply_state( state ) )
    return false;
  _pads.erase( _pads.begin() + static_cast<std::ptrdiff_t>( row ) );
  _gate_ticks.erase( _gate_ticks.begin() + static_cast<std::ptrdiff_t>( row ) );
  if ( _active_pad > row )
    --_active_pad;
  else if ( _active_pad == row )
    _active_pad = std::min( row, _pads.size() - 1 );
  return true;
}

void MultiSamplerSoundmaker::set_polyphonic( bool polyphonic ) {
  AudioSoundmaker::set_polyphonic( polyphonic );
}

std::pair<size_t, size_t>
MultiSamplerSoundmaker::sequence_range( size_t row ) const {
  const auto * entry = pad( row );
  return entry ? std::make_pair( entry->sound.start(), entry->sound.end() )
               : std::make_pair( size_t( 0 ), size_t( 0 ) );
}

void MultiSamplerSoundmaker::audition( size_t row, bool gated, bool one_shot ) {
  auto * entry = pad( row );
  if ( !entry )
    return;
  for ( size_t other = 0; other < _pads.size(); ++other )
    if ( other != row )
      _pads[other].sound.stop_audition();
  if ( !gated && !one_shot && entry->sound.sample_playing() )
    entry->sound.stop_audition();
  else {
    entry->sound.set_gate( gated );
    entry->sound.press();
  }
}

void MultiSamplerSoundmaker::stop_audition() {
  for ( auto & entry : _pads )
    entry.sound.stop_audition();
}

void MultiSamplerSoundmaker::release() {
  AudioSoundmaker::release();
  for ( auto & entry : _pads )
    entry.sound.release();
}

void MultiSamplerSoundmaker::render( float * output, size_t count,
                                     int output_rate ) {
  std::fill_n( output, count * 2, 0.0f );
  if ( output_rate <= 0 )
    output_rate = _sample_rate;
  for ( auto & entry : _pads )
    entry.sound.set_tempo( _tempo );
  float sample[2];
  for ( size_t i = 0; i < count; ++i ) {
    render_metronome( output + 2 * i, output_rate );
    if ( _transport && ( _phase == 0 || _trigger_step ) ) {
      _trigger_step = false;
      for ( size_t row = 0; row < _pads.size(); ++row ) {
        if ( _gate_ticks[row] && --_gate_ticks[row] == 0 )
          _pads[row].sound.release();
        if ( event_length( row, _sequence_step ) ) {
          const size_t length = event_length( row, _sequence_step );
          if ( !polyphonic() )
            for ( size_t other = 0; other < _pads.size(); ++other )
              if ( other != row )
                _pads[other].sound.stop_audition();
          _pads[row].sound.set_gate( _gated );
          _pads[row].sound.press();
          _gate_ticks[row] = _gated ? length : 0;
        }
      }
    }
    for ( auto & entry : _pads ) {
      entry.sound.render( sample, 1, output_rate );
      output[2 * i] += sample[0];
      output[2 * i + 1] += sample[1];
    }
    if ( _transport ) {
      _phase += static_cast<unsigned long long>( _tempo ) * ticks_per_beat;
      const auto beat = static_cast<unsigned long long>( output_rate ) * 60;
      if ( _phase >= beat ) {
        _phase -= beat;
        _sequence_step =
          ( _sequence_step + 1 ) %
          ( static_cast<size_t>( _sequence_bars ) * ticks_per_bar );
        if ( _sequence_step == 0 && _gated ) {
          for ( auto & entry : _pads )
            entry.sound.release();
          std::fill( _gate_ticks.begin(), _gate_ticks.end(), 0 );
        }
        _trigger_step = true;
      }
    }
  }
}

void MultiSamplerSoundmaker::toggle_transport() {
  const bool was_playing = _transport;
  AudioSoundmaker::toggle_transport();
  if ( was_playing )
    for ( auto & entry : _pads )
      entry.sound.stop();
}

void MultiSamplerSoundmaker::stop() {
  AudioSoundmaker::stop();
  std::fill( _gate_ticks.begin(), _gate_ticks.end(), 0 );
  for ( auto & entry : _pads )
    entry.sound.stop();
}

bool MultiSamplerSoundmaker::sample_playing() const {
  for ( const auto & entry : _pads )
    if ( entry.sound.sample_playing() )
      return true;
  return false;
}

size_t MultiSamplerSoundmaker::play_position() const {
  const auto * entry = pad( _active_pad );
  return entry ? entry->sound.play_position() : 0;
}

bool MultiSamplerSoundmaker::select_pad( int delta ) {
  if ( _pads.empty() || !delta )
    return false;
  const size_t previous = _active_pad;
  const auto count = static_cast<long long>( _pads.size() );
  _active_pad = static_cast<size_t>(
    ( static_cast<long long>( _active_pad ) + delta % count + count ) % count );
  return previous != _active_pad;
}

bool MultiSamplerSoundmaker::swap_pads( size_t first, size_t second ) {
  if ( first >= _pads.size() || second >= _pads.size() || first == second )
    return false;
  std::swap( _pads[first], _pads[second] );
  for ( auto & sequence : _sequences )
    std::swap( sequence[first], sequence[second] );
  std::swap( _gate_ticks[first], _gate_ticks[second] );
  if ( _active_pad == first )
    _active_pad = second;
  else if ( _active_pad == second )
    _active_pad = first;
  return true;
}

MultiSamplerSoundmaker::Pad * MultiSamplerSoundmaker::pad( size_t row ) {
  return row < _pads.size() ? &_pads[row] : nullptr;
}

const MultiSamplerSoundmaker::Pad *
MultiSamplerSoundmaker::pad( size_t row ) const {
  return row < _pads.size() ? &_pads[row] : nullptr;
}
