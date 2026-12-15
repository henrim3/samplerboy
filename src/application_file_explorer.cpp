#include "application.h"
#include "project.h"
#include "sample_seeking.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <future>

void Application::handle_file_explorer_input( const InputState & controls,
                                              Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right, zoom_in = controls.zoom_in,
             zoom_out = controls.zoom_out;
  const std::uint64_t input = controls.id;
  event_drag = false;
  auto stop_file_preview = [&] {
    if ( preview_stream ) {
      SDL_LockAudioDevice( preview_stream );
      preview_sound.seek( 0 );
      SDL_UnlockAudioDevice( preview_stream );
    }
    preview_full_playback = false;
    preview_gated_held = false;
    preview_seek_cursor = 0;
    preview_seek_ramp.release();
    preview_seek_input = 0;
  };
  if ( popup ) {
    const bool can_append = multi_sampler && !current.is_chromatic &&
                            !startup_file_browser && !replace_sample_pending;
    if ( back )
      popup = false;
    if ( up || down || repeat_up || repeat_down )
      load_option = ( load_option + ( down || repeat_down ? 1 : 2 ) ) %
                    ( replace_sample_pending ? 1
                      : can_append           ? 4
                                             : 3 );
    if ( confirm ) {
      stop_file_preview();
      const auto path = explorer.entries()[explorer.selected()].path();
      if ( replace_sample_pending ) {
        AudioSoundmaker source;
        if ( load_sound( path, source, 0, message ) ) {
          const size_t frames = source.frames();
          lock();
          if ( current.is_chromatic ) {
            auto & chromatic = current.chromatic;
            const size_t active_pad = chromatic.active_pad();
            auto state = chromatic.state();
            state.start = std::min( state.start, frames );
            state.end = std::min( state.end, frames );
            state.start = std::min( state.start, state.end );
            chromatic.set_samples( source.take_samples() );
            chromatic.set_sample_rate( source.sample_rate() );
            chromatic.apply_state( state );
            chromatic.make_chromatic();
            chromatic.select_pad( static_cast<int>( active_pad ) -
                                  static_cast<int>( chromatic.active_pad() ) );
          } else if ( auto * pad = current.multisampler.pad(
                        current.multisampler.active_pad() ) ) {
            pad->sound.set_samples( source.take_samples() );
            pad->sound.set_sample_rate( source.sample_rate() );
            pad->name = path.stem().u8string();
          }
          current.filename = path.filename().u8string();
          unlock();
          view.reset( frames );
          view.fit( current.edit_sound().start(), current.edit_sound().end() );
          screens.reset();
          message = path.filename().u8string();
          replace_sample_pending = false;
          popup = false;
          show_soundmaker_page();
        }
      } else {
        const bool append = can_append && load_option == 0;
        const int new_multi_option = can_append ? 1 : 0;
        const int new_chromatic_option = new_multi_option + 1;
        const int new_sampler_option = new_chromatic_option + 1;
        const bool create_multisampler = load_option == new_multi_option;
        const bool create_chromatic = load_option == new_chromatic_option;
        if ( append || create_multisampler || create_chromatic ) {
          AudioSoundmaker source;
          if ( load_sound( path, source, 0, message ) ) {
            size_t frames = source.frames();
            lock();
            if ( append ) {
              auto & multisampler = current.row_sampler();
              if ( multisampler.add_pad( source.take_samples(),
                                         source.sample_rate(),
                                         path.stem().u8string() ) )
                multisampler.select_pad( 1 );
              else
                message = "Multisampler holds up to 64 samples";
            } else if ( create_chromatic ) {
              auto added = std::make_unique<Soundmaker>();
              added->is_chromatic = true;
              added->chromatic.set_samples( source.take_samples() );
              added->chromatic.set_sample_rate( source.sample_rate() );
              added->chromatic.make_chromatic();
              sequence_row = added->chromatic.active_pad();
              tracks.add_soundmaker( std::move( added ) );
              size_t instance = 1;
              for ( size_t i = 0; i < tracks.soundmakers.size(); ++i )
                if ( i != tracks.selected &&
                     tracks.soundmakers[i]->is_chromatic )
                  ++instance;
              tracks.soundmakers[tracks.selected]->name =
                "Chromatic " + std::to_string( instance );
              tracks.soundmakers[tracks.selected]->filename =
                path.filename().u8string();
              multi_sampler = true;
            } else {
              auto added = std::make_unique<Soundmaker>();
              added->is_multisampler = true;
              added->multisampler.add_pad( source.take_samples(),
                                           source.sample_rate(),
                                           path.stem().u8string() );
              tracks.add_soundmaker( std::move( added ) );
              size_t instance = 1;
              for ( size_t i = 0; i < tracks.soundmakers.size(); ++i )
                if ( i != tracks.selected &&
                     tracks.soundmakers[i]->is_multisampler )
                  ++instance;
              tracks.soundmakers[tracks.selected]->name =
                "Multisampler " + std::to_string( instance );
              tracks.soundmakers[tracks.selected]->filename =
                path.filename().u8string();
              multi_sampler = true;
              multisampler_page = 0;
              multisampler_item = 0;
            }
            unlock();
            has_soundmaker = true;
            sampler = false;
            item = 0;
            view.reset( frames );
            auto & selected_sound =
              tracks.soundmakers[tracks.selected]->edit_sound();
            view.fit( selected_sound.start(), selected_sound.end() );
            message = path.filename().u8string();
            screens.reset();
            popup = false;
            editing = false;
            startup_file_browser = false;
            show_soundmaker_page();
          }
        } else if ( load_option == new_sampler_option ) {
          auto added = std::make_unique<Soundmaker>();
          added->is_sampler = true;
          if ( load_sound( path, added->sound(), 0, message ) ) {
            size_t frames = added->sound().frames();
            lock();
            tracks.add_soundmaker( std::move( added ) );
            size_t instance = 1;
            for ( const auto & maker : tracks.soundmakers )
              if ( maker->is_sampler &&
                   maker.get() != tracks.soundmakers[tracks.selected].get() )
                ++instance;
            tracks.soundmakers[tracks.selected]->name =
              "Sampler " + std::to_string( instance );
            tracks.soundmakers[tracks.selected]->filename =
              path.filename().u8string();
            unlock();
            has_soundmaker = true;
            sampler = true;
            multi_sampler = false;
            chop_count = 2;
            item = 0;
            view.reset( frames );
            message = path.filename().u8string();
            screens.reset();
            popup = false;
            editing = false;
            startup_file_browser = false;
            show_soundmaker_page();
          }
        }
      }
    }
  } else {
    if ( trigger && !explorer.entries().empty() ) {
      const auto & entry = explorer.entries()[explorer.selected()];
      std::error_code error;
      if ( entry.is_regular_file( error ) ) {
        if ( !preview_stream )
          message = "Audio output unavailable";
        else if ( entry.path() != preview_path ) {
          if ( load_sound( entry.path(), preview_sound, preview_stream,
                           message ) ) {
            preview_path = entry.path();
            preview_view.reset( preview_sound.frames() );
            preview_seek_cursor = 0;
            preview_seek_ramp.release();
            preview_seek_input = 0;
            SDL_LockAudioDevice( preview_stream );
            preview_sound.press();
            SDL_UnlockAudioDevice( preview_stream );
            preview_full_playback = true;
            preview_gated_held = preview_gated;
          }
        } else {
          SDL_LockAudioDevice( preview_stream );
          if ( preview_one_shot || preview_gated ) {
            preview_sound.seek( 0 );
            preview_sound.press();
            preview_seek_cursor = 0;
            preview_full_playback = true;
            preview_gated_held = preview_gated;
          } else if ( preview_full_playback &&
                      preview_sound.sample_playing() ) {
            preview_seek_cursor = preview_sound.play_position();
            preview_sound.toggle_preview();
            preview_full_playback = false;
          } else if ( preview_sound.play_position() >=
                      preview_sound.frames() ) {
            preview_sound.seek( 0 );
            preview_seek_cursor = 0;
            preview_sound.press();
            preview_full_playback = true;
          } else {
            preview_seek_cursor =
              std::min( preview_seek_cursor, preview_sound.frames() );
            preview_sound.preview( preview_seek_cursor,
                                   preview_sound.frames() );
            preview_full_playback = true;
          }
          SDL_UnlockAudioDevice( preview_stream );
        }
      }
    }
    const bool preview_selected =
      !explorer.entries().empty() &&
      explorer.entries()[explorer.selected()].path() == preview_path;
    if ( preview_selected && ( left || right ) ) {
      const int direction = right ? 1 : -1;
      const bool new_seek = preview_seek_input != input;
      preview_seek_ramp.press( direction, false, SDL_GetTicks() );
      preview_seek_input = input;
      const int amount = preview_seek_ramp.initial();
      const size_t step = std::max<size_t>( 1, preview_view.length() / 312 );
      SDL_LockAudioDevice( preview_stream );
      if ( preview_sound.sample_playing() ) {
        preview_seek_cursor = preview_sound.play_position();
        preview_sound.stop();
      } else if ( new_seek && preview_full_playback )
        preview_seek_cursor = preview_sound.play_position();
      preview_full_playback = false;
      preview_gated_held = false;
      preview_seek_cursor =
        seek_sample( preview_sound, preview_seek_cursor, amount, step, 0,
                     preview_sound.frames(), false, false );
      SDL_UnlockAudioDevice( preview_stream );
    }
    if ( preview_selected && ( zoom_in || zoom_out ) ) {
      SDL_LockAudioDevice( preview_stream );
      preview_view.zoom( zoom_in, preview_sound.play_position() );
      SDL_UnlockAudioDevice( preview_stream );
    }
    if ( up || down ) {
      explorer_ramp.press( down ? 1 : -1, false, SDL_GetTicks() );
      explorer_input = input;
      explorer.move( explorer_ramp.initial() );
    }
    if ( back ) {
      if ( startup_file_browser ) {
        startup_file_browser = false;
        navigation.show( Page::Startup );
        message.clear();
      } else
        explorer.back();
    }
    if ( confirm && !explorer.entries().empty() ) {
      auto entry = explorer.entries()[explorer.selected()];
      std::error_code error;
      if ( entry.is_directory( error ) ) {
        explorer.open();
        message.clear();
      } else {
        auto ext = entry.path().extension().string();
        std::transform( ext.begin(), ext.end(), ext.begin(),
                        []( unsigned char c ) {
                          return static_cast<char>( std::tolower( c ) );
                        } );
        if ( ext == ".samplerboy" ) {
          stop_file_preview();
          Project project;
          auto path = entry.path();
          std::string project_error;
          screens.draw_loading( renderer, path.filename().u8string() );
          auto loading = std::async( std::launch::async, [&] {
            return read_project( path, project, project_error );
          } );
          while ( loading.wait_for( std::chrono::milliseconds( 16 ) ) !=
                  std::future_status::ready )
            screens.draw_loading( renderer, path.filename().u8string() );
          bool ok = loading.get();
          message = std::move( project_error );
          if ( ok && !project.sample.empty() && project.sample.is_relative() )
            project.sample = path.parent_path() / project.sample;
          std::vector<std::unique_ptr<Soundmaker>> restored;
          if ( ok ) {
            if ( project.multi ) {
              for ( auto & saved : project.soundmakers ) {
                auto maker = std::make_unique<Soundmaker>();
                maker->is_sampler = saved.sampler;
                maker->is_multisampler = saved.multisampler && !saved.chromatic;
                maker->is_chromatic = saved.chromatic;
                maker->track = saved.route;
                maker->group = saved.group;
                maker->name = saved.name;
                maker->filename = saved.filename;
                if ( saved.multisampler && !saved.chromatic )
                  for ( const auto & saved_pad : saved.pads ) {
                    AudioSoundmaker pad_sound;
                    if ( !load_project_sound( saved_pad, pad_sound, 0,
                                              message ) ||
                         !maker->multisampler.add_pad( pad_sound.take_samples(),
                                                       pad_sound.sample_rate(),
                                                       saved_pad.name ) ) {
                      ok = false;
                      break;
                    }
                    auto * pad = maker->multisampler.pad(
                      maker->multisampler.pads().size() - 1 );
                    if ( !pad->sound.apply_state( saved_pad.sound ) ) {
                      ok = false;
                      break;
                    }
                  }
                if ( !ok )
                  break;
                if ( !load_project_sound( saved, maker->sound(), 0,
                                          message ) ) {
                  ok = false;
                  break;
                }
                restored.push_back( std::move( maker ) );
              }
            } else {
              auto maker = std::make_unique<Soundmaker>();
              maker->is_sampler = project.sampler;
              maker->filename = project.sample.filename().u8string();
              if ( load_project_sound( project, maker->sound(), 0, message ) )
                restored.push_back( std::move( maker ) );
              else
                ok = false;
            }
          }
          if ( ok ) {
            lock();
            tracks.tracks.clear();
            const size_t track_count =
              project.multi ? project.track_gains.size() : 1;
            for ( size_t i = 0; i < track_count; ++i )
              tracks.add_track();
            tracks.master.set_effects( {} );
            for ( size_t slot = 0; slot < 4; ++slot ) {
              tracks.master.set_pre_gain_db( slot, 0 );
              tracks.master.set_compressor_settings( slot, {} );
              tracks.master.set_equalizer_settings( slot, {} );
              tracks.master.set_sidechain_settings( slot, {} );
              tracks.master.set_drive_settings( slot, {} );
            }
            mixer_item =
              std::min( mixer_item, static_cast<int>( track_count ) );
            soundmaker_gated_target = nullptr;
            tracks.soundmakers.clear();
            for ( auto & maker : restored )
              tracks.soundmakers.push_back( std::move( maker ) );
            tracks.adjust_sequence_bars( 0 );
            tracks.selected = project.multi ? project.selected : 0;
            tracks.synchronize_sequences();
            chop_split_selected = false;
            zoom_steps =
              tracks.soundmakers.empty()
                ? 4 * AudioSoundmaker::ticks_per_bar
                : static_cast<size_t>( tracks.soundmakers[tracks.selected]
                                         ->sound()
                                         .sequence_bars() ) *
                    AudioSoundmaker::ticks_per_bar;
            for ( size_t i = 0; i < tracks.soundmakers.size(); ++i ) {
              size_t instance = 1;
              for ( size_t prior = 0; prior < i; ++prior )
                if ( tracks.soundmakers[prior]->is_sampler ==
                       tracks.soundmakers[i]->is_sampler &&
                     tracks.soundmakers[prior]->is_multisampler ==
                       tracks.soundmakers[i]->is_multisampler &&
                     tracks.soundmakers[prior]->is_chromatic ==
                       tracks.soundmakers[i]->is_chromatic )
                  ++instance;
              if ( tracks.soundmakers[i]->name.empty() )
                tracks.soundmakers[i]->name =
                  std::string(
                    tracks.soundmakers[i]->is_chromatic      ? "Chromatic "
                    : tracks.soundmakers[i]->is_multisampler ? "Multisampler "
                    : tracks.soundmakers[i]->is_sampler      ? "Sampler "
                                                             : "Audio " ) +
                  std::to_string( instance );
            }
            unlock();
            lock();
            for ( size_t i = 0; i < tracks.tracks.size(); ++i )
              tracks.tracks[i]->set_track_db(
                project.multi && i < project.track_gains.size()
                  ? project.track_gains[i]
                  : ( i == 0 ? project.track_db : 0 ) );
            for ( size_t i = 0; i < tracks.tracks.size(); ++i )
              tracks.tracks[i]->set_pan( project.multi &&
                                             i < project.track_pans.size()
                                           ? project.track_pans[i]
                                           : 0 );
            for ( size_t i = 0; i < tracks.tracks.size(); ++i ) {
              tracks.tracks[i]->set_muted( i < project.track_mutes.size() &&
                                           project.track_mutes[i] );
              tracks.tracks[i]->set_solo( i < project.track_solos.size() &&
                                          project.track_solos[i] );
            }
            for ( auto & bus : tracks.tracks ) {
              bus->set_effects( {} );
              for ( size_t slot = 0; slot < 4; ++slot ) {
                bus->set_pre_gain_db( slot, 0 );
                bus->set_compressor_settings( slot, {} );
                bus->set_equalizer_settings( slot, {} );
                bus->set_sidechain_settings( slot, {} );
                bus->set_drive_settings( slot, {} );
                bus->set_clipper_settings( slot, {} );
                bus->set_maximizer_settings( slot, {} );
                bus->set_reverb_settings( slot, {} );
              }
            }
            if ( project.multi ) {
              for ( size_t i = 0; i < tracks.tracks.size(); ++i ) {
                std::array<Effect, 4> effects{};
                if ( i < project.track_effects.size() )
                  for ( size_t slot = 0; slot < effects.size(); ++slot )
                    effects[slot] =
                      static_cast<Effect>( project.track_effects[i][slot] );
                tracks.tracks[i]->set_effects( effects );
                if ( i < project.track_effect_enabled.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_effect_enabled(
                      slot, project.track_effect_enabled[i][slot] );
                if ( i < project.track_pre_gain.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_pre_gain_db(
                      slot, project.track_pre_gain[i][slot] );
                if ( i < project.track_compressor.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_compressor_settings(
                      slot, project.track_compressor[i][slot] );
                if ( i < project.track_equalizer.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_equalizer_settings(
                      slot, project.track_equalizer[i][slot] );
                if ( i < project.track_sidechain.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_sidechain_settings(
                      slot, project.track_sidechain[i][slot] );
                if ( i < project.track_drive.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_drive_settings(
                      slot, project.track_drive[i][slot] );
                if ( i < project.track_clipper.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_clipper_settings(
                      slot, project.track_clipper[i][slot] );
                if ( i < project.track_maximizer.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_maximizer_settings(
                      slot, project.track_maximizer[i][slot] );
                if ( i < project.track_reverb.size() )
                  for ( size_t slot = 0; slot < 4; ++slot )
                    tracks.tracks[i]->set_reverb_settings(
                      slot, project.track_reverb[i][slot] );
              }
              std::array<Effect, 4> effects{};
              for ( size_t slot = 0; slot < effects.size(); ++slot )
                effects[slot] =
                  static_cast<Effect>( project.master_effects[slot] );
              tracks.master.set_effects( effects );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_effect_enabled(
                  slot, project.master_effect_enabled[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_pre_gain_db( slot,
                                               project.master_pre_gain[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_compressor_settings(
                  slot, project.master_compressor[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_equalizer_settings(
                  slot, project.master_equalizer[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_sidechain_settings(
                  slot, project.master_sidechain[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_drive_settings( slot,
                                                  project.master_drive[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_clipper_settings(
                  slot, project.master_clipper[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_maximizer_settings(
                  slot, project.master_maximizer[slot] );
              for ( size_t slot = 0; slot < 4; ++slot )
                tracks.master.set_reverb_settings(
                  slot, project.master_reverb[slot] );
            }
            tracks.master.set_master_db( project.master_db );
            tracks.master.set_pan( project.multi ? project.master_pan : 0 );
            tracks.master.set_muted( project.master_muted );
            tracks.master.set_solo( false );
            unlock();
            has_soundmaker = !tracks.soundmakers.empty();
            sampler =
              has_soundmaker && tracks.soundmakers[tracks.selected]->is_sampler;
            multi_sampler =
              has_soundmaker &&
              ( tracks.soundmakers[tracks.selected]->is_multisampler ||
                tracks.soundmakers[tracks.selected]->is_chromatic );
            project_name = path.stem().u8string();
            soundmaker_one_shot = project.preferences.soundmaker_audition == 1;
            soundmaker_gated = project.preferences.soundmaker_audition == 2;
            combo_audition = project.preferences.combo_audition;
            sequencer_one_shot = project.preferences.sequencer_audition == 1;
            gated_audition = project.preferences.sequencer_audition == 2;
            preview_one_shot = project.preferences.preview_audition == 1;
            preview_gated = project.preferences.preview_audition == 2;
            snap_index = static_cast<size_t>( project.preferences.snap_index );
            grid_snap_index = snap_index == 0 ? 2 : snap_index;
            follow_playhead = project.preferences.follow_playhead;
            autosave_dirty = false;
            ++autosave_revision;
            if ( path != autosave_path() ) {
              autosave_clear_pending = true;
              if ( !autosave_job.valid() )
                clear_autosave();
            } else
              startup_autosave_available = true;
            if ( has_soundmaker )
              chop_count =
                sampler &&
                    tracks.soundmakers[tracks.selected]->sampler.chop_count()
                  ? static_cast<int>( tracks.soundmakers[tracks.selected]
                                        ->sampler.chop_count() )
                  : 2;
            item = 0;
            editing = false;
            event_drag = false;
            view.reset(
              has_soundmaker
                ? tracks.soundmakers[tracks.selected]->edit_sound().frames()
                : 0 );
            if ( ( sampler || multi_sampler ) && has_soundmaker )
              view.fit(
                tracks.soundmakers[tracks.selected]->edit_sound().start(),
                tracks.soundmakers[tracks.selected]->edit_sound().end() );
            screens.reset();
            startup_file_browser = false;
            replace_sample_pending = false;
            show_soundmaker_page();
          }
        } else if ( ext == ".wav" || ext == ".mp3" || ext == ".mp4" ||
                    ext == ".m4a" || ext == ".webm" ) {
          if ( startup_file_browser )
            message = "Choose a .samplerboy project";
          else {
            stop_file_preview();
            popup = true;
            load_option = 0;
            message.clear();
          }
        } else
          message = "Unsupported file (WAV, MP3, MP4, M4A, WebM, or project)";
      }
    }
  }
}
