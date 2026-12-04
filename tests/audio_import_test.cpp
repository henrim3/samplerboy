#include "audio_output.h"
#include "load_wav.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <filesystem>
#include <string>
#include <vector>

static bool run_ffmpeg( const std::vector<std::string> & arguments ) {
  std::vector<const char *> argv;
  for ( const auto & argument : arguments )
    argv.push_back( argument.c_str() );
  argv.push_back( nullptr );
  SDL_Process * process = SDL_CreateProcess( argv.data(), true );
  if ( !process )
    return false;
  size_t output_size = 0;
  int exit_code = -1;
  void * output = SDL_ReadProcess( process, &output_size, &exit_code );
  bool process_finished = output != nullptr;
  SDL_free( output );
  SDL_DestroyProcess( process );
  return process_finished && exit_code == 0;
}

int main() {
  if ( !run_ffmpeg( { "ffmpeg", "-version" } ) )
    return 0;

  const auto directory =
    std::filesystem::temp_directory_path() /
    ( "samplerboy-audio-import-" + std::to_string( SDL_GetTicksNS() ) );
  assert( std::filesystem::create_directory( directory ) );
  for ( const auto & [extension, codec] :
        std::vector<std::pair<std::string, std::string>>{
          { ".mp3", "libmp3lame" },
          { ".m4a", "aac" },
          { ".mp4", "aac" },
          { ".webm", "libopus" } } ) {
    const auto path = directory / ( "tone" + extension );
    if ( !run_ffmpeg( { "ffmpeg", "-nostdin", "-hide_banner", "-loglevel",
                        "quiet", "-y", "-f", "lavfi", "-i",
                        "sine=frequency=440:duration=0.1", "-ar", "48000",
                        "-ac", "1", "-c:a", codec, path.string() } ) )
      continue;

    std::vector<float> samples;
    SDL_AudioSpec format{};
    std::string error;
    assert( load_audio_file( path, samples, format, error ) );
    assert( format.freq == 48000 && format.channels == 2 &&
            samples.size() >= 4800 );
    AudioSoundmaker preview;
    assert( load_sound( path, preview, nullptr, error ) );
    preview.press();
    float output[256]{};
    preview.render( output, 128 );
    assert( preview.sample_playing() );
    preview.stop();
    preview.render( output, 128 );
    for ( float sample : output )
      assert( sample == 0 );
  }
  std::error_code error;
  std::filesystem::remove_all( directory, error );
}
