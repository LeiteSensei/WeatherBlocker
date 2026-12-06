cmake_minimum_required(VERSION 3.21)

project(WeatherBlocker VERSION 0.2.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Optional auto-deploy of the built DLL:
#   SKYRIM_FOLDER       -> copies to <Skyrim>/Data/SKSE/Plugins
#   SKYRIM_MODS_FOLDER  -> copies to <mods>/WeatherBlocker/SKSE/Plugins (MO2/Vortex)
# ---------------------------------------------------------------------------
if(DEFINED ENV{SKYRIM_FOLDER} AND IS_DIRECTORY "$ENV{SKYRIM_FOLDER}/Data")
    set(OUTPUT_FOLDER "$ENV{SKYRIM_FOLDER}/Data")
endif()

if(DEFINED ENV{SKYRIM_MODS_FOLDER} AND IS_DIRECTORY "$ENV{SKYRIM_MODS_FOLDER}")
    set(OUTPUT_FOLDER "$ENV{SKYRIM_MODS_FOLDER}/${PROJECT_NAME}")
endif()

# ---------------------------------------------------------------------------
# CommonLibSSE-NG (alandtse fork, branch "ng").
# Not committed to this repository: the GitHub workflow clones it into
# lib/commonlibsse-ng, and for local builds you clone it there yourself:
#   git clone --depth 1 --branch ng --recurse-submodules https://github.com/alandtse/CommonLibSSE-NG.git lib/commonlibsse-ng
# ---------------------------------------------------------------------------
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lib/commonlibsse-ng/CMakeLists.txt")
    message(FATAL_ERROR "lib/commonlibsse-ng is missing. Clone alandtse/CommonLibSSE-NG (branch ng) into lib/commonlibsse-ng first.")
endif()

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(lib/commonlibsse-ng CommonLibSSE)

# With add_subdirectory the add_commonlibsse_plugin() helper is not defined automatically
# (it is normally brought in by find_package). Look for the cmake file that defines it
# inside the library and include it.
if(NOT COMMAND add_commonlibsse_plugin)
    file(GLOB_RECURSE _clib_cmake_files "${CMAKE_CURRENT_SOURCE_DIR}/lib/commonlibsse-ng/cmake/*.cmake")
    foreach(_clib_file IN LISTS _clib_cmake_files)
        file(STRINGS "${_clib_file}" _clib_hit REGEX "(function|FUNCTION|macro|MACRO)[ \t]*\\([ \t]*add_commonlibsse_plugin")
        if(_clib_hit)
            message(STATUS "add_commonlibsse_plugin is defined in: ${_clib_file}")
            include("${_clib_file}")
            break()
        endif()
    endforeach()
endif()

if(NOT COMMAND add_commonlibsse_plugin)
    message(FATAL_ERROR "Could not find the definition of add_commonlibsse_plugin. cmake files found in the library: ${_clib_cmake_files}")
endif()

find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

set(SOURCES
    src/main.cpp
    src/Settings.cpp
    src/WeatherDB.cpp
    src/RegionDB.cpp
    src/Blocker.cpp
    src/UI.cpp
)

# Generates SKSEPlugin_Version / SKSEPlugin_Query, declaring Address Library
# compatibility (including the format used by Skyrim 1.7.x).
add_commonlibsse_plugin(${PROJECT_NAME}
    AUTHOR "LeiteSensei"
    SOURCES ${SOURCES}
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
target_include_directories(${PROJECT_NAME} PRIVATE src)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_link_libraries(${PROJECT_NAME} PRIVATE spdlog::spdlog nlohmann_json::nlohmann_json)

if(DEFINED OUTPUT_FOLDER)
    set(DLL_FOLDER "${OUTPUT_FOLDER}/SKSE/Plugins")
    message(STATUS "SKSE plugin output folder: ${DLL_FOLDER}")

    add_custom_command(
        TARGET "${PROJECT_NAME}"
        POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${DLL_FOLDER}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${DLL_FOLDER}/$<TARGET_FILE_NAME:${PROJECT_NAME}>"
        VERBATIM
    )

    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_custom_command(
            TARGET "${PROJECT_NAME}"
            POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:${PROJECT_NAME}>" "${DLL_FOLDER}/$<TARGET_PDB_FILE_NAME:${PROJECT_NAME}>"
            VERBATIM
        )
    endif()
endif()
