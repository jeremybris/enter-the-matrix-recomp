cmake_minimum_required(VERSION 3.20)

# ============================================================================
# YOUR_GAME_NAME - Static Recompilation
#
# Copy this template to your game project root and customize:
#   1. Change the project name below
#   2. Set XBOXRECOMP_DIR to where you cloned xboxrecomp
#   3. Adjust source file lists as you add game-specific code
#   4. Add any game-specific compile definitions or link libraries
# ============================================================================

project(etm C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Common definitions
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

# ── xboxrecomp toolkit ──────────────────────────────────────────
#
# Option A: xboxrecomp as a subdirectory (simplest)
#   Place xboxrecomp/ next to your game project and use a relative path.
#
# Option B: find_package (if you install xboxrecomp system-wide)
#   find_package(xboxrecomp REQUIRED)
#
# Adjust this path to point to your xboxrecomp clone:
set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../xboxrecomp" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")

# Add xboxrecomp as a subdirectory -- this builds all 6 runtime libraries
# and provides the 'xboxrecomp' umbrella target to link against.
# Linux: the game drives the NV2A pushbuffer executor directly, so the
# toolkit's OpenGL Direct3D 8 layer (and its libepoxy dependency) is left out.
if(NOT WIN32)
    set(XBOXRECOMP_BUILD_D3D8 OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)

# ── Recompiled game executable ──────────────────────────────────

# Collect generated recompiled code.
# The recomp pipeline outputs files into src/recomp/gen/.
# With --split 1000, you get gen_0000.c, gen_0001.c, etc.
# CONFIGURE_DEPENDS so re-running the recompiler picks up added/removed files
# without a manual re-configure. A plain GLOB is evaluated once at configure
# time, so a newly generated file (an extra chunk, recomp_stubs_unresolved.c)
# is silently left out of the build and shows up as unresolved externals.
# Two releases of the game can be built, each from its own executable and so
# with its own generated code. ETM_REV0 builds the first USA release (XBE
# version 0x6703) as etm_rev0; the default is USA Rev 1 (0x6708) as etm.
# The first release's hooks are a translated copy of src/etm_overrides.c,
# written into its gen folder by tools/rev0_overrides.py (see regen.ps1).
option(ETM_REV0 "Build for the first USA release instead of Rev 1" OFF)
if(ETM_REV0)
    set(ETM_GEN gen_rev0)
    set(ETM_TARGET etm_rev0)
else()
    set(ETM_GEN gen)
    set(ETM_TARGET etm)
endif()
file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "src/recomp/${ETM_GEN}/*.c")

# Core game sources
set(GAME_SOURCES
    src/recomp_manual.c
    # Add game-specific sources here, e.g.:
    # src/asset_loader.c
    # src/custom_renderer.c
)

# The recomp pipeline also generates a dispatch header and function declarations.
# These are included by the generated .c files:
#   src/recomp/gen/recomp_funcs.h    - extern declarations for all recompiled functions
#   src/recomp/recomp_dispatch.h     - binary search dispatch table
#   src/recomp/recomp_types.h        - register model, ICALL macros, MEM helpers

if(NOT ETM_REV0)
    list(APPEND GAME_SOURCES src/etm_overrides.c)
endif()
if(WIN32)
    list(APPEND GAME_SOURCES src/main.c src/launcher_support.c)
else()
    list(APPEND GAME_SOURCES src/main_posix.c src/launcher_support_posix.c)
endif()

add_executable(${ETM_TARGET} WIN32
    ${GAME_SOURCES}
    ${RECOMP_GEN_SOURCES}
)
if(ETM_REV0)
    target_compile_definitions(${ETM_TARGET} PRIVATE ETM_REV0)
endif()

# Link against the xboxrecomp umbrella target (all 6 runtime libraries)
target_link_libraries(${ETM_TARGET} PRIVATE xboxrecomp)

# Include paths for generated recomp headers
target_include_directories(${ETM_TARGET} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp/${ETM_GEN}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp
    ${XBOXRECOMP_DIR}/include
    ${XBOXRECOMP_DIR}/src/d3d      # d3d8_xbox.h, for the umbrella header
)

# Windows SDK libraries needed at link time
if(WIN32)
target_link_libraries(${ETM_TARGET} PRIVATE
    d3d11
    dxgi
    dxguid
    $<IF:$<BOOL:${MINGW}>,xinput1_4,xinput>   # see src/input/CMakeLists.txt
    winmm
    # Lets the fault handler resolve the host RIP back to the generated
    # function's symbol, i.e. to the guest function that faulted.
    dbghelp
)
else()
    # GCC/Clang: the generated code is x86 arithmetic written as C. It relies
    # on wrapping signed overflow and on reading memory through any type, so
    # both are made defined. -O1 keeps the 95 MB of generated code buildable
    # on an ordinary machine. -rdynamic lets the crash report name functions.
    file(GLOB_RECURSE _etm_gen "${CMAKE_CURRENT_SOURCE_DIR}/src/recomp/${ETM_GEN}/recomp_*.c")
    target_compile_options(${ETM_TARGET} PRIVATE -fwrapv -fno-strict-aliasing -w)
    set_source_files_properties(${_etm_gen} PROPERTIES COMPILE_OPTIONS "-O1")
    # The software renderer lives in the toolkit's kernel library and is the
    # frame rate: build it as the Windows build does (/Ob3 /arch:AVX2 /fp:fast).
    target_compile_options(xbox_kernel PRIVATE -O3 -mavx2 -mfma -ffast-math -fno-finite-math-only)
    target_link_options(${ETM_TARGET} PRIVATE -rdynamic)
    target_link_libraries(${ETM_TARGET} PRIVATE m pthread)
endif()

# MSVC-specific: large address aware, increase section limit for big generated files
if(MSVC)
    target_link_options(${ETM_TARGET} PRIVATE
        /LARGEADDRESSAWARE
    )
    # The generated code files can be very large. Increase object file section limit.
    target_compile_options(${ETM_TARGET} PRIVATE /bigobj)
endif()

# ── Game-specific additions ─────────────────────────────────────
#
# Add any game-specific libraries, loaders, or custom renderers below.
# Examples:
#
# # Custom texture loader for your game's format
# target_sources(${ETM_TARGET} PRIVATE src/texture_loader.c)
#
# # If your game uses RenderWare, you may need a RW bridge layer
# target_sources(${ETM_TARGET} PRIVATE src/rw_bridge.c)
#
# # Additional compile definitions for debugging
# target_compile_definitions(${ETM_TARGET} PRIVATE
#     ENABLE_ICALL_TRACE=1
#     VERBOSE_KERNEL_LOG=1
# )
