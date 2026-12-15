#pragma once
#include "audio_soundmaker.h"
#include "controls.h"
#include "effect_catalog.h"
#include "file_explorer.h"
#include "mixer.h"
#include "multisampler_soundmaker.h"
#include "navigation.h"
#include "sampler_soundmaker.h"
#include "sdl2_compat.h"
#include "sequence_onion.h"
#include "theme.h"
#include "waveform_view.h"
#include <cstdint>
#include <string>
#include <vector>

inline constexpr size_t combo_waveform_bins = 24;
using ComboWaveformThumbnail = std::array<float, combo_waveform_bins>;
using ComboPadWaveforms =
  std::array<const ComboWaveformThumbnail *, sampler_combo_pad_count>;
using GridWaveforms = std::vector<const ComboWaveformThumbnail *>;

struct SequenceView {
  bool playing, recording = false, record_count_in = false;
  MetronomeMode metronome = MetronomeMode::Off;
  int metronome_volume = 100;
  bool sample_playing;
  bool gated_audition;
  bool one_shot_audition = false;
  bool follow_playhead;
  int tempo, bars;
  size_t index, count, append_target;
  size_t rows, sample_position, play_step, record_count_in_step = 0;
  std::vector<size_t> sample_positions;
  std::array<std::vector<std::uint16_t>, max_sequence_rows> steps;
  std::vector<SequenceOnionEvent> onion_events;
  std::array<std::string, max_sequence_rows> row_names;
  std::vector<std::pair<size_t, size_t>> selected_events;
  bool marquee = false;
  size_t marquee_row = 0, marquee_column = 0;
  bool step_edit = false;
  size_t step_edit_column = 0, step_edit_cursor = 0;
  std::vector<bool> step_edit_chops;
};

