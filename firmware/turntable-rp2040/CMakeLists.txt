cmake_minimum_required(VERSION 3.13)

# Pico SDK: set PICO_SDK_PATH, or pass -DPICO_SDK_FETCH_FROM_GIT=ON to download it.
set(PICO_BOARD pico CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(scratchpad_turntable C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(FW_VERSION "0.1.0")

add_executable(scratchpad_turntable
  src/main.c
  src/usb_descriptors.c
  src/settings.c
  src/console.c
)
pico_generate_pio_header(scratchpad_turntable ${CMAKE_CURRENT_LIST_DIR}/src/quadrature_encoder.pio)

target_include_directories(scratchpad_turntable PRIVATE src)
target_compile_definitions(scratchpad_turntable PRIVATE FW_VERSION="${FW_VERSION}")
target_compile_options(scratchpad_turntable PRIVATE -Wall -Wextra -Wno-unused-parameter)

target_link_libraries(scratchpad_turntable PRIVATE
  pico_stdlib
  pico_unique_id
  pico_bootrom
  hardware_pio
  hardware_adc
  hardware_flash
  hardware_sync
  hardware_watchdog
  tinyusb_device
)

# We provide our own USB descriptors (MIDI + console), so no stdio over USB/UART.
pico_enable_stdio_usb(scratchpad_turntable 0)
pico_enable_stdio_uart(scratchpad_turntable 0)

set_target_properties(scratchpad_turntable PROPERTIES OUTPUT_NAME "scratchpad-turntable")
pico_add_extra_outputs(scratchpad_turntable) # .uf2 for drag-and-drop flashing
