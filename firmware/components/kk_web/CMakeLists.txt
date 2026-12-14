idf_component_register(
    SRCS "src/kk_web.c"
    INCLUDE_DIRS "include"
    REQUIRES
        kk_alarm
        kk_audio
        kk_board
        kk_chime
        kk_clock
        kk_content
        kk_display
        kk_i18n
        kk_net
        kk_settings
        kk_telegram
        kk_ui
        kk_version
        esp_http_server
        esp_timer
        esp_system
        json
    PRIV_REQUIRES mbedtls
)

set(KK_WEB_DIR "${CMAKE_CURRENT_LIST_DIR}/../../web")

# --- embedded web assets -----------------------------------------------------
# The UI is compressed at build time and the gzip stream is embedded instead of
# the plain file, which roughly quarters the flash used by the web UI. We only
# embed the .gz form: every browser this UI targets sends Accept-Encoding: gzip,
# and kk_web.c serves the bytes with Content-Encoding: gzip.
#
# target_add_binary_data() names the generated symbols after the embedded file:
#   app.js.gz -> _binary_app_js_gz_start / _binary_app_js_gz_end
# Keeping the ".js.gz" suffix therefore yields a distinct symbol set (and a
# distinct app.js.gz.S assembler file) from the old uncompressed app.js one.
find_program(KK_GZIP_EXECUTABLE gzip)
if(NOT KK_GZIP_EXECUTABLE)
    message(FATAL_ERROR "gzip is required to compress the embedded web assets")
endif()
set(KK_WEB_GZIP_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/cmake/gzip_asset.cmake")

# Compress one web asset into the component build dir and embed it. The custom
# command's OUTPUT is the exact file target_add_binary_data() uses as its
# MAIN_DEPENDENCY, so CMake chains "gzip" before "data_file_embed_asm".
function(kk_web_add_gzip_asset asset_name)
    set(asset_src "${KK_WEB_DIR}/${asset_name}")
    set(asset_gz "${CMAKE_CURRENT_BINARY_DIR}/${asset_name}.gz")
    add_custom_command(
        OUTPUT "${asset_gz}"
        COMMAND "${CMAKE_COMMAND}"
                -D "GZIP=${KK_GZIP_EXECUTABLE}"
                -D "DATA_FILE=${asset_src}"
                -D "OUTPUT_FILE=${asset_gz}"
                -P "${KK_WEB_GZIP_SCRIPT}"
        MAIN_DEPENDENCY "${asset_src}"
        DEPENDS "${KK_WEB_GZIP_SCRIPT}"
        COMMENT "gzip ${asset_name} for embedding"
        VERBATIM)
    # target_add_binary_data() signature: <target> <datafile> <type>
    # BINARY = embed the bytes verbatim (no trailing NUL); a gzip stream must
    # not be NUL-terminated, the server sends exactly [start, end).
    target_add_binary_data(${COMPONENT_LIB} "${asset_gz}" BINARY)
endfunction()

kk_web_add_gzip_asset("index.html")
kk_web_add_gzip_asset("app.js")
kk_web_add_gzip_asset("locale.js")
kk_web_add_gzip_asset("style.css")
kk_web_add_gzip_asset("display.html")
kk_web_add_gzip_asset("clock_fonts.css")
