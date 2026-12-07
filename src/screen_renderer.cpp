#include "screen_renderer.h"
#include "name_keyboard.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined( __linux__ )
#include <fstream>
#include <sstream>
#endif

static std::string system_usage() {
  static Uint64 last_update = 0;
  static std::uint64_t previous_total = 0, previous_idle = 0;
  static std::string cpu = "--", ram = "--";
  const Uint64 now = SDL_GetTicks();
  if ( last_update && now - last_update < 1000 )
    return "CPU " + cpu + "%  RAM " + ram + "%";
  last_update = now ? now : 1;
  std::uint64_t total = 0, idle = 0;
#ifdef _WIN32
  FILETIME idle_time, kernel_time, user_time;
  auto value = []( FILETIME time ) {
    return ( static_cast<std::uint64_t>( time.dwHighDateTime ) << 32 ) |
           time.dwLowDateTime;
  };
  if ( GetSystemTimes( &idle_time, &kernel_time, &user_time ) ) {
    idle = value( idle_time );
    total = value( kernel_time ) + value( user_time );
  }
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof( memory );
  ram = GlobalMemoryStatusEx( &memory ) ? std::to_string( memory.dwMemoryLoad )
                                        : "--";
#elif defined( __linux__ )
  std::ifstream stat( "/proc/stat" );
  std::string line, label;
  if ( std::getline( stat, line ) ) {
    std::istringstream values( line );
    std::uint64_t user, nice, system, idle_time, iowait, irq, softirq, steal;
    if ( values >> label >> user >> nice >> system >> idle_time >> iowait >>
           irq >> softirq >> steal &&
         label == "cpu" ) {
      idle = idle_time + iowait;
      total = user + nice + system + idle + irq + softirq + steal;
    }
  }
  std::ifstream meminfo( "/proc/meminfo" );
  std::uint64_t memory_total = 0, available = 0, amount;
  bool have_available = false;
  while ( std::getline( meminfo, line ) ) {
    std::istringstream values( line );
    if ( values >> label >> amount ) {
      if ( label == "MemTotal:" )
        memory_total = amount;
      else if ( label == "MemAvailable:" ) {
        available = amount;
        have_available = true;
      }
    }
  }
  ram = memory_total && have_available && available <= memory_total
          ? std::to_string( ( memory_total - available ) * 100 / memory_total )
          : "--";
#endif
  cpu = "--";
  if ( previous_total && total > previous_total && idle >= previous_idle &&
       idle - previous_idle <= total - previous_total )
    cpu = std::to_string( 100 - ( idle - previous_idle ) * 100 /
                                  ( total - previous_total ) );
  previous_total = total;
  previous_idle = idle;
  return "CPU " + cpu + "%  RAM " + ram + "%";
}

static void menu_box( SDL_Renderer * renderer, float y, float height ) {
  SDL_FRect box{ 16, y, 288, height };
  SDL_SetRenderDrawColor( renderer, 50, 60, 75, 255 );
  SDL_RenderFillRect( renderer, &box );
  SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
}

static void settings_menu( SDL_Renderer * renderer,
                           const std::vector<std::string> & items, int selected,
                           bool editing, bool show_controls,
                           bool coarse_edit = false ) {
  const int first = std::max( 0, selected - 3 );
  int index = 0;
  for ( const auto & item : items ) {
    if ( index >= first && index < first + 4 ) {
      const std::string text =
        std::string( index == selected ? ( editing ? "* " : "> " ) : "  " ) +
        item;
      SDL_RenderDebugText( renderer, 4, 96.0f + ( index - first ) * 16.0f,
                           text.substr( 0, 39 ).c_str() );
    }
    ++index;
  }
  if ( show_controls )
    SDL_RenderDebugText( renderer, 4, 164,
                         editing
                           ? ( coarse_edit ? "A/B: Done  L/R: Fine  U/D: +/-10"
                                           : "A/B: Done  Left/Right: Change" )
                           : "A: Edit  Up/Down: Select" );
}

