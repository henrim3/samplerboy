#include "application.h"
#include <algorithm>

void Application::adjust_stretch_type( AudioSoundmaker & sound, int delta ) {
  const StretchMode current = sound.stretch_mode();
  const int type = current == StretchMode::Off       ? 0
                   : current == StretchMode::Percent ? 1
                                                     : 2;
  const int next = std::clamp( type + ( delta > 0 ? 1 : -1 ), 0, 2 );
  if ( next == 0 )
    sound.set_stretch_mode( StretchMode::Off );
  else if ( next == 1 )
    sound.set_stretch_mode( StretchMode::Percent );
  else if ( type != 2 )
    sound.set_stretch_mode( StretchMode::Beats );
}

void Application::adjust_stretch_bars( AudioSoundmaker & sound, int delta ) {
  const int beats = sound.stretch_beats();
  const int bars = beats / 4;
  const int remainder = beats % 4;
  const int next_bars = std::clamp( bars + ( delta > 0 ? 1 : -1 ), 0, 4 );
  sound.set_stretch_beats( std::clamp( next_bars * 4 + remainder, 1, 16 ) );
}

void Application::adjust_stretch_beats( AudioSoundmaker & sound, int delta ) {
  const int beats = sound.stretch_beats();
  const int bars = beats / 4;
  const int remainder = beats % 4;
  const int next_remainder =
    std::clamp( remainder + ( delta > 0 ? 1 : -1 ), 0, 3 );
  sound.set_stretch_beats( std::clamp( bars * 4 + next_remainder, 1, 16 ) );
}

void Application::adjust_stretch_percent( AudioSoundmaker & sound, int delta ) {
  if ( sound.stretch_mode() == StretchMode::Percent )
    sound.adjust_stretch_percent( delta );
}
void Application::adjust_range( Soundmaker & maker, bool start, int delta ) {
  if ( group_edit && maker.is_sampler )
    return;
  if ( start )
    maker.edit_sound().adjust_start( delta );
  else
    maker.edit_sound().adjust_end( delta );
}
void Application::each_sampler_in_group(
  size_t group, std::function<void( Soundmaker & )> apply ) {
  if ( !group )
    return;
  for ( auto & maker : tracks.soundmakers )
    if ( maker->is_sampler && maker->group == group )
      apply( *maker );
}

bool Application::has_selected_chops( const Soundmaker & maker ) const {
  return maker.is_sampler && maker.sampler.chop_index() == 0 &&
         std::find( chop_selection.begin(), chop_selection.end(), true ) !=
           chop_selection.end();
}

void Application::each_selected_chop( Soundmaker & maker,
                                      std::function<void( size_t )> apply ) {
  if ( !has_selected_chops( maker ) )
    return;
  for ( size_t i = 0;
        i < chop_selection.size() && i < maker.sampler.chop_parameters().size();
        ++i )
    if ( chop_selection[i] )
      apply( i );
}
