#include "application.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"

#include <algorithm>

bool Application::handle_soundmaker_input( const InputState & controls,
                                           Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger, r2 = controls.r2,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right, zoom_in = controls.zoom_in,
             zoom_out = controls.zoom_out;
  const std::uint64_t input = controls.id;
  bool has_soundmaker = !tracks.soundmakers.empty();
  bool sampler = current.is_sampler;
  const bool multi_sampler = current.is_multisampler || current.is_chromatic;
  AudioSoundmaker & sound = current.sound();
  AudioSoundmaker & edit_sound = current.edit_sound();
  auto & sampler_sound = current.sampler;
  event_drag = false;
  if ( cherry_pick ) {
    if ( cherry_exit ) {
      if ( confirm ) {
        cherry_pick = cherry_exit = cherry_pending = false;
        cherry_menu = cherry_menu_editing = false;
        cherry_end_follow_playback = false;
        lock();
        sound.seek( sound.play_position() );
        unlock();
      } else if ( back ) {
        cherry_exit = false;
        cherry_menu = true;
      }
      return true;
    }
    if ( cherry_menu ) {
      constexpr size_t delete_item = 3;
      constexpr size_t output_item = 4;
      constexpr size_t create_item = 5;
      constexpr size_t exit_item = 6;
      if ( back ) {
        if ( cherry_menu_editing )
          cherry_menu_editing = false;
        else
          cherry_menu = false;
        ramp.release();
        held_input = 0;
      } else if ( trigger && !cherry_regions.empty() && sound.frames() ) {
        lock();
        if ( cherry_menu_item == 2 && cherry_menu_editing &&
             cherry_selected < cherry_regions.size() ) {
          if ( sound.sample_playing() ) {
            sound.toggle_preview();
            cherry_end_follow_playback = false;
          } else {
            cherry_follow_end_index = cherry_selected;
            cherry_cursor = cherry_regions[cherry_selected].second;
            cherry_play_start = cherry_cursor;
            sound.preview( cherry_cursor, sound.frames() );
            cherry_end_follow_playback = true;
          }
        } else {
          const auto & region = cherry_regions[cherry_selected];
          cherry_end_follow_playback = false;
          if ( sound.sample_playing() )
            sound.toggle_preview();
          else
            sound.preview( region.first, region.second );
        }
        unlock();
      } else if ( cherry_menu_editing && cherry_menu_item == output_item &&
                  ( left || right ) ) {
        cherry_create_chops = right;
      } else if ( cherry_menu_editing && cherry_menu_item < delete_item &&
                  cherry_regions.size() && ( left || right || up || down ) ) {
        ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
        held_input = input;
        if ( cherry_menu_item == 0 ) {
          cherry_selected = static_cast<size_t>( std::clamp<long long>(
            static_cast<long long>( cherry_selected ) + ramp.initial(), 0,
            static_cast<long long>( cherry_regions.size() - 1 ) ) );
          const auto & region = cherry_regions[cherry_selected];
          view.fit( region.first, region.second );
        } else {
          auto & region = cherry_regions[cherry_selected];
          adjust_region_boundary( sound, region, { 0, sound.frames() },
                                  cherry_menu_item == 1, ramp.initial() );
          view.follow( cherry_menu_item == 1 ? region.first : region.second );
        }
      } else if ( confirm ) {
        if ( cherry_menu_item == create_item && !cherry_regions.empty() ) {
          const auto output_regions = sound.new_cherry_regions();
          if ( output_regions.empty() ) {
            message = "No new or modified regions";
            return true;
          }
          std::vector<std::unique_ptr<Soundmaker>> created;
          if ( cherry_create_chops ) {
            if ( !current.is_sampler ) {
              message = "Select a Sampler to apply chops";
              return true;
            }
            if ( current.sampler.chop_index() ) {
              message = "Return to the main range to apply chops";
              return true;
            }
            const bool append =
              sound.has_cherry_output() && current.sampler.chop_count() != 0;
            const size_t existing = append ? current.sampler.chop_count() : 0;
            if ( output_regions.size() > max_sampler_chops - existing ) {
              message = "Chops are limited to 128";
              return true;
            }
            lock();
            if ( append ) {
              if ( !current.sampler.add_chops( output_regions ) ) {
                unlock();
                message = "Could not append chops";
                return true;
              }
            } else
              current.sampler.set_chops( output_regions );
            sound.mark_cherry_regions_output();
            unlock();
            chop_selection.clear();
            cherry_pick = cherry_menu = cherry_menu_editing = false;
            cherry_end_follow_playback = false;
            group_edit = false;
            show_soundmaker_page();
            item = 0;
            view.reset( current.sound().frames() );
            view.fit( current.sound().start(), current.sound().end() );
            screens.reset();
            return true;
          } else {
            size_t sampler_number = 1;
            for ( const auto & existing : tracks.soundmakers )
              if ( existing->is_sampler )
                ++sampler_number;
            const size_t sampler_group = tracks.next_sampler_group();
            for ( const auto & region : output_regions ) {
              auto maker = std::make_unique<Soundmaker>();
              maker->is_sampler = true;
              maker->track = current.track;
              maker->group = sampler_group;
              maker->name = "Sampler " + std::to_string( sampler_number++ );
              maker->filename = current.filename;
              maker->sampler.share_samples( sound );
              maker->sampler.set_sample_rate( sound.sample_rate() );
              SoundState state = maker->sampler.state();
              state.start = region.first;
              state.end = region.second;
              if ( !maker->sampler.apply_state( state ) ) {
                created.clear();
                break;
              }
              created.push_back( std::move( maker ) );
            }
          }
          if ( !created.empty() ) {
            lock();
            sound.mark_cherry_regions_output();
            for ( auto & maker : created )
              tracks.add_soundmaker( std::move( maker ) );
            unlock();
            cherry_pick = cherry_menu = cherry_menu_editing = false;
            cherry_end_follow_playback = false;
            sampler = has_soundmaker = true;
            group_edit = false;
            item = 0;
            auto & selected = *tracks.soundmakers[tracks.selected];
            view.reset( selected.sound().frames() );
            view.fit( selected.sound().start(), selected.sound().end() );
            screens.reset();
          } else
            message = "No regions to create";
        } else if ( cherry_menu_item == create_item ) {
          message = "No regions to create";
        } else if ( cherry_menu_item == delete_item &&
                    !cherry_regions.empty() ) {
          if ( cherry_end_follow_playback ) {
            if ( cherry_follow_end_index == cherry_selected )
              cherry_end_follow_playback = false;
            else if ( cherry_follow_end_index > cherry_selected )
              --cherry_follow_end_index;
          }
          cherry_regions.erase( cherry_regions.begin() + cherry_selected );
          cherry_selected =
            cherry_regions.empty()
              ? 0
              : std::min( cherry_selected, cherry_regions.size() - 1 );
          sound.set_cherry_regions( cherry_regions );
        } else if ( cherry_menu_item == exit_item ) {
          cherry_menu = false;
          cherry_exit = true;
        } else if ( ( cherry_menu_item < delete_item ||
                      cherry_menu_item == output_item ) &&
                    !cherry_regions.empty() ) {
          cherry_menu_editing = !cherry_menu_editing;
          ramp.release();
          held_input = 0;
        }
      } else if ( !cherry_menu_editing && ( up || repeat_up ) &&
                  cherry_menu_item > 0 )
        --cherry_menu_item;
      else if ( !cherry_menu_editing && ( down || repeat_down ) &&
                cherry_menu_item < exit_item )
        ++cherry_menu_item;
      if ( ( zoom_in || zoom_out ) && sound.frames() ) {
        const size_t anchor = cherry_regions.empty()
                                ? cherry_cursor
                                : cherry_regions[cherry_selected].first +
                                    ( cherry_regions[cherry_selected].second -
                                      cherry_regions[cherry_selected].first ) /
                                      2;
        view.zoom( zoom_in, anchor );
      }
      return true;
    }
    if ( back ) {
      lock();
      sound.seek( cherry_play_start );
      unlock();
      cherry_cursor = cherry_play_start;
    } else if ( r2 && confirm ) {
      if ( cherry_marker_undo_valid ) {
        if ( cherry_marker_undo_end ) {
          cherry_pending = true;
          if ( cherry_marker_undo_region_added ) {
            const auto marker =
              std::find( cherry_regions.begin(), cherry_regions.end(),
                         cherry_marker_undo_region );
            if ( marker != cherry_regions.end() ) {
              cherry_regions.erase( marker );
              cherry_selected =
                cherry_regions.empty()
                  ? 0
                  : std::min( cherry_selected, cherry_regions.size() - 1 );
              sound.set_cherry_regions( cherry_regions );
            }
          }
        } else
          cherry_pending = false;
        cherry_marker_undo_valid = false;
      }
    } else if ( confirm && sound.frames() ) {
      size_t position;
      lock();
      position = cherry_cursor;
      unlock();
      if ( !cherry_pending ) {
        cherry_start = position;
        cherry_pending = true;
        cherry_marker_undo_valid = true;
        cherry_marker_undo_end = false;
        cherry_marker_undo_region_added = false;
      } else {
        cherry_marker_undo_valid = true;
        cherry_marker_undo_end = true;
        cherry_marker_undo_region_added = position > cherry_start;
        cherry_marker_undo_region = { cherry_start, position };
        if ( position > cherry_start && cherry_regions.size() >= 4096 ) {
          cherry_marker_undo_region_added = false;
          message = "Cherry Pick is limited to 4096 regions";
        } else if ( position > cherry_start ) {
          cherry_regions.emplace_back( cherry_start, position );
          std::sort( cherry_regions.begin(), cherry_regions.end() );
          cherry_selected = static_cast<size_t>(
            std::lower_bound(
              cherry_regions.begin(), cherry_regions.end(),
              std::pair<size_t, size_t>{ cherry_start, position } ) -
            cherry_regions.begin() );
        }
        cherry_pending = false;
        sound.set_cherry_regions( cherry_regions );
      }
    }
    if ( trigger && sound.frames() ) {
      lock();
      if ( sound.sample_playing() )
        sound.toggle_preview();
      else {
        cherry_play_start = cherry_cursor;
        sound.preview( cherry_cursor, sound.frames() );
      }
      unlock();
    }
    if ( r2 && ( left || right || repeat_left || repeat_right ) &&
         !cherry_regions.empty() ) {
      cherry_selected =
        right || repeat_right
          ? std::min( cherry_selected + 1, cherry_regions.size() - 1 )
          : ( cherry_selected ? cherry_selected - 1 : 0 );
      lock();
      sound.preview( cherry_regions[cherry_selected].first,
                     cherry_regions[cherry_selected].second );
      unlock();
      cherry_cursor = cherry_regions[cherry_selected].first;
      cherry_play_start = cherry_cursor;
    } else if ( ( left || right || up || down ) && !r2 ) {
      int direction = ( right || up ) ? 1 : -1;
      cherry_seek_ramp.press( direction, up || down, SDL_GetTicks() );
      cherry_seek_input = input;
      int amount = cherry_seek_ramp.initial();
      size_t position;
      lock();
      position = cherry_cursor;
      unlock();
      const size_t step = std::max<size_t>( 1, view.length() / 312 );
      lock();
      cherry_cursor =
        seek_sample( sound, position, amount, step, 0, sound.frames() );
      unlock();
      cherry_seek_cursor = cherry_cursor;
    }
    if ( ( zoom_in || zoom_out ) && sound.frames() )
      view.zoom( zoom_in, cherry_cursor );
    return true;
  }
  int last_item = 11;
  if ( ( sampler || multi_sampler ) && r2 ) {
    if ( left || right || repeat_left || repeat_right ) {
      lock();
      size_t previous = multi_sampler ? current.row_sampler().active_pad()
                                      : sampler_sound.chop_index();
      const int direction = right || repeat_right ? 1 : -1;
      if ( multi_sampler && current.is_multisampler ) {
        const int pad_count =
          static_cast<int>( current.row_sampler().pads().size() );
        const int last_page = std::max( 1, pad_count );
        if ( multisampler_page == 0 )
          multisampler_page = direction > 0 ? 1 : last_page;
        else if ( direction < 0 && multisampler_page == 1 )
          multisampler_page = 0;
        else if ( direction > 0 && multisampler_page == last_page )
          multisampler_page = 0;
        else
          multisampler_page += direction;
        if ( multisampler_page )
          current.row_sampler().select_pad(
            multisampler_page - 1 -
            static_cast<int>( current.row_sampler().active_pad() ) );
        multisampler_item = 0;
      } else if ( multi_sampler )
        current.row_sampler().select_pad( direction );
      else
        sampler_sound.select_chop( right || repeat_right ? 1 : -1 );
      size_t selected = multi_sampler ? current.row_sampler().active_pad()
                                      : sampler_sound.chop_index();
      unlock();
      editing = false;
      ramp.release();
      held_input = 0;
      if ( previous != selected || current.is_multisampler ) {
        auto & selected_sound = current.edit_sound();
        view.reset( selected_sound.frames() );
        view.fit( selected_sound.start(), selected_sound.end() );
      }
    }
    return true;
  }
  if ( edit_sound.frames() && item < 2 && ( zoom_in || zoom_out ) )
    view.zoom( zoom_in, item == 1 ? edit_sound.end() : edit_sound.start() );
  if ( trigger && edit_sound.frames() ) {
    lock();
    if ( soundmaker_gated ) {
      edit_sound.press();
      soundmaker_gated_target = &edit_sound;
    } else if ( soundmaker_one_shot )
      edit_sound.press();
    else
      edit_sound.toggle_playback();
    unlock();
  }
  if ( !editing && !edit_sound.frames() ) {
    item = 0;
  } else if ( edit_sound.frames() ) {
    if ( confirm ) {
      if ( group_edit && item < 2 ) {
        message = "Turn off group edit to change Start/End";
        editing = false;
      } else
        editing = !editing;
      ramp.release();
      held_input = 0;
    } else if ( back ) {
      if ( !editing && sampler && sampler_sound.chop_count() ) {
        chop_grid_cursor =
          sampler_sound.chop_index()
            ? sampler_sound.chop_display_index( sampler_sound.chop_index() - 1 )
            : std::min( chop_grid_cursor, sampler_sound.chop_count() - 1 );
        navigation.show( Page::ChopGrid );
        ramp.release();
        held_input = 0;
        return true;
      }
      editing = false;
      ramp.release();
      held_input = 0;
    } else if ( !editing ) {
      if ( ( up || repeat_up ) && item > 0 )
        --item;
      if ( ( down || repeat_down ) && item < last_item )
        ++item;
    } else if ( item < 2 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      if ( item == 0 )
        adjust_range( current, true, view.scale( ramp.initial() ) );
      if ( item == 1 )
        adjust_range( current, false, view.scale( ramp.initial() ) );
      unlock();
      boundary_preview_cursor = audition_boundary( edit_sound, item == 0 );
      boundary_preview_input = input;
    } else if ( item == 2 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      edit_sound.adjust_loop_point( view.scale( ramp.initial() ) );
      unlock();
    } else if ( item == 3 && ( left || right || up || down ) ) {
      const int step = ( right || up ) ? 1 : -1;
      const int mode = static_cast<int>( edit_sound.loop_mode() );
      lock();
      edit_sound.set_loop_mode(
        static_cast<LoopMode>( ( mode + step + 3 ) % 3 ) );
      unlock();
    } else if ( item == 4 && ( left || right ) ) {
      lock();
      toggle_gate( current );
      unlock();
    } else if ( item == 5 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      adjust_pitch( current, ramp.initial() );
      unlock();
    } else if ( ( item == 6 || item == 7 ) &&
                ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      AudioSoundmaker * target = &edit_sound;
      if ( multi_sampler )
        if ( auto * pad =
               current.row_sampler().pad( current.row_sampler().active_pad() ) )
          target = &pad->sound;
      const int delta = ramp.initial();
      adjust_envelope( current, *target, item == 6, delta );
      unlock();
    } else if ( item == 8 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      AudioSoundmaker * target = &edit_sound;
      if ( multi_sampler )
        if ( auto * pad =
               current.row_sampler().pad( current.row_sampler().active_pad() ) )
          target = &pad->sound;
      adjust_gain( current, *target, ramp.initial() );
      unlock();
    } else if ( item == 9 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      AudioSoundmaker * target = &edit_sound;
      if ( multi_sampler )
        if ( auto * pad =
               current.row_sampler().pad( current.row_sampler().active_pad() ) )
          target = &pad->sound;
      adjust_tone( current, *target, ramp.initial() );
      unlock();
    } else if ( item == 10 && ( left || right || up || down ) ) {
      lock();
      edit_sound.set_reverse( !edit_sound.reverse() );
      unlock();
    } else if ( item == 11 && ( left || right || up || down ) ) {
      ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
      held_input = input;
      lock();
      AudioSoundmaker * target = &edit_sound;
      if ( multi_sampler )
        if ( auto * pad =
               current.row_sampler().pad( current.row_sampler().active_pad() ) )
          target = &pad->sound;
      adjust_pan( current, *target, ramp.initial() );
      unlock();
    }
  }
  return false;
}
