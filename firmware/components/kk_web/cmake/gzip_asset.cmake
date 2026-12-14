# Kukushka 2.0 - build-time gzip for embedded web assets.
#
# Runs on the build machine (cmake -P) so the device only stores and serves the
# compressed bytes. "-9 -n" keeps the stream as small as possible and omits the
# timestamp/file name, which makes the embedded data reproducible.
#
# Required variables:
#   GZIP        - path to the host gzip executable
#   DATA_FILE   - source asset (firmware/web/app.js, ...)
#   OUTPUT_FILE - destination .gz file in the component build directory

if(NOT GZIP OR NOT DATA_FILE OR NOT OUTPUT_FILE)
    message(FATAL_ERROR "gzip_asset.cmake needs GZIP, DATA_FILE and OUTPUT_FILE")
endif()

execute_process(
    COMMAND "${GZIP}" -9 -n -c "${DATA_FILE}"
    OUTPUT_FILE "${OUTPUT_FILE}"
    RESULT_VARIABLE gzip_result)

if(NOT gzip_result EQUAL 0)
    message(FATAL_ERROR "gzip failed for ${DATA_FILE} (exit ${gzip_result})")
endif()
if(NOT EXISTS "${OUTPUT_FILE}")
    message(FATAL_ERROR "gzip produced no output for ${DATA_FILE}")
endif()
