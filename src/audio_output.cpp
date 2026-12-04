#include "audio_output.h"
#include "load_wav.h"
#include <algorithm>
#include <utility>

static void SDLCALL audio_callback( void * data, SDL_AudioStream * stream,
                                    int additional, int ) {
  auto & sound = *static_cast<AudioSoundmaker *>( data );
  float buffer[1024];
  while ( additional > 0 ) {
    int frames = std::min( ( additional + 7 ) / 8, 512 );
    sound.render( buffer, frames );
    if ( !SDL_PutAudioStreamData( stream, buffer, frames * 8 ) )
      break;
    additional -= frames * 8;
  }
}

SDL_AudioStream * open_audio_output( AudioSoundmaker & sound ) {
  SDL_AudioSpec output{ SDL_AUDIO_F32, 2, 48000 };
  return SDL_OpenAudioDeviceStream( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &output,
                                    audio_callback, &sound );
}

bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioStream * stream, std::string & message ) {
  SDL_AudioSpec converted{};
  std::vector<float> samples;
  if ( !load_wav( path, samples, converted, message ) )
    return false;
  if ( stream ) {
    SDL_LockAudioStream( stream );
    if ( !SDL_SetAudioStreamFormat( stream, &converted, nullptr ) ) {
      message = std::string( "Audio format error: " ) + SDL_GetError();
      SDL_UnlockAudioStream( stream );
      return false;
    }
    SDL_ClearAudioStream( stream );
  }
  sound.set_samples( std::move( samples ) );
  sound.set_sample_rate( converted.freq );
  if ( stream )
    SDL_UnlockAudioStream( stream );
  message = stream ? path.filename().string() : "Audio output unavailable";
  return true;
}
