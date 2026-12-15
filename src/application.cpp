#include "application.h"
#include "chop_grid_layout.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <utility>

std::filesystem::path Application::autosave_path() const {
  return std::filesystem::current_path() / "projects" / ".recovery" /
         "Autosave.samplerboy";
}

void Application::save_settings() const {
  std::ofstream saved_settings(
    std::filesystem::current_path() / ".samplerboy_settings", std::ios::trunc );
  if ( saved_settings )
    saved_settings << settings.autosave << '\n'
                   << static_cast<int>( settings.theme ) << '\n';
}

bool Application::playback_active() const {
  bool active = false;
  lock();
  for ( const auto & maker : tracks.soundmakers )
    active |=
      maker->sound().transport_playing() || maker->sound().sample_playing();
  unlock();
  if ( preview_stream ) {
    SDL_LockAudioDevice( preview_stream );
    active |= preview_sound.sample_playing();
    SDL_UnlockAudioDevice( preview_stream );
  }
  return active;
}

void Application::show_soundmaker_page() {
  if ( tracks.soundmakers.empty() ) {
    navigation.show( Page::Soundmaker );
    return;
  }
  const auto & selected = *tracks.soundmakers[tracks.selected];
  if ( selected.is_multisampler && !selected.multisampler.pads().empty() )
    navigation.show( Page::MultiSamplerGrid );
  else if ( selected.is_sampler && selected.sampler.chop_count() ) {
    chop_grid_cursor =
      selected.sampler.chop_index() ? selected.sampler.chop_index() - 1 : 0;
    chop_grid_cursor =
      std::min( chop_grid_cursor, selected.sampler.chop_count() - 1 );
    navigation.show( Page::ChopGrid );
  } else
    navigation.show( Page::Soundmaker );
}

void Application::show_sampler_main_page( Soundmaker & current ) {
  lock();
  while ( current.sampler.chop_index() )
    current.sampler.select_chop( -1 );
  view.reset( current.sampler.frames() );
  view.fit( current.sampler.start(), current.sampler.end() );
  unlock();
  item = 0;
  navigation.show( Page::Soundmaker );
}

void Application::clear_autosave() {
  auto path = autosave_path();
  for ( const auto * suffix : { "", ".bak", ".tmp" } ) {
    auto file = path;
    file += suffix;
    std::error_code ignored;
    std::filesystem::remove( file, ignored );
  }
  std::error_code ignored;
  std::filesystem::remove( path.parent_path(), ignored );
  startup_autosave_available = false;
  autosave_clear_pending = false;
}

int Application::run() {
  SDL_SetMainReady();
  if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO ) != 0 ) {
    SDL_Log( "SDL initialization failed: %s", SDL_GetError() );
    return 1;
  }
#ifdef __linux__
  constexpr Uint32 window_flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
#else
  constexpr Uint32 window_flags = 0;
