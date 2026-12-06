set(ONESTAR_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")

if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(INCLUDE_DIRS "${ONESTAR_ROOT}/core/include"
        "${ONESTAR_ROOT}/runtime/include")
    return()
endif()

include("${ONESTAR_ROOT}/cmake/Dependencies.cmake")
FetchContent_MakeAvailable(onestar_monocypher onestar_lua onestar_lvgl)
set(ONESTAR_LUA_SOURCES
    lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject
    lopcodes lparser lstate lstring ltable ltm lundump lvm lzio
    lauxlib lbaselib lmathlib lstrlib ltablib)
list(TRANSFORM ONESTAR_LUA_SOURCES PREPEND "${onestar_lua_SOURCE_DIR}/src/")
list(TRANSFORM ONESTAR_LUA_SOURCES APPEND ".c")
file(GLOB_RECURSE ONESTAR_LVGL_SOURCES "${onestar_lvgl_SOURCE_DIR}/src/*.c")
idf_component_register(
    SRCS "${ONESTAR_ROOT}/core/os_error.c" "${ONESTAR_ROOT}/core/os_json.c"
         "${ONESTAR_ROOT}/core/os_manifest.c"
         "${ONESTAR_ROOT}/core/native/onenb_verify.c"
         "${ONESTAR_ROOT}/core/native/onenb_reloc.c"
         "${ONESTAR_ROOT}/core/native/onenb_image.c"
         "${ONESTAR_ROOT}/core/native/one_api.c"
         "${ONESTAR_ROOT}/core/native/onenb_loader.c"
         "${ONESTAR_ROOT}/core/os_sha256.c" "${ONESTAR_ROOT}/core/os_crc32.c"
         "${ONESTAR_ROOT}/core/os_version.c"
         "${ONESTAR_ROOT}/pal/common/os_ed25519.c"
         "${ONESTAR_ROOT}/pal/common/os_native_log.c"
         "${ONESTAR_ROOT}/runtime/os_lua_rt.c" "${ONESTAR_ROOT}/runtime/os_api_lua.c"
         ${ONESTAR_LUA_SOURCES}
         "${ONESTAR_ROOT}/config/onestar_font_20.c"
         "${ONESTAR_ROOT}/config/onestar_font_fallback.c" ${ONESTAR_LVGL_SOURCES}
         "${onestar_monocypher_SOURCE_DIR}/src/monocypher.c"
         "${onestar_monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c"
    INCLUDE_DIRS "${ONESTAR_ROOT}/core/include" "${ONESTAR_ROOT}/runtime/include"
         "${onestar_lua_SOURCE_DIR}/src" "${onestar_lvgl_SOURCE_DIR}"
         "${ONESTAR_ROOT}/config"
    PRIV_INCLUDE_DIRS "${ONESTAR_ROOT}/core" "${ONESTAR_ROOT}/core/native"
         "${ONESTAR_ROOT}/runtime" "${ONESTAR_ROOT}/pal/common"
         "${onestar_monocypher_SOURCE_DIR}/src"
         "${onestar_monocypher_SOURCE_DIR}/src/optional")
target_compile_definitions(${COMPONENT_LIB} PUBLIC LUA_32BITS=1 LV_CONF_INCLUDE_SIMPLE=1)
