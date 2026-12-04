#include "navigation.h"
#include <cstdio>
#include <cstring>

int main() {
  if ( !SDL_Init( SDL_INIT_EVENTS ) )
    return 1;
  Navigation navigation;
  auto key = [&]( SDL_Keycode code, bool down, bool repeat = false ) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.key = code;
    event.key.repeat = repeat;
    SDL_PushEvent( &event );
  };
  auto pump = [&] {
    SDL_Event event;
    while ( SDL_PollEvent( &event ) )
      navigation.handle( event );
  };
  auto expect = [&]( Page page, const char * title ) {
    if ( navigation.page() == page &&
         std::strcmp( navigation.title(), title ) == 0 )
      return true;
    std::fprintf( stderr, "Expected %s, got %s\n", title, navigation.title() );
    return false;
  };
  bool ok = expect( Page::Soundmaker, "Soundmaker" );
  key( SDLK_UP, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  key( SDLK_E, true );
  key( SDLK_UP, true );
  pump();
  ok &= expect( Page::Sequencer, "Sequencer" );
  key( SDLK_RIGHT, true );
  pump();
  ok &= expect( Page::EffectsMixer, "Effects / Mixer" );
  key( SDLK_LEFT, true, true );
  pump();
  ok &= expect( Page::EffectsMixer, "Effects / Mixer" );
  key( SDLK_LEFT, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  key( SDLK_E, false );
  key( SDLK_UP, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.gbutton.button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
  SDL_PushEvent( &event );
  event.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_UP;
  SDL_PushEvent( &event );
  pump();
  ok &= expect( Page::Sequencer, "Sequencer" );
  event = {};
  event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  SDL_PushEvent( &event );
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
  SDL_PushEvent( &event );
  pump();
  ok &= expect( Page::Sequencer, "Sequencer" );
  SDL_Quit();
  return ok ? 0 : 1;
}
