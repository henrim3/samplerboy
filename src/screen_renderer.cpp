#include "screen_renderer.h"
#include <algorithm>
#include <cmath>

void ScreenRenderer::draw( SDL_Renderer * renderer, Navigation & navigation,
                           FileExplorer & explorer, AudioSoundmaker & sound,
                           WaveformView & view, int item, bool editing,
                           bool popup, const std::string & message ) {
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
    auto path = explorer.path().string();
    if ( path.size() > 39 )
      path = "..." + path.substr( path.size() - 36 );
    line( 16, path );
    const auto & entries = explorer.entries();
    size_t start = explorer.selected() >= 14 ? explorer.selected() - 13 : 0;
    for ( size_t i = start; i < entries.size() && i < start + 14; ++i ) {
      std::error_code error;
      line( 30.0f + static_cast<float>( i - start ) * 12,
            std::string( i == explorer.selected() ? "> " : "  " ) +
              ( entries[i].is_directory( error ) ? "[D] " : "    " ) +
              entries[i].path().filename().string() );
    }
    if ( entries.empty() )
      line( 30, "(empty)" );
    if ( popup ) {
      SDL_FRect box{ 16, 80, 288, 54 };
      SDL_SetRenderDrawColor( renderer, 50, 60, 75, 255 );
      SDL_RenderFillRect( renderer, &box );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, 24, 88, "Load to audio soundmaker" );
      SDL_RenderDebugText( renderer, 24, 108, "A: Load   B: Cancel" );
    }
    line( 202, message.empty() ? explorer.message() : message );
    line( 220, "Up/Down  A: Open  B: Back" );
  } else if ( navigation.page() == Page::Soundmaker ) {
    line( 4, "Audio Soundmaker" );
    if ( sound.frames() ) {
      for ( size_t x = 0; x < _peaks.size(); ++x ) {
        float peak = std::min( _peaks[x], 1.0f );
        SDL_RenderLine( renderer, static_cast<float>( x + 4 ), 67 - peak * 45,
                        static_cast<float>( x + 4 ), 67 + peak * 45 );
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
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      line( 126, message );
      line( 146, std::string( item == 0 ? ( editing ? "* " : "> " ) : "  " ) +
                   "Start: " + std::to_string( sound.start() ) );
      line( 162, std::string( item == 1 ? ( editing ? "* " : "> " ) : "  " ) +
                   "End:   " + std::to_string( sound.end() ) );
      line( 178, std::string( item == 2 ? ( editing ? "* " : "> " ) : "  " ) +
                   "Mode:  " + ( sound.gated() ? "Gated" : "One shot" ) );
      line( 204, item < 2 ? "L1: Zoom out  L2: Zoom in"
                          : "Waveform: selected range" );
      line( 220, "A: Edit  X: Play" );
    } else
      line( 120, "Load a WAV in File Explorer" );
  } else
    line( 110, navigation.title() );
  line( 231, "Keys: WASD J/K/L/; U/I/O/P" );
  SDL_SetRenderScale( renderer, 1, 1 );
  SDL_RenderPresent( renderer );
}
