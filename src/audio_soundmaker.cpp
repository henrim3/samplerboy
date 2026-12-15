#include "audio_soundmaker.h"
#include "time_stretch.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <set>
#include <utility>

static std::atomic<std::uint64_t> next_sample_generation{ 2 };

static std::uint64_t new_sample_generation() {
  return next_sample_generation.fetch_add( 1, std::memory_order_relaxed );
}

static double tone_filter_alpha( int tone, int rate ) {
  if ( !tone )
    return 1.0;
  const double amount = std::abs( tone ) / 100.0;
  const double cutoff = tone < 0 ? 20000.0 * std::pow( 80.0 / 20000.0, amount )
                                 : 20.0 * std::pow( 8000.0 / 20.0, amount );
  const double pole = std::exp( -6.283185307179586 * cutoff / rate );
  return tone < 0 ? 1.0 - pole : pole;
}

std::vector<SampleRegion> AudioSoundmaker::new_cherry_regions() const {
  std::set<SampleRegion> seen( _cherry_output_regions.begin(),
                               _cherry_output_regions.end() );
  std::vector<SampleRegion> result;
  for ( const auto & region : _cherry_regions )
    if ( seen.insert( region ).second )
      result.push_back( region );
  return result;
}

SoundState AudioSoundmaker::state() const {
  SoundState result;
  result.start = _start;
  result.end = _end;
  result.loop_point = _loop_point;
  result.loop_mode = _loop_mode;
  result.reverse = _reverse;
  result.pitch = _pitch;
  result.gain_db = _gain_db;
  result.tone = _tone;
  result.pan = _pan;
  result.tempo = _tempo;
  result.sequence_bars = _sequence_bars;
  result.gated = _gated;
  result.polyphonic = _polyphonic;
  result.stretch_mode = _stretch_mode;
  result.stretch_algorithm = _stretch_algorithm;
  result.stretch_percent = _stretch_percent;
  result.stretch_beats = _stretch_beats;
  result.attack_ms = _attack_ms;
  result.release_ms = _release_ms;
  result.sample_rate_reduction = _sample_rate_reduction;
  result.events = _sequences[_active_sequence];
  result.sequences = _sequences;
  result.active_sequence = _active_sequence;
  result.cherry_regions = _cherry_regions;
  result.cherry_output_regions = _cherry_output_regions;
  return result;
}
bool AudioSoundmaker::apply_state( const SoundState & state ) {
  if ( state.start > state.end || state.end > frames() ||
       static_cast<int>( state.loop_mode ) < 0 ||
       static_cast<int>( state.loop_mode ) > 2 || state.pitch < -24 ||
       state.pitch > 24 || state.gain_db < -60 || state.gain_db > 12 ||
       state.tone < -100 || state.tone > 100 || state.pan < -100 ||
       state.pan > 100 || state.tempo < 40 || state.tempo > 240 ||
       state.sequence_bars < 1 || state.sequence_bars > 128 ||
       static_cast<int>( state.stretch_mode ) < 0 ||
       static_cast<int>( state.stretch_mode ) > 2 ||
       static_cast<int>( state.stretch_algorithm ) < 0 ||
       static_cast<int>( state.stretch_algorithm ) > 2 ||
       state.stretch_percent < 25 || state.stretch_percent > 400 ||
       state.stretch_beats < 1 || state.stretch_beats > 16 ||
       state.attack_ms < 0 || state.attack_ms > 5000 || state.release_ms < 0 ||
       state.release_ms > 5000 ||
       ( state.sample_rate_reduction != 0 &&
         state.sample_rate_reduction != 24000 &&
         state.sample_rate_reduction != 12000 &&
         state.sample_rate_reduction != 8000 &&
         state.sample_rate_reduction != 6000 &&
         state.sample_rate_reduction != 4000 &&
         state.sample_rate_reduction != 2000 ) )
    return false;
  if ( state.cherry_regions.size() > 4096 ||
       state.cherry_output_regions.size() > 4096 )
    return false;
  for ( const auto & region : state.cherry_regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  for ( const auto & region : state.cherry_output_regions )
    if ( region.first >= region.second || region.second > frames() )
      return false;
  const size_t rows =
    state.chops.empty() ? sequence_rows() : state.chops.size();
  if ( rows > max_sequence_rows )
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
  _loop_point =
    std::clamp( state.loop_point, state.start,
                state.end > state.start ? state.end - 1 : state.end );
  _loop_mode = state.loop_mode;
  _reverse = state.reverse;
  _pitch = 0;
  _stretch_mode = StretchMode::Off;
  _stretch_percent = 100;
  _stretch_beats = 1;
  AudioSoundmaker::adjust_pitch( state.pitch );
  _tempo = state.tempo;
  _gain_db = state.gain_db;
  _tone = state.tone;
  _pan = state.pan;
  _sequence_bars = state.sequence_bars;
  _gated = state.gated;
  _polyphonic = state.polyphonic;
  _stretch_mode = state.stretch_mode;
  _stretch_algorithm = state.stretch_algorithm;
  _stretch_percent = state.stretch_percent;
  _stretch_beats = state.stretch_beats;
  _attack_ms = state.attack_ms;
  _release_ms = state.release_ms;
  _sample_rate_reduction = state.sample_rate_reduction;
  _sequences = sequences;
  _active_sequence = state.active_sequence;
  _cherry_regions = state.cherry_regions;
  _cherry_output_regions = state.cherry_output_regions;
  _transport = _playing = _trigger_step = false;
  _event_ticks = _phase = _sequence_step = 0;
  _count_in_remaining = 0;
  clear_voices();
  return true;
}

void AudioSoundmaker::set_samples( std::vector<float> samples ) {
  _samples = std::make_shared<std::vector<float>>( std::move( samples ) );
  _sample_generation = new_sample_generation();
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _cherry_regions.clear();
  _cherry_output_regions.clear();
  _transport = false;
  _count_in_remaining = 0;
  _phase = 0;
  _trigger_step = false;
  _sequence_step = 0;
  _event_ticks = 0;
  _start = 0;
  _end = frames();
  _loop_point = 0;
  _loop_mode = LoopMode::Off;
  _position = 0;
  _playing = false;
  _pitch = 0;
  _gain_db = 0;
  _tone = 0;
  _pitch_min = -24;
  _pitch_max = 24;
  _sample_rate_reduction = 0;
  _stretch_mode = StretchMode::Off;
  _stretch_algorithm = StretchAlgorithm::Varispeed;
  _stretch_percent = 100;
  _stretch_beats = 1;
  _polyphonic = true;
  clear_voices();
  _pitch_rate = 1;
  _playback_rate = 1;
}
void AudioSoundmaker::share_samples( const AudioSoundmaker & other ) {
  _samples = other._samples;
  _sample_generation = new_sample_generation();
  _sequences = { SequenceEvents{} };
  _active_sequence = 0;
  _cherry_regions.clear();
  _cherry_output_regions.clear();
  _transport = false;
  _count_in_remaining = 0;
  _phase = 0;
  _trigger_step = false;
  _sequence_step = 0;
  _event_ticks = 0;
  _start = 0;
  _end = frames();
  _loop_point = 0;
  _loop_mode = LoopMode::Off;
  _position = 0;
  _playing = false;
  _pitch = 0;
  _gain_db = 0;
  _tone = 0;
  _pitch_min = -24;
  _pitch_max = 24;
  _sample_rate_reduction = 0;
  _stretch_mode = StretchMode::Off;
  _stretch_algorithm = StretchAlgorithm::Varispeed;
  _stretch_percent = 100;
  _stretch_beats = 1;
  _polyphonic = true;
  clear_voices();
  _pitch_rate = 1;
  _playback_rate = 1;
}
void AudioSoundmaker::adjust_pitch( int semitones ) {
  _pitch = std::clamp( _pitch + semitones, _pitch_min, _pitch_max );
  _pitch_rate = std::pow( 2.0, _pitch / 12.0 );
}
void AudioSoundmaker::set_pitch_offset( int semitones ) {
  _pitch_min = -36;
  _pitch_max = 59;
  _pitch = std::clamp( semitones, _pitch_min, _pitch_max );
  _pitch_rate = std::pow( 2.0, _pitch / 12.0 );
}
void AudioSoundmaker::set_stretch_mode( StretchMode mode ) {
  _stretch_mode = mode;
}
void AudioSoundmaker::set_stretch_algorithm( StretchAlgorithm algorithm ) {
  _stretch_algorithm = algorithm;
}
void AudioSoundmaker::adjust_stretch_percent( int delta ) {
  _stretch_percent = std::clamp( _stretch_percent + delta, 25, 400 );
}
void AudioSoundmaker::set_stretch_beats( int beats ) {
  _stretch_beats = std::clamp( beats, 1, 16 );
}
double AudioSoundmaker::stretch_rate( size_t start, size_t end ) const {
  const auto mode = stretch_mode();
  if ( mode == StretchMode::Off || start >= end )
    return 1.0;
  if ( mode == StretchMode::Percent )
    return 100.0 / stretch_percent() / _pitch_rate;
  const double target_frames = static_cast<double>( _sample_rate ) * 60.0 *
                               stretch_beats() / std::max( 1, _tempo );
  return static_cast<double>( end - start ) / target_frames / _pitch_rate;
}
void AudioSoundmaker::adjust_start( int delta ) {
  if ( delta < 0 )
    _start -= std::min(
      _start, static_cast<size_t>( -static_cast<long long>( delta ) ) );
  else
    _start += std::min( _end - _start, static_cast<size_t>( delta ) );
  _loop_point =
    std::clamp( _loop_point, _start, _end > _start ? _end - 1 : _end );
}
void AudioSoundmaker::adjust_end( int delta ) {
  if ( delta < 0 )
    _end -= std::min( _end - _start,
                      static_cast<size_t>( -static_cast<long long>( delta ) ) );
  else
    _end += std::min( frames() - _end, static_cast<size_t>( delta ) );
  _loop_point =
    std::clamp( _loop_point, _start, _end > _start ? _end - 1 : _end );
}
void AudioSoundmaker::adjust_loop_point( int delta ) {
  if ( _end <= _start )
    return;
  if ( delta < 0 )
    _loop_point -=
      std::min( _loop_point - _start,
                static_cast<size_t>( -static_cast<long long>( delta ) ) );
  else
    _loop_point +=
      std::min( _end - _loop_point - 1, static_cast<size_t>( delta ) );
}
void AudioSoundmaker::press( bool preview_end ) {
  if ( _polyphonic )
    preserve_voice();
  else
    fade_out();
  _playback_rate = stretch_rate( _start, _end );
  _play_start = _start;
  _elapsed = 0;
  _play_pitch_rate = _pitch_rate;
  _stretch_state = {};
  _stretch_state.current_start = _start;
  _release_active = false;
  _release_elapsed = 0;
  _event_release_active = false;
  _event_release_elapsed = 0;
  _play_stretch_algorithm = stretch_algorithm();
  _play_stretch_mode = stretch_mode();
  _play_attack_ms = attack_ms();
  _play_release_ms = release_ms();
  _play_gain = std::pow( 10.0, gain_db() / 20.0 );
  _play_pan = pan();
  _play_tone = tone();
  _play_filter_alpha = tone_filter_alpha( _play_tone, _sample_rate );
  _filter_x = _filter_y = {};
  _event_ticks = 0;
  _play_end = _end;
  _play_loop_point = loop_point();
  _play_loop_mode = loop_mode();
  _play_reverse = reverse();
  _position =
    _play_reverse && _start < _end ? _end - 1
    : preview_end
      ? _end - std::min( _end - _start, static_cast<size_t>( _sample_rate ) )
      : _start;
  _playing = _start < _end;
}
void AudioSoundmaker::seek( size_t frame ) {
  clear_voices();
  _playback_rate = 1;
  _position = std::min( frame, frames() );
  _play_end = frames();
  _play_loop_mode = LoopMode::Off;
  _playing = false;
}
void AudioSoundmaker::preview( size_t start, size_t end ) {
  clear_voices();
  _playback_rate = 1;
  _play_start = start;
  _elapsed = 0;
  _play_pitch_rate = _pitch_rate;
  _play_stretch_mode = StretchMode::Off;
  _play_stretch_algorithm = StretchAlgorithm::Varispeed;
  _play_attack_ms = attack_ms();
  _play_release_ms = release_ms();
  _play_gain = std::pow( 10.0, gain_db() / 20.0 );
  _play_pan = pan();
  _play_tone = tone();
  _play_filter_alpha = tone_filter_alpha( _play_tone, _sample_rate );
  _filter_x = _filter_y = {};
  _position = std::min( start, frames() );
  _play_end = std::min( end, frames() );
  _play_loop_mode = LoopMode::Off;
  _playing = _position < _play_end;
}
void AudioSoundmaker::audition( size_t row, bool gated, bool one_shot ) {
  const auto range = sequence_range( row );
  if ( range.first >= range.second || range.second > frames() )
    return;
  if ( !gated && !one_shot && range.first == _audition_start &&
       range.second == _audition_end && _playing && _position >= range.first &&
       _position < range.second ) {
    _playing = false;
    clear_voices();
    return;
  }
  _audition_start = range.first;
  _audition_end = range.second;
  fade_out();
  _playback_rate = stretch_rate_for_row( row, range.first, range.second );
  _play_pitch_rate = pitch_rate_for_row( row );
  _play_start = range.first;
  _elapsed = 0;
  _stretch_state = {};
  _stretch_state.current_start = range.first;
  _release_active = false;
  _release_elapsed = 0;
  _event_release_active = false;
  _event_release_elapsed = 0;
  _play_stretch_algorithm = stretch_algorithm_for_row( row );
  _play_stretch_mode = stretch_mode_for_row( row );
  _play_attack_ms = attack_ms_for_row( row );
  _play_release_ms = release_ms_for_row( row );
  _play_gain = std::pow( 10.0, gain_db_for_playback( row ) / 20.0 );
  _play_pan = pan_for_row( row );
  _play_tone = tone_for_playback( row );
  _play_filter_alpha = tone_filter_alpha( _play_tone, _sample_rate );
  _filter_x = _filter_y = {};
  _event_ticks = 0;
  _position = reverse_for_row( row ) ? range.second - 1 : range.first;
  _play_end = range.second;
  _play_loop_point = loop_point_for_row( row );
  _play_loop_mode = loop_mode_for_row( row );
  _play_reverse = reverse_for_row( row );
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
    if ( _play_release_ms > 0 && _playing ) {
      _release_active = true;
      _release_elapsed = 0;
      return;
    }
    _playing = false;
    clear_voices();
  }
}

