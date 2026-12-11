#include "audio_output.h"
#include "chromatic_soundmaker.h"
#include "load_wav.h"
#include "multisampler_soundmaker.h"
#include "sampler_soundmaker.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <utility>

static constexpr int output_sample_rate = 48000;

static void SDLCALL audio_callback( void * data, Uint8 * bytes, int length ) {
  auto & output = *static_cast<AudioOutput *>( data );
  auto * buffer = reinterpret_cast<float *>( bytes );
  const int frames = length / ( 2 * static_cast<int>( sizeof( float ) ) );
  output.sound.render( buffer, frames, output_sample_rate );
  output.mixer.process( buffer, frames );
}

static void SDLCALL tracks_callback( void * data, Uint8 * bytes, int length ) {
  auto & tracks = *static_cast<Tracks *>( data );
  tracks.render( reinterpret_cast<float *>( bytes ),
                 length / ( 2 * static_cast<int>( sizeof( float ) ) ),
                 output_sample_rate );
}

static SDL_AudioDeviceID open_device( SDL_AudioCallback callback,
                                      void * data ) {
  SDL_AudioSpec format{};
  format.freq = output_sample_rate;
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
    samples = project.audio_samples();
    format.freq = project.sample_rate;
    format.format = AUDIO_F32SYS;
    format.channels = 2;
  } else if ( !project.sample.empty() &&
              !load_audio_file( project.sample, samples, format, message ) )
    return false;
  AudioSoundmaker audio_check;
  SamplerSoundmaker sampler_check;
  MultiSamplerSoundmaker multisampler_check;
  ChromaticSoundmaker chromatic_check;
  AudioSoundmaker * check =
    project.chromatic ? static_cast<AudioSoundmaker *>( &chromatic_check )
    : project.sampler ? static_cast<AudioSoundmaker *>( &sampler_check )
    : project.multisampler
      ? static_cast<AudioSoundmaker *>( &multisampler_check )
      : &audio_check;
  check->set_samples( std::move( samples ) );
  if ( project.multisampler )
    for ( size_t i = 0; i < project.pads.size(); ++i )
      multisampler_check.add_pad( { 0.0f, 0.0f }, 48000,
                                  "Pad " + std::to_string( i + 1 ) );
  if ( project.chromatic )
    chromatic_check.make_chromatic();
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
  if ( project.chromatic )
    if ( auto * chromatic = dynamic_cast<ChromaticSoundmaker *>( &sound ) )
      chromatic->make_chromatic();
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

static void copy_mixer( const Mixer & source, Mixer & target, bool effects ) {
  target.set_track_db( source.track_db() );
  target.set_master_db( source.master_db() );
  target.set_pan( source.pan() );
  target.set_muted( source.muted() );
  target.set_solo( source.solo() );
  for ( size_t slot = 0; slot < 4; ++slot ) {
    if ( effects ) {
      target.set_effect( slot, source.effect( slot ) );
      target.set_effect_enabled( slot, source.effect_enabled( slot ) );
      target.set_pre_gain_db( slot, source.pre_gain_db( slot ) );
      target.set_compressor_settings( slot,
                                      source.compressor_settings( slot ) );
      target.set_equalizer_settings( slot, source.equalizer_settings( slot ) );
      target.set_sidechain_settings( slot, source.sidechain_settings( slot ) );
      target.set_drive_settings( slot, source.drive_settings( slot ) );
    } else
      target.set_effect( slot, Effect::None );
  }
}

static bool copy_soundmaker( const Soundmaker & source, Soundmaker & target ) {
  target.is_sampler = source.is_sampler;
  target.is_multisampler = source.is_multisampler;
  target.is_chromatic = source.is_chromatic;
  target.track = source.track;
  target.group = source.group;
  target.name = source.name;
  target.filename = source.filename;
  if ( source.is_sampler ) {
    target.sampler.share_samples( source.sampler );
    target.sampler.set_sample_rate( source.sampler.sample_rate() );
    return target.sampler.apply_state( source.sampler.state() );
  }
  if ( source.is_chromatic ) {
    target.chromatic.share_samples( source.chromatic );
    target.chromatic.set_sample_rate( source.chromatic.sample_rate() );
    target.chromatic.make_chromatic();
    for ( size_t i = 0; i < source.chromatic.pads().size(); ++i ) {
      auto * pad = target.chromatic.pad( i );
      const auto & from = source.chromatic.pads()[i].sound;
      pad->sound.share_samples( from );
      pad->sound.set_sample_rate( from.sample_rate() );
      if ( !pad->sound.apply_state( from.state() ) )
        return false;
    }
    return target.chromatic.apply_state( source.chromatic.state() );
  }
  if ( source.is_multisampler ) {
    for ( const auto & from : source.multisampler.pads() ) {
      if ( !target.multisampler.add_pad( { 0.0f, 0.0f },
                                         from.sound.sample_rate(), from.name ) )
        return false;
      auto * pad =
        target.multisampler.pad( target.multisampler.pads().size() - 1 );
      pad->sound.share_samples( from.sound );
      pad->sound.set_sample_rate( from.sound.sample_rate() );
      if ( !pad->sound.apply_state( from.sound.state() ) )
        return false;
    }
    return target.multisampler.apply_state( source.multisampler.state() );
  }
  target.audio.share_samples( source.audio );
  target.audio.set_sample_rate( source.audio.sample_rate() );
  return target.audio.apply_state( source.audio.state() );
}

