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

add_library(navigation src/navigation.cpp)
target_compile_features(navigation PUBLIC cxx_std_17)
target_include_directories(navigation PUBLIC src)
target_link_libraries(navigation PUBLIC SDL3::SDL3)

add_executable(samplerboy src/main.cpp)
target_compile_features(samplerboy PRIVATE cxx_std_17)
target_link_libraries(samplerboy PRIVATE navigation)

include(CTest)
if(BUILD_TESTING)
    add_executable(navigation_test tests/navigation_test.cpp)
    target_link_libraries(navigation_test PRIVATE navigation)
    add_test(NAME simulator_navigation COMMAND navigation_test)
endif()
