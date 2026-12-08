#include "audio_output.h"
#include "multisampler_soundmaker.h"
#include "waveform_view.h"
#include <cassert>
#include <chrono>
#include <filesystem>

int main() {
  MultiSamplerSoundmaker kit;
  assert( kit.add_pad( { 1, 1, 2, 2, 3, 3 }, 48000, "kick" ) );
  assert( kit.add_pad( { 10, 10, 20, 20, 30, 30, 40, 40, 50, 50, 60, 60 },
                       48000, "snare" ) );
  assert( kit.sequence_rows() == 2 );
  kit.pad( 0 )->sound.adjust_start( 1 );
  kit.pad( 0 )->sound.adjust_pitch( 12 );
  kit.pad( 1 )->sound.adjust_pitch( -12 );
  assert( kit.pad( 0 )->sound.start() == 1 );
  assert( kit.pad( 1 )->sound.start() == 0 );
  assert( kit.pad( 0 )->sound.pitch() == 12 );
  assert( kit.pad( 1 )->sound.pitch() == -12 );
  WaveformView view;
  view.reset( kit.pad( 0 )->sound.frames() );
  view.fit( kit.pad( 0 )->sound.start(), kit.pad( 0 )->sound.end() );
  assert( view.begin() + view.length() <= kit.pad( 0 )->sound.frames() );
  view.reset( kit.pad( 1 )->sound.frames() );
  view.fit( kit.pad( 1 )->sound.start(), kit.pad( 1 )->sound.end() );
  assert( view.begin() + view.length() <= kit.pad( 1 )->sound.frames() );
  assert( kit.select_pad( 1 ) && kit.active_pad() == 1 );
  assert( kit.select_pad( 1 ) && kit.active_pad() == 0 );

  MultiSamplerSoundmaker reordered;
  assert( reordered.add_pad( { 1, 1 }, 48000, "first" ) );
  assert( reordered.add_pad( { 2, 2 }, 48000, "second" ) );
  assert( reordered.place_event( 0, 8 ) && reordered.place_event( 1, 24 ) );
  assert( reordered.create_sequence() );
  assert( reordered.place_event( 0, 40 ) && reordered.place_event( 1, 56 ) );
  assert( reordered.select_pad( 1 ) && reordered.active_pad() == 1 );
  assert( reordered.swap_pads( 0, 1 ) );
  assert( reordered.pad( 0 )->name == "second" &&
          reordered.pad( 1 )->name == "first" && reordered.active_pad() == 0 );
  assert( reordered.event_length( 0, 56 ) == 1 &&
          reordered.event_length( 1, 40 ) == 1 );
  assert( reordered.change_sequence( -1 ) );
  assert( reordered.event_length( 0, 24 ) == 1 &&
          reordered.event_length( 1, 8 ) == 1 );
  assert( !reordered.swap_pads( 0, 2 ) && !reordered.swap_pads( 0, 0 ) );

  assert( kit.place_event( 0, 0 ) && kit.place_event( 1, 0 ) );
  kit.toggle_transport();
  float output[2];
  kit.render( output, 1 );
  assert( output[0] == 12 && output[1] == 12 );
  kit.stop();
  kit.pad( 0 )->sound.set_attack_ms( 5 );
  kit.pad( 0 )->sound.set_release_ms( 15 );
  kit.pad( 1 )->sound.set_attack_ms( 25 );
  kit.pad( 1 )->sound.set_release_ms( 35 );
  kit.pad( 0 )->sound.set_gain_db( 6 );
  kit.pad( 1 )->sound.set_gain_db( -6 );

  Project project;
  project.multi = true;
  project.track_gains = { 0 };
  Project saved;
  saved.multisampler = true;
  saved.route = 0;
  saved.name = "Drum kit";
  saved.filename = "kick.wav";
  saved.sound = kit.state();
  for ( const auto & pad : kit.pads() ) {
    Project sample;
    sample.name = pad.name;
    sample.sound = pad.sound.state();
    sample.sample_rate = pad.sound.sample_rate();
    sample.audio = pad.sound.samples();
    saved.pads.push_back( std::move( sample ) );
  }
  project.soundmakers.push_back( std::move( saved ) );

  namespace fs = std::filesystem;
  const auto dir =
    fs::temp_directory_path() /
    ( "samplerboy_multisampler_test_" +
      std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count() ) );
  assert( fs::create_directory( dir ) );
  const auto path = dir / "kit.samplerboy";
  std::string error;
  assert( save_project( path, project, error ) );
  Project restored_project;
  assert( read_project( path, restored_project, error ) );
  assert( restored_project.multi && restored_project.soundmakers.size() == 1 );
  const Project & restored = restored_project.soundmakers.front();
  assert( restored.multisampler && restored.pads.size() == 2 );
  assert( restored.pads[0].name == "kick" && restored.pads[1].name == "snare" );

  MultiSamplerSoundmaker loaded;
  for ( const auto & pad : restored.pads ) {
    AudioSoundmaker sample;
    assert( load_project_sound( pad, sample, 0, error ) );
    assert(
      loaded.add_pad( sample.take_samples(), sample.sample_rate(), pad.name ) );
    assert(
      loaded.pad( loaded.pads().size() - 1 )->sound.apply_state( pad.sound ) );
  }
  assert( load_project_sound( restored, loaded, 0, error ) );
  assert( loaded.sequence_rows() == 2 );
  assert( loaded.event_length( 0, 0 ) == 1 &&
          loaded.event_length( 1, 0 ) == 1 );
  assert( loaded.pad( 0 )->sound.start() == 1 &&
          loaded.pad( 0 )->sound.pitch() == 12 );
  assert( loaded.pad( 1 )->sound.pitch() == -12 );
  assert( loaded.pad( 0 )->sound.attack_ms() == 5 &&
          loaded.pad( 0 )->sound.release_ms() == 15 );
  assert( loaded.pad( 1 )->sound.attack_ms() == 25 &&
          loaded.pad( 1 )->sound.release_ms() == 35 );
  assert( loaded.pad( 0 )->sound.gain_db() == 6 &&
          loaded.pad( 1 )->sound.gain_db() == -6 );
  loaded.pad( 0 )->sound.set_attack_ms( 0 );
  loaded.pad( 0 )->sound.set_release_ms( 0 );
  loaded.pad( 1 )->sound.set_attack_ms( 0 );
  loaded.pad( 1 )->sound.set_release_ms( 0 );
  loaded.pad( 0 )->sound.set_gain_db( 0 );
  loaded.pad( 1 )->sound.set_gain_db( 0 );
  loaded.toggle_transport();
  loaded.render( output, 1 );
  assert( output[0] == 12 && output[1] == 12 );

  fs::remove_all( dir );
  return 0;
}
