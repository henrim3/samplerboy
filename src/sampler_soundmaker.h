#pragma once
#include "audio_soundmaker.h"
#include <utility>

inline constexpr size_t max_sampler_chops = 128;

enum class ChopMode { Lazy, Equal, Transient };

class SamplerSoundmaker : public AudioSoundmaker {
public:
  void set_samples( std::vector<float> samples ) override;
  void share_samples( const AudioSoundmaker & other ) override;
  SoundState state() const override;
  bool apply_state( const SoundState & state ) override;
  void adjust_start( int delta ) override;
  void adjust_end( int delta ) override;
  void adjust_loop_point( int delta ) override;
  LoopMode loop_mode() const override;
  void set_loop_mode( LoopMode mode ) override;
  bool reverse() const override;
  void set_reverse( bool reverse ) override;
  bool reverse_for_row( size_t row ) const override;
  size_t loop_point() const override;
  LoopMode loop_mode_for_row( size_t row ) const override;
  size_t loop_point_for_row( size_t row ) const override;
  void adjust_pitch( int semitones ) override;
  int pitch() const override;
  int main_pitch() const {
    return _main_pitch;
  }
  int gain_db() const override;
  void set_gain_db( int db ) override;
  int pan() const override;
  void set_pan( int pan ) override;
  int pan_for_row( size_t row ) const override;
  int tone() const override;
  void set_tone( int tone ) override;
  int tone_for_row( size_t row ) const override;
  int gain_db_for_row( size_t row ) const override;
  void toggle_gate() override;
  void set_gate( bool gated ) override;
  bool gated() const override;
  int attack_ms() const override;
  int release_ms() const override;
  int attack_ms_for_row( size_t row ) const override;
  int release_ms_for_row( size_t row ) const override;
  void set_attack_ms( int ms ) override;
  void set_release_ms( int ms ) override;
  bool polyphonic() const override;
  void set_polyphonic( bool polyphonic ) override;
  StretchMode stretch_mode() const override;
  int stretch_percent() const override;
  int stretch_beats() const override;
  StretchAlgorithm stretch_algorithm() const override;
  bool main_stretch_active() const {
    return _main_stretch_mode != StretchMode::Off;
  }
  void set_stretch_mode( StretchMode mode ) override;
  void set_stretch_algorithm( StretchAlgorithm algorithm ) override;
  void adjust_stretch_percent( int delta ) override;
  void set_stretch_beats( int beats ) override;
  bool chop_link() const {
    return _chop_link;
  }
  void toggle_chop_link() {
    _chop_link = !_chop_link;
  }
  void chop( size_t count, ChopMode mode = ChopMode::Equal );
  std::vector<SampleRegion> chop_regions( size_t count, ChopMode mode ) const;
  std::vector<SampleRegion>
  chop_markers( const std::vector<size_t> & markers ) const;
  SamplerSoundmaker extract_current_range() const;
  void set_chops( std::vector<SampleRegion> regions );
  bool replace_chop( size_t index, std::vector<SampleRegion> regions );
  bool randomize_chop_display_order();
  void restore_chop_display_order();
  bool chop_display_order_randomized() const;
  bool delete_chop( size_t index );
  const std::vector<SoundState::ChopParameters> & chop_parameters() const {
    return _chop_parameters;
  }
  void set_chop_pitch( size_t index, int pitch );
  void set_chop_gain_db( size_t index, int db );
  void set_chop_pan( size_t index, int pan );
  void set_chop_tone( size_t index, int tone );
  void set_chop_gate( size_t index, bool gated );
  void set_chop_polyphonic( size_t index, bool polyphonic );
  void set_chop_attack_ms( size_t index, int ms );
  void set_chop_release_ms( size_t index, int ms );
  void set_chop_stretch( size_t index, StretchMode mode,
                         StretchAlgorithm algorithm, int percent, int beats,
                         bool set_mode, bool set_algorithm, bool set_percent,
                         bool set_beats );
  void clear_chops();
  bool add_chops( const std::vector<std::pair<size_t, size_t>> & regions );
  void select_chop( int direction );
  size_t sequence_rows() const override {
    return _chops.empty() ? 1 : _chops.size();
  }
  bool polyphonic_for_row( size_t row ) const override;
  double stretch_rate_for_row( size_t row, size_t start,
                               size_t end ) const override;
  double pitch_rate_for_row( size_t row ) const override;
  StretchAlgorithm stretch_algorithm_for_row( size_t row ) const override;
  StretchMode stretch_mode_for_row( size_t row ) const override;
  std::pair<size_t, size_t> sequence_range( size_t row ) const override;
  size_t chop_index() const {
    return _chop_index;
  }
  size_t chop_count() const {
    return _chops.size();
  }
  const std::array<int, sampler_combo_mapping_count> & combo_chops() const {
    return _combo_chops;
  }
  bool set_combo_chop( size_t address, int chop ) {
    if ( address >= _combo_chops.size() || chop < -1 ||
         ( chop >= 0 && static_cast<size_t>( chop ) >= _chops.size() ) )
      return false;
    _combo_chops[address] = chop;
    return true;
  }
  size_t chop_generation( size_t index ) const {
    return index < _chop_generations.size() ? _chop_generations[index] : 1;
  }
  size_t chop_at_display_index( size_t index ) const {
    return index < _chop_display_order.size() ? _chop_display_order[index]
                                              : index;
  }
  size_t chop_display_index( size_t chop ) const;
  const std::vector<std::pair<size_t, size_t>> & chops() const {
    return _chops;
  }

private:
  bool combo_map_is_default() const;
  void reset_combo_map();
  void set_chop_display_order( std::vector<size_t> order );
  size_t inherited_loop_point( size_t index ) const;
  void sync_inherited_chop_settings();

  std::vector<std::pair<size_t, size_t>> _chops;
  std::vector<size_t> _chop_generations;
  std::vector<size_t> _chop_display_order;
  std::vector<SoundState::ChopParameters> _chop_parameters;
  std::array<int, sampler_combo_mapping_count> _combo_chops = [] {
    std::array<int, sampler_combo_mapping_count> result{};
    result.fill( -1 );
    return result;
  }();
  size_t _chop_index = 0, _main_start = 0, _main_end = 0;
  size_t _main_loop_point = 0;
  LoopMode _main_loop_mode = LoopMode::Off;
  bool _main_reverse = false;
  int _main_pitch = 0, _main_gain_db = 0, _main_tone = 0, _main_pan = 0;
  StretchMode _main_stretch_mode = StretchMode::Off;
  StretchAlgorithm _main_stretch_algorithm = StretchAlgorithm::Varispeed;
  int _main_stretch_percent = 100;
  int _main_stretch_beats = 1;
  int _main_attack_ms = 0, _main_release_ms = 0;
  bool _main_gated = false, _main_polyphonic = false;
  bool _chop_link = true;
};
