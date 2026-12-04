#include "adjustment_ramp.h"
#include "audio_output.h"
#include "audio_soundmaker.h"
#include "file_explorer.h"
#include "navigation.h"
#include "screen_renderer.h"
#include "waveform_view.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cctype>
#include <vector>

int main( int, char ** ) {
  if ( !SDL_Init( SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO ) ) {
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
  AudioSoundmaker sound;
  SDL_AudioStream * stream = open_audio_output( sound );
  std::string message =
    stream ? "" : std::string( "Audio unavailable: " ) + SDL_GetError();
  if ( stream )
    SDL_ResumeAudioStreamDevice( stream );
  std::vector<SDL_Gamepad *> gamepads;
  Navigation navigation;
  FileExplorer explorer( std::filesystem::current_path() );
  bool running = true, popup = false, editing = false;
  ScreenRenderer screens;
  WaveformView view;
  bool zoom_trigger_held = false;
  int item = 0;
  AdjustmentRamp ramp;
  std::uint64_t held_input = 0;
  auto lock = [&] {
    if ( stream )
      SDL_LockAudioStream( stream );
  };
  auto unlock = [&] {
    if ( stream )
      SDL_UnlockAudioStream( stream );
  };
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
      bool keydown = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
      bool buttondown = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
      std::uint64_t input = 0;
      if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP )
        input = static_cast<std::uint64_t>( event.key.key );
      else if ( event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                event.type == SDL_EVENT_GAMEPAD_BUTTON_UP )
        input = 0x100000000ULL +
                static_cast<std::uint64_t>( event.gbutton.which ) * 256 +
                event.gbutton.button;
      if ( ( input && input == held_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        ramp.release();
        held_input = 0;
      }
      auto action = [&]( SDL_Keycode key, Uint8 button ) {
        return ( keydown && event.key.key == key ) ||
               ( buttondown && event.gbutton.button == button );
      };
      bool up = action( SDLK_W, SDL_GAMEPAD_BUTTON_DPAD_UP );
      bool down = action( SDLK_S, SDL_GAMEPAD_BUTTON_DPAD_DOWN );
      bool left = action( SDLK_A, SDL_GAMEPAD_BUTTON_DPAD_LEFT );
      bool right = action( SDLK_D, SDL_GAMEPAD_BUTTON_DPAD_RIGHT );
      bool confirm = action( SDLK_J, SDL_GAMEPAD_BUTTON_SOUTH );
      bool back = action( SDLK_K, SDL_GAMEPAD_BUTTON_EAST );
      bool trigger = action( SDLK_L, SDL_GAMEPAD_BUTTON_WEST );
      bool zoom_out = action( SDLK_U, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER );
      bool zoom_in = keydown && event.key.key == SDLK_I;
      if ( event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
           event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ) {
        bool pressed = event.gaxis.value > 16000;
        zoom_in = pressed && !zoom_trigger_held;
        zoom_trigger_held = pressed;
      }
      if ( event.type == SDL_EVENT_GAMEPAD_REMOVED ||
           event.type == SDL_EVENT_WINDOW_FOCUS_LOST )
        zoom_trigger_held = false;
      bool release =
        ( event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_L ) ||
        ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
          event.gbutton.button == SDL_GAMEPAD_BUTTON_WEST ) ||
        event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
        event.type == SDL_EVENT_GAMEPAD_REMOVED;
      if ( release ) {
        lock();
        sound.release();
        unlock();
      }
      if ( !popup && !editing )
        navigation.handle( event );
      else if ( event.type == SDL_EVENT_KEY_UP ||
                event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                event.type == SDL_EVENT_GAMEPAD_REMOVED )
        navigation.handle( event );
      if ( navigation.modifier() )
        continue;
      if ( navigation.page() == Page::FileExplorer ) {
        if ( popup ) {
          if ( back )
            popup = false;
          if ( confirm ) {
            const auto path = explorer.entries()[explorer.selected()].path();
            if ( load_sound( path, sound, stream, message ) ) {
              view.reset( sound.frames() );
              screens.reset();
              popup = false;
              editing = false;
              navigation.show_soundmaker();
            }
          }
        } else {
          if ( up )
            explorer.move( -1 );
          if ( down )
            explorer.move( 1 );
          if ( back )
            explorer.back();
          if ( confirm && !explorer.entries().empty() ) {
            auto entry = explorer.entries()[explorer.selected()];
            std::error_code error;
            if ( entry.is_directory( error ) ) {
              explorer.open();
              message.clear();
            } else {
              auto ext = entry.path().extension().string();
              std::transform( ext.begin(), ext.end(), ext.begin(),
                              []( unsigned char c ) {
                                return static_cast<char>( std::tolower( c ) );
                              } );
              if ( ext == ".wav" ) {
                popup = true;
                message.clear();
              } else
                message = "Unsupported file (WAV only)";
            }
          }
        }
      } else if ( navigation.page() == Page::Soundmaker ) {
        if ( sound.frames() && item < 2 && ( zoom_in || zoom_out ) )
          view.zoom( zoom_in, item == 1 ? sound.end() : sound.start() );
        if ( trigger && sound.frames() ) {
          lock();
          sound.press();
          unlock();
        }
        if ( sound.frames() ) {
          if ( confirm ) {
            editing = !editing;
            ramp.release();
            held_input = 0;
          } else if ( back ) {
            editing = false;
            ramp.release();
            held_input = 0;
          } else if ( !editing ) {
            if ( up && item > 0 )
              --item;
            if ( down && item < 2 )
              ++item;
          } else if ( item < 2 && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            lock();
            if ( item == 0 )
              sound.adjust_start( view.scale( ramp.initial() ) );
            if ( item == 1 )
              sound.adjust_end( view.scale( ramp.initial() ) );
            unlock();
          } else if ( item == 2 && ( left || right ) ) {
            lock();
            sound.toggle_gate();
            unlock();
          }
        }
      }
    }
    if ( editing && item < 2 && navigation.page() == Page::Soundmaker ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( item == 0 )
          sound.adjust_start( view.scale( delta ) );
        else
          sound.adjust_end( view.scale( delta ) );
        unlock();
      }
    }
    screens.draw( renderer, navigation, explorer, sound, view, item, editing,
                  popup, message );
    SDL_Delay( 16 );
  }
  if ( stream )
    SDL_DestroyAudioStream( stream );
  for ( auto * gamepad : gamepads )
    SDL_CloseGamepad( gamepad );
  SDL_DestroyRenderer( renderer );
  SDL_DestroyWindow( window );
  SDL_Quit();
  return 0;
}
