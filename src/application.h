#pragma once

#include "adjustment_ramp.h"
#include "audio_output.h"
#include "audio_soundmaker.h"
#include "chop_marker_editor.h"
#include "controls.h"
#include "effect_catalog.h"
#include "file_explorer.h"
#include "input_mapper.h"
#include "mixer.h"
#include "name_keyboard.h"
#include "navigation.h"
#include "phone_capture.h"
#include "project.h"
#include "sampler_soundmaker.h"
#include "screen_renderer.h"
#include "tracks.h"
#include "waveform_view.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <vector>

class Application {
public:
  int run();

private:
  void draw_frame( SequenceView sequence );
  void show_soundmaker_page();
  void show_sampler_main_page( Soundmaker & current );
  void handle_file_explorer_input( const InputState & controls,
                                   Soundmaker & current );
  void handle_chop_grid_input( const InputState & controls,
                               Soundmaker & current );
  void handle_combo_pads_input( const InputState & controls,
                                Soundmaker & current );
  void handle_combo_map_input( const InputState & controls,
                               Soundmaker & current );
  void handle_combo_chop_picker_input( const InputState & controls,
                                       Soundmaker & current );
  void handle_bounce_input( const InputState & controls );
  void handle_phone_input( const InputState & controls );
  void update_phone_capture();
  void handle_effects_input( const InputState & controls );
  void handle_sequencer_input( const InputState & controls,
                               Soundmaker & current );
  void handle_sequence_step_edit_input( const InputState & controls,
                                        Soundmaker & current );
  void finish_sequence_recording();
  void save_sequence_undo( AudioSoundmaker & sound,
                           const SequenceEvents & before );
  void reset_project();
  Project snapshot_project();
  bool playback_active() const;
  std::filesystem::path autosave_path() const;
  void save_settings() const;
  void clear_autosave();
  void handle_startup_input( const InputState & controls );
  void handle_multisampler_input( const InputState & controls,
                                  Soundmaker & current );
  void handle_multisampler_grid_input( const InputState & controls,
                                       Soundmaker & current );
  void handle_chop_input( const InputState & controls, Soundmaker & current );
  bool handle_soundmaker_input( const InputState & controls,
                                Soundmaker & current );
  void handle_menu_input( const InputState & controls, Soundmaker & current );
  void handle_page_menu_input( const InputState & controls,
                               Soundmaker & current );
  void adjust_stretch_type( AudioSoundmaker & sound, int delta );
  void adjust_stretch_bars( AudioSoundmaker & sound, int delta );
  void adjust_stretch_beats( AudioSoundmaker & sound, int delta );
  void adjust_stretch_percent( AudioSoundmaker & sound, int delta );
  void adjust_range( Soundmaker & maker, bool start, int delta );
  void each_sampler_in_group( size_t group,
                              std::function<void( Soundmaker & )> apply );
  bool has_selected_chops( const Soundmaker & maker ) const;
  void each_selected_chop( Soundmaker & maker,
                           std::function<void( size_t )> apply );
  void adjust_pitch( Soundmaker & maker, int delta );
  void adjust_gain( Soundmaker & maker, AudioSoundmaker & target, int delta );
  void adjust_tone( Soundmaker & maker, AudioSoundmaker & target, int delta );
  void adjust_pan( Soundmaker & maker, AudioSoundmaker & target, int delta );
  int normalized_gain( const AudioSoundmaker & target, size_t start,
                       size_t end ) const;
  bool normalize_gain( AudioSoundmaker & target, size_t start, size_t end );
  void toggle_gate( Soundmaker & maker );
  void adjust_envelope( Soundmaker & maker, AudioSoundmaker & target,
                        bool attack, int delta );
  size_t audition_boundary( AudioSoundmaker & target, bool start );
  size_t adjust_region_boundary( AudioSoundmaker & target,
                                 SampleRegion & region,
                                 const SampleRegion & parent, bool start,
                                 int delta );
  void adjust_chop_count( int delta );
  void adjust_chop_mode( int delta );
  void begin_lazy_chop( SamplerSoundmaker & target );
  void finish_lazy_chop( SamplerSoundmaker & target );
  void apply_lazy_chop( SamplerSoundmaker & target );
  void mark_lazy_chop( SamplerSoundmaker & target );
  void adjust_lazy_chop_menu( SamplerSoundmaker & target, int delta );
  bool begin_batch_stretch( SamplerSoundmaker & target );
  void handle_stretch_input( const InputState & controls,
                             Soundmaker & current );
  enum class DeleteTarget {
    None,
    Track,
    Soundmaker,
    Sequence,
    Sample,
    Chop,
    Chops,
    SelectedChops,
    File
  };

