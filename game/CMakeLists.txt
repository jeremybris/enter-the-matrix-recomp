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

# LOCAL (ETM): the first USA release. It is the same game built earlier, with the same code and data at other addresses
# (and a few differences, behind ETM_REV0 in the sources). Its executable, EnterTheMatrixRev0, is built from copies of
# the hooks and of config/game.toml in which tools/rev0/rev0_sources.cpp has replaced every Rev 1 address by the first
# release's, from config/rev0_map.txt. Built when that release's xbe is in assets/rev0.
set(REV0_XBE ${CMAKE_CURRENT_SOURCE_DIR}/assets/rev0/default.xbe)
if(EXISTS ${REV0_XBE})
    add_executable(rev0_sources tools/rev0/rev0_sources.cpp)
    target_compile_definitions(rev0_sources PRIVATE _CRT_SECURE_NO_WARNINGS)
    set(REV0_DIR ${CMAKE_BINARY_DIR}/rev0)
    set(REV0_MAP ${CMAKE_CURRENT_SOURCE_DIR}/config/rev0_map.txt)
    file(GLOB REV0_INPUTS CONFIGURE_DEPENDS src/game/*.cpp src/game/*.h src/game/*.inc)
    set(REV0_SOURCES)
    set(REV0_OUTPUTS)
    foreach(file ${REV0_INPUTS})
        get_filename_component(name ${file} NAME)
        list(APPEND REV0_OUTPUTS ${REV0_DIR}/game/${name})
        if(name MATCHES "\\.cpp$")
            list(APPEND REV0_SOURCES ${REV0_DIR}/game/${name})
        endif()
    endforeach()
    # the config goes to the compiler folder as game_rev0.toml: the executable picks a release's config by its entry
    add_custom_command(
        OUTPUT ${REV0_DIR}/sources.stamp
        BYPRODUCTS ${REV0_OUTPUTS} ${REV0_DIR}/config/game.toml
        COMMAND rev0_sources ${REV0_MAP} ${REV0_DIR}/game ${REV0_INPUTS}
        COMMAND rev0_sources ${REV0_MAP} ${REV0_DIR}/config --set "path=\"assets/rev0/default.xbe\""
                --set "out=\"generated/game_rev0\"" --set "library=\"EnterTheMatrixRev0.dll\""
                ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/compiler/config
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${REV0_DIR}/config/game.toml
                ${CMAKE_BINARY_DIR}/compiler/config/game_rev0.toml
        COMMAND ${CMAKE_COMMAND} -E touch ${REV0_DIR}/sources.stamp
        DEPENDS rev0_sources ${REV0_MAP} ${REV0_INPUTS} ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml
        COMMENT "Hooks and config for the first USA release"
        VERBATIM)
    add_custom_target(rev0_files DEPENDS ${REV0_DIR}/sources.stamp)
    set_source_files_properties(${REV0_SOURCES} PROPERTIES GENERATED TRUE)
    # its own disc manifest in place of Rev 1's
    list(FILTER XBE_HOST_SOURCES EXCLUDE REGEX "/game_manifest\\.cpp$")
    list(APPEND XBE_HOST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src_rev0/game_manifest.cpp)
    add_xbe_image(EnterTheMatrixRev0 default.xbe game.toml ${GAME_PARTITIONS} game_rev0
        CONFIG_FILE ${REV0_DIR}/config/game.toml XBE_FILE ${REV0_XBE}
        SOURCES ${REV0_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/src_rev0/rev0_fixes.cpp
        DEFINES ETM_REV0 DEPENDS rev0_files)
    # the headers the copies include are beside them
    target_include_directories(EnterTheMatrixRev0 BEFORE PRIVATE ${REV0_DIR}/game)
endif()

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
