#pragma once

#include "adjustment_ramp.h"
#include "audio_output.h"
#include "audio_soundmaker.h"
#include "chop_marker_editor.h"
#include "controls.h"
#include "file_explorer.h"
#include "input_mapper.h"
#include "mixer.h"
#include "name_keyboard.h"
#include "navigation.h"
#include "sampler_soundmaker.h"
#include "screen_renderer.h"
#include "tracks.h"
#include "waveform_view.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class Application {
public:
  int run();

private:
  void draw_frame( SequenceView sequence );
  enum class DeleteTarget {
    None,
    Track,
    Soundmaker,
    Sequence,
    Sample,
    Chop,
    Chops,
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

  bool running = true, popup = false, editing = false;
  bool preview_full_playback = false;
  bool startup_file_browser = false;
  bool replace_sample_pending = false;
  int load_option = 0;
  bool has_soundmaker = false;
  bool cherry_pick = false, cherry_pending = false, cherry_exit = false;
  bool lazy_chop_edit = false;
  bool lazy_chop_menu = false, lazy_chop_menu_editing = false;
  size_t lazy_chop_menu_item = 0;
  bool cherry_menu = false, cherry_menu_editing = false;
  bool cherry_create_chops = false;
  size_t cherry_menu_item = 0;
  size_t cherry_start = 0, cherry_selected = 0;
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
  int mixer_control = 0;
  bool mixer_editing = false;
  int effect_slot = 0;
  int effect_option = 0;
  int bounce_target = 0;
  bool bounce_effects = true;
  int bounce_row = 0;
  bool bounce_sequence = false;
  bool limiter_editing = false;
  int compressor_parameter = 0;
  bool compressor_editing = false;
  int equalizer_band = 0;
  bool equalizer_editing = false;
  int sidechain_parameter = 0;
  bool sidechain_editing = false;
  int drive_parameter = 0;
  bool drive_editing = false;
  int clipper_parameter = 0;
  bool clipper_editing = false;
  size_t sequence_row = 0, sequence_column = 0;
  size_t sequence_row_height = 14;
  size_t sequence_append_target = 0;
  size_t zoom_steps = AudioSoundmaker::ticks_per_bar;
  size_t snap_index = 2;
  size_t grid_snap_index = 2;
  bool gated_audition = false, audition_held = false;
  bool follow_playhead = false;
  bool group_edit = false;
  bool menu_editing = false;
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
  size_t marquee_row = 0, marquee_column = 0;
  std::vector<std::pair<size_t, size_t>> sequence_selection;
  std::vector<std::array<size_t, 3>> sequence_clipboard;
  Menu menu = Menu::None;
  DeleteTarget delete_target = DeleteTarget::None;
  size_t delete_index = 0;
  std::string delete_prompt;
  Settings settings;
  int menu_item = 0;
  int startup_item = 0;
  bool chop_edit = false;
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