struct ScreenState {
  int item, chop_count, menu_item, startup_item;
  ChopMode chop_mode;
  bool editing, popup, has_soundmaker, chop_edit, menu_editing, show_controls;
  size_t sequence_row, sequence_column, sequence_zoom, sequence_snap;
  Menu menu;
  SequenceView sequence;
  std::string save_name, save_error;
  size_t keyboard_row, keyboard_column;
  bool keyboard_uppercase;
  int mixer_item, track_db, master_db;
  int effect_slot = 0, effect_option = 0;
  EffectEditorStates effect_editors{};
  MixerLevels mixer_levels;
  int mixer_parameter = 0;
  std::vector<int> track_gains;
  std::vector<int> track_pans;
  int master_pan = 0;
  std::vector<std::array<Effect, 4>> track_effects;
  std::vector<std::array<bool, 4>> track_effect_enabled;
  std::array<Effect, 4> master_effects{};
  std::array<bool, 4> master_effect_enabled{ true, true, true, true };
  std::vector<MixerLevels> track_levels;
  size_t selected_soundmaker, soundmaker_count, routed_track;
  std::string soundmaker_name;
  std::string sample_filename;
  size_t sample_index = 0, sample_count = 0;
  bool cherry_pick = false, cherry_pending = false, cherry_exit = false;
  bool cherry_menu = false, cherry_menu_editing = false;
  bool cherry_create_chops = false;
  bool cherry_chops_available = false;
  size_t cherry_menu_item = 0;
  size_t cherry_start = 0, cherry_position = 0, cherry_selected = 0;
  std::vector<std::pair<size_t, size_t>> cherry_regions;
  size_t sampler_group = 0, sampler_group_size = 0;
  bool group_edit = false;
  bool chop_selection_page = false;
  std::vector<bool> chop_selection;
  size_t chop_selection_index = 0, selected_chop_count = 0;
  bool batch_chop_stretch = false;
  StretchMode batch_stretch_mode = StretchMode::Off;
  StretchAlgorithm batch_stretch_algorithm = StretchAlgorithm::Varispeed;
  int batch_stretch_percent = 100, batch_stretch_beats = 1;
  bool batch_mode_mixed = false, batch_algorithm_mixed = false;
  bool batch_percent_mixed = false, batch_beats_mixed = false;
  std::string delete_prompt;
  bool multisampler = false;
  int multisampler_page = 0;
  bool multisampler_main = false;
  std::vector<std::string> multisampler_names;
  std::vector<int> multisampler_pitches;
  std::vector<bool> multisampler_playing;
  int multisampler_item = 0, multisampler_pitch = 0;
  bool multisampler_pitch_editing = false, multisampler_pitch_mixed = false;
  bool multisampler_polyphonic = true;
  bool sample_polyphonic = true;
  int load_option = 0;
  bool load_append_available = false;
  bool load_replace_available = false;
  bool lazy_chop_edit = false;
  bool boundary_preview = false;
  bool chop_split_selected = false;
  bool lazy_chop_menu = false, lazy_chop_menu_editing = false;
  size_t lazy_chop_menu_item = 0;
  std::vector<size_t> chop_markers;
  size_t chop_marker_selected = 0, chop_cursor = 0;
  int limiter_pre_gain = 0;
  EffectMeters limiter_meters;
  CompressorSettings compressor_settings;
  EffectMeters compressor_meters;
  EqualizerSettings equalizer_settings;
  AudioSpectrum spectrum{};
  SidechainSettings sidechain_settings;
  DriveSettings drive_settings;
  int attack_ms = 0, release_ms = 0, gain_db = 0, tone = 0, pan = 0;
  bool chromatic = false;
  bool selected_chop_settings = false;
  bool selected_chop_gated = false, selected_chop_gate_mixed = false;
  bool selected_chop_polyphonic = false, selected_chop_poly_mixed = false;
  int selected_chop_pitch = 0, selected_chop_attack_ms = 0,
      selected_chop_release_ms = 0, selected_chop_gain_db = 0,
      selected_chop_tone = 0, selected_chop_pan = 0;
  bool selected_chop_pitch_mixed = false, selected_chop_attack_mixed = false,
       selected_chop_release_mixed = false, selected_chop_gain_mixed = false,
       selected_chop_tone_mixed = false, selected_chop_pan_mixed = false;
  std::vector<bool> track_mutes, track_solos;
  bool master_muted = false;
  bool mixer_editing = false;
  int bounce_target = 0, bounce_item = 0;
  bool bounce_effects = true;
  bool bounce_sequence = false;
  ClipperSettings clipper_settings;
  EffectMeters clipper_meters;
  MaximizerSettings maximizer_settings;
  EffectMeters maximizer_meters;
  size_t sequence_row_height = 14;
  bool autosave = true;
  bool startup_autosave_available = false;
  size_t chop_grid_cursor = 0;
  std::array<int, sampler_combo_pad_count> combo_chops = [] {
    std::array<int, sampler_combo_pad_count> result{};
    result.fill( -1 );
    return result;
  }();
  size_t combo_map_cursor = 0;
  int combo_map_value = -1;
  bool combo_map_editing = false;
  size_t combo_set = 0, combo_bank = 0;
  std::array<bool, sampler_combo_pad_count> combo_pad_trigger_flash{};
  size_t multisampler_grid_cursor = 0;
  bool preview_one_shot = false;
  bool preview_gated = false;
  bool soundmaker_one_shot = false;
  bool soundmaker_gated = false;
  bool play_indicator_visible = true;
  int sequencer_menu_section = 0;
  int soundmaker_menu_section = 0;
  ReverbSettings reverb_settings;
  bool switcher_visible = false;
  std::vector<std::string> soundmaker_options;
  std::vector<size_t> multisampler_play_positions;
  bool phone_connected = false, phone_recording = false;
  float phone_peak = 0;
  size_t phone_frames = 0;
  std::string phone_error;
  int combo_audition = 0;
};

