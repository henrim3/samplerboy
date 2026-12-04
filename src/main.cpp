#include "navigation.h"
#include <SDL3/SDL_main.h>
#include <cstring>
#include <vector>

int main( int, char ** ) {
  if ( !SDL_Init( SDL_INIT_VIDEO | SDL_INIT_GAMEPAD ) ) {
    SDL_Log( "SDL initialization failed: %s", SDL_GetError() );
    return 1;
  }
  SDL_Window * window = nullptr;
  SDL_Renderer * renderer = nullptr;
  if ( !SDL_CreateWindowAndRenderer( "Samplerboy", 640, 480, 0, &window,
                                     &renderer ) ) {
    SDL_Log( "Window creation failed: %s", SDL_GetError() );
    SDL_Quit();
    return 1;
  }

  std::vector<SDL_Gamepad *> gamepads;
  Navigation navigation;
  bool running = true;
  while ( running ) {
    SDL_Event event;
    while ( SDL_PollEvent( &event ) ) {
      if ( event.type == SDL_EVENT_QUIT || ( event.type == SDL_EVENT_KEY_DOWN &&
                                             event.key.key == SDLK_ESCAPE ) )
        running = false;
      if ( event.type == SDL_EVENT_GAMEPAD_ADDED ) {
        if ( auto * gamepad = SDL_OpenGamepad( event.gdevice.which ) )
          gamepads.push_back( gamepad );
      }
      navigation.handle( event );
    }

    SDL_SetRenderDrawColor( renderer, 25, 30, 40, 255 );
    SDL_RenderClear( renderer );
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    SDL_SetRenderScale( renderer, 3.0f, 3.0f );
    const char * title = navigation.title();
    SDL_RenderDebugText( renderer,
                         ( 640.0f / 3.0f - std::strlen( title ) * 8.0f ) / 2.0f,
                         ( 480.0f / 3.0f - 8.0f ) / 2.0f, title );
    SDL_SetRenderScale( renderer, 1.0f, 1.0f );
    SDL_RenderPresent( renderer );
    SDL_Delay( 16 );
  }
  for ( auto * gamepad : gamepads )
    SDL_CloseGamepad( gamepad );
  SDL_DestroyRenderer( renderer );
  SDL_DestroyWindow( window );
  SDL_Quit();
  return 0;
}
