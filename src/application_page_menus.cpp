#include "application.h"
#include "sequencer_controls.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <vector>

void Application::handle_page_menu_input( const InputState & controls,
                                          Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right;
  const std::uint64_t input = controls.id;
  auto & audio_sound = current.audio;
  auto & sampler_sound = current.sampler;
  auto & timeline = current.sound();
  auto & mixer = *tracks.tracks[0];
  AudioSoundmaker & sound = timeline;
  AudioSoundmaker & edit_sound = current.edit_sound();
  if ( navigation.page() == Page::PhoneSample ) {
    if ( confirm ) {
      phone_take.stop();
      phone_capture.close();
      phone_attempted = false;
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    }
  } else if ( navigation.page() == Page::ChopGrid ||
              navigation.page() == Page::MultiSamplerGrid ) {
    const int mode = soundmaker_gated ? 2 : soundmaker_one_shot ? 1 : 0;
    const bool randomized = navigation.page() == Page::ChopGrid &&
                            sampler_sound.chop_display_order_randomized();
    const int combo_item = randomized ? 3 : 2;
    const int last_item = navigation.page() == Page::ChopGrid ? combo_item : 0;
    menu_item = std::clamp( menu_item, 0, last_item );
    const bool was_editing = menu_editing;
    select_menu_item( menu_item, menu_editing, last_item, up || repeat_up,
                      down || repeat_down, confirm );
    if ( confirm && !was_editing && navigation.page() == Page::ChopGrid &&
         menu_item == combo_item ) {
      combo_return_page = Page::ChopGrid;
      combo_map_editing = false;
      navigation.show( Page::ComboPads );
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    } else if ( confirm && !was_editing &&
                navigation.page() == Page::ChopGrid && menu_item > 0 ) {
      const size_t selected_chop =
        sampler_sound.chop_at_display_index( chop_grid_cursor );
      lock();
      if ( menu_item == 1 )
        sampler_sound.randomize_chop_display_order();
      else
        sampler_sound.restore_chop_display_order();
      unlock();
      if ( sampler_sound.chop_count() > 1 ) {
        chop_grid_cursor = sampler_sound.chop_display_index( selected_chop );
        message = menu_item == 1 ? "Chop display order randomized"
                                 : "Chop display order restored";
      } else
        message = "Need at least two chops to randomize";
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    } else if ( menu_item == 0 && menu_editing &&
                ( left || right || repeat_left || repeat_right ) ) {
      const int next = ( mode + ( right || repeat_right ? 1 : 2 ) ) % 3;
      soundmaker_one_shot = next == 1;
      soundmaker_gated = next == 2;
    }
  } else if ( navigation.page() == Page::ChopSelection ) {
    menu_item = std::min( menu_item, 2 );
    if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    else if ( !menu_editing && ( down || repeat_down ) && menu_item < 2 )
      ++menu_item;
    else if ( confirm ) {
      if ( menu_item == 0 )
        std::fill( chop_selection.begin(), chop_selection.end(), true );
      else if ( menu_item == 1 )
        std::fill( chop_selection.begin(), chop_selection.end(), false );
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    }
  } else if ( navigation.page() == Page::ComboPads ) {
    menu_item = std::clamp( menu_item, 0, 1 );
    const bool was_editing = menu_editing;
    select_menu_item( menu_item, menu_editing, 1, up || repeat_up,
                      down || repeat_down, confirm );
    if ( confirm && !was_editing && menu_item == 1 ) {
      if ( soundmaker_gated_target ) {
        lock();
        soundmaker_gated_target->stop_audition();
        unlock();
        soundmaker_gated_target = nullptr;
        combo_gated_faces = 0;
      }
      combo_map_editing = false;
      navigation.show( Page::ComboMap );
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    } else if ( menu_item == 0 && menu_editing &&
                ( left || right || repeat_left || repeat_right ) ) {
      combo_audition =
        ( combo_audition + ( right || repeat_right ? 1 : 2 ) ) % 3;
      if ( soundmaker_gated_target ) {
        lock();
        soundmaker_gated_target->stop_audition();
        unlock();
        soundmaker_gated_target = nullptr;
        combo_gated_faces = 0;
      }
    }
  } else if ( navigation.page() == Page::ComboMap ) {
    if ( confirm ) {
      combo_map_editing = false;
      navigation.show( Page::ComboPads );
      menu = Menu::None;
      menu_item = 0;
      menu_editing = false;
    }
  } else if ( navigation.page() == Page::FileExplorer ) {
    std::error_code entry_error;
    const bool selected_file =
      !explorer.entries().empty() &&
      explorer.entries()[explorer.selected()].is_regular_file( entry_error ) &&
      !entry_error;
    const int delete_item = selected_file ? 4 : -1;
    int next_item = selected_file ? 5 : 4;
    const int move_up_item =
      explorer.can_move_favorite( -1 ) ? next_item++ : -1;
    const int move_down_item =
      explorer.can_move_favorite( 1 ) ? next_item++ : -1;
    menu_item = std::min( menu_item, next_item - 1 );
    if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( !menu_editing && ( down || repeat_down ) && menu_item < next_item - 1 )
      ++menu_item;
    if ( confirm && menu_item == 2 ) {
      if ( !menu_editing ) {
        if ( explorer.is_favorite() )
          explorer.remove_favorite();
        else
          explorer.add_favorite();
        message = explorer.message();
        menu = Menu::None;
        menu_item = 0;
      }
    } else if ( confirm && menu_item == delete_item && selected_file ) {
      const auto path = explorer.entries()[explorer.selected()].path();
      delete_target = DeleteTarget::File;
      delete_prompt = "Delete " + path.filename().u8string() + "?";
      menu = Menu::ConfirmDelete;
      menu_editing = false;
    } else if ( confirm && menu_item == move_up_item ) {
      explorer.move_favorite( -1 );
      message = explorer.message();
      menu = Menu::None;
      menu_item = 0;
    } else if ( confirm && menu_item == move_down_item ) {
      explorer.move_favorite( 1 );
      message = explorer.message();
      menu = Menu::None;
      menu_item = 0;
    } else {
      if ( confirm )
        menu_editing = !menu_editing;
      if ( menu_editing &&
           ( ( menu_item == 0 &&
               ( left || right || repeat_left || repeat_right ) ) ||
             ( menu_item == 1 && ( left || right ) ) ||
             ( menu_item == 3 && ( left || right ) ) ) ) {
        if ( menu_item == 0 ) {
          int sort = static_cast<int>( explorer.sort() );
          sort = ( sort + ( left || repeat_left ? 3 : 1 ) ) % 4;
          explorer.set_sort( static_cast<FileSort>( sort ),
                             explorer.descending() );
        } else if ( menu_item == 1 )
          explorer.set_sort( explorer.sort(), !explorer.descending() );
        else {
          const int mode = preview_gated ? 2 : preview_one_shot ? 1 : 0;
          const int next = ( mode + ( right ? 1 : 2 ) ) % 3;
          preview_one_shot = next == 1;
          preview_gated = next == 2;
        }
      }
    }
  } else if ( navigation.page() == Page::Sequencer ) {
    if ( sequencer_menu_section == 0 ) {
      const bool has_step_edit =
        current.is_sampler && current.sampler.chop_count();
      const int last_item = has_step_edit ? 11 : 9;
      menu_item = std::clamp( menu_item, 0, last_item );
      if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
        --menu_item;
      if ( !menu_editing && ( down || repeat_down ) && menu_item < last_item )
        ++menu_item;
      const int action = has_step_edit ? menu_item == 0   ? 10
                                         : menu_item == 1 ? 11
                                                          : menu_item - 2
                                       : menu_item;
      if ( confirm && !menu_editing && action >= 5 && action <= 7 ) {
        sequencer_menu_parent_item = menu_item;
        sequencer_menu_section = action == 5 ? 1 : action == 6 ? 2 : 3;
        menu_item = 0;
      } else if ( confirm && !menu_editing && action == 1 && has_soundmaker ) {
        const Uint32 now = SDL_GetTicks();
        if ( tap_tempo_started ) {
          const Uint32 interval = now - tap_tempo_last;
          if ( interval < 250 || interval > 2000 ) {
            tap_tempo_count = tap_tempo_next = 0;
          } else {
            tap_tempo_intervals[tap_tempo_next] = interval;
            tap_tempo_next =
              ( tap_tempo_next + 1 ) % tap_tempo_intervals.size();
            tap_tempo_count =
              std::min( tap_tempo_count + 1, tap_tempo_intervals.size() );
            Uint32 total = 0;
            for ( size_t i = 0; i < tap_tempo_count; ++i )
              total += tap_tempo_intervals[i];
            const int tempo = static_cast<int>(
              ( 60000 * tap_tempo_count + total / 2 ) / total );
            lock();
            tracks.adjust_tempo( std::clamp( tempo, 40, 240 ) -
                                 timeline.tempo() );
            unlock();
          }
        }
        tap_tempo_last = now;
        tap_tempo_started = true;
      } else if ( confirm && !menu_editing && action == 4 ) {
        sequencer_menu_parent_item = menu_item;
        menu = Menu::SequencerMetronome;
        menu_item = 0;
        menu_editing = false;
      } else if ( confirm && !menu_editing && action == 10 && has_step_edit ) {
        lock();
        const auto event =
          sequence_event_at( timeline, sequence_row, sequence_column,
                             snap_options[snap_index].ticks );
        if ( event.first < timeline.sequence_rows() )
          sequence_column = event.second;
        sequence_step_edit_column = sequence_column;
        sequence_step_edit_before = timeline.sequence_state();
        sequence_step_edit_chops.assign( current.sampler.chop_count(), false );
        sequence_step_edit_lengths.assign( current.sampler.chop_count(), 0 );
        for ( size_t row = 0; row < sequence_step_edit_chops.size(); ++row ) {
          sequence_step_edit_lengths[row] =
            timeline.event_length( row, sequence_step_edit_column );
          sequence_step_edit_chops[row] = sequence_step_edit_lengths[row] != 0;
        }
        sequence_step_edit_cursor =
          sequence_row < sequence_step_edit_chops.size() ? sequence_row : 0;
        sequence_marquee = sequence_move_held = sequence_note_move = false;
        sequence_note_moved = event_drag = false;
        sequence_selection.clear();
        sequence_step_edit = true;
        menu = Menu::None;
        menu_item = 0;
        menu_editing = false;
        unlock();
      } else if ( confirm && !menu_editing && action == 11 && has_step_edit ) {
        menu = Menu::None;
        menu_item = 0;
        menu_editing = false;
        combo_return_page = Page::Sequencer;
        navigation.show( Page::ComboPads );
      } else if ( action == 0 || action == 2 || action == 3 || action == 8 ||
                  action == 9 ) {
        if ( confirm )
          menu_editing = !menu_editing;
        if ( menu_editing && ( left || right || up || down ) &&
             ( action == 0 || action == 3 ) ) {
          const int direction = ( right || up ) ? 1 : -1;
          const bool coarse = up || down;
          ramp.press( direction, coarse, SDL_GetTicks() );
          held_input = input;
          lock();
          if ( action == 0 )
            tracks.adjust_tempo( ramp.initial() );
          else
            tracks.adjust_sequence_bars( ramp.initial() );
          unlock();
        } else if ( menu_editing &&
                    ( left || right || repeat_left || repeat_right ) &&
                    action == 2 ) {
          if ( ( right || repeat_right ) &&
               snap_index + 1 < snap_options.size() )
            ++snap_index;
          if ( ( left || repeat_left ) && snap_index > 0 )
            --snap_index;
          if ( snap_index != 0 )
            grid_snap_index = snap_index;
          sequence_column = sequence_column / snap_options[snap_index].ticks *
                            snap_options[snap_index].ticks;
        } else if ( menu_editing && ( left || right ) && action == 8 ) {
          const int mode = gated_audition ? 2 : sequencer_one_shot ? 1 : 0;
          const int next = ( mode + ( right ? 1 : 2 ) ) % 3;
          sequencer_one_shot = next == 1;
          gated_audition = next == 2;
        } else if ( menu_editing && ( left || right ) && action == 9 ) {
          follow_playhead = !follow_playhead;
        }
      }
    } else {
      const int last_item = sequencer_menu_section == 1   ? 3
                            : sequencer_menu_section == 2 ? 1
                                                          : 1;
      menu_item = std::clamp( menu_item, 0, last_item );
      if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
        --menu_item;
      if ( !menu_editing && ( down || repeat_down ) && menu_item < last_item )
        ++menu_item;

      if ( sequencer_menu_section == 1 && menu_item == 3 && menu_editing &&
           ( left || right || repeat_left || repeat_right ) &&
           timeline.sequence_count() > 1 ) {
        const size_t count = timeline.sequence_count();
        size_t relative =
          ( sequence_append_target + count - timeline.sequence_index() ) %
          count;
        relative = right || repeat_right
                     ? relative % ( count - 1 ) + 1
                     : ( relative <= 1 ? count - 1 : relative - 1 );
        sequence_append_target =
          ( timeline.sequence_index() + relative ) % count;
      }
      if ( confirm && !menu_editing && has_soundmaker ) {
        if ( sequencer_menu_section == 1 && menu_item == 0 ) {
          lock();
          tracks.create_sequence();
          unlock();
          sequence_row = sequence_column = 0;
          event_drag = false;
          sequence_selection.clear();
        } else if ( sequencer_menu_section == 1 && menu_item == 1 ) {
          if ( timeline.sequence_count() > 1 ) {
            delete_target = DeleteTarget::Sequence;
            delete_index = timeline.sequence_index();
            delete_prompt =
              "Delete sequence " + std::to_string( delete_index + 1 ) + "?";
            menu = Menu::ConfirmDelete;
          } else
            message = "At least one sequence is required";
        } else if ( sequencer_menu_section == 1 && menu_item == 2 ) {
          lock();
          const bool changed = tracks.duplicate_sequence();
          unlock();
          message = changed ? "Sequence duplicated" : "Maximum 64 sequences";
          if ( changed ) {
            sequence_row = sequence_column = 0;
            event_drag = false;
            sequence_selection.clear();
          }
        } else if ( sequencer_menu_section == 1 && menu_item == 3 ) {
          if ( timeline.sequence_count() < 2 )
            message = "Create another sequence first";
          else {
            sequence_append_target =
              ( timeline.sequence_index() + 1 ) % timeline.sequence_count();
            menu_editing = true;
          }
        } else if ( sequencer_menu_section == 2 ) {
          lock();
          const bool changed = menu_item == 0 ? tracks.double_sequence_length()
                                              : tracks.half_sequence_length();
          unlock();
          message = changed ? ( menu_item == 0 ? "Sequence doubled"
                                               : "Sequence halved" )
                            : ( menu_item == 0 ? "Cannot double sequence"
                                               : "Cannot halve sequence" );
          if ( changed ) {
            sequence_row = sequence_column = 0;
            event_drag = false;
            sequence_selection.clear();
          }
        } else if ( sequencer_menu_section == 3 && menu_item == 0 ) {
          menu = Menu::None;
          if ( export_sequence_wav( tracks, project_name,
                                    std::filesystem::current_path() / "exports",
                                    stream, message ) )
            popup = true;
        } else if ( sequencer_menu_section == 3 && menu_item == 1 ) {
          bounce_sequence = true;
          bounce_row = 0;
          menu_editing = false;
          menu = Menu::None;
          navigation.show( Page::Bounce );
        }
      } else if ( confirm && menu_editing && sequencer_menu_section == 1 &&
                  menu_item == 3 && has_soundmaker ) {
        lock();
        const bool changed =
          tracks.append_sequence_to( sequence_append_target );
        const size_t destination = sequence_append_target;
        unlock();
        menu_editing = false;
        message =
          changed ? "Appended to sequence " + std::to_string( destination + 1 )
                  : "Cannot append to that sequence";
        if ( changed ) {
          sequence_row = sequence_column = 0;
          event_drag = false;
          sequence_selection.clear();
        }
      }
    }
  } else if ( navigation.page() == Page::EffectsMixer ) {
    if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( !menu_editing && ( down || repeat_down ) && menu_item < 1 )
      ++menu_item;
    if ( confirm && menu_item == 0 ) {
      lock();
      const bool added = tracks.add_track();
      unlock();
      message = added ? "Added track " + std::to_string( tracks.tracks.size() )
                      : "Maximum 64 tracks";
    } else if ( confirm && menu_item == 1 ) {
      if ( mixer_item >= static_cast<int>( tracks.tracks.size() ) )
        message = "Select a track first";
      else if ( tracks.tracks.size() == 1 )
        message = "At least one track is required";
      else {
        delete_target = DeleteTarget::Track;
        delete_index = static_cast<size_t>( mixer_item );
        delete_prompt =
          "Delete track " + std::to_string( delete_index + 1 ) + "?";
        menu = Menu::ConfirmDelete;
      }
    }
  } else if ( navigation.page() == Page::Chop && has_soundmaker && sampler ) {
    const int last_item =
      chop_mode == ChopMode::Lazy && chop_markers.markers().empty() ? 1 : 2;
    if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
      --menu_item;
    if ( !menu_editing && ( down || repeat_down ) && menu_item < last_item )
      ++menu_item;
    if ( confirm && menu_item == 0 ) {
      menu_editing = !menu_editing;
      chop_edit = false;
    } else if ( confirm && menu_item == 1 ) {
      if ( chop_mode == ChopMode::Lazy ) {
        begin_lazy_chop( sampler_sound );
        if ( lazy_chop_edit )
          menu = Menu::None;
        menu_editing = false;
      } else {
        if ( !menu_editing )
          previous_chop_count = chop_count;
        menu_editing = !menu_editing;
        chop_edit = menu_editing;
      }
    } else if ( confirm && menu_item == 2 &&
                !( chop_mode == ChopMode::Lazy &&
                   chop_markers.markers().empty() ) ) {
      if ( chop_mode == ChopMode::Lazy )
        apply_lazy_chop( sampler_sound );
      else {
        auto regions = sampler_sound.chop_regions(
          static_cast<size_t>( chop_count ), chop_mode );
        if ( regions.empty() )
          message = "Select the main range first";
        else {
          const bool splitting = chop_split_selected;
          lock();
          const bool applied =
            splitting
              ? sampler_sound.replace_chop( sampler_sound.chop_index() - 1,
                                            std::move( regions ) )
              : ( sampler_sound.set_chops( std::move( regions ) ), true );
          unlock();
          if ( applied ) {
            chop_selection.clear();
            chop_count = static_cast<int>( sampler_sound.chop_count() );
            chop_markers.clear();
            chop_split_selected = false;
            message = std::string( splitting ? "Replaced: " : "Applied: " ) +
                      ( chop_mode == ChopMode::Equal ? "Equal" : "Transient" );
            show_soundmaker_page();
          } else
            message = "Cannot split chop";
        }
      }
      menu = Menu::None;
      menu_editing = chop_edit = false;
    } else if ( menu_editing && menu_item == 0 &&
                ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      adjust_chop_mode( ramp.initial() );
    } else if ( chop_edit && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      adjust_chop_count( ramp.initial() );
    }
  } else if ( navigation.page() == Page::Soundmaker && has_soundmaker ) {
    {
      const bool main_sampler = sampler && sampler_sound.chop_index() == 0;
      const int menu_shift = main_sampler && sampler_sound.chop_count() ? 1 : 0;
      const int track_item = menu_shift;
      const int group_item = 1 + menu_shift;
      const int chop_item = 2 + menu_shift;
      const int link_item = ( main_sampler ? 3 : 2 ) + menu_shift;
      const int poly_item = multi_sampler ? 1 : sampler ? link_item + 1 : 1;
      const int sample_rate_item = sampler ? poly_item + 1 : -1;
      const int add_sample_item = multi_sampler ? 2 : 1;
      const int duplicate_sample_item =
        multi_sampler && !current.is_chromatic ? 3 : -1;
      const int delete_sample_item =
        multi_sampler && !current.is_chromatic ? 4 : -1;
      const int replace_sample_item =
        multi_sampler ? ( current.is_chromatic ? 2 : 5 ) : -1;
      const int stretch_page_item = multi_sampler
                                      ? ( current.is_chromatic ? 3 : 6 )
                                      : poly_item + 1 + ( sampler ? 1 : 0 );
      const int normalize_item = multi_sampler
                                   ? ( current.is_chromatic ? 4 : 7 )
                                   : stretch_page_item + 1;
      const int select_chops_item = menu_shift ? 0 : -1;
      const int cherry_item = !multi_sampler && ( !sampler || main_sampler )
                                ? normalize_item + 1
                                : -1;
      const int chop_items_start = normalize_item + 1 + ( cherry_item >= 0 );
      const int split_chop_item =
        sampler && !main_sampler ? chop_items_start : -1;
      const int extract_chop_item =
        sampler && !main_sampler ? chop_items_start + 1 : -1;
      const int duplicate_chop_item =
        sampler && !main_sampler ? chop_items_start + 2 : -1;
      const int delete_chop_item =
        sampler && !main_sampler ? chop_items_start + 3 : -1;
      const int delete_all_chops_item =
        sampler && sampler_sound.chop_count()
          ? chop_items_start + ( split_chop_item >= 0 ) +
              ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
              ( delete_chop_item >= 0 )
          : -1;
      const int delete_selected_chops_item = main_sampler &&
                                                 delete_all_chops_item >= 0 &&
                                                 has_selected_chops( current )
                                               ? delete_all_chops_item + 1
                                               : -1;
      const int bounce_item =
        multi_sampler
          ? ( current.is_chromatic ? 5 : 8 )
          : chop_items_start + ( split_chop_item >= 0 ) +
              ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
              ( delete_chop_item >= 0 ) + ( delete_all_chops_item >= 0 ) +
              ( delete_selected_chops_item >= 0 );
      const int rename_item = bounce_item + 1;
      const int audition_item = rename_item + 1;
      const int delete_item = audition_item + 1;
      std::vector<int> categories{ 1, 2, 4 };
      if ( sampler )
        categories.insert( categories.begin() + 2, 3 );
      if ( soundmaker_menu_section == 0 ) {
        menu_item =
          std::clamp( menu_item, 0, static_cast<int>( categories.size() ) - 1 );
        if ( ( up || repeat_up ) && menu_item > 0 )
          --menu_item;
        if ( ( down || repeat_down ) &&
             menu_item < static_cast<int>( categories.size() ) - 1 )
          ++menu_item;
        if ( confirm ) {
          soundmaker_menu_parent_item = menu_item;
          soundmaker_menu_section =
            categories[static_cast<size_t>( menu_item )];
          if ( soundmaker_menu_section == 1 )
            menu_item = track_item;
          else if ( soundmaker_menu_section == 2 )
            menu_item =
              multi_sampler
                ? current.is_chromatic ? replace_sample_item : add_sample_item
                : stretch_page_item;
          else if ( soundmaker_menu_section == 3 )
            menu_item = select_chops_item >= 0 ? select_chops_item
                        : main_sampler         ? chop_item
                                               : split_chop_item;
          else
            menu_item = bounce_item;
        }
        return;
      }

      std::vector<int> section_items;
      const auto add_item = [&]( int id ) {
        if ( id >= 0 )
          section_items.push_back( id );
      };
      if ( soundmaker_menu_section == 1 ) {
        add_item( track_item );
        if ( sampler )
          add_item( group_item );
        if ( sampler )
          add_item( link_item );
        add_item( poly_item );
        add_item( sample_rate_item );
        add_item( audition_item );
      } else if ( soundmaker_menu_section == 2 ) {
        if ( multi_sampler ) {
          if ( !current.is_chromatic ) {
            add_item( add_sample_item );
            add_item( duplicate_sample_item );
            add_item( delete_sample_item );
          }
          add_item( replace_sample_item );
        }
        add_item( stretch_page_item );
        add_item( normalize_item );
      } else if ( soundmaker_menu_section == 3 ) {
        add_item( select_chops_item );
        add_item( chop_item >= 0 && sampler && main_sampler ? chop_item : -1 );
        add_item( cherry_item );
        add_item( split_chop_item );
        add_item( extract_chop_item );
        add_item( duplicate_chop_item );
        add_item( delete_chop_item );
        add_item( delete_all_chops_item );
        add_item( delete_selected_chops_item );
      } else {
        add_item( bounce_item );
        add_item( rename_item );
        add_item( delete_item );
      }
      if ( section_items.empty() ) {
        soundmaker_menu_section = 0;
        menu_item = 0;
        return;
      }
      auto selected =
        std::find( section_items.begin(), section_items.end(), menu_item );
      if ( selected == section_items.end() )
        selected = section_items.begin();
      size_t selected_index =
        static_cast<size_t>( selected - section_items.begin() );
      if ( !menu_editing && ( up || repeat_up ) && selected_index > 0 )
        --selected_index;
      if ( !menu_editing && ( down || repeat_down ) &&
           selected_index + 1 < section_items.size() )
        ++selected_index;
      menu_item = section_items[selected_index];
      if ( confirm && ( menu_item == track_item ||
                        ( sampler && menu_item == group_item ) ||
                        ( sampler && !group_edit && menu_item == link_item ) ||
                        ( menu_item == poly_item ) ||
                        ( sampler && menu_item == sample_rate_item ) ||
                        menu_item == audition_item ) )
        menu_editing = !menu_editing;
      if ( menu_editing && menu_item == audition_item && ( left || right ) ) {
        const int mode = soundmaker_gated ? 2 : soundmaker_one_shot ? 1 : 0;
        const int next = ( mode + ( right ? 1 : 2 ) ) % 3;
        soundmaker_one_shot = next == 1;
        soundmaker_gated = next == 2;
      }
      if ( menu_item == track_item && menu_editing &&
           ( left || right || repeat_left || repeat_right ) ) {
        lock();
        current.track =
          ( current.track + tracks.tracks.size() +
            ( right || repeat_right ? 1 : tracks.tracks.size() - 1 ) ) %
          tracks.tracks.size();
        if ( group_edit )
          each_sampler_in_group( current.group, [&]( Soundmaker & maker ) {
            maker.track = current.track;
          } );
        unlock();
      }
      if ( sampler && menu_item == group_item && menu_editing &&
           ( left || right || repeat_left || repeat_right ) ) {
        const size_t next_group = tracks.next_sampler_group();
        if ( right || repeat_right )
          current.group = current.group >= next_group ? 0 : current.group + 1;
        else
          current.group = current.group ? current.group - 1 : next_group;
        group_edit = false;
      }
      if ( confirm && !menu_editing && main_sampler &&
           menu_item == chop_item ) {
        if ( group_edit )
          message = "Turn off group edit to chop";
        else {
          chop_split_selected = false;
          view.reset( sound.frames() );
          view.fit( sound.start(), sound.end() );
          menu = Menu::None;
          menu_item = 0;
          navigation.show( Page::Chop );
        }
      } else if ( confirm && !menu_editing && menu_item == split_chop_item ) {
        const size_t available =
          std::min<size_t>( max_sampler_chops - sampler_sound.chop_count() + 1,
                            sampler_sound.end() - sampler_sound.start() );
        if ( available < 2 )
          message = "Chop cannot be split further";
        else {
          chop_split_selected = true;
          chop_count = static_cast<int>( std::min<size_t>( 2, available ) );
          chop_mode = ChopMode::Equal;
          chop_markers.clear();
          view.reset( sound.frames() );
          view.fit( sound.start(), sound.end() );
          menu = Menu::None;
          menu_item = 0;
          navigation.show( Page::Chop );
        }
      } else if ( confirm && !menu_editing && multi_sampler &&
                  !current.is_chromatic && menu_item == add_sample_item ) {
        menu = Menu::None;
        startup_file_browser = false;
        navigation.show( Page::FileExplorer );
      } else if ( confirm && !menu_editing &&
                  menu_item == duplicate_sample_item ) {
        lock();
        const bool duplicated = current.multisampler.duplicate_pad(
          current.multisampler.active_pad() );
        if ( duplicated ) {
          const auto * pad =
            current.multisampler.pad( current.multisampler.active_pad() );
          view.fit( pad->sound.start(), pad->sound.end() );
        }
        unlock();
        message = duplicated ? "Sample duplicated"
                             : "Cannot duplicate sample (64 maximum)";
      } else if ( confirm && !menu_editing &&
                  menu_item == delete_sample_item ) {
        if ( current.multisampler.pads().size() <= 1 ) {
          message = "A multisampler must keep one sample";
        } else {
          delete_target = DeleteTarget::Sample;
          delete_index = current.multisampler.active_pad();
          const auto * pad = current.multisampler.pad( delete_index );
          delete_prompt = "Delete sample " + pad->name + "?";
          menu = Menu::ConfirmDelete;
        }
      } else if ( confirm && !menu_editing && multi_sampler &&
                  menu_item == replace_sample_item ) {
        menu = Menu::None;
        replace_sample_pending = true;
        startup_file_browser = false;
        navigation.show( Page::FileExplorer );
      } else if ( confirm && !menu_editing && menu_item == stretch_page_item ) {
        menu = Menu::None;
        menu_item = 0;
        menu_editing = false;
        if ( main_sampler && begin_batch_stretch( sampler_sound ) ) {
          message = "Time Stretch selected chops";
        } else {
          batch_chop_stretch = false;
          navigation.show( Page::TimeStretch );
          view.fit( edit_sound.start(), edit_sound.end() );
        }
      } else if ( confirm && !menu_editing && menu_item == normalize_item ) {
        lock();
        bool normalized = false;
        if ( multi_sampler ) {
          auto & pads = current.row_sampler().pads();
          if ( current.is_multisampler && multisampler_page == 0 ) {
            for ( auto & pad : pads )
              normalized |=
                normalize_gain( pad.sound, pad.sound.start(), pad.sound.end() );
          } else if ( auto * pad = current.row_sampler().pad(
                        current.row_sampler().active_pad() ) ) {
            normalized = normalize_gain( pad->sound, pad->sound.start(),
                                         pad->sound.end() );
          }
        } else if ( has_selected_chops( current ) ) {
          each_selected_chop( current, [&]( size_t index ) {
            const auto region = sampler_sound.chops()[index];
            const int gain =
              normalized_gain( sampler_sound, region.first, region.second );
            if ( gain != -1000 ) {
              sampler_sound.set_chop_gain_db( index, gain );
              normalized = true;
            }
          } );
        } else {
          normalized =
            normalize_gain( edit_sound, edit_sound.start(), edit_sound.end() );
        }
        unlock();
        message = normalized ? "Normalized" : "No audio to normalize";
      } else if ( confirm && !menu_editing && menu_item == select_chops_item ) {
        if ( chop_selection.size() != sampler_sound.chop_count() )
          chop_selection.assign( sampler_sound.chop_count(), false );
        chop_selection_index =
          std::min( chop_selection_index, sampler_sound.chop_count() - 1 );
        batch_chop_stretch = false;
        menu = Menu::None;
        navigation.show( Page::ChopSelection );
        view.fit( sampler_sound.start(), sampler_sound.end() );
      } else if ( confirm && !menu_editing && menu_item == cherry_item ) {
        cherry_pick = true;
        group_edit = false;
        cherry_pending = cherry_exit = false;
        cherry_marker_undo_valid = false;
        cherry_regions = sound.cherry_regions();
        cherry_selected = 0;
        cherry_cursor = 0;
        cherry_play_start = 0;
        cherry_end_follow_playback = false;
        menu = Menu::None;
        view.reset( sound.frames() );
        lock();
        sound.seek( 0 );
        unlock();
      } else if ( confirm && !menu_editing && menu_item == extract_chop_item ) {
        lock();
        auto extracted = sampler_sound.extract_current_range();
        unlock();
        if ( !extracted.frames() ) {
          message = "Chop has no audio to extract";
        } else {
          auto added = std::make_unique<Soundmaker>();
          added->is_sampler = true;
          added->track = current.track;
          added->filename = current.filename;
          added->sampler = std::move( extracted );
          lock();
          tracks.add_soundmaker( std::move( added ) );
          size_t instance = 1;
          for ( const auto & maker : tracks.soundmakers )
            if ( maker->is_sampler &&
                 maker.get() != tracks.soundmakers[tracks.selected].get() )
              ++instance;
          tracks.soundmakers[tracks.selected]->name =
            "Sampler " + std::to_string( instance );
          unlock();
          sampler = true;
          multi_sampler = false;
          item = 0;
          view.reset( tracks.soundmakers[tracks.selected]->sampler.frames() );
          view.fit( 0, tracks.soundmakers[tracks.selected]->sampler.end() );
          menu = Menu::None;
          message = "Extracted chop to new Sampler";
        }
      } else if ( confirm && !menu_editing &&
                  menu_item == duplicate_chop_item ) {
        lock();
        auto duplicate = sampler_sound.state();
        const size_t source = sampler_sound.chop_index() - 1;
        if ( duplicate.chops.size() >= max_sampler_chops ) {
          message = "Sampler holds up to 128 chops";
        } else {
          duplicate.chops.push_back( duplicate.chops[source] );
          duplicate.chop_parameters.push_back(
            duplicate.chop_parameters[source] );
          sampler_sound.apply_state( duplicate );
          for ( size_t i = 0; i < sampler_sound.chop_count(); ++i )
            sampler_sound.select_chop( 1 );
          chop_count = static_cast<int>( sampler_sound.chop_count() );
          chop_selection.clear();
          view.fit( sampler_sound.start(), sampler_sound.end() );
          message = "Chop duplicated";
        }
        unlock();
      } else if ( confirm && !menu_editing && menu_item == delete_chop_item ) {
        delete_target = DeleteTarget::Chop;
        delete_index = sampler_sound.chop_index() - 1;
        delete_prompt =
          "Delete chop " + std::to_string( delete_index + 1 ) + "?";
        menu = Menu::ConfirmDelete;
      } else if ( confirm && !menu_editing &&
                  menu_item == delete_all_chops_item ) {
        delete_target = DeleteTarget::Chops;
        delete_prompt = "Delete all chops?";
        menu = Menu::ConfirmDelete;
      } else if ( confirm && !menu_editing &&
                  menu_item == delete_selected_chops_item ) {
        delete_chop_indices.clear();
        each_selected_chop( current, [&]( size_t index ) {
          delete_chop_indices.push_back( index );
        } );
        if ( !delete_chop_indices.empty() ) {
          delete_target = DeleteTarget::SelectedChops;
          delete_prompt = "Delete " +
                          std::to_string( delete_chop_indices.size() ) +
                          " selected chops?";
          menu = Menu::ConfirmDelete;
        }
      } else if ( confirm && !menu_editing && menu_item == bounce_item ) {
        bounce_sequence = false;
        bounce_row = 0;
        navigation.show( Page::Bounce );
        menu = Menu::None;
      } else if ( confirm && !menu_editing && menu_item == rename_item ) {
        save_name = current.name;
        save_error.clear();
        name_keyboard.reset();
        menu = Menu::RenameSoundmaker;
      } else if ( confirm && !menu_editing && menu_item == delete_item ) {
        delete_target = DeleteTarget::Soundmaker;
        delete_index = tracks.selected;
        delete_prompt = "Delete " +
                        ( current.name.empty() ? "soundmaker" : current.name ) +
                        "?";
        menu = Menu::ConfirmDelete;
      }
      if ( menu_editing && sampler && !group_edit && menu_item == link_item &&
           ( left || right ) ) {
        lock();
        sampler_sound.toggle_chop_link();
        unlock();
      }
      if ( menu_editing && menu_item == poly_item && ( left || right ) ) {
        lock();
        if ( current.is_multisampler && multisampler_page != 0 ) {
          if ( auto * pad =
                 current.multisampler.pad( current.multisampler.active_pad() ) )
            pad->sound.set_polyphonic( !pad->sound.polyphonic() );
        } else if ( current.is_chromatic ) {
          const bool polyphonic = !current.chromatic.polyphonic();
          current.chromatic.set_polyphonic( polyphonic );
          for ( auto & pad : current.chromatic.pads() )
            pad.sound.set_polyphonic( polyphonic );
        } else if ( has_selected_chops( current ) ) {
          const auto & params = sampler_sound.chop_parameters();
          const auto first =
            std::find( chop_selection.begin(), chop_selection.end(), true );
          const size_t first_index =
            static_cast<size_t>( first - chop_selection.begin() );
          const bool polyphonic = !params[first_index].polyphonic;
          each_selected_chop( current, [&]( size_t index ) {
            sampler_sound.set_chop_polyphonic( index, polyphonic );
          } );
        } else
          sound.set_polyphonic( !sound.polyphonic() );
        unlock();
      }
      if ( menu_editing && sampler && menu_item == sample_rate_item &&
           ( left || right || repeat_left || repeat_right ) ) {
        constexpr int rates[] = { 24000, 12000, 8000, 6000, 4000, 2000 };
        std::vector<int> choices{ 0 };
        for ( int rate : rates )
          if ( rate < sampler_sound.sample_rate() )
            choices.push_back( rate );
        auto selected = std::find( choices.begin(), choices.end(),
                                   sampler_sound.sample_rate_reduction() );
        int index = selected == choices.end()
                      ? 0
                      : static_cast<int>( selected - choices.begin() );
        index = std::clamp( index + ( right || repeat_right ? 1 : -1 ), 0,
                            static_cast<int>( choices.size() ) - 1 );
        lock();
        sampler_sound.set_sample_rate_reduction( choices[index] );
        unlock();
      }
    }
  }
}
