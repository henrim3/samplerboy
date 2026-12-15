#pragma once
#include "screen_renderer.h"

void draw_soundmaker_screens( SDL_Renderer * renderer, Navigation & navigation,
                              AudioSoundmaker & sound,
                              WaveformView & display_view,
                              SamplerSoundmaker * sampler,
                              const ScreenState & state,
                              const std::vector<float> & peaks,
                              const std::vector<SampleRegion> & chop_preview );
enum class ChopGridMode { Chop, ComboPicker, Selection };
void draw_chop_grid_screen( SDL_Renderer * renderer,
                            const SamplerSoundmaker & sampler,
                            const ScreenState & state,
                            const GridWaveforms & waveforms,
                            ChopGridMode mode = ChopGridMode::Chop );
void draw_combo_pads_screen( SDL_Renderer * renderer,
                             const SamplerSoundmaker & sampler,
                             const ScreenState & state, bool editing_map,
                             const ComboPadWaveforms & waveforms );
void draw_multisampler_grid_screen( SDL_Renderer * renderer,
                                    const ScreenState & state,
                                    const MultiSamplerSoundmaker & multisampler,
                                    const GridWaveforms & waveforms );
void draw_waveform_body( SDL_Renderer * renderer, Navigation & navigation,
                         AudioSoundmaker & sound, WaveformView & display_view,
                         SamplerSoundmaker * sampler, const ScreenState & state,
                         const std::vector<float> & peaks,
                         const std::vector<SampleRegion> & chop_preview );
void draw_waveform_playheads( SDL_Renderer * renderer,
                              const WaveformView & display_view,
                              const ScreenState & state );
void draw_sequencer_screen( SDL_Renderer * renderer, const ScreenState & state,
                            SamplerSoundmaker * sampler,
                            size_t first_sequence_row );
void draw_mixer_screens( SDL_Renderer * renderer, Navigation & navigation,
                         const ScreenState & state,
                         const MixerLevels & meter_levels,
                         const EffectMeters & effect_meter );