void AudioSoundmaker::preserve_voice( bool allow_more_voices ) {
  if ( !_playing )
    return;
  const auto voice_limit = allow_more_voices ? _voices.size() : size_t( 7 );
  auto voice =
    std::find_if( _voices.begin(), _voices.begin() + voice_limit,
                  []( const Voice & item ) { return !item.playing; } );
  if ( voice == _voices.begin() + voice_limit )
    voice = _voices.begin();
  _voice_count = std::max( _voice_count,
                           static_cast<size_t>( voice - _voices.begin() ) + 1 );
  *voice = { _position,
             _play_pitch_rate,
             _playback_rate,
             _elapsed,
             _stretch_state,
             _play_start,
             _play_end,
             _event_ticks,
             _play_stretch_algorithm,
             _play_stretch_mode,
             _play_attack_ms,
             _play_release_ms,
             _play_gain,
             _play_tone,
             _play_filter_alpha,
             _filter_x,
             _filter_y,
             _event_release_elapsed,
             _event_release_active,
             true };
  voice->loop_mode = _play_loop_mode;
  voice->loop_point = _play_loop_point;
  voice->reverse = _play_reverse;
  voice->pan = _play_pan;
}

void AudioSoundmaker::fade_out() {
  preserve_voice( true );
  _playing = false;
  constexpr int fade_ms = 5;
  for ( size_t i = 0; i < _voice_count; ++i ) {
    auto & voice = _voices[i];
    if ( voice.playing ) {
      voice.release_ms = std::max( voice.release_ms, fade_ms );
      voice.release_elapsed = 0;
      voice.release_active = true;
    }
  }
}