static bool copy_tracks( const Tracks & source, Tracks & target,
                         bool effects ) {
  if ( source.tracks.empty() )
    return false;
  target.tracks.clear();
  for ( size_t i = 0; i < source.tracks.size(); ++i )
    target.add_track();
  for ( size_t i = 0; i < source.tracks.size(); ++i )
    copy_mixer( *source.tracks[i], *target.tracks[i], effects );
  copy_mixer( source.master, target.master, effects );
  for ( const auto & from : source.soundmakers ) {
    auto maker = std::make_unique<Soundmaker>();
    if ( !copy_soundmaker( *from, *maker ) )
      return false;
    target.add_soundmaker( std::move( maker ) );
  }
  return !target.soundmakers.empty();
}

bool render_sequence_bounce( const Tracks & tracks, bool effects,
                             std::vector<float> & samples,
                             SDL_AudioDeviceID stream ) {
  constexpr int rate = 48000;
  constexpr size_t block_frames = 512;
  constexpr size_t max_frames = size_t{ 1 } << 27;
  constexpr size_t tail_frames = rate * 2;
  samples.clear();
  Tracks rendered;
  if ( stream )
    SDL_LockAudioDevice( stream );
  const bool copied = copy_tracks( tracks, rendered, effects );
  if ( stream )
    SDL_UnlockAudioDevice( stream );
  if ( !copied )
    return false;
  const auto state = rendered.soundmakers.front()->sound().state();
  const std::uint64_t frames = static_cast<std::uint64_t>( rate ) * 60 * 4 *
                               state.sequence_bars / state.tempo;
  if ( !frames || frames + tail_frames > max_frames )
    return false;
  for ( auto & maker : rendered.soundmakers )
    maker->sound().toggle_transport();
  float block[block_frames * 2];
  for ( std::uint64_t remaining = frames; remaining; ) {
    const size_t count =
      static_cast<size_t>( std::min<std::uint64_t>( remaining, block_frames ) );
    rendered.render( block, count, rate );
    samples.insert( samples.end(), block, block + count * 2 );
    remaining -= count;
  }
  for ( auto & maker : rendered.soundmakers )
    maker->sound().stop_transport_preserving_voices();
  for ( size_t remaining = tail_frames; remaining; ) {
    const size_t count = std::min( remaining, block_frames );
    rendered.render( block, count, rate );
    samples.insert( samples.end(), block, block + count * 2 );
    remaining -= count;
  }
  return true;
}

static void write_u16( std::ostream & file, std::uint16_t value ) {
  file.put( static_cast<char>( value ) );
  file.put( static_cast<char>( value >> 8 ) );
}

static void write_u32( std::ostream & file, std::uint32_t value ) {
  write_u16( file, static_cast<std::uint16_t>( value ) );
  write_u16( file, static_cast<std::uint16_t>( value >> 16 ) );
}

bool export_sequence_wav( Tracks & tracks, const std::string & project_name,
                          const std::filesystem::path & directory,
                          SDL_AudioDeviceID stream, std::string & message ) {
  constexpr int rate = 48000;
  if ( tracks.soundmakers.empty() ) {
    message = "No soundmakers to export";
    return false;
  }
  const auto state = tracks.soundmakers.front()->sound().state();
  const std::uint64_t frames = static_cast<std::uint64_t>( rate ) * 60 * 4 *
                               state.sequence_bars / state.tempo;
  if ( frames > ( UINT32_MAX - 36 ) / 4 ) {
    message = "Sequence is too long to export";
    return false;
  }
  std::error_code error;
  std::filesystem::create_directories( directory, error );
  if ( error ) {
    message = "Could not create exports directory";
    return false;
  }
  auto path = directory / ( project_name + ".wav" );
  for ( size_t suffix = 1; std::filesystem::exists( path, error ); ++suffix ) {
    if ( error ) {
      message = "Could not check export filename";
      return false;
    }
    path =
      directory / ( project_name + " - " + std::to_string( suffix ) + ".wav" );
  }
  std::ofstream file( path, std::ios::binary );
  if ( !file ) {
    message = "Could not create WAV export";
    return false;
  }
  file.write( "RIFF", 4 );
  write_u32( file, static_cast<std::uint32_t>( 36 + frames * 4 ) );
  file.write( "WAVEfmt ", 8 );
  write_u32( file, 16 );
  write_u16( file, 1 );
  write_u16( file, 2 );
  write_u32( file, rate );
  write_u32( file, rate * 4 );
  write_u16( file, 4 );
  write_u16( file, 16 );
  file.write( "data", 4 );
  write_u32( file, static_cast<std::uint32_t>( frames * 4 ) );
  float samples[1024];
  if ( stream )
    SDL_PauseAudioDevice( stream, 1 );
  for ( auto & maker : tracks.soundmakers )
    maker->sound().stop();
  for ( auto & maker : tracks.soundmakers )
    maker->sound().toggle_transport();
  for ( std::uint64_t remaining = frames; remaining; ) {
    const size_t count =
      static_cast<size_t>( std::min<std::uint64_t>( remaining, 512 ) );
    tracks.render( samples, count, rate );
    for ( size_t i = 0; i < count * 2; ++i ) {
      const auto sample = static_cast<std::int16_t>(
        std::lrint( std::clamp( samples[i], -1.0f, 1.0f ) * 32767.0f ) );
      write_u16( file, static_cast<std::uint16_t>( sample ) );
    }
    remaining -= count;
  }
  for ( auto & maker : tracks.soundmakers )
    maker->sound().stop();
  if ( stream )
    SDL_PauseAudioDevice( stream, 0 );
  message = file ? "Exported " + path.filename().string() : "WAV export failed";
  return static_cast<bool>( file );
}
