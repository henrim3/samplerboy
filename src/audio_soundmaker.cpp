#include "audio_soundmaker.h"
#include <algorithm>
#include <cmath>
#include <utility>

SoundState AudioSoundmaker::state() const {
  SoundState result;
  result.start = _start;
  result.end = _end;
  result.pitch = _pitch;
  result.tempo = _tempo;
  result.sequence_bars = _sequence_bars;
  result.gated = _gated;
  result.polyphonic = _polyphonic;
  result.events = _sequences[_active_sequence];
  result.sequences = _sequences;
  result.active_sequence = _active_sequence;
  result.cherry_regions = _cherry_regions;
  return result;
}
bool AudioSoundmaker::apply_state( const SoundState & state ) {
  if ( state.start > state.end || state.end > frames() || state.pitch < -24 ||
       state.pitch > 24 || state.tempo < 40 || state.tempo > 240 ||
       state.sequence_bars < 1 || state.sequence_bars > 128 )
    return false;
  if ( state.cherry_regions.size() > 4096 )
    return false;
  for ( const auto & region : state.cherry_regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  const size_t rows =
    state.chops.empty() ? sequence_rows() : state.chops.size();
  if ( rows > 64 )
    return false;
  const auto & sequences = state.sequences.empty()
                             ? std::vector<SequenceEvents>{ state.events }
                             : state.sequences;
  if ( sequences.size() > 64 || state.active_sequence >= sequences.size() )
    return false;
  if ( !state.sequences.empty() &&
       state.events != sequences[state.active_sequence] )
    return false;
  for ( const auto & sequence : sequences )
    for ( size_t row = 0; row < sequence.size(); ++row ) {
      size_t end = 0;
      if ( sequence[row].size() > sequence_length )
        return false;
      for ( size_t col = 0; col < sequence[row].size(); ++col ) {
        size_t length = sequence[row][col];
        if ( length &&
             ( row >= rows || col < end || length > sequence_length - col ) )
          return false;
        if ( length )
          end = col + length;
      }
    }
  _start = state.start;
  _end = state.end;
  _pitch = 0;
  AudioSoundmaker::adjust_pitch( state.pitch );
  _tempo = state.tempo;
  _sequence_bars = state.sequence_bars;
  _gated = state.gated;
  _polyphonic = state.polyphonic;
  _sequences = sequences;
  _active_sequence = state.active_sequence;
  _cherry_regions = state.cherry_regions;
  _transport = _playing = _trigger_step = false;
  _event_ticks = _phase = _sequence_step = 0;
  clear_voices();
  return true;
}

void AudioSoundmaker::set_samples( std::vector<float> samples ) {
  _samples = std::make_shared<std::vector<float>>( std::move( samples ) );
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _cherry_regions.clear();
  _transport = false;
  _phase = 0;
  _trigger_step = false;
  _sequence_step = 0;
  _event_ticks = 0;
  _start = 0;
  _end = frames();
  _position = 0;
  _playing = false;
  _pitch = 0;
  _polyphonic = false;
  clear_voices();
  _pitch_rate = 1;
  _playback_rate = 1;
}
void AudioSoundmaker::share_samples( const AudioSoundmaker & other ) {
  _samples = other._samples;
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _cherry_regions.clear();
  _transport = false;
  _phase = 0;
  _trigger_step = false;
  _sequence_step = 0;
  _event_ticks = 0;
  _start = 0;
  _end = frames();
  _position = 0;
  _playing = false;
  _pitch = 0;
  _polyphonic = false;
  clear_voices();
  _pitch_rate = 1;
  _playback_rate = 1;
}
void AudioSoundmaker::adjust_pitch( int semitones ) {
  _pitch = std::clamp( _pitch + semitones, -24, 24 );
  _pitch_rate = std::pow( 2.0, _pitch / 12.0 );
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
void AudioSoundmaker::press( bool preview_end ) {
  if ( _polyphonic )
    preserve_voice();
  else
    clear_voices();
  _playback_rate = 1;
  _event_ticks = 0;
  _position =
    preview_end
      ? _end - std::min( _end - _start, static_cast<size_t>( _sample_rate ) )
      : _start;
  _play_end = _end;
  _playing = _start < _end;
}
void AudioSoundmaker::seek( size_t frame ) {
  clear_voices();
  _playback_rate = 1;
  _position = std::min( frame, frames() );
  _play_end = frames();
  _playing = false;
}
void AudioSoundmaker::preview( size_t start, size_t end ) {
  clear_voices();
  _playback_rate = 1;
  _position = std::min( start, frames() );
  _play_end = std::min( end, frames() );
  _playing = _position < _play_end;
}
void AudioSoundmaker::audition( size_t row, bool gated ) {
  const auto range = sequence_range( row );
  if ( range.first >= range.second || range.second > frames() )
    return;
  if ( !gated && range.first == _audition_start &&
       range.second == _audition_end && _playing && _position >= range.first &&
       _position < range.second ) {
    _playing = false;
    clear_voices();
    return;
  }
  _audition_start = range.first;
  _audition_end = range.second;
  if ( polyphonic_for_row( row ) )
    preserve_voice();
  else
    clear_voices();
  _playback_rate = 1;
  _event_ticks = 0;
  _position = range.first;
  _play_end = range.second;
  _playing = true;
}
void AudioSoundmaker::scrub( size_t start, size_t end, double rate ) {
  preview( start, end );
  _playback_rate = std::max( 0.25, rate );
}
void AudioSoundmaker::toggle_preview() {
  if ( _playing ) {
    _playing = false;
    clear_voices();
  } else if ( _position < frames() ) {
    if ( _play_end > frames() )
      _play_end = frames();
    _playing = true;
  }
}
void AudioSoundmaker::toggle_playback( bool preview_end ) {
  if ( _playing ) {
    _playing = false;
    clear_voices();
  } else
    press( preview_end );
}
void AudioSoundmaker::release() {
  if ( _gated ) {
    _playing = false;
    clear_voices();
  }
}

void AudioSoundmaker::preserve_voice() {
  if ( !_playing )
    return;
  auto voice =
    std::find_if( _voices.begin(), _voices.end(),
                  []( const Voice & item ) { return !item.playing; } );
  if ( voice == _voices.end() )
    voice = _voices.begin();
  *voice = { _position, _pitch_rate,  _playback_rate,
             _play_end, _event_ticks, true };
}

void AudioSoundmaker::clear_voices() {
  for ( auto & voice : _voices )
    voice.playing = false;
}
std::pair<size_t, size_t> AudioSoundmaker::sequence_range( size_t ) const {
  return { _start, _end };
}
void AudioSoundmaker::toggle_transport() {
  _transport = !_transport;
  _sequence_step = 0;
  _phase = 0;
  _trigger_step = false;
  _event_ticks = 0;
  if ( !_transport ) {
    _playing = false;
    clear_voices();
  }
}
void AudioSoundmaker::sync_transport( const AudioSoundmaker & other ) {
  _tempo = other._tempo;
  _sequence_bars = other._sequence_bars;
  _transport = other._transport;
  _sequence_step = other._sequence_step;
  _phase = other._phase;
  _trigger_step = other._trigger_step;
  _event_ticks = 0;
  _playing = false;
  clear_voices();
}
bool AudioSoundmaker::remove_event( size_t row, size_t step ) {
  if ( row >= sequence_rows() || step >= sequence_length )
    return false;
  auto & steps = _sequences[_active_sequence];
  for ( size_t i = 0; i <= step && i < steps[row].size(); ++i )
    if ( steps[row][i] && step < i + steps[row][i] ) {
      steps[row][i] = 0;
      return true;
    }
  return false;
}
bool AudioSoundmaker::place_event( size_t row, size_t step ) {
  if ( row >= sequence_rows() || step >= sequence_length )
    return false;
  if ( remove_event( row, step ) )
    return false;
  auto & steps = _sequences[_active_sequence];
  steps[row].resize( std::max( steps[row].size(), step + 1 ) );
  steps[row][step] = 1;
  return true;
}
bool AudioSoundmaker::move_event( size_t row, size_t step,
                                  size_t destination ) {
  if ( row >= sequence_rows() || destination >= sequence_rows() ||
       step >= sequence_length || !event_length( row, step ) )
    return false;
  if ( row == destination )
    return true;
  const size_t length = event_length( row, step );
  const size_t end = step + length;
  for ( size_t i = 0; i < end; ++i )
    if ( event_length( destination, i ) &&
         i + event_length( destination, i ) > step )
      return false;
  auto & steps = _sequences[_active_sequence];
  steps[destination].resize( std::max( steps[destination].size(), step + 1 ) );
  steps[destination][step] = static_cast<std::uint16_t>( length );
  steps[row][step] = 0;
  return true;
}
void AudioSoundmaker::resize_event( size_t row, size_t step, size_t length ) {
  if ( row >= sequence_rows() || step >= sequence_length ||
       !event_length( row, step ) )
    return;
  auto & steps = _sequences[_active_sequence];
  steps[row].resize( std::max( steps[row].size(), step + 1 ) );
  size_t end =
    std::min( sequence_length, step + std::min( length, sequence_length ) );
  for ( size_t i = step + 1; i < end && i < steps[row].size(); ++i )
    if ( steps[row][i] ) {
      end = i;
      break;
    }
  steps[row][step] =
    static_cast<std::uint16_t>( std::max<size_t>( 1, end - step ) );
}
bool AudioSoundmaker::create_sequence() {
  if ( _sequences.size() >= 64 )
    return false;
  _sequences.emplace_back();
  _active_sequence = _sequences.size() - 1;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::delete_sequence() {
  if ( _sequences.size() < 2 )
    return false;
  _sequences.erase( _sequences.begin() +
                    static_cast<std::ptrdiff_t>( _active_sequence ) );
  if ( _active_sequence >= _sequences.size() )
    _active_sequence = _sequences.size() - 1;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::change_sequence( int delta ) {
  if ( _sequences.size() < 2 || !delta )
    return false;
  const size_t count = _sequences.size();
  _active_sequence =
    static_cast<size_t>( ( static_cast<long long>( _active_sequence ) +
                           delta % static_cast<long long>( count ) +
                           static_cast<long long>( count ) ) %
                         static_cast<long long>( count ) );
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
void AudioSoundmaker::adjust_tempo( int delta ) {
  _tempo = std::clamp( _tempo + delta, 40, 240 );
}
void AudioSoundmaker::adjust_sequence_bars( int delta ) {
  _sequence_bars = static_cast<int>( std::clamp(
    static_cast<long long>( _sequence_bars ) + delta, 1LL, 128LL ) );
  if ( _sequence_step >=
       static_cast<size_t>( _sequence_bars ) * ticks_per_bar ) {
    _sequence_step = 0;
    _phase = 0;
    _trigger_step = false;
    if ( _event_ticks )
      _playing = false;
    _event_ticks = 0;
  }
}
void AudioSoundmaker::render( float * output, size_t count, int output_rate ) {
  if ( output_rate <= 0 )
    output_rate = _sample_rate;
  std::fill_n( output, count * 2, 0.0f );
  for ( size_t i = 0; i < count; ++i ) {
    if ( _transport && ( _phase == 0 || _trigger_step ) ) {
      _trigger_step = false;
      if ( _event_ticks && --_event_ticks == 0 )
        _playing = false;
      for ( auto & voice : _voices )
        if ( voice.playing && voice.gate_ticks && --voice.gate_ticks == 0 )
          voice.playing = false;
      for ( size_t row = 0; row < sequence_rows(); ++row ) {
        if ( event_length( row, _sequence_step ) ) {
          if ( polyphonic_for_row( row ) )
            preserve_voice();
          else
            clear_voices();
          const auto range = sequence_range( row );
          _position = range.first;
          _play_end = range.second;
          _playing = _position < _play_end;
          _event_ticks = _gated ? event_length( row, _sequence_step ) : 0;
        }
      }
    }
    auto render_voice = [&]( double & position, size_t end, double pitch_rate,
                             double playback_rate ) {
      if ( position >= end || position >= frames() )
        return false;
      const size_t frame = static_cast<size_t>( position );
      const size_t next = std::min( frame + 1, std::min( end, frames() ) - 1 );
      const float fraction = static_cast<float>( position - frame );
      for ( size_t channel = 0; channel < 2; ++channel )
        output[2 * i + channel] +=
          ( *_samples )[2 * frame + channel] * ( 1 - fraction ) +
          ( *_samples )[2 * next + channel] * fraction;
      position += pitch_rate * playback_rate * _sample_rate / output_rate;
      return position < end && position < frames();
    };
    if ( _playing ) {
      _playing =
        render_voice( _position, _play_end, _pitch_rate, _playback_rate );
    }
    for ( auto & voice : _voices )
      if ( voice.playing )
        voice.playing = render_voice( voice.position, voice.end,
                                      voice.pitch_rate, voice.playback_rate );
    if ( _transport ) {
      _phase += static_cast<unsigned long long>( _tempo ) * ticks_per_beat;
      const auto beat = static_cast<unsigned long long>( output_rate ) * 60;
      if ( _phase >= beat ) {
        _phase -= beat;
        _sequence_step =
          ( _sequence_step + 1 ) %
          ( static_cast<size_t>( _sequence_bars ) * ticks_per_bar );
        if ( _sequence_step == 0 && _event_ticks ) {
          _playing = false;
          _event_ticks = 0;
        }
        _trigger_step = true;
      }
    }
  }
}
