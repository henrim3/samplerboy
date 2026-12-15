#pragma once
#include "time_stretch.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

enum class MetronomeMode { Off, Rec, PlayAndRec };

using SampleRegion = std::pair<size_t, size_t>;
inline constexpr size_t max_sequence_rows = 128;
inline constexpr size_t sampler_combo_pad_count = 16;
inline constexpr size_t sampler_combo_set_count = 2;
inline constexpr size_t sampler_combo_banks_per_set = 4;
inline constexpr size_t sampler_combo_mapping_count =
  sampler_combo_pad_count * sampler_combo_set_count *
  sampler_combo_banks_per_set;
using SequenceEvents =
  std::array<std::vector<std::uint16_t>, max_sequence_rows>;
enum class StretchMode : int { Off, Percent, Beats };
enum class StretchAlgorithm : int { Varispeed, Granular, OLA };
enum class LoopMode : int { Off, Forward, PingPong };
struct SoundState {
  size_t start = 0, end = 0;
  size_t loop_point = 0;
  int pitch = 0, tempo = 88, sequence_bars = 4;
  int gain_db = 0;
  int tone = 0;
  int pan = 0;
  bool gated = false, chop_link = false, polyphonic = true;
  StretchMode stretch_mode = StretchMode::Off;
  StretchAlgorithm stretch_algorithm = StretchAlgorithm::Varispeed;
  LoopMode loop_mode = LoopMode::Off;
  bool reverse = false;
  int stretch_percent = 100;
  int stretch_beats = 1;
  int attack_ms = 0, release_ms = 0;
  int sample_rate_reduction = 0;
  SequenceEvents events{};
  std::vector<SequenceEvents> sequences;
  size_t active_sequence = 0;
  std::vector<std::pair<size_t, size_t>> chops;
  std::vector<size_t> chop_generations;
  std::vector<size_t> chop_display_order;
  std::array<int, sampler_combo_mapping_count> combo_chops = [] {
    std::array<int, sampler_combo_mapping_count> result{};
    result.fill( -1 );
    return result;
  }();
  bool combo_chops_present = false;
  struct ChopParameters {
    enum Override : std::uint16_t {
      GatedOverride = 1u << 0,
      PolyphonicOverride = 1u << 1,
      AttackOverride = 1u << 2,
      ReleaseOverride = 1u << 3,
      GainOverride = 1u << 4,
      ToneOverride = 1u << 5,
      LoopModeOverride = 1u << 6,
      LoopPointOverride = 1u << 7,
      ReverseOverride = 1u << 8,
      PanOverride = 1u << 9,
    };
    static constexpr std::uint16_t all_overrides =
      GatedOverride | PolyphonicOverride | AttackOverride | ReleaseOverride |
      GainOverride | ToneOverride | LoopModeOverride | LoopPointOverride |
      ReverseOverride | PanOverride;

    int pitch = 0;
    bool gated = false;
    bool polyphonic = false;
    StretchMode stretch_mode = StretchMode::Off;
    StretchAlgorithm stretch_algorithm = StretchAlgorithm::Varispeed;
    int stretch_percent = 100;
    int stretch_beats = 1;
    int attack_ms = 0, release_ms = 0;
    int gain_db = 0;
    int tone = 0;
    size_t loop_point = 0;
    LoopMode loop_mode = LoopMode::Off;
    bool reverse = false;
    int pan = 0;
    std::uint16_t overrides = 0;

    bool has_override( Override setting ) const {
      return ( overrides & setting ) != 0;
    }
    void set_override( Override setting, bool enabled ) {
      if ( enabled )
        overrides |= setting;
      else
        overrides &= static_cast<std::uint16_t>( ~setting );
    }
  };
  std::vector<ChopParameters> chop_parameters;
  std::vector<SampleRegion> cherry_regions;
  std::vector<SampleRegion> cherry_output_regions;
};

