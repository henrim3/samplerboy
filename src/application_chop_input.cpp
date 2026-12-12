#include "application.h"
#include "chop_grid_layout.h"
#include "sample_seeking.h"

#include <algorithm>

void Application::handle_chop_grid_input( const InputState & controls,
                                          Soundmaker & current ) {
  if ( !current.is_sampler || !current.sampler.chop_count() ) {
    navigation.show( Page::Soundmaker );
    return;
  }
  auto & sampler_sound = current.sampler;
  if ( controls.back )
    return;
  const size_t count = sampler_sound.chop_count();
  const size_t columns = chop_grid_column_count( count );
  chop_grid_cursor = std::min( chop_grid_cursor, count - 1 );
  if ( ( controls.left || controls.repeat_left ) && chop_grid_cursor )
    --chop_grid_cursor;
  else if ( ( controls.right || controls.repeat_right ) &&
            chop_grid_cursor + 1 < count )
    ++chop_grid_cursor;
  else if ( controls.up || controls.repeat_up ) {
    if ( chop_grid_cursor >= columns )
      chop_grid_cursor -= columns;
  } else if ( controls.down || controls.repeat_down ) {
    if ( chop_grid_cursor + columns < count )
      chop_grid_cursor += columns;
  }
  lock();
  const size_t selected_chop =
    sampler_sound.chop_at_display_index( chop_grid_cursor );
  const size_t target = selected_chop + 1;
  while ( sampler_sound.chop_index() != target )
    sampler_sound.select_chop( sampler_sound.chop_index() < target ? 1 : -1 );
  unlock();
  if ( controls.confirm || controls.trigger ) {
    view.reset( sampler_sound.frames() );
    view.fit( sampler_sound.start(), sampler_sound.end() );
    if ( controls.trigger ) {
      const auto & region = sampler_sound.chops()[selected_chop];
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
    } else {
      item = 0;
      navigation.show( Page::Soundmaker );
    }
  }
}

void Application::handle_chop_input( const InputState & controls,
                                     Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger, r2 = controls.r2,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             zoom_in = controls.zoom_in, zoom_out = controls.zoom_out;
  const std::uint64_t input = controls.id;
  AudioSoundmaker & sound = current.sound();
  AudioSoundmaker & edit_sound = current.edit_sound();
  auto & sampler_sound = current.sampler;
  const bool has_soundmaker = !tracks.soundmakers.empty();
  const bool sampler = current.is_sampler;
  event_drag = false;
  if ( has_soundmaker && sampler ) {
    if ( lazy_chop_edit ) {
      if ( lazy_chop_menu ) {
        if ( trigger && sound.frames() ) {
          lock();
          if ( sound.sample_playing() )
            sound.toggle_preview();
          else {
            cherry_play_start = cherry_cursor;
            sound.preview( cherry_cursor, chop_markers.next_after(
                                            cherry_cursor, sound.end() ) );
          }
          unlock();
        } else if ( back ) {
          if ( lazy_chop_menu_editing )
            lazy_chop_menu_editing = false;
          else
            lazy_chop_menu = false;
          ramp.release();
        } else if ( lazy_chop_menu_editing &&
                    ( left || right || up || down ) ) {
          ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
          held_input = input;
          adjust_lazy_chop_menu( sampler_sound, ramp.initial() );
        } else if ( confirm ) {
          lazy_chop_menu_editing = !lazy_chop_menu_editing;
          ramp.release();
        } else if ( !lazy_chop_menu_editing && ( up || repeat_up ) ) {
          lazy_chop_menu_item =
            lazy_chop_menu_item ? lazy_chop_menu_item - 1 : 0;
        } else if ( !lazy_chop_menu_editing && ( down || repeat_down ) ) {
          lazy_chop_menu_item = std::min<size_t>( 1, lazy_chop_menu_item + 1 );
        }
      } else if ( back ) {
        finish_lazy_chop( sampler_sound );
      } else if ( r2 && trigger && chop_markers.markers().size() > 1 &&
                  chop_markers.erase_selected() ) {
        message = "Removed chop boundary";
      } else if ( trigger && sound.frames() ) {
        lock();
        if ( sound.sample_playing() )
          sound.toggle_preview();
        else {
          cherry_cursor =
            std::clamp( cherry_cursor, sound.start(), sound.end() );
          cherry_play_start = cherry_cursor;
          sound.preview( cherry_cursor, chop_markers.next_after(
                                          cherry_cursor, sound.end() ) );
        }
        unlock();
      } else if ( confirm ) {
        lock();
        cherry_cursor =
          sound.sample_playing() ? sound.play_position() : cherry_cursor;
        unlock();
        mark_lazy_chop( sampler_sound );
      } else if ( ( left || right || up || down ) && !r2 ) {
        const int direction = ( right || up ) ? 1 : -1;
        cherry_seek_ramp.press( direction, up || down, SDL_GetTicks() );
        cherry_seek_input = input;
        const int amount = cherry_seek_ramp.initial();
        const size_t step = std::max<size_t>( 1, view.length() / 312 );
        lock();
        cherry_cursor = seek_sample( sound, cherry_cursor, amount, step,
                                     sound.start(), sound.end() );
        unlock();
        cherry_seek_cursor = cherry_cursor;
      }
    } else {
      const int last_item =
        chop_mode == ChopMode::Lazy && chop_markers.markers().empty() ? 1 : 2;
      if ( back ) {
        if ( menu_editing ) {
          menu_editing = chop_edit = false;
          ramp.release();
        } else {
          chop_split_selected = false;
          show_soundmaker_page();
          menu_item = 0;
          chop_markers.clear();
        }
      } else if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 ) {
        --menu_item;
      } else if ( !menu_editing && ( down || repeat_down ) &&
                  menu_item < last_item ) {
        ++menu_item;
      } else if ( confirm && menu_item == 0 ) {
        menu_editing = !menu_editing;
        ramp.release();
      } else if ( confirm && menu_item == 1 && chop_mode == ChopMode::Lazy ) {
        begin_lazy_chop( sampler_sound );
      } else if ( confirm && menu_item == 1 ) {
        if ( !menu_editing )
          previous_chop_count = chop_count;
        menu_editing = !menu_editing;
        chop_edit = menu_editing;
        ramp.release();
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
              message =
                std::string( splitting ? "Replaced: " : "Applied: " ) +
                ( chop_mode == ChopMode::Equal ? "Equal" : "Transient" );
              show_soundmaker_page();
            } else
              message = "Cannot split chop";
          }
        }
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
    }
  }
  if ( trigger && has_soundmaker && !lazy_chop_edit ) {
    lock();
    edit_sound.toggle_playback();
    unlock();
  }
  if ( has_soundmaker && ( zoom_in || zoom_out ) ) {
    const size_t anchor =
      lazy_chop_edit ? cherry_cursor
                     : sound.start() + ( sound.end() - sound.start() ) / 2;
    view.zoom( zoom_in, anchor );
  }
}
