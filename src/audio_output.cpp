#include "audio_output.h"
#include "load_wav.h"
#include "sampler_soundmaker.h"
#include <algorithm>
#include <utility>

static void SDLCALL audio_callback( void * data, SDL_AudioStream * stream,
                                    int additional, int ) {
  auto & output = *static_cast<AudioOutput *>( data );
  float buffer[1024];
  while ( additional > 0 ) {
    int frames = std::min( ( additional + 7 ) / 8, 512 );
    output.sound.render( buffer, frames );
    output.mixer.process( buffer, frames );
    if ( !SDL_PutAudioStreamData( stream, buffer, frames * 8 ) )
      break;
    additional -= frames * 8;
  }
}

static void SDLCALL tracks_callback( void * data, SDL_AudioStream * stream,
                                     int additional, int ) {
  auto & tracks = *static_cast<Tracks *>( data );
  float buffer[1024];
  while ( additional > 0 ) {
    int frames = std::min( ( additional + 7 ) / 8, 512 );
    tracks.render( buffer, frames, 48000 );
    if ( !SDL_PutAudioStreamData( stream, buffer, frames * 8 ) )
      break;
    additional -= frames * 8;
  }
}

SDL_AudioStream * open_audio_output( AudioOutput & output ) {
  SDL_AudioSpec format{ SDL_AUDIO_F32, 2, 48000 };
  return SDL_OpenAudioDeviceStream( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format,
                                    audio_callback, &output );
}

SDL_AudioStream * open_audio_output( Tracks & tracks ) {
  SDL_AudioSpec format{ SDL_AUDIO_F32, 2, 48000 };
  return SDL_OpenAudioDeviceStream( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format,
                                    tracks_callback, &tracks );
}

bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioStream * stream, std::string & message ) {
  SDL_AudioSpec converted{};
  std::vector<float> samples;
  if ( !load_audio_file( path, samples, converted, message ) )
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
  message = stream ? path.filename().u8string() : "Audio output unavailable";
  return true;
}

bool load_project_sound( const Project & project, AudioSoundmaker & sound,
                         SDL_AudioStream * stream, std::string & message ) {
  SDL_AudioSpec format{};
  std::vector<float> samples;
  if ( project.embedded ) {
    samples = project.audio;
    format = { SDL_AUDIO_F32, 2, project.sample_rate };
  } else if ( !project.sample.empty() &&
              !load_audio_file( project.sample, samples, format, message ) )
    return false;
  AudioSoundmaker audio_check;
  SamplerSoundmaker sampler_check;
  AudioSoundmaker & check = project.sampler
                              ? static_cast<AudioSoundmaker &>( sampler_check )
                              : audio_check;
  check.set_samples( std::move( samples ) );
  if ( !check.apply_state( project.sound ) ) {
    message = "Invalid project sound state";
    return false;
  }
  samples = check.take_samples();
  if ( stream ) {
    SDL_LockAudioStream( stream );
    if ( !samples.empty() &&
         !SDL_SetAudioStreamFormat( stream, &format, nullptr ) ) {
      message = std::string( "Audio format error: " ) + SDL_GetError();
      SDL_UnlockAudioStream( stream );
      return false;
    }
    SDL_ClearAudioStream( stream );
  }
  sound.set_samples( std::move( samples ) );
  if ( sound.frames() )
    sound.set_sample_rate( format.freq );
  sound.apply_state( project.sound );
  if ( stream )
    SDL_UnlockAudioStream( stream );
  message = "Project loaded";
  return true;
}

bool copy_sound( const AudioSoundmaker & source, AudioSoundmaker & target,
                 SDL_AudioStream * stream, std::string & message ) {
  auto samples = source.samples();
  SDL_AudioSpec format{ SDL_AUDIO_F32, 2, source.sample_rate() };
  if ( stream ) {
    SDL_LockAudioStream( stream );
    if ( !SDL_SetAudioStreamFormat( stream, &format, nullptr ) ) {
      message = std::string( "Audio format error: " ) + SDL_GetError();
      SDL_UnlockAudioStream( stream );
      return false;
    }
    SDL_ClearAudioStream( stream );
  }
  target.set_samples( std::move( samples ) );
  target.set_sample_rate( format.freq );
  if ( stream )
    SDL_UnlockAudioStream( stream );
  return true;
}
