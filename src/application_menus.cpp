#include "application.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <vector>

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
      menu = quit_after_save ? Menu::QuitProject : Menu::Global;
      menu_item = quit_after_save ? 0 : 1;
      quit_after_save = false;
    } else if ( back && !save_name.empty() )
      save_name.pop_back();
    else if ( back ) {
      menu = quit_after_save ? Menu::QuitProject : Menu::Global;
      menu_item = quit_after_save ? 0 : 1;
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
        Project project;
        project.multi = true;
        project.selected = tracks.selected;
        project.master_db = tracks.master.master_db();
        project.master_muted = tracks.master.muted();
        for ( const auto & bus : tracks.tracks ) {
          project.track_gains.push_back( bus->track_db() );
          project.track_mutes.push_back( bus->muted() );
          project.track_solos.push_back( bus->solo() );
          std::array<int, 4> effects{};
          for ( size_t slot = 0; slot < effects.size(); ++slot )
            effects[slot] = static_cast<int>( bus->effect( slot ) );
          project.track_effects.push_back( effects );
          std::array<bool, 4> effect_enabled{};
          for ( size_t slot = 0; slot < effect_enabled.size(); ++slot )
            effect_enabled[slot] = bus->effect_enabled( slot );
          project.track_effect_enabled.push_back( effect_enabled );
          std::array<int, 4> pre_gain{};
          for ( size_t slot = 0; slot < pre_gain.size(); ++slot )
            pre_gain[slot] = bus->pre_gain_db( slot );
          project.track_pre_gain.push_back( pre_gain );
          std::array<CompressorSettings, 4> compressor{};
          for ( size_t slot = 0; slot < compressor.size(); ++slot )
            compressor[slot] = bus->compressor_settings( slot );
          project.track_compressor.push_back( compressor );
          std::array<EqualizerSettings, 4> equalizer{};
          for ( size_t slot = 0; slot < equalizer.size(); ++slot )
            equalizer[slot] = bus->equalizer_settings( slot );
          project.track_equalizer.push_back( equalizer );
          std::array<SidechainSettings, 4> sidechain{};
          for ( size_t slot = 0; slot < sidechain.size(); ++slot )
            sidechain[slot] = bus->sidechain_settings( slot );
          project.track_sidechain.push_back( sidechain );
          std::array<DriveSettings, 4> drive{};
          for ( size_t slot = 0; slot < drive.size(); ++slot )
            drive[slot] = bus->drive_settings( slot );
          project.track_drive.push_back( drive );
          std::array<ClipperSettings, 4> clipper{};
          for ( size_t slot = 0; slot < clipper.size(); ++slot )
            clipper[slot] = bus->clipper_settings( slot );
          project.track_clipper.push_back( clipper );
          std::array<MaximizerSettings, 4> maximizer{};
          for ( size_t slot = 0; slot < maximizer.size(); ++slot )
            maximizer[slot] = bus->maximizer_settings( slot );
          project.track_maximizer.push_back( maximizer );
        }
        for ( size_t slot = 0; slot < project.master_effects.size(); ++slot )
          project.master_effects[slot] =
            static_cast<int>( tracks.master.effect( slot ) );
        for ( size_t slot = 0; slot < project.master_effects.size(); ++slot )
          project.master_effect_enabled[slot] =
            tracks.master.effect_enabled( slot );
        for ( size_t slot = 0; slot < project.master_pre_gain.size(); ++slot )
          project.master_pre_gain[slot] = tracks.master.pre_gain_db( slot );
        for ( size_t slot = 0; slot < project.master_compressor.size(); ++slot )
          project.master_compressor[slot] =
            tracks.master.compressor_settings( slot );
        for ( size_t slot = 0; slot < project.master_equalizer.size(); ++slot )
          project.master_equalizer[slot] =
            tracks.master.equalizer_settings( slot );
        for ( size_t slot = 0; slot < project.master_sidechain.size(); ++slot )
          project.master_sidechain[slot] =
            tracks.master.sidechain_settings( slot );
        for ( size_t slot = 0; slot < project.master_drive.size(); ++slot )
          project.master_drive[slot] = tracks.master.drive_settings( slot );
        for ( size_t slot = 0; slot < project.master_clipper.size(); ++slot )
          project.master_clipper[slot] = tracks.master.clipper_settings( slot );
        for ( size_t slot = 0; slot < project.master_maximizer.size(); ++slot )
          project.master_maximizer[slot] =
            tracks.master.maximizer_settings( slot );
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
          saved.audio = maker->sound().samples();
          if ( maker->is_multisampler && !maker->is_chromatic )
            for ( const auto & pad : maker->multisampler.pads() ) {
              Project saved_pad;
              saved_pad.name = pad.name;
              saved_pad.sound = pad.sound.state();
              saved_pad.sample_rate = pad.sound.sample_rate();
              saved_pad.audio = pad.sound.samples();
              saved.pads.push_back( std::move( saved_pad ) );
            }
          project.soundmakers.push_back( std::move( saved ) );
        }
        unlock();
        auto path = std::filesystem::current_path() / "projects" /
                    ( save_name + ".samplerboy" );
        if ( save_project( path, project, save_error ) ) {
          project_name = save_name;
          message = "Saved " + path.filename().string();
          explorer.refresh();
          save_error = "Project saved";
          if ( quit_after_save ) {
            quit_after_save = false;
            running = false;
          }
        }
      }
    }
    return;
  }
  if ( menu == Menu::ConfirmDelete ) {
    if ( back ) {
      menu = Menu::Page;
      delete_target = DeleteTarget::None;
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
        item = 0;
        sequence_row = sequence_column = 0;
        group_edit = false;
        editing = chop_edit = audition_held = event_drag = false;
        message = deleted ? "Soundmaker deleted" : "No soundmaker";
      } else if ( delete_target == DeleteTarget::Sequence ) {
        lock();
        const bool deleted = timeline.delete_sequence();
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
      } else if ( delete_target == DeleteTarget::File ) {
        explorer.delete_selected_file();
        message = explorer.message();
      }
      const bool close_menu =
        delete_target == DeleteTarget::Soundmaker && !has_soundmaker;
      delete_target = DeleteTarget::None;
      delete_prompt.clear();
      menu = close_menu ? Menu::None : Menu::Page;
      menu_editing = false;
      menu_item = 0;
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
    if ( menu == Menu::Settings ) {
      menu = Menu::Global;
      menu_item = 0;
    } else
      menu = Menu::None;
  } else if ( menu == Menu::Global ) {
    if ( menu_item > 4 )
      menu_item = 0;
    if ( ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( ( down || repeat_down ) && menu_item < 4 )
      ++menu_item;
    if ( confirm ) {
      if ( menu_item == 1 ) {
        menu = Menu::SaveProject;
        quit_after_save = false;
        save_name = project_name;
        save_error.clear();
        name_keyboard.reset();
      } else if ( menu_item == 0 ) {
        menu = Menu::Settings;
        menu_item = 0;
      } else if ( menu_item == 2 ) {
        reset_project();
      } else if ( menu_item == 3 ) {
        menu = Menu::QuitProject;
        menu_item = 0;
      } else if ( menu_item == 4 ) {
        menu = Menu::None;
        menu_item = 0;
        menu_editing = false;
        navigation.show( Page::Startup );
      }
    }
  } else if ( menu == Menu::QuitProject ) {
    if ( back ) {
      menu = Menu::Global;
      menu_item = 3;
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
          menu = Menu::Global;
          menu_item = 3;
        }
      }
    }
  } else if ( menu == Menu::Settings ) {
    select_menu_item( menu_item, menu_editing, 0, up || repeat_up,
                      down || repeat_down, confirm );
    if ( menu_editing && ( left || right ) )
      settings.show_controls = !settings.show_controls;
  } else {
    handle_page_menu_input( controls, current );
  }
  return;
}
