#include "load_wav.h"
#include <limits>

bool load_wav( const std::filesystem::path & path, std::vector<float> & samples,
               SDL_AudioSpec & format, std::string & error ) {
  SDL_AudioSpec input{};
  Uint8 * wav = nullptr;
  Uint32 wav_len = 0;
  if ( !SDL_LoadWAV( path.string().c_str(), &input, &wav, &wav_len ) ) {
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
