cmake_minimum_required(VERSION 3.16)
project(kukushka_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(
    kk_tests
    test_main.c
    ../../firmware/components/kk_alarm/src/kk_alarm_logic.c
    ../../firmware/components/kk_chime/src/kk_chime.c
    ../../firmware/components/kk_content/src/kk_rss.c
    ../../firmware/components/kk_content/src/kk_weather_code.c
)
target_include_directories(
    kk_tests
    PRIVATE
        ../../firmware/components/kk_alarm/include
        ../../firmware/components/kk_chime/include
        ../../firmware/components/kk_content/include
)
target_compile_options(kk_tests PRIVATE -Wall -Wextra -Werror)

# Content fetch scheduling/backoff helper: pure C, no ESP-IDF dependencies.
add_executable(
    kk_content_backoff_tests
    test_content_backoff.c
    ../../firmware/components/kk_content/src/kk_content_backoff.c
)
target_include_directories(
    kk_content_backoff_tests
    PRIVATE
        ../../firmware/components/kk_content/include
)
target_compile_options(kk_content_backoff_tests PRIVATE -Wall -Wextra -Werror)

# NVS cache persistence policy (rate limit / change detection / space reserve).
add_executable(kk_cache_policy_tests test_cache_policy.c)
target_include_directories(
    kk_cache_policy_tests
    PRIVATE
        ../../firmware/components/kk_content/include
)
target_compile_options(kk_cache_policy_tests PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME alarm_logic COMMAND kk_tests)
add_test(NAME content_backoff COMMAND kk_content_backoff_tests)
add_test(NAME cache_policy COMMAND kk_cache_policy_tests)
