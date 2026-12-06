#include "audio_output.h"
#include "load_wav.h"
#include "multisampler_soundmaker.h"
#include "sampler_soundmaker.h"
#include <algorithm>
#include <utility>

static void SDLCALL audio_callback( void * data, Uint8 * bytes, int length ) {
  auto & output = *static_cast<AudioOutput *>( data );
  auto * buffer = reinterpret_cast<float *>( bytes );
  const int frames = length / ( 2 * static_cast<int>( sizeof( float ) ) );
  output.sound.render( buffer, frames );
  output.mixer.process( buffer, frames );
}

static void SDLCALL tracks_callback( void * data, Uint8 * bytes, int length ) {
  auto & tracks = *static_cast<Tracks *>( data );
  tracks.render( reinterpret_cast<float *>( bytes ),
                 length / ( 2 * static_cast<int>( sizeof( float ) ) ), 48000 );
}

static SDL_AudioDeviceID open_device( SDL_AudioCallback callback,
                                      void * data ) {
  SDL_AudioSpec format{};
  format.freq = 48000;
  format.format = AUDIO_F32SYS;
  format.channels = 2;
  format.samples = 512;
  format.callback = callback;
  format.userdata = data;
  return SDL_OpenAudioDevice( nullptr, 0, &format, nullptr, 0 );
}

SDL_AudioDeviceID open_audio_output( AudioOutput & output ) {
  return open_device( audio_callback, &output );
}

SDL_AudioDeviceID open_audio_output( Tracks & tracks ) {
  return open_device( tracks_callback, &tracks );
}

bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioDeviceID stream, std::string & message ) {
  SDL_AudioSpec converted{};
  std::vector<float> samples;
  if ( !load_audio_file( path, samples, converted, message ) )
    return false;
  if ( stream )
    SDL_LockAudioDevice( stream );
  sound.set_samples( std::move( samples ) );
  sound.set_sample_rate( converted.freq );
  if ( stream )
    SDL_UnlockAudioDevice( stream );
  message = stream ? path.filename().u8string() : "Audio output unavailable";
  return true;
}

bool load_project_sound( const Project & project, AudioSoundmaker & sound,
                         SDL_AudioDeviceID stream, std::string & message ) {
  SDL_AudioSpec format{};
  std::vector<float> samples;
  if ( project.embedded ) {
    samples = project.audio;
    format.freq = project.sample_rate;
    format.format = AUDIO_F32SYS;
    format.channels = 2;
  } else if ( !project.sample.empty() &&
              !load_audio_file( project.sample, samples, format, message ) )
    return false;
  AudioSoundmaker audio_check;
  SamplerSoundmaker sampler_check;
  MultiSamplerSoundmaker multisampler_check;
  AudioSoundmaker * check =
    project.sampler ? static_cast<AudioSoundmaker *>( &sampler_check )
    : project.multisampler
      ? static_cast<AudioSoundmaker *>( &multisampler_check )
      : &audio_check;
  check->set_samples( std::move( samples ) );
  if ( project.multisampler )
    for ( size_t i = 0; i < project.pads.size(); ++i )
      multisampler_check.add_pad( { 0.0f, 0.0f }, 48000,
                                  "Pad " + std::to_string( i + 1 ) );
  if ( !check->apply_state( project.sound ) ) {
    message = "Invalid project sound state";
    return false;
  }
  samples = check->take_samples();
  if ( stream )
    SDL_LockAudioDevice( stream );
  sound.set_samples( std::move( samples ) );
  if ( sound.frames() )
    sound.set_sample_rate( format.freq );
  sound.apply_state( project.sound );
  if ( stream )
    SDL_UnlockAudioDevice( stream );
  message = "Project loaded";
  return true;
}

bool copy_sound( const AudioSoundmaker & source, AudioSoundmaker & target,
                 SDL_AudioDeviceID stream, std::string & message ) {
  if ( stream )
    SDL_LockAudioDevice( stream );
  target.share_samples( source );
  target.set_sample_rate( source.sample_rate() );
  if ( stream )
    SDL_UnlockAudioDevice( stream );
  message.clear();
  return true;
}
