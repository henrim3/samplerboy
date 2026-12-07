#include "audio_output.h"
#include "chromatic_soundmaker.h"
#include <cassert>
#include <chrono>
#include <filesystem>

int main() {
  ChromaticSoundmaker sound;
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  sound.set_sample_rate( 48000 );
  sound.make_chromatic();
  assert( sound.sequence_rows() == 96 );
  assert( sound.pad( 0 )->name == "B7" && sound.pad( 59 )->name == "C3" &&
          sound.pad( 95 )->name == "C0" );
  assert( sound.pad( 0 )->sound.pitch() == 59 &&
          sound.pad( 59 )->sound.pitch() == 0 &&
          sound.pad( 95 )->sound.pitch() == -36 );
  assert( sound.active_pad() == 59 );
  assert( &sound.samples() == &sound.pad( 59 )->sound.samples() );

  assert( sound.place_event( 58, 0 ) && sound.place_event( 59, 0 ) &&
          sound.place_event( 95, 8 ) );
  sound.toggle_transport();
  float output[2];
  sound.render( output, 1 );
  assert( output[0] == 2 && output[1] == 2 );
  sound.stop();

  namespace fs = std::filesystem;
  const auto directory =
    fs::temp_directory_path() /
    ( "samplerboy_chromatic_test_" +
      std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count() ) );
  assert( fs::create_directory( directory ) );
  Project project;
  project.multi = true;
  project.track_gains = { 0 };
  Project saved;
  saved.multisampler = true;
  saved.chromatic = true;
  saved.name = "Chromatic";
  saved.filename = "sample.wav";
  saved.sound = sound.state();
  saved.sample_rate = sound.sample_rate();
  saved.audio = sound.samples();
  project.soundmakers.push_back( std::move( saved ) );

  const auto path = directory / "chromatic.samplerboy";
  std::string error;
  assert( save_project( path, project, error ) );
  Project restored_project;
  assert( read_project( path, restored_project, error ) );
  const auto & restored = restored_project.soundmakers.front();
  assert( restored.multisampler && restored.chromatic &&
          restored.pads.empty() );

  ChromaticSoundmaker loaded;
  assert( load_project_sound( restored, loaded, 0, error ) );
  assert( loaded.sequence_rows() == 96 && loaded.pad( 59 )->name == "C3" );
  assert( loaded.pad( 59 )->sound.pitch() == 0 &&
          loaded.pad( 0 )->sound.pitch() == 59 &&
          loaded.pad( 95 )->sound.pitch() == -36 && loaded.active_pad() == 59 );
  assert( loaded.event_length( 59, 0 ) == 1 &&
          loaded.event_length( 58, 0 ) == 1 &&
          loaded.event_length( 95, 8 ) == 1 );

  fs::remove_all( directory );
  return 0;
}
