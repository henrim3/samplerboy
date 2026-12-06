#include "tracks.h"
#include <algorithm>

Tracks::Tracks() {
  tracks.push_back( std::make_unique<Mixer>() );
}

bool Tracks::add_track() {
  if ( tracks.size() >= 64 )
    return false;
  tracks.push_back( std::make_unique<Mixer>() );
  return true;
}

bool Tracks::delete_track( size_t track ) {
  if ( tracks.size() <= 1 || track >= tracks.size() )
    return false;
  tracks.erase( tracks.begin() + static_cast<std::ptrdiff_t>( track ) );
  for ( auto & soundmaker : soundmakers ) {
    if ( soundmaker->track == track )
      soundmaker->track = 0;
    else if ( soundmaker->track > track )
      --soundmaker->track;
  }
  return true;
}

bool Tracks::delete_selected_soundmaker() {
  if ( selected >= soundmakers.size() )
    return false;
  soundmakers[selected]->sound().stop();
  soundmakers.erase( soundmakers.begin() +
                     static_cast<std::ptrdiff_t>( selected ) );
  if ( selected >= soundmakers.size() && !soundmakers.empty() )
    --selected;
  return true;
}

void Tracks::add_soundmaker( std::unique_ptr<Soundmaker> soundmaker ) {
  if ( !soundmakers.empty() )
    soundmaker->sound().sync_transport( soundmakers.front()->sound() );
  soundmakers.push_back( std::move( soundmaker ) );
  selected = soundmakers.size() - 1;
}

bool Tracks::select_soundmaker( int direction ) {
  if ( soundmakers.empty() || selected >= soundmakers.size() )
    return false;
  if ( direction < 0 && selected > 0 ) {
    --selected;
    return true;
  }
  if ( direction > 0 && selected + 1 < soundmakers.size() ) {
    ++selected;
    return true;
  }
  return false;
}

bool Tracks::route_selected( size_t track ) {
  if ( selected >= soundmakers.size() || track >= tracks.size() )
    return false;
  soundmakers[selected]->track = track;
  return true;
}

std::vector<size_t> Tracks::sampler_groups() const {
  std::vector<size_t> groups;
  for ( const auto & soundmaker : soundmakers )
    if ( soundmaker->is_sampler && soundmaker->group &&
         std::find( groups.begin(), groups.end(), soundmaker->group ) ==
           groups.end() )
      groups.push_back( soundmaker->group );
  std::sort( groups.begin(), groups.end() );
  return groups;
}

size_t Tracks::next_sampler_group() const {
  const auto groups = sampler_groups();
  return groups.empty() ? 1 : groups.back() + 1;
}

size_t Tracks::sampler_group_size( size_t group ) const {
  if ( !group )
    return 0;
  return static_cast<size_t>( std::count_if(
    soundmakers.begin(), soundmakers.end(), [&]( const auto & soundmaker ) {
      return soundmaker->is_sampler && soundmaker->group == group;
    } ) );
}

void Tracks::toggle_transport() {
  if ( soundmakers.empty() )
    return;
  const bool playing = soundmakers.front()->sound().transport_playing();
  for ( auto & soundmaker : soundmakers ) {
    auto & sound = soundmaker->sound();
    if ( sound.transport_playing() != playing )
      sound.toggle_transport();
    sound.toggle_transport();
  }
}

void Tracks::adjust_tempo( int delta ) {
  for ( auto & soundmaker : soundmakers )
    soundmaker->sound().adjust_tempo( delta );
}

void Tracks::adjust_sequence_bars( int delta ) {
  for ( auto & soundmaker : soundmakers )
    soundmaker->sound().adjust_sequence_bars( delta );
}

void Tracks::render( float * output, size_t frames, int rate ) {
  std::fill_n( output, frames * 2, 0.0f );
  float source[1024], bus[1024];
  for ( size_t offset = 0; offset < frames; offset += 512 ) {
    size_t count = std::min<size_t>( 512, frames - offset );
    for ( size_t index = 0; index < tracks.size(); ++index ) {
      std::fill_n( bus, count * 2, 0.0f );
      for ( const auto & soundmaker : soundmakers ) {
        if ( soundmaker->track != index )
          continue;
        soundmaker->sound().render( source, count, rate );
        for ( size_t i = 0; i < count * 2; ++i )
          bus[i] += source[i];
      }
      tracks[index]->process( bus, count );
      for ( size_t i = 0; i < count * 2; ++i )
        output[offset * 2 + i] += bus[i];
    }
  }
  master.process( output, frames );
}
