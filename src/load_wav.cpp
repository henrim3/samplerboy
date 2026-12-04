#include "load_wav.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>

bool load_wav( const std::filesystem::path & path, std::vector<float> & samples,
               SDL_AudioSpec & format, std::string & error ) {
  SDL_AudioSpec input{};
  Uint8 * wav = nullptr;
  Uint32 wav_len = 0;
  const auto wav_path = path.u8string();
  if ( !SDL_LoadWAV( wav_path.c_str(), &input, &wav, &wav_len ) ) {
    error = std::string( "Cannot load WAV: " ) + SDL_GetError();
    return false;
  }
  if ( wav_len > static_cast<Uint32>( std::numeric_limits<int>::max() ) ) {
    SDL_free( wav );
    error = "WAV is too large";
    return false;
  }
  format = { SDL_AUDIO_F32, 2, input.freq };
  Uint8 * data = nullptr;
  int length = 0;
  bool ok = SDL_ConvertAudioSamples( &input, wav, static_cast<int>( wav_len ),
                                     &format, &data, &length );
  SDL_free( wav );
  if ( !ok || length <= 0 || length % 8 != 0 ) {
    error = std::string( "Cannot decode WAV: " ) + SDL_GetError();
    SDL_free( data );
    return false;
  }
  auto * converted = reinterpret_cast<float *>( data );
  samples.assign( converted, converted + length / sizeof( float ) );
  SDL_free( data );
  return true;
}

static bool convert_audio_file( const std::filesystem::path & source,
                                std::filesystem::path & wav,
                                std::filesystem::path & directory,
                                std::string & error ) {
  std::error_code filesystem_error;
  directory = std::filesystem::temp_directory_path( filesystem_error );
  if ( filesystem_error ) {
    error = "Cannot create temporary audio file";
    return false;
  }
  directory /= "samplerboy-import-" + std::to_string( SDL_GetTicksNS() );
  if ( !std::filesystem::create_directory( directory, filesystem_error ) ) {
    error = "Cannot create temporary audio file";
    return false;
  }
  wav = directory / "audio.wav";

  const std::string input = source.u8string(), output = wav.u8string();
  const char * args[] = {
    "ffmpeg", "-nostdin",     "-hide_banner", "-loglevel", "quiet",     "-y",
    "-i",     input.c_str(),  "-map",         "0:a:0",     "-vn",       "-ac",
    "2",      "-ar",          "48000",        "-c:a",      "pcm_f32le", "-f",
    "wav",    output.c_str(), nullptr };
  SDL_Process * process = SDL_CreateProcess( args, true );
  if ( !process ) {
    error = "Cannot start FFmpeg; install it and add it to PATH";
    std::filesystem::remove_all( directory, filesystem_error );
    return false;
  }
  int exit_code = -1;
  size_t output_size = 0;
  void * process_output = SDL_ReadProcess( process, &output_size, &exit_code );
  bool process_finished = process_output != nullptr;
  SDL_free( process_output );
  SDL_DestroyProcess( process );
  if ( !process_finished || exit_code != 0 ||
       !std::filesystem::exists( wav, filesystem_error ) || filesystem_error ) {
    error = "FFmpeg could not decode an audio track";
    std::filesystem::remove_all( directory, filesystem_error );
    return false;
  }
  return true;
}

bool load_audio_file( const std::filesystem::path & path,
                      std::vector<float> & samples, SDL_AudioSpec & format,
                      std::string & error ) {
  auto extension = path.extension().string();
  std::transform(
    extension.begin(), extension.end(), extension.begin(),
    []( unsigned char c ) { return static_cast<char>( std::tolower( c ) ); } );
  if ( extension == ".wav" )
    return load_wav( path, samples, format, error );
  if ( extension != ".mp3" && extension != ".m4a" && extension != ".mp4" &&
       extension != ".webm" ) {
    error = "Unsupported audio format";
    return false;
  }

  std::filesystem::path converted, directory;
  if ( !convert_audio_file( path, converted, directory, error ) )
    return false;
  bool loaded = load_wav( converted, samples, format, error );
  std::error_code filesystem_error;
  std::filesystem::remove_all( directory, filesystem_error );
  return loaded;
}
