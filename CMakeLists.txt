cmake_minimum_required(VERSION 3.16)

project(OneStar VERSION 1.0.0 LANGUAGES C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

include(CTest)
add_library(onestar_contract INTERFACE)
target_include_directories(onestar_contract INTERFACE core/include)

add_library(onestar_base STATIC
    core/os_error.c
    core/native/onenb_verify.c
    core/native/onenb_reloc.c
    core/native/onenb_image.c
    core/native/onenb_loader.c
    core/native/one_api.c
    core/os_json.c
    core/os_manifest.c
    core/os_crc32.c
    core/os_sha256.c
    core/os_version.c)
target_link_libraries(onestar_base PUBLIC onestar_contract)
target_include_directories(onestar_base PRIVATE core)

add_library(onestar_core STATIC core/os_core.c core/os_package.c)
target_link_libraries(onestar_core PUBLIC onestar_base)
target_include_directories(onestar_core PRIVATE core)

add_library(onestar_cli STATIC ui/store_cli.c)
target_include_directories(onestar_cli PUBLIC ui PRIVATE core)
target_link_libraries(onestar_cli PUBLIC onestar_core)

option(ONESTAR_BUILD_SIM "Build the PC simulator and SDL platform" ON)
if(ONESTAR_BUILD_SIM)
    enable_language(CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    include(cmake/Dependencies.cmake)
    FetchContent_MakeAvailable(onestar_monocypher onestar_lua onestar_lvgl)
    set(ONESTAR_LUA_SOURCES
        lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject
        lopcodes lparser lstate lstring ltable ltm lundump lvm lzio
        lauxlib lbaselib lmathlib lstrlib ltablib)
    list(TRANSFORM ONESTAR_LUA_SOURCES
        PREPEND "${onestar_lua_SOURCE_DIR}/src/")
    list(TRANSFORM ONESTAR_LUA_SOURCES APPEND ".c")
    add_library(onestar_lua STATIC ${ONESTAR_LUA_SOURCES})
    target_include_directories(onestar_lua PUBLIC "${onestar_lua_SOURCE_DIR}/src")
    target_compile_definitions(onestar_lua PUBLIC LUA_32BITS=1)
    if(MINGW)
        # ELF callback frames do not provide Windows SEH unwind records.
        target_compile_definitions(onestar_lua PRIVATE __USE_MINGW_SETJMP_NON_SEH=1)
    endif()
    if(NOT MSVC)
        target_link_libraries(onestar_lua PUBLIC m)
    endif()

    file(GLOB_RECURSE ONESTAR_LVGL_SOURCES CONFIGURE_DEPENDS
        "${onestar_lvgl_SOURCE_DIR}/src/*.c")
    add_library(onestar_lvgl STATIC config/onestar_font_20.c config/onestar_font_fallback.c
        ${ONESTAR_LVGL_SOURCES})
    target_include_directories(onestar_lvgl PUBLIC "${onestar_lvgl_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/config")
    target_compile_definitions(onestar_lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE=1)
    if(NOT MSVC)
        target_compile_options(onestar_lvgl PRIVATE -Wno-unused-parameter)
    endif()
    add_library(onestar_crypto STATIC
        "${onestar_monocypher_SOURCE_DIR}/src/monocypher.c"
        "${onestar_monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
    target_include_directories(onestar_crypto PUBLIC
        "${onestar_monocypher_SOURCE_DIR}/src"
        "${onestar_monocypher_SOURCE_DIR}/src/optional")

    find_package(SDL2 CONFIG REQUIRED)
    find_package(CURL QUIET)
    if(CURL_FOUND)
        set(ONESTAR_CURL_TARGET CURL::libcurl)
    else()
        set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
        set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
        set(BUILD_MISC_DOCS OFF CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
        set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
        set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
        set(CURL_ZLIB OFF CACHE BOOL "" FORCE)
        set(CURL_BROTLI OFF CACHE BOOL "" FORCE)
        set(CURL_ZSTD OFF CACHE BOOL "" FORCE)
        set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
        set(CURL_DISABLE_LDAP ON CACHE BOOL "" FORCE)
        if(WIN32)
            set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
            set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
            set(USE_WIN32_IDN ON CACHE BOOL "" FORCE)
            set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
        endif()
        set(ONESTAR_SAVED_BUILD_TESTING "${BUILD_TESTING}")
        set(BUILD_TESTING OFF)
        FetchContent_MakeAvailable(onestar_curl)
        set(BUILD_TESTING "${ONESTAR_SAVED_BUILD_TESTING}")
        set(ONESTAR_CURL_TARGET CURL::libcurl_static)
    endif()
    add_library(onestar_pal_sdl STATIC pal/pal_sdl/pal_sdl.c
        pal/common/os_ed25519.c pal/common/os_native_log.c)
    target_include_directories(onestar_pal_sdl PUBLIC pal/pal_sdl PRIVATE pal/common)
    target_compile_definitions(onestar_pal_sdl PUBLIC SDL_MAIN_HANDLED)
    target_link_libraries(onestar_pal_sdl PUBLIC onestar_contract
        SDL2::SDL2 ${ONESTAR_CURL_TARGET} onestar_crypto)
    file(GLOB ONESTAR_NES_CORE_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nofrendo/src/*.c")
    add_library(onestar_nes_core STATIC
        ${ONESTAR_NES_CORE_SOURCES}
        third_party/nofrendo/linux/mem_shim_linux.c
        sim/nes_osd.cpp)
    target_include_directories(onestar_nes_core PUBLIC
        third_party/nofrendo/src PRIVATE third_party/nofrendo/linux sim)
    target_compile_definitions(onestar_nes_core PRIVATE LINUX_PORT ONESTAR_PORT)
    if(MSVC)
        target_compile_options(onestar_nes_core PRIVATE
            $<$<COMPILE_LANGUAGE:C>:/FI${CMAKE_CURRENT_SOURCE_DIR}/third_party/nofrendo/linux/linux_compat.h>)
    else()
        target_compile_options(onestar_nes_core PRIVATE
            $<$<COMPILE_LANGUAGE:C>:-include>
            $<$<COMPILE_LANGUAGE:C>:${CMAKE_CURRENT_SOURCE_DIR}/third_party/nofrendo/linux/linux_compat.h>
            $<$<COMPILE_LANGUAGE:C>:-Wno-unused-variable>
            $<$<COMPILE_LANGUAGE:C>:-Wno-unused-function>
            $<$<COMPILE_LANGUAGE:C>:-Wno-unused-parameter>
            $<$<COMPILE_LANGUAGE:C>:-Wno-missing-field-initializers>
            $<$<COMPILE_LANGUAGE:C>:-Wno-unused-but-set-variable>
            $<$<AND:$<COMPILE_LANGUAGE:C>,$<C_COMPILER_ID:GNU>>:-Wno-stringop-truncation>)
    endif()
    target_link_libraries(onestar_nes_core PUBLIC SDL2::SDL2 onestar_contract)
    add_library(onestar_runtime STATIC runtime/os_lua_rt.c runtime/os_api_lua.c)
    target_include_directories(onestar_runtime PUBLIC runtime/include PRIVATE core core/native runtime)
    target_link_libraries(onestar_runtime PUBLIC onestar_base onestar_lua onestar_lvgl)
    add_library(onestar_nes_runtime STATIC sim/nes_runtime.cpp)
    target_include_directories(onestar_nes_runtime PUBLIC sim PRIVATE runtime core/native)
    target_link_libraries(onestar_nes_runtime PUBLIC onestar_nes_core onestar_runtime)
    add_executable(onesim sim/onesim.c sim/store_ui.c)
    target_include_directories(onesim PRIVATE sim core)
    target_link_libraries(onesim PRIVATE onestar_core onestar_runtime onestar_pal_sdl
        onestar_nes_runtime)
    if(WIN32)
        target_sources(onesim PRIVATE sim/win32_ui.c)
        target_link_libraries(onesim PRIVATE user32 gdi32)
    endif()
    if(MINGW)
        target_link_options(onesim PRIVATE -municode)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(onenb_contract_test tests/onenb_contract_test.c)
    target_link_libraries(onenb_contract_test PRIVATE onestar_contract)
    add_test(NAME onenb_contract COMMAND onenb_contract_test)
    add_executable(onenb_verify_test tests/onenb_verify_test.c)
    target_include_directories(onenb_verify_test PRIVATE core)
    target_link_libraries(onenb_verify_test PRIVATE onestar_core)
    add_test(NAME onenb_verify COMMAND onenb_verify_test)
    add_executable(onenb_reloc_test tests/onenb_reloc_test.c)
    target_include_directories(onenb_reloc_test PRIVATE core/native)
    target_link_libraries(onenb_reloc_test PRIVATE onestar_core)
    add_test(NAME onenb_reloc COMMAND onenb_reloc_test)
    add_executable(onenb_reloc_file tests/onenb_reloc_file.c)
    target_include_directories(onenb_reloc_file PRIVATE core/native)
    target_link_libraries(onenb_reloc_file PRIVATE onestar_core)
    add_executable(onenb_image_test tests/onenb_image_test.c)
    target_include_directories(onenb_image_test PRIVATE core core/native)
    target_link_libraries(onenb_image_test PRIVATE onestar_core)
    add_test(NAME onenb_image COMMAND onenb_image_test)
    add_executable(onenb_api_test tests/onenb_api_test.c pal/common/os_native_log.c)
    target_include_directories(onenb_api_test PRIVATE core/native pal/common)
    target_link_libraries(onenb_api_test PRIVATE onestar_core)
    add_test(NAME onenb_api COMMAND onenb_api_test)
    add_executable(manifest_test tests/manifest_test.c)
    target_include_directories(manifest_test PRIVATE core)
    target_link_libraries(manifest_test PRIVATE onestar_core)
    add_test(NAME manifest COMMAND manifest_test)
    add_executable(core_test tests/core_test.c)
    target_include_directories(core_test PRIVATE core)
    target_link_libraries(core_test PRIVATE onestar_core)
    add_test(NAME core COMMAND core_test)
    add_executable(sha256_test tests/sha256_test.c)
    target_include_directories(sha256_test PRIVATE core)
    target_link_libraries(sha256_test PRIVATE onestar_core)
    add_test(NAME sha256 COMMAND sha256_test)
    add_executable(time_test tests/time_test.c)
    target_include_directories(time_test PRIVATE pal/common)
    add_test(NAME time COMMAND time_test)
    if(ONESTAR_BUILD_SIM)
        if(WIN32)
            add_executable(onesim_win_test tests/onesim_win_test.c sim/store_ui.c sim/win32_ui.c)
            target_include_directories(onesim_win_test PRIVATE sim core)
            target_link_libraries(onesim_win_test PRIVATE onestar_core onestar_runtime
                onestar_pal_sdl user32 gdi32)
            add_test(NAME onesim_win COMMAND onesim_win_test "${CMAKE_CURRENT_SOURCE_DIR}/apps"
                "${CMAKE_CURRENT_BINARY_DIR}/onesim-win-test-data")
        endif()
        add_executable(onesim_video_test tests/onesim_video_test.c sim/store_ui.c)
        target_include_directories(onesim_video_test PRIVATE sim core)
        target_compile_definitions(onesim_video_test PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(onesim_video_test PRIVATE onestar_core onestar_runtime onestar_pal_sdl)
        add_test(NAME onesim_video COMMAND onesim_video_test)
        add_executable(onesim_local_test tests/onesim_local_test.c sim/store_ui.c)
        target_include_directories(onesim_local_test PRIVATE sim core)
        target_link_libraries(onesim_local_test PRIVATE onestar_core onestar_runtime onestar_pal_sdl)
        add_test(NAME onesim_local COMMAND onesim_local_test "${CMAKE_CURRENT_SOURCE_DIR}/apps"
            "${CMAKE_CURRENT_BINARY_DIR}/onesim-local-test-data")
        add_executable(nes_runtime_test tests/nes_runtime_test.cpp)
        target_compile_definitions(nes_runtime_test PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(nes_runtime_test PRIVATE onestar_nes_runtime)
        add_test(NAME nes_runtime COMMAND nes_runtime_test)
        add_executable(onenb_verify_file tests/onenb_verify_file.c)
        target_include_directories(onenb_verify_file PRIVATE core/native)
        target_link_libraries(onenb_verify_file PRIVATE onestar_core onestar_pal_sdl)
        add_executable(onenb_loader_test tests/onenb_loader_test.c)
        target_include_directories(onenb_loader_test PRIVATE core/native)
        target_link_libraries(onenb_loader_test PRIVATE onestar_core onestar_pal_sdl)
        add_executable(onenb_runtime_test tests/onenb_runtime_test.c)
        target_link_libraries(onenb_runtime_test PRIVATE onestar_runtime onestar_pal_sdl)
        add_executable(pal_sdl_test tests/pal_sdl_test.c)
        target_link_libraries(pal_sdl_test PRIVATE onestar_pal_sdl)
        add_test(NAME pal_sdl COMMAND pal_sdl_test)
        add_executable(integration_harness tests/integration_harness.c)
        target_link_libraries(integration_harness PRIVATE onestar_core onestar_pal_sdl)
        add_executable(lua_rt_test tests/lua_rt_test.c)
        target_include_directories(lua_rt_test PRIVATE sim runtime core/native)
        target_link_libraries(lua_rt_test PRIVATE onestar_runtime onestar_pal_sdl)
        add_test(NAME lua_rt COMMAND lua_rt_test)
        if(CMAKE_NM)
            add_test(NAME runtime_boundary COMMAND "${CMAKE_COMMAND}"
                "-DNM=${CMAKE_NM}" "-DBINARY=$<TARGET_FILE:lua_rt_test>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/runtime_boundary.cmake")
        endif()
        add_executable(apps_test tests/apps_test.c)
        target_include_directories(apps_test PRIVATE runtime core/native)
        target_link_libraries(apps_test PRIVATE onestar_runtime onestar_pal_sdl)
        add_test(NAME apps COMMAND apps_test "${CMAKE_CURRENT_SOURCE_DIR}/apps")
        add_executable(runtime_api_demo_test tests/runtime_api_demo_test.c
            examples/runtime_api_demo/main/runtime_demo.c)
        target_include_directories(runtime_api_demo_test PRIVATE examples/runtime_api_demo/main)
        target_link_libraries(runtime_api_demo_test PRIVATE onestar_runtime onestar_pal_sdl)
        add_test(NAME runtime_api_demo COMMAND runtime_api_demo_test
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/runtime_api_demo/apps")
        add_executable(onesim_integration_harness tests/onesim_integration_harness.c sim/store_ui.c)
        target_include_directories(onesim_integration_harness PRIVATE sim core)
        target_link_libraries(onesim_integration_harness PRIVATE onestar_runtime onestar_pal_sdl
            onestar_cli)
        if(WIN32)
            target_sources(onesim_integration_harness PRIVATE sim/win32_ui.c)
            target_link_libraries(onesim_integration_harness PRIVATE user32 gdi32)
        endif()
    endif()
endif()
