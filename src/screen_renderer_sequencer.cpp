#include "chop_grid_layout.h"
#include "screen_renderer_pages.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cmath>

void draw_sequencer_screen( SDL_Renderer * renderer, const ScreenState & state,
                            SamplerSoundmaker * sampler,
                            size_t first_sequence_row ) {
  if ( state.sequence.step_edit && sampler ) {
    const size_t count = sampler->chop_count();
    const size_t columns = chop_grid_column_count( count );
    const size_t rows = ( count + columns - 1 ) / columns;
    const size_t grid_width =
      columns * ( chop_grid_cell_size + chop_grid_gap ) - chop_grid_gap;
    const size_t grid_height =
      rows ? rows * ( chop_grid_cell_size + chop_grid_gap ) - chop_grid_gap : 0;
    const size_t left = ( 320 - grid_width ) / 2;
    const size_t top = 38 + ( 168 - grid_height ) / 2;
    const size_t column = state.sequence.step_edit_column;
    const size_t bar = column / AudioSoundmaker::ticks_per_bar + 1;
    const size_t beat = column % AudioSoundmaker::ticks_per_bar /
                          AudioSoundmaker::ticks_per_beat +
                        1;
    const size_t selected = static_cast<size_t>(
      std::count( state.sequence.step_edit_chops.begin(),
                  state.sequence.step_edit_chops.end(), true ) );
    SDL_RenderDebugText( renderer, 4, 4,
                         ( "Step Edit  Bar " + std::to_string( bar ) +
                           " Beat " + std::to_string( beat ) )
                           .substr( 0, 39 )
                           .c_str() );
    SDL_RenderDebugText(
      renderer, 4, 18,
      ( std::to_string( selected ) + " chops selected" ).c_str() );
    const auto & positions = state.sequence.sample_positions;
    for ( size_t index = 0; index < count; ++index ) {
      const size_t row = index / columns;
      const size_t grid_column = index % columns;
      const auto & region = sampler->chops()[index];
      const bool playing = std::any_of(
        positions.begin(), positions.end(), [&]( size_t position ) {
          return position >= region.first && position < region.second;
        } );
      const bool chosen = index < state.sequence.step_edit_chops.size() &&
                          state.sequence.step_edit_chops[index];
      SDL_FRect tile{
        static_cast<float>( left + grid_column *
                                     ( chop_grid_cell_size + chop_grid_gap ) ),
        static_cast<float>( top +
                            row * ( chop_grid_cell_size + chop_grid_gap ) ),
        static_cast<float>( chop_grid_cell_size ),
        static_cast<float>( chop_grid_cell_size ) };
      draw_color( renderer, playing  ? ThemeColor::AccentStrong
                            : chosen ? ThemeColor::SelectionMuted
                                     : ThemeColor::SurfaceAlt );
      SDL_RenderFillRect( renderer, &tile );
      if ( index == state.sequence.step_edit_cursor )
        draw_contrasting_cursor( renderer, tile );
      draw_color( renderer, playing || chosen ? ThemeColor::Background
                                              : ThemeColor::Text );
      const std::string label = std::to_string( index + 1 );
      SDL_RenderDebugText( renderer, tile.x + 1, tile.y + 5, label.c_str() );
    }
    if ( state.show_controls ) {
      SDL_RenderDebugText( renderer, 4, 216,
                           "D-pad: Move  A: Toggle  X: Audition" );
      SDL_RenderDebugText( renderer, 4, 230,
                           "Y: All/Clear  B: Apply and return" );
    }
    return;
  }
  auto line = [&]( float y, const std::string & text ) {
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  line( 4, ( state.soundmaker_name.empty() ? "No soundmaker"
                                           : state.soundmaker_name ) +
             "  " +
             ( state.sequence.playing
                 ? state.play_indicator_visible ? "PLAY" : "    "
                 : "STOP" ) +
             "  " + std::to_string( state.sequence.tempo ) + " BPM" +
             ( state.sequence.count
                 ? "  Seq " + std::to_string( state.sequence.index + 1 ) + "/" +
                     std::to_string( state.sequence.count )
                 : "" ) );
  if ( state.sequence.record_count_in ) {
    const size_t beat = std::min<size_t>(
      4, state.sequence.record_count_in_step / AudioSoundmaker::ticks_per_beat +
           1 );
    line( 18, "COUNT IN  " + std::to_string( beat ) );
  } else if ( state.sequence.recording )
    line( 18, "RECORDING  X: Record cursor row" );
  size_t first_col =
    state.sequence_column / state.sequence_zoom * state.sequence_zoom;
  const size_t sequence_end =
    static_cast<size_t>( state.sequence.bars ) * AudioSoundmaker::ticks_per_bar;
  if ( state.sequence.follow_playhead && state.sequence.playing ) {
    const size_t max_first_col = sequence_end > state.sequence_zoom
                                   ? sequence_end - state.sequence_zoom
                                   : 0;
    const size_t playhead_first_col =
      state.sequence.play_step > state.sequence_zoom / 4
        ? state.sequence.play_step - state.sequence_zoom / 4
        : 0;
    first_col = std::min( playhead_first_col, max_first_col );
  }
  const float row_height = static_cast<float>( state.sequence_row_height );
  const float event_height = std::max( 1.0f, row_height - 5.0f );
  const float grid_bottom = state.show_controls ? 178.0f : 220.0f;
  const size_t visible =
    std::min( static_cast<size_t>( ( grid_bottom - 30.0f ) / row_height ),
              static_cast<size_t>( ( grid_bottom - 44.0f ) / row_height ) + 1 );
  const size_t first = first_sequence_row;
  const float cell = 280.0f / static_cast<float>( state.sequence_zoom );
  const float beat_width = cell * AudioSoundmaker::ticks_per_beat;
  const size_t label_interval = std::max<size_t>(
    1, static_cast<size_t>( std::ceil( 22.0f / beat_width ) ) );
  const size_t bar_interval = std::max<size_t>(
    1, static_cast<size_t>( std::ceil( 30.0f / ( beat_width * 4 ) ) ) );
  const size_t first_beat =
    ( first_col + AudioSoundmaker::ticks_per_beat - 1 ) /
    AudioSoundmaker::ticks_per_beat * AudioSoundmaker::ticks_per_beat;
  draw_color( renderer, ThemeColor::TextMuted );
  for ( size_t col = first_beat; col < first_col + state.sequence_zoom;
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
  draw_color( renderer, ThemeColor::Text );
  size_t loop_end = sequence_end;
  if ( loop_end < first_col + state.sequence_zoom ) {
    size_t muted_begin = std::max( loop_end, first_col );
    SDL_FRect outside{
      36.0f + static_cast<float>( muted_begin - first_col ) * cell, 30.0f,
      static_cast<float>( first_col + state.sequence_zoom - muted_begin ) *
        cell,
      grid_bottom - 30.0f };
    draw_color( renderer, ThemeColor::BackgroundRaised );
    SDL_RenderFillRect( renderer, &outside );
  }
  const size_t ticks_per_sixteenth = AudioSoundmaker::ticks_per_beat / 4;
  for ( size_t col = first_col; col <= first_col + state.sequence_zoom;
        ++col ) {
    const size_t snap = snap_options[state.sequence_snap].ticks;
    const bool beat = col % AudioSoundmaker::ticks_per_beat == 0;
    const bool sixteenth = col % ticks_per_sixteenth == 0;
    const bool emphasize_sixteenth = state.sequence_snap == 0 && sixteenth;
    if ( !beat && !emphasize_sixteenth &&
         ( col % snap != 0 || snap * cell < 4 ) )
      continue;
    bool measure = col % AudioSoundmaker::ticks_per_bar == 0;
    draw_color( renderer, measure               ? ThemeColor::BeatMeasure
                          : beat                ? ThemeColor::Beat
                          : emphasize_sixteenth ? ThemeColor::BeatSixteenth
                                                : ThemeColor::BeatMinor );
    float x = 36.0f + static_cast<float>( col - first_col ) * cell;
    SDL_RenderLine( renderer, x, 30, x, grid_bottom );
  }
  const size_t visible_rows =
    std::min( visible, state.sequence.rows > first ? state.sequence.rows - first
                                                   : size_t( 0 ) );
  draw_color( renderer, ThemeColor::SurfaceAlt );
  for ( size_t row_line = 0; row_line <= visible_rows; ++row_line ) {
    const float y = 30.0f + static_cast<float>( row_line ) * row_height;
    SDL_RenderLine( renderer, 36, y, 316, y );
  }
  for ( const auto & onion : state.sequence.onion_events ) {
    const size_t row = onion.row, start = onion.start, length = onion.length;
    if ( row < first || row >= first + visible ||
         start >= first_col + state.sequence_zoom ||
         start + length <= first_col )
      continue;
    const size_t begin = std::max( start, first_col );
    const size_t end =
      std::min( start + length, first_col + state.sequence_zoom );
    SDL_FRect event{
      36.0f + static_cast<float>( begin - first_col ) * cell,
      35.0f + static_cast<float>( row - first ) * row_height,
      std::max( 1.0f, static_cast<float>( end - begin ) * cell - 1 ),
      event_height };
    draw_color( renderer, ThemeColor::Grid );
    SDL_RenderFillRect( renderer, &event );
  }
  draw_color( renderer, ThemeColor::Text );
  for ( size_t row = first; row < state.sequence.rows && row < first + visible;
        ++row ) {
    std::string label = ( row == state.sequence_row ? ">" : " " );
    label += !state.sequence.row_names[row].empty()
               ? state.sequence.row_names[row]
               : ( sampler && sampler->chop_count() ? std::to_string( row + 1 )
                                                    : "A" );
    line( 35.0f + static_cast<float>( row - first ) * row_height, label );
    for ( size_t col = first_col;
          col < std::min( first_col + state.sequence_zoom,
                          state.sequence.steps[row].size() );
          ++col ) {
      size_t length = state.sequence.steps[row][col];
      if ( !length || col >= first_col + state.sequence_zoom ||
           col + length <= first_col )
        continue;
      size_t begin = std::max( col, first_col );
      size_t end = std::min( col + length, first_col + state.sequence_zoom );
      SDL_FRect event{
        36.0f + static_cast<float>( begin - first_col ) * cell,
        35.0f + static_cast<float>( row - first ) * row_height,
        std::max( 1.0f, static_cast<float>( end - begin ) * cell - 1 ),
        event_height };
      const bool selected =
        std::find( state.sequence.selected_events.begin(),
                   state.sequence.selected_events.end(),
                   std::pair<size_t, size_t>{ row, col } ) !=
        state.sequence.selected_events.end();
      draw_color( renderer, selected ? ThemeColor::Selection
                                     : ThemeColor::SelectionMuted );
      SDL_RenderFillRect( renderer, &event );
    }
    draw_color( renderer, ThemeColor::Text );
  }
  if ( !state.sequence.rows )
    line( 55, "No soundmakers - load a WAV" );
  if ( state.sequence.playing && state.sequence.play_step >= first_col &&
       state.sequence.play_step < first_col + state.sequence_zoom ) {
    float x =
      36.0f + static_cast<float>( state.sequence.play_step - first_col ) * cell;
    draw_color( renderer, ThemeColor::Accent );
    SDL_RenderLine( renderer, x, 30, x, grid_bottom );
  }
  const bool cursor_visible =
    state.sequence.rows && state.sequence_column >= first_col &&
    state.sequence_column < first_col + state.sequence_zoom;
  if ( cursor_visible && !state.sequence.marquee ) {
    SDL_FRect cursor{
      36.0f + static_cast<float>( state.sequence_column - first_col ) * cell,
      34.0f + static_cast<float>( state.sequence_row - first ) * row_height,
      std::max( 4.0f, cell * snap_options[state.sequence_snap].ticks ),
      std::max( 1.0f, row_height - 3.0f ) };
    draw_contrasting_cursor( renderer, cursor );
  }
  if ( state.sequence.marquee ) {
    const size_t marquee_first_row =
      std::min( state.sequence.marquee_row, state.sequence_row );
    const size_t marquee_last_row =
      std::max( state.sequence.marquee_row, state.sequence_row );
    const size_t marquee_first_column =
      std::min( state.sequence.marquee_column, state.sequence_column );
    const size_t marquee_last_column =
      std::max( state.sequence.marquee_column, state.sequence_column );
    const size_t first_row = std::max( marquee_first_row, first );
    const size_t last_row = std::min( marquee_last_row, first + visible - 1 );
    const size_t first_column = std::max( marquee_first_column, first_col );
    const size_t last_column =
      std::min( marquee_last_column, first_col + state.sequence_zoom );
    if ( first_row <= last_row && first_column <= last_column ) {
      SDL_FRect box{
        36.0f + static_cast<float>( first_column - first_col ) * cell,
        34.0f + static_cast<float>( first_row - first ) * row_height,
        static_cast<float>( last_column - first_column ) * cell,
        static_cast<float>( last_row - first_row + 1 ) * row_height };
      draw_color( renderer, ThemeColor::Warning );
      SDL_RenderRect( renderer, &box );
    }
  }
  draw_color( renderer, ThemeColor::Text );
  if ( state.show_controls ) {
    line( 190, state.sequence.marquee ? "D-pad: Select  Hold A+D-pad: Move"
               : state.sequence.selected_events.empty()
                 ? "D-pad: Cursor  Hold A+D-pad: Move note"
                 : "Hold A + D-pad: Move" );
    line( 204, state.sequence.marquee ? "X: Delete/Exit  Y: Copy/Exit  B: Exit"
               : state.sequence.selected_events.empty()
                 ? "Y: Marquee  R2+Y: Paste"
                 : "X: Delete  Y: Copy  B: Deselect" );
    line( 218, sampler && sampler->chop_count()
                 ? "R2+L/R Seq  R2+X Snap"
                 : "R2+L/R Seq R2+X Free Hold R2+L1/L2 Rows" );
    line( 232, sampler && sampler->chop_count()
                 ? "R2+A: Row  Select menu: Step edit"
                 : "R2+A: Select row  A: Place/Delete" );
  }
}
