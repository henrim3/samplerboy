#include "navigation.h"
#include "effect_catalog.h"

void Navigation::handle( const SDL_Event & event ) {
  if ( sdl_window_focus_lost( event ) ) {
    _keyboard_r1 = false;
    _gamepad_r1 = false;
  } else if ( event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
    _gamepad_r1 = false;
  } else if ( event.type == SDL_EVENT_KEY_DOWN ||
              event.type == SDL_EVENT_KEY_UP ) {
    const bool down = event.type == SDL_EVENT_KEY_DOWN;
    if ( event.key.keysym.sym == SDLK_P ) {
      _keyboard_r1 = down;
    } else if ( down && !event.key.repeat && _keyboard_r1 &&
                _page != Page::Startup ) {
      if ( event.key.keysym.sym == SDLK_A )
        _page = Page::Soundmaker;
      if ( event.key.keysym.sym == SDLK_W )
        _page = Page::Sequencer;
      if ( event.key.keysym.sym == SDLK_D )
        _page = Page::EffectsMixer;
      if ( event.key.keysym.sym == SDLK_S )
        _page = Page::FileExplorer;
    }
  } else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
              event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) {
    const bool down = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ) {
      _gamepad_r1 = down;
    } else if ( down && _gamepad_r1 && _page != Page::Startup ) {
      if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT )
        _page = Page::Soundmaker;
      if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP )
        _page = Page::Sequencer;
      if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT )
        _page = Page::EffectsMixer;
      if ( event.cbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN )
        _page = Page::FileExplorer;
    }
  }
}

const char * page_title( Page page ) {
  if ( const auto * effect = effect_descriptor_for_page( page ) )
    return effect->page_title;
  switch ( page ) {
    case Page::Startup:
      return "Welcome";
    case Page::Soundmaker:
      return "Soundmaker";
    case Page::ChopGrid:
      return "Chop Grid";
    case Page::ComboPads:
      return "Combo Pads";
    case Page::ComboMap:
      return "Pad Map";
    case Page::ComboChopPicker:
      return "Choose Chop";
    case Page::MultiSamplerGrid:
      return "Multisampler Grid";
    case Page::Chop:
      return "Chop";
    case Page::TimeStretch:
      return "Time Stretch";
    case Page::Sequencer:
      return "Sequencer";
    case Page::EffectsMixer:
      return "Mixer";
    case Page::TrackEffects:
      return "Track Effects";
    case Page::EffectSelector:
      return "Add Effect";
    case Page::FileExplorer:
      return "File Explorer";
    case Page::Bounce:
      return "Bounce";
    case Page::PhoneSample:
      return "USB Phone Sample";
  }
  return "";
}

const char * Navigation::title() const {
  return page_title( _page );
}
