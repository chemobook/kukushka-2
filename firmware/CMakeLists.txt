cmake_minimum_required(VERSION 3.16)

# Firmware version shown on the boot screen and in the web API.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" PROJECT_VER LIMIT_COUNT 1)
# Re-run the CMake configuration when only version.txt changes, otherwise an
# edited version keeps the previous value compiled into kk_version/PROJECT_VER.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/version.txt")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(kukushka)