#endif
  if ( !SDL_CreateWindowAndRenderer( "Samplerboy", 640, 480, window_flags,
                                     &window, &renderer ) ) {
    SDL_Log( "Window creation failed: %s", SDL_GetError() );
    SDL_Quit();
    return 1;
  }
  stream = open_audio_output( tracks );
  preview_stream = open_audio_output( preview_output );
  message = stream ? "" : std::string( "Audio unavailable: " ) + SDL_GetError();
  if ( stream )
    SDL_PauseAudioDevice( stream, 0 );
  if ( preview_stream )
    SDL_PauseAudioDevice( preview_stream, 0 );
  navigation.show( Page::Startup );
  project_name =
    new_project_name( std::filesystem::current_path() / "projects" );
  std::ifstream saved_settings( std::filesystem::current_path() /
                                ".samplerboy_settings" );
  int autosave_enabled = 1;
  if ( saved_settings >> autosave_enabled )
    settings.autosave = autosave_enabled != 0;
  int theme_id = -1;
  if ( saved_settings >> theme_id && theme_id >= 0 && theme_id <= 1 )
    settings.theme = static_cast<ThemeId>( theme_id );
  set_active_theme( settings.theme );
  std::error_code autosave_error;
  startup_autosave_available =
    std::filesystem::exists( autosave_path(), autosave_error ) &&
    !autosave_error;
  autosave_last_change = autosave_last_write = SDL_GetTicks();

  while ( running ) {
    update_phone_capture();
    size_t repeat_count = 0;
    auto repeat_events = input_mapper.repeats( SDL_GetTicks(), repeat_count );
    for ( size_t i = 0; i < repeat_count; ++i )
      SDL_PushEvent( &repeat_events[i] );
    SDL_Event event;
    while ( SDL_PollEvent( &event ) ) {
      Soundmaker & current = tracks.soundmakers.empty()
                               ? empty_soundmaker
                               : *tracks.soundmakers[tracks.selected];
      auto & audio_sound = current.audio;
      auto & sampler_sound = current.sampler;
      auto & timeline = current.sound();
      auto & mixer = *tracks.tracks[0];
      AudioSoundmaker & sound = timeline;
      AudioSoundmaker & edit_sound = current.edit_sound();
      if ( event.type == SDL_EVENT_QUIT )
        running = false;
      if ( event.type == SDL_EVENT_GAMEPAD_ADDED ) {
        if ( auto * gamepad = SDL_OpenGamepad( event.cdevice.which ) )
          gamepads.push_back( gamepad );
      }
      const InputState controls = input_mapper.map( event );
      const bool keydown = controls.keydown, buttondown = controls.buttondown;
      if ( settings.autosave && ( keydown || buttondown ) ) {
        ++autosave_revision;
        autosave_dirty = true;
        autosave_last_change = SDL_GetTicks();
      }
      const std::uint64_t input = controls.id;
      const bool up = controls.up, down = controls.down, left = controls.left,
                 right = controls.right, confirm = controls.confirm,
                 confirm_up = controls.confirm_up, back = controls.back,
                 trigger = controls.trigger, cancel_save = controls.cancel_save,
                 y = controls.y, start = controls.start,
                 select = controls.select, select_up = controls.select_up,
                 zoom_in = controls.zoom_in, zoom_out = controls.zoom_out,
                 r2 = controls.r2;
      const bool repeat_up = controls.repeat_up;
      const bool repeat_down = controls.repeat_down;
      const bool repeat_left = controls.repeat_left;
      const bool repeat_right = controls.repeat_right;
      if ( confirm_up && navigation.page() != Page::TrackEffects )
        effect_reorder_chord = false;
      if ( controls.focus_lost || controls.gamepad_removed ) {
        effect_reorder_chord = false;
        multisampler_reorder_chord = false;
      }
      if ( confirm_up && ( navigation.page() != Page::Soundmaker ||
                           !multi_sampler || multisampler_page != 0 ) )
        multisampler_reorder_chord = false;
      if ( ( input && input == held_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        ramp.release();
        held_input = 0;
      }
      if ( boundary_preview_input &&
           ( ( input && input == boundary_preview_input &&
               ( event.type == SDL_EVENT_KEY_UP ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
             sdl_window_focus_lost( event ) ||
             event.type == SDL_EVENT_GAMEPAD_REMOVED ) ) {
        boundary_preview_input = 0;
        lock();
        edit_sound.seek( boundary_preview_cursor );
        unlock();
      }
      if ( ( input && input == row_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        row_ramp.release();
        row_input = 0;
      }
      if ( ( input && input == column_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        column_ramp.release();
        column_input = 0;
      }
      if ( ( input && input == cherry_seek_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        cherry_seek_ramp.release();
        cherry_seek_input = 0;
        if ( cherry_pick || lazy_chop_edit ) {
          lock();
          sound.seek( cherry_cursor );
          unlock();
        }
      }
      if ( ( input && input == explorer_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        explorer_ramp.release();
        explorer_input = 0;
      }
      if ( ( input && input == preview_seek_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        preview_seek_ramp.release();
        preview_seek_input = 0;
      }
      if ( confirm_up || sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        if ( event_drag )
          ramp.release();
        event_drag = false;
        if ( !confirm_up ) {
          sequence_move_held = false;
          sequence_note_move = false;
          sequence_note_moved = false;
        }
      }
      if ( select && !sequence_step_edit &&
           navigation.page() != Page::Startup && !lazy_chop_edit &&
           navigation.page() != Page::TimeStretch && !select_control.held() ) {
        select_control.press( SDL_GetTicks() );
        ramp.release();
        held_input = 0;
      }
      if ( select_up && navigation.page() == Page::ChopSelection &&
           !lazy_chop_edit ) {
        select_control.release( SDL_GetTicks(), menu );
        menu_item = 0;
        menu_editing = false;
      } else if ( select_up && !sequence_step_edit &&
                  navigation.page() != Page::Startup && !lazy_chop_edit &&
                  navigation.page() != Page::TimeStretch &&
                  select_control.release( SDL_GetTicks(), menu ) ) {
        if ( chop_edit )
          chop_count = previous_chop_count;
        chop_edit = false;
        menu_editing = false;
        menu_item = 0;
        if ( menu == Menu::Page && navigation.page() == Page::ChopGrid &&
             current.is_sampler &&
             current.sampler.chop_display_order_randomized() )
          menu_item = 2;
        if ( menu == Menu::Page && navigation.page() == Page::Soundmaker )
          soundmaker_menu_section = 0;
        if ( navigation.page() == Page::Sequencer )
          sequencer_menu_section = 0;
      }
      if ( select_up && cherry_pick ) {
        menu = Menu::None;
        cherry_menu = true;
        cherry_menu_editing = false;
        cherry_menu_item = 0;
      } else if ( select_up && lazy_chop_edit ) {
        lazy_chop_menu = !lazy_chop_menu;
        lazy_chop_menu_editing = false;
        lazy_chop_menu_item = 0;
        ramp.release();
        held_input = 0;
        if ( lazy_chop_menu &&
             chop_markers.selected() >= chop_markers.markers().size() )
          chop_markers.select( chop_markers.markers().size() - 1 );
        if ( lazy_chop_menu ) {
          cherry_cursor = chop_markers.markers()[chop_markers.selected()];
          cherry_seek_cursor = cherry_cursor;
          cherry_seek_ramp.release();
          cherry_seek_input = 0;
        }
      }
      if ( sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED )
        select_control.cancel();
      if ( start && r2 && navigation.page() == Page::Sequencer &&
           has_soundmaker && menu == Menu::None && !popup ) {
        if ( sequence_recording || sequence_record_count_in ) {
          finish_sequence_recording();
          if ( sequence_record_count_in ) {
            lock();
            tracks.cancel_transport_count_in();
            tracks.set_metronome_mode( tracks.metronome_mode() );
            unlock();
          }
          sequence_recording = sequence_record_count_in = false;
          message = "Recording stopped";
        } else {
          lock();
          const bool playing = sound.transport_playing();
          if ( !playing )
            tracks.start_transport_count_in();
          unlock();
          sequence_record_count_in = !playing;
          sequence_recording = playing;
          message = playing ? "Recording started" : "Count-in: 4 beats";
        }
      } else if ( start ) {
        const bool cancel_count_in = sequence_record_count_in;
        finish_sequence_recording();
        if ( sequence_record_count_in ) {
          lock();
          tracks.cancel_transport_count_in();
          tracks.set_metronome_mode( tracks.metronome_mode() );
          unlock();
        }
        sequence_recording = sequence_record_count_in = false;
        if ( !cancel_count_in ) {
          lock();
          tracks.toggle_transport();
          unlock();
        }
      }
      const bool release =
        controls.released ||
        ( navigation.page() == Page::ComboPads && controls.combo_up );
      if ( release ) {
        if ( navigation.page() == Page::ComboPads && controls.combo_up &&
             soundmaker_gated_target ) {
          combo_gated_faces &= static_cast<std::uint8_t>(
            ~( 1u << static_cast<unsigned>( controls.combo_face ) ) );
          if ( !combo_gated_faces ) {
            lock();
            soundmaker_gated_target->stop_audition();
            soundmaker_gated_target = nullptr;
            unlock();
          }
        } else if ( soundmaker_gated_target && controls.released ) {
          lock();
          soundmaker_gated_target->stop_audition();
          soundmaker_gated_target = nullptr;
          combo_gated_faces = 0;
          unlock();
        }
        if ( audition_held && gated_audition ) {
          lock();
          sound.stop_audition();
          unlock();
        }
        audition_held = false;
        if ( preview_stream && preview_gated_held ) {
          SDL_LockAudioDevice( preview_stream );
          preview_seek_cursor = preview_sound.play_position();
          preview_sound.stop();
          SDL_UnlockAudioDevice( preview_stream );
          preview_full_playback = false;
          preview_gated_held = false;
        }
        if ( preview_stream && ( ( navigation.page() != Page::FileExplorer &&
                                   navigation.page() != Page::PhoneSample ) ||
                                 sdl_window_focus_lost( event ) ||
                                 event.type == SDL_EVENT_GAMEPAD_REMOVED ) ) {
          SDL_LockAudioDevice( preview_stream );
          preview_sound.stop();
          SDL_UnlockAudioDevice( preview_stream );
          preview_full_playback = false;
          preview_gated_held = false;
        }
        lock();
        if ( sdl_window_focus_lost( event ) ||
             event.type == SDL_EVENT_GAMEPAD_REMOVED ||
             ( navigation.page() != Page::Soundmaker &&
               navigation.page() != Page::ChopGrid &&
               navigation.page() != Page::ComboPads &&
               navigation.page() != Page::ComboMap &&
               navigation.page() != Page::ComboChopPicker &&
               navigation.page() != Page::MultiSamplerGrid &&
               navigation.page() != Page::Sequencer && !lazy_chop_edit ) )
          for ( auto & maker : tracks.soundmakers )
            maker->sound().release();
        unlock();
      }
      const bool combo_page = navigation.page() == Page::ComboPads ||
                              navigation.page() == Page::ComboMap ||
                              navigation.page() == Page::ComboChopPicker;
      if ( !combo_page && !sequence_step_edit && !cherry_pick &&
           !lazy_chop_edit && r2 &&
           ( up || down || repeat_up || repeat_down ) && menu == Menu::None &&
           !popup && !select_control.held() ) {
        switcher_active = true;
        switcher_last_change = SDL_GetTicks();
        lock();
        bool changed = tracks.select_soundmaker( down || repeat_down ? 1 : -1 );
        unlock();
        if ( changed ) {
          if ( soundmaker_gated_target ) {
            lock();
            soundmaker_gated_target->stop_audition();
            unlock();
            soundmaker_gated_target = nullptr;
            combo_gated_faces = 0;
          }
          chop_selection.clear();
          auto & selected = *tracks.soundmakers[tracks.selected];
          if ( !selected.is_sampler || selected.group != current.group )
            group_edit = false;
          sampler = selected.is_sampler;
          multi_sampler = selected.is_multisampler || selected.is_chromatic;
          multisampler_page = 0;
          multisampler_item = 0;
          editing = event_drag = false;
          item = 0;
          sequence_row = 0;
          sequence_marquee = false;
          sequence_move_held = false;
          sequence_note_move = false;
          sequence_note_moved = false;
          sequence_selection.clear();
          sequence_clipboard.clear();
          if ( navigation.page() == Page::MultiSamplerGrid ) {
            if ( selected.is_multisampler &&
                 !selected.multisampler.pads().empty() )
              navigation.show( Page::MultiSamplerGrid );
            else
              show_soundmaker_page();
          } else if ( navigation.page() == Page::Soundmaker ||
                      navigation.page() == Page::ChopGrid ||
                      navigation.page() == Page::ComboPads ||
                      navigation.page() == Page::ComboMap ||
                      navigation.page() == Page::ComboChopPicker )
            show_soundmaker_page();
          view.reset( selected.edit_sound().frames() );
          if ( sampler )
            view.fit( selected.edit_sound().start(),
                      selected.edit_sound().end() );
          if ( multi_sampler )
            view.fit( selected.edit_sound().start(),
                      selected.edit_sound().end() );
          screens.reset();
        }
        continue;
      }
      if ( !sequence_step_edit && !popup && !editing && menu == Menu::None &&
           !select_control.held() && !lazy_chop_edit ) {
        const Page previous_page = navigation.page();
        if ( previous_page != Page::ComboPads &&
             previous_page != Page::ComboMap &&
             previous_page != Page::ComboChopPicker )
          navigation.handle( event );
        if ( previous_page != Page::Soundmaker &&
             navigation.page() == Page::Soundmaker )
          show_soundmaker_page();
      } else if ( event.type == SDL_EVENT_KEY_UP ||
                  event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                  sdl_window_focus_lost( event ) ||
                  event.type == SDL_EVENT_GAMEPAD_REMOVED )
        navigation.handle( event );
      if ( navigation.page() != Page::Soundmaker &&
           navigation.page() != Page::ChopGrid &&
           navigation.page() != Page::MultiSamplerGrid )
        group_edit = false;
      if ( y && menu == Menu::None && !popup && !cherry_pick &&
           !lazy_chop_edit && current.is_multisampler &&
           ( navigation.page() == Page::Soundmaker ||
             navigation.page() == Page::MultiSamplerGrid ) ) {
        if ( navigation.page() == Page::Soundmaker )
          navigation.show( Page::MultiSamplerGrid );
        else {
          multisampler_page = 0;
          multisampler_item =
            static_cast<int>( current.multisampler.active_pad() ) + 1;
          navigation.show( Page::Soundmaker );
        }
        continue;
      }
      if ( y && menu == Menu::None && !popup && !cherry_pick &&
           !lazy_chop_edit && current.is_sampler &&
           current.sampler.chop_count() &&
           ( navigation.page() == Page::Soundmaker ||
             navigation.page() == Page::ChopGrid ) ) {
        if ( navigation.page() == Page::Soundmaker ) {
          chop_grid_cursor =
            current.sampler.chop_index() ? current.sampler.chop_index() - 1 : 0;
          navigation.show( Page::ChopGrid );
        } else {
          show_sampler_main_page( current );
        }
        continue;
      }
      if ( cancel_save &&
           ( navigation.page() == Page::Soundmaker ||
             navigation.page() == Page::ChopGrid ) &&
           menu == Menu::None && !cherry_pick && !lazy_chop_edit &&
           has_soundmaker ) {
        if ( current.is_sampler &&
             tracks.sampler_group_size( current.group ) > 1 ) {
          group_edit = !group_edit;
          message =
            group_edit ? "Editing sampler group" : "Editing one sampler";
        } else {
          group_edit = false;
          message = "Assign this sampler to a group first";
        }
        if ( group_edit && item < 2 ) {
          editing = false;
          ramp.release();
          held_input = 0;
        }
      }
      if ( navigation.modifier() )
        continue;
      if ( navigation.page() == Page::FileExplorer && r2 &&
           ( left || right || repeat_left || repeat_right ) &&
           menu == Menu::None && !popup && !select_control.held() ) {
        if ( explorer.cycle_tab( right || repeat_right ? 1 : -1 ) )
          message.clear();
        else
          message = explorer.favorite_count() ? explorer.message()
                                              : "No favorite locations";
        explorer_ramp.release();
        explorer_input = 0;
        continue;
      }
      if ( navigation.page() == Page::Sequencer && !sequence_step_edit &&
           has_soundmaker && r2 &&
           ( left || right || repeat_left || repeat_right ) &&
           menu == Menu::None && !select_control.held() ) {
        lock();
        tracks.change_sequence( right || repeat_right ? 1 : -1 );
        unlock();
        event_drag = false;
        sequence_marquee = false;
        sequence_move_held = false;
        sequence_note_move = false;
        sequence_note_moved = false;
        sequence_selection.clear();
        column_ramp.release();
        column_input = 0;
        continue;
      }
      if ( menu != Menu::None ) {
        handle_menu_input( controls, current );
        continue;
      }
      if ( select || select_up || select_control.held() )
        continue;
      if ( navigation.page() == Page::Sequencer ) {
        handle_sequencer_input( controls, current );
      } else if ( navigation.page() == Page::TrackEffects ||
                  navigation.page() == Page::EffectSelector ||
                  navigation.page() == Page::Limiter ||
                  navigation.page() == Page::Compressor ||
                  navigation.page() == Page::Sidechain ||
                  navigation.page() == Page::Drive ||
                  navigation.page() == Page::Clipper ||
                  navigation.page() == Page::Maximizer ||
                  navigation.page() == Page::Reverb ||
                  navigation.page() == Page::Equalizer ||
                  navigation.page() == Page::EffectsMixer ) {
        handle_effects_input( controls );
      } else if ( navigation.page() == Page::Startup ) {
        handle_startup_input( controls );
      } else if ( navigation.page() == Page::PhoneSample ) {
        handle_phone_input( controls );
      } else if ( navigation.page() == Page::FileExplorer ) {
        handle_file_explorer_input( controls, current );
      } else if ( navigation.page() == Page::Chop ) {
        handle_chop_input( controls, current );
      } else if ( navigation.page() == Page::ChopGrid ) {
        handle_chop_grid_input( controls, current );
      } else if ( navigation.page() == Page::ComboPads ) {
        handle_combo_pads_input( controls, current );
      } else if ( navigation.page() == Page::ComboMap ) {
        handle_combo_map_input( controls, current );
      } else if ( navigation.page() == Page::ComboChopPicker ) {
        handle_combo_chop_picker_input( controls, current );
      } else if ( navigation.page() == Page::MultiSamplerGrid ) {
        handle_multisampler_grid_input( controls, current );
      } else if ( navigation.page() == Page::ChopSelection ) {
        if ( back ) {
          batch_chop_stretch = false;
          show_soundmaker_page();
          message = "Chop selection kept";
        } else {
          if ( !chop_selection.empty() ) {
            const size_t columns =
              chop_grid_column_count( chop_selection.size() );
            size_t cursor =
              current.sampler.chop_display_index( chop_selection_index );
            cursor = std::min( cursor, chop_selection.size() - 1 );
            if ( ( left || repeat_left ) && cursor )
              --cursor;
            else if ( ( right || repeat_right ) &&
                      cursor + 1 < chop_selection.size() )
              ++cursor;
            else if ( ( up || repeat_up ) && cursor >= columns )
              cursor -= columns;
            else if ( ( down || repeat_down ) &&
                      cursor + columns < chop_selection.size() )
              cursor += columns;
            chop_selection_index =
              current.sampler.chop_at_display_index( cursor );
          }
          if ( confirm && chop_selection_index < chop_selection.size() )
            chop_selection[chop_selection_index] =
              !chop_selection[chop_selection_index];
          else if ( y ) {
            const bool select_all =
              std::find( chop_selection.begin(), chop_selection.end(),
                         false ) != chop_selection.end();
            std::fill( chop_selection.begin(), chop_selection.end(),
                       select_all );
          } else if ( trigger &&
                      chop_selection_index < current.sampler.chop_count() ) {
            auto & sampler_sound = current.sampler;
            const size_t target = chop_selection_index + 1;
            lock();
            while ( sampler_sound.chop_index() != target )
              sampler_sound.select_chop(
                sampler_sound.chop_index() < target ? 1 : -1 );
            unlock();
            const auto & region = sampler_sound.chops()[chop_selection_index];
            const auto positions = sampler_sound.play_positions();
            const bool playing_selected = std::any_of(
              positions.begin(), positions.end(), [&]( size_t position ) {
                return position >= region.first && position < region.second;
              } );
            if ( soundmaker_gated ) {
              sampler_sound.press();
              soundmaker_gated_target = &sampler_sound;
            } else if ( soundmaker_one_shot || !playing_selected )
              sampler_sound.press();
            else
              sampler_sound.stop_audition();
          }
        }
      } else if ( navigation.page() == Page::TimeStretch ) {
        handle_stretch_input( controls, current );
      } else if ( navigation.page() == Page::Soundmaker &&
                  current.is_multisampler && has_soundmaker && back ) {
        navigation.show( Page::MultiSamplerGrid );
      } else if ( navigation.page() == Page::Soundmaker &&
                  current.is_multisampler && multisampler_page == 0 &&
                  has_soundmaker ) {
        handle_multisampler_input( controls, current );
      } else if ( navigation.page() == Page::Soundmaker ) {
        if ( handle_soundmaker_input( controls, current ) )
          continue;
      } else if ( navigation.page() == Page::Bounce && has_soundmaker ) {
        handle_bounce_input( controls );
        continue;
      }
    }
    if ( sequence_record_count_in && !tracks.soundmakers.empty() ) {
      lock();
      auto & count_in_sound = tracks.soundmakers.front()->sound();
      const bool count_in_done = !count_in_sound.count_in_remaining();
      unlock();
      if ( count_in_done ) {
        sequence_record_count_in = false;
        lock();
        tracks.set_metronome_mode( tracks.metronome_mode() );
        tracks.toggle_transport();
        unlock();
        sequence_recording = true;
        message = "Recording started";
      }
    }
    Soundmaker & current = tracks.soundmakers.empty()
                             ? empty_soundmaker
                             : *tracks.soundmakers[tracks.selected];
    auto & audio_sound = current.audio;
    auto & sampler_sound = current.sampler;
    auto & mixer = *tracks.tracks[0];
    AudioSoundmaker & sound = current.sound();
    AudioSoundmaker & edit_sound = current.edit_sound();
    const bool preview_seek_selected =
      !explorer.entries().empty() &&
      explorer.entries()[explorer.selected()].path() == preview_path;
    if ( navigation.page() == Page::FileExplorer && !popup &&
         menu == Menu::None && !select_control.held() &&
         !navigation.modifier() ) {
      int delta = explorer_ramp.poll( SDL_GetTicks() );
      if ( delta )
        explorer.move( delta );
    } else {
      explorer_ramp.release();
      explorer_input = 0;
    }
    if ( navigation.page() == Page::FileExplorer && preview_seek_selected &&
         !popup && menu == Menu::None && !select_control.held() &&
         !navigation.modifier() && preview_seek_input ) {
      int delta = preview_seek_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        const size_t step = std::max<size_t>( 1, preview_view.length() / 312 );
        SDL_LockAudioDevice( preview_stream );
        if ( preview_sound.sample_playing() ) {
          preview_seek_cursor = preview_sound.play_position();
          preview_sound.stop();
        }
        preview_full_playback = false;
        preview_gated_held = false;
        preview_seek_cursor =
          seek_sample( preview_sound, preview_seek_cursor, delta, step, 0,
                       preview_sound.frames(), false, false );
        SDL_UnlockAudioDevice( preview_stream );
      }
    }
    if ( ( cherry_pick || lazy_chop_edit ) && !input_mapper.r2_held() ) {
      int delta = cherry_seek_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        const size_t step = std::max<size_t>( 1, view.length() / 312 );
        const size_t low = lazy_chop_edit ? sound.start() : 0;
        const size_t high = lazy_chop_edit ? sound.end() : sound.frames();
        lock();
        cherry_cursor =
          seek_sample( sound, cherry_seek_cursor, delta, step, low, high );
        unlock();
        cherry_seek_cursor = cherry_cursor;
      }
    }
    if ( !cherry_pick && !lazy_chop_edit &&
         navigation.page() != Page::TimeStretch &&
         navigation.page() != Page::Startup &&
         select_control.update( SDL_GetTicks(), menu ) ) {
      if ( chop_edit )
        chop_count = previous_chop_count;
      chop_edit = false;
      menu_editing = false;
      menu_item = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::None &&
         !select_control.held() && !navigation.modifier() ) {
      int delta = row_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        const SequenceEvents before =
          ( sequence_move_held && !sequence_selection.empty() ) || event_drag
            ? sound.sequence_state()
            : SequenceEvents{};
        if ( sequence_move_held && !sequence_selection.empty() ) {
          const int direction = delta > 0 ? 1 : -1;
          for ( int i = 0; i < std::abs( delta ); ++i ) {
            if ( !translate_sequence_events( sound, sequence_selection,
                                             direction, 0 ) )
              break;
            sequence_row = static_cast<size_t>(
              std::clamp( static_cast<int>( sequence_row ) + direction, 0,
                          static_cast<int>( sound.sequence_rows() ) - 1 ) );
            if ( sequence_marquee )
              marquee_row = static_cast<size_t>(
                std::clamp( static_cast<int>( marquee_row ) + direction, 0,
                            static_cast<int>( sound.sequence_rows() ) - 1 ) );
          }
        } else
          move_sequence_rows( sound, sequence_row, delta, event_drag, drag_row,
                              drag_start );
        if ( ( sequence_move_held && !sequence_selection.empty() ) ||
             event_drag )
          save_sequence_undo( sound, before );
        unlock();
      }
    } else {
      row_ramp.release();
      row_input = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::None &&
         !select_control.held() && !navigation.modifier() ) {
      int delta = column_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        const bool track_undo =
          ( sequence_move_held && !sequence_selection.empty() ) || event_drag;
        const SequenceEvents before =
          track_undo ? sound.sequence_state() : SequenceEvents{};
        const size_t snap = snap_options[snap_index].ticks;
        if ( sequence_move_held && !sequence_selection.empty() ) {
          const int direction = delta > 0 ? 1 : -1;
          for ( int i = 0; i < std::abs( delta ); ++i ) {
            const size_t step =
              move_sequence_column( sequence_column, direction, snap );
            const int shift =
              static_cast<int>( step ) - static_cast<int>( sequence_column );
            if ( !translate_sequence_events( sound, sequence_selection, 0,
                                             shift ) )
              break;
            sequence_column = step;
            if ( sequence_marquee )
              marquee_column = static_cast<size_t>( std::clamp(
                static_cast<int>( marquee_column ) + shift, 0,
                static_cast<int>( AudioSoundmaker::sequence_length ) - 1 ) );
          }
        } else {
          sequence_column =
            std::max( event_drag ? drag_start : size_t( 0 ),
                      move_sequence_column( sequence_column, delta, snap ) );
          if ( event_drag )
            sequence_column = resize_snapped_event( sound, drag_row, drag_start,
                                                    sequence_column, snap );
        }
        if ( track_undo )
          save_sequence_undo( sound, before );
        unlock();
      }
    } else {
      column_ramp.release();
      column_input = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::Page &&
         menu_editing && ( menu_item == 0 || menu_item == 3 ) ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 )
          tracks.adjust_tempo( delta );
        else
          tracks.adjust_sequence_bars( delta );
        unlock();
      }
    }
    if ( chop_edit && ( menu == Menu::Page || menu == Menu::None ) &&
         navigation.page() == Page::Chop ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_chop_count( delta );
    }
    if ( menu_editing && menu_item == 0 &&
         ( menu == Menu::Page || menu == Menu::None ) &&
         navigation.page() == Page::Chop ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_chop_mode( delta );
    }
    if ( navigation.page() == Page::TimeStretch && batch_chop_stretch &&
         menu_editing &&
         ( menu_item == 0 || menu_item == 2 || menu_item == 3 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 ) {
          const int type = batch_stretch_mode == StretchMode::Off       ? 0
                           : batch_stretch_mode == StretchMode::Percent ? 1
                                                                        : 2;
          const int next = std::clamp( type + delta, 0, 2 );
          batch_stretch_mode = next == 0   ? StretchMode::Off
                               : next == 1 ? StretchMode::Percent
                                           : StretchMode::Beats;
          batch_mode_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, true, false, false,
                false );
        } else if ( batch_stretch_mode == StretchMode::Beats ) {
          int beats = batch_stretch_beats;
          if ( menu_item == 2 )
            beats += delta * 4;
          else
            beats += delta;
          batch_stretch_beats = std::clamp( beats, 1, 16 );
          batch_beats_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, false, false, false,
                true );
        } else {
          batch_stretch_percent =
            std::clamp( batch_stretch_percent + delta, 25, 400 );
          batch_percent_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, false, false, true,
                false );
        }
        unlock();
      }
    } else if ( navigation.page() == Page::TimeStretch && menu_editing &&
                ( menu_item == 0 || menu_item == 2 || menu_item == 3 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 )
          adjust_stretch_type( edit_sound, delta );
        else if ( menu_item == 3 )
          adjust_stretch_beats( edit_sound, delta );
        else if ( edit_sound.stretch_mode() == StretchMode::Beats )
          adjust_stretch_bars( edit_sound, delta );
        else
          adjust_stretch_percent( edit_sound, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing &&
         ( item == 6 || item == 7 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_envelope( current, *target, item == 6, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing && item == 8 ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_gain( current, *target, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing && item == 9 ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_tone( current, *target, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing && item == 11 ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_pan( current, *target, delta );
        unlock();
      }
    }
    if ( event_drag && navigation.page() == Page::Sequencer &&
         menu == Menu::None ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        size_t target = std::max(
          drag_start, move_sequence_column( sequence_column, delta,
                                            snap_options[snap_index].ticks ) );
        lock();
        sequence_column = resize_snapped_event(
          sound, drag_row, drag_start, target, snap_options[snap_index].ticks );
        unlock();
      }
    }
    if ( lazy_chop_edit && lazy_chop_menu && lazy_chop_menu_editing ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_lazy_chop_menu( sampler_sound, delta );
    }
    if ( cherry_pick && cherry_menu && cherry_menu_editing &&
         cherry_menu_item < 3 && cherry_regions.size() ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        if ( cherry_menu_item == 0 ) {
          cherry_selected = static_cast<size_t>( std::clamp<long long>(
            static_cast<long long>( cherry_selected ) + delta, 0,
            static_cast<long long>( cherry_regions.size() - 1 ) ) );
          const auto & region = cherry_regions[cherry_selected];
          view.fit( region.first, region.second );
        } else {
          auto & region = cherry_regions[cherry_selected];
          adjust_region_boundary( sound, region, { 0, sound.frames() },
                                  cherry_menu_item == 1, delta );
          view.follow( cherry_menu_item == 1 ? region.first : region.second );
        }
      }
    }
    if ( editing && ( !group_edit || item >= 2 ) && ( item < 2 || item == 3 ) &&
         navigation.page() == Page::Soundmaker ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( item == 0 )
          adjust_range( current, true, view.scale( delta ) );
        else if ( item == 1 )
          adjust_range( current, false, view.scale( delta ) );
        else
          adjust_pitch( current, delta );
        unlock();
        if ( item < 2 ) {
          boundary_preview_cursor = audition_boundary( edit_sound, item == 0 );
          boundary_preview_input = held_input;
        }
      }
    }
    SequenceView sequence{};
    if ( navigation.page() == Page::Soundmaker ||
         navigation.page() == Page::ChopGrid ||
         navigation.page() == Page::ComboPads ||
         navigation.page() == Page::ComboMap ||
         navigation.page() == Page::ComboChopPicker ||
         navigation.page() == Page::MultiSamplerGrid ||
         navigation.page() == Page::TimeStretch ||
         ( navigation.page() == Page::Chop && lazy_chop_edit ) ) {
      lock();
      sequence.playing = sound.transport_playing();
      sequence.sample_playing = edit_sound.sample_playing();
      sequence.sample_position = edit_sound.play_position();
      sequence.sample_positions = edit_sound.play_positions();
      unlock();
      if ( cherry_pick || lazy_chop_edit ) {
        if ( cherry_pick && cherry_end_follow_playback &&
             cherry_follow_end_index < cherry_regions.size() ) {
          cherry_cursor = sequence.sample_position;
          auto & region = cherry_regions[cherry_follow_end_index];
          region.second =
            std::clamp( cherry_cursor, region.first + 1, sound.frames() );
          sound.set_cherry_regions( cherry_regions );
          if ( !sequence.sample_playing )
            cherry_end_follow_playback = false;
        }
        if ( cherry_seek_input ||
             ( cherry_pick && cherry_menu && !cherry_end_follow_playback ) ||
             ( lazy_chop_edit && lazy_chop_menu &&
               ( !sequence.sample_playing || boundary_preview_input ) ) ) {
          sequence.sample_position = cherry_cursor;
          sequence.sample_positions = { sequence.sample_position };
        } else
          cherry_cursor = sequence.sample_position;
      }
      if ( boundary_preview_input &&
           ( navigation.page() == Page::Soundmaker ||
             ( navigation.page() == Page::Chop && lazy_chop_edit ) ) ) {
        sequence.sample_position = boundary_preview_cursor;
        sequence.sample_positions = { sequence.sample_position };
        sequence.sample_playing = true;
      }
      if ( ( cherry_pick || lazy_chop_edit ) &&
           !( cherry_pick && cherry_menu ) )
        view.anchor( sequence.sample_position, 25 );
    }
    if ( navigation.page() == Page::Sequencer ) {
      lock();
      sequence.playing = sound.transport_playing();
      sequence.recording = sequence_recording;
      sequence.record_count_in = sequence_record_count_in;
      sequence.record_count_in_step = sound.play_step();
      sequence.metronome = tracks.metronome_mode();
      sequence.metronome_volume = tracks.metronome_volume();
      sequence.gated_audition = gated_audition;
      sequence.one_shot_audition = sequencer_one_shot;
      sequence.follow_playhead = follow_playhead;
      sequence.play_step = sound.play_step();
      sequence.record_count_in_step =
        sequence_record_count_in
          ? AudioSoundmaker::ticks_per_bar -
              tracks.soundmakers.front()->sound().count_in_remaining()
          : 0;
      sequence.tempo = sound.tempo();
      sequence.bars = sound.sequence_bars();
      sequence.index = sound.sequence_index();
      sequence.count = sound.sequence_count();
      sequence.append_target = sequence_append_target;
      sequence.rows = has_soundmaker ? sound.sequence_rows() : 0;
      sequence.selected_events = sequence_selection;
      sequence.marquee = sequence_marquee;
      sequence.marquee_row = marquee_row;
      sequence.marquee_column = marquee_column;
      if ( has_soundmaker )
        sequence.onion_events =
          sequence_onion_events( tracks, tracks.selected );
      if ( sequence.rows )
        sequence_row = std::min( sequence_row, sequence.rows - 1 );
      for ( size_t row = 0; row < sequence.rows; ++row )
        sequence.steps[row] = sound.sequence_events( row );
      if ( multi_sampler )
        for ( size_t row = 0; row < sequence.rows; ++row )
          if ( const auto * pad = current.row_sampler().pad( row ) )
            sequence.row_names[row] = pad->name.substr( 0, 4 );
      unlock();
      zoom_steps = std::min( zoom_steps, static_cast<size_t>( sequence.bars ) *
                                           AudioSoundmaker::ticks_per_bar );
    }
    draw_frame( sequence );
    const Uint32 now = SDL_GetTicks();
    if ( autosave_job.valid() && autosave_job.wait_for( std::chrono::seconds(
                                   0 ) ) == std::future_status::ready ) {
      const std::string error = autosave_job.get();
      if ( error.empty() ) {
        startup_autosave_available = true;
        autosave_last_write = now;
        if ( autosave_job_revision == autosave_revision )
          autosave_dirty = false;
      } else
        message = "Autosave failed: " + error;
      if ( autosave_clear_pending )
        clear_autosave();
    }
    if ( settings.autosave && autosave_dirty && !autosave_job.valid() &&
         now - autosave_last_change >= 15000 &&
         now - autosave_last_write >= 60000 &&
         now - autosave_last_playback_check >= 250 ) {
      autosave_last_playback_check = now;
      if ( !playback_active() ) {
        Project snapshot = snapshot_project();
        const auto path = autosave_path();
        autosave_job_revision = autosave_revision;
        autosave_job =
          std::async( std::launch::async,
                      [snapshot = std::move( snapshot ), path]() mutable {
                        std::string error;
                        save_project( path, snapshot, error );
                        return error;
                      } );
      }
    }
  }
  if ( autosave_job.valid() ) {
    const std::string error = autosave_job.get();
    if ( !error.empty() )
      SDL_Log( "Autosave failed: %s", error.c_str() );
  }
  if ( autosave_clear_pending )
    clear_autosave();
  if ( stream )
    SDL_CloseAudioDevice( stream );
  if ( preview_stream )
    SDL_CloseAudioDevice( preview_stream );
  for ( auto * gamepad : gamepads )
    SDL_CloseGamepad( gamepad );
  SDL_DestroyRenderer( renderer );
  SDL_DestroyWindow( window );
  SDL_Quit();
  return 0;
}
