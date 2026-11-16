find_package(GTest CONFIG QUIET)
if(NOT GTest_FOUND)
    if(NOT GYLDAN_KEY_ENCODING_FETCH_GOOGLETEST)
        message(FATAL_ERROR "Install GoogleTest or enable GYLDAN_KEY_ENCODING_FETCH_GOOGLETEST")
    endif()
    include(FetchContent)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723 # v1.17.0
        GIT_SHALLOW FALSE SYSTEM)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

file(GLOB_RECURSE headers CONFIGURE_DEPENDS RELATIVE ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/include/*.h)
set(header_checks "")
foreach(header IN LISTS headers)
    string(MAKE_C_IDENTIFIER ${header} name)
    set(source ${CMAKE_CURRENT_BINARY_DIR}/headers/${name}.cpp)
    file(CONFIGURE OUTPUT ${source} CONTENT "#include <${header}>\n")
    list(APPEND header_checks ${source})
endforeach()
add_executable(key_encoding_tests codec_test.cpp translation_unit.cpp allocation_probe.cpp ${header_checks})
target_link_libraries(key_encoding_tests PRIVATE gyldan::key_encoding GTest::gtest_main)
set_target_properties(key_encoding_tests PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(key_encoding_tests PRIVATE KEY_VECTOR_FILE="${CMAKE_CURRENT_SOURCE_DIR}/data/keys.tsv")
if(MSVC)
    target_compile_options(key_encoding_tests PRIVATE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
else()
    target_compile_options(key_encoding_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror)
endif()
include(GoogleTest)
gtest_discover_tests(key_encoding_tests DISCOVERY_MODE PRE_TEST)

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
add_test(NAME SourceRules COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_source_rules.py ${PROJECT_SOURCE_DIR})
foreach(mode subdirectory package)
    if(mode STREQUAL "package" AND NOT GYLDAN_KEY_ENCODING_INSTALL)
        continue()
    endif()
    add_test(NAME Consumer.${mode} COMMAND ${CMAKE_COMMAND}
        -DMODE=${mode} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DPROJECT_BUILD_DIR=${PROJECT_BINARY_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer-${mode} -DCONFIG=$<CONFIG>
        "-DGENERATOR=${CMAKE_GENERATOR}" "-DGENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"
        "-DGENERATOR_TOOLSET=${CMAKE_GENERATOR_TOOLSET}" "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
        "-DOSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}" "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        "-DLINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}" -P ${CMAKE_CURRENT_SOURCE_DIR}/check_consumer.cmake)
    set_tests_properties(Consumer.${mode} PROPERTIES TIMEOUT 180)
endforeach()
