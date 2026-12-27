add_executable(json_sync_c_tests
    test_main.c
)

target_link_libraries(json_sync_c_tests PRIVATE json_sync::json_sync)

add_test(NAME json_sync_c_tests COMMAND json_sync_c_tests)
