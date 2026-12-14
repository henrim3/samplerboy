#include "application.h"
#include "chop_grid_layout.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"

#include <algorithm>

static size_t combo_address( size_t set, size_t bank, size_t pad ) {
  return ( set * sampler_combo_banks_per_set + bank ) *
           sampler_combo_pad_count +
         pad;
}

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

void Application::handle_combo_pads_input( const InputState & controls,
                                           Soundmaker & current ) {
  if ( !current.is_sampler || !current.sampler.chop_count() ) {
    navigation.show( current.is_sampler ? Page::ChopGrid : Page::Soundmaker );
    return;
  }
  auto & sound = current.sampler;
  if ( controls.combo_bank_down && controls.combo_bank >= 0 )
    combo_bank = static_cast<size_t>( controls.combo_bank );
  if ( controls.combo_down && controls.combo_face == 0 &&
       controls.combo_direction == -1 ) {
    combo_set = ( combo_set + 1 ) % sampler_combo_set_count;
    return;
  }
  if ( controls.combo_down && controls.combo_direction >= 0 &&
       controls.combo_face >= 0 ) {
    static constexpr std::array<size_t, 4> pad_row_for_direction{ 0, 2, 3, 1 };
    const size_t pad = pad_row_for_direction[controls.combo_direction] * 4 +
                       static_cast<size_t>( controls.combo_face );
    const int chop =
      sound.combo_chops()[combo_address( combo_set, combo_bank, pad )];
    if ( chop >= 0 && static_cast<size_t>( chop ) < sound.chop_count() ) {
      combo_pad_triggered_at[pad] = SDL_GetTicks();
      chop_grid_cursor =
        sound.chop_display_index( static_cast<size_t>( chop ) );
      lock();
      const size_t target = static_cast<size_t>( chop ) + 1;
      while ( sound.chop_index() != target )
        sound.select_chop( sound.chop_index() < target ? 1 : -1 );
      if ( sequence_recording && !sequence_record_count_in ) {
        const size_t snap = snap_options[snap_index].ticks;
        const size_t step = sound.play_step();
        const size_t loop_length =
          static_cast<size_t>( sound.sequence_bars() ) *
          AudioSoundmaker::ticks_per_bar;
        const size_t start = quantize_record_start( step, snap, loop_length );
        const SequenceEvents before = sound.sequence_state();
        const auto existing = sequence_event_at( sound, target - 1, start, 1 );
        if ( existing.first < sound.sequence_rows() )
          sound.remove_event( existing.first, existing.second );
        if ( sound.place_event( target - 1, start ) ) {
          sound.resize_event( target - 1, start, snap );
          save_sequence_undo( sound, before );
        }
      }
      const auto & region = sound.chops()[static_cast<size_t>( chop )];
      const auto positions = sound.play_positions();
      const bool playing_selected = std::any_of(
        positions.begin(), positions.end(), [&]( size_t position ) {
          return position >= region.first && position < region.second;
        } );
      if ( soundmaker_gated ) {
        sound.press();
        soundmaker_gated_target = &sound;
        combo_gated_faces |=
          static_cast<std::uint8_t>( 1u << controls.combo_face );
      } else if ( soundmaker_one_shot || !playing_selected )
        sound.press();
      else
        sound.stop_audition();
      unlock();
    }
    return;
  }
  if ( controls.combo_up && soundmaker_gated_target == &sound &&
       controls.combo_face >= 0 ) {
    combo_gated_faces &= static_cast<std::uint8_t>(
      ~( 1u << static_cast<unsigned>( controls.combo_face ) ) );
    if ( !combo_gated_faces ) {
      lock();
      sound.stop_audition();
      unlock();
      soundmaker_gated_target = nullptr;
    }
  }
  if ( controls.y && controls.combo_direction < 0 ) {
    if ( soundmaker_gated_target == &sound ) {
      lock();
      sound.stop_audition();
      unlock();
      soundmaker_gated_target = nullptr;
      combo_gated_faces = 0;
    }
    combo_map_editing = false;
    navigation.show( Page::ComboMap );
  } else if ( controls.back && controls.combo_direction < 0 ) {
    if ( soundmaker_gated_target == &sound ) {
      lock();
      sound.stop_audition();
      unlock();
      soundmaker_gated_target = nullptr;
      combo_gated_faces = 0;
    }
    navigation.show( combo_return_page );
  }
}

void Application::handle_combo_map_input( const InputState & controls,
                                          Soundmaker & current ) {
  if ( !current.is_sampler || !current.sampler.chop_count() ) {
    combo_map_editing = false;
    navigation.show( current.is_sampler ? Page::ChopGrid : Page::Soundmaker );
    return;
  }
  auto & sound = current.sampler;
  if ( controls.combo_bank_down && controls.combo_bank >= 0 )
    combo_bank = static_cast<size_t>( controls.combo_bank );
  if ( controls.back ) {
    navigation.show( Page::ComboPads );
    return;
  }
  const size_t row = combo_map_cursor / 4;
  const size_t column = combo_map_cursor % 4;
  if ( ( controls.up || controls.repeat_up ) && row )
    combo_map_cursor -= 4;
  else if ( ( controls.down || controls.repeat_down ) && row < 3 )
    combo_map_cursor += 4;
  else if ( ( controls.left || controls.repeat_left ) && column )
    --combo_map_cursor;
  else if ( ( controls.right || controls.repeat_right ) && column < 3 )
    ++combo_map_cursor;
  else if ( controls.confirm ) {
    combo_map_value = sound.combo_chops()[combo_address( combo_set, combo_bank,
                                                         combo_map_cursor )];
    chop_grid_cursor =
      combo_map_value >= 0
        ? sound.chop_display_index( static_cast<size_t>( combo_map_value ) )
        : 0;
    combo_map_editing = false;
    navigation.show( Page::ComboChopPicker );
  } else if ( controls.trigger ) {
    lock();
    sound.set_combo_chop(
      combo_address( combo_set, combo_bank, combo_map_cursor ), -1 );
    unlock();
    message = "Pad cleared";
  }
}

void Application::handle_combo_chop_picker_input( const InputState & controls,
                                                  Soundmaker & current ) {
  if ( !current.is_sampler || !current.sampler.chop_count() ) {
    navigation.show( Page::ComboMap );
    return;
  }
  auto & sound = current.sampler;
  const size_t count = sound.chop_count();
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

  const size_t selected_chop = sound.chop_at_display_index( chop_grid_cursor );
  lock();
  const size_t target = selected_chop + 1;
  while ( sound.chop_index() != target )
    sound.select_chop( sound.chop_index() < target ? 1 : -1 );
  if ( controls.confirm ) {
    sound.set_combo_chop(
      combo_address( combo_set, combo_bank, combo_map_cursor ),
      static_cast<int>( selected_chop ) );
    combo_map_value = static_cast<int>( selected_chop );
    combo_map_editing = false;
    message = "Pad assigned to chop " + std::to_string( selected_chop + 1 );
    navigation.show( Page::ComboMap );
  } else if ( controls.trigger ) {
    const auto & region = sound.chops()[selected_chop];
    const auto positions = sound.play_positions();
    const bool playing_selected =
      std::any_of( positions.begin(), positions.end(), [&]( size_t position ) {
        return position >= region.first && position < region.second;
      } );
    if ( soundmaker_gated ) {
      sound.press();
      soundmaker_gated_target = &sound;
    } else if ( soundmaker_one_shot || !playing_selected )
      sound.press();
    else
      sound.stop_audition();
  } else if ( controls.back ) {
    navigation.show( Page::ComboMap );
  }
  unlock();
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
