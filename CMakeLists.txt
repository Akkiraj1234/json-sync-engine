cmake_minimum_required(VERSION 3.20)

project(
    json_sync_engine
    VERSION 0.1.0
    DESCRIPTION "A versioned JSON synchronization engine written in C"
    LANGUAGES C
)

include(GNUInstallDirs)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(JSON_SYNC_BUILD_TESTS "Build the native C tests" ON)
option(JSON_SYNC_BUILD_PYTHON "Build the CPython extension module" OFF)
option(JSON_SYNC_INSTALL_C_LIBRARY "Install the native C library and public headers" ON)
option(JSON_SYNC_ENABLE_WARNINGS "Enable strict compiler warnings" ON)

add_library(json_sync STATIC
    src/core/json_sync.c
    src/json/json_document.c
    src/state/state_store.c

    # Bundled JSON parser
    third_party/yyjson/src/yyjson.c
)

add_library(json_sync::json_sync ALIAS json_sync)

target_include_directories(json_sync
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/yyjson/src
)

set_target_properties(json_sync PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

target_compile_features(json_sync PUBLIC c_std_11)
target_compile_definitions(json_sync PRIVATE
    JSON_SYNC_VERSION_STRING="${PROJECT_VERSION}"
)

target_include_directories(json_sync
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if(JSON_SYNC_ENABLE_WARNINGS)
    if(MSVC)
        target_compile_options(json_sync PRIVATE /W4)
    else()
        target_compile_options(json_sync PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
            -Wstrict-prototypes
        )
    endif()
endif()

if(JSON_SYNC_INSTALL_C_LIBRARY)
    install(TARGETS json_sync
        EXPORT json_syncTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )

    install(DIRECTORY include/json_sync
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )

    install(EXPORT json_syncTargets
        FILE json_syncTargets.cmake
        NAMESPACE json_sync::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/json_sync"
    )
endif()

if(JSON_SYNC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/c)
endif()

if(JSON_SYNC_BUILD_PYTHON)
    find_package(Python 3.10 REQUIRED
        COMPONENTS Interpreter Development.Module
    )

    Python_add_library(_core MODULE WITH_SOABI
        bindings/python/module.c
        bindings/python/json_sync_py.c
        bindings/python/json_sync_decoder_py.c
    )

    target_include_directories(_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/bindings/python"
    )

    target_link_libraries(_core PRIVATE json_sync)

    install(TARGETS _core
        LIBRARY DESTINATION json_sync
        RUNTIME DESTINATION json_sync
    )
endif()