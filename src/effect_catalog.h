#pragma once

#include "mixer.h"
#include "navigation.h"
#include <array>
#include <cstddef>

struct EffectEditorState {
  int parameter = 0;
  bool editing = false;
};

using EffectEditorStates = std::array<EffectEditorState, effect_count>;

inline EffectEditorState & effect_editor_state( EffectEditorStates & states,
                                                Effect effect ) {
  return states.at( static_cast<size_t>( effect ) );
}

inline const EffectEditorState &
effect_editor_state( const EffectEditorStates & states, Effect effect ) {
  return states.at( static_cast<size_t>( effect ) );
}

struct EffectDescriptor {
  Effect effect;
  const char * name;
  const char * page_title;
  const char * added_message;
  Page page;
  size_t parameter_count;
  bool has_editor;
  bool confirm_before_navigation;
};

// Keep effect names, editor routes, and editable parameter counts together.
// The order follows Effect so the same table drives the effect selector.
inline constexpr std::array<EffectDescriptor, effect_count> effect_catalog{ {
  { Effect::None, "None", "", "Effect removed", Page::EffectsMixer, 0, false,
    false },
  { Effect::Limiter, "Limiter", "Limiter", "Limiter added", Page::Limiter, 1,
    true, true },
  { Effect::Compressor, "Compressor", "Compressor", "Compressor added",
    Page::Compressor, 6, true, false },
  { Effect::Equalizer, "3-Band EQ", "Equalizer", "Equalizer added",
    Page::Equalizer, 3, true, true },
  { Effect::Sidechain, "Sidechain", "Sidechain", "Sidechain added",
    Page::Sidechain, 5, true, false },
  { Effect::Drive, "Drive", "Drive", "Drive added", Page::Drive, 3, true,
    false },
  { Effect::Clipper, "Clipper", "Clipper", "Clipper added", Page::Clipper, 3,
    true, false },
  { Effect::Maximizer, "Maximizer", "Maximizer", "Maximizer added",
    Page::Maximizer, 5, true, false },
  { Effect::Reverb, "Reverb", "Reverb", "Reverb added", Page::Reverb, 4, true,
    false },
} };

inline const EffectDescriptor & effect_descriptor( Effect effect ) {
  const auto index = static_cast<size_t>( effect );
  return index < effect_catalog.size() ? effect_catalog[index]
                                       : effect_catalog.front();
}

inline const EffectDescriptor * effect_descriptor_for_page( Page page ) {
  for ( const auto & descriptor : effect_catalog )
    if ( descriptor.has_editor && descriptor.page == page )
      return &descriptor;
  return nullptr;
}

inline Effect effect_from_option( size_t option ) {
  return option < effect_catalog.size() ? effect_catalog[option].effect
                                        : Effect::None;
}
