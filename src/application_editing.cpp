#include "application.h"
#include "sample_seeking.h"

#include <algorithm>
#include <cmath>

int Application::normalized_gain( const AudioSoundmaker & target, size_t start,
                                  size_t end ) const {
  const auto & samples = target.samples();
  end = std::min( end, samples.size() / 2 );
  start = std::min( start, end );
  float peak = 0;
  for ( size_t frame = start; frame < end; ++frame )
    peak = std::max( peak, std::max( std::abs( samples[2 * frame] ),
                                     std::abs( samples[2 * frame + 1] ) ) );
  return peak > 0 ? static_cast<int>( std::lround( -20 * std::log10( peak ) ) )
                  : -1000;
}

bool Application::normalize_gain( AudioSoundmaker & target, size_t start,
                                  size_t end ) {
  const int gain = normalized_gain( target, start, end );
  if ( gain == -1000 )
    return false;
  target.set_gain_db( gain );
  return true;
}

void Application::toggle_gate( Soundmaker & maker ) {
  if ( maker.is_multisampler || maker.is_chromatic ) {
    maker.sound().toggle_gate();
    const bool gated = maker.sound().gated();
    for ( auto & pad : maker.row_sampler().pads() )
      pad.sound.set_gate( gated );
    return;
  }
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t first_index =
      static_cast<size_t>( first - chop_selection.begin() );
    const bool gated = !params[first_index].gated;
    each_selected_chop( maker, [&]( size_t index ) {
      maker.sampler.set_chop_gate( index, gated );
    } );
    return;
  }
  maker.edit_sound().toggle_gate();
  if ( group_edit && maker.is_sampler && maker.group ) {
    const bool gated = maker.edit_sound().gated();
    each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
      member.edit_sound().set_gate( gated );
    } );
  }
}

void Application::adjust_envelope( Soundmaker & maker, AudioSoundmaker & target,
                                   bool attack, int delta ) {
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t first_index =
      static_cast<size_t>( first - chop_selection.begin() );
    const int current =
      attack ? params[first_index].attack_ms : params[first_index].release_ms;
    const int value = std::clamp( current + delta, 0, 5000 );
    each_selected_chop( maker, [&]( size_t index ) {
      if ( attack )
        maker.sampler.set_chop_attack_ms( index, value );
      else
        maker.sampler.set_chop_release_ms( index, value );
    } );
  } else if ( attack )
    target.set_attack_ms( target.attack_ms() + delta );
  else
    target.set_release_ms( target.release_ms() + delta );
}

size_t Application::audition_boundary( AudioSoundmaker & target, bool start ) {
  const size_t begin = target.start(), end = target.end();
  const size_t length = std::max<size_t>( 1, target.sample_rate() / 10 );
  size_t preview_start = begin;
  if ( begin < end ) {
    if ( !start )
      preview_start = end > length ? std::max( begin, end - length ) : begin;
    lock();
    preview_sample( target, preview_start,
                    start ? std::min( end, begin + length ) : end );
    unlock();
  }
  return preview_start;
}

size_t Application::adjust_region_boundary( AudioSoundmaker & target,
                                            SampleRegion & region,
                                            const SampleRegion & parent,
                                            bool start, int delta ) {
  size_t & boundary = start ? region.first : region.second;
  const size_t low = start ? parent.first : region.first + 1;
  const size_t high = start ? region.second - 1 : parent.second;
  boundary = static_cast<size_t>( std::clamp<long long>(
    static_cast<long long>( boundary ) + view.scale( delta ), low, high ) );
  cherry_cursor = boundary;
  target.set_cherry_regions( cherry_regions );
  const size_t length = std::max<size_t>( 1, target.sample_rate() / 10 );
  lock();
  preview_sample( target,
                  start ? region.first
                        : ( region.second > length
                              ? std::max( region.first, region.second - length )
                              : region.first ),
                  start ? std::min( region.second, region.first + length )
                        : region.second );
  unlock();
  return boundary;
}

void Application::adjust_chop_count( int delta ) {
  auto & target = tracks.soundmakers.empty()
                    ? empty_soundmaker.sampler
                    : tracks.soundmakers[tracks.selected]->sampler;
  const int minimum = chop_split_selected ? 2 : 1;
  const size_t available =
    chop_split_selected
      ? std::min<size_t>( max_sampler_chops - target.chop_count() + 1,
                          target.end() - target.start() )
      : std::max<size_t>( 1, target.end() - target.start() );
  chop_count = std::clamp(
    chop_count + delta, minimum,
    static_cast<int>( std::min<size_t>( max_sampler_chops, available ) ) );
}

void Application::adjust_chop_mode( int delta ) {
  const int mode = static_cast<int>( chop_mode );
  chop_mode = static_cast<ChopMode>( ( mode + ( delta > 0 ? 1 : 2 ) ) % 3 );
  if ( chop_mode == ChopMode::Lazy && menu_item > 1 )
    menu_item = 1;
}

