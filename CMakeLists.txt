cmake_minimum_required(VERSION 3.25)
project(projekt_ai LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
endif()

find_package(Stb REQUIRED)

add_library(iso_core STATIC
  src/core/color.cpp
  src/core/image.cpp
  src/core/pixelizer.cpp
  src/core/projection.cpp
  src/core/scaling.cpp
  src/core/tiles.cpp)
target_include_directories(iso_core PUBLIC src PRIVATE ${Stb_INCLUDE_DIR})

# utf8.manifest makes Windows treat narrow paths as UTF-8, so folders such as
# C:\Users\Miłosz open correctly. Every executable needs it.
add_executable(isotool src/tool/main.cpp cmake/utf8.manifest)
target_link_libraries(isotool PRIVATE iso_core)

include(CTest)
if(BUILD_TESTING)
  find_package(Catch2 3 CONFIG REQUIRED)
  add_executable(core_tests tests/core_tests.cpp cmake/utf8.manifest)
  target_link_libraries(core_tests PRIVATE iso_core Catch2::Catch2WithMain)
  include(Catch)
  catch_discover_tests(core_tests)
endif()
