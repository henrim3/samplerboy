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
  for ( auto & bus : tracks )
    for ( size_t slot = 0; slot < 4; ++slot ) {
      auto settings = bus->sidechain_settings( slot );
      if ( settings.source_track == track )
        settings.source_track = 0;
      else if ( settings.source_track > track )
        --settings.source_track;
      bus->set_sidechain_settings( slot, settings );
    }
  for ( size_t slot = 0; slot < 4; ++slot ) {
    auto settings = master.sidechain_settings( slot );
    if ( settings.source_track == track )
      settings.source_track = 0;
    else if ( settings.source_track > track )
      --settings.source_track;
    master.set_sidechain_settings( slot, settings );
  }
  return true;
}

bool Tracks::delete_selected_soundmaker() {
  if ( selected >= soundmakers.size() )
    return false;
  soundmakers[selected]->sound().stop();
  soundmakers.erase( soundmakers.begin() +
                     static_cast<std::ptrdiff_t>( selected ) );
  if ( selected == 0 && !soundmakers.empty() )
    soundmakers.front()->sound().set_metronome( _metronome_mode ==
                                                MetronomeMode::PlayAndRec );
  if ( selected == 0 && !soundmakers.empty() )
    soundmakers.front()->sound().set_metronome_volume( _metronome_volume );
  if ( selected >= soundmakers.size() && !soundmakers.empty() )
    --selected;
  return true;
}

void Tracks::add_soundmaker( std::unique_ptr<Soundmaker> soundmaker ) {
  const size_t active = soundmakers.empty()
                          ? soundmaker->sound().sequence_index()
                          : soundmakers[selected]->sound().sequence_index();
  const bool needs_active_sequence =
    active >= soundmaker->sound().sequence_count();
  const SequenceEvents initial_sequence = soundmaker->sound().sequence_state();
  if ( !soundmakers.empty() ) {
    soundmaker->sound().sync_transport( soundmakers.front()->sound() );
  } else
    soundmaker->sound().set_metronome( _metronome_mode ==
                                       MetronomeMode::PlayAndRec );
  if ( soundmakers.empty() )
    soundmaker->sound().set_metronome_volume( _metronome_volume );
  soundmakers.push_back( std::move( soundmaker ) );
  selected = soundmakers.size() - 1;
  synchronize_sequences( active );
  if ( needs_active_sequence )
    soundmakers.back()->sound().set_sequence_state( initial_sequence );
}

void Tracks::synchronize_sequences() {
  if ( soundmakers.empty() || selected >= soundmakers.size() )
    return;
  synchronize_sequences( soundmakers[selected]->sound().sequence_index() );
}

void Tracks::synchronize_sequences( size_t active ) {
  const size_t count = std::max_element( soundmakers.begin(), soundmakers.end(),
                                         []( const auto & a, const auto & b ) {
                                           return a->sound().sequence_count() <
                                                  b->sound().sequence_count();
                                         } )
                         ->get()
                         ->sound()
                         .sequence_count();
  for ( auto & maker : soundmakers )
    maker->sound().align_sequences( count, active );
}

void Tracks::set_metronome_mode( MetronomeMode mode ) {
  _metronome_mode = mode;
  if ( !soundmakers.empty() )
    soundmakers.front()->sound().set_metronome( mode ==
                                                MetronomeMode::PlayAndRec );
}