void ScreenRenderer::draw( SDL_Renderer * renderer, Navigation & navigation,
                           FileExplorer & explorer, AudioSoundmaker & sound,
                           WaveformView & view, const std::string & message,
                           SamplerSoundmaker * sampler,
                           const ScreenState & state ) {
  const auto & [item, chop_count, menu_item, startup_item, chop_mode, editing,
                popup, has_soundmaker, chop_edit, menu_editing, show_controls,
                sequence_row, sequence_column, sequence_zoom, sequence_snap,
                menu, sequence, save_name, save_error, keyboard_row,
                keyboard_column, keyboard_uppercase, mixer_item, track_db,
                master_db, effect_slot, effect_option, mixer_levels,
                track_gains, track_effects, master_effects, track_levels,
                selected_soundmaker, soundmaker_count, routed_track,
                soundmaker_name, sample_filename, cherry_pick, cherry_pending,
                cherry_exit, cherry_menu, cherry_menu_editing,
                cherry_create_chops, cherry_chops_available, cherry_menu_item,
                cherry_start, cherry_position, cherry_selected, cherry_regions,
                sampler_group, sampler_group_size, group_edit, delete_prompt,
                multisampler, load_option, load_append_available,
                lazy_chop_edit, chop_markers, chop_marker_selected, chop_cursor,
                limiter_pre_gain, limiter_editing, limiter_meters,
                compressor_settings, compressor_parameter, compressor_editing,
                compressor_meters] = state;
  if ( navigation.page() == Page::Chop && sampler &&
       chop_mode != ChopMode::Lazy && !lazy_chop_edit ) {
    if ( _preview_sampler != sampler ||
         _preview_selected != selected_soundmaker ||
         _preview_start != sound.start() || _preview_end != sound.end() ||
         _preview_count != chop_count || _preview_mode != chop_mode ) {
      _chop_preview =
        sampler->chop_regions( static_cast<size_t>( chop_count ), chop_mode );
      _preview_sampler = sampler;
      _preview_selected = selected_soundmaker;
      _preview_start = sound.start();
      _preview_end = sound.end();
      _preview_count = chop_count;
      _preview_mode = chop_mode;
    }
  } else {
    _preview_sampler = nullptr;
    _chop_preview.clear();
  }
  auto decay = []( float old_value, float new_value ) {
    return std::max( new_value, old_value * 0.90f );
  };
  if ( soundmaker_count && navigation.page() != Page::FileExplorer )
    SDL_RenderDebugText( renderer, 216, 4,
                         ( std::to_string( selected_soundmaker + 1 ) + "/" +
                           std::to_string( soundmaker_count ) )
                           .c_str() );
  _meter.track_left = decay( _meter.track_left, mixer_levels.track_left );
  _meter.track_right = decay( _meter.track_right, mixer_levels.track_right );
  _meter.master_left = decay( _meter.master_left, mixer_levels.master_left );
  _meter.master_right = decay( _meter.master_right, mixer_levels.master_right );
  const auto effect_meters =
    navigation.page() == Page::Compressor ? compressor_meters : limiter_meters;
  _effect_meter.input = decay( _effect_meter.input, effect_meters.input );
  _effect_meter.reduction_db =
    decay( _effect_meter.reduction_db, effect_meters.reduction_db );
  _effect_meter.output = decay( _effect_meter.output, effect_meters.output );
  WaveformView display_view = view;
  if ( state.cherry_pick )
    display_view.follow( state.cherry_position );
  if ( sound.frames() && ( navigation.page() == Page::Soundmaker ||
                           navigation.page() == Page::Chop ||
                           navigation.page() == Page::TimeStretch ) ) {
    if ( state.cherry_pick )
      display_view = view;
    else if ( state.sequence.sample_playing ) {
      if ( sound.end() - sound.start() <= view.length() )
        view.center( sound.start(), sound.end() );
      else
        view.anchor( state.sequence.sample_position, 25 );
    } else if ( item < 2 )
      view.follow( item == 0 ? sound.start() : sound.end() );
    if ( !state.cherry_pick )
      display_view = view;
    if ( navigation.page() == Page::TimeStretch )
      display_view.fit( sound.start(), sound.end() );
    if ( navigation.page() == Page::Chop && !lazy_chop_edit )
      display_view.fit( sound.start(), sound.end() );
    if ( lazy_chop_edit )
      display_view.anchor( chop_cursor, 25 );
    if ( item >= 2 && !state.cherry_pick && !state.sequence.sample_playing )
      display_view.fit( sound.start(), sound.end() );
    if ( display_view.begin() != _peak_begin ||
         display_view.length() != _peak_length ) {
      _peaks.assign( 312, 0 );
      const auto & samples = sound.samples();
      for ( size_t x = 0; x < _peaks.size(); ++x ) {
        size_t a =
          display_view.begin() + x * display_view.length() / _peaks.size();
        size_t b =
          display_view.begin() +
          std::max( ( x * display_view.length() / _peaks.size() ) + 1,
                    ( x + 1 ) * display_view.length() / _peaks.size() );
        for ( size_t i = a; i < b && i < sound.frames(); ++i )
          _peaks[x] =
            std::max( _peaks[x], std::max( std::abs( samples[2 * i] ),
                                           std::abs( samples[2 * i + 1] ) ) );
      }
      _peak_begin = display_view.begin();
      _peak_length = display_view.length();
    }
  }
  SDL_SetRenderDrawColor( renderer, 25, 30, 40, 255 );
  SDL_RenderClear( renderer );
  SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
  int output_width = 0, output_height = 0;
  SDL_GetRendererOutputSize( renderer, &output_width, &output_height );
  if ( output_width > 0 && output_height > 0 )
    SDL_SetRenderScale( renderer, output_width / 320.0f,
                        output_height / 240.0f );
  auto line = [&]( float y, const std::string & text ) {
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  if ( navigation.page() == Page::Startup ) {
    line( 56, "Samplerboy" );
    line( 88, std::string( startup_item == 0 ? "> " : "  " ) + "New project" );
    line( 108, std::string( startup_item == 1 ? "> " : "  " ) +
                 "Open existing project" );
    line( 128, std::string( startup_item == 2 ? "> " : "  " ) + "Exit" );
    if ( show_controls )
      line( 164, "Up/Down: Choose  A: Select" );
  } else if ( navigation.page() == Page::FileExplorer ) {
    line( 4, "File Explorer   Tab " + std::to_string( explorer.tab_index() ) +
               "/" + std::to_string( explorer.tab_count() ) );
    auto path = explorer.path().u8string();
    if ( path.size() > 39 )
      path = "..." + path.substr( path.size() - 36 );
    line( 16, path );
    const auto & entries = explorer.entries();
    const size_t visible = show_controls ? 14 : 16;
    const size_t selected = explorer.selected();
    if ( selected < _file_first )
      _file_first = selected;
    else if ( selected >= _file_first + visible )
      _file_first = selected - visible + 1;
    for ( size_t i = _file_first;
          i < entries.size() && i < _file_first + visible; ++i ) {
      std::error_code error;
      line( 30.0f + static_cast<float>( i - _file_first ) * 12,
            std::string( i == explorer.selected() ? "> " : "  " ) +
              ( entries[i].is_directory( error ) ? "[D] " : "    " ) +
              entries[i].path().filename().u8string() );
    }
    if ( entries.empty() )
      line( 30, "(empty)" );
    if ( popup ) {
      menu_box( renderer, 72, 92 );
      line( 80, "Load sample to:" );
      const char * options_with_current[] = {
        "Current multisampler", "New multisampler", "New sampler" };
      const char * options_without_current[] = { "New multisampler",
                                                 "New sampler" };
      const int count = load_append_available ? 3 : 2;
      for ( int option = 0; option < count; ++option )
        line( 96.0f + option * 16,
              std::string( load_option == option ? "> " : "  " ) +
                ( load_append_available ? options_with_current[option]
                                        : options_without_current[option] ) );
      if ( show_controls )
        line( 152, "Up/Down: Choose  A: Load  B: Cancel" );
    }
    line( show_controls ? 202 : 220,
          message.empty() ? explorer.message() : message );
    if ( show_controls )
      line( 220, "R2+L/R: Tabs  A: Open  B: Back" );
  } else if ( navigation.page() == Page::Soundmaker ||
              navigation.page() == Page::Chop ||
              navigation.page() == Page::TimeStretch ) {
    const bool chop_page = navigation.page() == Page::Chop;
    const bool stretch_page = navigation.page() == Page::TimeStretch;
    line( 4, has_soundmaker
               ? ( stretch_page ? "Time Stretch  " + soundmaker_name
                   : chop_page  ? "Chop  " + soundmaker_name
                   : sampler && sampler->chop_index()
                     ? "Chop " + std::to_string( sampler->chop_index() ) +
                         ": " + soundmaker_name
                     : soundmaker_name )
               : ( stretch_page ? "Time Stretch  No soundmaker"
                   : chop_page  ? "Chop  No sampler"
                                : "No soundmaker" ) );
    if ( sampler && !chop_page ) {
      std::string group_status =
        group_edit ? "GROUP EDIT " + std::to_string( sampler_group_size )
                   : ( sampler_group
                         ? "Group " + std::to_string( sampler_group ) + " (" +
                             std::to_string( sampler_group_size ) + ")"
                         : "Unassigned" );
      if ( show_controls )
        group_status += group_edit ? "  Y: Single" : "  Y: Group";
      line( 16, group_status );
    }
    if ( sound.frames() ) {
      const float wave_top = 20;
      const float wave_bottom = 114;
      const float wave_center = ( wave_top + wave_bottom ) / 2;
      const float wave_amplitude = 45;
      for ( size_t x = 0; x < _peaks.size(); ++x ) {
        float peak = std::min( _peaks[x], 1.0f );
        SDL_RenderLine( renderer, static_cast<float>( x + 4 ),
                        wave_center - peak * wave_amplitude,
                        static_cast<float>( x + 4 ),
                        wave_center + peak * wave_amplitude );
      }
      if ( !state.cherry_pick && !chop_page ) {
        const size_t visible_begin = display_view.begin();
        const size_t visible_end = visible_begin + display_view.length();
        const size_t selected_begin =
          std::clamp( sound.start(), visible_begin, visible_end );
        const size_t selected_end =
          std::clamp( sound.end(), visible_begin, visible_end );
        auto x_for_frame = [&]( size_t frame ) {
          return 4.0f + 311.0f * static_cast<float>( frame - visible_begin ) /
                          static_cast<float>( display_view.length() );
        };
        SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        SDL_SetRenderDrawColor( renderer, 0, 0, 0, 145 );
        if ( selected_begin > visible_begin ) {
          SDL_FRect dim{ 4, wave_top - 2, x_for_frame( selected_begin ) - 4,
                         wave_bottom - wave_top + 4 };
          SDL_RenderFillRect( renderer, &dim );
        }
        if ( selected_end < visible_end ) {
          SDL_FRect dim{ x_for_frame( selected_end ), wave_top - 2,
                         315 - x_for_frame( selected_end ),
                         wave_bottom - wave_top + 4 };
          SDL_RenderFillRect( renderer, &dim );
        }
        SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
      }
      if ( state.cherry_pick ) {
        SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        for ( size_t index = 0; index < state.cherry_regions.size(); ++index ) {
          const auto & region = state.cherry_regions[index];
          size_t begin = std::max( region.first, display_view.begin() );
          size_t end = std::min( region.second,
                                 display_view.begin() + display_view.length() );
          if ( begin >= end )
            continue;
          float x =
            4.0f + 311.0f * static_cast<float>( begin - display_view.begin() ) /
                     static_cast<float>( display_view.length() );
          float right =
            4.0f + 311.0f * static_cast<float>( end - display_view.begin() ) /
                     static_cast<float>( display_view.length() );
          SDL_SetRenderDrawColor(
            renderer, index == state.cherry_selected ? 255 : 90,
            index == state.cherry_selected ? 190 : 180, 55,
            index == state.cherry_selected ? 90 : 45 );
          SDL_FRect tint{ x, wave_top - 2, right - x,
                          wave_bottom - wave_top + 4 };
          SDL_RenderFillRect( renderer, &tint );
        }
        if ( state.cherry_pending ) {
          const size_t begin =
            std::max( std::min( state.cherry_start, state.cherry_position ),
                      display_view.begin() );
          const size_t end =
            std::min( std::max( state.cherry_start, state.cherry_position ),
                      display_view.begin() + display_view.length() );
          if ( begin < end ) {
            float x =
              4.0f + 311.0f *
                       static_cast<float>( begin - display_view.begin() ) /
                       static_cast<float>( display_view.length() );
            float right =
              4.0f + 311.0f * static_cast<float>( end - display_view.begin() ) /
                       static_cast<float>( display_view.length() );
            SDL_SetRenderDrawColor( renderer, 70, 245, 125, 85 );
            SDL_FRect tint{ x, wave_top - 2, right - x,
                            wave_bottom - wave_top + 4 };
            SDL_RenderFillRect( renderer, &tint );
          }
        }
        SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
      }
      if ( lazy_chop_edit ||
           ( navigation.page() == Page::Chop && chop_mode == ChopMode::Lazy &&
             !chop_markers.empty() ) ) {
        for ( size_t index = 0; index < chop_markers.size(); ++index ) {
          const size_t frame = chop_markers[index];
          if ( frame < display_view.begin() ||
               frame > display_view.begin() + display_view.length() )
            continue;
          const float x =
            4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                     static_cast<float>( display_view.length() );
          SDL_SetRenderDrawColor(
            renderer, 255, index == chop_marker_selected ? 245 : 205,
            index == chop_marker_selected ? 120 : 55, 255 );
          SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
          SDL_RenderDebugText( renderer, std::min( x, 307.0f ), wave_top,
                               std::to_string( index + 1 ).c_str() );
        }
      } else if ( sampler && sampler->chop_index() == 0 ) {
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
        const auto & chops =
          navigation.page() == Page::Chop && chop_mode != ChopMode::Lazy
            ? _chop_preview
            : sampler->chops();
        for ( const auto & chop : chops ) {
          for ( size_t frame : { chop.first, chop.second } ) {
            if ( frame < display_view.begin() ||
                 frame > display_view.begin() + display_view.length() )
              continue;
            float x =
              4.0f + 311.0f *
                       static_cast<float>( frame - display_view.begin() ) /
                       static_cast<float>( display_view.length() );
            SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
          }
        }
      }
      auto marker = [&]( size_t frame, bool start ) {
        if ( frame < display_view.begin() ||
             frame > display_view.begin() + display_view.length() )
          return;
        float x = 4.0f + 311.0f *
                           static_cast<float>( frame - display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer, start ? 80 : 255, start ? 240 : 120,
                                start ? 120 : 100, 255 );
        SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
        SDL_RenderDebugText(
          renderer, start ? std::min( x, 307.0f ) : std::max( 4.0f, x - 8.0f ),
          start ? wave_top : wave_bottom - 8, start ? "S" : "E" );
      };
      marker( sound.start(), true );
      marker( sound.end(), false );
      if ( state.cherry_pick ) {
        for ( size_t index = 0; index < state.cherry_regions.size(); ++index ) {
          const auto & region = state.cherry_regions[index];
          SDL_SetRenderDrawColor(
            renderer, index == state.cherry_selected ? 255 : 220,
            index == state.cherry_selected ? 230 : 160, 60, 255 );
          for ( size_t frame : { region.first, region.second } )
            if ( frame >= display_view.begin() &&
                 frame <= display_view.begin() + display_view.length() ) {
              float x =
                4.0f + 311.0f *
                         static_cast<float>( frame - display_view.begin() ) /
                         static_cast<float>( display_view.length() );
              SDL_RenderLine( renderer, x, wave_top - 2, x, wave_bottom + 2 );
            }
        }
        if ( state.cherry_pending ) {
          SDL_SetRenderDrawColor( renderer, 80, 240, 120, 255 );
          if ( state.cherry_start >= display_view.begin() &&
               state.cherry_start <=
                 display_view.begin() + display_view.length() ) {
            float x = 4.0f + 311.0f *
                               static_cast<float>( state.cherry_start -
                                                   display_view.begin() ) /
                               static_cast<float>( display_view.length() );
            SDL_RenderLine( renderer, x, wave_top - 2, x, wave_bottom + 2 );
            SDL_RenderDebugText( renderer, std::min( x, 294.0f ), wave_top,
                                 "START" );
          }
        }
        SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
        if ( state.cherry_menu ) {
          menu_box( renderer, 96, 136 );
          line( 102, "Cherry Pick" );
          const bool has_regions = !state.cherry_regions.empty();
          const auto & region = has_regions
                                  ? state.cherry_regions[state.cherry_selected]
                                  : std::pair<size_t, size_t>{ 0, 0 };
          const std::string labels[] = {
            "Region: " +
              ( has_regions
                  ? std::to_string( state.cherry_selected + 1 ) + "/" +
                      std::to_string( state.cherry_regions.size() )
                  : std::string( "0/0" ) ),
            "Start: " + ( has_regions ? std::to_string( region.first ) : "-" ),
            "End: " + ( has_regions ? std::to_string( region.second ) : "-" ),
            std::string( "Output: " ) +
              ( state.cherry_create_chops
                  ? ( state.cherry_chops_available ? "Current Sampler"
                                                   : "Needs Main Sampler" )
                  : "Grouped Samplers" ),
            !has_regions ? "No regions to create"
            : state.cherry_create_chops
              ? ( state.cherry_chops_available ? "Apply Chops"
                                               : "Chops need Sampler" )
              : "Create Samplers",
            "Exit Cherry Pick" };
          for ( size_t row = 0; row < std::size( labels ); ++row )
            line( 122.0f + row * 16,
                  std::string( row == state.cherry_menu_item
                                 ? ( state.cherry_menu_editing ? "* " : "> " )
                                 : "  " ) +
                    labels[row] );
          if ( show_controls )
            line( 218, state.cherry_menu_editing
                         ? ( state.cherry_menu_item == 3
                               ? "L/R: Change  A/B: Done"
                               : "L/R: Fine  U/D: Coarse  A/B: Done" )
                         : "Up/Down: Select  A: Edit  B: Back" );
        } else {
          line( 126, "CHERRY PICK  " +
                       std::to_string( state.cherry_regions.size() ) +
                       " regions" );
        }
        if ( !state.cherry_menu && show_controls ) {
          line( 146, state.cherry_pending ? "START SET  A: End  B: Stop"
                                          : "A: Mark  X: Play/Pause" );
          line( 162, "L/R: Seek  Up/Down: Fast seek" );
          line( 178, "R2+L/R: Select  R2+X: Delete" );
          line( 194, "Select: Region menu" );
          line( 210, "B: Stop  Select: Menu" );
        }
        if ( state.cherry_exit ) {
          menu_box( renderer, 78, 52 );
          line( 88, "Exit Cherry Pick?" );
          if ( show_controls )
            line( 106, "A: Exit   B: Continue" );
        }
      }
      if ( ( sequence.sample_playing || state.cherry_pick || lazy_chop_edit ) &&
           sequence.sample_position >= display_view.begin() &&
           sequence.sample_position <=
             display_view.begin() + display_view.length() ) {
        float x = 4.0f + 311.0f *
                           static_cast<float>( sequence.sample_position -
                                               display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer, 100, 200, 255, 255 );
        SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      if ( !state.cherry_pick ) {
        if ( stretch_page ) {
          const char * modes[] = { "Off", "Percentage", "Beats" };
          const char * algorithms[] = { "Varispeed", "Granular" };
          line( 126,
                sample_filename.empty() ? "Embedded audio" : sample_filename );
          const char * cursor = state.menu_editing ? "* " : "> ";
          const StretchMode stretch_mode = sound.stretch_mode();
          const char * stretch_type =
            stretch_mode == StretchMode::Off       ? modes[0]
            : stretch_mode == StretchMode::Percent ? modes[1]
                                                   : modes[2];
          line( 146, std::string( state.menu_item == 0 ? cursor : "  " ) +
                       "Mode: " + stretch_type );
          line( 162,
                std::string( state.menu_item == 1 ? cursor : "  " ) +
                  "Algorithm: " +
                  algorithms[static_cast<int>( sound.stretch_algorithm() )] );
          if ( stretch_mode == StretchMode::Beats ) {
            line( 178,
                  std::string( state.menu_item == 2 ? cursor : "  " ) +
                    "Bars: " + std::to_string( sound.stretch_beats() / 4 ) );
            line( 194,
                  std::string( state.menu_item == 3 ? cursor : "  " ) +
                    "Beats: " + std::to_string( sound.stretch_beats() % 4 ) );
          } else {
            line( 178, std::string( state.menu_item == 2 ? cursor : "  " ) +
                         "Duration: " +
                         ( stretch_mode == StretchMode::Percent
                             ? std::to_string( sound.stretch_percent() ) + "%"
                             : "Off" ) );
          }
          if ( show_controls ) {
            line( 204, "X: Preview  B: Soundmaker" );
            line( 220, state.menu_editing
                         ? ( stretch_mode == StretchMode::Beats
                               ? "A: Done  Arrows: Adjust"
                               : "A: Done  L/R: Fine  Up/Down: Coarse" )
                         : "A: Edit  Up/Down: Select" );
          }
        } else if ( chop_page ) {
          line( 126,
                sample_filename.empty() ? "Embedded audio" : sample_filename );
          if ( sampler ) {
            const char * modes[] = { "Lazy", "Equal", "Transient" };
            if ( lazy_chop_edit ) {
              const bool selected = chop_marker_selected < chop_markers.size();
              line( 146,
                    "Lazy markers: " + std::to_string( chop_markers.size() ) );
              line(
                162,
                selected
                  ? "Selected: " + std::to_string( chop_marker_selected + 1 ) +
                      " Frame " + std::to_string( chop_cursor )
                  : "New marker Frame " + std::to_string( chop_cursor ) );
              if ( show_controls )
                line( 178, "A: Mark  R2+L/R: Select marker" );
            } else {
              const char * cursor = menu_editing ? "* " : "> ";
              line( 146, std::string( menu_item == 0 ? cursor : "  " ) +
                           "Method: " + modes[static_cast<int>( chop_mode )] );
              if ( chop_mode == ChopMode::Lazy ) {
                line( 162, std::string( menu_item == 1 ? "> " : "  " ) +
                             ( chop_markers.empty() ? "Start Lazy chop"
                                                    : "Edit Lazy chops" ) );
                if ( chop_markers.empty() ) {
                  if ( show_controls )
                    line( 178, "A: Mark boundaries as you listen" );
                } else
                  line( 178, std::string( menu_item == 2 ? "> " : "  " ) +
                               "Apply chops" );
              } else {
                line( 162, std::string( menu_item == 1 ? cursor : "  " ) +
                             "Regions: " + std::to_string( chop_count ) );
                line( 178, std::string( menu_item == 2 ? "> " : "  " ) +
                             "Apply chops" );
              }
              if ( chop_mode == ChopMode::Lazy )
                line( 194, chop_markers.empty()
                             ? ( sampler->chop_count()
                                   ? std::to_string( sampler->chop_count() ) +
                                       " current chops"
                                   : "Mark as you listen" )
                             : "Draft: " +
                                 std::to_string( chop_markers.size() + 1 ) +
                                 " chops; not applied" );
              else
                line( 194,
                      _chop_preview.empty()
                        ? "Preview: no valid regions"
                        : "Preview: " + std::to_string( _chop_preview.size() ) +
                            " chops on waveform" );
            }
          } else
            line( 146, "Chop requires a Sampler" );
          if ( show_controls ) {
            if ( lazy_chop_edit ) {
              line( 204, "X: Play  L/R: Seek  L1/L2: Zoom" );
              line( 220, "Up/Dn Fast  A Mark  R2+X Del  B Done" );
            } else {
              line( 204, "Select: Options  X: Preview" );
              line( 220,
                    menu_editing ? "A/B: Done  Left/Right: Change"
                    : chop_mode == ChopMode::Lazy
                      ? menu_item == 2 ? "Up/Down: Select  A: Apply  B: Back"
                                       : "Up/Down: Select  A: Edit  B: Back"
                    : menu_item == 2 ? "Up/Down: Select  A: Apply"
                                     : "Up/Down: Select  A: Edit  B: Back" );
            }
          }
        } else {
          const bool range_locked = group_edit && sampler;
          line( 126,
                sample_filename.empty() ? "Embedded audio" : sample_filename );
          if ( range_locked )
            SDL_SetRenderDrawColor( renderer, 125, 130, 140, 255 );
          line( 146,
                std::string( item == 0 ? ( editing ? "* " : "> " ) : "  " ) +
                  "Start: " + std::to_string( sound.start() ) +
                  ( range_locked ? " (single only)" : "" ) );
          line( 162,
                std::string( item == 1 ? ( editing ? "* " : "> " ) : "  " ) +
                  "End:   " + std::to_string( sound.end() ) +
                  ( range_locked ? " (single only)" : "" ) );
          if ( range_locked )
            SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
          line( 178,
                std::string( item == 2 ? ( editing ? "* " : "> " ) : "  " ) +
                  "Mode:  " + ( sound.gated() ? "Gated" : "One shot" ) );
          line( 194,
                std::string( item == 3 ? ( editing ? "* " : "> " ) : "  " ) +
                  "Pitch: " + std::to_string( sound.pitch() ) + " semitones" );
          if ( show_controls )
            line( 220, sampler ? "A: Edit  X: Play  Y: Group"
                               : "A: Edit  X: Play/Pause" );
        }
      }
    } else {
      line( 120, chop_page ? "Load a Sampler in File Explorer"
                           : "Load audio in File Explorer" );
    }
    SDL_RenderDebugText( renderer, 284, 220,
                         sequence.playing ? "PLAY" : "STOP" );
  } else if ( navigation.page() == Page::Sequencer ) {
    line( 4,
          ( soundmaker_name.empty() ? "No soundmaker" : soundmaker_name ) +
            "  " + ( sequence.playing ? "PLAY" : "STOP" ) + "  " +
            std::to_string( sequence.tempo ) + " BPM" +
            ( sequence.count ? "  Seq " + std::to_string( sequence.index + 1 ) +
                                 "/" + std::to_string( sequence.count )
                             : "" ) );
    size_t first_col = sequence_column / sequence_zoom * sequence_zoom;
    const size_t visible = show_controls ? 10 : 13;
    size_t first = sequence_row >= visible ? sequence_row - visible + 1 : 0;
    float grid_bottom = show_controls ? 178 : 220;
    const float cell = 280.0f / static_cast<float>( sequence_zoom );
    const float beat_width = cell * AudioSoundmaker::ticks_per_beat;
    const size_t label_interval = std::max<size_t>(
      1, static_cast<size_t>( std::ceil( 22.0f / beat_width ) ) );
    const size_t bar_interval = std::max<size_t>(
      1, static_cast<size_t>( std::ceil( 30.0f / ( beat_width * 4 ) ) ) );
    const size_t first_beat =
      ( first_col + AudioSoundmaker::ticks_per_beat - 1 ) /
      AudioSoundmaker::ticks_per_beat * AudioSoundmaker::ticks_per_beat;
    SDL_SetRenderDrawColor( renderer, 190, 195, 205, 255 );
    for ( size_t col = first_beat; col < first_col + sequence_zoom;
          col += AudioSoundmaker::ticks_per_beat ) {
      const size_t beat = col / AudioSoundmaker::ticks_per_beat;
      const size_t bar = beat / 4;
      const size_t beat_in_bar = beat % 4;
      if ( bar % bar_interval == 0 && beat_in_bar % label_interval == 0 ) {
        const std::string label =
          std::to_string( bar + 1 ) + "." + std::to_string( beat_in_bar + 1 );
        const float x = 36.0f + static_cast<float>( col - first_col ) * cell;
        SDL_RenderDebugText( renderer, x, 20, label.c_str() );
      }
    }
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    size_t loop_end =
      static_cast<size_t>( sequence.bars ) * AudioSoundmaker::ticks_per_bar;
    if ( loop_end < first_col + sequence_zoom ) {
      size_t muted_begin = std::max( loop_end, first_col );
      SDL_FRect outside{
        36.0f + static_cast<float>( muted_begin - first_col ) * cell, 30.0f,
        static_cast<float>( first_col + sequence_zoom - muted_begin ) * cell,
        grid_bottom - 30.0f };
      SDL_SetRenderDrawColor( renderer, 15, 18, 24, 255 );
      SDL_RenderFillRect( renderer, &outside );
    }
    const size_t ticks_per_sixteenth = AudioSoundmaker::ticks_per_beat / 4;
    for ( size_t col = first_col; col <= first_col + sequence_zoom; ++col ) {
      const size_t snap = snap_options[sequence_snap].ticks;
      const bool beat = col % AudioSoundmaker::ticks_per_beat == 0;
      const bool sixteenth = col % ticks_per_sixteenth == 0;
      const bool emphasize_sixteenth = sequence_snap == 0 && sixteenth;
      if ( !beat && !emphasize_sixteenth &&
           ( col % snap != 0 || snap * cell < 4 ) )
        continue;
      bool measure = col % AudioSoundmaker::ticks_per_bar == 0;
      SDL_SetRenderDrawColor( renderer,
                              measure               ? 160
                              : beat                ? 75
                              : emphasize_sixteenth ? 65
                                                    : 45,
                              measure               ? 160
                              : beat                ? 85
                              : emphasize_sixteenth ? 75
                                                    : 50,
                              measure               ? 170
                              : beat                ? 100
                              : emphasize_sixteenth ? 90
                                                    : 60,
                              255 );
      float x = 36.0f + static_cast<float>( col - first_col ) * cell;
      SDL_RenderLine( renderer, x, 30, x, grid_bottom );
    }
    const size_t visible_rows = std::min(
      visible, sequence.rows > first ? sequence.rows - first : size_t( 0 ) );
    SDL_SetRenderDrawColor( renderer, 38, 44, 52, 255 );
    for ( size_t row_line = 0; row_line <= visible_rows; ++row_line ) {
      const float y = 30.0f + static_cast<float>( row_line ) * 14;
      SDL_RenderLine( renderer, 36, y, 316, y );
    }
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    for ( size_t row = first; row < sequence.rows && row < first + visible;
          ++row ) {
      std::string label = ( row == sequence_row ? ">" : " " );
      label +=
        !sequence.row_names[row].empty()
          ? sequence.row_names[row]
          : ( sampler && sampler->chop_count() ? std::to_string( row + 1 )
                                               : "A" );
      line( 35.0f + static_cast<float>( row - first ) * 14, label );
      for ( size_t col = first_col;
            col <
            std::min( first_col + sequence_zoom, sequence.steps[row].size() );
            ++col ) {
        size_t length = sequence.steps[row][col];
        if ( !length || col >= first_col + sequence_zoom ||
             col + length <= first_col )
          continue;
        size_t begin = std::max( col, first_col );
        size_t end = std::min( col + length, first_col + sequence_zoom );
        SDL_FRect event{
          36.0f + static_cast<float>( begin - first_col ) * cell,
          35.0f + static_cast<float>( row - first ) * 14,
          std::max( 1.0f, static_cast<float>( end - begin ) * cell - 1 ), 9 };
        SDL_SetRenderDrawColor( renderer, 100, 190, 120, 255 );
        SDL_RenderFillRect( renderer, &event );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    }
    if ( !sequence.rows )
      line( 55, "No soundmakers - load a WAV" );
    if ( sequence.playing && sequence.play_step >= first_col &&
         sequence.play_step < first_col + sequence_zoom ) {
      float x =
        36.0f + static_cast<float>( sequence.play_step - first_col ) * cell;
      SDL_SetRenderDrawColor( renderer, 100, 200, 255, 255 );
      SDL_RenderLine( renderer, x, 30, x, grid_bottom );
    }
    SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
    SDL_FRect cursor{
      36.0f + static_cast<float>( sequence_column - first_col ) * cell,
      34.0f + static_cast<float>( sequence_row - first ) * 14,
      std::max( 2.0f, cell * snap_options[sequence_snap].ticks ), 11 };
    if ( sequence.rows )
      SDL_RenderRect( renderer, &cursor );
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    if ( show_controls ) {
      line( 190, "Hold A + D-pad: Move/Length" );
      line( 218, "R2 + Left/Right: Sequence" );
      line( 204, "A: Place/Delete  L1/L2: Zoom" );
    }
  } else if ( navigation.page() == Page::EffectsMixer ) {
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    line( 4, "Mixer" );
    auto draw_meter = [&]( float x, float value ) {
      float db = value > 0 ? 20.0f * std::log10( value ) : -60.0f;
      float level = std::clamp( ( db + 60.0f ) / 60.0f, 0.0f, 1.0f );
      SDL_FRect background{ x, 55, 16, 120 };
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_RenderFillRect( renderer, &background );
      for ( int segment = 0; segment < 20; ++segment ) {
        if ( level * 20 <= segment )
          break;
        SDL_SetRenderDrawColor( renderer,
                                segment >= 18   ? 235
                                : segment >= 15 ? 230
                                                : 70,
                                segment >= 18   ? 80
                                : segment >= 15 ? 200
                                                : 195,
                                65, 255 );
        SDL_FRect block{ x + 2, 169.0f - segment * 6, 12, 4 };
        SDL_RenderFillRect( renderer, &block );
      }
    };
    constexpr size_t visible_tracks = 9;
    const size_t first_track =
      mixer_item >= static_cast<int>( track_gains.size() )
        ? ( track_gains.size() > visible_tracks
              ? track_gains.size() - visible_tracks
              : 0 )
        : ( static_cast<size_t>( mixer_item ) >= visible_tracks
              ? static_cast<size_t>( mixer_item ) - visible_tracks + 1
              : 0 );
    const size_t last_track =
      std::min( track_gains.size(), first_track + visible_tracks );
    for ( size_t i = first_track; i < last_track; ++i ) {
      float x = 4.0f + static_cast<float>( i - first_track ) * 61;
      std::string label =
        std::string( mixer_item == static_cast<int>( i ) ? ">" : " " ) + "T" +
        std::to_string( i + 1 );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, x, 24, label.c_str() );
      if ( has_soundmaker && routed_track == i ) {
        SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
        SDL_RenderDebugText( renderer, x, 38, "ROUTE" );
      }
      draw_meter( x, track_levels[i].track_left );
      draw_meter( x + 19, track_levels[i].track_right );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, x, 194,
                           std::to_string( track_gains[i] ).c_str() );
    }
    float master_x = 4.0f + static_cast<float>( last_track - first_track ) * 61;
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    SDL_RenderDebugText(
      renderer, master_x, 24,
      mixer_item == static_cast<int>( track_gains.size() ) ? ">M" : " M" );
    draw_meter( master_x, _meter.master_left );
    draw_meter( master_x + 19, _meter.master_right );
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    SDL_RenderDebugText( renderer, master_x, 194,
                         std::to_string( master_db ).c_str() );
    if ( show_controls )
      line( 220, "Left/Right: Bus  A: Effects" );
  } else if ( navigation.page() == Page::TrackEffects ) {
    const bool master = mixer_item >= static_cast<int>( track_gains.size() );
    line( 4, master
               ? "Master Effects"
               : "Track " + std::to_string( mixer_item + 1 ) + " Effects" );
    const auto & effects =
      master ? state.master_effects
             : state.track_effects[static_cast<size_t>( mixer_item )];
    for ( size_t slot = 0; slot < effects.size(); ++slot ) {
      const char * name = effects[slot] == Effect::Limiter      ? "Limiter"
                          : effects[slot] == Effect::Compressor ? "Compressor"
                                                                : "Empty";
      line( 68.0f + slot * 28,
            std::string(
              state.effect_slot == static_cast<int>( slot ) ? "> " : "  " ) +
              "Slot " + std::to_string( slot + 1 ) + ": " + name );
    }
    if ( show_controls )
      line( 220, "Up/Down: Slot  A: Choose  X: Open  B: Mixer" );
  } else if ( navigation.page() == Page::EffectSelector ) {
    line( 4, "Choose effect" );
    line( 88, std::string( state.effect_option == 0 ? "> " : "  " ) + "None" );
    line( 108,
          std::string( state.effect_option == 1 ? "> " : "  " ) + "Limiter" );
    line( 128, std::string( state.effect_option == 2 ? "> " : "  " ) +
                 "Compressor" );
    if ( show_controls )
      line( 220, "Up/Down: Choose  A: Add  B: Back" );
  } else if ( navigation.page() == Page::Limiter ) {
    line( 4, "Limiter" );
    line( 32, std::string( limiter_editing ? "* " : "> " ) +
                "Pre-gain: " + std::to_string( limiter_pre_gain ) + " dB" );
    auto meter = [&]( float x, const char * label, float value, float max_value,
                      const std::string & reading ) {
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ x, 82, 64, 104 };
      SDL_RenderFillRect( renderer, &background );
      const float height = std::clamp( value / max_value, 0.0f, 1.0f ) * 100;
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ x + 3, 183 - height, 58, height };
      SDL_RenderFillRect( renderer, &fill );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, x, 66, label );
      SDL_RenderDebugText( renderer, x, 194, reading.c_str() );
    };
    const float input_db = _effect_meter.input > 0
                             ? 20.0f * std::log10( _effect_meter.input )
                             : -60.0f;
    const float output_db = _effect_meter.output > 0
                              ? 20.0f * std::log10( _effect_meter.output )
                              : -60.0f;
    meter( 20, "INPUT", std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ), 1.0f,
           std::to_string( static_cast<int>( input_db ) ) + " dB" );
    meter( 128, "REDUCTION", _effect_meter.reduction_db, 24.0f,
           std::to_string( static_cast<int>( _effect_meter.reduction_db ) ) +
             " dB" );
    meter( 236, "OUTPUT", std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ),
           1.0f, std::to_string( static_cast<int>( output_db ) ) + " dB" );
    if ( show_controls )
      line( 220, limiter_editing ? "L/R: 1 dB  U/D: 5 dB  A: Done  B: Back"
                                 : "A: Edit pre-gain  B: Effects" );
  } else if ( navigation.page() == Page::Compressor ) {
    line( 4, "Compressor" );
    const std::array<std::string, 6> parameters{
      "Pre-gain: " + std::to_string( limiter_pre_gain ) + " dB",
      "Threshold: " + std::to_string( compressor_settings.threshold_db ) +
        " dB",
      "Ratio: " + std::to_string( compressor_settings.ratio_tenths / 10 ) +
        "." + std::to_string( compressor_settings.ratio_tenths % 10 ) + ":1",
      "Attack: " + std::to_string( compressor_settings.attack_ms ) + " ms",
      "Release: " + std::to_string( compressor_settings.release_ms ) + " ms",
      "Post-gain: " + std::to_string( compressor_settings.post_gain_db ) +
        " dB" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 28.0f + i * 14,
            std::string( compressor_parameter == static_cast<int>( i )
                           ? ( compressor_editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    const float input_db = _effect_meter.input > 0
                             ? 20.0f * std::log10( _effect_meter.input )
                             : -60.0f;
    const float output_db = _effect_meter.output > 0
                              ? 20.0f * std::log10( _effect_meter.output )
                              : -60.0f;
    const std::array<std::string, 3> labels{ "INPUT", "REDUCTION", "OUTPUT" };
    const std::array<float, 3> meter_values{
      std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ),
      std::clamp( _effect_meter.reduction_db / 24.0f, 0.0f, 1.0f ),
      std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ) };
    const std::array<int, 3> meter_db{
      static_cast<int>( input_db ),
      static_cast<int>( _effect_meter.reduction_db ),
      static_cast<int>( output_db ) };
    for ( size_t i = 0; i < labels.size(); ++i ) {
      const float y = 122.0f + i * 24;
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ 86, y, 150 * meter_values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      if ( i == 0 ) {
        const float threshold_x =
          86 + std::clamp( ( compressor_settings.threshold_db + 60 ) / 66.0f,
                           0.0f, 1.0f ) *
                 150;
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
        SDL_RenderLine( renderer, threshold_x, y - 2, threshold_x, y + 12 );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( meter_db[i] ) + " dB" ).c_str() );
    }
    if ( show_controls )
      line( 220, compressor_editing ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                                    : "U/D: Parameter  A: Edit  B: Effects" );
  } else
    line( 110, navigation.title() );
  if ( menu != Menu::None ) {
    const bool name_keyboard_menu =
      menu == Menu::SaveProject || menu == Menu::RenameSoundmaker;
    const bool soundmaker_menu = menu == Menu::Page &&
                                 navigation.page() == Page::Soundmaker &&
                                 has_soundmaker;
    menu_box( renderer, 50,
              menu == Menu::Global ? 128
              : name_keyboard_menu ? 190
              : soundmaker_menu    ? 190
                                   : 150 );
    if ( menu == Menu::ConfirmDelete ) {
      line( 70, "Confirm deletion" );
      line( 100, delete_prompt );
      if ( show_controls )
        line( 150, "A: Delete   B: Cancel" );
    } else if ( menu == Menu::Global ) {
      line( 70, "Global menu  " + system_usage() );
      const char * items[] = { "Settings", "Save project", "New project",
                               "Quit", "Start screen" };
      for ( int i = 0; i < 5; ++i )
        line( 88.0f + i * 16,
              std::string( menu_item == i ? "> " : "  " ) + items[i] );
    } else if ( menu == Menu::Settings ) {
      line( 70, "Settings" );
      settings_menu(
        renderer,
        { std::string( "Show controls: " ) + ( show_controls ? "On" : "Off" ) },
        menu_item, menu_editing, show_controls );
    } else if ( name_keyboard_menu ) {
      line( 56,
            menu == Menu::SaveProject ? "Save project" : "Rename soundmaker" );
      line( 76, "Name: " + save_name );
      for ( size_t row = 0; row < 5; ++row ) {
        std::string keys( row == 2 ? "  " : row == 3 ? "    " : "" );
        for ( size_t column = 0; column < NameKeyboard::column_count( row );
              ++column ) {
          const std::string key =
            NameKeyboard::label( row, column, keyboard_uppercase );
          if ( row == keyboard_row && column == keyboard_column )
            keys += "[" + key + "]";
          else
            keys += key + " ";
          if ( column + 1 < NameKeyboard::column_count( row ) )
            keys += " ";
        }
        line( 96 + row * 16, keys );
      }
      if ( show_controls )
        line( 180, "A: Type   B: Erase   X: Apply   Y: Cancel" );
      line( 198, save_error );
    } else if ( menu == Menu::QuitProject ) {
      line( 70, "Quit Samplerboy?" );
      const char * choices[] = { "Save and quit", "Quit without saving",
                                 "Cancel" };
      for ( int i = 0; i < 3; ++i )
        line( 96.0f + i * 16.0f,
              std::string( menu_item == i ? "> " : "  " ) + choices[i] );
      if ( show_controls )
        line( 150, "A: Select   B: Back" );
    } else {
      line( 70, std::string( navigation.title() ) + " menu" );
      if ( navigation.page() == Page::FileExplorer ) {
        const char * names[] = { "Alphabetical", "Created", "Updated",
                                 "Random" };
        settings_menu(
          renderer,
          { std::string( "Sort: " ) +
              names[static_cast<int>( explorer.sort() )],
            std::string( "Direction: " ) +
              ( explorer.descending() ? "Descending" : "Ascending" ),
            explorer.is_favorite() ? "Remove current dir from favorites"
                                   : "Add current dir to favorites" },
          menu_item, menu_editing, show_controls );
      } else if ( navigation.page() == Page::Sequencer ) {
        settings_menu(
          renderer,
          { "Tempo: " + std::to_string( sequence.tempo ) + " BPM",
            std::string( "Snap: " ) + snap_options[sequence_snap].label,
            "Length: " + std::to_string( sequence.bars ) +
              ( sequence.bars == 1 ? " bar" : " bars" ),
            std::string( "X audition: " ) +
              ( sequence.gated_audition ? "Gated" : "Play/Stop" ),
            "New sequence",
            sequence.count > 1
              ? "Delete sequence " + std::to_string( sequence.index + 1 )
              : "Delete sequence (keep one)" },
          menu_item, menu_editing, show_controls, true );
      } else if ( navigation.page() == Page::EffectsMixer ) {
        line( 96, std::string( menu_item == 0 ? "> " : "  " ) +
                    ( track_gains.size() < 64
                        ? "Add track (" + std::to_string( track_gains.size() ) +
                            "/64)"
                        : "Maximum tracks (64/64)" ) );
        line( 112, std::string( menu_item == 1 ? "> " : "  " ) +
                     ( track_gains.size() <= 1 ? "Delete track (keep one)"
                       : mixer_item < static_cast<int>( track_gains.size() )
                         ? "Delete track " + std::to_string( mixer_item + 1 )
                         : "Delete track (select one)" ) );
      } else if ( navigation.page() == Page::Soundmaker && has_soundmaker ) {
        line( 96, std::string( menu_item == 0 ? ( menu_editing ? "* " : "> " )
                                              : "  " ) +
                    "Track: " + std::to_string( routed_track + 1 ) );
        if ( state.multisampler ) {
          line( 112,
                std::string( menu_item == 1 ? "> " : "  " ) + "Add sample" );
          line( 128,
                std::string( menu_item == 2 ? "> " : "  " ) + "Time Stretch" );
          line( 144, std::string( menu_item == 3 ? "> " : "  " ) +
                       "Rename: " + soundmaker_name );
          line( 160, std::string( menu_item == 4 ? "> " : "  " ) +
                       "Delete soundmaker" );
        } else {
          const bool main_sampler = sampler && sampler->chop_index() == 0;
          const int link_item = main_sampler ? 3 : 2;
          const int poly_item = sampler ? link_item + 1 : 1;
          const int stretch_page_item = poly_item + 1;
          const int cherry_item = stretch_page_item + 1;
          const int extract_chop_item =
            sampler && !main_sampler ? cherry_item + 1 : -1;
          const int delete_chop_item =
            sampler && !main_sampler ? cherry_item + 2 : -1;
          const int delete_all_chops_item = sampler && sampler->chop_count()
                                              ? cherry_item + 1 +
                                                  ( extract_chop_item >= 0 ) +
                                                  ( delete_chop_item >= 0 )
                                              : -1;
          const int rename_item = cherry_item + 1 + ( extract_chop_item >= 0 ) +
                                  ( delete_chop_item >= 0 ) +
                                  ( delete_all_chops_item >= 0 );
          const int delete_item = rename_item + 1;
          std::vector<std::pair<int, std::string>> items{
            { 0, "Track: " + std::to_string( routed_track + 1 ) } };
          if ( sampler ) {
            items.emplace_back(
              1, "Group: " + ( sampler_group ? std::to_string( sampler_group )
                                             : "None" ) );
            if ( main_sampler )
              items.emplace_back( 2,
                                  group_edit ? "Chop: Single only" : "Chop" );
            items.emplace_back(
              link_item,
              group_edit
                ? "Link chops: Single only"
                : "Link chops: " +
                    std::string( sampler->chop_link() ? "On" : "Off" ) );
          }
          items.emplace_back(
            poly_item,
            "Voices: " + std::string( sound.polyphonic() ? "Poly" : "Mono" ) );
          items.emplace_back( stretch_page_item, "Time Stretch" );
          items.emplace_back( cherry_item, "Cherry Pick" );
          if ( extract_chop_item >= 0 )
            items.emplace_back( extract_chop_item, "Extract chop" );
          if ( delete_chop_item >= 0 )
            items.emplace_back( delete_chop_item, "Delete chop" );
          if ( delete_all_chops_item >= 0 )
            items.emplace_back( delete_all_chops_item, "Delete all chops" );
          items.emplace_back( rename_item, "Rename: " + soundmaker_name );
          items.emplace_back( delete_item, "Delete soundmaker" );
          for ( size_t row = 0; row < items.size(); ++row ) {
            const int id = items[row].first;
            const bool disabled =
              sampler && group_edit && ( id == 2 || id == link_item );
            const bool editable = id == 0 || ( sampler && id == 1 ) ||
                                  ( sampler && id == link_item ) ||
                                  id == poly_item;
            if ( disabled )
              SDL_SetRenderDrawColor( renderer, 125, 130, 140, 255 );
            line( 96.0f + row * 16,
                  std::string( !disabled && menu_item == id
                                 ? ( editable && menu_editing ? "* " : "> " )
                                 : "  " ) +
                    items[row].second );
            if ( disabled )
              SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
          }
        }
      } else if ( navigation.page() == Page::Chop && has_soundmaker &&
                  sampler ) {
        const char * modes[] = { "Lazy", "Equal", "Transient" };
        std::vector<std::string> items{ std::string( "Method: " ) +
                                        modes[static_cast<int>( chop_mode )] };
        if ( chop_mode == ChopMode::Lazy ) {
          items.push_back( chop_markers.empty() ? "Start Lazy chop"
                                                : "Edit Lazy chops" );
          if ( !chop_markers.empty() )
            items.push_back( "Apply chops" );
        } else {
          items.push_back( "Regions: " + std::to_string( chop_count ) );
          items.push_back( "Apply chops" );
        }
        settings_menu( renderer, items, menu_item, menu_editing,
                       show_controls );
      } else
        line( 96, "No options" );
    }
    if ( show_controls && menu != Menu::SaveProject &&
         menu != Menu::RenameSoundmaker && menu != Menu::QuitProject ) {
      const bool main_sampler = sampler && sampler->chop_index() == 0;
      const int link_item = main_sampler ? 3 : 2;
      const int poly_item = sampler ? link_item + 1 : 1;
      const int stretch_page_item = state.multisampler ? 2 : poly_item + 1;
      const int cherry_item = state.multisampler ? -1 : stretch_page_item + 1;
      const bool soundmaker_edit_item =
        navigation.page() == Page::Soundmaker &&
        ( menu_item == 0 || ( sampler && menu_item == 1 ) ||
          ( sampler && !group_edit && menu_item == link_item ) ||
          ( !state.multisampler && menu_item == poly_item ) );
      const int extract_chop_item =
        sampler && !main_sampler ? cherry_item + 1 : -1;
      const int delete_chop_item =
        sampler && !main_sampler ? cherry_item + 2 : -1;
      const int delete_all_chops_item = sampler && sampler->chop_count()
                                          ? cherry_item + 1 +
                                              ( extract_chop_item >= 0 ) +
                                              ( delete_chop_item >= 0 )
                                          : -1;
      const int rename_soundmaker_item =
        state.multisampler
          ? 3
          : cherry_item + 1 + ( extract_chop_item >= 0 ) +
              ( delete_chop_item >= 0 ) + ( delete_all_chops_item >= 0 );
      const int delete_soundmaker_item = rename_soundmaker_item + 1;
      line( soundmaker_menu        ? 220
            : menu == Menu::Global ? 176
                                   : 184,
            menu == Menu::ConfirmDelete               ? "A: Delete   B: Cancel"
            : navigation.page() == Page::EffectsMixer ? "A: Select   B: Back"
            : navigation.page() == Page::Soundmaker &&
                menu_item == delete_chop_item
              ? "A: Delete   B: Back"
            : navigation.page() == Page::Soundmaker &&
                menu_item == delete_all_chops_item
              ? "A: Delete   B: Back"
            : navigation.page() == Page::Chop && menu_item == 2 &&
                !( chop_mode == ChopMode::Lazy && chop_markers.empty() )
              ? "A: Apply   B: Back"
            : navigation.page() == Page::Chop
              ? ( menu_editing ? "A: Done  Left/Right: Change"
                               : "A: Edit  Up/Down: Select" )
            : navigation.page() == Page::Soundmaker &&
                menu_item == delete_soundmaker_item
              ? "A: Select   B: Back"
            : navigation.page() == Page::Soundmaker &&
                menu_item == rename_soundmaker_item
              ? "A: Rename   B: Back"
            : soundmaker_menu && sampler && sampler->chop_index() == 0 &&
                menu_item == 2
              ? ( group_edit ? "Group edit: Chop disabled"
                             : "A: Open Chop   B: Back" )
            : soundmaker_edit_item
              ? ( menu_editing ? "A: Done  Left/Right: Fine  Up/Down: Coarse"
                               : "A: Edit  Up/Down: Select" )
              : "B: Back" );
    }
  }
  if ( show_controls )
    line( 231, "Keys: WASD J/K/L/; U/I/O/P ,/." );
  SDL_SetRenderScale( renderer, 1, 1 );
  SDL_RenderPresent( renderer );
}
