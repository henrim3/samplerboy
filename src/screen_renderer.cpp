#include "screen_renderer.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cmath>

static void menu_box( SDL_Renderer * renderer, float y, float height ) {
  SDL_FRect box{ 16, y, 288, height };
  SDL_SetRenderDrawColor( renderer, 50, 60, 75, 255 );
  SDL_RenderFillRect( renderer, &box );
  SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
}

static void soundmaker_choices( SDL_Renderer * renderer, bool sampler_choice,
                                const char * footer, bool show_controls ) {
  SDL_RenderDebugText( renderer, 24, 88,
                       sampler_choice ? "  Audio" : "> Audio" );
  SDL_RenderDebugText( renderer, 24, 100,
                       sampler_choice ? "> Sampler" : "  Sampler" );
  if ( show_controls )
    SDL_RenderDebugText( renderer, 24, 120, footer );
}

void ScreenRenderer::draw( SDL_Renderer * renderer, Navigation & navigation,
                           FileExplorer & explorer, AudioSoundmaker & sound,
                           WaveformView & view, const std::string & message,
                           SamplerSoundmaker * sampler,
                           const ScreenState & state ) {
  const auto & [item, chop_count, menu_item, editing, popup, sampler_choice,
                sound_menu, has_soundmaker, chop_edit, menu_editing,
                show_controls, sequence_row, sequence_column, sequence_zoom,
                sequence_snap, menu, sequence, save_name, save_error, save_char,
                mixer_item, track_db, master_db, mixer_levels] = state;
  auto decay = []( float old_value, float new_value ) {
    return std::max( new_value, old_value * 0.90f );
  };
  _meter.track_left = decay( _meter.track_left, mixer_levels.track_left );
  _meter.track_right = decay( _meter.track_right, mixer_levels.track_right );
  _meter.master_left = decay( _meter.master_left, mixer_levels.master_left );
  _meter.master_right = decay( _meter.master_right, mixer_levels.master_right );
  WaveformView display_view = view;
  if ( sound.frames() && navigation.page() == Page::Soundmaker ) {
    if ( item < 2 )
      view.follow( item == 0 ? sound.start() : sound.end() );
    display_view = view;
    if ( item >= 2 )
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
  SDL_SetRenderScale( renderer, 2, 2 );
  auto line = [&]( float y, const std::string & text ) {
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  if ( navigation.page() == Page::FileExplorer ) {
    line( 4, "File Explorer" );
    auto path = explorer.path().u8string();
    if ( path.size() > 39 )
      path = "..." + path.substr( path.size() - 36 );
    line( 16, path );
    const auto & entries = explorer.entries();
    const size_t visible = show_controls ? 14 : 16;
    size_t start =
      explorer.selected() >= visible ? explorer.selected() - visible + 1 : 0;
    for ( size_t i = start; i < entries.size() && i < start + visible; ++i ) {
      std::error_code error;
      line( 30.0f + static_cast<float>( i - start ) * 12,
            std::string( i == explorer.selected() ? "> " : "  " ) +
              ( entries[i].is_directory( error ) ? "[D] " : "    " ) +
              entries[i].path().filename().u8string() );
    }
    if ( entries.empty() )
      line( 30, "(empty)" );
    if ( popup ) {
      menu_box( renderer, 80, 70 );
      soundmaker_choices( renderer, sampler_choice, "A: Load   B: Cancel",
                          show_controls );
    }
    line( show_controls ? 202 : 220,
          message.empty() ? explorer.message() : message );
    if ( show_controls )
      line( 220, "Up/Down  A: Open  B: Back" );
  } else if ( navigation.page() == Page::Soundmaker ) {
    line( 4, !has_soundmaker ? "No soundmaker"
             : sampler ? ( sampler->chop_index()
                             ? "Sampler - Chop " +
                                 std::to_string( sampler->chop_index() ) + "/" +
                                 std::to_string( sampler->chop_count() )
                             : "Sampler - Main" )
                       : "Audio Soundmaker" );
    if ( sound.frames() ) {
      for ( size_t x = 0; x < _peaks.size(); ++x ) {
        float peak = std::min( _peaks[x], 1.0f );
        SDL_RenderLine( renderer, static_cast<float>( x + 4 ), 67 - peak * 45,
                        static_cast<float>( x + 4 ), 67 + peak * 45 );
      }
      if ( sampler && sampler->chop_index() == 0 ) {
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
        for ( const auto & chop : sampler->chops() ) {
          for ( size_t frame : { chop.first, chop.second } ) {
            if ( frame < display_view.begin() ||
                 frame > display_view.begin() + display_view.length() )
              continue;
            float x =
              4.0f + 311.0f *
                       static_cast<float>( frame - display_view.begin() ) /
                       static_cast<float>( display_view.length() );
            SDL_RenderLine( renderer, x, 20, x, 114 );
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
        SDL_RenderLine( renderer, x, 20, x, 114 );
        SDL_RenderDebugText(
          renderer, start ? std::min( x, 307.0f ) : std::max( 4.0f, x - 8.0f ),
          start ? 20 : 106, start ? "S" : "E" );
      };
      marker( sound.start(), true );
      marker( sound.end(), false );
      if ( sequence.sample_playing &&
           sequence.sample_position >= display_view.begin() &&
           sequence.sample_position <=
             display_view.begin() + display_view.length() ) {
        float x = 4.0f + 311.0f *
                           static_cast<float>( sequence.sample_position -
                                               display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer, 100, 200, 255, 255 );
        SDL_RenderLine( renderer, x, 20, x, 114 );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      line( 126, message );
      line( 146, std::string( item == 0 ? ( editing ? "* " : "> " ) : "  " ) +
                   "Start: " + std::to_string( sound.start() ) );
      line( 162, std::string( item == 1 ? ( editing ? "* " : "> " ) : "  " ) +
                   "End:   " + std::to_string( sound.end() ) );
      line( 178, std::string( item == 2 ? ( editing ? "* " : "> " ) : "  " ) +
                   "Mode:  " + ( sound.gated() ? "Gated" : "One shot" ) );
      line( 194, std::string( item == 3 ? ( editing ? "* " : "> " ) : "  " ) +
                   "Pitch: " + std::to_string( sound.pitch() ) + " semitones" );
      if ( show_controls )
        line( 220, "A: Edit  X: Play" );
    } else {
      line( 120, "Load audio in File Explorer" );
    }
    SDL_RenderDebugText( renderer, 284, 220,
                         sequence.playing ? "PLAY" : "STOP" );
    if ( sound_menu ) {
      menu_box( renderer, 80, 70 );
      soundmaker_choices( renderer, sampler_choice, "A: Select  B: Back",
                          show_controls );
    }
  } else if ( navigation.page() == Page::Sequencer ) {
    line( 4, std::string( "Sequencer " ) +
               ( sequence.playing ? "PLAY" : "STOP" ) + "  " +
               std::to_string( sequence.tempo ) + " BPM" );
    size_t first_col = sequence_column / sequence_zoom * sequence_zoom;
    line( 20, "    Bar " + std::to_string( sequence_column / 64 + 1 ) +
                "  Beat " +
                std::to_string( ( sequence_column / 16 ) % 4 + 1 ) );
    const size_t visible = show_controls ? 10 : 13;
    size_t first = sequence_row >= visible ? sequence_row - visible + 1 : 0;
    float grid_bottom = show_controls ? 178 : 220;
    const float cell = 280.0f / static_cast<float>( sequence_zoom );
    size_t loop_end = static_cast<size_t>( sequence.bars ) * 64;
    if ( loop_end < first_col + sequence_zoom ) {
      size_t muted_begin = std::max( loop_end, first_col );
      SDL_FRect outside{
        36.0f + static_cast<float>( muted_begin - first_col ) * cell, 30.0f,
        static_cast<float>( first_col + sequence_zoom - muted_begin ) * cell,
        grid_bottom - 30.0f };
      SDL_SetRenderDrawColor( renderer, 15, 18, 24, 255 );
      SDL_RenderFillRect( renderer, &outside );
    }
    for ( size_t col = first_col; col <= first_col + sequence_zoom; ++col ) {
      const size_t snap = snap_options[sequence_snap].ticks;
      if ( col % 16 != 0 && ( col % snap != 0 || snap * cell < 4 ) )
        continue;
      bool measure = col % 64 == 0;
      bool beat = col % 16 == 0;
      SDL_SetRenderDrawColor( renderer,
                              measure ? 160
                              : beat  ? 75
                                      : 45,
                              measure ? 160
                              : beat  ? 85
                                      : 50,
                              measure ? 170
                              : beat  ? 100
                                      : 60,
                              255 );
      float x = 36.0f + static_cast<float>( col - first_col ) * cell;
      SDL_RenderLine( renderer, x, 30, x, grid_bottom );
    }
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    for ( size_t row = first; row < sequence.rows && row < first + visible;
          ++row ) {
      std::string label = ( row == sequence_row ? ">" : " " );
      label +=
        sampler && sampler->chop_count() ? std::to_string( row + 1 ) : "A";
      line( 35.0f + static_cast<float>( row - first ) * 14, label );
      for ( size_t col = 0; col < AudioSoundmaker::sequence_length; ++col ) {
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
      line( 204, "A: Place/Delete  L1/L2: Zoom" );
    }
  } else if ( navigation.page() == Page::EffectsMixer ) {
    line( 4, "Mixer" );
    SDL_RenderDebugText( renderer, 36, 24,
                         mixer_item == 0 ? "> TRACK" : "  TRACK" );
    SDL_RenderDebugText( renderer, 180, 24,
                         mixer_item == 1 ? "> MASTER" : "  MASTER" );
    SDL_RenderDebugText( renderer, 36, 38,
                         has_soundmaker ? ( sampler ? "Sampler" : "Audio" )
                                        : "No track" );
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
    draw_meter( 52, _meter.track_left );
    draw_meter( 72, _meter.track_right );
    draw_meter( 196, _meter.master_left );
    draw_meter( 216, _meter.master_right );
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    SDL_RenderDebugText( renderer, 56, 180, "L  R" );
    SDL_RenderDebugText( renderer, 200, 180, "L  R" );
    SDL_RenderDebugText(
      renderer, 36, 194,
      ( "Gain: " + std::to_string( track_db ) + " dB" ).c_str() );
    SDL_RenderDebugText(
      renderer, 180, 194,
      ( "Gain: " + std::to_string( master_db ) + " dB" ).c_str() );
    if ( show_controls )
      line( 220, "Left/Right: Track  Up/Down: Gain" );
  } else
    line( 110, navigation.title() );
  if ( menu != Menu::None ) {
    menu_box( renderer, 50, 150 );
    if ( menu == Menu::Global ) {
      line( 70, "Global menu" );
      for ( size_t i = 0; i < pages.size(); ++i )
        line(
          88.0f + i * 16.0f,
          std::string( i == static_cast<size_t>( menu_item ) ? "> " : "  " ) +
            page_title( pages[i] ) );
      line( 88.0f + pages.size() * 16.0f,
            std::string(
              menu_item == static_cast<int>( pages.size() ) ? "> " : "  " ) +
              "Settings" );
      line( 88.0f + ( pages.size() + 1 ) * 16.0f,
            std::string( menu_item == static_cast<int>( pages.size() ) + 1
                           ? "> "
                           : "  " ) +
              "Save project" );
    } else if ( menu == Menu::Settings ) {
      line( 70, "Settings" );
      line( 96, std::string( menu_editing ? "* Show controls: "
                                          : "> Show controls: " ) +
                  ( show_controls ? "On" : "Off" ) );
      if ( show_controls )
        line( 145, menu_editing ? "A/B: Done  Left/Right: Change"
                                : "A: Edit  Up/Down: Select" );
    } else if ( menu == Menu::SaveProject ) {
      const std::string chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-";
      line( 56, "Save project" );
      line( 76, "Name: " + save_name );
      line( 94, std::string( "Character: [" ) + chars[save_char] + "]" );
      if ( show_controls ) {
        line( 112, "D-pad: Choose   A: Add   B: Erase" );
        line( 126, "X: Save   Y: Cancel" );
      }
      line( 150, save_error );
    } else {
      line( 70, std::string( navigation.title() ) + " menu" );
      if ( navigation.page() == Page::FileExplorer ) {
        const char * names[] = { "Alphabetical", "Created", "Updated",
                                 "Random" };
        line( 96, std::string( menu_item == 0 ? ( menu_editing ? "* " : "> " )
                                              : "  " ) +
                    "Sort: " + names[static_cast<int>( explorer.sort() )] );
        line( 112, std::string( menu_item == 1 ? ( menu_editing ? "* " : "> " )
                                               : "  " ) +
                     "Direction: " +
                     ( explorer.descending() ? "Descending" : "Ascending" ) );
        if ( show_controls )
          line( 145, menu_editing ? "A/B: Done  Left/Right: Change"
                                  : "A: Edit  Up/Down: Select" );
      } else if ( navigation.page() == Page::Sequencer ) {
        line( 96, std::string( menu_item == 0 ? ( menu_editing ? "* " : "> " )
                                              : "  " ) +
                    "Tempo: " + std::to_string( sequence.tempo ) + " BPM" );
        line( 112, std::string( menu_item == 1 ? ( menu_editing ? "* " : "> " )
                                               : "  " ) +
                     "Snap: " + snap_options[sequence_snap].label );
        line( 128, std::string( menu_item == 2 ? ( menu_editing ? "* " : "> " )
                                               : "  " ) +
                     "Length: " + std::to_string( sequence.bars ) +
                     ( sequence.bars == 1 ? " bar" : " bars" ) );
        if ( show_controls )
          line( 145, menu_editing ? "A/B: Done  Left/Right: Change"
                                  : "A: Edit  Up/Down: Select" );
      } else if ( navigation.page() == Page::Soundmaker && has_soundmaker ) {
        line( 96, std::string( menu_item == 0 ? "> " : "  " ) +
                    "Switch soundmaker" );
        if ( sampler && sampler->chop_index() == 0 )
          line( 112, std::string( menu_item == 1 ? ( chop_edit ? "* " : "> " )
                                                 : "  " ) +
                       "Chop: " + std::to_string( chop_count ) +
                       ( chop_edit && show_controls ? "  A: Apply" : "" ) );
      } else
        line( 96, "No options" );
    }
    if ( show_controls && menu != Menu::SaveProject )
      line( 184, "B: Back" );
  }
  if ( show_controls )
    line( 231, "Keys: WASD J/K/L/; U/I/O/P ,/." );
  SDL_SetRenderScale( renderer, 1, 1 );
  SDL_RenderPresent( renderer );
}
