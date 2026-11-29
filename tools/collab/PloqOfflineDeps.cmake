# SPDX-License-Identifier: GPL-3.0-only
#
# Builds from a Ploq source archive (Ploq-<version>-source.tar.gz, tools/collab/linux/release_archives.sh)
# need no network: the archive carries offline-deps/, the third-party sources a build from git downloads
# while configuring. When that folder is there, CMake takes every dependency from it.
# Without it (a git checkout) this file does nothing and the build downloads them as before.

set(PLOQ_OFFLINE_DEPS_DIR "${CMAKE_CURRENT_LIST_DIR}/../../offline-deps" CACHE PATH "Third-party sources for an offline build")

if (EXISTS "${PLOQ_OFFLINE_DEPS_DIR}/README.md")
    get_filename_component(PLOQ_OFFLINE_DEPS_DIR "${PLOQ_OFFLINE_DEPS_DIR}" ABSOLUTE)
    message(STATUS "Ploq: offline build, third-party sources from ${PLOQ_OFFLINE_DEPS_DIR}")

    # FetchContent (mnxdom, and the nlohmann_json and json_schema_validator it fetches): offline-deps/<name>.
    # A FETCHCONTENT_SOURCE_DIR_<NAME> given on the command line wins.
    file(GLOB _ploq_deps LIST_DIRECTORIES true "${PLOQ_OFFLINE_DEPS_DIR}/*")
    foreach(_dir ${_ploq_deps})
        get_filename_component(_name "${_dir}" NAME)
        if (IS_DIRECTORY "${_dir}" AND NOT _name STREQUAL "harfbuzz")
            string(TOUPPER "${_name}" _NAME)
            if (NOT FETCHCONTENT_SOURCE_DIR_${_NAME})
                set(FETCHCONTENT_SOURCE_DIR_${_NAME} "${_dir}")
            endif()
        endif()
    endforeach()
    # Anything not in the archive fails here instead of quietly going to the network.
    set(FETCHCONTENT_FULLY_DISCONNECTED ON)

    # HarfBuzz comes from musescore/muse_deps, not FetchContent (src/framework/draw/cmake/SetupHarfBuzz.cmake).
    if (NOT PLOQ_HARFBUZZ_SOURCE_DIR AND EXISTS "${PLOQ_OFFLINE_DEPS_DIR}/harfbuzz/harfbuzz/CMakeLists.txt")
        set(PLOQ_HARFBUZZ_SOURCE_DIR "${PLOQ_OFFLINE_DEPS_DIR}/harfbuzz")
    endif()

    # The archive already has the sound font; don't ask the network whether a newer one exists.
    set(MUE_DOWNLOAD_SOUNDFONT OFF)
endif()
