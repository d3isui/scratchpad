cmake_minimum_required(VERSION 3.20)
project(ScratchPad VERSION 1.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)

# ---- SDL3 (window, gamepads, file dialogs), built static ----
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL
  GIT_TAG        release-3.4.22
  GIT_SHALLOW    TRUE)

# ---- Dear ImGui (UI) ----
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui
  GIT_TAG        v1.93.1
  GIT_SHALLOW    TRUE)

# ---- miniaudio (audio output, decoding, WAV recording) ----
FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio
  GIT_TAG        0.11.26
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  do-not-add-subdirectory)

# ---- RtMidi (MIDI input for the hardware turntable) — compiled straight into the app ----
FetchContent_Declare(rtmidi
  GIT_REPOSITORY https://github.com/thestk/rtmidi
  GIT_TAG        6.1.0
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  do-not-add-subdirectory)

FetchContent_MakeAvailable(SDL3 imgui miniaudio rtmidi)

# ---- Embed fonts into the binary ----
function(embed_binary in_file var_name out_file)
  file(READ "${in_file}" hex HEX)
  string(LENGTH "${hex}" hex_len)
  math(EXPR byte_len "${hex_len} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
  # Break into lines of 32 bytes so no compiler chokes on one enormous line
  string(REPEAT "0x[0-9a-f][0-9a-f]," 32 row_pattern)
  string(REGEX REPLACE "(${row_pattern})" "\\1\n" hex "${hex}")
  file(WRITE "${out_file}" "#pragma once\n// Generated from ${in_file}\nstatic const unsigned int ${var_name}_size = ${byte_len};\nstatic const unsigned char ${var_name}[] = {${hex}};\n")
endfunction()
set(GEN_DIR "${CMAKE_BINARY_DIR}/generated")
embed_binary("${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf" font_roboto "${GEN_DIR}/font_roboto.h")
embed_binary("${imgui_SOURCE_DIR}/misc/fonts/Cousine-Regular.ttf" font_cousine "${GEN_DIR}/font_cousine.h")

add_executable(scratchpad
  src/main.cpp
  src/app.cpp
  src/engine.cpp
  src/sample.cpp
  src/input.cpp
  src/settings.cpp
  src/ui.cpp
  src/selftest.cpp
  src/midi_turntable.cpp
  src/kits.cpp
  src/ui_beat.cpp
  src/beat/beat.cpp
  src/beat/drums.cpp
  src/beat/generator.cpp
  src/beat/sequencer.cpp
  src/beat/studio.cpp
  src/miniaudio_impl.c
  ${rtmidi_SOURCE_DIR}/RtMidi.cpp
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(scratchpad PRIVATE
  src ${GEN_DIR} ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${miniaudio_SOURCE_DIR} ${rtmidi_SOURCE_DIR})
target_compile_definitions(scratchpad PRIVATE SCRATCHPAD_VERSION="${PROJECT_VERSION}")
target_link_libraries(scratchpad PRIVATE SDL3::SDL3-static)

if(WIN32)
  set(ICON_PATH "${CMAKE_SOURCE_DIR}/assets/scratchpad.ico")
  configure_file(assets/scratchpad.rc.in "${GEN_DIR}/scratchpad.rc" @ONLY)
  target_sources(scratchpad PRIVATE "${GEN_DIR}/scratchpad.rc")
  set_target_properties(scratchpad PROPERTIES WIN32_EXECUTABLE TRUE)
  target_compile_definitions(scratchpad PRIVATE __WINDOWS_MM__)
  target_link_libraries(scratchpad PRIVATE winmm)
  if(MINGW)
    target_link_options(scratchpad PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
else()
  include(GNUInstallDirs)
  install(TARGETS scratchpad RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES assets/scratchpad.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES assets/scratchpad.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
  find_package(Threads REQUIRED)
  find_package(ALSA REQUIRED) # libasound2-dev: MIDI input
  target_compile_definitions(scratchpad PRIVATE __LINUX_ALSA__)
  target_link_libraries(scratchpad PRIVATE ALSA::ALSA)
  target_link_libraries(scratchpad PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
  # Portable Linux binary: bundle the C++ runtime
  target_link_options(scratchpad PRIVATE -static-libstdc++ -static-libgcc)
endif()
