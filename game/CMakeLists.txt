# Game Title (original Xbox), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(game LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, two folders up inside the SDK's templates, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../..)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XbeRecomp.cmake)

file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER XBE_HOST_SOURCES EXCLUDE REGEX "/src/game/")

# partitions as xbe_symbols wrote them into config/game.toml
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml)
    file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
    string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
endif()
# no config yet: build.bat writes it with xbe_symbols, the change reconfigures
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 8)
endif()

# target name = GAME_EXE in build.bat, xbe = GAME_XBE
add_xbe_image(EnterTheMatrix default.xbe game.toml ${GAME_PARTITIONS} game)

# LOCAL (ETM): issue #11, RecompLauncher achievements. The Recomp Achievements library (Ripalda, Recomp Achievements License 1.0)
# is kept in third_party_rl/ and is NOT part of the public source repository. It is built in only when that folder is here, so a
# source checkout without it still builds, without the reporting. Outside RecompLauncher (no RL_SESSION) every call does nothing.
set(ETM_RL_ACH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party_rl/rl_achievements)
if(EXISTS ${ETM_RL_ACH_DIR}/sdk/CMakeLists.txt)
    option(ETM_USE_RL_ACH "Report achievements to RecompLauncher (Recomp Achievements library)" ON)
endif()
if(ETM_USE_RL_ACH AND EXISTS ${ETM_RL_ACH_DIR}/sdk/CMakeLists.txt)
    add_subdirectory(${ETM_RL_ACH_DIR}/sdk ${CMAKE_BINARY_DIR}/rl_achievements)
    target_link_libraries(EnterTheMatrix PRIVATE rl_achievements)
    target_compile_definitions(EnterTheMatrix PRIVATE ETM_USE_RL_ACH)
endif()
