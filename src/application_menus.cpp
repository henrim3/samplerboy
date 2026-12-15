#include "application.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

Project Application::snapshot_project() {
  Project project;
  project.preferences.combo_audition = combo_audition;
  project.preferences.soundmaker_audition = soundmaker_gated      ? 2
                                            : soundmaker_one_shot ? 1
                                                                  : 0;
  project.preferences.sequencer_audition = gated_audition       ? 2
                                           : sequencer_one_shot ? 1
                                                                : 0;
  project.preferences.preview_audition = preview_gated      ? 2
                                         : preview_one_shot ? 1
                                                            : 0;
  project.preferences.snap_index = static_cast<int>( snap_index );
  project.preferences.follow_playhead = follow_playhead;
  project.multi = true;
  project.selected = tracks.selected;
  project.master_db = tracks.master.master_db();
  project.master_pan = tracks.master.pan();
  project.master_muted = tracks.master.muted();
  for ( const auto & bus : tracks.tracks ) {
    project.track_gains.push_back( bus->track_db() );
    project.track_pans.push_back( bus->pan() );
    project.track_mutes.push_back( bus->muted() );
    project.track_solos.push_back( bus->solo() );
    std::array<int, 4> effects{};
    std::array<bool, 4> effect_enabled{};
    std::array<int, 4> pre_gain{};
    std::array<CompressorSettings, 4> compressor{};
    std::array<EqualizerSettings, 4> equalizer{};
    std::array<SidechainSettings, 4> sidechain{};
    std::array<DriveSettings, 4> drive{};
    std::array<ClipperSettings, 4> clipper{};
    std::array<MaximizerSettings, 4> maximizer{};
    std::array<ReverbSettings, 4> reverb{};
    for ( size_t slot = 0; slot < 4; ++slot ) {
      effects[slot] = static_cast<int>( bus->effect( slot ) );
      effect_enabled[slot] = bus->effect_enabled( slot );
      pre_gain[slot] = bus->pre_gain_db( slot );
      compressor[slot] = bus->compressor_settings( slot );
      equalizer[slot] = bus->equalizer_settings( slot );
      sidechain[slot] = bus->sidechain_settings( slot );
      drive[slot] = bus->drive_settings( slot );
      clipper[slot] = bus->clipper_settings( slot );
      maximizer[slot] = bus->maximizer_settings( slot );
      reverb[slot] = bus->reverb_settings( slot );
    }
    project.track_effects.push_back( effects );
    project.track_effect_enabled.push_back( effect_enabled );
    project.track_pre_gain.push_back( pre_gain );
    project.track_compressor.push_back( compressor );
    project.track_equalizer.push_back( equalizer );
    project.track_sidechain.push_back( sidechain );
    project.track_drive.push_back( drive );
    project.track_clipper.push_back( clipper );
    project.track_maximizer.push_back( maximizer );
    project.track_reverb.push_back( reverb );
  }
  for ( size_t slot = 0; slot < 4; ++slot ) {
    project.master_effects[slot] =
      static_cast<int>( tracks.master.effect( slot ) );
    project.master_effect_enabled[slot] = tracks.master.effect_enabled( slot );
    project.master_pre_gain[slot] = tracks.master.pre_gain_db( slot );
    project.master_compressor[slot] = tracks.master.compressor_settings( slot );
    project.master_equalizer[slot] = tracks.master.equalizer_settings( slot );
    project.master_sidechain[slot] = tracks.master.sidechain_settings( slot );
    project.master_drive[slot] = tracks.master.drive_settings( slot );
    project.master_clipper[slot] = tracks.master.clipper_settings( slot );
    project.master_maximizer[slot] = tracks.master.maximizer_settings( slot );
    project.master_reverb[slot] = tracks.master.reverb_settings( slot );
  }
  lock();
  for ( const auto & maker : tracks.soundmakers ) {
    Project saved;
    saved.sampler = maker->is_sampler;
    saved.multisampler = maker->is_multisampler || maker->is_chromatic;
    saved.chromatic = maker->is_chromatic;
    saved.route = maker->track;
    saved.group = maker->group;
    saved.name = maker->name;
    saved.filename = maker->filename;
    saved.sound = maker->sound().state();
    saved.sample_rate = maker->sound().sample_rate();
    saved.shared_audio = maker->sound().shared_samples();
    if ( maker->is_multisampler && !maker->is_chromatic )
      for ( const auto & pad : maker->multisampler.pads() ) {
        Project saved_pad;
        saved_pad.name = pad.name;
        saved_pad.sound = pad.sound.state();
        saved_pad.sample_rate = pad.sound.sample_rate();
        saved_pad.shared_audio = pad.sound.shared_samples();
        saved.pads.push_back( std::move( saved_pad ) );
      }
    project.soundmakers.push_back( std::move( saved ) );
  }
  unlock();
  return project;
}

