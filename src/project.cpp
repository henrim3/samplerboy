#include "project.h"
#include "sampler_soundmaker.h"
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <random>
#include <sstream>
#include <system_error>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

static bool read_project_file( const std::filesystem::path & path,
                               Project & project, std::string & error );

std::string new_project_name( const std::filesystem::path & directory ) {
  try {
    std::mt19937 generator( std::random_device{}() );
    auto read_words = []( const std::filesystem::path & path ) {
      std::vector<std::string> words;
      std::ifstream file( path );
      std::string word;
      while ( std::getline( file, word ) ) {
        if ( !word.empty() && word.back() == '\r' )
          word.pop_back();
        if ( valid_project_name( word ) &&
             word.find_first_of( " \t" ) == std::string::npos )
          words.push_back( word );
      }
      return words;
    };
    auto adjectives = read_words( "words/adjectives.txt" );
    auto nouns = read_words( "words/nouns.txt" );
    if ( adjectives.empty() || nouns.empty() )
      return {};
    std::uniform_int_distribution<size_t> pick_adjective( 0, adjectives.size() -
                                                               1 );
    std::uniform_int_distribution<size_t> pick_noun( 0, nouns.size() - 1 );
    for ( int attempt = 0; attempt < 100; ++attempt ) {
      std::string name = adjectives[pick_adjective( generator )];
      name += ' ';
      name += nouns[pick_noun( generator )];
      std::error_code error;
      bool exists =
        std::filesystem::exists( directory / ( name + ".samplerboy" ), error );
      if ( error )
        return {};
      if ( !exists && valid_project_name( name ) )
        return name;
    }
  } catch ( const std::exception & ) {
  }
  return {};
}

bool valid_project_name( const std::string & name ) {
  if ( name.empty() || name.size() > 32 || name.back() == ' ' ||
       name.back() == '.' )
    return false;
  for ( unsigned char c : name )
    if ( !( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) ||
            ( c >= '0' && c <= '9' ) || c == ' ' || c == '_' || c == '-' ) )
      return false;
  std::string upper = name;
  for ( char & c : upper )
    if ( c >= 'a' && c <= 'z' )
      c -= 'a' - 'A';
  if ( upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL" )
    return false;
  if ( upper.size() == 4 &&
       ( upper.substr( 0, 3 ) == "COM" || upper.substr( 0, 3 ) == "LPT" ) &&
       upper[3] >= '1' && upper[3] <= '9' )
    return false;
  return true;
}

static void write_single( std::ostream & out, const Project & project ) {
  const auto & s = project.sound;
  out << "SAMPLERBOY 53\n"
      << project.preferences.soundmaker_audition << ' '
      << project.preferences.sequencer_audition << ' '
      << project.preferences.preview_audition << ' '
      << project.preferences.snap_index << ' '
      << project.preferences.follow_playhead << ' '
      << project.preferences.combo_audition << '\n'
      << std::quoted( project.name ) << '\n'
      << project.sampler << ' ' << project.multisampler << ' '
      << project.chromatic << ' ' << s.start << ' ' << s.end << ' ' << s.pitch
      << ' ' << s.tempo << ' ' << s.gated << ' ' << s.sequence_bars << ' '
      << project.track_db << ' ' << project.master_db << ' ' << s.chop_link
      << ' ' << s.polyphonic << ' ' << static_cast<int>( s.stretch_mode ) << ' '
      << static_cast<int>( s.stretch_algorithm ) << ' ' << s.stretch_percent
      << ' ' << s.stretch_beats << ' ' << s.sample_rate_reduction << ' '
      << s.attack_ms << ' ' << s.release_ms << ' ' << s.gain_db << ' ' << s.tone
      << ' ' << static_cast<int>( s.loop_mode ) << ' ' << s.loop_point << ' '
      << s.reverse << ' ' << s.pan << '\n'
      << s.cherry_regions.size() << '\n';
  for ( const auto & region : s.cherry_regions )
    out << region.first << ' ' << region.second << '\n';
  out << s.cherry_output_regions.size() << '\n';
  for ( const auto & region : s.cherry_output_regions )
    out << region.first << ' ' << region.second << '\n';
  out << s.chops.size() << '\n';
  for ( const auto & chop : s.chops )
    out << chop.first << ' ' << chop.second << '\n';
  out << s.chop_generations.size() << '\n';
  for ( const size_t generation : s.chop_generations )
    out << generation << '\n';
  out << s.chop_display_order.size() << '\n';
  for ( const size_t chop : s.chop_display_order )
    out << chop << '\n';
  auto combo_chops = s.combo_chops;
  if ( !s.combo_chops_present && project.sampler ) {
    combo_chops.fill( -1 );
    for ( size_t pad = 0; pad < combo_chops.size() && pad < s.chops.size();
          ++pad )
      combo_chops[pad] =
        static_cast<int>( s.chop_display_order.size() == s.chops.size()
                            ? s.chop_display_order[pad]
                            : pad );
  }
  for ( const int chop : combo_chops )
    out << chop << ' ';
  out << '\n';
  out << s.chop_parameters.size() << '\n';
  for ( const auto & params : s.chop_parameters )
    out << params.pitch << ' ' << params.gated << ' ' << params.polyphonic
        << ' ' << static_cast<int>( params.stretch_mode ) << ' '
        << static_cast<int>( params.stretch_algorithm ) << ' '
        << params.stretch_percent << ' ' << params.stretch_beats << ' '
        << params.attack_ms << ' ' << params.release_ms << ' ' << params.gain_db
        << ' ' << params.tone << ' ' << static_cast<int>( params.loop_mode )
        << ' ' << params.loop_point << ' ' << params.reverse << ' '
        << params.pan << ' ' << params.overrides << '\n';
  size_t count = 0;
  for ( const auto & row : s.events )
    for ( auto length : row )
      count += length != 0;
  out << count << '\n';
  for ( size_t row = 0; row < s.events.size(); ++row )
    for ( size_t col = 0; col < s.events[row].size(); ++col )
      if ( s.events[row][col] )
        out << row << ' ' << col << ' ' << s.events[row][col] << '\n';
  const size_t active = s.sequences.empty() ? 0 : s.active_sequence;
  out << ( s.sequences.empty() ? 1 : s.sequences.size() ) << ' ' << active
      << '\n';
  for ( size_t sequence = 0; sequence < s.sequences.size(); ++sequence ) {
    if ( sequence == active )
      continue;
    size_t sequence_count = 0;
    for ( const auto & row : s.sequences[sequence] )
      for ( auto length : row )
        sequence_count += length != 0;
    out << sequence_count << '\n';
    for ( size_t row = 0; row < s.sequences[sequence].size(); ++row )
      for ( size_t col = 0; col < s.sequences[sequence][row].size(); ++col )
        if ( s.sequences[sequence][row][col] )
          out << row << ' ' << col << ' ' << s.sequences[sequence][row][col]
              << '\n';
  }
  out << "PADS " << project.pads.size() << '\n';
  for ( const auto & pad : project.pads ) {
    std::ostringstream payload( std::ios::binary | std::ios::out );
    write_single( payload, pad );
    const auto data = payload.str();
    out << data.size() << '\n';
    out.write( data.data(), static_cast<std::streamsize>( data.size() ) );
  }
  const auto & audio = project.audio_samples();
  out << "AUDIO " << project.sample_rate << ' ' << audio.size() << '\n';
  static_assert( sizeof( float ) == 4, "Project audio requires 32-bit floats" );
  std::array<char, 64 * 1024> audio_bytes{};
  size_t bytes_used = 0;
  for ( float value : audio ) {
    std::uint32_t bits;
    std::memcpy( &bits, &value, sizeof bits );
    for ( int i = 0; i < 4; ++i )
      audio_bytes[bytes_used++] =
        static_cast<char>( ( bits >> ( i * 8 ) ) & 255 );
    if ( bytes_used == audio_bytes.size() ) {
      out.write( audio_bytes.data(),
                 static_cast<std::streamsize>( bytes_used ) );
      bytes_used = 0;
    }
  }
  if ( bytes_used )
    out.write( audio_bytes.data(), static_cast<std::streamsize>( bytes_used ) );
}

