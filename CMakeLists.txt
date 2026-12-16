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
  src/core/character_sheet.cpp
  src/core/color.cpp
  src/core/cutout.cpp
  src/core/image.cpp
  src/core/pixelizer.cpp
  src/core/projection.cpp
  src/core/scaling.cpp
  src/core/straighten.cpp
  src/core/tiles.cpp)
target_include_directories(iso_core PUBLIC src PRIVATE ${Stb_INCLUDE_DIR})

# The AI side. ONNX Runtime is the official Windows package, unpacked into runtime/.
find_package(nlohmann_json CONFIG REQUIRED)
file(GLOB ORT_DIR "${CMAKE_SOURCE_DIR}/runtime/onnxruntime/onnxruntime-win-x64-*")
if(NOT ORT_DIR)
  message(FATAL_ERROR "Unpack the ONNX Runtime win-x64 release into runtime/onnxruntime.")
endif()
add_library(iso_pipeline STATIC
  src/pipeline/backdrop.cpp
  src/pipeline/background.cpp
  src/pipeline/building.cpp
  src/pipeline/character.cpp
  src/pipeline/image_model.cpp
  src/pipeline/object.cpp
  src/pipeline/settings.cpp)
target_include_directories(iso_pipeline SYSTEM PRIVATE ${ORT_DIR}/include)
target_link_libraries(iso_pipeline
  PUBLIC iso_core
  PRIVATE nlohmann_json::nlohmann_json ${ORT_DIR}/lib/onnxruntime.lib)

# Windows ships an older onnxruntime.dll, so ours has to sit next to each program.
function(copy_onnxruntime target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      ${ORT_DIR}/lib/onnxruntime.dll $<TARGET_FILE_DIR:${target}>)
endfunction()

# utf8.manifest makes Windows treat narrow paths as UTF-8, so folders such as
# C:\Users\Miłosz open correctly. Every executable needs it.
add_executable(isotool src/tool/main.cpp cmake/utf8.manifest)
target_link_libraries(isotool PRIVATE iso_pipeline)
copy_onnxruntime(isotool)

add_library(iso_project STATIC src/project/project.cpp)
target_link_libraries(iso_project PUBLIC iso_core PRIVATE nlohmann_json::nlohmann_json)

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
add_executable(projekt_ai WIN32
  src/app/app.cpp src/app/create.cpp src/app/main.cpp src/app/ui.cpp cmake/utf8.manifest)
target_link_libraries(projekt_ai PRIVATE
  iso_pipeline iso_project nlohmann_json::nlohmann_json imgui::imgui SDL3::SDL3)
copy_onnxruntime(projekt_ai)

include(CTest)
if(BUILD_TESTING)
  find_package(Catch2 3 CONFIG REQUIRED)
  add_executable(core_tests tests/core_tests.cpp cmake/utf8.manifest)
  target_link_libraries(core_tests PRIVATE iso_core iso_project Catch2::Catch2WithMain)
  include(Catch)
  catch_discover_tests(core_tests)
endif()
