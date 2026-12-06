#include "controls.h"
#include <cassert>

int main() {
  Settings settings;
  assert( !settings.show_controls );
  assert( keyboard_system_button( SDLK_COMMA ) == SDL_GAMEPAD_BUTTON_BACK );
  assert( keyboard_system_button( SDLK_PERIOD ) == SDL_GAMEPAD_BUTTON_START );
  assert( keyboard_system_button( SDLK_RETURN ) == SDL_GAMEPAD_BUTTON_INVALID );
  Menu menu = Menu::None;
  SelectControl select;
  select.press( 100 );
  assert( !select.update( 599, menu ) );
  assert( select.release( 599, menu ) && menu == Menu::Page );
  select.press( 600 );
  assert( select.release( 601, menu ) && menu == Menu::None );
  select.press( 1000 );
  assert( select.update( 1500, menu ) && menu == Menu::Global );
  assert( !select.release( 1501, menu ) && menu == Menu::Global );
  menu = Menu::None;
  select.press( 2000 );
  assert( select.release( 2600, menu ) && menu == Menu::Global );
  menu = Menu::None;
  select.press( 3000 );
  select.cancel();
  assert( !select.release( 4000, menu ) && menu == Menu::None );
  size_t zoom = 64;
  zoom = sequence_zoom( zoom, true, 256 );
  assert( zoom == 32 );
  zoom = sequence_zoom( zoom, true, 256 );
  assert( zoom == 16 && sequence_zoom( zoom, true, 256 ) == 16 );
  assert( sequence_zoom( sequence_zoom( zoom, false, 256 ), false, 256 ) ==
          64 );
  assert( sequence_zoom( 128, false, 128 ) == 128 );
  assert( sequence_zoom( 128, false, 192 ) == 192 );
  assert( sequence_zoom( 256, false, 192 ) == 192 );
  return 0;
}
