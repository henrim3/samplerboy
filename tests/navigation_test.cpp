#include "navigation.h"
#include <cstdio>
#include <cstring>

int main() {
  SDL_SetMainReady();
  if ( SDL_Init( SDL_INIT_EVENTS ) != 0 )
    return 1;
  Navigation navigation;
  auto key = [&]( SDL_Keycode code, bool down, bool repeat = false ) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.keysym.sym = code;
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
  key( SDLK_W, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  key( SDLK_P, true );
  key( SDLK_W, true );
  pump();
  ok &= expect( Page::Sequencer, "Sequencer" );
  key( SDLK_D, true );
  pump();
  ok &= expect( Page::EffectsMixer, "Mixer" );
  key( SDLK_S, true );
  pump();
  ok &= expect( Page::FileExplorer, "File Explorer" );
  navigation.show( Page::Chop );
  ok &= expect( Page::Chop, "Chop" );
  key( SDLK_D, true );
  pump();
  key( SDLK_A, true, true );
  pump();
  ok &= expect( Page::EffectsMixer, "Mixer" );
  key( SDLK_A, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  key( SDLK_P, false );
  key( SDLK_W, true );
  pump();
  ok &= expect( Page::Soundmaker, "Soundmaker" );
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.cbutton.button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
  SDL_PushEvent( &event );
  event.cbutton.button = SDL_GAMEPAD_BUTTON_DPAD_UP;
  SDL_PushEvent( &event );
  pump();
  ok &= expect( Page::Sequencer, "Sequencer" );
  event.cbutton.button = SDL_GAMEPAD_BUTTON_DPAD_DOWN;
  SDL_PushEvent( &event );
  pump();
  ok &= expect( Page::FileExplorer, "File Explorer" );
  event = {};
  event.type = SDL_WINDOWEVENT;
  event.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
  SDL_PushEvent( &event );
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.cbutton.button = SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
  SDL_PushEvent( &event );
  pump();
  ok &= expect( Page::FileExplorer, "File Explorer" );
  SDL_Quit();
  return ok ? 0 : 1;
}
