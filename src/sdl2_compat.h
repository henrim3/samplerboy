#pragma once

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <SDL2_gfxPrimitives.h>

using SDL_Gamepad = SDL_GameController;
using SDL_GamepadButton = SDL_GameControllerButton;

#define SDL_INIT_GAMEPAD SDL_INIT_GAMECONTROLLER
#define SDL_EVENT_QUIT SDL_QUIT
#define SDL_EVENT_KEY_DOWN SDL_KEYDOWN
#define SDL_EVENT_KEY_UP SDL_KEYUP
#define SDL_EVENT_GAMEPAD_ADDED SDL_CONTROLLERDEVICEADDED
#define SDL_EVENT_GAMEPAD_REMOVED SDL_CONTROLLERDEVICEREMOVED
#define SDL_EVENT_GAMEPAD_BUTTON_DOWN SDL_CONTROLLERBUTTONDOWN
#define SDL_EVENT_GAMEPAD_BUTTON_UP SDL_CONTROLLERBUTTONUP
#define SDL_EVENT_GAMEPAD_AXIS_MOTION SDL_CONTROLLERAXISMOTION
#define SDL_GAMEPAD_BUTTON_INVALID SDL_CONTROLLER_BUTTON_INVALID
#ifdef __linux__
#define SDL_GAMEPAD_BUTTON_SOUTH SDL_CONTROLLER_BUTTON_B
#define SDL_GAMEPAD_BUTTON_EAST SDL_CONTROLLER_BUTTON_A
#define SDL_GAMEPAD_BUTTON_WEST SDL_CONTROLLER_BUTTON_Y
#define SDL_GAMEPAD_BUTTON_NORTH SDL_CONTROLLER_BUTTON_X
#else
#define SDL_GAMEPAD_BUTTON_SOUTH SDL_CONTROLLER_BUTTON_A
#define SDL_GAMEPAD_BUTTON_EAST SDL_CONTROLLER_BUTTON_B
#define SDL_GAMEPAD_BUTTON_WEST SDL_CONTROLLER_BUTTON_X
#define SDL_GAMEPAD_BUTTON_NORTH SDL_CONTROLLER_BUTTON_Y
#endif
#define SDL_GAMEPAD_BUTTON_BACK SDL_CONTROLLER_BUTTON_BACK
#define SDL_GAMEPAD_BUTTON_START SDL_CONTROLLER_BUTTON_START
#define SDL_GAMEPAD_BUTTON_DPAD_UP SDL_CONTROLLER_BUTTON_DPAD_UP
#define SDL_GAMEPAD_BUTTON_DPAD_DOWN SDL_CONTROLLER_BUTTON_DPAD_DOWN
#define SDL_GAMEPAD_BUTTON_DPAD_LEFT SDL_CONTROLLER_BUTTON_DPAD_LEFT
#define SDL_GAMEPAD_BUTTON_DPAD_RIGHT SDL_CONTROLLER_BUTTON_DPAD_RIGHT
#define SDL_GAMEPAD_BUTTON_LEFT_SHOULDER SDL_CONTROLLER_BUTTON_LEFTSHOULDER
#define SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER SDL_CONTROLLER_BUTTON_RIGHTSHOULDER
#define SDL_GAMEPAD_BUTTON_MISC1 SDL_CONTROLLER_BUTTON_MISC1
#define SDL_GAMEPAD_BUTTON_PADDLE1 SDL_CONTROLLER_BUTTON_PADDLE1
#define SDL_GAMEPAD_AXIS_LEFT_TRIGGER SDL_CONTROLLER_AXIS_TRIGGERLEFT
#define SDL_GAMEPAD_AXIS_RIGHT_TRIGGER SDL_CONTROLLER_AXIS_TRIGGERRIGHT
#define SDL_OpenGamepad SDL_GameControllerOpen
#define SDL_CloseGamepad SDL_GameControllerClose
#define SDL_RenderLine SDL_RenderDrawLineF
#define SDL_RenderRect SDL_RenderDrawRectF
#define SDL_RenderFillRect SDL_RenderFillRectF
#define SDL_SetRenderScale SDL_RenderSetScale
#define SDLK_A SDLK_a
#define SDLK_D SDLK_d
#define SDLK_I SDLK_i
#define SDLK_J SDLK_j
#define SDLK_K SDLK_k
#define SDLK_L SDLK_l
#define SDLK_M SDLK_m
#define SDLK_N SDLK_n
#define SDLK_O SDLK_o
#define SDLK_P SDLK_p
#define SDLK_S SDLK_s
#define SDLK_U SDLK_u
#define SDLK_W SDLK_w

inline bool sdl_window_focus_lost( const SDL_Event & event ) {
  return event.type == SDL_WINDOWEVENT &&
         event.window.event == SDL_WINDOWEVENT_FOCUS_LOST;
}

inline bool SDL_CreateWindowAndRenderer( const char * title, int width,
                                         int height, Uint32 flags,
                                         SDL_Window ** window,
                                         SDL_Renderer ** renderer ) {
  *window = SDL_CreateWindow( title, SDL_WINDOWPOS_UNDEFINED,
                              SDL_WINDOWPOS_UNDEFINED, width, height, flags );
  if ( !*window )
    return false;
  *renderer = SDL_CreateRenderer( *window, -1, 0 );
  if ( *renderer )
    return true;
  SDL_DestroyWindow( *window );
  *window = nullptr;
  return false;
}

inline void SDL_RenderDebugText( SDL_Renderer * renderer, float x, float y,
                                 const char * text ) {
  Uint8 red, green, blue, alpha;
  float scale_x, scale_y;
  SDL_RenderGetScale( renderer, &scale_x, &scale_y );
  constexpr float text_scale = 0.75f;
  if ( SDL_GetRenderDrawColor( renderer, &red, &green, &blue, &alpha ) == 0 ) {
    SDL_RenderSetScale( renderer, scale_x * text_scale, scale_y * text_scale );
    stringRGBA( renderer, static_cast<Sint16>( x / text_scale ),
                static_cast<Sint16>( y / text_scale ), text, red, green, blue,
                alpha );
    SDL_RenderSetScale( renderer, scale_x, scale_y );
  }
}
