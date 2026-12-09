#include "application.h"
#include <algorithm>

void Application::handle_stretch_input( const InputState & controls,
                                        Soundmaker & current ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right;
  const std::uint64_t input = controls.id;
  auto & sampler_sound = current.sampler;
  AudioSoundmaker & edit_sound = current.edit_sound();
  event_drag = false;
  if ( back && menu_editing ) {
    menu_editing = false;
    ramp.release();
    held_input = 0;
  } else if ( back ) {
    if ( batch_chop_stretch ) {
      lock();
      sampler_sound.apply_state( batch_original_state );
      unlock();
      batch_chop_stretch = false;
      navigation.show( Page::Soundmaker );
    } else {
      navigation.show( Page::Soundmaker );
    }
    menu_item = 0;
    menu_editing = false;
    ramp.release();
    held_input = 0;
  } else if ( batch_chop_stretch && !menu_editing &&
              menu_item ==
                ( batch_stretch_mode == StretchMode::Beats ? 4 : 3 ) &&
              confirm ) {
    batch_chop_stretch = false;
    navigation.show( Page::Soundmaker );
    menu_item = 0;
    message = "Applied to selected chops";
  } else if ( confirm ) {
    menu_editing = !menu_editing;
    ramp.release();
    held_input = 0;
  } else if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 ) {
    --menu_item;
  } else if ( !menu_editing && ( down || repeat_down ) &&
              menu_item <
                ( batch_chop_stretch
                    ? ( batch_stretch_mode == StretchMode::Beats ? 4 : 3 )
                    : ( edit_sound.stretch_mode() == StretchMode::Beats
                          ? 3
                          : 2 ) ) ) {
    ++menu_item;
  } else if ( menu_editing && menu_item == 0 &&
              ( left || right || up || down ) ) {
    ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
    held_input = input;
    const int delta = ( right || up ) ? 1 : -1;
    lock();
    if ( batch_chop_stretch ) {
      const int type = batch_stretch_mode == StretchMode::Off       ? 0
                       : batch_stretch_mode == StretchMode::Percent ? 1
                                                                    : 2;
      const int next = std::clamp( type + delta, 0, 2 );
      batch_stretch_mode = next == 0   ? StretchMode::Off
                           : next == 1 ? StretchMode::Percent
                                       : StretchMode::Beats;
      if ( type == 2 && next != 2 && menu_item == 4 )
        menu_item = 3;
      else if ( type != 2 && next == 2 && menu_item == 3 )
        menu_item = 4;
      batch_mode_mixed = false;
      for ( size_t i = 0; i < chop_selection.size(); ++i )
        if ( chop_selection[i] )
          sampler_sound.set_chop_stretch(
            i, batch_stretch_mode, batch_stretch_algorithm,
            batch_stretch_percent, batch_stretch_beats, true, false, false,
            false );
    } else {
      adjust_stretch_type( edit_sound, delta );
    }
    unlock();
  } else if ( menu_editing && menu_item == 1 &&
              ( left || right || up || down ) && input != held_input ) {
    held_input = input;
    const int delta = ( right || up ) ? 1 : -1;
    lock();
    if ( batch_chop_stretch ) {
      batch_stretch_algorithm = static_cast<StretchAlgorithm>(
        ( static_cast<int>( batch_stretch_algorithm ) + delta + 3 ) % 3 );
      batch_algorithm_mixed = false;
      for ( size_t i = 0; i < chop_selection.size(); ++i )
        if ( chop_selection[i] )
          sampler_sound.set_chop_stretch(
            i, batch_stretch_mode, batch_stretch_algorithm,
            batch_stretch_percent, batch_stretch_beats, false, true, false,
            false );
    } else {
      edit_sound.set_stretch_algorithm( static_cast<StretchAlgorithm>(
        ( static_cast<int>( edit_sound.stretch_algorithm() ) + delta + 3 ) %
        3 ) );
    }
    unlock();
  } else if ( menu_editing && ( menu_item == 2 || menu_item == 3 ) &&
              ( left || right || up || down ) ) {
    ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
    held_input = input;
    const int delta = up ? 10 : down ? -10 : right ? 1 : -1;
    lock();
    if ( batch_chop_stretch ) {
      if ( menu_item == 3 && batch_stretch_mode == StretchMode::Beats ) {
        const int bars = batch_stretch_beats / 4;
        const int remainder = batch_stretch_beats % 4;
        const int next = std::clamp( remainder + delta, 0, 3 );
        batch_stretch_beats = std::clamp( bars * 4 + next, 1, 16 );
        batch_beats_mixed = false;
      } else if ( batch_stretch_mode == StretchMode::Beats ) {
        const int bars = batch_stretch_beats / 4;
        const int remainder = batch_stretch_beats % 4;
        const int next = std::clamp( bars + delta, 0, 4 );
        batch_stretch_beats = std::clamp( next * 4 + remainder, 1, 16 );
        batch_beats_mixed = false;
      } else {
        batch_stretch_percent =
          std::clamp( batch_stretch_percent + ( up     ? 10
                                                : down ? -10
                                                       : delta ),
                      25, 400 );
        batch_percent_mixed = false;
      }
      for ( size_t i = 0; i < chop_selection.size(); ++i )
        if ( chop_selection[i] )
          sampler_sound.set_chop_stretch(
            i, batch_stretch_mode, batch_stretch_algorithm,
            batch_stretch_percent, batch_stretch_beats, false, false,
            menu_item == 2 && batch_stretch_mode != StretchMode::Beats,
            ( menu_item == 3 && batch_stretch_mode == StretchMode::Beats ) ||
              ( menu_item == 2 && batch_stretch_mode == StretchMode::Beats ) );
    } else if ( menu_item == 3 )
      adjust_stretch_beats( edit_sound, delta );
    else if ( edit_sound.stretch_mode() == StretchMode::Beats )
      adjust_stretch_bars( edit_sound, delta );
    else
      adjust_stretch_percent( edit_sound, delta );
    unlock();
  } else if ( trigger && !batch_chop_stretch ) {
    lock();
    edit_sound.toggle_playback();
    unlock();
  }
}
