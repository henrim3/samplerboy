cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()
project(samplerboy LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(COPY words DESTINATION "${CMAKE_BINARY_DIR}")

if(MSVC AND VCPKG_TARGET_TRIPLET STREQUAL "x64-windows-static")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)
find_package(SDL2 CONFIG QUIET)
if(NOT TARGET SDL2::SDL2 AND NOT TARGET SDL2::SDL2-static)
    FetchContent_Declare(SDL2
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.12/SDL2-2.30.12.tar.gz
    )
    set(SDL_SHARED OFF CACHE BOOL "Build SDL2 as a shared library")
    set(SDL_STATIC ON CACHE BOOL "Build SDL2 as a static library")
    FetchContent_MakeAvailable(SDL2)
endif()
if(TARGET SDL2::SDL2)
    set(SAMPLERBOY_SDL_TARGET SDL2::SDL2)
else()
    set(SAMPLERBOY_SDL_TARGET SDL2::SDL2-static)
endif()
find_library(SDL2_GFX_LIBRARY NAMES SDL2_gfx SDL2_gfx-1.0 SDL2_gfx-static REQUIRED)
find_path(SDL2_GFX_INCLUDE_DIR SDL2_gfxPrimitives.h PATH_SUFFIXES SDL2 REQUIRED)

add_library(navigation src/navigation.cpp src/file_explorer.cpp src/audio_soundmaker.cpp src/time_stretch.cpp src/sampler_soundmaker.cpp src/multisampler_soundmaker.cpp src/chromatic_soundmaker.cpp src/load_wav.cpp src/project.cpp src/mixer.cpp src/tracks.cpp src/chop_marker_editor.cpp src/phone_capture.cpp)
target_compile_features(navigation PUBLIC cxx_std_17)
target_include_directories(navigation PUBLIC src ${SDL2_GFX_INCLUDE_DIR})
target_link_libraries(navigation PUBLIC ${SAMPLERBOY_SDL_TARGET} ${SDL2_GFX_LIBRARY} ${CMAKE_DL_LIBS})

add_executable(samplerboy
    src/main.cpp
    src/application.cpp
    src/application_render.cpp
    src/application_editing.cpp
    src/application_chop_input.cpp
    src/application_soundmaker_input.cpp
    src/application_menus.cpp
    src/application_page_menus.cpp
    src/application_file_explorer.cpp
    src/application_bounce.cpp
    src/application_effects.cpp
    src/application_sequencer_input.cpp
    src/application_startup.cpp
    src/application_phone.cpp
    src/application_multisampler_input.cpp
    src/application_stretch.cpp
    src/application_stretch_input.cpp
    src/audio_output.cpp
    src/screen_renderer.cpp
    src/screen_renderer_soundmaker.cpp
    src/screen_renderer_waveform.cpp
    src/screen_renderer_sequencer.cpp
    src/screen_renderer_mixer.cpp
    src/input_mapper.cpp
)
target_compile_features(samplerboy PRIVATE cxx_std_17)
target_link_libraries(samplerboy PRIVATE navigation)

include(CTest)
if(BUILD_TESTING)
    add_executable(phone_capture_test tests/phone_capture_test.cpp)
    target_link_libraries(phone_capture_test PRIVATE navigation)
    add_test(NAME phone_capture COMMAND phone_capture_test)
    add_executable(navigation_test tests/navigation_test.cpp)
    target_link_libraries(navigation_test PRIVATE navigation)
    add_test(NAME simulator_navigation COMMAND navigation_test)
    add_executable(file_explorer_test tests/file_explorer_test.cpp)
    target_link_libraries(file_explorer_test PRIVATE navigation)
    add_test(NAME file_explorer COMMAND file_explorer_test)
    add_executable(audio_soundmaker_test tests/audio_soundmaker_test.cpp)
    target_link_libraries(audio_soundmaker_test PRIVATE navigation)
    add_test(NAME audio_soundmaker COMMAND audio_soundmaker_test)
    add_executable(sample_seeking_test tests/sample_seeking_test.cpp)
    target_link_libraries(sample_seeking_test PRIVATE navigation)
    add_test(NAME sample_seeking COMMAND sample_seeking_test)
    add_executable(audio_import_test tests/audio_import_test.cpp src/audio_output.cpp)
    target_link_libraries(audio_import_test PRIVATE navigation)
    add_test(NAME audio_import COMMAND audio_import_test)
    add_executable(sampler_soundmaker_test tests/sampler_soundmaker_test.cpp)
    target_link_libraries(sampler_soundmaker_test PRIVATE navigation)
    add_test(NAME sampler_soundmaker COMMAND sampler_soundmaker_test)
    add_executable(combo_pads_test tests/combo_pads_test.cpp)
    target_link_libraries(combo_pads_test PRIVATE navigation)
    add_test(NAME combo_pads COMMAND combo_pads_test)
    add_executable(multisampler_test tests/multisampler_test.cpp src/audio_output.cpp)
    target_link_libraries(multisampler_test PRIVATE navigation)
    add_test(NAME multisampler COMMAND multisampler_test)
    add_executable(chromatic_soundmaker_test tests/chromatic_soundmaker_test.cpp src/audio_output.cpp)
    target_link_libraries(chromatic_soundmaker_test PRIVATE navigation)
    add_test(NAME chromatic_soundmaker COMMAND chromatic_soundmaker_test)
    add_executable(sequencer_test tests/sequencer_test.cpp)
    target_link_libraries(sequencer_test PRIVATE navigation)
    add_test(NAME sequencer COMMAND sequencer_test)
    add_executable(sequence_export_test tests/sequence_export_test.cpp src/audio_output.cpp)
    target_link_libraries(sequence_export_test PRIVATE navigation)
    add_test(NAME sequence_export COMMAND sequence_export_test)
    add_executable(sequence_bounce_test tests/sequence_bounce_test.cpp src/audio_output.cpp)
    target_link_libraries(sequence_bounce_test PRIVATE navigation)
    add_test(NAME sequence_bounce COMMAND sequence_bounce_test)
    add_executable(controls_test tests/controls_test.cpp)
    target_link_libraries(controls_test PRIVATE navigation)
    add_test(NAME controls COMMAND controls_test)
    add_executable(input_mapper_test tests/input_mapper_test.cpp src/input_mapper.cpp)
    target_link_libraries(input_mapper_test PRIVATE navigation)
    add_test(NAME input_mapper COMMAND input_mapper_test)
    add_executable(name_keyboard_test tests/name_keyboard_test.cpp)
    target_link_libraries(name_keyboard_test PRIVATE navigation)
    add_test(NAME name_keyboard COMMAND name_keyboard_test)
    add_executable(project_test tests/project_test.cpp src/audio_output.cpp)
    target_link_libraries(project_test PRIVATE navigation)
    add_test(NAME project COMMAND project_test)
    add_executable(mixer_test tests/mixer_test.cpp)
    target_link_libraries(mixer_test PRIVATE navigation)
    add_test(NAME mixer COMMAND mixer_test)

    get_property(test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS test_targets)
        if(target MATCHES "_test$")
            if(MSVC)
                target_compile_options(${target} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${target} PRIVATE -UNDEBUG)
            endif()
        endif()
    endforeach()
endif()