void Application::handle_menu_input( const InputState & controls,
                                     Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             cancel_save = controls.cancel_save, repeat_up = controls.repeat_up,
             repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right;
  const std::uint64_t input = controls.id;
  auto & audio_sound = current.audio;
  auto & sampler_sound = current.sampler;
  auto & timeline = current.sound();
  auto & mixer = *tracks.tracks[0];
  AudioSoundmaker & sound = timeline;
  AudioSoundmaker & edit_sound = current.edit_sound();
  explorer_ramp.release();
  explorer_input = 0;
  row_ramp.release();
  row_input = 0;
  event_drag = false;
  if ( menu == Menu::RenameSoundmaker ) {
    if ( left || right || up || down || repeat_left || repeat_right ||
         repeat_up || repeat_down || confirm || back )
      save_error.clear();
    if ( cancel_save ) {
      menu = Menu::Page;
      menu_item = 0;
    } else if ( back && !save_name.empty() )
      save_name.pop_back();
    else if ( back ) {
      menu = Menu::Page;
      menu_item = 0;
    } else if ( left || right || up || down || repeat_left || repeat_right ||
                repeat_up || repeat_down )
      name_keyboard.move( left || repeat_left, right || repeat_right,
                          up || repeat_up, down || repeat_down );
    else if ( confirm )
      name_keyboard.activate( save_name );
    else if ( trigger ) {
      if ( save_name.empty() )
        save_error = "Name cannot be empty";
      else {
        current.name = save_name;
        message = "Renamed to " + current.name;
        menu = Menu::Page;
        menu_item = 0;
      }
    }
    return;
  }
  if ( menu == Menu::SaveProject ) {
    if ( left || right || up || down || repeat_left || repeat_right ||
         repeat_up || repeat_down || confirm || back )
      save_error.clear();
    if ( cancel_save ) {
      menu = quit_after_save ? Menu::QuitProject : Menu::GlobalProject;
      menu_item = 0;
      quit_after_save = false;
    } else if ( back && !save_name.empty() )
      save_name.pop_back();
    else if ( back ) {
      menu = quit_after_save ? Menu::QuitProject : Menu::GlobalProject;
      menu_item = 0;
      quit_after_save = false;
    } else if ( left || right || up || down || repeat_left || repeat_right ||
                repeat_up || repeat_down )
      name_keyboard.move( left || repeat_left, right || repeat_right,
                          up || repeat_up, down || repeat_down );
    else if ( confirm )
      name_keyboard.activate( save_name );
    else if ( trigger ) {
      if ( !valid_project_name( save_name ) )
        save_error = "Invalid project name";
      else {
        const bool resume_stream =
          stream && SDL_GetAudioDeviceStatus( stream ) == SDL_AUDIO_PLAYING;
        const bool resume_preview_stream =
          preview_stream &&
          SDL_GetAudioDeviceStatus( preview_stream ) == SDL_AUDIO_PLAYING;
        if ( resume_stream )
          SDL_PauseAudioDevice( stream, 1 );
        if ( resume_preview_stream )
          SDL_PauseAudioDevice( preview_stream, 1 );
        Project project = snapshot_project();
        auto path = std::filesystem::current_path() / "projects" /
                    ( save_name + ".samplerboy" );
        if ( save_project( path, project, save_error ) ) {
          project_name = save_name;
          autosave_dirty = false;
          ++autosave_revision;
          autosave_last_write = SDL_GetTicks();
          if ( path != autosave_path() ) {
            autosave_clear_pending = true;
            if ( !autosave_job.valid() )
              clear_autosave();
          }
          message = "Saved " + path.filename().string();
          explorer.refresh();
          save_error = "Project saved";
          if ( quit_after_save ) {
            quit_after_save = false;
            running = false;
          }
        }
        if ( resume_preview_stream )
          SDL_PauseAudioDevice( preview_stream, 0 );
        if ( resume_stream )
          SDL_PauseAudioDevice( stream, 0 );
      }
    }
    return;
  }
  if ( menu == Menu::ConfirmDelete ) {
    if ( back ) {
      menu = Menu::Page;
      delete_target = DeleteTarget::None;
      delete_chop_indices.clear();
      delete_prompt.clear();
    } else if ( confirm ) {
      if ( delete_target == DeleteTarget::Track ) {
        lock();
        const bool deleted = tracks.delete_track( delete_index );
        unlock();
        if ( deleted ) {
          if ( mixer_item >= static_cast<int>( delete_index ) )
            mixer_item = std::max( 0, mixer_item - 1 );
          message = "Track deleted";
        } else
          message = "At least one track is required";
      } else if ( delete_target == DeleteTarget::Soundmaker ) {
        lock();
        if ( soundmaker_gated_target ==
             &tracks.soundmakers[tracks.selected]->edit_sound() )
          soundmaker_gated_target = nullptr;
        const bool deleted = tracks.delete_selected_soundmaker();
        has_soundmaker = !tracks.soundmakers.empty();
        if ( has_soundmaker ) {
          sampler = tracks.soundmakers[tracks.selected]->is_sampler;
          multi_sampler =
            tracks.soundmakers[tracks.selected]->is_multisampler ||
            tracks.soundmakers[tracks.selected]->is_chromatic;
          view.reset(
            tracks.soundmakers[tracks.selected]->edit_sound().frames() );
          if ( sampler )
            view.fit( tracks.soundmakers[tracks.selected]->edit_sound().start(),
                      tracks.soundmakers[tracks.selected]->edit_sound().end() );
          if ( multi_sampler )
            view.fit( tracks.soundmakers[tracks.selected]->edit_sound().start(),
                      tracks.soundmakers[tracks.selected]->edit_sound().end() );
        } else {
          sampler = false;
          multi_sampler = false;
          view.reset( 0 );
        }
        unlock();
        show_soundmaker_page();
        item = 0;
        sequence_row = sequence_column = 0;
        group_edit = false;
        editing = chop_edit = audition_held = event_drag = false;
        message = deleted ? "Soundmaker deleted" : "No soundmaker";
      } else if ( delete_target == DeleteTarget::Sequence ) {
        lock();
        const bool deleted = tracks.delete_sequence();
        sequence_row = std::min( sequence_row, timeline.sequence_rows() - 1 );
        unlock();
        sequence_column = 0;
        event_drag = false;
        message =
          deleted ? "Sequence deleted" : "At least one sequence is required";
      } else if ( delete_target == DeleteTarget::Sample ) {
        lock();
        const bool deleted =
          tracks.soundmakers[tracks.selected]->multisampler.delete_pad(
            delete_index );
        if ( deleted ) {
          auto & multi = tracks.soundmakers[tracks.selected]->multisampler;
          multisampler_page = static_cast<int>( multi.active_pad() ) + 1;
          multisampler_item = 0;
          auto * pad = multi.pad( multi.active_pad() );
          view.reset( pad->sound.frames() );
          view.fit( pad->sound.start(), pad->sound.end() );
        }
        unlock();
        message =
          deleted ? "Sample deleted" : "A multisampler must keep one sample";
      } else if ( delete_target == DeleteTarget::Chops ) {
        lock();
        tracks.soundmakers[tracks.selected]->sampler.clear_chops();
        unlock();
        chop_selection.clear();
        chop_count = 1;
        view.fit( sampler_sound.start(), sampler_sound.end() );
        chop_markers.clear();
        message = "Chops deleted";
        show_soundmaker_page();
      } else if ( delete_target == DeleteTarget::SelectedChops ) {
        size_t deleted_count = 0;
        lock();
        auto & target = tracks.soundmakers[tracks.selected]->sampler;
        for ( auto index = delete_chop_indices.rbegin();
              index != delete_chop_indices.rend(); ++index )
          deleted_count += target.delete_chop( *index ) ? 1 : 0;
        unlock();
        chop_selection.clear();
        chop_selection_index = 0;
        chop_count =
          std::max<int>( 1, static_cast<int>( target.chop_count() ) );
        view.fit( target.start(), target.end() );
        chop_markers.clear();
        message = deleted_count ? "Selected chops deleted"
                                : "No selected chops to delete";
        show_soundmaker_page();
      } else if ( delete_target == DeleteTarget::Chop ) {
        lock();
        const bool deleted =
          tracks.soundmakers[tracks.selected]->sampler.delete_chop(
            delete_index );
        unlock();
        if ( deleted ) {
          chop_selection.clear();
          chop_count =
            std::max<int>( 1, static_cast<int>( sampler_sound.chop_count() ) );
          view.fit( sampler_sound.start(), sampler_sound.end() );
          chop_markers.clear();
        }
        message = deleted ? "Chop deleted" : "Chop not found";
        show_soundmaker_page();
      } else if ( delete_target == DeleteTarget::File ) {
        explorer.delete_selected_file();
        message = explorer.message();
      }
      const bool close_menu =
        delete_target == DeleteTarget::Soundmaker && !has_soundmaker;
      delete_target = DeleteTarget::None;
      delete_chop_indices.clear();
      delete_prompt.clear();
      menu = close_menu ? Menu::None : Menu::Page;
      menu_editing = false;
      menu_item = 0;
    }
    return;
  }
  if ( menu == Menu::SequencerMetronome ) {
    if ( back ) {
      if ( menu_editing )
        menu_editing = false;
      else {
        menu = Menu::Page;
        sequencer_menu_section = 0;
        menu_item = sequencer_menu_parent_item;
      }
    } else {
      select_menu_item( menu_item, menu_editing, 1, up || repeat_up,
                        down || repeat_down, confirm );
      if ( menu_editing && menu_item == 0 &&
           ( left || right || repeat_left || repeat_right ) ) {
        lock();
        const int mode = static_cast<int>( tracks.metronome_mode() );
        tracks.set_metronome_mode( static_cast<MetronomeMode>(
          ( mode + ( right || repeat_right ? 1 : 2 ) ) % 3 ) );
        unlock();
      } else if ( menu_editing && menu_item == 1 ) {
        const int delta = right || repeat_right ? 5
                          : left || repeat_left ? -5
                          : up || repeat_up     ? 10
                          : down || repeat_down ? -10
                                                : 0;
        if ( delta ) {
          lock();
          tracks.set_metronome_volume( tracks.metronome_volume() + delta );
          unlock();
        }
      }
    }
    return;
  }
  if ( back && chop_edit ) {
    chop_count = previous_chop_count;
    chop_edit = false;
    menu_editing = false;
    ramp.release();
  } else if ( back && menu_editing ) {
    menu_editing = false;
  } else if ( back ) {
    menu_editing = false;
    if ( menu == Menu::GlobalPages || menu == Menu::GlobalProject ) {
      const int parent_item = menu == Menu::GlobalPages ? 0 : 1;
      menu = Menu::Global;
      menu_item = parent_item;
    } else if ( menu == Menu::Page && navigation.page() == Page::Soundmaker &&
                soundmaker_menu_section != 0 ) {
      soundmaker_menu_section = 0;
      menu_item = soundmaker_menu_parent_item;
    } else if ( menu == Menu::Page && navigation.page() == Page::Sequencer &&
                sequencer_menu_section != 0 ) {
      sequencer_menu_section = 0;
      menu_item = sequencer_menu_parent_item;
    } else if ( menu == Menu::Settings ) {
      menu = Menu::Global;
      menu_item = 2;
    } else
      menu = Menu::None;
  } else if ( menu == Menu::Global ) {
    if ( menu_item > 2 )
      menu_item = 0;
    if ( ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( ( down || repeat_down ) && menu_item < 2 )
      ++menu_item;
    if ( confirm ) {
      if ( menu_item == 0 ) {
        menu = Menu::GlobalPages;
        menu_item = 0;
      } else if ( menu_item == 1 ) {
        menu = Menu::GlobalProject;
        menu_item = 0;
      } else {
        menu = Menu::Settings;
        menu_item = 0;
      }
    }
  } else if ( menu == Menu::GlobalPages ) {
    constexpr int last_page = static_cast<int>( global_pages.size() ) - 1;
    menu_item = std::clamp( menu_item, 0, last_page );
    if ( ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( ( down || repeat_down ) && menu_item < last_page )
      ++menu_item;
    if ( confirm ) {
      navigation.show( global_pages[static_cast<size_t>( menu_item )] );
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    }
  } else if ( menu == Menu::GlobalProject ) {
    menu_item = std::clamp( menu_item, 0, 2 );
    if ( ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( ( down || repeat_down ) && menu_item < 2 )
      ++menu_item;
    if ( confirm ) {
      if ( menu_item == 0 ) {
        menu = Menu::SaveProject;
        quit_after_save = false;
        save_name = project_name;
        save_error.clear();
        name_keyboard.reset();
      } else if ( menu_item == 1 ) {
        reset_project();
        menu = Menu::Global;
        menu_item = 1;
      } else {
        menu = Menu::QuitProject;
        menu_item = 0;
      }
    }
  } else if ( menu == Menu::QuitProject ) {
    if ( back ) {
      menu = Menu::GlobalProject;
      menu_item = 2;
    } else {
      if ( ( up || repeat_up ) && menu_item > 0 )
        --menu_item;
      if ( ( down || repeat_down ) && menu_item < 2 )
        ++menu_item;
      if ( confirm ) {
        if ( menu_item == 0 ) {
          menu = Menu::SaveProject;
          quit_after_save = true;
          save_name = project_name;
          save_error.clear();
          name_keyboard.reset();
        } else if ( menu_item == 1 )
          running = false;
        else {
          menu = Menu::GlobalProject;
          menu_item = 2;
        }
      }
    }
  } else if ( menu == Menu::Settings ) {
    select_menu_item( menu_item, menu_editing, 2, up || repeat_up,
                      down || repeat_down, confirm );
    if ( menu_editing && menu_item == 2 &&
         ( left || right || repeat_left || repeat_right ) ) {
      settings.theme = next_theme( settings.theme );
      set_active_theme( settings.theme );
      save_settings();
    } else if ( menu_editing && ( left || right ) ) {
      if ( menu_item == 0 )
        settings.show_controls = !settings.show_controls;
      else {
        settings.autosave = !settings.autosave;
        save_settings();
        if ( !settings.autosave ) {
          autosave_dirty = false;
          autosave_clear_pending = true;
        } else {
          autosave_clear_pending = false;
          autosave_last_change = SDL_GetTicks();
          ++autosave_revision;
          autosave_dirty = true;
        }
      }
    }
  } else {
    handle_page_menu_input( controls, current );
  }
  return;
}
