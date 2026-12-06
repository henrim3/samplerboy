#pragma once

#include "audio_soundmaker.h"
#include <algorithm>

inline void preview_sample( AudioSoundmaker & sound, size_t start,
                            size_t end ) {
  sound.scrub( start, end );
}

inline size_t seek_sample( AudioSoundmaker & sound, size_t cursor, int delta,
                           size_t step, size_t low, size_t high ) {
  const size_t target = static_cast<size_t>( std::clamp<long long>(
    static_cast<long long>( cursor ) + delta * static_cast<long long>( step ),
    low, high ) );
  preview_sample( sound, target,
                  std::min( high, target + std::max<size_t>(
                                             1, sound.sample_rate() / 10 ) ) );
  return target;
}
