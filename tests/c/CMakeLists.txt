add_executable(json_sync_c_tests
    test_main.c
    test_state_store.c
)

target_include_directories(json_sync_c_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/src"
)

target_link_libraries(json_sync_c_tests PRIVATE json_sync::json_sync)

add_test(NAME json_sync_c_tests COMMAND json_sync_c_tests)
