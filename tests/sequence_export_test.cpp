#include "audio_output.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

static std::uint16_t read_u16( std::istream & file ) {
  const auto low = static_cast<unsigned char>( file.get() );
  const auto high = static_cast<unsigned char>( file.get() );
  return static_cast<std::uint16_t>( low | ( high << 8 ) );
}

static std::uint32_t read_u32( std::istream & file ) {
  const auto low = read_u16( file );
  const auto high = read_u16( file );
  return low | ( static_cast<std::uint32_t>( high ) << 16 );
}

int main() {
  namespace fs = std::filesystem;
  const auto directory =
    fs::temp_directory_path() /
    ( "samplerboy_export_test_" +
      std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count() ) );
  const auto exports = directory / "exports";
  assert( fs::create_directories( exports ) );

  Tracks tracks;
  for ( int i = 0; i < 2; ++i ) {
    auto maker = std::make_unique<Soundmaker>();
    maker->audio.set_samples( std::vector<float>( 4800 * 2, 0.25f ) );
    maker->audio.set_sample_rate( 48000 );
    maker->audio.adjust_tempo( 152 );
    maker->audio.adjust_sequence_bars( -3 );
    assert( maker->audio.place_event( 0, 0 ) );
    tracks.add_soundmaker( std::move( maker ) );
  }
  tracks.soundmakers.front()->sound().toggle_transport();

  std::string message;
  assert( export_sequence_wav( tracks, "Song", exports, 0, message ) );
  assert( message == "Exported Song.wav" );
  assert( !tracks.soundmakers[0]->sound().transport_playing() &&
          !tracks.soundmakers[1]->sound().transport_playing() );
  {
    std::ifstream wav( exports / "Song.wav", std::ios::binary );
    char header[44]{};
    wav.read( header, sizeof header );
    assert( wav && std::string( header, 4 ) == "RIFF" &&
            std::string( header + 8, 4 ) == "WAVE" );
    assert( wav.seekg( 40 ) );
    assert( read_u32( wav ) == 192000 );
    assert( read_u16( wav ) == 16384 );
    assert( read_u16( wav ) == 16384 );
  }
  {
    std::ofstream occupied( exports / "Song - 2.wav" );
  }
  assert( export_sequence_wav( tracks, "Song", exports, 0, message ) );
  assert( message == "Exported Song - 1.wav" );
  assert( export_sequence_wav( tracks, "Song", exports, 0, message ) );
  assert( message == "Exported Song - 3.wav" );

  fs::remove_all( directory );
}
