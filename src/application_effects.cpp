#include "application.h"
#include <algorithm>

void Application::handle_effects_input( const InputState & controls ) {
  const bool up = controls.up, down = controls.down, left = controls.left,
             right = controls.right, confirm = controls.confirm,
             back = controls.back, trigger = controls.trigger,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down,
             repeat_left = controls.repeat_left,
             repeat_right = controls.repeat_right, y_up = controls.y_up;
  auto & mixer = *tracks.tracks[0];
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
      if ( effect == Effect::Limiter ) {
        limiter_editing = false;
        navigation.show( Page::Limiter );
      } else if ( effect == Effect::Compressor ) {
        compressor_parameter = 0;
        compressor_editing = false;
        navigation.show( Page::Compressor );
      } else if ( effect == Effect::Equalizer ) {
        equalizer_band = 0;
        equalizer_editing = false;
        navigation.show( Page::Equalizer );
      } else if ( effect == Effect::Sidechain ) {
        sidechain_parameter = 0;
        sidechain_editing = false;
        navigation.show( Page::Sidechain );
      } else if ( effect == Effect::Drive ) {
        drive_parameter = 0;
        drive_editing = false;
        navigation.show( Page::Drive );
      } else if ( effect == Effect::Clipper ) {
        clipper_parameter = 0;
        clipper_editing = false;
        navigation.show( Page::Clipper );
      } else if ( effect == Effect::Maximizer ) {
        maximizer_parameter = 0;
        maximizer_editing = false;
        navigation.show( Page::Maximizer );
      } else if ( effect == Effect::Reverb ) {
        reverb_parameter = 0;
        reverb_editing = false;
        navigation.show( Page::Reverb );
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
      effect_option = ( effect_option + ( up || repeat_up ? 8 : 1 ) ) % 9;
    else if ( controls.confirm_up ) {
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      bus.set_effect( static_cast<size_t>( effect_slot ),
                      static_cast<Effect>( effect_option ) );
      unlock();
      navigation.show( Page::TrackEffects );
      message =
        effect_option == static_cast<int>( Effect::Limiter ) ? "Limiter added"
        : effect_option == static_cast<int>( Effect::Compressor )
          ? "Compressor added"
        : effect_option == static_cast<int>( Effect::Equalizer )
          ? "Equalizer added"
        : effect_option == static_cast<int>( Effect::Sidechain )
          ? "Sidechain added"
        : effect_option == static_cast<int>( Effect::Drive )   ? "Drive added"
        : effect_option == static_cast<int>( Effect::Clipper ) ? "Clipper added"
        : effect_option == static_cast<int>( Effect::Maximizer )
          ? "Maximizer added"
        : effect_option == static_cast<int>( Effect::Reverb )
          ? "Reverb added"
          : "Effect removed";
    }
  } else if ( navigation.page() == Page::Limiter ) {
    if ( back ) {
      if ( limiter_editing )
        limiter_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( confirm ) {
      limiter_editing = !limiter_editing;
    } else if ( limiter_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int delta = ( right || repeat_right ? 1
                          : left || repeat_left ? -1
                                                : 0 ) +
                        ( up || repeat_up       ? 5
                          : down || repeat_down ? -5
                                                : 0 );
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      bus.set_pre_gain_db(
        static_cast<size_t>( effect_slot ),
        bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + delta );
      unlock();
    }
  } else if ( navigation.page() == Page::Compressor ) {
    if ( back ) {
      if ( compressor_editing )
        compressor_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( ( up || repeat_up ) && !compressor_editing ) {
      compressor_parameter = ( compressor_parameter + 5 ) % 6;
    } else if ( ( down || repeat_down ) && !compressor_editing ) {
      compressor_parameter = ( compressor_parameter + 1 ) % 6;
    } else if ( confirm ) {
      compressor_editing = !compressor_editing;
    } else if ( compressor_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings =
        bus.compressor_settings( static_cast<size_t>( effect_slot ) );
      switch ( compressor_parameter ) {
        case 0:
          bus.set_pre_gain_db(
            static_cast<size_t>( effect_slot ),
            bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + fine +
              coarse * 5 );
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
      bus.set_compressor_settings( static_cast<size_t>( effect_slot ),
                                   settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Sidechain ) {
    if ( back ) {
      if ( sidechain_editing )
        sidechain_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( !sidechain_editing &&
                ( up || down || repeat_up || repeat_down ) ) {
      sidechain_parameter =
        ( sidechain_parameter + ( up || repeat_up ? 4 : 1 ) ) % 5;
    } else if ( confirm ) {
      sidechain_editing = !sidechain_editing;
    } else if ( sidechain_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings =
        bus.sidechain_settings( static_cast<size_t>( effect_slot ) );
      if ( sidechain_parameter == 0 ) {
        const int count = static_cast<int>( tracks.tracks.size() );
        const int source = static_cast<int>( settings.source_track );
        settings.source_track = static_cast<size_t>(
          ( source + fine + coarse * 5 + count * 100 ) % count );
      } else if ( sidechain_parameter == 1 )
        settings.threshold_db += fine + coarse * 5;
      else if ( sidechain_parameter == 2 )
        settings.ratio_tenths += fine + coarse * 10;
      else if ( sidechain_parameter == 3 )
        settings.attack_ms += fine + coarse * 10;
      else
        settings.release_ms += fine + coarse * 10;
      bus.set_sidechain_settings( static_cast<size_t>( effect_slot ),
                                  settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Drive ) {
    if ( back ) {
      if ( drive_editing )
        drive_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( !drive_editing && ( up || down || repeat_up || repeat_down ) ) {
      drive_parameter = ( drive_parameter + ( up || repeat_up ? 2 : 1 ) ) % 3;
    } else if ( confirm ) {
      drive_editing = !drive_editing;
    } else if ( drive_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings = bus.drive_settings( static_cast<size_t>( effect_slot ) );
      if ( drive_parameter == 0 )
        settings.drive += fine + coarse * 10;
      else if ( drive_parameter == 1 )
        settings.mix += fine + coarse * 10;
      else
        settings.post_gain_db += fine + coarse * 5;
      bus.set_drive_settings( static_cast<size_t>( effect_slot ), settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Clipper ) {
    if ( back ) {
      if ( clipper_editing )
        clipper_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( !clipper_editing &&
                ( up || down || repeat_up || repeat_down ) ) {
      clipper_parameter =
        ( clipper_parameter + ( up || repeat_up ? 2 : 1 ) ) % 3;
    } else if ( confirm ) {
      clipper_editing = !clipper_editing;
    } else if ( clipper_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      if ( clipper_parameter == 0 )
        bus.set_pre_gain_db(
          static_cast<size_t>( effect_slot ),
          bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + fine +
            coarse * 5 );
      else {
        auto settings =
          bus.clipper_settings( static_cast<size_t>( effect_slot ) );
        if ( clipper_parameter == 1 )
          settings.ceiling_db += fine + coarse * 5;
        else
          settings.post_gain_db += fine + coarse * 5;
        bus.set_clipper_settings( static_cast<size_t>( effect_slot ),
                                  settings );
      }
      unlock();
    }
  } else if ( navigation.page() == Page::Maximizer ) {
    if ( back ) {
      if ( maximizer_editing )
        maximizer_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( !maximizer_editing &&
                ( up || down || repeat_up || repeat_down ) ) {
      maximizer_parameter =
        ( maximizer_parameter + ( up || repeat_up ? 4 : 1 ) ) % 5;
    } else if ( confirm ) {
      maximizer_editing = !maximizer_editing;
    } else if ( maximizer_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int fine = right || repeat_right ? 1 : left || repeat_left ? -1 : 0;
      const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings =
        bus.maximizer_settings( static_cast<size_t>( effect_slot ) );
      if ( maximizer_parameter == 0 )
        settings.threshold_db += fine + coarse * 5;
      else if ( maximizer_parameter == 1 )
        settings.ceiling_db += fine + coarse * 5;
      else if ( maximizer_parameter == 2 ) {
        if ( right || repeat_right )
          settings.soft_knee = true;
        else if ( left || repeat_left )
          settings.soft_knee = false;
      } else if ( maximizer_parameter == 3 )
        settings.makeup_gain_db += fine + coarse * 5;
      else
        settings.release_ms += fine + coarse * 100;
      bus.set_maximizer_settings( static_cast<size_t>( effect_slot ),
                                  settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Reverb ) {
    if ( back ) {
      if ( reverb_editing )
        reverb_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( !reverb_editing &&
                ( up || down || repeat_up || repeat_down ) ) {
      reverb_parameter = ( reverb_parameter + ( up || repeat_up ? 3 : 1 ) ) % 4;
    } else if ( confirm ) {
      reverb_editing = !reverb_editing;
    } else if ( reverb_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      const int delta = ( right || repeat_right ? 1
                          : left || repeat_left ? -1
                          : up || repeat_up     ? 10
                          : down || repeat_down ? -10
                                                : 0 );
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings = bus.reverb_settings( static_cast<size_t>( effect_slot ) );
      if ( reverb_parameter == 0 )
        settings.mix += delta;
      else if ( reverb_parameter == 1 )
        settings.decay += delta;
      else if ( reverb_parameter == 2 )
        settings.size += delta;
      else
        settings.tone += delta;
      bus.set_reverb_settings( static_cast<size_t>( effect_slot ), settings );
      unlock();
    }
  } else if ( navigation.page() == Page::Equalizer ) {
    if ( back ) {
      if ( equalizer_editing )
        equalizer_editing = false;
      else
        navigation.show( Page::TrackEffects );
    } else if ( confirm ) {
      equalizer_editing = !equalizer_editing;
    } else if ( equalizer_editing && trigger ) {
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings =
        bus.equalizer_settings( static_cast<size_t>( effect_slot ) );
      auto & type = equalizer_band == 0   ? settings.low_type
                    : equalizer_band == 1 ? settings.mid_type
                                          : settings.high_type;
      type =
        equalizer_band == 1
          ? ( type == EqBandType::Pass ? EqBandType::Peak : EqBandType::Pass )
          : static_cast<EqBandType>( ( static_cast<int>( type ) + 1 ) % 3 );
      bus.set_equalizer_settings( static_cast<size_t>( effect_slot ),
                                  settings );
      unlock();
    } else if ( !equalizer_editing &&
                ( up || down || repeat_up || repeat_down ) ) {
      equalizer_band = ( equalizer_band + ( up || repeat_up ? 2 : 1 ) ) % 3;
    } else if ( equalizer_editing &&
                ( left || right || up || down || repeat_left || repeat_right ||
                  repeat_up || repeat_down ) ) {
      lock();
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      auto settings =
        bus.equalizer_settings( static_cast<size_t>( effect_slot ) );
      int * values[]{ &settings.low_db, &settings.mid_db, &settings.high_db };
      int * frequencies[]{ &settings.low_hz, &settings.mid_hz,
                           &settings.high_hz };
      *values[equalizer_band] += up || repeat_up       ? 1
                                 : down || repeat_down ? -1
                                                       : 0;
      const int frequency = *frequencies[equalizer_band];
      *frequencies[equalizer_band] =
        std::clamp( frequency + ( right || repeat_right ? 1
                                  : left || repeat_left ? -1
                                                        : 0 ) *
                                  std::max( 1, frequency / 20 ),
                    20, 20000 );
      bus.set_equalizer_settings( static_cast<size_t>( effect_slot ),
                                  settings );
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
