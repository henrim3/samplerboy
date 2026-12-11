#include "application.h"
#include "audio_output.h"
#include <algorithm>
#include <vector>
static void copy_effects( const Mixer & source, Mixer & target ) {
  for ( size_t slot = 0; slot < 4; ++slot ) {
    target.set_effect( slot, source.effect( slot ) );
    target.set_effect_enabled( slot, source.effect_enabled( slot ) );
    target.set_pre_gain_db( slot, source.pre_gain_db( slot ) );
    target.set_compressor_settings( slot, source.compressor_settings( slot ) );
    target.set_equalizer_settings( slot, source.equalizer_settings( slot ) );
    target.set_sidechain_settings( slot, source.sidechain_settings( slot ) );
    target.set_drive_settings( slot, source.drive_settings( slot ) );
    target.set_clipper_settings( slot, source.clipper_settings( slot ) );
    target.set_maximizer_settings( slot, source.maximizer_settings( slot ) );
    target.set_reverb_settings( slot, source.reverb_settings( slot ) );
  }
}

static bool render_bounce( AudioSoundmaker & source, Mixer & track,
                           Mixer & master, bool with_effects,
                           std::vector<float> & samples ) {
  constexpr int output_rate = 48000;
  constexpr size_t block_frames = 512;
  constexpr size_t max_frames = ( size_t{ 1 } << 27 );
  constexpr size_t effect_tail_frames = output_rate * 2;
  float block[block_frames * 2];
  size_t frames = 0, tail = 0;
  source.stop();
  source.set_gate( false );
  source.press();
  while ( source.sample_playing() ||
          ( with_effects && tail < effect_tail_frames ) ) {
    if ( frames >= max_frames )
      return false;
    const size_t count = std::min( block_frames, max_frames - frames );
    source.render( block, count, output_rate );
    if ( !source.sample_playing() && with_effects )
      tail += count;
    if ( with_effects ) {
      track.process( block, count );
      master.process( block, count );
    }
    samples.insert( samples.end(), block, block + count * 2 );
    frames += count;
  }
  return !samples.empty();
}

void Application::handle_bounce_input( const InputState & controls ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, repeat_up = controls.repeat_up,
             repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right;
  if ( !menu_editing && ( up || repeat_up ) && bounce_row > 0 )
    --bounce_row;
  if ( !menu_editing && ( down || repeat_down ) && bounce_row < 2 )
    ++bounce_row;
  if ( confirm && bounce_row < 2 )
    menu_editing = !menu_editing;
  if ( menu_editing && ( left || right || repeat_left || repeat_right ) ) {
    if ( bounce_row == 0 )
      bounce_target = ( bounce_target + ( right || repeat_right ? 1 : 2 ) ) % 3;
    else
      bounce_effects = !bounce_effects;
  }
  if ( back && menu_editing ) {
    menu_editing = false;
  } else if ( back ) {
    menu_editing = false;
    const Page previous_page =
      bounce_sequence ? Page::Sequencer : Page::Soundmaker;
    bounce_sequence = false;
    navigation.show( previous_page );
  } else if ( confirm && bounce_row == 2 ) {
    size_t route = 0;
    std::vector<float> samples;
    bool rendered = false;
    if ( bounce_sequence ) {
      lock();
      route = tracks.soundmakers[tracks.selected]->track;
      unlock();
      rendered =
        render_sequence_bounce( tracks, bounce_effects, samples, stream );
    } else {
      auto & source_maker = *tracks.soundmakers[tracks.selected];
      AudioSoundmaker source;
      Mixer source_track, source_master;
      lock();
      route = source_maker.track;
      const auto & source_sound = source_maker.edit_sound();
      source.share_samples( source_sound );
      source.set_sample_rate( source_sound.sample_rate() );
      auto source_state = source_sound.AudioSoundmaker::state();
      source_state.events = {};
      source_state.sequences.clear();
      source_state.active_sequence = 0;
      source_state.chops.clear();
      source_state.chop_parameters.clear();
      source_state.cherry_regions.clear();
      source.apply_state( source_state );
      if ( bounce_effects ) {
        copy_effects( *tracks.tracks[route], source_track );
        copy_effects( tracks.master, source_master );
      }
      unlock();
      rendered = render_bounce( source, source_track, source_master,
                                bounce_effects, samples );
    }
    if ( !rendered ) {
      message = "Bounce exceeds the 1 GiB sample limit";
    } else {
      auto added = std::make_unique<Soundmaker>();
      added->name = "Bounce";
      added->track = route;
      if ( bounce_target == 0 ) {
        added->is_sampler = true;
        added->sampler.set_samples( std::move( samples ) );
        added->sampler.set_sample_rate( 48000 );
      } else if ( bounce_target == 1 ) {
        added->is_multisampler = true;
        added->multisampler.add_pad( std::move( samples ), 48000, "Bounce" );
      } else {
        added->is_chromatic = true;
        added->chromatic.set_samples( std::move( samples ) );
        added->chromatic.set_sample_rate( 48000 );
        added->chromatic.make_chromatic();
      }
      lock();
      tracks.add_soundmaker( std::move( added ) );
      unlock();
      sampler = bounce_target == 0;
      multi_sampler = bounce_target != 0;
      item = 0;
      const auto & new_sound =
        tracks.soundmakers[tracks.selected]->edit_sound();
      view.reset( new_sound.frames() );
      view.fit( 0, new_sound.end() );
      message = std::string( bounce_sequence ? "Bounced sequence to "
                                             : "Bounced to " ) +
                ( bounce_target == 0   ? "Sampler"
                  : bounce_target == 1 ? "Multisampler"
                                       : "Chromatic" );
      show_soundmaker_page();
    }
    menu_editing = false;
    bounce_sequence = false;
  }
}
