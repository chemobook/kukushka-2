set(KK_VERSION "2.0.0")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../version.txt")
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../../version.txt" _kk_ver LIMIT_COUNT 1)
    if(_kk_ver)
        set(KK_VERSION "${_kk_ver}")
    endif()
endif()

execute_process(
    COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
    OUTPUT_VARIABLE KK_GIT_DESC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)

string(TIMESTAMP KK_BUILD_DATE "%Y-%m-%d" UTC)

idf_component_register(SRCS "src/kk_version.c" INCLUDE_DIRS "include")

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    KK_FW_VERSION="${KK_VERSION}"
    KK_BUILD_DATE="${KK_BUILD_DATE}"
    KK_GIT_DESC="${KK_GIT_DESC}"
)
