#pragma once
#include "sdl2_compat.h"
#include "theme.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

enum class Menu {
  None,
  Page,
  Global,
  GlobalPages,
  GlobalProject,
  Settings,
  SequencerMetronome,
  SaveProject,
  RenameSoundmaker,
  QuitProject,
  ConfirmDelete
};

struct Settings {
  bool show_controls = false;
  bool autosave = true;
  ThemeId theme = ThemeId::RetroGreenLcd;
};

inline void select_menu_item( int & item, bool & editing, int last, bool up,
                              bool down, bool confirm ) {
  if ( !editing && up && item > 0 )
    --item;
  if ( !editing && down && item < last )
    ++item;
  if ( confirm )
    editing = !editing;
}

inline SDL_GamepadButton keyboard_system_button( SDL_Keycode key ) {
  if ( key == SDLK_COMMA )
    return SDL_GAMEPAD_BUTTON_BACK;
  if ( key == SDLK_PERIOD )
    return SDL_GAMEPAD_BUTTON_START;
  return SDL_GAMEPAD_BUTTON_INVALID;
}

class SelectControl {
public:
  void press( std::uint64_t now ) {
    if ( !_held ) {
      _held = true;
      _long = false;
      _started = now;
    }
  }
  bool update( std::uint64_t now, Menu & menu ) {
    if ( _held && !_long && now - _started >= 500 ) {
      _long = true;
      menu = Menu::Global;
      return true;
    }
    return false;
  }
  bool release( std::uint64_t now, Menu & menu ) {
    if ( !_held )
      return false;
    bool changed = update( now, menu );
    _held = false;
    if ( !_long ) {
      menu = menu == Menu::None ? Menu::Page : Menu::None;
      return true;
    }
    return changed;
  }
  void cancel() {
    _held = false;
  }
  bool held() const {
    return _held;
  }

private:
  bool _held = false, _long = false;
  std::uint64_t _started = 0;
};

inline size_t sequence_zoom( size_t current, bool in, size_t sequence_length ) {
  current = std::min( current, sequence_length );
  return in ? std::max<size_t>( 16, current / 2 )
            : std::min( sequence_length, current * 2 );
}
