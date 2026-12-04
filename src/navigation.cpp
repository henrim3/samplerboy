#include "navigation.h"

void Navigation::handle( const SDL_Event & event ) {
  if ( event.type == SDL_EVENT_WINDOW_FOCUS_LOST ) {
    _keyboard_r1 = false;
    _gamepad_r1 = false;
  } else if ( event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
    _gamepad_r1 = false;
  } else if ( event.type == SDL_EVENT_KEY_DOWN ||
              event.type == SDL_EVENT_KEY_UP ) {
    const bool down = event.type == SDL_EVENT_KEY_DOWN;
    if ( event.key.key == SDLK_E ) {
      _keyboard_r1 = down;
    } else if ( down && !event.key.repeat && _keyboard_r1 ) {
      if ( event.key.key == SDLK_LEFT )
        _page = Page::Soundmaker;
      if ( event.key.key == SDLK_UP )
        _page = Page::Sequencer;
      if ( event.key.key == SDLK_RIGHT )
        _page = Page::EffectsMixer;
    }
  } else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
              event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) {
    const bool down = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if ( event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ) {
      _gamepad_r1 = down;
    } else if ( down && _gamepad_r1 ) {
      if ( event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT )
        _page = Page::Soundmaker;
      if ( event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP )
        _page = Page::Sequencer;
      if ( event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT )
        _page = Page::EffectsMixer;
    }
  }
}

const char * Navigation::title() const {
  switch ( _page ) {
    case Page::Soundmaker:
      return "Soundmaker";
    case Page::Sequencer:
      return "Sequencer";
    case Page::EffectsMixer:
      return "Effects / Mixer";
  }
  return "";
}
