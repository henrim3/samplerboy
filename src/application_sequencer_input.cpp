#include "application.h"
#include "chop_grid_layout.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cmath>

void Application::save_sequence_undo( AudioSoundmaker & sound,
                                      const SequenceEvents & before ) {
  if ( sequence_hold_undo_active )
    return;
  if ( before == sound.sequence_state() )
    return;
  sequence_undo_events = before;
  sequence_undo_sound = &sound;
  sequence_undo_index = sound.sequence_index();
  sequence_undo_available = true;
}

void Application::finish_sequence_recording() {
  if ( !sequence_record_sound )
    return;
  lock();
  auto & sound = *sequence_record_sound;
  if ( sound.sequence_index() == sequence_record_index &&
       sound.event_length( sequence_record_row, sequence_record_start ) ) {
    const size_t loop_length = static_cast<size_t>( sound.sequence_bars() ) *
                               AudioSoundmaker::ticks_per_bar;
    const size_t step = sound.play_step();
    const size_t snap = snap_options[snap_index].ticks;
    const size_t length = quantize_record_length(
      sequence_record_step, step, loop_length, sequence_record_start, snap );
    sound.resize_event( sequence_record_row, sequence_record_start, length );
    save_sequence_undo( sound, sequence_record_before );
  }
  unlock();
  sequence_record_sound = nullptr;
}

void Application::handle_sequence_step_edit_input( const InputState & controls,
                                                   Soundmaker & current ) {
  if ( !current.is_sampler || !current.sampler.chop_count() ) {
    sequence_step_edit = false;
    return;
  }
  auto & sound = current.sound();
  const size_t count = current.sampler.chop_count();
  const size_t columns = chop_grid_column_count( count );
  sequence_step_edit_cursor = std::min( sequence_step_edit_cursor, count - 1 );
  if ( controls.back ) {
    sequence_step_edit = false;
    return;
  }
  auto apply_column = [&] {
    bool overlap = false;
    lock();
    for ( size_t row = 0; row < count; ++row ) {
      const size_t existing =
        sound.event_length( row, sequence_step_edit_column );
      if ( existing ) {
        sequence_step_edit_lengths[row] = existing;
        sound.remove_event( row, sequence_step_edit_column );
      }
    }
    for ( size_t row = 0; row < count; ++row ) {
      if ( !sequence_step_edit_chops[row] )
        continue;
      if ( !sound.place_event( row, sequence_step_edit_column ) ) {
        sequence_step_edit_chops[row] = false;
        overlap = true;
        continue;
      }
      const size_t length = sequence_step_edit_lengths[row]
                              ? sequence_step_edit_lengths[row]
                              : snap_options[snap_index].ticks;
      sound.resize_event( row, sequence_step_edit_column, length );
      sequence_step_edit_lengths[row] = length;
    }
    save_sequence_undo( sound, sequence_step_edit_before );
    unlock();
    if ( overlap )
      message = "Overlapping chops were skipped";
  };
  const bool step_left = controls.left || controls.repeat_left;
  const bool step_right = controls.right || controls.repeat_right;
  if ( controls.r2 && ( step_left || step_right ) ) {
    sequence_step_edit_column =
      move_sequence_column( sequence_step_edit_column, step_right ? 1 : -1,
                            snap_options[snap_index].ticks );
    for ( size_t row = 0; row < count; ++row ) {
      sequence_step_edit_lengths[row] =
        sound.event_length( row, sequence_step_edit_column );
      sequence_step_edit_chops[row] = sequence_step_edit_lengths[row] != 0;
    }
  } else if ( step_left && sequence_step_edit_cursor )
    --sequence_step_edit_cursor;
  else if ( step_right && sequence_step_edit_cursor + 1 < count )
    ++sequence_step_edit_cursor;
  else if ( ( controls.up || controls.repeat_up ) &&
            sequence_step_edit_cursor >= columns )
    sequence_step_edit_cursor -= columns;
  else if ( ( controls.down || controls.repeat_down ) &&
            sequence_step_edit_cursor + columns < count )
    sequence_step_edit_cursor += columns;
  else if ( controls.confirm ) {
    sequence_step_edit_chops[sequence_step_edit_cursor] =
      !sequence_step_edit_chops[sequence_step_edit_cursor];
    apply_column();
  } else if ( controls.y ) {
    const bool select_all =
      std::find( sequence_step_edit_chops.begin(),
                 sequence_step_edit_chops.end(),
                 false ) != sequence_step_edit_chops.end();
    std::fill( sequence_step_edit_chops.begin(), sequence_step_edit_chops.end(),
               select_all );
    apply_column();
  } else if ( controls.trigger ) {
    lock();
    sound.audition( sequence_step_edit_cursor, gated_audition,
                    sequencer_one_shot );
    audition_held = true;
    unlock();
  }
}

