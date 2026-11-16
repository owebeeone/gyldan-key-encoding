cmake_minimum_required(VERSION 3.25)
project(gyldan-key-encoding VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
option(GYLDAN_KEY_ENCODING_BUILD_TESTS "Build the conformance suite" ${PROJECT_IS_TOP_LEVEL})
option(GYLDAN_KEY_ENCODING_INSTALL "Generate install/export rules" ${PROJECT_IS_TOP_LEVEL})
option(GYLDAN_KEY_ENCODING_FETCH_GOOGLETEST "Download pinned GoogleTest if needed (tests only)" OFF)

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

add_library(gyldan_key_encoding INTERFACE)
add_library(gyldan::key_encoding ALIAS gyldan_key_encoding)
set_target_properties(gyldan_key_encoding PROPERTIES EXPORT_NAME key_encoding)
target_compile_features(gyldan_key_encoding INTERFACE cxx_std_23)
target_include_directories(gyldan_key_encoding INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(GYLDAN_KEY_ENCODING_INSTALL)
    set(package_dir ${CMAKE_INSTALL_DATADIR}/cmake/gyldan-key-encoding)
    install(TARGETS gyldan_key_encoding EXPORT gyldan-key-encoding-targets)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT gyldan-key-encoding-targets NAMESPACE gyldan:: DESTINATION ${package_dir})
    configure_package_config_file(cmake/gyldan-key-encoding-config.cmake.in
        ${PROJECT_BINARY_DIR}/gyldan-key-encoding-config.cmake INSTALL_DESTINATION ${package_dir})
    write_basic_package_version_file(${PROJECT_BINARY_DIR}/gyldan-key-encoding-config-version.cmake
        COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
    install(FILES ${PROJECT_BINARY_DIR}/gyldan-key-encoding-config.cmake
        ${PROJECT_BINARY_DIR}/gyldan-key-encoding-config-version.cmake DESTINATION ${package_dir})
endif()

if(GYLDAN_KEY_ENCODING_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