void Application::begin_lazy_chop( SamplerSoundmaker & target ) {
  if ( ( target.chop_index() && !chop_split_selected ) ||
       target.end() - target.start() < 2 ) {
    message = "Select a main range with room for a chop";
    return;
  }
  lazy_chop_edit = true;
  lazy_chop_menu = lazy_chop_menu_editing = false;
  lazy_chop_menu_item = 0;
  if ( chop_markers.markers().empty() ) {
    std::vector<size_t> starts;
    if ( chop_split_selected )
      starts.push_back( target.start() );
    else
      for ( const auto & chop : target.chops() )
        starts.push_back( chop.first );
    if ( starts.empty() )
      starts.push_back( target.start() );
    chop_markers.set_markers( std::move( starts ) );
  }
  chop_markers.select_start();
  cherry_cursor = chop_markers.markers()[chop_markers.selected()];
  cherry_seek_cursor = cherry_cursor;
  cherry_seek_input = 0;
  cherry_seek_ramp.release();
  lock();
  target.stop();
  target.seek( cherry_cursor );
  unlock();
  message = "Edit chop starts";
}

void Application::finish_lazy_chop( SamplerSoundmaker & target ) {
  lazy_chop_edit = false;
  cherry_seek_ramp.release();
  cherry_seek_input = 0;
  if ( chop_markers.markers().empty() ) {
    lock();
    target.stop();
    target.seek( cherry_cursor );
    unlock();
    message = "No markers to apply";
    return;
  }
  std::vector<SampleRegion> regions;
  const auto & starts = chop_markers.markers();
  for ( size_t i = 0; i < starts.size(); ++i )
    regions.emplace_back( starts[i], i + 1 < starts.size() ? starts[i + 1]
                                                           : target.end() );
  if ( regions.empty() ) {
    message = "Invalid chop markers";
    return;
  }
  lock();
  target.stop();
  target.seek( cherry_cursor );
  unlock();
  message = std::to_string( regions.size() ) + " chops ready to apply";
}

void Application::apply_lazy_chop( SamplerSoundmaker & target ) {
  std::vector<SampleRegion> regions;
  const auto & starts = chop_markers.markers();
  for ( size_t i = 0; i < starts.size(); ++i )
    regions.emplace_back( starts[i], i + 1 < starts.size() ? starts[i + 1]
                                                           : target.end() );
  if ( regions.empty() ) {
    message = "Mark at least one boundary first";
    return;
  }
  if ( chop_split_selected && regions.size() < 2 ) {
    message = "Add a boundary to split this chop";
    return;
  }
  const size_t split_count = regions.size();
  const bool splitting = chop_split_selected;
  lock();
  target.stop();
  const bool applied =
    splitting
      ? target.replace_chop( target.chop_index() - 1, std::move( regions ) )
      : ( target.set_chops( std::move( regions ) ), true );
  unlock();
  if ( !applied ) {
    message = "Cannot split chop";
    return;
  }
  chop_split_selected = false;
  chop_selection.clear();
  chop_count = static_cast<int>( target.chop_count() );
  chop_markers.clear();
  menu_item = 1;
  message =
    splitting
      ? "Replaced chop with " + std::to_string( split_count ) + " Lazy chops"
      : "Applied " + std::to_string( split_count ) + " Lazy chops";
  show_soundmaker_page();
}

void Application::mark_lazy_chop( SamplerSoundmaker & target ) {
  chop_markers.select_end();
  message = chop_markers.mark( target.start(), target.end(), cherry_cursor )
              ? "Added chop marker"
              : "Cannot add chop marker here";
}

void Application::adjust_lazy_chop_menu( SamplerSoundmaker & target,
                                         int delta ) {
  auto & starts = chop_markers.markers();
  if ( starts.empty() )
    return;
  if ( lazy_chop_menu_item == 0 ) {
    const size_t selected = static_cast<size_t>( std::clamp<long long>(
      static_cast<long long>( chop_markers.selected() ) + delta, 0,
      static_cast<long long>( starts.size() - 1 ) ) );
    chop_markers.select( selected );
    cherry_cursor = starts[selected];
    cherry_seek_cursor = cherry_cursor;
  } else {
    const size_t selected = chop_markers.selected();
    const size_t low = selected ? starts[selected - 1] + 1 : target.start();
    const size_t high = selected + 1 < starts.size() ? starts[selected + 1] - 1
                                                     : target.end() - 1;
    starts[selected] = static_cast<size_t>( std::clamp<long long>(
      static_cast<long long>( starts[selected] ) + view.scale( delta ),
      static_cast<long long>( low ), static_cast<long long>( high ) ) );
    cherry_cursor = starts[selected];
    cherry_seek_cursor = cherry_cursor;
    const size_t end =
      selected + 1 < starts.size() ? starts[selected + 1] : target.end();
    const size_t preview_end = std::min(
      end, cherry_cursor + std::max<size_t>( 1, target.sample_rate() / 10 ) );
    lock();
    target.preview( cherry_cursor, preview_end );
    unlock();
    boundary_preview_cursor = cherry_cursor;
    boundary_preview_input = held_input;
  }
}

