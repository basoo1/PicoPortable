@echo off
setlocal enabledelayedexpansion

set "TOOLCHAIN_PATH=%USERPROFILE%\.pico-sdk\w64devkit\bin"
if exist "%TOOLCHAIN_PATH%\gcc.exe" (
    set "PATH=%TOOLCHAIN_PATH%;%PATH%"
) else (
    where gcc >nul 2>&1
    if errorlevel 1 (
        echo [ERROR] gcc not found in PATH or %TOOLCHAIN_PATH%
        echo Install MinGW-w64 / w64devkit / MSYS2 and ensure gcc is available.
        exit /b 1
    )
)

cd /d "%~dp0\.."

set "CFLAGS=-O2 -Wall -Wextra -DR3D_SIMULATOR=1"
set "INC=-I simulator/include -I simulator/src -I src -I src/hardware -I src/engine -I src/games/space_invaders -I src/games/chimera3d"
set "COMMON=simulator/src/sim_platform.c simulator/src/sim_display.c simulator/src/sim_buttons.c simulator/src/sim_flash_store.c src/engine/graphics.c src/engine/input_manager.c src/engine/main_menu.c src/engine/math2d.c src/engine/r3d/r3d_math.c src/engine/r3d/r3d_span.c src/engine/r3d/r3d_framebuf.c src/engine/r3d/r3d_render.c src/games/space_invaders/space_invaders.c src/games/chimera3d/chimera3d.c src/games/chimera3d/chimera_scene.c"
set "LIBS=-lgdi32 -lwinmm -lm"

gcc %CFLAGS% %INC% %COMMON% simulator/src/sim_main.c %LIBS% -o PicoPortable_Sim.exe

if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Compilation failed.
    exit /b %ERRORLEVEL%
)

echo [OK] Built PicoPortable_Sim.exe

if "%1"=="--run" (
    start "" PicoPortable_Sim.exe
)
