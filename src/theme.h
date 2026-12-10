#pragma once

#include "sdl2_compat.h"
#include <array>
#include <cstddef>

enum class ThemeId { Classic, RetroGreenLcd };

inline ThemeId next_theme( ThemeId id ) {
  return id == ThemeId::Classic ? ThemeId::RetroGreenLcd : ThemeId::Classic;
}

inline const char * theme_name( ThemeId id ) {
  return id == ThemeId::Classic ? "Classic" : "Retro Green LCD";
}

enum class ThemeColor {
  Background,
  BackgroundRaised,
  Surface,
  SurfaceDark,
  SurfaceAlt,
  Grid,
  GridStrong,
  Text,
  TextMuted,
  Muted,
  Accent,
  AccentMuted,
  AccentStrong,
  Highlight,
  Success,
  SuccessMuted,
  Warning,
  WarningMuted,
  Error,
  Selection,
  SelectionMuted,
  SelectionTint,
  TrackA,
  TrackB,
  TrackC,
  TrackD,
  TrackE,
  TrackF,
  TrackG,
  TrackH,
  MeterZero,
  MeterOther,
  EqPositive,
  EqNegative,
  BeatMeasure,
  Beat,
  BeatSixteenth,
  BeatMinor,
  PeakStrong,
  PeakSoft,
  Count
};

struct Theme {
  std::array<SDL_Color, static_cast<size_t>( ThemeColor::Count )> colors;
};

inline constexpr SDL_Color rgb( Uint8 red, Uint8 green, Uint8 blue,
                                Uint8 alpha = 255 ) {
  return { red, green, blue, alpha };
}

inline const Theme & get_theme( ThemeId id ) {
  static const Theme classic{ {
    rgb( 0, 0, 0 ),          // Background
    rgb( 15, 18, 24 ),       // BackgroundRaised
    rgb( 50, 60, 75 ),       // Surface
    rgb( 45, 50, 58 ),       // SurfaceDark
    rgb( 38, 44, 52 ),       // SurfaceAlt
    rgb( 75, 80, 88 ),       // Grid
    rgb( 75, 82, 94 ),       // GridStrong
    rgb( 255, 255, 255 ),    // Text
    rgb( 190, 195, 205 ),    // TextMuted
    rgb( 125, 130, 140 ),    // Muted
    rgb( 125, 190, 255 ),    // Accent
    rgb( 90, 170, 230 ),     // AccentMuted
    rgb( 60, 145, 195 ),     // AccentStrong
    rgb( 255, 220, 90 ),     // Highlight
    rgb( 80, 220, 125 ),     // Success
    rgb( 80, 240, 120 ),     // SuccessMuted
    rgb( 255, 210, 70 ),     // Warning
    rgb( 255, 230, 60 ),     // WarningMuted
    rgb( 130, 20, 20 ),      // Error
    rgb( 255, 205, 110 ),    // Selection
    rgb( 220, 160, 60 ),     // SelectionMuted
    rgb( 255, 190, 55, 90 ), // SelectionTint
    rgb( 100, 200, 255 ),    // TrackA
    rgb( 255, 170, 80 ),     // TrackB
    rgb( 220, 120, 255 ),    // TrackC
    rgb( 100, 240, 160 ),    // TrackD
    rgb( 255, 110, 130 ),    // TrackE
    rgb( 100, 230, 230 ),    // TrackF
    rgb( 255, 230, 100 ),    // TrackG
    rgb( 190, 190, 255 ),    // TrackH
    rgb( 100, 110, 125 ),    // MeterZero
    rgb( 55, 60, 68 ),       // MeterOther
    rgb( 80, 220, 125 ),     // EqPositive
    rgb( 95, 160, 245 ),     // EqNegative
    rgb( 160, 160, 170 ),    // BeatMeasure
    rgb( 75, 85, 100 ),      // Beat
    rgb( 65, 75, 90 ),       // BeatSixteenth
    rgb( 45, 50, 60 ),       // BeatMinor
    rgb( 235, 80, 65 ),      // PeakStrong
    rgb( 70, 195, 65 )       // PeakSoft
  } };
  static const Theme retro_green_lcd{ {
    rgb( 168, 198, 78 ),   // Background
    rgb( 184, 211, 91 ),   // BackgroundRaised
    rgb( 156, 184, 67 ),   // Surface
    rgb( 127, 151, 55 ),   // SurfaceDark
    rgb( 164, 191, 77 ),   // SurfaceAlt
    rgb( 119, 139, 54 ),   // Grid
    rgb( 91, 109, 47 ),    // GridStrong
    rgb( 60, 65, 44 ),     // Text
    rgb( 79, 86, 52 ),     // TextMuted
    rgb( 97, 106, 59 ),    // Muted
    rgb( 73, 88, 42 ),     // Accent
    rgb( 83, 99, 46 ),     // AccentMuted
    rgb( 61, 74, 38 ),     // AccentStrong
    rgb( 52, 61, 37 ),     // Highlight
    rgb( 62, 79, 40 ),     // Success
    rgb( 74, 92, 44 ),     // SuccessMuted
    rgb( 93, 105, 45 ),    // Warning
    rgb( 102, 114, 49 ),   // WarningMuted
    rgb( 111, 60, 40 ),    // Error
    rgb( 48, 57, 37 ),     // Selection
    rgb( 72, 82, 42 ),     // SelectionMuted
    rgb( 48, 57, 37, 90 ), // SelectionTint
    rgb( 61, 79, 40 ),     // TrackA
    rgb( 75, 92, 43 ),     // TrackB
    rgb( 89, 104, 45 ),    // TrackC
    rgb( 103, 117, 47 ),   // TrackD
    rgb( 67, 84, 41 ),     // TrackE
    rgb( 82, 98, 43 ),     // TrackF
    rgb( 98, 111, 46 ),    // TrackG
    rgb( 113, 124, 49 ),   // TrackH
    rgb( 110, 127, 53 ),   // MeterZero
    rgb( 82, 97, 46 ),     // MeterOther
    rgb( 62, 79, 40 ),     // EqPositive
    rgb( 73, 88, 42 ),     // EqNegative
    rgb( 77, 93, 45 ),     // BeatMeasure
    rgb( 91, 106, 48 ),    // Beat
    rgb( 104, 120, 51 ),   // BeatSixteenth
    rgb( 119, 139, 54 ),   // BeatMinor
    rgb( 52, 61, 37 ),     // PeakStrong
    rgb( 73, 96, 41 )      // PeakSoft
  } };
  return id == ThemeId::Classic ? classic : retro_green_lcd;
}

inline ThemeId & active_theme_id() {
  static ThemeId id = ThemeId::RetroGreenLcd;
  return id;
}

inline void set_active_theme( ThemeId id ) {
  active_theme_id() = id;
}

inline void draw_color( SDL_Renderer * renderer, ThemeColor color,
                        Uint8 alpha = 255 ) {
  SDL_Color value =
    get_theme( active_theme_id() ).colors[static_cast<size_t>( color )];
  SDL_SetRenderDrawColor( renderer, value.r, value.g, value.b,
                          alpha == 255 ? value.a : alpha );
}

inline void draw_contrasting_cursor( SDL_Renderer * renderer,
                                     const SDL_FRect & rect ) {
  draw_color( renderer, ThemeColor::Text );
  SDL_RenderRect( renderer, &rect );
  SDL_FRect inner{ rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2 };
  if ( inner.w > 1 && inner.h > 1 ) {
    draw_color( renderer, ThemeColor::Background );
    SDL_RenderRect( renderer, &inner );
  }
}