bool Application::begin_batch_stretch( SamplerSoundmaker & target ) {
  if ( chop_selection.size() != target.chop_count() )
    chop_selection.assign( target.chop_count(), false );
  const size_t selected_count = static_cast<size_t>(
    std::count( chop_selection.begin(), chop_selection.end(), true ) );
  if ( !selected_count )
    return false;
  lock();
  const auto state = target.state();
  unlock();
  size_t first = 0;
  while ( first < chop_selection.size() && !chop_selection[first] )
    ++first;
  const auto & params = state.chop_parameters[first];
  batch_stretch_mode = params.stretch_mode;
  batch_stretch_algorithm = params.stretch_algorithm;
  batch_stretch_percent = params.stretch_percent;
  batch_stretch_beats = params.stretch_beats;
  batch_mode_mixed = batch_algorithm_mixed = false;
  batch_percent_mixed = batch_beats_mixed = false;
  for ( size_t i = first + 1; i < chop_selection.size(); ++i ) {
    if ( !chop_selection[i] )
      continue;
    const auto & other = state.chop_parameters[i];
    batch_mode_mixed |= other.stretch_mode != batch_stretch_mode;
    batch_algorithm_mixed |= other.stretch_algorithm != batch_stretch_algorithm;
    batch_percent_mixed |= other.stretch_percent != batch_stretch_percent;
    batch_beats_mixed |= other.stretch_beats != batch_stretch_beats;
  }
  batch_original_state = state;
  batch_chop_stretch = true;
  menu_item = 0;
  menu_editing = false;
  navigation.show( Page::TimeStretch );
  view.fit( target.start(), target.end() );
  return true;
}

void Application::adjust_pitch( Soundmaker & maker, int delta ) {
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t first_index =
      static_cast<size_t>( first - chop_selection.begin() );
    const int pitch = std::clamp( params[first_index].pitch + delta, -24, 24 );
    each_selected_chop( maker, [&]( size_t index ) {
      maker.sampler.set_chop_pitch( index, pitch );
    } );
    return;
  }
  maker.edit_sound().adjust_pitch( delta );
  if ( group_edit && maker.is_sampler && maker.group ) {
    const int pitch = maker.edit_sound().pitch();
    each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
      member.edit_sound().adjust_pitch( pitch - member.edit_sound().pitch() );
    } );
  }
}

void Application::adjust_gain( Soundmaker & maker, AudioSoundmaker & target,
                               int delta ) {
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t index = static_cast<size_t>( first - chop_selection.begin() );
    const int gain = std::clamp( params[index].gain_db + delta, -60, 12 );
    each_selected_chop( maker, [&]( size_t chop ) {
      maker.sampler.set_chop_gain_db( chop, gain );
    } );
    return;
  }
  target.set_gain_db( target.gain_db() + delta );
  if ( group_edit && maker.is_sampler && maker.group ) {
    const int gain = target.gain_db();
    each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
      member.edit_sound().set_gain_db( gain );
    } );
  }
}

void Application::adjust_tone( Soundmaker & maker, AudioSoundmaker & target,
                               int delta ) {
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t index = static_cast<size_t>( first - chop_selection.begin() );
    const int tone = std::clamp( params[index].tone + delta, -100, 100 );
    each_selected_chop( maker, [&]( size_t chop ) {
      maker.sampler.set_chop_tone( chop, tone );
    } );
    return;
  }
  target.set_tone( target.tone() + delta );
  if ( group_edit && maker.is_sampler && maker.group ) {
    const int tone = target.tone();
    each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
      member.edit_sound().set_tone( tone );
    } );
  }
}

void Application::adjust_pan( Soundmaker & maker, AudioSoundmaker & target,
                              int delta ) {
  if ( has_selected_chops( maker ) ) {
    const auto & params = maker.sampler.chop_parameters();
    const auto first =
      std::find( chop_selection.begin(), chop_selection.end(), true );
    const size_t index = static_cast<size_t>( first - chop_selection.begin() );
    const int pan = std::clamp( params[index].pan + delta, -100, 100 );
    each_selected_chop(
      maker, [&]( size_t chop ) { maker.sampler.set_chop_pan( chop, pan ); } );
    return;
  }
  target.set_pan( target.pan() + delta );
  if ( group_edit && maker.is_sampler && maker.group ) {
    const int pan = target.pan();
    each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
      member.edit_sound().set_pan( pan );
    } );
  }
}