void Tracks::set_metronome_volume( int volume ) {
  _metronome_volume = std::clamp( volume, 0, 100 );
  if ( !soundmakers.empty() )
    soundmakers.front()->sound().set_metronome_volume( _metronome_volume );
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

void Tracks::start_transport_count_in() {
  if ( soundmakers.empty() )
    return;
  for ( auto & soundmaker : soundmakers ) {
    soundmaker->sound().begin_count_in();
  }
  soundmakers.front()->sound().set_metronome( true );
}

void Tracks::cancel_transport_count_in() {
  for ( auto & soundmaker : soundmakers )
    soundmaker->sound().cancel_count_in();
}

bool Tracks::create_sequence() {
  if ( soundmakers.empty() ||
       std::any_of( soundmakers.begin(), soundmakers.end(),
                    []( const auto & maker ) {
                      return maker->sound().sequence_count() >= 64;
                    } ) )
    return false;
  for ( auto & maker : soundmakers )
    maker->sound().create_sequence();
  return true;
}

bool Tracks::duplicate_sequence() {
  if ( soundmakers.empty() ||
       std::any_of( soundmakers.begin(), soundmakers.end(),
                    []( const auto & maker ) {
                      return maker->sound().sequence_count() >= 64;
                    } ) )
    return false;
  for ( auto & maker : soundmakers )
    maker->sound().duplicate_sequence();
  return true;
}

bool Tracks::append_sequence_to( size_t target ) {
  if ( soundmakers.empty() ||
       std::any_of( soundmakers.begin(), soundmakers.end(),
                    [target]( const auto & maker ) {
                      return !maker->sound().can_append_sequence_to( target );
                    } ) )
    return false;
  for ( auto & maker : soundmakers )
    maker->sound().append_sequence_to( target );
  return true;
}

bool Tracks::delete_sequence() {
  if ( soundmakers.empty() ||
       std::any_of( soundmakers.begin(), soundmakers.end(),
                    []( const auto & maker ) {
                      return maker->sound().sequence_count() < 2;
                    } ) )
    return false;
  for ( auto & maker : soundmakers )
    maker->sound().delete_sequence();
  return true;
}

bool Tracks::change_sequence( int delta ) {
  if ( soundmakers.empty() || !delta ||
       std::any_of( soundmakers.begin(), soundmakers.end(),
                    []( const auto & maker ) {
                      return maker->sound().sequence_count() < 2;
                    } ) )
    return false;
  for ( auto & maker : soundmakers )
    maker->sound().change_sequence( delta );
  return true;
}

void Tracks::adjust_tempo( int delta ) {
  for ( auto & soundmaker : soundmakers )
    soundmaker->sound().adjust_tempo( delta );
}

void Tracks::adjust_sequence_bars( int delta ) {
  if ( soundmakers.empty() )
    return;
  const int bars =
    std::clamp( soundmakers.front()->sound().sequence_bars() + delta, 1, 128 );
  for ( auto & soundmaker : soundmakers )
    soundmaker->sound().adjust_sequence_bars(
      bars - soundmaker->sound().sequence_bars() );
}

bool Tracks::double_sequence_length() {
  struct Previous {
    AudioSoundmaker * sound;
    int bars;
    SequenceEvents events;
  };
  std::vector<Previous> previous;
  for ( auto & soundmaker : soundmakers ) {
    auto & sound = soundmaker->sound();
    previous.push_back(
      { &sound, sound.sequence_bars(), sound.sequence_state() } );
  }
  for ( auto & item : previous )
    if ( !item.sound->double_sequence_length() ) {
      for ( auto & restore : previous ) {
        restore.sound->set_sequence_state( restore.events );
        restore.sound->adjust_sequence_bars( restore.bars -
                                             restore.sound->sequence_bars() );
      }
      return false;
    }
  return !previous.empty();
}

bool Tracks::half_sequence_length() {
  struct Previous {
    AudioSoundmaker * sound;
    int bars;
    SequenceEvents events;
  };
  std::vector<Previous> previous;
  for ( auto & soundmaker : soundmakers ) {
    auto & sound = soundmaker->sound();
    previous.push_back(
      { &sound, sound.sequence_bars(), sound.sequence_state() } );
  }
  for ( auto & item : previous )
    if ( !item.sound->half_sequence_length() ) {
      for ( auto & restore : previous ) {
        restore.sound->set_sequence_state( restore.events );
        restore.sound->adjust_sequence_bars( restore.bars -
                                             restore.sound->sequence_bars() );
      }
      return false;
    }
  return !previous.empty();
}

void Tracks::render( float * output, size_t frames, int rate ) {
  std::fill_n( output, frames * 2, 0.0f );
  const bool any_solo =
    std::any_of( tracks.begin(), tracks.end(),
                 []( const auto & bus ) { return bus->solo(); } );
  float source[1024];
  std::array<std::array<float, 1024>, 64> buses{};
  for ( size_t offset = 0; offset < frames; offset += 512 ) {
    size_t count = std::min<size_t>( 512, frames - offset );
    for ( size_t index = 0; index < tracks.size(); ++index ) {
      auto & bus = buses[index];
      std::fill_n( bus.data(), count * 2, 0.0f );
      for ( const auto & soundmaker : soundmakers ) {
        if ( soundmaker->track != index )
          continue;
        soundmaker->sound().render( source, count, rate );
        for ( size_t i = 0; i < count * 2; ++i )
          bus[i] += source[i];
      }
    }
    for ( size_t index = 0; index < tracks.size(); ++index )
      std::copy_n( buses[index].data(), count * 2,
                   _sidechain_buses[index].data() );
    for ( size_t index = 0; index < tracks.size(); ++index ) {
      auto & bus = buses[index];
      std::array<const float *, 4> sidechains{};
      for ( size_t slot = 0; slot < sidechains.size(); ++slot )
        if ( tracks[index]->effect( slot ) == Effect::Sidechain ) {
          const size_t source_track =
            std::min( tracks[index]->sidechain_settings( slot ).source_track,
                      tracks.size() - 1 );
          sidechains[slot] = _sidechain_buses[source_track].data();
        }
      tracks[index]->process( bus.data(), count, sidechains.data(),
                              !any_solo || tracks[index]->solo() );
      for ( size_t i = 0; i < count * 2; ++i )
        output[offset * 2 + i] += bus[i];
    }
    std::array<const float *, 4> master_sidechains{};
    for ( size_t slot = 0; slot < master_sidechains.size(); ++slot )
      if ( master.effect( slot ) == Effect::Sidechain ) {
        const size_t source_track = std::min(
          master.sidechain_settings( slot ).source_track, tracks.size() - 1 );
        master_sidechains[slot] = _sidechain_buses[source_track].data();
      }
    master.process( output + offset * 2, count, master_sidechains.data() );
  }
}
