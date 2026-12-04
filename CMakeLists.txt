cmake_minimum_required(VERSION 3.20)
project(samplerboy LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.10/SDL3-3.2.10.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(SDL_SHARED OFF CACHE BOOL "Build SDL as a shared library")
set(SDL_STATIC ON CACHE BOOL "Build SDL as a static library")
FetchContent_MakeAvailable(SDL3)

add_library(navigation src/navigation.cpp src/file_explorer.cpp src/audio_soundmaker.cpp src/sampler_soundmaker.cpp src/load_wav.cpp)
target_compile_features(navigation PUBLIC cxx_std_17)
target_include_directories(navigation PUBLIC src)
target_link_libraries(navigation PUBLIC SDL3::SDL3)

add_executable(samplerboy src/main.cpp src/audio_output.cpp src/screen_renderer.cpp)
target_compile_features(samplerboy PRIVATE cxx_std_17)
target_link_libraries(samplerboy PRIVATE navigation)

include(CTest)
if(BUILD_TESTING)
    add_executable(navigation_test tests/navigation_test.cpp)
    target_link_libraries(navigation_test PRIVATE navigation)
    add_test(NAME simulator_navigation COMMAND navigation_test)
    add_executable(file_explorer_test tests/file_explorer_test.cpp)
    target_link_libraries(file_explorer_test PRIVATE navigation)
    add_test(NAME file_explorer COMMAND file_explorer_test)
    add_executable(audio_soundmaker_test tests/audio_soundmaker_test.cpp)
    target_link_libraries(audio_soundmaker_test PRIVATE navigation)
    add_test(NAME audio_soundmaker COMMAND audio_soundmaker_test)
    add_executable(sampler_soundmaker_test tests/sampler_soundmaker_test.cpp)
    target_link_libraries(sampler_soundmaker_test PRIVATE navigation)
    add_test(NAME sampler_soundmaker COMMAND sampler_soundmaker_test)
endif()
