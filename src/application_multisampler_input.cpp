#include "application.h"
#include "chop_grid_layout.h"

void Application::handle_multisampler_input( const InputState & controls,
                                             Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, r2 = controls.r2, back = controls.back,
             trigger = controls.trigger, repeat_up = controls.repeat_up,
             repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right;
  const bool a_held = controls.confirm_held;
  const bool confirm = controls.confirm_up && !multisampler_reorder_chord;
  if ( controls.confirm_up )
    multisampler_reorder_chord = false;
  const std::uint64_t input = controls.id;
  auto & multi = current.row_sampler();
  const int last_item = static_cast<int>( multi.pads().size() );
  multisampler_item = std::clamp( multisampler_item, 0, last_item );
  if ( r2 && ( left || right || repeat_left || repeat_right ) &&
       !multi.pads().empty() ) {
    multisampler_page =
      right || repeat_right ? 1 : static_cast<int>( multi.pads().size() );
    lock();
    multi.select_pad( multisampler_page - 1 -
                      static_cast<int>( multi.active_pad() ) );
    unlock();
    multisampler_item = 0;
    multisampler_pitch_editing = false;
    auto & selected_pad = current.edit_sound();
    view.reset( selected_pad.frames() );
    view.fit( selected_pad.start(), selected_pad.end() );
  } else if ( multisampler_pitch_editing ) {
    if ( back || confirm ) {
      multisampler_pitch_editing = false;
      ramp.release();
      held_input = 0;
    } else if ( left || right || up || down || repeat_left || repeat_right ||
                repeat_up || repeat_down ) {
      ramp.press( ( right || repeat_right || up || repeat_up ) ? 1 : -1,
                  up || down || repeat_up || repeat_down, SDL_GetTicks() );
      held_input = input;
      multisampler_pitch =
        std::clamp( multisampler_pitch + ramp.initial(), -24, 24 );
      lock();
      for ( auto & pad : multi.pads() )
        pad.sound.adjust_pitch( multisampler_pitch - pad.sound.pitch() );
      unlock();
    }
  } else if ( back ) {
    navigation.show( Page::MultiSamplerGrid );
  } else if ( a_held && ( up || down || repeat_up || repeat_down ) ) {
    multisampler_reorder_chord = true;
    if ( multisampler_item > 0 ) {
      const int direction = up || repeat_up ? -1 : 1;
      const int pad = multisampler_item - 1;
      const int other = pad + direction;
      if ( other >= 0 && other < static_cast<int>( multi.pads().size() ) ) {
        lock();
        multi.swap_pads( static_cast<size_t>( pad ),
                         static_cast<size_t>( other ) );
        unlock();
        multisampler_item += direction;
      }
    }
  } else if ( up || repeat_up ) {
    multisampler_item = std::max( 0, multisampler_item - 1 );
  } else if ( down || repeat_down ) {
    multisampler_item = std::min( last_item, multisampler_item + 1 );
  } else if ( confirm && multisampler_item == 0 && !multi.pads().empty() ) {
    multisampler_pitch = multi.pads().front().sound.pitch();
    multisampler_pitch_editing = true;
  } else if ( confirm && multisampler_item > 0 ) {
    lock();
    multi.select_pad( multisampler_item -
                      static_cast<int>( multi.active_pad() ) - 1 );
    unlock();
    multisampler_page = multisampler_item;
    multisampler_item = 0;
    auto & selected_pad = current.edit_sound();
    view.reset( selected_pad.frames() );
    view.fit( selected_pad.start(), selected_pad.end() );
  } else if ( trigger && multisampler_item > 0 ) {
    lock();
    multi.audition( static_cast<size_t>( multisampler_item - 1 ), false );
    unlock();
  }
}

void Application::handle_multisampler_grid_input( const InputState & controls,
                                                  Soundmaker & current ) {
  auto & multi = current.row_sampler();
  const size_t count = multi.pads().size();
  if ( !current.is_multisampler || !count ) {
    navigation.show( Page::Soundmaker );
    return;
  }
  size_t cursor = std::min( multi.active_pad(), count - 1 );
  if ( controls.back ) {
    multisampler_page = 0;
    multisampler_item = static_cast<int>( multi.active_pad() ) + 1;
    navigation.show( Page::Soundmaker );
    return;
  }
  if ( ( controls.left || controls.repeat_left ) && cursor )
    --cursor;
  else if ( ( controls.right || controls.repeat_right ) && cursor + 1 < count )
    ++cursor;
  else if ( ( controls.up || controls.repeat_up ) &&
            cursor >= chop_grid_columns )
    cursor -= chop_grid_columns;
  else if ( ( controls.down || controls.repeat_down ) &&
            cursor + chop_grid_columns < count )
    cursor += chop_grid_columns;

  lock();
  multi.select_pad( static_cast<int>( cursor ) -
                    static_cast<int>( multi.active_pad() ) );
  unlock();

  if ( controls.confirm ) {
    multisampler_page = static_cast<int>( multi.active_pad() ) + 1;
    multisampler_item = 0;
    auto & selected_pad = current.edit_sound();
    view.reset( selected_pad.frames() );
    view.fit( selected_pad.start(), selected_pad.end() );
    navigation.show( Page::Soundmaker );
  } else if ( controls.trigger ) {
    lock();
    multi.audition( multi.active_pad(), soundmaker_gated, soundmaker_one_shot );
    if ( soundmaker_gated )
      soundmaker_gated_target = &multi.pad( multi.active_pad() )->sound;
    unlock();
  }
}
