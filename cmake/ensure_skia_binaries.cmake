# Prefetch rust-skia prebuilt binaries for Slint (Windows / skia-bindings 0.157.0).
# The requested 0.157 feature key (d3d-ganesh-gl-jpegd-jpege-pdf-vulkan) is
# unpublished on GitHub; this superset archive adds svg and textlayout
# (d3d-ganesh-gl-jpegd-jpege-pdf-svg-textlayout-vulkan).

function(blunder_ensure_skia_binaries out_url)
    set(${out_url} "" PARENT_SCOPE)

    if(NOT WIN32)
        return()
    endif()

    set(_blunder_skia_tag "0.157.0")
    set(_blunder_skia_key
        "30669978c3f39a73e8a7-x86_64-pc-windows-msvc-d3d-ganesh-gl-jpegd-jpege-pdf-svg-textlayout-vulkan"
    )
    set(_blunder_skia_name "skia-binaries-${_blunder_skia_key}.tar.gz")

    if(BLUNDER_SLINT_SKIA_BINARIES_URL)
        set(_blunder_skia_cached_url "${BLUNDER_SLINT_SKIA_BINARIES_URL}")
        if(_blunder_skia_cached_url MATCHES "^file:///")
            string(REGEX REPLACE "^file:///" "file://"
                _blunder_skia_cached_url "${_blunder_skia_cached_url}")
        endif()

        # This helper only auto-generates file:// URLs under skia-binaries-cache.
        # Such a URL (from an older run) is refreshed when it names a different
        # archive. Every other URL, including a GitHub release URL, is an
        # explicit override and is always kept.
        set(_blunder_skia_auto_url OFF)
        if(_blunder_skia_cached_url MATCHES
               "^file://.*/skia-binaries-cache/skia-binaries-[^/]+\\.tar\\.gz$")
            set(_blunder_skia_auto_url ON)
        endif()

        set(_blunder_skia_stale_url OFF)
        if(_blunder_skia_auto_url)
            string(REPLACE "." "\\." _blunder_skia_name_regex "${_blunder_skia_name}")
            if(NOT _blunder_skia_cached_url MATCHES "/${_blunder_skia_name_regex}$")
                set(_blunder_skia_stale_url ON)
            endif()
        endif()

        if(_blunder_skia_stale_url)
            message(STATUS "[Slint] Dropping stale cached SKIA_BINARIES_URL: ${BLUNDER_SLINT_SKIA_BINARIES_URL}")
            unset(BLUNDER_SLINT_SKIA_BINARIES_URL CACHE)
            set(BLUNDER_SLINT_SKIA_BINARIES_URL "")
        else()
            if(NOT _blunder_skia_cached_url STREQUAL BLUNDER_SLINT_SKIA_BINARIES_URL)
                set(BLUNDER_SLINT_SKIA_BINARIES_URL "${_blunder_skia_cached_url}" CACHE STRING "" FORCE)
            endif()
            set(${out_url} "${_blunder_skia_cached_url}" PARENT_SCOPE)
            return()
        endif()
    endif()

    set(_blunder_deps_cache "")
    if(DEFINED BLUNDER_DEPS_CACHE_DIR AND NOT BLUNDER_DEPS_CACHE_DIR STREQUAL "")
        set(_blunder_deps_cache "${BLUNDER_DEPS_CACHE_DIR}")
    elseif(DEFINED ENV{BLUNDER_DEPS_CACHE_DIR} AND NOT "$ENV{BLUNDER_DEPS_CACHE_DIR}" STREQUAL "")
        set(_blunder_deps_cache "$ENV{BLUNDER_DEPS_CACHE_DIR}")
    endif()

    if(_blunder_deps_cache)
        set(_blunder_skia_dir "${_blunder_deps_cache}/skia-binaries-cache")
    else()
        set(_blunder_skia_dir "${FETCHCONTENT_BASE_DIR}/skia-binaries-cache")
    endif()
    set(_blunder_skia_archive "${_blunder_skia_dir}/${_blunder_skia_name}")
    set(_blunder_skia_https_url
        "https://github.com/rust-skia/skia-binaries/releases/download/${_blunder_skia_tag}/${_blunder_skia_name}"
    )

    if(NOT EXISTS "${_blunder_skia_archive}")
        file(MAKE_DIRECTORY "${_blunder_skia_dir}")
        string(RANDOM LENGTH 8 _blunder_skia_tmp_suffix)
        set(_blunder_skia_tmp "${_blunder_skia_archive}.tmp-${_blunder_skia_tmp_suffix}")
        message(STATUS "[Slint] Fetching Skia prebuilt archive (this may take a minute)...")
        message(STATUS "[Slint]   ${_blunder_skia_https_url}")

        file(DOWNLOAD "${_blunder_skia_https_url}" "${_blunder_skia_tmp}"
            SHOW_PROGRESS
            TLS_VERIFY ON
            STATUS _blunder_skia_download_status
        )
        list(GET _blunder_skia_download_status 0 _blunder_skia_download_code)
        list(GET _blunder_skia_download_status 1 _blunder_skia_download_msg)

        if(NOT _blunder_skia_download_code EQUAL 0)
            file(REMOVE "${_blunder_skia_tmp}")
            find_program(_blunder_curl_executable NAMES curl curl.exe)
            if(_blunder_curl_executable)
                execute_process(
                    COMMAND "${_blunder_curl_executable}" --ssl-no-revoke -fsSL
                        -o "${_blunder_skia_tmp}"
                        "${_blunder_skia_https_url}"
                    RESULT_VARIABLE _blunder_curl_result
                    ERROR_VARIABLE _blunder_curl_stderr
                )
            else()
                set(_blunder_curl_result 1)
            endif()

            if(NOT _blunder_curl_result EQUAL 0 OR NOT EXISTS "${_blunder_skia_tmp}")
                file(REMOVE "${_blunder_skia_tmp}")
                message(FATAL_ERROR
                    "[Slint] Failed to download Skia prebuilt binaries.\n"
                    "  CMake: ${_blunder_skia_download_code} ${_blunder_skia_download_msg}\n"
                    "  URL: ${_blunder_skia_https_url}\n"
                    "Download the file in a browser, place it at:\n"
                    "  ${_blunder_skia_archive}\n"
                    "Then re-run CMake, or set BLUNDER_SLINT_SKIA_BINARIES_URL to\n"
                    "  file:///D:/path/to/${_blunder_skia_name}"
                )
            endif()
        endif()

        if(NOT EXISTS "${_blunder_skia_archive}")
            file(RENAME "${_blunder_skia_tmp}" "${_blunder_skia_archive}" RESULT _blunder_rename_result)
            if(NOT _blunder_rename_result EQUAL 0 AND NOT EXISTS "${_blunder_skia_archive}")
                file(REMOVE "${_blunder_skia_tmp}")
                message(FATAL_ERROR
                    "[Slint] Failed to move downloaded Skia archive into place:\n"
                    "  ${_blunder_skia_archive}"
                )
            endif()
        endif()
        file(REMOVE "${_blunder_skia_tmp}")
    endif()

    file(TO_CMAKE_PATH "${_blunder_skia_archive}" _blunder_skia_archive_cmake)
    string(REPLACE "\\" "/" _blunder_skia_archive_uri "${_blunder_skia_archive_cmake}")
    # rust-skia strips the "file://" prefix and reads the remainder; use file://D:/...
    # (not file:///D:/...) so Windows paths stay valid (see skia-bindings utils.rs).
    set(_blunder_skia_file_url "file://${_blunder_skia_archive_uri}")

    message(STATUS "[Slint] Skia prebuilt archive: ${_blunder_skia_archive}")
    message(STATUS "[Slint] SKIA_BINARIES_URL=${_blunder_skia_file_url}")
    set(${out_url} "${_blunder_skia_file_url}" PARENT_SCOPE)
endfunction()