void Application::handle_sequencer_input( const InputState & controls,
                                          Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             confirm_up = controls.confirm_up, back = controls.back,
             trigger = controls.trigger, y = controls.y, r2 = controls.r2,
             zoom_in = controls.zoom_in, zoom_out = controls.zoom_out;
  const std::uint64_t input = controls.id;
  AudioSoundmaker & sound = current.sound();
  if ( ( controls.focus_lost || controls.gamepad_removed ||
         controls.confirm_up ) &&
       sequence_hold_undo_active ) {
    lock();
    sequence_hold_undo_active = false;
    if ( sequence_hold_sound == &sound &&
         sequence_hold_index == sound.sequence_index() )
      save_sequence_undo( sound, sequence_hold_before );
    unlock();
  }
  if ( sequence_step_edit ) {
    handle_sequence_step_edit_input( controls, current );
    return;
  }
  if ( sequence_record_sound && ( controls.trigger_up || controls.focus_lost ||
                                  controls.gamepad_removed ) )
    finish_sequence_recording();
  if ( ( controls.focus_lost || controls.gamepad_removed ) &&
       sequence_hold_undo_active ) {
    lock();
    sequence_hold_undo_active = false;
    if ( sequence_hold_sound == &sound &&
         sequence_hold_index == sound.sequence_index() )
      save_sequence_undo( sound, sequence_hold_before );
    unlock();
  }
  if ( confirm && r2 && menu == Menu::None && !popup &&
       !select_control.held() ) {
    lock();
    sequence_row = std::min( sequence_row, sound.sequence_rows() - 1 );
    sequence_selection = sequence_events_in_region(
      sound, sequence_row, sequence_row, 0, AudioSoundmaker::sequence_length );
    sequence_marquee = false;
    sequence_move_held = false;
    sequence_note_move = false;
    sequence_note_moved = false;
    event_drag = false;
    unlock();
    return;
  }
  if ( r2 && back && menu == Menu::None && !popup ) {
    if ( sequence_undo_available && sequence_undo_sound == &sound &&
         sequence_undo_index == sound.sequence_index() ) {
      lock();
      sound.set_sequence_state( sequence_undo_events );
      unlock();
      sequence_undo_available = false;
    }
    return;
  }
  if ( back && sequence_marquee && menu == Menu::None && !popup ) {
    sequence_selection.clear();
    sequence_row = marquee_row;
    sequence_column = marquee_column;
    sequence_marquee = false;
    sequence_move_held = false;
  } else if ( back && menu == Menu::None && !popup &&
              !sequence_selection.empty() ) {
    sequence_selection.clear();
    sequence_move_held = false;
    sequence_note_move = false;
    sequence_note_moved = false;
  }
  if ( y && menu == Menu::None && !popup && !select_control.held() && !r2 ) {
    if ( sequence_marquee || !sequence_selection.empty() ) {
      lock();
      if ( sequence_marquee ) {
        const size_t first_row = std::min( marquee_row, sequence_row );
        const size_t last_row = std::max( marquee_row, sequence_row );
        const size_t first_col = std::min( marquee_column, sequence_column );
        const size_t last_col = std::max( marquee_column, sequence_column );
        sequence_selection = sequence_events_in_region(
          sound, first_row, last_row, first_col, last_col );
      }
      sequence_clipboard.clear();
      if ( !sequence_selection.empty() ) {
        size_t min_row = sound.sequence_rows(),
               min_col = AudioSoundmaker::sequence_length;
        for ( const auto [row, col] : sequence_selection ) {
          min_row = std::min( min_row, row );
          min_col = std::min( min_col, col );
        }
        for ( const auto [row, col] : sequence_selection )
          sequence_clipboard.push_back(
            { row - min_row, col - min_col, sound.event_length( row, col ) } );
      }
      unlock();
      sequence_selection.clear();
      if ( sequence_marquee ) {
        sequence_row = marquee_row;
        sequence_column = marquee_column;
        sequence_marquee = false;
      }
      sequence_move_held = false;
    } else {
      sequence_marquee = true;
      marquee_row = sequence_row;
      marquee_column = sequence_column;
      sequence_selection.clear();
      sequence_move_held = false;
      event_drag = false;
    }
  }
  if ( trigger && r2 && menu == Menu::None && !popup &&
       !select_control.held() ) {
    if ( snap_index == 0 )
      snap_index = grid_snap_index;
    else {
      grid_snap_index = snap_index;
      snap_index = 0;
    }
  }
  lock();
  const bool track_undo =
    confirm ||
    ( confirm_up && sequence_note_move && !sequence_note_moved &&
      !sequence_selection.empty() ) ||
    ( trigger && ( sequence_marquee || !sequence_selection.empty() ) && !r2 ) ||
    ( sequence_move_held && !sequence_selection.empty() &&
      ( up || down || left || right ) ) ||
    ( event_drag && ( up || down || left || right ) ) ||
    ( y && r2 && !sequence_marquee && !sequence_clipboard.empty() );
  const SequenceEvents before =
    track_undo ? sound.sequence_state() : SequenceEvents{};
  if ( confirm && !sequence_hold_undo_active ) {
    sequence_hold_before = before;
    sequence_hold_sound = &sound;
    sequence_hold_index = sound.sequence_index();
    sequence_hold_undo_active = true;
  }
  sequence_row = std::min( sequence_row, sound.sequence_rows() - 1 );
  if ( ( up || down || left || right ) && !controls.confirm_held &&
       !sequence_marquee ) {
    sequence_selection.clear();
    sequence_move_held = false;
  }
  if ( confirm && menu == Menu::None && !popup && !sequence_marquee &&
       sequence_selection.empty() && !sequence_note_move ) {
    const auto event = sequence_event_at( sound, sequence_row, sequence_column,
                                          snap_options[snap_index].ticks );
    if ( event.first < sound.sequence_rows() ) {
      sequence_selection = { event };
      sequence_note_move = true;
      sequence_note_moved = false;
      sequence_move_held = true;
    }
  }
  if ( sequence_note_move && ( up || down || left || right ) )
    sequence_note_moved = true;
  if ( confirm && ( sequence_marquee || !sequence_selection.empty() ) )
    sequence_move_held = true;
  const bool deleting_selection =
    trigger && ( sequence_marquee || !sequence_selection.empty() ) && !r2;
  if ( deleting_selection ) {
    for ( const auto [row, col] : sequence_selection )
      sound.remove_event( row, col );
    sequence_selection.clear();
    if ( sequence_marquee ) {
      sequence_row = marquee_row;
      sequence_column = marquee_column;
      sequence_marquee = false;
    }
    sequence_move_held = false;
  }
  if ( trigger && sequence_recording && has_soundmaker && menu == Menu::None &&
       !popup ) {
    sound.audition( sequence_row, gated_audition, sequencer_one_shot );
    audition_held = true;
    const size_t snap = snap_options[snap_index].ticks;
    const size_t step = sound.play_step();
    const size_t loop_length = static_cast<size_t>( sound.sequence_bars() ) *
                               AudioSoundmaker::ticks_per_bar;
    const size_t start = quantize_record_start( step, snap, loop_length );
    if ( !sequence_record_sound ) {
      sequence_record_before = sound.sequence_state();
      const auto existing = sequence_event_at( sound, sequence_row, start, 1 );
      if ( existing.first < sound.sequence_rows() )
        sound.remove_event( existing.first, existing.second );
      if ( sound.place_event( sequence_row, start ) ) {
        sequence_record_sound = &sound;
        sequence_record_index = sound.sequence_index();
        sequence_record_row = sequence_row;
        sequence_record_start = start;
        sequence_record_step = step;
      }
    }
  }
  if ( trigger && has_soundmaker && !sequence_record_count_in &&
       !sequence_recording && !audition_held && !r2 && !sequence_marquee &&
       !deleting_selection && sequence_selection.empty() ) {
    sound.audition( sequence_row, gated_audition, sequencer_one_shot );
    audition_held = true;
  }
  if ( up || down ) {
    row_ramp.press( down ? 1 : -1, false, SDL_GetTicks() );
    row_input = input;
    const int delta = row_ramp.initial();
    if ( sequence_move_held && !sequence_selection.empty() ) {
      const int direction = delta > 0 ? 1 : -1;
      for ( int i = 0; i < std::abs( delta ); ++i ) {
        if ( !translate_sequence_events( sound, sequence_selection, direction,
                                         0 ) )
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
  }
  const size_t snap = snap_options[snap_index].ticks;
  if ( left || right ) {
    column_ramp.press( right ? 1 : -1, false, SDL_GetTicks() );
    column_input = input;
    const int delta = column_ramp.initial();
    if ( sequence_move_held && !sequence_selection.empty() ) {
      const int direction = delta > 0 ? 1 : -1;
      for ( int i = 0; i < std::abs( delta ); ++i ) {
        const size_t step =
          move_sequence_column( sequence_column, direction, snap );
        const int shift =
          static_cast<int>( step ) - static_cast<int>( sequence_column );
        if ( !translate_sequence_events( sound, sequence_selection, 0, shift ) )
          break;
        sequence_column = step;
        if ( sequence_marquee )
          marquee_column = static_cast<size_t>( std::clamp(
            static_cast<int>( marquee_column ) + shift, 0,
            static_cast<int>( AudioSoundmaker::sequence_length ) - 1 ) );
      }
    } else
      sequence_column =
        std::max( event_drag ? drag_start : size_t( 0 ),
                  move_sequence_column( sequence_column, delta, snap ) );
  }
  if ( event_drag && ( left || right ) )
    sequence_column = resize_snapped_event( sound, drag_row, drag_start,
                                            sequence_column, snap );
  if ( confirm && has_soundmaker && !sequence_recording && !sequence_marquee &&
       sequence_selection.empty() ) {
    event_drag =
      place_snapped_event( sound, sequence_row, sequence_column, snap );
    drag_row = sequence_row;
    drag_start = sequence_column;
  }
  if ( y && r2 && menu == Menu::None && !popup && !select_control.held() &&
       !sequence_marquee && !sequence_clipboard.empty() ) {
    for ( const auto & event : sequence_clipboard ) {
      const size_t row = sequence_row + event[0],
                   col = sequence_column + event[1];
      if ( row >= sound.sequence_rows() ||
           col + event[2] > AudioSoundmaker::sequence_length )
        continue;
      bool clear = true;
      for ( size_t t = col; t < col + event[2]; ++t )
        if ( sound.event_length( row, t ) )
          clear = false;
      if ( clear && sound.place_event( row, col ) )
        sound.resize_event( row, col, event[2] );
    }
  }
  if ( r2 && zoom_out )
    sequence_row_height = std::max<size_t>( sequence_row_height - 2, 10 );
  else if ( r2 && zoom_in )
    sequence_row_height = std::min<size_t>( sequence_row_height + 2, 28 );
  else if ( zoom_out )
    zoom_steps =
      sequence_zoom( zoom_steps, false,
                     sound.sequence_bars() * AudioSoundmaker::ticks_per_bar );
  else if ( zoom_in )
    zoom_steps =
      sequence_zoom( zoom_steps, true,
                     sound.sequence_bars() * AudioSoundmaker::ticks_per_bar );
  if ( sequence_marquee ) {
    const size_t first_row = std::min( marquee_row, sequence_row );
    const size_t last_row = std::max( marquee_row, sequence_row );
    const size_t first_col = std::min( marquee_column, sequence_column );
    const size_t last_col = std::max( marquee_column, sequence_column );
    sequence_selection = sequence_events_in_region( sound, first_row, last_row,
                                                    first_col, last_col );
  }
  if ( sequence_note_move && confirm_up ) {
    if ( !sequence_note_moved && !sequence_selection.empty() )
      sound.remove_event( sequence_selection[0].first,
                          sequence_selection[0].second );
    sequence_selection.clear();
    sequence_move_held = false;
    sequence_note_move = false;
    sequence_note_moved = false;
  }
  if ( confirm_up )
    sequence_move_held = false;
  if ( confirm_up && sequence_hold_undo_active ) {
    sequence_hold_undo_active = false;
    if ( sequence_hold_sound == &sound &&
         sequence_hold_index == sound.sequence_index() )
      save_sequence_undo( sound, sequence_hold_before );
  } else if ( track_undo )
    save_sequence_undo( sound, before );
  unlock();
}