  void lock() const {
    if ( stream )
      SDL_LockAudioDevice( stream );
  }
  void unlock() const {
    if ( stream )
      SDL_UnlockAudioDevice( stream );
  }

  SDL_Window * window = nullptr;
  SDL_Renderer * renderer = nullptr;
  AudioSoundmaker preview_sound;
  std::filesystem::path preview_path;
  Soundmaker empty_soundmaker;
  Tracks tracks;
  Mixer preview_mixer;
  AudioOutput preview_output{ preview_sound, preview_mixer };
  SDL_AudioDeviceID stream = 0, preview_stream = 0;
  std::string message;
  std::vector<SDL_Gamepad *> gamepads;
  Navigation navigation;
  FileExplorer explorer{ std::filesystem::current_path() };
  ScreenRenderer screens;
  WaveformView view;
  WaveformView preview_view;
  InputMapper input_mapper;
  PhoneCapture phone_capture;
  PhoneTake phone_take;
  std::string phone_error;
  bool phone_attempted = false;

  bool running = true, popup = false, editing = false;
  bool effect_reorder_chord = false, multisampler_reorder_chord = false;
  bool preview_full_playback = false;
  bool preview_one_shot = false;
  bool preview_gated = false, preview_gated_held = false;
  bool soundmaker_one_shot = false;
  bool soundmaker_gated = false;
  int combo_audition = 0;
  AudioSoundmaker * soundmaker_gated_target = nullptr;
  bool startup_file_browser = false;
  bool replace_sample_pending = false;
  int load_option = 0;
  bool has_soundmaker = false;
  bool cherry_pick = false, cherry_pending = false, cherry_exit = false;
  bool cherry_marker_undo_valid = false, cherry_marker_undo_end = false;
  bool cherry_marker_undo_region_added = false;
  bool lazy_chop_edit = false;
  bool lazy_chop_menu = false, lazy_chop_menu_editing = false;
  size_t lazy_chop_menu_item = 0;
  bool cherry_menu = false, cherry_menu_editing = false;
  bool cherry_end_follow_playback = false;
  bool cherry_create_chops = true;
  size_t cherry_menu_item = 0, cherry_follow_end_index = 0;
  size_t cherry_start = 0, cherry_selected = 0;
  SampleRegion cherry_marker_undo_region{ 0, 0 };
  std::vector<SampleRegion> cherry_regions;
  ChopMarkerEditor chop_markers;
  std::string project_name, save_name, save_error;
  NameKeyboard name_keyboard;
  bool quit_after_save = false;
  bool sampler = false, multi_sampler = false;
  int chop_count = 2, previous_chop_count = 2;
  ChopMode chop_mode = ChopMode::Lazy;
  int item = 0;
  int multisampler_page = 0, multisampler_item = 0, multisampler_pitch = 0;
  bool multisampler_pitch_editing = false;
  int mixer_item = 0;
  int mixer_parameter = 0;
  bool mixer_editing = false;
  int effect_slot = 0;
  int effect_option = 0;
  EffectEditorStates effect_editors{};
  int bounce_target = 0;
  bool bounce_effects = true;
  int bounce_row = 0;
  bool bounce_sequence = false;
  size_t sequence_row = 0, sequence_column = 0;
  size_t sequence_step_edit_column = 0, sequence_step_edit_cursor = 0;
  size_t sequence_row_height = 14;
  size_t sequence_append_target = 0;
  size_t zoom_steps = 4 * AudioSoundmaker::ticks_per_bar;
  size_t snap_index = 2;
  size_t grid_snap_index = 2;
  bool gated_audition = false, audition_held = false;
  bool sequencer_one_shot = false;
  bool follow_playhead = false;
  bool group_edit = false;
  size_t chop_grid_cursor = 0;
  size_t combo_map_cursor = 0;
  int combo_map_value = -1;
  bool combo_map_editing = false;
  size_t combo_set = 0, combo_bank = 0;
  Page combo_return_page = Page::ChopGrid;
  std::array<Uint64, sampler_combo_pad_count> combo_pad_triggered_at{};
  std::uint8_t combo_gated_faces = 0;
  bool menu_editing = false;
  int sequencer_menu_section = 0;
  int sequencer_menu_parent_item = 0;
  int soundmaker_menu_section = 0;
  int soundmaker_menu_parent_item = 0;
  std::vector<bool> chop_selection;
  size_t chop_selection_index = 0;
  bool batch_chop_stretch = false;
  StretchMode batch_stretch_mode = StretchMode::Off;
  StretchAlgorithm batch_stretch_algorithm = StretchAlgorithm::Varispeed;
  int batch_stretch_percent = 100, batch_stretch_beats = 1;
  SoundState batch_original_state;
  bool batch_mode_mixed = false, batch_algorithm_mixed = false;
  bool batch_percent_mixed = false, batch_beats_mixed = false;
  bool event_drag = false;
  size_t drag_row = 0, drag_start = 0;
  bool sequence_marquee = false;
  bool sequence_move_held = false;
  bool sequence_note_move = false;
  bool sequence_note_moved = false;
  size_t marquee_row = 0, marquee_column = 0;
  std::vector<std::pair<size_t, size_t>> sequence_selection;
  std::vector<std::array<size_t, 3>> sequence_clipboard;
  SequenceEvents sequence_undo_events{};
  AudioSoundmaker * sequence_undo_sound = nullptr;
  size_t sequence_undo_index = 0;
  bool sequence_undo_available = false;
  SequenceEvents sequence_hold_before{};
  AudioSoundmaker * sequence_hold_sound = nullptr;
  size_t sequence_hold_index = 0;
  bool sequence_hold_undo_active = false;
  bool sequence_step_edit = false;
  bool sequence_recording = false, sequence_record_count_in = false;
  AudioSoundmaker * sequence_record_sound = nullptr;
  size_t sequence_record_index = 0, sequence_record_row = 0,
         sequence_record_start = 0, sequence_record_step = 0;
  SequenceEvents sequence_record_before{};
  std::vector<bool> sequence_step_edit_chops;
  std::vector<size_t> sequence_step_edit_lengths;
  SequenceEvents sequence_step_edit_before;
  std::array<Uint32, 4> tap_tempo_intervals{};
  size_t tap_tempo_count = 0, tap_tempo_next = 0;
  Uint32 tap_tempo_last = 0;
  bool tap_tempo_started = false;
  Menu menu = Menu::None;
  DeleteTarget delete_target = DeleteTarget::None;
  size_t delete_index = 0;
  std::vector<size_t> delete_chop_indices;
  std::string delete_prompt;
  Settings settings;
  std::future<std::string> autosave_job;
  std::uint64_t autosave_revision = 0, autosave_job_revision = 0;
  Uint32 autosave_last_change = 0, autosave_last_write = 0,
         autosave_last_playback_check = 0;
  bool autosave_dirty = false, autosave_clear_pending = false;
  bool startup_autosave_available = false;
  Uint32 switcher_last_change = 0;
  bool switcher_active = false;
  int menu_item = 0;
  int startup_item = 0;
  bool chop_edit = false;
  bool chop_split_selected = false;
  SelectControl select_control;
  AdjustmentRamp ramp;
  AdjustmentRamp cherry_seek_ramp;
  AdjustmentRamp explorer_ramp;
  AdjustmentRamp preview_seek_ramp;
  AdjustmentRamp row_ramp;
  AdjustmentRamp column_ramp;
  std::uint64_t held_input = 0;
  std::uint64_t row_input = 0;
  std::uint64_t column_input = 0;
  std::uint64_t cherry_seek_input = 0;
  std::uint64_t boundary_preview_input = 0;
  std::uint64_t explorer_input = 0;
  std::uint64_t preview_seek_input = 0;
  size_t cherry_seek_cursor = 0, cherry_cursor = 0, cherry_play_start = 0;
  size_t preview_seek_cursor = 0;
  size_t boundary_preview_cursor = 0;
};
