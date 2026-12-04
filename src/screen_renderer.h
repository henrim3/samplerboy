#pragma once
#include "audio_soundmaker.h"
#include "file_explorer.h"
#include "navigation.h"
#include "sampler_soundmaker.h"
#include "waveform_view.h"
#include <SDL3/SDL.h>
#include <string>
#include <vector>

class ScreenRenderer {
public:
  void reset() {
    _peak_length = 0;
  }
  void draw( SDL_Renderer * renderer, Navigation & navigation,
             FileExplorer & explorer, AudioSoundmaker & sound,
             WaveformView & view, int item, bool editing, bool popup,
             const std::string & message, SamplerSoundmaker * sampler,
             bool sampler_choice, int chop_count, bool sound_menu,
             bool switch_popup );

private:
  std::vector<float> _peaks;
  size_t _peak_begin = 0, _peak_length = 0;
};
