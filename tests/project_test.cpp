#include "audio_output.h"
#include "sampler_soundmaker.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>

int main() {
  namespace fs = std::filesystem;
  auto dir =
    fs::temp_directory_path() /
    ( "samplerboy_project_test_" +
      std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count() ) );
  assert( fs::create_directory( dir ) );
  auto generated = new_project_name( dir );
  assert( generated.find( ' ' ) != std::string::npos &&
          valid_project_name( generated ) );
  {
    std::ofstream existing( dir / ( generated + ".samplerboy" ) );
  }
  auto next = new_project_name( dir );
  assert( next.find( ' ' ) != std::string::npos && next != generated );
  auto wav = dir / "sample.wav";
  const unsigned char bytes[] = {
    'R',  'I',  'F', 'F', 40,   0,    0, 0, 'W', 'A', 'V', 'E',
    'f',  'm',  't', ' ', 16,   0,    0, 0, 1,   0,   1,   0,
    0x40, 0x1f, 0,   0,   0x40, 0x1f, 0, 0, 1,   0,   8,   0,
    'd',  'a',  't', 'a', 4,    0,    0, 0, 0,   64,  128, 255 };
  {
    std::ofstream file( wav, std::ios::binary );
    file.write( reinterpret_cast<const char *>( bytes ), sizeof bytes );
  }
  std::string error;
  SamplerSoundmaker original;
  assert( load_sound( wav, original, 0, error ) );
  original.set_pan( 40 );
  original.set_stretch_mode( StretchMode::Percent );
  original.set_gain_db( 4 );
  original.set_attack_ms( 23 );
  original.set_release_ms( 45 );
  original.set_stretch_algorithm( StretchAlgorithm::Granular );
  original.adjust_stretch_percent( 25 );
  original.chop( 2 );
  original.select_chop( 1 );
  original.set_pan( -55 );
  original.set_gain_db( -5 );
  original.set_stretch_mode( StretchMode::Beats );
  original.set_stretch_algorithm( StretchAlgorithm::Varispeed );
  original.adjust_stretch_percent( -10 );
  original.set_stretch_beats( 8 );
  original.set_attack_ms( 7 );
  original.set_release_ms( 11 );
  original.adjust_start( 1 );
  original.adjust_pitch( 7 );
  original.adjust_tempo( 17 );
  original.adjust_sequence_bars( -2 );
  original.toggle_gate();
  original.set_cherry_regions( { { 0, 3 } } );
  original.mark_cherry_regions_output();
  original.set_cherry_regions( { { 0, 3 }, { 3, 4 } } );
  assert( original.place_event( 1, 12 ) );
  original.resize_event( 1, 12, 8 );
  Project project{ wav, true, original.state() };
  project.track_db = -6;
  project.master_db = 3;
  project.preferences.soundmaker_audition = 2;
  project.preferences.sequencer_audition = 1;
  project.preferences.preview_audition = 2;
  project.preferences.snap_index = 4;
  project.preferences.follow_playhead = true;
  project.preferences.combo_audition = 0;
  project.sample_rate = original.sample_rate();
  project.audio = original.samples();
  auto path = dir / "song.samplerboy";
  assert( save_project( path, project, error ) );
  Project read;
  assert( read_project( path, read, error ) );
  assert( read.track_db == -6 && read.master_db == 3 );
  assert( read.preferences.soundmaker_audition == 2 &&
          read.preferences.sequencer_audition == 1 &&
          read.preferences.preview_audition == 2 &&
          read.preferences.snap_index == 4 &&
          read.preferences.follow_playhead &&
          read.preferences.combo_audition == 0 );
  {
    std::ifstream input( path, std::ios::binary );
    std::string legacy( ( std::istreambuf_iterator<char>( input ) ),
                        std::istreambuf_iterator<char>() );
    const std::string header = "SAMPLERBOY 53\n2 1 2 4 1 0\n";
    assert( legacy.compare( 0, header.size(), header ) == 0 );
    legacy.replace( 0, header.size(), "SAMPLERBOY 51\n2 1 2 4 1\n" );
    const auto legacy_path = dir / "legacy.samplerboy";
    std::ofstream output( legacy_path, std::ios::binary );
    output.write( legacy.data(),
                  static_cast<std::streamsize>( legacy.size() ) );
    output.close();
    Project legacy_read;
    assert( read_project( legacy_path, legacy_read, error ) );
    assert( legacy_read.preferences.combo_audition == 2 );
  }
  {
    Project shuffled = project;
    shuffled.sound.chop_display_order = { 1, 0 };
    const auto shuffled_path = dir / "shuffled.samplerboy";
    assert( save_project( shuffled_path, shuffled, error ) );
    Project current_read;
    assert( read_project( shuffled_path, current_read, error ) );
    assert( current_read.sound.combo_chops[0] == 0 );
    std::ifstream input( shuffled_path, std::ios::binary );
    std::string legacy( ( std::istreambuf_iterator<char>( input ) ),
                        std::istreambuf_iterator<char>() );
    input.close();
    legacy.replace( 0, std::string( "SAMPLERBOY 53" ).size(), "SAMPLERBOY 52" );
    std::ofstream output( shuffled_path, std::ios::binary | std::ios::trunc );
    output.write( legacy.data(),
                  static_cast<std::streamsize>( legacy.size() ) );
    output.close();
    Project migrated;
    assert( read_project( shuffled_path, migrated, error ) );
    assert( migrated.sound.combo_chops[0] == 1 );
    assert( migrated.sound.combo_chops[1] == 0 );
  }
  assert( read.sound.gain_db == 4 );
  assert( read.sound.pan == 40 && read.sound.chop_parameters[0].pan == -55 );
  assert( read.sound.chop_parameters[0].gain_db == -5 );
  Project effects;
  effects.multi = true;
  effects.selected = 1;
  effects.preferences.soundmaker_audition = 1;
  effects.preferences.sequencer_audition = 2;
  effects.preferences.preview_audition = 1;
  effects.preferences.snap_index = 6;
  effects.preferences.follow_playhead = true;
  effects.preferences.combo_audition = 2;
  effects.track_gains = { 0, -6 };
  effects.track_pans = { -100, 75 };
  effects.master_pan = -25;
  effects.soundmakers.resize( 2 );
  effects.soundmakers[0].sound.sequences.resize( 1 );
  effects.soundmakers[1].sound.sequences.resize( 2 );
  effects.soundmakers[1].sound.active_sequence = 1;
  effects.track_effects = { { 1, 2, 5, 7 }, { 0, 1, 0, 0 } };
  effects.track_effects[1][3] = static_cast<int>( Effect::Reverb );
  effects.track_effect_enabled = { { false, true, true, true },
                                   { true, false, true, true } };
  effects.track_pre_gain = { { 12, 0, 0, 0 }, { 0, -3, 0, 0 } };
  effects.track_compressor = { { CompressorSettings{},
                                 { -24, 80, 5, 250, 3 },
                                 CompressorSettings{},
                                 CompressorSettings{} },
                               { CompressorSettings{}, CompressorSettings{},
                                 CompressorSettings{}, CompressorSettings{} } };
  effects.master_effects = { 1, 0, 0, 0 };
  effects.master_effects[0] = static_cast<int>( Effect::Drive );
  effects.master_effect_enabled[0] = false;
  effects.master_pre_gain = { 6, 0, 0, 0 };
  effects.master_compressor[0] = { -30, 60, 2, 400, -2 };
  effects.track_drive.resize( 2 );
  effects.track_drive[0][2] = { 72, 38, -4 };
  effects.master_drive[0] = { 91, 67, 8 };
  effects.track_maximizer.resize( 2 );
  effects.track_maximizer[0][3] = { -15, -4, 800, true, 7 };
  effects.master_maximizer[0] = { -24, -2, 1200, false, 4 };
  effects.track_reverb.resize( 2 );
  effects.track_reverb[1][3] = { 68, 82, 35, 72 };
  effects.master_reverb[0] = { 45, 37, 88, 24 };
  auto effects_path = dir / "effects.samplerboy";
  assert( save_project( effects_path, effects, error ) );
  Project restored_effects;
  assert( read_project( effects_path, restored_effects, error ) );
  assert( restored_effects.preferences.soundmaker_audition == 1 &&
          restored_effects.preferences.sequencer_audition == 2 &&
          restored_effects.preferences.preview_audition == 1 &&
          restored_effects.preferences.snap_index == 6 &&
          restored_effects.preferences.follow_playhead &&
          restored_effects.preferences.combo_audition == 2 );
  assert( restored_effects.selected == 1 &&
          restored_effects.soundmakers.size() == 2 &&
          restored_effects.soundmakers[1].sound.active_sequence == 1 &&
          restored_effects.soundmakers[1].sound.sequences.size() == 2 );
  assert( restored_effects.track_effects == effects.track_effects );
  assert( restored_effects.track_pans == effects.track_pans &&
          restored_effects.master_pan == effects.master_pan );
  assert( restored_effects.track_effect_enabled ==
          effects.track_effect_enabled );
  assert( restored_effects.track_drive[0][2].drive == 72 &&
          restored_effects.track_drive[0][2].mix == 38 &&
          restored_effects.track_drive[0][2].post_gain_db == -4 );
  assert( restored_effects.track_pre_gain == effects.track_pre_gain );
  assert( restored_effects.track_compressor[0][1].threshold_db == -24 &&
          restored_effects.track_compressor[0][1].ratio_tenths == 80 &&
          restored_effects.track_compressor[0][1].attack_ms == 5 &&
          restored_effects.track_compressor[0][1].release_ms == 250 &&
          restored_effects.track_compressor[0][1].post_gain_db == 3 );
  assert( restored_effects.master_effects == effects.master_effects );
  assert( restored_effects.track_maximizer[0][3].threshold_db == -15 &&
          restored_effects.track_maximizer[0][3].ceiling_db == -4 &&
          restored_effects.track_maximizer[0][3].release_ms == 800 &&
          restored_effects.track_maximizer[0][3].soft_knee &&
          restored_effects.track_maximizer[0][3].makeup_gain_db == 7 );
  assert( restored_effects.master_maximizer[0].threshold_db == -24 &&
          restored_effects.master_maximizer[0].ceiling_db == -2 &&
          restored_effects.master_maximizer[0].release_ms == 1200 &&
          !restored_effects.master_maximizer[0].soft_knee &&
          restored_effects.master_maximizer[0].makeup_gain_db == 4 );
  assert( restored_effects.track_reverb[1][3].mix == 68 &&
          restored_effects.track_reverb[1][3].decay == 82 &&
          restored_effects.track_reverb[1][3].size == 35 &&
          restored_effects.track_reverb[1][3].tone == 72 &&
          restored_effects.master_reverb[0].mix == 45 &&
          restored_effects.master_reverb[0].decay == 37 &&
          restored_effects.master_reverb[0].size == 88 &&
          restored_effects.master_reverb[0].tone == 24 );
  assert( restored_effects.master_effect_enabled ==
          effects.master_effect_enabled );
  assert( restored_effects.master_drive[0].drive == 91 &&
          restored_effects.master_drive[0].mix == 67 &&
          restored_effects.master_drive[0].post_gain_db == 8 );
  assert( restored_effects.master_pre_gain == effects.master_pre_gain );
  assert( restored_effects.master_compressor[0].threshold_db == -30 &&
          restored_effects.master_compressor[0].ratio_tenths == 60 &&
          restored_effects.master_compressor[0].attack_ms == 2 &&
          restored_effects.master_compressor[0].release_ms == 400 &&
          restored_effects.master_compressor[0].post_gain_db == -2 );
  auto version20 = dir / "effects-v20.samplerboy";
  {
    std::ofstream file( version20 );
    file << "SAMPLERBOY 20\n0 1 0 0\n0\n0 0 0 0\n0 0 0 0\n";
  }
  Project old_effects;
  assert( read_project( version20, old_effects, error ) );
  assert( old_effects.track_effects.size() == 1 &&
          old_effects.track_effects[0][0] == 0 );
  assert( old_effects.track_pre_gain.empty() &&
          old_effects.master_pre_gain[0] == 0 );
  assert( old_effects.track_effect_enabled.empty() &&
          old_effects.master_effect_enabled[0] );
  auto legacy_valid = dir / "old.samplerboy";
  {
    std::ofstream file( legacy_valid );
    file << "SAMPLERBOY 1\n\"sample.wav\"\n0 0 4 0 120 0\n0\n0\n";
  }
  Project old_valid;
  assert( read_project( legacy_valid, old_valid, error ) &&
          !old_valid.embedded );
  assert( old_valid.preferences.soundmaker_audition == 0 &&
          old_valid.preferences.sequencer_audition == 0 &&
          old_valid.preferences.preview_audition == 0 &&
          old_valid.preferences.snap_index == 2 &&
          !old_valid.preferences.follow_playhead );
  old_valid.sample = dir / old_valid.sample;
  AudioSoundmaker legacy_sound;
  assert( load_project_sound( old_valid, legacy_sound, 0, error ) );
  assert( legacy_sound.frames() == 4 );
  assert( legacy_sound.sequence_bars() == 4 );
  auto version2 = dir / "v2.samplerboy";
  {
    std::ofstream file( version2, std::ios::binary );
    file << "SAMPLERBOY 2\n\"\"\n0 0 0 0 120 0\n0\n0\nAUDIO 48000 0\n";
  }
  Project old_v2;
  assert( read_project( version2, old_v2, error ) &&
          old_v2.sound.sequence_bars == 4 );
  assert( old_v2.track_db == 0 && old_v2.master_db == 0 );
  auto version3 = dir / "v3.samplerboy";
  {
    std::ofstream file( version3, std::ios::binary );
    file << "SAMPLERBOY 3\n\"\"\n0 0 0 0 120 0 2\n0\n0\nAUDIO 48000 0\n";
  }
  Project old_v3;
  assert( read_project( version3, old_v3, error ) &&
          old_v3.sound.sequence_bars == 2 && old_v3.master_db == 0 );
  auto truncated = dir / "truncated.samplerboy";
  fs::copy_file( path, truncated );
  fs::resize_file( truncated, fs::file_size( truncated ) - 1 );
  Project rejected;
  assert( !read_project( truncated, rejected, error ) );
  SamplerSoundmaker restored;
  assert( load_project_sound( read, restored, 0, error ) );
  assert( restored.start() == 0 && restored.end() == 4 );
  assert( restored.pitch() == 0 && restored.tempo() == 105 &&
          !restored.gated() );
  assert( restored.sequence_bars() == 2 );
  assert( restored.chop_count() == 2 && restored.chops()[0].first == 1 );
  assert( restored.attack_ms() == 23 && restored.release_ms() == 45 );
  assert( restored.chop_link() && old_valid.sound.chop_link );
  assert( restored.cherry_regions().size() == 2 );
  assert( restored.cherry_regions()[1].first == 3 );
  const std::vector<SampleRegion> pending_cherries{ { 3, 4 } };
  assert( restored.new_cherry_regions() == pending_cherries );
  assert( restored.stretch_mode() == StretchMode::Off );
  assert( restored.stretch_algorithm() == StretchAlgorithm::Granular );
  assert( restored.stretch_percent() == 125 );
  assert( restored.event_length( 1, 12 ) == 8 );
  assert( restored.sample_rate() == 8000 );
  restored.select_chop( 1 );
  assert( restored.attack_ms() == 7 && restored.release_ms() == 11 );
  assert( restored.stretch_mode() == StretchMode::Beats );
  assert( restored.stretch_algorithm() == StretchAlgorithm::Varispeed );
  assert( restored.stretch_percent() == 115 );
  assert( restored.stretch_beats() == 8 );
  assert( restored.pitch() == 7 && restored.gated() );
  assert( restored.gain_db() == -5 );
  restored.set_gain_db( 0 );
  restored.set_attack_ms( 0 );
  restored.set_release_ms( 0 );
  restored.press();
  float output[2];
  restored.render( output, 1 );
  assert( output[0] < -0.4f && output[0] > -0.6f );
  Project invalid = read;
  invalid.sound.events[1].resize( 14 );
  invalid.sound.events[1][13] = 1;
  assert( !load_project_sound( invalid, restored, 0, error ) );
  assert( restored.pitch() == 7 && restored.chop_index() == 1 );
  project.sound.tempo = 150;
  assert( save_project( path, project, error ) );
  Project replaced;
  assert( read_project( path, replaced, error ) &&
          replaced.sound.tempo == 150 );
  Project empty;
  auto empty_path = dir / "empty.samplerboy";
  assert( save_project( empty_path, empty, error ) );
  Project empty_read;
  assert( read_project( empty_path, empty_read, error ) );
  AudioSoundmaker empty_sound;
  assert( load_project_sound( empty_read, empty_sound, 0, error ) );
  assert( empty_sound.frames() == 0 );
  fs::remove( wav );
  SamplerSoundmaker after_delete;
  assert( load_project_sound( read, after_delete, 0, error ) );
  after_delete.select_chop( 1 );
  assert( after_delete.gain_db() == -5 );
  after_delete.set_gain_db( 0 );
  after_delete.set_attack_ms( 0 );
  after_delete.set_release_ms( 0 );
  after_delete.press();
  after_delete.render( output, 1 );
  assert( output[0] < -0.4f && output[0] > -0.6f );
  AudioSoundmaker switched;
  assert( copy_sound( after_delete, switched, 0, error ) );
  assert( switched.frames() == 4 && switched.sample_rate() == 8000 );
  Project again{ {}, false, switched.state() };
  again.sample_rate = switched.sample_rate();
  again.audio = switched.samples();
  auto again_path = dir / "again.samplerboy";
  assert( save_project( again_path, again, error ) );
  Project again_read;
  assert( read_project( again_path, again_read, error ) &&
          again_read.audio == project.audio );
  auto legacy = dir / "legacy.samplerboy";
  {
    std::ofstream file( legacy );
    file << "SAMPLERBOY 1\n\"missing.wav\"\n0 0 0 0 120 0\n0\n0\n";
  }
  Project old;
  assert( read_project( legacy, old, error ) && !old.embedded );
  old.sample = dir / old.sample;
  assert( !load_project_sound( old, restored, 0, error ) );
  assert( restored.pitch() == 7 && restored.chop_index() == 1 );
  auto temp = path;
  temp += ".tmp";
  {
    std::ofstream file( temp );
    file << "keep";
  }
  assert( !save_project( path, project, error ) );
  Project unchanged;
  assert( read_project( path, unchanged, error ) &&
          unchanged.sound.pitch == 0 );
  fs::remove( temp );
  {
    std::ofstream file( path );
    file << "SAMPLERBOY 99\n";
  }
  assert( !read_project( path, unchanged, error ) );
  assert( unchanged.sound.pitch == 0 );
  assert( valid_project_name( "My Song-1" ) && !valid_project_name( "../x" ) &&
          !valid_project_name( "CON" ) );
  fs::remove_all( dir );
  return 0;
}
