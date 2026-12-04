#include "adjustment_ramp.h"
#include "audio_output.h"
#include "audio_soundmaker.h"
#include "file_explorer.h"
#include "navigation.h"
#include "sampler_soundmaker.h"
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
  AudioSoundmaker audio_sound;
  SamplerSoundmaker sampler_sound;
  SDL_AudioStream * audio_stream = open_audio_output( audio_sound );
  SDL_AudioStream * sampler_stream = open_audio_output( sampler_sound );
  SDL_AudioStream * stream = audio_stream;
  std::string message =
    stream ? "" : std::string( "Audio unavailable: " ) + SDL_GetError();
  if ( stream )
    SDL_ResumeAudioStreamDevice( stream );
  if ( sampler_stream )
    SDL_ResumeAudioStreamDevice( sampler_stream );
  std::vector<SDL_Gamepad *> gamepads;
  Navigation navigation;
  FileExplorer explorer( std::filesystem::current_path() );
  bool running = true, popup = false, editing = false, sound_menu = false;
  bool switch_popup = false;
  std::filesystem::path loaded_path;
  ScreenRenderer screens;
  WaveformView view;
  bool zoom_trigger_held = false;
  bool sampler = false, sampler_choice = false, r2_key = false, r2_pad = false;
  int chop_count = 2, previous_chop_count = 2;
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
  auto adjust_chop_count = [&]( int delta ) {
    chop_count =
      std::clamp( chop_count + delta, 1,
                  static_cast<int>( std::min<size_t>(
                    64, std::max<size_t>( 1, sampler_sound.end() -
                                               sampler_sound.start() ) ) ) );
  };
  while ( running ) {
    SDL_Event event;
    while ( SDL_PollEvent( &event ) ) {
      AudioSoundmaker & sound =
        sampler ? static_cast<AudioSoundmaker &>( sampler_sound ) : audio_sound;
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
      if ( event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP )
        if ( event.key.key == SDLK_O )
          r2_key = event.type == SDL_EVENT_KEY_DOWN;
      if ( event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
           event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER )
        r2_pad = event.gaxis.value > 16000;
      if ( event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
           event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ) {
        bool pressed = event.gaxis.value > 16000;
        zoom_in = pressed && !zoom_trigger_held;
        zoom_trigger_held = pressed;
      }
      if ( event.type == SDL_EVENT_GAMEPAD_REMOVED ||
           event.type == SDL_EVENT_WINDOW_FOCUS_LOST )
        zoom_trigger_held = r2_key = r2_pad = false;
      bool release =
        ( event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_L ) ||
        ( event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
          event.gbutton.button == SDL_GAMEPAD_BUTTON_WEST ) ||
        event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
        event.type == SDL_EVENT_GAMEPAD_REMOVED;
      if ( release ) {
        if ( audio_stream )
          SDL_LockAudioStream( audio_stream );
        audio_sound.release();
        if ( audio_stream )
          SDL_UnlockAudioStream( audio_stream );
        if ( sampler_stream )
          SDL_LockAudioStream( sampler_stream );
        sampler_sound.release();
        if ( sampler_stream )
          SDL_UnlockAudioStream( sampler_stream );
      }
      if ( !popup && !editing && !sound_menu )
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
          if ( up || down )
            sampler_choice = !sampler_choice;
          if ( back )
            popup = false;
          if ( confirm ) {
            const auto path = explorer.entries()[explorer.selected()].path();
            AudioSoundmaker & target =
              sampler_choice ? static_cast<AudioSoundmaker &>( sampler_sound )
                             : audio_sound;
            SDL_AudioStream * target_stream =
              sampler_choice ? sampler_stream : audio_stream;
            if ( load_sound( path, target, target_stream, message ) ) {
              loaded_path = path;
              sampler = sampler_choice;
              stream = target_stream;
              if ( sampler )
                chop_count = 2;
              item = 0;
              view.reset( target.frames() );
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
                sampler_choice = false;
                message.clear();
              } else
                message = "Unsupported file (WAV only)";
            }
          }
        }
      } else if ( navigation.page() == Page::Soundmaker ) {
        if ( sound_menu ) {
          if ( !switch_popup ) {
            if ( back )
              sound_menu = false;
            if ( confirm ) {
              sampler_choice = sampler;
              switch_popup = true;
            }
          } else {
            if ( up || down )
              sampler_choice = !sampler_choice;
            if ( back )
              switch_popup = false;
            if ( confirm ) {
              bool success = true;
              AudioSoundmaker & target =
                sampler_choice ? static_cast<AudioSoundmaker &>( sampler_sound )
                               : audio_sound;
              SDL_AudioStream * target_stream =
                sampler_choice ? sampler_stream : audio_stream;
              if ( sampler_choice != sampler ) {
                if ( !loaded_path.empty() )
                  success =
                    load_sound( loaded_path, target, target_stream, message );
                else {
                  if ( target_stream )
                    SDL_LockAudioStream( target_stream );
                  target.set_samples( {} );
                  if ( target_stream ) {
                    SDL_ClearAudioStream( target_stream );
                    SDL_UnlockAudioStream( target_stream );
                  }
                }
                if ( success && sampler_choice )
                  chop_count = 2;
              }
              if ( success ) {
                sampler = sampler_choice;
                stream = target_stream;
                item = 0;
                view.reset( target.frames() );
                screens.reset();
              }
              switch_popup = false;
              sound_menu = false;
            }
          }
          continue;
        }
        int menu_item =
          !sound.frames()
            ? 0
            : ( sampler && sampler_sound.chop_index() == 0 ? 4 : 3 );
        if ( sampler && ( r2_key || r2_pad ) ) {
          if ( left || right ) {
            if ( editing && item == 3 )
              chop_count = previous_chop_count;
            lock();
            sampler_sound.select_chop( right ? 1 : -1 );
            unlock();
            if ( item >= 3 )
              item = 0;
            editing = false;
            ramp.release();
            held_input = 0;
            view.reset( sound.frames() );
          }
          continue;
        }
        if ( sound.frames() && item < 2 && ( zoom_in || zoom_out ) )
          view.zoom( zoom_in, item == 1 ? sound.end() : sound.start() );
        if ( trigger && sound.frames() ) {
          lock();
          sound.press();
          unlock();
        }
        if ( !editing && confirm && item == menu_item ) {
          sampler_choice = sampler;
          sound_menu = true;
        } else if ( !editing && !sound.frames() ) {
          item = 0;
        } else if ( sound.frames() ) {
          if ( confirm && sampler && item == 3 && editing ) {
            lock();
            sampler_sound.chop( static_cast<size_t>( chop_count ) );
            unlock();
            chop_count = sampler_sound.chop_count()
                           ? static_cast<int>( sampler_sound.chop_count() )
                           : previous_chop_count;
            editing = false;
            ramp.release();
            held_input = 0;
          } else if ( confirm ) {
            if ( !editing && item == 3 )
              previous_chop_count = chop_count;
            editing = !editing;
            ramp.release();
            held_input = 0;
          } else if ( back ) {
            if ( editing && item == 3 )
              chop_count = previous_chop_count;
            editing = false;
            ramp.release();
            held_input = 0;
          } else if ( !editing ) {
            if ( up && item > 0 )
              --item;
            if ( down && item < menu_item )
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
          } else if ( item == 3 && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            adjust_chop_count( ramp.initial() );
          }
        }
      }
    }
    AudioSoundmaker & sound =
      sampler ? static_cast<AudioSoundmaker &>( sampler_sound ) : audio_sound;
    if ( editing && ( item < 2 || item == 3 ) &&
         navigation.page() == Page::Soundmaker ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        if ( item == 3 )
          adjust_chop_count( delta );
        else {
          lock();
          if ( item == 0 )
            sound.adjust_start( view.scale( delta ) );
          else
            sound.adjust_end( view.scale( delta ) );
          unlock();
        }
      }
    }
    screens.draw( renderer, navigation, explorer, sound, view, item, editing,
                  popup, message, sampler ? &sampler_sound : nullptr,
                  sampler_choice, chop_count, sound_menu, switch_popup );
    SDL_Delay( 16 );
  }
  if ( audio_stream )
    SDL_DestroyAudioStream( audio_stream );
  if ( sampler_stream )
    SDL_DestroyAudioStream( sampler_stream );
  for ( auto * gamepad : gamepads )
    SDL_CloseGamepad( gamepad );
  SDL_DestroyRenderer( renderer );
  SDL_DestroyWindow( window );
  SDL_Quit();
  return 0;
}
