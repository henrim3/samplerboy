#include "input_mapper.h"
#include "controls.h"

static int direction_index( SDL_Keycode key ) {
  if ( key == SDLK_W )
    return 0;
  if ( key == SDLK_S )
    return 1;
  if ( key == SDLK_A )
    return 2;
  if ( key == SDLK_D )
    return 3;
  return -1;
}

static int direction_index( Uint8 button ) {
  if ( button == SDL_GAMEPAD_BUTTON_DPAD_UP )
    return 0;
  if ( button == SDL_GAMEPAD_BUTTON_DPAD_DOWN )
    return 1;
  if ( button == SDL_GAMEPAD_BUTTON_DPAD_LEFT )
    return 2;
  if ( button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT )
    return 3;
  return -1;
}

InputState InputMapper::map( const SDL_Event & event ) {
  InputState input;
  bool gamepad_zoom_in_edge = false;
  input.keydown = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
  input.buttondown = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  input.focus_lost = sdl_window_focus_lost( event );
  input.gamepad_removed = event.type == SDL_EVENT_GAMEPAD_REMOVED;

  if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ) {
    const int direction = direction_index( event.key.keysym.sym );
    if ( direction >= 0 && !event.key.repeat )
      _key_directions[direction] = event.type == SDL_EVENT_KEY_DOWN;
  } else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
              event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) {
    const int direction = direction_index( event.cbutton.button );
    if ( direction >= 0 )
      _gamepad_directions[direction] =
        event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  }
  if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ) {
    if ( event.key.keysym.sym == SDLK_J )
      _keyboard_confirm = event.type == SDL_EVENT_KEY_DOWN;
    if ( event.key.keysym.sym == SDLK_SEMICOLON )
      _keyboard_y = event.type == SDL_EVENT_KEY_DOWN;
  } else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
              event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) {
    if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_SOUTH )
      _gamepad_confirm = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_NORTH )
      _gamepad_y = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER )
      _gamepad_zoom_out = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  }
  if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ) {
    if ( event.key.keysym.sym == SDLK_U )
      _keyboard_zoom_out = event.type == SDL_EVENT_KEY_DOWN;
    if ( event.key.keysym.sym == SDLK_I )
      _keyboard_zoom_in = event.type == SDL_EVENT_KEY_DOWN;
  }
  if ( event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
       event.caxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ) {
    const bool pressed = event.caxis.value > 16000;
    gamepad_zoom_in_edge = pressed && !_gamepad_zoom_in;
    _gamepad_zoom_in = pressed;
  }
  if ( input.focus_lost ) {
    _key_directions.fill( false );
    _gamepad_directions.fill( false );
    _keyboard_zoom_in = _keyboard_zoom_out = false;
    _gamepad_zoom_in = _gamepad_zoom_out = false;
  } else if ( input.gamepad_removed ) {
    _gamepad_directions.fill( false );
    _gamepad_zoom_in = _gamepad_zoom_out = false;
  }
  const std::array<bool, 6> held{ _key_directions[0] || _gamepad_directions[0],
                                  _key_directions[1] || _gamepad_directions[1],
                                  _key_directions[2] || _gamepad_directions[2],
                                  _key_directions[3] || _gamepad_directions[3],
                                  _keyboard_zoom_out || _gamepad_zoom_out,
                                  _keyboard_zoom_in || _gamepad_zoom_in };
  for ( size_t i = 0; i < _next_repeat.size(); ++i ) {
    if ( held[i] && !_next_repeat[i] )
      _next_repeat[i] = static_cast<std::uint64_t>( SDL_GetTicks() ) + 350;
    else if ( !held[i] )
      _next_repeat[i] = 0;
  }

  if ( event.type == SDL_USEREVENT && event.user.code >= 1000 &&
       event.user.code < 1004 ) {
    switch ( event.user.code - 1000 ) {
      case 0:
        input.repeat_up = true;
        break;
      case 1:
        input.repeat_down = true;
        break;
      case 2:
        input.repeat_left = true;
        break;
      case 3:
        input.repeat_right = true;
        break;
    }
  }

  if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP )
    input.id = static_cast<std::uint64_t>( event.key.keysym.sym );
  else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
            event.type == SDL_EVENT_GAMEPAD_BUTTON_UP )
    input.id = 0x100000000ULL +
               static_cast<std::uint64_t>( event.cbutton.which ) * 256 +
               event.cbutton.button;

  auto action = [&]( SDL_Keycode key, Uint8 button ) {
    return ( input.keydown &&
             ( event.key.keysym.sym == key ||
               keyboard_system_button( event.key.keysym.sym ) == button ) ) ||
           ( input.buttondown && event.cbutton.button == button );
  };
  input.up = action( SDLK_W, SDL_GAMEPAD_BUTTON_DPAD_UP );
  input.down = action( SDLK_S, SDL_GAMEPAD_BUTTON_DPAD_DOWN );
  input.left = action( SDLK_A, SDL_GAMEPAD_BUTTON_DPAD_LEFT );
  input.right = action( SDLK_D, SDL_GAMEPAD_BUTTON_DPAD_RIGHT );
  input.confirm = action( SDLK_J, SDL_GAMEPAD_BUTTON_SOUTH );
  input.confirm_up =
    ( event.type == SDL_EVENT_KEY_UP && event.key.keysym.sym == SDLK_J ) ||
    ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
      event.cbutton.button == SDL_GAMEPAD_BUTTON_SOUTH );
  input.confirm_held = _keyboard_confirm || _gamepad_confirm;
  input.back = action( SDLK_K, SDL_GAMEPAD_BUTTON_EAST );
  input.trigger = action( SDLK_L, SDL_GAMEPAD_BUTTON_WEST );
  input.y = action( SDLK_SEMICOLON, SDL_GAMEPAD_BUTTON_NORTH );
  input.y_held = _keyboard_y || _gamepad_y;
  input.y_up = ( event.type == SDL_EVENT_KEY_UP &&
                 event.key.keysym.sym == SDLK_SEMICOLON ) ||
               ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
                 event.cbutton.button == SDL_GAMEPAD_BUTTON_NORTH );
  input.cancel_save = input.y;
  input.f1 = action( SDLK_N, SDL_GAMEPAD_BUTTON_MISC1 ) ||
             ( input.keydown && event.key.keysym.sym == SDLK_F1 );
  input.f2 = action( SDLK_M, SDL_GAMEPAD_BUTTON_PADDLE1 ) ||
             ( input.keydown && event.key.keysym.sym == SDLK_F2 );
  input.start = action( SDLK_UNKNOWN, SDL_GAMEPAD_BUTTON_START );
  input.select = action( SDLK_UNKNOWN, SDL_GAMEPAD_BUTTON_BACK );
  input.select_up =
    ( event.type == SDL_EVENT_KEY_UP && event.key.keysym.sym == SDLK_COMMA ) ||
    ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
      event.cbutton.button == SDL_GAMEPAD_BUTTON_BACK );
  input.zoom_out = action( SDLK_U, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ) ||
                   ( event.type == SDL_USEREVENT && event.user.code == 1004 );
  input.zoom_in = ( input.keydown && event.key.keysym.sym == SDLK_I ) ||
                  ( event.type == SDL_USEREVENT && event.user.code == 1005 ) ||
                  gamepad_zoom_in_edge;

  if ( ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ) &&
       event.key.keysym.sym == SDLK_O )
    _keyboard_r2 = event.type == SDL_EVENT_KEY_DOWN;
  if ( event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
       event.caxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER )
    _gamepad_r2 = event.caxis.value > 16000;
  if ( input.gamepad_removed ) {
    _gamepad_confirm = false;
    _gamepad_y = false;
  }
  if ( input.gamepad_removed || input.focus_lost )
    _keyboard_r2 = _gamepad_r2 = false;
  if ( input.focus_lost ) {
    _keyboard_confirm = _gamepad_confirm = false;
    _keyboard_y = _gamepad_y = false;
  }

  input.r2 = _keyboard_r2 || _gamepad_r2;
  input.released =
    ( event.type == SDL_EVENT_KEY_UP && event.key.keysym.sym == SDLK_L ) ||
    ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
      event.cbutton.button == SDL_GAMEPAD_BUTTON_WEST ) ||
    input.focus_lost || input.gamepad_removed;
  return input;
}

std::array<SDL_Event, 6> InputMapper::repeats( std::uint64_t now,
                                               size_t & count ) {
  std::array<SDL_Event, 6> events{};
  count = 0;
  for ( size_t i = 0; i < _next_repeat.size(); ++i ) {
    if ( !_next_repeat[i] || now < _next_repeat[i] )
      continue;
    events[count].type = SDL_USEREVENT;
    events[count].user.code = static_cast<Sint32>( 1000 + i );
    ++count;
    _next_repeat[i] = now + 100;
  }
  return events;
}