class AudioSoundmaker {
public:
  static constexpr size_t ticks_per_bar = 128;
  static constexpr size_t ticks_per_beat = 32;
  static constexpr size_t sequence_length = 128 * ticks_per_bar;
  virtual ~AudioSoundmaker() = default;
  virtual void set_samples( std::vector<float> samples );
  virtual void share_samples( const AudioSoundmaker & other );
  virtual SoundState state() const;
  virtual bool apply_state( const SoundState & state );
  virtual void adjust_start( int delta );
  virtual void adjust_end( int delta );
  virtual void adjust_loop_point( int delta );
  virtual LoopMode loop_mode() const {
    return _loop_mode;
  }
  virtual void set_loop_mode( LoopMode mode ) {
    _loop_mode = mode;
  }
  virtual bool reverse() const {
    return _reverse;
  }
  virtual void set_reverse( bool reverse ) {
    _reverse = reverse;
  }
  virtual bool reverse_for_row( size_t ) const {
    return reverse();
  }
  virtual size_t loop_point() const {
    return _loop_point;
  }
  virtual LoopMode loop_mode_for_row( size_t ) const {
    return loop_mode();
  }
  virtual size_t loop_point_for_row( size_t ) const {
    return loop_point();
  }
  virtual void adjust_pitch( int semitones );
  void set_pitch_offset( int semitones );
  virtual int pitch() const {
    return _pitch;
  }
  virtual int gain_db() const {
    return _gain_db;
  }
  virtual void set_gain_db( int db ) {
    _gain_db = std::clamp( db, -60, 12 );
  }
  virtual int pan() const {
    return _pan;
  }
  virtual void set_pan( int pan ) {
    _pan = std::clamp( pan, -100, 100 );
  }
  virtual int tone() const {
    return _tone;
  }
  virtual void set_tone( int tone ) {
    _tone = std::clamp( tone, -100, 100 );
  }
  virtual int tone_for_row( size_t ) const {
    return tone();
  }
  virtual int gain_db_for_row( size_t ) const {
    return gain_db();
  }
  virtual int pan_for_row( size_t ) const {
    return pan();
  }
  virtual StretchMode stretch_mode() const {
    return _stretch_mode;
  }
  virtual int stretch_percent() const {
    return _stretch_percent;
  }
  virtual int stretch_beats() const {
    return _stretch_beats;
  }
  virtual StretchAlgorithm stretch_algorithm() const {
    return _stretch_algorithm;
  }
  virtual void set_stretch_algorithm( StretchAlgorithm algorithm );
  virtual void set_stretch_mode( StretchMode mode );
  virtual void adjust_stretch_percent( int delta );
  virtual void set_stretch_beats( int beats );
  void set_sample_rate_reduction( int rate ) {
    _sample_rate_reduction = rate;
  }
  int sample_rate_reduction() const {
    return _sample_rate_reduction;
  }
  void set_tempo( int tempo ) {
    _tempo = std::clamp( tempo, 40, 240 );
  }
  virtual bool sample_playing() const {
    if ( _playing )
      return true;
    for ( size_t i = 0; i < _voice_count; ++i ) {
      const auto & voice = _voices[i];
      if ( voice.playing )
        return true;
    }
    return false;
  }
  virtual size_t play_position() const {
    return static_cast<size_t>( _position );
  }
  std::vector<size_t> play_positions() const {
    std::vector<size_t> positions;
    if ( _playing )
      positions.push_back( static_cast<size_t>( _position ) );
    for ( size_t i = 0; i < _voice_count; ++i ) {
      const auto & voice = _voices[i];
      if ( voice.playing )
        positions.push_back( static_cast<size_t>( voice.position ) );
    }
    return positions;
  }
  virtual void toggle_gate() {
    _gated = !_gated;
  }
  virtual void set_gate( bool gated ) {
    _gated = gated;
  }
  virtual int attack_ms() const {
    return _attack_ms;
  }
  virtual int release_ms() const {
    return _release_ms;
  }
  virtual void set_attack_ms( int ms ) {
    _attack_ms = std::clamp( ms, 0, 5000 );
  }
  virtual void set_release_ms( int ms ) {
    _release_ms = std::clamp( ms, 0, 5000 );
  }
  virtual int attack_ms_for_row( size_t ) const {
    return attack_ms();
  }
  virtual int release_ms_for_row( size_t ) const {
    return release_ms();
  }
  virtual bool polyphonic() const {
    return _polyphonic;
  }
  virtual void set_polyphonic( bool polyphonic ) {
    _polyphonic = polyphonic;
  }
  void press( bool preview_end = false );
  void seek( size_t frame );
  void preview( size_t start, size_t end );
  virtual void audition( size_t row, bool gated, bool one_shot = false );
  virtual void stop_audition() {
    fade_out();
  }
  void scrub( size_t start, size_t end, double rate = 1.0 );
  void toggle_preview();
  void toggle_playback( bool preview_end = false );
  virtual void release();
  virtual void render( float * output, size_t frames, int output_rate = 0 );
  virtual void toggle_transport();
  void stop_transport_preserving_voices();
  void sync_transport( const AudioSoundmaker & other );
  void begin_count_in() {
    _count_in_remaining = ticks_per_bar;
    _count_in_phase = 0;
    _count_in_trigger_step = false;
    _sequence_step = _phase = 0;
    _trigger_step = false;
    _playing = false;
    _event_ticks = 0;
    _release_active = _event_release_active = false;
    _event_release_elapsed = 0;
    _click_remaining = 0;
    clear_voices();
  }
  void cancel_count_in() {
    _count_in_remaining = 0;
    _count_in_phase = 0;
    _count_in_trigger_step = false;
    _click_remaining = 0;
  }
  size_t count_in_remaining() const {
    return _count_in_remaining;
  }
  void set_metronome( bool enabled ) {
    _metronome = enabled;
  }
  void set_metronome_volume( int volume ) {
    _metronome_volume = std::clamp( volume, 0, 100 );
  }
  virtual void stop() {
    _playing = _transport = _trigger_step = false;
    _count_in_remaining = 0;
    _count_in_phase = 0;
    _event_ticks = 0;
    _release_active = false;
    _event_release_active = false;
    _event_release_elapsed = 0;
    clear_voices();
  }
  bool place_event( size_t row, size_t step );
  void resize_event( size_t row, size_t step, size_t length );
  bool move_event( size_t row, size_t step, size_t destination );
  bool remove_event( size_t row, size_t step );
  size_t event_length( size_t row, size_t step ) const {
    return row < sequence_rows() &&
               step < _sequences[_active_sequence][row].size()
             ? _sequences[_active_sequence][row][step]
             : 0;
  }
  const std::vector<std::uint16_t> & sequence_events( size_t row ) const {
    return _sequences[_active_sequence][row];
  }
  SequenceEvents sequence_state() const {
    return _sequences[_active_sequence];
  }
  void set_sequence_state( const SequenceEvents & events ) {
    _sequences[_active_sequence] = events;
  }
  bool create_sequence();
  bool double_sequence_length();
  bool half_sequence_length();
  bool duplicate_sequence();
  bool append_sequence_to( size_t target );
  bool can_append_sequence_to( size_t target ) const;
  bool delete_sequence();
  bool change_sequence( int delta );
  void align_sequences( size_t count, size_t active );
  size_t sequence_index() const {
    return _active_sequence;
  }
  size_t sequence_count() const {
    return _sequences.size();
  }
  bool transport_playing() const {
    return _transport;
  }
  size_t play_step() const {
    return _sequence_step;
  }
  int tempo() const {
    return _tempo;
  }
  void adjust_tempo( int delta );
  int sequence_bars() const {
    return _sequence_bars;
  }
  void adjust_sequence_bars( int delta );
  void set_sample_rate( int rate ) {
    _sample_rate = rate;
  }
  int sample_rate() const {
    return _sample_rate;
  }
  virtual size_t sequence_rows() const {
    return 1;
  }
  virtual bool polyphonic_for_row( size_t ) const {
    return _polyphonic;
  }
  virtual std::pair<size_t, size_t> sequence_range( size_t row ) const;
  size_t frames() const {
    return _samples->size() / 2;
  }
  std::uint64_t sample_generation() const {
    return _sample_generation;
  }
  size_t start() const {
    return _start;
  }
  size_t end() const {
    return _end;
  }
  virtual bool gated() const {
    return _gated;
  }
  const std::vector<float> & samples() const {
    return *_samples;
  }
  std::shared_ptr<const std::vector<float>> shared_samples() const {
    return _samples;
  }
  std::vector<SampleRegion> new_cherry_regions() const;
  void mark_cherry_regions_output() {
    _cherry_output_regions = _cherry_regions;
  }
  bool has_cherry_output() const {
    return !_cherry_output_regions.empty();
  }
  const std::vector<SampleRegion> & cherry_regions() const {
    return _cherry_regions;
  }
  void set_cherry_regions( std::vector<SampleRegion> regions ) {
    _cherry_regions = std::move( regions );
  }
  std::vector<float> take_samples() {
    if ( _samples.unique() )
      return std::move( *_samples );
    return *_samples;
  }

protected:
  void render_metronome( float * output, int output_rate );
  struct Voice {
    double position = 0, pitch_rate = 1, playback_rate = 1;
    double elapsed = 0;
    TimeStretch::State stretch_state{};
    size_t start = 0;
    size_t end = 0, gate_ticks = 0;
    StretchAlgorithm stretch_algorithm = StretchAlgorithm::Varispeed;
    StretchMode stretch_mode = StretchMode::Off;
    int attack_ms = 0, release_ms = 0;
    double gain = 1;
    int tone = 0;
    double filter_alpha = 1;
    std::array<double, 2> filter_x{}, filter_y{};
    double release_elapsed = 0;
    bool release_active = false;
    bool playing = false;
    LoopMode loop_mode = LoopMode::Off;
    size_t loop_point = 0;
    bool reverse = false;
    int pan = 0;
  };
  void preserve_voice( bool allow_more_voices = false );
  void fade_out();
  void clear_voices();
  virtual double stretch_rate( size_t start, size_t end ) const;
  virtual double stretch_rate_for_row( size_t row, size_t start,
                                       size_t end ) const {
    return stretch_rate( start, end );
  }
  virtual double pitch_rate_for_row( size_t ) const {
    return _pitch_rate;
  }
  virtual StretchAlgorithm stretch_algorithm_for_row( size_t ) const {
    return stretch_algorithm();
  }
  virtual StretchMode stretch_mode_for_row( size_t ) const {
    return stretch_mode();
  }
  virtual int gain_db_for_playback( size_t row ) const {
    return gain_db_for_row( row );
  }
  virtual int tone_for_playback( size_t row ) const {
    return tone_for_row( row );
  }
  std::shared_ptr<std::vector<float>> _samples =
    std::make_shared<std::vector<float>>();
  std::uint64_t _sample_generation = 1;
  size_t _start = 0, _end = 0;
  size_t _loop_point = 0;
  LoopMode _loop_mode = LoopMode::Off;
  bool _reverse = false;
  double _position = 0, _pitch_rate = 1;
  double _playback_rate = 1;
  int _pitch = 0;
  int _gain_db = 0;
  int _pan = 0, _play_pan = 0;
  int _tone = 0, _play_tone = 0;
  double _play_filter_alpha = 1;
  std::array<double, 2> _filter_x{}, _filter_y{};
  int _pitch_min = -24, _pitch_max = 24;
  StretchMode _stretch_mode = StretchMode::Off;
  StretchAlgorithm _stretch_algorithm = StretchAlgorithm::Varispeed;
  int _stretch_percent = 100;
  int _stretch_beats = 1;
  int _attack_ms = 0, _release_ms = 0;
  double _elapsed = 0;
  double _play_pitch_rate = 1;
  TimeStretch::State _stretch_state{};
  size_t _play_start = 0;
  StretchAlgorithm _play_stretch_algorithm = StretchAlgorithm::Varispeed;
  StretchMode _play_stretch_mode = StretchMode::Off;
  int _play_attack_ms = 0, _play_release_ms = 0;
  double _play_gain = 1;
  bool _gated = false, _playing = false, _polyphonic = true;
  bool _release_active = false;
  double _release_elapsed = 0;
  bool _event_release_active = false;
  double _event_release_elapsed = 0;
  std::array<Voice, max_sequence_rows - 1> _voices{};
  size_t _voice_count = 0;
  size_t _play_end = 0;
  size_t _play_loop_point = 0;
  LoopMode _play_loop_mode = LoopMode::Off;
  bool _play_reverse = false;
  size_t _audition_start = 0, _audition_end = 0;
  std::vector<SequenceEvents> _sequences{ 1 };
  size_t _active_sequence = 0;
  std::vector<SampleRegion> _cherry_regions;
  std::vector<SampleRegion> _cherry_output_regions;
  bool _transport = false, _trigger_step = false, _metronome = false;
  int _metronome_volume = 100;
  bool _click_downbeat = false;
  size_t _click_elapsed = 0;
  size_t _click_remaining = 0;
  size_t _sequence_step = 0;
  size_t _count_in_remaining = 0;
  unsigned long long _count_in_phase = 0;
  bool _count_in_trigger_step = false;
  size_t _event_ticks = 0;
  unsigned long long _phase = 0;
  int _sample_rate = 48000, _tempo = 88, _sequence_bars = 4;
  int _sample_rate_reduction = 0;
};
