#include "application.h"
#include "effect_catalog.h"
#include <algorithm>

void Application::handle_effects_input( const InputState & controls ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right, y_up = controls.y_up;
  auto & mixer = *tracks.tracks[0];
  auto effect_bus = [&]() -> Mixer & {
    return mixer_item < static_cast<int>( tracks.tracks.size() )
             ? *tracks.tracks[mixer_item]
             : tracks.master;
  };
  if ( const auto * descriptor =
         effect_descriptor_for_page( navigation.page() ) ) {
    auto & editor = effect_editor_state( effect_editors, descriptor->effect );
    if ( back ) {
      if ( editor.editing )
        editor.editing = false;
      else
        navigation.show( Page::TrackEffects );
      return;
    }
    if ( descriptor->confirm_before_navigation && confirm ) {
      editor.editing = !editor.editing;
      return;
    }
    if ( !editor.editing && ( up || down || repeat_up || repeat_down ) ) {
      const int direction = up || repeat_up ? -1 : 1;
      const int count = static_cast<int>( descriptor->parameter_count );
      editor.parameter = ( editor.parameter + direction + count ) % count;
      return;
    }
    if ( confirm ) {
      editor.editing = !editor.editing;
      return;
    }
  }
  if ( navigation.page() == Page::TrackEffects ) {
    if ( y_up ) {
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      const size_t slot = static_cast<size_t>( effect_slot );
      bus.set_effect_enabled( slot, !bus.effect_enabled( slot ) );
      unlock();
    } else if ( controls.confirm_held &&
                ( up || down || repeat_up || repeat_down ) ) {
      effect_reorder_chord = true;
      const int next_slot = effect_slot + ( up || repeat_up ? -1 : 1 );
      if ( next_slot >= 0 && next_slot < 4 ) {
        lock();
        Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                        ? *tracks.tracks[mixer_item]
                        : tracks.master;
        bus.swap_effects( static_cast<size_t>( effect_slot ),
                          static_cast<size_t>( next_slot ) );
        unlock();
        effect_slot = next_slot;
      }
    } else if ( controls.confirm_up ) {
      const bool reordered = effect_reorder_chord;
      effect_reorder_chord = false;
      if ( !reordered ) {
        lock();
        const Effect current_effect =
          mixer_item < static_cast<int>( tracks.tracks.size() )
            ? tracks.tracks[mixer_item]->effect(
                static_cast<size_t>( effect_slot ) )
            : tracks.master.effect( static_cast<size_t>( effect_slot ) );
        unlock();
        effect_option = current_effect == Effect::None
                          ? static_cast<int>( Effect::Limiter )
                          : static_cast<int>( current_effect );
        navigation.show( Page::EffectSelector );
      }
    } else if ( back )
      navigation.show( Page::EffectsMixer );
    else if ( up || repeat_up )
      effect_slot = ( effect_slot + 3 ) % 4;
    else if ( down || repeat_down )
      effect_slot = ( effect_slot + 1 ) % 4;
    else if ( trigger ) {
      lock();
      const Effect effect =
        ( mixer_item < static_cast<int>( tracks.tracks.size() )
            ? tracks.tracks[mixer_item]->effect(
                static_cast<size_t>( effect_slot ) )
            : tracks.master.effect( static_cast<size_t>( effect_slot ) ) );
      unlock();
      const auto & descriptor = effect_descriptor( effect );
      if ( descriptor.has_editor ) {
        effect_editor_state( effect_editors, effect ) = {};
        navigation.show( descriptor.page );
      }
    } else if ( confirm && !controls.confirm_held ) {
      lock();
      const Effect current_effect =
        mixer_item < static_cast<int>( tracks.tracks.size() )
          ? tracks.tracks[mixer_item]->effect(
              static_cast<size_t>( effect_slot ) )
          : tracks.master.effect( static_cast<size_t>( effect_slot ) );
      unlock();
      effect_option = current_effect == Effect::None
                        ? static_cast<int>( Effect::Limiter )
                        : static_cast<int>( current_effect );
      navigation.show( Page::EffectSelector );
    }
  } else if ( navigation.page() == Page::EffectSelector ) {
    if ( back )
      navigation.show( Page::TrackEffects );
    else if ( up || down || repeat_up || repeat_down )
      effect_option =
        ( effect_option + ( up || repeat_up
                              ? static_cast<int>( effect_catalog.size() ) - 1
                              : 1 ) ) %
        static_cast<int>( effect_catalog.size() );
    else if ( controls.confirm_up ) {
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      const Effect selected =
        effect_from_option( static_cast<size_t>( effect_option ) );
      bus.set_effect( static_cast<size_t>( effect_slot ), selected );
      unlock();
      navigation.show( Page::TrackEffects );
      message = effect_descriptor( selected ).added_message;
    }
  } else if ( navigation.page() == Page::Limiter ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Limiter );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int delta = ( right || repeat_right ? 1
                          : left || repeat_left ? -1
                                                : 0 ) +
                        ( up || repeat_up       ? 5
                          : down || repeat_down ? -5
                                                : 0 );
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      bus.set_pre_gain_db( slot, bus.pre_gain_db( slot ) + delta );
      unlock();
    }
  } else if ( navigation.page() == Page::Compressor ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Compressor );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      auto settings = bus.compressor_settings( slot );
      switch ( editor.parameter ) {
        case 0:
          bus.set_pre_gain_db( slot,
                               bus.pre_gain_db( slot ) + fine + coarse * 5 );
          break;
        case 1:
          settings.threshold_db += fine + coarse * 5;
          break;
        case 2:
          settings.ratio_tenths += fine + coarse * 10;
          break;
        case 3:
          settings.attack_ms += fine + coarse * 10;
          break;
        case 4:
          settings.release_ms += fine + coarse * 10;
          break;
        case 5:
          settings.post_gain_db += fine + coarse * 5;
          break;
      }
      bus.set_compressor_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Sidechain ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Sidechain );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      auto settings = bus.sidechain_settings( slot );
      if ( editor.parameter == 0 ) {
        const int count = static_cast<int>( tracks.tracks.size() );
        const int source = static_cast<int>( settings.source_track );
        settings.source_track = static_cast<size_t>(
          ( source + fine + coarse * 5 + count * 100 ) % count );
      } else if ( editor.parameter == 1 )
        settings.threshold_db += fine + coarse * 5;
      else if ( editor.parameter == 2 )
        settings.ratio_tenths += fine + coarse * 10;
      else if ( editor.parameter == 3 )
        settings.attack_ms += fine + coarse * 10;
      else
        settings.release_ms += fine + coarse * 10;
      bus.set_sidechain_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Drive ) {
    const auto & editor = effect_editor_state( effect_editors, Effect::Drive );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      auto settings = bus.drive_settings( slot );
      if ( editor.parameter == 0 )
        settings.drive += fine + coarse * 10;
      else if ( editor.parameter == 1 )
        settings.mix += fine + coarse * 10;
      else
        settings.post_gain_db += fine + coarse * 5;
      bus.set_drive_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Clipper ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Clipper );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      if ( editor.parameter == 0 )
        bus.set_pre_gain_db( slot,
                             bus.pre_gain_db( slot ) + fine + coarse * 5 );
      else {
        auto settings = bus.clipper_settings( slot );
        if ( editor.parameter == 1 )
          settings.ceiling_db += fine + coarse * 5;
        else
          settings.post_gain_db += fine + coarse * 5;
        bus.set_clipper_settings( slot, settings );
      }
      unlock();
    }
  } else if ( navigation.page() == Page::Maximizer ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Maximizer );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      auto settings = bus.maximizer_settings( slot );
      if ( editor.parameter == 0 )
        settings.threshold_db += fine + coarse * 5;
      else if ( editor.parameter == 1 )
        settings.ceiling_db += fine + coarse * 5;
      else if ( editor.parameter == 2 ) {
        if ( right || repeat_right )
          settings.soft_knee = true;
        else if ( left || repeat_left )
          settings.soft_knee = false;
      } else if ( editor.parameter == 3 )
        settings.makeup_gain_db += fine + coarse * 5;
      else
        settings.release_ms += fine + coarse * 100;
      bus.set_maximizer_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Reverb ) {
    const auto & editor = effect_editor_state( effect_editors, Effect::Reverb );
    if ( editor.editing && ( left || right || up || down || repeat_left ||
                             repeat_right || repeat_up || repeat_down ) ) {
      const int delta = ( right || repeat_right ? 1
                          : left || repeat_left ? -1
                          : up || repeat_up     ? 10
                          : down || repeat_down ? -10
                                                : 0 );
      lock();
      Mixer & bus = effect_bus();
      const size_t slot = static_cast<size_t>( effect_slot );
      auto settings = bus.reverb_settings( slot );
      if ( editor.parameter == 0 )
        settings.mix += delta;
      else if ( editor.parameter == 1 )
        settings.decay += delta;
      else if ( editor.parameter == 2 )
        settings.size += delta;
      else
        settings.tone += delta;
      bus.set_reverb_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Equalizer ) {
    const auto & editor =
      effect_editor_state( effect_editors, Effect::Equalizer );
    const size_t slot = static_cast<size_t>( effect_slot );
    if ( editor.editing && trigger ) {
      lock();
      Mixer & bus = effect_bus();
      auto settings = bus.equalizer_settings( slot );
      auto & type = editor.parameter == 0   ? settings.low_type
                    : editor.parameter == 1 ? settings.mid_type
                                            : settings.high_type;
      type =
        editor.parameter == 1
          ? ( type == EqBandType::Pass ? EqBandType::Peak : EqBandType::Pass )
          : static_cast<EqBandType>( ( static_cast<int>( type ) + 1 ) % 3 );
      bus.set_equalizer_settings( slot, settings );
      unlock();
    } else if ( editor.editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      lock();
      Mixer & bus = effect_bus();
      auto settings = bus.equalizer_settings( slot );
      int * values[]{ &settings.low_db, &settings.mid_db, &settings.high_db };
      int * frequencies[]{ &settings.low_hz, &settings.mid_hz,
                           &settings.high_hz };
      *values[editor.parameter] += up || repeat_up       ? 1
                                   : down || repeat_down ? -1
                                                         : 0;
      const int frequency = *frequencies[editor.parameter];
      *frequencies[editor.parameter] =
        std::clamp( frequency + ( right || repeat_right ? 1
                                  : left || repeat_left ? -1
                                                        : 0 ) *
                                  std::max( 1, frequency / 20 ),
                    20, 20000 );
      bus.set_equalizer_settings( slot, settings );
      unlock();
    }
  } else if ( navigation.page() == Page::EffectsMixer ) {
    if ( mixer_editing ) {
      if ( back || confirm )
        mixer_editing = false;
      else if ( left || right || repeat_left || repeat_right || up || down ||
                repeat_up || repeat_down ) {
        const int delta = ( right || repeat_right ? 1
                            : left || repeat_left ? -1
                            : up || repeat_up     ? 10
                            : down || repeat_down ? -10
                                                  : 0 );
        lock();
        Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                        ? *tracks.tracks[mixer_item]
                        : tracks.master;
        if ( mixer_parameter == 0 ) {
          if ( mixer_item < static_cast<int>( tracks.tracks.size() ) )
            bus.set_track_db( bus.track_db() + delta );
          else
            bus.set_master_db( bus.master_db() + delta );
        } else
          bus.set_pan( bus.pan() + delta );
        unlock();
      }
    } else {
      if ( up || down || repeat_up || repeat_down )
        mixer_parameter = up || repeat_up ? 0 : 1;
      if ( left || repeat_left )
        mixer_item = std::max( 0, mixer_item - 1 );
      if ( right || repeat_right )
        mixer_item =
          std::min( static_cast<int>( tracks.tracks.size() ), mixer_item + 1 );
      if ( controls.r2 && ( confirm || back ) &&
           mixer_item < static_cast<int>( tracks.tracks.size() ) ) {
        lock();
        Mixer & bus = *tracks.tracks[mixer_item];
        if ( confirm )
          bus.set_solo( !bus.solo() );
        else
          bus.set_muted( !bus.muted() );
        unlock();
      } else if ( confirm ) {
        mixer_editing = true;
      }
    }
    if ( trigger && !mixer_editing ) {
      effect_slot = 0;
      navigation.show( Page::TrackEffects );
    }
  }
}