void AudioSoundmaker::clear_voices() {
  for ( auto & voice : _voices )
    voice.playing = false;
  _voice_count = 0;
}
std::pair<size_t, size_t> AudioSoundmaker::sequence_range( size_t ) const {
  return { _start, _end };
}
void AudioSoundmaker::toggle_transport() {
  _transport = !_transport;
  _sequence_step = 0;
  _count_in_phase = 0;
  _count_in_trigger_step = false;
  _count_in_remaining = 0;
  _phase = 0;
  _trigger_step = false;
  _event_ticks = 0;
  if ( !_transport ) {
    _playing = false;
    clear_voices();
  }
}
void AudioSoundmaker::stop_transport_preserving_voices() {
  _transport = false;
  _count_in_remaining = 0;
  _count_in_phase = 0;
  _count_in_trigger_step = false;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = false;
}
void AudioSoundmaker::sync_transport( const AudioSoundmaker & other ) {
  _tempo = other._tempo;
  _sequence_bars = other._sequence_bars;
  _transport = other._transport;
  _sequence_step = other._sequence_step;
  _count_in_remaining = other._count_in_remaining;
  _count_in_phase = other._count_in_phase;
  _count_in_trigger_step = other._count_in_trigger_step;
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
bool AudioSoundmaker::double_sequence_length() {
  if ( _sequence_bars > 64 )
    return false;
  const size_t length = static_cast<size_t>( _sequence_bars ) * ticks_per_bar;
  auto doubled = _sequences[_active_sequence];
  for ( size_t row = 0; row < sequence_rows(); ++row ) {
    const auto & events = _sequences[_active_sequence][row];
    for ( size_t step = 0; step < length && step < events.size(); ++step )
      if ( events[step] ) {
        const size_t end = step + events[step];
        if ( end > length || length + step + events[step] > sequence_length )
          return false;
        for ( size_t existing = 0; existing < doubled[row].size(); ++existing )
          if ( doubled[row][existing] && existing < length + end &&
               existing + doubled[row][existing] > length + step )
            return false;
        doubled[row].resize( std::max( doubled[row].size(), length + end ) );
        doubled[row][length + step] = events[step];
      }
  }
  _sequences[_active_sequence] = std::move( doubled );
  _sequence_bars *= 2;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::half_sequence_length() {
  if ( _sequence_bars < 2 )
    return false;
  const int bars = _sequence_bars / 2;
  const size_t end = static_cast<size_t>( bars ) * ticks_per_bar;
  SequenceEvents half;
  for ( size_t row = 0; row < sequence_rows(); ++row ) {
    const auto & events = _sequences[_active_sequence][row];
    for ( size_t step = 0; step < std::min( end, events.size() ); ++step )
      if ( events[step] ) {
        const size_t length = std::min<size_t>( events[step], end - step );
        half[row].resize( step + 1 );
        half[row][step] = static_cast<std::uint16_t>( length );
      }
  }
  _sequences[_active_sequence] = std::move( half );
  _sequence_bars = bars;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::duplicate_sequence() {
  if ( _sequences.size() >= 64 )
    return false;
  const auto copy = _sequences[_active_sequence];
  _sequences.insert( _sequences.begin() +
                       static_cast<std::ptrdiff_t>( _active_sequence + 1 ),
                     copy );
  _active_sequence++;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::append_sequence_to( size_t target ) {
  if ( !can_append_sequence_to( target ) )
    return false;
  const size_t length = static_cast<size_t>( _sequence_bars ) * ticks_per_bar;
  auto appended = _sequences[target];
  for ( size_t row = 0; row < sequence_rows(); ++row ) {
    const auto & source = _sequences[_active_sequence][row];
    for ( size_t step = 0; step < length && step < source.size(); ++step )
      if ( source[step] ) {
        const size_t end = step + source[step];
        if ( end > length || length + end > sequence_length )
          return false;
        for ( size_t existing = 0; existing < appended[row].size(); ++existing )
          if ( appended[row][existing] && existing < length + end &&
               existing + appended[row][existing] > length + step )
            return false;
        appended[row].resize( std::max( appended[row].size(), length + end ) );
        appended[row][length + step] = source[step];
      }
  }
  _sequences[target] = std::move( appended );
  _sequence_bars *= 2;
  _active_sequence = target;
  _sequence_step = _phase = _event_ticks = 0;
  _trigger_step = _playing = false;
  clear_voices();
  return true;
}
bool AudioSoundmaker::can_append_sequence_to( size_t target ) const {
  if ( _sequences.size() < 2 || target >= _sequences.size() ||
       target == _active_sequence || _sequence_bars > 64 )
    return false;
  const size_t length = static_cast<size_t>( _sequence_bars ) * ticks_per_bar;
  for ( size_t row = 0; row < sequence_rows(); ++row ) {
    const auto & source = _sequences[_active_sequence][row];
    const auto & destination = _sequences[target][row];
    for ( size_t step = 0; step < length && step < source.size(); ++step )
      if ( source[step] ) {
        const size_t end = step + source[step];
        if ( end > length || length + end > sequence_length )
          return false;
        for ( size_t existing = 0; existing < destination.size(); ++existing )
          if ( destination[existing] && existing < length + end &&
               existing + destination[existing] > length + step )
            return false;
      }
  }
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
void AudioSoundmaker::align_sequences( size_t count, size_t active ) {
  while ( _sequences.size() < count )
    _sequences.emplace_back();
  _active_sequence = std::min( active, _sequences.size() - 1 );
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

void AudioSoundmaker::render_metronome( float * output, int output_rate ) {
  if ( !_transport && !_count_in_remaining )
    return;
  const size_t step =
    _count_in_remaining ? ticks_per_bar - _count_in_remaining : _sequence_step;
  const bool tick_start = _count_in_remaining
                            ? _count_in_phase == 0 || _count_in_trigger_step
                            : _phase == 0 || _trigger_step;
  if ( _metronome && tick_start && step % ticks_per_beat == 0 ) {
    _click_elapsed = 0;
    _click_remaining = static_cast<size_t>( output_rate * 0.012 );
    _click_downbeat = step == 0;
  }
  if ( !_click_remaining )
    return;
  const double elapsed = static_cast<double>( _click_elapsed++ ) / output_rate;
  const double frequency = _click_downbeat ? 1760.0 : 1320.0;
  const float click = static_cast<float>(
    std::sin( 2.0 * 3.141592653589793 * frequency * elapsed ) *
    std::exp( -elapsed * 320.0 ) * 0.24 * _metronome_volume / 100.0 );
  output[0] += click;
  output[1] += click;
  --_click_remaining;
}

void AudioSoundmaker::render( float * output, size_t count, int output_rate ) {
  if ( output_rate <= 0 )
    output_rate = _sample_rate;
  std::fill_n( output, count * 2, 0.0f );
  for ( size_t i = 0; i < count; ++i ) {
    render_metronome( output + 2 * i, output_rate );
    _count_in_trigger_step = false;
    if ( _transport && ( _phase == 0 || _trigger_step ) ) {
      _trigger_step = false;
      if ( _event_ticks && --_event_ticks == 0 ) {
        if ( _play_release_ms > 0 && _playing ) {
          _event_release_active = true;
          _event_release_elapsed = 0;
        } else
          _playing = false;
      }
      for ( auto & voice : _voices )
        if ( voice.playing && voice.gate_ticks && --voice.gate_ticks == 0 ) {
          if ( voice.release_ms > 0 ) {
            voice.release_active = true;
            voice.release_elapsed = 0;
          } else
            voice.playing = false;
        }
      for ( size_t row = 0; !_count_in_remaining && row < sequence_rows();
            ++row ) {
        if ( event_length( row, _sequence_step ) ) {
          if ( polyphonic_for_row( row ) )
            preserve_voice();
          else
            fade_out();
          _event_release_active = false;
          _event_release_elapsed = 0;
          const auto range = sequence_range( row );
          _play_reverse = reverse_for_row( row );
          _position = _play_reverse ? range.second - 1 : range.first;
          _play_end = range.second;
          _play_loop_point = loop_point_for_row( row );
          _play_loop_mode = loop_mode_for_row( row );
          _playback_rate =
            stretch_rate_for_row( row, range.first, range.second );
          _play_pitch_rate = pitch_rate_for_row( row );
          _play_start = range.first;
          _elapsed = 0;
          _stretch_state = {};
          _stretch_state.current_start = range.first;
          _play_stretch_algorithm = stretch_algorithm_for_row( row );
          _play_stretch_mode = stretch_mode_for_row( row );
          _play_attack_ms = attack_ms_for_row( row );
          _play_release_ms = release_ms_for_row( row );
          _play_gain = std::pow( 10.0, gain_db_for_playback( row ) / 20.0 );
          _play_pan = pan_for_row( row );
          _play_tone = tone_for_playback( row );
          _play_filter_alpha = tone_filter_alpha( _play_tone, _sample_rate );
          _filter_x = _filter_y = {};
          _playing = _position < _play_end;
          _event_ticks = _gated ? event_length( row, _sequence_step ) : 0;
        }
      }
    }
    auto render_voice = [&]( double & position, double & elapsed, size_t start,
                             size_t end, double pitch_rate,
                             double playback_rate, StretchMode stretch_mode,
                             StretchAlgorithm stretch_algorithm, int attack_ms,
                             int release_ms, double source_gain, int tone,
                             double filter_alpha,
                             std::array<double, 2> & filter_x,
                             std::array<double, 2> & filter_y,
                             TimeStretch::State & stretch_state,
                             double & gate_release_elapsed,
                             bool & gate_release_active, LoopMode loop_mode,
                             size_t loop_point, bool & reverse, int pan ) {
      if ( loop_mode != LoopMode::Off && loop_point >= start &&
           loop_point < end ) {
        if ( !reverse && position >= end ) {
          if ( loop_mode == LoopMode::Forward )
            position = loop_point;
          else {
            reverse = true;
            position = end - 1;
          }
        } else if ( reverse && position <= loop_point ) {
          reverse = false;
          position = loop_point;
        }
      }
      if ( reverse && position < start )
        return false;
      if ( position >= end || position >= frames() )
        return false;
      const double gate_gain =
        gate_release_active
          ? std::max(
              0.0, 1.0 - ( gate_release_elapsed + 1 ) /
                           std::max( 1.0, release_ms * 0.001 * output_rate ) )
          : 1.0;
      const double left_pan = pan > 0 ? 1.0 - pan / 100.0 : 1.0;
      const double right_pan = pan < 0 ? 1.0 + pan / 100.0 : 1.0;
      if ( loop_mode == LoopMode::Off && stretch_mode != StretchMode::Off &&
           stretch_algorithm != StretchAlgorithm::Varispeed ) {
        const double factor = 1.0 / ( playback_rate * pitch_rate );
        const double duration =
          ( end - start ) * factor * output_rate / _sample_rate;
        if ( elapsed >= duration )
          return false;
        const double stretch_elapsed =
          _sample_rate_reduction > 0 && _sample_rate_reduction < output_rate
            ? std::floor( elapsed / ( static_cast<double>( output_rate ) /
                                      _sample_rate_reduction ) ) *
                ( static_cast<double>( output_rate ) / _sample_rate_reduction )
            : elapsed;
        const auto stretched =
          stretch_algorithm == StretchAlgorithm::Granular
            ? TimeStretch::wsola_frame( *_samples, start, end, stretch_elapsed,
                                        factor, pitch_rate, _sample_rate,
                                        output_rate, stretch_state )
            : TimeStretch::ola_frame( *_samples, start, end, stretch_elapsed,
                                      factor, pitch_rate, _sample_rate,
                                      output_rate, stretch_state );
        const double gain =
          std::min( 1.0, ( elapsed + 1 ) /
                           std::max( 1.0, attack_ms * 0.001 * output_rate ) ) *
          std::min( 1.0, ( duration - elapsed ) /
                           std::max( 1.0, release_ms * 0.001 * output_rate ) );
        const double filtered[2] = { stretched[0], stretched[1] };
        for ( size_t channel = 0; channel < 2; ++channel ) {
          double value = filtered[channel];
          if ( tone ) {
            if ( tone < 0 ) {
              filter_y[channel] += filter_alpha * ( value - filter_y[channel] );
              value = filter_y[channel];
            } else {
              const double high = filter_alpha * ( filter_y[channel] + value -
                                                   filter_x[channel] );
              filter_x[channel] = value;
              filter_y[channel] = high;
              value = high;
            }
          }
          output[2 * i + channel] +=
            static_cast<float>( value * gain * gate_gain * source_gain *
                                ( channel == 0 ? left_pan : right_pan ) );
        }
        elapsed += 1;
        if ( gate_release_active &&
             ++gate_release_elapsed >= release_ms * 0.001 * output_rate )
          return false;
        position =
          start + std::min<double>( end - start, elapsed * _sample_rate /
                                                   output_rate / factor );
        return elapsed < duration;
      }
      const double reduced_position =
        _sample_rate_reduction > 0 && _sample_rate_reduction < _sample_rate
          ? std::floor( position * _sample_rate_reduction / _sample_rate ) *
              _sample_rate / _sample_rate_reduction
          : position;
      const size_t frame = static_cast<size_t>( reduced_position );
      const size_t next = std::min( frame + 1, std::min( end, frames() ) - 1 );
      const float fraction = static_cast<float>( reduced_position - frame );
      const double release_position =
        reverse ? position - start : end - position;
      const double envelope =
        std::min( 1.0, ( elapsed + 1 ) /
                         std::max( 1.0, attack_ms * 0.001 * output_rate ) ) *
        ( loop_mode != LoopMode::Off && loop_point >= start && loop_point < end
            ? 1.0
            : std::min( 1.0,
                        release_position /
                          std::max( 1.0, release_ms * 0.001 * output_rate *
                                           pitch_rate * playback_rate ) ) );
      for ( size_t channel = 0; channel < 2; ++channel ) {
        double value = ( *_samples )[2 * frame + channel] * ( 1 - fraction ) +
                       ( *_samples )[2 * next + channel] * fraction;
        if ( tone ) {
          if ( tone < 0 ) {
            filter_y[channel] += filter_alpha * ( value - filter_y[channel] );
            value = filter_y[channel];
          } else {
            const double high =
              filter_alpha * ( filter_y[channel] + value - filter_x[channel] );
            filter_x[channel] = value;
            filter_y[channel] = high;
            value = high;
          }
        }
        output[2 * i + channel] += value * envelope * gate_gain * source_gain *
                                   ( channel == 0 ? left_pan : right_pan );
      }
      if ( reverse )
        position -= pitch_rate * playback_rate * _sample_rate / output_rate;
      else
        position += pitch_rate * playback_rate * _sample_rate / output_rate;
      elapsed += 1;
      if ( gate_release_active &&
           ++gate_release_elapsed >= release_ms * 0.001 * output_rate )
        return false;
      return loop_mode != LoopMode::Off && loop_point >= start &&
                 loop_point < end
               ? true
               : position < end && position < frames();
    };
    if ( _playing ) {
      _playing = render_voice(
        _position, _elapsed, _play_start, _play_end, _play_pitch_rate,
        _playback_rate, _play_stretch_mode, _play_stretch_algorithm,
        _play_attack_ms, _play_release_ms, _play_gain, _play_tone,
        _play_filter_alpha, _filter_x, _filter_y, _stretch_state,
        _event_release_elapsed, _event_release_active, _play_loop_mode,
        _play_loop_point, _play_reverse, _play_pan );
    }
    for ( size_t voice_index = 0; voice_index < _voice_count; ++voice_index ) {
      auto & voice = _voices[voice_index];
      if ( voice.playing )
        voice.playing = render_voice(
          voice.position, voice.elapsed, voice.start, voice.end,
          voice.pitch_rate, voice.playback_rate, voice.stretch_mode,
          voice.stretch_algorithm, voice.attack_ms, voice.release_ms,
          voice.gain, voice.tone, voice.filter_alpha, voice.filter_x,
          voice.filter_y, voice.stretch_state, voice.release_elapsed,
          voice.release_active, voice.loop_mode, voice.loop_point,
          voice.reverse, voice.pan );
    }
    while ( _voice_count && !_voices[_voice_count - 1].playing )
      --_voice_count;
    if ( _release_active ) {
      const double duration = _play_release_ms * 0.001 * output_rate;
      const double gain = std::max( 0.0, 1.0 - _release_elapsed / duration );
      output[2 * i] = static_cast<float>( output[2 * i] * gain );
      output[2 * i + 1] = static_cast<float>( output[2 * i + 1] * gain );
      if ( ++_release_elapsed >= duration ) {
        _release_active = false;
        _playing = false;
        clear_voices();
      }
    }
    if ( _transport ) {
      _phase += static_cast<unsigned long long>( _tempo ) * ticks_per_beat;
      const auto beat = static_cast<unsigned long long>( output_rate ) * 60;
      if ( _phase >= beat ) {
        _phase -= beat;
        if ( _count_in_remaining ) {
          --_count_in_remaining;
          if ( !_count_in_remaining ) {
            _sequence_step = 0;
            _phase = 0;
          } else
            _sequence_step =
              ( _sequence_step + 1 ) %
              ( static_cast<size_t>( _sequence_bars ) * ticks_per_bar );
        } else
          _sequence_step =
            ( _sequence_step + 1 ) %
            ( static_cast<size_t>( _sequence_bars ) * ticks_per_bar );
        if ( _sequence_step == 0 && _event_ticks ) {
          if ( _play_release_ms > 0 && _playing ) {
            _event_release_active = true;
            _event_release_elapsed = 0;
          } else
            _playing = false;
          _event_ticks = 0;
        }
        _trigger_step = true;
      }
    } else if ( _count_in_remaining ) {
      _count_in_phase +=
        static_cast<unsigned long long>( _tempo ) * ticks_per_beat;
      const auto beat = static_cast<unsigned long long>( output_rate ) * 60;
      if ( _count_in_phase >= beat ) {
        _count_in_phase -= beat;
        --_count_in_remaining;
        _count_in_trigger_step = _count_in_remaining > 0;
      }
    }
  }
}