bool save_project( const std::filesystem::path & path, const Project & project,
                   std::string & error ) {
  constexpr size_t max_samples = 1024ULL * 1024 * 1024 / sizeof( float );
  if ( project.preferences.soundmaker_audition < 0 ||
       project.preferences.soundmaker_audition > 2 ||
       project.preferences.sequencer_audition < 0 ||
       project.preferences.sequencer_audition > 2 ||
       project.preferences.preview_audition < 0 ||
       project.preferences.preview_audition > 2 ||
       project.preferences.combo_audition < 0 ||
       project.preferences.combo_audition > 2 ||
       project.preferences.snap_index < 0 ||
       project.preferences.snap_index >= 7 ) {
    error = "Invalid project preferences";
    return false;
  }
  if ( project.multi ) {
    size_t total = 0;
    if ( project.track_gains.empty() || project.track_gains.size() > 64 ||
         ( !project.track_mutes.empty() &&
           project.track_mutes.size() != project.track_gains.size() ) ||
         ( !project.track_solos.empty() &&
           project.track_solos.size() != project.track_gains.size() ) ||
         ( !project.track_effects.empty() &&
           project.track_effects.size() != project.track_gains.size() ) ||
         ( !project.track_effect_enabled.empty() &&
           project.track_effect_enabled.size() !=
             project.track_gains.size() ) ||
         ( !project.track_pre_gain.empty() &&
           project.track_pre_gain.size() != project.track_gains.size() ) ||
         ( !project.track_compressor.empty() &&
           project.track_compressor.size() != project.track_gains.size() ) ||
         ( !project.track_equalizer.empty() &&
           project.track_equalizer.size() != project.track_gains.size() ) ||
         ( !project.track_sidechain.empty() &&
           project.track_sidechain.size() != project.track_gains.size() ) ||
         ( !project.track_drive.empty() &&
           project.track_drive.size() != project.track_gains.size() ) ||
         ( !project.track_clipper.empty() &&
           project.track_clipper.size() != project.track_gains.size() ) ||
         ( !project.track_maximizer.empty() &&
           project.track_maximizer.size() != project.track_gains.size() ) ||
         ( !project.track_reverb.empty() &&
           project.track_reverb.size() != project.track_gains.size() ) ||
         ( !project.track_pans.empty() &&
           project.track_pans.size() != project.track_gains.size() ) ||
         project.soundmakers.size() > 256 ||
         ( !project.soundmakers.empty() &&
           project.selected >= project.soundmakers.size() ) ||
         project.master_db < -60 || project.master_db > 12 ||
         project.master_pan < -100 || project.master_pan > 100 ) {
      error = "Invalid project";
      return false;
    }
    for ( int gain : project.track_gains )
      if ( gain < -60 || gain > 12 ) {
        error = "Invalid track gain";
        return false;
      }
    for ( int pan : project.track_pans )
      if ( pan < -100 || pan > 100 ) {
        error = "Invalid track pan";
        return false;
      }
    for ( const auto & slots : project.track_effects )
      for ( int effect : slots )
        if ( effect < 0 || effect > 8 ) {
          error = "Invalid track effect";
          return false;
        }
    for ( int effect : project.master_effects )
      if ( effect < 0 || effect > 8 ) {
        error = "Invalid master effect";
        return false;
      }
    auto valid_compressor = []( const CompressorSettings & settings ) {
      return settings.threshold_db >= -60 && settings.threshold_db <= 0 &&
             settings.ratio_tenths >= 10 && settings.ratio_tenths <= 200 &&
             settings.attack_ms >= 1 && settings.attack_ms <= 100 &&
             settings.release_ms >= 10 && settings.release_ms <= 1000 &&
             settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
    };
    for ( const auto & slots : project.track_compressor )
      for ( const auto & settings : slots )
        if ( !valid_compressor( settings ) ) {
          error = "Invalid compressor settings";
          return false;
        }
    for ( const auto & settings : project.master_compressor )
      if ( !valid_compressor( settings ) ) {
        error = "Invalid master compressor settings";
        return false;
      }
    auto valid_equalizer = []( const EqualizerSettings & settings ) {
      return settings.low_db >= -12 && settings.low_db <= 12 &&
             settings.mid_db >= -12 && settings.mid_db <= 12 &&
             settings.high_db >= -12 && settings.high_db <= 12 &&
             settings.low_hz >= 20 && settings.low_hz <= 20000 &&
             settings.mid_hz >= 20 && settings.mid_hz <= 20000 &&
             settings.high_hz >= 20 && settings.high_hz <= 20000 &&
             settings.low_type >= EqBandType::Peak &&
             settings.low_type <= EqBandType::Pass &&
             ( settings.mid_type == EqBandType::Peak ||
               settings.mid_type == EqBandType::Pass ) &&
             settings.high_type >= EqBandType::Peak &&
             settings.high_type <= EqBandType::Pass;
    };
    for ( const auto & slots : project.track_equalizer )
      for ( const auto & settings : slots )
        if ( !valid_equalizer( settings ) ) {
          error = "Invalid equalizer settings";
          return false;
        }
    for ( const auto & settings : project.master_equalizer )
      if ( !valid_equalizer( settings ) ) {
        error = "Invalid master equalizer settings";
        return false;
      }
    auto valid_sidechain = [&]( const SidechainSettings & settings ) {
      return settings.source_track < project.track_gains.size() &&
             settings.threshold_db >= -60 && settings.threshold_db <= 0 &&
             settings.ratio_tenths >= 10 && settings.ratio_tenths <= 200 &&
             settings.attack_ms >= 1 && settings.attack_ms <= 100 &&
             settings.release_ms >= 10 && settings.release_ms <= 1000;
    };
    for ( const auto & slots : project.track_sidechain )
      for ( const auto & settings : slots )
        if ( !valid_sidechain( settings ) ) {
          error = "Invalid sidechain settings";
          return false;
        }
    for ( const auto & settings : project.master_sidechain )
      if ( !valid_sidechain( settings ) ) {
        error = "Invalid master sidechain settings";
        return false;
      }
    auto valid_drive = []( const DriveSettings & settings ) {
      return settings.drive >= 0 && settings.drive <= 100 &&
             settings.mix >= 0 && settings.mix <= 100 &&
             settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
    };
    for ( const auto & slots : project.track_drive )
      for ( const auto & settings : slots )
        if ( !valid_drive( settings ) ) {
          error = "Invalid drive settings";
          return false;
        }
    for ( const auto & settings : project.master_drive )
      if ( !valid_drive( settings ) ) {
        error = "Invalid master drive settings";
        return false;
      }
    auto valid_clipper = []( const ClipperSettings & settings ) {
      return settings.ceiling_db >= -24 && settings.ceiling_db <= 0 &&
             settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
    };
    for ( const auto & slots : project.track_clipper )
      for ( const auto & settings : slots )
        if ( !valid_clipper( settings ) ) {
          error = "Invalid clipper settings";
          return false;
        }
    for ( const auto & settings : project.master_clipper )
      if ( !valid_clipper( settings ) ) {
        error = "Invalid master clipper settings";
        return false;
      }
    auto valid_maximizer = []( const MaximizerSettings & settings ) {
      return settings.threshold_db >= -40 && settings.threshold_db <= 0 &&
             settings.ceiling_db >= -20 && settings.ceiling_db <= 0 &&
             settings.release_ms >= 10 && settings.release_ms <= 10000 &&
             settings.makeup_gain_db >= 0 && settings.makeup_gain_db <= 24;
    };
    for ( const auto & slots : project.track_maximizer )
      for ( const auto & settings : slots )
        if ( !valid_maximizer( settings ) ) {
          error = "Invalid maximizer settings";
          return false;
        }
    for ( const auto & settings : project.master_maximizer )
      if ( !valid_maximizer( settings ) ) {
        error = "Invalid master maximizer settings";
        return false;
      }
    auto valid_reverb = []( const ReverbSettings & settings ) {
      return settings.mix >= 0 && settings.mix <= 100 && settings.decay >= 0 &&
             settings.decay <= 100 && settings.size >= 0 &&
             settings.size <= 100 && settings.tone >= 0 && settings.tone <= 100;
    };
    for ( const auto & slots : project.track_reverb )
      for ( const auto & settings : slots )
        if ( !valid_reverb( settings ) ) {
          error = "Invalid reverb settings";
          return false;
        }
    for ( const auto & settings : project.master_reverb )
      if ( !valid_reverb( settings ) ) {
        error = "Invalid master reverb settings";
        return false;
      }
    for ( const auto & slots : project.track_pre_gain )
      for ( int db : slots )
        if ( db < -24 || db > 24 ) {
          error = "Invalid effect pre-gain";
          return false;
        }
    for ( int db : project.master_pre_gain )
      if ( db < -24 || db > 24 ) {
        error = "Invalid master effect pre-gain";
        return false;
      }
    for ( const auto & maker : project.soundmakers ) {
      if ( maker.route >= project.track_gains.size() || maker.group > 65535 ||
           ( !maker.sampler && maker.group ) ||
           ( maker.multisampler && maker.sampler ) ||
           ( maker.multisampler &&
             ( maker.chromatic
                 ? !maker.pads.empty()
                 : ( maker.pads.empty() || maker.pads.size() > 64 ) ) ) ||
           ( maker.chromatic && !maker.multisampler ) ||
           ( !maker.multisampler && !maker.pads.empty() ) ||
           maker.audio_samples().size() > max_samples - total ) {
        error = "Invalid soundmaker";
        return false;
      }
      total += maker.audio_samples().size();
      for ( const auto & pad : maker.pads ) {
        if ( pad.sampler || pad.multisampler ||
             pad.audio_samples().size() > max_samples - total ) {
          error = "Invalid multisampler pad";
          return false;
        }
        total += pad.audio_samples().size();
      }
    }
  }
  const auto & audio = project.audio_samples();
  if ( audio.size() > max_samples || audio.size() % 2 ||
       project.sample_rate < 1 || project.sample_rate > 384000 ||
       project.track_db < -60 || project.track_db > 12 ||
       project.master_db < -60 || project.master_db > 12 ) {
    error = "Invalid audio or audio exceeds 1 GiB";
    return false;
  }
  for ( float sample : audio )
    if ( !std::isfinite( sample ) ) {
      error = "Audio contains non-finite samples";
      return false;
    }
  std::error_code ec;
  std::filesystem::create_directories( path.parent_path(), ec );
  if ( ec ) {
    error = "Cannot create projects directory: " + ec.message();
    return false;
  }
  auto temp = path;
  temp += ".tmp";
  if ( std::filesystem::exists( temp, ec ) || ec ) {
    error = "Temporary project file exists or is inaccessible";
    return false;
  }
  std::ofstream out( temp, std::ios::binary | std::ios::trunc );
  if ( !out ) {
    error = "Cannot write project";
    return false;
  }
  if ( project.multi ) {
    out << "SAMPLERBOY 53\n"
        << project.preferences.soundmaker_audition << ' '
        << project.preferences.sequencer_audition << ' '
        << project.preferences.preview_audition << ' '
        << project.preferences.snap_index << ' '
        << project.preferences.follow_playhead << ' '
        << project.preferences.combo_audition << '\n'
        << project.soundmakers.size() << ' ' << project.track_gains.size()
        << ' ' << project.selected << ' ' << project.master_db << '\n';
    for ( int gain : project.track_gains )
      out << gain << ' ';
    out << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track )
      out << ( !project.track_mutes.empty() && project.track_mutes[track] )
          << ' ';
    out << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track )
      out << ( !project.track_solos.empty() && project.track_solos[track] )
          << ' ';
    out << '\n' << project.master_muted << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( int effect : project.track_effects.empty()
                           ? std::array<int, 4>{}
                           : project.track_effects[track] )
        out << effect << ' ';
      out << '\n';
    }
    for ( int effect : project.master_effects )
      out << effect << ' ';
    out << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( bool enabled : project.track_effect_enabled.empty()
                             ? std::array<bool, 4>{ true, true, true, true }
                             : project.track_effect_enabled[track] )
        out << enabled << ' ';
      out << '\n';
    }
    for ( bool enabled : project.master_effect_enabled )
      out << enabled << ' ';
    out << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( int db : project.track_pre_gain.empty()
                       ? std::array<int, 4>{}
                       : project.track_pre_gain[track] )
        out << db << ' ';
      out << '\n';
    }
    for ( int db : project.master_pre_gain )
      out << db << ' ';
    out << '\n';
    auto write_compressor = [&]( const CompressorSettings & settings ) {
      out << settings.threshold_db << ' ' << settings.ratio_tenths << ' '
          << settings.attack_ms << ' ' << settings.release_ms << ' '
          << settings.post_gain_db << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_compressor( project.track_compressor.empty()
                            ? CompressorSettings{}
                            : project.track_compressor[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_compressor )
      write_compressor( settings );
    out << '\n';
    auto write_equalizer = [&]( const EqualizerSettings & settings ) {
      out << settings.low_db << ' ' << settings.mid_db << ' '
          << settings.high_db << ' ' << settings.low_hz << ' '
          << settings.mid_hz << ' ' << settings.high_hz << ' '
          << static_cast<int>( settings.low_type ) << ' '
          << static_cast<int>( settings.mid_type ) << ' '
          << static_cast<int>( settings.high_type ) << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_equalizer( project.track_equalizer.empty()
                           ? EqualizerSettings{}
                           : project.track_equalizer[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_equalizer )
      write_equalizer( settings );
    out << '\n';
    auto write_sidechain = [&]( const SidechainSettings & settings ) {
      out << settings.source_track << ' ' << settings.threshold_db << ' '
          << settings.ratio_tenths << ' ' << settings.attack_ms << ' '
          << settings.release_ms << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_sidechain( project.track_sidechain.empty()
                           ? SidechainSettings{}
                           : project.track_sidechain[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_sidechain )
      write_sidechain( settings );
    out << '\n';
    auto write_drive = [&]( const DriveSettings & settings ) {
      out << settings.drive << ' ' << settings.mix << ' '
          << settings.post_gain_db << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_drive( project.track_drive.empty()
                       ? DriveSettings{}
                       : project.track_drive[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_drive )
      write_drive( settings );
    out << '\n';
    auto write_clipper = [&]( const ClipperSettings & settings ) {
      out << settings.ceiling_db << ' ' << settings.post_gain_db << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_clipper( project.track_clipper.empty()
                         ? ClipperSettings{}
                         : project.track_clipper[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_clipper )
      write_clipper( settings );
    out << '\n';
    auto write_maximizer = [&]( const MaximizerSettings & settings ) {
      out << settings.threshold_db << ' ' << settings.ceiling_db << ' '
          << settings.release_ms << ' ' << settings.soft_knee << ' '
          << settings.makeup_gain_db << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_maximizer( project.track_maximizer.empty()
                           ? MaximizerSettings{}
                           : project.track_maximizer[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_maximizer )
      write_maximizer( settings );
    out << '\n';
    auto write_reverb = [&]( const ReverbSettings & settings ) {
      out << settings.mix << ' ' << settings.decay << ' ' << settings.size
          << ' ' << settings.tone << ' ';
    };
    for ( size_t track = 0; track < project.track_gains.size(); ++track ) {
      for ( size_t slot = 0; slot < 4; ++slot )
        write_reverb( project.track_reverb.empty()
                        ? ReverbSettings{}
                        : project.track_reverb[track][slot] );
      out << '\n';
    }
    for ( const auto & settings : project.master_reverb )
      write_reverb( settings );
    out << '\n';
    for ( size_t track = 0; track < project.track_gains.size(); ++track )
      out << ( track < project.track_pans.size() ? project.track_pans[track]
                                                 : 0 )
          << ' ';
    out << project.master_pan << '\n';
    for ( const auto & maker : project.soundmakers ) {
      std::ostringstream payload( std::ios::binary | std::ios::out );
      write_single( payload, maker );
      const auto data = payload.str();
      out << maker.route << ' ' << std::quoted( maker.name ) << ' '
          << std::quoted( maker.filename ) << ' ' << maker.group << ' '
          << data.size() << '\n';
      out.write( data.data(), static_cast<std::streamsize>( data.size() ) );
    }
  } else
    write_single( out, project );
  out.flush();
  bool ok = out.good();
  out.close();
  ok = ok && !out.fail();
  auto backup = path;
  backup += ".bak";
  if ( ok ) {
    ec.clear();
    if ( std::filesystem::exists( path, ec ) && !ec ) {
#ifdef _WIN32
      if ( !MoveFileExW( path.c_str(), backup.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) )
        ec = std::error_code( static_cast<int>( GetLastError() ),
                              std::system_category() );
#else
      std::filesystem::rename( path, backup, ec );
#endif
      ok = !ec;
    } else if ( ec )
      ok = false;
  }
  if ( ok ) {
#ifdef _WIN32
    ok = MoveFileExW( temp.c_str(), path.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) != 0;
    if ( !ok )
      ec = std::error_code( static_cast<int>( GetLastError() ),
                            std::system_category() );
#else
    std::filesystem::rename( temp, path, ec );
    ok = !ec;
#endif
    if ( !ok && std::filesystem::exists( backup ) ) {
      std::error_code restore_error;
      std::filesystem::rename( backup, path, restore_error );
    }
  }
  if ( !ok ) {
    std::error_code ignored;
    std::filesystem::remove( temp, ignored );
    error =
      "Cannot save project" + ( ec ? ": " + ec.message() : std::string{} );
    return false;
  }
  error.clear();
  return true;
}

static bool read_stream( std::istream & in, std::uintmax_t bytes,
                         Project & project, std::string & error ) {
  std::string magic, sample;
  int version, sampler, gated, chop_link = 0, polyphonic = 1;
  size_t count;
  Project candidate;
  auto fail = [&] {
    error = "Invalid or unsupported project";
    return false;
  };
  if ( !( in >> magic >> version ) || magic != "SAMPLERBOY" )
    return fail();
  if ( version > 53 ) {
    error = "Project was saved by a newer version";
    return false;
  }
  in >> std::ws;
  if ( version >= 43 ) {
    int follow_playhead;
    if ( !( in >> candidate.preferences.soundmaker_audition >>
            candidate.preferences.sequencer_audition >>
            candidate.preferences.preview_audition >>
            candidate.preferences.snap_index >> follow_playhead ) ||
         candidate.preferences.soundmaker_audition < 0 ||
         candidate.preferences.soundmaker_audition > 2 ||
         candidate.preferences.sequencer_audition < 0 ||
         candidate.preferences.sequencer_audition > 2 ||
         candidate.preferences.preview_audition < 0 ||
         candidate.preferences.preview_audition > 2 ||
         candidate.preferences.snap_index < 0 ||
         candidate.preferences.snap_index >= 7 ||
         ( follow_playhead != 0 && follow_playhead != 1 ) )
      return fail();
    candidate.preferences.follow_playhead = follow_playhead != 0;
    if ( version >= 52 ) {
      if ( !( in >> candidate.preferences.combo_audition ) ||
           candidate.preferences.combo_audition < 0 ||
           candidate.preferences.combo_audition > 2 )
        return fail();
    } else
      candidate.preferences.combo_audition =
        candidate.preferences.soundmaker_audition;
    in >> std::ws;
  }
  const bool multi_v34 = version >= 34 && in.peek() >= '0' && in.peek() <= '9';
  if ( version == 5 || version == 6 || version == 7 || version == 8 ||
       version == 13 || version == 20 || version == 21 || version == 22 ||
       version == 23 || version == 24 || version == 25 || version == 29 ||
       version == 30 || version == 31 || version == 32 || version == 33 ||
       multi_v34 ) {
    size_t makers, buses;
    candidate.multi = true;
    if ( !( in >> makers >> buses >> candidate.selected >>
            candidate.master_db ) ||
         makers > 256 || buses == 0 || buses > 64 ||
         ( makers && candidate.selected >= makers ) ||
         candidate.master_db < -60 || candidate.master_db > 12 )
      return fail();
    candidate.track_gains.resize( buses );
    for ( auto & gain : candidate.track_gains )
      if ( !( in >> gain ) || gain < -60 || gain > 12 )
        return fail();
    if ( version >= 31 ) {
      candidate.track_mutes.resize( buses );
      candidate.track_solos.resize( buses );
      int value;
      for ( auto && muted : candidate.track_mutes ) {
        if ( !( in >> value ) || ( value != 0 && value != 1 ) )
          return fail();
        muted = value != 0;
      }
      for ( auto && solo : candidate.track_solos ) {
        if ( !( in >> value ) || ( value != 0 && value != 1 ) )
          return fail();
        solo = value != 0;
      }
      if ( !( in >> value ) || ( value != 0 && value != 1 ) )
        return fail();
      candidate.master_muted = value != 0;
    }
    candidate.track_effects.resize( buses );
    if ( version >= 20 ) {
      for ( auto & slots : candidate.track_effects )
        for ( auto & effect : slots )
          if ( !( in >> effect ) || effect < 0 ||
               effect > ( version >= 40   ? 8
                          : version >= 38 ? 7
                          : version >= 35 ? 6
                          : version >= 32 ? 5
                          : version >= 29 ? 4
                          : version >= 23 ? 3
                                          : 2 ) )
            return fail();
      for ( auto & effect : candidate.master_effects )
        if ( !( in >> effect ) || effect < 0 ||
             effect > ( version >= 40   ? 8
                        : version >= 38 ? 7
                        : version >= 35 ? 6
                        : version >= 32 ? 5
                        : version >= 29 ? 4
                        : version >= 23 ? 3
                                        : 2 ) )
          return fail();
      if ( version >= 34 ) {
        candidate.track_effect_enabled.resize( buses );
        int enabled;
        for ( auto & slots : candidate.track_effect_enabled )
          for ( auto && slot : slots ) {
            if ( !( in >> enabled ) || ( enabled != 0 && enabled != 1 ) )
              return fail();
            slot = enabled != 0;
          }
        for ( auto && slot : candidate.master_effect_enabled ) {
          if ( !( in >> enabled ) || ( enabled != 0 && enabled != 1 ) )
            return fail();
          slot = enabled != 0;
        }
      }
      if ( version >= 21 ) {
        candidate.track_pre_gain.resize( buses );
        for ( auto & slots : candidate.track_pre_gain )
          for ( auto & db : slots )
            if ( !( in >> db ) || db < -24 || db > 24 )
              return fail();
        for ( auto & db : candidate.master_pre_gain )
          if ( !( in >> db ) || db < -24 || db > 24 )
            return fail();
      }
      if ( version >= 22 ) {
        candidate.track_compressor.resize( buses );
        auto read_compressor = [&]( CompressorSettings & settings ) {
          return in >> settings.threshold_db >> settings.ratio_tenths >>
                   settings.attack_ms >> settings.release_ms >>
                   settings.post_gain_db &&
                 settings.threshold_db >= -60 && settings.threshold_db <= 0 &&
                 settings.ratio_tenths >= 10 && settings.ratio_tenths <= 200 &&
                 settings.attack_ms >= 1 && settings.attack_ms <= 100 &&
                 settings.release_ms >= 10 && settings.release_ms <= 1000 &&
                 settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
        };
        for ( auto & slots : candidate.track_compressor )
          for ( auto & settings : slots )
            if ( !read_compressor( settings ) )
              return fail();
        for ( auto & settings : candidate.master_compressor )
          if ( !read_compressor( settings ) )
            return fail();
      }
      if ( version >= 23 ) {
        candidate.track_equalizer.resize( buses );
        auto read_equalizer = [&]( EqualizerSettings & settings ) {
          if ( !( in >> settings.low_db >> settings.mid_db >>
                  settings.high_db ) ||
               settings.low_db < -12 || settings.low_db > 12 ||
               settings.mid_db < -12 || settings.mid_db > 12 ||
               settings.high_db < -12 || settings.high_db > 12 )
            return false;
          if ( version >= 24 &&
               ( !( in >> settings.low_hz >> settings.mid_hz >>
                    settings.high_hz ) ||
                 settings.low_hz < 20 || settings.low_hz > 20000 ||
                 settings.mid_hz < 20 || settings.mid_hz > 20000 ||
                 settings.high_hz < 20 || settings.high_hz > 20000 ) )
            return false;
          if ( version >= 37 ) {
            int low_type, mid_type, high_type;
            if ( !( in >> low_type >> mid_type >> high_type ) || low_type < 0 ||
                 low_type > 2 || mid_type < 0 || mid_type > 2 ||
                 mid_type == 1 || high_type < 0 || high_type > 2 )
              return false;
            settings.low_type = static_cast<EqBandType>( low_type );
            settings.mid_type = static_cast<EqBandType>( mid_type );
            settings.high_type = static_cast<EqBandType>( high_type );
          } else if ( version >= 36 ) {
            int low_type, high_type;
            if ( !( in >> low_type >> high_type ) || low_type < 0 ||
                 low_type > 2 || high_type < 0 || high_type > 2 )
              return false;
            settings.low_type = static_cast<EqBandType>( low_type );
            settings.mid_type = EqBandType::Peak;
            settings.high_type = static_cast<EqBandType>( high_type );
          } else {
            settings.low_type = EqBandType::Peak;
            settings.mid_type = EqBandType::Peak;
            settings.high_type = EqBandType::Peak;
          }
          return true;
        };
        for ( auto & slots : candidate.track_equalizer )
          for ( auto & settings : slots )
            if ( !read_equalizer( settings ) )
              return fail();
        for ( auto & settings : candidate.master_equalizer )
          if ( !read_equalizer( settings ) )
            return fail();
      }
      if ( version >= 29 ) {
        candidate.track_sidechain.resize( buses );
        auto read_sidechain = [&]( SidechainSettings & settings ) {
          if ( !( in >> settings.source_track >> settings.threshold_db ) ||
               settings.source_track >= buses || settings.threshold_db < -60 ||
               settings.threshold_db > 0 )
            return false;
          if ( version >= 30 && !( in >> settings.ratio_tenths ) )
            return false;
          return in >> settings.attack_ms >> settings.release_ms &&
                 settings.ratio_tenths >= 10 && settings.ratio_tenths <= 200 &&
                 settings.attack_ms >= 1 && settings.attack_ms <= 100 &&
                 settings.release_ms >= 10 && settings.release_ms <= 1000;
        };
        for ( auto & slots : candidate.track_sidechain )
          for ( auto & settings : slots )
            if ( !read_sidechain( settings ) )
              return fail();
        for ( auto & settings : candidate.master_sidechain )
          if ( !read_sidechain( settings ) )
            return fail();
      }
      if ( version >= 32 ) {
        candidate.track_drive.resize( buses );
        auto read_drive = [&]( DriveSettings & settings ) {
          return in >> settings.drive >> settings.mix >>
                   settings.post_gain_db &&
                 settings.drive >= 0 && settings.drive <= 100 &&
                 settings.mix >= 0 && settings.mix <= 100 &&
                 settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
        };
        for ( auto & slots : candidate.track_drive )
          for ( auto & settings : slots )
            if ( !read_drive( settings ) )
              return fail();
        for ( auto & settings : candidate.master_drive )
          if ( !read_drive( settings ) )
            return fail();
      }
      if ( version >= 35 ) {
        candidate.track_clipper.resize( buses );
        auto read_clipper = [&]( ClipperSettings & settings ) {
          return in >> settings.ceiling_db >> settings.post_gain_db &&
                 settings.ceiling_db >= -24 && settings.ceiling_db <= 0 &&
                 settings.post_gain_db >= -24 && settings.post_gain_db <= 24;
        };
        for ( auto & slots : candidate.track_clipper )
          for ( auto & settings : slots )
            if ( !read_clipper( settings ) )
              return fail();
        for ( auto & settings : candidate.master_clipper )
          if ( !read_clipper( settings ) )
            return fail();
      }
      if ( version >= 38 ) {
        candidate.track_maximizer.resize( buses );
        auto read_maximizer = [&]( MaximizerSettings & settings ) {
          int soft_knee;
          if ( !( in >> settings.threshold_db >> settings.ceiling_db >>
                  settings.release_ms >> soft_knee ) ||
               settings.threshold_db < -40 || settings.threshold_db > 0 ||
               settings.ceiling_db < -20 || settings.ceiling_db > 0 ||
               settings.release_ms < 10 || settings.release_ms > 10000 ||
               ( soft_knee != 0 && soft_knee != 1 ) )
            return false;
          settings.soft_knee = soft_knee != 0;
          if ( version >= 39 &&
               ( !( in >> settings.makeup_gain_db ) ||
                 settings.makeup_gain_db < 0 || settings.makeup_gain_db > 24 ) )
            return false;
          return true;
        };
        for ( auto & slots : candidate.track_maximizer )
          for ( auto & settings : slots )
            if ( !read_maximizer( settings ) )
              return fail();
        for ( auto & settings : candidate.master_maximizer )
          if ( !read_maximizer( settings ) )
            return fail();
      }
      if ( version >= 40 ) {
        candidate.track_reverb.resize( buses );
        auto read_reverb = [&]( ReverbSettings & settings ) {
          if ( !( in >> settings.mix >> settings.decay ) || settings.mix < 0 ||
               settings.mix > 100 || settings.decay < 0 ||
               settings.decay > 100 )
            return false;
          if ( version >= 41 && ( !( in >> settings.size >> settings.tone ) ||
                                  settings.size < 0 || settings.size > 100 ||
                                  settings.tone < 0 || settings.tone > 100 ) )
            return false;
          return true;
        };
        for ( auto & slots : candidate.track_reverb )
          for ( auto & settings : slots )
            if ( !read_reverb( settings ) )
              return fail();
        for ( auto & settings : candidate.master_reverb )
          if ( !read_reverb( settings ) )
            return fail();
      }
    }
    if ( version >= 45 ) {
      candidate.track_pans.resize( buses );
      for ( auto & pan : candidate.track_pans )
        if ( !( in >> pan ) || pan < -100 || pan > 100 )
          return fail();
      if ( !( in >> candidate.master_pan ) || candidate.master_pan < -100 ||
           candidate.master_pan > 100 )
        return fail();
    }
    for ( size_t i = 0; i < makers; ++i ) {
      size_t route, length, group = 0;
      std::string name, filename;
      if ( !( in >> route ) ||
           ( version >= 6 && !( in >> std::quoted( name ) ) ) ||
           ( version >= 7 && !( in >> std::quoted( filename ) ) ) ||
           ( version >= 8 && !( in >> group ) ) || group > 65535 ||
           !( in >> length ) || name.size() > 32768 || route >= buses ||
           filename.size() > 32768 || length > bytes || in.get() != '\n' )
        return fail();
      std::string data( length, '\0' );
      if ( !in.read( data.data(), static_cast<std::streamsize>( length ) ) )
        return fail();
      std::istringstream nested( data, std::ios::binary | std::ios::in );
      Project maker;
      if ( !read_stream( nested, length, maker, error ) || maker.multi )
        return fail();
      maker.route = route;
      maker.group = group;
      if ( !maker.sampler && maker.group )
        return fail();
      size_t instance = 1;
      for ( const auto & prior : candidate.soundmakers )
        if ( prior.sampler == maker.sampler &&
             prior.multisampler == maker.multisampler &&
             prior.chromatic == maker.chromatic )
          ++instance;
      maker.name = name.empty()
                     ? std::string( maker.chromatic      ? "Chromatic "
                                    : maker.multisampler ? "Multisampler "
                                    : maker.sampler      ? "Sampler "
                                                         : "Audio " ) +
                         std::to_string( instance )
                     : std::move( name );
      maker.filename = std::move( filename );
      candidate.soundmakers.push_back( std::move( maker ) );
    }
    in >> std::ws;
    if ( in.peek() != std::char_traits<char>::eof() )
      return fail();
    project = std::move( candidate );
    error.clear();
    return true;
  }
  if ( ( version != 1 && version != 2 && version != 3 && version != 4 &&
         version != 8 && version != 9 && version != 10 && version != 11 &&
         version != 12 && version != 14 && version != 15 && version != 16 &&
         version != 17 && version != 18 && version != 19 && version != 26 &&
         version != 27 && version != 28 && version != 34 && version != 35 &&
         version != 36 && version != 42 && version != 43 && version != 44 &&
         version != 45 && version != 46 && version != 47 && version != 48 &&
         version != 49 && version != 50 && version != 51 && version != 52 &&
         version != 53 ) ||
       !( in >> std::quoted( sample ) ) || sample.size() > 32768 ||
       !( in >> sampler ) ||
       ( version >= 12 && !( in >> candidate.multisampler ) ) ||
       ( version >= 28 && !( in >> candidate.chromatic ) ) ||
       !( in >> candidate.sound.start >> candidate.sound.end >>
          candidate.sound.pitch >> candidate.sound.tempo >> gated ) ||
       ( sampler != 0 && sampler != 1 ) ||
       ( candidate.multisampler && sampler ) ||
       ( candidate.chromatic && !candidate.multisampler ) ||
       ( gated != 0 && gated != 1 ) )
    return fail();
  if ( version >= 3 && !( in >> candidate.sound.sequence_bars ) )
    return fail();
  if ( version >= 4 && !( in >> candidate.track_db >> candidate.master_db ) )
    return fail();
  if ( version >= 8 &&
       ( !( in >> chop_link ) || ( chop_link != 0 && chop_link != 1 ) ) )
    return fail();
  if ( version >= 16 &&
       ( !( in >> polyphonic ) || ( polyphonic != 0 && polyphonic != 1 ) ) )
    return fail();
  int stretch_mode = 0;
  int stretch_algorithm = 0;
  if ( version >= 17 &&
       ( !( in >> stretch_mode ) || stretch_mode < 0 ||
         stretch_mode > ( version >= 19 ? 2 : 6 ) ||
         ( version >= 18 &&
           ( !( in >> stretch_algorithm ) || stretch_algorithm < 0 ||
             stretch_algorithm > 2 ) ) ||
         !( in >> candidate.sound.stretch_percent ) ||
         candidate.sound.stretch_percent < 25 ||
         candidate.sound.stretch_percent > 400 ||
         ( version >= 19 && ( !( in >> candidate.sound.stretch_beats ) ||
                              candidate.sound.stretch_beats < 1 ||
                              candidate.sound.stretch_beats > 16 ) ) ||
         ( version >= 26 &&
           !( in >> candidate.sound.sample_rate_reduction ) ) ||
         ( version >= 27 && ( !( in >> candidate.sound.attack_ms >>
                                 candidate.sound.release_ms ) ||
                              candidate.sound.attack_ms < 0 ||
                              candidate.sound.attack_ms > 5000 ||
                              candidate.sound.release_ms < 0 ||
                              candidate.sound.release_ms > 5000 ) ) ) )
    return fail();
  if ( version >= 33 &&
       ( !( in >> candidate.sound.gain_db ) || candidate.sound.gain_db < -60 ||
         candidate.sound.gain_db > 12 ) )
    return fail();
  if ( version >= 36 &&
       ( !( in >> candidate.sound.tone ) || candidate.sound.tone < -100 ||
         candidate.sound.tone > 100 ) )
    return fail();
  if ( version >= 42 ) {
    int mode;
    if ( !( in >> mode >> candidate.sound.loop_point ) || mode < 0 || mode > 2 )
      return fail();
    candidate.sound.loop_mode = static_cast<LoopMode>( mode );
  } else
    candidate.sound.loop_point = candidate.sound.start;
  if ( version >= 44 ) {
    int reverse;
    if ( !( in >> reverse ) || ( reverse != 0 && reverse != 1 ) )
      return fail();
    candidate.sound.reverse = reverse != 0;
  }
  if ( version >= 45 &&
       ( !( in >> candidate.sound.pan ) || candidate.sound.pan < -100 ||
         candidate.sound.pan > 100 ) )
    return fail();
  if ( version >= 19 ) {
    candidate.sound.stretch_mode = static_cast<StretchMode>( stretch_mode );
  } else {
    candidate.sound.stretch_mode = stretch_mode == 0   ? StretchMode::Off
                                   : stretch_mode == 1 ? StretchMode::Percent
                                                       : StretchMode::Beats;
    constexpr int legacy_beats[] = { 1, 1, 1, 2, 4, 8, 16 };
    candidate.sound.stretch_beats = legacy_beats[stretch_mode];
  }
  candidate.sound.stretch_algorithm =
    static_cast<StretchAlgorithm>( stretch_algorithm );
  const int rate = candidate.sound.sample_rate_reduction;
  if ( rate != 0 && rate != 24000 && rate != 12000 && rate != 8000 &&
       rate != 6000 && rate != 4000 && rate != 2000 )
    return fail();
  candidate.sound.chop_link = version >= 8 ? chop_link != 0 : true;
  if ( version == 9 ) {
    if ( !( in >> count ) || count > 1024 )
      return fail();
    for ( size_t i = 0; i < count; ++i ) {
      size_t parent_start, parent_end;
      size_t regions;
      if ( !( in >> parent_start >> parent_end >> regions ) || regions > 4096 )
        return fail();
      for ( size_t region_index = 0; region_index < regions; ++region_index ) {
        SampleRegion region;
        if ( !( in >> region.first >> region.second ) )
          return fail();
        if ( i == 0 )
          candidate.sound.cherry_regions.push_back( region );
      }
    }
  } else if ( version >= 10 ) {
    if ( !( in >> count ) || count > 4096 )
      return fail();
    candidate.sound.cherry_regions.resize( count );
    for ( auto & region : candidate.sound.cherry_regions )
      if ( !( in >> region.first >> region.second ) )
        return fail();
  }
  if ( version >= 51 ) {
    if ( !( in >> count ) || count > 4096 )
      return fail();
    candidate.sound.cherry_output_regions.resize( count );
    for ( auto & region : candidate.sound.cherry_output_regions )
      if ( !( in >> region.first >> region.second ) ||
           region.first >= region.second )
        return fail();
  }
  if ( candidate.track_db < -60 || candidate.track_db > 12 ||
       candidate.master_db < -60 || candidate.master_db > 12 )
    return fail();
  if ( candidate.sound.sequence_bars < 1 ||
       candidate.sound.sequence_bars > 128 || !( in >> count ) ||
       count > max_sampler_chops )
    return fail();
  candidate.sampler = sampler != 0;
  candidate.sound.gated = gated != 0;
  if ( version < 16 )
    polyphonic = candidate.sampler ? 0 : 1;
  candidate.sound.polyphonic = polyphonic != 0;
  candidate.sample = std::filesystem::u8path( sample );
  candidate.name = sample;
  if ( !candidate.sampler && count )
    return fail();
  for ( size_t i = 0; i < count; ++i ) {
    size_t a, b;
    if ( !( in >> a >> b ) )
      return fail();
    candidate.sound.chops.emplace_back( a, b );
  }
  if ( version >= 46 ) {
    if ( !( in >> count ) || count != candidate.sound.chops.size() )
      return fail();
    candidate.sound.chop_generations.resize( count );
    for ( size_t & generation : candidate.sound.chop_generations )
      if ( !( in >> generation ) || !generation || generation > 1000000 )
        return fail();
  } else
    candidate.sound.chop_generations.assign( candidate.sound.chops.size(), 1 );
  if ( version >= 47 ) {
    if ( !( in >> count ) || count != candidate.sound.chops.size() )
      return fail();
    candidate.sound.chop_display_order.resize( count );
    std::vector<bool> display_seen( count, false );
    for ( size_t & chop : candidate.sound.chop_display_order ) {
      if ( !( in >> chop ) || chop >= count || display_seen[chop] )
        return fail();
      display_seen[chop] = true;
    }
  } else {
    candidate.sound.chop_display_order.resize( candidate.sound.chops.size() );
    std::iota( candidate.sound.chop_display_order.begin(),
               candidate.sound.chop_display_order.end(), 0 );
  }
  if ( version >= 49 ) {
    candidate.sound.combo_chops_present = true;
    const size_t stored_pads =
      version >= 50 ? sampler_combo_mapping_count : sampler_combo_pad_count;
    for ( size_t address = 0; address < stored_pads; ++address ) {
      int & chop = candidate.sound.combo_chops[address];
      if ( !( in >> chop ) || chop < -1 ||
           ( chop >= 0 &&
             static_cast<size_t>( chop ) >= candidate.sound.chops.size() ) ||
           ( !candidate.sampler && chop != -1 ) )
        return fail();
    }
    if ( version < 50 && candidate.sampler )
      for ( size_t address = sampler_combo_pad_count;
            address < candidate.sound.combo_chops.size() &&
            address < candidate.sound.chops.size();
            ++address )
        candidate.sound.combo_chops[address] = static_cast<int>( address );
    if ( version < 53 && candidate.sampler ) {
      // Older projects used physical chop indices for the default pad map.
      // Preserve custom maps and bring the default map into display order.
      bool default_map = true;
      for ( size_t pad = 0; pad < candidate.sound.combo_chops.size(); ++pad ) {
        const int expected =
          pad < candidate.sound.chops.size() ? static_cast<int>( pad ) : -1;
        default_map &= candidate.sound.combo_chops[pad] == expected;
      }
      if ( default_map )
        for ( size_t pad = 0; pad < candidate.sound.chops.size() &&
                              pad < candidate.sound.combo_chops.size();
              ++pad )
          candidate.sound.combo_chops[pad] =
            static_cast<int>( candidate.sound.chop_display_order[pad] );
    }
  }
  if ( version >= 15 ) {
    if ( !( in >> count ) || count != candidate.sound.chops.size() )
      return fail();
    candidate.sound.chop_parameters.resize( count );
    for ( size_t chop_index = 0;
          chop_index < candidate.sound.chop_parameters.size(); ++chop_index ) {
      auto & params = candidate.sound.chop_parameters[chop_index];
      int gated, polyphonic = candidate.sampler ? 0 : 1, stretch_mode = 0,
                 stretch_algorithm = 0;
      if ( !( in >> params.pitch >> gated ) || params.pitch < -24 ||
           params.pitch > 24 || ( gated != 0 && gated != 1 ) ||
           ( version >= 16 && ( !( in >> polyphonic ) ||
                                ( polyphonic != 0 && polyphonic != 1 ) ) ) )
        return fail();
      if ( version >= 17 &&
           ( !( in >> stretch_mode ) || stretch_mode < 0 ||
             stretch_mode > ( version >= 19 ? 2 : 6 ) ||
             ( version >= 18 &&
               ( !( in >> stretch_algorithm ) || stretch_algorithm < 0 ||
                 stretch_algorithm > 2 ) ) ||
             !( in >> params.stretch_percent ) || params.stretch_percent < 25 ||
             params.stretch_percent > 400 ||
             ( version >= 19 &&
               ( !( in >> params.stretch_beats ) || params.stretch_beats < 1 ||
                 params.stretch_beats > 16 ) ) ||
             ( version >= 27 &&
               ( !( in >> params.attack_ms >> params.release_ms ) ||
                 params.attack_ms < 0 || params.attack_ms > 5000 ||
                 params.release_ms < 0 || params.release_ms > 5000 ) ) ) )
        return fail();
      if ( version >= 33 && ( !( in >> params.gain_db ) ||
                              params.gain_db < -60 || params.gain_db > 12 ) )
        return fail();
      if ( version >= 36 && ( !( in >> params.tone ) || params.tone < -100 ||
                              params.tone > 100 ) )
        return fail();
      if ( version >= 42 ) {
        int loop_mode;
        if ( !( in >> loop_mode >> params.loop_point ) || loop_mode < 0 ||
             loop_mode > 2 )
          return fail();
        params.loop_mode = static_cast<LoopMode>( loop_mode );
      } else
        params.loop_point = candidate.sound.chops[chop_index].first;
      if ( version >= 44 ) {
        int reverse;
        if ( !( in >> reverse ) || ( reverse != 0 && reverse != 1 ) )
          return fail();
        params.reverse = reverse != 0;
      }
      if ( version >= 45 &&
           ( !( in >> params.pan ) || params.pan < -100 || params.pan > 100 ) )
        return fail();
      params.gated = gated != 0;
      params.polyphonic = polyphonic != 0;
      if ( version >= 48 ) {
        int overrides;
        if ( !( in >> overrides ) || overrides < 0 ||
             ( overrides & ~SoundState::ChopParameters::all_overrides ) )
          return fail();
        params.overrides = static_cast<std::uint16_t>( overrides );
      } else {
        const auto & main = candidate.sound;
        params.overrides = 0;
        auto preserve_if_different =
          [&]( SoundState::ChopParameters::Override setting, bool differs ) {
            params.set_override( setting, differs );
          };
        preserve_if_different( SoundState::ChopParameters::GatedOverride,
                               params.gated != main.gated );
        preserve_if_different( SoundState::ChopParameters::PolyphonicOverride,
                               params.polyphonic != main.polyphonic );
        preserve_if_different( SoundState::ChopParameters::AttackOverride,
                               params.attack_ms != main.attack_ms );
        preserve_if_different( SoundState::ChopParameters::ReleaseOverride,
                               params.release_ms != main.release_ms );
        preserve_if_different( SoundState::ChopParameters::GainOverride,
                               params.gain_db != main.gain_db );
        preserve_if_different( SoundState::ChopParameters::ToneOverride,
                               params.tone != main.tone );
        preserve_if_different( SoundState::ChopParameters::LoopModeOverride,
                               params.loop_mode != main.loop_mode );
        preserve_if_different( SoundState::ChopParameters::ReverseOverride,
                               params.reverse != main.reverse );
        preserve_if_different( SoundState::ChopParameters::PanOverride,
                               params.pan != main.pan );

        const auto [chop_start, chop_end] = candidate.sound.chops[chop_index];
        size_t inherited_loop_point = chop_start;
        const size_t main_last =
          main.end > main.start ? main.end - 1 : main.start;
        if ( chop_end > chop_start && main_last > main.start ) {
          const size_t main_point =
            std::clamp( main.loop_point, main.start, main_last );
          inherited_loop_point = chop_start + ( main_point - main.start ) *
                                                ( chop_end - chop_start - 1 ) /
                                                ( main_last - main.start );
        }
        preserve_if_different( SoundState::ChopParameters::LoopPointOverride,
                               params.loop_point != inherited_loop_point );
      }
      if ( version >= 19 ) {
        params.stretch_mode = static_cast<StretchMode>( stretch_mode );
      } else {
        params.stretch_mode = stretch_mode == 0   ? StretchMode::Off
                              : stretch_mode == 1 ? StretchMode::Percent
                                                  : StretchMode::Beats;
        constexpr int legacy_beats[] = { 1, 1, 1, 2, 4, 8, 16 };
        params.stretch_beats = legacy_beats[stretch_mode];
      }
      params.stretch_algorithm =
        static_cast<StretchAlgorithm>( stretch_algorithm );
    }
  } else if ( !candidate.sound.chops.empty() ) {
    candidate.sound.chop_parameters.resize( candidate.sound.chops.size() );
    for ( auto & params : candidate.sound.chop_parameters ) {
      params.pitch = candidate.sound.pitch;
      params.gated = candidate.sound.gated;
      params.polyphonic = false;
      params.stretch_mode = candidate.sound.stretch_mode;
      params.stretch_algorithm = candidate.sound.stretch_algorithm;
      params.stretch_percent = candidate.sound.stretch_percent;
      params.stretch_beats = candidate.sound.stretch_beats;
      params.attack_ms = candidate.sound.attack_ms;
      params.release_ms = candidate.sound.release_ms;
      params.gain_db = candidate.sound.gain_db;
      params.tone = candidate.sound.tone;
      params.loop_point = candidate.sound.loop_point;
      params.loop_mode = candidate.sound.loop_mode;
      params.reverse = candidate.sound.reverse;
      params.pan = candidate.sound.pan;
      params.set_override( SoundState::ChopParameters::PolyphonicOverride,
                           true );
    }
  }
  const size_t stored_sequence_length = version < 14
                                          ? AudioSoundmaker::sequence_length / 2
                                          : AudioSoundmaker::sequence_length;
  if ( !( in >> count ) || count > max_sequence_rows * stored_sequence_length )
    return fail();
  for ( size_t i = 0; i < count; ++i ) {
    size_t row, col, len;
    if ( !( in >> row >> col >> len ) || row >= max_sequence_rows ||
         col >= stored_sequence_length || !len ||
         len > stored_sequence_length ||
         ( col < candidate.sound.events[row].size() &&
           candidate.sound.events[row][col] ) )
      return fail();
    candidate.sound.events[row].resize( col + 1 );
    candidate.sound.events[row][col] = static_cast<std::uint16_t>( len );
  }
  if ( version >= 11 ) {
    size_t sequences, active;
    if ( !( in >> sequences >> active ) || !sequences || sequences > 64 ||
         active >= sequences )
      return fail();
    candidate.sound.sequences.resize( sequences );
    candidate.sound.sequences[active] = candidate.sound.events;
    candidate.sound.active_sequence = active;
    for ( size_t sequence = 0; sequence < sequences; ++sequence ) {
      if ( sequence == active )
        continue;
      if ( !( in >> count ) ||
           count > max_sequence_rows * stored_sequence_length )
        return fail();
      for ( size_t i = 0; i < count; ++i ) {
        size_t row, col, len;
        auto & events = candidate.sound.sequences[sequence];
        if ( !( in >> row >> col >> len ) || row >= max_sequence_rows ||
             col >= stored_sequence_length || !len ||
             len > stored_sequence_length ||
             ( col < events[row].size() && events[row][col] ) )
          return fail();
        events[row].resize( col + 1 );
        events[row][col] = static_cast<std::uint16_t>( len );
      }
    }
  }
  if ( version >= 12 ) {
    std::string tag;
    size_t pads;
    if ( !( in >> tag >> pads ) || tag != "PADS" || pads > 64 ||
         ( candidate.multisampler != ( pads != 0 ) &&
           !( version >= 28 && candidate.chromatic && pads == 0 ) ) ||
         ( candidate.multisampler && sampler ) || in.get() != '\n' )
      return fail();
    for ( size_t i = 0; i < pads; ++i ) {
      size_t length;
      if ( !( in >> length ) || length > bytes || in.get() != '\n' )
        return fail();
      std::string data( length, '\0' );
      if ( !in.read( data.data(), static_cast<std::streamsize>( length ) ) )
        return fail();
      std::istringstream nested( data, std::ios::binary | std::ios::in );
      Project pad;
      if ( !read_stream( nested, length, pad, error ) || pad.multi ||
           pad.multisampler || pad.sampler )
        return fail();
      candidate.pads.push_back( std::move( pad ) );
    }
  }
  if ( version < 14 ) {
    auto double_resolution = []( SequenceEvents & events ) {
      for ( auto & row : events ) {
        std::vector<std::uint16_t> doubled( row.size() * 2 );
        for ( size_t col = 0; col < row.size(); ++col )
          if ( row[col] )
            doubled[col * 2] = static_cast<std::uint16_t>( row[col] * 2 );
        row = std::move( doubled );
      }
    };
    double_resolution( candidate.sound.events );
    for ( auto & sequence : candidate.sound.sequences )
      double_resolution( sequence );
    if ( !candidate.sound.sequences.empty() )
      candidate.sound.events =
        candidate.sound.sequences[candidate.sound.active_sequence];
  }
  candidate.embedded = version >= 2;
  if ( version == 1 ) {
    in >> std::ws;
    if ( !in.eof() )
      return fail();
  } else {
    std::string tag;
    size_t samples;
    if ( !( in >> tag >> candidate.sample_rate >> samples ) || tag != "AUDIO" ||
         candidate.sample_rate < 1 || candidate.sample_rate > 384000 ||
         samples % 2 || samples > 1024ULL * 1024 * 1024 / sizeof( float ) ||
         in.get() != '\n' )
      return fail();
    auto offset = in.tellg();
    if ( offset < 0 ||
         static_cast<std::uintmax_t>( offset ) + samples * sizeof( float ) !=
           bytes )
      return fail();
    candidate.audio.resize( samples );
    char buffer[16384];
    for ( size_t pos = 0; pos < samples; ) {
      size_t n = std::min( samples - pos, sizeof buffer / 4 );
      if ( !in.read( buffer, static_cast<std::streamsize>( n * 4 ) ) )
        return fail();
      for ( size_t i = 0; i < n; ++i ) {
        std::uint32_t bits = 0;
        for ( int b = 0; b < 4; ++b )
          bits |= static_cast<std::uint32_t>(
                    static_cast<unsigned char>( buffer[i * 4 + b] ) )
                  << ( b * 8 );
        std::memcpy( &candidate.audio[pos + i], &bits, sizeof bits );
        if ( !std::isfinite( candidate.audio[pos + i] ) )
          return fail();
      }
      pos += n;
    }
    candidate.sample.clear();
  }
  project = std::move( candidate );
  error.clear();
  return true;
}

bool read_project( const std::filesystem::path & path, Project & project,
                   std::string & error ) {
  auto temp = path;
  temp += ".tmp";
  Project recovered;
  std::string recovery_error;
  if ( read_project_file( temp, recovered, recovery_error ) ) {
    auto backup = path;
    backup += ".bak";
    std::error_code ec;
    bool ok = true;
    if ( std::filesystem::exists( path, ec ) && !ec ) {
#ifdef _WIN32
      ok = MoveFileExW( path.c_str(), backup.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH );
      if ( !ok )
        ec = std::error_code( static_cast<int>( GetLastError() ),
                              std::system_category() );
#else
      std::filesystem::rename( path, backup, ec );
      ok = !ec;
#endif
    } else if ( ec )
      ok = false;
    if ( ok ) {
#ifdef _WIN32
      ok = MoveFileExW( temp.c_str(), path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH );
#else
      std::filesystem::rename( temp, path, ec );
      ok = !ec;
#endif
    }
    if ( !ok ) {
      std::error_code restore_error;
      if ( std::filesystem::exists( backup ) &&
           !std::filesystem::exists( path ) )
        std::filesystem::rename( backup, path, restore_error );
    }
    project = std::move( recovered );
    error = "Recovered interrupted save";
    return true;
  }
  std::error_code ignored;
  std::filesystem::remove( temp, ignored );
  if ( read_project_file( path, project, error ) )
    return true;
  if ( error == "Project was saved by a newer version" )
    return false;
  const auto original_error = error;
  auto backup = path;
  backup += ".bak";
  if ( read_project_file( backup, project, error ) ) {
    error = "Recovered from backup: " + backup.filename().string();
    return true;
  }
  error = original_error;
  return false;
}

static bool read_project_file( const std::filesystem::path & path,
                               Project & project, std::string & error ) {
  std::error_code ec;
  auto bytes = std::filesystem::file_size( path, ec );
  if ( ec || bytes > 1024ULL * 1024 * 1024 + 1024 * 1024 ) {
    error = "Cannot read project or project is too large";
    return false;
  }
  std::ifstream in( path, std::ios::binary );
  return read_stream( in, bytes, project, error );
}