class ScreenRenderer {
public:
  void reset() {
    _peak_length = 0;
    _peak_samples = nullptr;
    _peak_index.reset();
    _preview_sampler = nullptr;
    _file_first = 0;
    _file_waveform_path.clear();
    _file_peaks.clear();
    _file_peak_index.reset();
    _menu_scroll_context.clear();
    _menu_scroll_first = _menu_scroll_selected = _menu_scroll_count = 0;
    _sequence_scroll_soundmaker = nullptr;
    _sequence_scroll_first = _sequence_scroll_selected =
      _sequence_scroll_count = 0;
    _combo_pad_waveforms.fill( nullptr );
    _combo_peak_index.reset();
    _combo_peak_sampler = nullptr;
    _combo_peak_samples = nullptr;
    _combo_peak_sample_generation = 0;
    _chop_grid_waveforms.clear();
    _multisampler_waveforms.clear();
    _multisampler_thumbnail_caches.clear();
  }
  void draw( SDL_Renderer * renderer, Navigation & navigation,
             FileExplorer & explorer, AudioSoundmaker & sound,
             AudioSoundmaker & preview_sound, bool file_preview_selected,
             const std::string & preview_path, size_t preview_position,
             bool preview_playing, WaveformView & preview_view,
             WaveformView & view, const std::string & message,
             SamplerSoundmaker * sampler,
             const MultiSamplerSoundmaker * multisampler_soundmaker,
             const ScreenState & state );
  void draw_loading( SDL_Renderer * renderer, const std::string & filename );

private:
  struct PeakIndex {
    void reset();
    void prepare( const std::vector<float> & samples );
    float range_max( size_t begin, size_t end ) const;

    const float * samples = nullptr;
    size_t frames = 0, leaf_count = 0;
    std::vector<float> tree;
  };

  size_t first_menu_row( const std::string & context, size_t selected,
                         size_t item_count, size_t visible_rows );
  size_t first_sequence_row( const AudioSoundmaker & soundmaker,
                             size_t selected, size_t row_count,
                             size_t visible_rows );
  void prepare_sampler_waveforms( const SamplerSoundmaker & sampler,
                                  const ScreenState & state,
                                  bool all_chops = false );
  void
  prepare_multisampler_waveforms( const MultiSamplerSoundmaker & multisampler );
  std::vector<float> _peaks;
  PeakIndex _peak_index;
  PeakIndex _combo_peak_index;
  const float * _peak_samples = nullptr;
  std::int64_t _peak_begin = 0;
  size_t _peak_length = 0;
  size_t _file_first = 0;
  std::string _file_waveform_path;
  size_t _file_waveform_begin = 0, _file_waveform_length = 0;
  std::vector<float> _file_peaks;
  PeakIndex _file_peak_index;
  std::string _menu_scroll_context;
  size_t _menu_scroll_first = 0, _menu_scroll_selected = 0,
         _menu_scroll_count = 0;
  const AudioSoundmaker * _sequence_scroll_soundmaker = nullptr;
  size_t _sequence_scroll_first = 0, _sequence_scroll_selected = 0,
         _sequence_scroll_count = 0;
  MixerLevels _meter;
  EffectMeters _effect_meter;
  const SamplerSoundmaker * _preview_sampler = nullptr;
  size_t _preview_start = 0, _preview_end = 0, _preview_selected = 0;
  int _preview_count = 0;
  ChopMode _preview_mode = ChopMode::Lazy;
  std::vector<SampleRegion> _chop_preview;
  struct ChopThumbnail {
    size_t generation = 0, start = 0, end = 0;
    bool valid = false;
    ComboWaveformThumbnail peaks{};
  };
  struct SamplerThumbnailCache {
    const SamplerSoundmaker * sampler = nullptr;
    const float * samples = nullptr;
    std::uint64_t sample_generation = 0;
    std::uint64_t last_used = 0;
    std::vector<ChopThumbnail> chops;
  };
  const SamplerSoundmaker * _combo_peak_sampler = nullptr;
  const float * _combo_peak_samples = nullptr;
  std::uint64_t _combo_peak_sample_generation = 0;
  std::uint64_t _combo_cache_clock = 0;
  std::vector<SamplerThumbnailCache> _combo_sampler_caches;
  ComboPadWaveforms _combo_pad_waveforms{};
  GridWaveforms _chop_grid_waveforms;
  GridWaveforms _multisampler_waveforms;
  struct AudioThumbnailCache {
    const AudioSoundmaker * sound = nullptr;
    const float * samples = nullptr;
    std::uint64_t sample_generation = 0;
    size_t start = 0, end = 0;
    bool valid = false;
    ComboWaveformThumbnail peaks{};
  };
  std::vector<AudioThumbnailCache> _multisampler_thumbnail_caches;
};
