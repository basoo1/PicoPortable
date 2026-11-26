cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.0)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_BOARD pico CACHE STRING "Board type")

include(pico_sdk_import.cmake)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

project(PicoPortable C CXX ASM)

pico_sdk_init()

add_executable(PicoPortable
    src/PicoPortable.c
    src/hardware/display.c
    src/hardware/buttons.c
    src/hardware/clock.c
    src/engine/graphics.c
    src/engine/input_manager.c
    src/engine/main_menu.c
    src/engine/math2d.c
    src/engine/flash_store.c
    src/engine/r3d/r3d_math.c
    src/engine/r3d/r3d_span.c
    src/engine/r3d/r3d_framebuf.c
    src/engine/r3d/r3d_render.c
    src/games/space_invaders/space_invaders.c
    src/games/chimera3d/chimera3d.c
    src/games/chimera3d/chimera_scene.c
)
pico_set_program_name(PicoPortable "PicoPortable")
pico_set_program_version(PicoPortable "0.1")

pico_enable_stdio_uart(PicoPortable 0)
pico_enable_stdio_usb(PicoPortable 1)

target_link_libraries(PicoPortable
    pico_stdlib
    pico_multicore
    hardware_spi
    hardware_dma
    hardware_flash
    hardware_sync
    hardware_clocks
    hardware_vreg
    hardware_divider
)

# Keep clk_peri tied to PLL_SYS on overclock so SPI1 can run above 24 MHz.
target_compile_definitions(PicoPortable PRIVATE
    PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1
)

target_include_directories(PicoPortable PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/src/hardware
    ${CMAKE_CURRENT_LIST_DIR}/src/engine
    ${CMAKE_CURRENT_LIST_DIR}/src/games/space_invaders
    ${CMAKE_CURRENT_LIST_DIR}/src/games/chimera3d
)

pico_add_extra_outputs(PicoPortable)
