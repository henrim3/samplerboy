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
    if ( event.key.key == SDLK_P ) {
      _keyboard_r1 = down;
    } else if ( down && !event.key.repeat && _keyboard_r1 ) {
      if ( event.key.key == SDLK_A )
        _page = Page::Soundmaker;
      if ( event.key.key == SDLK_W )
        _page = Page::Sequencer;
      if ( event.key.key == SDLK_D )
        _page = Page::EffectsMixer;
      if ( event.key.key == SDLK_S )
        _page = Page::FileExplorer;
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
      if ( event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN )
        _page = Page::FileExplorer;
    }
  }
}

const char * page_title( Page page ) {
  switch ( page ) {
    case Page::Soundmaker:
      return "Soundmaker";
    case Page::Sequencer:
      return "Sequencer";
    case Page::EffectsMixer:
      return "Effects / Mixer";
    case Page::FileExplorer:
      return "File Explorer";
  }
  return "";
}

const char * Navigation::title() const {
  return page_title( _page );
}
